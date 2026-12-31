#pragma once

#include "physics/guest_array.hpp"
#include "physics/nx_objects.hpp"
#include "physics/slot_commands.hpp"
#include "physics/solver_data.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <array>
#include <cstdint>
#include <vector>

namespace bl2::physics {

class LevelBricks;
class PhysicsReader;
class PhysicsWriter;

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

// A scene's fluids: which particles there are, and where the GPU last had them.
class NxParticles {
public:
  NxParticles(NxWorld &world, LevelBricks &level) : world_(world), level_(level) {}

  void add(NxFluid &fluid);
  void remove(NxFluid &fluid);
  // Null when the fluid is full.
  NxParticle *spawn(NxFluid &fluid, const Real3 &position, const Real3 &velocity, float life);
  void erase(NxFluid &fluid, std::uint32_t id);
  void clear(NxFluid &fluid);

  // Time passes: lives run down, and what the GPU has not had yet flies on by itself.
  void advance(float seconds);
  // Whether anything moves or changed since the last step handed over.
  [[nodiscard]] bool busy() const;
  [[nodiscard]] bool any() const;
  // Boxes around what may touch a moving shape.
  void add_places(std::vector<JPH::AABox> &places) const;
  // What the GPU is to do next, with the level around it asked for.
  [[nodiscard]] FluidStep take_step();
  // The particles that step ended with, by slot.
  void take_results(const std::vector<Particle> &results);
  // The game has the deleted IDs now.
  static void reuse_deleted(NxFluid &fluid);

  // A new scene is given every particle again.
  void save(PhysicsWriter &archive) const;
  void load(PhysicsReader &archive);

  [[nodiscard]] const std::vector<NxFluid *> &fluids() const {
    return fluids_;
  }
  [[nodiscard]] std::size_t most() const { // at once
    return most_;
  }

private:
  void command(NxFluid &fluid, std::uint32_t id, const Particle &particle);
  void drop(NxFluid &fluid, std::size_t at);
  void keep_reserve(NxFluid &fluid);
  void want_level();
  [[nodiscard]] std::vector<FluidSettings> settings() const;

  NxWorld &world_;
  LevelBricks &level_;
  std::vector<NxFluid *> fluids_; // by index; null once released
  std::uint32_t slots_ = 0;
  SlotCommands<ParticleCommand> commands_;
  std::uint64_t started_ = 0; // steps handed to the solver
  std::size_t most_ = 0;
};

} // namespace bl2::physics
