#include "title/skippable_speech.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <SDL3/SDL_events.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::string_view kChannel = "scenes";

// Written and read with the guest lock held.
struct HeldKeys {
  bool backspace = false;
  bool left_stick = false;
  bool right_stick = false;

  [[nodiscard]] bool cut() const {
    return backspace || (left_stick && right_stick);
  }
};

// Where a kind of speaker keeps its GearboxDialogNameTag.
struct Speaker {
  std::string_view type;
  std::uint32_t name_tag;
};
constexpr std::array kSpeakers = {
    Speaker{"WillowPawn", exe::WillowPawn_currentNameTag},
    Speaker{"WillowDialogEchoActor", exe::WillowDialogEchoActor_nameTag},
    Speaker{"GearboxDialogActor", exe::GearboxDialogActor_currentNameTag},
    Speaker{"WillowInteractiveObject", exe::WillowInteractiveObject_currentNameTag},
};
constexpr std::string_view kPawn = "WillowPawn";
// In each of his name tags: DialogName_Claptrap, DialogName_Claptrap_Echo, DialogName_Aster_Claptrap.
constexpr std::string_view kClaptrap = "Claptrap";
constexpr float kPace = 1;
constexpr float kHurriedPace = 2;

// The kind of speaker `actor` is; null when it is none that has a name.
const Speaker *speaker_of(const win32guest::memory::AddressSpace &memory, std::uint32_t actor) {
  for (std::uint32_t type = load32(memory, actor + exe::UObject_class); type != 0;
       type = load32(memory, type + exe::UStruct_super)) {
    for (const Speaker &speaker : kSpeakers) {
      if (object_named(memory, type, speaker.type)) {
        return &speaker;
      }
    }
  }
  return nullptr;
}

class Speech {
public:
  Speech(const config::PlayerSettings &settings, Worlds &worlds) : settings_(settings), worlds_(worlds) {}

  // GearboxDialogComponent's Tick(seconds), __thiscall, once a frame for every character that can speak.
  void tick(GuestCall &call, Process &process) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t component = call.cpu().reg[kX86pEcx];
    const bool not_funny = settings_.choices().claptrap_is_not_funny;
    // Once he has been hurried, a choice taken back must reach him too.
    hurried_ = hurried_ || not_funny;
    const bool claptrap = hurried_ && hurry_claptrap(memory, component, not_funny);
    const auto cuts = [&](const HeldKeys &keys) {
      return keys.cut() && worlds_.has_turn(memory, static_cast<std::uint32_t>(&keys - held.data()));
    };
    worlds_.speaks({.process = process, .thread_id = call.thread_id()}, component);
    if (claptrap || std::ranges::any_of(held, cuts)) {
      cut_line(call, process, component);
    }
    continue_past_frame_setup(call, process, exe::GearboxDialogComponent_Tick);
  }

  std::array<HeldKeys, 2> held; // by player

private:
  // Claptrap's pace follows the choice; true when he is the one who speaks through `component` and is to be cut short.
  bool hurry_claptrap(win32guest::memory::AddressSpace &memory, std::uint32_t component, bool not_funny) {
    const std::uint32_t actor = load32(memory, component + exe::ActorComponent_owner);
    if (actor == 0) {
      return false;
    }
    const std::uint32_t type = load32(memory, actor + exe::UObject_class);
    const auto [kind, new_kind] = speakers_.try_emplace(load32(memory, type + exe::UObject_name), nullptr);
    if (new_kind) {
      kind->second = speaker_of(memory, actor);
    }
    const Speaker *const speaker = kind->second;
    const std::uint32_t tag = speaker == nullptr ? 0 : load32(memory, actor + speaker->name_tag);
    if (tag == 0) {
      return false;
    }
    const auto [claptrap, new_tag] = claptrap_tags_.try_emplace(load32(memory, tag + exe::UObject_name), false);
    if (new_tag) {
      const std::optional<std::string> name = engine_name(memory, load32(memory, tag + exe::UObject_name));
      claptrap->second = name && name->find(kClaptrap) != std::string::npos;
    }
    if (!claptrap->second) {
      return false;
    }
    if (speaker->type == kPawn) {
      // Only from the game's own pace to ours and back: another value is the game's to keep.
      const std::uint32_t pace = actor + exe::Pawn_movementSpeedModifier;
      if (load32(memory, pace) == std::bit_cast<std::uint32_t>(not_funny ? kPace : kHurriedPace)) {
        store32(memory, pace, std::bit_cast<std::uint32_t>(not_funny ? kHurriedPace : kPace));
      }
    }
    return not_funny;
  }

  static void cut_line(GuestCall &call, Process &process, std::uint32_t component) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t speech = load32(memory, component + exe::GearboxDialogComponent_eventData);
    // The handle's second word is 0 once the sound is over.
    if (speech == 0 || load32(memory, speech + exe::GearboxDialogEventData_talk) == 0 ||
        load32(memory, speech + exe::GearboxDialogEventData_voice + 4) == 0) {
      return;
    }
    lucent::info(kChannel, "a line is cut short");
    static_cast<void>(process.threads()
                          .running(call.thread_id())
                          .call_member(exe::AkPlayingHandle_stop,
                                       speech + exe::GearboxDialogEventData_voice,
                                       std::span<const std::uint32_t>{}));
    store32(memory, speech + exe::GearboxDialogEventData_talkEnd, 0);
  }

  const config::PlayerSettings &settings_;
  Worlds &worlds_;
  bool hurried_ = false;
  // Looked up once each, by the g_Names index of the speaker's class and of the name tag: those last the whole run.
  std::unordered_map<std::uint32_t, const Speaker *> speakers_;
  std::unordered_map<std::uint32_t, bool> claptrap_tags_;
};

class SpeechKeys : public win32guest::process::HostEventFilter {
public:
  SpeechKeys(std::shared_ptr<Speech> speech, PlayerSeats::PlayerOf player_of)
      : speech_(std::move(speech)), player_of_(std::move(player_of)) {}

  bool take(Process &process, const SDL_Event &event) override {
    const auto keys = [&]() -> HeldKeys & {
      const std::uint32_t player = player_of_ ? player_of_(process.memory(), event) : 0;
      return speech_->held[player < speech_->held.size() ? player : 0];
    };
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      if (event.key.scancode == SDL_SCANCODE_BACKSPACE) {
        keys().backspace = event.key.down;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
        keys().left_stick = event.gbutton.down;
      } else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) {
        keys().right_stick = event.gbutton.down;
      }
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_GAMEPAD_REMOVED:
      // Their releases may never come.
      speech_->held = {};
      break;
    default:
      break;
    }
    return false;
  }

private:
  std::shared_ptr<Speech> speech_;
  PlayerSeats::PlayerOf player_of_;
};

} // namespace

SkippableSpeech
skippable_speech(const config::PlayerSettings &settings, Worlds &worlds, PlayerSeats::PlayerOf player_of) {
  auto speech = std::make_shared<Speech>(settings, worlds);
  return {.tick = {.module = "Borderlands2.exe",
                   .address = exe::GearboxDialogComponent_Tick,
                   .name = "GearboxDialogComponent_Tick",
                   .handler =
                       [speech](GuestCall &call, Process &process) {
                         speech->tick(call, process);
                       },
                   .stdcall_arguments = 1},
          .keys = std::make_unique<SpeechKeys>(speech, std::move(player_of))};
}

} // namespace bl2::title
