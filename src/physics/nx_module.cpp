#include "physics/nx_module.hpp"

#include "physics/nx_cloth_slots.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_gpu_scene.hpp"
#include "physics/nx_interfaces.hpp"
#include "title/guest_frame.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <format>
#include <string>
#include <utility>

namespace bl2::physics {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;

// Our guest object: its vtable, two words that are the game's, a spare one.
constexpr std::uint32_t kObjectBytes = 0x10;

} // namespace

NxInterface &NxModule::Interfaces::shape(nx::ShapeType type) {
  switch (type) {
  case nx::ShapeType::kPlane:
    return plane;
  case nx::ShapeType::kSphere:
    return sphere;
  case nx::ShapeType::kBox:
    return box;
  case nx::ShapeType::kCapsule:
    return capsule;
  case nx::ShapeType::kWheel:
    return wheel;
  case nx::ShapeType::kConvex:
    return convex;
  case nx::ShapeType::kMesh:
    return mesh;
  case nx::ShapeType::kHeightField:
    return height_field;
  }
  throw std::runtime_error(std::format("no PhysX shape has type {}", static_cast<std::uint32_t>(type)));
}

NxModule::NxModule(win32guest::imports::Catalog &catalog)
    : interfaces_(new Interfaces{
          .sdk = {"sdk",
                  38,
                  {{slot<&NxModule::create_scene>(abi::NxPhysicsSDK_vt_createScene, "createScene", 1),
                    slot<&NxModule::release_scene>(abi::NxPhysicsSDK_vt_releaseScene, "releaseScene", 1)}}},
          .scene = {"scene", 173, {scene_slots(), scene_filter_slots()}},
          .actor = {"actor", 103, {actor_slots(), actor_body_slots()}},
          .plane = {"plane-shape", 43, {shape_slots()}},
          .sphere = {"sphere-shape", 44, {shape_slots(), sphere_slots()}},
          .box = {"box-shape", 44, {shape_slots(), box_slots()}},
          .capsule = {"capsule-shape", 47, {shape_slots(), capsule_slots()}},
          .wheel = {"wheel-shape", 66, {shape_slots(), wheel_slots()}},
          .convex = {"convex-shape", 43, {shape_slots(), convex_slots()}},
          .mesh = {"triangle-mesh-shape", 49, {shape_slots(), mesh_slots()}},
          .height_field = {"height-field-shape", 62, {shape_slots(), height_field_slots()}},
          .joint = {"joint", 40, {joint_slots()}},
          .d6 = {"d6-joint", 32, {joint_slots(), d6_slots()}},
          .material = {"material", 23, {material_slots()}},
          .compartment = {"compartment", 14, {compartment_slots()}},
          .fluid = {"fluid", 81, {fluid_slots()}},
          .cloth = {"cloth", 107, {cloth_slots(), cloth_trait_slots()}},
          .force_field = {"force-field", 36, {force_field_slots()}},
          .force_field_shapes = {"force-field-shapes", 13, {force_field_shapes_slots()}},
          .linear_kernel = {"linear-kernel", 29, {linear_kernel_slots()}}}) {
  Interfaces &all = *interfaces_;
  for (const NxInterface *interface : {&all.sdk,
                                       &all.scene,
                                       &all.actor,
                                       &all.plane,
                                       &all.sphere,
                                       &all.box,
                                       &all.capsule,
                                       &all.wheel,
                                       &all.convex,
                                       &all.mesh,
                                       &all.height_field,
                                       &all.joint,
                                       &all.d6,
                                       &all.material,
                                       &all.compartment,
                                       &all.fluid,
                                       &all.cloth,
                                       &all.force_field,
                                       &all.force_field_shapes,
                                       &all.linear_kernel}) {
    interface->add_to(catalog);
  }
}

// A world lets go of its actors and joints, so it goes before them.
NxModule::~NxModule() {
  std::erase_if(objects_, [](const auto &entry) {
    return dynamic_cast<const NxWorld *>(entry.second.get()) != nullptr;
  });
}

win32guest::process::GuestOverride NxModule::install_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::PhysX_CreateScene,
          .name = "PhysX scene creation",
          .handler =
              [](GuestCall &call, Process &process) {
                process.extension<NxModule>().install(process);
                title::continue_past_frame_setup(call, process, exe::PhysX_CreateScene);
              },
          .stdcall_arguments = 0};
}

void NxModule::install(Process &process) {
  if (installed_) {
    return;
  }
  const GuestValues guest(process.memory());
  const std::uint32_t sdk = guest.word(exe::g_PhysicsSdk);
  if (sdk == 0) {
    lucent::warn("physics", "the game has no PhysX SDK; it makes no scenes");
    return;
  }
  const std::uint32_t vtable = guest.word(sdk);
  const std::uint32_t ours = interfaces_->sdk.vtable(process);
  for (const std::uint32_t offset : {abi::NxPhysicsSDK_vt_createScene, abi::NxPhysicsSDK_vt_releaseScene}) {
    guest.put_word(vtable + offset, guest.word(ours + offset));
  }
  installed_ = true;
  lucent::info("physics", "the game's PhysX scenes run over Jolt");
}

