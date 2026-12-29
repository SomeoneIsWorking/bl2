#pragma once

#include "win32guest/image/image_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace bl2::title {

// Steam Borderlands2.exe, changelist 2863302 (bl2-decomp docs/prior-art.md).
inline constexpr std::string_view kExeRelativePath = "Binaries/Win32/Borderlands2.exe";
// The picture the game shows as it starts on Windows.
inline constexpr std::string_view kSplashRelativePath = "WillowGame/Splash/PC/Splash.bmp";
inline constexpr std::string_view kExeSha256 = "1231b384aea791bc51286664627d03e27d6a77ffd4ec3bb5001186c136504c17";
// Where Steam installs the game on a 64-bit Windows; the guest sees the install there.
inline constexpr std::string_view kGuestInstallRoot =
    "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Borderlands 2";

// Throws std::runtime_error naming the digest when the file is not the build this port targets.
void require_retail_build(const win32guest::image::ImageFile &file);

// Borderlands 2's Steam app ID, which pre-init requires GetAppID to return.
inline constexpr std::uint32_t kSteamAppId = 49520;

// Modules the port provides on the host although the game ships them: crash reporting goes to the
// port's own diagnostics, and Steam is answered without a Steam client.
inline constexpr std::array<std::string_view, 2> kHostModules{"dbghelp.dll", "steam_api.dll"};

// The switches the port boots the game with, before any the command line adds: UE3's own
// `-nostartupmovies` skips the logo movies, because the port boots to the main menu (plan 0006).
inline constexpr std::string_view kBootArguments = "-nostartupmovies";

// The game's own log (UE3's Launch.log), inside the user profile the guest sees.
inline constexpr std::string_view kEngineSettingsRelativePath =
    "Documents/My Games/Borderlands 2/WillowGame/Config/WillowEngine.ini";
inline constexpr std::string_view kGameLogRelativePath = "Documents/My Games/Borderlands 2/WillowGame/Logs/Launch.log";

// The install directory that holds `executable` at kExeRelativePath.
std::filesystem::path install_root(const std::filesystem::path &executable);

} // namespace bl2::title
