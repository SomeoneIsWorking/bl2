#pragma once

#include "title/script_events.hpp"

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// The title screen (`WillowGFxMoviePressStart`) waits for a key before it runs the game's startup
// steps (DLC enumeration, patcher, SHiFT, device selection, session) and then opens the main menu.
// Plan 0006 boots straight to the menu, so the port starts those steps itself: the listener waits
// for the movie's `extBeginWait` event, which the title screen
// raises once it is ready for input, and after that event returns calls the movie's own
// `BeginStartupProcess()`, the function the key press reaches through the movie's `extContinue`.
// Requires the retail build (require_retail_build).
ScriptEventListener startup_without_press_start(suspend::KeptState &kept);

} // namespace bl2::title
