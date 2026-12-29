#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/PhysicsStepListener.h>

#include <cstdint>
#include <memory>

namespace bl2::physics {

class GuestValues;
class NxWorld;
struct NxShape;

// How a tyre's grip goes with its slip: up to the extremum, down to the asymptote, level from there.
struct NxTire {
  float extremum_slip = 1;
  float extremum_value = 0.02F;
  float asymptote_slip = 2;
  float asymptote_value = 0.01F;
  float stiffness = 1.0e6F;

  [[nodiscard]] float grip(float slip) const;
};

// Where a wheel stands, after the last step.
struct NxWheelContact {
  NxShape *other = nullptr; // null in the air
  JPH::Vec3 point = JPH::Vec3::sZero();
  JPH::Vec3 normal = JPH::Vec3::sAxisY();
  JPH::Vec3 longitudinal = JPH::Vec3::sAxisZ();
  JPH::Vec3 lateral = JPH::Vec3::sAxisX();
  float force = 0;
  float longitudinal_slip = 0;
  float lateral_slip = 0;
  float longitudinal_impulse = 0;
  float lateral_impulse = 0;
  std::uint16_t material = 0;
  float distance = 0; // from the wheel's origin down to the point
};

// What a wheel shape has beyond the others: a ray straight down its own y axis in place of a body, a spring along it,
// and a tyre. Its axle is x, and it rolls along z.
struct NxWheel {
  float travel = 1;
  float spring = 1;
  float damper = 0;
  float target = 0;
  NxTire longitudinal;
  NxTire lateral;
  float inverse_mass = 1;
  std::uint32_t flags = 0;
  float motor = 0;
  float brake = 0;
  float steer = 0;
  float axle_speed = 0;
  std::uint32_t tire_vtable = 0; // the game's own, given back with a tyre
  std::uint32_t contact_modify = 0;
  NxWheelContact contact;
  // Where a wheel that does not turn took hold; it is held there while it moves less than the skin.
  JPH::Vec3 anchor = JPH::Vec3::sZero();
};

// As the game describes it: an NxWheelShapeDesc at `desc`.
std::unique_ptr<NxWheel> wheel_from(const GuestValues &guest, std::uint32_t desc);

// Turns a scene's wheels, step by step.
class NxWheels final : public JPH::PhysicsStepListener {
public:
  explicit NxWheels(NxWorld &world) : world_(world) {}
  void OnStep(const JPH::PhysicsStepListenerContext &context) override;

private:
  void turn(NxShape &shape, float step);

  NxWorld &world_;
};

} // namespace bl2::physics
