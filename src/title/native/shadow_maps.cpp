#include "title/native/shadow_maps.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <algorithm>
#include <array>
#include <bit>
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

// Where that function works out the width and height of the objects' map, in EDI and EBX.
constexpr std::uint32_t kSizesMap = kCreates + 0x17b8;
constexpr std::uint32_t kMapSized = kCreates + 0x17ed;
constexpr std::uint32_t kSizeOfSharedMap = kSizesMap + 0x10; // our function, in code that no longer runs

// The two callers of SceneTargets_ShadowMapSize that ask how large one shadow may be, by their return addresses.
constexpr std::array<std::uint32_t, 2> kAsksForOneShadow{exe::ShadowDistances_Place + 0x288,
                                                         exe::ShadowDistance_Constants + 0x63};

// Where Shadow_DrawMap clears the shadow's place in a depth texture.
constexpr std::uint32_t kClears = exe::Shadow_DrawMap + 0x14e;
constexpr std::uint32_t kCleared = exe::Shadow_DrawMap + 0x17b;
constexpr std::uint32_t kClearMap = kClears + 0x10; // our function

// SceneRenderer_LightShadows from where it has its list, with its state in the frame, by its distance below EBP.
constexpr std::uint32_t kLoop = exe::SceneRenderer_LightShadows + 0x2b6;
constexpr std::uint32_t kStep = kLoop + 14;
constexpr std::uint32_t kNextStep = kLoop + 0x40;                             // our function
constexpr std::uint32_t kBeginsMap = exe::SceneRenderer_LightShadows + 0x457; // shadow in ESI, EDI: the scenes' map
constexpr std::uint32_t kDrawsMap = exe::SceneRenderer_LightShadows + 0x462;  // the same, in a map that has begun
constexpr std::uint32_t kMapReturns = kDrawsMap + 0xb;                        // from Shadow_DrawMap
constexpr std::uint32_t kMapDrawn = exe::SceneRenderer_LightShadows + 0x4b6;
constexpr std::uint32_t kLays = exe::SceneRenderer_LightShadows + 0x4f4; // shadow in ESI
constexpr std::uint32_t kLaid = exe::SceneRenderer_LightShadows + 0x503;
constexpr std::uint32_t kEnds = exe::SceneRenderer_LightShadows + 0x520; // the list in ESI, the result in EBX
constexpr std::uint32_t kList = 0x28;
constexpr std::uint32_t kCount = 0x24;
constexpr std::uint32_t kAnyLaid = 0x1c;
constexpr std::uint32_t kAt = 0x18;
constexpr std::uint32_t kRoundEnd = 0x14;   // held a marker for the engine's makers, as the next two did
constexpr std::uint32_t kRoundStart = 0x50; //
constexpr std::uint32_t kDoing = 0x4c;

// What a round does.
enum Doing : std::uint8_t {
  kDrawing,          // the maps
  kLaying,           // the shadows on the picture; also what comes before the first round
  kDrawingSharedMap, // the maps, the last one in the shared texture, which the next can go on in
};

// Side by side: the sun has two shadows for this map, and a chip that draws in tiles writes out unused places too.
constexpr std::uint32_t kPlaces = 2;

// A shadow in guest memory.
class Shadow {
public:
  Shadow(const Memory &memory, std::uint32_t address) : memory_(&memory), address_(address) {}
  [[nodiscard]] std::uint32_t address() const {
    return address_;
  }
  [[nodiscard]] bool seen() const {
    return memory_->load<std::uint8_t>(address_ + exe::Shadow_isSeen) != 0;
  }
  [[nodiscard]] bool reversed() const {
    return memory_->load<std::uint8_t>(address_ + exe::Shadow_isReversed) != 0;
  }
  // In the larger map, as the game decides it.
  [[nodiscard]] bool in_scenes_map() const {
    constexpr std::uint8_t kSun = 3;
    return memory_->word(address_ + exe::Shadow_distance) == 0 &&
           memory_->load<std::uint8_t>(address_ + exe::Shadow_isWholeScene) != 0 &&
           memory_->load<std::uint8_t>(memory_->word(address_ + exe::Shadow_light) + exe::Light_type) == kSun;
  }
  [[nodiscard]] bool first_in_map() const {
    return memory_->word(address_ + exe::Shadow_place) == 0 && memory_->word(address_ + exe::Shadow_place + 4) == 0;
  }
  void put(std::uint32_t across, std::uint32_t down) const {
    memory_->store(address_ + exe::Shadow_place, across);
    memory_->store(address_ + exe::Shadow_place + 4, down);
  }

private:
  const Memory *memory_;
  std::uint32_t address_;
};

