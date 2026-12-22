#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace bl2::physics {

using Real3 = std::array<float, 3>;
using Cell = std::array<std::int32_t, 3>;

// The structures below are the shaders' own (shaders/particles.glsl), std430.
inline constexpr std::uint32_t kNoFluid = 0xffffffffu;
inline constexpr std::uint32_t kNoLevel = 0xffffffffu;

enum class ParticleState : std::uint32_t { // NOLINT(performance-enum-size): a GLSL uint
  kFree,
  kTouching,
  kHeld, // its brick has not been given yet, so it waits where it is
};

struct Particle {
  Real3 position{};
  std::uint32_t fluid = kNoFluid; // kNoFluid in an empty slot
  Real3 velocity{};
  float density = 0; // of its neighbours, over the density at rest
  Real3 normal{};    // of the last surface it touched
  ParticleState state = ParticleState::kFree;
};

struct FluidSettings {
  Real3 acceleration{};
  float damping = 0;
  float radius = 0; // kept from the level's surfaces, metres
  float restitution = 0;
  float dynamic_friction = 0;
  float static_friction = 0;
  float motion_limit = 0; // metres in one step
  float reach = 0;        // how far its particles act on each other, metres; 0 when they do not
  float viscosity = 0;    // 0 to 1
  std::uint32_t level = kNoLevel;
};

struct ParticleCommand {
  Particle particle;
  std::uint32_t slot = 0;
  std::array<std::uint32_t, 3> pad{};
};

// A cube of kBrickSize of the level, with the triangles in it and within kBrickMargin of it.
struct LevelBrick {
  Cell cell{};
  std::uint32_t level = kNoLevel; // kNoLevel in an empty table entry
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::array<std::uint32_t, 2> pad{};
};

struct LevelTriangle {
  std::array<float, 4> corner{};
  std::array<float, 4> edge1{};
  std::array<float, 4> edge2{};
};

inline constexpr float kBrickSize = 1.0f;
inline constexpr float kBrickMargin = 0.3f;

struct LevelPiece {
  std::vector<LevelBrick> bricks;
  std::vector<LevelTriangle> triangles;
};

// What one step needs.
struct ParticleStep {
  float seconds = 0;
  std::uint32_t slots = 0; // in use, from 0
  std::vector<ParticleCommand> commands;
  std::vector<FluidSettings> fluids;
  std::optional<LevelPiece> level; // the bricks known, when they changed
};

struct ParticleTiming {
  std::uint64_t steps = 0;
  double seconds = 0; // from handing work to the GPU to its answer
};

// Moves particles on the GPU, through Vulkan compute shaders, on a thread of its own: the caller hands over
// a step and picks up the particles once they are back, and never waits for the GPU.
class ParticleSolver {
public:
  ParticleSolver();
  ~ParticleSolver();
  ParticleSolver(const ParticleSolver &) = delete;
  ParticleSolver &operator=(const ParticleSolver &) = delete;
  ParticleSolver(ParticleSolver &&) = delete;
  ParticleSolver &operator=(ParticleSolver &&) = delete;

  // Whether a step may be started: the last one's particles were taken.
  [[nodiscard]] bool idle() const;
  void start(ParticleStep step);
  // Swaps the finished step's particles, by slot, into `particles`. False while none has finished.
  // Throws std::runtime_error when the GPU cannot be used.
  bool take(std::vector<Particle> &particles);
  // The same, waiting for it.
  void wait(std::vector<Particle> &particles);
  [[nodiscard]] ParticleTiming timing() const;

private:
  class Device;
  enum class Phase : std::uint8_t { kIdle, kRunning, kDone, kFailed, kClosing };

  void work();
  bool take_locked(std::vector<Particle> &particles);

  mutable std::mutex mutex_;
  std::condition_variable changed_;
  Phase phase_ = Phase::kIdle;
  ParticleStep step_;
  std::vector<Particle> results_;
  std::string error_;
  ParticleTiming timing_;
  std::thread worker_;
};

} // namespace bl2::physics
