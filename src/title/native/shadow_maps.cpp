#include "title/native/shadow_maps.hpp"

#include "borderlands2_symbols.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

// The game's pixel format for AMD's depth textures of old, which it uses for nothing on a newer chip.
constexpr std::uint8_t kSpareFormat = 21;
// The operand of the instruction that gives its Direct3D format.
constexpr std::uint32_t kSpareFormatMeaning = exe::D3D9Device_Construct + 0x729;
constexpr std::array<std::uint8_t, 4> kNull{'N', 'U', 'L', 'L'};

// The operands of `push 14`, the format of the colour texture and its surface, for the maps of objects and of scenes.
constexpr std::uint32_t kCreates = exe::SceneTargets_Create;
constexpr std::array<std::uint32_t, 4> kColourFormats{
    kCreates + 0x17fd, kCreates + 0x1837, kCreates + 0x1878, kCreates + 0x18b8};
constexpr std::array<std::uint8_t, 1> kSpare{kSpareFormat};

} // namespace

std::vector<Patch> no_shadow_colour_patches() {
  std::vector<Patch> patches{{.address = kSpareFormatMeaning, .bytes = kNull}};
  for (const std::uint32_t format : kColourFormats) {
    patches.push_back({.address = format, .bytes = kSpare});
  }
  return patches;
}

} // namespace bl2::title::native
