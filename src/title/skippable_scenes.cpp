#include "title/skippable_scenes.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <SDL3/SDL_events.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
using win32guest::process::Process;

constexpr std::string_view kChannel = "scenes";
constexpr std::uint32_t kCinematicMode = 0x20000;
// A key pressed as the scene takes over was meant for the game.
constexpr float kSettledSeconds = 0.5F;
// One step this long is past any scene's end.
constexpr float kWholeSceneSeconds = 1000;

std::uint32_t word(const AddressSpace &memory, std::uint32_t address) {
  return memory.read32(address).value_or(0);
}

// The scene that holds a player's camera with the controls taken away; 0 for none.
std::uint32_t camera_scene(const AddressSpace &memory, std::uint32_t player) {
  // Null reads as null.
  const auto follow = [&memory](std::uint32_t object, std::uint32_t field) {
    return object == 0 ? 0 : word(memory, object + field);
  };
  if ((follow(player, exe::PlayerController_cinematicFlags) & kCinematicMode) == 0) {
    return 0;
  }
  // The track sits in its group, the group in the scene.
  std::uint32_t object = follow(player, exe::PlayerController_controllingDirTrackInst);
  while (object != 0 && !object_named(memory, word(memory, object + exe::UObject_class), "SeqAct_Interp")) {
    object = word(memory, object + exe::UObject_outer);
  }
  return object;
}

// What the keys ask of the scenes' steps. Both run with the guest lock held.
class Scenes {
public:
  // SeqAct_Interp's step(seconds), __thiscall, once a frame for each scene that plays.
  void step(GuestCall &call, Process &process) {
    if (skip_ != 0 && call.cpu().reg[kX86pEcx] == skip_) {
      skip_ = 0;
      win32guest::services::store32(
          process.memory(), call.cpu().reg[kX86pEsp] + 4, std::bit_cast<std::uint32_t>(kWholeSceneSeconds));
    }
    continue_past_frame_setup(call, process, exe::SeqAct_Interp_Step);
  }

  // True when a scene is on for the key to end, for one of these controllers.
  bool skip(const AddressSpace &memory, std::span<const std::uint32_t> players) {
    std::uint32_t scene = 0;
    for (const std::uint32_t player : players) {
      scene = scene != 0 ? scene : camera_scene(memory, player);
    }
    // A scene that does not end at the first press never takes a second: the pause menu must stay in reach.
    if (scene == 0 || scene == skip_) {
      return false;
    }
    const float position = std::bit_cast<float>(word(memory, scene + exe::SeqAct_Interp_position));
    const float length = std::bit_cast<float>(
        word(memory, word(memory, scene + exe::SeqAct_Interp_interpData) + exe::InterpData_interpLength));
    if (position < kSettledSeconds || position >= length) {
      return false;
    }
    lucent::info(kChannel, "a key ends a scene at {:.1f} of {:.1f} s", position, length);
    skip_ = scene;
    return true;
  }

private:
  std::uint32_t skip_ = 0;
};

class SkipKeys : public win32guest::process::HostEventFilter {
public:
  SkipKeys(std::shared_ptr<Scenes> scenes, const Worlds &worlds, PlayerSeats::PlayerOf player_of)
      : scenes_(std::move(scenes)), worlds_(worlds), player_of_(std::move(player_of)) {}

  bool take(Process &process, const SDL_Event &event) override {
    constexpr std::array kKeys = {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_SPACE};
    constexpr std::array kButtons = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START};
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      return std::ranges::find(kKeys, event.key.scancode) != kKeys.end() &&
             pressed(process, event, keys_, event.key.scancode, event.key.repeat);
    case SDL_EVENT_KEY_UP:
      return keys_.erase(event.key.scancode) != 0;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      return std::ranges::find(kButtons, static_cast<SDL_GamepadButton>(event.gbutton.button)) != kButtons.end() &&
             pressed(process, event, buttons_, event.gbutton.button, false);
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      return buttons_.erase(event.gbutton.button) != 0;
    default:
      return false;
    }
  }

private:
  // Whether the press, or its repeat, is the scene's; its release then is too.
  bool pressed(Process &process, const SDL_Event &event, std::set<int> &taken, int key, bool repeat) {
    if (repeat || taken.contains(key)) {
      return taken.contains(key);
    }
    const AddressSpace &memory = process.memory();
    if (!scenes_->skip(memory, worlds_.beside(memory, player_of_ ? player_of_(memory, event) : 0))) {
      return false;
    }
    taken.insert(key);
    return true;
  }

  std::shared_ptr<Scenes> scenes_;
  const Worlds &worlds_;
  PlayerSeats::PlayerOf player_of_;
  std::set<int> keys_;
  std::set<int> buttons_;
};

} // namespace

SkippableScenes skippable_scenes(const Worlds &worlds, PlayerSeats::PlayerOf player_of) {
  auto scenes = std::make_shared<Scenes>();
  return {.step = {.module = "Borderlands2.exe",
                   .address = exe::SeqAct_Interp_Step,
                   .name = "SeqAct_Interp_Step",
                   .handler =
                       [scenes](GuestCall &call, Process &process) {
                         scenes->step(call, process);
                       },
                   .stdcall_arguments = 1},
          .keys = std::make_unique<SkipKeys>(scenes, worlds, std::move(player_of))};
}

} // namespace bl2::title
