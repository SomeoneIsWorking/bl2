#include "physics/nx_gpu_scene.hpp"

#include "physics/force_fields.hpp"
#include "physics/moving_shapes.hpp"
#include "physics/nx_world.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <exception>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace bl2::physics {
namespace {

// The most a late step catches up with, in seconds.
constexpr float kLongestStep = 1.0f / 15.0f;

} // namespace

NxGpuScene::NxGpuScene(NxWorld &world)
    : world_(world), level_(world), particles_(world, level_), cloths_(world, level_) {}

NxGpuScene *NxGpuScene::of(NxWorld &world) {
  if (world.gpu == nullptr) {
    world.gpu = std::make_unique<NxGpuScene>(world);
  }
  return world.gpu->failed_ ? nullptr : world.gpu.get();
}

void NxGpuScene::level_changed(const JPH::AABox &box) {
  level_.forget(box);
}

void NxGpuScene::collect() {
  if (failed_) {
    return;
  }
  try {
    if (!solver_.take(results_)) {
      return;
    }
  } catch (const std::exception &) { // the solver has said why
    failed_ = true;
    return;
  }
  if (with_particles_) {
    particles_.take_results(results_.particles);
  }
  if (with_cloths_) {
    cloths_.take_results(results_);
  }
}

void NxGpuScene::step(float seconds) {
  collect();
  particles_.advance(seconds);
  cloths_.advance(seconds);
  waiting_ = std::min(waiting_ + seconds, kLongestStep);
  if (failed_ || !solver_.idle()) {
    return;
  }
  std::vector<JPH::AABox> places;
  particles_.add_places(places);
  cloths_.add_places(places);
  MovingShapes moving = moving_shapes(world_, level_, places);
  most_shapes_ = std::max(most_shapes_, moving.shapes.size());
  FieldsNear pushing = fields_near(world_, level_, places);
  most_fields_ = std::max(most_fields_, pushing.fields.fields.size());
  const bool disturbed = pushing.stirred || std::ranges::any_of(moving.shapes, [](const MovingShape &shape) {
                           return shape.velocity != Real3{} || shape.spin != Real3{};
                         });
  if (disturbed) {
    cloths_.wake_all();
  }
  with_particles_ = particles_.busy() || (disturbed && particles_.any());
  with_cloths_ = cloths_.busy();
  if (!with_particles_ && !with_cloths_ && !level_.changed()) {
    waiting_ = 0;
    return;
  }
  SolverStep step;
  step.seconds = std::exchange(waiting_, 0.0f);
  step.moving = std::move(moving);
  step.fields = std::move(pushing.fields);
  // What lies still is woken by the ground changing under it.
  with_particles_ = with_particles_ || (level_.changed() && particles_.any());
  if (with_particles_) {
    step.fluid = particles_.take_step();
  }
  if (with_cloths_) {
    step.cloth = cloths_.take_step();
  }
  step.level = level_.take_changes(); // after both have asked for what is near them
  solver_.start(std::move(step));
}

void NxGpuScene::report() const {
  const SolverTiming timing = solver_.timing();
  lucent::info("physics",
               "{} steps on the GPU, back after {:.3f} ms each; at most {} particles, {} moving shapes and {} force "
               "fields near them or cloth; cloth torn {} times",
               timing.steps,
               timing.steps == 0 ? 0.0 : 1000.0 * timing.seconds / static_cast<double>(timing.steps),
               particles_.most(),
               most_shapes_,
               most_fields_,
               cloths_.tears());
}

} // namespace bl2::physics
