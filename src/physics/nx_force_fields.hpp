#pragma once

#include "physics/nx_objects.hpp"
#include "physics/nx_slots.hpp"
#include "physics/solver_data.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace bl2::physics {

struct NxForceField;

// Where a force field acts.
struct NxForceFieldShapes final : NxObject {
  NxForceField *field = nullptr;
};

// The game makes these with PhysX effects on High and takes no refusal. force_fields.hpp says what they push.
struct NxForceField final : NxObject {
  std::uint32_t kernel = 0; // ours, or a custom one of the game's
  NxForceFieldShapes *shapes = nullptr;
  Pose pose;
  std::uint16_t group = 0;
  GroupsMask mask{};
  bool moves_fluid = false;
  bool moves_cloth = false;
  bool moves_bodies = false;
  std::vector<std::unique_ptr<NxShape>> solids; // it acts inside any of them; the game does not see these
  std::shared_ptr<const ForceLaw> law;          // null when its kernel is not simulated
  bool stirred = true;                          // moved or changed since the solver last had it
  bool was_near = false;                        // the solver has it
};

struct NxLinearKernel final : NxObject {
  std::shared_ptr<ForceLaw> law = std::make_shared<ForceLaw>();
};

// NxScene's force field methods.
std::uint32_t create_force_field(NxCall &call);
void release_force_field(NxCall &call);
void let_go_force_field(NxModule &module, win32guest::process::Process &process, NxForceField &field);
std::uint32_t force_field_count(NxCall &call);
std::uint32_t create_linear_kernel(NxCall &call);
void release_linear_kernel(NxCall &call);

} // namespace bl2::physics
