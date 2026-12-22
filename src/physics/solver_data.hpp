#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// What the GPU solver is given and gives back. The structures a shader reads are the shaders' own
// (shaders/*.glsl), std430.
namespace bl2::physics {

using Real3 = std::array<float, 3>;
using Cell = std::array<std::int32_t, 3>;

inline constexpr std::uint32_t kNoOwner = 0xffffffffu; // in an empty particle or vertex slot
inline constexpr std::uint32_t kNoLevel = 0xffffffffu;

// --- what everything collides with

// A cube of kBrickSize of the level, with the triangles in it and within kBrickMargin of it.
struct LevelBrick {
  Cell cell{};
  std::uint32_t level = kNoLevel; // kNoLevel in an empty table entry
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::array<std::uint32_t, 2> pad{};
};

struct LevelTriangle {
  std::array<float, 4> corner{};
  std::array<float, 4> edge1{};
  std::array<float, 4> edge2{};
};

inline constexpr float kBrickSize = 1.0f;
inline constexpr float kBrickMargin = 0.3f;

struct LevelPiece {
  std::vector<LevelBrick> bricks;
  std::vector<LevelTriangle> triangles;
};

// One shape that moves, where it is at the step's end: a line with a radius, or the inside of its planes.
struct MovingShape {
  Real3 centre{};
  float radius = 0;
  Real3 half_axis{}; // of the line
  std::uint32_t first_plane = 0;
  Real3 velocity{};
  std::uint32_t planes = 0; // 0 for a line
  Real3 spin{};
  std::uint32_t levels = 0; // a bit for each level whose particles and cloths it meets
};

using MovingPlane = std::array<float, 4>; // a normal, and its distance from the shape's centre

struct MovingShapes {
  std::vector<MovingShape> shapes;
  std::vector<MovingPlane> planes;
};

// --- force fields

// The push a field gives at a place, in the field's own frame: `constant`, plus what `position_by` and `velocity_by`
// make of how far the place and the speed there are from their targets, less with the distance to the target.
struct ForceLaw {
  Real3 constant{};
  float radius = 0; // it ends this far from the field's centre; 0 when only the shapes end it
  Real3 position_target{};
  float fade = 0; // what a metre from the centre takes off, of 1
  Real3 velocity_target{};
  std::uint32_t radial = 0; // x is the way out from the centre, and there is no y or z
  std::array<std::array<float, 4>, 3> position_by{};
  std::array<std::array<float, 4>, 3> velocity_by{};
  std::array<float, 4> falloff{};
  std::array<float, 4> falloff_squared{};
};

struct ForceField {
  Real3 centre{};
  std::uint32_t levels = 0; // a bit for each level whose particles and cloths it moves
  std::array<std::array<float, 4>, 3> axes{};
  std::uint32_t first_shape = 0;
  std::uint32_t shapes = 0; // it acts inside any of them
  std::uint32_t on_fluid = 0;
  std::uint32_t on_cloth = 0;
  ForceLaw law;
};

struct ForceFields {
  std::vector<ForceField> fields;
  MovingShapes within; // the fields' shapes
};

// --- fluids

enum class ParticleState : std::uint32_t { // NOLINT(performance-enum-size): a GLSL uint
  kFree,
  kTouching,
  kHeld, // its brick has not been given yet, so it waits where it is
};

struct Particle {
  Real3 position{};
  std::uint32_t fluid = kNoOwner;
  Real3 velocity{};
  float density = 0; // of its neighbours, over the density at rest
  Real3 normal{};    // of the last surface it touched
  ParticleState state = ParticleState::kFree;
};

struct FluidSettings {
  Real3 acceleration{};
  float damping = 0;
  float radius = 0; // kept from surfaces, metres
  float restitution = 0;
  float dynamic_friction = 0;
  float static_friction = 0;
  float motion_limit = 0; // metres in one step
  float reach = 0;        // how far its particles act on each other, metres; 0 when they do not
  float viscosity = 0;    // 0 to 1
  std::uint32_t level = kNoLevel;
};

struct ParticleCommand {
  Particle particle;
  std::uint32_t slot = 0;
  std::array<std::uint32_t, 3> pad{};
};

struct FluidStep {
  std::uint32_t slots = 0; // in use, from 0
  std::vector<ParticleCommand> commands;
  std::vector<FluidSettings> fluids;
};

// --- cloth

struct ClothVertex {
  Real3 position{};
  float freedom = 1; // 0 when the game holds it; the solver's own
  Real3 velocity{};
  std::uint32_t cloth = kNoOwner;
  Real3 previous{}; // the solver's own
  float pad = 0;
};

struct ClothSettings {
  Real3 acceleration{};
  float damping = 0;
  float thickness = 0; // kept from surfaces, metres
  float friction = 0;
  std::uint32_t level = kNoLevel;
  std::uint32_t first_slot = 0;
  std::uint32_t slots = 0;
  std::uint32_t first_run = 0; // of its edges
  std::uint32_t runs = 0;
  float lightness = 1; // what a force field's push is multiplied by: one over its density
};

struct ClothCommand {
  ClothVertex vertex;
  std::uint32_t slot = 0;
  std::array<std::uint32_t, 3> pad{};
};

// What the game does to one vertex in a step: a change of its velocity, or the place it holds it at.
struct ClothInput {
  Real3 value{};
  std::uint32_t held = 0;
};

// Two vertices kept `rest` apart, by `share` of the error each time.
struct ClothEdge {
  std::uint32_t a = 0;
  std::uint32_t b = 0;
  float rest = 0;
  float share = 1;
};

// A run of edges no two of which share a vertex, so that the GPU may move them at once.
struct EdgeRun {
  std::uint32_t first = 0;
  std::uint32_t count = 0;
};

// Each cloth's runs follow the one before's, and name edges by their place in the whole list.
struct ClothEdges {
  std::vector<ClothEdge> edges;
  std::vector<EdgeRun> runs;
};

struct ClothStep {
  std::uint32_t slots = 0; // in use, from 0
  std::vector<ClothCommand> commands;
  std::vector<ClothInput> inputs; // one for each slot
  std::vector<ClothSettings> cloths;
  std::optional<ClothEdges> edges; // of every cloth, when any changed
};

// A step cuts a sixtieth of a second into this many for cloth.
inline constexpr std::uint32_t kClothCuts = 8;

// --- one step of everything

struct SolverStep {
  float seconds = 0;
  std::optional<LevelPiece> level; // the bricks known, when they changed
  MovingShapes moving;
  ForceFields fields;
  FluidStep fluid;
  ClothStep cloth;
};

struct SolverResults {
  std::vector<Particle> particles;   // by slot
  std::vector<ClothVertex> vertices; // by slot
  std::vector<float> stretch;        // by edge: the longest it was pulled to, over its length at rest
};

} // namespace bl2::physics
