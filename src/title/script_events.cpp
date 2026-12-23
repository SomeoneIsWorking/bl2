#include "title/script_events.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace bl2::title {

win32guest::process::GuestOverride script_events_override(std::vector<ScriptEventListener> listeners,
                                                          std::vector<ScriptEventRefusal> refusals) {
  return {.module = "Borderlands2.exe",
          .address = exe::UObject_RunFunction,
          .name = "UObject_RunFunction",
          .handler =
              [listeners = std::move(listeners), refusals = std::move(refusals)](
                  win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
                for (const ScriptEventListener &listener : listeners) {
                  listener(call, process);
                }
                const std::uint32_t function = call.arg(0);
                if (std::ranges::any_of(refusals, [&process, function](const ScriptEventRefusal &refuses) {
                      return refuses(process.memory(), function);
                    })) {
                  call.ret(0);
                  return;
                }
                continue_past_frame_setup(call, process, exe::UObject_RunFunction);
              },
          .stdcall_arguments = 3};
}

} // namespace bl2::title
