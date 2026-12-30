#include "control/virtual_pad.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <functional>
#include <memory>

namespace bl2::control {
namespace {

constexpr Uint16 kVendor = 0xFFFE; // no maker's, so that only this pad is let through
constexpr Uint16 kProduct = 0x0B12;

struct Pad {
  SDL_JoystickID device = 0;
  SDL_Joystick *opened = nullptr;
};
std::array<Pad, kPads> pads; // main thread only

SDL_Joystick *plugged_in(int number) {
  Pad &pad = pads.at(static_cast<std::size_t>(number));
  if (pad.opened != nullptr) {
    return pad.opened;
  }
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
  described.name = "bl2's own gamepad";
  pad.device = SDL_AttachVirtualJoystick(&described);
  pad.opened = pad.device == 0 ? nullptr : SDL_OpenJoystick(pad.device);
  if (pad.opened != nullptr) { // a trigger at rest is at the low end
    SDL_SetJoystickVirtualAxis(pad.opened, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(pad.opened, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
  }
  return pad.opened;
}

struct Change {
  int pad;
  std::function<bool(SDL_Joystick *)> made;
};

bool change(int number, std::function<bool(SDL_Joystick *)> made) {
  auto queued = std::make_unique<Change>(Change{.pad = number, .made = std::move(made)});
  const auto run = [](void *data) {
    const std::unique_ptr<Change> given(static_cast<Change *>(data));
    SDL_Joystick *const pad = plugged_in(given->pad);
    if (pad == nullptr || !given->made(pad)) {
      lucent::warn("control", "the port's own gamepad: {}", SDL_GetError());
    }
  };
  Change *const owned = queued.release(); // `run` owns it once it is queued
  if (!SDL_RunOnMainThread(run, owned, false)) {
    queued.reset(owned);
    return false;
  }
  return true;
}

void unplug(Pad &pad) {
  if (pad.opened == nullptr) {
    return;
  }
  SDL_CloseJoystick(pad.opened);
  SDL_DetachVirtualJoystick(pad.device);
  pad = {};
}

} // namespace

bool move_pad_axis(PadAxis moved) {
  const auto [axis, value, number] = moved;
  const bool trigger = axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  const int raw = trigger ? (value * 2) + SDL_JOYSTICK_AXIS_MIN : value;
  const auto position = static_cast<Sint16>(std::clamp(raw, SDL_JOYSTICK_AXIS_MIN, SDL_JOYSTICK_AXIS_MAX));
  return change(number, [axis = axis, position](SDL_Joystick *pad) {
    return SDL_SetJoystickVirtualAxis(pad, axis, position);
  });
}

bool press_pad_button(int button, bool down, int pad) {
  return change(pad, [button, down](SDL_Joystick *pad) {
    return SDL_SetJoystickVirtualButton(pad, button, down);
  });
}

void refuse_other_pads() {
  SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT,
              std::format("0x{:04x}/0x{:04x}", kVendor, kProduct).c_str());
}

bool plug_in_pad() {
  return plugged_in(0) != nullptr;
}

void unplug_pad() {
  unplug(pads.front());
}

bool pull_pad(int pad) {
  const auto run = [](void *data) {
    unplug(*static_cast<Pad *>(data));
  };
  return SDL_RunOnMainThread(run, &pads.at(static_cast<std::size_t>(pad)), false);
}

} // namespace bl2::control
