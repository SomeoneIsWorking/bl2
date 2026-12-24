#include "title/display_overrides.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

// Where WillowSystemSettings.SystemOptions holds the options.
constexpr std::uint32_t kResolution = 0;
constexpr std::uint32_t kWindowMode = 7;
constexpr std::uint32_t kVSync = 8;
constexpr std::uint32_t kFrameRate = 13;
constexpr std::uint32_t kNoName = 0; // "None"
// The window modes offered, of the game's full screen, windowed and windowed full screen: the last is the first here.
constexpr std::uint32_t kWindowModes = 2;
constexpr std::uint32_t kNothingQueued = 0xFFFFFFFF;

std::uint32_t argument_address(GuestCall &call, std::uint32_t index) {
  return call.cpu().reg[kX86pEsp] + 4 + index * 4;
}

class DisplayMenu {
public:
  DisplayMenu(DisplayModes modes, FrameRates rates, config::PlayerSettings &settings)
      : modes_(std::move(modes)), rates_(std::move(rates)), settings_(settings) {}

  // LoadSystemSettings(skip the resolution), __thiscall: the options are filled here, and the game's own reading
  // of the display's modes is skipped.
  void load(GuestCall &call, Process &process) {
    const win32guest::memory::AddressSpace &memory = process.memory();
    menu_ = call.cpu().reg[kX86pEcx];
    const std::uint32_t options = load32(memory, menu_ + exe::WillowSystemSettings_systemOptions);
    if (load32(memory, menu_ + exe::WillowSystemSettings_systemOptions + 4) <= kFrameRate) {
      throw std::runtime_error("the game's system options lack the frame rate");
    }
    EngineArrays arrays(process, call.thread_id());
    std::vector<std::string> names;
    std::vector<std::uint32_t> sizes;
    for (const DisplayModes::Mode &mode : modes_.modes()) {
      names.push_back(mode.name);
      sizes.push_back(static_cast<std::uint32_t>(mode.size.width));
      sizes.push_back(static_cast<std::uint32_t>(mode.size.height));
    }
    const auto count = static_cast<std::uint32_t>(names.size());
    arrays.set_words(menu_ + exe::WillowSystemSettings_supportedResolutions, sizes, count);
    const std::uint32_t resolution = options + kResolution * exe::SystemOption_size;
    arrays.set_strings(resolution + exe::SystemOption_valueStrings, names);
    store32(memory, resolution + exe::SystemOption_valueCount, count);
    store32(memory,
            resolution + exe::SystemOption_currValue,
            static_cast<std::uint32_t>(modes_.index_of(settings_.choices().picture_height)));
    const std::uint32_t window_mode = options + kWindowMode * exe::SystemOption_size;
    arrays.keep_strings(window_mode + exe::SystemOption_valueStrings, kWindowModes);
    store32(memory, window_mode + exe::SystemOption_valueCount, kWindowModes);
    std::vector<std::string> limits;
    for (const FrameRates::Rate &rate : rates_.rates()) {
      limits.push_back(rate.name);
    }
    const std::uint32_t frame_rate = options + kFrameRate * exe::SystemOption_size;
    arrays.set_strings(frame_rate + exe::SystemOption_valueStrings, limits);
    store32(memory, frame_rate + exe::SystemOption_valueCount, static_cast<std::uint32_t>(limits.size()));
    // The game takes the row's place from its own setting.
    store32(
        memory, exe::g_FramerateLocking, static_cast<std::uint32_t>(rates_.index_of(settings_.choices().frame_rate)));
    // VSync is always on. The video page leaves out an option it cannot find by name.
    store32(memory, options + kVSync * exe::SystemOption_size + exe::SystemOption_name, kNoName);
    if (load32(memory, exe::g_WindowedFullscreen) != 0) {
      store32(memory, exe::g_WindowedFullscreen, 0);
      store32(memory, exe::g_Fullscreen, 1);
    }
    store32(memory, argument_address(call, 0), 1);
    continue_past_frame_setup(call, process, exe::WillowSystemSettings_LoadSystemSettings);
  }

