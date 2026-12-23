#pragma once

#include <filesystem>

namespace bl2::config {

// The settings the port adds to the game's own menus.
struct PlayerChoices {
  int picture_height = 0; // 720 for 720p and so on; 0 follows the display
  bool full_screen = true;
  int scope_sensitivity = 5;          // 1 to 10; 5 turns at the hip's speed across the screen
  bool claptrap_is_not_funny = false; // his lines end at once and he goes at twice his pace

  bool operator==(const PlayerChoices &) const = default;
};

// The player's choices and the JSON file that keeps them.
class PlayerSettings {
public:
  // The file's choices; a missing file, or a member that is missing or out of range, leaves the default.
  explicit PlayerSettings(std::filesystem::path file);

  [[nodiscard]] const PlayerChoices &choices() const {
    return choices_;
  }
  // Saves when something changed; a failed save is logged and the choices hold for the run.
  void choose(const PlayerChoices &choices);

private:
  std::filesystem::path file_;
  PlayerChoices choices_;
};

} // namespace bl2::config
