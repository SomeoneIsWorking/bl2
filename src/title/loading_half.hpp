#pragma once

#include "title/every_frame.hpp"

#include <cstdint>

namespace bl2::title {

// A player on the way to another region.
struct Traveller {
  std::uint32_t player = 0;  // a LocalPlayer
  std::uint32_t station = 0; // the TravelStationDefinition they go to
};

// Covers the traveller's part of the picture, which has no view yet, with where they go and that it loads, in the
// game's own words. `canvas` is the engine's Canvas, in the middle of drawing the game's window.
void draw_loading_half(const Frame &frame, const Traveller &traveller, std::uint32_t canvas);

} // namespace bl2::title
