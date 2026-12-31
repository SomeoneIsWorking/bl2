#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <string_view>

namespace bl2::title {

// Where the field `name` of `object` is, and what it holds. They throw std::runtime_error when its class has none.
std::uint32_t place_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);
std::uint32_t value_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);

// A true-or-false field of the game's objects.
struct Flag {
  std::uint32_t offset = 0;
  std::uint32_t mask = 0;
};

// The field `name` of `object`'s class. Throws std::runtime_error when it has none.
Flag flag_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name);
bool has_flag(const win32guest::memory::AddressSpace &memory, std::uint32_t object, const Flag &flag);
void set_flag(win32guest::memory::AddressSpace &memory, std::uint32_t object, const Flag &flag, bool value);

} // namespace bl2::title
