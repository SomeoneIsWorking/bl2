#include "physics/nx_force_fields.hpp"
#include "physics/nx_interfaces.hpp"
#include "physics/nx_world.hpp"

#include <algorithm>
#include <memory>

namespace bl2::physics {
namespace {

void ignore(NxCall & /*call*/) {}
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

} // namespace

std::uint32_t create_force_field(NxCall &call) {
  namespace at = nx::force_field_desc;
  auto &world = call.self<NxWorld>();
  NxModule::Interfaces &interfaces = call.module.interfaces();
  call.module.not_simulated("a force field");
  const std::uint32_t desc = call.arg(0);
  NxForceField &field = call.module.adopt(
      call.process, std::make_unique<NxForceField>(), interfaces.force_field, call.guest.word(desc + at::kUserData));
  field.world = &world;
  field.kernel = call.guest.word(desc + at::kKernel);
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
      slot<ignore>(0x0c, "setPose", 1),
      slot<field_kernel>(0x1c, "getForceFieldKernel"),
      slot<field_shapes>(0x20, "getIncludeShapeGroup"),
      slot<ignore>(0x44, "setGroupsMask", 4),
      slot<field_scene>(0x84, "getScene"),
  };
}

std::vector<NxSlot> force_field_shapes_slots() {
  return {
      slot<none>(0x04, "createShape", 1),
      slot<shapes_field>(0x18, "getForceField"),
  };
}

std::vector<NxSlot> linear_kernel_slots() {
  return {
      slot<none>(0x0c, "getType"),
      slot<ignore>(0x20, "setConstant", 1),
      slot<ignore>(0x28, "setPositionMultiplier", 1),
      slot<ignore>(0x30, "setVelocityMultiplier", 1),
      slot<ignore>(0x38, "setPositionTarget", 1),
      slot<ignore>(0x40, "setVelocityTarget", 1),
      slot<ignore>(0x48, "setFalloffLinear", 1),
      slot<ignore>(0x50, "setFalloffQuadratic", 1),
      slot<ignore>(0x58, "setNoise", 1),
      slot<ignore>(0x60, "setTorusRadius", 1),
  };
}

} // namespace bl2::physics
