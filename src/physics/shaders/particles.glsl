// What the particle shaders share; src/physics/particle_solver.cpp holds the same structures.

const uint kDead = 0xffffffffu;
const uint kNone = 0xffffffffu;
const uint kCells = 16384; // of the neighbour grid
// The most of one list a particle looks at, and of the brick table: a loop on the GPU that does not end takes the
// whole desktop with it.
const int kMostWalked = 256;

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

// A cube of the level: the triangles in it and a margin around it.
struct Brick {
  ivec3 cell;
  uint level; // kNone when the entry is empty
  uint first;
  uint count;
  uint pad0;
  uint pad1;
};

struct Triangle {
  vec4 corner;
  vec4 edge1;
  vec4 edge2;
};

layout(std140) uniform Step {
  uint particles; // slots in use, from 0
  uint commands;
  uint brick_slots; // a power of two
  float seconds;
  float brick_size;
  float brick_margin;
} gStep;

uint mixed(ivec3 cell, uint salt) {
  uint h = uint(cell.x) * 73856093u ^ uint(cell.y) * 19349663u ^ uint(cell.z) * 83492791u ^ salt * 2654435761u;
  return h ^ (h >> 15);
}

uint cell_of(ivec3 cell, uint fluid) {
  return mixed(cell, fluid) & (kCells - 1);
}
