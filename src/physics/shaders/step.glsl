// What every shader of the solver shares; src/physics/gpu_context.hpp holds the same constants.

const uint kNone = 0xffffffffu;
// The most of one list or table a shader looks at: a loop on the GPU that does not end takes the whole desktop with it.
const int kMostWalked = 256;

// Every shader uses these: a block left unused would share its binding with another.
layout(std140) uniform Step {
  uint slots; // in use, from 0
  uint commands;
  uint brick_slots; // a power of two
  float seconds;    // of this piece of the step
  float brick_size;
  float brick_margin;
  float after; // seconds from the piece's end to the step's
  uint moving; // shapes that move
  uint cuts;   // pieces a cloth's shader cuts the step into
  uint fields; // force fields
} gStep;

uint mixed(ivec3 cell, uint salt) {
  uint h = uint(cell.x) * 73856093u ^ uint(cell.y) * 19349663u ^ uint(cell.z) * 83492791u ^ salt * 2654435761u;
  return h ^ (h >> 15);
}
