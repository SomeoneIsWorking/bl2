#pragma once

#include "physics/gpu_solver.hpp"
#include "physics/level_bricks.hpp"
#include "physics/nx_cloths.hpp"
#include "physics/nx_particles.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <cstddef>

namespace bl2::physics {

// What of a scene the GPU moves: its fluids and cloths, against the level and the bodies near them. The game gets what
// the last step that has come back ended with, and never waits for one.
class NxGpuScene {
public:
  explicit NxGpuScene(NxWorld &world);

  // `world`'s, made for its first fluid or cloth; null when the GPU cannot do it.
  static NxGpuScene *of(NxWorld &world);

  void step(float seconds);
  // The newest results the GPU has handed back.
  void collect();
  void level_changed(const JPH::AABox &box);
  void actor_leaves(const NxActor &actor) {
    cloths_.forget(actor);
  }

  [[nodiscard]] LevelBricks &level() {
    return level_;
  }
  [[nodiscard]] NxParticles &particles() {
    return particles_;
  }
  [[nodiscard]] NxCloths &cloths() {
    return cloths_;
  }
  void report() const;

  // Without what the GPU is at: a new scene goes on from what the game last knew.
  void save(PhysicsWriter &archive) const;
  void load(PhysicsReader &archive);

private:
  NxWorld &world_;
  LevelBricks level_;
  NxParticles particles_;
  NxCloths cloths_;
  GpuSolver solver_;
  SolverResults results_;
  float waiting_ = 0;           // seconds not yet handed over
  bool with_particles_ = false; // the step under way
  bool with_cloths_ = false;
  std::size_t most_shapes_ = 0;
  std::size_t most_fields_ = 0;
  bool failed_ = false;
};

} // namespace bl2::physics
