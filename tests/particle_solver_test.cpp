// The particle solver on the GPU against scenes whose outcome is known.
#include "physics/particle_solver.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Memory.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <utility>
#include <vector>

namespace {

using namespace bl2::physics;

constexpr float kStep = 1.0f / 60.0f;
constexpr float kRadius = 0.02f;

int failures = 0;

void check(bool holds, const char *what, float value) {
  std::printf("%s  %s (%.4f)\n", holds ? "ok  " : "FAIL", what, static_cast<double>(value));
  failures += holds ? 0 : 1;
}

// A square floor of the level at height 0, or tilted by `slope`, in every brick within 4 m.
LevelPiece floor_of(float slope) {
  constexpr float kHalf = 8;
  LevelPiece level;
  const float rise = kHalf * slope;
  level.triangles = {
      {.corner = {-kHalf, -rise, -kHalf, 0}, .edge1 = {0, 0, 2 * kHalf, 0}, .edge2 = {2 * kHalf, 2 * rise, 0, 0}},
      {.corner = {kHalf, rise, kHalf, 0}, .edge1 = {0, 0, -2 * kHalf, 0}, .edge2 = {-2 * kHalf, -2 * rise, 0, 0}}};
  for (int x = -4; x < 4; ++x) {
    for (int y = -4; y < 4; ++y) {
      for (int z = -4; z < 4; ++z) {
        level.bricks.push_back({.cell = {x, y, z}, .level = 0, .first = 0, .count = 2});
      }
    }
  }
  return level;
}

FluidSettings chips() {
  return {.acceleration = {0, -9.81f, 0},
          .radius = kRadius,
          .restitution = 0.4f,
          .dynamic_friction = 0.6f,
          .static_friction = 0.8f,
          .motion_limit = 1,
          .level = 0};
}

ParticleCommand at(std::uint32_t slot, Real3 position, Real3 velocity) {
  return {.particle = {.position = position, .fluid = 0, .velocity = velocity}, .slot = slot};
}

float length(const Real3 &v) {
  return std::sqrt((v[0] * v[0]) + (v[1] * v[1]) + (v[2] * v[2]));
}

std::vector<Particle> run(ParticleStep first, int steps) {
  ParticleSolver solver;
  std::vector<Particle> particles;
  const std::uint32_t slots = first.slots;
  const std::vector<FluidSettings> fluids = first.fluids;
  first.seconds = kStep;
  solver.start(std::move(first));
  solver.wait(particles);
  for (int i = 1; i < steps; ++i) {
    solver.start({.seconds = kStep, .slots = slots, .commands = {}, .fluids = fluids, .level = {}});
    solver.wait(particles);
  }
  const ParticleTiming timing = solver.timing();
  std::printf("      %u slots, %.3f ms a step\n", slots, 1000 * timing.seconds / static_cast<double>(timing.steps));
  return particles;
}

void falls_freely() {
  FluidSettings free = chips();
  free.level = kNoLevel;
  const auto particles =
      run({.slots = 1, .commands = {at(0, {0, 5, 0}, {1, 0, 0})}, .fluids = {free}, .level = {}}, 60);
  // Sixty steps of v += g dt, x += v dt.
  check(std::abs(particles[0].position[1] - (5 - (9.81f * kStep * kStep * 60 * 61 / 2))) < 1.0e-3f,
        "free fall height",
        particles[0].position[1]);
  check(std::abs(particles[0].position[0] - 1) < 1.0e-3f, "free fall drift", particles[0].position[0]);
}

void rests_on_the_floor() {
  std::vector<ParticleCommand> commands;
  for (std::uint32_t i = 0; i < 1000; ++i) {
    const auto a = static_cast<float>(i);
    commands.push_back(
        at(i, {std::sin(a), 0.5f + (0.002f * a), std::cos(a)}, {std::sin(a * 7) * 3, -10, std::cos(a * 5) * 3}));
  }
  const auto particles = run({.slots = 1000, .commands = commands, .fluids = {chips()}, .level = floor_of(0)}, 300);
  float lowest = 1.0e9f;
  float highest = -1.0e9f;
  float fastest = 0;
  for (std::uint32_t i = 0; i < 1000; ++i) {
    lowest = std::min(lowest, particles[i].position[1]);
    highest = std::max(highest, particles[i].position[1]);
    fastest = std::max(fastest, length(particles[i].velocity));
  }
  check(lowest > kRadius - 1.0e-3f, "none sank", lowest);
  check(highest < kRadius + 2.0e-3f, "none hovers", highest);
  check(fastest == 0, "all at rest", fastest);
  check(particles[0].normal[1] > 0.999f, "the floor faces up", particles[0].normal[1]);
}

void holds_on_a_slope() {
  // Static friction 0.8 holds on a slope of 0.5 and not on one of 1.5.
  const auto held =
      run({.slots = 1, .commands = {at(0, {0, 0.05f, 0}, {})}, .fluids = {chips()}, .level = floor_of(0.5f)}, 60);
  check(length(held[0].velocity) < 0.05f, "holds on a gentle slope", length(held[0].velocity));
  const auto slid =
      run({.slots = 1, .commands = {at(0, {0, 0.05f, 0}, {})}, .fluids = {chips()}, .level = floor_of(1.5f)}, 60);
  check(length(slid[0].velocity) > 1, "slides down a steep one", length(slid[0].velocity));
}

void stops_a_bullet() {
  const auto particles =
      run({.slots = 1, .commands = {at(0, {0, 3, 0}, {0, -200, 0})}, .fluids = {chips()}, .level = floor_of(0)}, 120);
  check(particles[0].position[1] > 0, "a fast one does not tunnel", particles[0].position[1]);
}

void waits_for_the_level() {
  auto level = floor_of(0);
  const auto particles =
      run({.slots = 1, .commands = {at(0, {0.5f, 6, 0.5f}, {0, -1, 0})}, .fluids = {chips()}, .level = level}, 30);
  check(particles[0].state == ParticleState::kHeld && particles[0].position[1] == 6,
        "waits where no brick is known",
        particles[0].position[1]);
}

void pours_a_puddle() {
  constexpr float kSpacing = 0.05f;
  FluidSettings water = chips();
  water.radius = kSpacing / 2;
  water.restitution = 0;
  water.dynamic_friction = 0.3f;
  water.static_friction = 0.3f;
  water.reach = 2 * kSpacing;
  water.viscosity = 0.1f;
  std::vector<ParticleCommand> commands;
  for (std::uint32_t i = 0; i < 1024; ++i) {
    commands.push_back(at(i,
                          {kSpacing * static_cast<float>(i % 8),
                           0.1f + (kSpacing * static_cast<float>(i / 64)),
                           kSpacing * static_cast<float>((i / 8) % 8)},
                          {}));
  }
  const auto particles = run({.slots = 1024, .commands = commands, .fluids = {water}, .level = floor_of(0)}, 240);
  float sum = 0;
  float highest = 0;
  float widest = 0;
  float fastest = 0;
  bool finite = true;
  for (std::uint32_t i = 0; i < 1024; ++i) {
    const Particle &p = particles[i];
    finite = finite && std::isfinite(length(p.position)) && std::isfinite(length(p.velocity));
    sum += p.position[1];
    highest = std::max(highest, p.position[1]);
    widest = std::max(widest, std::hypot(p.position[0] - 0.2f, p.position[2] - 0.2f));
    fastest = std::max(fastest, length(p.velocity));
  }
  check(finite, "a poured column stays finite", fastest);
  check(sum / 1024 < 0.2f, "it spreads low", sum / 1024);
  check(highest < 0.5f, "nothing is thrown up", highest);
  check(widest > 0.4f && widest < 4, "it spreads out", widest);
  check(fastest < 0.5f, "it calms down", fastest);
}

} // namespace

int main() {
  JPH::RegisterDefaultAllocator();
  try {
    falls_freely();
    rests_on_the_floor();
    holds_on_a_slope();
    stops_a_bullet();
    waits_for_the_level();
    pours_a_puddle();
  } catch (const std::exception &error) {
    std::printf("FAIL  %s\n", error.what());
    return 1;
  }
  return failures == 0 ? 0 : 1;
}
