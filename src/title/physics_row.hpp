#pragma once

#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <vector>

namespace bl2::title {

// The video page greys its PhysX row unless an NVIDIA card is there to run the level (issue 0052). The port's own
// physics runs every level, so with it the answer is yes.
win32guest::process::GuestOverride physics_row_override();

// A change of PhysX Effects holds at once, for whatever is made from then on; the game reads the setting only at its
// start (issue 0058).
FrameAction physics_level_follows();
// Every level gets what fluids need, which the game makes with the level and leaves out while the effects are on Low:
// the parts that draw them, and their place in the physics scene.
win32guest::process::GuestOverride fluids_drawn_at_any_level_override();
std::vector<win32guest::process::CodePatch> fluids_in_every_scene_patches();

} // namespace bl2::title
