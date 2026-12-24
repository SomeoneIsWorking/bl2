#pragma once

#include "borderlands2_symbols.hpp"
#include "title/native/patch.hpp"

#include "cpu.h"

#include <cstdint>
#include <span>

// The constants and textures of a material, which every draw with it sets from the values its expressions came to.
// The expressions stay the game's; its functions are patched to call the native part once those are done.
namespace bl2::title::native {

// Where the game's functions call it: inside their own code that the patches leave unused.
inline constexpr std::uint32_t kMaterialPixelConstants = symbols::borderlands2::MaterialPixelConstants_Set + 0xa0;
inline constexpr std::uint32_t kMaterialVertexConstants = symbols::borderlands2::MaterialVertexConstants_Set + 0xa0;

int material_pixel_constants_set(X86pCpu *cpu);
int material_vertex_constants_set(X86pCpu *cpu);

[[nodiscard]] std::span<const Patch> material_constants_patches();

} // namespace bl2::title::native
