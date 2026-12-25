# The host Steam API

How `src/steam/` answers the game. What the game asks of Steam is in the decomp:
[notes/steam.md](../external/bl2-decomp/docs/notes/steam.md).

`steam_api.dll` is host-owned (`src/steam/`); no Steam client runs. The host
vtables follow the slot order of the interface versions the shipped DLL requests.

- `SteamAPI_Init` succeeds when `steamapps/appmanifest_49520.acf` sits beside the install: Steam's
  own record that this account installed the app. Without it the port ends first and names the file.
- `BIsSubscribedApp` is true for 49520 and for each `dlcappid` of the manifest's installed depots
  (Steam installs DLC depots only for owned DLC): 47 on the reference install.
- `GetCurrentGameLanguage` returns the manifest's UserConfig `language`, or `english`, Steam's
  default.
- Every vtable slot is a thunk named `ISteamApps::<method>` (or `::slot<n>` past the named ones), so
  a method not yet answered stops the boot by name.
- With no client the user is logged off: `BLoggedOn` is false, which skips the stats and SHiFT paths,
  `GetSteamID` is the fixed `kLocalSteamId` through the caller's hidden return slot, and the persona
  is the guest profile's `Player` (started from Steam: the account's own, below). `GetQuota` fails (no cloud), and the friends list and clans are
  empty.
- Voice is not initialised (`GetAvailableVoice` answers 1), so push-to-talk (T) starts and stops again.
- `SteamAPI_RegisterCallback` marks the `CCallbackBase` as the real DLL does: flag bit 0 at `+4`, the
  ID at `+8`; the game's unregister paths test that bit. `SteamAPI_RunCallbacks` delivers nothing.
- `GetDLCCount` and `BGetDLCDataByIndex` answer from the manifest with no IPC behind them.
- A stats read (`RequestCurrentStats`) answers false with no callback. `RequestUserStats` and calls like
  it are issued already completed as failed (`ESteamAPICallFailure` network), so the game takes its own
  failure path instead of polling a handle for ever.

## Started from Steam

`tools/install_steam_tool.py` makes the port a compatibility tool ([plan 0044](plans/0044-started-from-steam.md)): the folder
`compatibilitytools.d/bl2-native` with the port, its D3D9 library, the guest's system32 and a script that starts
`bl2native --steam`. After it come Steam's verb and the program: `Launcher.exe`, in whose place the game itself starts. Any other
program is an installer of the game's redistributables, which the port does not need, so the run ends at once as done.

- The account is the one Steam names (`SteamAppUser`), else the last to sign in to Steam here (`config/loginusers.vdf`),
  else the one that installed the game (`LastOwner` in the manifest). It gives the ID and the name.
- The game keeps saves in a folder named by that ID. The guest sees the one in the Proton prefix
  (`$STEAM_COMPAT_DATA_PATH/pfx`, or `$WINEPREFIX` from fumarole), which is what Steam Cloud syncs. Settings stay in the port's
  own profile. `<ID>-before-native-port` beside it holds the saves as they were before the port's first use.
- `fumarole launch 49520 --wrapper <that folder>/bl2-from-steam` starts it without the Steam client.