void NxModule::enter(Process &process,
                     std::unique_ptr<NxObject> made,
                     NxInterface &interface,
                     std::uint32_t user_data) {
  const std::uint32_t vtable = interface.vtable(process);
  const auto block = process.heaps().allocate(process.heaps().process_heap(), kObjectBytes, true);
  if (!block) {
    throw std::runtime_error("no guest room for a PhysX object");
  }
  const GuestValues guest(process.memory());
  guest.put_word(*block, vtable);
  guest.put_word(*block + abi::NxObject_userData, user_data);
  made->address = *block;
  objects_[*block] = std::move(made);
}

void NxModule::release(Process &process, NxObject &object) {
  const std::uint32_t address = object.address;
  objects_.erase(address);
  if (!process.heaps().free(process.heaps().process_heap(), address)) {
    throw std::runtime_error("a PhysX object's guest block is gone");
  }
}

NxObject *NxModule::find(std::uint32_t address) const {
  const auto found = objects_.find(address);
  return found == objects_.end() ? nullptr : found->second.get();
}

void NxModule::not_an_object(std::uint32_t address, const char *wanted) {
  throw std::runtime_error(std::format("the game used {:#x} as a PhysX object ({}) it is not", address, wanted));
}

std::uint32_t NxModule::scratch(Process &process, std::uint32_t words) {
  if (words > scratch_words_) {
    const std::uint32_t heap = process.heaps().process_heap();
    if (scratch_ != 0) {
      (void)process.heaps().free(heap, scratch_);
    }
    scratch_words_ = std::max(words, scratch_words_ * 2);
    const auto block = process.heaps().allocate(heap, scratch_words_ * 4, false);
    if (!block) {
      throw std::runtime_error("no guest room for a PhysX result");
    }
    scratch_ = *block;
  }
  return scratch_;
}

void NxModule::not_simulated(std::string_view what) {
  if (not_simulated_[what]++ == 0) {
    lucent::warn("physics", "the game asked for {}, which is not simulated yet", what);
  }
}

void NxModule::release_shape(Process &process, NxShape &shape) {
  if (shape.mesh != 0) {
    geometry_.let_go(GuestValues(process.memory()), shape.mesh);
  }
  release(process, shape);
}

void NxModule::release_actor(Process &process, NxActor &actor) {
  if (actor.world != nullptr) {
    actor.world->remove(actor);
  }
  for (NxShape *shape : std::vector(actor.shapes)) {
    release_shape(process, *shape);
  }
  if (actor.shape_array != 0) {
    (void)process.heaps().free(process.heaps().process_heap(), actor.shape_array);
  }
  release(process, actor);
}

NxShape &NxModule::make_shape(const NxCall &call, NxActor &actor, std::uint32_t desc) {
  const GuestValues &guest = call.guest;
  auto made = std::make_unique<NxShape>();
  NxShape &shape = *made;
  shape.actor = &actor;
  shape.type = static_cast<nx::ShapeType>(guest.word(desc + abi::NxShapeDesc_type));
  shape.local = guest.pose(desc + abi::NxShapeDesc_localPose);
  shape.flags = guest.word(desc + abi::NxShapeDesc_flags);
  shape.group = guest.half(desc + abi::NxShapeDesc_group);
  shape.material = guest.half(desc + abi::NxShapeDesc_material);
  shape.ccd_skeleton = guest.word(desc + abi::NxShapeDesc_ccdSkeleton);
  shape.density = guest.real(desc + abi::NxShapeDesc_density);
  shape.mass = guest.real(desc + abi::NxShapeDesc_mass);
  shape.skin_width = guest.real(desc + abi::NxShapeDesc_skinWidth);
  shape.name = guest.word(desc + abi::NxShapeDesc_name);
  for (std::uint32_t i = 0; i < shape.mask.size(); ++i) {
    shape.mask.at(i) = guest.word(desc + abi::NxShapeDesc_groupsMask + i * 4);
  }
  switch (shape.type) {
  case nx::ShapeType::kPlane:
    shape.size = guest.vec3(desc + abi::NxPlaneShapeDesc_normal);
    shape.height = guest.real(desc + abi::NxPlaneShapeDesc_distance);
    break;
  case nx::ShapeType::kBox:
    shape.size = guest.vec3(desc + abi::NxBoxShapeDesc_dimensions);
    break;
  case nx::ShapeType::kCapsule:
    shape.height = guest.real(desc + abi::NxCapsuleShapeDesc_height);
    [[fallthrough]];
  case nx::ShapeType::kSphere:
  case nx::ShapeType::kWheel: // a radius comes first in all three
    shape.size = JPH::Vec3::sReplicate(guest.real(desc + abi::NxSphereShapeDesc_radius));
    break;
  case nx::ShapeType::kHeightField:
    shape.size = guest.vec3(desc + abi::NxHeightFieldShapeDesc_scale);
    shape.material_bits = guest.half(desc + abi::NxHeightFieldShapeDesc_materialHighBits);
    shape.hole_material = guest.half(desc + abi::NxHeightFieldShapeDesc_holeMaterial);
    [[fallthrough]];
  case nx::ShapeType::kConvex:
  case nx::ShapeType::kMesh:
    shape.mesh = guest.word(desc + abi::NxMeshShapeDesc_mesh);
    geometry_.hold(guest, shape.mesh);
    break;
  }
  if (shape.type == nx::ShapeType::kWheel) {
    shape.wheel = wheel_from(guest, desc);
    actor.has_wheels = true;
  }
  shape.geometry = geometry_.make(call, shape);
  adopt(call.process, std::move(made), interfaces_->shape(shape.type), guest.word(desc + abi::NxShapeDesc_userData));
  actor.shapes.push_back(&shape);
  return shape;
}

