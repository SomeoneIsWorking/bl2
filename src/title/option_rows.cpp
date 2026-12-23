#include "title/option_rows.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

// The rows' numbers: no profile setting's, and below the system options' 1000.
constexpr std::uint32_t kScopeSensitivity = 900;
constexpr std::uint32_t kClaptrap = 901;
// The game's rows that ours go above: WPS_AutoAim, after SENSITIVITY Y, and the one after the content filter.
constexpr std::uint32_t kAimAssist = 113;
constexpr std::uint32_t kGunzerkingAutoSwitch = 159;

constexpr std::string_view kScopeCaption = "SCOPE SENSITIVITY";
constexpr std::string_view kScopeDescription =
    "How fast the right stick turns while you look down a scope. At 5 it keeps up with your normal aim.";

constexpr std::string_view kClaptrapCaption = "I DON'T THINK CLAPTRAP IS FUNNY";
constexpr std::string_view kClaptrapDescription =
    "Claptrap keeps it to himself: his lines end at once, and he goes twice as fast when you have to follow him.";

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

// Where a row goes: the page, and the list that shows it.
struct Place {
  std::uint32_t page;
  std::uint32_t list;
};

class Rows {
public:
  Rows(config::PlayerSettings &settings, OptionRowChoice shown) : settings_(settings), shown_(shown) {}

  // execGetProfileSettingValueId(script frame, result), __thiscall: a page asks for a setting's value as it adds that
  // setting's row, so a row of ours goes in just before.
  void value_asked(GuestCall &call, Process &process) {
    const win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t frame = call.arg(0);
    // AddProfileSettingListItem(the list, the setting, ...)
    if (object_named(memory, load32(memory, frame + exe::ScriptFrame_function), "AddProfileSettingListItem")) {
      const std::uint32_t locals = load32(memory, frame + exe::ScriptFrame_locals);
      const std::uint32_t list = load32(memory, locals);
      const std::uint32_t setting = load32(memory, locals + 4);
      const std::uint32_t page = load32(memory, frame + exe::ScriptFrame_object);
      const auto on_page = [&](std::string_view name) {
        return object_named(memory, load32(memory, page + exe::UObject_class), name);
      };
      if (shown_.scope_sensitivity && setting == kAimAssist &&
          on_page("WillowScrollingListDataProviderGamepadOptions")) {
        add_scope_slider(process, call.thread_id(), {.page = page, .list = list});
      } else if (shown_.claptrap && setting == kGunzerkingAutoSwitch &&
                 on_page("WillowScrollingListDataProviderGameOptions")) {
        add_claptrap_spinner(process, call.thread_id(), {.page = page, .list = list});
        spinner_changed_ = find_function(memory, list, "OnSpinnerValueChange");
      }
    }
    continue_past_frame_setup(call, process, exe::PlayerStorage_execGetProfileSettingValueId);
  }

  // The list's OnSpinnerValueChange(the row's place, the choice's place, its text): the page drops a change to a row
  // that is no setting of the game's.
  void script_event(GuestCall &call, Process &process) {
    if (spinner_changed_ == 0 || call.arg(0) != spinner_changed_) {
      return;
    }
    const win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t parameters = call.arg(1);
    const std::uint32_t place = load32(memory, parameters);
    const std::uint32_t rows = call.cpu().reg[kX86pEcx] + exe::WillowScrollingList_indexToEventId;
    if (place < load32(memory, rows + 4) && load32(memory, load32(memory, rows) + place * 4) == kClaptrap) {
      config::PlayerChoices choices = settings_.choices();
      choices.claptrap_is_not_funny = load32(memory, parameters + 4) != 0;
      settings_.choose(choices);
    }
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

  // AddDescription(row, text)
  static void describe(Process &process,
                       std::uint32_t thread_id,
                       std::uint32_t page,
                       ParameterBlock &block,
                       std::uint32_t row,
                       std::string_view text) {
    std::vector<std::uint32_t> description = {row};
    block.add(description, text);
    run(process, thread_id, page, "AddDescription", block.put(description));
  }

  void add_scope_slider(Process &process, std::uint32_t thread_id, const Place &place) const {
    ParameterBlock block(process);
    // AddSliderListItem(row, caption, disabled, value, least, most, step)
    std::vector<std::uint32_t> slider = {kScopeSensitivity};
    block.add(slider, kScopeCaption);
    slider.push_back(0);
    for (const int number : {settings_.choices().scope_sensitivity, kLeast, kMost, 1}) {
      slider.push_back(std::bit_cast<std::uint32_t>(static_cast<float>(number)));
    }
    run(process, thread_id, place.list, "AddSliderListItem", block.put(slider));
    describe(process, thread_id, place.page, block, kScopeSensitivity, kScopeDescription);
  }

  void add_claptrap_spinner(Process &process, std::uint32_t thread_id, const Place &place) const {
    ParameterBlock block(process);
    std::vector<std::uint32_t> choices;
    block.add(choices, "Off");
    block.add(choices, "On");
    // AddSpinnerListItem(row, caption, disabled, choice, choices)
    std::vector<std::uint32_t> spinner = {kClaptrap};
    block.add(spinner, kClaptrapCaption);
    spinner.insert(spinner.end(), {0, settings_.choices().claptrap_is_not_funny ? 1U : 0U, block.put(choices), 2, 2});
    run(process, thread_id, place.list, "AddSpinnerListItem", block.put(spinner));
    describe(process, thread_id, place.page, block, kClaptrap, kClaptrapDescription);
  }

  config::PlayerSettings &settings_;
  OptionRowChoice shown_;
  std::uint32_t spinner_changed_ = 0; // known once our spinner is on a page
};

} // namespace

OptionRows option_rows(config::PlayerSettings &settings, OptionRowChoice shown) {
  auto rows = std::make_shared<Rows>(settings, shown);
  const auto entry = [&rows](std::uint32_t address, std::string name, void (Rows::*handler)(GuestCall &, Process &)) {
    return win32guest::process::GuestOverride{.module = "Borderlands2.exe",
                                              .address = address,
                                              .name = std::move(name),
                                              .handler =
                                                  [rows, handler](GuestCall &call, Process &process) {
                                                    ((*rows).*handler)(call, process);
                                                  },
                                              .stdcall_arguments = 2};
  };
  return {.overrides = {entry(exe::PlayerStorage_execGetProfileSettingValueId,
                              "PlayerStorage_execGetProfileSettingValueId",
                              &Rows::value_asked),
                        entry(exe::PlayerStorage_SetProfileSettingValueInt,
                              "PlayerStorage_SetProfileSettingValueInt",
                              &Rows::value_set)},
          .listener = [rows](GuestCall &call, Process &process) {
            rows->script_event(call, process);
          }};
}

} // namespace bl2::title
