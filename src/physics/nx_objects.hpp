#pragma once

#include "physics/guest_values.hpp"
#include "physics/nx_abi.hpp"
#include "physics/nx_wheels.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace bl2::physics {

class NxWorld;
struct NxActor;

// One object the game holds through the Nx API. The game sees `address`: a guest block of the interface's
// vtable, two words of the game's own (user data first) and the object's index in the host's table.
struct NxObject {
  NxObject() = default;
  NxObject(const NxObject &) = delete;
  NxObject &operator=(const NxObject &) = delete;
  NxObject(NxObject &&) = delete;
  NxObject &operator=(NxObject &&) = delete;
  virtual ~NxObject() = default;

  std::uint32_t address = 0;
  std::uint32_t name = 0; // guest string, the game's own
  NxWorld *world = nullptr;
};

struct NxMaterial final : NxObject {
  std::uint16_t index = 0;
  float dynamic_friction = 0;
  float static_friction = 0;
  float restitution = 0;
  std::uint32_t flags = 0;
  nx::Combine friction_combine = nx::Combine::kAverage;
  nx::Combine restitution_combine = nx::Combine::kAverage;
};

// A scene partition with its own time step. Its dynamic bodies meet the scene's static ones and each
// other, not the scene's other dynamic bodies; here all step together.
struct NxCompartment final : NxObject {
  std::uint32_t type = 0;
};

using GroupsMask = std::array<std::uint32_t, 4>;

struct NxShape final : NxObject {
  NxActor *actor = nullptr;
  nx::ShapeType type = nx::ShapeType::kBox;
  std::uint32_t flags = 0;
  std::uint16_t group = 0;
  std::uint16_t material = 0;
  std::uint32_t ccd_skeleton = 0;
  float density = 1;
  float mass = 0;
  float skin_width = -1;
  GroupsMask mask{};
  Pose local;
  // The guest mesh or height field this shape keeps a reference to; 0 for the others.
  std::uint32_t mesh = 0;
  // A box's half extents; a sphere's, capsule's or wheel's radius, in x; a plane's normal; a height field's
  // height, row and column scales.
  JPH::Vec3 size = JPH::Vec3::sZero();
  float height = 0;                // a capsule's, between its spheres' centres; a plane's distance
  std::uint16_t material_bits = 0; // of a height field: the high bits of its samples' material indices
  std::uint16_t hole_material = 0; // of a height field
  // Without the local pose; null for a shape that takes no part in collision (a wheel).
  JPH::RefConst<JPH::Shape> geometry;
  std::unique_ptr<NxWheel> wheel; // of a wheel only
};

struct NxActor final : NxObject {
  JPH::Body *body = nullptr;
  std::vector<NxShape *> shapes;
  std::uint32_t shape_array = 0; // guest array getShapes() returns
  bool dynamic = false;
  bool has_wheels = false;
  bool in_scene = false;
  std::uint32_t flags = 0;
  std::uint32_t body_flags = 0;
  std::uint16_t group = 0;
  std::uint16_t dominance_group = 0;
  std::uint16_t force_field_material = 0;
  std::uint32_t contact_report_flags = 0;
  float density = 0;
  float contact_threshold = 0;
  float ccd_threshold = 0;
  float sleep_linear = 0;
  float sleep_angular = 0;
  float sleep_energy = 0;
  float sleep_damping = 0;
  float max_angular_velocity = 7;
  std::uint32_t solver_iterations = 4;
  NxCompartment *compartment = nullptr;
  std::uint32_t joints = 0;

  // The shapes as one, before any centre of mass of the game's own.
  JPH::RefConst<JPH::Shape> geometry;
  // The mass frame in the actor's: principal inertia about `mass_pose`.
  Pose mass_pose;
  float mass = 1;
  JPH::Vec3 inertia = JPH::Vec3::sReplicate(1);

  // moveGlobalPose since the last step.
  bool has_target = false;
  Pose target;
  bool was_awake = false; // after the last step
  float still_for = 0;    // seconds the body has moved less than its sleep limits
  // The last step moved the body to a target, so it still has the velocity that took it there.
  bool moving = false;

  [[nodiscard]] Pose pose() const {
    return {body->GetRotation(), JPH::Vec3(body->GetPosition())};
  }
  [[nodiscard]] bool frozen() const {
    return (body_flags & nx::kBodyFrozen) == nx::kBodyFrozen;
  }
  // Moving less than the limits PhysX lets the body fall asleep under.
  [[nodiscard]] bool still() const;
  // Moved by the game only.
  [[nodiscard]] bool kinematic() const {
    return dynamic && ((body_flags & nx::kBodyKinematic) != 0 || frozen());
  }
};

struct D6Limit {
  float value = 0;
  float restitution = 0;
  float spring = 0;
  float damping = 0;
};

struct D6Drive {
  std::uint32_t type = 0;
  float spring = 0;
  float damping = 0;
  float force_limit = 0;
};

struct NxJoint final : NxObject {
  nx::JointType type = nx::JointType::kD6;
  std::array<NxActor *, 2> actors{};
  std::uint32_t flags = 0;
  float max_force = 0;
  float max_torque = 0;
  bool broken = false;
  // Of a D6 joint: its descriptor as the game last gave it, for saveToDesc.
  std::vector<std::uint8_t> desc;
  // Each actor's joint frame: x the joint's axis, y its normal.
  std::array<Pose, 2> frames;
  std::array<nx::Motion, 3> linear{};
  nx::Motion swing1 = nx::Motion::kLocked;
  nx::Motion swing2 = nx::Motion::kLocked;
  nx::Motion twist = nx::Motion::kLocked;
  D6Limit linear_limit;
  D6Limit swing1_limit;
  D6Limit swing2_limit;
  D6Limit twist_low;
  D6Limit twist_high;
  std::array<D6Drive, 3> linear_drive;
  D6Drive swing_drive;
  D6Drive twist_drive;
  D6Drive slerp_drive;
  std::uint32_t d6_flags = 0;
  JPH::Vec3 drive_position = JPH::Vec3::sZero();
  JPH::Quat drive_orientation = JPH::Quat::sIdentity();
  JPH::Vec3 drive_linear_velocity = JPH::Vec3::sZero();
  JPH::Vec3 drive_angular_velocity = JPH::Vec3::sZero();
  JPH::Ref<JPH::TwoBodyConstraint> constraint;
};

} // namespace bl2::physics
