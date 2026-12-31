#include "title/option_rows.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/script_call.hpp"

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
constexpr std::uint32_t kOutlines = 902;
constexpr std::uint32_t kTouchButtons = 903;
constexpr std::uint32_t kAimHelp = 904;
constexpr std::uint32_t kCoopTravel = 905;
constexpr std::uint32_t kPickups = 906;
constexpr std::uint32_t kDevices = 910; // and one for each more device
// The game's rows that ours go above: WPS_AutoAim, after SENSITIVITY Y, the one after the content filter, and the field
// of view.
constexpr std::uint32_t kAimAssist = 113;
constexpr std::uint32_t kCrouchToggle = 134;
constexpr std::uint32_t kZoomToggle = 135;
constexpr std::uint32_t kGunzerkingAutoSwitch = 159;
constexpr std::uint32_t kUiSway = 163;
// The consoles' SPLITSCREEN ORIENTATION, which the PC's video page leaves out: 0 is horizontal, 1 vertical.
constexpr std::uint32_t kSplitDirection = 147;
constexpr std::string_view kSplitCaption = "$WillowMenu.MenuOptionDisplayNames.SplitDirection";
constexpr std::string_view kSplitDescription = "$WillowMenu.MenuOptionDisplayNames.SplitDirectionDesc";
// The controller page's rows that turn a stick's look, turn, move and strafe around, its first four.
constexpr std::array<std::uint32_t, 4> kGamepadInverts{2, 154, 155, 156};

// AddProfileSettingListItem's script: a jump to its end when the profile lacks the setting, the token and its target.
constexpr std::uint32_t kNoSettingJump = 6;
constexpr std::uint32_t kJumpIfNot = 0x07;
// The controller page's Populate: the row the cursor goes to while buttons are swapped, a byte constant and its token.
constexpr std::uint32_t kSwapCursor = 0x6C1;
constexpr std::uint32_t kByteConstant = 0x2C;
// The video page's Populate: whether PhysX Effects, its one row with that said, asks for a restart.
constexpr std::uint32_t kPhysicsRestart = 0xB3F;
constexpr std::uint32_t kTrue = 0x27;
constexpr std::uint32_t kFalse = 0x28;
// The button preset's row, where the swapping starts, as the game has the page.
constexpr std::uint32_t kPresetRow = 8;

constexpr std::string_view kScopeCaption = "SCOPE SENSITIVITY";
constexpr std::string_view kScopeDescription =
    "How fast the right stick turns while looking down a scope. At 5 it keeps up with normal aim.";

// A slider in whole steps over one of the player's choices.
struct Slider {
  std::uint32_t row;
  std::string_view caption;
  std::string_view description;
  int config::PlayerChoices::*value;
  int least;
  int most;
};
constexpr Slider kScopeSlider{.row = kScopeSensitivity,
                              .caption = kScopeCaption,
                              .description = kScopeDescription,
                              .value = &config::PlayerChoices::scope_sensitivity,
                              .least = 1,
                              .most = 10};
constexpr Slider kOutlinesSlider{.row = kOutlines,
                                 .caption = "OUTLINES",
                                 .description = "How strong the ink lines around things are. At 0 there are none.",
                                 .value = &config::PlayerChoices::outlines,
                                 .least = 0,
                                 .most = config::kOutlinesAsInTheGame};
constexpr std::array kSliders{kScopeSlider, kOutlinesSlider};

// A few named values for one of the player's choices.
struct Spinner {
  std::uint32_t row;
  std::string_view caption;
  std::string_view description;
  std::span<const std::string_view> values;
  int (*value)(const config::PlayerChoices &, bool touch);
  void (*choose)(config::PlayerChoices &, int);
};
constexpr std::array<std::string_view, 2> kOffOn{"Off", "On"};
constexpr Spinner kClaptrapSpinner{
    .row = kClaptrap,
    .caption = "I DON'T THINK CLAPTRAP IS FUNNY",
    .description =
        "Claptrap keeps it to himself: his lines end at once, and he goes twice as fast when he has to be followed.",
    .values = kOffOn,
    .value =
        [](const config::PlayerChoices &choices, bool /*touch*/) {
          return choices.claptrap_is_not_funny ? 1 : 0;
        },
    .choose =
        [](config::PlayerChoices &choices, int value) {
          choices.claptrap_is_not_funny = value != 0;
        }};
