#include "title/split_screen.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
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

// Whether a player uses a gamepad, by what `g_GamepadInUse` says of all of them; __thiscall on their PlayerInput.
void update_using_gamepad(GuestCall &call, Process &process, const HasGamepad &first_player_has_one) {
  AddressSpace &memory = process.memory();
  const std::uint32_t input = call.cpu().reg[kX86pEcx];
  const bool has_none =
      !first_player_has_one(process) && load32(memory, input + exe::UObject_outer) == first_player_controller(memory);
  const std::uint32_t in_use = has_none ? 0 : load32(memory, exe::g_GamepadInUse) & 1U;
  const std::uint32_t flags = input + exe::PlayerInput_flags;
  store32(memory, flags, (load32(memory, flags) & ~1U) | in_use);
  call.ret(0);
}

// An engine string's text.
std::u16string engine_units(const AddressSpace &memory, std::uint32_t string) {
  std::u16string text;
  const std::uint32_t data = load32(memory, string);
  for (std::uint32_t i = 0; i + 1 < load32(memory, string + 4); ++i) {
    text.push_back(static_cast<char16_t>(load32(memory, data + (i / 2 * 4)) >> (i % 2 * 16)));
  }
  return text;
}

// A text an object has in its field `name`.
struct TextField {
  std::uint32_t object;
  std::string_view name;
};

// Puts the picture of a gamepad's `button` for the prompt `alias` in a text.
void show_button(Process &process,
                 std::uint32_t thread_id,
                 const TextField &shown,
                 std::u16string_view alias,
                 std::u16string_view button) {
  const std::uint32_t field = find_field(process.memory(), shown.object, shown.name);
  if (field == 0) {
    return;
  }
  const std::uint32_t string = shown.object + load32(process.memory(), field + exe::UProperty_offset);
  std::u16string text = engine_units(process.memory(), string);
  const std::size_t at = text.find(alias);
  if (at == std::u16string::npos) {
    return;
  }
  text.replace(at, alias.size(), button);
  text.push_back(0);
  std::vector<std::uint32_t> words((text.size() + 1) / 2);
  for (std::size_t i = 0; i < text.size(); ++i) {
    words[i / 2] |= static_cast<std::uint32_t>(text[i]) << (i % 2 * 16);
  }
  EngineArrays(process, thread_id).set_words(string, words, static_cast<std::uint32_t>(text.size()));
}

// execResolveDataStoreMarkup(script frame, result), __thiscall on a movie: a prompt is about to show. Those for the
// second player name a button as the first player has it, "[Enter]" and "Joy Button 3" when they use the keyboard.
void name_buttons(GuestCall &call, Process &process) {
  const AddressSpace &memory = process.memory();
  const std::uint32_t frame = call.arg(0);
  if (object_named(memory, load32(memory, frame + exe::ScriptFrame_function), "RefreshPlayerList")) {
    // "Press ... to join!"
    show_button(process,
                call.thread_id(),
                {.object = load32(memory, frame + exe::ScriptFrame_object), .name = "SplitJoinMessage"},
                u"<StringAliasMap:GFx_Accept>",
                u"<IMG src='xbox360_Start' vspace='-3'>");
    show_button(process,
                call.thread_id(),
                {.object = call.cpu().reg[kX86pEcx], .name = "OptionsTooltip"},
                u"<StringAliasMap:XboxTypeS_X>",
                u"<IMG src='xbox360_X' vspace='-3'>");
  }
  continue_past_frame_setup(call, process, exe::GFxMoviePlayer_execResolveDataStoreMarkup);
}

win32guest::process::GuestOverride member(std::uint32_t address,
                                          std::string name,
                                          std::uint8_t arguments,
                                          std::function<void(GuestCall &, Process &)> handler) {
  return {.module = "Borderlands2.exe",
          .address = address,
          .name = std::move(name),
          .handler = std::move(handler),
          .stdcall_arguments = arguments};
}

} // namespace

std::uint32_t players_here(const AddressSpace &memory) {
  const std::uint32_t engine = memory.read32(exe::g_Engine).value_or(0);
  return engine == 0 ? 0 : memory.read32(engine + exe::Engine_gamePlayers + 4).value_or(0);
}

// Whether a menu that lets a second player in is open: the main menu or the pause menu.
bool offers_second_place(const AddressSpace &memory) {
  constexpr std::uint32_t kMost = 64;
  const std::uint32_t open = memory.read32(exe::g_MoviePlayer).value_or(0) + exe::MoviePlayer_open;
  const std::uint32_t movies = memory.read32(open).value_or(0);
  const std::uint32_t count = std::min(memory.read32(open + 4).value_or(0), kMost);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t movie = memory.read32(movies + i * 4).value_or(0);
    if (movie == 0 || memory.read32(movie + exe::OpenMovie_takesInput).value_or(0) == 0) {
      continue;
    }
    const std::uint32_t object = memory.read32(movie + exe::OpenMovie_object).value_or(0);
    if (object != 0 && find_field(memory, object, "HandleSplitscreenJoinAttempt") != 0) {
      return true;
    }
  }
  return false;
}

void allow_split_screen(Process &process) {
  if (!process.memory().write32(exe::g_PcSplitscreenEnabled, 1)) {
    throw std::runtime_error("the split screen's switch is unwritable");
  }
}

std::vector<win32guest::process::GuestOverride> second_player_menu_overrides(HasGamepad first_player_has_one) {
  return {member(exe::WillowPlayerInput_UpdateUsingGamepad,
                 "WillowPlayerInput_UpdateUsingGamepad",
                 0,
                 [has_one = std::move(first_player_has_one)](GuestCall &call, Process &process) {
                   update_using_gamepad(call, process, has_one);
                 }),
          member(exe::GFxMoviePlayer_execResolveDataStoreMarkup,
                 "GFxMoviePlayer_execResolveDataStoreMarkup",
                 2,
                 name_buttons)};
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
