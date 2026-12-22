#pragma once

#include "physics/nx_objects.hpp"
#include "physics/nx_slots.hpp"

#include <cstdint>

namespace bl2::physics {

struct NxForceField;

// Where a force field acts.
struct NxForceFieldShapes final : NxObject {
  NxForceField *field = nullptr;
};

// The game makes these with PhysX effects on High and takes no refusal. They have no effect yet.
struct NxForceField final : NxObject {
  std::uint32_t kernel = 0; // ours, or a custom one of the game's
  NxForceFieldShapes *shapes = nullptr;
};

struct NxLinearKernel final : NxObject {};

// NxScene's force field methods.
std::uint32_t create_force_field(NxCall &call);
void release_force_field(NxCall &call);
void let_go_force_field(NxModule &module, win32guest::process::Process &process, NxForceField &field);
std::uint32_t force_field_count(NxCall &call);
std::uint32_t create_linear_kernel(NxCall &call);
void release_linear_kernel(NxCall &call);

} // namespace bl2::physics
