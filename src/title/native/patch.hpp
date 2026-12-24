#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace bl2::title::native {

// Bytes that replace the game's own code at an address.
struct Patch {
  std::uint32_t address;
  std::span<const std::uint8_t> bytes;
};

// The five bytes of a CALL (0xe8) or JMP (0xe9) at `from`.
inline constexpr std::uint8_t kCallOpcode = 0xe8;
inline constexpr std::uint8_t kJumpOpcode = 0xe9;
struct Route {
  std::uint32_t from;
  std::uint32_t to;
};
constexpr std::array<std::uint8_t, 5> transfer(std::uint8_t opcode, const Route &route) {
  const std::uint32_t distance = route.to - (route.from + 5);
  return {opcode,
          static_cast<std::uint8_t>(distance),
          static_cast<std::uint8_t>(distance >> 8U),
          static_cast<std::uint8_t>(distance >> 16U),
          static_cast<std::uint8_t>(distance >> 24U)};
}

template <std::size_t... Sizes> constexpr auto joined(const std::array<std::uint8_t, Sizes> &...parts) {
  std::array<std::uint8_t, (Sizes + ...)> all{};
  auto at = all.begin();
  ((at = std::ranges::copy(parts, at).out), ...);
  return all;
}

} // namespace bl2::title::native
