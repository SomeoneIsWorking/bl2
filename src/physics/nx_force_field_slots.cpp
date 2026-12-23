#include "physics/moving_shapes.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_interfaces.hpp"
#include "physics/nx_world.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <utility>

namespace bl2::physics {
namespace {

std::uint32_t none(NxCall & /*call*/) {
  return 0;
}

std::uint32_t field_kernel(NxCall &call) {
  return call.self<NxForceField>().kernel;
}
std::uint32_t field_shapes(NxCall &call) {
  return call.self<NxForceField>().shapes->address;
}
std::uint32_t field_scene(NxCall &call) {
  return call.self<NxForceField>().world->address;
}
std::uint32_t shapes_field(NxCall &call) {
  return call.self<NxForceFieldShapes>().field->address;
}

// What a kernel of the game's own does; null for one we have not read.
std::shared_ptr<const ForceLaw> law_of_games(const NxCall &call, std::uint32_t kernel) {
  if (call.guest.word(kernel) != exe::RadialForceFieldKernel_vtable) {
    call.module.not_simulated("a force field's kernel other than the linear and the radial one");
    return nullptr;
  }
  return std::make_shared<const ForceLaw>(
      ForceLaw{.constant = {call.guest.real(kernel + exe::RadialForceFieldKernel_strength), 0, 0},
               .radius = call.guest.real(kernel + exe::RadialForceFieldKernel_radius),
               .fade = call.guest.byte(kernel + exe::RadialForceFieldKernel_fades) != 0
                           ? call.guest.real(kernel + exe::RadialForceFieldKernel_fade)
                           : 0,
               .radial = 1});
}

void set_pose(NxCall &call) {
  auto &field = call.self<NxForceField>();
  const Pose pose = call.guest.pose(call.arg(0));
  field.stirred = field.stirred || pose.position != field.pose.position || pose.rotation != field.pose.rotation;
  field.pose = pose;
}
void set_groups_mask(NxCall &call) {
  auto &field = call.self<NxForceField>();
  for (unsigned i = 0; i < field.mask.size(); ++i) {
    field.mask.at(i) = call.arg(i);
  }
  field.stirred = true;
}

// The game is content with null for the shape.
std::uint32_t create_shape(NxCall &call) {
  const std::uint32_t desc = call.arg(0);
  auto shape = std::make_unique<NxShape>();
  shape->type = static_cast<nx::ShapeType>(call.guest.word(desc + abi::NxForceFieldShapeDesc_type));
  shape->local = call.guest.pose(desc + abi::NxForceFieldShapeDesc_pose);
  switch (shape->type) {
  case nx::ShapeType::kBox:
    shape->size = call.guest.vec3(desc + abi::NxForceFieldShapeDesc_size);
    break;
  case nx::ShapeType::kCapsule:
    shape->height = call.guest.real(desc + abi::NxForceFieldShapeDesc_capsuleHeight);
    [[fallthrough]];
  case nx::ShapeType::kSphere:
    shape->size = JPH::Vec3::sReplicate(call.guest.real(desc + abi::NxForceFieldShapeDesc_size));
    break;
  default:
    call.module.not_simulated("a force field shape other than a sphere, box or capsule");
    return 0;
  }
  NxForceField &field = *call.self<NxForceFieldShapes>().field;
  lucent::debug("physics",
                "force field 0x{:x} at {:.2f} {:.2f} {:.2f}: shape {}, {:.2f} m; pushes {:.0f} {:.0f} {:.0f} m/s2, {}",
                field.address,
                field.pose.position.GetX(),
                field.pose.position.GetY(),
                field.pose.position.GetZ(),
                static_cast<unsigned>(shape->type),
                shape->size.GetX(),
                field.law == nullptr ? 0 : field.law->constant[0],
                field.law == nullptr ? 0 : field.law->constant[1],
                field.law == nullptr ? 0 : field.law->constant[2],
                field.law != nullptr && field.law->radial != 0 ? "outwards" : "along its axes");
  field.solids.push_back(std::move(shape));
  field.stirred = true;
  return 0;
}

template <auto Part> void set_vector(NxCall &call) {
  ForceLaw &law = *call.self<NxLinearKernel>().law;
  const Real3 value = real3(call.guest.vec3(call.arg(0)));
  std::copy(value.begin(), value.end(), (law.*Part).begin());
}
template <auto Part> void set_matrix(NxCall &call) { // NxMat33, row-major
  auto &rows = (*call.self<NxLinearKernel>().law).*Part;
  for (std::uint32_t row = 0; row < rows.size(); ++row) {
    const Real3 value = real3(call.guest.vec3(call.arg(0) + (row * 12)));
    std::copy(value.begin(), value.end(), rows.at(row).begin());
  }
}
void set_noise(NxCall &call) {
  if (!call.guest.vec3(call.arg(0)).IsNearZero()) {
    call.module.not_simulated("a force field's noise");
  }
}
// Of toroidal coordinates only, which no field of the game's has been seen to use.
void set_torus_radius(NxCall & /*call*/) {}

} // namespace

std::uint32_t create_force_field(NxCall &call) {
  auto &world = call.self<NxWorld>();
  NxModule::Interfaces &interfaces = call.module.interfaces();
  const std::uint32_t desc = call.arg(0);
  NxForceField &field = call.module.adopt(call.process,
                                          std::make_unique<NxForceField>(),
                                          interfaces.force_field,
                                          call.guest.word(desc + abi::NxForceFieldDesc_userData));
  field.world = &world;
  field.pose = call.guest.pose(desc + abi::NxForceFieldDesc_pose);
  field.group = call.guest.half(desc + abi::NxForceFieldDesc_group);
  for (std::uint32_t i = 0; i < field.mask.size(); ++i) {
    field.mask.at(i) = call.guest.word(desc + abi::NxForceFieldDesc_groupsMask + (i * 4));
  }
  field.moves_fluid = call.guest.word(desc + abi::NxForceFieldDesc_fluidType) != nx::kFieldNoInteraction;
  field.moves_cloth = call.guest.word(desc + abi::NxForceFieldDesc_clothType) != nx::kFieldNoInteraction;
  field.moves_bodies = call.guest.word(desc + abi::NxForceFieldDesc_bodyType) != nx::kFieldNoInteraction;
  if (call.guest.word(desc + abi::NxForceFieldDesc_actor) != 0) {
    call.module.not_simulated("a force field that follows an actor");
  }
  field.kernel = call.guest.word(desc + abi::NxForceFieldDesc_kernel);
  const std::uint32_t coordinates = call.guest.word(desc + abi::NxForceFieldDesc_coordinates);
  if (const auto *kernel = call.module.try_object<NxLinearKernel>(field.kernel)) {
    if (coordinates == nx::kFieldCartesian) {
      field.law = kernel->law;
    } else {
      call.module.not_simulated("a linear force field with coordinates of its own");
    }
  } else {
    field.law = law_of_games(call, field.kernel);
  }
  field.shapes =
      &call.module.adopt(call.process, std::make_unique<NxForceFieldShapes>(), interfaces.force_field_shapes, 0);
  field.shapes->field = &field;
  world.force_fields.push_back(&field);
  return field.address;
}

void let_go_force_field(NxModule &module, win32guest::process::Process &process, NxForceField &field) {
  std::erase(field.world->force_fields, &field);
  module.release(process, *field.shapes);
  module.release(process, field);
}
void release_force_field(NxCall &call) {
  let_go_force_field(call.module, call.process, call.object_arg<NxForceField>(0));
}
std::uint32_t force_field_count(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxWorld>().force_fields.size());
}

