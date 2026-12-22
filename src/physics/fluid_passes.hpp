#pragma once

#include "physics/gpu_context.hpp"

#include <vector>

namespace bl2::physics {

// The fluids' part of a step on the GPU.
class FluidPasses {
public:
  explicit FluidPasses(GpuContext &gpu);

  // Queues the step; `particles` holds the last one's results.
  void queue(const FluidStep &step, float seconds, std::vector<Particle> &particles);
  // Its particles, once the GPU has run it.
  void finish(std::vector<Particle> &particles);

private:
  void find_neighbours(const StepConstants &constants);
  // Room for `slots` particles, the old ones kept.
  void grow(std::uint32_t slots, std::vector<Particle> &particles);

  GpuContext &gpu_;
  GpuShader apply_;
  GpuShader clear_;
  GpuShader grid_;
  GpuShader density_;
  GpuShader move_;
  GpuBuffer commands_;
  GpuBuffer fluids_;
  GpuBuffer particles_;
  GpuBuffer moved_;
  GpuBuffer readback_;
  GpuBuffer heads_;
  GpuBuffer links_;
  GpuBuffer densities_;
  std::uint32_t slots_ = 0;
  bool queued_ = false;
};

} // namespace bl2::physics