  // GameWindow_Resize(width, height, full screen, windowed full screen, x, y), __thiscall; first called at start,
  // before the first frame.
  void resize(GuestCall &call, Process &process) const {
    const win32guest::memory::AddressSpace &memory = process.memory();
    limit_frame_rate(process.memory());
    const PictureSize asked{static_cast<int>(call.arg(0)), static_cast<int>(call.arg(1))};
    const bool full_screen = call.arg(2) != 0 || call.arg(3) != 0;
    const PictureSize size = full_screen ? asked : modes_.fit_window(asked);
    lucent::info("display",
                 "a {}x{} picture {}, asked for {}x{}",
                 size.width,
                 size.height,
                 full_screen ? "over the whole display" : "in a window",
                 asked.width,
                 asked.height);
    store32(memory, argument_address(call, 0), static_cast<std::uint32_t>(size.width));
    store32(memory, argument_address(call, 1), static_cast<std::uint32_t>(size.height));
    store32(memory, argument_address(call, 2), full_screen ? 1 : 0);
    store32(memory, argument_address(call, 3), 0);
    continue_past_frame_setup(call, process, exe::GameWindow_Resize);
  }

  // SystemSettings_ConsoleCommand: the menu applies a choice by several commands, the size's or the mode's own not the
  // last, so by one of them the choice is in the game's settings.
  void keep_choice(GuestCall &call, Process &process) {
    const win32guest::memory::AddressSpace &memory = process.memory();
    config::PlayerChoices choices = settings_.choices();
    choices.full_screen = load32(memory, exe::g_Fullscreen) != 0 || load32(memory, exe::g_WindowedFullscreen) != 0;
    if (const std::optional<std::uint32_t> rate = asked_frame_rate(memory, call.arg(0));
        rate && *rate < rates_.rates().size()) {
      choices.frame_rate = rates_.rates()[*rate].choice;
    }
    // Once the page is closed the engine collects it, and its memory may be gone.
    const std::optional<std::uint32_t> type = memory.read32(menu_ + exe::UObject_class);
    if (type && object_named(memory, *type, "WillowSystemSettings")) {
      const std::uint32_t queued =
          memory.read32(menu_ + exe::WillowSystemSettings_queuedResolution).value_or(kNothingQueued);
      const PictureSize saved{static_cast<int>(load32(memory, exe::g_ResX)),
                              static_cast<int>(load32(memory, exe::g_ResY))};
      // Queued while the dialog still asks, too, but then the saved size is the old one.
      if (queued < modes_.modes().size() && modes_.modes()[queued].size == saved) {
        choices.picture_height = modes_.modes()[queued].height;
      }
    }
    settings_.choose(choices);
    limit_frame_rate(process.memory());
    continue_past_frame_setup(call, process, exe::SystemSettings_ConsoleCommand);
  }

private:
  // The choice in a command that ends in "FramerateLocking N", N being its place in the list we offer.
  static std::optional<std::uint32_t> asked_frame_rate(const win32guest::memory::AddressSpace &memory,
                                                       std::uint32_t command) {
    constexpr std::uint32_t kLongest = 128;
    constexpr std::string_view kSetting = "FramerateLocking ";
    std::string text;
    for (std::uint32_t i = 0; i < kLongest; ++i) {
      std::array<std::uint8_t, 2> unit{};
      if (!memory.read(command + i * 2, unit) || (unit[0] == 0 && unit[1] == 0)) {
        break;
      }
      text.push_back(unit[1] == 0 ? static_cast<char>(unit[0]) : '?');
    }
    const std::size_t found = text.find(kSetting);
    if (found == std::string::npos) {
      return std::nullopt;
    }
    const std::string_view number = std::string_view(text).substr(found + kSetting.size());
    std::uint32_t place = 0;
    const auto parsed = std::from_chars(number.data(), number.data() + number.size(), place);
    return parsed.ec == std::errc() ? std::optional(place) : std::nullopt;
  }

  // As if the limit stood on the command line, where GameEngine_GetMaxTickRate looks before it follows the game's own
  // setting. It asks every frame.
  void limit_frame_rate(win32guest::memory::AddressSpace &memory) const {
    const float limit = rates_.rates()[rates_.index_of(settings_.choices().frame_rate)].limit;
    store32(memory, exe::g_FpsArgument, std::bit_cast<std::uint32_t>(limit));
    store32(memory, exe::g_HasFpsArgument, 1);
    store32(memory, exe::g_FpsArgumentRead, load32(memory, exe::g_FpsArgumentRead) | 1U);
  }

