#pragma once

#include "touch/frame_painter.hpp"

#include "win32guest/d3d9/frame_overlay.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <touch_ui/touch_ui.h>

#include <functional>
#include <memory>
#include <mutex>
#include <utility>

namespace bl2::touch {

// The game on a touch screen: a stick and buttons drawn over its frames, which it knows as a gamepad, and a drag
// anywhere else turns the view as the mouse does. Menus have
// buttons of their own. While a gamepad of the player's is plugged in they step aside.
class TouchControls final : public win32guest::d3d9::FrameOverlay {
public:
  TouchControls();

  // Asked before each frame, on the thread that draws it, whether a menu is open; set before the game runs.
  void watch_menus(std::function<bool()> in_menu) {
    in_menu_ = std::move(in_menu);
  }

  // From the game's drawing thread.
  void draw(IDirect3DDevice9 &device) override;
  void device_resets() override;

  // On the main thread; true when the event is not for the game.
  bool take(const SDL_Event &event);

private:
  // The part of a window clear of cutouts and rounded corners, as fractions of it.
  void measure(SDL_Window *window);
  // True when the event is held back until our own pad has left the first place to it.
  bool pad_arrived(const SDL_Event &event);
  void pad_left();

  std::mutex mutex_; // the two threads share all below
  touch_ui::Controls controls_;
  std::unique_ptr<FramePainter> painter_;
  touch_ui::Rect safe_{.left = 0, .top = 0, .right = 1, .bottom = 1};
  touch_ui::Geometry geometry_;
  std::function<bool()> in_menu_;
  bool menu_ = true;
  bool started_ = false; // main thread only, as is the next
  bool own_pad_ = false;
};

// The filter that hands host events to `controls`.
std::unique_ptr<win32guest::process::HostEventFilter> events_for(std::shared_ptr<TouchControls> controls);

} // namespace bl2::touch
