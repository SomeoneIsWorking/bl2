#include "title/every_frame.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"

#include <utility>

namespace bl2::title {

win32guest::process::GuestOverride before_every_frame(std::vector<FrameAction> actions) {
  return {.module = "Borderlands2.exe",
          .address = exe::Viewport_PollGamepads,
          .name = "Viewport_PollGamepads",
          .handler =
              [actions = std::move(actions)](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
                for (const FrameAction &action : actions) {
                  action({.process = process, .thread_id = call.thread_id()});
                }
                continue_past_frame_setup(call, process, exe::Viewport_PollGamepads);
              },
          .stdcall_arguments = 1};
}

} // namespace bl2::title
