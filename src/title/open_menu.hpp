#pragma once

#include "win32guest/memory/address_space.hpp"

namespace bl2::title {

// Whether the main menu, the pause menu or the status menu is open, or there is no player yet to play. Any thread may
// ask while the game runs.
bool menu_open(const win32guest::memory::AddressSpace &memory);

} // namespace bl2::title
