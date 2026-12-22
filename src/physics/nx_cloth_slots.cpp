#include "physics/nx_cloth_slots.hpp"

#include "physics/nx_gpu_scene.hpp"
#include "physics/nx_interfaces.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

namespace bl2::physics {
namespace {

// NxClothMesh::saveToDesc(NxClothMeshDesc &).
constexpr std::uint32_t kSaveMesh = 0x04;
// The hardest one call may drive a vertex, metres a second: a bullet's impulse lands on a few light vertices.
constexpr float kHardestPush = 40.0f;
constexpr float kFrame = 1.0f / 60.0f; // what a force acts for

Real3 real3(JPH::Vec3Arg v) {
  return {v.GetX(), v.GetY(), v.GetZ()};
}
JPH::Vec3 vec3(const Real3 &v) {
  return {v[0], v[1], v[2]};
}

ClothMesh surface_of(const NxCall &call, std::uint32_t mesh) {
  namespace at = nx::cloth_mesh_desc;
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.module.scratch(call.process, at::kEnd / 4);
  const std::array<std::uint32_t, 1> arguments{desc};
  if ((call.call_slot(mesh, kSaveMesh, arguments) & 0xffu) == 0) {
    throw std::runtime_error("a PhysX cloth mesh does not describe itself");
  }
  const std::uint32_t count = guest.word(desc + at::kVertices);
  ClothMesh surface;
  surface.rest = get_all<Real3>(guest, guest_array(guest, desc + at::kPoints, desc + at::kPointStride), count);
  surface.triangles = get_all<Corner3>(
      guest, guest_array(guest, desc + at::kIndices, desc + at::kTriangleStride), guest.word(desc + at::kTriangles));
  for (std::uint32_t i = 0; i < count; ++i) {
    surface.parents.push_back(i);
  }
  for (const Corner3 &triangle : surface.triangles) {
    if (std::ranges::max(triangle) >= count) {
      throw std::runtime_error("a PhysX cloth mesh names a vertex it does not have");
    }
  }
  return surface;
}

ClothBuffers buffers_of(const GuestValues &guest, std::uint32_t data) {
  namespace at = nx::mesh_data;
  return {.position = guest_array(guest, data + at::kPositions, data + at::kPositionStride),
          .normal = guest_array(guest, data + at::kNormals, data + at::kNormalStride),
          .index = guest_array(guest, data + at::kIndices, data + at::kIndexStride),
          .parent = guest_array(guest, data + at::kParents, data + at::kParentStride),
          .vertex_count = guest.word(data + at::kVertexCount),
          .index_count = guest.word(data + at::kIndexCount),
          .parent_count = guest.word(data + at::kParentCount),
          .dirty_flags = guest.word(data + at::kDirtyFlags),
          .most_vertices = guest.word(data + at::kMaxVertices)};
}

float area_of(const ClothMesh &mesh) {
  float area = 0;
  for (const Corner3 &t : mesh.triangles) {
    const JPH::Vec3 corner = vec3(mesh.rest[t[0]]);
    area += 0.5f * (vec3(mesh.rest[t[1]]) - corner).Cross(vec3(mesh.rest[t[2]]) - corner).Length();
  }
  return area;
}

// The surface as the game's buffers hold it.
void put_surface(const GuestValues &guest, NxCloth &cloth) {
  const ClothBuffers &to = cloth.buffers;
  const std::vector<Real3> positions = cloth.positions();
  std::uint32_t dirty = nx::kPositionsDirty | nx::kNormalsDirty;
  put_all(guest, to.position, 0, positions.size(), [&](std::size_t i) {
    return positions[i];
  });
  if (to.normal.address != 0) {
    const std::vector<Real3> normals = normals_of(cloth.surface, positions);
    put_all(guest, to.normal, 0, normals.size(), [&](std::size_t i) {
      return normals[i];
    });
  }
  put_count(guest, to.vertex_count, positions.size());
  if (cloth.surface_changed) {
    cloth.surface_changed = false;
    dirty |= nx::kIndicesDirty | nx::kParentsDirty;
    const std::vector<Corner3> &triangles = cloth.surface.triangles;
    put_all(guest, to.index, 0, triangles.size() * 3, [&](std::size_t i) {
      return triangles[i / 3].at(i % 3);
    });
    put_count(guest, to.index_count, triangles.size() * 3);
    put_all(guest, to.parent, 0, cloth.surface.parents.size(), [&](std::size_t i) {
      return cloth.surface.parents[i];
    });
    put_count(guest, to.parent_count, cloth.surface.parents.size());
  }
  if (to.dirty_flags != 0) {
    guest.put_word(to.dirty_flags, guest.word(to.dirty_flags) | dirty);
  }
}

NxCloths &cloths_of(const NxCloth &cloth) {
  return cloth.world->gpu->cloths();
}

// A push in one of NxForceMode's units as a change of velocity.
Real3 change_of(const NxCloth &cloth, JPH::Vec3Arg push, std::uint32_t mode) {
  float scale = 1;
  switch (static_cast<nx::ForceMode>(mode)) {
  case nx::ForceMode::kForce:
    scale = kFrame / cloth.vertex_mass;
    break;
  case nx::ForceMode::kImpulse:
  case nx::ForceMode::kSmoothImpulse:
    scale = 1.0f / cloth.vertex_mass;
    break;
  case nx::ForceMode::kVelocityChange:
  case nx::ForceMode::kSmoothVelocityChange:
    break;
  case nx::ForceMode::kAcceleration:
    scale = kFrame;
    break;
  }
  const JPH::Vec3 change = push * scale;
  const float size = change.Length();
  return real3(size > kHardestPush ? change * (kHardestPush / size) : change);
}

// Calls `push_at(offset from `centre`, how near it is from 0 to 1)` for each vertex within `radius`, and pushes by it.
template <class Push>
void push_within(NxCloth &cloth, JPH::Vec3Arg centre, float radius, std::uint32_t mode, Push push_at) {
  for (std::uint32_t i = 0; i < cloth.vertices.size(); ++i) {
    const JPH::Vec3 apart = vec3(cloth.vertices[i].position) - centre;
    const float far = apart.Length();
    if (far < radius) {
      NxCloths::push(cloth, i, change_of(cloth, push_at(apart, 1.0f - (far / radius)), mode));
    }
  }
}

void add_force_at_vertex(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  NxCloths::push(cloth, call.arg(1), change_of(cloth, call.guest.vec3(call.arg(0)), call.arg(2)));
}
void add_force_at_position(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const float strength = call.real(1);
  push_within(cloth, call.guest.vec3(call.arg(0)), call.real(2), call.arg(3), [&](JPH::Vec3Arg apart, float near) {
    return apart.NormalizedOr(JPH::Vec3::sAxisY()) * (strength * near);
  });
}
void add_directed_force_at_position(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const JPH::Vec3 force = call.guest.vec3(call.arg(1));
  push_within(cloth, call.guest.vec3(call.arg(0)), call.real(2), call.arg(3), [&](JPH::Vec3Arg /*apart*/, float near) {
    return force * near;
  });
}

void attach_vertex(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  cloths_of(cloth).hold(cloth, call.arg(0), {.place = call.guest.vec3(call.arg(1))});
}
// attachVertexToShape(vertex, shape, place in the shape's frame, flags)
void attach_vertex_to_shape(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const auto &shape = call.object_arg<NxShape>(1);
  cloths_of(cloth).hold(
      cloth, call.arg(0), {.actor = shape.actor, .place = shape.local.apply(call.guest.vec3(call.arg(2)))});
}
void free_vertex(NxCall &call) {
  NxCloths::let_go(call.self<NxCloth>(), call.arg(0));
}
void attach_to_shape(NxCall &call) {
  call.module.not_simulated("a cloth held by a whole shape");
}
void constrain(NxCall &call) {
  call.module.not_simulated("a cloth kept near a skinned surface");
}
// tearVertex(vertex, normal)
bool tear_vertex(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  NxCloths &cloths = cloths_of(cloth);
  const std::uint64_t before = cloths.tears();
  cloths.tear(cloth, call.arg(0), real3(call.guest.vec3(call.arg(1))));
  return cloths.tears() != before;
}

// raycast(NxRay, where it hits, nearest vertex)
bool raycast(NxCall &call) {
  const auto &cloth = call.self<NxCloth>();
  const std::uint32_t ray = call.arg(0);
  const auto hit =
      hit_by(cloth.surface, cloth.positions(), real3(call.guest.vec3(ray)), real3(call.guest.vec3(ray + 0xc)));
  if (hit) {
    call.guest.put_vec3(call.arg(1), vec3(hit->at));
    call.guest.put_word(call.arg(2), hit->vertex);
  }
  return hit.has_value();
}

void set_position(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const std::uint32_t vertex = call.arg(1);
  cloths_of(cloth).place(cloth, vertex, real3(call.guest.vec3(call.arg(0))), cloth.vertices.at(vertex).velocity);
}
void set_positions(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const std::vector<Real3> all =
      get_all<Real3>(call.guest, {.address = call.arg(0), .stride = call.arg(1)}, cloth.vertices.size());
  for (std::uint32_t i = 0; i < all.size(); ++i) {
    cloths_of(cloth).place(cloth, i, all[i], cloth.vertices[i].velocity);
  }
}
std::uint32_t get_position(NxCall &call) {
  return call.give(vec3(call.self<NxCloth>().vertices.at(call.arg(1)).position));
}
void get_positions(NxCall &call) {
  const auto &vertices = call.self<NxCloth>().vertices;
  put_all(call.guest, {.address = call.arg(0), .stride = call.arg(1)}, 0, vertices.size(), [&](std::size_t i) {
    return vertices[i].position;
  });
}

// The game reads the speeds, adds the wind and gives them back; only the difference is its own.
void set_speed(NxCloth &cloth, std::uint32_t vertex, const Real3 &wanted) {
  NxCloths::push(cloth, vertex, real3(vec3(wanted) - vec3(cloth.vertices.at(vertex).velocity)));
}
void set_velocity(NxCall &call) {
  set_speed(call.self<NxCloth>(), call.arg(1), real3(call.guest.vec3(call.arg(0))));
}
void set_velocities(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  const std::vector<Real3> all =
      get_all<Real3>(call.guest, {.address = call.arg(0), .stride = call.arg(1)}, cloth.vertices.size());
  for (std::uint32_t i = 0; i < all.size(); ++i) {
    set_speed(cloth, i, all[i]);
  }
}
std::uint32_t get_velocity(NxCall &call) {
  return call.give(vec3(call.self<NxCloth>().vertices.at(call.arg(1)).velocity));
}
void get_velocities(NxCall &call) {
  const auto &vertices = call.self<NxCloth>().vertices;
  put_all(call.guest, {.address = call.arg(0), .stride = call.arg(1)}, 0, vertices.size(), [&](std::size_t i) {
    return vertices[i].velocity;
  });
}
std::uint32_t vertex_count(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxCloth>().vertices.size());
}

void put_bounds(const GuestValues &guest, std::uint32_t address, const JPH::AABox &box) {
  guest.put_vec3(address, box.mMin);
  guest.put_vec3(address + 0xc, box.mMax);
}
void get_world_bounds(NxCall &call) {
  put_bounds(call.guest, call.arg(0), call.self<NxCloth>().bounds());
}
void set_valid_bounds(NxCall &call) {
  call.self<NxCloth>().valid_bounds = {call.guest.vec3(call.arg(0)), call.guest.vec3(call.arg(0) + 0xc)};
}
void get_valid_bounds(NxCall &call) {
  put_bounds(call.guest, call.arg(0), call.self<NxCloth>().valid_bounds);
}
// The game takes its buffers away when it lets the cloth go before the scene does.
void set_mesh_data(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  cloth.buffers = buffers_of(call.guest, call.arg(0));
  cloth.surface_changed = true;
}

bool is_sleeping(NxCall &call) {
  return call.self<NxCloth>().asleep;
}
void wake_up(NxCall &call) {
  call.self<NxCloth>().wake();
}
void put_to_sleep(NxCall &call) {
  call.self<NxCloth>().asleep = true;
}

void set_flags(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  cloth.edges_changed = cloth.edges_changed || ((cloth.flags ^ call.arg(0)) & nx::kClothBending) != 0;
  cloth.flags = call.arg(0);
  cloth.wake();
}
std::uint32_t get_flags(NxCall &call) {
  return call.self<NxCloth>().flags;
}
void set_group(NxCall &call) {
  call.self<NxCloth>().group = static_cast<std::uint16_t>(call.arg(0));
}
std::uint32_t get_group(NxCall &call) {
  return call.self<NxCloth>().group;
}
void set_mask(NxCall &call) {
  for (std::uint32_t i = 0; i < std::tuple_size_v<GroupsMask>; ++i) {
    call.self<NxCloth>().mask.at(i) = call.guest.word(call.arg(0) + (i * 4));
  }
}
std::uint32_t get_scene(NxCall &call) {
  return call.self<NxCloth>().world->address;
}
std::uint32_t get_mesh(NxCall &call) {
  return call.self<NxCloth>().mesh;
}
void set_name(NxCall &call) {
  call.self<NxCloth>().name = call.arg(0);
}

template <JPH::Vec3 NxCloth::*Field> void set_vector(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  cloth.*Field = JPH::Vec3(call.real(0), call.real(1), call.real(2));
  cloth.wake();
}
void set_wind(NxCall &call) {
  set_vector<&NxCloth::wind>(call);
  if (!call.self<NxCloth>().wind.IsNearZero()) {
    call.module.not_simulated("PhysX's own wind on a cloth");
  }
}
template <JPH::Vec3 NxCloth::*Field> std::uint32_t get_vector(NxCall &call) {
  return call.give(call.self<NxCloth>().*Field);
}
template <float ClothTraits::*Field> void set_trait(NxCall &call) {
  auto &cloth = call.self<NxCloth>();
  if (cloth.traits.*Field != call.real(0)) {
    cloth.traits.*Field = call.real(0);
    cloth.edges_changed = true; // the stiffnesses are the edges' own
    cloth.wake();
  }
}
template <float ClothTraits::*Field> float get_trait(NxCall &call) {
  return call.self<NxCloth>().traits.*Field;
}
template <std::uint32_t NxCloth::*Field> void set_word(NxCall &call) {
  call.self<NxCloth>().*Field = call.arg(0);
}
template <std::uint32_t NxCloth::*Field> std::uint32_t get_word(NxCall &call) {
  return call.self<NxCloth>().*Field;
}

// Once, with what the game's own setters have made of it.
void describe(const NxCloth &cloth) {
  const JPH::AABox box = cloth.bounds();
  const JPH::Vec3 centre = box.GetCenter();
  lucent::debug("physics",
                "cloth {:#x} at {:.2f} {:.2f} {:.2f}: {} vertices of {}, {} triangles, {} held, flags {:#x}, thickness "
                "{} m, stretching {}, bending {}, damping {}, friction {}, tears at {}, sleeps under {} m/s, "
                "{} kg a vertex",
                cloth.address,
                centre.GetX(),
                centre.GetY(),
                centre.GetZ(),
                cloth.vertices.size(),
                cloth.limit,
                cloth.surface.triangles.size(),
                std::ranges::count_if(cloth.vertices,
                                      [](const NxClothVertex &vertex) {
                                        return vertex.hold.has_value();
                                      }),
                cloth.flags,
                cloth.traits.thickness,
                cloth.traits.stretching_stiffness,
                cloth.traits.bending_stiffness,
                cloth.traits.damping,
                cloth.traits.friction,
                cloth.traits.tear_factor,
                cloth.traits.sleep_linear_velocity,
                cloth.vertex_mass);
}

} // namespace

