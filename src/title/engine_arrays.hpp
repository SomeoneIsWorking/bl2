#pragma once

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bl2::title {

// `text`, ASCII, as the dwords of the UTF-16 the engine's strings hold, its closing zero unit included.
std::vector<std::uint32_t> engine_text(std::string_view text);
// The units of such a text, which the string's count and room both say.
constexpr std::uint32_t engine_text_units(std::string_view text) {
  return static_cast<std::uint32_t>(text.size() + 1);
}

// The engine's arrays (data, count, room: three dwords) refilled in memory of the engine's own allocator, which
// frees or grows them later. Guest code runs on `thread` to reach that allocator.
class EngineArrays {
public:
  EngineArrays(win32guest::process::Process &process, std::uint32_t thread_id);

  // `count` elements, made up of `words`.
  void set_words(std::uint32_t array, std::span<const std::uint32_t> words, std::uint32_t count);
  // An array of strings; the strings it held are freed.
  void set_strings(std::uint32_t array, std::span<const std::string> texts);
  // The first `count` strings stay; the rest are freed.
  void keep_strings(std::uint32_t array, std::uint32_t count);

private:
  // `block` (0 for a new one) at a new size; size 0 frees it.
  std::uint32_t reallocate(std::uint32_t block, std::uint32_t bytes);

  win32guest::process::Process &process_;
  win32guest::process::GuestThread &thread_;
};

} // namespace bl2::title
