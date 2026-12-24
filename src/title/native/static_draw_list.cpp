#include "title/native/static_draw_list.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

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

// Where the loop calls the walk: inside its own code that the patch leaves unused.
constexpr std::uint32_t kFirst = 0x40;
constexpr std::uint32_t kNext = 0x50;

// The compiler made the function once for each way of drawing, all alike up to what draws a mesh.
constexpr std::array kDrawVisible{
    exe::StaticDrawList_DrawVisible,        exe::StaticDrawList_DrawVisible_578160,
    exe::StaticDrawList_DrawVisible_578350, exe::StaticDrawList_DrawVisible_578540,
    exe::StaticDrawList_DrawVisible_578730, exe::StaticDrawList_DrawVisible_652c00,
    exe::StaticDrawList_DrawVisible_652df0, exe::StaticDrawList_DrawVisible_652fe0,
    exe::StaticDrawList_DrawVisible_6531d0, exe::StaticDrawList_DrawVisible_671340,
    exe::StaticDrawList_DrawVisible_671530, exe::StaticDrawList_DrawVisible_671720,
    exe::StaticDrawList_DrawVisible_671910, exe::StaticDrawList_DrawVisible_6a0770,
    exe::StaticDrawList_DrawVisible_6a0960, exe::StaticDrawList_DrawVisible_6a0b50,
    exe::StaticDrawList_DrawVisible_6a0d40, exe::StaticDrawList_DrawVisible_b97640,
    exe::StaticDrawList_DrawVisible_bc0010, exe::StaticDrawList_DrawVisible_bc0200,
    exe::StaticDrawList_DrawVisible_bc03f0, exe::StaticDrawList_DrawVisible_bc05e0,
    exe::StaticDrawList_DrawVisible_bc07d0, exe::StaticDrawList_DrawVisible_bc0bb0,
    exe::StaticDrawList_DrawVisible_bd49f0, exe::StaticDrawList_DrawVisible_bdbb20,
    exe::StaticDrawList_DrawVisible_bf40d0, exe::StaticDrawList_DrawVisible_c1aad0,
};

// Jumps are relative, and so the same code serves every one of them.
// call first; test: test eax, eax; jnz +5; jmp end; jmp draw
constexpr auto kLoopCode = joined(transfer(kCallOpcode, {.from = kLoop, .to = kFirst}),
                                  std::array<std::uint8_t, 4>{0x85, 0xc0, 0x75, 0x05},
                                  transfer(kJumpOpcode, {.from = kLoopTest + 4, .to = kEnd}),
                                  transfer(kJumpOpcode, {.from = kLoopTest + 9, .to = kDraw}));
// call next; jmp test
constexpr auto kNextCode = joined(transfer(kCallOpcode, {.from = kAfterDraw, .to = kNext}),
                                  transfer(kJumpOpcode, {.from = kAfterDraw + 5, .to = kLoopTest}));
static_assert(kLoop + kLoopCode.size() <= kFirst);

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

int first_visible(X86pCpu *cpu) {
  return walk(cpu, 0, 0);
}

int next_visible(X86pCpu *cpu) {
  return walk(cpu, Memory().word(cpu->reg[kX86pEbp] - kMaterialIndex), cpu->reg[kX86pEsi] + 1);
}

} // namespace

std::vector<Function> static_draw_list_functions() {
  std::vector<Function> all;
  for (const std::uint32_t function : kDrawVisible) {
    all.push_back({function + kFirst, "StaticDrawList_FirstVisible", first_visible});
    all.push_back({function + kNext, "StaticDrawList_NextVisible", next_visible});
  }
  return all;
}

std::vector<Patch> static_draw_list_patches() {
  std::vector<Patch> all;
  for (const std::uint32_t function : kDrawVisible) {
    all.push_back({function + kLoop, kLoopCode});
    all.push_back({function + kAfterDraw, kNextCode});
  }
  return all;
}

} // namespace bl2::title::native
