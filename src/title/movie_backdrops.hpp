#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace bl2::title {

// A Flash movie of the game's with every plain rectangle that covers its whole stage made wide enough for a screen of
// four by one, about its own middle; nullopt when it has none, or is no movie. The menus' stages are 16:9 and fitted to
// the screen's height, so their dark backdrops end before a wider screen does (issue 0033).
std::optional<std::vector<std::uint8_t>> with_wide_backdrops(std::span<const std::uint8_t> movie);

// Each movie the game opens gets its backdrops widened (bl2-decomp docs/notes/flash-movies.md).
win32guest::process::GuestOverride wide_backdrops_override();

} // namespace bl2::title