std::uint32_t create_cloth(NxCall &call) {
  namespace at = nx::cloth_desc;
  auto &world = call.self<NxWorld>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  NxGpuScene *gpu = NxGpuScene::of(world);
  const std::uint32_t mesh = guest.word(desc + at::kMesh);
  if (gpu == nullptr || mesh == 0) {
    return 0;
  }
  ClothMesh surface = surface_of(call, mesh);
  NxCloth &cloth = call.module.adopt(
      call.process, std::make_unique<NxCloth>(), call.module.interfaces().cloth, guest.word(desc + at::kUserData));
  cloth.world = &world;
  cloth.mesh = mesh;
  cloth.surface = std::move(surface);
  cloth.buffers = buffers_of(guest, desc + at::kMeshData);
  cloth.flags = guest.word(desc + at::kFlags);
  cloth.group = guest.half(desc + at::kGroup);
  for (std::uint32_t i = 0; i < cloth.mask.size(); ++i) {
    cloth.mask.at(i) = guest.word(desc + at::kGroupsMask + (i * 4));
  }
  cloth.traits.density = guest.real(desc + at::kDensity);
  const std::size_t count = cloth.surface.rest.size();
  cloth.limit = static_cast<std::uint32_t>(std::max<std::size_t>(count, cloth.buffers.most_vertices));
  constexpr float kLightest = 1.0e-4f; // kg
  cloth.vertex_mass = std::max(
      cloth.traits.density * area_of(cloth.surface) / static_cast<float>(std::max<std::size_t>(count, 1)), kLightest);
  const Pose pose = guest.pose(desc + at::kPose);
  for (const Real3 &place : cloth.surface.rest) {
    cloth.vertices.push_back({.position = real3(pose.apply(vec3(place)))});
  }
  gpu->cloths().add(cloth);
  put_surface(guest, cloth);
  return cloth.address;
}

