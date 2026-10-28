#include "config/run_config.hpp"
#include "guest/address_space.hpp"
#include "loader/module_loader.hpp"
#include "loader/unresolved_imports.hpp"
#include "pe/image_file.hpp"
#include "title/retail_build.hpp"

#include <lucent/log.h>

#include <exception>
#include <span>

int main(int argc, char **argv) {
  try {
    const bl2::config::RunConfig config = bl2::config::load_run_config(std::span<char *const>(argv, argc));
    const bl2::pe::ImageFile executable(config.executable);
    bl2::title::require_retail_build(executable);

    bl2::guest::AddressSpace space;
    bl2::loader::UnresolvedImports unresolved;
    bl2::loader::ModuleLoader loader(space, config.executable.parent_path(), unresolved);
    loader.load_executable(executable);
    unresolved.report();
    return 0;
  } catch (const std::exception &failure) {
    lucent::error("bl2native", "{}", failure.what());
    return 1;
  }
}
