# Prior art

Target build: Steam `Borderlands2.exe`, changelist 2863302, PE timestamp `0x62e434e5`, 27,452,248
bytes, SHA-256 `1231b384aea791bc51286664627d03e27d6a77ffd4ec3bb5001186c136504c17`, image base
`0x00400000`, build tag `MAN-TSFB0-257`. The Ghidra database `env-assets/ghidra/openbl2.gpr` records the same
SHA-256 (`Bl2Query.java info`). Signature checks scan that database with `Bl2Query.java bytes`;
nothing here is linked or run.

| Project | Kind | Licence | Build match | What we take |
|---|---|---|---|---|
| [openbl2](https://github.com/SomeoneIsWorking/openbl2) (ours, retired) | from-scratch reimplementation of this build; RE notes in `docs/` | ours | same build: its Ghidra database is the one we use | facts from `frontend-flow.md` and `menu-boot-spine.md` (startup state machine `EStartupStep`, `MenuMap` boot, `-nostartupmovies`), restated in [DLC at boot](RE/dlc-boot.md) |
| [bl-sdk/unrealsdk](https://github.com/bl-sdk/unrealsdk) `src/unrealsdk/game/bl2/` | injected UE3 SDK; byte-pattern signatures | LGPL-3.0 | matched, see below | signature bytes and global names (facts), [engine anchors](RE/engine-anchors.md) |
| [McSimp/Borderlands2SDK](https://github.com/McSimp/Borderlands2SDK) | original C++/Lua SDK, generated UE3 headers | MIT | not checked: 2013-14 builds | names only, if needed |
| [gibbed/Gibbed.Borderlands2](https://github.com/gibbed/Gibbed.Borderlands2) | save editor, `WillowTwoSave` protobuf | Zlib | save format, not the exe | evidence only, if saves come into scope |
| [UE Explorer / UELib](https://github.com/EliotVU/Unreal-Library) | UE3 package and UnrealScript decompiler | MIT | packages | evidence only (reading `WillowGame.upk` script) |
| UE3 10897 source snapshot (`~/repo/shared/ue3`, after [CodeRedModding/UnrealEngine3](https://github.com/CodeRedModding/UnrealEngine3)) | Epic's engine source; its engine version against this build's is not compared | proprietary, Epic licensee source | engine, not the exe: `UWindowsClient::Init` in `WinDrv/Src/WinClient.cpp` matches `FUN_00f24940` call for call (DirectInput mouse with `c_dfDIMouse`, buffer 1023, relative axes, four XInput joysticks, `EnumDevices(DI8DEVCLASS_GAMECTRL)`, `SM_REMOTESESSION`) | reading only, to name what a decompiled engine function does; no code copied |
| [doitsujin/dxvk](https://github.com/doitsujin/dxvk) v3.1.1 native | D3D8-11 on Vulkan, built as Linux libraries with SDL3 window system | Zlib | API, not the exe: it implements the D3D9 the exe imports | linked: `libdxvk_d3d9` behind win32-guest's `win32guest::d3d9`, built from pinned archives by `tools/bl2/dxvk_native.py` |
| Borderlands 2 Linux build (Aspyr, `ASPYRCHANGELIST 132262`, in the Steam install) | the same game for i386 Linux, PhysX linked statically, Itanium RTTI kept | proprietary, player's own copy | different build: addresses do not transfer | class names only (Nx interface list in [PhysX](RE/physx.md)) |

## unrealsdk signature check

Every pattern from `globals.cpp`, `memory.cpp`, `hooks.cpp`, `object.cpp`, `console.cpp` and
`hexedits.cpp` (fetched 2026-10-28, `master`), scanned in this build:

| Pattern | Hits | Address | Captured operand | Matches the source's `exe+` comment |
|---|---|---|---|---|
| `GOBJECTS_SIG` | 1 | `0x00448a44` | `0x01a82bd0` | yes, `exe+1682BD0` |
| `GNAMES_SIG` | 1 | `0x00491085` | `0x01a407f4` | comment is from Pre-Sequel |
| `GMALLOC_PATTERN` | 1 | `0x00405179` | `0x019f29a4` | the allocator global every decompile here calls through |
| `PROCESS_EVENT_SIG` | 1 | `0x00592bd0` | SEH push `0x015107d8` | yes, `exe+11107D8` |
| `CONSTRUCT_OBJECT_PATTERN` | 1 | `0x004ca5f0` | SEH push `0x01507dcb` | yes, `exe+1107DCB` |
| `STATIC_FIND_OBJECT_PATTERN` | 1 | `0x004b7500` | SEH push `0x01506400` | yes, `exe+1106400` |
| `LOAD_PACKAGE_PATTERN` | 1 | `0x004cd190` | SEH push `0x01508180` | yes, `exe+1108180` |
| `GET_PATH_NAME_PATTERN` | 1 | `0x004ada80` | | yes |
| `SET_COMMAND_SIG` | 1 | `0x00830181` | | |
| `ARRAY_LIMIT_SIG` | 1 | `0x004c9ab4` | | |
| `ARRAY_LIMIT_MESSAGE` | 1 | `0x004c9b6f` | | |
| `CALL_FUNCTION_SIG` | 2 | `0x005926e0`, `0x0123c140` | | comment is from Pre-Sequel; ambiguous here |

## Searched and not found

As of 2026-10-28: a decompilation or symbol map of any BL2 build; a reimplementation of the PhysX
2.8 `Nx` API on another engine (`q4a/physx-2.8.0-decomp` is empty); public notes on what the
boot's DLC step waits on. PhysX 3.4, 4.x and 5.x are BSD-3 (`NVIDIA-Omniverse/PhysX`,
`NVIDIAGameWorks/PhysX`); 2.8.x is not open source.