void release_cloth(NxCall &call) {
  auto &cloth = call.object_arg<NxCloth>(0);
  cloths_of(cloth).remove(cloth);
  call.module.release(call.process, cloth);
}

std::uint32_t cloth_count(NxCall &call) {
  const auto &gpu = call.self<NxWorld>().gpu;
  return gpu == nullptr
             ? 0
             : static_cast<std::uint32_t>(std::ranges::count_if(gpu->cloths().cloths(), [](const NxCloth *cloth) {
                 return cloth != nullptr;
               }));
}

void report_cloths(NxCall &call, NxCloths &cloths) {
  for (NxCloth *cloth : cloths.cloths()) {
    if (cloth == nullptr) {
      continue;
    }
    if (!std::exchange(cloth->described, true)) {
      describe(*cloth);
    }
    put_surface(call.guest, *cloth);
  }
}

std::vector<NxSlot> cloth_slots() {
  return {
      slot<get_mesh>(0x08, "getClothMesh"),
      slot<get_world_bounds>(0x74, "getWorldBounds", 1),
      slot<attach_to_shape>(0x78, "attachToShape", 2),
      slot<attach_to_shape>(0x7c, "attachToCollidingShapes", 1),
      slot<attach_to_shape>(0x80, "detachFromShape", 1),
      slot<attach_vertex_to_shape>(0x84, "attachVertexToShape", 4),
      slot<attach_vertex>(0x88, "attachVertexToGlobalPosition", 2),
      slot<free_vertex>(0x8c, "freeVertex", 1),
      slot<tear_vertex>(0xa4, "tearVertex", 2),
      slot<raycast>(0xa8, "raycast", 3),
      slot<set_group>(0xac, "setGroup", 1),
      slot<get_group>(0xb0, "getGroup"),
      slot<set_mask>(0xb4, "setGroupsMask", 1),
      slot<set_mesh_data>(0xbc, "setMeshData", 1),
      slot<set_valid_bounds>(0xcc, "setValidBounds", 1),
      slot<get_valid_bounds>(0xd0, "getValidBounds", 1),
      slot<set_position>(0xd4, "setPosition", 2),
      slot<set_positions>(0xd8, "setPositions", 2),
      slot<get_position>(0xdc, "getPosition", 2),
      slot<get_positions>(0xe0, "getPositions", 2),
      slot<set_velocity>(0xe4, "setVelocity", 2),
      slot<set_velocities>(0xe8, "setVelocities", 2),
      slot<get_velocity>(0xec, "getVelocity", 2),
      slot<get_velocities>(0xf0, "getVelocities", 2),
      slot<constrain>(0xf4, "setConstrainPositions", 2),
      slot<constrain>(0xf8, "setConstrainNormals", 2),
      slot<constrain>(0xfc, "setConstrainCoefficients", 2),
      slot<vertex_count>(0x100, "getNumberOfParticles"),
      slot<set_vector<&NxCloth::external>>(0x14c, "setExternalAcceleration", 3),
      slot<get_vector<&NxCloth::external>>(0x150, "getExternalAcceleration", 1),
      slot<set_wind>(0x15c, "setWindAcceleration", 3),
      slot<get_vector<&NxCloth::wind>>(0x160, "getWindAcceleration", 1),
      slot<is_sleeping>(0x164, "isSleeping"),
      slot<wake_up>(0x170, "wakeUp", 1),
      slot<put_to_sleep>(0x174, "putToSleep"),
      slot<set_flags>(0x178, "setFlags", 1),
      slot<get_flags>(0x17c, "getFlags"),
      slot<set_name>(0x180, "setName", 1),
      slot<add_force_at_vertex>(0x184, "addForceAtVertex", 3),
      slot<add_force_at_position>(0x188, "addForceAtPos", 4),
      slot<add_directed_force_at_position>(0x18c, "addDirectedForceAtPos", 4),
      slot<get_scene>(0x194, "getScene"),
  };
}

