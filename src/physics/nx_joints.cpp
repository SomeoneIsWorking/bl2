#include "physics/nx_world.hpp"

#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/PulleyConstraint.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>

#include <lucent/log.h>

#include <algorithm>
#include <cfloat>
#include <utility>

namespace bl2::physics {
namespace {

using JPH::SixDOFConstraintSettings;
using Axis = SixDOFConstraintSettings::EAxis;

// The body a joint holds on one side: the world when the game named no actor.
JPH::Body &body_of(const NxActor *actor) {
  return actor != nullptr && actor->body != nullptr ? *actor->body : JPH::Body::sFixedToWorld;
}

// Jolt measures a constraint's frame from the centre of mass, along the body's own axes.
Pose from_mass(const NxActor *actor, const Pose &frame) {
  if (actor == nullptr || actor->body == nullptr) {
    return frame;
  }
  return {frame.rotation, frame.position - actor->body->GetShape()->GetCenterOfMass()};
}

void limit(SixDOFConstraintSettings &settings, Axis axis, nx::Motion motion, float low, float high) {
  switch (motion) {
  case nx::Motion::kLocked:
    settings.MakeFixedAxis(axis);
    break;
  case nx::Motion::kLimited:
    settings.SetLimitedAxis(axis, low, high);
    break;
  case nx::Motion::kFree:
    settings.MakeFreeAxis(axis);
    break;
  }
}

JPH::MotorSettings motor(const D6Drive &drive) {
  const float most = drive.force_limit > 0 ? drive.force_limit : FLT_MAX;
  return {JPH::ESpringMode::StiffnessAndDamping, drive.spring, drive.damping, most, most};
}

JPH::EMotorState motor_state(const D6Drive &drive) {
  if ((drive.type & nx::kDrivePositionType) != 0 && (drive.spring > 0 || drive.damping > 0)) {
    return JPH::EMotorState::Position;
  }
  if ((drive.type & nx::kDriveVelocityType) != 0 && drive.damping > 0) {
    return JPH::EMotorState::Velocity;
  }
  return JPH::EMotorState::Off;
}

JPH::Ref<JPH::TwoBodyConstraint> six_axes(const NxJoint &joint, const std::array<Pose, 2> &frames) {
  SixDOFConstraintSettings settings;
  settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
  settings.mPosition1 = JPH::RVec3(frames[0].position);
  settings.mAxisX1 = frames[0].rotation.RotateAxisX();
  settings.mAxisY1 = frames[0].rotation.RotateAxisY();
  settings.mPosition2 = JPH::RVec3(frames[1].position);
  settings.mAxisX2 = frames[1].rotation.RotateAxisX();
  settings.mAxisY2 = frames[1].rotation.RotateAxisY();
  settings.mSwingType = JPH::ESwingType::Cone;
  for (int axis = 0; axis < 3; ++axis) {
    const float reach = joint.linear_limit.value;
    limit(settings, static_cast<Axis>(axis), joint.linear.at(axis), -reach, reach);
    if (joint.linear.at(axis) == nx::Motion::kLimited && joint.linear_limit.spring > 0) {
      settings.mLimitsSpringSettings[axis] = {
          JPH::ESpringMode::StiffnessAndDamping, joint.linear_limit.spring, joint.linear_limit.damping};
    }
  }
  const auto inside = [](float angle) {
    return std::clamp(angle, 0.0f, JPH::JPH_PI);
  };
  limit(settings,
        Axis::RotationX,
        joint.twist,
        std::clamp(joint.twist_low.value, -JPH::JPH_PI, 0.0f),
        inside(joint.twist_high.value));
  limit(settings, Axis::RotationY, joint.swing1, -inside(joint.swing1_limit.value), inside(joint.swing1_limit.value));
  limit(settings, Axis::RotationZ, joint.swing2, -inside(joint.swing2_limit.value), inside(joint.swing2_limit.value));

  const bool slerp = (joint.d6_flags & nx::kD6SlerpDrive) != 0;
  const std::array<const D6Drive *, 6> drives{&joint.linear_drive[0],
                                              &joint.linear_drive[1],
                                              &joint.linear_drive[2],
                                              slerp ? &joint.slerp_drive : &joint.twist_drive,
                                              slerp ? &joint.slerp_drive : &joint.swing_drive,
                                              slerp ? &joint.slerp_drive : &joint.swing_drive};
  for (std::size_t axis = 0; axis < drives.size(); ++axis) {
    settings.mMotorSettings[axis] = motor(*drives.at(axis));
  }
  auto *made =
      static_cast<JPH::SixDOFConstraint *>(settings.Create(body_of(joint.actors[0]), body_of(joint.actors[1])));
  for (std::size_t axis = 0; axis < drives.size(); ++axis) {
    if (!settings.IsFixedAxis(static_cast<Axis>(axis))) {
      made->SetMotorState(static_cast<Axis>(axis), motor_state(*drives.at(axis)));
    }
  }
  made->SetTargetPositionCS(joint.drive_position);
  made->SetTargetVelocityCS(joint.drive_linear_velocity);
  made->SetTargetOrientationCS(joint.drive_orientation);
  made->SetTargetAngularVelocityCS(joint.drive_angular_velocity);
  return made;
}

template <class Settings> JPH::Ref<JPH::TwoBodyConstraint> pointed(const NxJoint &joint, const Settings &settings) {
  return settings.Create(body_of(joint.actors[0]), body_of(joint.actors[1]));
}

// The constraint's impulses in its last step, linear and angular.
std::pair<float, float> effort(const JPH::TwoBodyConstraint &constraint) {
  switch (constraint.GetSubType()) {
  case JPH::EConstraintSubType::SixDOF: {
    const auto &six = static_cast<const JPH::SixDOFConstraint &>(constraint);
    return {six.GetTotalLambdaPosition().Length(), six.GetTotalLambdaRotation().Length()};
  }
  case JPH::EConstraintSubType::Fixed: {
    const auto &fixed = static_cast<const JPH::FixedConstraint &>(constraint);
    return {fixed.GetTotalLambdaPosition().Length(), fixed.GetTotalLambdaRotation().Length()};
  }
  case JPH::EConstraintSubType::Point:
    return {static_cast<const JPH::PointConstraint &>(constraint).GetTotalLambdaPosition().Length(), 0.0f};
  default:
    return {0.0f, 0.0f};
  }
}

} // namespace

void NxWorld::refresh(NxJoint &joint) {
  if (joint.constraint != nullptr) {
    remove(joint);
  }
  joint.world = this;
  joints.push_back(&joint);
  const std::array<Pose, 2> frames{from_mass(joint.actors[0], joint.frames[0]),
                                   from_mass(joint.actors[1], joint.frames[1])};
  const auto points = [&](auto settings) {
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPoint1 = JPH::RVec3(frames[0].position);
    settings.mPoint2 = JPH::RVec3(frames[1].position);
    return settings;
  };
  switch (joint.type) {
  case nx::JointType::kD6:
    joint.constraint = six_axes(joint, frames);
    break;
  case nx::JointType::kSpherical:
    joint.constraint = pointed(joint, points(JPH::PointConstraintSettings{}));
    break;
  case nx::JointType::kFixed: {
    JPH::FixedConstraintSettings settings = points(JPH::FixedConstraintSettings{});
    settings.mAxisX1 = frames[0].rotation.RotateAxisX();
    settings.mAxisY1 = frames[0].rotation.RotateAxisY();
    settings.mAxisX2 = frames[1].rotation.RotateAxisX();
    settings.mAxisY2 = frames[1].rotation.RotateAxisY();
    joint.constraint = pointed(joint, settings);
    break;
  }
  case nx::JointType::kRevolute: {
    JPH::HingeConstraintSettings settings = points(JPH::HingeConstraintSettings{});
    settings.mHingeAxis1 = frames[0].rotation.RotateAxisX();
    settings.mNormalAxis1 = frames[0].rotation.RotateAxisY();
    settings.mHingeAxis2 = frames[1].rotation.RotateAxisX();
    settings.mNormalAxis2 = frames[1].rotation.RotateAxisY();
    joint.constraint = pointed(joint, settings);
    break;
  }
  default:
    lucent::warn("physics", "a joint of type {} holds nothing yet", static_cast<std::uint32_t>(joint.type));
    return;
  }
  system_.AddConstraint(joint.constraint);
  for (NxActor *actor : joint.actors) {
    if (actor != nullptr) {
      ++actor->joints;
    }
  }
  if ((joint.flags & nx::kJointCollides) == 0 && joint.actors[0] != nullptr && joint.actors[1] != nullptr) {
    ++jointed_[ordered(joint.actors[0]->address, joint.actors[1]->address)];
  }
}

void NxWorld::remove(NxJoint &joint) {
  std::erase(joints, &joint);
  std::erase_if(broken_, [&](const auto &entry) {
    return entry.first == &joint;
  });
  if (joint.constraint == nullptr) {
    return;
  }
  system_.RemoveConstraint(joint.constraint);
  joint.constraint = nullptr;
  for (NxActor *actor : joint.actors) {
    if (actor != nullptr) {
      --actor->joints;
    }
  }
  if (joint.actors[0] != nullptr && joint.actors[1] != nullptr) {
    const auto apart = jointed_.find(ordered(joint.actors[0]->address, joint.actors[1]->address));
    if (apart != jointed_.end() && (joint.flags & nx::kJointCollides) == 0 && --apart->second == 0) {
      jointed_.erase(apart);
    }
  }
}

void NxWorld::find_broken_joints(float step) {
  std::vector<std::pair<NxJoint *, float>> broken;
  for (NxJoint *joint : joints) {
    if (joint->constraint == nullptr || (joint->max_force >= FLT_MAX && joint->max_torque >= FLT_MAX)) {
      continue;
    }
    const auto [linear, angular] = effort(*joint->constraint);
    if (linear > joint->max_force * step || angular > joint->max_torque * step) {
      broken.emplace_back(joint, std::max(linear, angular));
    }
  }
  for (const auto &[joint, impulse] : broken) {
    remove(*joint);
    joints.push_back(joint);
    joint->broken = true;
  }
  broken_.insert(broken_.end(), broken.begin(), broken.end());
}

std::vector<std::pair<NxJoint *, float>> NxWorld::take_broken() {
  return std::exchange(broken_, {});
}

} // namespace bl2::physics
