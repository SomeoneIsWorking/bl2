#pragma once

#include "win32guest/files/path_map.hpp"

#include <cstdint>
#include <filesystem>

namespace bl2::steam {

// The folder of `account`'s saves in the Windows user's folder, where the game keeps them under Proton and Steam Cloud
// syncs them, as the guest's own for that account. What it holds is copied to `<account>-before-native-port` beside it
// before the port's first use, and never again.
[[nodiscard]] win32guest::files::Mount steam_saves(const std::filesystem::path &windows_user, std::uint64_t account);

} // namespace bl2::steam
