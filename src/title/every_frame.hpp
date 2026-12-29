#pragma once

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace bl2::title {

// A frame about to start on the game's own thread, in menus and while paused too, before the game reads the gamepads.
struct Frame {
  win32guest::process::Process &process;
  std::uint32_t thread_id = 0;
};
using FrameAction = std::function<void(const Frame &frame)>;

win32guest::process::GuestOverride before_every_frame(std::vector<FrameAction> actions);

} // namespace bl2::title
