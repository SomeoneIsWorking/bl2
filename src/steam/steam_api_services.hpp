#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace bl2::steam {

// steam_api.dll's exports and interface methods, answered by the process's SteamHost.
std::span<const win32guest::imports::Service> steam_api_services();

} // namespace bl2::steam
