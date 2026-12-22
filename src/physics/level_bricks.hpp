#pragma once

#include "physics/nx_objects.hpp"
#include "physics/particle_solver.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <cstdint>
#include <optional>
#include <set>
#include <vector>

namespace bl2::physics {

// The level's surfaces cut into cubes for the particle solver, each made the first time a particle comes near it. The
// solver holds a particle still while its cube is not there yet.
class LevelBricks {
public:
  explicit LevelBricks(NxWorld &world) : world_(world) {}

  // The surfaces a fluid of this collision group and mask meets, as the solver's `level`.
  std::uint32_t level_for(std::uint16_t group, const GroupsMask &mask);

  // The cube at `position` is wanted; at most kMostNew are made between two take_changes().
  void want(std::uint32_t level, const Real3 &position);
  // Something fixed came, went or moved inside `box`.
  void forget(const JPH::AABox &box);
  // Every cube known, when that changed since the last call.
  [[nodiscard]] std::optional<LevelPiece> take_changes();

private:
  struct Surfaces {
    std::uint16_t group;
    GroupsMask mask;
  };
  using Key = std::array<std::int32_t, 4>; // the cube, then the level

  [[nodiscard]] static JPH::AABox bounds(const LevelBrick &brick);
  void make(const Key &key);

  NxWorld &world_;
  std::vector<Surfaces> surfaces_;
  LevelPiece known_;
  std::set<Key> keys_;
  Key last_{};
  bool has_last_ = false;
  std::uint32_t made_ = 0; // since the last take_changes()
  bool changed_ = false;
};

} // namespace bl2::physics
