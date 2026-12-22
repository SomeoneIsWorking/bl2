#pragma once

#include "physics/level_bricks.hpp"
#include "physics/nx_objects.hpp"
#include "physics/particle_solver.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace bl2::physics {

// Where the game wants one value of each of its elements: element i at address + i * stride. An address of 0 is not
// wanted.
struct GuestArray {
  std::uint32_t address = 0;
  std::uint32_t stride = 0;
};

// The buffers an NxFluidDesc names, filled for the game to read.
struct FluidBuffers {
  std::uint32_t count = 0; // address of the number of particles
  GuestArray position;
  GuestArray velocity;
  GuestArray life;
  GuestArray density;
  GuestArray id;
  GuestArray flags;
  GuestArray normal;
  std::uint32_t created_count = 0;
  GuestArray created;
  std::uint32_t deleted_count = 0;
  GuestArray deleted;
  std::uint32_t packet_count = 0;
  std::uint32_t packets = 0;
};

// One particle as the game knows it: by an ID below its fluid's limit.
struct NxParticle {
  std::uint32_t id = 0;
  float life = 0;         // seconds; which one goes first when the fluid is full
  std::uint64_t born = 0; // the solver step that first has it
  Particle now;
};

struct NxFluid final : NxObject {
  FluidSettings settings; // the acceleration is filled in at each step
  bool weightless = false;
  Real3 external{}; // acceleration on top of the scene's gravity
  std::uint32_t limit = 0;
  std::uint32_t reserve = 0; // kept free by letting the particles with the least life go
  float rest_density = 0;
  FluidBuffers buffers;
  std::vector<NxParticle> particles;
  std::vector<std::uint32_t> deleted; // IDs since the game's last fetchResults, free again after it

  // The solver's side of it, kept by NxParticles.
  std::uint32_t index = 0;
  std::uint32_t first_slot = 0;
  std::vector<std::uint32_t> free_ids;
};

// A scene's fluids: which particles there are, and their motion on the GPU. The game gets the particles of
// the last step that has come back, and never waits for one.
class NxParticles {
public:
  explicit NxParticles(NxWorld &world);

  void add(NxFluid &fluid);
  void remove(NxFluid &fluid);
  // Null when the fluid is full.
  NxParticle *spawn(NxFluid &fluid, const Real3 &position, const Real3 &velocity, float life);
  void erase(NxFluid &fluid, std::uint32_t id);
  void clear(NxFluid &fluid);

  void step(float seconds);
  // The newest particles the GPU has handed back.
  void collect();
  // The game has the deleted IDs now.
  static void reuse_deleted(NxFluid &fluid);
  void level_changed(const JPH::AABox &box) {
    level_.forget(box);
  }

  [[nodiscard]] LevelBricks &level() {
    return level_;
  }
  [[nodiscard]] const std::vector<NxFluid *> &fluids() const {
    return fluids_;
  }
  [[nodiscard]] bool failed() const {
    return failed_;
  }
  void report() const;

private:
  void command(NxFluid &fluid, std::uint32_t id, const Particle &particle);
  void drop(NxFluid &fluid, std::size_t at);
  void keep_reserve(NxFluid &fluid);
  void want_level();
  [[nodiscard]] std::vector<FluidSettings> settings() const;

  NxWorld &world_;
  LevelBricks level_;
  ParticleSolver solver_;
  std::vector<NxFluid *> fluids_; // by index; null once released
  std::uint32_t slots_ = 0;
  std::vector<ParticleCommand> commands_;
  std::vector<std::uint32_t> command_of_slot_; // place in commands_ + 1
  std::vector<Particle> results_;
  std::uint64_t started_ = 0; // steps handed to the solver
  float waiting_ = 0;         // seconds not yet handed over
  std::size_t most_ = 0;
  bool failed_ = false;
};

} // namespace bl2::physics
