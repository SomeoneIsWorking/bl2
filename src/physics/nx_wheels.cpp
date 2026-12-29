#include "physics/nx_wheels.hpp"

#include "physics/nx_abi.hpp"
#include "physics/nx_world.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace bl2::physics {
namespace {

// Read from PhysXCore's own wheel (bl2-decomp docs/notes/physx.md, "The wheel shape").
constexpr float kStiffnessRate = 62.5F; // a tyre's stiffness is as given at this many steps a second
constexpr float kSkin = 0.025F;         // metres, where the game gives a shape no skin of its own
constexpr float kLeastSpeed = 1.0e-5F;

// How fast `body` moves at `point`, and what a push of one along `direction` there adds to that.
struct Hold {
  JPH::Body &body;
  JPH::Vec3 point;

  [[nodiscard]] JPH::Vec3 velocity() const {
    return body.IsStatic() ? JPH::Vec3::sZero() : body.GetPointVelocity(JPH::RVec3(point));
  }
  [[nodiscard]] float give(JPH::Vec3Arg direction) const {
    if (!body.IsDynamic()) {
      return 0;
    }
    const JPH::Vec3 arm = (point - JPH::Vec3(body.GetCenterOfMassPosition())).Cross(direction);
    return body.GetMotionProperties()->GetInverseMass() + arm.Dot(body.GetInverseInertia().Multiply3x3(arm));
  }
  void push(JPH::Vec3Arg impulse) const {
    if (body.IsDynamic()) {
      body.AddImpulse(impulse, JPH::RVec3(point));
    }
  }
};

// The car's body and what the wheel stands on, along one direction.
struct Row {
  Hold car;
  Hold ground;
  JPH::Vec3 direction;
  float give = car.give(direction) + ground.give(direction);

  [[nodiscard]] float speed() const {
    return (car.velocity() - ground.velocity()).Dot(direction);
  }
  void push(float impulse) const {
    car.push(impulse * direction);
    ground.push(-impulse * direction);
  }
  // What a spring and damper push in one step, taken at the step's end, so any stiffness is steady.
  struct Spring {
    float stiffness;
    float damper;
    float stretch;
    float rest_speed;
  };
  [[nodiscard]] float impulse(const Spring &spring, float step) const {
    const float off = speed() - spring.rest_speed;
    const float wanted = (spring.stiffness * (spring.stretch + (step * off))) + (spring.damper * off);
    return -step * wanted / (1 + (((spring.damper * step) + (spring.stiffness * step * step)) * give));
  }
};

struct Standing {
  JPH::Body *body;
  NxShape *shape;
  JPH::SubShapeID part;
  float distance;
};

// The first thing under the wheel its shape collides with.
std::optional<Standing> below(NxWorld &world, const NxShape &wheel, const JPH::RRayCast &ray) {
  JPH::AllHitCollisionCollector<JPH::CastRayCollector> hits;
  world.system().GetNarrowPhaseQueryNoLock().CastRay(ray, JPH::RayCastSettings(), hits);
  hits.Sort();
  for (const JPH::RayCastResult &hit : hits.mHits) {
    NxActor &actor = world.actor_at(hit.mBodyID);
    if (&actor == wheel.actor || !world.actors_meet(*wheel.actor, actor)) {
      continue;
    }
    NxShape &shape = NxWorld::shape_at(actor, hit.mSubShapeID2);
    if (world.shapes_meet(wheel, shape)) {
      return Standing{actor.body, &shape, hit.mSubShapeID2, hit.mFraction * ray.mDirection.Length()};
    }
  }
  return std::nullopt;
}

// The angle between where the wheel points and where it goes.
float slip_angle(float across, float along) {
  const float speed = std::hypot(across, along);
  return speed <= kLeastSpeed ? std::numbers::pi_v<float> / 2 : std::asin(std::clamp(across / speed, -1.0F, 1.0F));
}

// Motor and brake on the axle for a step; the brake stops it and does not turn it back.
void drive(NxWheel &wheel, float step) {
  wheel.axle_speed += wheel.motor * wheel.inverse_mass * step;
  const float braked = std::max(0.0F, std::abs(wheel.axle_speed) - (wheel.brake * wheel.inverse_mass * step));
  wheel.axle_speed = std::copysign(braked, wheel.axle_speed);
}

} // namespace

float NxTire::grip(float slip) const {
  const float size = std::abs(slip);
  float value = asymptote_value;
  if (size < extremum_slip) {
    const float t = size / extremum_slip;
    value = (t + (t * t) - (t * t * t)) * extremum_value;
  } else if (size < asymptote_slip) {
    const float t = (size - extremum_slip) / (asymptote_slip - extremum_slip);
    value = extremum_value + (((3 * t * t) - (2 * t * t * t)) * (asymptote_value - extremum_value));
  }
  return std::copysign(value, slip);
}

void NxWheels::OnStep(const JPH::PhysicsStepListenerContext &context) {
  for (NxActor *actor : world_.actors) {
    if (!actor->has_wheels || !actor->body->IsActive() || !actor->body->IsDynamic()) {
      continue;
    }
    for (NxShape *shape : actor->shapes) {
      if (shape->wheel != nullptr) {
        turn(*shape, context.mDeltaTime);
      }
    }
  }
}

