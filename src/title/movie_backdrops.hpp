#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace bl2::title {

// A Flash movie of the game's with every plain rectangle that covers its whole stage made wide enough for a screen of
// four by one, about its own middle; nullopt when it has none, or is no movie. The menus' stages are 16:9 and fitted to
// the screen's height, so their dark backdrops end before a wider screen does (issue 0033).
std::optional<std::vector<std::uint8_t>> with_wide_backdrops(std::span<const std::uint8_t> movie);

} // namespace bl2::title
