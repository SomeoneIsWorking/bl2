#pragma once

#include "win32guest/process/process.hpp"

namespace bl2::title {

// Sets UDownloadableContentManager's installation mode to synchronous, the mode its native
// `StaticSetUsesAsynchronousInstallation(false)` selects (G2). The retail default is asynchronous: each
// DLC's startup package is queued for background loading, which the game gives
// 5 ms a frame (bl2-decomp docs/notes/dlc-boot.md), which under the JIT spread the 25 packages over 75 s. Loaded in
// place, they take about 15 s, while the title screen holds its last frame. Call after the process is
// built and before it runs. Throws std::runtime_error when the flag does not hold the retail default.
void install_dlc_synchronously(win32guest::process::Process &process);

} // namespace bl2::title
