#include "title/controller_options.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

// The row's number: no profile setting's, and below the system options' 1000.
constexpr std::uint32_t kScopeSensitivity = 900;
// WPS_AutoAim, the row after SENSITIVITY Y.
constexpr std::uint32_t kAimAssist = 113;
constexpr std::string_view kCaption = "SCOPE SENSITIVITY";
constexpr std::string_view kDescription =
    "How fast the right stick turns while you look down a scope. At 5 it keeps up with your normal aim.";

constexpr int kLeast = 1;
constexpr int kMost = 10;

// Text in guest memory while a script function takes it as a parameter; the function copies what it keeps.
class ParameterBlock {
public:
  explicit ParameterBlock(Process &process) : process_(process), heap_(process.heaps().process_heap()) {}
  ~ParameterBlock() {
    for (const std::uint32_t block : blocks_) {
      static_cast<void>(process_.heaps().free(heap_, block));
    }
  }
  ParameterBlock(const ParameterBlock &) = delete;
  ParameterBlock &operator=(const ParameterBlock &) = delete;
  ParameterBlock(ParameterBlock &&) = delete;
  ParameterBlock &operator=(ParameterBlock &&) = delete;

  // Appends `text` as the engine's string: data, count, room.
  void add(std::vector<std::uint32_t> &words, std::string_view text) {
    words.insert(words.end(), {put(engine_text(text)), engine_text_units(text), engine_text_units(text)});
  }

  std::uint32_t put(std::span<const std::uint32_t> words) {
    const auto block = process_.heaps().allocate(heap_, static_cast<std::uint32_t>(words.size() * 4), false);
    if (!block) {
      throw std::runtime_error("no guest room for a menu row");
    }
    blocks_.push_back(*block);
    for (std::size_t i = 0; i < words.size(); ++i) {
      store32(process_.memory(), *block + static_cast<std::uint32_t>(i * 4), words[i]);
    }
    return *block;
  }

private:
  Process &process_;
  std::uint32_t heap_;
  std::vector<std::uint32_t> blocks_;
};

class ScopeSlider {
public:
  explicit ScopeSlider(config::PlayerSettings &settings) : settings_(settings) {}

  // execGetProfileSettingValueId(script frame, result), __thiscall: the page asks for aim assist's value as it adds
  // that row, so the slider's row goes in first.
  void value_asked(GuestCall &call, Process &process) const {
    const win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t frame = call.arg(0);
    const std::uint32_t locals = load32(memory, frame + exe::ScriptFrame_locals);
    const std::uint32_t page = load32(memory, frame + exe::ScriptFrame_object);
    // AddProfileSettingListItem(the list, the setting, ...)
    if (object_named(memory, load32(memory, frame + exe::ScriptFrame_function), "AddProfileSettingListItem") &&
        load32(memory, locals + 4) == kAimAssist &&
        object_named(
            memory, load32(memory, page + exe::UObject_class), "WillowScrollingListDataProviderGamepadOptions")) {
      add_row(process, call.thread_id(), page, load32(memory, locals));
    }
    continue_past_frame_setup(call, process, exe::PlayerStorage_execGetProfileSettingValueId);
  }

  // SetProfileSettingValueInt(the row, the value), __thiscall: the page hands every slider's change to the profile,
  // which knows no such setting.
  void value_set(GuestCall &call, Process &process) {
    if (call.arg(0) != kScopeSensitivity) {
      continue_past_frame_setup(call, process, exe::PlayerStorage_SetProfileSettingValueInt);
      return;
    }
    config::PlayerChoices choices = settings_.choices();
    choices.scope_sensitivity = std::clamp(static_cast<int>(call.arg(1)), kLeast, kMost);
    settings_.choose(choices);
    call.ret(1);
  }

private:
  static void run(Process &process,
                  std::uint32_t thread_id,
                  std::uint32_t object,
                  std::string_view name,
                  std::uint32_t parameters) {
    const std::uint32_t function = find_function(process.memory(), object, name);
    if (function == 0) {
      throw std::runtime_error("the options page has no " + std::string(name));
    }
    const std::array<std::uint32_t, 3> arguments = {function, parameters, 0};
    static_cast<void>(process.threads().running(thread_id).call_member(exe::UObject_RunFunction, object, arguments));
  }

  void add_row(Process &process, std::uint32_t thread_id, std::uint32_t page, std::uint32_t list) const {
    ParameterBlock block(process);
    // AddSliderListItem(row, caption, disabled, value, least, most, step)
    std::vector<std::uint32_t> slider = {kScopeSensitivity};
    block.add(slider, kCaption);
    slider.push_back(0);
    for (const int number : {settings_.choices().scope_sensitivity, kLeast, kMost, 1}) {
      slider.push_back(std::bit_cast<std::uint32_t>(static_cast<float>(number)));
    }
    run(process, thread_id, list, "AddSliderListItem", block.put(slider));
    // AddDescription(row, text)
    std::vector<std::uint32_t> description = {kScopeSensitivity};
    block.add(description, kDescription);
    run(process, thread_id, page, "AddDescription", block.put(description));
  }

  config::PlayerSettings &settings_;
};

} // namespace

std::vector<win32guest::process::GuestOverride> scope_sensitivity_slider(config::PlayerSettings &settings) {
  auto slider = std::make_shared<ScopeSlider>(settings);
  return {{.module = "Borderlands2.exe",
           .address = exe::PlayerStorage_execGetProfileSettingValueId,
           .name = "PlayerStorage_execGetProfileSettingValueId",
           .handler =
               [slider](GuestCall &call, Process &process) {
                 slider->value_asked(call, process);
               },
           .stdcall_arguments = 2},
          {.module = "Borderlands2.exe",
           .address = exe::PlayerStorage_SetProfileSettingValueInt,
           .name = "PlayerStorage_SetProfileSettingValueInt",
           .handler =
               [slider](GuestCall &call, Process &process) {
                 slider->value_set(call, process);
               },
           .stdcall_arguments = 2}};
}

} // namespace bl2::title
