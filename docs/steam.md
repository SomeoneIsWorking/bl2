# The host Steam API

How `src/steam/` answers the game. What the game asks of Steam is in the decomp:
[notes/steam.md](../external/bl2-decomp/docs/notes/steam.md).

`steam_api.dll` is host-owned (`src/steam/`); no Steam client runs. The host
vtables follow the slot order of the interface versions the shipped DLL requests.

- `SteamAPI_Init` succeeds when `steamapps/appmanifest_49520.acf` sits beside the install: Steam's
  own record that this account installed the app. A copied install without it fails as retail does
  without Steam.
- `BIsSubscribedApp` is true for 49520 and for each `dlcappid` of the manifest's installed depots
  (Steam installs DLC depots only for owned DLC): 47 on the reference install.
- `GetCurrentGameLanguage` returns the manifest's UserConfig `language`, or `english`, Steam's
  default.
- Every vtable slot is a thunk named `ISteamApps::<method>` (or `::slot<n>` past the named ones), so
  a method not yet answered stops the boot by name.
- With no client the user is logged off: `BLoggedOn` is false, which skips the stats and SHiFT paths,
  `GetSteamID` is the fixed `kLocalSteamId` through the caller's hidden return slot, and the persona
  is the guest profile's `Player`. `GetQuota` fails (no cloud), and the friends list and clans are
  empty.
- Voice is not initialised (`GetAvailableVoice` answers 1), so push-to-talk (T) starts and stops again.
- `SteamAPI_RegisterCallback` marks the `CCallbackBase` as the real DLL does: flag bit 0 at `+4`, the
  ID at `+8`; the game's unregister paths test that bit. `SteamAPI_RunCallbacks` delivers nothing.
- `GetDLCCount` and `BGetDLCDataByIndex` answer from the manifest with no IPC behind them.
- A stats read (`RequestCurrentStats`) answers false with no callback. `RequestUserStats` and calls like
  it are issued already completed as failed (`ESteamAPICallFailure` network), so the game takes its own
  failure path instead of polling a handle for ever.
