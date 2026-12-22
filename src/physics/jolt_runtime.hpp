#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>

namespace bl2::physics {

// What every Jolt world of the process shares: its type registry, worker threads and step memory.
class JoltRuntime {
public:
  static JoltRuntime &instance();
  JoltRuntime(const JoltRuntime &) = delete;
  JoltRuntime &operator=(const JoltRuntime &) = delete;
  JoltRuntime(JoltRuntime &&) = delete;
  JoltRuntime &operator=(JoltRuntime &&) = delete;

  [[nodiscard]] JPH::JobSystem &jobs() {
    return *jobs_;
  }
  [[nodiscard]] JPH::TempAllocator &memory() {
    return *memory_;
  }

private:
  JoltRuntime();
  ~JoltRuntime() = default;

  // Made once and kept until the process ends, which is by _Exit.
  JPH::JobSystem *jobs_;
  JPH::TempAllocator *memory_;
};

} // namespace bl2::physics
