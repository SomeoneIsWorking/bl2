#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace bl2::config {

// The game as Steam starts it through a compatibility tool, or fumarole through its --wrapper (docs/steam.md, Started
// from Steam): `bl2native --steam [VERB] PROGRAM ARGUMENTS...`, with the folders in the environment.
struct SteamStart {
  std::filesystem::path executable;
  // What the player's launch options add to the game's command line.
  std::vector<std::string> arguments;
  // The Windows user's folder in the prefix that Steam Cloud syncs; empty when the start names no prefix.
  std::filesystem::path windows_user;
  // Steam's own folder, which knows the accounts of this machine; empty when the start names none.
  std::filesystem::path steam;
  // The account's login name; empty when the start does not say.
  std::string account;
};

// What follows `--steam`. Empty when the program is not the game: Steam also runs the installers of a game's
// redistributables through the tool, and the port needs none of them.
[[nodiscard]] std::optional<SteamStart> read_steam_start(std::span<char *const> arguments);

} // namespace bl2::config
