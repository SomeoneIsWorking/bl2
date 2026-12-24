#include "title/memory_statistics.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"

namespace bl2::title {

win32guest::process::GuestOverride memory_without_statistics_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::MemoryTracker_Construct,
          .name = "MemoryTracker_Construct",
          // (allocator), __thiscall, once as the game first allocates: the caller uses whatever comes back.
          .handler =
              [](win32guest::abi::GuestCall &call, win32guest::process::Process & /*process*/) {
                call.ret(call.arg(0));
              },
          .stdcall_arguments = 1};
}

} // namespace bl2::title
