#pragma once

#include "borderlands2_symbols.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bl2::title {

// Borderlands2.exe's addresses and object fields, generated from bl2-decomp's maps.
namespace exe = symbols::borderlands2;

// The name of the g_Names entry `index` names; nullopt when the table or the entry is unreadable.
std::optional<std::string> engine_name(const win32guest::memory::AddressSpace &memory, std::uint32_t index);

// The index of the g_Names entry `name`; 0, "None", when there is none. It looks at every entry.
std::uint32_t find_name(const win32guest::memory::AddressSpace &memory, std::string_view name);

// Whether `object`'s name is `name` (instance number aside).
bool object_named(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);

// The field, a function or a property, `name` that `object`'s class or one of its superclasses declares; 0 when none
// does.
std::uint32_t find_field(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);

// The PlayerController of a player at this machine, the first being 0; 0 while there is no such player.
std::uint32_t player_controller(const win32guest::memory::AddressSpace &memory, std::uint32_t player);
std::uint32_t first_player_controller(const win32guest::memory::AddressSpace &memory);

// What g_Objects holds now: how many object slots, and the package of each World object, which is
// the loaded map's name (a persistent level and its streamed sublevels).
struct LoadedObjects {
  std::uint32_t count = 0;
  std::vector<std::string> worlds;
};
// Empty when g_Objects is unreadable; a walk of every object, so for a frozen guest, not per frame.
std::optional<LoadedObjects> loaded_objects(const win32guest::memory::AddressSpace &memory);

} // namespace bl2::title
