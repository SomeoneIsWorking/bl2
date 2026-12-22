#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>

namespace bl2::title {

// A diagnostic override for a Borderlands2.exe function that starts with `push ebp; mov ebp, esp` or
// `sub esp, imm8`:
// each call logs, on the `trace` channel, the caller's return address, ECX and the first four stack
// arguments, with the wide text an argument points to when it is a short printable string, then the
// function runs as it would have. `BL2_TRACE_CALLS` names the addresses (RunConfig::trace_calls).
win32guest::process::GuestOverride call_trace_override(std::uint32_t address);

} // namespace bl2::title
