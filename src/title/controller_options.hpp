#pragma once

#include "config/player_settings.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <vector>

namespace bl2::title {

// A SCOPE SENSITIVITY slider on the game's controller page, under SENSITIVITY Y (bl2-decomp
// docs/notes/options-menu.md). Its value lives in `settings`, which outlives the process.
std::vector<win32guest::process::GuestOverride> scope_sensitivity_slider(config::PlayerSettings &settings);

} // namespace bl2::title
