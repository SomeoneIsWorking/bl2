#include "title/script_events.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include <utility>

namespace bl2::title {

win32guest::process::GuestOverride script_events_override(std::vector<ScriptEventListener> listeners) {
  return {
      .module = "Borderlands2.exe",
      .address = exe::UObject_RunFunction,
      .name = "UObject_RunFunction",
      .handler =
          [listeners = std::move(listeners)](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
            for (const ScriptEventListener &listener : listeners) {
              listener(call, process);
            }
            continue_past_frame_setup(call, process, exe::UObject_RunFunction);
          },
      .stdcall_arguments = 0};
}

} // namespace bl2::title
