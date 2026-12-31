#pragma once

#include "steam/app_manifest.hpp"
#include "steam/steam_account.hpp"

#include "win32guest/process/host_extension.hpp"
#include "win32guest/process/process.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string_view>

namespace bl2::steam {

// The Steamworks interfaces steam_api.dll hands the game, each a guest object whose vtable slots
// are thunks named "<interface>::<method>"; slot order is the SDK's for the version the shipped
// steam_api.dll requests (bl2-decomp docs/notes/steam.md).
enum class Interface : std::uint8_t {
  Utils,
  Apps,
  User,
  Friends,
  RemoteStorage,
  UserStats,
  Screenshots,
  Networking,
  Matchmaking,
};
inline constexpr std::size_t kInterfaceCount = 9;

// GetSteamID without a client: account 1, an individual in the public universe.
inline constexpr std::uint64_t kLocalSteamId = 0x0110000100000001;

// The port's answer to steam_api.dll: the app and DLC Steam's library records for this install, with
// the guest interface objects made on first request. No Steam client runs.
class SteamHost final : public win32guest::process::HostExtension {
public:
  // Without an account the player is a local one.
  SteamHost(std::uint32_t app_id, std::optional<AppManifest> manifest, std::optional<SteamAccount> account)
      : app_id_(app_id), manifest_(std::move(manifest)), account_(std::move(account)) {}

  // SteamAPI_Init: succeeds when Steam's library records this app installed.
  bool initialise();
  [[nodiscard]] std::uint32_t app_id() const {
    return app_id_;
  }
  // BIsSubscribedApp: the app itself or a DLC whose depot Steam installed.
  [[nodiscard]] bool owns(std::uint32_t app) const;
  // GetDLCCount, and BGetDLCDataByIndex's app: the DLC Steam installed, in app ID order.
  [[nodiscard]] std::uint32_t dlc_count() const;
  [[nodiscard]] std::optional<std::uint32_t> dlc_at(std::uint32_t index) const;
  // The guest object of `which`, or 0 before a successful initialise as steam_api.dll returns.
  [[nodiscard]] std::uint32_t object(win32guest::process::Process &process, Interface which);
  // GetCurrentGameLanguage: the guest string of the language Steam runs the app in.
  [[nodiscard]] std::uint32_t language() const {
    return language_;
  }

  // GetSteamID: the game keeps the saves in a folder of this name.
  [[nodiscard]] std::uint64_t steam_id() const {
    return account_ ? account_->id : kLocalSteamId;
  }
  // GetPersonaName: the guest string of the local user's name.
  [[nodiscard]] std::uint32_t persona() const {
    return persona_;
  }

  // A guest empty string, and GetIPCountry's.
  [[nodiscard]] std::uint32_t empty_string() const {
    return empty_;
  }
  [[nodiscard]] std::uint32_t country() const {
    return country_;
  }

  // A call that needs the Steam network (RequestUserStats): no client is logged on, so it is issued
  // already completed as failed, and its handle is returned.
  std::uint64_t issue_failed_call();
  // Whether `call` is one this host issued whose result has not been taken yet.
  [[nodiscard]] bool pending(std::uint64_t call) const {
    return failed_calls_.contains(call);
  }
  // GetAPICallResult: the result is taken, and the handle is forgotten.
  void take_result(std::uint64_t call) {
    failed_calls_.erase(call);
  }

  void save(win32guest::state::Writer &out, win32guest::process::Process &process) override;
  void load(win32guest::state::Reader &in, win32guest::process::Process &process) override;

private:
  void build_objects(win32guest::process::Process &process);

  std::uint32_t app_id_;
  std::optional<AppManifest> manifest_;
  std::optional<SteamAccount> account_;
  bool initialised_ = false;
  std::array<std::uint32_t, kInterfaceCount> objects_{};
  std::uint32_t language_ = 0;
  std::uint32_t persona_ = 0;
  std::uint32_t empty_ = 0;
  std::uint32_t country_ = 0;
  // 0 is k_uAPICallInvalid.
  std::uint64_t next_call_ = 1;
  std::set<std::uint64_t> failed_calls_;
};

} // namespace bl2::steam
