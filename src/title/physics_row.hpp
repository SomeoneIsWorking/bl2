#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The video page greys its PhysX row unless an NVIDIA card is there to run the level (issue 0052). The port's own
// physics runs every level, so with it the answer is yes.
win32guest::process::GuestOverride physics_row_override();

} // namespace bl2::title
