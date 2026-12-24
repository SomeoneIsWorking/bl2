#pragma once

#include "title/native/guest_function.hpp"

#include "cpu.h"

#include <cstdint>

// The game's thin layer over Direct3D 9 that every draw goes through: samplers, vertex streams, raster state, the
// shader constants that changed, and the draw itself.
namespace bl2::title::native {

int d3d9_set_sampler(X86pCpu *cpu);
int d3d9_set_vertex_stream(X86pCpu *cpu);
int vertex_factory_set_streams(X86pCpu *cpu);
int d3d9_set_scissor(X86pCpu *cpu);
int d3d9_set_raster_state(X86pCpu *cpu);
int d3d9_send_vertex_constants(X86pCpu *cpu);
int d3d9_send_pixel_constants(X86pCpu *cpu);
int d3d9_draw_indexed(X86pCpu *cpu);

struct Sampler {
  std::uint32_t sampler;
  std::uint32_t state; // these two as the game passes them, by an interface inside each
  std::uint32_t texture;
  float mip_bias;
  float largest_mip;
  bool linear; // whatever the state says of minification
};
struct VertexTexture {
  std::uint32_t number;
  std::uint32_t texture;
};
void set_vertex_texture(Call &call, std::uint32_t device, const VertexTexture &binding);
void set_sampler(Call &call, std::uint32_t device, const Sampler &binding);

} // namespace bl2::title::native
