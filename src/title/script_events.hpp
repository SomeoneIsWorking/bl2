#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <functional>
#include <vector>

namespace bl2::title {

// Told of every script function the engine itself runs, just before it does: UObject_RunFunction(function, parameters,
// result), __thiscall on the object. It runs thousands of times a frame, so a listener must dismiss most at once.
using ScriptEventListener =
    std::function<void(win32guest::abi::GuestCall &call, win32guest::process::Process &process)>;

// Requires the retail build (require_retail_build).
win32guest::process::GuestOverride script_events_override(std::vector<ScriptEventListener> listeners);

} // namespace bl2::title
