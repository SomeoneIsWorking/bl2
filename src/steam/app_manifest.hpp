#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>

namespace bl2::steam {

// What Steam's library records about one installed app: steamapps/appmanifest_<appid>.acf beside
// the install's common/<installdir>.
struct AppManifest {
  std::uint32_t app_id = 0;
  // The DLC app IDs of the installed depots, which Steam only installs for DLC the account owns.
  std::set<std::uint32_t> dlc;
  std::string language;
  // The account that installed it, 0 when the manifest names none.
  std::uint64_t owner = 0;
};

// The manifest Steam keeps for the app installed at `install_root`.
[[nodiscard]] std::filesystem::path app_manifest_path(const std::filesystem::path &install_root, std::uint32_t app_id);

// Reads a manifest's "appid", every "dlcappid", "LastOwner" and UserConfig's "language"; empty when the file is
// missing or names no app.
[[nodiscard]] std::optional<AppManifest> read_app_manifest(const std::filesystem::path &path);

} // namespace bl2::steam
