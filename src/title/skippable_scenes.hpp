#pragma once

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <memory>

namespace bl2::title {

// A key ends an in-engine scene that holds the player's camera, such as a character's introduction (plan 0020;
// bl2-decomp docs/notes/scenes.md). Escape, Space, or the gamepad's A, Back or Start; the game does not see that press.
// The scene then runs to its end in one step of its own, so its events still happen, in order.
struct SkippableScenes {
  win32guest::process::GuestOverride step;
  std::unique_ptr<win32guest::process::HostEventFilter> keys;
};
// Requires the retail build (require_retail_build).
SkippableScenes skippable_scenes();

} // namespace bl2::title