constexpr std::array<std::string_view, 3> kTouchValues{"Simple", "All, auto-fire", "All buttons"}; // by their numbers
constexpr Spinner kTouchSpinner{
    .row = kTouchButtons,
    .caption = "TOUCH CONTROLS",
    .description = "Simple: the weapon fires at enemies by itself, and two taps on the view aim. Tap the ammo to "
                   "reload, swipe across it to change weapons, and tap the map for the backpack.",
    .values = kTouchValues,
    .value =
        [](const config::PlayerChoices &choices, bool /*touch*/) {
          return choices.touch_buttons;
        },
    .choose =
        [](config::PlayerChoices &choices, int value) {
          choices.touch_buttons = std::clamp(value, config::kSimpleTouch, config::kAllButtons);
        }};
constexpr Spinner kAimHelpSpinner{
    .row = kAimHelp,
    .caption = "AIM HELP",
    .description = "A shot fired with an enemy at the crosshair goes for the enemy's body. The view does not move, and "
                   "the weapon stays as accurate as it is.",
    .values = kOffOn,
    .value =
        [](const config::PlayerChoices &choices, bool touch) {
          return config::aim_help_on(choices, touch) ? 1 : 0;
        },
    .choose =
        [](config::PlayerChoices &choices, int value) {
          choices.aim_help = value != 0 ? config::kAimHelpOn : config::kAimHelpOff;
        }};
constexpr Spinner kPickupsSpinner{
    .row = kPickups,
    .caption = "AUTOMATIC PICKUP",
    .description = "Ammo, health and money in an opened box are picked up on walking by, as they are off the ground. "
                   "What there is no room for stays, and so does everything else.",
    .values = kOffOn,
    .value =
        [](const config::PlayerChoices &choices, bool touch) {
          return config::pickups_by_themselves_on(choices, touch) ? 1 : 0;
        },
    .choose =
        [](config::PlayerChoices &choices, int value) {
          choices.pickups_by_themselves = value != 0 ? config::kPickupsOn : config::kPickupsOff;
        }};
constexpr std::array<std::string_view, 2> kTravelValues{"Together", "Each their own way"};
constexpr Spinner kCoopTravelSpinner{
    .row = kCoopTravel,
    .caption = "TRAVEL IN CO-OP",
    .description = "Together: a journey takes everyone along. Each their own way: whoever travels goes alone, and the "
                   "others stay where they are.",
    .values = kTravelValues,
    .value =
        [](const config::PlayerChoices &choices, bool /*touch*/) {
          return choices.travel_apart ? 1 : 0;
        },
    .choose =
        [](config::PlayerChoices &choices, int value) {
          choices.travel_apart = value != 0;
        }};
constexpr std::array kSpinners{kClaptrapSpinner, kTouchSpinner, kAimHelpSpinner, kPickupsSpinner, kCoopTravelSpinner};

// The devices' rows and what each is set to, in DeviceRows::User's order.
constexpr std::uint32_t kMostDevices = 5; // the keyboard and four gamepads
constexpr std::array<std::string_view, 3> kUsers{"Player 1", "Player 2", "Nobody"};
constexpr std::string_view kDeviceDescription =
    "Who plays with it. A second player given one joins on return to the main or pause menu.";

// Where a row goes: the page, and the list that shows it.
struct Place {
  std::uint32_t page;
  std::uint32_t list;
};

class Rows {
public:
  Rows(config::PlayerSettings &settings, OptionRowChoice shown, std::shared_ptr<DeviceRows> devices)
      : settings_(settings), shown_(shown), devices_(std::move(devices)) {}

