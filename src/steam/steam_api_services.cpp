#include "steam/steam_api_services.hpp"

#include "steam/steam_host.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace bl2::steam {
namespace {

using win32guest::abi::GuestCall;
using win32guest::imports::Service;
using win32guest::process::Process;

SteamHost &host(Process &process) {
  return process.extension<SteamHost>();
}

// The flat exports are __cdecl; interface methods are __thiscall, popping their stack arguments.
void steam_api_init(GuestCall &call, Process &process) {
  call.ret(host(process).initialise() ? 1 : 0);
}

template <Interface Which> void steam_interface(GuestCall &call, Process &process) {
  call.ret(host(process).object(process, Which));
}

constexpr std::uint32_t kUniversePublic = 1;

// CCallbackBase: vtable, flags byte, callback ID.
constexpr std::uint32_t kCallbackFlags = 4;
constexpr std::uint32_t kCallbackId = 8;
constexpr std::uint8_t kCallbackRegistered = 1;

void set_callback_flag(GuestCall &call, std::uint32_t callback, bool registered) {
  std::uint8_t flags = 0;
  const auto &memory = call.memory();
  if (!memory.read(callback + kCallbackFlags, {&flags, 1})) {
    throw std::runtime_error("a Steam callback is unmapped");
  }
  flags = registered ? flags | kCallbackRegistered : flags & ~kCallbackRegistered;
  if (!memory.write(callback + kCallbackFlags, std::span<const std::uint8_t>(&flags, 1))) {
    throw std::runtime_error("a Steam callback is unmapped");
  }
}

// (callback, ID): no client runs, so nothing is ever delivered to it.
void register_callback(GuestCall &call, Process & /*process*/) {
  const std::uint32_t callback = call.arg(0);
  set_callback_flag(call, callback, true);
  win32guest::services::store32(call.memory(), callback + kCallbackId, call.arg(1));
  call.ret(0);
}

// (callback)
void unregister_callback(GuestCall &call, Process & /*process*/) {
  set_callback_flag(call, call.arg(0), false);
  call.ret(0);
}

void run_callbacks(GuestCall &call, Process & /*process*/) {
  call.ret(0);
}

void utils_get_app_id(GuestCall &call, Process &process) {
  call.ret(host(process).app_id());
}

// (app ID)
void apps_is_subscribed_app(GuestCall &call, Process &process) {
  call.ret(host(process).owns(call.arg(0)) ? 1 : 0);
}

void apps_get_current_game_language(GuestCall &call, Process &process) {
  call.ret(host(process).language());
}

// (hook): nothing warns without a client.
void utils_set_warning_message_hook(GuestCall &call, Process & /*process*/) {
  call.ret(0);
}

// (CSteamID out): returned through the caller's slot, as a class with a constructor is.
void user_get_steam_id(GuestCall &call, Process & /*process*/) {
  win32guest::services::store64(call.memory(), call.arg(0), kLocalSteamId);
  call.ret(call.arg(0));
}

void friends_get_persona_name(GuestCall &call, Process &process) {
  call.ret(host(process).persona());
}

void answer_true(GuestCall &call, Process & /*process*/) {
  call.ret(1);
}

void utils_get_connected_universe(GuestCall &call, Process & /*process*/) {
  call.ret(kUniversePublic);
}

void apps_get_dlc_count(GuestCall &call, Process &process) {
  call.ret(host(process).dlc_count());
}

// (index, app out, available out, name out, name bytes)
void apps_get_dlc_data(GuestCall &call, Process &process) {
  const auto app = host(process).dlc_at(call.arg(0));
  if (!app) {
    call.ret(0);
    return;
  }
  const auto &memory = call.memory();
  win32guest::services::store32(memory, call.arg(1), *app);
  const std::uint8_t available = 1;
  if (!memory.write(call.arg(2), std::span<const std::uint8_t>(&available, 1))) {
    throw std::runtime_error("a DLC availability flag is unmapped");
  }
  win32guest::services::copy_narrow(memory, {call.arg(3), call.arg(4)}, std::format("DLC {}", *app));
  call.ret(1);
}

void empty_string(GuestCall &call, Process &process) {
  call.ret(host(process).empty_string());
}

void utils_get_ip_country(GuestCall &call, Process &process) {
  call.ret(host(process).country());
}

// An answer that needs no state: no client, so no violence filter, no cloud and no log-on.
void answer_false(GuestCall &call, Process & /*process*/) {
  call.ret(0);
}

constexpr std::array kServices{
    Service{{"steam_api.dll", "SteamAPI_Init"}, steam_api_init, 0},
    Service{{"steam_api.dll", "SteamUtils"}, steam_interface<Interface::Utils>, 0},
    Service{{"steam_api.dll", "SteamApps"}, steam_interface<Interface::Apps>, 0},
    Service{{"steam_api.dll", "SteamUser"}, steam_interface<Interface::User>, 0},
    Service{{"steam_api.dll", "SteamFriends"}, steam_interface<Interface::Friends>, 0},
    Service{{"steam_api.dll", "SteamRemoteStorage"}, steam_interface<Interface::RemoteStorage>, 0},
    Service{{"steam_api.dll", "SteamUserStats"}, steam_interface<Interface::UserStats>, 0},
    Service{{"steam_api.dll", "SteamScreenshots"}, steam_interface<Interface::Screenshots>, 0},
    Service{{"steam_api.dll", "SteamNetworking"}, steam_interface<Interface::Networking>, 0},
    Service{{"steam_api.dll", "SteamMatchmaking"}, steam_interface<Interface::Matchmaking>, 0},
    Service{{"steam_api.dll", "SteamAPI_RegisterCallback"}, register_callback, 0},
    Service{{"steam_api.dll", "SteamAPI_UnregisterCallback"}, unregister_callback, 0},
    Service{{"steam_api.dll", "SteamAPI_RunCallbacks"}, run_callbacks, 0},
    Service{{"steam_api.dll", "ISteamUtils::GetAppID"}, utils_get_app_id, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsSubscribedApp"}, apps_is_subscribed_app, 1},
    Service{{"steam_api.dll", "ISteamUtils::SetWarningMessageHook"}, utils_set_warning_message_hook, 1},
    Service{{"steam_api.dll", "ISteamApps::BIsLowViolence"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamRemoteStorage::GetQuota"}, answer_false, 2},
    Service{{"steam_api.dll", "ISteamUtils::GetConnectedUniverse"}, utils_get_connected_universe, 0},
    Service{{"steam_api.dll", "ISteamUtils::SetOverlayNotificationPosition"}, answer_false, 1},
    Service{{"steam_api.dll", "ISteamUtils::RunFrame"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamUtils::GetIPCCallCount"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamUtils::IsOverlayEnabled"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamUtils::BOverlayNeedsPresent"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsSubscribed"}, answer_true, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsCybercafe"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsVACBanned"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsDlcInstalled"}, apps_is_subscribed_app, 1},
    Service{{"steam_api.dll", "ISteamApps::GetDLCCount"}, apps_get_dlc_count, 0},
    Service{{"steam_api.dll", "ISteamApps::BGetDLCDataByIndex"}, apps_get_dlc_data, 5},
    Service{{"steam_api.dll", "ISteamUser::BLoggedOn"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamUserStats::RequestCurrentStats"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamUser::GetSteamID"}, user_get_steam_id, 1},
    Service{{"steam_api.dll", "ISteamFriends::GetPersonaName"}, friends_get_persona_name, 0},
    Service{{"steam_api.dll", "ISteamFriends::GetPersonaState"}, answer_false, 0}, // offline
    Service{{"steam_api.dll", "ISteamFriends::GetFriendCount"}, answer_false, 1},
    Service{{"steam_api.dll", "ISteamFriends::GetClanCount"}, answer_false, 0},
    Service{{"steam_api.dll", "ISteamFriends::SetRichPresence"}, answer_true, 2},
    Service{{"steam_api.dll", "ISteamFriends::GetFriendRichPresence"}, empty_string, 3},
    Service{{"steam_api.dll", "ISteamUtils::GetIPCountry"}, utils_get_ip_country, 0},
    Service{{"steam_api.dll", "ISteamApps::GetCurrentGameLanguage"}, apps_get_current_game_language, 0},
};

} // namespace

std::span<const Service> steam_api_services() {
  return kServices;
}

} // namespace bl2::steam
