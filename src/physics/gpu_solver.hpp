#pragma once

#include "physics/solver_data.hpp"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace bl2::physics {

struct SolverTiming {
  std::uint64_t steps = 0;
  double seconds = 0; // from handing work to the GPU to its answer
};

// Moves particles and cloth on the GPU, through Vulkan compute shaders, on a thread of its own: the caller hands over
// a step and picks up its results once they are back, and never waits for the GPU.
class GpuSolver {
public:
  GpuSolver();
  ~GpuSolver();
  GpuSolver(const GpuSolver &) = delete;
  GpuSolver &operator=(const GpuSolver &) = delete;
  GpuSolver(GpuSolver &&) = delete;
  GpuSolver &operator=(GpuSolver &&) = delete;

  // Whether a step may be started: the last one's results were taken.
  [[nodiscard]] bool idle() const;
  void start(SolverStep step);
  // Copies the finished step's results into `results`. False while none has finished. Throws std::runtime_error
  // when the GPU cannot be used.
  bool take(SolverResults &results);
  // The same, waiting for it.
  void wait(SolverResults &results);
  [[nodiscard]] SolverTiming timing() const;

private:
  enum class Phase : std::uint8_t { kIdle, kRunning, kDone, kFailed, kClosing };

  void work();
  bool take_locked(SolverResults &results);

  mutable std::mutex mutex_;
  std::condition_variable changed_;
  Phase phase_ = Phase::kIdle;
  SolverStep step_;
  SolverResults results_;
  std::string error_;
  SolverTiming timing_;
  std::thread worker_;
};

} // namespace bl2::physics
