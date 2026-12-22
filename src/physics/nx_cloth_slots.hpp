#pragma once

#include "physics/nx_slots.hpp"

#include <cstdint>

namespace bl2::physics {

class NxCloths;

// NxScene's cloth methods.
std::uint32_t create_cloth(NxCall &call);
void release_cloth(NxCall &call);
std::uint32_t cloth_count(NxCall &call);
// Fills the buffers the game draws its cloths from: part of fetchResults.
void report_cloths(NxCall &call, NxCloths &cloths);

} // namespace bl2::physics
