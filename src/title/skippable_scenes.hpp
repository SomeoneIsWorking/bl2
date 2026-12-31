#pragma once

#include "title/player_seats.hpp"
#include "title/worlds.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <memory>

namespace bl2::title {

// A key ends an in-engine scene that holds the player's camera, such as a character's introduction (plan 0020;
// bl2-decomp docs/notes/scenes.md). Escape, Space, or the gamepad's A, Back or Start; the game does not see that press.
// While players are in different regions (plan 0053), only a scene in the region of whoever presses it.
// The scene then runs to its end in one step of its own, so its events still happen, in order.
struct SkippableScenes {
  win32guest::process::GuestOverride step;
  std::unique_ptr<win32guest::process::HostEventFilter> keys;
};
// Requires the retail build (require_retail_build).
// `worlds` outlives the process; without `player_of` every key is the first player's.
SkippableScenes skippable_scenes(const Worlds &worlds, PlayerSeats::PlayerOf player_of);

} // namespace bl2::title