// The width and height of one place in the objects' map: the largest shadow with its borders.
std::uint32_t place_size(const Memory &memory) {
  const std::uint32_t setting = memory.word(exe::g_MaxShadowResolution);
  return std::clamp(setting, 1U, memory.word(exe::g_MaxShadowMapWidth) / kPlaces);
}

// The loop's frame.
class Frame {
public:
  Frame(const Memory &memory, std::uint32_t base) : memory_(&memory), base_(base) {}
  [[nodiscard]] std::uint32_t get(std::uint32_t below) const {
    return memory_->word(base_ - below);
  }
  void set(std::uint32_t below, std::uint32_t value) const {
    memory_->store(base_ - below, value);
  }
  // The next shadow of this round that is seen.
  [[nodiscard]] std::uint32_t next() const {
    while (get(kAt) < get(kRoundEnd)) {
      const std::uint32_t at = get(kAt);
      set(kAt, at + 1);
      const Shadow shadow = shadow_at(at);
      if (shadow.seen()) {
        return shadow.address();
      }
    }
    return 0;
  }
  // As many of the shadows left as the two maps hold, each at its place.
  void start_round() const {
    const std::uint32_t start = get(kRoundEnd);
    const std::uint32_t size = place_size(*memory_);
    std::uint32_t in_scenes = 0;
    std::uint32_t placed = 0;
    std::uint32_t end = start;
    for (; end < get(kCount); ++end) {
      const Shadow shadow = shadow_at(end);
      if (!shadow.seen()) {
        continue;
      }
      std::uint32_t &used = shadow.in_scenes_map() ? in_scenes : placed;
      if (used == (&used == &in_scenes ? 1 : kPlaces)) {
        break;
      }
      if (&used == &placed) {
        shadow.put(placed * size, 0);
      }
      ++used;
    }
    set(kRoundStart, start);
    set(kRoundEnd, end);
    set(kAt, start);
  }

private:
  [[nodiscard]] Shadow shadow_at(std::uint32_t index) const {
    return {*memory_, memory_->word(get(kList) + index * 4)};
  }

  const Memory *memory_;
  std::uint32_t base_;
};

// Says in EAX where the loop goes on, with the registers that place expects.
int next_step(X86pCpu *cpu) {
  Call call(*cpu);
  const Frame frame(call.memory, cpu->reg[kX86pEbp]);
  for (;;) {
    if (const std::uint32_t address = frame.next(); address != 0) {
      cpu->reg[kX86pEsi] = address;
      if (frame.get(kDoing) == kLaying) {
        frame.set(kAnyLaid, 1);
        return call.result(kLays).returns();
      }
      const Shadow shadow(call.memory, address);
      const bool in_scenes_map = shadow.in_scenes_map();
      const bool goes_on = !in_scenes_map && frame.get(kDoing) == kDrawingSharedMap;
      frame.set(kDoing, in_scenes_map ? kDrawing : kDrawingSharedMap);
      cpu->reg[kX86pEdi] = in_scenes_map ? 1 : 0;
      return call.result(goes_on ? kDrawsMap : kBeginsMap).returns();
    }
    if (frame.get(kDoing) != kLaying) {
      frame.set(kDoing, kLaying);
      frame.set(kAt, frame.get(kRoundStart));
    } else if (frame.get(kRoundEnd) < frame.get(kCount)) {
      frame.set(kDoing, kDrawing);
      frame.start_round();
    } else {
      cpu->reg[kX86pEsi] = frame.get(kList);
      cpu->reg[kX86pEbx] = frame.get(kAnyLaid);
      return call.result(kEnds).returns();
    }
  }
}

// The width and height of the objects' map for the function that makes it.
int size_of_shared_map(X86pCpu *cpu) {
  Call call(*cpu);
  const std::uint32_t size = place_size(call.memory);
  cpu->reg[kX86pEdi] = size * kPlaces;
  cpu->reg[kX86pEbx] = size;
  return call.returns();
}

// __thiscall (where the width and height go, whether of the scenes' map)
int shadow_map_size(X86pCpu *cpu) {
  constexpr std::uint32_t kArguments = 2;
  Call call(*cpu);
  if (call.arg(1) != 0) {
    return kDeclined;
  }
  const bool of_one = std::ranges::count(kAsksForOneShadow, call.memory.word(cpu->reg[kX86pEsp])) != 0;
  const std::uint32_t size = place_size(call.memory);
  call.memory.store(call.arg(0), std::array{of_one ? size : size * kPlaces, size});
  return call.result(call.arg(0)).returns(kArguments);
}

