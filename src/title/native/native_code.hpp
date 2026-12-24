#pragma once

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

namespace bl2::title {

// The game's hot functions written for the host (native_functions.hpp), as a process takes them.
[[nodiscard]] win32guest::process::NativeCode native_code();

// Gives them the process's memory and host functions, before it runs.
void bind_native_code(win32guest::process::Process &process);

} // namespace bl2::title
