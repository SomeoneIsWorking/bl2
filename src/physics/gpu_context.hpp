#pragma once

#include "physics/solver_data.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Compute/ComputeBuffer.h>
#include <Jolt/Compute/ComputeQueue.h>
#include <Jolt/Compute/ComputeShader.h>
#include <Jolt/Compute/ComputeSystem.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace bl2::physics {

using GpuBuffer = JPH::Ref<JPH::ComputeBuffer>;
using GpuShader = JPH::Ref<JPH::ComputeShader>;
using BufferType = JPH::ComputeBuffer::EType;

inline constexpr std::uint32_t kGroup = 64; // a shader's invocations in one group

// The shaders' constants, for one piece of a step (shaders/step.glsl).
struct StepConstants {
  std::uint32_t slots = 0; // particles or vertices in use, from 0
  std::uint32_t commands = 0;
  std::uint32_t brick_slots = 0;
  float seconds = 0; // of the piece
  float brick_size = kBrickSize;
  float brick_margin = kBrickMargin;
  float after = 0;          // seconds from the piece's end to the step's
  std::uint32_t moving = 0; // shapes that move
  std::uint32_t cuts = 0;   // pieces a cloth's shader cuts the step into
  std::uint32_t fields = 0; // force fields
  std::array<std::uint32_t, 2> pad{};
};

inline std::uint32_t groups(std::uint32_t items) {
  return (items + kGroup - 1) / kGroup;
}

// The Vulkan side the passes share: device, queue, and the buffers of what everything collides with. All of it
// belongs to the solver's thread.
class GpuContext {
public:
  GpuContext();

  [[nodiscard]] GpuShader shader(const char *name);
  // A buffer on the GPU, with `values` in it when given.
  [[nodiscard]] GpuBuffer make(BufferType type, std::size_t count, std::size_t stride, const void *values = nullptr);

  // `values` in `buffer`, which grows to hold them and is never empty.
  template <class T> void upload(GpuBuffer &buffer, std::span<const T> values) {
    if (buffer == nullptr || buffer->GetSize() < values.size()) {
      buffer = make(BufferType::UploadBuffer, std::bit_ceil(std::max<std::size_t>(values.size(), kGroup)), sizeof(T));
    }
    if (!values.empty()) {
      std::memcpy(buffer->Map<T>(JPH::ComputeBuffer::EMode::Write), values.data(), values.size_bytes());
      buffer->Unmap();
    }
  }
  // The first `count` values of `buffer`, once run() is back.
  template <class T> static void read(const GpuBuffer &buffer, std::size_t count, std::vector<T> &values) {
    values.resize(count);
    if (count != 0) {
      std::memcpy(values.data(), buffer->Map<T>(JPH::ComputeBuffer::EMode::Read), count * sizeof(T));
      buffer->Unmap();
    }
  }

  // What the step collides with and is pushed by.
  void put_surroundings(const SolverStep &step);

  // The next dispatch's shader and constants; what they collide with is filled in here.
  void use(const GpuShader &shader, StepConstants constants);
  // The level and the moving shapes, for a shader that includes surroundings.glsl.
  void use_surroundings();
  // One of the shader's invocations for each item, or one group.
  void dispatch(std::uint32_t items) {
    queue_->Dispatch(groups(items));
  }
  void dispatch_groups(std::uint32_t count) {
    queue_->Dispatch(count);
  }
  void run();

  [[nodiscard]] JPH::ComputeQueue &queue() {
    return *queue_;
  }

private:
  JPH::Ref<JPH::ComputeSystem> system_;
  JPH::Ref<JPH::ComputeQueue> queue_;
  std::vector<GpuBuffer> constants_; // one for each use() since the last run()
  std::size_t used_ = 0;
  GpuBuffer bricks_;
  GpuBuffer triangles_;
  GpuBuffer shapes_;
  GpuBuffer planes_;
  GpuBuffer fields_;
  std::uint32_t brick_slots_ = 0;
  std::uint32_t moving_ = 0;
  std::uint32_t field_count_ = 0;
};

} // namespace bl2::physics
