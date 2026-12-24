#pragma once

#include "cpu.h"

// What each view decides about every thing in the level before it draws: whether the view shows it, and which of its
// static meshes, by their distance, it draws.
namespace bl2::title::native {

int primitive_proxy_shown_in(X86pCpu *cpu);
int primitive_proxy_casts_shadow_in(X86pCpu *cpu);
int static_mesh_visibility_add(X86pCpu *cpu);

} // namespace bl2::title::native
