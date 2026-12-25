#pragma once

#include <SDL3/SDL_events.h>
#include <touch_ui/touch_ui.h>

#include <cstdint>
#include <deque>

namespace bl2::touch {

// A finger as the mouse the game's menus know: a tap clicks, a drag up or down turns the wheel, a drag sideways holds
// the button, which moves a slider. The caller keeps calls from two threads apart.
class MenuTouch {
public:
  // In the game's pixels: where it has its mouse, and its size.
  struct Desk {
    touch_ui::Point cursor;
    touch_ui::Point size;
  };
  // A finger's event; one finger counts at a time.
  void take(const SDL_TouchFingerEvent &finger, const Desk &desk);
  // Before each frame: sends what is due. The game needs a frame or two between a move and a click to see both.
  void frame();
  // Lets go of everything.
  void cancel();

private:
  enum class Gesture : std::uint8_t { kNone, kUndecided, kScroll, kDrag };
  struct Step {
    int frames = 0; // to wait first
    SDL_Event event;
  };
  void move(touch_ui::Point to, int frames = 0);
  void press(bool down);
  void scroll(float notches);

  std::deque<Step> steps_;
  Gesture gesture_ = Gesture::kNone;
  SDL_FingerID finger_ = 0;
  SDL_WindowID window_ = 0;
  touch_ui::Point start_;   // where the finger landed
  touch_ui::Point last_;    // where the finger is, while it scrolls
  touch_ui::Point pointer_; // where the mouse will be after `steps_`
};

} // namespace bl2::touch
