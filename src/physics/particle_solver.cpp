#include "physics/particle_solver.hpp"

#include "particle_shaders.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Compute/ComputeBuffer.h>
#include <Jolt/Compute/ComputeQueue.h>
#include <Jolt/Compute/ComputeShader.h>
#include <Jolt/Compute/ComputeSystem.h>

#include <lucent/log.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bl2::physics {
namespace {

using Buffer = JPH::Ref<JPH::ComputeBuffer>;
using Type = JPH::ComputeBuffer::EType;

constexpr std::uint32_t kGroup = 64;
constexpr std::uint32_t kCells = 16384; // of the shaders' neighbour grid
constexpr std::uint32_t kFewestSlots = 1024;
// The longest stretch one pass moves; a step is cut into as many as it takes.
constexpr float kLongestPass = 1.0f / 60.0f;
constexpr std::uint32_t kMostPasses = 4;

static_assert(sizeof(Particle) == 48);
static_assert(sizeof(FluidSettings) == 48);
static_assert(sizeof(ParticleCommand) == 64);
static_assert(sizeof(LevelBrick) == 32);
static_assert(sizeof(LevelTriangle) == 48);

struct StepConstants {
  std::uint32_t particles;
  std::uint32_t commands;
  std::uint32_t brick_slots;
  float seconds;
  float brick_size;
  float brick_margin;
  std::array<float, 2> pad;
};

template <class Result> auto made(const Result &result) {
  if (!result.IsValid()) {
    throw std::runtime_error(result.HasError() ? std::string(result.GetError()) : "the GPU gave no reason");
  }
  return result.Get();
}

std::uint32_t groups(std::uint32_t items) {
  return (items + kGroup - 1) / kGroup;
}

std::uint32_t mixed(const Cell &cell, std::uint32_t salt) {
  const std::uint32_t h = (static_cast<std::uint32_t>(cell[0]) * 73856093u) ^
                          (static_cast<std::uint32_t>(cell[1]) * 19349663u) ^
                          (static_cast<std::uint32_t>(cell[2]) * 83492791u) ^ (salt * 2654435761u);
  return h ^ (h >> 15u);
}

// The bricks as the open-addressing table the shader looks them up in, at most half full.
std::vector<LevelBrick> table_of(const std::vector<LevelBrick> &bricks) {
  std::vector<LevelBrick> table(std::bit_ceil(std::max<std::size_t>(bricks.size() * 2, 64)));
  const std::size_t mask = table.size() - 1;
  for (const LevelBrick &brick : bricks) {
    std::size_t at = mixed(brick.cell, brick.level) & mask;
    while (table[at].level != kNoLevel) {
      at = (at + 1) & mask;
    }
    table[at] = brick;
  }
  return table;
}

} // namespace

// The Vulkan side, all on the solver's thread.
class ParticleSolver::Device {
public:
  Device() : system_(made(JPH::CreateComputeSystemVK())) {
    system_->mShaderLoader = [](const char *name, JPH::Array<JPH::uint8> &data, JPH::String &error) {
      for (const shaders::Shader &shader : shaders::kParticles) {
        if (shader.name == std::string_view(name)) {
          const auto bytes = std::as_bytes(shader.words);
          data.resize(bytes.size());
          std::memcpy(data.data(), bytes.data(), bytes.size());
          return true;
        }
      }
      error = "no such shader";
      return false;
    };
    queue_ = made(system_->CreateComputeQueue());
    apply_ = shader("particles_apply");
    clear_ = shader("particles_clear");
    grid_ = shader("particles_grid");
    density_ = shader("particles_density");
    move_ = shader("particles_move");
    heads_ = made(system_->CreateComputeBuffer(Type::RWBuffer, kCells, sizeof(std::uint32_t)));
    constants_ = made(system_->CreateComputeBuffer(Type::ConstantBuffer, 1, sizeof(StepConstants)));
    put_level({});
  }

