#pragma once

#include "config/player_settings.hpp"

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// The ink outlines as strong as the player's choice in `settings`, which outlives the process: from the next frame, 0
// draws none and 10 leaves them as the game has them (plan 0022). Requires the retail build (require_retail_build).
win32guest::process::GuestOverride outline_strength_override(const config::PlayerSettings &settings,
                                                             suspend::KeptState &kept);

} // namespace bl2::title
