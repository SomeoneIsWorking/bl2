#include "physics/force_fields.hpp"

#include "physics/level_bricks.hpp"
#include "physics/moving_shapes.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_world.hpp"

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace bl2::physics {
namespace {

// The shaders look at no more.
constexpr std::size_t kMostFields = 64;

// How far from its centre the shape reaches at most.
float reach_of(const NxShape &shape) {
  switch (shape.type) {
  case nx::ShapeType::kBox:
    return shape.size.Length();
  case nx::ShapeType::kCapsule:
    return shape.size.GetX() + (shape.height / 2);
  default:
    return shape.size.GetX();
  }
}

bool reaches(const NxShape &shape, const Pose &pose, const std::vector<JPH::AABox> &places) {
  const float reach = reach_of(shape);
  return std::ranges::any_of(places, [&](const JPH::AABox &place) {
    return place.GetSqDistanceTo(pose.position) <= reach * reach;
  });
}

// `point` in the shape's own frame.
bool inside(const NxShape &shape, JPH::Vec3Arg point) {
  switch (shape.type) {
  case nx::ShapeType::kBox:
    return JPH::Vec3::sLessOrEqual(point.Abs(), shape.size).TestAllXYZTrue();
  case nx::ShapeType::kCapsule: {
    const float along = std::clamp(point.GetY(), -shape.height / 2, shape.height / 2);
    return (point - JPH::Vec3(0, along, 0)).Length() < shape.size.GetX();
  }
  default:
    return point.Length() < shape.size.GetX();
  }
}

JPH::Vec3 by_rows(const std::array<std::array<float, 4>, 3> &rows, JPH::Vec3Arg v) {
  const auto row = [&](std::size_t i) {
    return JPH::Vec3(rows.at(i)[0], rows.at(i)[1], rows.at(i)[2]).Dot(v);
  };
  return {row(0), row(1), row(2)};
}

JPH::Vec3 vec3(const Real3 &v) {
  return {v[0], v[1], v[2]};
}

// Where something is and how it moves, in a field's frame.
struct Motion {
  JPH::Vec3 position;
  JPH::Vec3 velocity;
};

// The push on what moves so, in the field's frame: push_of in shaders/fields.glsl.
JPH::Vec3 push_of(const ForceLaw &law, const Motion &motion) {
  JPH::Vec3 from = motion.position;
  JPH::Vec3 speed = motion.velocity;
  const float far = from.Length();
  if (law.radius > 0 && far > law.radius) {
    return JPH::Vec3::sZero();
  }
  const JPH::Vec3 way_out = far > 1.0e-6f ? from / far : JPH::Vec3::sZero();
  JPH::Vec3 target = vec3(law.position_target);
  if (law.radial != 0) {
    from = JPH::Vec3(far, 0, 0);
    speed = JPH::Vec3(speed.Dot(way_out), 0, 0);
    target = JPH::Vec3(target.GetX(), 0, 0);
  }
  const JPH::Vec3 to_target = target - from;
  JPH::Vec3 push = vec3(law.constant) + by_rows(law.position_by, to_target) +
                   by_rows(law.velocity_by, vec3(law.velocity_target) - speed);
  const float r = to_target.Length();
  float falloff = 1;
  for (std::size_t i = 0; i < 3; ++i) {
    falloff += (law.falloff.at(i) + (law.falloff_squared.at(i) * r)) * r;
  }
  push *= std::max(0.0f, 1 - (law.fade * far)) / falloff;
  return law.radial != 0 ? way_out * push.GetX() : push;
}

// Whether the field's group and mask let it at any of the actor's shapes.
bool acts_on(const NxWorld &world, const NxForceField &field, const NxActor &actor) {
  return std::ranges::any_of(actor.shapes, [&](const NxShape *shape) {
    return world.group_collision(field.group, shape->group) && world.mask_filter.passes(field.mask, shape->mask);
  });
}

} // namespace

std::uint32_t push_bodies(NxWorld &world) {
  std::uint32_t pushed = 0;
  for (const NxForceField *field : world.force_fields) {
    if (!field->moves_bodies || field->law == nullptr) {
      continue;
    }
    const Pose back = field->pose.inverse();
    std::vector<JPH::BodyID> done; // inside one of its shapes is enough, and once
    for (const auto &shape : field->solids) {
      const Pose pose = field->pose * shape->local;
      const Pose to_shape = pose.inverse();
      JPH::AABox box(pose.position, reach_of(*shape));
      JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> near;
      world.system().GetBroadPhaseQuery().CollideAABox(box, near);
      for (const JPH::BodyID id : near.mHits) {
        const NxActor &actor = world.actor_at(id);
        if (!actor.dynamic || !actor.body->IsDynamic() || std::ranges::find(done, id) != done.end()) {
          continue;
        }
        const JPH::Vec3 centre(actor.body->GetCenterOfMassPosition());
        if (!inside(*shape, to_shape.apply(centre)) || !acts_on(world, *field, actor)) {
          continue;
        }
        done.push_back(id);
        const JPH::Vec3 local = push_of(
            *field->law, {.position = back.apply(centre), .velocity = back.rotation * actor.body->GetLinearVelocity()});
        const float lightness = actor.density > 0 ? 1 / actor.density : 1;
        const float mass = 1 / actor.body->GetMotionProperties()->GetInverseMass();
        world.bodies().AddForce(id, field->pose.rotation * local * (lightness * mass), JPH::EActivation::Activate);
        ++pushed;
      }
    }
  }
  return pushed;
}

FieldsNear fields_near(NxWorld &world, const LevelBricks &levels, const std::vector<JPH::AABox> &places) {
  FieldsNear near;
  for (NxForceField *field : world.force_fields) {
    const std::uint32_t meets = levels.levels_meeting(field->group, field->mask);
    ForceFields found;
    if (meets != 0 && field->law != nullptr && (field->moves_fluid || field->moves_cloth) &&
        near.fields.fields.size() < kMostFields) {
      for (const auto &shape : field->solids) {
        const Pose pose = field->pose * shape->local;
        if (reaches(*shape, pose, places)) {
          if (const auto solid = solid_of(*shape, pose, near.fields.within.planes)) {
            found.within.shapes.push_back(*solid);
          }
        }
      }
    }
    const bool is_near = !found.within.shapes.empty();
    near.stirred = near.stirred || (is_near && (field->stirred || !field->was_near));
    field->stirred = false;
    field->was_near = is_near;
    if (!is_near) {
      continue;
    }
    ForceField given{.centre = real3(field->pose.position),
                     .levels = meets,
                     .first_shape = static_cast<std::uint32_t>(near.fields.within.shapes.size()),
                     .shapes = static_cast<std::uint32_t>(found.within.shapes.size()),
                     .on_fluid = field->moves_fluid ? 1u : 0u,
                     .on_cloth = field->moves_cloth ? 1u : 0u,
                     .law = *field->law};
    const std::array<JPH::Vec3, 3> axes{JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY(), JPH::Vec3::sAxisZ()};
    for (std::size_t i = 0; i < axes.size(); ++i) {
      const Real3 axis = real3(field->pose.rotation * axes.at(i));
      given.axes.at(i) = {axis[0], axis[1], axis[2], 0};
    }
    near.fields.fields.push_back(given);
    near.fields.within.shapes.insert(
        near.fields.within.shapes.end(), found.within.shapes.begin(), found.within.shapes.end());
  }
  return near;
}

} // namespace bl2::physics
