#include "config/run_config.hpp"

#include "title/retail_build.hpp"

#include <lucent/config.h>
#include <lucent/platform.h>

#include <charconv>
#include <optional>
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
    } else if (argument == "--") {
      for (++i; i < arguments.size(); ++i) {
        config.guest_arguments += (config.guest_arguments.empty() ? "" : " ") + std::string(arguments[i]);
      }
    } else {
      throw std::invalid_argument("usage: bl2native [--exe PATH] [-- GAME-ARGUMENTS]; unknown argument " +
                                  std::string(argument));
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
  config.hidden_windows = lucent::config::flag("BL2_HIDDEN_WINDOW");
  config.profile_blocks = lucent::config::flag("BL2_PROFILE");
  config.perf_map = lucent::config::flag("BL2_PERF_MAP");
  config.retail_movies = lucent::config::flag("BL2_RETAIL_MOVIES");
  config.retail_dlc_install = lucent::config::flag("BL2_RETAIL_DLC_INSTALL");
  config.retail_press_start = lucent::config::flag("BL2_RETAIL_PRESS_START");
  if (const std::string port = lucent::config::text("BL2_CONTROL_PORT"); !port.empty()) {
    std::uint16_t value = 0;
    const auto parsed = std::from_chars(port.data(), port.data() + port.size(), value);
    if (parsed.ec != std::errc() || parsed.ptr != port.data() + port.size()) {
      throw std::invalid_argument("BL2_CONTROL_PORT is not a port: " + port);
    }
    config.control_port = value;
  }
  const std::optional<std::filesystem::path> user_data = lucent::platform::user_data_directory("bl2");
  if (!user_data) {
    throw std::runtime_error("no user-data directory for bl2 (set HOME or XDG_CONFIG_HOME)");
  }
  config.guest_profile = *user_data / "guest-profile";
  if (std::string error; !lucent::platform::ensure_user_data_directory(config.guest_profile, error)) {
    throw std::runtime_error("cannot create the guest profile " + config.guest_profile.string() + ": " + error);
  }
  return config;
}

} // namespace bl2::config
