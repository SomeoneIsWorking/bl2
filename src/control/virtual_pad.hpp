#pragma once

namespace bl2::control {

// The port's own gamepad, which the tools and the controls on a touch screen play with. The first call that moves
// something plugs it into SDL, until unplug_pad(). False when SDL refuses, with its error set. Any thread may call; the
// change is made on SDL's main thread, in order.
//
// `axis` is an SDL_GamepadAxis; its value -32768 to 32767, a trigger's 0 to 32767.
struct PadAxis {
  int axis;
  int value;
};
bool move_pad_axis(PadAxis moved);
// `button` is an SDL_GamepadButton.
bool press_pad_button(int button, bool down);

// From here on the run sees no gamepad but this one.
void refuse_other_pads();

// These two on the main thread only.
bool plug_in_pad();
void unplug_pad();

} // namespace bl2::control
