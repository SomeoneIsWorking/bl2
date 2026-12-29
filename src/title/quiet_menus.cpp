#include "title/quiet_menus.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace bl2::title {
namespace {

using win32guest::services::load32;
using win32guest::services::store32;

// FrontendGFxMovie's, which warns about SHiFT, and WillowPlayerController's, which every way to the Borderlands 3
// banner and advert asks (its misspelling).
constexpr std::array<std::string_view, 2> kNoticesNeedingNetwork = {"NotifyAtMainMenu", "CanAcessOakUpsell"};

// execHasLinkConnection(script frame, result), __thiscall, asked by UIInteraction.HasLinkConnection for its own caller.
void has_link_connection(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  win32guest::memory::AddressSpace &memory = process.memory();
  const std::uint32_t frame = call.arg(0);
  const std::uint32_t caller = load32(memory, frame + exe::ScriptFrame_caller);
  const std::uint32_t asker = caller == 0 ? 0 : load32(memory, caller + exe::ScriptFrame_function);
  if (std::ranges::none_of(kNoticesNeedingNetwork, [&memory, asker](std::string_view notice) {
        return asker != 0 && object_named(memory, asker, notice);
      })) {
    continue_past_frame_setup(call, process, exe::OnlineSubsystemSteamworks_execHasLinkConnection);
    return;
  }
  const std::uint32_t code = frame + exe::ScriptFrame_code;
  store32(memory, code, load32(memory, code) + 1);
  store32(memory, call.arg(1), 0);
  call.ret(0);
}

// IUnknown::Release's place in every COM object's table.
constexpr std::uint32_t kRelease = 2 * 4;

// SetDevice(device, width, height), __cdecl: the reference to the device is the callee's to release.
void set_overlay_device(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  if (const std::uint32_t device = call.arg(0); device != 0) {
    const std::uint32_t release = load32(process.memory(), load32(process.memory(), device) + kRelease);
    static_cast<void>(process.threads().running(call.thread_id()).call(release, std::array{device}));
  }
  call.ret(1);
}

void do_nothing(win32guest::abi::GuestCall &call, win32guest::process::Process & /*process*/) {
  call.ret(0);
}

} // namespace

win32guest::process::GuestOverride menus_without_network_notices_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::OnlineSubsystemSteamworks_execHasLinkConnection,
          .name = "OnlineSubsystemSteamworks_execHasLinkConnection",
          .handler = has_link_connection,
          .stdcall_arguments = 2};
}

ScriptEventRefusal menus_without_messages() {
  // By g_Names index: the listener is asked thousands of times a frame.
  return [shows_message = std::make_shared<std::unordered_map<std::uint32_t, bool>>()](
             const win32guest::memory::AddressSpace &memory, std::uint32_t function) {
    const std::optional<std::uint32_t> index = memory.read32(function + exe::UObject_name);
    if (!index) {
      return false;
    }
    const auto [known, added] = shows_message->try_emplace(*index, false);
    if (added) {
      known->second = object_named(memory, function, "ShowMOTD");
    }
    return known->second;
  };
}

std::vector<win32guest::process::GuestOverride> no_crossplay_overlay_overrides() {
  return {{.module = "Borderlands2.exe",
           .address = exe::CrossplayOverlay_SetDevice,
           .name = "CrossplayOverlay_SetDevice",
           .handler = set_overlay_device},
          {.module = "Borderlands2.exe",
           .address = exe::CrossplayOverlay_ReleaseDevice,
           .name = "CrossplayOverlay_ReleaseDevice",
           .handler = do_nothing},
          {.module = "Borderlands2.exe",
           .address = exe::CrossplayOverlay_Close,
           .name = "CrossplayOverlay_Close",
           .handler = do_nothing}};
}

} // namespace bl2::title