void NxWheels::turn(NxShape &shape, float step) {
  NxWheel &wheel = *shape.wheel;
  NxWheelContact &contact = wheel.contact;
  const float radius = shape.size.GetX();
  const Pose pose = shape.actor->pose() * shape.local;
  const JPH::Vec3 up = pose.rotation.RotateAxisY();
  const float reach = radius + wheel.travel;
  const std::optional<Standing> standing = below(world_, shape, JPH::RRayCast(JPH::RVec3(pose.position), -reach * up));
  const bool speed_given = (wheel.flags & nx::kWheelAxleSpeedGiven) != 0;
  if (!standing) {
    contact = {};
    if (!speed_given) {
      drive(wheel, step);
    }
    return;
  }

  const bool landed = contact.other == nullptr;
  contact.other = standing->shape;
  contact.distance = standing->distance;
  contact.point = pose.position - standing->distance * up;
  contact.normal = standing->body->GetWorldSpaceSurfaceNormal(standing->part, JPH::RVec3(contact.point));
  if (contact.normal.Dot(up) < 0) {
    contact.normal = -contact.normal;
  }
  contact.material = world_.material_at(*standing->shape, standing->part).index;
  const Hold car{*shape.actor->body, contact.point};
  const Hold ground{*standing->body, contact.point};

  const Row lift{
      .car = car, .ground = ground, .direction = (wheel.flags & nx::kWheelPushesAlongAxis) != 0 ? up : contact.normal};
  float pushed = std::max(0.0F,
                          lift.impulse({.stiffness = wheel.spring,
                                        .damper = wheel.damper,
                                        .stretch = standing->distance - reach - wheel.target,
                                        .rest_speed = 0},
                                       step));
  lift.push(pushed);
  if (standing->distance < radius && lift.give > 0) { // the spring is at its end: the wheel itself is on the ground
    const float stop = std::max(0.0F, -lift.speed() / lift.give);
    lift.push(stop);
    pushed += stop;
  }
  contact.force = pushed / step;

  const JPH::Vec3 axle = pose.rotation.RotateAxisX();
  const JPH::Vec3 flat = axle - axle.Dot(contact.normal) * contact.normal;
  if (flat.LengthSq() < kLeastSpeed) { // the car lies on its side
    contact.longitudinal_slip = contact.lateral_slip = contact.longitudinal_impulse = contact.lateral_impulse = 0;
    return;
  }
  const JPH::Vec3 side = flat.Normalized();
  const JPH::Vec3 ahead = side.Cross(contact.normal);
  const float cosine = std::cos(wheel.steer);
  const float sine = std::sin(wheel.steer);
  contact.lateral = cosine * side - sine * ahead;
  contact.longitudinal = sine * side + cosine * ahead;

  const Row across{.car = car, .ground = ground, .direction = contact.lateral};
  const Row along{.car = car, .ground = ground, .direction = contact.longitudinal};
  const float speed_across = across.speed();
  const float speed_along = along.speed();
  const bool clamped = (wheel.flags & nx::kWheelClampedFriction) != 0;
  if (!speed_given) {
    if (wheel.longitudinal.stiffness != 0 || clamped) {
      wheel.axle_speed = speed_along / radius;
    }
    drive(wheel, step);
  }
  const float rolled = radius * wheel.axle_speed;

  float slip = speed_along - rolled;
  if ((wheel.flags & nx::kWheelLongitudinalBySpeed) == 0 && std::abs(rolled) > 1) {
    slip /= std::abs(rolled);
  }
  contact.longitudinal_slip = slip;
  contact.lateral_slip =
      (wheel.flags & nx::kWheelLateralBySpeed) != 0 ? speed_across : slip_angle(speed_across, speed_along);
  float grip_along = -wheel.longitudinal.grip(contact.longitudinal_slip);
  float grip_across = -wheel.lateral.grip(contact.lateral_slip);
  // Both together stay within the ellipse of the two tyres' best grips.
  const float used =
      std::hypot(grip_along / wheel.longitudinal.extremum_value, grip_across / wheel.lateral.extremum_value);
  if (used > 1) {
    grip_along /= used;
    grip_across /= used;
  }
  const float load = pushed * std::max(0.0F, up.Dot(contact.normal));
  contact.longitudinal_impulse = load * grip_along;
  contact.lateral_impulse = load * grip_across;

  const float skin = shape.skin_width >= 0 ? shape.skin_width : kSkin;
  JPH::Vec3 moved = contact.point - wheel.anchor;
  const bool held = !landed && standing->body->IsStatic() && moved.LengthSq() <= skin * skin;
  if (!held) {
    wheel.anchor = contact.point;
    moved = JPH::Vec3::sZero();
  }

  if (clamped) {
    const auto stop = [](const Row &row, float to, float most) {
      return row.give <= 0 ? 0.0F : std::clamp((to - row.speed()) / row.give, -most, most);
    };
    across.push(stop(across, 0, std::abs(contact.lateral_impulse)));
    along.push(stop(along, rolled, std::abs(contact.longitudinal_impulse)));
    return;
  }
  const float rate = step * kStiffnessRate;
  const float scale = 1 / (rate * rate * rate * rate);
  const auto tire = [&](const Row &row, const NxTire &by, float grip, float stretch, float to) {
    const float strength = stretch != 0 ? load * by.extremum_value : std::abs(grip);
    row.push(row.impulse(
        {.stiffness = strength * by.stiffness * scale, .damper = 0, .stretch = stretch, .rest_speed = to}, step));
  };
  tire(across, wheel.lateral, contact.lateral_impulse, moved.Dot(contact.lateral), 0);
  tire(along,
       wheel.longitudinal,
       contact.longitudinal_impulse,
       wheel.axle_speed == 0 ? moved.Dot(contact.longitudinal) : 0.0F,
       rolled);
}

} // namespace bl2::physics
