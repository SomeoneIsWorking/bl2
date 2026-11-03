#include "config/run_config.hpp"
#include "steam/app_manifest.hpp"
#include "steam/steam_api_services.hpp"
#include "steam/steam_host.hpp"
#include "title/retail_build.hpp"

#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/files/known_folders.hpp"
#include "win32guest/image/image_file.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/standard_catalog.hpp"

#include <lucent/log.h>

#include <exception>
#include <memory>
#include <span>
#include <string>
#include <utility>

int main(int argc, char **argv) {
  try {
    const bl2::config::RunConfig config = bl2::config::load_run_config(std::span<char *const>(argv, argc));
    const win32guest::image::ImageFile executable(config.executable);
    bl2::title::require_retail_build(executable);

    win32guest::imports::Catalog catalog = win32guest::services::standard_catalog();
    catalog.add(bl2::steam::steam_api_services());
    win32guest::d3d9::add_d3d9_services(catalog);
    const std::filesystem::path install = bl2::title::install_root(config.executable);
    win32guest::process::ProcessOptions options;
    options.extensions.push_back(std::make_unique<win32guest::d3d9::Bridge>());
    options.extensions.push_back(std::make_unique<bl2::steam::SteamHost>(
        bl2::title::kSteamAppId,
        bl2::steam::read_app_manifest(bl2::steam::app_manifest_path(install, bl2::title::kSteamAppId))));
    options.mounts.push_back({std::string(bl2::title::kGuestInstallRoot), install});
    options.mounts.push_back({std::string(win32guest::files::kSystemFolder), config.guest_system32});
    options.mounts.push_back({std::string(win32guest::files::kProfileFolder), config.guest_profile, true});
    options.hidden_windows = config.hidden_windows;
    options.profile_blocks = config.profile_blocks;
    options.arguments = config.guest_arguments;
    options.dll_directories.push_back(config.guest_system32);
    options.host_modules.assign(bl2::title::kHostModules.begin(), bl2::title::kHostModules.end());
    win32guest::process::Process process(executable, catalog, std::move(options));
    try {
      process.run();
    } catch (const std::exception &failure) {
      lucent::error("bl2native", "{}", failure.what());
      process.thunks().report();
      process.code().report();
      return 1;
    }
    process.thunks().report();
    process.code().report();
    return 0;
  } catch (const std::exception &failure) {
    lucent::error("bl2native", "{}", failure.what());
    return 1;
  }
}
