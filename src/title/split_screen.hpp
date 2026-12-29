#pragma once

#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace bl2::title {

// Two players on one screen (plan 0029): the console versions' mode, which the PC version holds switched off. A second
// gamepad's Start or A in the main menu then adds its player.
void allow_split_screen(win32guest::process::Process &process);

// What the PC version, made for one player, answers a second one.
std::vector<win32guest::process::GuestOverride> split_screen_overrides();

// How many play at this machine, as the game has it.
std::uint32_t players_here(const win32guest::memory::AddressSpace &memory);
// The open menu that lets a second player in, the main menu or the pause menu; 0 while there is none.
std::uint32_t menu_with_second_place(const win32guest::memory::AddressSpace &memory);

// Menus and prompts for two who play with different things: one who uses the keyboard keeps the mouse in menus and the
// keyboard's prompts, and a prompt for the second names their own button. `by_gamepad` says of a player, 0 or 1,
// whether they use a gamepad; nullopt leaves it to the game.
using ByGamepad =
    std::function<std::optional<bool>(const win32guest::memory::AddressSpace &memory, std::uint32_t player)>;
std::vector<win32guest::process::GuestOverride> second_player_menu_overrides(ByGamepad by_gamepad);

} // namespace bl2::title
