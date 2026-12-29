#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The game's menus and its display in play have a layout for wide screens and one for narrow ones. The wide one fits a
// screen of 16:10 and no narrower, but the game takes it for everything wider than 3:2, a tablet of 1.52:1 included,
// whose sides then cut it off (issue 0048). This moves the choice to where the wide layout fits.
win32guest::process::GuestOverride narrow_layout_override();

} // namespace bl2::title
