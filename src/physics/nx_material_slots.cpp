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
      slot<index_of>(abi::NxMaterial_vt_getMaterialIndex, "getMaterialIndex"),
      slot<scene_of>(abi::NxMaterial_vt_getScene, "getScene"),
      slot<set_real<&NxMaterial::dynamic_friction>>(abi::NxMaterial_vt_setDynamicFriction, "setDynamicFriction", 1),
      slot<get_real<&NxMaterial::dynamic_friction>>(abi::NxMaterial_vt_getDynamicFriction, "getDynamicFriction"),
      slot<set_real<&NxMaterial::static_friction>>(abi::NxMaterial_vt_setStaticFriction, "setStaticFriction", 1),
      slot<get_real<&NxMaterial::static_friction>>(abi::NxMaterial_vt_getStaticFriction, "getStaticFriction"),
      slot<set_real<&NxMaterial::restitution>>(abi::NxMaterial_vt_setRestitution, "setRestitution", 1),
      slot<get_real<&NxMaterial::restitution>>(abi::NxMaterial_vt_getRestitution, "getRestitution"),
      slot<set_anisotropic>(abi::NxMaterial_vt_setDynamicFrictionV, "setDynamicFrictionV", 1),
      slot<set_anisotropic>(abi::NxMaterial_vt_setStaticFrictionV, "setStaticFrictionV", 1),
      slot<set_anisotropic>(abi::NxMaterial_vt_setDirOfAnisotropy, "setDirOfAnisotropy", 1),
      slot<set_flags>(abi::NxMaterial_vt_setFlags, "setFlags", 1),
      slot<get_flags>(abi::NxMaterial_vt_getFlags, "getFlags"),
      slot<set_combine<&NxMaterial::friction_combine>>(
          abi::NxMaterial_vt_setFrictionCombineMode, "setFrictionCombineMode", 1),
      slot<get_combine<&NxMaterial::friction_combine>>(abi::NxMaterial_vt_getFrictionCombineMode,
                                                       "getFrictionCombineMode"),
      slot<set_combine<&NxMaterial::restitution_combine>>(
          abi::NxMaterial_vt_setRestitutionCombineMode, "setRestitutionCombineMode", 1),
      slot<get_combine<&NxMaterial::restitution_combine>>(abi::NxMaterial_vt_getRestitutionCombineMode,
                                                          "getRestitutionCombineMode"),
  };
}

std::vector<NxSlot> compartment_slots() {
  return {
      slot<compartment_type>(abi::NxCompartment_vt_getType, "getType"),
      slot<device_code>(abi::NxCompartment_vt_getDeviceCode, "getDeviceCode"),
      slot<set_compartment_timing>(abi::NxCompartment_vt_setTiming, "setTiming", 3),
      slot<results_ready>(abi::NxCompartment_vt_checkResults, "checkResults", 1),
      slot<results_ready>(abi::NxCompartment_vt_fetchResults, "fetchResults", 1),
      slot<set_compartment_flags>(abi::NxCompartment_vt_setFlags, "setFlags", 1),
  };
}

} // namespace bl2::physics
