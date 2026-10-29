#include "config/run_config.hpp"
#include "title/retail_build.hpp"

#include "win32guest/image/image_file.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/standard_catalog.hpp"

#include <lucent/log.h>

#include <exception>
#include <span>
#include <string>
#include <utility>

int main(int argc, char **argv) {
  try {
    const bl2::config::RunConfig config = bl2::config::load_run_config(std::span<char *const>(argv, argc));
    const win32guest::image::ImageFile executable(config.executable);
    bl2::title::require_retail_build(executable);

    const win32guest::imports::Catalog catalog = win32guest::services::standard_catalog();
    win32guest::process::ProcessOptions options;
    options.mounts.push_back({std::string(bl2::title::kGuestInstallRoot), bl2::title::install_root(config.executable)});
    options.mounts.push_back({"C:\\Windows\\system32", config.guest_system32});
    options.dll_directories.push_back(config.guest_system32);
    options.host_modules.assign(bl2::title::kHostModules.begin(), bl2::title::kHostModules.end());
    win32guest::process::Process process(executable, catalog, std::move(options));
    try {
      process.run();
    } catch (const std::exception &failure) {
      lucent::error("bl2native", "{}", failure.what());
      process.thunks().report();
      return 1;
    }
    process.thunks().report();
    return 0;
  } catch (const std::exception &failure) {
    lucent::error("bl2native", "{}", failure.what());
    return 1;
  }
}
