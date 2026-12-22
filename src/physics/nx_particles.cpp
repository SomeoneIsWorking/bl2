#include "physics/nx_particles.hpp"

#include "physics/level_bricks.hpp"
#include "physics/nx_world.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace bl2::physics {
namespace {

// How far ahead of a particle its surroundings are made, in seconds.
constexpr float kLookAhead = 0.05f;
// How near a moving shape is looked for, in metres.
constexpr float kReachOut = 0.5f;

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

void NxParticles::add(NxFluid &fluid) {
  fluid.first_slot = first_gap(fluids_, fluid.limit);
  slots_ = std::max(slots_, fluid.first_slot + fluid.limit);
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
  commands_.put({.particle = particle, .slot = slot});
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

void NxParticles::take_results(const std::vector<Particle> &results) {
  for (NxFluid *fluid : fluids_) {
    if (fluid == nullptr) {
      continue;
    }
    for (NxParticle &particle : fluid->particles) {
      if (particle.born <= started_) {
        particle.now = results.at(fluid->first_slot + particle.id);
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

void NxParticles::advance(float seconds) {
  std::size_t count = 0;
  for (NxFluid *fluid : fluids_) {
    if (fluid == nullptr) {
      continue;
    }
    keep_reserve(*fluid);
    for (NxParticle &particle : fluid->particles) {
      particle.life -= seconds;
      if (particle.born > started_) { // the GPU has not had it yet
        particle.now.position = ahead(particle.now, seconds);
      }
    }
    count += fluid->particles.size();
  }
  most_ = std::max(most_, count);
}

bool NxParticles::busy() const {
  return !commands_.empty() || std::ranges::any_of(fluids_, [](const NxFluid *fluid) {
    return fluid != nullptr && std::ranges::any_of(fluid->particles, [](const NxParticle &particle) {
             return moves(particle.now);
           });
  });
}

bool NxParticles::any() const {
  return std::ranges::any_of(fluids_, [](const NxFluid *fluid) {
    return fluid != nullptr && !fluid->particles.empty();
  });
}

void NxParticles::add_places(std::vector<JPH::AABox> &places) const {
  for (const NxFluid *fluid : fluids_) {
    if (fluid == nullptr || fluid->settings.level == kNoLevel || fluid->particles.empty()) {
      continue;
    }
    JPH::AABox box;
    for (const NxParticle &particle : fluid->particles) {
      box.Encapsulate(JPH::Vec3(particle.now.position[0], particle.now.position[1], particle.now.position[2]));
    }
    box.ExpandBy(JPH::Vec3::sReplicate(kReachOut));
    places.push_back(box);
  }
}

FluidStep NxParticles::take_step() {
  want_level();
  ++started_;
  return {.slots = slots_, .commands = commands_.take(), .fluids = settings()};
}

} // namespace bl2::physics