void NxModule::reshape(const NxCall &call, NxShape &shape) {
  shape.geometry = geometry_.make(call, shape);
  shape.actor->world->refresh_shapes(*shape.actor);
}

std::uint32_t NxModule::create_scene(NxCall &call) {
  const std::uint32_t desc = call.arg(0);
  NxModule &module = call.module;
  NxWorld &world = module.adopt(call.process, std::make_unique<NxWorld>(), module.interfaces_->scene, 0);
  world.world = &world;
  world.system().SetGravity(call.guest.vec3(desc + abi::NxSceneDesc_gravity));
  world.user_notify = call.guest.word(desc + abi::NxSceneDesc_userNotify);
  world.contact_report = call.guest.word(desc + abi::NxSceneDesc_contactReport);
  world.timing.max_step = call.guest.real(desc + abi::NxSceneDesc_maxTimestep);
  world.timing.max_iterations = call.guest.word(desc + abi::NxSceneDesc_maxIterations);
  // Every scene has a default material, index 0.
  auto material = std::make_unique<NxMaterial>();
  material->world = &world;
  world.materials.push_back(material.get());
  module.adopt(call.process, std::move(material), module.interfaces_->material, 0);
  lucent::info("physics", "a scene {:#x} over Jolt", world.address);
  return world.address;
}

void NxModule::release_scene(NxCall &call) {
  auto &world = call.object_arg<NxWorld>(0);
  NxModule &module = call.module;
  while (!world.joints.empty()) {
    NxJoint &joint = *world.joints.back();
    world.remove(joint);
    module.release(call.process, joint);
  }
  while (!world.actors.empty()) {
    module.release_actor(call.process, *world.actors.back());
  }
  if (world.gpu != nullptr) {
    for (NxFluid *fluid : std::vector(world.gpu->particles().fluids())) {
      if (fluid != nullptr) {
        world.gpu->particles().remove(*fluid);
        module.release(call.process, *fluid);
      }
    }
    for (NxCloth *cloth : std::vector(world.gpu->cloths().cloths())) {
      if (cloth != nullptr) {
        world.gpu->cloths().remove(*cloth);
        module.release(call.process, *cloth);
      }
    }
    world.gpu->report();
  }
  while (!world.force_fields.empty()) {
    let_go_force_field(module, call.process, *world.force_fields.back());
  }
  for (NxMaterial *material : world.materials) {
    if (material != nullptr) {
      module.release(call.process, *material);
    }
  }
  for (NxCompartment *compartment : world.compartments) {
    module.release(call.process, *compartment);
  }
  module.past_.add(world.tally());
  module.release(call.process, world);
}

void NxModule::report() const {
  NxTally all = past_;
  for (const auto &[address, object] : objects_) {
    if (const auto *world = dynamic_cast<const NxWorld *>(object.get())) {
      all.add(world->tally());
      if (world->gpu != nullptr) {
        world->gpu->report();
      }
    }
  }
  lucent::info("physics",
               "{} steps in {:.3f} s, {:.3f} ms each, {:.3f} ms the longest frame's, at most {} bodies "
               "awake; {} shapes built from meshes in {:.3f} s",
               all.steps,
               all.seconds,
               all.steps == 0 ? 0.0 : 1000.0 * all.seconds / static_cast<double>(all.steps),
               1000.0 * all.longest,
               all.most_awake,
               geometry_.made(),
               geometry_.seconds());
  lucent::info("physics",
               "{} bodies simulated; {} times one came to rest, {} removed still falling; "
               "force fields pushed one {} times",
               all.simulated,
               all.rested,
               all.lost,
               all.pushed);
  for (const auto &[what, times] : not_simulated_) {
    lucent::info("physics", "not simulated: {}, asked for {} times", what, times);
  }
}

} // namespace bl2::physics
