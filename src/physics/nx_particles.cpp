#include "physics/nx_particles.hpp"

#include "physics/nx_world.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <exception>
#include <numeric>
#include <utility>

namespace bl2::physics {
namespace {

// The most a late step catches up with, in seconds.
constexpr float kLongestStep = 1.0f / 15.0f;
// How far ahead of a particle its surroundings are made, in seconds.
constexpr float kLookAhead = 0.05f;

Real3 ahead(const Particle &particle, float seconds) {
  Real3 at = particle.position;
  for (std::size_t axis = 0; axis < at.size(); ++axis) {
    at.at(axis) += particle.velocity.at(axis) * seconds;
  }
  return at;
}

bool moves(const Particle &particle) {
  return particle.state != ParticleState::kTouching || particle.velocity != Real3{};
}

} // namespace

NxParticles::NxParticles(NxWorld &world) : world_(world), level_(world) {}

void NxParticles::add(NxFluid &fluid) {
  // The first gap between the other fluids' slots that holds it.
  std::vector<const NxFluid *> placed;
  std::ranges::copy_if(fluids_, std::back_inserter(placed), [](const NxFluid *f) {
    return f != nullptr;
  });
  std::ranges::sort(placed, {}, &NxFluid::first_slot);
  fluid.first_slot = 0;
  for (const NxFluid *other : placed) {
    if (other->first_slot - fluid.first_slot >= fluid.limit) {
      break;
    }
    fluid.first_slot = other->first_slot + other->limit;
  }
  slots_ = std::max(slots_, fluid.first_slot + fluid.limit);
  command_of_slot_.resize(slots_);
  fluid.free_ids.resize(fluid.limit);
  std::iota(fluid.free_ids.rbegin(), fluid.free_ids.rend(), 0u); // the lowest is taken first
  const auto gap = std::ranges::find(fluids_, nullptr);
  fluid.index = static_cast<std::uint32_t>(gap - fluids_.begin());
  if (gap == fluids_.end()) {
    fluids_.push_back(&fluid);
  } else {
    *gap = &fluid;
  }
}

void NxParticles::remove(NxFluid &fluid) {
  clear(fluid);
  fluids_.at(fluid.index) = nullptr;
}

void NxParticles::command(NxFluid &fluid, std::uint32_t id, const Particle &particle) {
  const std::uint32_t slot = fluid.first_slot + id;
  std::uint32_t &place = command_of_slot_.at(slot);
  // The GPU runs a step's commands in no order, so a slot has one: the last.
  if (place == 0) {
    commands_.emplace_back();
    place = static_cast<std::uint32_t>(commands_.size());
  }
  commands_.at(place - 1) = {.particle = particle, .slot = slot};
}

NxParticle *NxParticles::spawn(NxFluid &fluid, const Real3 &position, const Real3 &velocity, float life) {
  if (fluid.free_ids.empty()) {
    return nullptr;
  }
  const std::uint32_t id = fluid.free_ids.back();
  fluid.free_ids.pop_back();
  const Particle particle{.position = position, .fluid = fluid.index, .velocity = velocity};
  command(fluid, id, particle);
  fluid.particles.push_back({.id = id, .life = life, .born = started_ + 1, .now = particle});
  return &fluid.particles.back();
}

void NxParticles::drop(NxFluid &fluid, std::size_t at) {
  const std::uint32_t id = fluid.particles.at(at).id;
  command(fluid, id, {});
  fluid.deleted.push_back(id);
  fluid.particles.at(at) = fluid.particles.back();
  fluid.particles.pop_back();
}

void NxParticles::erase(NxFluid &fluid, std::uint32_t id) {
  const auto found = std::ranges::find(fluid.particles, id, &NxParticle::id);
  if (found != fluid.particles.end()) {
    drop(fluid, static_cast<std::size_t>(found - fluid.particles.begin()));
  }
}

void NxParticles::clear(NxFluid &fluid) {
  while (!fluid.particles.empty()) {
    drop(fluid, fluid.particles.size() - 1);
  }
}

void NxParticles::reuse_deleted(NxFluid &fluid) {
  fluid.free_ids.insert(fluid.free_ids.end(), fluid.deleted.begin(), fluid.deleted.end());
  fluid.deleted.clear();
}

void NxParticles::keep_reserve(NxFluid &fluid) {
  const std::size_t most = fluid.limit - std::min(fluid.reserve, fluid.limit);
  if (fluid.reserve == 0 || fluid.particles.size() <= most) {
    return;
  }
  const auto surplus = static_cast<std::ptrdiff_t>(fluid.particles.size() - most);
  std::vector<std::pair<float, std::uint32_t>> by_life;
  by_life.reserve(fluid.particles.size());
  for (const NxParticle &particle : fluid.particles) {
    by_life.emplace_back(particle.life, particle.id);
  }
  std::ranges::nth_element(by_life, by_life.begin() + surplus);
  for (std::ptrdiff_t i = 0; i < surplus; ++i) {
    erase(fluid, by_life[static_cast<std::size_t>(i)].second);
  }
}

void NxParticles::collect() {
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
  for (NxFluid *fluid : fluids_) {
    if (fluid == nullptr) {
      continue;
    }
    for (NxParticle &particle : fluid->particles) {
      if (particle.born <= started_) {
        particle.now = results_.at(fluid->first_slot + particle.id);
      }
    }
  }
}

void NxParticles::want_level() {
  for (const NxFluid *fluid : fluids_) {
    if (fluid == nullptr || fluid->settings.level == kNoLevel) {
      continue;
    }
    for (const NxParticle &particle : fluid->particles) {
      if (moves(particle.now)) {
        level_.want(fluid->settings.level, particle.now.position);
        level_.want(fluid->settings.level, ahead(particle.now, kLookAhead));
        level_.want(fluid->settings.level, ahead(particle.now, 2 * kLookAhead));
      }
    }
  }
}

std::vector<FluidSettings> NxParticles::settings() const {
  std::vector<FluidSettings> all(fluids_.size());
  for (const NxFluid *fluid : fluids_) {
    if (fluid != nullptr) {
      FluidSettings &one = all.at(fluid->index);
      one = fluid->settings;
      const JPH::Vec3 gravity = fluid->weightless ? JPH::Vec3::sZero() : world_.system().GetGravity();
      one.acceleration = {gravity.GetX() + fluid->external[0],
                          gravity.GetY() + fluid->external[1],
                          gravity.GetZ() + fluid->external[2]};
    }
  }
  return all;
}

void NxParticles::step(float seconds) {
  collect();
  std::size_t count = 0;
  bool moving = false;
  for (NxFluid *fluid : fluids_) {
    if (fluid == nullptr) {
      continue;
    }
    keep_reserve(*fluid);
    for (NxParticle &particle : fluid->particles) {
      particle.life -= seconds;
      moving = moving || moves(particle.now);
      if (particle.born > started_) { // the GPU has not had it yet
        particle.now.position = ahead(particle.now, seconds);
      }
    }
    count += fluid->particles.size();
  }
  most_ = std::max(most_, count);
  waiting_ = std::min(waiting_ + seconds, kLongestStep);
  if (failed_ || !solver_.idle()) {
    return;
  }
  if (count == 0 && commands_.empty()) {
    waiting_ = 0;
    return;
  }
  want_level();
  std::optional<LevelPiece> level = level_.take_changes();
  // What lies still is woken by the ground changing under it.
  if (!moving && commands_.empty() && !level) {
    waiting_ = 0;
    return;
  }
  for (const ParticleCommand &command : commands_) {
    command_of_slot_.at(command.slot) = 0;
  }
  ++started_;
  solver_.start({.seconds = std::exchange(waiting_, 0.0f),
                 .slots = slots_,
                 .commands = std::exchange(commands_, {}),
                 .fluids = settings(),
                 .level = std::move(level)});
}

void NxParticles::report() const {
  const ParticleTiming timing = solver_.timing();
  lucent::info("physics",
               "{} particle steps on the GPU, back after {:.3f} ms each; at most {} particles",
               timing.steps,
               timing.steps == 0 ? 0.0 : 1000.0 * timing.seconds / static_cast<double>(timing.steps),
               most_);
}

} // namespace bl2::physics
