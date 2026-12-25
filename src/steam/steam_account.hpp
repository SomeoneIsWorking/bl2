#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace bl2::steam {

struct AppManifest;

// Who plays: the ID the game names the save folder by, and the name others see.
struct SteamAccount {
  std::uint64_t id = 0;
  std::string persona;
};

// The account `login` of the Steam client in `steam` (config/loginusers.vdf), or the one that signed in last when
// `login` is empty or not among them; without such a client the account that installed the game. Empty when neither
// says.
[[nodiscard]] std::optional<SteamAccount>
steam_account(const std::filesystem::path &steam, std::string_view login, const std::optional<AppManifest> &manifest);

} // namespace bl2::steam
