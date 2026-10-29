#include "config/run_config.hpp"

#include "title/retail_build.hpp"

#include <lucent/config.h>

#include <stdexcept>
#include <string>
#include <string_view>

namespace bl2::config {

RunConfig load_run_config(std::span<char *const> arguments) {
  RunConfig config;
  for (std::size_t i = 1; i < arguments.size(); ++i) {
    const std::string_view argument = arguments[i];
    if (argument == "--exe" && i + 1 < arguments.size()) {
      config.executable = arguments[++i];
    } else {
      throw std::invalid_argument("usage: bl2native [--exe PATH]; unknown argument " + std::string(argument));
    }
  }
  if (config.executable.empty()) {
    const std::string game = lucent::config::text("GAME_PC_DIR");
    if (game.empty()) {
      throw std::invalid_argument("set GAME_PC_DIR to the Windows install or pass --exe PATH");
    }
    config.executable = std::filesystem::path(game) / title::kExeRelativePath;
  }
  config.guest_system32 = lucent::config::text("BL2_GUEST_SYSTEM32");
  if (config.guest_system32.empty()) {
    throw std::invalid_argument("set BL2_GUEST_SYSTEM32; `uv run --frozen python tools/build.py --run` prepares it");
  }
  return config;
}

} // namespace bl2::config
