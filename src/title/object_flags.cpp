#include "title/object_flags.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <stdexcept>
#include <string>

namespace bl2::title {

using win32guest::services::load32;

namespace {

std::uint32_t
existing_field(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t field = find_field(memory, object, name);
  if (field == 0) {
    throw std::runtime_error("an object of the game has no " + std::string(name));
  }
  return field;
}

} // namespace

std::uint32_t place_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  return object + load32(memory, existing_field(memory, object, name) + exe::UProperty_offset);
}

std::uint32_t value_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  return load32(memory, place_of(memory, object, name));
}

Flag flag_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t field = existing_field(memory, object, name);
  return {.offset = load32(memory, field + exe::UProperty_offset),
          .mask = load32(memory, field + exe::UBoolProperty_mask)};
}

bool has_flag(const win32guest::memory::AddressSpace &memory, std::uint32_t object, const Flag &flag) {
  return (load32(memory, object + flag.offset) & flag.mask) != 0;
}

void set_flag(win32guest::memory::AddressSpace &memory, std::uint32_t object, const Flag &flag, bool value) {
  const std::uint32_t place = object + flag.offset;
  const std::uint32_t others = load32(memory, place) & ~flag.mask;
  win32guest::services::store32(memory, place, value ? others | flag.mask : others);
}

} // namespace bl2::title
