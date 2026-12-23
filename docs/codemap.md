# Codemap

Where each concept lives. State is in [project-state.md](project-state.md), goals in
[project-goals.md](project-goals.md), RE evidence, the symbol map and the
ordered RE chain in the decomp, [external/bl2-decomp](../external/bl2-decomp/README.md) (a submodule). How our
replacements work: [physics](physics.md), [audio](audio.md), [Steam](steam.md).

Dependency direction: `app -> control -> report -> config, image, title -> win32-guest -> x86port`; `steam`
sits beside `title`. `lucent` (logging, config,
hashing) may be used by any layer; nothing below `app` reads the environment.

| Module | Owns | Entry point |
|---|---|---|
| `src/app/` | composition of one run: config, identity check, the guest process with its drive mounts (the install and system32 read-only, the profile writable), host-owned modules and the Steam host, silent audio in hidden runs, the `audio-dump` WAV files beside `LUCENT_LOG_FILE` and silent movies (`BL2_SILENT_MOVIES`), the run-end import report | `main` |
| `src/config/` | the command line and environment, read once into `RunConfig` (`--exe`, the game's own arguments after `--`, `GAME_PC_DIR`, `BL2_GUEST_SYSTEM32`, `BL2_HIDDEN_WINDOW`, `BL2_HOST_CPU`, `BL2_CONTROL_PORT`, `BL2_NX_CENSUS`, `BL2_PROFILE`, `BL2_SILENT_MOVIES`, `BL2_BUG_REPORT_KEY`, `LUCENT_LOG_FILE`) with every variable it read, the bug report root `<user data>/bug-reports`, and the guest profile directory `<user data>/guest-profile` (Lucent's resolver: `~/.config/bl2` on Linux), the guest's `C:\Users\Player` with its saves and settings | `bl2::config::load_run_config` |
| `src/control/` | the tools' loopback HTTP channel (`BL2_CONTROL_PORT`): `/status`, `/screenshot` (a PNG of the next presented frame), `/mouse?dx=&dy=` or `?button=` (with `state=down` or `up`, as `/key` takes), `/key?scancode=N` (a key press and release pushed into the host event queue, the player's input path) and `/bug-report?summary=S&description=D` (the bug report's path with those words) | `bl2::control::ControlServer` |
| `src/image/` | rows of BGRA bytes as a compressed PNG, through SDL's encoder (`SDL_SavePNG_IO`) | `bl2::image::png_from_bgra` |
| `src/report/` | the in-game bug report (plan 0010): a host event filter that takes the hotkey (`BL2_BUG_REPORT_KEY`, F8) and the control channel's requests on the main thread with the guest paused, captures the next presented frame, then holds the guest and its clock (`GuestClock::Pause`) while it captures the logs, the run's facts and its reproduction into Lucent's `bug_report::Draft` under `<user data>/bug-reports`, and runs the form (summary, description; Tab, Enter, Escape) in a popup over the game window drawn in SDL's debug font; `LUCENT_DEBUG=bug-report` logs the form | `bl2::report::BugReports` |
| `src/steam/app_manifest` | Steam's `appmanifest_<appid>.acf` beside the install: the app ID, installed DLC app IDs, language | `bl2::steam::read_app_manifest` |
| `src/steam/steam_host` | the host steam_api.dll's state: `SteamAPI_Init` against the manifest, ownership, the guest interface objects (utils, apps, user, friends, storage, stats, screenshots, networking, matchmaking) whose vtable slots are thunks named `<interface>::<method>` | `bl2::steam::SteamHost` |
| `src/steam/steam_api_services` | steam_api.dll's exports and interface methods as catalog services | `bl2::steam::steam_api_services` |
| `src/title/` | the supported retail build: exe path inside the install, SHA-256 identity, the install's guest path, the Steam app ID, the modules host services own (dbghelp, steam_api); the port's overrides of retail functions (FullScreenMovie_Play, UObject_RunFunction for the title screen's startup; a call trace of named functions, `BL2_TRACE_CALLS`), the UE3 object layout they read (names, classes, functions, the loaded worlds in g_Objects); the game's log path and choices of the game's own modes (synchronous DLC installation) | `bl2::title::require_retail_build`, `bl2::title::skippable_movies_override`, `bl2::title::startup_without_press_start_override`, `bl2::title::call_trace_override`, `bl2::title::find_function`, `bl2::title::loaded_objects`, `bl2::title::continue_past_frame_setup`, `bl2::title::install_dlc_synchronously` |
| `src/physics/` | the game's PhysX scenes over Jolt (`BL2_JOLT_PHYSICS`, S008): `NxModule` takes over the SDK's `createScene` and owns the guest objects; `NxInterface`/`slot<>` make a vtable of host handlers, one `nx_*_slots.cpp` per interface; `NxWorld` is the simulation and knows no guest memory; `NxGeometry` reads the retail meshes; `nx_abi.hpp` holds the 2.8.4 types and flags. Fluids and cloth run on the GPU: `NxGpuScene` owns a scene's `NxParticles`, `NxCloths`, `LevelBricks` (level triangles near them) and `GpuSolver`. The library `bl2solver` knows no Nx or guest types: `GpuSolver` (its thread and steps), `GpuContext` (Jolt's Vulkan compute), `fluid_passes`, `cloth_passes`, `cloth_mesh` (edges, runs, tears, normals), `solver_data.hpp` (structures shared with `shaders/`); `tests/gpu_solver_test.cpp`. `moving_shapes` gathers the bodies near them and `force_fields` the force fields, `guest_array.hpp` reads and writes the game's strided arrays. Also the census of the exe's PhysX calls (`BL2_NX_CENSUS`) | `bl2::physics::NxModule`, `NxWorld`, `NxCensus` |
| `tools/bl2/` | Python: shared-repo pins and resolution, the install location, the Clang/Ninja build of `build/agent` and `build/player` | `shared_repos.ensure`, `native_build.build` |
| `external/bl2-decomp/config/` | guest addresses, field offsets and PhysX vtable slots by name, generated at build time into `bl2::symbols::<image>` (`borderlands2_symbols.hpp`, `physxcore_symbols.hpp`; `exe::` and `abi::` in the sources) by symbol-constants | `bl2_symbols` (CMake) |
| `tools/bl2/decomp.py` | the bl2-decomp submodule checked out at its pin before a build | `decomp.ensure` |
| `tools/bl2/dxvk_native.py` | DXVK native's D3D9 (v3.1.1 and its submodules as SHA-256-pinned archives) built once per revision and toolchain into `~/.local/share/re-deps` (`$RE_DEPS_DIR`), consumed through `dxvk-d3d9.pc` | `dxvk_native.provision` |
| `tools/bl2/guest_system.py` | the guest's `C:\Windows\system32`: the Microsoft runtime DLLs extracted from the install's own redistributables and checked by SHA-256 | `guest_system.ensure` |
| `tools/build.py` | maintainer build and headless run | `main` |
| `tools/perf_blocks.py` | a `perf record` of `bl2native` charged to guest blocks through the `BL2_PERF_MAP` map | `uv run --no-project python tools/perf_blocks.py perf.data /tmp/perf-<pid>.map` |
| `tools/place_player.py` | lists the pawns of a running `bl2native` or places the player, through its memory | `python3 tools/place_player.py PID X Y Z YAW` |
| `tools/upk.py` | the game's cooked UE3 packages: unpack, the name table, exports, `Const` values (the `WPS_*` profile setting IDs), calls and int constants in a script function (`tools/bl2/ue3_package.py`, LZO1X in `tools/bl2/lzo.py`) | `uv run --frozen python tools/upk.py WillowGame consts WPS_` |
| `tools/profile_bin.py` | the player profile `profile.bin` decoded into its settings, named from WillowGame.upk ([profile](../external/bl2-decomp/docs/notes/profile.md)) | `uv run --frozen python tools/profile_bin.py --names` |
| `bootstrap.py` | `./run.sh`: build `build/player` and launch | `main` |

Shared repositories (consumed, never edited in `vendor/`): `win32-guest` (the guest Windows process:
address space, loader, import thunks, threads, kernel objects, Win32 services), `x86port` (x86-32
CPU, memory, JIT, PE32 images), `jit-common` (code cache, consumed by x86port), `lucent` (logging,
config, SHA-256, the bug report folder).
