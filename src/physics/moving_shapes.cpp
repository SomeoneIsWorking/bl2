#include "physics/moving_shapes.hpp"

#include "physics/level_bricks.hpp"
#include "physics/nx_world.hpp"

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>

namespace bl2::physics {
namespace {

// The shaders look at no more.
constexpr std::size_t kMostShapes = 256;

Real3 real3(JPH::Vec3Arg v) {
  return {v.GetX(), v.GetY(), v.GetZ()};
}

void add_plane(std::vector<MovingPlane> &planes, JPH::Vec3Arg normal, float distance) {
  planes.push_back({normal.GetX(), normal.GetY(), normal.GetZ(), distance});
}

// `shape` at `pose`; nothing when it is no line, box or hull.
std::optional<MovingShape> solid_of(const NxShape &shape, const Pose &pose, std::vector<MovingPlane> &planes) {
  MovingShape solid{.centre = real3(pose.position), .first_plane = static_cast<std::uint32_t>(planes.size())};
  switch (shape.type) {
  case nx::ShapeType::kCapsule:
    solid.half_axis = real3(pose.rotation * JPH::Vec3(0, shape.height / 2, 0));
    [[fallthrough]];
  case nx::ShapeType::kSphere:
    solid.radius = shape.size.GetX();
    return solid;
  case nx::ShapeType::kBox:
    for (unsigned axis = 0; axis < 3; ++axis) {
      JPH::Vec3 along = JPH::Vec3::sZero();
      along.SetComponent(axis, 1);
      add_plane(planes, pose.rotation * along, shape.size[axis]);
      add_plane(planes, pose.rotation * -along, shape.size[axis]);
    }
    break;
  case nx::ShapeType::kConvex: {
    if (shape.geometry->GetSubType() != JPH::EShapeSubType::ConvexHull) {
      return std::nullopt;
    }
    const auto *hull = static_cast<const JPH::ConvexHullShape *>(shape.geometry.GetPtr());
    solid.centre = real3(pose.apply(hull->GetCenterOfMass())); // the planes are about it
    for (const JPH::Plane &plane : hull->GetPlanes()) {
      add_plane(planes, pose.rotation * plane.GetNormal(), -plane.GetConstant());
    }
    break;
  }
  default:
    return std::nullopt;
  }
  solid.planes = static_cast<std::uint32_t>(planes.size()) - solid.first_plane;
  return solid;
}

} // namespace

MovingShapes moving_shapes(NxWorld &world, const LevelBricks &levels, const std::vector<JPH::AABox> &places) {
  MovingShapes found;
  std::set<JPH::BodyID> near;
  for (const JPH::AABox &place : places) {
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> bodies;
    world.system().GetBroadPhaseQuery().CollideAABox(place, bodies);
    near.insert(bodies.mHits.begin(), bodies.mHits.end());
  }
  for (const JPH::BodyID id : near) {
    const NxActor &actor = world.actor_at(id);
    if (!actor.dynamic || (actor.flags & nx::kActorNoCollision) != 0) {
      continue;
    }
    const Pose pose = actor.pose();
    for (const NxShape *shape : actor.shapes) {
      const std::uint32_t meets = shape->geometry == nullptr ? 0 : levels.levels_meeting(*shape);
      if (meets == 0 || found.shapes.size() == kMostShapes) {
        continue;
      }
      if (auto solid = solid_of(*shape, pose * shape->local, found.planes)) {
        solid->levels = meets;
        solid->velocity =
            real3(actor.body->GetPointVelocity(JPH::RVec3(solid->centre[0], solid->centre[1], solid->centre[2])));
        solid->spin = real3(actor.body->GetAngularVelocity());
        found.shapes.push_back(*solid);
      }
    }
  }
  return found;
}

} // namespace bl2::physics
