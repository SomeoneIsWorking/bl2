#pragma once

#include "cpu.h"

// What the game asks of materials for every draw: whether a shader uses a feature, and a material instance's parameters
// by name, through its parents.
namespace bl2::title::native {

int material_uses_only_bit(X86pCpu *cpu);
int material_uses_both(X86pCpu *cpu);
int material_uses_set_bit(X86pCpu *cpu);
int material_instance_find_vector(X86pCpu *cpu);
int material_instance_find_scalar(X86pCpu *cpu);
int material_instance_find_texture(X86pCpu *cpu);

} // namespace bl2::title::native