  // Runs `step` to its end. `particles` holds the last step's results and takes this one's.
  void run(const ParticleStep &step, std::vector<Particle> &particles) {
    if (step.slots > slots_) {
      grow(step.slots, particles);
    }
    if (step.level) {
      put_level(*step.level);
    }
    const auto commands = static_cast<std::uint32_t>(step.commands.size());
    upload(commands_, std::span(step.commands));
    upload(fluids_, std::span(step.fluids));
    const auto wanted = static_cast<std::uint32_t>(std::ceil((step.seconds / kLongestPass) - 1.0e-3f));
    const std::uint32_t passes = std::clamp(wanted, 1u, kMostPasses);
    auto *constants = constants_->Map<StepConstants>(JPH::ComputeBuffer::EMode::Write);
    *constants = {.particles = step.slots,
                  .commands = commands,
                  .brick_slots = brick_slots_,
                  .seconds = std::min(step.seconds / static_cast<float>(passes), kLongestPass),
                  .brick_size = kBrickSize,
                  .brick_margin = kBrickMargin,
                  .pad = {}};
    constants_->Unmap();

    if (commands != 0) {
      use(apply_);
      queue_->SetBuffer("gCommands", commands_);
      queue_->SetRWBuffer("gParticles", particles_);
      queue_->Dispatch(groups(commands));
    }
    const bool crowds = std::ranges::any_of(step.fluids, [](const FluidSettings &fluid) {
      return fluid.reach > 0;
    });
    for (std::uint32_t pass = 0; pass < passes; ++pass) {
      if (crowds) {
        find_neighbours(step.slots);
      }
      use(move_);
      queue_->SetBuffer("gFluids", fluids_);
      queue_->SetBuffer("gParticles", particles_);
      queue_->SetRWBuffer("gMoved", moved_);
      queue_->SetBuffer("gHeads", heads_);
      queue_->SetBuffer("gLinks", links_);
      queue_->SetBuffer("gDensity", densities_);
      queue_->SetBuffer("gBricks", bricks_);
      queue_->SetBuffer("gTriangles", triangles_);
      queue_->Dispatch(groups(step.slots));
      std::swap(particles_, moved_);
    }
    queue_->ScheduleReadback(readback_, particles_);
    queue_->ExecuteAndWait();
    particles.resize(slots_);
    std::memcpy(particles.data(),
                readback_->Map<Particle>(JPH::ComputeBuffer::EMode::Read),
                particles.size() * sizeof(Particle));
    readback_->Unmap();
  }

private:
  JPH::Ref<JPH::ComputeShader> shader(const char *name) {
    return made(system_->CreateComputeShader(name, kGroup));
  }
  void use(const JPH::Ref<JPH::ComputeShader> &shader) {
    queue_->SetShader(shader);
    queue_->SetConstantBuffer("gStep", constants_);
  }

  void find_neighbours(std::uint32_t slots) {
    use(clear_);
    queue_->SetRWBuffer("gHeads", heads_);
    queue_->Dispatch(kCells / kGroup);
    use(grid_);
    queue_->SetBuffer("gFluids", fluids_);
    queue_->SetBuffer("gParticles", particles_);
    queue_->SetRWBuffer("gHeads", heads_);
    queue_->SetRWBuffer("gLinks", links_);
    queue_->Dispatch(groups(slots));
    use(density_);
    queue_->SetBuffer("gFluids", fluids_);
    queue_->SetBuffer("gParticles", particles_);
    queue_->SetBuffer("gHeads", heads_);
    queue_->SetBuffer("gLinks", links_);
    queue_->SetRWBuffer("gDensity", densities_);
    queue_->Dispatch(groups(slots));
  }

  // Room for `slots` particles, the old ones kept.
  void grow(std::uint32_t slots, std::vector<Particle> &particles) {
    slots_ = std::bit_ceil(std::max(slots, kFewestSlots));
    particles.resize(slots_);
    particles_ = made(system_->CreateComputeBuffer(Type::RWBuffer, slots_, sizeof(Particle), particles.data()));
    moved_ = made(system_->CreateComputeBuffer(Type::RWBuffer, slots_, sizeof(Particle), particles.data()));
    links_ = made(system_->CreateComputeBuffer(Type::RWBuffer, slots_, 4 * sizeof(std::uint32_t)));
    densities_ = made(system_->CreateComputeBuffer(Type::RWBuffer, slots_, 2 * sizeof(float)));
    readback_ = made(system_->CreateComputeBuffer(Type::ReadbackBuffer, slots_, sizeof(Particle)));
  }

  void put_level(const LevelPiece &level) {
    const std::vector<LevelBrick> table = table_of(level.bricks);
    brick_slots_ = static_cast<std::uint32_t>(table.size());
    upload(bricks_, std::span(table));
    upload(triangles_, std::span(level.triangles));
  }

