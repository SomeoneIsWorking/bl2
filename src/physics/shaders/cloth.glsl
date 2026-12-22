// What the cloth shaders share; src/physics/solver_data.hpp holds the same structures.
#include "step.glsl"

struct Vertex {
  vec3 position;
  float freedom; // 0 when the game holds it
  vec3 velocity;
  uint cloth; // kNone when the slot is empty
  vec3 previous;
  float pad;
};

struct Cloth {
  vec3 acceleration;
  float damping;
  float thickness; // kept from surfaces, metres
  float friction;
  uint level; // which of the level's surfaces it meets; kNone for none
  uint first_slot;
  uint slots;
  uint first_run; // of its edges
  uint runs;
  float lightness; // what a force field's push is multiplied by
};

struct Command {
  Vertex vertex;
  uint slot;
  uint pad0;
  uint pad1;
  uint pad2;
};

struct Input {
  vec3 value; // where the vertex is held, or a change of its velocity
  uint held;
};

// Edges no two of which share a vertex.
struct Run {
  uint first;
  uint count;
};

struct Edge {
  uint a;
  uint b;
  float rest;
  float share; // of its error put right each time
};
