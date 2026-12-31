#include "app/start_picture.hpp"

#if defined(__ANDROID__)
#include "app/handed_game.hpp"
#endif
#include "config/player_settings.hpp"
#include "config/run_config.hpp"
#include "control/control_server.hpp"
#include "physics/nx_census.hpp"
#include "physics/nx_module.hpp"
#include "report/bug_reports.hpp"
#include "steam/app_manifest.hpp"
#include "steam/steam_account.hpp"
#include "steam/steam_api_services.hpp"
#include "steam/steam_host.hpp"
#include "steam/steam_saves.hpp"
#include "suspend/kept_state.hpp"
#include "suspend/opensu_link.hpp"
#include "suspend/suspension.hpp"
#include "title/aim_help.hpp"
#include "title/call_trace.hpp"
#include "title/display_modes.hpp"
#include "title/display_overrides.hpp"
#include "title/dlc_installation.hpp"
#include "title/engine_stops.hpp"
#include "title/every_frame.hpp"
#include "title/fire_key.hpp"
#include "title/game_commands.hpp"
#include "title/input_overrides.hpp"
#include "title/larger_movies.hpp"
#include "title/leaving_save.hpp"
#include "title/memory_statistics.hpp"
#include "title/movie_backdrops.hpp"
#include "title/movie_overrides.hpp"
#include "title/native/native_code.hpp"
#include "title/object_mark.hpp"
#include "title/opened_movies.hpp"
#include "title/option_rows.hpp"
#include "title/outline_strength.hpp"
#include "title/physics_row.hpp"
#include "title/pickups_by_themselves.hpp"
#include "title/play_state.hpp"
#include "title/player_seats.hpp"
#include "title/player_tick.hpp"
#include "title/quality_level.hpp"
#include "title/quiet_menus.hpp"
#include "title/retail_build.hpp"
#include "title/screen_shape.hpp"
#include "title/script_events.hpp"
#include "title/skippable_scenes.hpp"
#include "title/skippable_speech.hpp"
#include "title/split_screen.hpp"
#include "title/startup_overrides.hpp"
#include "title/torn_cloth.hpp"
#include "title/worlds.hpp"
#include "touch/touch_controls.hpp"

#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/files/known_folders.hpp"
#include "win32guest/image/image_file.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/standard_catalog.hpp"
#include "win32guest/user/host_windows.hpp"

#include <lucent/log.h>
#include <lucent/platform.h>

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_messagebox.h>
#if defined(__ANDROID__)
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_system.h>
#include <jni.h>
#endif
#include <SDL3/SDL_video.h>
#if defined(BL2_OPENSU)
#include <unistd.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>

