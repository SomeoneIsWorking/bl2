#include "title/player_seats.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/play_state.hpp"
#include "title/question.hpp"
#include "title/script_call.hpp"
#include "title/split_screen.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/user/gamepads.hpp"

#include "cpu.h"

#include <lucent/player_devices.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using lucent::player_devices::Kind;
using lucent::player_devices::Seats;
using lucent::player_devices::Start;
using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;
using win32guest::user::Gamepads;

constexpr std::uint32_t kFirst = 0; // the players, the game's controllers and XInput's users have the same numbers
constexpr std::uint32_t kSecond = 1;
constexpr std::uint32_t kUsers = 4;
constexpr int kStickMeant = 16000; // of 32767
constexpr std::string_view kKeyboard = "keyboard";

// The arguments of the two methods the game's window hands input to: (viewport, controller, key's name, ..., whether a
// gamepad's).
constexpr unsigned kController = 1;
constexpr unsigned kByGamepad = 6;

// The same for a gamepad in every run, as far as it tells who it is; a second one of a kind is told apart by `taken`.
std::string gamepad_id(SDL_JoystickID device, const std::map<SDL_JoystickID, std::string> &taken) {
  std::array<char, 33> guid{};
  SDL_GUIDToString(SDL_GetJoystickGUIDForID(device), guid.data(), static_cast<int>(guid.size()));
  SDL_Gamepad *const pad = SDL_GetGamepadFromID(device);
  const char *const serial = pad == nullptr ? nullptr : SDL_GetGamepadSerial(pad);
  const std::string id = std::format("{}{}", guid.data(), serial == nullptr ? "" : serial);
  std::string unique = id;
  for (int i = 2; std::ranges::any_of(taken,
                                      [&](const auto &other) {
                                        return other.second == unique;
                                      });
       ++i) {
    unique = std::format("{}#{}", id, i);
  }
  return unique;
}

