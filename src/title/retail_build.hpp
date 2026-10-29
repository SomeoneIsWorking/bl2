#pragma once

#include "win32guest/image/image_file.hpp"

#include <array>
#include <filesystem>
#include <string_view>

namespace bl2::title {

// Steam Borderlands2.exe, changelist 2863302 (docs/prior-art.md).
inline constexpr std::string_view kExeRelativePath = "Binaries/Win32/Borderlands2.exe";
inline constexpr std::string_view kExeSha256 = "1231b384aea791bc51286664627d03e27d6a77ffd4ec3bb5001186c136504c17";
// Where Steam installs the game on a 64-bit Windows; the guest sees the install there.
inline constexpr std::string_view kGuestInstallRoot = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Borderlands 2";

// Throws std::runtime_error naming the digest when the file is not the build this port targets.
void require_retail_build(const win32guest::image::ImageFile &file);

// Modules the port provides on the host although the game ships them: crash reporting goes to the
// port's own diagnostics.
inline constexpr std::array<std::string_view, 1> kHostModules{"dbghelp.dll"};

// The install directory that holds `executable` at kExeRelativePath.
std::filesystem::path install_root(const std::filesystem::path &executable);

} // namespace bl2::title
