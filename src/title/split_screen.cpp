#include "title/split_screen.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::uint32_t kPlayers = 2;
constexpr std::uint32_t kSecond = 1;                        // their controller's number
constexpr std::string_view kSecondProfile = "profile2.bin"; // beside the first's

// The two script functions that keep who hears that a profile is written start with "if the player is 0", as a jump
// (its token, a target of two bytes) and the integers' ==. With >= in its place the second player hears it too; the
// game waits for that when they leave.
constexpr std::array<std::string_view, 2> kProfileWrittenListeners{"AddWriteProfileSettingsCompleteDelegate",
                                                                   "ClearWriteProfileSettingsCompleteDelegate"};
constexpr std::uint32_t kConditionMask = 0xFF0000FF;
constexpr std::uint32_t kIfEqual = 0x9A000007;
constexpr std::uint32_t kIfNotLess = 0x99000007;

void tell_second_player_of_written_profile(win32guest::memory::AddressSpace &memory, std::uint32_t online) {
  for (const std::string_view name : kProfileWrittenListeners) {
    const std::uint32_t function = find_field(memory, online, name);
    const std::uint32_t script = function == 0 ? 0 : load32(memory, function + exe::UStruct_script);
    const std::uint32_t start = script == 0 ? 0 : load32(memory, script);
    if ((start & kConditionMask) == kIfNotLess) {
      continue;
    }
    if ((start & kConditionMask) != kIfEqual) {
      throw std::runtime_error(std::string(name) + " does not start as known");
    }
    store32(memory, script, (start & ~kConditionMask) | kIfNotLess);
  }
}

// GetLoginStatus(controller), __thiscall: Steam knows one player here. The second plays as their guest, or the game
// would ask for an account and wait for ever.
void login_status(GuestCall &call, Process &process) {
  const std::uint32_t online = call.cpu().reg[kX86pEcx];
  if ((call.arg(0) & 0xFFU) == kSecond) {
    tell_second_player_of_written_profile(process.memory(), online);
  }
  const std::uint32_t status = online + exe::OnlineSubsystemSteamworks_loginStatus;
  const bool plays_here = (call.arg(0) & 0xFFU) < kPlayers;
  call.ret(plays_here ? load32(process.memory(), status) & 0xFFU : 0);
}

// One of the two that move a profile between its file and `profile`, (controller, profile), __thiscall, each done when
// it returns. They serve the player Steam knows and refuse others; while the second one's is moved, that player is
// theirs.
void second_profile(GuestCall &call, Process &process, std::uint32_t function) {
  win32guest::memory::AddressSpace &memory = process.memory();
  const std::uint32_t online = call.cpu().reg[kX86pEcx];
  const std::uint32_t signed_in = online + exe::OnlineSubsystemSteamworks_signedInPlayer;
  const std::uint32_t known = load32(memory, signed_in);
  if ((call.arg(0) & 0xFFU) != kSecond || known == kSecond) {
    continue_past_frame_setup(call, process, function);
    return;
  }
  const std::uint32_t cached = online + exe::OnlineSubsystemSteamworks_cachedProfile;
  const std::uint32_t first_profile = load32(memory, cached);
  store32(memory, signed_in, kSecond);
  store32(memory, cached, 0);
  const std::array<std::uint32_t, 2> arguments = {kSecond, call.arg(1)};
  const std::uint32_t done = process.threads().running(call.thread_id()).call_member(function, online, arguments);
  store32(memory, signed_in, known);
  store32(memory, cached, first_profile);
  call.ret(done);
}

// The profile's file name (string to make), __thiscall.
void profile_file_name(GuestCall &call, Process &process) {
  win32guest::memory::AddressSpace &memory = process.memory();
  if (load32(memory, call.cpu().reg[kX86pEcx] + exe::OnlineSubsystemSteamworks_signedInPlayer) != kSecond) {
    continue_past_frame_setup(call, process, exe::OnlineSubsystemSteamworks_GetProfileFileName);
    return;
  }
  const std::uint32_t name = call.arg(0);
  for (const std::uint32_t field : {0U, 4U, 8U}) {
    store32(memory, name + field, 0);
  }
  EngineArrays(process, call.thread_id())
      .set_words(name, engine_text(kSecondProfile), engine_text_units(kSecondProfile));
  call.ret(name);
}

win32guest::process::GuestOverride
member(std::uint32_t address, std::string name, std::uint8_t arguments, void (*handler)(GuestCall &, Process &)) {
  return {.module = "Borderlands2.exe",
          .address = address,
          .name = std::move(name),
          .handler = handler,
          .stdcall_arguments = arguments};
}

} // namespace

void allow_split_screen(Process &process) {
  if (!process.memory().write32(exe::g_PcSplitscreenEnabled, 1)) {
    throw std::runtime_error("the split screen's switch is unwritable");
  }
}

std::vector<win32guest::process::GuestOverride> split_screen_overrides() {
  return {
      member(
          exe::OnlineSubsystemSteamworks_GetLoginStatus, "OnlineSubsystemSteamworks_GetLoginStatus", 1, login_status),
      member(exe::OnlineSubsystemSteamworks_GetProfileFileName,
             "OnlineSubsystemSteamworks_GetProfileFileName",
             1,
             profile_file_name),
      member(exe::OnlineSubsystemSteamworks_ReadProfileSettings,
             "OnlineSubsystemSteamworks_ReadProfileSettings",
             2,
             [](GuestCall &call, Process &process) {
               second_profile(call, process, exe::OnlineSubsystemSteamworks_ReadProfileSettings);
             }),
      member(exe::OnlineSubsystemSteamworks_WriteProfileSettings,
             "OnlineSubsystemSteamworks_WriteProfileSettings",
             2,
             [](GuestCall &call, Process &process) {
               second_profile(call, process, exe::OnlineSubsystemSteamworks_WriteProfileSettings);
             })};
}

} // namespace bl2::title