std::string upper(std::string_view text) {
  std::string result(text);
  std::ranges::transform(result, result.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return result;
}

// Whether the options are open over the main or the pause menu.
bool options_open(const AddressSpace &memory, std::uint32_t menu) {
  const std::uint32_t movie = find_field(memory, menu, "OptionsMovie");
  return movie != 0 && load32(memory, menu + load32(memory, movie + exe::UProperty_offset)) != 0;
}

class Places final : public DeviceRows {
public:
  Places() {
    keyboard_arrives();
  }

  // The gamepads go by who they are; those plugged in are met again at the next frame.
  void save(win32guest::state::Writer &out) const {
    const std::vector<lucent::player_devices::Place> places = seats_.places();
    out.value(static_cast<std::uint32_t>(places.size()));
    for (const lucent::player_devices::Place &place : places) {
      out.text(place.id);
      out.value(place.kind);
      out.value(static_cast<std::uint32_t>(place.player));
    }
    out.value(static_cast<std::uint32_t>(shown_.size()));
    for (const std::string &id : shown_) {
      out.text(id);
    }
    out.text(asking_.value_or(""));
    for (const bool flag : {joins_, joining_, after_page_, was_here_}) {
      out.value(flag);
    }
    out.value(question_);
  }
  void load(win32guest::state::Reader &in) {
    std::vector<lucent::player_devices::Place> places(in.value<std::uint32_t>());
    for (lucent::player_devices::Place &place : places) {
      place.id = in.text();
      place.kind = in.value<Kind>();
      place.player = in.value<std::uint32_t>();
    }
    seats_ = Seats(2);
    seats_.restore(places);
    keyboard_arrives();
    shown_.resize(in.value<std::uint32_t>());
    for (std::string &id : shown_) {
      id = in.text();
    }
    const std::string asking = in.text();
    asking_ = asking.empty() ? std::nullopt : std::optional(asking);
    for (bool *const flag : {&joins_, &joining_, &after_page_, &was_here_}) {
      *flag = in.value<bool>();
    }
    question_ = in.value<Question>();
    back_ = true;
  }

  // An event of the host's, before the game hears of it. True: it does not.
  bool take(Process &process, const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      seats_.used(kKeyboard);
      return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      if (event.button.which != SDL_TOUCH_MOUSEID) {
        seats_.used(kKeyboard);
      }
      return false;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      if (std::abs(event.gaxis.value) > kStickMeant) {
        seats_.used(id_of(event.gaxis.which));
      }
      return false;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      return pressed(process, event.gbutton);
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      if (held_ == event.gbutton.which && (event.gbutton.button == held_button_)) {
        held_.reset();
        return true;
      }
      return false;
    default:
      return false;
    }
  }

  // Once a frame on the game's own thread, in menus too, before it reads the gamepads.
  void frame(Process &process, std::uint32_t thread_id) {
    meet_gamepads(process.gamepads());
    if (std::exchange(back_, false) && was_here_ && !seats_.device_of(kSecond)) {
      without_ = kSecond; // theirs is not plugged in any more
    }
    answer(process, thread_id);
    let_second_in(process, thread_id);
    sit(process);
    if (const auto place = std::exchange(refill_, std::nullopt)) {
      run_script(process, thread_id, place->list, "Refresh", 0);
      ParameterBlock block(process);
      run_script(
          process, thread_id, place->list, "SetSelectedIndex", block.put(std::array<std::uint32_t, 2>{place->row}));
      // Filling cleared the text under the list, which only a move to another row would bring back.
      run_script(process,
                 thread_id,
                 place->page,
                 "HandleSelectionChange",
                 block.put(std::array<std::uint32_t, 3>{place->event, place->list}));
    }
    if (const auto player = std::exchange(without_, std::nullopt)) {
      const std::uint32_t controller = player_controller(process.memory(), static_cast<std::uint32_t>(*player));
      if (controller != 0 && shown(process.memory()) == Shown::kPlay) {
        run_script(process, thread_id, controller, "ShowPauseMenu", 0);
      }
    }
  }

  // Whom the keyboard's and the mouse's input is for. The main and the pause menu, which stay open under their pages,
  // span the screen: whoever has the keyboard uses them as the first player, unless the page is the second's own.
  [[nodiscard]] std::uint32_t keyboard_user(const AddressSpace &memory) const {
    if (seats_.player_of(kKeyboard) != kSecond || players_here(memory) < 2) {
      return kFirst;
    }
    return menu_with_second_place(memory) != 0 && !has_menu(memory, kSecond) ? kFirst : kSecond;
  }

  [[nodiscard]] std::uint32_t player_of(const AddressSpace &memory, const SDL_Event &event) const {
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.type != SDL_EVENT_GAMEPAD_BUTTON_UP) {
      return keyboard_user(memory);
    }
    return static_cast<std::uint32_t>(seats_.player_of(id_of(event.gbutton.which)).value_or(kFirst));
  }

  // Whether a player's prompts name a gamepad's buttons; nullopt where the game's own rule does.
  [[nodiscard]] std::optional<bool> by_gamepad(const AddressSpace &memory, std::uint32_t player) const {
    if (players_here(memory) < 2) {
      return seats_.device_of(player, Kind::gamepad) ? std::nullopt : std::optional(false);
    }
    const auto device = seats_.device_of(player);
    return device && device->kind == Kind::gamepad;
  }

  std::vector<Row> rows() override {
    std::vector<Row> shown;
    shown_.clear();
    for (const Seats::Seated &seated : seats_.devices()) {
      if (!seated.connected) {
        continue;
      }
      shown_.push_back(seated.device.id);
      const User user = !seated.player ? User::Nobody : *seated.player == kFirst ? User::First : User::Second;
      shown.push_back({.caption = caption(seated.device.id), .user = user});
    }
    return shown;
  }

  void choose(std::size_t device, User user, const Place &place) override {
    if (device >= shown_.size()) {
      return;
    }
    const std::vector<std::string> before = users();
    const std::optional<std::size_t> player =
        user == User::Nobody ? std::nullopt : std::optional<std::size_t>(user == User::First ? kFirst : kSecond);
    const std::string &id = shown_[device];
    const bool moved = seats_.assign(id, player);
    if (moved && player == kSecond) {
      joining_ = true;
      after_page_ = true;
    }
    // The page shows the change; it is wrong when this one may not move or another one had to.
    std::vector<std::string> after = users();
    after[device] = moved ? before[device] : std::string();
    if (after != before && place.list != 0) {
      refill_ = place;
    }
  }

