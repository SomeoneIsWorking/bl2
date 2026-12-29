#include "title/physics_row.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::uint32_t kHigh = 2;

// execGetPhysXLevel(script frame, result), __stdcall in effect: a static function without parameters.
void physics_level_asked(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  win32guest::memory::AddressSpace &memory = process.memory();
  const std::uint32_t frame = call.arg(0);
  const std::uint32_t asker = load32(memory, frame + exe::ScriptFrame_function);
  const bool for_fluids = object_named(memory, asker, "PostBeginPlay") &&
                          object_named(memory, load32(memory, asker + exe::UObject_outer), "EmitterPool");
  const std::uint32_t level = load32(memory, load32(memory, exe::g_Engine) + exe::Engine_physXLevel);
  const std::uint32_t code = frame + exe::ScriptFrame_code;
  store32(memory, code, load32(memory, code) + 1);
  store32(memory, call.arg(1), for_fluids ? kHigh : level);
  call.ret(0);
}

} // namespace

win32guest::process::GuestOverride physics_row_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::PhysXDevice_Detect,
          .name = "PhysXDevice_Detect",
          .handler =
              [](win32guest::abi::GuestCall &call, win32guest::process::Process & /*process*/) {
                call.ret(1);
              },
          .stdcall_arguments = 0};
}

FrameAction physics_level_follows() {
  return [](const Frame &frame) {
    win32guest::memory::AddressSpace &memory = frame.process.memory();
    const std::uint32_t engine = load32(memory, exe::g_Engine);
    if (engine == 0) {
      return;
    }
    const std::uint32_t chosen = std::min(load32(memory, exe::g_PhysXLevel), kHigh);
    if (load32(memory, engine + exe::Engine_physXLevel) != chosen) {
      store32(memory, engine + exe::Engine_physXLevel, chosen);
      lucent::info("physics", "PhysX Effects are at level {}", chosen);
    }
  };
}

win32guest::process::GuestOverride fluids_drawn_at_any_level_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::Engine_execGetPhysXLevel,
          .name = "Engine_execGetPhysXLevel",
          .handler = physics_level_asked,
          .stdcall_arguments = 2};
}

std::vector<win32guest::process::CodePatch> fluids_in_every_scene_patches() {
  // The scene's creation asks for the level twice, and twice for hardware, which asks for the level first.
  constexpr std::uint32_t kAskHardware = exe::PhysX_CreateScene + 0x4B;
  constexpr std::uint32_t kAskHardwareAgain = exe::PhysX_CreateScene + 0x1AC;
  constexpr std::uint32_t kAskLevel = exe::PhysX_CreateScene + 0x23A;
  constexpr std::uint32_t kAskLevelAgain = exe::PhysX_CreateScene + 0x2B2;
  constexpr std::uint32_t kPastItsLevel = exe::PhysX_UsesHardware + 0x10;
  const auto call = [](std::uint32_t from, std::uint32_t to) {
    std::vector<std::uint8_t> bytes = {0xE8};
    const std::uint32_t distance = to - (from + 5);
    for (std::uint32_t shift = 0; shift < 32; shift += 8) {
      bytes.push_back(static_cast<std::uint8_t>(distance >> shift));
    }
    return bytes;
  };
  const std::vector<std::uint8_t> level = {0xB8, kHigh, 0, 0, 0}; // mov eax, kHigh
  return {{.address = kAskHardware, .bytes = call(kAskHardware, kPastItsLevel)},
          {.address = kAskHardwareAgain, .bytes = call(kAskHardwareAgain, kPastItsLevel)},
          {.address = kAskLevel, .bytes = level},
          {.address = kAskLevelAgain, .bytes = level}};
}

} // namespace bl2::title
