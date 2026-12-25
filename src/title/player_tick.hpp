#pragma once

#include "title/script_events.hpp"

#include "win32guest/process/process.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace bl2::title {

// The first player at this machine, about to tick: once a frame, on the game's own thread, before their input is
// handled.
struct PlayerTick {
  win32guest::process::Process &process;
  std::uint32_t thread_id = 0;
  std::uint32_t player = 0; // their PlayerController
};
using PlayerTickAction = std::function<void(const PlayerTick &tick)>;

ScriptEventListener before_player_tick(std::vector<PlayerTickAction> actions);

} // namespace bl2::title
