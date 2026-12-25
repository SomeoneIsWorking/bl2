#include "touch/menu_touch.hpp"

#include <cmath>

namespace bl2::touch {
namespace {

constexpr float kStill = 0.025F;   // of the screen's height: a finger that moved less was a tap
constexpr float kPerNotch = 0.06F; // of the screen's height to a notch of the wheel
constexpr int kFramesToTurn = 2;   // from a gamepad's menu to a mouse's
constexpr int kFramesToPress = 3;  // the menu first sees the mouse over what it will click
constexpr int kFramesToRelease = 2;

} // namespace

void MenuTouch::take(const SDL_TouchFingerEvent &finger, const Desk &desk) {
  const touch_ui::Point screen = desk.size;
  const touch_ui::Point at{.x = finger.x * screen.x, .y = finger.y * screen.y};
  if (finger.type == SDL_EVENT_FINGER_DOWN) {
    if (gesture_ != Gesture::kNone) {
      return;
    }
    if (steps_.empty()) {
      pointer_ = desk.cursor;
    }
    gesture_ = Gesture::kUndecided;
    finger_ = finger.fingerID;
    window_ = finger.windowID;
    start_ = at;
    last_ = at;
    // A menu opened in play is one for a gamepad until the mouse stirs, and forgets what the mouse is over as it turns.
    move({.x = at.x, .y = at.y + 1});
    move(at, kFramesToTurn);
    return;
  }
  if (gesture_ == Gesture::kNone || finger.fingerID != finger_) {
    return;
  }
  if (finger.type == SDL_EVENT_FINGER_MOTION) {
    const float across = std::abs(at.x - start_.x);
    const float down = std::abs(at.y - start_.y);
    if (gesture_ == Gesture::kUndecided && std::hypot(across, down) > kStill * screen.y) {
      gesture_ = down > across ? Gesture::kScroll : Gesture::kDrag;
      if (gesture_ == Gesture::kDrag) {
        press(true);
      }
    }
    if (gesture_ == Gesture::kScroll) {
      scroll((at.y - last_.y) / (kPerNotch * screen.y));
      last_ = at;
    } else if (gesture_ == Gesture::kDrag) {
      move(at);
    }
    return;
  }
  if (gesture_ == Gesture::kDrag) {
    press(false);
  } else if (gesture_ == Gesture::kUndecided && finger.type == SDL_EVENT_FINGER_UP) {
    press(true);
    press(false);
  }
  gesture_ = Gesture::kNone;
}

void MenuTouch::frame() {
  while (!steps_.empty()) {
    Step &next = steps_.front();
    if (next.frames > 0) {
      --next.frames;
      return;
    }
    SDL_PushEvent(&next.event);
    steps_.pop_front();
  }
}

void MenuTouch::cancel() {
  if (gesture_ == Gesture::kDrag) {
    press(false);
  }
  gesture_ = Gesture::kNone;
}

void MenuTouch::move(touch_ui::Point to, int frames) {
  Step step{.frames = frames, .event = {}};
  step.event.type = SDL_EVENT_MOUSE_MOTION;
  step.event.motion.windowID = window_;
  step.event.motion.xrel = std::round(to.x - pointer_.x);
  step.event.motion.yrel = std::round(to.y - pointer_.y);
  pointer_.x += step.event.motion.xrel;
  pointer_.y += step.event.motion.yrel;
  steps_.push_back(step);
}

void MenuTouch::press(bool down) {
  Step step{.frames = down ? kFramesToPress : kFramesToRelease, .event = {}};
  step.event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  step.event.button.windowID = window_;
  step.event.button.button = SDL_BUTTON_LEFT;
  step.event.button.down = down;
  steps_.push_back(step);
}

void MenuTouch::scroll(float notches) {
  Step step{.frames = 0, .event = {}};
  step.event.type = SDL_EVENT_MOUSE_WHEEL;
  step.event.wheel.y = notches;
  steps_.push_back(step);
}

} // namespace bl2::touch