private:
  void keyboard_arrives() {
    seats_.arrived({.id = std::string(kKeyboard), .kind = Kind::keyboard});
    seats_.assign_on_arrival(kKeyboard, kFirst);
  }

  // The player of each of the page's rows, as text to compare.
  [[nodiscard]] std::vector<std::string> users() const {
    std::vector<std::string> all;
    for (const std::string &id : shown_) {
      const auto player = seats_.player_of(id);
      all.push_back(player ? std::to_string(*player) : "-");
    }
    return all;
  }

  [[nodiscard]] std::string_view id_of(SDL_JoystickID device) const {
    const auto found = gamepads_.find(device);
    return found == gamepads_.end() ? std::string_view() : found->second;
  }

  [[nodiscard]] std::string caption(std::string_view id) const {
    if (id == kKeyboard) {
      return "KEYBOARD AND MOUSE";
    }
    const auto device = std::ranges::find(gamepads_, id, &std::pair<const SDL_JoystickID, std::string>::second);
    const char *const name = device == gamepads_.end() ? nullptr : SDL_GetGamepadNameForID(device->first);
    return name == nullptr ? "CONTROLLER" : upper(name);
  }

  // Start, or A of a gamepad that plays for nobody: to join or to go on?
  bool pressed(Process &process, const SDL_GamepadButtonEvent &event) {
    const std::string id(id_of(event.which));
    const bool free = !seats_.player_of(id);
    const bool asks = event.button == SDL_GAMEPAD_BUTTON_START || (event.button == SDL_GAMEPAD_BUTTON_SOUTH && free);
    const std::uint32_t here = players_here(process.memory());
    const Start start = asks && here == 1 ? seats_.start(id, 1U << kFirst) : Start::own;
    if (id.empty() || start == Start::own || question_.open() || menu_with_second_place(process.memory()) == 0) {
      seats_.used(id);
      return false;
    }
    asking_ = id;
    joins_ = start == Start::join;
    held_ = event.which;
    held_button_ = event.button;
    return true;
  }

  void meet_gamepads(const Gamepads &pads) {
    std::map<SDL_JoystickID, std::string> here;
    for (std::uint32_t user = 0; user < kUsers; ++user) {
      if (const auto device = pads.device(user)) {
        const auto known = gamepads_.find(*device);
        here.emplace(*device, known == gamepads_.end() ? std::string() : known->second);
      }
    }
    for (const auto &[device, id] : gamepads_) {
      if (!here.contains(device)) {
        if (const auto player = seats_.left(id)) {
          without_ = player;
        }
      }
    }
    for (auto &[device, id] : here) {
      if (id.empty()) {
        id = gamepad_id(device, here);
        seats_.arrived({.id = id});
        seats_.assign_on_arrival(id, kFirst);
      }
    }
    gamepads_ = std::move(here);
  }

  void answer(Process &process, std::uint32_t thread_id) {
    if (!asking_) {
      return;
    }
    if (!joins_ && !question_.open()) {
      question_.ask(process,
                    thread_id,
                    {.title = "WHO PLAYS WITH THIS CONTROLLER?",
                     .text = "This can be changed at any time in the options, under Controller.",
                     .yes = "JOIN AS PLAYER 2",
                     .no = "GO ON AS PLAYER 1",
                     .cancel = "CANCEL"});
      return;
    }
    const Answer given = joins_ ? Answer::Yes : question_.answer(process.memory());
    if (given == Answer::None) {
      return;
    }
    if (given == Answer::Yes) {
      joining_ = seats_.join(*asking_, 1U << kFirst).has_value();
      after_page_ = false;
    } else if (given == Answer::No) {
      static_cast<void>(seats_.go_on(*asking_));
    }
    asking_.reset();
    joins_ = false;
  }

  // The second player joins once there is a device for them and a menu that lets them in.
  void let_second_in(Process &process, std::uint32_t thread_id) {
    const AddressSpace &memory = process.memory();
    const bool seated = seats_.device_of(kSecond).has_value();
    const bool here = players_here(memory) > 1;
    if (here && !was_here_) {
      joining_ = false;
    } else if (!here && was_here_ && seated) { // they left: their device is free again, or the first player's own
      release_second();
    }
    was_here_ = here;
    if (here || !seated) {
      joining_ = false;
      return;
    }
    const std::uint32_t menu = joining_ && !question_.open() ? menu_with_second_place(memory) : 0;
    if (menu == 0 || (after_page_ && options_open(memory, menu))) {
      return;
    }
    joining_ = false;
    ParameterBlock block(process);
    const std::array<std::uint32_t, 1> controller{kSecond};
    run_script(process, thread_id, menu, "HandleSplitscreenJoinAttempt", block.put(controller));
  }

  void release_second() {
    for (const Seats::Seated &seated : seats_.devices()) {
      if (seated.player == kSecond) {
        static_cast<void>(seats_.assign(seated.device.id, std::nullopt));
        // assign_on_arrival leaves alone what was taken from everybody; the first player may want it back.
        if (!seats_.device_of(kFirst, seated.device.kind)) {
          static_cast<void>(seats_.assign(seated.device.id, kFirst));
        }
      }
    }
  }

  // Puts every gamepad where the game looks for its player's.
  void sit(Process &process) {
    Gamepads &pads = process.gamepads();
    for (const std::uint32_t player : {kFirst, kSecond}) {
      const auto device = seats_.device_of(player, Kind::gamepad);
      const std::uint32_t from = device ? user_of(pads, device->id) : kUsers;
      if (from < kUsers && from != player) {
        make_room(process, player);
        give(process, from, player);
      }
      if (!device && pads.device(player)) { // one that plays for nobody
        make_room(process, player);
      }
    }
  }
  [[nodiscard]] std::uint32_t user_of(const Gamepads &pads, std::string_view id) const {
    std::uint32_t user = 0;
    for (; user < kUsers; ++user) {
      if (const auto device = pads.device(user); device && id_of(*device) == id) {
        break;
      }
    }
    return user;
  }
  static void make_room(Process &process, std::uint32_t user) {
    for (std::uint32_t free = kSecond + 1; free < kUsers && process.gamepads().device(user); ++free) {
      give(process, user, free);
    }
  }
  // The game notices a new user only every few seconds, so it is told.
  static void give(Process &process, std::uint32_t from, std::uint32_t to) {
    if (!process.gamepads().move(from, to)) {
      return;
    }
    if (const std::uint32_t records = load32(process.memory(), exe::g_Gamepads); records != 0) {
      store32(process.memory(), records + (to * exe::GamepadRecord_next) + exe::GamepadRecord_connected, 1);
    }
  }

  Seats seats_{2};
  std::map<SDL_JoystickID, std::string> gamepads_; // by the host's number, those plugged in
  std::vector<std::string> shown_;                 // the page's rows
  std::optional<Place> refill_;                    // the page's list, to be filled again
  std::optional<std::size_t> without_;             // a player whose only device was unplugged
  std::optional<std::string> asking_;              // the device whose Start waits for an answer
  bool joins_ = false;                             // which needs no question
  bool joining_ = false;                           // the second player has a device and is not in the game yet
  bool after_page_ = false; // and joins once the options are closed: the row may be on its way to "Nobody"
  bool was_here_ = false;
  bool back_ = false; // from a state, and no frame has run
  Question question_;
  std::optional<SDL_JoystickID> held_; // whose button was taken from the game, and which
  std::uint8_t held_button_ = 0;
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

