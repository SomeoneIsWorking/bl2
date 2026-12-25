#pragma once

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <vector>

namespace bl2::title {

// Two players on one screen (plan 0029): the console versions' mode, which the PC version holds switched off. A second
// gamepad's Start or A in the main menu then adds its player.
void allow_split_screen(win32guest::process::Process &process);

// What the PC version, made for one player, answers a second one.
std::vector<win32guest::process::GuestOverride> split_screen_overrides();

} // namespace bl2::title
