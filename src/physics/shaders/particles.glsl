// What the particle shaders share; src/physics/solver_data.hpp holds the same structures.
#include "step.glsl"

const uint kDead = 0xffffffffu;
const uint kCells = 16384; // of the neighbour grid

const uint kFree = 0;
const uint kTouching = 1;
const uint kHeld = 2; // where it is has no level geometry yet

struct Particle {
  vec3 position;
  uint fluid; // kDead when the slot is empty
  vec3 velocity;
  float density; // neighbours' weight over that at rest
  vec3 normal;   // of the last contact
  uint state;
};

struct Fluid {
  vec3 acceleration;
  float damping;
  float radius; // kept from the level's surfaces, metres
  float restitution;
  float dynamic_friction;
  float static_friction;
  float motion_limit; // metres in one step
  float reach;        // how far particles act on each other; 0 when they do not
  float viscosity;    // 0 to 1: how much of its neighbours' velocity a particle takes on
  uint level;         // which of the level's surfaces it meets; kNone for none
};

struct Command {
  Particle particle;
  uint slot;
  uint pad0;
  uint pad1;
  uint pad2;
};

// A particle in its cell's list. The cell is kept, not worked out again: on an edge two shaders may round apart.
struct Link {
  ivec3 cell;
  uint next;
};

uint cell_of(ivec3 cell, uint fluid) {
  return mixed(cell, fluid) & (kCells - 1);
}
