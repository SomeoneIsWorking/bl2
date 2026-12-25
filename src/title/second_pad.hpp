#pragma once

#include "title/player_tick.hpp"

#include "win32guest/process/host_event_filter.hpp"
#include "win32guest/process/process.hpp"

#include <functional>
#include <memory>

namespace bl2::title {

// Two players with one gamepad (plan 0029): the game gives the first player the keyboard, the mouse and the first
// gamepad together. When its owner plays by keyboard and Start is pressed on that gamepad in a menu that offers a
// place, the gamepad becomes the second player's; it goes back when they have left.
struct SecondPad {
  std::unique_ptr<win32guest::process::HostEventFilter> events;
  PlayerTickAction tick;
  std::function<bool(win32guest::process::Process &)> first_player_has_one;
};
SecondPad second_pad();

} // namespace bl2::title
