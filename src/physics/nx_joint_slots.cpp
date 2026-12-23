#include "physics/nx_contacts.hpp"
#include "physics/nx_interfaces.hpp"

#include <Jolt/Physics/Constraints/SixDOFConstraint.h>

#include <span>

namespace bl2::physics {

void read_joint(const NxCall &call, NxJoint &joint, std::uint32_t desc) {
  const GuestValues &guest = call.guest;
  for (std::uint32_t side = 0; side < 2; ++side) {
    joint.actors.at(side) = call.module.object_or_null<NxActor>(guest.word(desc + abi::NxJointDesc_actors + side * 4));
    const JPH::Vec3 axis = guest.vec3(desc + abi::NxJointDesc_localAxes + side * 12).NormalizedOr(JPH::Vec3::sAxisX());
    const JPH::Vec3 given = guest.vec3(desc + abi::NxJointDesc_localNormals + side * 12);
    const JPH::Vec3 normal = (given - axis * axis.Dot(given)).NormalizedOr(axis.GetNormalizedPerpendicular());
    const JPH::Mat44 frame(
        JPH::Vec4(axis, 0), JPH::Vec4(normal, 0), JPH::Vec4(axis.Cross(normal), 0), JPH::Vec4(0, 0, 0, 1));
    joint.frames.at(side) = {frame.GetQuaternion().Normalized(),
                             guest.vec3(desc + abi::NxJointDesc_localAnchors + side * 12)};
  }
  joint.max_force = guest.real(desc + abi::NxJointDesc_maxForce);
  joint.max_torque = guest.real(desc + abi::NxJointDesc_maxTorque);
  joint.name = guest.word(desc + abi::NxJointDesc_name);
  joint.flags = guest.word(desc + abi::NxJointDesc_jointFlags);
  if (joint.type != nx::JointType::kD6) {
    return;
  }
  joint.desc.resize(abi::NxD6JointDesc_size);
  guest.bytes(desc, joint.desc);
  const auto motion = [&](std::uint32_t field) {
    return static_cast<nx::Motion>(guest.word(desc + field));
  };
  const auto limit = [&](std::uint32_t field) {
    return D6Limit{guest.real(desc + field),
                   guest.real(desc + field + 4),
                   guest.real(desc + field + 8),
                   guest.real(desc + field + 12)};
  };
  const auto drive = [&](std::uint32_t field) {
    return D6Drive{guest.word(desc + field),
                   guest.real(desc + field + 4),
                   guest.real(desc + field + 8),
                   guest.real(desc + field + 12)};
  };
  for (std::uint32_t axis = 0; axis < 3; ++axis) {
    joint.linear.at(axis) = motion(abi::NxD6JointDesc_linearMotion + axis * 4);
    joint.linear_drive.at(axis) = drive(abi::NxD6JointDesc_linearDrive + axis * 16);
  }
  joint.swing1 = motion(abi::NxD6JointDesc_swing1Motion);
  joint.swing2 = motion(abi::NxD6JointDesc_swing2Motion);
  joint.twist = motion(abi::NxD6JointDesc_twistMotion);
  joint.linear_limit = limit(abi::NxD6JointDesc_linearLimit);
  joint.swing1_limit = limit(abi::NxD6JointDesc_swing1Limit);
  joint.swing2_limit = limit(abi::NxD6JointDesc_swing2Limit);
  joint.twist_low = limit(abi::NxD6JointDesc_twistLow);
  joint.twist_high = limit(abi::NxD6JointDesc_twistHigh);
  joint.swing_drive = drive(abi::NxD6JointDesc_swingDrive);
  joint.twist_drive = drive(abi::NxD6JointDesc_twistDrive);
  joint.slerp_drive = drive(abi::NxD6JointDesc_slerpDrive);
  joint.drive_position = guest.vec3(desc + abi::NxD6JointDesc_drivePosition);
  joint.drive_orientation = guest.quat(desc + abi::NxD6JointDesc_driveOrientation);
  joint.drive_linear_velocity = guest.vec3(desc + abi::NxD6JointDesc_driveLinearVelocity);
  joint.drive_angular_velocity = guest.vec3(desc + abi::NxD6JointDesc_driveAngularVelocity);
  joint.d6_flags = guest.word(desc + abi::NxD6JointDesc_flags);
}

namespace {

// NxJointState.
constexpr std::uint32_t kSimulating = 1;
constexpr std::uint32_t kBroken = 2;

void get_actors(NxCall &call) {
  const auto &joint = call.self<NxJoint>();
  for (unsigned side = 0; side < 2; ++side) {
    const NxActor *actor = joint.actors.at(side);
    call.guest.put_word(call.arg(side), actor == nullptr ? 0 : actor->address);
  }
}
// The joint's frame in the world, from its first actor.
Pose global_frame(const NxJoint &joint) {
  const NxActor *actor = joint.actors[0];
  return actor == nullptr ? joint.frames[0] : actor->pose() * joint.frames[0];
}
std::uint32_t get_anchor(NxCall &call) {
  return call.give(global_frame(call.self<NxJoint>()).position);
}
std::uint32_t get_axis(NxCall &call) {
  return call.give(global_frame(call.self<NxJoint>()).rotation.RotateAxisX());
}
std::uint32_t get_state(NxCall &call) {
  return call.self<NxJoint>().broken ? kBroken : kSimulating;
}
void set_breakable(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  joint.max_force = call.real(0);
  joint.max_torque = call.real(1);
}
void get_breakable(NxCall &call) {
  const auto &joint = call.self<NxJoint>();
  call.guest.put_real(call.arg(0), joint.max_force);
  call.guest.put_real(call.arg(1), joint.max_torque);
}
std::uint32_t get_type(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxJoint>().type);
}
std::uint32_t is(NxCall &call) {
  const auto &joint = call.self<NxJoint>();
  return static_cast<std::uint32_t>(joint.type) == call.arg(0) ? joint.address : 0;
}
void set_name(NxCall &call) {
  call.self<NxJoint>().name = call.arg(0);
}
std::uint32_t get_name(NxCall &call) {
  return call.self<NxJoint>().name;
}
std::uint32_t scene_of(NxCall &call) {
  return call.self<NxJoint>().world->address;
}

// --- D6

void load_desc(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  const std::array<NxActor *, 2> actors = joint.actors;
  read_joint(call, joint, call.arg(0));
  if (joint.actors != actors) {
    throw std::runtime_error("the game moved a PhysX joint to other actors");
  }
  joint.broken = false;
  joint.world->refresh(joint);
}
// The game does this to switch a joint's drives on or off: it changes what it gets and loads it back.
void save_desc(NxCall &call) {
  const auto &joint = call.self<NxJoint>();
  const std::uint32_t desc = call.arg(0);
  // The first word is the descriptor's own vtable.
  call.guest.put_bytes(desc + abi::NxJointDesc_type, std::span(joint.desc).subspan(abi::NxJointDesc_type));
  // What has setters of its own.
  call.guest.put_real(desc + abi::NxJointDesc_maxForce, joint.max_force);
  call.guest.put_real(desc + abi::NxJointDesc_maxTorque, joint.max_torque);
  call.guest.put_word(desc + abi::NxJointDesc_name, joint.name);
  call.guest.put_vec3(desc + abi::NxD6JointDesc_drivePosition, joint.drive_position);
  call.guest.put_quat(desc + abi::NxD6JointDesc_driveOrientation, joint.drive_orientation);
  call.guest.put_vec3(desc + abi::NxD6JointDesc_driveLinearVelocity, joint.drive_linear_velocity);
  call.guest.put_vec3(desc + abi::NxD6JointDesc_driveAngularVelocity, joint.drive_angular_velocity);
}
JPH::SixDOFConstraint *six_axes(const NxJoint &joint) {
  return static_cast<JPH::SixDOFConstraint *>(joint.constraint.GetPtr());
}
void woken(const NxJoint &joint) {
  for (NxActor *actor : joint.actors) {
    if (actor != nullptr) {
      joint.world->wake(*actor);
    }
  }
}
void set_drive_position(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  joint.drive_position = call.guest.vec3(call.arg(0));
  if (auto *six = six_axes(joint)) {
    six->SetTargetPositionCS(joint.drive_position);
    woken(joint);
  }
}
void set_drive_orientation(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  joint.drive_orientation = call.guest.quat(call.arg(0));
  if (auto *six = six_axes(joint)) {
    six->SetTargetOrientationCS(joint.drive_orientation);
    woken(joint);
  }
}
void set_drive_linear_velocity(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  joint.drive_linear_velocity = call.guest.vec3(call.arg(0));
  if (auto *six = six_axes(joint)) {
    six->SetTargetVelocityCS(joint.drive_linear_velocity);
  }
}
void set_drive_angular_velocity(NxCall &call) {
  auto &joint = call.self<NxJoint>();
  joint.drive_angular_velocity = call.guest.vec3(call.arg(0));
  if (auto *six = six_axes(joint)) {
    six->SetTargetAngularVelocityCS(joint.drive_angular_velocity);
  }
}

} // namespace