std::vector<NxSlot> cloth_trait_slots() {
  using Traits = ClothTraits;
  return {
      slot<set_trait<&Traits::bending_stiffness>>(0x0c, "setBendingStiffness", 1),
      slot<get_trait<&Traits::bending_stiffness>>(0x10, "getBendingStiffness"),
      slot<set_trait<&Traits::stretching_stiffness>>(0x14, "setStretchingStiffness", 1),
      slot<get_trait<&Traits::stretching_stiffness>>(0x18, "getStretchingStiffness"),
      slot<set_trait<&Traits::hard_stretch>>(0x1c, "setHardStretchLimitationFactor", 1),
      slot<get_trait<&Traits::hard_stretch>>(0x20, "getHardStretchLimitationFactor"),
      slot<set_trait<&Traits::damping>>(0x24, "setDampingCoefficient", 1),
      slot<get_trait<&Traits::damping>>(0x28, "getDampingCoefficient"),
      slot<set_trait<&Traits::friction>>(0x2c, "setFriction", 1),
      slot<get_trait<&Traits::friction>>(0x30, "getFriction"),
      slot<set_trait<&Traits::pressure>>(0x34, "setPressure", 1),
      slot<get_trait<&Traits::pressure>>(0x38, "getPressure"),
      slot<set_trait<&Traits::tear_factor>>(0x3c, "setTearFactor", 1),
      slot<get_trait<&Traits::tear_factor>>(0x40, "getTearFactor"),
      slot<set_trait<&Traits::attachment_tear_factor>>(0x44, "setAttachmentTearFactor", 1),
      slot<get_trait<&Traits::attachment_tear_factor>>(0x48, "getAttachmentTearFactor"),
      slot<set_trait<&Traits::thickness>>(0x4c, "setThickness", 1),
      slot<get_trait<&Traits::thickness>>(0x50, "getThickness"),
      slot<set_trait<&Traits::self_collision_thickness>>(0x54, "setSelfCollisionThickness", 1),
      slot<get_trait<&Traits::self_collision_thickness>>(0x58, "getSelfCollisionThickness"),
      slot<get_trait<&Traits::density>>(0x5c, "getDensity"),
      slot<get_word<&NxCloth::solver_iterations>>(0x64, "getSolverIterations"),
      slot<get_word<&NxCloth::hierarchical_iterations>>(0x68, "getHierarchicalSolverIterations"),
      slot<set_word<&NxCloth::solver_iterations>>(0x6c, "setSolverIterations", 1),
      slot<set_word<&NxCloth::hierarchical_iterations>>(0x70, "setHierarchicalSolverIterations", 1),
      slot<set_trait<&Traits::collision_response>>(0x11c, "setCollisionResponseCoefficient", 1),
      slot<get_trait<&Traits::collision_response>>(0x120, "getCollisionResponseCoefficient"),
      slot<set_trait<&Traits::attachment_response>>(0x124, "setAttachmentResponseCoefficient", 1),
      slot<get_trait<&Traits::attachment_response>>(0x128, "getAttachmentResponseCoefficient"),
      slot<set_trait<&Traits::from_fluid_response>>(0x12c, "setFromFluidResponseCoefficient", 1),
      slot<get_trait<&Traits::from_fluid_response>>(0x130, "getFromFluidResponseCoefficient"),
      slot<set_trait<&Traits::to_fluid_response>>(0x134, "setToFluidResponseCoefficient", 1),
      slot<get_trait<&Traits::to_fluid_response>>(0x138, "getToFluidResponseCoefficient"),
      slot<set_trait<&Traits::compression_limit>>(0x13c, "setCompressionLimit", 1),
      slot<get_trait<&Traits::compression_limit>>(0x140, "getCompressionLimit"),
      slot<set_trait<&Traits::compression_stiffness>>(0x144, "setCompressionStiffness", 1),
      slot<get_trait<&Traits::compression_stiffness>>(0x148, "getCompressionStiffness"),
      slot<set_trait<&Traits::min_adhere_velocity>>(0x154, "setMinAdhereVelocity", 1),
      slot<get_trait<&Traits::min_adhere_velocity>>(0x158, "getMinAdhereVelocity"),
      slot<get_trait<&Traits::sleep_linear_velocity>>(0x168, "getSleepLinearVelocity"),
      slot<set_trait<&Traits::sleep_linear_velocity>>(0x16c, "setSleepLinearVelocity", 1),
  };
}

} // namespace bl2::physics
