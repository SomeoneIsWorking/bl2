#pragma once

#include "physics/nx_objects.hpp"
#include "physics/solver_data.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <optional>
#include <vector>

namespace bl2::physics {

class LevelBricks;

[[nodiscard]] inline Real3 real3(JPH::Vec3Arg v) {
  return {v.GetX(), v.GetY(), v.GetZ()};
}

// `shape` at `pose`, its planes added to `planes`; nothing when it is no line, box or hull.
[[nodiscard]] std::optional<MovingShape>
solid_of(const NxShape &shape, const Pose &pose, std::vector<MovingPlane> &planes);

// The shapes of moving actors that reach into any of `places`, for what the solver moves there. A triangle mesh that
// moves is left out: it has no inside to push out of.
[[nodiscard]] MovingShapes
moving_shapes(NxWorld &world, const LevelBricks &levels, const std::vector<JPH::AABox> &places);

} // namespace bl2::physics