  // `values` in `buffer`, which grows to hold them and is never empty.
  template <class T> void upload(Buffer &buffer, std::span<const T> values) {
    if (buffer == nullptr || buffer->GetSize() < values.size()) {
      buffer = made(system_->CreateComputeBuffer(
          Type::UploadBuffer, std::bit_ceil(std::max<std::size_t>(values.size(), 64)), sizeof(T)));
    }
    if (!values.empty()) {
      std::memcpy(buffer->Map<T>(JPH::ComputeBuffer::EMode::Write), values.data(), values.size_bytes());
      buffer->Unmap();
    }
  }

  JPH::Ref<JPH::ComputeSystem> system_;
  JPH::Ref<JPH::ComputeQueue> queue_;
  JPH::Ref<JPH::ComputeShader> apply_;
  JPH::Ref<JPH::ComputeShader> clear_;
  JPH::Ref<JPH::ComputeShader> grid_;
  JPH::Ref<JPH::ComputeShader> density_;
  JPH::Ref<JPH::ComputeShader> move_;
  Buffer constants_;
  Buffer commands_;
  Buffer fluids_;
  Buffer particles_;
  Buffer moved_;
  Buffer readback_;
  Buffer heads_;
  Buffer links_;
  Buffer densities_;
  Buffer bricks_;
  Buffer triangles_;
  std::uint32_t slots_ = 0;
  std::uint32_t brick_slots_ = 0;
};

ParticleSolver::ParticleSolver()
    : worker_([this] {
        work();
      }) {}

ParticleSolver::~ParticleSolver() {
  {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [&] {
      return phase_ != Phase::kRunning;
    });
    phase_ = Phase::kClosing;
  }
  changed_.notify_all();
  worker_.join();
}

bool ParticleSolver::idle() const {
  const std::scoped_lock lock(mutex_);
  return phase_ == Phase::kIdle;
}

void ParticleSolver::start(ParticleStep step) {
  {
    const std::scoped_lock lock(mutex_);
    if (phase_ != Phase::kIdle) {
      throw std::logic_error("a particle step was started before the last one was taken");
    }
    step_ = std::move(step);
    phase_ = Phase::kRunning;
  }
  changed_.notify_all();
}

bool ParticleSolver::take_locked(std::vector<Particle> &particles) {
  if (phase_ == Phase::kFailed) {
    throw std::runtime_error("the GPU cannot move particles: " + error_);
  }
  if (phase_ != Phase::kDone) {
    return false;
  }
  particles = results_;
  phase_ = Phase::kIdle;
  return true;
}

bool ParticleSolver::take(std::vector<Particle> &particles) {
  const std::scoped_lock lock(mutex_);
  return take_locked(particles);
}

void ParticleSolver::wait(std::vector<Particle> &particles) {
  std::unique_lock lock(mutex_);
  changed_.wait(lock, [&] {
    return phase_ != Phase::kRunning;
  });
  (void)take_locked(particles);
}

ParticleTiming ParticleSolver::timing() const {
  const std::scoped_lock lock(mutex_);
  return timing_;
}

void ParticleSolver::work() {
  std::unique_lock lock(mutex_);
  try {
    lock.unlock();
    Device device;
    lucent::info("physics", "particles move on the GPU");
    lock.lock();
    for (;;) {
      changed_.wait(lock, [&] {
        return phase_ == Phase::kRunning || phase_ == Phase::kClosing;
      });
      if (phase_ == Phase::kClosing) {
        lock.unlock();
        return;
      }
      lock.unlock();
      const auto begin = std::chrono::steady_clock::now();
      device.run(step_, results_); // both are this thread's while the phase is kRunning
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
      lock.lock();
      ++timing_.steps;
      timing_.seconds += seconds;
      phase_ = Phase::kDone;
      changed_.notify_all();
    }
  } catch (const std::exception &error) {
    lucent::warn("physics", "the GPU cannot move particles: {}", error.what());
    if (!lock.owns_lock()) {
      lock.lock();
    }
    error_ = error.what();
    if (phase_ != Phase::kClosing) {
      phase_ = Phase::kFailed;
    }
    changed_.notify_all();
  }
}

} // namespace bl2::physics