std::vector<NxSlot> joint_slots() {
  return {
      slot<get_actors>(abi::NxJoint_vt_getActors, "getActors", 2),
      slot<get_anchor>(abi::NxJoint_vt_getGlobalAnchor, "getGlobalAnchor", 1),
      slot<get_axis>(abi::NxJoint_vt_getGlobalAxis, "getGlobalAxis", 1),
      slot<get_state>(abi::NxJoint_vt_getState, "getState"),
      slot<set_breakable>(abi::NxJoint_vt_setBreakable, "setBreakable", 2),
      slot<get_breakable>(abi::NxJoint_vt_getBreakable, "getBreakable", 2),
      slot<get_type>(abi::NxJoint_vt_getType, "getType"),
      slot<is>(abi::NxJoint_vt_is, "is", 1),
      slot<set_name>(abi::NxJoint_vt_setName, "setName", 1),
      slot<get_name>(abi::NxJoint_vt_getName, "getName"),
      slot<scene_of>(abi::NxJoint_vt_getScene, "getScene"),
  };
}

std::vector<NxSlot> d6_slots() {
  return {
      slot<load_desc>(abi::NxD6Joint_vt_loadFromDesc, "loadFromDesc", 1),
      slot<save_desc>(abi::NxD6Joint_vt_saveToDesc, "saveToDesc", 1),
      slot<set_drive_position>(abi::NxD6Joint_vt_setDrivePosition, "setDrivePosition", 1),
      slot<set_drive_orientation>(abi::NxD6Joint_vt_setDriveOrientation, "setDriveOrientation", 1),
      slot<set_drive_linear_velocity>(abi::NxD6Joint_vt_setDriveLinearVelocity, "setDriveLinearVelocity", 1),
      slot<set_drive_angular_velocity>(abi::NxD6Joint_vt_setDriveAngularVelocity, "setDriveAngularVelocity", 1),
  };
}

} // namespace bl2::physics
