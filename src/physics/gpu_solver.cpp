#include "physics/gpu_solver.hpp"

#include "physics/cloth_passes.hpp"
#include "physics/fluid_passes.hpp"
#include "physics/gpu_context.hpp"

#include <lucent/log.h>

#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

namespace bl2::physics {

GpuSolver::GpuSolver()
    : worker_([this] {
        work();
      }) {}

GpuSolver::~GpuSolver() {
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

bool GpuSolver::idle() const {
  const std::scoped_lock lock(mutex_);
  return phase_ == Phase::kIdle;
}

void GpuSolver::start(SolverStep step) {
  {
    const std::scoped_lock lock(mutex_);
    if (phase_ != Phase::kIdle) {
      throw std::logic_error("a solver step was started before the last one was taken");
    }
    step_ = std::move(step);
    phase_ = Phase::kRunning;
  }
  changed_.notify_all();
}

bool GpuSolver::take_locked(SolverResults &results) {
  if (phase_ == Phase::kFailed) {
    throw std::runtime_error("the GPU cannot run physics: " + error_);
  }
  if (phase_ != Phase::kDone) {
    return false;
  }
  results = results_;
  phase_ = Phase::kIdle;
  return true;
}

bool GpuSolver::take(SolverResults &results) {
  const std::scoped_lock lock(mutex_);
  return take_locked(results);
}

void GpuSolver::wait(SolverResults &results) {
  std::unique_lock lock(mutex_);
  changed_.wait(lock, [&] {
    return phase_ != Phase::kRunning;
  });
  (void)take_locked(results);
}

SolverTiming GpuSolver::timing() const {
  const std::scoped_lock lock(mutex_);
  return timing_;
}

void GpuSolver::work() {
  std::unique_lock lock(mutex_);
  try {
    lock.unlock();
    GpuContext gpu;
    FluidPasses fluid(gpu);
    ClothPasses cloth(gpu);
    lucent::info("physics", "particles and cloth move on the GPU");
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
      // The step and the results are this thread's while the phase is kRunning.
      gpu.put_surroundings(step_);
      fluid.queue(step_.fluid, step_.seconds, results_.particles);
      cloth.queue(step_.cloth, step_.seconds, results_.vertices);
      gpu.run();
      fluid.finish(results_.particles);
      cloth.finish(results_.vertices, results_.stretch);
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
      lock.lock();
      ++timing_.steps;
      timing_.seconds += seconds;
      phase_ = Phase::kDone;
      changed_.notify_all();
    }
  } catch (const std::exception &error) {
    lucent::warn("physics", "the GPU cannot run physics: {}", error.what());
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
