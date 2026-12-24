#pragma once

#include "title/native/native_functions.hpp"
#include "title/native/patch.hpp"

#include <vector>

// Drawing what a view sees of a list of static meshes. The game's functions for it walk every mesh of every material in
// the list and look each one's number up in the view's visibility bytes, of which few are set. The walk is native; the
// drawing of a mesh it finds stays the game's, so their loops are patched to call the walk.
namespace bl2::title::native {

[[nodiscard]] std::vector<Function> static_draw_list_functions();
[[nodiscard]] std::vector<Patch> static_draw_list_patches();

} // namespace bl2::title::native
