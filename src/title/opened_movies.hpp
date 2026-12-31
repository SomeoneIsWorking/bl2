#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// A Flash movie's file as it is to be, given its path and what it is so far; nullopt leaves it.
using MovieEdit =
    std::function<std::optional<std::vector<std::uint8_t>>(std::string_view path, std::span<const std::uint8_t> movie)>;

// Each movie the game opens gets `edits` made to it, one after another (bl2-decomp docs/notes/flash-movies.md).
win32guest::process::GuestOverride opened_movies_override(std::vector<MovieEdit> edits, suspend::KeptState &kept);

} // namespace bl2::title
