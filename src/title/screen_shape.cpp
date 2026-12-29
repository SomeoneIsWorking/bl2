#include "title/screen_shape.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <cstdint>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;

// Just under 16:10, for the screens of that shape whose width was rounded down.
constexpr std::uint64_t kWideFrom = 159; // to a height of 100

// IsWidescreen(), __thiscall.
void is_widescreen(GuestCall &call, Process &process) {
  const win32guest::memory::AddressSpace &memory = process.memory();
  const std::uint32_t viewport = load32(memory, call.cpu().reg[kX86pEcx] + exe::GameViewportClient_viewport);
  if (viewport == 0) {
    call.ret(0);
    return;
  }
  const auto ask = [&](std::uint32_t slot) -> std::uint64_t {
    const std::uint32_t function = load32(memory, load32(memory, viewport) + slot);
    return process.threads().running(call.thread_id()).call_member(function, viewport, {});
  };
  const std::uint64_t width = ask(exe::ViewportMethods_getSizeX);
  const std::uint64_t height = ask(exe::ViewportMethods_getSizeY);
  call.ret(width * 100 > height * kWideFrom ? 1 : 0);
}

} // namespace

win32guest::process::GuestOverride narrow_layout_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::WillowGameViewportClient_IsWidescreen,
          .name = "WillowGameViewportClient_IsWidescreen",
          .handler = is_widescreen,
          .stdcall_arguments = 0};
}

} // namespace bl2::title
