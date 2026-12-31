#include "title/engine_stops.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <cstdint>
#include <format>
#include <string>

namespace bl2::title {
namespace {

constexpr int kCallers = 12;

// appCheckFailed(what was to be true, source file, line, text...), __cdecl.
void check_failed(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  const win32guest::memory::AddressSpace &memory = process.memory();
  std::string callers = std::format("{:#x}", call.return_address());
  auto frame = memory.read32(call.cpu().reg[kX86pEbp]);
  auto caller = memory.read32(call.cpu().reg[kX86pEbp] + 4);
  for (int i = 0; i < kCallers && frame && caller && *frame != 0; ++i) {
    callers += std::format(" {:#x}", *caller);
    caller = memory.read32(*frame + 4);
    frame = memory.read32(*frame);
  }
  lucent::error("engine",
                "the game stops: `{}` does not hold ({}:{}), called from {}",
                call.string_arg(0),
                call.string_arg(1),
                call.arg(2),
                callers);
  continue_past_frame_setup(call, process, exe::appCheckFailed);
}

} // namespace

win32guest::process::GuestOverride engine_stops_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::appCheckFailed,
          .name = "appCheckFailed",
          .handler = check_failed,
          .stdcall_arguments = 0};
}

} // namespace bl2::title