// Clears a map as its first shadow is drawn, all of it at once: a chip that draws in tiles then reads nothing back.
int clear_map(X86pCpu *cpu) {
  constexpr std::uint32_t kClear = 0xac; // methods of IDirect3DDevice9
  constexpr std::uint32_t kSetViewport = 0xbc;
  constexpr std::uint32_t kDepth = 2; // D3DCLEAR_ZBUFFER
  Call call(*cpu);
  const Shadow shadow(call.memory, cpu->reg[kX86pEsi]);
  // SceneRenderer also draws single shadows into a texture of their own, each clearing its place as the game has it.
  const bool in_loop = call.memory.word(cpu->reg[kX86pEbp] + 4) == kMapReturns;
  if (in_loop && !shadow.first_in_map()) {
    return call.returns();
  }
  const std::uint32_t direct3d = call.memory.word(call.memory.word(exe::g_RenderDevice) + exe::D3D9Device_direct3d);
  if (in_loop && !shadow.in_scenes_map()) {
    // The game sets the shadow's own part again right after this.
    constexpr std::uint32_t kBelowTheStack = 0x100;
    const std::uint32_t viewport = cpu->reg[kX86pEsp] - kBelowTheStack;
    const std::uint32_t size = place_size(call.memory);
    call.memory.store(viewport,
                      std::array<std::uint32_t, 6>{0, 0, size * kPlaces, size, 0, std::bit_cast<std::uint32_t>(1.0F)});
    call.method(direct3d, kSetViewport, viewport);
  }
  const float farthest = shadow.reversed() ? 0.0F : 1.0F;
  call.method(direct3d, kClear, 0U, 0U, kDepth, 0U, std::bit_cast<std::uint32_t>(farthest), 0U);
  return call.returns();
}

constexpr std::array kFunctions{
    Function{kSizeOfSharedMap, "SceneTargets_Create", size_of_shared_map},
    Function{exe::SceneTargets_ShadowMapSize, "SceneTargets_ShadowMapSize", shadow_map_size},
    Function{kClearMap, "Shadow_DrawMap", clear_map},
    Function{kNextStep, "SceneRenderer_LightShadows", next_step},
};

// call; jmp on
constexpr auto kSizesSharedMap = joined(transfer(kCallOpcode, {.from = kSizesMap, .to = kSizeOfSharedMap}),
                                        transfer(kJumpOpcode, {.from = kSizesMap + 5, .to = kMapSized}));
constexpr auto kClearsMap = joined(transfer(kCallOpcode, {.from = kClears, .to = kClearMap}),
                                   transfer(kJumpOpcode, {.from = kClears + 5, .to = kCleared}));
// mov [ebp - round end], 0; mov [ebp - doing], laying: a round that is over; then the step: call; jmp eax
constexpr auto kSteps = joined(
    std::array<std::uint8_t, 14>{
        0xc7, 0x45, 0x100 - kRoundEnd, 0, 0, 0, 0, 0xc7, 0x45, 0x100 - kDoing, kLaying, 0, 0, 0},
    transfer(kCallOpcode, {.from = kStep, .to = kNextStep}),
    std::array<std::uint8_t, 2>{0xff, 0xe0});
constexpr auto kDrawnToStep = transfer(kJumpOpcode, {.from = kMapDrawn, .to = kStep});
constexpr auto kLaidToStep = transfer(kJumpOpcode, {.from = kLaid, .to = kStep});

} // namespace

std::vector<Patch> tiled_shadow_patches() {
  std::vector<Patch> patches{{.address = kSpareFormatMeaning, .bytes = kNull},
                             {.address = kSizesMap, .bytes = kSizesSharedMap},
                             {.address = kClears, .bytes = kClearsMap},
                             {.address = kLoop, .bytes = kSteps},
                             {.address = kMapDrawn, .bytes = kDrawnToStep},
                             {.address = kLaid, .bytes = kLaidToStep}};
  for (const std::uint32_t format : kColourFormats) {
    patches.push_back({.address = format, .bytes = kSpare});
  }
  return patches;
}

std::span<const Function> tiled_shadow_functions() {
  return kFunctions;
}

} // namespace bl2::title::native
