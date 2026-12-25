#pragma once

#include "title/native/patch.hpp"

#include <vector>

// The game draws the depth of the whole world before it draws the world, so that no pixel is shaded for a surface
// behind another. The graphics chips of phones sort that out by themselves, and there the pass only costs its draws.
namespace bl2::title::native {

// Leaves the pass out. The boxes the game asks the chip about, which are tested against its depth, are drawn after the
// world instead.
[[nodiscard]] std::vector<Patch> no_depth_pass_patches();

} // namespace bl2::title::native
