#pragma once

#include <filesystem>

namespace bl2::config {

inline constexpr int kOutlinesAsInTheGame = 10;
inline constexpr int kFrameRateOfScreen = 0;
// What touch controls show. In the first two the weapon fires by itself while an enemy is in the crosshair.
inline constexpr int kSimpleTouch = 0;
inline constexpr int kAllButtonsAutoFire = 1;
inline constexpr int kAllButtons = 2;

// Whether a shot goes to the enemy at the crosshair. Until the player chooses, where the weapon fires by itself.
inline constexpr int kAimHelpWithAutoFire = -1;
inline constexpr int kAimHelpOff = 0;
inline constexpr int kAimHelpOn = 1;

// Whether ammo, health and money come out of opened boxes by themselves. Until the player chooses, by touch, where
// aiming at each box for the button is the slow part of it.
inline constexpr int kPickupsByTouch = -1;
inline constexpr int kPickupsOff = 0;
inline constexpr int kPickupsOn = 1;

// The settings the port adds to the game's own menus.
struct PlayerChoices {
  int picture_height = 0; // 720 for 720p and so on; 0 follows the display
  bool full_screen = true;
  int frame_rate = kFrameRateOfScreen; // the limit in frames a second; 0 is the display's own rate
  int scope_sensitivity = 5;           // 1 to 10; 5 turns at the hip's speed across the screen
  int outlines = kOutlinesAsInTheGame; // the ink outlines' strength, 0 for none
  int touch_buttons = kSimpleTouch;
  int aim_help = kAimHelpWithAutoFire;
  int pickups_by_themselves = kPickupsByTouch;
  bool claptrap_is_not_funny = false; // his lines end at once and he goes at twice his pace
  bool split_side_by_side = true;     // two players' views; a screen that is not wide has them one above the other
  bool travel_apart = true;           // two players may be in different regions

  bool operator==(const PlayerChoices &) const = default;
};

// Whether the aim help is on for a player who has `touch` controls or none.
constexpr bool aim_help_on(const PlayerChoices &choices, bool touch) {
  return choices.aim_help == kAimHelpWithAutoFire ? touch && choices.touch_buttons != kAllButtons
                                                  : choices.aim_help == kAimHelpOn;
}

constexpr bool pickups_by_themselves_on(const PlayerChoices &choices, bool touch) {
  return choices.pickups_by_themselves == kPickupsByTouch ? touch : choices.pickups_by_themselves == kPickupsOn;
}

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
