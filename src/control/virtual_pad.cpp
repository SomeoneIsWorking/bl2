#include "control/virtual_pad.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <lucent/log.h>

#include <algorithm>
#include <format>
#include <functional>
#include <memory>

namespace bl2::control {
namespace {

constexpr Uint16 kVendor = 0xFFFE; // no maker's, so that only this pad is let through
constexpr Uint16 kProduct = 0x0B12;

// Main thread only.
SDL_Joystick *plugged_in() {
  static SDL_Joystick *const pad = []() -> SDL_Joystick * {
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT,
                std::format("0x{:04x}/0x{:04x}", kVendor, kProduct).c_str());
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
      return nullptr;
    }
    SDL_VirtualJoystickDesc described;
    SDL_INIT_INTERFACE(&described);
    described.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    described.vendor_id = kVendor;
    described.product_id = kProduct;
    described.naxes = SDL_GAMEPAD_AXIS_COUNT;
    described.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
    described.name = "bl2 tools' gamepad";
    const SDL_JoystickID device = SDL_AttachVirtualJoystick(&described);
    SDL_Joystick *const opened = device == 0 ? nullptr : SDL_OpenJoystick(device);
    if (opened != nullptr) { // a trigger at rest is at the low end
      SDL_SetJoystickVirtualAxis(opened, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
      SDL_SetJoystickVirtualAxis(opened, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    }
    return opened;
  }();
  return pad;
}

using Change = std::function<bool(SDL_Joystick *)>;

bool change(Change made) {
  auto queued = std::make_unique<Change>(std::move(made));
  const auto run = [](void *data) {
    const std::unique_ptr<Change> given(static_cast<Change *>(data));
    SDL_Joystick *const pad = plugged_in();
    if (pad == nullptr || !(*given)(pad)) {
      lucent::warn("control", "the tools' gamepad: {}", SDL_GetError());
    }
  };
  Change *const owned = queued.release(); // `run` owns it once it is queued
  if (!SDL_RunOnMainThread(run, owned, false)) {
    queued.reset(owned);
    return false;
  }
  return true;
}

} // namespace

bool move_pad_axis(PadAxis moved) {
  const auto [axis, value] = moved;
  const bool trigger = axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  const int raw = trigger ? (value * 2) + SDL_JOYSTICK_AXIS_MIN : value;
  const auto position = static_cast<Sint16>(std::clamp(raw, SDL_JOYSTICK_AXIS_MIN, SDL_JOYSTICK_AXIS_MAX));
  return change([axis = axis, position](SDL_Joystick *pad) {
    return SDL_SetJoystickVirtualAxis(pad, axis, position);
  });
}

bool press_pad_button(int button, bool down) {
  return change([button, down](SDL_Joystick *pad) {
    return SDL_SetJoystickVirtualButton(pad, button, down);
  });
}

} // namespace bl2::control
