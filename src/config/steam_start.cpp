#include "config/steam_start.hpp"

#include "title/retail_build.hpp"

#include <lucent/config.h>
#include <lucent/text.h>

#include <algorithm>
#include <string_view>

namespace bl2::config {
namespace {

// Steam starts the game's launcher, which starts the game.
constexpr std::string_view kLauncher = "Launcher.exe";

// Wine's name for the host's files: Z:\ is the root.
std::filesystem::path host_path(std::string_view given) {
  std::string path(given);
  if (path.starts_with("Z:\\") || path.starts_with("z:\\")) {
    path.erase(0, 2);
    std::ranges::replace(path, '\\', '/');
  }
  return path;
}

std::filesystem::path windows_user() {
  const std::string &data = lucent::config::text("STEAM_COMPAT_DATA_PATH");
  const std::string &prefix = lucent::config::text("WINEPREFIX");
  if (data.empty() && prefix.empty()) {
    return {};
  }
  const std::filesystem::path root = data.empty() ? std::filesystem::path(prefix) : std::filesystem::path(data) / "pfx";
  return root / "drive_c" / "users" / "steamuser";
}

} // namespace

std::optional<SteamStart> read_steam_start(std::span<char *const> arguments) {
  const std::string game = std::filesystem::path(title::kExeRelativePath).filename().string();
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    std::filesystem::path program = host_path(arguments[i]);
    const std::string name = program.filename().string();
    if (!lucent::text::ascii_iequals(name, kLauncher) && !lucent::text::ascii_iequals(name, game)) {
      continue;
    }
    SteamStart start;
    start.executable = program.replace_filename(game);
    start.arguments.assign(arguments.begin() + static_cast<std::ptrdiff_t>(i) + 1, arguments.end());
    start.windows_user = windows_user();
    start.steam = lucent::config::text("STEAM_COMPAT_CLIENT_INSTALL_PATH");
    start.account = lucent::config::text("SteamAppUser");
    return start;
  }
  return std::nullopt;
}

} // namespace bl2::config
