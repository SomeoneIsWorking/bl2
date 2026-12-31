#pragma once

#include "title/every_frame.hpp"

#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the engine's worlds hold, for title::Worlds.
namespace bl2::title {

// The map every journey starts from, which the region is streamed into, and what the copies of it are called here that
// lie beside the one of that name: this and a number.
inline constexpr std::string_view kLoaderMap = "Loader";
inline constexpr std::string_view kLoaderBeside = "LoaderBeside";

// The players at this machine that the engine's list holds, as LocalPlayers.
std::vector<std::uint32_t> read_players(const win32guest::memory::AddressSpace &memory);
// Never more players than the list held once, so there is room.
void write_players(win32guest::memory::AddressSpace &memory, std::span<const std::uint32_t> players);

std::uint32_t world_info(win32guest::process::Process &process, std::uint32_t thread_id, std::uint32_t world);
// The map streamed into a world, in small letters.
std::string region_in(const Frame &frame, std::uint32_t world);
// How many machines have joined a world of this copy.
std::uint32_t guests_of(const win32guest::memory::AddressSpace &memory, std::uint32_t world);
// Whether another copy of the game holds the world, and this one has a likeness of it.
bool is_elsewhere(const win32guest::memory::AddressSpace &memory, std::uint32_t world);
// Whether a package is a level that is not one of this world's, or is stored in one.
bool level_of_another(win32guest::process::Process &process,
                      std::uint32_t thread_id,
                      std::uint32_t package,
                      std::uint32_t world);
// Whether a world is asked for another map.
bool goes_elsewhere(const Frame &frame, std::uint32_t world);

// The objects in one of the engine's arrays, without the empty places.
std::vector<std::uint32_t> read_array(const win32guest::memory::AddressSpace &memory, std::uint32_t array);
// The clean-up clears every reference to the object.
void mark_destroyed(win32guest::memory::AddressSpace &memory, std::uint32_t object);

} // namespace bl2::title
