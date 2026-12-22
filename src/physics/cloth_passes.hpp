#pragma once

#include "physics/gpu_context.hpp"

#include <vector>

namespace bl2::physics {

// The cloths' part of a step on the GPU: one dispatch, with a group of invocations for each cloth.
class ClothPasses {
public:
  explicit ClothPasses(GpuContext &gpu);

  // Queues the step; `vertices` holds the last one's results.
  void queue(const ClothStep &step, float seconds, std::vector<ClothVertex> &vertices);
  // Its results, once the GPU has run it.
  void finish(std::vector<ClothVertex> &vertices, std::vector<float> &stretch);

private:
  void put_edges(const ClothEdges &edges);
  // Room for `slots` vertices, the old ones kept.
  void grow(std::uint32_t slots, std::vector<ClothVertex> &vertices);

  GpuContext &gpu_;
  GpuShader apply_;
  GpuShader step_;
  GpuBuffer commands_;
  GpuBuffer inputs_;
  GpuBuffer cloths_;
  GpuBuffer vertices_;
  GpuBuffer runs_;
  GpuBuffer edges_;
  GpuBuffer stretch_;
  GpuBuffer vertices_back_;
  GpuBuffer stretch_back_;
  std::uint32_t slots_ = 0;
  std::uint32_t edge_count_ = 0;
  bool queued_ = false;
};

} // namespace bl2::physics
