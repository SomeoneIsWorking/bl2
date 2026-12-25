// The GPU solver against scenes whose outcome is known.
#include "physics/cloth_mesh.hpp"
#include "physics/gpu_solver.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Memory.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <optional>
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

struct Pour {
  std::uint32_t slots;
  std::vector<ParticleCommand> commands;
  std::vector<FluidSettings> fluids;
  std::optional<LevelPiece> level;
  MovingShapes moving;
  ForceFields fields;
};

void report(std::uint32_t slots, const SolverTiming &timing) {
  std::printf("      %u slots, %.3f ms a step\n", slots, 1000 * timing.seconds / static_cast<double>(timing.steps));
}

std::vector<Particle> run(const Pour &pour, int steps) {
  GpuSolver solver;
  SolverResults results;
  for (int i = 0; i < steps; ++i) {
    SolverStep step{.seconds = kStep, .moving = pour.moving, .fields = pour.fields};
    step.fluid = {.slots = pour.slots, .fluids = pour.fluids};
    if (i == 0) {
      step.fluid.commands = pour.commands;
      step.level = pour.level;
    }
    solver.start(std::move(step));
    solver.wait(results);
  }
  report(pour.slots, solver.timing());
  return results.particles;
}

void falls_freely() {
  FluidSettings free = chips();
  free.level = kNoLevel;
  const auto particles = run({.slots = 1, .commands = {at(0, {0, 5, 0}, {1, 0, 0})}, .fluids = {free}}, 60);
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
  // Where it settled in the first second is where it stays.
  FluidSettings slippery = chips();
  slippery.static_friction = slippery.dynamic_friction = 0.05f;
  const auto lying = [&slippery](std::uint32_t steps) {
    return run({.slots = 1,
                .commands = {at(0, {0, 0.05f, 0}, {1, 0, 0})},
                .fluids = {slippery},
                .level = floor_of(0.3f)},
               steps)[0]
        .position;
  };
  const float crept = std::abs(lying(360)[0] - lying(60)[0]);
  check(crept < 1.0e-3f, "does not creep down it", crept);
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
  commands.reserve(1024);
  for (std::uint32_t i = 0; i < 1024; ++i) {
    const std::uint32_t layer = i / 64;
    commands.push_back(at(i,
                          {kSpacing * static_cast<float>(i % 8),
                           0.1f + (kSpacing * static_cast<float>(layer)),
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

// A ball rolls through a chip that lies in its way.
void is_pushed_by_a_body() {
  Pour pour{.slots = 1, .commands = {at(0, {0, kRadius, 0}, {})}, .fluids = {chips()}, .level = floor_of(0)};
  pour.moving.shapes = {{.centre = {-0.05f, 0.1f, 0}, .radius = 0.1f, .velocity = {1, 0, 0}, .levels = 1}};
  const auto pushed = run(pour, 30);
  check(pushed[0].position[0] > 0.02f, "a moving ball pushes a chip away", pushed[0].position[0]);
}

// A field inside a ball of 1 m at height 5, turned so that its own x is the world's y.
ForceFields field_of(const ForceLaw &law) {
  return {.fields = {{.centre = {0, 5, 0},
                      .levels = 1,
                      .axes = {{{0, 1, 0, 0}, {-1, 0, 0, 0}, {0, 0, 1, 0}}},
                      .first_shape = 0,
                      .shapes = 1,
                      .on_fluid = 1,
                      .on_cloth = 1,
                      .law = law}},
          .within = {.shapes = {{.centre = {0, 5, 0}, .radius = 1}}, .planes = {}}};
}

void is_pushed_by_a_field() {
  FluidSettings light = chips();
  light.acceleration = {};
  Pour pour{
      .slots = 2, .commands = {at(0, {0, 4.5f, 0}, {}), at(1, {0, 3, 0}, {})}, .fluids = {light}, .level = floor_of(0)};
  for (LevelBrick &brick : pour.level->bricks) { // up where the field is
    brick.cell[1] += 4;
  }
  pour.fields = field_of({.constant = {-10, 0, 0}});
  auto moved = run(pour, 6);
  check(std::abs(moved[0].velocity[1] + 1) < 1.0e-3f, "a field pushes along its own axis", moved[0].velocity[1]);
  check(moved[1].velocity[1] == 0, "and nothing outside it", moved[1].velocity[1]);
  pour.fields = field_of({.constant = {20, 0, 0}, .radius = 0.6f, .fade = 1 / 0.6f, .radial = 1});
  moved = run(pour, 1);
  // Half a metre out, a sixth of the push is left.
  check(std::abs(moved[0].velocity[1] + (20 * kStep / 6)) < 1.0e-3f,
        "a radial one pushes outwards, less far out",
        moved[0].velocity[1]);
}

// --- cloth

constexpr std::uint32_t kAcross = 21;
constexpr float kWeave = 0.1f;

// A square cloth in the x-y plane, its top row at height `top`.
ClothMesh square(float top) {
  ClothMesh mesh;
  for (std::uint32_t y = 0; y < kAcross; ++y) {
    for (std::uint32_t x = 0; x < kAcross; ++x) {
      mesh.parents.push_back(static_cast<std::uint32_t>(mesh.rest.size()));
      mesh.rest.push_back(
          {kWeave * (static_cast<float>(x) - (0.5f * (kAcross - 1))), top - (kWeave * static_cast<float>(y)), 0});
    }
  }
  for (std::uint32_t y = 0; y + 1 < kAcross; ++y) {
    for (std::uint32_t x = 0; x + 1 < kAcross; ++x) {
      const std::uint32_t a = (y * kAcross) + x;
      mesh.triangles.push_back({a, a + 1, a + kAcross});
      mesh.triangles.push_back({a + 1, a + kAcross + 1, a + kAcross});
    }
  }
  return mesh;
}

struct Hanging {
  ClothMesh mesh;
  std::vector<std::uint32_t> held;
  Real3 push{}; // of every vertex, in the first step
  std::optional<LevelPiece> level;
  MovingShapes moving;
  ForceFields fields;
  float lightness = 1;
};

SolverResults hang(const Hanging &hanging, int steps) {
  GpuSolver solver;
  SolverResults results;
  const auto slots = static_cast<std::uint32_t>(hanging.mesh.rest.size());
  ClothEdges edges;
  const std::uint32_t runs = add_in_runs(edges_of(hanging.mesh, {.stretch = 1, .bend = 0.2f}), edges);
  const ClothSettings settings{
      .acceleration = {0, -9.81f, 0},
      .damping = 0.5f,
      .thickness = 0.02f,
      .friction = 0.5f,
      .level = hanging.level || !hanging.moving.shapes.empty() || !hanging.fields.fields.empty() ? 0 : kNoLevel,
      .slots = slots,
      .runs = runs,
      .lightness = hanging.lightness};
  for (int i = 0; i < steps; ++i) {
    SolverStep step{.seconds = kStep, .moving = hanging.moving, .fields = hanging.fields};
    step.cloth.slots = slots;
    step.cloth.cloths = {settings};
    step.cloth.inputs.resize(slots, {.value = i == 0 ? hanging.push : Real3{}});
    for (const std::uint32_t vertex : hanging.held) {
      step.cloth.inputs.at(vertex) = {.value = hanging.mesh.rest.at(vertex), .held = 1};
    }
    if (i == 0) {
      step.level = hanging.level;
      step.cloth.edges = edges;
      for (std::uint32_t v = 0; v < slots; ++v) {
        step.cloth.commands.push_back({.vertex = {.position = hanging.mesh.rest[v], .cloth = 0}, .slot = v});
      }
    }
    solver.start(std::move(step));
    solver.wait(results);
  }
  report(slots, solver.timing());
  return results;
}

float lowest_of(const SolverResults &results, std::size_t count) {
  float lowest = 1.0e9f;
  for (std::size_t i = 0; i < count; ++i) {
    lowest =
        std::isfinite(results.vertices[i].position[1]) ? std::min(lowest, results.vertices[i].position[1]) : -1.0e9f;
  }
  return lowest;
}

void hangs_from_its_top_row() {
  Hanging flag{.mesh = square(4), .push = {0, 0, 2}};
  for (std::uint32_t x = 0; x < kAcross; ++x) {
    flag.held.push_back(x);
  }
  const SolverResults results = hang(flag, 900);
  const float lowest = lowest_of(results, flag.mesh.rest.size());
  check(lowest > 1.8f && lowest < 2.05f, "a hung cloth keeps its length", lowest);
  float fastest = 0;
  for (std::size_t i = 0; i < flag.mesh.rest.size(); ++i) {
    fastest = std::max(fastest, length(results.vertices[i].velocity));
  }
  check(fastest < 0.15f, "it comes to rest", fastest);
}

void falls_on_the_floor() {
  const Hanging sheet{.mesh = square(2.5f), .push = {0, 0, 0.5f}, .level = floor_of(0)};
  const SolverResults results = hang(sheet, 300);
  const float lowest = lowest_of(results, sheet.mesh.rest.size());
  check(lowest > 0, "a dropped cloth stays above the floor", lowest);
}

void drapes_on_a_ball() {
  Hanging sheet{.mesh = square(2)};
  sheet.held = {0, kAcross - 1};
  sheet.moving.shapes = {{.centre = {0, 1, 0.45f}, .radius = 0.5f, .levels = 1}};
  const SolverResults results = hang(sheet, 200);
  float nearest = 1.0e9f;
  float farthest = -1.0e9f;
  for (std::size_t i = 0; i < sheet.mesh.rest.size(); ++i) {
    const Real3 &p = results.vertices[i].position;
    nearest = std::min(nearest, length({p[0], p[1] - 1, p[2] - 0.45f}));
    farthest = std::max(farthest, p[2]);
  }
  check(nearest > 0.5f, "a ball does not come through", nearest);
  check(farthest < 0.45f, "and pushes the cloth to one side", farthest);
}

// A field pushes sideways at the middle of a hung cloth, whose own weight holds the rest down.
void blows_in_a_field() {
  Hanging flag{.mesh = square(6), .fields = field_of({.constant = {0, 0, 5}})};
  for (std::uint32_t x = 0; x < kAcross; ++x) {
    flag.held.push_back(x);
  }
  const std::size_t middle = (kAcross * kAcross) / 2;
  const auto swing = [&] {
    return hang(flag, 30).vertices.at(middle).position[2];
  };
  const float once = swing();
  check(once > 0.1f, "a field pushes a cloth", once);
  flag.lightness = 2;
  const float twice = swing();
  check(twice > 1.5f * once, "a lighter one further", twice);
  flag.fields.fields[0].levels = 2;
  const float other = swing();
  check(std::abs(other) < 1.0e-3f, "and not one it does not act on", other);
}

void tears_where_told() {
  ClothMesh mesh = square(2);
  const auto hit = hit_by(mesh, mesh.rest, {0.01f, 1.02f, 5}, {0, 0, -2});
  check(hit && hit->vertex == (10 * kAcross) + 10 && std::abs(hit->at[2]) < 1.0e-5f,
        "a ray finds the nearest vertex",
        hit ? static_cast<float>(hit->vertex) : -1);
  const std::vector<Real3> flat = mesh.rest;
  const std::uint32_t middle = (10 * kAcross) + 10;
  const auto torn = tear_at(mesh, middle, {1, 0, 0}, flat);
  check(torn == flat.size() && mesh.rest.size() == flat.size() + 1 && mesh.parents.back() == middle,
        "a tear adds a vertex",
        static_cast<float>(mesh.rest.size()));
  ClothEdges runs;
  (void)add_in_runs(edges_of(mesh, {.stretch = 1, .bend = 1}), runs);
  bool apart = true;
  for (const EdgeRun &run : runs.runs) {
    std::vector<std::uint32_t> ends;
    for (std::uint32_t i = run.first; i < run.first + run.count; ++i) {
      ends.push_back(runs.edges[i].a);
      ends.push_back(runs.edges[i].b);
    }
    std::ranges::sort(ends);
    apart = apart && std::ranges::adjacent_find(ends) == ends.end();
  }
  check(apart, "no run of edges shares a vertex", static_cast<float>(runs.runs.size()));
  check(!tear(mesh,
              0,
              1,
              flat,
              [](std::uint32_t) {
                return true;
              }),
        "what is held does not tear",
        0);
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
    is_pushed_by_a_body();
    is_pushed_by_a_field();
    tears_where_told();
    hangs_from_its_top_row();
    falls_on_the_floor();
    drapes_on_a_ball();
    blows_in_a_field();
  } catch (const std::exception &error) {
    std::printf("FAIL  %s\n", error.what());
    return 1;
  }
  return failures == 0 ? 0 : 1;
}
