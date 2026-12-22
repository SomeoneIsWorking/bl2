#pragma once

#include "physics/solver_data.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <vector>

namespace bl2::physics {

class LevelBricks;
class NxWorld;

// The force fields that reach into any of `places` and act on something there. `stirred` is set when one of them has
// moved or changed since it was last given, or was not among those given last.
struct FieldsNear {
  ForceFields fields;
  bool stirred = false;
};
[[nodiscard]] FieldsNear fields_near(NxWorld &world, const LevelBricks &levels, const std::vector<JPH::AABox> &places);

} // namespace bl2::physics
