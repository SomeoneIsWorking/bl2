#include "config/run_config.hpp"

#include "title/retail_build.hpp"

#include <lucent/config.h>
#include <lucent/platform.h>
#include <lucent/text.h>

#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <charconv>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace bl2::config {
namespace {

// The environment's value of `name`, recorded in the configuration when it is set.
const std::string &read_text(RunConfig &config, const std::string &name) {
  const std::string &value = lucent::config::text(name);
  if (!value.empty()) {
    config.environment.emplace_back(name, value);
  }
  return value;
}

bool read_flag(RunConfig &config, const std::string &name) {
  static_cast<void>(read_text(config, name));
  return lucent::config::flag(name);
}

// BL2_BUG_REPORT_KEY: an SDL key name, or `none`; F8 when unset.
std::optional<SDL_Scancode> read_bug_report_key(RunConfig &config) {
  const std::string &name = read_text(config, "BL2_BUG_REPORT_KEY");
  if (name.empty()) {
    return config.bug_report_key;
  }
  if (lucent::text::ascii_iequals(name, "none")) {
    return std::nullopt;
  }
  const SDL_Scancode key = SDL_GetScancodeFromName(name.c_str());
  if (key == SDL_SCANCODE_UNKNOWN) {
    throw std::invalid_argument("BL2_BUG_REPORT_KEY is not an SDL key name (F8, Pause, ...) or none: " + name);
  }
  return key;
}

// BL2_SCREEN: WIDTHxHEIGHT; empty when unset.
std::optional<std::pair<int, int>> read_screen(RunConfig &config) {
  const std::string &text = read_text(config, "BL2_SCREEN");
  if (text.empty()) {
    return std::nullopt;
  }
  std::pair<int, int> screen;
  const char *const end = text.data() + text.size();
  const auto width = std::from_chars(text.data(), end, screen.first);
  const bool separated = width.ec == std::errc() && width.ptr != end && *width.ptr == 'x';
  const auto height = separated ? std::from_chars(width.ptr + 1, end, screen.second) : width;
  if (!separated || height.ec != std::errc() || height.ptr != end || screen.first < 640 || screen.second < 480) {
    throw std::invalid_argument("BL2_SCREEN is not WIDTHxHEIGHT, at least 640x480: " + text);
  }
  return screen;
}

} // namespace

