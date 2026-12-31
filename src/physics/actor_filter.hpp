#pragma once

#include "physics/nx_state.hpp"
#include "physics/nx_world.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/GroupFilter.h>

#include <cstdint>
#include <vector>

namespace bl2::physics {

// Jolt's per-body-pair test, by the actors' places in this table.
class NxWorld::ActorFilter final : public JPH::GroupFilter {
public:
  explicit ActorFilter(const NxWorld &world) : world_(world) {}

  std::uint32_t place(NxActor &actor) {
    if (free_.empty()) {
      actors_.push_back(&actor);
      return static_cast<std::uint32_t>(actors_.size() - 1);
    }
    const std::uint32_t id = free_.back();
    free_.pop_back();
    actors_.at(id) = &actor;
    return id;
  }
  void vacate(std::uint32_t id) {
    actors_.at(id) = nullptr;
    free_.push_back(id);
  }
  [[nodiscard]] bool CanCollide(const JPH::CollisionGroup &a, const JPH::CollisionGroup &b) const override {
    return world_.actors_meet(*actors_[a.GetGroupID()], *actors_[b.GetGroupID()]);
  }

  void save(PhysicsWriter &archive) const {
    archive.objects(actors_);
    archive(free_);
  }
  void load(PhysicsReader &archive) {
    archive.objects(actors_);
    archive(free_);
  }

private:
  const NxWorld &world_;
  std::vector<NxActor *> actors_;
  std::vector<std::uint32_t> free_;
};

} // namespace bl2::physics
