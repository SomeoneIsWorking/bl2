# Steam API use

`Borderlands2.exe` links `steam_api.dll` through 20 ordinary imports ([imports](imports.md)). Interface
methods are reached through the vtables those accessors return; the slot names below follow the
ISteamApps/ISteamUtils layouts and are confirmed by argument shape at each call site, not by a header
of the exact SDK version (the matching `steam_api.dll` is not on disk yet).

## Boot gate (`FUN_004aa1a0`, engine pre-init)

The pre-init logs `BUILD CHANGELIST: %d` and `BUILD TAG: MAN-TSFB0-257`, then:

1. `0x004ab2d9` `SteamAPI_Init()`; the result goes to `0x019f2958` and is logged as
   `STEAMWORKS initialized %d`.
2. On failure: the localized `Errors.SteamRequired` message (`FUN_004dcc30`), then `FUN_004ce670(1)`
   (process exit).
3. `SteamUtils()` vtbl `+0x24` (`GetAppID`) must return `0xc170` (49520), and `SteamApps()` vtbl
   `+0x18` (`BIsSubscribedApp(49520)`) must return true; otherwise `FUN_004ce670(1)`.

A port therefore has to answer `SteamAPI_Init`, `GetAppID` and `BIsSubscribedApp` before the engine
gets past pre-init.

## The port's answer

`steam_api.dll` is host-owned (`src/steam/`); no Steam client runs. The shipped DLL requests
`SteamUtils005`, `STEAMAPPS_INTERFACE_VERSION005`, `SteamUser016`, `SteamFriends013`,
`STEAMREMOTESTORAGE_INTERFACE_VERSION008`, `STEAMUSERSTATS_INTERFACE_VERSION011`,
`SteamMatchMaking009`, `SteamNetworking005`, `STEAMSCREENSHOTS_INTERFACE_VERSION001` and
`SteamClient012`; the host vtables follow ISteamUtils005 and ISteamApps005 slot order, which matches
every offset above.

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
- `SteamAPI_RegisterCallback` marks the `CCallbackBase` as the real DLL does: flag bit 0 at `+4`, the
  ID at `+8`; the game's unregister paths test that bit. `SteamAPI_RunCallbacks` delivers nothing.
- `GetDLCCount` and `BGetDLCDataByIndex` answer from the manifest with no IPC behind them.

## Language (`FUN_004db1c0`)

Caches `SteamApps()` in `0x01ac89f4` and calls vtbl `+0x10` (`GetCurrentGameLanguage`) to pick the
game language unless `LANGUAGEFORCOOKING=` is on the command line.

## Online subsystem (`FUN_00ecadf0`, `UOnlineSubsystemSteamworks` init)

Caches every interface once, each null-checked:

| Global | Accessor |
|---|---|
| `0x01ac89e0` | `SteamUtils` (then `GetAppID` +0x24 into `0x01ac8a0c`, and +0x40) |
| `0x01ac89e4` | `SteamUser` |
| `0x01ac89e8` | `SteamFriends` |
| `0x01ac89ec` | `SteamRemoteStorage` |
| `0x01ac89f0` | `SteamUserStats` |
| `0x01ac89f4` | `SteamApps` (also `BIsLowViolence` +0x04) |
| `0x01ac8a00` | `SteamScreenshots` |
| `0x01ac89fc` | `SteamNetworking` |
| `0x01ac89f8` | `SteamMatchmaking` |

- 16 `SteamAPI_RegisterCallback` calls from one registration function (`0x00ec2827..0x00ec2b27`) and
  the matching 16 unregisters (`0x00eb361c..0x00eb376c`); `SteamAPI_RegisterCallResult` at 4 sites.
- `SteamAPI_RunCallbacks` at `0x00ec8ea8` (the subsystem tick).
- `ISteamUserStats::RequestCurrentStats` at `0x00eb9721`: the caller sets its read state to 1 and
  ignores the result, so a stats read completes only on `UserStatsReceived_t`. The port answers false
  and delivers no callback; a wait on that read would hang.
- `ISteamUserStats::RequestUserStats(CSteamID)` (vtbl `+0x40`) at `0x00ed0c48`, after the DLC search's
  `Startup_SF` packages: its `SteamAPICall_t` goes to the online subsystem's pending-call list at
  `[this+0xf8]` (`FUN_00eae310` appends). The subsystem tick (`0x00ec8ea0`, after `SteamAPI_RunCallbacks`)
  walks that list in `FUN_00ec8910`: `ISteamUtils::IsAPICallCompleted` (`+0x2c`), then
  `GetAPICallResult` (`+0x34`) for callback `0x44d` (`UserStatsReceived_t`, 0x18 bytes), then
  `FUN_00eb71c0(result, failed, 0)`, and drops the handle. A handle that never completes is polled
  every tick. With no client logged on the port issues each such call already completed as failed
  (`ESteamAPICallFailure` network), so the game takes its own failure path.
- `SteamGameServer`, `SteamGameServer_Shutdown`, `SteamAPI_Shutdown` only on the two exit paths
  (`0x00480aaf`, `0x004869dc`).
- `SteamAPI_WriteMiniDump` / `SteamAPI_SetMiniDumpComment` in the crash handler (`0x00f3506e`).

## DLC enumeration (`FUN_00ec15d0`)

The body of `FSteamworksReadDownloadableContentAsync`. Run on a worker (`FUN_00ec6950` queues it on
the thread pool at `0x01a82dec` when one exists, otherwise runs it inline as `FUN_00ec4370` does):

```text
n = SteamApps->GetDLCCount()                                  vtbl +0x28
for i in 0..n-1:
    if SteamApps->BGetDLCDataByIndex(i, &appid, &avail, name, 128):   vtbl +0x2c
        owned = SteamApps->BIsSubscribedApp(appid)             vtbl +0x18
        if avail or owned: append a 0x80-byte record under the task's lock
InterlockedExchange(task+0x1c, done ? 0 : -1)
```

Every call is a local Steam client IPC; see [DLC at boot](dlc-boot.md) for where it sits in the
startup sequence.
