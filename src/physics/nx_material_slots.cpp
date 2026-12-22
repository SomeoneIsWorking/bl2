#include "physics/nx_interfaces.hpp"

namespace bl2::physics {
namespace {

std::uint32_t index_of(NxCall &call) {
  return call.self<NxMaterial>().index;
}

template <float NxMaterial::*Field> void set_real(NxCall &call) {
  call.self<NxMaterial>().*Field = call.real(0);
}
template <float NxMaterial::*Field> float get_real(NxCall &call) {
  return call.self<NxMaterial>().*Field;
}
template <nx::Combine NxMaterial::*Field> void set_combine(NxCall &call) {
  call.self<NxMaterial>().*Field = static_cast<nx::Combine>(call.arg(0));
}
template <nx::Combine NxMaterial::*Field> std::uint32_t get_combine(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxMaterial>().*Field);
}

// Friction that differs by direction, which Jolt's contacts do not have: the first direction's serves both.
void set_anisotropic(NxCall & /*call*/) {}

void set_flags(NxCall &call) {
  call.self<NxMaterial>().flags = call.arg(0);
}
std::uint32_t get_flags(NxCall &call) {
  return call.self<NxMaterial>().flags;
}
std::uint32_t scene_of(NxCall &call) {
  return call.self<NxMaterial>().world->address;
}

std::uint32_t compartment_type(NxCall &call) {
  return call.self<NxCompartment>().type;
}
std::uint32_t device_code(NxCall & /*call*/) {
  return nx::kDeviceCpu;
}
// Every body steps with its scene.
void set_compartment_timing(NxCall & /*call*/) {}
bool results_ready(NxCall & /*call*/) {
  return true;
}
void set_compartment_flags(NxCall & /*call*/) {}

} // namespace

std::vector<NxSlot> material_slots() {
  return {
      slot<index_of>(0x04, "getMaterialIndex"),
      slot<scene_of>(0x10, "getScene"),
      slot<set_real<&NxMaterial::dynamic_friction>>(0x14, "setDynamicFriction", 1),
      slot<get_real<&NxMaterial::dynamic_friction>>(0x18, "getDynamicFriction"),
      slot<set_real<&NxMaterial::static_friction>>(0x1c, "setStaticFriction", 1),
      slot<get_real<&NxMaterial::static_friction>>(0x20, "getStaticFriction"),
      slot<set_real<&NxMaterial::restitution>>(0x24, "setRestitution", 1),
      slot<get_real<&NxMaterial::restitution>>(0x28, "getRestitution"),
      slot<set_anisotropic>(0x2c, "setDynamicFrictionV", 1),
      slot<set_anisotropic>(0x34, "setStaticFrictionV", 1),
      slot<set_anisotropic>(0x3c, "setDirOfAnisotropy", 1),
      slot<set_flags>(0x44, "setFlags", 1),
      slot<get_flags>(0x48, "getFlags"),
      slot<set_combine<&NxMaterial::friction_combine>>(0x4c, "setFrictionCombineMode", 1),
      slot<get_combine<&NxMaterial::friction_combine>>(0x50, "getFrictionCombineMode"),
      slot<set_combine<&NxMaterial::restitution_combine>>(0x54, "setRestitutionCombineMode", 1),
      slot<get_combine<&NxMaterial::restitution_combine>>(0x58, "getRestitutionCombineMode"),
  };
}

std::vector<NxSlot> compartment_slots() {
  return {
      slot<compartment_type>(0x00, "getType"),
      slot<device_code>(0x04, "getDeviceCode"),
      slot<set_compartment_timing>(0x18, "setTiming", 3),
      slot<results_ready>(0x20, "checkResults", 1),
      slot<results_ready>(0x24, "fetchResults", 1),
      slot<set_compartment_flags>(0x2c, "setFlags", 1),
  };
}

} // namespace bl2::physics
