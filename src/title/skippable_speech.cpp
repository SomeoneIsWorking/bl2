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

#include <cstdint>
#include <memory>
#include <span>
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

// GearboxDialogComponent's Tick(seconds), __thiscall, once a frame for every character that can speak.
void tick(GuestCall &call, Process &process, const HeldKeys &held) {
  if (held.cut()) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t speech = load32(memory, call.cpu().reg[kX86pEcx] + exe::GearboxDialogComponent_eventData);
    // The handle's second word is 0 once the sound is over.
    if (speech != 0 && load32(memory, speech + exe::GearboxDialogEventData_talk) != 0 &&
        load32(memory, speech + exe::GearboxDialogEventData_voice + 4) != 0) {
      lucent::info(kChannel, "a line is cut short");
      static_cast<void>(process.threads()
                            .running(call.thread_id())
                            .call_member(exe::AkPlayingHandle_stop,
                                         speech + exe::GearboxDialogEventData_voice,
                                         std::span<const std::uint32_t>{}));
      store32(memory, speech + exe::GearboxDialogEventData_talkEnd, 0);
    }
  }
  continue_past_frame_setup(call, process, exe::GearboxDialogComponent_Tick);
}

class SpeechKeys : public win32guest::process::HostEventFilter {
public:
  explicit SpeechKeys(std::shared_ptr<HeldKeys> held) : held_(std::move(held)) {}

  bool take(Process & /*process*/, const SDL_Event &event) override {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      if (event.key.scancode == SDL_SCANCODE_BACKSPACE) {
        held_->backspace = event.key.down;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
        held_->left_stick = event.gbutton.down;
      } else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) {
        held_->right_stick = event.gbutton.down;
      }
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_GAMEPAD_REMOVED:
      // Their releases may never come.
      *held_ = {};
      break;
    default:
      break;
    }
    return false;
  }

private:
  std::shared_ptr<HeldKeys> held_;
};

} // namespace

SkippableSpeech skippable_speech() {
  auto held = std::make_shared<HeldKeys>();
  return {.tick = {.module = "Borderlands2.exe",
                   .address = exe::GearboxDialogComponent_Tick,
                   .name = "GearboxDialogComponent_Tick",
                   .handler =
                       [held](GuestCall &call, Process &process) {
                         tick(call, process, *held);
                       },
                   .stdcall_arguments = 1},
          .keys = std::make_unique<SpeechKeys>(held)};
}

} // namespace bl2::title
