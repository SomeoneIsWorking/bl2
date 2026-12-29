#pragma once

#include "title/player_tick.hpp"

#include <functional>

namespace bl2::title {

// A key of the keyboard that fires, for a player who has no mouse (plan 0050): while `typing()`, FIRE in the game's own
// list of keys moves from the left mouse button to a key, unless the player has put it on one. It goes on the game's
// list for the run and not into the profile, which a computer with a mouse may read.
PlayerTickAction fire_key(std::function<bool()> typing);

} // namespace bl2::title
