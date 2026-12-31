#pragma once

#include "title/every_frame.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace bl2::title {

// The travel station's definition by its name ("IceEast" and the like), asked of `controller`, a
// WillowPlayerController. Throws std::runtime_error when there is none.
std::uint32_t find_station(const Frame &frame, std::uint32_t controller, std::string_view name);

// A map's name, an index of g_Names, in small letters: the engine writes the same one both ways.
std::string region_name(const win32guest::memory::AddressSpace &memory, std::uint32_t name);
// The map a station's definition leads to.
std::string region_of(const Frame &frame, std::uint32_t station);

struct Visit {
  std::uint32_t controller = 0;
  std::uint32_t station = 0;
};

// Has the character the game keeps for `controller`'s player, who has saved, start at a station the next time they come
// into a region.
void start_at(const Frame &frame, const Visit &visit);

// Takes `controller`'s player to a station of the region they are in.
void teleport_to(const Frame &frame, const Visit &visit);

} // namespace bl2::title
