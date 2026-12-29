#pragma once

#include "config/player_settings.hpp"
#include "title/play_state.hpp"
#include "touch/frame_painter.hpp"
#include "touch/menu_touch.hpp"

#include "win32guest/d3d9/frame_overlay.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/host_event_filter.hpp"
#include "win32guest/user/desktop.hpp"

#include <SDL3/SDL_events.h>
#include <touch_ui/touch_ui.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace bl2::touch {

// The game on a touch screen: a stick and buttons drawn over its frames, which it knows as a gamepad, and a drag
// anywhere else turns the view as the mouse does. Menus have
// buttons of their own. While a gamepad of the player's is plugged in they step aside; once the player uses a keyboard
// the stick and the buttons go, and drags still turn the view (plan 0050).
class TouchControls final : public win32guest::d3d9::FrameOverlay {
public:
  explicit TouchControls(const config::PlayerSettings &settings);

  // The game's memory, which tells what is shown; set before the game runs.
  void watch(const win32guest::memory::AddressSpace &memory) {
    memory_ = &memory;
  }
  // Whether the player plays by touch: no gamepad but ours is connected. Any thread may ask.
  [[nodiscard]] bool touching() const {
    return touching_;
  }

  // Whether they do so with a keyboard, attached since. Any thread may ask.
  [[nodiscard]] bool typing() const {
    return typing_;
  }

  // Whether the player is to run: the stick is pushed all the way forward and they neither shoot nor aim. Any thread
  // may ask.
  [[nodiscard]] bool wants_run() const {
    return wants_run_;
  }

  // How much larger the game's menus are to be to suit fingers on this screen, from 1. Any thread may ask.
  [[nodiscard]] float menu_scale() const {
    return menu_scale_;
  }

  // From the game's drawing thread.
  void draw(IDirect3DDevice9 &device) override;
  void device_resets() override;

  // On the main thread; true when the event is not for the game.
  bool take(const win32guest::user::Desktop &desktop, const SDL_Event &event);

private:
  using Clock = std::chrono::steady_clock;

  void take_finger(const win32guest::user::Desktop &desktop, const SDL_Event &event);
  // A control's touch and its release.
  void touched(std::uint32_t action, bool down);
  void release_late(Clock::time_point now);
  void press(std::uint32_t action, bool down);
  // Puts the triggers where all that holds them wants them.
  void pull();
  // What the controls do of themselves, before each frame.
  void play(const win32guest::memory::AddressSpace &memory);
  void keep_running(bool driving);
  void fire_at_enemies(Clock::time_point now, bool on_enemy);
  // Whether a finger at `at`, in output pixels, is on a control that is shown.
  [[nodiscard]] bool on_control(touch_ui::Point at) const;
  // Two taps on the view hold aiming or end it; with few buttons the game's own panels are touched too. True when the
  // finger is not to turn the view.
  bool take_tap(const SDL_TouchFingerEvent &finger, touch_ui::Point at);
  // The game's stick; pushed all the way forward it also runs.
  void push_stick(touch_ui::Point deflection);
  // The part of a window clear of cutouts and rounded corners, as fractions of it, and how large it is to the eye.
  void measure(SDL_Window *window);
  // True when the event is held back until our own pad has left the first place to it.
  bool pad_arrived(const SDL_Event &event);
  void pad_left();
  void key_used(const SDL_KeyboardEvent &key);
  // A mouse's button fires whatever key the game has for it. True when the event is not for the game.
  bool take_mouse(const SDL_MouseButtonEvent &button);

  const config::PlayerSettings &settings_;
  const win32guest::memory::AddressSpace *memory_ = nullptr;
  std::atomic<bool> touching_ = false;
  std::atomic<bool> typing_ = false;
  std::atomic<bool> wants_run_ = false;
  std::atomic<float> menu_scale_ = 1.0F;

  std::mutex mutex_; // the two threads share all below
  touch_ui::Controls controls_;
  MenuTouch menu_touch_;
  std::unique_ptr<FramePainter> painter_;
  touch_ui::Rect safe_{.left = 0, .top = 0, .right = 1, .bottom = 1};
  touch_ui::Geometry geometry_;
  title::Shown shown_ = title::Shown::kNothing;
  bool simple_ = false; // few buttons, and taps do the rest
  bool bare_ = false;   // laid out for a keyboard, without any
  std::uint32_t unavailable_ = 0;
  title::Crosshair crosshair_;
  title::Chances chances_;
  enum class TapPlace : std::uint8_t { kView, kAmmo, kMap };
  struct Tap {
    SDL_FingerID finger = 0;
    touch_ui::Point at;
    Clock::time_point since;
    TapPlace on = TapPlace::kView;
  };
  std::optional<Tap> tap_;
  // The last tap on the view; a second one soon after it aims.
  struct ViewTap {
    touch_ui::Point at;
    Clock::time_point until;
  };
  std::optional<ViewTap> view_tap_;
  struct Release {
    std::uint32_t action = 0;
    Clock::time_point due;
  };
  std::vector<Release> late_releases_;
  std::array<Clock::time_point, 32> pressed_since_; // by the action's bit
  bool firing_ = false;                             // by a finger, as is the next
  bool aiming_ = false;                             // held by two taps
  std::uint32_t held_ = 0;                          // the actions under a finger that pull triggers
  bool right_pulled_ = false;
  bool left_pulled_ = false;
  bool two_guns_ = false;
  bool auto_firing_ = false;
  bool running_ = false;  // the stick asks for it
  bool boosting_ = false; // the button is held for it
  Clock::time_point enemy_since_;
  Clock::time_point enemy_seen_;
  bool started_ = false; // main thread only, as is the next
  bool own_pad_ = false;
};

// The filter that hands host events to `controls`.
std::unique_ptr<win32guest::process::HostEventFilter> events_for(std::shared_ptr<TouchControls> controls);

} // namespace bl2::touch
