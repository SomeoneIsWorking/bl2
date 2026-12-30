#pragma once

namespace bl2::control {

// The port's own gamepads, which the tools play with; the controls on a touch screen are the first. The first call that
// moves something plugs that one into SDL, until it is unplugged. False when SDL refuses, with its error set. Any
// thread may call; the change is made on SDL's main thread, in order.
//
// `axis` is an SDL_GamepadAxis; its value -32768 to 32767, a trigger's 0 to 32767.
constexpr int kPads = 2; // as many as play on one screen
struct PadAxis {
  int axis;
  int value;
  int pad = 0;
};
bool move_pad_axis(PadAxis moved);
// `button` is an SDL_GamepadButton.
bool press_pad_button(int button, bool down, int pad = 0);

// From here on the run sees no gamepad but these.
void refuse_other_pads();

// Takes one away, until something moves it again. Any thread may call.
bool pull_pad(int pad);

// The first of them, on the main thread only.
bool plug_in_pad();
void unplug_pad();

} // namespace bl2::control
