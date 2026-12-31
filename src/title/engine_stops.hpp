#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// Names in the log what the engine stops the game over, and who called for it, before it puts its own message up.
win32guest::process::GuestOverride engine_stops_override();

} // namespace bl2::title