  // execGetProfileSettingValueId(script frame, result), __thiscall: a page asks for a setting's value as it adds that
  // setting's row, so a row of ours goes in just before.
  void value_asked(GuestCall &call, Process &process) {
    const win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t frame = call.arg(0);
    if (object_named(memory, load32(memory, frame + exe::ScriptFrame_function), "SetSplitDirectionFromProfile")) {
      first_player_profile_ = call.cpu().reg[kX86pEcx]; // it asks for theirs alone
      profile_takes_split(process, call.thread_id(), first_player_profile_);
    }
    // AddProfileSettingListItem(the list, the setting, ...)
    if (object_named(memory, load32(memory, frame + exe::ScriptFrame_function), "AddProfileSettingListItem")) {
      const std::uint32_t locals = load32(memory, frame + exe::ScriptFrame_locals);
      const std::uint32_t list = load32(memory, locals);
      const std::uint32_t setting = load32(memory, locals + 4);
      const std::uint32_t page = load32(memory, frame + exe::ScriptFrame_object);
      const auto on_page = [&](std::string_view name) {
        return object_named(memory, load32(memory, page + exe::UObject_class), name);
      };
      if (!shown_.gamepad_inverts && std::ranges::find(kGamepadInverts, setting) != kGamepadInverts.end() &&
          on_page("WillowScrollingListDataProviderGamepadOptions")) {
        leave_out_row(process.memory(), frame);
        call.ret(0);
        return;
      }
      if (!shown_.toggles && (setting == kCrouchToggle || setting == kZoomToggle) &&
          on_page("WillowScrollingListDataProviderGameOptions")) {
        leave_out_row(process.memory(), frame);
        call.ret(0);
        return;
      }
      if (setting == kAimAssist && on_page("WillowScrollingListDataProviderGamepadOptions")) {
        if (shown_.scope_sensitivity) {
          add_slider(process, call.thread_id(), {.page = page, .list = list}, kScopeSlider);
        }
        device_rows_ = add_devices(process, call.thread_id(), {.page = page, .list = list});
        aim_swap_cursor(process.memory(), page);
      } else if (setting == kGunzerkingAutoSwitch && on_page("WillowScrollingListDataProviderGameOptions")) {
        if (shown_.touch_buttons) {
          add_spinner(process, call.thread_id(), {.page = page, .list = list}, kTouchSpinner);
        }
        add_spinner(process, call.thread_id(), {.page = page, .list = list}, kAimHelpSpinner);
        add_spinner(process, call.thread_id(), {.page = page, .list = list}, kPickupsSpinner);
        add_spinner(process, call.thread_id(), {.page = page, .list = list}, kCoopTravelSpinner);
        if (shown_.claptrap) {
          add_spinner(process, call.thread_id(), {.page = page, .list = list}, kClaptrapSpinner);
        }
        spinner_changed_ = find_field(memory, list, "OnSpinnerValueChange");
      } else if (setting == kUiSway && on_page("WillowScrollingListDataProviderVideoOptions")) {
        if (shown_.outlines) {
          add_slider(process, call.thread_id(), {.page = page, .list = list}, kOutlinesSlider);
        }
        add_split_direction(process, call, {.page = page, .list = list});
        physics_without_restart(process.memory(), page);
        spinner_changed_ = find_field(memory, list, "OnSpinnerValueChange");
      }
    }
    continue_past_frame_setup(call, process, exe::PlayerStorage_execGetProfileSettingValueId);
  }

  void save(win32guest::state::Writer &out) const {
    for (const std::uint32_t word : {devices_page_, first_player_profile_, device_rows_, spinner_changed_}) {
      out.value(word);
    }
  }
  void load(win32guest::state::Reader &in) {
    for (std::uint32_t *const word : {&devices_page_, &first_player_profile_, &device_rows_, &spinner_changed_}) {
      *word = in.value<std::uint32_t>();
    }
  }

