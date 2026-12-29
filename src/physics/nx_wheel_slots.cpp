#include "physics/nx_slots.hpp"
#include "physics/nx_wheels.hpp"

#include <lucent/log.h>

namespace bl2::physics {
namespace {

NxWheel &wheel_of(NxCall &call) {
  return *call.self<NxShape>().wheel;
}
template <float NxWheel::*Field> void set_real(NxCall &call) {
  wheel_of(call).*Field = call.real(0);
}
template <float NxWheel::*Field> float get_real(NxCall &call) {
  return wheel_of(call).*Field;
}
template <std::uint32_t NxWheel::*Field> void set_word(NxCall &call) {
  wheel_of(call).*Field = call.arg(0);
}
template <std::uint32_t NxWheel::*Field> std::uint32_t get_word(NxCall &call) {
  return wheel_of(call).*Field;
}
void set_radius(NxCall &call) {
  call.self<NxShape>().size = JPH::Vec3::sReplicate(call.real(0));
}
float get_radius(NxCall &call) {
  return call.self<NxShape>().size.GetX();
}

// NxSpringDesc by value: the spring, the damper, the target.
void set_suspension(NxCall &call) {
  NxWheel &wheel = wheel_of(call);
  wheel.spring = call.real(0);
  wheel.damper = call.real(1);
  wheel.target = call.real(2);
}
std::uint32_t get_suspension(NxCall &call) {
  const NxWheel &wheel = wheel_of(call);
  return call.give(JPH::Vec3(wheel.spring, wheel.damper, wheel.target));
}

// NxTireFunctionDesc by value: its vtable, then five numbers.
template <NxTire NxWheel::*Tire> void set_tire(NxCall &call) {
  NxWheel &wheel = wheel_of(call);
  wheel.tire_vtable = call.arg(0);
  wheel.*Tire = {.extremum_slip = call.real(1),
                 .extremum_value = call.real(2),
                 .asymptote_slip = call.real(3),
                 .asymptote_value = call.real(4),
                 .stiffness = call.real(5)};
}
template <NxTire NxWheel::*Tire> std::uint32_t get_tire(NxCall &call) {
  const NxWheel &wheel = wheel_of(call);
  const std::uint32_t out = call.arg(0);
  const NxTire &tire = wheel.*Tire;
  call.guest.put_word(out, wheel.tire_vtable);
  call.guest.put_real(out + abi::NxTireFunctionDesc_extremumSlip, tire.extremum_slip);
  call.guest.put_real(out + abi::NxTireFunctionDesc_extremumValue, tire.extremum_value);
  call.guest.put_real(out + abi::NxTireFunctionDesc_asymptoteSlip, tire.asymptote_slip);
  call.guest.put_real(out + abi::NxTireFunctionDesc_asymptoteValue, tire.asymptote_value);
  call.guest.put_real(out + abi::NxTireFunctionDesc_stiffnessFactor, tire.stiffness);
  return out;
}

void set_motor(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.wheel->motor = call.real(0);
  if (shape.wheel->motor != 0 && shape.actor->world != nullptr) {
    shape.actor->world->wake(*shape.actor);
  }
}
void set_axle_speed(NxCall &call) {
  NxWheel &wheel = wheel_of(call);
  if ((wheel.flags & nx::kWheelAxleSpeedGiven) != 0) {
    wheel.axle_speed = call.real(0);
  }
}
void set_contact_modify(NxCall &call) {
  if (call.arg(0) != 0) {
    call.module.not_simulated("the game's own change to a wheel's contact");
  }
  wheel_of(call).contact_modify = call.arg(0);
}

// getContact(NxWheelContactData &): the shape the wheel stands on, 0 in the air.
std::uint32_t get_contact(NxCall &call) {
  const NxWheelContact &contact = wheel_of(call).contact;
  if (contact.other == nullptr) {
    return 0;
  }
  const std::uint32_t out = call.arg(0);
  const GuestValues &guest = call.guest;
  guest.put_vec3(out + abi::NxWheelContactData_point, contact.point);
  guest.put_vec3(out + abi::NxWheelContactData_normal, contact.normal);
  guest.put_vec3(out + abi::NxWheelContactData_longitudinal, contact.longitudinal);
  guest.put_vec3(out + abi::NxWheelContactData_lateral, contact.lateral);
  guest.put_real(out + abi::NxWheelContactData_force, contact.force);
  guest.put_real(out + abi::NxWheelContactData_longitudinalSlip, contact.longitudinal_slip);
  guest.put_real(out + abi::NxWheelContactData_lateralSlip, contact.lateral_slip);
  guest.put_real(out + abi::NxWheelContactData_longitudinalImpulse, contact.longitudinal_impulse);
  guest.put_real(out + abi::NxWheelContactData_lateralImpulse, contact.lateral_impulse);
  guest.put_half(out + abi::NxWheelContactData_material, contact.material);
  guest.put_real(out + abi::NxWheelContactData_distance, contact.distance);
  return contact.other->address;
}

NxTire tire_at(const GuestValues &guest, std::uint32_t desc) {
  return {.extremum_slip = guest.real(desc + abi::NxTireFunctionDesc_extremumSlip),
          .extremum_value = guest.real(desc + abi::NxTireFunctionDesc_extremumValue),
          .asymptote_slip = guest.real(desc + abi::NxTireFunctionDesc_asymptoteSlip),
          .asymptote_value = guest.real(desc + abi::NxTireFunctionDesc_asymptoteValue),
          .stiffness = guest.real(desc + abi::NxTireFunctionDesc_stiffnessFactor)};
}

} // namespace

std::unique_ptr<NxWheel> wheel_from(const GuestValues &guest, std::uint32_t desc) {
  auto made = std::make_unique<NxWheel>();
  NxWheel &wheel = *made;
  const JPH::Vec3 suspension = guest.vec3(desc + abi::NxWheelShapeDesc_suspension);
  wheel.travel = guest.real(desc + abi::NxWheelShapeDesc_suspensionTravel);
  wheel.spring = suspension.GetX();
  wheel.damper = suspension.GetY();
  wheel.target = suspension.GetZ();
  wheel.tire_vtable = guest.word(desc + abi::NxWheelShapeDesc_longitudinalTire);
  wheel.longitudinal = tire_at(guest, desc + abi::NxWheelShapeDesc_longitudinalTire);
  wheel.lateral = tire_at(guest, desc + abi::NxWheelShapeDesc_lateralTire);
  wheel.inverse_mass = guest.real(desc + abi::NxWheelShapeDesc_inverseWheelMass);
  wheel.flags = guest.word(desc + abi::NxWheelShapeDesc_wheelFlags);
  wheel.motor = guest.real(desc + abi::NxWheelShapeDesc_motorTorque);
  wheel.brake = guest.real(desc + abi::NxWheelShapeDesc_brakeTorque);
  wheel.steer = guest.real(desc + abi::NxWheelShapeDesc_steerAngle);
  lucent::debug(
      "physics",
      "a wheel: radius {} travel {} spring {} damper {} target {}, mass {}, flags {:#x}, along {} {} {} {} x {}, "
      "across {} {} {} {} x {}",
      guest.real(desc + abi::NxWheelShapeDesc_radius),
      wheel.travel,
      wheel.spring,
      wheel.damper,
      wheel.target,
      1 / wheel.inverse_mass,
      wheel.flags,
      wheel.longitudinal.extremum_slip,
      wheel.longitudinal.extremum_value,
      wheel.longitudinal.asymptote_slip,
      wheel.longitudinal.asymptote_value,
      wheel.longitudinal.stiffness,
      wheel.lateral.extremum_slip,
      wheel.lateral.extremum_value,
      wheel.lateral.asymptote_slip,
      wheel.lateral.asymptote_value,
      wheel.lateral.stiffness);
  return made;
}

std::vector<NxSlot> wheel_slots() {
  return {
      slot<set_radius>(abi::NxWheelShape_vt_setRadius, "setRadius", 1),
      slot<get_radius>(abi::NxWheelShape_vt_getRadius, "getRadius"),
      slot<set_real<&NxWheel::travel>>(abi::NxWheelShape_vt_setSuspensionTravel, "setSuspensionTravel", 1),
      slot<get_real<&NxWheel::travel>>(abi::NxWheelShape_vt_getSuspensionTravel, "getSuspensionTravel"),
      slot<set_suspension>(abi::NxWheelShape_vt_setSuspension, "setSuspension", 3),
      slot<get_suspension>(abi::NxWheelShape_vt_getSuspension, "getSuspension", 1),
      slot<set_tire<&NxWheel::longitudinal>>(abi::NxWheelShape_vt_setLongitudinalTire, "setLongitudinalTire", 6),
      slot<get_tire<&NxWheel::longitudinal>>(abi::NxWheelShape_vt_getLongitudinalTire, "getLongitudinalTire", 1),
      slot<set_tire<&NxWheel::lateral>>(abi::NxWheelShape_vt_setLateralTire, "setLateralTire", 6),
      slot<get_tire<&NxWheel::lateral>>(abi::NxWheelShape_vt_getLateralTire, "getLateralTire", 1),
      slot<set_real<&NxWheel::inverse_mass>>(abi::NxWheelShape_vt_setInverseWheelMass, "setInverseWheelMass", 1),
      slot<get_real<&NxWheel::inverse_mass>>(abi::NxWheelShape_vt_getInverseWheelMass, "getInverseWheelMass"),
      slot<set_word<&NxWheel::flags>>(abi::NxWheelShape_vt_setWheelFlags, "setWheelFlags", 1),
      slot<get_word<&NxWheel::flags>>(abi::NxWheelShape_vt_getWheelFlags, "getWheelFlags"),
      slot<set_motor>(abi::NxWheelShape_vt_setMotorTorque, "setMotorTorque", 1),
      slot<get_real<&NxWheel::motor>>(abi::NxWheelShape_vt_getMotorTorque, "getMotorTorque"),
      slot<set_real<&NxWheel::brake>>(abi::NxWheelShape_vt_setBrakeTorque, "setBrakeTorque", 1),
      slot<get_real<&NxWheel::brake>>(abi::NxWheelShape_vt_getBrakeTorque, "getBrakeTorque"),
      slot<set_real<&NxWheel::steer>>(abi::NxWheelShape_vt_setSteerAngle, "setSteerAngle", 1),
      slot<get_real<&NxWheel::steer>>(abi::NxWheelShape_vt_getSteerAngle, "getSteerAngle"),
      slot<set_axle_speed>(abi::NxWheelShape_vt_setAxleSpeed, "setAxleSpeed", 1),
      slot<get_real<&NxWheel::axle_speed>>(abi::NxWheelShape_vt_getAxleSpeed, "getAxleSpeed"),
      slot<get_contact>(abi::NxWheelShape_vt_getContact, "getContact", 1),
      slot<set_contact_modify>(abi::NxWheelShape_vt_setUserWheelContactModify, "setUserWheelContactModify", 1),
      slot<get_word<&NxWheel::contact_modify>>(abi::NxWheelShape_vt_getUserWheelContactModify,
                                               "getUserWheelContactModify"),
  };
}

} // namespace bl2::physics
