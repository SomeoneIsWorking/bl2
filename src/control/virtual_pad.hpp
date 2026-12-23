#pragma once

namespace bl2::control {

// A gamepad of the tools' own, plugged into SDL by the first call and there until the run ends; the run then
// sees no other gamepad. False when SDL refuses, with its error set. Any thread may call; the change is made on
// SDL's main thread, in order.
//
// `axis` is an SDL_GamepadAxis; its value -32768 to 32767, a trigger's 0 to 32767.
struct PadAxis {
  int axis;
  int value;
};
bool move_pad_axis(PadAxis moved);
// `button` is an SDL_GamepadButton.
bool press_pad_button(int button, bool down);

} // namespace bl2::control
