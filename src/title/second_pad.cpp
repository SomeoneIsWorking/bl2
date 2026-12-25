#include "title/second_pad.hpp"

#include "title/engine_objects.hpp"
#include "title/split_screen.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/user/gamepads.hpp"

#include <SDL3/SDL_events.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;
using win32guest::user::Gamepads;
using win32guest::user::PadChange;

constexpr std::uint32_t kFirst = 0; // XInput's users, and the game's controllers
constexpr std::uint32_t kSecond = 1;
constexpr std::chrono::seconds kLetIn{2}; // the game takes a few frames
constexpr int kStickMeant = 16000;        // of 32767

// Gives a gamepad to another of XInput's users. The game notices a new user only every few seconds, so it is told.
bool give(Process &process, std::uint32_t from, std::uint32_t to) {
  if (!process.gamepads().move(from, to)) {
    return false;
  }
  AddressSpace &memory = process.memory();
  if (const std::uint32_t records = load32(memory, exe::g_Gamepads); records != 0) {
    store32(memory, records + (to * exe::GamepadRecord_next) + exe::GamepadRecord_connected, 1);
  }
  return true;
}

// Who plays with what. The host's events and the first player's tick come on the game's own thread.
class Places {
public:
  bool take(Process &process, const SDL_Event &event) {
    keep(process); // the first player does not tick in a pause
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      by_keyboard_ = true;
      return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      by_keyboard_ = by_keyboard_ || event.button.which != SDL_TOUCH_MOUSEID;
      return false;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      if (std::abs(event.gaxis.value) > kStickMeant && process.gamepads().device(kFirst) == event.gaxis.which) {
        by_keyboard_ = false;
      }
      return false;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      if (event.gbutton.button == SDL_GAMEPAD_BUTTON_START && asks_for_place(process, event.gbutton.which)) {
        return true;
      }
      by_keyboard_ = by_keyboard_ && process.gamepads().device(kFirst) != event.gbutton.which;
      return false;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      if (event.gbutton.button != SDL_GAMEPAD_BUTTON_START || asking_ != event.gbutton.which) {
        return false;
      }
      // The game answers a button as it comes up.
      press_accept(process.gamepads(), event.gbutton.which, false);
      asking_.reset();
      asked_ = std::chrono::steady_clock::now();
      return true;
    default:
      return false;
    }
  }

  // Ends the loan of the gamepad when the second player has left or the game did not let them in.
  void keep(Process &process) {
    if (!lent_ || asking_) {
      return;
    }
    Gamepads &pads = process.gamepads();
    if (players_here(process.memory()) > 1) {
      asked_ = {};
      // Unplugged and back, it takes the first free place.
      static_cast<void>(give(process, kFirst, kSecond));
    } else if (const auto pad = pads.state(kSecond);
               (!pad || pad->buttons == 0) && std::chrono::steady_clock::now() - asked_ > kLetIn) {
      static_cast<void>(give(process, kSecond, kFirst));
      lent_ = false;
    }
  }

private:
  static void press_accept(Gamepads &pads, std::uint32_t device, bool down) {
    pads.apply({.kind = PadChange::Kind::Button,
                .device = device,
                .control = SDL_GAMEPAD_BUTTON_SOUTH,
                .value = static_cast<std::int16_t>(down ? 1 : 0)});
  }

  // Start on a gamepad that is not the first player's. The game wants A of it: to the pause menu Start says "go on".
  bool asks_for_place(Process &process, std::uint32_t device) {
    const bool shared = process.gamepads().device(kFirst) == device;
    if (asking_ || (shared && !by_keyboard_) || players_here(process.memory()) != 1 ||
        !offers_second_place(process.memory())) {
      return false;
    }
    if (shared) {
      if (!give(process, kFirst, kSecond)) {
        return false;
      }
      lent_ = true;
    }
    asking_ = device;
    press_accept(process.gamepads(), device, true);
    return true;
  }

  bool by_keyboard_ = true;                     // what the first player used last
  bool lent_ = false;                           // the first player's gamepad is the second's
  std::optional<std::uint32_t> asking_;         // the gamepad whose Start is held down for a place
  std::chrono::steady_clock::time_point asked_; // when it came up
};

class PlaceEvents final : public win32guest::process::HostEventFilter {
public:
  explicit PlaceEvents(std::shared_ptr<Places> places) : places_(std::move(places)) {}
  bool take(Process &process, const SDL_Event &event) override {
    return places_->take(process, event);
  }

private:
  std::shared_ptr<Places> places_;
};

} // namespace

SecondPad second_pad() {
  auto places = std::make_shared<Places>();
  return {.events = std::make_unique<PlaceEvents>(places),
          .tick =
              [places](const PlayerTick &tick) {
                places->keep(tick.process);
              },
          .first_player_has_one =
              [](Process &process) {
                return process.gamepads().device(kFirst).has_value();
              }};
}

} // namespace bl2::title
