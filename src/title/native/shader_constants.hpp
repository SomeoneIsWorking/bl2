#pragma once

#include "title/native/guest_function.hpp"

#include "cpu.h"

#include <cstdint>

// The game's own copy of the shader constants, which its next draw sends to Direct3D, and the part of it every mesh
// fills: its place in the world.
namespace bl2::title::native {

int d3d9_set_vertex_constants(X86pCpu *cpu);
int d3d9_set_pixel_constants(X86pCpu *cpu);
int local_vertex_factory_set_mesh(X86pCpu *cpu);

// `bytes` bytes at a byte offset among the registers of the device object at `device`.
struct Constants {
  std::uint32_t offset;
  std::uint32_t bytes;
  const void *values;
};
void set_vertex_constants(const Memory &memory, std::uint32_t device, const Constants &constants);
void set_pixel_constants(const Memory &memory, std::uint32_t device, const Constants &constants);

} // namespace bl2::title::native
