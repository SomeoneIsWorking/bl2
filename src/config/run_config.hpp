#pragma once

#include <filesystem>
#include <span>

namespace bl2::config {

struct RunConfig {
  std::filesystem::path executable;
  // The host directory the guest sees as C:\Windows\system32 (the Microsoft runtime DLLs).
  std::filesystem::path guest_system32;
};

// The one reader of the command line and environment: `--exe PATH`, else `GAME_PC_DIR` joined with
// the retail executable's path; `BL2_GUEST_SYSTEM32`, which the build tools prepare. Throws
// std::invalid_argument with the usage on a bad command line or a missing variable.
RunConfig load_run_config(std::span<char *const> arguments);

} // namespace bl2::config
