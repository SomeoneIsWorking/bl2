#include "touch/touch_controls.hpp"

#include "control/virtual_pad.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/user/desktop.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_video.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>

namespace bl2::touch {
namespace {

constexpr const char *kChannel = "touch";
// How far the mouse goes for a drag of the screen's whole height.
constexpr float kMousePerHeight = 300;

// Which of the buttons in play the moment calls for.
enum class Need : std::uint8_t { kAlways, kOneGun, kTwoGuns, kTwoGunsByHand, kDriving };

struct Button {
  const char *icon;
  touch_ui::Spot spot;
  int button;                             // SDL_GamepadButton
  bool trigger = false;                   // it pulls triggers in place of the button (TouchControls::pull)
  bool look = false;                      // its finger also turns the view
  int key = SDL_SCANCODE_UNKNOWN;         // the keyboard's, in place of the button
  std::optional<touch_ui::Spot> simple{}; // its place when few are shown; none when it is not among them
  title::Shown when = title::Shown::kPlay;
  Need need = Need::kAlways;
};
using enum touch_ui::Anchor;
// A control's action is the bit of its place here. The simple places leave the middle of the right side to the thumb
// that turns the view. What the game does with a button is its default for gamepads. The thumb that fires reaches the
// others in a ring around it; they stand clear of the health, the ammunition and the map.
constexpr std::size_t kFire = 0;
constexpr std::size_t kAim = 1;
constexpr std::size_t kUse = 4;
constexpr std::size_t kSwap = 5;
constexpr std::size_t kPunch = 7;
constexpr std::size_t kSkill = 8;
constexpr std::size_t kBag = 10;
constexpr std::size_t kReload = 12; // not drawn
constexpr std::size_t kFireBoth = 13;
constexpr std::size_t kFireLeft = 14;
constexpr std::size_t kFireRight = 15;
constexpr std::uint32_t action_of(std::size_t place) {
  return 1U << place;
}
constexpr auto kButtons = std::to_array<Button>({
    {.icon = "fire",
     .spot = {bottom_right, 1.45F, 1.95F, 1.45F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = true,
     .look = true,
     .need = Need::kOneGun},
    {.icon = "target",
     .spot = {bottom_right, 0.3F, 2.9F, 0.9F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = true,
     .look = true,
     .need = Need::kDriving},
    {.icon = "jump",
     .spot = {bottom_right, 0.25F, 0.95F, 0.95F},
     .button = SDL_GAMEPAD_BUTTON_SOUTH,
     .simple = touch_ui::Spot{bottom_right, 0.35F, 0.95F, 1.15F}},
    {.icon = "crouch",
     .spot = {bottom_right, 1.4F, 0.72F, 0.7F},
     .button = SDL_GAMEPAD_BUTTON_EAST,
     .simple = touch_ui::Spot{bottom_left, 2.42F, 0.93F, 0.7F}},
    {.icon = "use",
     .spot = {bottom_right, 2.75F, 1.1F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_WEST,
     .simple = touch_ui::Spot{bottom_right, 1.55F, 0.85F, 0.8F}},
    {.icon = "swap",
     .spot = {bottom_right, 2.9F, 2.1F, 0.7F},
     .button = SDL_GAMEPAD_BUTTON_NORTH,
     .need = Need::kOneGun},
    {.icon = "grenade",
     .spot = {bottom_right, 2.4F, 3.0F, 0.75F},
     .button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
     .simple = touch_ui::Spot{bottom_right, 0.58F, 3.36F, 0.75F}},
    {.icon = "punch",
     .spot = {bottom_right, 1.3F, 3.3F, 0.7F},
     .button = SDL_GAMEPAD_BUTTON_RIGHT_STICK,
     .simple = touch_ui::Spot{bottom_right, 1.55F, 0.85F, 0.8F}}, // where USE is, never both
    {.icon = "power1",
     .spot = {bottom_left, 0.4F, 3.3F, 0.8F},
     .button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
     .simple = touch_ui::Spot{bottom_left, 0.4F, 3.3F, 0.8F}},
    {.icon = "pause",
     .spot = {top_left, 0.2F, 0.2F, 0.55F},
     .button = SDL_GAMEPAD_BUTTON_START,
     .simple = touch_ui::Spot{top_left, 0.2F, 0.2F, 0.55F}},
    {.icon = "bag", .spot = {top_left, 0.95F, 0.2F, 0.55F}, .button = SDL_GAMEPAD_BUTTON_BACK},
    // Menus begin at the top left, right at the edge of a screen that is no wider than they are.
    {.icon = "back",
     .spot = {bottom_left, 0.2F, 0.2F, 0.6F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .key = SDL_SCANCODE_ESCAPE,
     .when = title::Shown::kMenu},
    // The gamepad's own reloads only while there is nothing to use.
    {.icon = nullptr, .spot = {}, .button = SDL_GAMEPAD_BUTTON_INVALID, .key = SDL_SCANCODE_R},
    // Two guns: the large button fires both, those beside it one each, and the one that was there moves out.
    {.icon = "fire",
     .spot = {bottom_right, 1.45F, 1.95F, 1.45F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = true,
     .look = true,
     .need = Need::kTwoGuns},
    {.icon = "fire",
     .spot = {bottom_right, 2.9F, 2.1F, 0.95F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = true,
     .look = true,
     .need = Need::kTwoGunsByHand},
    {.icon = "fire",
     .spot = {bottom_right, 0.3F, 2.9F, 0.95F},
     .button = SDL_GAMEPAD_BUTTON_INVALID,
     .trigger = true,
     .look = true,
     .need = Need::kTwoGunsByHand},
    {.icon = "swap",
     .spot = {bottom_right, 3.9F, 1.6F, 0.7F},
     .button = SDL_GAMEPAD_BUTTON_NORTH,
     .need = Need::kTwoGuns},
});
constexpr touch_ui::Spot kStick{bottom_left, 1.2F, 1.75F, 1.8F};

// The game's own panels, from the middle of the frame in heights of it: it keeps them within 16:9.
constexpr touch_ui::Rect kAmmoPanel{.left = 0.38F, .top = 0.79F, .right = 0.86F, .bottom = 1.0F};
constexpr touch_ui::Rect kMapPanel{.left = 0.53F, .top = 0.03F, .right = 0.83F, .bottom = 0.31F};

bool within(const touch_ui::Rect &rect, touch_ui::Point at) {
  return at.x >= rect.left && at.x < rect.right && at.y >= rect.top && at.y < rect.bottom;
}

touch_ui::Config layout(title::Shown shown, bool simple, bool typing) {
  touch_ui::Config config;
  if (typing) {
    config.look = shown == title::Shown::kPlay;
    return config;
  }
  for (std::uint32_t place = 0; place < kButtons.size(); ++place) {
    const Button &button = kButtons.at(place);
    const bool few = simple && shown == title::Shown::kPlay;
    if (button.icon != nullptr && button.when == shown && (!few || button.simple)) {
      config.controls.push_back({.id = place + 1,
                                 .icon = button.icon,
                                 .actions = action_of(place),
                                 .spot = few ? *button.simple : button.spot,
                                 .look = button.look});
    }
  }
  if (shown == title::Shown::kPlay) {
    config.stick = kStick;
    config.look = true;
  }
  return config;
}

constexpr SDL_KeyboardID kOwnKeyboard = 0xB12; // the keys pressed here

void press_key(int key, bool down) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.which = kOwnKeyboard;
  event.key.scancode = static_cast<SDL_Scancode>(key);
  event.key.key = SDL_GetKeyFromScancode(event.key.scancode, SDL_KMOD_NONE, false);
  event.key.down = down;
  SDL_PushEvent(&event);
}

void pull_trigger(int axis, bool down) {
  control::move_pad_axis({.axis = axis, .value = down ? SDL_JOYSTICK_AXIS_MAX : 0});
}

void move_stick(touch_ui::Point deflection) {
  const auto position = [](float part) {
    return static_cast<int>(std::lround(part * SDL_JOYSTICK_AXIS_MAX));
  };
  control::move_pad_axis({.axis = SDL_GAMEPAD_AXIS_LEFTX, .value = position(deflection.x)});
  control::move_pad_axis({.axis = SDL_GAMEPAD_AXIS_LEFTY, .value = position(deflection.y)});
}

// Whether a stick pushed this far runs: all the way and mostly forward. A run goes on until the thumb clearly eases.
bool runs(touch_ui::Point deflection, bool running) {
  constexpr float kStartReach = 0.95F;
  constexpr float kStartForward = 0.7F;
  constexpr float kStayReach = 0.8F;
  constexpr float kStayForward = 0.45F;
  const float reach = std::hypot(deflection.x, deflection.y);
  return reach >= (running ? kStayReach : kStartReach) && -deflection.y >= (running ? kStayForward : kStartForward);
}

void turn_view(touch_ui::Point drag) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.xrel = drag.x * kMousePerHeight;
  event.motion.yrel = drag.y * kMousePerHeight;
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
  bool take(win32guest::process::Process &process, const SDL_Event &event) override {
    return controls_->take(process.desktop(), event);
  }

private:
  std::shared_ptr<TouchControls> controls_;
};

} // namespace

TouchControls::TouchControls(const config::PlayerSettings &settings)
    : settings_(settings),
      controls_(layout(title::Shown::kNothing, false, false), [this](std::uint32_t action, bool down) {
        touched(action, down);
      }) {
  controls_.set_stick_sink([this](touch_ui::Point deflection) {
    push_stick(deflection);
  });
  controls_.set_look_sink(turn_view);
}

// The game looks at its gamepad once a frame, so a quick tap is let go of only after it has seen it.
void TouchControls::touched(std::uint32_t action, bool down) {
  constexpr auto kShortest = std::chrono::milliseconds(80);
  std::erase_if(late_releases_, [&](const Release &release) {
    return release.action == action;
  });
  const Clock::time_point now = Clock::now();
  Clock::time_point &since = pressed_since_.at(static_cast<std::size_t>(std::countr_zero(action)));
  if (down) {
    since = now;
  } else if (now - since < kShortest) {
    late_releases_.push_back({.action = action, .due = since + kShortest});
    return;
  }
  press(action, down);
}

void TouchControls::release_late(Clock::time_point now) {
  std::erase_if(late_releases_, [&](const Release &release) {
    if (now < release.due) {
      return false;
    }
    press(release.action, false);
    return true;
  });
}

void TouchControls::press(std::uint32_t action, bool down) {
  const auto place = static_cast<std::size_t>(std::countr_zero(action));
  const Button &button = kButtons.at(place);
  if (button.key != SDL_SCANCODE_UNKNOWN) {
    press_key(button.key, down);
  } else if (!button.trigger) {
    control::press_pad_button(button.button, down);
  } else {
    held_ = down ? held_ | action : held_ & ~action;
    pull();
  }
}

// The right trigger fires; the left one aims, or fires the second gun.
void TouchControls::pull() {
  constexpr std::uint32_t kRight = action_of(kFire) | action_of(kFireBoth) | action_of(kFireRight);
  constexpr std::uint32_t kSecond = action_of(kFireBoth) | action_of(kFireLeft);
  firing_ = (held_ & (kRight | kSecond)) != 0;
  const auto set = [](int axis, bool wanted, bool &pulled) {
    if (wanted != pulled) {
      pulled = wanted;
      pull_trigger(axis, wanted);
    }
  };
  set(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, (held_ & kRight) != 0 || auto_firing_, right_pulled_);
  set(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
      (held_ & (kSecond | action_of(kAim))) != 0 || aiming_ || (auto_firing_ && two_guns_),
      left_pulled_);
}

void TouchControls::push_stick(touch_ui::Point deflection) {
  move_stick(deflection);
  running_ = shown_ == title::Shown::kPlay && runs(deflection, running_);
}

// On foot the game is asked for the run itself (title::ways_by_touch); behind the wheel the button is held, for speed.
void TouchControls::keep_running(bool driving) {
  wants_run_ = running_ && !driving && !firing_ && !auto_firing_ && !aiming_;
  if (const bool boost = running_ && driving; boost != boosting_) {
    boosting_ = boost;
    control::press_pad_button(SDL_GAMEPAD_BUTTON_LEFT_STICK, boost);
  }
}

// A weapon that fires once a pull needs the trigger let go in between.
void TouchControls::fire_at_enemies(Clock::time_point now, bool on_enemy) {
  constexpr auto kSure = std::chrono::milliseconds(60); // on the enemy, not just past them
  constexpr auto kPull = std::chrono::milliseconds(200);
  constexpr auto kPeriod = std::chrono::milliseconds(240);
  const bool wanted = on_enemy && !firing_ && settings_.choices().touch_buttons != config::kAllButtons;
  if (!wanted) {
    enemy_since_ = now;
  }
  const auto aimed = now - enemy_since_;
  const bool down = wanted && aimed >= kSure && (aimed - kSure) % kPeriod < kPull;
  if (down != auto_firing_) {
    auto_firing_ = down;
    pull();
  }
}

void TouchControls::play(const win32guest::memory::AddressSpace &memory) {
  const title::Shown shown = title::shown(memory);
  // Behind the wheel the buttons do other things.
  const bool in_play = shown == title::Shown::kPlay;
  const int choice = settings_.choices().touch_buttons;
  const bool driving = in_play && chances_.driving(memory);
  const bool simple = in_play && choice == config::kSimpleTouch && !driving;
  const bool typing = typing_;
  if (shown != shown_ || simple != simple_ || typing != bare_) {
    shown_ = shown;
    simple_ = simple;
    bare_ = typing;
    controls_.set_config(layout(shown, simple, typing));
    tap_.reset();
    view_tap_.reset();
    aiming_ = false;
    pull();
    running_ = false;
    menu_touch_.cancel();
  }
  const Clock::time_point now = Clock::now();
  release_late(now);
  if (const bool two_guns = in_play && !driving && chances_.two_guns(memory); two_guns != two_guns_) {
    two_guns_ = two_guns;
    aiming_ = false;
    pull();
  }
  const bool on_enemy = in_play && crosshair_.on_enemy(memory);
  if (on_enemy) {
    enemy_seen_ = now;
  }
  constexpr auto kEnemyNear = std::chrono::seconds(2);
  const bool use = !simple || chances_.to_use(memory);
  const bool punch = !simple || (!use && now - enemy_seen_ < kEnemyNear);
  const bool skill = !simple || chances_.action_skill(memory);
  const bool by_hand = choice == config::kAllButtons;
  unavailable_ = (skill ? 0 : action_of(kSkill)) | (use ? 0 : action_of(kUse)) | (punch ? 0 : action_of(kPunch));
  for (std::size_t place = 0; place < kButtons.size(); ++place) {
    const Need need = kButtons.at(place).need;
    const bool wanted = need == Need::kAlways || (need == Need::kOneGun && !two_guns_) ||
                        (need == Need::kTwoGuns && two_guns_) ||
                        (need == Need::kTwoGunsByHand && two_guns_ && by_hand) || (need == Need::kDriving && driving);
    unavailable_ |= wanted ? 0 : action_of(place);
  }
  controls_.set_unavailable_actions(unavailable_);
  fire_at_enemies(now, on_enemy);
  keep_running(driving);
  menu_touch_.frame();
}

void TouchControls::draw(IDirect3DDevice9 &device) {
  const std::scoped_lock lock(mutex_);
  if (memory_ != nullptr && touching_) {
    play(*memory_);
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
  if (!painter_ || !painter_->paints(device)) {
    painter_ = std::make_unique<FramePainter>(device);
  }
  if (painter_->begin(*back_buffer)) {
    controls_.present(*painter_); // nothing while they are hidden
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
  // The menus fill the screen's height, so their rows shrink with it: on a phone 4 mm. From this many units of a 160th
  // of an inch on they are left as they are.
  constexpr float kTallEnough = 690.0F;
  constexpr float kMostScale = 1.5F; // more leaves a list too few rows
  if (const float units = down / SDL_GetWindowDisplayScale(window); units > 0) {
    menu_scale_ = std::clamp(kTallEnough / units, 1.0F, kMostScale);
  }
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
    touching_ = false;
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
  touching_ = true;
}

void TouchControls::key_used(const SDL_KeyboardEvent &key) {
  if (key.which != kOwnKeyboard && touching_ && !typing_.exchange(true)) {
    lucent::info(kChannel, "a keyboard takes the place of the buttons");
  }
}

bool TouchControls::take_mouse(const SDL_MouseButtonEvent &button) {
  if (button.button != SDL_BUTTON_LEFT) {
    return false;
  }
  const std::scoped_lock lock(mutex_);
  const std::uint32_t fire = action_of(kFire);
  // A click in a menu may close it before the button is let go.
  if (button.down ? !typing_ || shown_ != title::Shown::kPlay : (held_ & fire) == 0) {
    return false;
  }
  press(fire, button.down);
  return true;
}

bool TouchControls::on_control(touch_ui::Point at) const {
  return std::ranges::any_of(controls_.layout().zones, [&](const touch_ui::Zone &zone) {
    return (zone.actions & unavailable_) == 0 && within(zone.bounds, at);
  });
}

bool TouchControls::take_tap(const SDL_TouchFingerEvent &finger, touch_ui::Point at) {
  constexpr float kStill = 0.03F; // of the height
  constexpr auto kQuick = std::chrono::milliseconds(250);
  constexpr float kSamePlace = 0.25F; // of the height
  const Clock::time_point now = Clock::now();
  const auto height = static_cast<float>(geometry_.output_height);
  if (finger.type == SDL_EVENT_FINGER_DOWN) {
    if (on_control(at) || within(controls_.layout().stick_area, at)) {
      return false;
    }
    const touch_ui::Point place{.x = (at.x - static_cast<float>(geometry_.output_width) / 2) / height,
                                .y = at.y / height};
    const TapPlace on = simple_ && within(kAmmoPanel, place)  ? TapPlace::kAmmo
                        : simple_ && within(kMapPanel, place) ? TapPlace::kMap
                                                              : TapPlace::kView;
    if (on == TapPlace::kView && view_tap_ && now < view_tap_->until &&
        std::hypot(at.x - view_tap_->at.x, at.y - view_tap_->at.y) < kSamePlace * height) {
      view_tap_.reset();
      if (!two_guns_) {
        aiming_ = !aiming_;
        pull();
      }
      return false; // it may go on to turn the view
    }
    tap_ = Tap{.finger = finger.fingerID, .at = at, .since = now, .on = on};
    return on != TapPlace::kView;
  }
  if (!tap_ || tap_->finger != finger.fingerID) {
    return false;
  }
  const Tap tap = *tap_;
  const bool moved = std::hypot(at.x - tap.at.x, at.y - tap.at.y) > kStill * height;
  if (finger.type == SDL_EVENT_FINGER_CANCELED || (moved && tap.on == TapPlace::kView)) {
    tap_.reset(); // on the view it turns it
  } else if (finger.type == SDL_EVENT_FINGER_UP) {
    tap_.reset();
    std::optional<std::size_t> button;
    if (tap.on == TapPlace::kAmmo) {
      button = moved ? kSwap : kReload;
    } else if (tap.on == TapPlace::kMap && !moved) {
      button = kBag;
    } else if (tap.on == TapPlace::kView && now - tap.since < kQuick) {
      view_tap_ = ViewTap{.at = at, .until = now + kQuick};
    }
    if (button) {
      touched(action_of(*button), true);
      touched(action_of(*button), false);
    }
  }
  return tap.on != TapPlace::kView;
}

// The finger's event goes to the control under it, else to what is shown.
void TouchControls::take_finger(const win32guest::user::Desktop &desktop, const SDL_Event &event) {
  const SDL_TouchFingerEvent &finger = event.tfinger;
  if (shown_ == title::Shown::kNothing && event.type != SDL_EVENT_FINGER_MOTION) {
    // Skips the logos.
    control::press_pad_button(SDL_GAMEPAD_BUTTON_SOUTH, event.type == SDL_EVENT_FINGER_DOWN);
  }
  const touch_ui::Point at{.x = finger.x * static_cast<float>(geometry_.output_width),
                           .y = finger.y * static_cast<float>(geometry_.output_height)};
  if (shown_ != title::Shown::kMenu) {
    if (shown_ == title::Shown::kPlay && take_tap(finger, at)) {
      return;
    }
    controls_.handle_event(event);
    return;
  }
  if (event.type == SDL_EVENT_FINGER_DOWN && on_control(at)) {
    controls_.handle_event(event);
    return;
  }
  const win32guest::user::Point cursor = desktop.cursor();
  menu_touch_.take(finger,
                   {.cursor = {.x = static_cast<float>(cursor.x), .y = static_cast<float>(cursor.y)},
                    .size = {.x = static_cast<float>(desktop.width()), .y = static_cast<float>(desktop.height())}});
  if (event.type != SDL_EVENT_FINGER_DOWN) {
    controls_.handle_event(event); // one that landed on the back button
  }
}

bool TouchControls::take(const win32guest::user::Desktop &desktop, const SDL_Event &event) {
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
    take_finger(desktop, event);
    return true;
  }
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP:
    if (event.key.scancode != SDL_SCANCODE_AC_BACK) {
      key_used(event.key);
      return false;
    }
    press_key(SDL_SCANCODE_ESCAPE, event.key.down);
    return true;
  case SDL_EVENT_KEYBOARD_REMOVED:
    typing_ = false;
    return false;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    return take_mouse(event.button);
  case SDL_EVENT_GAMEPAD_ADDED:
    return pad_arrived(event);
  case SDL_EVENT_GAMEPAD_REMOVED:
    pad_left();
    return false;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
  case SDL_EVENT_DID_ENTER_BACKGROUND: {
    const std::scoped_lock lock(mutex_);
    controls_.cancel();
    menu_touch_.cancel();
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
