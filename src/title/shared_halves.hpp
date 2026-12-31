#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <span>

namespace bl2::title {

// The original gives the first player the whole picture while a player of a shared screen has no body yet, and while
// the first one watches a scene. With the players in different regions (plan 0053) both keep their halves through that:
// this lays them out then, and returns false when nothing of the kind goes on and the original's own layout is right.
bool keep_halves(win32guest::memory::AddressSpace &memory, std::span<const std::uint32_t> players);

} // namespace bl2::title
