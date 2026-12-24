#include "touch/touch_controls.hpp"

#include "control/virtual_pad.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_video.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>

namespace bl2::touch {
namespace {

constexpr const char *kChannel = "touch";
// How far the mouse goes for a drag of the screen's whole height.
constexpr float kMousePerHeight = 300;

struct Button {
  const char *icon;
  touch_ui::Spot spot;
  int button;         // SDL_GamepadButton
  int trigger = -1;   // SDL_GamepadAxis in place of the button
  bool look = false;  // its finger also turns the view
  bool latch = false; // a tap holds it
  bool menu = false;  // there in menus alone; the others in play alone
};
using enum touch_ui::Anchor;
// A control's action is the bit of its place here. What the game does with a button is its default for gamepads. In
// play a button shows what it does and stands clear of the health, the ammunition and the map; a menu names the
// letters.
constexpr auto kButtons = std::to_array<Button>({
    {.icon = "fire",
     .spot = {bottom_right, 1.3F, 2.15F, 1.4F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
     .look = true},
    {.icon = "target",
     .spot = {bottom_right, 0.45F, 3.35F, 0.95F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
     .look = true,
     .latch = true},
    {.icon = "jump", .spot = {bottom_right, 0.45F, 1.0F, 0.9F}, .button = SDL_GAMEPAD_BUTTON_SOUTH},
    {.icon = "crouch", .spot = {bottom_right, 1.5F, 0.95F, 0.8F}, .button = SDL_GAMEPAD_BUTTON_EAST},
    {.icon = "use", .spot = {bottom_right, 2.6F, 1.35F, 0.9F}, .button = SDL_GAMEPAD_BUTTON_WEST},
    {.icon = "swap", .spot = {bottom_right, 2.65F, 2.45F, 0.8F}, .button = SDL_GAMEPAD_BUTTON_NORTH},
    {.icon = "grenade", .spot = {bottom_right, 3.7F, 2.05F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
    {.icon = "punch", .spot = {bottom_right, 3.6F, 1.0F, 0.8F}, .button = SDL_GAMEPAD_BUTTON_RIGHT_STICK},
    {.icon = "power1", .spot = {bottom_left, 0.45F, 3.7F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
    {.icon = "turbo", .spot = {bottom_left, 1.5F, 3.7F, 0.8F}, .button = SDL_GAMEPAD_BUTTON_LEFT_STICK},
    {.icon = "pause", .spot = {top_left, 0.45F, 0.4F, 0.7F}, .button = SDL_GAMEPAD_BUTTON_START},
    {.icon = "bag", .spot = {top_left, 1.35F, 0.4F, 0.7F}, .button = SDL_GAMEPAD_BUTTON_BACK},
    {.icon = "face_a", .spot = {bottom_right, 1.5F, 1.0F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_SOUTH, .menu = true},
    {.icon = "face_b", .spot = {bottom_right, 0.55F, 1.85F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_EAST, .menu = true},
    {.icon = "face_x", .spot = {bottom_right, 2.45F, 1.85F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_WEST, .menu = true},
    {.icon = "face_y", .spot = {bottom_right, 1.5F, 2.7F, 0.85F}, .button = SDL_GAMEPAD_BUTTON_NORTH, .menu = true},
    {.icon = "shoulder_lb",
     .spot = {bottom_right, 2.35F, 3.7F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
     .menu = true},
    {.icon = "shoulder_rb",
     .spot = {bottom_right, 1.4F, 3.7F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
     .menu = true},
    {.icon = "shoulder_lt",
     .spot = {bottom_right, 3.3F, 3.7F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
     .menu = true},
    {.icon = "shoulder_rt",
     .spot = {bottom_right, 0.45F, 3.7F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
     .menu = true},
});
constexpr touch_ui::Spot kStick{bottom_left, 1.3F, 1.95F, 2.0F};
constexpr touch_ui::Spot kMenuStick{bottom_left, 3.7F, 1.5F, 1.7F}; // right of the menus' own lists

touch_ui::Config layout(bool menu) {
  touch_ui::Config config;
  for (std::uint32_t place = 0; place < kButtons.size(); ++place) {
    const Button &button = kButtons.at(place);
    if (button.menu == menu) {
      config.controls.push_back({.id = place + 1,
                                 .icon = button.icon,
                                 .actions = 1U << place,
                                 .spot = button.spot,
                                 .look = button.look,
                                 .latch = button.latch});
    }
  }
  config.stick = menu ? kMenuStick : kStick;
  config.look = true;
  return config;
}

void press(std::uint32_t action, bool down) {
  const Button &button = kButtons.at(static_cast<std::size_t>(std::countr_zero(action)));
  if (button.trigger >= 0) {
    control::move_pad_axis({.axis = button.trigger, .value = down ? SDL_JOYSTICK_AXIS_MAX : 0});
  } else {
    control::press_pad_button(button.button, down);
  }
}

void push_stick(touch_ui::Point deflection) {
  const auto position = [](float part) {
    return static_cast<int>(std::lround(part * SDL_JOYSTICK_AXIS_MAX));
  };
  control::move_pad_axis({.axis = SDL_GAMEPAD_AXIS_LEFTX, .value = position(deflection.x)});
  control::move_pad_axis({.axis = SDL_GAMEPAD_AXIS_LEFTY, .value = position(deflection.y)});
}

void turn_view(touch_ui::Point drag) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.xrel = drag.x * kMousePerHeight;
  event.motion.yrel = drag.y * kMousePerHeight;
  SDL_PushEvent(&event);
}

// The back gesture is the game's Escape.
void press_escape(bool down) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.scancode = SDL_SCANCODE_ESCAPE;
  event.key.key = SDLK_ESCAPE;
  event.key.down = down;
  SDL_PushEvent(&event);
}

bool same(const touch_ui::Geometry &one, const touch_ui::Geometry &other) {
  const auto fields = [](const touch_ui::Geometry &geometry) {
    return std::tuple{geometry.output_width,
                      geometry.output_height,
                      geometry.safe.left,
                      geometry.safe.top,
                      geometry.safe.right,
                      geometry.safe.bottom};
  };
  return fields(one) == fields(other);
}

class Events final : public win32guest::process::HostEventFilter {
public:
  explicit Events(std::shared_ptr<TouchControls> controls) : controls_(std::move(controls)) {}
  bool take(win32guest::process::Process & /*process*/, const SDL_Event &event) override {
    return controls_->take(event);
  }

private:
  std::shared_ptr<TouchControls> controls_;
};

} // namespace

TouchControls::TouchControls() : controls_(layout(true), press) {
  controls_.set_stick_sink(push_stick);
  controls_.set_look_sink(turn_view);
}

void TouchControls::draw(IDirect3DDevice9 &device) {
  const std::scoped_lock lock(mutex_);
  if (const bool menu = !in_menu_ || in_menu_(); menu != menu_) {
    menu_ = menu;
    controls_.set_config(layout(menu));
  }
  IDirect3DSurface9 *surface = nullptr;
  if (FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &surface))) {
    return;
  }
  const ComRef<IDirect3DSurface9> back_buffer(surface);
  D3DSURFACE_DESC size;
  if (FAILED(back_buffer->GetDesc(&size))) {
    return;
  }
  const auto width = static_cast<float>(size.Width);
  const auto height = static_cast<float>(size.Height);
  const touch_ui::Geometry geometry{.output_width = static_cast<int>(size.Width),
                                    .output_height = static_cast<int>(size.Height),
                                    .safe = {.left = safe_.left * width,
                                             .top = safe_.top * height,
                                             .right = safe_.right * width,
                                             .bottom = safe_.bottom * height}};
  if (!same(geometry, geometry_)) {
    geometry_ = geometry;
    controls_.set_geometry(geometry);
  }
  if (!controls_.visible()) {
    return;
  }
  if (!painter_ || !painter_->paints(device)) {
    painter_ = std::make_unique<FramePainter>(device);
  }
  if (painter_->begin(*back_buffer)) {
    controls_.present(*painter_);
    painter_->end();
  }
}

void TouchControls::device_resets() {
  const std::scoped_lock lock(mutex_);
  if (painter_) {
    painter_->device_resets();
  }
}

void TouchControls::measure(SDL_Window *window) {
  int width = 0;
  int height = 0;
  SDL_Rect safe{};
  if (window == nullptr || !SDL_GetWindowSize(window, &width, &height) || !SDL_GetWindowSafeArea(window, &safe) ||
      width <= 0 || height <= 0) {
    return;
  }
  const auto across = static_cast<float>(width);
  const auto down = static_cast<float>(height);
  const std::scoped_lock lock(mutex_);
  safe_ = {.left = static_cast<float>(safe.x) / across,
           .top = static_cast<float>(safe.y) / down,
           .right = static_cast<float>(safe.x + safe.w) / across,
           .bottom = static_cast<float>(safe.y + safe.h) / down};
}

bool TouchControls::pad_arrived(const SDL_Event &event) {
  if (SDL_IsJoystickVirtual(event.gdevice.which)) {
    return false;
  }
  {
    const std::scoped_lock lock(mutex_);
    controls_.set_enabled(false);
  }
  if (!own_pad_) {
    return false;
  }
  // The game plays with the first gamepad, so ours leaves before this one arrives.
  own_pad_ = false;
  control::unplug_pad();
  SDL_Event again = event;
  return SDL_PushEvent(&again);
}

void TouchControls::pad_left() {
  if (own_pad_ || SDL_HasGamepad()) {
    return;
  }
  own_pad_ = control::plug_in_pad();
  const std::scoped_lock lock(mutex_);
  controls_.set_enabled(true);
}

bool TouchControls::take(const SDL_Event &event) {
  if (!started_) {
    started_ = true;
    pad_left();
    if (!own_pad_ && !SDL_HasGamepad()) {
      lucent::warn(kChannel, "the controls on the screen have no gamepad: {}", SDL_GetError());
    }
  }
  switch (event.type) {
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED: {
    const std::scoped_lock lock(mutex_);
    controls_.handle_event(event);
    return true;
  }
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP:
    if (event.key.scancode != SDL_SCANCODE_AC_BACK) {
      return false;
    }
    press_escape(event.key.down);
    return true;
  case SDL_EVENT_GAMEPAD_ADDED:
    return pad_arrived(event);
  case SDL_EVENT_GAMEPAD_REMOVED:
    pad_left();
    return false;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
  case SDL_EVENT_DID_ENTER_BACKGROUND: {
    const std::scoped_lock lock(mutex_);
    controls_.cancel();
    return false;
  }
  case SDL_EVENT_WINDOW_SHOWN:
  case SDL_EVENT_WINDOW_RESIZED:
  case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
  case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
  case SDL_EVENT_WINDOW_FOCUS_GAINED:
    measure(SDL_GetWindowFromEvent(&event));
    return false;
  default:
    return false;
  }
}

std::unique_ptr<win32guest::process::HostEventFilter> events_for(std::shared_ptr<TouchControls> controls) {
  return std::make_unique<Events>(std::move(controls));
}

} // namespace bl2::touch
