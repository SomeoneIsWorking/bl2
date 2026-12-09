#include "title/dlc_installation.hpp"

#include <lucent/log.h>

#include <cstdint>
#include <format>
#include <stdexcept>

namespace bl2::title {
namespace {

// UDownloadableContentManager's static "uses asynchronous installation", read by StaticUsesAsynchronous-
// Installation (`0x007aaa70`) and written by its setter (`0x007aaab0`); 1 in the retail `.data`.
constexpr std::uint32_t kUsesAsynchronousInstallation = 0x019ba7d0;
constexpr std::uint32_t kRetailDefault = 1;

} // namespace

void install_dlc_synchronously(win32guest::process::Process &process) {
  const auto value = process.memory().read32(kUsesAsynchronousInstallation);
  if (value != kRetailDefault) {
    throw std::runtime_error(
        std::format("DLC installation mode at {:#010x} is not the retail default", kUsesAsynchronousInstallation));
  }
  if (!process.memory().write32(kUsesAsynchronousInstallation, 0)) {
    throw std::runtime_error("the DLC installation mode is unwritable");
  }
  lucent::info("dlc", "DLC installs synchronously");
}

} // namespace bl2::title
