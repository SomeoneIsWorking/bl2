#pragma once

#include "physics/nx_slots.hpp"

#include <cstdint>

namespace bl2::physics {

class NxParticles;

// NxScene's fluid methods.
std::uint32_t create_fluid(NxCall &call);
void release_fluid(NxCall &call);
std::uint32_t fluid_count(NxCall &call);
// Fills the buffers the game reads its particles from: part of fetchResults.
void report_fluids(NxCall &call, NxParticles &particles);

} // namespace bl2::physics