// (viewport, controller, ...), __thiscall on the game's window: the keyboard and the mouse come as controller 0.
void hand_over(const Places &places, Worlds &worlds, GuestCall &call, Process &process, std::uint32_t function) {
  if (call.arg(kByGamepad) == 0 && call.arg(kController) == kFirst) {
    if (const std::uint32_t user = places.keyboard_user(process.memory()); user != kFirst) {
      store32(process.memory(), call.cpu().reg[kX86pEsp] + 4 + (kController * 4), user);
    }
  }
  if (!worlds.take_input(call, process, function)) {
    continue_past_frame_setup(call, process, function);
  }
}

} // namespace

PlayerSeats player_seats(Worlds &worlds, suspend::KeptState &kept) {
  auto places = std::make_shared<Places>();
  kept.add("seats", places);
  const auto entry = [](std::uint32_t address, const char *name, std::uint8_t arguments, auto handler) {
    return win32guest::process::GuestOverride{.module = "Borderlands2.exe",
                                              .address = address,
                                              .name = name,
                                              .handler = std::move(handler),
                                              .stdcall_arguments = arguments};
  };
  PlayerSeats seats{.events = std::make_unique<PlaceEvents>(places),
                    .overrides = {},
                    .before_frame = {},
                    .rows = places,
                    .player_of = {}};
  seats.player_of = [places](const AddressSpace &memory, const SDL_Event &event) {
    return places->player_of(memory, event);
  };
  seats.overrides = second_player_menu_overrides([places](const AddressSpace &memory, std::uint32_t player) {
    return places->by_gamepad(memory, player);
  });
  seats.before_frame = [places](const Frame &frame) {
    places->frame(frame.process, frame.thread_id);
  };
  seats.overrides.push_back(entry(exe::WillowGameViewportClient_InputKey,
                                  "WillowGameViewportClient_InputKey",
                                  7,
                                  [places, &worlds](GuestCall &call, Process &process) {
                                    hand_over(*places, worlds, call, process, exe::WillowGameViewportClient_InputKey);
                                  }));
  seats.overrides.push_back(entry(exe::WillowGameViewportClient_InputAxis,
                                  "WillowGameViewportClient_InputAxis",
                                  7,
                                  [places, &worlds](GuestCall &call, Process &process) {
                                    hand_over(*places, worlds, call, process, exe::WillowGameViewportClient_InputAxis);
                                  }));
  return seats;
}

} // namespace bl2::title
