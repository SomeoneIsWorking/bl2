#include "physics/jolt_runtime.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <lucent/log.h>

#include <algorithm>
#include <thread>

namespace bl2::physics {
namespace {

constexpr JPH::uint kStepBytes = 64u * 1024 * 1024;
// The game's own threads and the renderer keep the rest of the processor.
constexpr unsigned kMostWorkers = 4;

} // namespace

JoltRuntime &JoltRuntime::instance() {
  static JoltRuntime runtime;
  return runtime;
}

JoltRuntime::JoltRuntime() {
  JPH::RegisterDefaultAllocator();
  JPH::Factory::sInstance = new JPH::Factory();
  JPH::RegisterTypes();
  const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 2, 1u, kMostWorkers);
  jobs_ = new JPH::JobSystemThreadPool(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, static_cast<int>(workers));
  memory_ = new JPH::TempAllocatorImplWithMallocFallback(kStepBytes);
  lucent::info("physics", "Jolt steps on {} worker threads", workers);
}

} // namespace bl2::physics
