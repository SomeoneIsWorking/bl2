#pragma once

#include "win32guest/process/process.hpp"

#include <game_suspend/store.hpp>

#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace bl2::suspend {

// The running game, written down whole and gone on with in a later run (plan 0061).
class Suspension {
public:
  // `folder` is where the suspended game lies. Both outlive this.
  Suspension(win32guest::process::Process &process, const std::filesystem::path &folder);

  struct Stop {
    std::chrono::microseconds took;
    std::vector<std::string> moving; // the threads that did not come to rest
  };
  // Brings the game to rest, holds it for `hold` and lets it go on. Called by a host thread.
  Stop stop_for(std::chrono::milliseconds hold);

  // Writes the game down as it is now and lets it go on. Called by a host thread. Why not, in words for the player,
  // when it could not. `written` runs once the state is on disk, with the game still at rest.
  std::optional<game_suspend::Refusal> write(const std::function<void()> &written = {});

  struct NotRead {
    std::string reason; // for the player
    bool spent;         // the process is no longer one to start the game with
  };
  // Before the process runs: it goes on from what was written. Why not, when it cannot.
  std::optional<NotRead> read();
  // What was written is of no more use.
  void forget();

private:
  win32guest::process::Process &process_;
  game_suspend::Store store_;
};

} // namespace bl2::suspend
