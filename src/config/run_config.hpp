#pragma once

#include <filesystem>
#include <span>

namespace bl2::config {

struct RunConfig {
  std::filesystem::path executable;
};

// The one reader of the command line and environment: `--exe PATH`, else `GAME_PC_DIR` joined with
// the retail executable's path. Throws std::invalid_argument with the usage on a bad command line.
RunConfig load_run_config(std::span<char *const> arguments);

} // namespace bl2::config
