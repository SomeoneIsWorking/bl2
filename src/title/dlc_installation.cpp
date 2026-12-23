#include "title/dlc_installation.hpp"

#include "borderlands2_symbols.hpp"

#include <lucent/log.h>

#include <cstdint>
#include <format>
#include <stdexcept>

namespace bl2::title {
namespace {

// The value of g_DlcAsynchronousInstallation in the retail `.data`.
constexpr std::uint32_t kRetailDefault = 1;

} // namespace

void install_dlc_synchronously(win32guest::process::Process &process) {
  const auto value = process.memory().read32(symbols::borderlands2::g_DlcAsynchronousInstallation);
  if (value != kRetailDefault) {
    throw std::runtime_error(std::format("DLC installation mode at {:#010x} is not the retail default",
                                         symbols::borderlands2::g_DlcAsynchronousInstallation));
  }
  if (!process.memory().write32(symbols::borderlands2::g_DlcAsynchronousInstallation, 0)) {
    throw std::runtime_error("the DLC installation mode is unwritable");
  }
  lucent::info("dlc", "DLC installs synchronously");
}

} // namespace bl2::title
