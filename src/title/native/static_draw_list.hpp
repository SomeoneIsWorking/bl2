#pragma once

#include "borderlands2_symbols.hpp"
#include "title/native/patch.hpp"

#include "cpu.h"

#include <cstdint>
#include <span>

// Drawing what a view sees of a list of static meshes. The game's function walks every mesh of every material in the
// list and looks each one's number up in the view's visibility bytes, of which few are set. The walk is native; the
// drawing of a mesh it finds stays the game's, so its loop is patched to call the walk.
namespace bl2::title::native {

// Where the loop calls the walk: inside its own code that the patch leaves unused.
inline constexpr std::uint32_t kStaticDrawListFirst = symbols::borderlands2::StaticDrawList_DrawVisible + 0x40;
inline constexpr std::uint32_t kStaticDrawListNext = symbols::borderlands2::StaticDrawList_DrawVisible + 0x50;

int static_draw_list_first(X86pCpu *cpu);
int static_draw_list_next(X86pCpu *cpu);

[[nodiscard]] std::span<const Patch> static_draw_list_patches();

} // namespace bl2::title::native
