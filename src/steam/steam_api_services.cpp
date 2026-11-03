#include "steam/steam_api_services.hpp"

#include "steam/steam_host.hpp"

#include <array>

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

void steam_utils(GuestCall &call, Process &process) {
  call.ret(host(process).object(process, Interface::Utils));
}

void steam_apps(GuestCall &call, Process &process) {
  call.ret(host(process).object(process, Interface::Apps));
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

constexpr std::array kServices{
    Service{{"steam_api.dll", "SteamAPI_Init"}, steam_api_init, 0},
    Service{{"steam_api.dll", "SteamUtils"}, steam_utils, 0},
    Service{{"steam_api.dll", "SteamApps"}, steam_apps, 0},
    Service{{"steam_api.dll", "ISteamUtils::GetAppID"}, utils_get_app_id, 0},
    Service{{"steam_api.dll", "ISteamApps::BIsSubscribedApp"}, apps_is_subscribed_app, 1},
    Service{{"steam_api.dll", "ISteamApps::GetCurrentGameLanguage"}, apps_get_current_game_language, 0},
};

} // namespace

std::span<const Service> steam_api_services() {
  return kServices;
}

} // namespace bl2::steam
