# Project state

## Comparison baseline

The retail Windows `Borderlands2.exe` (CL 2863302) under Proton: boot movies, the press-start screen,
the startup steps (DLC enumeration, patcher download, SHiFT sign-in) and the main menu, with
NVIDIA's PhysX 2.8.4 on the CPU. Intended deltas: no Wine or Proton (S001-S005), a boot that does not
wait on DLC checks (S007), and physics that runs well without an NVIDIA GPU (S008).

## Decomp

[bl2-decomp](https://github.com/SomeoneIsWorking/bl2-decomp), ours, pinned at `external/bl2-decomp`: the
symbol map, the RE notes and the RE frontier of this exact build. The build generates the port's guest
addresses and offsets from its maps ([0016](plans/0016-addresses-from-the-decomp-symbol-map.md)).

## Current focus

2026-12-22: S008, physics on the GPU ([0015](plans/0015-physics-on-the-gpu.md)), on the host CPU
engine. Particles and cloth are the GPU's; rigid bodies stay in Jolt on the CPU ([0013](plans/0013-mods-on-host-hardware-first.md)). x86port work (S004:
[0014](issues/0014-jit-level-frame-cost.md), then movie playback) follows.

The twenty-minute boot
([0005](issues/0005-boot-takes-twenty-minutes.md)) is resolved, and DLC installation is no longer time-sliced: the main menu now shows about 56 s
after launch, with no key pressed: the port starts the title screen's startup steps itself
([0006](plans/0006-boot-directly-to-the-main-menu.md)), and the boot is inside Windows'
under-a-minute. Left in the boot: the title frame holds for about 12 s while the DLC startup
packages load (S007).

**S004 — guest execution from the exe entry point.** The entry point runs the CRT start-up, starts
the 16-thread pool, reads its ini files, passes the Steam gate, opens its WinHTTP session, probes the
CPU (MMX, x87 FCOMI), power and battery state, queries Direct3D 9 through DXVK, loads the install's
own PhysX 2.8.4 (PhysXLoader finds no system PhysX in the registry and takes the local
PhysXCooking and PhysXCore), creates its UDP socket and resolves its own host name, creates its game window over SDL3, loads its
config and localization (3 min 45 s of guest CPU under the JIT: S007), creates its DirectInput mouse,
installs its low-level keyboard hook, restores its window to 640x480, creates its D3D9 device
through DXVK on the game window, maps its `MMOverlay` theme images, registers the `MMOverlay` fonts
and draws D3DX's glyphs over GDI, starts its renderer, and calls `bifrost_start` (`0x00d5f902`).
bifrost's Concurrency Runtime reads the processor topology, registers its ETW provider and starts its
resource manager on thread pool waits and timers; bifrost reads its locale, makes its
`AppData\Local\bifrost\conf` tree, loads the host's trust roots and returns. The online subsystem
(`FUN_00ecadf0`) takes its Steam interfaces, bifrost's HTTP and cache systems start, it walks the
host's adapters, resolves its STUN hosts and fetches the Gearbox news feed over WinHTTP, and the main
loop runs with no stop for as long as a run has been left going (20 minutes, ended by its timeout).
On screen, `/screenshot` shows the 2K and Gearbox logos, the title screen's "Press any key" at 6 min
and, after about 30 s without a key, the Bink 2 attract movie `Attract_4K.bik` in full colour
([movie](issues/0003-startup-movie-green.md), resolved). Enter through `/key` at the title screen starts
the DLC search ("Searching for downloadable content"), which loads each DLC's `GuidCache` and
`Startup_SF` packages and has loaded four of 24 `Startup_SF` packages 24 minutes later: the boot
now waits on S007. Every critical-section call woke every idle guest thread
([0004](issues/0004-every-lock-change-woke-every-idle-thread.md), resolved): the boot to its
title spends 2,100 kernel ticks, not 160,000. On a693bba the DLC search opens 21 of 24 `Startup_SF` packages in
20 minutes and asks Steam for the user's stats (`RequestUserStats`), which the port answers as a
failed network call; the boot then stops in `msvcr100.dll` at an x87 `FLD m80fp` x86port does not
translate. Next: the DLC search to its end and the main menu, then audio. Audio
now plays through Wwise's DirectSound sink (S012): Wwise has no XAudio2 sink ([audio](../external/bl2-decomp/docs/notes/audio.md)).

## Capability inventory

