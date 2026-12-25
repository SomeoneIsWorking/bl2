#pragma once

#include "title/native/patch.hpp"

#include <vector>

// A shadow map is a depth texture, but Direct3D 9 draws nothing without a colour target, so the game keeps one of 32
// bits a pixel beside each map and writes nothing to it. A graphics chip that draws in tiles reads all of it back for
// every map.
namespace bl2::title::native {

// Makes those targets of the format NULL, which has no memory and which DXVK leaves out. Only for a chip the game takes
// for a newer AMD one, as DXVK presents those of phones: with others the game may use the pixel format this takes over.
[[nodiscard]] std::vector<Patch> no_shadow_colour_patches();

} // namespace bl2::title::native
