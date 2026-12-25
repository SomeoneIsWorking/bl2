#include "title/native/scene_passes.hpp"

#include "borderlands2_symbols.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

// SceneRenderer_BeginGroup's code: EDI is the renderer, ESI the group, and EBP + 0x14 tells whether to test occlusion.
constexpr std::uint32_t kGroup = exe::SceneRenderer_BeginGroup;
constexpr std::uint32_t kTestsOcclusion = kGroup + 0xa1; // je over the CALL of SceneRenderer_BeginOcclusionTests
constexpr std::uint32_t kShowsDensity = kGroup + 0xfb;   // jne to the view of texture density, for the engine's makers
constexpr std::uint32_t kDensity = kGroup + 0x138;       // that view's code, 28 bytes
constexpr std::uint32_t kDrawsWorld = kGroup + 0x17c;    // the CALL of SceneRenderer_BasePass and its arguments
constexpr std::uint32_t kWorldDrawn = kGroup + 0x186;    // its result is in ESI

constexpr std::array<std::uint8_t, 2> kNoJump{0x90, 0x90};
constexpr std::array<std::uint8_t, 1> kAlwaysJump{0xeb};

// push esi; mov ecx, edi; call the base pass; mov esi, eax; cmp [ebp + 0x14], 0; je +7; mov ecx, edi; call the tests;
// jmp on
constexpr auto kWorldThenTests =
    joined(std::array<std::uint8_t, 3>{0x56, 0x8b, 0xcf},
           transfer(kCallOpcode, {.from = kDensity + 3, .to = exe::SceneRenderer_BasePass}),
           std::array<std::uint8_t, 10>{0x8b, 0xf0, 0x83, 0x7d, 0x14, 0x00, 0x74, 0x07, 0x8b, 0xcf},
           transfer(kCallOpcode, {.from = kDensity + 18, .to = exe::SceneRenderer_BeginOcclusionTests}),
           std::array<std::uint8_t, 2>{0xeb, kWorldDrawn - (kDensity + 25)});
static_assert(kWorldThenTests.size() <= 28);

constexpr auto kToWorldThenTests = transfer(kJumpOpcode, {.from = kDrawsWorld, .to = kDensity});

} // namespace

std::vector<Patch> no_depth_pass_patches() {
  return {{.address = exe::SceneRenderer_ChoosesPrePass, .bytes = kNoJump},
          {.address = kTestsOcclusion, .bytes = kAlwaysJump},
          {.address = kShowsDensity, .bytes = kNoJump},
          {.address = kDensity, .bytes = kWorldThenTests},
          {.address = kDrawsWorld, .bytes = kToWorldThenTests}};
}

} // namespace bl2::title::native
