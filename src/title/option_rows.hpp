#pragma once

#include "config/player_settings.hpp"
#include "title/device_rows.hpp"
#include "title/script_events.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <memory>
#include <vector>

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// The rows the port adds to the game's options pages (bl2-decomp docs/notes/options-menu.md). Their values live in
// `settings`, which outlives the process.
struct OptionRowChoice {
  bool scope_sensitivity = true; // a slider on the controller page, under SENSITIVITY Y (plan 0018)
  bool claptrap = true;          // I DON'T THINK CLAPTRAP IS FUNNY on the gameplay page (plan 0021)
  bool gamepad_inverts = false;  // the game's own four on the controller page (plan 0025)
  bool toggles = true;           // the game's CROUCH TOGGLE and ZOOM TOGGLE on the gameplay page
  bool touch_buttons = false;    // TOUCH CONTROLS on the gameplay page (plan 0032)
  bool outlines = true;          // a slider on the video page, above UI SWAY (plan 0022)
};
struct OptionRows {
  std::vector<win32guest::process::GuestOverride> overrides;
  ScriptEventListener listener;
};
// `devices`, if any, have their rows on the controller page, before the button preset (plan 0051).
OptionRows option_rows(config::PlayerSettings &settings,
                       OptionRowChoice shown,
                       std::shared_ptr<DeviceRows> devices,
                       suspend::KeptState &kept);

} // namespace bl2::title