std::uint32_t create_linear_kernel(NxCall &call) {
  return call.module.adopt(call.process, std::make_unique<NxLinearKernel>(), call.module.interfaces().linear_kernel, 0)
      .address;
}
void release_linear_kernel(NxCall &call) {
  call.module.release(call.process, call.object_arg<NxLinearKernel>(0));
}

std::vector<NxSlot> force_field_slots() {
  return {
      slot<set_pose>(abi::NxForceField_vt_setPose, "setPose", 1),
      slot<field_kernel>(abi::NxForceField_vt_getForceFieldKernel, "getForceFieldKernel"),
      slot<field_shapes>(abi::NxForceField_vt_getIncludeShapeGroup, "getIncludeShapeGroup"),
      slot<set_groups_mask>(abi::NxForceField_vt_setGroupsMask, "setGroupsMask", 4),
      slot<field_scene>(abi::NxForceField_vt_getScene, "getScene"),
  };
}

std::vector<NxSlot> force_field_shapes_slots() {
  return {
      slot<create_shape>(abi::NxForceFieldShapeGroup_vt_createShape, "createShape", 1),
      slot<shapes_field>(abi::NxForceFieldShapeGroup_vt_getForceField, "getForceField"),
  };
}

std::vector<NxSlot> linear_kernel_slots() {
  return {
      slot<none>(abi::NxForceFieldLinearKernel_vt_getType, "getType"),
      slot<set_vector<&ForceLaw::constant>>(abi::NxForceFieldLinearKernel_vt_setConstant, "setConstant", 1),
      slot<set_matrix<&ForceLaw::position_by>>(
          abi::NxForceFieldLinearKernel_vt_setPositionMultiplier, "setPositionMultiplier", 1),
      slot<set_matrix<&ForceLaw::velocity_by>>(
          abi::NxForceFieldLinearKernel_vt_setVelocityMultiplier, "setVelocityMultiplier", 1),
      slot<set_vector<&ForceLaw::position_target>>(
          abi::NxForceFieldLinearKernel_vt_setPositionTarget, "setPositionTarget", 1),
      slot<set_vector<&ForceLaw::velocity_target>>(
          abi::NxForceFieldLinearKernel_vt_setVelocityTarget, "setVelocityTarget", 1),
      slot<set_vector<&ForceLaw::falloff>>(abi::NxForceFieldLinearKernel_vt_setFalloffLinear, "setFalloffLinear", 1),
      slot<set_vector<&ForceLaw::falloff_squared>>(
          abi::NxForceFieldLinearKernel_vt_setFalloffQuadratic, "setFalloffQuadratic", 1),
      slot<set_noise>(abi::NxForceFieldLinearKernel_vt_setNoise, "setNoise", 1),
      slot<set_torus_radius>(abi::NxForceFieldLinearKernel_vt_setTorusRadius, "setTorusRadius", 1),
  };
}

} // namespace bl2::physics
