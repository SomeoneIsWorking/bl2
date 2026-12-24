#pragma once

#include "cpu.h"

// The game's own copy of the shader constants, which its next draw sends to Direct3D, and the part of it every mesh
// fills: its place in the world.
namespace bl2::title::native {

int d3d9_set_vertex_constants(X86pCpu *cpu);
int d3d9_set_pixel_constants(X86pCpu *cpu);
int local_vertex_factory_set_mesh(X86pCpu *cpu);

} // namespace bl2::title::native
