#include "physics/nx_interfaces.hpp"

#include <algorithm>

namespace bl2::physics {
namespace {

JPH::BodyInterface &bodies(const NxActor &actor) {
  return actor.world->bodies();
}
// Forces and velocities reach only bodies the solver moves.
bool simulated(const NxActor &actor) {
  return actor.dynamic && actor.body->IsDynamic();
}
JPH::MotionProperties &motion(const NxActor &actor) {
  if (!actor.dynamic) {
    throw std::runtime_error("the game asked a static PhysX actor for its motion");
  }
  return *actor.body->GetMotionPropertiesUnchecked();
}

// --- mass

void set_mass_pose(NxActor &actor, const Pose &pose) {
  actor.mass_pose = pose;
  actor.world->refresh_mass(actor);
}
void set_local_mass_pose(NxCall &call) {
  set_mass_pose(call.self<NxActor>(), call.guest.pose(call.arg(0)));
}
void set_local_mass_position(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_mass_pose(actor, {actor.mass_pose.rotation, call.guest.vec3(call.arg(0))});
}
void set_local_mass_orientation(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_mass_pose(actor, {call.guest.rotation(call.arg(0)), actor.mass_pose.position});
}
void set_global_mass_pose(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_mass_pose(actor, actor.pose().inverse() * call.guest.pose(call.arg(0)));
}
void set_global_mass_position(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_mass_pose(actor, {actor.mass_pose.rotation, actor.pose().inverse().apply(call.guest.vec3(call.arg(0)))});
}
void set_global_mass_orientation(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_mass_pose(actor,
                {actor.pose().rotation.Conjugated() * call.guest.rotation(call.arg(0)), actor.mass_pose.position});
}
Pose global_mass(const NxActor &actor) {
  return actor.pose() * actor.mass_pose;
}
std::uint32_t get_local_mass_pose(NxCall &call) {
  return call.give(call.self<NxActor>().mass_pose);
}
std::uint32_t get_local_mass_position(NxCall &call) {
  return call.give(call.self<NxActor>().mass_pose.position);
}
std::uint32_t get_local_mass_orientation(NxCall &call) {
  return call.give_rotation(call.self<NxActor>().mass_pose.rotation);
}
std::uint32_t get_global_mass_pose(NxCall &call) {
  return call.give(global_mass(call.self<NxActor>()));
}
std::uint32_t get_global_mass_position(NxCall &call) {
  return call.give(global_mass(call.self<NxActor>()).position);
}
std::uint32_t get_global_mass_orientation(NxCall &call) {
  return call.give_rotation(global_mass(call.self<NxActor>()).rotation);
}
void set_mass(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.mass = call.real(0);
  actor.world->refresh_mass(actor);
}
float get_mass(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  return actor.dynamic ? actor.mass : 0;
}
void set_inertia(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.inertia = call.guest.vec3(call.arg(0));
  actor.world->refresh_mass(actor);
}
std::uint32_t get_inertia(NxCall &call) {
  return call.give(call.self<NxActor>().inertia);
}
std::uint32_t give_tensor(const NxCall &call, JPH::Vec3Arg diagonal) {
  const JPH::Mat44 axes = JPH::Mat44::sRotation(global_mass(call.self<NxActor>()).rotation);
  const JPH::Mat44 tensor = axes * JPH::Mat44::sScale(diagonal) * axes.Transposed3x3();
  for (JPH::uint row = 0; row < 3; ++row) {
    for (JPH::uint column = 0; column < 3; ++column) {
      call.guest.put_real(call.arg(0) + (row * 3 + column) * 4, tensor(row, column));
    }
  }
  return call.arg(0);
}
std::uint32_t get_global_inertia(NxCall &call) {
  return give_tensor(call, call.self<NxActor>().inertia);
}
std::uint32_t get_global_inverse_inertia(NxCall &call) {
  return give_tensor(call, call.self<NxActor>().inertia.Reciprocal());
}
bool update_mass(NxCall &call) {
  auto &actor = call.self<NxActor>();
  if (!NxWorld::mass_from_shapes(actor, {.density = call.real(0), .total = call.real(1)})) {
    return false;
  }
  actor.world->refresh_mass(actor);
  return true;
}

// --- velocity

void set_linear_damping(NxCall &call) {
  motion(call.self<NxActor>()).SetLinearDamping(call.real(0));
}
float get_linear_damping(NxCall &call) {
  return motion(call.self<NxActor>()).GetLinearDamping();
}
void set_angular_damping(NxCall &call) {
  motion(call.self<NxActor>()).SetAngularDamping(call.real(0));
}
float get_angular_damping(NxCall &call) {
  return motion(call.self<NxActor>()).GetAngularDamping();
}
void set_linear(NxActor &actor, JPH::Vec3Arg velocity) {
  if (simulated(actor)) {
    bodies(actor).SetLinearVelocity(actor.body->GetID(), velocity);
  }
}
void set_angular(NxActor &actor, JPH::Vec3Arg velocity) {
  if (simulated(actor)) {
    bodies(actor).SetAngularVelocity(actor.body->GetID(), velocity);
  }
}
JPH::Vec3 linear(const NxActor &actor) {
  return actor.dynamic ? actor.body->GetLinearVelocity() : JPH::Vec3::sZero();
}
JPH::Vec3 angular(const NxActor &actor) {
  return actor.dynamic ? actor.body->GetAngularVelocity() : JPH::Vec3::sZero();
}
// `value` scaled by the body's inertia about its own mass axes.
JPH::Vec3 through_inertia(const NxActor &actor, JPH::Vec3Arg value, JPH::Vec3Arg inertia) {
  const JPH::Quat axes = global_mass(actor).rotation;
  return axes * (inertia * (axes.Conjugated() * value));
}
void set_linear_velocity(NxCall &call) {
  set_linear(call.self<NxActor>(), call.guest.vec3(call.arg(0)));
}
void set_angular_velocity(NxCall &call) {
  set_angular(call.self<NxActor>(), call.guest.vec3(call.arg(0)));
}
std::uint32_t get_linear_velocity(NxCall &call) {
  return call.give(linear(call.self<NxActor>()));
}
std::uint32_t get_angular_velocity(NxCall &call) {
  return call.give(angular(call.self<NxActor>()));
}
void set_max_angular_velocity(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.max_angular_velocity = call.real(0);
  motion(actor).SetMaxAngularVelocity(actor.max_angular_velocity);
}
void set_linear_momentum(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_linear(actor, call.guest.vec3(call.arg(0)) / actor.mass);
}
void set_angular_momentum(NxCall &call) {
  auto &actor = call.self<NxActor>();
  set_angular(actor, through_inertia(actor, call.guest.vec3(call.arg(0)), actor.inertia.Reciprocal()));
}
std::uint32_t get_linear_momentum(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  return call.give(linear(actor) * actor.mass);
}
std::uint32_t get_angular_momentum(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  return call.give(through_inertia(actor, angular(actor), actor.inertia));
}
float kinetic_energy(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  const JPH::Vec3 spin = angular(actor);
  return 0.5f * (actor.mass * linear(actor).LengthSq() + spin.Dot(through_inertia(actor, spin, actor.inertia)));
}
JPH::Vec3 velocity_at(const NxActor &actor, JPH::Vec3Arg point) {
  return actor.dynamic ? actor.body->GetPointVelocity(JPH::RVec3(point)) : JPH::Vec3::sZero();
}
std::uint32_t get_point_velocity(NxCall &call) {
  return call.give(velocity_at(call.self<NxActor>(), call.guest.vec3(call.arg(1))));
}
std::uint32_t get_local_point_velocity(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  return call.give(velocity_at(actor, actor.pose().apply(call.guest.vec3(call.arg(1)))));
}

// --- forces

void push(NxActor &actor, JPH::Vec3Arg force, nx::ForceMode mode) {
  if (!simulated(actor)) {
    return;
  }
  const JPH::BodyID id = actor.body->GetID();
  switch (mode) {
  case nx::ForceMode::kForce:
    bodies(actor).AddForce(id, force);
    break;
  case nx::ForceMode::kAcceleration:
    bodies(actor).AddForce(id, force * actor.mass);
    break;
  case nx::ForceMode::kImpulse:
  case nx::ForceMode::kSmoothImpulse:
    bodies(actor).AddImpulse(id, force);
    break;
  case nx::ForceMode::kVelocityChange:
  case nx::ForceMode::kSmoothVelocityChange:
    bodies(actor).AddLinearVelocity(id, force);
    break;
  }
}
void turn(NxActor &actor, JPH::Vec3Arg torque, nx::ForceMode mode) {
  if (!simulated(actor)) {
    return;
  }
  const JPH::BodyID id = actor.body->GetID();
  switch (mode) {
  case nx::ForceMode::kForce:
    bodies(actor).AddTorque(id, torque);
    break;
  case nx::ForceMode::kAcceleration:
    bodies(actor).AddTorque(id, through_inertia(actor, torque, actor.inertia));
    break;
  case nx::ForceMode::kImpulse:
  case nx::ForceMode::kSmoothImpulse:
    bodies(actor).AddAngularImpulse(id, torque);
    break;
  case nx::ForceMode::kVelocityChange:
  case nx::ForceMode::kSmoothVelocityChange:
    set_angular(actor, angular(actor) + torque);
    break;
  }
}
struct Space {
  bool force_is_local;
  bool point_is_local;
};
// addForceAtPos and its kin: (force, position, mode, wake).
template <Space In> void push_at(NxCall &call) {
  auto &actor = call.self<NxActor>();
  const auto mode = static_cast<nx::ForceMode>(call.arg(2));
  JPH::Vec3 force = call.guest.vec3(call.arg(0));
  JPH::Vec3 point = call.guest.vec3(call.arg(1));
  if (In.force_is_local) {
    force = actor.pose().rotation * force;
  }
  if (In.point_is_local) {
    point = actor.pose().apply(point);
  }
  push(actor, force, mode);
  turn(actor, (point - global_mass(actor).position).Cross(force), mode);
}
template <bool Local> void add_force(NxCall &call) {
  auto &actor = call.self<NxActor>();
  const JPH::Vec3 force = call.guest.vec3(call.arg(0));
  push(actor, Local ? actor.pose().rotation * force : force, static_cast<nx::ForceMode>(call.arg(1)));
}
template <bool Local> void add_torque(NxCall &call) {
  auto &actor = call.self<NxActor>();
  const JPH::Vec3 torque = call.guest.vec3(call.arg(0));
  turn(actor, Local ? actor.pose().rotation * torque : torque, static_cast<nx::ForceMode>(call.arg(1)));
}

// --- sleep

bool is_sleeping(NxCall &call) {
  const auto &actor = call.self<NxActor>();
  return actor.dynamic && !actor.has_target && !actor.body->IsActive();
}
void wake(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->wake(actor);
}
void sleep(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->sleep(actor);
}

// --- flags and tuning

void change_flags(NxActor &actor, std::uint32_t flags) {
  if (actor.body_flags == flags) {
    return;
  }
  const bool held = actor.kinematic();
  actor.body_flags = flags;
  actor.world->refresh_flags(actor);
  if (held && !actor.kinematic()) {
    actor.world->wake(actor);
  }
}
void raise_body_flag(NxCall &call) {
  auto &actor = call.self<NxActor>();
  change_flags(actor, actor.body_flags | call.arg(0));
}
void clear_body_flag(NxCall &call) {
  auto &actor = call.self<NxActor>();
  change_flags(actor, actor.body_flags & ~call.arg(0));
}
bool read_body_flag(NxCall &call) {
  return (call.self<NxActor>().body_flags & call.arg(0)) != 0;
}
void set_solver_iterations(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.solver_iterations = call.arg(0);
  motion(actor).SetNumVelocityStepsOverride(std::min<std::uint32_t>(actor.solver_iterations, 255));
}
std::uint32_t get_solver_iterations(NxCall &call) {
  return call.self<NxActor>().solver_iterations;
}
template <float NxActor::*Field> void set_real(NxCall &call) {
  call.self<NxActor>().*Field = call.real(0);
}
template <float NxActor::*Field> float get_real(NxCall &call) {
  return call.self<NxActor>().*Field;
}

} // namespace

std::vector<NxSlot> actor_body_slots() {
  return {
      slot<set_local_mass_pose>(abi::NxActor_vt_setCMassOffsetLocalPose, "setCMassOffsetLocalPose", 1),
      slot<set_local_mass_position>(abi::NxActor_vt_setCMassOffsetLocalPosition, "setCMassOffsetLocalPosition", 1),
      slot<set_local_mass_orientation>(
          abi::NxActor_vt_setCMassOffsetLocalOrientation, "setCMassOffsetLocalOrientation", 1),
      slot<set_global_mass_pose>(abi::NxActor_vt_setCMassOffsetGlobalPose, "setCMassOffsetGlobalPose", 1),
      slot<set_global_mass_position>(abi::NxActor_vt_setCMassOffsetGlobalPosition, "setCMassOffsetGlobalPosition", 1),
      slot<set_global_mass_orientation>(
          abi::NxActor_vt_setCMassOffsetGlobalOrientation, "setCMassOffsetGlobalOrientation", 1),
      slot<get_local_mass_pose>(abi::NxActor_vt_getCMassLocalPose, "getCMassLocalPose", 1),
      slot<get_local_mass_position>(abi::NxActor_vt_getCMassLocalPosition, "getCMassLocalPosition", 1),
      slot<get_local_mass_orientation>(abi::NxActor_vt_getCMassLocalOrientation, "getCMassLocalOrientation", 1),
      slot<get_global_mass_pose>(abi::NxActor_vt_getCMassGlobalPose, "getCMassGlobalPose", 1),
      slot<get_global_mass_position>(abi::NxActor_vt_getCMassGlobalPosition, "getCMassGlobalPosition", 1),
      slot<get_global_mass_orientation>(abi::NxActor_vt_getCMassGlobalOrientation, "getCMassGlobalOrientation", 1),
      slot<set_mass>(abi::NxActor_vt_setMass, "setMass", 1),
      slot<get_mass>(abi::NxActor_vt_getMass, "getMass"),
      slot<set_inertia>(abi::NxActor_vt_setMassSpaceInertiaTensor, "setMassSpaceInertiaTensor", 1),
      slot<get_inertia>(abi::NxActor_vt_getMassSpaceInertiaTensor, "getMassSpaceInertiaTensor", 1),
      slot<get_global_inertia>(abi::NxActor_vt_getGlobalInertiaTensor, "getGlobalInertiaTensor", 1),
      slot<get_global_inverse_inertia>(
          abi::NxActor_vt_getGlobalInertiaTensorInverse, "getGlobalInertiaTensorInverse", 1),
      slot<update_mass>(abi::NxActor_vt_updateMassFromShapes, "updateMassFromShapes", 2),
      slot<set_linear_damping>(abi::NxActor_vt_setLinearDamping, "setLinearDamping", 1),
      slot<get_linear_damping>(abi::NxActor_vt_getLinearDamping, "getLinearDamping"),
      slot<set_angular_damping>(abi::NxActor_vt_setAngularDamping, "setAngularDamping", 1),
      slot<get_angular_damping>(abi::NxActor_vt_getAngularDamping, "getAngularDamping"),
      slot<set_linear_velocity>(abi::NxActor_vt_setLinearVelocity, "setLinearVelocity", 1),
      slot<set_angular_velocity>(abi::NxActor_vt_setAngularVelocity, "setAngularVelocity", 1),
      slot<get_linear_velocity>(abi::NxActor_vt_getLinearVelocity, "getLinearVelocity", 1),
      slot<get_angular_velocity>(abi::NxActor_vt_getAngularVelocity, "getAngularVelocity", 1),
      slot<set_max_angular_velocity>(abi::NxActor_vt_setMaxAngularVelocity, "setMaxAngularVelocity", 1),
      slot<get_real<&NxActor::max_angular_velocity>>(abi::NxActor_vt_getMaxAngularVelocity, "getMaxAngularVelocity"),
      slot<set_real<&NxActor::ccd_threshold>>(abi::NxActor_vt_setCCDMotionThreshold, "setCCDMotionThreshold", 1),
      slot<get_real<&NxActor::ccd_threshold>>(abi::NxActor_vt_getCCDMotionThreshold, "getCCDMotionThreshold"),
      slot<set_linear_momentum>(abi::NxActor_vt_setLinearMomentum, "setLinearMomentum", 1),
      slot<set_angular_momentum>(abi::NxActor_vt_setAngularMomentum, "setAngularMomentum", 1),
      slot<get_linear_momentum>(abi::NxActor_vt_getLinearMomentum, "getLinearMomentum", 1),
      slot<get_angular_momentum>(abi::NxActor_vt_getAngularMomentum, "getAngularMomentum", 1),
      slot<push_at<Space{false, false}>>(abi::NxActor_vt_addForceAtPos, "addForceAtPos", 4),
      slot<push_at<Space{false, true}>>(abi::NxActor_vt_addForceAtLocalPos, "addForceAtLocalPos", 4),
      slot<push_at<Space{true, false}>>(abi::NxActor_vt_addLocalForceAtPos, "addLocalForceAtPos", 4),
      slot<push_at<Space{true, true}>>(abi::NxActor_vt_addLocalForceAtLocalPos, "addLocalForceAtLocalPos", 4),
      slot<add_force<false>>(abi::NxActor_vt_addForce, "addForce", 3),
      slot<add_force<true>>(abi::NxActor_vt_addLocalForce, "addLocalForce", 3),
      slot<add_torque<false>>(abi::NxActor_vt_addTorque, "addTorque", 3),
      slot<add_torque<true>>(abi::NxActor_vt_addLocalTorque, "addLocalTorque", 3),
      slot<kinetic_energy>(abi::NxActor_vt_computeKineticEnergy, "computeKineticEnergy"),
      slot<get_point_velocity>(abi::NxActor_vt_getPointVelocity, "getPointVelocity", 2),
      slot<get_local_point_velocity>(abi::NxActor_vt_getLocalPointVelocity, "getLocalPointVelocity", 2),
      slot<is_sleeping>(abi::NxActor_vt_isGroupSleeping, "isGroupSleeping"),
      slot<is_sleeping>(abi::NxActor_vt_isSleeping, "isSleeping"),
      slot<get_real<&NxActor::sleep_linear>>(abi::NxActor_vt_getSleepLinearVelocity, "getSleepLinearVelocity"),
      slot<set_real<&NxActor::sleep_linear>>(abi::NxActor_vt_setSleepLinearVelocity, "setSleepLinearVelocity", 1),
      slot<get_real<&NxActor::sleep_angular>>(abi::NxActor_vt_getSleepAngularVelocity, "getSleepAngularVelocity"),
      slot<set_real<&NxActor::sleep_angular>>(abi::NxActor_vt_setSleepAngularVelocity, "setSleepAngularVelocity", 1),
      slot<get_real<&NxActor::sleep_energy>>(abi::NxActor_vt_getSleepEnergyThreshold, "getSleepEnergyThreshold"),
      slot<set_real<&NxActor::sleep_energy>>(abi::NxActor_vt_setSleepEnergyThreshold, "setSleepEnergyThreshold", 1),
      slot<wake>(abi::NxActor_vt_wakeUp, "wakeUp", 1),
      slot<sleep>(abi::NxActor_vt_putToSleep, "putToSleep"),
      slot<raise_body_flag>(abi::NxActor_vt_raiseBodyFlag, "raiseBodyFlag", 1),
      slot<clear_body_flag>(abi::NxActor_vt_clearBodyFlag, "clearBodyFlag", 1),
      slot<read_body_flag>(abi::NxActor_vt_readBodyFlag, "readBodyFlag", 1),
      slot<set_solver_iterations>(abi::NxActor_vt_setSolverIterationCount, "setSolverIterationCount", 1),
      slot<get_solver_iterations>(abi::NxActor_vt_getSolverIterationCount, "getSolverIterationCount"),
      slot<get_real<&NxActor::contact_threshold>>(abi::NxActor_vt_getContactReportThreshold,
                                                  "getContactReportThreshold"),
      slot<set_real<&NxActor::contact_threshold>>(
          abi::NxActor_vt_setContactReportThreshold, "setContactReportThreshold", 1),
  };
}

} // namespace bl2::physics
