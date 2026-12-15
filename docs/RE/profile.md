# The player profile

Source: the install's `WillowGame.upk` read with `tools/upk.py`, `Borderlands2.exe` read with
`tools/ghidra/Bl2Query.java`, and the port's own `profile.bin` read with `tools/profile_bin.py`.

## profile.bin

`Documents\My Games\Borderlands 2\WillowGame\SaveData\<Steam ID>\profile.bin` is a SHA-1 of the rest of
the file, the payload size (big-endian), then the LZO1X payload. The payload is a big-endian count of
UE3 `OnlineProfileSetting`s, each an owner byte (1 online service, 2 game), the setting ID, the settings
data type (1 int, 4 string, 6 blob, 8 byte, ...) with its value, and an advertisement byte. The game
rewrites it when an Options page closes and when a script asks for a profile write
(`SetNeedsProfileWrite`).

## Setting IDs

IDs are the `WPS_*` constants of `WillowProfileSettings` (`tools/upk.py WillowGame consts
WillowProfileSettings`). Confirmed against the game's behaviour:

| ID | Constant | Meaning | Evidence |
|---|---|---|---|
| 106 | `WPS_IntroMovieViewed` | New Game's intro movie has been shown; while 0 it plays unskippable | read and set to 1 by `WillowPlayerController.ClientPlayIntroMovie` (issue 0008); not yet seen change in a run |
| 107 | `WPS_MusicVolume` | Options > Audio > Music Volume, 0-10 | set to 7 in the menu, `profile.bin` holds 107 = 7 and the menu shows 7 after relaunch |
| 150 | `WPS_CheckedForPreviousGame` | the search for original Borderlands saves has run | `FrontendGFxMovie.ConditionalLookForCrossTitleSaveGames` starts the search only while it is 0; `WillowPlayerController.EndGetNumCrossTitleSaveGames` sets it and asks for a profile write |
| 161 | `WPS_RewardedForPlayingPreviousGame` | original Borderlands saves were found | read by the same two functions; when 1, the front end calls `UnlockLoyalCustomerCustomizations` |

## The original-Borderlands save search

The script calls `WillowSaveGameManager` natives: `BeginGetNumCrossTitleSaveGames` (native
`FUN_0125ff60` -> `FUN_011bba50`) counts the list from vtable `+0x178`, `FUN_011c0430`
(`GetCrossTitleSaveGameList`), which finds `Save*.sav` under `../../SaveData` and
`../../Binaries/SaveData` through GFileManager's FindFiles (vtable `+0x34`, paths made absolute
through `+0x54`); the count lands in `DAT_01ace750[controller]`. No registry or Steam call is made
on this path. `FUN_00413ce0` also builds a `My Games\Borderlands Game of the Year` folder name beside
the game's own home directory.