namespace {

#if defined(__ANDROID__)
// What a phone's graphics chip keeps up with: its screen has two to three times the pixels, and the highest level's
// ambient occlusion alone costs a sixth of the frame rate (plan 0028).
constexpr int kAutoHeight = 720;
constexpr std::uint32_t kFirstQuality = 3;
// Their chips draw in tiles.
constexpr bool kTiledShadows = true;
#else
constexpr int kAutoHeight = 0;
constexpr std::uint32_t kFirstQuality = bl2::title::kHighestQuality;
constexpr bool kTiledShadows = false;
#endif

// The screen the guest gets: the one asked for, else the display's own in pixels; a hidden run's never depends on the
// desktop it runs beside.
void set_screen(win32guest::process::ProcessOptions &options, const bl2::config::RunConfig &config) {
  if (config.screen) {
    std::tie(options.screen_width, options.screen_height) = *config.screen;
  } else if (!config.hidden_windows) {
    if (const auto pixels = win32guest::user::primary_display_pixels()) {
      options.screen_width = pixels->x;
      options.screen_height = pixels->y;
#if defined(__ANDROID__)
      // The upright size, though the game is shown sideways.
      if (options.screen_width < options.screen_height) {
        std::swap(options.screen_width, options.screen_height);
      }
#endif
    }
  }
}

// The primary display's refreshes a second. A hidden run counts on 60, whatever the host's display.
float display_rate(const bl2::config::RunConfig &config) {
  constexpr float kUsual = 60.0F;
  if (config.hidden_windows || !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    return kUsual;
  }
  const SDL_DisplayMode *const mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
  const float rate = mode != nullptr && mode->refresh_rate > 0 ? mode->refresh_rate : kUsual;
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
  return rate;
}

#if defined(__ANDROID__)
// Without a game yet, the one a computer handed over, if any.
void find_game() {
  const char *const folder = std::getenv("GAME_PC_DIR");
  if (folder != nullptr && std::filesystem::is_directory(folder)) {
    return;
  }
  const char *const external = SDL_GetAndroidExternalStoragePath();
  const std::optional<bl2::app::GameFiles> game = external == nullptr ? std::nullopt : bl2::app::game_in(external);
  if (!game) {
    throw std::runtime_error("There are no game files yet.");
  }
  setenv("GAME_PC_DIR", game->install.c_str(), 1);
  setenv("BL2_GUEST_SYSTEM32", game->system32.c_str(), 1);
}
#endif

// What covers the game until its menu is there: on Android the app's own start screen, the game's splash elsewhere.
bl2::app::StartPicture::Parts start_picture(const std::filesystem::path &install,
                                            std::shared_ptr<bl2::title::FirstMenu> menu,
                                            std::shared_ptr<win32guest::d3d9::FrameOverlay> next) {
  bl2::app::StartPicture::Parts parts{.menu_opens =
                                          [menu = std::move(menu)] {
                                            return menu->opens();
                                          },
                                      .picture = install / bl2::title::kSplashRelativePath,
                                      .gone = {},
                                      .next = std::move(next)};
#if defined(__ANDROID__)
  parts.picture.clear();
  parts.gone = [] {
    constexpr Uint32 kGameShows = 0x8001; // GameActivity.COMMAND_GAME_SHOWS
    SDL_SendAndroidMessage(kGameShows, 0);
  };
#endif
  return parts;
}

// What run() answers when the game has to be started anew.
constexpr int kStartAgain = -1;

#if defined(BL2_OPENSU)
// This program from the beginning, as if openSU had not started it: it would ask for the same again.
void start_again(char **arguments) {
  unsetenv("OPENSU_PORT_SOCKET");
  execv("/proc/self/exe", arguments);
}
#endif

int run(std::span<char *const> arguments) {
  try {
#if defined(__ANDROID__)
    try {
      find_game();
    } catch (const std::exception &failure) {
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Borderlands 2", failure.what(), nullptr);
      throw;
    }
#endif
    const bl2::config::RunConfig config = bl2::config::load_run_config(arguments);
    if (config.nothing_to_run) {
      return 0;
    }
    const win32guest::image::ImageFile executable(config.executable);
    bl2::title::require_retail_build(executable);

    win32guest::imports::Catalog catalog = win32guest::services::standard_catalog();
    catalog.add(bl2::steam::steam_api_services());
    win32guest::d3d9::add_d3d9_services(catalog);
    const std::filesystem::path install = bl2::title::install_root(config.executable);
    bl2::config::PlayerSettings settings(config.player_settings);
    win32guest::process::ProcessOptions options;
    set_screen(options, config);
    auto bridge = std::make_unique<win32guest::d3d9::Bridge>();
    win32guest::d3d9::FrameCapture &frames = bridge->frames();
    std::shared_ptr<bl2::touch::TouchControls> touch;
    if (config.touch_controls) {
      touch = std::make_shared<bl2::touch::TouchControls>(settings);
      options.host_event_filters.push_back(bl2::touch::events_for(touch));
      options.overrides.push_back(bl2::title::menus_by_touch_override(
          [touch] {
            return touch->touching();
          },
          [touch] {
            return touch->typing();
          }));
    }
#if defined(__ANDROID__)
    bridge->clear_what_is_overwritten();
#endif
    const auto menu = std::make_shared<bl2::title::FirstMenu>(config.retail_press_start);
    const auto picture = std::make_shared<bl2::app::StartPicture>(start_picture(install, menu, touch));
    bridge->set_overlay(picture);
    options.extensions.push_back(std::move(bridge));
    auto keeps = std::make_unique<bl2::suspend::KeptState>();
    bl2::suspend::KeptState &kept = *keeps;
    options.extensions.push_back(std::move(keeps));
    kept.add("start picture", picture);
    auto bug_reports = std::make_unique<bl2::report::BugReports>(config, config.bug_reports, frames);
    bl2::report::BugReports &reports = *bug_reports;
    options.host_event_filters.push_back(std::move(bug_reports));
    const std::filesystem::path record = bl2::steam::app_manifest_path(install, bl2::title::kSteamAppId);
    const std::optional<bl2::steam::AppManifest> manifest = bl2::steam::read_app_manifest(record);
    if (!manifest) {
      throw std::runtime_error("Steam's record of the installed game is missing: " + record.string() +
                               ". A copy of the game needs that file beside its steamapps/common folder.");
    }
    std::optional<bl2::steam::SteamAccount> account;
    if (config.steam) {
      account = bl2::steam::steam_account(config.steam->steam, config.steam->account, manifest);
      if (account && !config.steam->windows_user.empty()) {
        // Before the profile's own mount, which holds the folder's place.
        options.mounts.push_back(bl2::steam::steam_saves(config.steam->windows_user, account->id));
      }
    }
    options.extensions.push_back(
        std::make_unique<bl2::steam::SteamHost>(bl2::title::kSteamAppId, manifest, std::move(account)));
    options.mounts.push_back({std::string(bl2::title::kGuestInstallRoot), install});
    options.mounts.push_back({std::string(win32guest::files::kSystemFolder), config.guest_system32});
    options.mounts.push_back({std::string(win32guest::files::kProfileFolder), config.guest_profile, true});
    options.hidden_windows = config.hidden_windows;
    // A hidden run is a tool's: its sound is consumed in real time but heard nowhere.
    options.silent_audio = config.hidden_windows;
    options.refuse_direct_sound_create = config.silent_movies;
    if (!config.log_file.empty()) {
      options.audio_dump_directory = config.log_file.parent_path();
    }
    options.execution =
        config.host_cpu ? win32guest::process::Execution::kHostCpu : win32guest::process::Execution::kTranslated;
    options.profile_blocks = config.profile_blocks;
    options.perf_map = config.perf_map;
    options.arguments = std::string(bl2::title::kBootArguments);
    if (!config.guest_arguments.empty()) {
      options.arguments += " " + config.guest_arguments;
    }
    std::vector<bl2::title::FrameAction> frame_actions;
    if (!config.retail_resolutions) {
      const bl2::title::DisplayModes modes({options.screen_width, options.screen_height}, kAutoHeight);
      for (const bl2::title::DisplayModes::Mode &mode : modes.modes()) {
        options.display_modes.push_back({mode.size.width, mode.size.height});
      }
      options.arguments += " " + bl2::title::display_arguments(modes, settings.choices());
      // A window that is never on screen is told of refreshes only now and then.
      if (!config.hidden_windows) {
        options.arguments += " -vsync";
      }
      const bool on_display = !config.screen && !config.hidden_windows;
      bl2::title::DisplayMenus menus =
          bl2::title::display_menus(modes, bl2::title::FrameRates(display_rate(config)), settings, on_display, kept);
      std::ranges::move(menus.overrides, std::back_inserter(options.overrides));
#if !defined(__ANDROID__) // there Auto is a height for the chip, and the screen stays the same
      frame_actions.push_back(std::move(menus.follow_window));
#endif
    }
    options.dll_directories.push_back(config.guest_system32);
    options.host_modules.assign(bl2::title::kHostModules.begin(), bl2::title::kHostModules.end());
    if (!config.retail_movies) {
      options.overrides.push_back(bl2::title::skippable_movies_override());
    }
    const auto regions = std::make_shared<bl2::title::Worlds>([&settings] {
      return settings.choices().travel_apart;
    });
    kept.add("regions", regions);
    bl2::title::Worlds &worlds = *regions;
    bl2::title::PlayerSeats seats = touch ? bl2::title::PlayerSeats{} : bl2::title::player_seats(worlds, kept);
    if (!config.retail_scenes) {
      bl2::title::SkippableScenes scenes = bl2::title::skippable_scenes(worlds, seats.player_of);
      options.overrides.push_back(std::move(scenes.step));
      options.host_event_filters.push_back(std::move(scenes.keys));
      bl2::title::SkippableSpeech speech = bl2::title::skippable_speech(settings, worlds, seats.player_of);
      options.overrides.push_back(std::move(speech.tick));
      options.host_event_filters.push_back(std::move(speech.keys));
    }
    std::shared_ptr<bl2::title::DeviceRows> devices; // by touch there is one player
    if (!touch) {
      options.host_event_filters.push_back(std::move(seats.events));
      std::ranges::move(seats.overrides, std::back_inserter(options.overrides));
      frame_actions.push_back(std::move(seats.before_frame));
      devices = std::move(seats.rows);
    }
    frame_actions.push_back(bl2::title::physics_level_follows());
    options.overrides.push_back(bl2::title::fluids_drawn_at_any_level_override());
    std::ranges::move(worlds.overrides(), std::back_inserter(options.overrides));
    frame_actions.push_back([&worlds](const bl2::title::Frame &frame) {
      worlds.before_frame(frame);
    });
    frame_actions.push_back(bl2::title::pickups_by_themselves(worlds, [&settings, by_touch = config.touch_controls] {
      return bl2::config::pickups_by_themselves_on(settings.choices(), by_touch);
    }));
    bl2::suspend::OpenSuLink opensu;
    frame_actions.push_back([&opensu](const bl2::title::Frame & /*frame*/) {
      opensu.frame();
    });
    bl2::title::GameCommands commands(devices, worlds);
    if (config.control_port) {
      frame_actions.push_back([&commands](const bl2::title::Frame &frame) {
        commands.before_frame(frame);
      });
    }
    options.overrides.push_back(bl2::title::before_every_frame(std::move(frame_actions)));
    bl2::title::OptionRows rows = bl2::title::option_rows(settings,
                                                          {.scope_sensitivity = !config.retail_scoped_stick,
                                                           .claptrap = !config.retail_scenes,
                                                           .toggles = !config.touch_controls,
                                                           .touch_buttons = config.touch_controls},
                                                          std::move(devices),
                                                          kept);
    std::ranges::move(rows.overrides, std::back_inserter(options.overrides));
    std::vector<bl2::title::ScriptEventListener> listeners = {std::move(rows.listener)};
    if (!config.retail_press_start) {
      listeners.push_back(bl2::title::startup_without_press_start(kept));
    }
    std::vector<bl2::title::PlayerTickAction> ticks;
    auto help = std::make_unique<bl2::title::AimHelp>(catalog, [&settings, by_touch = config.touch_controls] {
      return bl2::config::aim_help_on(settings.choices(), by_touch);
    });
    const bl2::title::AimHelp &aim_help = *help;
    options.extensions.push_back(std::move(help));
    ticks.push_back(bl2::title::AimHelp::install_action());
    if (touch) {
      ticks.push_back(bl2::title::fire_key([touch] {
        return touch->typing();
      }));
      ticks.push_back(bl2::title::ways_by_touch(
          [touch] {
            return touch->touching();
          },
          [touch] {
            return touch->wants_run();
          },
          [touch] {
            return bl2::title::panel_scale(touch->menu_scale());
          }));
    }
    bl2::title::LeavingSave leaving = bl2::title::leaving_save();
    options.host_event_filters.push_back(std::move(leaving.events));
    ticks.push_back(std::move(leaving.tick));
    listeners.push_back(bl2::title::before_player_tick(std::move(ticks)));
    std::vector<bl2::title::ScriptEventRefusal> refusals;
    if (!config.retail_menu_notices) {
      options.overrides.push_back(bl2::title::menus_without_network_notices_override());
      refusals.push_back(bl2::title::menus_without_messages());
    }
    options.overrides.push_back(bl2::title::script_events_override(std::move(listeners), std::move(refusals)));
    if (!config.retail_scoped_stick) {
      options.overrides.push_back(bl2::title::scoped_stick_override(settings));
    }
    options.overrides.push_back(bl2::title::outline_strength_override(settings, kept));
    options.overrides.push_back(bl2::title::narrow_layout_override());
    options.overrides.push_back(bl2::title::engine_stops_override());
    std::ranges::move(bl2::title::torn_cloth_overrides(), std::back_inserter(options.overrides));
    std::ranges::move(bl2::title::no_crossplay_overlay_overrides(), std::back_inserter(options.overrides));
    std::vector<bl2::title::MovieEdit> movie_edits;
    movie_edits.push_back([](std::string_view /*path*/, std::span<const std::uint8_t> movie) {
      return bl2::title::with_wide_backdrops(movie);
    });
    if (touch) {
      movie_edits.push_back([touch](std::string_view path, std::span<const std::uint8_t> movie) {
        return bl2::title::with_larger_menus(path, movie, touch->menu_scale());
      });
    }
    options.overrides.push_back(bl2::title::opened_movies_override(std::move(movie_edits), kept));
    if (!config.retail_quality) {
      options.overrides.push_back(bl2::title::first_quality_override(
          config.guest_profile / bl2::title::kEngineSettingsRelativePath, kFirstQuality));
    }
    options.overrides.push_back(bl2::title::chat_without_block_list_override());
    std::ranges::move(bl2::title::split_screen_overrides(), std::back_inserter(options.overrides));
    const bl2::physics::NxCensus *census = nullptr;
    if (config.nx_census) {
      auto counting = std::make_unique<bl2::physics::NxCensus>(catalog);
      census = counting.get();
      options.extensions.push_back(std::move(counting));
      options.overrides.push_back(bl2::physics::NxCensus::install_override());
    }
    const bl2::physics::NxModule *physics = nullptr;
    if (!config.retail_physics) {
      auto module = std::make_unique<bl2::physics::NxModule>(catalog);
      physics = module.get();
      options.extensions.push_back(std::move(module));
      options.overrides.push_back(bl2::physics::NxModule::install_override());
      options.overrides.push_back(bl2::title::physics_row_override());
    }
    for (const std::uint32_t address : config.trace_calls) {
      options.overrides.push_back(bl2::title::call_trace_override(address));
    }
    if (!config.retail_code) {
      options.overrides.push_back(bl2::title::memory_without_statistics_override());
      options.overrides.push_back(bl2::title::object_mark_override(config.check_mark));
      options.native_code = bl2::title::native_code({.depth = config.depth_pass, .tiled_shadows = kTiledShadows});
    }
    if (!options.native_code) {
      options.native_code = {.module = "Borderlands2.exe", .functions = {}, .patches = {}};
    }
    std::ranges::move(bl2::title::fluids_in_every_scene_patches(), std::back_inserter(options.native_code->patches));
    std::ranges::move(bl2::title::resize_while_streaming_patches(), std::back_inserter(options.native_code->patches));
    win32guest::process::Process process(executable, catalog, std::move(options));
    bl2::title::bind_native_code(process);
    bl2::title::allow_split_screen(process);
    menu->watch(process.memory());
    if (touch) {
      touch->watch(process.memory());
    }
    if (!config.retail_dlc_install) {
      bl2::title::install_dlc_synchronously(process);
    }
    bl2::suspend::Suspension suspension(process, config.suspended);
    if (config.resume || opensu.resume_asked()) {
      if (const auto refused = suspension.read()) {
        lucent::warn("suspend", "{}", refused->reason);
        opensu.resume_refused(refused->reason);
        if (config.resume) {
          throw std::runtime_error(refused->reason);
        }
        if (refused->spent) {
          return kStartAgain;
        }
      }
    }
    const std::jthread for_opensu = opensu.serve(suspension);
    std::optional<bl2::control::ControlServer> control;
    if (config.control_port) {
      control.emplace(*config.control_port, frames, reports, commands, suspension);
    }
    const auto report = [&] {
      process.thunks().report();
      process.overrides().report();
      process.code().report();
      aim_help.report();
      if (census != nullptr) {
        census->report();
      }
      if (physics != nullptr) {
        physics->report();
      }
    };
    try {
      process.run();
      frames.close();
    } catch (const std::exception &failure) {
      frames.close();
      lucent::error("bl2native", "{}", failure.what());
      report();
      return 1;
    }
    report();
    return 0;
  } catch (const std::exception &failure) {
    lucent::error("bl2native", "{}", failure.what());
    // Started from Steam there is no terminal to read that in.
    if (std::ranges::any_of(arguments, [](const char *argument) {
          return std::string_view(argument) == "--steam";
        })) {
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Borderlands 2", failure.what(), nullptr);
    }
    return 1;
  }
}

} // namespace

#if defined(__ANDROID__)
// GameActivity's, on the app's own thread.
extern "C" JNIEXPORT void JNICALL Java_com_someoneisworking_bl2_GameActivity_nativeKeyboardGone(JNIEnv * /*env*/,
                                                                                                jclass /*type*/) {
  SDL_Event event{};
  event.type = SDL_EVENT_KEYBOARD_REMOVED;
  SDL_PushEvent(&event);
}
#endif

// Ends like ExitProcess: DXVK's compile threads still run, so library destructors must not.
int main(int argc, char **argv) {
#if defined(__ANDROID__)
  // SDL turns the screen to the first window's shape otherwise, and the guest's is made before it knows the screen.
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  // The controls on the screen take the touches, and the back gesture must not end the game.
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
  // An app has no home folder: Android gives it a private one.
  lucent::platform::set_user_data_directory(SDL_GetAndroidInternalStoragePath());
#endif
  const int code = run(std::span<char *const>(argv, argc));
  std::fflush(nullptr);
#if defined(BL2_OPENSU)
  if (code == kStartAgain) {
    start_again(argv);
  }
#endif
  std::_Exit(code);
}