RunConfig load_run_config(std::span<char *const> arguments) {
  RunConfig config;
  config.command.assign(arguments.begin(), arguments.end());
  for (std::size_t i = 1; i < arguments.size(); ++i) {
    const std::string_view argument = arguments[i];
    if (argument == "--exe" && i + 1 < arguments.size()) {
      config.executable = arguments[++i];
    } else if (argument == "--") {
      for (++i; i < arguments.size(); ++i) {
        config.guest_arguments += (config.guest_arguments.empty() ? "" : " ") + std::string(arguments[i]);
      }
    } else if (argument == "--steam") {
      config.steam = read_steam_start(arguments.subspan(i + 1));
      if (!config.steam) {
        config.nothing_to_run = true;
        return config;
      }
      config.executable = config.steam->executable;
      for (const std::string &option : config.steam->arguments) {
        config.guest_arguments += (config.guest_arguments.empty() ? "" : " ") + option;
      }
      break;
    } else {
      throw std::invalid_argument("usage: bl2native [--exe PATH] [-- GAME-ARGUMENTS] | --steam ...; unknown argument " +
                                  std::string(argument));
    }
  }
  if (config.executable.empty()) {
    const std::string game = read_text(config, "GAME_PC_DIR");
    if (game.empty()) {
      throw std::invalid_argument("set GAME_PC_DIR to the Windows install or pass --exe PATH");
    }
    config.executable = std::filesystem::path(game) / title::kExeRelativePath;
  }
  config.guest_system32 = read_text(config, "BL2_GUEST_SYSTEM32");
  if (config.guest_system32.empty()) {
    throw std::invalid_argument("set BL2_GUEST_SYSTEM32; `uv run --frozen python tools/build.py --run` prepares it");
  }
  config.hidden_windows = read_flag(config, "BL2_HIDDEN_WINDOW");
  config.host_cpu = read_flag(config, "BL2_HOST_CPU");
  config.profile_blocks = read_flag(config, "BL2_PROFILE");
  config.perf_map = read_flag(config, "BL2_PERF_MAP");
  config.nx_census = read_flag(config, "BL2_NX_CENSUS");
  config.jolt_physics = read_flag(config, "BL2_JOLT_PHYSICS");
  if (config.nx_census && config.jolt_physics) {
    throw std::invalid_argument(
        "BL2_NX_CENSUS counts calls into the game's own PhysX, which BL2_JOLT_PHYSICS replaces");
  }
  config.retail_movies = read_flag(config, "BL2_RETAIL_MOVIES");
  config.retail_scenes = read_flag(config, "BL2_RETAIL_SCENES");
  config.retail_menu_notices = read_flag(config, "BL2_RETAIL_MENU_NOTICES");
  config.retail_quality = read_flag(config, "BL2_RETAIL_QUALITY");
  config.retail_code = read_flag(config, "BL2_RETAIL_CODE");
  config.depth_pass = !read_flag(config, "BL2_NO_DEPTH_PASS");
  config.silent_movies = read_flag(config, "BL2_SILENT_MOVIES");
  config.retail_dlc_install = read_flag(config, "BL2_RETAIL_DLC_INSTALL");
  config.retail_press_start = read_flag(config, "BL2_RETAIL_PRESS_START");
  config.retail_scoped_stick = read_flag(config, "BL2_RETAIL_SCOPED_STICK");
  config.retail_resolutions = read_flag(config, "BL2_RETAIL_RESOLUTIONS");
  config.touch_controls = read_flag(config, "BL2_TOUCH");
#if defined(__ANDROID__)
  config.touch_controls = true;
#endif
  config.screen = read_screen(config);
  if (const std::string port = read_text(config, "BL2_CONTROL_PORT"); !port.empty()) {
    std::uint16_t value = 0;
    const auto parsed = std::from_chars(port.data(), port.data() + port.size(), value);
    if (parsed.ec != std::errc() || parsed.ptr != port.data() + port.size()) {
      throw std::invalid_argument("BL2_CONTROL_PORT is not a port: " + port);
    }
    config.control_port = value;
  }
  const std::string traced = read_text(config, "BL2_TRACE_CALLS");
  for (std::size_t start = 0; start < traced.size();) {
    const std::size_t end = std::min(traced.find(',', start), traced.size());
    std::string_view item(traced.data() + start, end - start);
    if (item.starts_with("0x") || item.starts_with("0X")) {
      item.remove_prefix(2);
    }
    std::uint32_t address = 0;
    const auto parsed = std::from_chars(item.data(), item.data() + item.size(), address, 16);
    if (item.empty() || parsed.ec != std::errc() || parsed.ptr != item.data() + item.size()) {
      throw std::invalid_argument("BL2_TRACE_CALLS is not a list of hexadecimal addresses: " + traced);
    }
    config.trace_calls.push_back(address);
    start = end + 1;
  }
  config.bug_report_key = read_bug_report_key(config);
  static_cast<void>(read_text(config, lucent::config::channel_env()));
  config.log_file = read_text(config, lucent::config::log_file_env());
  const std::optional<std::filesystem::path> user_data = lucent::platform::user_data_directory("bl2");
  if (!user_data) {
    throw std::runtime_error("no user-data directory for bl2 (set HOME or XDG_CONFIG_HOME)");
  }
  config.guest_profile = *user_data / "guest-profile";
  config.player_settings = *user_data / "settings.json";
  config.bug_reports = *user_data / "bug-reports";
  if (std::string error; !lucent::platform::ensure_user_data_directory(config.guest_profile, error)) {
    throw std::runtime_error("cannot create the guest profile " + config.guest_profile.string() + ": " + error);
  }
  return config;
}

} // namespace bl2::config
