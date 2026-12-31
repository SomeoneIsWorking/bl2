#include "steam/steam_host.hpp"

#include "win32guest/files/known_folders.hpp"

#include <lucent/log.h>

#include <format>
#include <iterator>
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
constexpr std::string_view kCountry = "US";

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
// SteamUser016.
constexpr std::array<std::string_view, 22> kUserSlots{
    "GetHSteamUser",
    "BLoggedOn",
    "GetSteamID",
    "InitiateGameConnection",
    "TerminateGameConnection",
    "TrackAppUsageEvent",
    "GetUserDataFolder",
    "StartVoiceRecording",
    "StopVoiceRecording",
    "GetAvailableVoice",
    "GetVoice",
    "DecompressVoice",
    "GetVoiceOptimalSampleRate",
    "GetAuthSessionTicket",
    "BeginAuthSession",
    "EndAuthSession",
    "CancelAuthTicket",
    "UserHasLicenseForApp",
    "BIsBehindNAT",
    "AdvertiseGame",
    "RequestEncryptedAppTicket",
    "GetEncryptedAppTicket",
};
// STEAMREMOTESTORAGE_INTERFACE_VERSION008, as far as a call site confirms.
constexpr std::array<std::string_view, 18> kRemoteStorageSlots{
    "FileWrite",
    "FileRead",
    "FileForget",
    "FileDelete",
    "FileShare",
    "SetSyncPlatforms",
    "FileWriteStreamOpen",
    "FileWriteStreamWriteChunk",
    "FileWriteStreamClose",
    "FileWriteStreamCancel",
    "FileExists",
    "FilePersisted",
    "GetFileSize",
    "GetFileTimestamp",
    "GetSyncPlatforms",
    "GetFileCount",
    "GetFileNameAndSize",
    "GetQuota",
};
// SteamFriends013, as far as a call site confirms.
constexpr std::array<std::string_view, 39> kFriendsSlots{
    "GetPersonaName",
    "SetPersonaName",
    "GetPersonaState",
    "GetFriendCount",
    "GetFriendByIndex",
    "GetFriendRelationship",
    "GetFriendPersonaState",
    "GetFriendPersonaName",
    "GetFriendGamePlayed",
    "GetFriendPersonaNameHistory",
    "HasFriend",
    "GetClanCount",
    "GetClanByIndex",
    "GetClanName",
    "GetClanTag",
    "GetClanActivityCounts",
    "DownloadClanActivityCounts",
    "GetFriendCountFromSource",
    "GetFriendFromSourceByIndex",
    "IsUserInSource",
    "SetInGameVoiceSpeaking",
    "ActivateGameOverlay",
    "ActivateGameOverlayToUser",
    "ActivateGameOverlayToWebPage",
    "ActivateGameOverlayToStore",
    "SetPlayedWith",
    "ActivateGameOverlayInviteDialog",
    "GetSmallFriendAvatar",
    "GetMediumFriendAvatar",
    "GetLargeFriendAvatar",
    "RequestUserInformation",
    "RequestClanOfficerList",
    "GetClanOwner",
    "GetClanOfficerCount",
    "GetClanOfficerByIndex",
    "GetUserRestrictions",
    "SetRichPresence",
    "ClearRichPresence",
    "GetFriendRichPresence",
};
// STEAMUSERSTATS_INTERFACE_VERSION011; MSVC lays an overload set out in reverse. RequestUserStats
// at +0x40 is confirmed by its call site (0x00ed0c48).
constexpr std::array<std::string_view, 17> kUserStatsSlots{
    "RequestCurrentStats",
    "GetStatFloat",
    "GetStatInt32",
    "SetStatFloat",
    "SetStatInt32",
    "UpdateAvgRateStat",
    "GetAchievement",
    "SetAchievement",
    "ClearAchievement",
    "GetAchievementAndUnlockTime",
    "StoreStats",
    "GetAchievementIcon",
    "GetAchievementDisplayAttribute",
    "IndicateAchievementProgress",
    "GetNumAchievements",
    "GetAchievementName",
    "RequestUserStats",
};

// The rest stop by slot index until a call site names them.
constexpr std::array<Layout, kInterfaceCount> kLayouts{{
    {"ISteamUtils", kUtilsSlots},
    {"ISteamApps", kAppsSlots},
    {"ISteamUser", kUserSlots},
    {"ISteamFriends", kFriendsSlots},
    {"ISteamRemoteStorage", kRemoteStorageSlots},
    {"ISteamUserStats", kUserStatsSlots},
    {"ISteamScreenshots", {}},
    {"ISteamNetworking", {}},
    {"ISteamMatchmaking", {}},
}};

// The address after the terminated string written at `address`.
std::uint32_t write_string(win32guest::memory::AddressSpace &space, std::uint32_t address, std::string_view text) {
  std::vector<std::uint8_t> bytes(text.begin(), text.end());
  bytes.push_back(0);
  if (!space.write(address, bytes)) {
    throw std::runtime_error("cannot write a Steam string");
  }
  return address + static_cast<std::uint32_t>(bytes.size());
}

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

std::uint64_t SteamHost::issue_failed_call() {
  const std::uint64_t call = next_call_++;
  failed_calls_.insert(call);
  return call;
}

bool SteamHost::owns(std::uint32_t app) const {
  if (!initialised_ || !manifest_) {
    return false;
  }
  return app == app_id_ || manifest_->dlc.contains(app);
}

std::uint32_t SteamHost::dlc_count() const {
  return initialised_ && manifest_ ? static_cast<std::uint32_t>(manifest_->dlc.size()) : 0;
}

std::optional<std::uint32_t> SteamHost::dlc_at(std::uint32_t index) const {
  if (!manifest_ || index >= dlc_count()) {
    return std::nullopt;
  }
  return *std::next(manifest_->dlc.begin(), index);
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
  // The strings after the objects.
  const std::string language =
      !manifest_ || manifest_->language.empty() ? std::string(kDefaultLanguage) : manifest_->language;
  language_ = object_base + static_cast<std::uint32_t>(kInterfaceCount) * 4;
  persona_ = write_string(space, language_, language);
  const std::string name =
      account_ && !account_->persona.empty() ? account_->persona : std::string(win32guest::files::kUserName);
  empty_ = write_string(space, persona_, name);
  country_ = write_string(space, empty_, "");
  write_string(space, country_, kCountry);
}

void SteamHost::save(win32guest::state::Writer &out, win32guest::process::Process & /*process*/) {
  out.value(steam_id());
  out.value(initialised_);
  out.value(objects_);
  for (const std::uint32_t text : {language_, persona_, empty_, country_}) {
    out.value(text);
  }
  out.value(next_call_);
  out.values(std::span<const std::uint64_t>(std::vector(failed_calls_.begin(), failed_calls_.end())));
}

void SteamHost::load(win32guest::state::Reader &in, win32guest::process::Process & /*process*/) {
  if (in.value<std::uint64_t>() != steam_id()) {
    throw win32guest::state::Refused("the game was suspended by another player");
  }
  initialised_ = in.value<bool>();
  objects_ = in.value<decltype(objects_)>();
  for (std::uint32_t *const text : {&language_, &persona_, &empty_, &country_}) {
    *text = in.value<std::uint32_t>();
  }
  next_call_ = in.value<std::uint64_t>();
  const std::vector<std::uint64_t> failed = in.values<std::uint64_t>();
  failed_calls_ = {failed.begin(), failed.end()};
}

} // namespace bl2::steam
