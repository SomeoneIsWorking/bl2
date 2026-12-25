#pragma once

#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace bl2::title {

// Two players on one screen (plan 0029): the console versions' mode, which the PC version holds switched off. A second
// gamepad's Start or A in the main menu then adds its player.
void allow_split_screen(win32guest::process::Process &process);

// What the PC version, made for one player, answers a second one.
std::vector<win32guest::process::GuestOverride> split_screen_overrides();

// How many play at this machine, as the game has it.
std::uint32_t players_here(const win32guest::memory::AddressSpace &memory);
// Whether a menu that lets a second player in is open: the main menu or the pause menu.
bool offers_second_place(const win32guest::memory::AddressSpace &memory);

// Menus and prompts for two who play with different things: a first player without a gamepad keeps the mouse in menus
// and the keyboard's prompts, and a prompt for the second names their own button. Start takes the offered place.
using HasGamepad = std::function<bool(win32guest::process::Process &)>;
std::vector<win32guest::process::GuestOverride> second_player_menu_overrides(HasGamepad first_player_has_one);

} // namespace bl2::title
