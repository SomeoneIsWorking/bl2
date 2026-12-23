#pragma once

#include "config/player_settings.hpp"

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The right stick turns the view with a scope up as it does from the hip, scaled by the zoom, so a target
// crosses the screen at the same speed either way (plan 0018). The game's own zoomed rate is a fifth of that
// (bl2-decomp docs/notes/look-input.md). The mouse keeps the game's scale.
// The scope sensitivity in `settings`, which outlives the process, speeds the stick up or slows it down.
win32guest::process::GuestOverride scoped_stick_override(const config::PlayerSettings &settings);

// A chat line before SHiFT has signed in finds no one blocked, where the game reads its missing block list
// (bl2-decomp docs/notes/steam.md).
win32guest::process::GuestOverride chat_without_block_list_override();

} // namespace bl2::title
