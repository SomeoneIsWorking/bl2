#pragma once

#include "config/player_settings.hpp"
#include "title/player_seats.hpp"
#include "title/worlds.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <memory>

namespace bl2::title {

// While Backspace, or both of the gamepad's sticks, is held down, every line being spoken is cut short, so the player
// need not wait for whoever speaks before the mission goes on (plan 0020; bl2-decomp docs/notes/scenes.md). Only the
// sound is stopped: the game takes that as the line's own end and does what follows it. The game sees the keys as well.
// With the player's choice `claptrap_is_not_funny`, Claptrap's lines are cut without a key and he goes at twice his
// pace (plan 0021). While players are in different regions (plan 0053) a key cuts what is said in the region of whoever
// holds it. `settings` and `worlds` outlive the process; without `player_of` every key is the first player's.
struct SkippableSpeech {
  win32guest::process::GuestOverride tick;
  std::unique_ptr<win32guest::process::HostEventFilter> keys;
};
// Requires the retail build (require_retail_build).
SkippableSpeech
skippable_speech(const config::PlayerSettings &settings, const Worlds &worlds, PlayerSeats::PlayerOf player_of);

} // namespace bl2::title
