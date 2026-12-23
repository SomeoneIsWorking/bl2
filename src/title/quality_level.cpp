#include "title/quality_level.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::services::store32;

constexpr std::uint32_t kTopLevel = 5;
constexpr std::size_t kRatings = 3; // composite, processor, graphics

// Whether the game rated the graphics card unknown when it wrote its settings.
bool rated_lowest(const std::filesystem::path &engine_settings) {
  std::ifstream file(engine_settings);
  for (std::string line; std::getline(file, line);) {
    if (line.starts_with("CompatLevelGPU=0")) {
      return true;
    }
  }
  return false;
}

} // namespace

win32guest::process::GuestOverride top_quality_override(std::filesystem::path engine_settings) {
  return {.module = "Borderlands2.exe",
          .address = exe::appDetectCompatibilityLevel,
          .name = "appDetectCompatibilityLevel",
          // (ratings), __cdecl, once at the start: fills them in and returns their address.
          .handler =
              [settings = std::move(engine_settings)](win32guest::abi::GuestCall &call,
                                                      win32guest::process::Process &process) {
                const std::uint32_t ratings = call.arg(0);
                for (std::size_t i = 0; i < kRatings; ++i) {
                  store32(process.memory(), ratings + static_cast<std::uint32_t>(i * sizeof(std::uint32_t)), kTopLevel);
                }
                if (rated_lowest(settings)) {
                  lucent::info("title",
                               "raising the video settings from the game's lowest quality level to its highest");
                  store32(process.memory(), exe::g_NoSavedSystemSettings, 1);
                }
                call.ret(ratings);
              },
          .stdcall_arguments = 0};
}

} // namespace bl2::title
