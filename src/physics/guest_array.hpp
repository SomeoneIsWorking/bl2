#pragma once

#include "physics/guest_values.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace bl2::physics {

// Where the game wants one value of each of its elements: element i at address + i * stride. An address of 0 is not
// wanted.
struct GuestArray {
  std::uint32_t address = 0;
  std::uint32_t stride = 0;
};

inline GuestArray guest_array(const GuestValues &guest, std::uint32_t pointer, std::uint32_t stride) {
  return {.address = guest.word(pointer), .stride = guest.word(stride)};
}

// Writes `value(i)` for each of `count` elements from `first` on, in an array the game may interleave with others: the
// whole stretch at once, with what lies between the elements kept.
template <class Value>
void put_all(const GuestValues &guest, const GuestArray &array, std::uint32_t first, std::size_t count, Value value) {
  if (array.address == 0 || count == 0) {
    return;
  }
  using Element = decltype(value(std::size_t{0}));
  const std::uint32_t begin = array.address + (first * array.stride);
  std::vector<std::uint8_t> bytes(((count - 1) * array.stride) + sizeof(Element));
  guest.bytes(begin, bytes);
  for (std::size_t i = 0; i < count; ++i) {
    const Element element = value(i);
    std::memcpy(bytes.data() + (i * array.stride), &element, sizeof element);
  }
  guest.put_bytes(begin, bytes);
}

// The array's first `count` elements.
template <class Element>
std::vector<Element> get_all(const GuestValues &guest, const GuestArray &array, std::size_t count) {
  std::vector<Element> elements(count);
  if (count == 0) {
    return elements;
  }
  std::vector<std::uint8_t> bytes(((count - 1) * array.stride) + sizeof(Element));
  guest.bytes(array.address, bytes);
  for (std::size_t i = 0; i < count; ++i) {
    std::memcpy(&elements[i], bytes.data() + (i * array.stride), sizeof(Element));
  }
  return elements;
}

// Counts, at an address that may be 0.
inline void put_count(const GuestValues &guest, std::uint32_t address, std::size_t count) {
  if (address != 0) {
    guest.put_word(address, static_cast<std::uint32_t>(count));
  }
}

} // namespace bl2::physics
