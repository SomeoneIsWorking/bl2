#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The title screen (`WillowGFxMoviePressStart`) waits for a key before it runs the game's startup
// steps (DLC enumeration, patcher, SHiFT, device selection, session) and then opens the main menu.
// Plan 0006 boots straight to the menu, so the port starts those steps itself: the override watches
// UObject::ProcessEvent (`0x00592bd0`) for the movie's `extBeginWait` event, which the title screen
// raises once it is ready for input, and after that event returns calls the movie's own
// `BeginStartupProcess()`, the function the key press reaches through the movie's `extContinue`.
// Requires the retail build (require_retail_build).
win32guest::process::GuestOverride startup_without_press_start_override();

} // namespace bl2::title
