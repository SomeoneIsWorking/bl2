#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace bl2::image {

// A compressed PNG of rows of BGRA bytes, top first, encoded by SDL (SDL_SavePNG_IO). Throws
// std::runtime_error with SDL's reason when it cannot be encoded.
[[nodiscard]] std::string png_from_bgra(std::span<const std::uint8_t> bgra, std::uint32_t width, std::uint32_t height);

} // namespace bl2::image
