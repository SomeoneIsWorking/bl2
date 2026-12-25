#pragma once

#include "title/player_tick.hpp"

#include "win32guest/process/host_event_filter.hpp"

#include <memory>

namespace bl2::title {

// The game saves before it is closed from outside, as "Save and quit" does: when its window is told to close, and when
// its app is about to leave the screen, after which the system may end it without a word.
struct LeavingSave {
  std::unique_ptr<win32guest::process::HostEventFilter> events;
  PlayerTickAction tick; // tells it which thread the game runs on
};
LeavingSave leaving_save();

} // namespace bl2::title
