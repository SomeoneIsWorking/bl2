#include "title/input_overrides.hpp"

#include "title/guest_frame.hpp"

#include "borderlands2_symbols.hpp"
#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"

#include "cpu.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>

namespace bl2::title {
namespace {

namespace exe = symbols::borderlands2;

float load(const win32guest::memory::AddressSpace &memory, std::uint32_t address) {
  const std::optional<std::uint32_t> bits = memory.read32(address);
  if (!bits) {
    throw std::runtime_error("the player's input object is unreadable");
  }
  return std::bit_cast<float>(*bits);
}

void store(win32guest::memory::AddressSpace &memory, std::uint32_t address, float value) {
  if (!memory.write32(address, std::bit_cast<std::uint32_t>(value))) {
    throw std::runtime_error("the player's input object is unwritable");
  }
}

// The scope sensitivity that keeps the hip's speed across the screen.
constexpr float kEvenSensitivity = 5;

class ScopedStick {
public:
  explicit ScopedStick(const config::PlayerSettings &settings) : settings_(settings) {}

  // WillowPlayerInput::ProcessDeviceLookAxes(delta time, field of view, default field of view, zoomed), __thiscall.
  // Zoomed, the game's own unzoomed law runs instead, its sensitivity scaled by the zoom for the call.
  void look(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    if (inside_ || call.arg(3) == 0) {
      continue_past_frame_setup(call, process, exe::WillowPlayerInput_ProcessDeviceLookAxes);
      return;
    }
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t input = call.cpu().reg[kX86pEcx];
    const float view = std::bit_cast<float>(call.arg(1));
    const float hip_view = std::bit_cast<float>(call.arg(2));
    const float zoom = view / hip_view;
    const std::array<std::uint32_t, 2> sensitivities = {input + exe::WillowPlayerInput_controllerSensitivityX,
                                                        input + exe::WillowPlayerInput_controllerSensitivityY};
    const std::array<float, 2> set = {load(memory, sensitivities[0]), load(memory, sensitivities[1])};
    // PlayerInput then slows the turn by this for a narrow view, on top of the zoom.
    const float slowed_later = std::sqrt(std::log(view) / std::log(hip_view));
    const float stick =
        zoom / slowed_later * static_cast<float>(settings_.choices().scope_sensitivity) / kEvenSensitivity;
    store(memory, sensitivities[0], set[0] * stick);
    store(memory, sensitivities[1], set[1] * stick);
    const std::array<std::uint32_t, 4> arguments = {call.arg(0), call.arg(1), call.arg(2), 0};
    inside_ = true;
    static_cast<void>(process.threads()
                          .running(call.thread_id())
                          .call_member(exe::WillowPlayerInput_ProcessDeviceLookAxes, input, arguments));
    inside_ = false;
    store(memory, sensitivities[0], set[0]);
    store(memory, sensitivities[1], set[1]);
    for (const std::uint32_t mouse : {input + exe::PlayerInput_mouseX, input + exe::PlayerInput_mouseY}) {
      store(memory, mouse, load(memory, mouse) * zoom);
    }
    call.ret(0);
  }

private:
  const config::PlayerSettings &settings_;
  bool inside_ = false; // the call below is entered here again
};

// (a 24-byte account ID by value), __thiscall on the block list.
void is_blocked(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  if (call.cpu().reg[kX86pEcx] == 0) {
    call.ret(0);
    return;
  }
  continue_past_frame_setup(call, process, exe::UserBlockList_Contains);
}

} // namespace

win32guest::process::GuestOverride scoped_stick_override(const config::PlayerSettings &settings) {
  auto stick = std::make_shared<ScopedStick>(settings);
  return {.module = "Borderlands2.exe",
          .address = exe::WillowPlayerInput_ProcessDeviceLookAxes,
          .name = "WillowPlayerInput_ProcessDeviceLookAxes",
          .handler =
              [stick](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
                stick->look(call, process);
              },
          .stdcall_arguments = 4};
}

win32guest::process::GuestOverride chat_without_block_list_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::UserBlockList_Contains,
          .name = "UserBlockList_Contains",
          .handler = is_blocked,
          .stdcall_arguments = 6};
}

} // namespace bl2::title