  // The list's OnSpinnerValueChange(the row's place, the choice's place, its text): the page drops a change to a row
  // that is no setting of the game's, and the split's direction is kept with ours too.
  void script_event(GuestCall &call, Process &process) {
    if (spinner_changed_ == 0 || call.arg(0) != spinner_changed_) {
      return;
    }
    const win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t parameters = call.arg(1);
    const std::uint32_t place = load32(memory, parameters);
    const std::uint32_t rows = call.cpu().reg[kX86pEcx] + exe::WillowScrollingList_indexToEventId;
    if (place >= load32(memory, rows + 4)) {
      return;
    }
    const std::uint32_t row = load32(memory, load32(memory, rows) + place * 4);
    if (row == kSplitDirection) {
      config::PlayerChoices choices = settings_.choices();
      choices.split_side_by_side = load32(memory, parameters + 4) != 0;
      settings_.choose(choices);
      return;
    }
    if (devices_ != nullptr && row >= kDevices && row < kDevices + kMostDevices) {
      const std::uint32_t user = std::min<std::uint32_t>(load32(memory, parameters + 4), kUsers.size() - 1);
      devices_->choose(row - kDevices,
                       static_cast<DeviceRows::User>(user),
                       {.page = devices_page_, .list = call.cpu().reg[kX86pEcx], .row = place, .event = row});
      return;
    }
    const auto *const changed = std::ranges::find(kSpinners, row, &Spinner::row);
    if (changed != kSpinners.end()) {
      config::PlayerChoices choices = settings_.choices();
      changed->choose(choices, static_cast<int>(load32(memory, parameters + 4)));
      settings_.choose(choices);
    }
  }

  // SetProfileSettingValueInt(the row, the value), __thiscall: the page hands every slider's change to the profile,
  // which knows no such setting.
  void value_set(GuestCall &call, Process &process) {
    const auto *const slider = std::ranges::find(kSliders, call.arg(0), &Slider::row);
    if (slider == kSliders.end()) {
      continue_past_frame_setup(call, process, exe::PlayerStorage_SetProfileSettingValueInt);
      return;
    }
    config::PlayerChoices choices = settings_.choices();
    choices.*(slider->value) = std::clamp(static_cast<int>(call.arg(1)), slider->least, slider->most);
    settings_.choose(choices);
    call.ret(1);
  }

private:
  // The row's AddProfileSettingListItem, running in `frame`, goes to its end.
  static void leave_out_row(win32guest::memory::AddressSpace &memory, std::uint32_t frame) {
    const std::uint32_t script =
        load32(memory, load32(memory, frame + exe::ScriptFrame_function) + exe::UStruct_script);
    const std::uint32_t jump = load32(memory, script + kNoSettingJump);
    if ((jump & 0xFFU) != kJumpIfNot) {
      throw std::runtime_error("AddProfileSettingListItem does not start as known");
    }
    store32(memory, frame + exe::ScriptFrame_code, script + (jump >> 8U & 0xFFFFU));
  }

  // `profile` says 0 for a player who never saw the setting, so the choice is ours and the profile follows it.
  void profile_takes_split(Process &process, std::uint32_t thread_id, std::uint32_t profile) const {
    const std::array<std::uint32_t, 2> arguments = {kSplitDirection, settings_.choices().split_side_by_side ? 1U : 0U};
    static_cast<void>(process.threads().running(thread_id).call_member(
        exe::PlayerStorage_SetProfileSettingValueId, profile, arguments));
  }

  // AddProfileSettingListItem(list, setting, caption, description, disabled): the game's own row, as on the consoles.
  // Its choice is the first player's; `call` is on the profile of whoever looks at the page.
  void add_split_direction(Process &process, GuestCall &call, const Place &place) const {
    const std::uint32_t profile = call.cpu().reg[kX86pEcx];
    profile_takes_split(process, call.thread_id(), profile);
    const bool first = profile == first_player_profile_;
    ParameterBlock block(process);
    std::vector<std::uint32_t> row = {place.list, kSplitDirection};
    block.add(row, kSplitCaption);
    block.add(row, kSplitDescription);
    row.push_back(first ? 0 : 1);
    run_script(process, call.thread_id(), place.page, "AddProfileSettingListItem", block.put(row));
  }

  // The game sends it to a fixed row, and we changed how many come before the presets.
  void aim_swap_cursor(win32guest::memory::AddressSpace &memory, std::uint32_t page) const {
    const std::uint32_t place =
        load32(memory, find_field(memory, page, "Populate") + exe::UStruct_script) + kSwapCursor;
    const std::uint32_t code = load32(memory, place);
    if ((code & 0xFFU) != kByteConstant) {
      throw std::runtime_error("the controller page's Populate is not as known");
    }
    const std::uint32_t row = kPresetRow + device_rows_ + (shown_.scope_sensitivity ? 1U : 0U) -
                              (shown_.gamepad_inverts ? 0U : static_cast<std::uint32_t>(kGamepadInverts.size()));
    store32(memory, place, (code & 0xFFFF00FFU) | row << 8U);
  }

