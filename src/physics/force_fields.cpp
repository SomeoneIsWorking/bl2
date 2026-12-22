#include "physics/force_fields.hpp"

#include "physics/level_bricks.hpp"
#include "physics/moving_shapes.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_world.hpp"

#include <algorithm>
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

} // namespace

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
