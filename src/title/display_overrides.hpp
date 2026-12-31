#pragma once

#include "config/player_settings.hpp"
#include "title/display_modes.hpp"
#include "title/every_frame.hpp"
#include "title/frame_rates.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <string>
#include <vector>

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// The game's Resolution and Window Mode pages offer DisplayModes' sizes, full screen or a window
// (bl2-decomp docs/notes/options-menu.md), and the player's choice is kept in `settings`, which outlives the process.
struct DisplayMenus {
  std::vector<win32guest::process::GuestOverride> overrides;
  // While the choice is Auto the picture keeps the size the window has in the display's own pixels, and the player may
  // drag the window to any. Full screen, it keeps the size the choice has on the display the window is on.
  FrameAction follow_window;
};

// `on_display`: the guest's screen is the display the window is on, not one a tool gave it.
DisplayMenus display_menus(DisplayModes modes,
                           FrameRates rates,
                           config::PlayerSettings &settings,
                           bool on_display,
                           suspend::KeptState &kept);

// A new size does not wait for the textures on order, which can be a gigabyte after a level load. They come to memory a
// device reset leaves alone (bl2-decomp docs/notes/options-menu.md).
std::vector<win32guest::process::CodePatch> resize_while_streaming_patches();

// The game's command line for the saved choice.
std::string display_arguments(const DisplayModes &modes, const config::PlayerChoices &choices);

} // namespace bl2::title