  // PhysX Effects comes after our rows on the page and takes effect as it is changed (physics_level_follows).
  static void physics_without_restart(win32guest::memory::AddressSpace &memory, std::uint32_t page) {
    const std::uint32_t place =
        load32(memory, find_field(memory, page, "Populate") + exe::UStruct_script) + kPhysicsRestart;
    const std::uint32_t code = load32(memory, place);
    if ((code & 0xFFU) == kTrue) {
      store32(memory, place, (code & 0xFFFFFF00U) | kFalse);
    } else if ((code & 0xFFU) != kFalse) {
      throw std::runtime_error("the video page's Populate is not as known");
    }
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
    run_script(process, thread_id, page, "AddDescription", block.put(description));
  }

  void add_slider(Process &process, std::uint32_t thread_id, const Place &place, const Slider &slider) const {
    ParameterBlock block(process);
    // AddSliderListItem(row, caption, disabled, value, least, most, step)
    std::vector<std::uint32_t> row = {slider.row};
    block.add(row, slider.caption);
    row.push_back(0);
    for (const int number : {settings_.choices().*(slider.value), slider.least, slider.most, 1}) {
      row.push_back(std::bit_cast<std::uint32_t>(static_cast<float>(number)));
    }
    run_script(process, thread_id, place.list, "AddSliderListItem", block.put(row));
    describe(process, thread_id, place.page, block, slider.row, slider.description);
  }

  void add_spinner(Process &process, std::uint32_t thread_id, const Place &place, const Spinner &added) const {
    add_choices(process,
                thread_id,
                place,
                {.row = added.row,
                 .caption = added.caption,
                 .description = added.description,
                 .values = added.values,
                 .value = added.value(settings_.choices(), shown_.touch_buttons)});
  }

  // A row for each device; how many.
  std::uint32_t add_devices(Process &process, std::uint32_t thread_id, const Place &place) {
    if (devices_ == nullptr) {
      return 0;
    }
    devices_page_ = place.page;
    std::uint32_t row = kDevices;
    for (const DeviceRows::Row &device : devices_->rows()) {
      if (row < kDevices + kMostDevices) {
        add_choices(process,
                    thread_id,
                    place,
                    {.row = row++,
                     .caption = device.caption,
                     .description = kDeviceDescription,
                     .values = kUsers,
                     .value = static_cast<int>(device.user)});
      }
    }
    spinner_changed_ = find_field(process.memory(), place.list, "OnSpinnerValueChange");
    return row - kDevices;
  }

  // A row of named values.
  struct Choices {
    std::uint32_t row;
    std::string_view caption;
    std::string_view description;
    std::span<const std::string_view> values;
    int value;
  };
  static void add_choices(Process &process, std::uint32_t thread_id, const Place &place, const Choices &added) {
    ParameterBlock block(process);
    std::vector<std::uint32_t> choices;
    for (const std::string_view value : added.values) {
      block.add(choices, value);
    }
    const auto count = static_cast<std::uint32_t>(added.values.size());
    // AddSpinnerListItem(row, caption, disabled, choice, choices)
    std::vector<std::uint32_t> spinner = {added.row};
    block.add(spinner, added.caption);
    spinner.insert(spinner.end(), {0, static_cast<std::uint32_t>(added.value), block.put(choices), count, count});
    run_script(process, thread_id, place.list, "AddSpinnerListItem", block.put(spinner));
    describe(process, thread_id, place.page, block, added.row, added.description);
  }

  config::PlayerSettings &settings_;
  OptionRowChoice shown_;
  std::shared_ptr<DeviceRows> devices_;
  std::uint32_t devices_page_ = 0; // which has their rows
  std::uint32_t first_player_profile_ = 0;
  std::uint32_t device_rows_ = 0;     // on the controller page last filled
  std::uint32_t spinner_changed_ = 0; // known once our spinner is on a page
};

} // namespace

OptionRows option_rows(config::PlayerSettings &settings,
                       OptionRowChoice shown,
                       std::shared_ptr<DeviceRows> devices,
                       suspend::KeptState &kept) {
  auto rows = std::make_shared<Rows>(settings, shown, std::move(devices));
  kept.add("option rows", rows);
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
