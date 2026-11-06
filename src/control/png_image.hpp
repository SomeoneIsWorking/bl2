#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace bl2::control {

// An opaque PNG of rows of BGRA bytes, in stored DEFLATE blocks: a screenshot needs no compression.
[[nodiscard]] std::string png_from_bgra(std::span<const std::uint8_t> bgra, std::uint32_t width, std::uint32_t height);

} // namespace bl2::control
