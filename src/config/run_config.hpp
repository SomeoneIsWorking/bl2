#pragma once

#include "config/steam_start.hpp"

#include <SDL3/SDL_scancode.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace bl2::config {

struct RunConfig {
  std::filesystem::path executable;
  // Steam or fumarole started the game (`--steam`); empty for a start by hand.
  std::optional<SteamStart> steam;
  // `--steam` with another program than the game: the run ends at once, as done.
  bool nothing_to_run = false;
  // The host directory the guest sees as C:\Windows\system32 (the Microsoft runtime DLLs).
  std::filesystem::path guest_system32;
  // The host directory the guest sees as the user profile (Documents, AppData): saves and settings.
  std::filesystem::path guest_profile;
  // Where bug reports are saved: `<user data>/bug-reports`, beside the guest profile.
  std::filesystem::path bug_reports;
  // Where a suspended game lies: `<user data>/suspended`.
  std::filesystem::path suspended;
  // The run goes on from it (`BL2_RESUME`).
  bool resume = false;
  // Windows stay unmapped while the guest sees them shown (`BL2_HIDDEN_WINDOW`): how tools run.
  bool hidden_windows = false;
  // The host processor runs the game's code itself, in place of x86port's JIT (`BL2_HOST_CPU`; plan 0013).
  bool host_cpu = false;
  // The JIT counts guest block entries and the run end logs the hottest (`BL2_PROFILE`).
  bool profile_blocks = false;
  // The JIT writes /tmp/perf-<pid>.map, so perf charges translated code to guest blocks (`BL2_PERF_MAP`).
  bool perf_map = false;
  // The run counts the exe's calls into PhysX by vtable slot and logs them at its end
  // (`BL2_NX_CENSUS`, physics::NxCensus).
  bool check_mark = false; // the game's own mark of its objects runs after ours and is compared
  bool nx_census = false;
  // The game's own PhysXCore runs its scenes, in place of ours over Jolt (`BL2_RETAIL_PHYSICS`, physics::NxModule;
  // plan 0013). The census above needs it.
  bool retail_physics = false;
  // The game decides which movies a key skips, without the port's override (`BL2_RETAIL_MOVIES`): the
  // retail behaviour, for comparison.
  bool retail_movies = false;
  // No key ends an in-engine scene or cuts a spoken line short, as in the game (`BL2_RETAIL_SCENES`).
  bool retail_scenes = false;
  // The menus show their SHiFT warning, messages and adverts, as in the game (`BL2_RETAIL_MENU_NOTICES`).
  bool retail_menu_notices = false;
  // BL2_RETAIL_QUALITY: the game rates the computer itself for its first video settings
  // (title::first_quality_override).
  bool retail_quality = false;
  // BL2_RETAIL_CODE: the JIT runs the game's own hot functions, not the ones written for the host, and
  // the game keeps its statistics of memory (title::memory_without_statistics_override).
  bool retail_code = false;
  // The game draws the world's depth before the world, as a PC's graphics chip likes it. BL2_NO_DEPTH_PASS leaves that
  // out, to measure whether a phone's gains by it (plan 0028). BL2_RETAIL_CODE keeps it.
  bool depth_pass = true;
  // Bink's DirectSoundCreate fails as on a host without a sound device, so movies play silent while
  // the game's own sound plays (`BL2_SILENT_MOVIES`): the cost of movie sound is measured against it.
  bool silent_movies = false;
  // DLC installs asynchronously, as the retail game does (`BL2_RETAIL_DLC_INSTALL`), for comparison.
  bool retail_dlc_install = false;
  // The title screen waits for a key before the startup steps, as the retail game does
  // (`BL2_RETAIL_PRESS_START`), for comparison.
  bool retail_press_start = false;
  // The right stick turns at the game's own slow rate with a scope up (`BL2_RETAIL_SCOPED_STICK`), for comparison.
  bool retail_scoped_stick = false;
  // Controls on the screen for a touch screen (`BL2_TOUCH`); always there on Android.
  bool touch_controls = false;
  // The game lists the display's own modes and changes them, as the retail game does (`BL2_RETAIL_RESOLUTIONS`), for
  // comparison.
  bool retail_resolutions = false;
  // The screen the game sees, as WIDTHxHEIGHT (`BL2_SCREEN`); empty for the display's own size, or 1920x1080 in a
  // hidden run.
  std::optional<std::pair<int, int>> screen;
  // The settings the port adds to the game's menus: `<user data>/settings.json`.
  std::filesystem::path player_settings;
  // The tools' HTTP channel listens here on loopback (`BL2_CONTROL_PORT`); empty keeps it closed.
  std::optional<std::uint16_t> control_port;
  // BL2_TRACE_CALLS: Borderlands2.exe functions whose calls are logged (title::call_trace_override),
  // as comma-separated hexadecimal addresses.
  std::vector<std::uint32_t> trace_calls;
  // The game's own command line, after `--`.
  std::string guest_arguments;
  // The host key that opens a bug report (`BL2_BUG_REPORT_KEY`, an SDL key name such as F8, or `none`);
  // empty when reports are off. F8 by default: Borderlands 2 binds no F8 and Steam's overlay takes F12.
  std::optional<SDL_Scancode> bug_report_key = SDL_SCANCODE_F8;
  // The file Lucent logs to (`LUCENT_LOG_FILE`); empty when the log goes to stderr.
  std::filesystem::path log_file;
  // The command line as given, the program first.
  std::vector<std::string> command;
  // Every variable this run read that was set, with its value: the run's configuration as the
  // environment gave it.
  std::vector<std::pair<std::string, std::string>> environment;
};

// The one reader of the command line and environment: `--exe PATH` and `-- GAME-ARGUMENTS`; else `GAME_PC_DIR` joined
// with the retail executable's path; `BL2_GUEST_SYSTEM32`, which the build tools prepare; `BL2_HIDDEN_WINDOW`;
// `BL2_HOST_CPU`; `BL2_PROFILE`; `BL2_PERF_MAP`; `BL2_NX_CENSUS`; `BL2_CHECK_MARK`; `BL2_RETAIL_PHYSICS`;
// `BL2_RETAIL_MOVIES`; `BL2_RETAIL_SCENES`; `BL2_RETAIL_MENU_NOTICES`; `BL2_RETAIL_QUALITY`; `BL2_SILENT_MOVIES`;
// `BL2_RETAIL_DLC_INSTALL`; `BL2_RETAIL_PRESS_START`; `BL2_RETAIL_SCOPED_STICK`; `BL2_RETAIL_RESOLUTIONS`; `BL2_TOUCH`;
// `BL2_SCREEN`; `BL2_RESUME`; `BL2_CONTROL_PORT`; `BL2_BUG_REPORT_KEY`; the guest profile under the user-data
// directory, created here. Throws std::invalid_argument with the usage on a bad command line or a missing variable,
// std::runtime_error when the profile cannot be made.
RunConfig load_run_config(std::span<char *const> arguments);

} // namespace bl2::config
