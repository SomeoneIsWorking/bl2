#pragma once

#include "title/native/native_functions.hpp"
#include "title/native/patch.hpp"

#include <span>
#include <vector>

// The shadows of a light for a graphics chip that draws in tiles, as phones have. Such a chip reads a target back and
// writes it out whenever the game draws to another in between, and the game draws each shadow's map and lays it on the
// picture before it starts the next one.
//
// So every map is drawn first, and then all are laid on the picture. The maps of objects and of the sun's farther
// shadows share one texture for that, twice as wide, where each has its place: the game's code allows for it.
//
// A map is a depth texture, but Direct3D 9 draws nothing without a colour target, and the game keeps one of 32 bits a
// pixel beside each map for that, without writing to it. It becomes one of the format NULL, which has no memory.
//
// Only for a chip the game takes for a newer AMD one, as DXVK presents those of phones: it then uses depth textures,
// and has no use for the pixel format NULL takes over.
namespace bl2::title::native {

// Both or neither.
[[nodiscard]] std::vector<Patch> tiled_shadow_patches();
[[nodiscard]] std::span<const Function> tiled_shadow_functions();

} // namespace bl2::title::native
