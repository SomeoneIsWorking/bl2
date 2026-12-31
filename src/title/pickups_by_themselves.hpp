#pragma once

#include "title/every_frame.hpp"

#include <functional>

namespace bl2::title {

class Worlds;

// The game takes ammo, health and money off the ground for whoever walks by, but what lies in an opened box waits for
// the button. With this it comes by itself too, for each player at this machine, while it is of use to them, within
// their reach and in their sight (plan 0059). `on` is asked all the time; `worlds` must outlive the process.
FrameAction pickups_by_themselves(Worlds &worlds, std::function<bool()> on);

} // namespace bl2::title
