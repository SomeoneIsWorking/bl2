#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace bl2::app {

// Android: the player's copy as android-port's `set-up` hands it over from a computer (its docs/remote-setup.md): the
// install folder, the Windows libraries and Steam's record of the install, in the app's folder on the shared storage.
struct GameFiles {
  std::filesystem::path install;
  std::filesystem::path system32;
};

// The game in `external`, that folder; one just handed over is moved to its place first, by its name alone. nullopt
// when there is neither. One that is not the game stays where it is with the reason beside it, and that reason is
// thrown.
std::optional<GameFiles> game_in(const std::filesystem::path &external);

} // namespace bl2::app
