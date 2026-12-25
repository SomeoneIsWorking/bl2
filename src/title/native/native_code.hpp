#pragma once

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

namespace bl2::title {

// What the game's own passes over a frame keep.
struct FramePasses {
  bool depth = true;          // the world's depth before the world (native/scene_passes.hpp)
  bool tiled_shadows = false; // the lights' shadows as a chip that draws in tiles wants them (native/shadow_maps.hpp)
};

// The game's hot functions written for the host (native_functions.hpp), as a process takes them.
[[nodiscard]] win32guest::process::NativeCode native_code(const FramePasses &passes);

// Gives them the process's memory and host functions, before it runs.
void bind_native_code(win32guest::process::Process &process);

} // namespace bl2::title
