#include "physics/level_bricks.hpp"

#include "physics/nx_world.hpp"

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace bl2::physics {
namespace {

// Cubes made in one step, so that a burst in a new place does not stall it.
constexpr std::uint32_t kMostNew = 48;
// Past either, all are let go and the ones still wanted made again.
constexpr std::size_t kMostBricks = 4096;
constexpr std::size_t kMostTriangles = 200000;

using Corners = std::array<JPH::Vec3, 3>;

LevelTriangle triangle_of(const Corners &t) {
  const JPH::Vec3 ab = t[1] - t[0];
  const JPH::Vec3 ac = t[2] - t[0];
  return {.corner = {t[0].GetX(), t[0].GetY(), t[0].GetZ(), 0},
          .edge1 = {ab.GetX(), ab.GetY(), ab.GetZ(), 0},
          .edge2 = {ac.GetX(), ac.GetY(), ac.GetZ(), 0}};
}

// Whether the triangle may reach into the box: by its own box and its plane.
bool reaches(const JPH::AABox &box, const Corners &t) {
  JPH::AABox own;
  for (const JPH::Vec3 corner : t) {
    own.Encapsulate(corner);
  }
  const JPH::Vec3 normal = (t[1] - t[0]).Cross(t[2] - t[0]);
  return normal.LengthSq() > 0 && own.Overlaps(box) &&
         std::abs(normal.Dot(box.GetCenter() - t[0])) <= normal.Abs().Dot(box.GetExtent());
}

void add_triangles(const JPH::AABox &box, const NxActor &actor, const NxShape &shape, std::vector<LevelTriangle> &out) {
  constexpr int kBatch = 64;
  static_assert(kBatch >= JPH::Shape::cGetTrianglesMinTrianglesRequested);
  const Pose pose = actor.pose() * shape.local;
  const JPH::TransformedShape placed(
      JPH::RVec3(pose.apply(shape.geometry->GetCenterOfMass())), pose.rotation, shape.geometry, JPH::BodyID());
  if (!JPH::AABox(placed.GetWorldSpaceBounds()).Overlaps(box)) {
    return;
  }
  JPH::Shape::GetTrianglesContext context;
  placed.GetTrianglesStart(context, box, JPH::RVec3::sZero());
  std::array<JPH::Float3, std::size_t{3} * kBatch> corners;
  for (int count = placed.GetTrianglesNext(context, kBatch, corners.data()); count > 0;
       count = placed.GetTrianglesNext(context, kBatch, corners.data())) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(count) * 3; i += 3) {
      const Corners t{JPH::Vec3(corners.at(i)), JPH::Vec3(corners.at(i + 1)), JPH::Vec3(corners.at(i + 2))};
      if (reaches(box, t)) {
        out.push_back(triangle_of(t));
      }
    }
  }
}

} // namespace

std::uint32_t LevelBricks::level_for(std::uint16_t group, const GroupsMask &mask) {
  const auto found = std::ranges::find_if(surfaces_, [&](const Surfaces &s) {
    return s.group == group && s.mask == mask;
  });
  if (found != surfaces_.end()) {
    return static_cast<std::uint32_t>(found - surfaces_.begin());
  }
  surfaces_.push_back({group, mask});
  return static_cast<std::uint32_t>(surfaces_.size() - 1);
}

bool LevelBricks::meets(const NxShape &shape, const Surfaces &wanted) const {
  return (shape.flags & (nx::kShapeNoCollision | nx::kShapeTrigger)) == 0 &&
         meets(Surfaces{.group = shape.group, .mask = shape.mask}, wanted);
}

bool LevelBricks::meets(const Surfaces &theirs, const Surfaces &wanted) const {
  return world_.group_collision(theirs.group, wanted.group) && world_.mask_filter.passes(theirs.mask, wanted.mask);
}

std::uint32_t LevelBricks::levels_meeting(const NxShape &shape) const {
  return (shape.flags & (nx::kShapeNoCollision | nx::kShapeTrigger)) != 0 ? 0 : levels_meeting(shape.group, shape.mask);
}

std::uint32_t LevelBricks::levels_meeting(std::uint16_t group, const GroupsMask &mask) const {
  std::uint32_t bits = 0;
  for (std::size_t i = 0; i < std::min<std::size_t>(surfaces_.size(), 32); ++i) {
    bits |= meets(Surfaces{.group = group, .mask = mask}, surfaces_[i]) ? 1u << i : 0u;
  }
  return bits;
}

JPH::AABox LevelBricks::bounds(const LevelBrick &brick) {
  const JPH::Vec3 low = JPH::Vec3(static_cast<float>(brick.cell[0]),
                                  static_cast<float>(brick.cell[1]),
                                  static_cast<float>(brick.cell[2])) *
                        kBrickSize;
  JPH::AABox box(low, low + JPH::Vec3::sReplicate(kBrickSize));
  box.ExpandBy(JPH::Vec3::sReplicate(kBrickMargin));
  return box;
}

void LevelBricks::want(std::uint32_t level, const Real3 &position) {
  constexpr float kFarthest = 1.0e6f; // a position no cell number holds is a particle gone wrong
  if (level == kNoLevel || made_ >= kMostNew || !std::ranges::all_of(position, [](float x) {
        return std::abs(x) < kFarthest;
      })) {
    return;
  }
  const auto cell = [&](std::size_t axis) {
    return static_cast<std::int32_t>(std::floor(position.at(axis) / kBrickSize));
  };
  const Key key{cell(0), cell(1), cell(2), static_cast<std::int32_t>(level)};
  if (has_last_ && key == last_) {
    return;
  }
  last_ = key;
  has_last_ = true;
  if (!keys_.contains(key)) {
    make(key);
  }
}

void LevelBricks::make(const Key &key) {
  if (known_.bricks.size() >= kMostBricks || known_.triangles.size() >= kMostTriangles) {
    known_ = {};
    keys_.clear();
  }
  LevelBrick brick{.cell = {key[0], key[1], key[2]},
                   .level = static_cast<std::uint32_t>(key[3]),
                   .first = static_cast<std::uint32_t>(known_.triangles.size())};
  const JPH::AABox box = bounds(brick);
  const Surfaces &wanted = surfaces_.at(brick.level);
  JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> bodies;
  world_.system().GetBroadPhaseQuery().CollideAABox(box, bodies);
  for (const JPH::BodyID id : bodies.mHits) {
    const NxActor &actor = world_.actor_at(id);
    if (actor.dynamic || (actor.flags & nx::kActorNoCollision) != 0) {
      continue;
    }
    for (const NxShape *shape : actor.shapes) {
      if (shape->geometry != nullptr && meets(*shape, wanted)) {
        add_triangles(box, actor, *shape, known_.triangles);
      }
    }
  }
  brick.count = static_cast<std::uint32_t>(known_.triangles.size()) - brick.first;
  known_.bricks.push_back(brick);
  keys_.insert(key);
  ++made_;
  changed_ = true;
}

void LevelBricks::forget(const JPH::AABox &box) {
  const auto gone = std::erase_if(known_.bricks, [&](const LevelBrick &brick) {
    if (!bounds(brick).Overlaps(box)) {
      return false;
    }
    keys_.erase({brick.cell[0], brick.cell[1], brick.cell[2], static_cast<std::int32_t>(brick.level)});
    return true;
  });
  if (gone != 0) {
    has_last_ = false;
    changed_ = true;
  }
}

std::optional<LevelPiece> LevelBricks::take_changes() {
  made_ = 0;
  has_last_ = false;
  if (!std::exchange(changed_, false)) {
    return std::nullopt;
  }
  return known_;
}

} // namespace bl2::physics
