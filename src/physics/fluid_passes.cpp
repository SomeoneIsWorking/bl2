#include "physics/fluid_passes.hpp"

#include <cmath>
#include <utility>

namespace bl2::physics {
namespace {

constexpr std::uint32_t kCells = 16384; // of the shaders' neighbour grid
constexpr std::uint32_t kFewestSlots = 1024;
// The longest stretch one pass moves; a step is cut into as many as it takes.
constexpr float kLongestPass = 1.0f / 60.0f;
constexpr std::uint32_t kMostPasses = 4;

} // namespace

FluidPasses::FluidPasses(GpuContext &gpu)
    : gpu_(gpu), apply_(gpu.shader("particles_apply")), clear_(gpu.shader("particles_clear")),
      grid_(gpu.shader("particles_grid")), density_(gpu.shader("particles_density")),
      move_(gpu.shader("particles_move")), heads_(gpu.make(BufferType::RWBuffer, kCells, sizeof(std::uint32_t))) {}

void FluidPasses::queue(const FluidStep &step, float seconds, std::vector<Particle> &particles) {
  queued_ = step.slots != 0;
  if (!queued_) {
    return;
  }
  if (step.slots > slots_) {
    grow(step.slots, particles);
  }
  gpu_.upload(commands_, std::span(step.commands));
  gpu_.upload(fluids_, std::span(step.fluids));
  const auto wanted = static_cast<std::uint32_t>(std::ceil((seconds / kLongestPass) - 1.0e-3f));
  const std::uint32_t passes = std::clamp(wanted, 1u, kMostPasses);
  StepConstants constants{.slots = step.slots,
                          .commands = static_cast<std::uint32_t>(step.commands.size()),
                          .seconds = std::min(seconds / static_cast<float>(passes), kLongestPass)};
  JPH::ComputeQueue &queue = gpu_.queue();
  if (constants.commands != 0) {
    gpu_.use(apply_, constants);
    queue.SetBuffer("gCommands", commands_);
    queue.SetRWBuffer("gParticles", particles_);
    gpu_.dispatch(constants.commands);
  }
  const bool crowds = std::ranges::any_of(step.fluids, [](const FluidSettings &fluid) {
    return fluid.reach > 0;
  });
  for (std::uint32_t left = passes; left > 0; --left) {
    constants.after = static_cast<float>(left - 1) * constants.seconds;
    if (crowds) {
      find_neighbours(constants);
    }
    gpu_.use(move_, constants);
    gpu_.use_surroundings();
    queue.SetBuffer("gFluids", fluids_);
    queue.SetBuffer("gParticles", particles_);
    queue.SetRWBuffer("gMoved", moved_);
    queue.SetBuffer("gHeads", heads_);
    queue.SetBuffer("gLinks", links_);
    queue.SetBuffer("gDensity", densities_);
    gpu_.dispatch(step.slots);
    std::swap(particles_, moved_);
  }
  queue.ScheduleReadback(readback_, particles_);
}

void FluidPasses::finish(std::vector<Particle> &particles) {
  if (queued_) {
    GpuContext::read(readback_, slots_, particles);
  }
}

void FluidPasses::find_neighbours(const StepConstants &constants) {
  JPH::ComputeQueue &queue = gpu_.queue();
  gpu_.use(clear_, constants);
  queue.SetRWBuffer("gHeads", heads_);
  gpu_.dispatch(kCells);
  gpu_.use(grid_, constants);
  queue.SetBuffer("gFluids", fluids_);
  queue.SetBuffer("gParticles", particles_);
  queue.SetRWBuffer("gHeads", heads_);
  queue.SetRWBuffer("gLinks", links_);
  gpu_.dispatch(constants.slots);
  gpu_.use(density_, constants);
  queue.SetBuffer("gFluids", fluids_);
  queue.SetBuffer("gParticles", particles_);
  queue.SetBuffer("gHeads", heads_);
  queue.SetBuffer("gLinks", links_);
  queue.SetRWBuffer("gDensity", densities_);
  gpu_.dispatch(constants.slots);
}

void FluidPasses::grow(std::uint32_t slots, std::vector<Particle> &particles) {
  slots_ = std::bit_ceil(std::max(slots, kFewestSlots));
  particles.resize(slots_);
  particles_ = gpu_.make(BufferType::RWBuffer, slots_, sizeof(Particle), particles.data());
  moved_ = gpu_.make(BufferType::RWBuffer, slots_, sizeof(Particle), particles.data());
  links_ = gpu_.make(BufferType::RWBuffer, slots_, 4 * sizeof(std::uint32_t));
  densities_ = gpu_.make(BufferType::RWBuffer, slots_, 2 * sizeof(float));
  readback_ = gpu_.make(BufferType::ReadbackBuffer, slots_, sizeof(Particle));
}

} // namespace bl2::physics