| ID | Capability or outcome | State | Depends on | Goals |
|---|---|---|---|---|
| S001 | Native build: Clang and Ninja under `build/`, pinned shared repos, `./run.sh` | partial: builds `bl2native`; launches only to its refusal while the exe is absent | — | G1 |
| S002 | The retail exe and its shipped DLLs mapped into guest memory, imports bound, unresolved imports reported at run end | verified: the exe and six shipped DLLs map and bind; 1339 imports from 32 system DLLs reported | S001 | G1 |
| S003 | Host Win32, CRT and DirectX services for the imports S002 reports | partial: the KERNEL32 surface every guest DllMain reaches, in win32-guest; CRT and D3DX run as Microsoft's own DLLs; D3D9 is DXVK native behind `win32guest::d3d9` (IDirect3D9 queries so far) | S002 | G1 |
| S004 | Guest execution from the exe entry point under the x86port JIT | partial: boots to the main menu and Continue loads Windshear Waste, where it stands still at 14 to 24 fps on a loaded machine ([0014](issues/0014-jit-level-frame-cost.md)); movies play below real time ([0011](issues/0011-bink-intro-and-level-load-cost.md)) | S002, S003 | G1 |
| S005 | Main menu reached and usable | partial: shown about 56 s after launch with no key pressed, or as late as 66 s when the first-launch search for original Borderlands saves shows first (`BL2_RETAIL_PRESS_START` restores the title screen's wait); every item opens: New Game, Find Games (an empty LAN list, Refresh works), Network Options (Network Mode, set to LAN; an online mode answers "SHiFT Connection Lost"), Select Character (the five owned classes, new or level 30), Options, Extras, Downloadable Content ("Not Signed In": the port answers as Steam offline), Escape back and Quit (process exit 0, 3.4 s after Yes); the game writes its config (`Willow*.ini`), `Launch.log` and `profile.bin` under My Documents ([0009](issues/0009-nothing-written-to-my-documents.md)) | S004 | G1 |
| S006 | Control channel (`lucent::http`), hidden-window mode, live case harness | partial: hidden-window mode (`BL2_HIDDEN_WINDOW`), control channel with `/status`, `/screenshot`, `/key` and `/bug-report` (`BL2_CONTROL_PORT`); no case harness | S004 | G1 |
| S007 | DLC checks at boot measured, then made fast or cached | partial: measured ([DLC at boot](../external/bl2-decomp/docs/notes/dlc-boot.md)): installing the 25 DLC startup packages took 75 s of time-sliced async loading and now takes about 15 s loaded in place (`BL2_RETAIL_DLC_INSTALL` restores the retail mode); the boot reaches the main menu about 56 s after launch, inside Windows' under a minute, with the title frame held for about 12 s of it while they load | S005 | G2 |
| S013 | The retail game on the host CPU, no JIT, Proton or Wine (`BL2_HOST_CPU=1`, Linux x86-64) | partial: boots to the main menu with no key pressed, its menus answer and Quit exits; New Game's intro plays and Windshear Waste runs, saves and continues ([0013](plans/0013-mods-on-host-hardware-first.md#progress)) | S002, S003, S009 | G1, G3 |
| S008 | Physics replacement behind the PhysX 2.8.4 API | partial: the game's scenes run over Jolt, the default on every platform (`BL2_RETAIL_PHYSICS=1` gives the game's own), from the menu to the first bullymong fight on the host CPU, loose junk falls and ragdolls slide to rest; the JIT engine loads the level with it ([0013](plans/0013-mods-on-host-hardware-first.md#progress)); it costs less than retail PhysX in that fight ([numbers](physics.md#cost-against-retail-physx)); ragdolls may rest sooner than retail's (unconfirmed); fluid particles and cloth move on the GPU ([ice chips](physics.md#particles-on-the-gpu), [pennants](physics.md#cloth-on-the-gpu), cloth on the JIT engine too); blood runs over the snow and banners tear when shot or walked through ([0015](plans/0015-physics-on-the-gpu.md)); a car from the Catch-A-Ride in Three Horns - Divide drives, steers and collides as with the game's own physics ([0052](issues/0052-the-physx-row-is-grey-on-a-tablet.md)); a heavier scene is not shown; force fields push particles; their push on cloth is shown by the solver's test (the first level's masks keep fields off its cloths); on rigid bodies it is built, not seen in the game ([0015](plans/0015-physics-on-the-gpu.md)) | S013 | G3 |
| S009 | Steam API answered so pre-init passes its gate | verified: steam_api.dll is host-owned; `SteamAPI_Init` succeeds from Steam's app manifest with no Steam client, and the gate's `GetAppID` (`0x004ab8eb`) and `BIsSubscribedApp` (`0x004ab906`) pass; `GetCurrentGameLanguage` answers the manifest's language ([Steam](steam.md)); network calls (`RequestUserStats`) complete as failed with no client logged on; push-to-talk finds voice not initialised and a chat line finds no one blocked ([0017](issues/0017-push-to-talk-ends-the-game.md)); at exit `SteamGameServer` is null (no `SteamGameServer_Init`) and `SteamAPI_Shutdown` releases nothing | S002 | G1 |
| S010 | Story cinematics end on a key, where Windows plays some through (delta from the baseline) | partial: New Game's MegaIntro ends on Escape and Class Select follows (`BL2_RETAIL_MOVIES` restores the game's rule, which blocks the skip only on a profile's first New Game); the story movies not in `SkippableMovies` are not covered yet ([0007](plans/0007-skippable-story-cinematics.md)) | S004, S005 | none: plan 0007, in the user's words |
| S014 | The right stick keeps up with a target while a scope is up, where retail's turns at a fifth of the hip's speed (delta from the baseline) | verified: down a sniper rifle's scope 149 against 24 degrees a second at the edge, with a Scope Sensitivity slider on the game's controller page ([0018](plans/0018-scoped-aiming-with-the-stick.md)) | S003, S009 | none: plan 0018 |
| S015 | Resolution and Window Mode in the game's video options: Auto (the default) and 720p, 1080p and so on in the screen's shape, where retail lists pixel sizes and can show "undefined" (delta from the baseline) | verified: on 16:9 and 21:9 screens, at desktop scale 2.5, in the menu and in a level ([0019](plans/0019-resolutions-that-follow-the-display.md)); Auto follows a resized window and full screen on and off, other displays untried ([0054](plans/0054-auto-resolution-follows-the-window.md)) | S003, S005 | none: plan 0019 |
| S016 | A key or button ends an in-engine scene such as a character's introduction, and a held one cuts spoken lines short, where retail plays all of it (delta from the baseline) | partial: Claptrap's first scene and Knuckle Dragger's introduction end at once, Claptrap's speech at his house takes 8 s for 27, and the mission goes on, on both engines; later missions and co-op have not been tried ([0020](plans/0020-skippable-in-engine-scenes.md)) | S003, S009 | none: plan 0020 |
| S017 | "I don't think Claptrap is funny" on the Gameplay options page: his lines end at once and he goes at twice his pace (delta from the baseline) | verified: in Windshear Waste, on and off, over a restart, on the host CPU engine; later missions and the DLCs have not been tried ([0021](plans/0021-claptrap-is-not-funny.md)) | S016 | none: plan 0021 |
| S018 | The menus open without the "SHiFT Connection Lost" warning, the sliding news and sale messages and the Borderlands 3 advert (delta from the baseline) | verified: the warning and a queued message, each seen without the change and gone with it; the advert has not come up in a test ([0023](issues/0023-menus-warn-about-shift-and-advertise.md)) | S009 | none: issue 0023 |
| S019 | Framerate in the video options is the screen's rate (the default) or 60 FPS, with VSync always on, where retail smooths to 22-62 FPS and can tear (delta from the baseline) | verified: at 144 and 60 Hz in a headless Gamescope ([0024](plans/0024-a-frame-rate-limit-that-follows-the-display.md)) | S003, S005 | none: plan 0024 |
| S020 | Better lighting and less cel shading (delta from the baseline) | partial: an Outlines slider in the video options takes the ink lines down to none; lighting and materials are to come ([0022](plans/0022-lighting-that-replaces-the-cel-shading.md)) | S003, S005 | none: plan 0022 |
| S021 | The controller page has no rows to invert the sticks (delta from the baseline) | verified: in the main menu ([0025](plans/0025-controller-page-without-the-invert-rows.md)) | S005 | none: plan 0025 |
| S022 | The first start picks the highest video settings, where retail rates a graphics card newer than its list 0 and picks the lowest (delta from the baseline) | verified: a new rating and a profile already at the lowest level, and a later change is kept ([0027](issues/0027-first-video-settings-are-the-lowest.md)) | S005 | none: issue 0027 |
| S023 | Android version (delta from the baseline) | partial: plays a level on a Snapdragon SM7750 phone at 52 fps and on a Kirin tablet with Android 12 and Vulkan 1.2 at 40-50 fps, both at 480 lines; touch play with few buttons, auto-fire, auto-run and menus that are tapped works on the tablet and waits for the player's word on the phone ([0032](plans/0032-touch-play-that-feels-made-for-a-phone.md)), as does the frame that turned black under a system overlay ([0031](issues/0031-touch-controls-invisible-on-a-phone.md)); menus, dialogs and panels sized for a phone, the crouch that lasts through a push of the stick and the save on leaving the app work on the tablet ([0038](issues/0038-running-breaks-the-crouch-toggle-on-touch.md), [0039](issues/0039-the-games-own-menus-are-too-small-on-the-phone.md), [0040](issues/0040-closing-from-outside-loses-progress.md)); the player's copy goes on from a computer, no way yet to pick it on the device; menus that fit a tablet's shape ([0048](issues/0048-menus-cut-off-at-the-sides-on-a-tablet.md)), a keyboard in place of the touch buttons ([0050](plans/0050-a-keyboard-on-a-tablet.md)) and aim help ([0049](plans/0049-aim-help-that-bends-the-shot.md)) are built and not yet played on the tablet; not released ([0028](plans/0028-borderlands-2-on-an-android-phone.md), [0030](plans/0030-devices-with-an-older-vulkan-driver.md)) | S004 | G1 |
| S024 | Two players on one screen (delta from the baseline: the console versions' mode, switched off in the PC version) | partial: with two controllers, or keyboard and mouse against one, a second player joins from the main menu or the pause menu, picks any character of the save folder, plays in their half and leaves; side by side or one above the other from the video page; Start on a spare controller asks who plays with it, and the controller page gives each device to a player, in play too ([0051](plans/0051-which-device-plays-for-whom.md)). Some menus name the other player's buttons ([0047](issues/0047-some-prompts-name-the-other-players-buttons.md)); ([0029](plans/0029-split-screen.md)) | S004 | G1 |
| S027 | Co-op players in different regions in one game (delta from the baseline, where everybody travels together) | partial: in split screen either player travels alone, by station, level door or out of a car, on again while apart, and back; the other's region goes on, a scene plays only for who meets it, one music plays, a step of a mission both are at counts for both, and the gameplay page can keep everybody together; over a network the host travels alone and back while the guest plays on, a guest likewise, and either joins the other wherever they are, a mission step counts for both, seen between two machines too; three copies in one session are not tried ([0053](plans/0053-two-players-in-different-regions.md)) | S024 | G1 |
| S028 | Ammo, health and money in opened boxes are picked up by themselves (delta from the baseline, where they wait for the button) | partial: ammo and money, as an option of the gameplay page, on by touch; health in a box has not been seen in play ([0059](plans/0059-ammo-is-picked-up-by-itself.md)) | S023 | G1 |
| S025 | Closing the window saves first (delta from the baseline, which loses what came after the last station) | verified: on the PC, by the save file's time ([0040](issues/0040-closing-from-outside-loses-progress.md)) | S004 | G1 |
| S026 | Play in Steam starts the port, with the player's Steam characters (delta from the baseline, which Steam starts through Proton) | partial: with Steam's command line and through fumarole; not tried in the Steam client itself ([0044](plans/0044-started-from-steam.md)) | S009 | G1 |
| S011 | In-game bug report: a key freezes the game and saves the player's words with a screenshot and the run's facts as a `bug-report/1` folder under `~/.config/bl2/bug-reports/` (delta from the baseline) | partial: F8 (`BL2_BUG_REPORT_KEY`) or `/bug-report` pauses the guest and its counters (no time step across the pause), captures the next frame, both logs, the facts and the reproduction, and commits through Lucent's `Draft`; the form's refusal, discard and commit and the resume work in hidden runs; the visible popup form is not yet seen ([0010](plans/0010-in-game-bug-report.md)) | S005, S006 | none: plan 0010, in the user's words |
| S012 | Sound output: Wwise's DirectSound 8 sink on win32-guest's DirectSound over SDL3 audio, paced by the device's play cursor (silent and still real-time in hidden runs) | partial: Wwise opens its sink (16-bit stereo, 48 kHz, a 16 KiB ring) and the menu music plays into it ([audio](../external/bl2-decomp/docs/notes/audio.md)); Quit no longer waits on Wwise's dummy-sink backlog ([0012](issues/0012-quit-waits-for-wwise-backlog.md)); Bink's movies play with sound through its own DirectSoundCreate device, and Bink's sound threads cost under 0.15% of the process ([0011](issues/0011-bink-intro-and-level-load-cost.md#movie-sounds-cost-2026-12-16)); in a level under the JIT the mixer keeps up with real time but for a few gaps ([0014](issues/0014-jit-level-frame-cost.md)); not yet heard on a real device; 5.1 and focus muting are not written | S003, S004 | G1 |

## Evidence

- S001: `uv run --frozen python tools/build.py` builds `build/agent/bl2native` with Clang;
  `bl2native` refuses a missing exe, a missing `GAME_PC_DIR` and a wrong build by SHA-256.
- S002: `GAME_PC_DIR=<install> build/agent/bl2native` on the Steam Windows depot (BuildID 9218157,
  exe SHA-256 matching `kExeSha256`) maps `Borderlands2.exe` at 0x00400000 and `steam_api.dll`,
  `bifrost.dll`, `nvtt.dll`, `dbghelp.dll`, `bink2w32.dll`, `PhysXExtensions.dll` (the last three
  and nvtt relocated), binds in 0.2 s, and reports 1339 unresolved imports: KERNEL32 615, MSVCR100
  222, USER32 95, msvcrt 80, MSVCP100 62, WS2_32 40, ADVAPI32 30, GDI32 29, the rest under 26 each.
  PhysXLoader stays delay-loaded and unmapped.
- S003, S004: `tools/build.py --run` on the same install maps the exe, its six shipped DLLs and the
  Microsoft runtimes `tools/bl2/guest_system.py` extracts from `Binaries/Redist` (msvcr100,
  msvcp100, d3dx9_43, X3DAudio1_7, XAPOFX1_5, and the VC10 CRT again as `msvcrt.dll`), with
  `dbghelp.dll` host-owned. Every guest DllMain attaches in dependency
  order, bifrost's run-time `LoadLibraryExW` included, then `[process] entry Borderlands2.exe at
  0x014b709a`. On x86port 9574ed2 and win32-guest 1d3c97c (virtual memory, static TLS,
  CommandLineToArgvW, WINMM timers, guest threads under one guest lock, SEH dispatch) the entry
  names its threads through `RaiseException(0x406D1388)` inside `__try/__except` and resumes in the
  handler, creates threads 0x1008 to 0x1044 at 0x004d1230, which block on their work events, and
  runs to `unimplemented import KERNEL32.dll!CreateFileW called from 0x004ace61`.
- S003, S004, S009: on x86port 13beaeb and win32-guest 1021765 (file handles on read-only mounts,
  PE resources, Winsock start-up, COM initialisation, SHGetFolderPath, FindFirstFile) the boot reads
  `WillowGame\Config\Default*.ini` from the install, creates `C:\Users\Player\Documents` on the
  profile mount (`[files] created C:\Users\Player\Documents at ~/.config/bl2/guest-profile/Documents`)
  and looks for each `Documents\My Games\Borderlands 2\...` override there, finds no
  `Binaries\Win32\*.mdmp`, logs `[steam] SteamAPI_Init: app 49520 installed by Steam, 47 DLC
  installed` from `0x004ab2df`, and runs to `unimplemented import WINHTTP.dll!WinHttpOpen called
  from 0x00ed8c46`. `CoCreateInstance` of the Windows Firewall manager (`{DCB00C01-…}`) returns
  REGDB_E_CLASSNOTREG and the caller goes on.
- S003, S004, S009: on x86port 5f7b2cd (MMX register forms and FCOMI/FUCOMI on the x64 backend)
  and win32-guest b9ada2e (WinHTTP over libcurl, BSTRs, CallNtPowerInformation) the boot passes
  the Steam gate (`ISteamUtils::GetAppID` from `0x004ab8eb`, `ISteamApps::BIsSubscribedApp` from
  `0x004ab906`), takes `english` from `GetCurrentGameLanguage`, opens `WinHttpOpen("GBXHTTP
  Client/1.0")` with its secure-failure callback (no request is sent before the stop), gets
  REGDB_E_CLASSNOTREG for the Game Explorer class `{9A5EA990-…}` and goes on, runs its CPU feature
  probe, reads processor clocks and AC power, and stops at `unimplemented import
  d3d9.dll!Direct3DCreate9 called from 0x00ef1f6f`.
- S003, S004: on x86port with RCPPS/RSQRTPS by the host instruction and win32-guest's
  `win32guest::d3d9` over DXVK 3.1.1, `Direct3DCreate9(32)` logs `[d3d9] Direct3DCreate9(32)
  created` (DXVK picks the RX 6700 XT, skips llvmpipe), the exe reads GetAdapterCount,
  GetAdapterIdentifier and GetDeviceCaps (`0x00ef1fa2`-`0x00ef2002`), releases it, creates a second
  one for GetDeviceCaps, GetAdapterDisplayMode and two CheckDeviceFormat (`0x00efdd03`-`0x00efde88`),
  maps `PhysXLoader.dll`, and stops at `unimplemented import ADVAPI32.dll!RegOpenKeyExA called from
  0x12389fe8`.
- S003, S004, S008: with win32-guest's registry (nothing seeded) PhysXLoader logs `[registry] open
  0x80000002\Software\NVIDIA Corporation\PhysX\Runtimes: absent` and `...\Ageia Technologies:
  absent`, then maps the install's `PhysXCooking.dll`, `PhysXCore.dll` and `cudart32_41_22.dll`;
  PhysXCore's DllMain creates and maps a named 24-byte section (`[memory] MapViewOfFile 24 bytes
  at 0x128d0000`), and the boot stops at `unimplemented import WSOCK32.dll!#23 called from
  0x00e49f80`.
- S003, S004: with win32-guest's Winsock sockets the exe logs `[net] socket(2, 2, 17)`, sets
  SO_REUSEADDR and FIONBIO through WSOCK32's own ordinals (#21, #12), logs `[net]
  gethostbyname("fedora"): 2 address(es)` from `0x00e3f575`, bink2w32 sets its error mode, and the
  boot stops at `unimplemented import USER32.dll!LoadIconW called from 0x004dae71`.
- S003, S004, S006: on x86port with FWAIT, FLDCW and FNSTCW keeping the x87 cache and win32-guest's
  USER32 window system over SDL3, run hidden (`BL2_HIDDEN_WINDOW`, set by `tools/build.py --run`)
  and with `-nosplash` ([splash](issues/0001-splash-screen.md)), the exe registers
  `LaunchUnrealUWindowsClient`, logs `[windows] window 0x10010 "Borderlands 2 (32-bit, DX9)" ...
  style 0xcb0000 at 480,270 960x540` (client 954x511), its procedure takes the creation messages,
  and the boot loads its config and localization for 3 min 45 s (about 80,000 `CreateFile` probes
  for `.INT` files across the profile and install roots, almost all absent), closes an unopened
  WinInet handle (`InternetCloseHandle(0x0)`), and stops in Wwise at `unimplemented import
  USER32.dll!RegisterDeviceNotificationW called from 0x012ecbca` after `CoCreateInstance` of the
  MMDevice enumerator returns REGDB_E_CLASSNOTREG.
- S004: x86port 3a437c8 (ROL/ROR with dead flags as the host rotate, which every sampled
  `x86p_alu` call before the first frame was) and win32-guest c488780 (a change to one kernel object
  tests only the waits on it) boot to the first frame as before. Their effect on cost is not
  measured: launch to the first frame took 444 and 457 billion user instructions before and 437 and
  449 billion after, a difference inside the 2.9% run-to-run spread (`perf stat -e instructions:u`
  until `/status` shows a frame; DLC loading and guest threads vary between runs).
- S004, S005: win32-guest fe0b7c3 (each kernel object holds the waits on it) takes
  `Dispatcher::wake_satisfied` from 5.3% and 6.1% of user-time samples in a boot to 0.09% and 0.12%;
  the main menu shows at 65 and 67 s, not 69 and 70 s, and the first frame at 35 s, not 37 s (two
  runs each, `perf record -e cpu-clock:u` and `/status` polled every second, load about 2).
  x86port 1bd9ac4 (ADC, SBB and the scalar SSE converts and compares on the host) takes the SIMD
  slow path from 2.5-2.7% to 1.6-1.7% of samples with the menu unchanged at 64 s. With
  `BL2_PERF_MAP=1` and `tools/perf_blocks.py`, translated code is 52% of the samples; the largest
  blocks are the engine's CRC32 (`0x00477a92`, 4.0%) and the memory tracker's size-bucket searches
  (`FUN_004e18b0` and `FUN_004e14b0`, 3.4% together); every remaining `x86p_alu` call is a 32-bit
  ROL in an unrolled SHA-1 (`0x0047e8bd`..`0x0047fc65`) whose flags the dead-flag scan cannot prove
  dead past its memory stores.
- S005: on bl2 fa8cbb1, Options > Audio > Music Volume set to 7 in one run (saved to `profile.bin`) reads 7 after Quit and relaunch ([0009](issues/0009-nothing-written-to-my-documents.md)).
- S005: the "Searching..." dialog for original Borderlands saves is the game's own first-launch step, not a port defect: `FrontendGFxMovie.ConditionalLookForCrossTitleSaveGames` (WillowGame.upk script) starts the search only while profile setting 150 (`WPS_CheckedForPreviousGame`; Music Volume is 107) is 0, and `WillowPlayerController.EndGetNumCrossTitleSaveGames` sets it and asks for a profile write. The native list (`FUN_011c0430`, `GetCrossTitleSaveGameList`) only finds `Save*.sav` under `../../SaveData` and `../../Binaries/SaveData` through g_FileManager, with no registry or Steam query. It ran on every launch before 0009 because no `profile.bin` was kept; the `profile.bin` written since holds 150 = 1, so later launches skip it.
- S005: on bl2 a770cca, screenshots every second show the main menu at 55-57 s after launch
  (two runs); the frame hold ends at 53 s, and the 53 s figures below are that hold. In other
  runs the "Searching... save data from the original Borderlands" dialog shows from about 52 s
  and the menu follows by 66 s (issue 0009). Every menu item opens with the game still running.
- S005, S007: on win32-guest 8e88b20 (path lookups stop at a missing folder and keep directory
  listings), the main menu shows at 53 and 53 s and the first frame at 29 s, against 59 and 57 s
  and 30-31 s on win32-guest 4fdd445 (two runs each, load under 4). The boot asks for about 179,000
  guest paths, nearly all localization files that do not exist. x86port 5bab754 (inline x87 forms
  under D3DX's round-toward-zero word) lowers x87 helper samples from 3.8-4.5% to 1.5-2.2%, with
  the menu time inside the spread (54 and 55 s). The menu, Options and Extras work on these pins.
- S004, S005, S007: on x86port 12a5012 (a constant ROL or ROR with live flags recorded inline) and
  win32-guest fe6f240 (host reads of committed guest memory are direct loads) and 4fdd445 (an import
  call skips the override lookup), the main menu shows at 59 and 58 s and the first frame at 31 s,
  against 65 and 65 s and 35 s on x86port 1bd9ac4 and win32-guest 274b194 (two runs each, load
  1.7-3.5). In the profile `x86p_alu` falls from 2.0% to 0.05%, the host's guest-read chain from
  7.4-7.9% to 1.2-1.7%, and `GuestOverrides::enter` from 0.5-0.75% to nothing.
- S005, S009: on win32-guest 82fbe8f, with no key pressed, the boot logs `[title] the title screen is
  ready; BeginStartupProcess runs without a key press` 49 s after launch and `/screenshot` shows the
  main menu at 75 s. Down to OPTIONS and Enter opens Gameplay, Audio, Video and Keyboard/Mouse;
  Escape returns; EXTRAS opens SHiFT, Credits and Player Loyalty Rewards; QUIT and Yes end the
  process with exit code 0, the run-end report counting 36,049 `UObject_RunFunction` calls through
  the override (`scratch/lock/menu_walk.sh`, `menu_quit.sh`).
- S005: on win32-guest 629391b, QUIT and Yes reach the run-end report 3.4 s later, not 26 s: Sleep
  is a wait process exit ends (the game's keep-awake thread sleeps 50 s between inputs, `0x007aa030`),
  and a `/screenshot` waiting at exit is answered at once.
- S005, S007: with UDownloadableContentManager set to synchronous installation
  (`bl2::title::install_dlc_synchronously`, log `[dlc] DLC installs synchronously`) and the machine at
  load 2, the first frame comes at 40 s, the DLC `GuidCache_*` packages open at 55 s, the 25
  `*_Startup_SF` packages from 60 s to 75 s, and Enter presses reach New Game (`Glacial_P.upk`) at
  80 s. The retail asynchronous mode in the same conditions took 80 s to 155 s for them and reached
  New Game at 170 s. The title screen holds its last frame while they load.
- S010: on win32-guest af13767, the FullScreenMovie_Play override logs `play mode 0x400 leaves skipping
  to SkippableMovies` when New Game starts MegaIntro, and one Escape through `/key?scancode=41` ends
  it on Class Select. Before it, the same Escape did nothing.
- S005, S010: with `BL2_RETAIL_MOVIES=1`, the first New Game of a profile plays MegaIntro unskippable (mode 0x400, about 60 min to Class Select under load 20-95). The game then saves `WPS_IntroMovieViewed` = 1, and the next New Game skips it on Escape once the level has loaded (about 5.5 min to Class Select) ([0008](issues/0008-new-game-level-load-stalls.md)).
- S004, S005: on x86port af4ecf5, New Game loads `Glacial_P` to its last package (`Glacial_Tundra`)
  in about a minute and then waits for `MegaIntro.bik`, which decodes at about 10 of its 30 frames a
  second and is played unskippable ([0008](issues/0008-new-game-level-load-stalls.md)).
- S004, S005, S007: on x86port d56c2eb and win32-guest 7975eca, in the optimised build, the first
  frame comes at 50 s, the DLC search opens its last Startup_SF packages (Mancana) at 150 s, the
  front end loads `Loader.upk` at 158 s, and Enter presses from the first frame go through the
  title and main menu into New Game: the intro cinematic plays while `Glacial_P` and its packages
  load (about 4 minutes after launch).
- S003, S004, S007: on win32-guest 0d168bb, Wwise registers for device changes on the game window
  (`[windows] device notification 0x10014 for window 0x10010: type 5 flags 0x4`), UE3 reads its
  accessibility shortcut settings, Wwise starts its threads, and the boot stops at `unimplemented
  import DINPUT8.dll!DirectInput8Create called from 0x00f24e89`. With `BL2_PROFILE=1` the JIT counts
  3.47 billion block entries over 113,838 blocks to the Wwise stop: the boot is guest CPU, not host
  I/O. The hottest code is the allocator's tracking wrapper (`FUN_004e18b0`, whose 64-bucket size
  histogram `FUN_004e14b0` is scanned on every allocation), CRC32 (`FUN_004779c0`) and msvcr100
  `memcpy`; about 80,000 absent-file probes cost 10-40 s of it (0.1-0.5 ms per directory scan).
- S004: on win32-guest e159a96, `UWindowsClient::Init` creates its DirectInput mouse
  (`[dinput] system mouse 0x...`: `c_dfDIMouse`, 1023-record buffer, relative axes) and finds no
  DirectInput controllers, its keyboard thread installs its hook
  (`[windows] low-level keyboard hook 0x10018 on thread 0x105c`), the window procedure reads the
  modifier states, the window is restored through `GetMonitorInfoW` and `SetWindowPlacement`
  (`window 0x10010 placed at 480,270 640x480`), bifrost.dll runs its `InitOnceExecuteOnce`, and the
  boot stops at `unimplemented import d3d9.dll!IDirect3D9::CreateDevice called from 0x00ef7138`.
- S004: on win32-guest 5c29dac and x86port ba162aa, DXVK creates the device (640x480, A8R8G8B8),
  d3dx9's QueryInterface for IDirect3DDevice9Ex gets `0x80004002`, a file-backed section maps
  `MMOverlay\Theme\GBX_Logo_White_256-1.png` (`CreateFileMapping of ...: 5262 bytes, protection
  0x2`), d3dx9 runs its `PUSHAD` at `0x108766b7` under the JIT, and the boot stops at
  `unimplemented import GDI32.dll!AddFontResourceExA called from 0x00f05a0f`.
- S004: on win32-guest cd38192 and x86port f974e76, msvcr100's `BTS` runs under the JIT, D3DX creates
  its eight fonts, the renderer's `IDirect3DQuery9::GetData` answers, `bifrost_start` runs, bifrost's
  Concurrency Runtime starts three pool workers (`thread 0x106c created as a pool worker`) without a
  `scheduler_resource_allocation_error`, and the boot stops at
  `unimplemented import KERNEL32.dll!GetLocaleInfoW called from 0x10599db8`. A stop now exits 1 with
  no core: `main` ends like ExitProcess, where library destructors had emptied dxbc-spirv's
  instruction layouts under DXVK's compile threads (SIGABRT, `tools/build.py` exit 250).
- S004: on win32-guest 64b2397, `bifrost_start` returns: `118 trust roots from
  /etc/ssl/certs/ca-certificates.crt`, and the boot stops at
  `unimplemented import steam_api.dll!SteamUser called from 0x00ecae5d`.
- S004: pinned on win32-guest f95e93d and x86port 7be6b97, a boot left 15 minutes ends only by its
  `timeout` (`tools/build.py` exit 124): `[http] GET https://news.services.gearboxsoftware.com/api/v2/articles/willow2/pc/steam/en/ww -> 200 (58 bytes)`
  and no `bl2native:error`. No frame has been seen yet.
- S004: pinned on x86port 2e33c0d (128-bit `PUNPCKL/H` interleave the whole register), the Bink 2
  attract movie `Attract_4K.bik`, which the press-start screen plays when no key comes, decodes
  cleanly: `/screenshot` at 8 min shows the desert billboard scene in full colour. Every MMX/SSE2 encoding in bink2w32.dll matches the host CPU.
- S004, S007: on x86port 3ca6b03 the x64 JIT runs SSE2 packed-integer instructions as the host
  instruction instead of a helper call. During the attract movie (Debug tree, `perf stat -e
  instructions:u` over 30-60 s windows) a presented frame costs 2.65-2.67 G user instructions, down
  from 25.8 G; the movie reaches the thresher scene at 7.5 min instead of 15 min.
- S004, S006, S007: on 91a2554, Enter through `/key?scancode=40` at the title screen reaches the
  window as `WM_KEYDOWN` `VK_RETURN` through UE3's low-level keyboard hook, and the title screen
  answers with "Searching for downloadable content". Over the next 24 minutes the boot opens every
  `DLC/*/Compat/Content/GuidCache_*.upk` and `Allium`, `Anemone`, `Anecana` and `Aster`
  `_Startup_SF.upk`; the process spent 2254 s in the kernel against 2120 s in user code, and the
  main thread used about a third of a core.
- S004, S007, S009: on win32-guest a693bba (Debug tree, this machine), Enter every 2 s from the first
  frame lands one inside the title's wait; "Searching for downloadable content" shows at 6 min, and
  in the next 20 minutes the boot opens every DLC `GuidCache_*.upk` and 21 of 24 `*_Startup_SF.upk`,
  with 8,400 kernel ticks against 160,000 user ticks summed over its threads. It then calls
  `ISteamUserStats::RequestUserStats` (`0x00ed0c48`); with that call answered as a failed network
  call the boot runs on to `unsupported instruction at 78AA488E: FLD` (`DB /5`, msvcr100.dll).
- S011: bl2 on win32-guest's host event filter and Lucent 3abe31e, one hidden run: F8 at the main
  menu held `/status` at 1230 frames while the form was open; the form refused an empty summary,
  Escape discarded, and the game resumed; `/bug-report` committed the open form's report and, with
  no form, a second, each a `bug-report/1` folder with the menu's `screen.png`, `bl2native.log`,
  `Launch.log`, the facts (worlds `Engine, menumap`) and the reproduction; the menu then answered
  Down and Quit ended with exit code 0; `feedback_inbox.py list` listed both
  ([0010](plans/0010-in-game-bug-report.md#progress)).
- S011: on win32-guest's pausable guest clock, a hidden run logged `guest clock paused at 127937 ms`
  and `resumes at 127937 ms after 16928 ms paused` around the form; frames held at 147 and resumed
  to 183, the menu answered Down, and Quit exited 0. Screenshots are SDL-compressed PNGs, 0.75 to
  1.6 MB at 1280x720 ([0010](plans/0010-in-game-bug-report.md#progress)).
- S012: on win32-guest 772d799, `LUCENT_DEBUG=audio` logs `IDirectSound8 … plays through SDL's
  dummy driver` and a `16384 bytes … 48000 Hz, 2 channels` looping sound buffer in place of
  `CoCreateInstance({3901CC3F-…}): class not registered`. The main menu's music peaks at -8 to
  -16 dBFS. The `audio-dump` WAV holds 157.7 s with 75 s of music at -27 to -35 dBFS RMS. Through
  New Game's 29-minute intro the buffer played 2016 s in 2010 s of wall time, and Quit exited 37.6 s
  after Yes at load 47, not 10 min 35 s ([0012](issues/0012-quit-waits-for-wwise-backlog.md)). Boot,
  interleaved with win32-guest 6af52c0 (2 runs each): first frame at 91 and 33 s against 96 and 50 s,
  and the title's startup step at 104 and 46 s against 112 and 63 s, at load 22-36. That is inside
  the load-driven spread, and no slower.
- S012, movie sound: on win32-guest d4a76f2, a hidden run with `BL2_RETAIL_MOVIES=1` on a fresh
  profile logs `DirectSoundCreate from 0x10a896c5: 0x00000000` and two looping 44100 Hz stereo
  buffers of 106496 bytes when MegaIntro starts. Their `audio` lines report peaks of -10.4 and 0.0
  dBFS over the first 20 s. The `audio-dump` WAVs hold 24.3 s each, with 17 and 22 s above -60
  dBFS and an RMS of -35.5 and -24.3 dBFS. In three interleaved runs of each, `perf stat
  --per-thread` over frames 50 to 300 put the movie thread at 163.8 to 165.3 G instructions with
  sound and 168.5 to 168.7 G with `BL2_SILENT_MOVIES=1`. Bink's sound threads add 0.1 to 0.2 G
  ([0011](issues/0011-bink-intro-and-level-load-cost.md#movie-sounds-cost-2026-12-16)).
- S004, the guest lock: on win32-guest f099605 (`LUCENT_DEBUG=sched`), three clean silent runs over
  MegaIntro's frames 50 to 300 put the render thread at 76 to 79% of wall time holding the lock, 12
  to 14% queued for its turn and 9 to 11% in its own waits for the game thread. Of the queued time,
  0.5 to 0.8 points is the hand-off. The rest is the game thread's turns, which hold the lock 12.8 to
  13.3% of the time. So the lock was not changed: the limit after codegen is the one-thread rule,
  not the hand-off
  ([0011](issues/0011-bink-intro-and-level-load-cost.md#who-takes-the-guest-locks-turns-during-the-movie-2026-12-16)).