  DisplayModes modes_;
  FrameRates rates_;
  config::PlayerSettings &settings_;
  std::uint32_t menu_ = 0; // the WillowSystemSettings of the last options page
};

// The mouse in the picture. A full-screen picture smaller than the display is drawn over all of it and the cursor stays
// in the display's pixels, where the game counts on the display having taken the picture's size.
PictureSize mouse_in_picture(Process &process) {
  const win32guest::memory::AddressSpace &memory = process.memory();
  const win32guest::user::Desktop &desktop = process.desktop();
  const auto scaled = [](std::int32_t at, std::uint32_t picture, std::int32_t display) {
    return static_cast<int>(static_cast<std::int64_t>(at) * picture / display);
  };
  return {.width = scaled(desktop.cursor().x, load32(memory, exe::g_ResX), desktop.width()),
          .height = scaled(desktop.cursor().y, load32(memory, exe::g_ResY), desktop.height())};
}

// One of the game's three questions for the mouse's place; `answer` gives it where the game's own goes wrong.
win32guest::process::GuestOverride mouse_override(std::uint32_t address,
                                                  std::string name,
                                                  void (*answer)(GuestCall &, PictureSize),
                                                  std::uint8_t arguments) {
  return {.module = "Borderlands2.exe",
          .address = address,
          .name = std::move(name),
          .handler =
              [address, answer](GuestCall &call, Process &process) {
                if (load32(process.memory(), exe::g_Fullscreen) == 0) {
                  continue_past_frame_setup(call, process, address);
                  return;
                }
                answer(call, mouse_in_picture(process));
              },
          .stdcall_arguments = arguments};
}

} // namespace

std::vector<win32guest::process::GuestOverride>
display_overrides(DisplayModes modes, FrameRates rates, config::PlayerSettings &settings) {
  auto menu = std::make_shared<DisplayMenu>(std::move(modes), std::move(rates), settings);
  return {{.module = "Borderlands2.exe",
           .address = exe::WillowSystemSettings_LoadSystemSettings,
           .name = "WillowSystemSettings_LoadSystemSettings",
           .handler =
               [menu](GuestCall &call, Process &process) {
                 menu->load(call, process);
               },
           .stdcall_arguments = 1},
          {.module = "Borderlands2.exe",
           .address = exe::GameWindow_Resize,
           .name = "GameWindow_Resize",
           .handler =
               [menu](GuestCall &call, Process &process) {
                 menu->resize(call, process);
               },
           .stdcall_arguments = 6},
          {.module = "Borderlands2.exe",
           .address = exe::SystemSettings_ConsoleCommand,
           .name = "SystemSettings_ConsoleCommand",
           .handler =
               [menu](GuestCall &call, Process &process) {
                 menu->keep_choice(call, process);
               },
           .stdcall_arguments = 2},
          mouse_override(
              exe::Viewport_GetMouseX,
              "Viewport_GetMouseX",
              [](GuestCall &call, PictureSize at) {
                call.ret(static_cast<std::uint32_t>(at.width));
              },
              0),
          mouse_override(
              exe::Viewport_GetMouseY,
              "Viewport_GetMouseY",
              [](GuestCall &call, PictureSize at) {
                call.ret(static_cast<std::uint32_t>(at.height));
              },
              0),
          // (the place, out)
          mouse_override(
              exe::Viewport_GetMousePos,
              "Viewport_GetMousePos",
              [](GuestCall &call, PictureSize at) {
                store32(call.memory(), call.arg(0), static_cast<std::uint32_t>(at.width));
                store32(call.memory(), call.arg(0) + 4, static_cast<std::uint32_t>(at.height));
                call.ret(0);
              },
              1)};
}

std::string display_arguments(const DisplayModes &modes, const config::PlayerChoices &choices) {
  const PictureSize size = modes.modes()[modes.index_of(choices.picture_height)].size;
  return std::format("ResX={} ResY={} {}", size.width, size.height, choices.full_screen ? "-fullscreen" : "-windowed");
}

} // namespace bl2::title
