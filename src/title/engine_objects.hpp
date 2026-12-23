#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bl2::title {

// UE3 objects in this build's guest memory (bl2-decomp docs/notes/engine-anchors.md): field offsets read from
// UObject::GetPathName (`0x004ada80`) and UObject::ProcessEvent (`0x00592bd0`).
namespace ue3 {
inline constexpr std::uint32_t kObjectOuter = 0x28;
inline constexpr std::uint32_t kObjectName = 0x2c; // FName: the GNames index, then the instance number
inline constexpr std::uint32_t kObjectClass = 0x34;
inline constexpr std::uint32_t kFieldNext = 0x3c;
inline constexpr std::uint32_t kStructSuper = 0x48;
inline constexpr std::uint32_t kStructChildren = 0x4c;
inline constexpr std::uint32_t kFunctionParmsSize = 0x9e; // std::uint16_t
} // namespace ue3

// The name of the GNames entry `index` names; nullopt when the table or the entry is unreadable.
std::optional<std::string> engine_name(const win32guest::memory::AddressSpace &memory, std::uint32_t index);

// Whether `object`'s name is `name` (instance number aside).
bool object_named(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);

// The function `name` that `object`'s class or one of its superclasses declares; 0 when none does.
std::uint32_t
find_function(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);

// What GObjects holds now: how many object slots, and the package of each World object, which is
// the loaded map's name (a persistent level and its streamed sublevels).
struct LoadedObjects {
  std::uint32_t count = 0;
  std::vector<std::string> worlds;
};
// Empty when GObjects is unreadable; a walk of every object, so for a frozen guest, not per frame.
std::optional<LoadedObjects> loaded_objects(const win32guest::memory::AddressSpace &memory);

} // namespace bl2::title
