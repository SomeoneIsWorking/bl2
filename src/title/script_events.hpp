#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace bl2::title {

// Told of every script function the engine itself runs, just before it does: UObject_RunFunction(function, parameters,
// result), __thiscall on the object. It runs thousands of times a frame, so a listener must dismiss most at once.
using ScriptEventListener =
    std::function<void(win32guest::abi::GuestCall &call, win32guest::process::Process &process)>;

// Whether a script function the engine is about to run is not to run at all. Only for one that takes no parameters and
// returns nothing; asked as often as a listener is told.
using ScriptEventRefusal = std::function<bool(const win32guest::memory::AddressSpace &memory, std::uint32_t function)>;

// Requires the retail build (require_retail_build).
win32guest::process::GuestOverride script_events_override(std::vector<ScriptEventListener> listeners,
                                                          std::vector<ScriptEventRefusal> refusals);

} // namespace bl2::title
