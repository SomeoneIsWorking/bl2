#pragma once

#include "cpu.h"

// The game's thin layer over Direct3D 9 that every draw goes through: samplers, vertex streams, raster state, the
// shader constants that changed, and the draw itself.
namespace bl2::title::native {

int d3d9_set_sampler(X86pCpu *cpu);
int d3d9_set_vertex_stream(X86pCpu *cpu);
int d3d9_set_scissor(X86pCpu *cpu);
int d3d9_set_raster_state(X86pCpu *cpu);
int d3d9_send_vertex_constants(X86pCpu *cpu);
int d3d9_send_pixel_constants(X86pCpu *cpu);
int d3d9_draw_indexed(X86pCpu *cpu);

} // namespace bl2::title::native
