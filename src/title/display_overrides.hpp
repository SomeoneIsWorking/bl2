#pragma once

#include "config/player_settings.hpp"
#include "title/display_modes.hpp"
#include "title/frame_rates.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <string>
#include <vector>

namespace bl2::title {

// The game's Resolution and Window Mode pages offer DisplayModes' sizes, full screen or a window
// (bl2-decomp docs/notes/options-menu.md), and the player's choice is kept in `settings`, which outlives the process.
std::vector<win32guest::process::GuestOverride>
display_overrides(DisplayModes modes, FrameRates rates, config::PlayerSettings &settings);

// The game's command line for the saved choice.
std::string display_arguments(const DisplayModes &modes, const config::PlayerChoices &choices);

} // namespace bl2::title
