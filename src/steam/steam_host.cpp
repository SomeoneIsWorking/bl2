#include "steam/steam_host.hpp"

#include <lucent/log.h>

#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace bl2::steam {
namespace {

constexpr std::string_view kModule = "steam_api.dll";
// Vtable slots made per interface; a slot past the named ones still gets a thunk named by its index.
constexpr std::uint32_t kSlots = 64;
constexpr std::uint32_t kVtableBytes = kSlots * 4;
// Steam runs an app in English unless the user picked another language for it.
constexpr std::string_view kDefaultLanguage = "english";

struct Layout {
  std::string_view name;
  std::span<const std::string_view> slots;
};

// ISteamUtils005.
constexpr std::array<std::string_view, 19> kUtilsSlots{
    "GetSecondsSinceAppActive",
    "GetSecondsSinceComputerActive",
    "GetConnectedUniverse",
    "GetServerRealTime",
    "GetIPCountry",
    "GetImageSize",
    "GetImageRGBA",
    "GetCSERIPPort",
    "GetCurrentBatteryPower",
    "GetAppID",
    "SetOverlayNotificationPosition",
    "IsAPICallCompleted",
    "GetAPICallFailureReason",
    "GetAPICallResult",
    "RunFrame",
    "GetIPCCallCount",
    "SetWarningMessageHook",
    "IsOverlayEnabled",
    "BOverlayNeedsPresent",
};
// STEAMAPPS_INTERFACE_VERSION005.
constexpr std::array<std::string_view, 14> kAppsSlots{
    "BIsSubscribed",
    "BIsLowViolence",
    "BIsCybercafe",
    "BIsVACBanned",
    "GetCurrentGameLanguage",
    "GetAvailableGameLanguages",
    "BIsSubscribedApp",
    "BIsDlcInstalled",
    "GetEarliestPurchaseUnixTime",
    "BIsSubscribedFromFreeWeekend",
    "GetDLCCount",
    "BGetDLCDataByIndex",
    "InstallDLC",
    "UninstallDLC",
};
constexpr std::array<Layout, kInterfaceCount> kLayouts{{
    {"ISteamUtils", kUtilsSlots},
    {"ISteamApps", kAppsSlots},
}};

} // namespace

bool SteamHost::initialise() {
  initialised_ = manifest_ && manifest_->app_id == app_id_;
  lucent::info("steam",
               "SteamAPI_Init: app {} {}, {} DLC installed",
               app_id_,
               initialised_ ? "installed by Steam" : "has no Steam app manifest",
               initialised_ ? manifest_->dlc.size() : 0);
  return initialised_;
}

bool SteamHost::owns(std::uint32_t app) const {
  if (!initialised_ || !manifest_) {
    return false;
  }
  return app == app_id_ || manifest_->dlc.contains(app);
}

std::uint32_t SteamHost::object(win32guest::process::Process &process, Interface which) {
  if (!initialised_) {
    return 0;
  }
  if (objects_[0] == 0) {
    build_objects(process);
  }
  return objects_.at(static_cast<std::size_t>(which));
}

void SteamHost::build_objects(win32guest::process::Process &process) {
  win32guest::memory::AddressSpace &space = process.memory();
  const auto page = space.commit_top_down(win32guest::memory::kPageSize);
  if (!page) {
    throw std::runtime_error("no guest room for the Steam interface objects");
  }
  // Vtables first, then one vtable-pointer word per object.
  const std::uint32_t object_base = *page + kInterfaceCount * kVtableBytes;
  for (std::size_t i = 0; i < kInterfaceCount; ++i) {
    const Layout &layout = kLayouts.at(i);
    const std::uint32_t vtable = *page + static_cast<std::uint32_t>(i) * kVtableBytes;
    for (std::uint32_t slot = 0; slot < kSlots; ++slot) {
      const std::string symbol = slot < layout.slots.size() ? std::format("{}::{}", layout.name, layout.slots[slot])
                                                            : std::format("{}::slot{}", layout.name, slot);
      if (!space.write32(vtable + slot * 4, process.thunks().bind({kModule, symbol}))) {
        throw std::runtime_error("cannot write a Steam interface vtable");
      }
    }
    objects_.at(i) = object_base + static_cast<std::uint32_t>(i) * 4;
    if (!space.write32(objects_.at(i), vtable)) {
      throw std::runtime_error("cannot write a Steam interface object");
    }
  }
  // The language string after the objects.
  language_ = object_base + static_cast<std::uint32_t>(kInterfaceCount) * 4;
  const std::string language =
      !manifest_ || manifest_->language.empty() ? std::string(kDefaultLanguage) : manifest_->language;
  std::vector<std::uint8_t> bytes(language.begin(), language.end());
  bytes.push_back(0);
  if (!space.write(language_, bytes)) {
    throw std::runtime_error("cannot write the Steam language string");
  }
}

} // namespace bl2::steam
