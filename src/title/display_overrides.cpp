#include "title/display_overrides.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/script_call.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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
// The smallest window the game itself makes.
constexpr win32guest::user::Point kSmallestWindow{.x = 640, .y = 480};
// A new size makes every buffer of the picture anew, so one still changing is waited out.
constexpr std::chrono::milliseconds kSizeSettles{250};

std::uint32_t argument_address(GuestCall &call, std::uint32_t index) {
  return call.cpu().reg[kX86pEsp] + 4 + index * 4;
}

class DisplayMenu {
public:
  DisplayMenu(DisplayModes modes, FrameRates rates, config::PlayerSettings &settings, bool on_display)
      : modes_(std::move(modes)), rates_(std::move(rates)), settings_(settings), on_display_(on_display) {}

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
  void resize(GuestCall &call, Process &process) {
    const win32guest::memory::AddressSpace &memory = process.memory();
    limit_frame_rate(process.memory());
    const PictureSize asked{static_cast<int>(call.arg(0)), static_cast<int>(call.arg(1))};
    const bool full_screen = call.arg(2) != 0 || call.arg(3) != 0;
    PictureSize size = asked;
    if (!following_ && !full_screen) {
      size = DisplayModes::for_window(modes_.fit_window(asked));
    } else if (!following_ && automatic() && !choosing(memory)) {
      size = chosen().size; // not the size of the window it was
    }
    // The game shrinks a window that has no room for its frame on the screen, and one that fills the display never has.
    // Its size would then differ from the host's for good, each following the other.
    room_for_windows(process.memory(), following_ ? kAnySize : modes_.screen());
    window_ = call.cpu().reg[kX86pEcx];
    full_screen_ = full_screen;
    picture_ = size;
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

  // On the game's thread, which is the one the host's windows belong to.
  void follow(const Frame &frame) {
    Process &process = frame.process;
    win32guest::memory::AddressSpace &memory = process.memory();
    const auto window =
        window_ == 0 ? nullptr : process.windows().get(load32(memory, window_ + exe::GameWindow_window));
    if (!window || window->host() == nullptr) {
      return;
    }
    using win32guest::user::HostWindows;
    if (const auto screen = on_display_ ? HostWindows::display_pixels_of(window->host()) : std::nullopt) {
      change_screen(process, {.width = screen->x, .height = screen->y});
    }
    const bool by_hand = automatic() && !full_screen_;
    if (std::exchange(by_hand_, by_hand) != by_hand) {
      process.host_windows().let_resize(window->host(), by_hand, kSmallestWindow);
    }
    if (choosing(memory)) {
      return;
    }
    std::optional<PictureSize> wanted;
    if (full_screen_) {
      wanted = chosen().size;
    } else if (const auto free = by_hand ? HostWindows::free_pixels(window->host()) : std::nullopt) {
      // The host may give a window a pixel more or less than asked for.
      const PictureSize picture = DisplayModes::for_window({.width = free->x, .height = free->y});
      const bool same = std::abs(free->x - picture_.width) < free->x - picture.width + kNear &&
                        std::abs(free->y - picture_.height) < free->y - picture.height + kNear;
      wanted = same ? picture_ : picture;
    }
    if (!wanted || *wanted == picture_) {
      settling_ = {};
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (*wanted != settling_) {
      settling_ = *wanted;
      settling_since_ = now;
      return;
    }
    const std::uint32_t player = player_controller(memory, 0);
    if (now - settling_since_ < kSizeSettles || player == 0) {
      return;
    }
    following_ = true;
    run_console(process,
                frame.thread_id,
                player,
                std::format("SetRes {}x{}{}", wanted->width, wanted->height, full_screen_ ? 'f' : 'w'));
    following_ = false;
    if (picture_ != *wanted) {
      lucent::warn("display", "the game did not take a {}x{} picture", wanted->width, wanted->height);
      picture_ = *wanted; // asked for once
    }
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
    // Queued while the dialog still asks, too, but then the saved size is the old one.
    if (const std::optional<std::uint32_t> queued = queued_mode(memory)) {
      const PictureSize saved{static_cast<int>(load32(memory, exe::g_ResX)),
                              static_cast<int>(load32(memory, exe::g_ResY))};
      if (modes_.modes()[*queued].size == saved) {
        choices.picture_height = modes_.modes()[*queued].height;
      }
    }
    settings_.choose(choices);
    limit_frame_rate(process.memory());
    continue_past_frame_setup(call, process, exe::SystemSettings_ConsoleCommand);
  }

  void save(win32guest::state::Writer &out) const {
    out.value(menu_);
    out.value(window_);
    out.value(full_screen_);
    out.value(picture_);
  }
  // The window is a new one, which the player may not drag yet, and its display may be another.
  void load(win32guest::state::Reader &in) {
    menu_ = in.value<std::uint32_t>();
    window_ = in.value<std::uint32_t>();
    full_screen_ = in.value<bool>();
    picture_ = in.value<PictureSize>();
  }

private:
  static constexpr int kNear = 2;
  static constexpr PictureSize kAnySize{.width = 65536, .height = 65536};

  [[nodiscard]] const DisplayModes::Mode &chosen() const {
    return modes_.modes()[modes_.index_of(settings_.choices().picture_height)];
  }
  [[nodiscard]] bool automatic() const {
    return chosen().height == 0;
  }
  // The size the options page waits to apply for good.
  [[nodiscard]] std::optional<std::uint32_t> queued_mode(const win32guest::memory::AddressSpace &memory) const {
    // Once the page is closed the engine collects it, and its memory may be gone.
    const std::optional<std::uint32_t> type = memory.read32(menu_ + exe::UObject_class);
    if (!type || !object_named(memory, *type, "WillowSystemSettings")) {
      return std::nullopt;
    }
    const std::uint32_t queued =
        memory.read32(menu_ + exe::WillowSystemSettings_queuedResolution).value_or(kNothingQueued);
    return queued < modes_.modes().size() ? std::optional(queued) : std::nullopt;
  }
  [[nodiscard]] bool choosing(const win32guest::memory::AddressSpace &memory) const {
    return queued_mode(memory).has_value();
  }

  // The window is on another display, or its display has another mode. The game reads its screen only at start.
  void change_screen(Process &process, PictureSize screen) {
    if (screen == modes_.screen()) {
      return;
    }
    lucent::info("display", "the window is on a {}x{} display", screen.width, screen.height);
    modes_ = DisplayModes(screen);
    std::vector<win32guest::user::Point> sizes;
    for (const DisplayModes::Mode &mode : modes_.modes()) {
      sizes.push_back({mode.size.width, mode.size.height});
    }
    process.desktop().change_screen({screen.width, screen.height}, std::move(sizes));
    const win32guest::memory::AddressSpace &memory = process.memory();
    store32(memory, exe::g_ScreenWidth, static_cast<std::uint32_t>(screen.width));
    store32(memory, exe::g_ScreenHeight, static_cast<std::uint32_t>(screen.height));
  }

  // What the game keeps its windows within; only GameWindow_Resize asks.
  static void room_for_windows(const win32guest::memory::AddressSpace &memory, PictureSize room) {
    for (const std::uint32_t area : {exe::g_WorkArea, exe::g_VirtualScreen}) {
      store32(memory, area + 8, static_cast<std::uint32_t>(room.width));
      store32(memory, area + 12, static_cast<std::uint32_t>(room.height));
    }
  }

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
  bool on_display_;
  std::uint32_t menu_ = 0;   // the WillowSystemSettings of the last options page
  std::uint32_t window_ = 0; // the engine's GameWindow
  bool full_screen_ = false;
  bool by_hand_ = false;   // the player may drag the window's size
  bool following_ = false; // the size being set is the window's own
  PictureSize picture_;    // the size last given to the game
  PictureSize settling_;   // the size it gets next, once it stops changing
  std::chrono::steady_clock::time_point settling_since_;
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

DisplayMenus display_menus(DisplayModes modes,
                           FrameRates rates,
                           config::PlayerSettings &settings,
                           bool on_display,
                           suspend::KeptState &kept) {
  auto menu = std::make_shared<DisplayMenu>(std::move(modes), std::move(rates), settings, on_display);
  kept.add("display", menu);
  return {.overrides = {{.module = "Borderlands2.exe",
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
                            1)},
          .follow_window = [menu](const Frame &frame) {
            menu->follow(frame);
          }};
}

std::vector<win32guest::process::CodePatch> resize_while_streaming_patches() {
  constexpr std::uint32_t kWaitForSize = exe::Viewport_Update + 0x2A;
  constexpr std::uint32_t kWaitForDrawing = exe::RenderingThread_Stop + 0x1C;
  const std::vector<std::uint8_t> nothing(6, 0x90); // over `call [g_WaitForStreaming]`
  return {{.address = kWaitForSize, .bytes = nothing}, {.address = kWaitForDrawing, .bytes = nothing}};
}

std::string display_arguments(const DisplayModes &modes, const config::PlayerChoices &choices) {
  const PictureSize size = modes.modes()[modes.index_of(choices.picture_height)].size;
  return std::format("ResX={} ResY={} {}", size.width, size.height, choices.full_screen ? "-fullscreen" : "-windowed");
}

} // namespace bl2::title
