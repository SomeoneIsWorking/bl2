#include "title/native/static_draw_list.hpp"

#include "title/native/guest_function.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

// The function's code as offsets from its start.
constexpr std::uint32_t kLoop = 0x23;       // the list is not empty; ESI is saved
constexpr std::uint32_t kLoopTest = 0x28;   // after the CALL there
constexpr std::uint32_t kDraw = 0x189;      // draws mesh ESI of the material EBX
constexpr std::uint32_t kAfterDraw = 0x1ab; // on to the next mesh
constexpr std::uint32_t kEnd = 0x1ce;       // returns whether anything was drawn

// Its variables, below EBP.
constexpr std::uint32_t kList = 0x10;
constexpr std::uint32_t kMaterialIndex = 0x08;
constexpr std::uint32_t kStateIsSet = 0x18; // the material's state is with Direct3D
constexpr std::uint32_t kVisibility = 0x0c; // above EBP: the array of a byte for each mesh of the level

template <std::size_t... Sizes> constexpr auto joined(const std::array<std::uint8_t, Sizes> &...parts) {
  std::array<std::uint8_t, (Sizes + ...)> all{};
  auto at = all.begin();
  ((at = std::ranges::copy(parts, at).out), ...);
  return all;
}

constexpr std::uint32_t at(std::uint32_t offset) {
  return exe::StaticDrawList_DrawVisible + offset;
}

// call first; test: test eax, eax; jnz +5; jmp end; jmp draw
constexpr auto kLoopCode = joined(transfer(kCallOpcode, {.from = at(kLoop), .to = kStaticDrawListFirst}),
                                  std::array<std::uint8_t, 4>{0x85, 0xc0, 0x75, 0x05},
                                  transfer(kJumpOpcode, {.from = at(kLoopTest + 4), .to = at(kEnd)}),
                                  transfer(kJumpOpcode, {.from = at(kLoopTest + 9), .to = at(kDraw)}));
// call next; jmp test
constexpr auto kNextCode = joined(transfer(kCallOpcode, {.from = at(kAfterDraw), .to = kStaticDrawListNext}),
                                  transfer(kJumpOpcode, {.from = at(kAfterDraw + 5), .to = at(kLoopTest)}));
static_assert(kLoop + kLoopCode.size() <= kStaticDrawListFirst - exe::StaticDrawList_DrawVisible);

constexpr std::array kPatches{Patch{at(kLoop), kLoopCode}, Patch{at(kAfterDraw), kNextCode}};

// Leaves the first visible mesh from number `mesh` of material `material` on in the loop's registers and variables, and
// EAX 0 when there is none.
int walk(X86pCpu *cpu, std::uint32_t material, std::uint32_t mesh) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const std::uint32_t frame = cpu->reg[kX86pEbp];
  const std::uint32_t list = memory.word(frame - kList);
  const std::uint32_t materials = memory.word(list + exe::Array_data);
  const std::uint32_t material_count = memory.word(list + exe::Array_count);
  const std::uint32_t visible = memory.word(memory.word(frame + kVisibility) + exe::Array_data);
  for (; material < material_count; ++material, mesh = 0) {
    constexpr std::uint32_t kAhead = 2;
    if (material + kAhead < material_count) {
      __builtin_prefetch(memory.at(memory.word(materials + (material + kAhead) * 4)));
      const std::uint32_t next = memory.word(materials + (material + 1) * 4);
      __builtin_prefetch(memory.at(memory.word(next + exe::DrawListMaterial_meshNumbers)));
    }
    const std::uint32_t entry = memory.word(materials + material * 4);
    const std::uint32_t numbers = memory.word(entry + exe::DrawListMaterial_meshNumbers);
    const std::uint32_t count = memory.word(entry + exe::DrawListMaterial_meshCount);
    for (std::uint32_t i = mesh; i < count; ++i) {
      if (*memory.at(visible + memory.word(numbers + i * 4)) == 0) {
        continue;
      }
      if (memory.word(frame - kMaterialIndex) != material || mesh == 0) {
        memory.store(frame - kMaterialIndex, material);
        memory.store<std::uint32_t>(frame - kStateIsSet, 0);
      }
      cpu->reg[kX86pEbx] = entry;
      cpu->reg[kX86pEsi] = i;
      return call.result(1).returns();
    }
  }
  return call.result(0).returns();
}

} // namespace

int static_draw_list_first(X86pCpu *cpu) {
  return walk(cpu, 0, 0);
}

int static_draw_list_next(X86pCpu *cpu) {
  return walk(cpu, Memory().word(cpu->reg[kX86pEbp] - kMaterialIndex), cpu->reg[kX86pEsi] + 1);
}

std::span<const Patch> static_draw_list_patches() {
  return kPatches;
}

} // namespace bl2::title::native
