---
id: 0009
title: The game writes nothing under My Documents, so settings and the profile never persist
status: investigating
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

## Next

Find whether `FUN_00463430` suppresses the log, or `GFileManager`'s writer refuses before
touching the disk, by observing those calls in a run.
