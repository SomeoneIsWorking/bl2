---
id: 0009
title: The game writes nothing under My Documents, so settings and the profile never persist
status: resolved
symptom: the guest profile's Documents folder stays empty after a run, even after Quit with exit 0; no Willow*.ini, profile.bin or Launch.log
state_items: [S005]
tags: [files, config, saves]
created: 2026-12-15
updated: 2026-12-15
---

## What happens

On the port, `~/.config/bl2/guest-profile/Documents` (the guest's
`C:\Users\Player\Documents`) stays empty, including after a clean Quit (process exit 0).
The only file the guest opens for writing in 80 s of boot is bifrost's
`AppData\Local\bifrost\conf\.bifrost.conf` (`LUCENT_DEBUG=files`: 172,478 CreateFile calls
with GENERIC_READ, one with GENERIC_WRITE). Under Proton the same exe writes
`Documents\My games\Borderlands 2\WillowGame\Config\Willow*.ini`, `WillowGame\Logs\Launch.log`
("Log file open" is its first line), `WillowGame\SaveData\<Steam ID>\profile.bin` and
`LauncherData`.

So each launch is a first launch: the game reads `Documents\My Games\Borderlands 2\WillowGame\Config\Willow*.ini`,
finds none and uses the install's `Default*.ini`; settings changed in Options are lost; and the
first-launch search for original Borderlands saves (a "Searching..." dialog) runs every time.
In some runs that dialog shows before the main menu and delays it from about 56 s to as late
as 66 s after launch.

## Found so far

- `FUN_00413ce0` builds the home directory: `-NOHOMEDIR` turns it off; otherwise it reads
  `MyDocumentsSubDirName=Borderlands 2` from `DefaultEngine.ini` and appends `\My Games\` to
  `SHGetFolderPathW(CSIDL_PERSONAL)`. The port's reads of `Documents\My Games\Borderlands 2\...`
  show it is in use.
- The install's `DefaultEngine.ini` has no `DirsToCreateAtStartup=`, so that loop in
  `FUN_00413ce0` creates nothing on Windows either.
- `FUN_004b2380` (`FOutputDeviceFile::Serialize`) opens the log through `GFileManager`
  (`DAT_019dffa4`, vtable `+0xc`) when `DAT_019e800c` (set by the critical-error paths
  `FUN_004abcd0` and `FUN_004ae5a0`) is 0 or `DAT_01a82d00` is set, and `FUN_00463430()`
  returns 0. On the port no path under `Documents\My Games\Borderlands 2\WillowGame\Logs`
  is ever resolved, so the open never reaches a CreateFile or a CreateDirectory.

## Root cause

`BL2_TRACE_CALLS=4b2380,40e210,463430,40a4b0,4b20e0` shows the game does try:
`CreateFileWriter` (`FUN_0040e210`, `GFileManager` vtable `0x017d9f00 + 0xc`) is called for every
`..\..\WillowGame\Config\Willow*.ini` and for `Launch.log`, and passes each to the writer
`FUN_0040a4b0` as `C:\Users\Player\Documents\My Games\Borderlands 2\Binaries\Win32\..\..\WillowGame\...`.
The writer first calls `MakeDirectory(folder, tree)` (vtable `+0x2c`, `FUN_00409aa0`), which walks
the folder one component at a time (`FUN_00401cc0`): `GetFileAttributesW`, then `CreateDirectoryW`
when the component is not a directory, failing unless that succeeds or answers
`ERROR_ALREADY_EXISTS`. The first component is `C:\Users`, which lies above the guest profile
mount (`C:\Users\Player`). win32-guest's path map held no such directory, so it was missing and
could not be created; the walk failed there (346 lookups of `C:\Users`, nothing deeper), and the
writer returned before any `CreateFileW`.

## Fix

win32-guest b36c04f presents the directories above a mount's root (`C:\`, `C:\Users`) as existing
and read-only, as Windows has them: `GetFileAttributes` answers a read-only directory and
`CreateDirectory` `ERROR_ALREADY_EXISTS` (`files::PathMap::above_mount`). A run to the main menu
and Quit (process exit 0, the menu and the Quit dialog shown in screenshots) creates
`Documents\My Games\Borderlands 2\{Binaries\Win32,WillowGame\Config,WillowGame\Logs,WillowGame\SaveData}`,
the layout Proton's prefix has; writes the nine `Willow*.ini` files (`WillowEngine.ini` and
`WillowUI.ini` rewritten during the run); writes `Launch.log` from "Log file open" through
"Log file closed" on exit (5.7 KB); and writes `SaveData\76561197960265729\profile.bin` (362 bytes)
while the menu is up.
