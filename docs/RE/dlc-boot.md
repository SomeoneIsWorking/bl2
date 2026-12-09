# DLC checks at boot (G2)

What the boot checks for DLC, which code does it, and what it can wait on. The run-time cost is
measured below ([Measured](#measured)).

## Where it sits

The startup sequence is UnrealScript in `WillowGame.upk`, not native code
(`WillowGFxMoviePressStart`, from the openbl2 notes, see [prior art](../prior-art.md)). After the
title screen's press-start, `BeginStartupProcess()` walks `EStartupStep`:

```text
NotStarted -> DlcEnumeration -> PatcherDownload -> SparkAuthentication
           -> DeviceSelection -> CreateSession -> UpdateUpsell -> Complete
```

Each step starts an async operation and advances in its completion delegate
(`GotoNextStartupStep`). A step whose operation never completes or completes slowly holds the menu.
Three of those steps can wait:

| Step | Native work | What it waits on |
|---|---|---|
| `DlcEnumeration` | DLC manager refresh, Steam DLC list, DLC package install | local disk and Steam IPC |
| `PatcherDownload` | Spark TMS config and hotfix download (`OnDownloadPatcherFilesComplete`) | HTTP to `cdn.services.gearboxsoftware.com/sparktms` |
| `SparkAuthentication` | SHiFT sign-in (`USparkInterfaceImpl`) | HTTP to Gearbox services |

## DlcEnumeration: native entry points

UnrealScript reaches the natives through `exec` thunks. Name/function pairs are in the native tables
at `0x019bda28..0x019bdb34` (`UDownloadableContentManager`) and `0x019ce1f8..0x019ce2c4`
(`UWillowDownloadableContentManager`); each thunk unpacks its parameters and calls a virtual:

| Native | Thunk | Calls |
|---|---|---|
| `UDownloadableContentManager.NativeInit` | `0x01279290` | vtbl `+0x194` |
| `UDownloadableContentManager.InstallDLC` | `0x007cacc0` | vtbl `+0x144` |
| `UDownloadableContentManager.InstallDLCs` | `0x007decc0` | vtbl `+0x150` |
| `UDownloadableContentManager.InstallPackages` | `0x007cafe0` | vtbl `+0x16c` |
| `UDownloadableContentManager.InstallNonPackageFiles` | `0x007cb0c0` | |
| `UDownloadableContentManager.UpdateObjectLists` | `0x00e69840` | |
| `UDownloadableContentManager.StaticUsesAsynchronousInstallation` | `0x007aaa70` | reads `0x019ba7d0` |
| `UDownloadableContentManager.StaticSetUsesAsynchronousInstallation` | `0x007aaab0` | writes `0x019ba7d0` |
| `UDownloadableContentManager.GetAppSeconds` | `0x0079ad40` | |
| `UWillowDownloadableContentManager.RemasterRefresh` | `0x0127f1d0` | vtbl `+0x230` |
| `UWillowDownloadableContentManager.ValidateInstalledContentReachability` | `0x0127ea90` | |
| `UWillowDownloadableContentManager.IsContentInstalled` | `0x01259e90` | |
| `UWillowDownloadableContentManager.IsContentLicensed` | `0x01259e10` | |
| `UOnlineSubsystemSteamworks.ReadDownloadableContentList` | `0x00eabfd0` | vtbl `+0x37c` |
| `UOnlineSubsystemSteamworks.GetDownloadableContentList` | `0x00ebdca0` | |

- `0x019ba7d0`, the asynchronous-installation flag, is initialised to 1 in `.data`: DLC installation is
  asynchronous by default. It is also read by `FUN_00580f20`, `FUN_00f79550`, `FUN_00f86170`,
  `FUN_00f86ce0` and written by `FUN_0105a7d0`.
- The DLC content root string `\DLC\` is used by `FUN_00562f40`.
- Per-DLC licence and install checks: `FUN_00f52830` calls vtbl `+0x144` (licensed) and `+0x148`
  (installed) and logs `DLC was licensed` / `DLC WAS NOT INSTALLED`; `FUN_00821ab0` logs
  `DLC [%i.%i] is not licensed.` / `is not installed.`
- The Steam side is `FSteamworksReadDownloadableContentAsync` ([Steam](steam.md#dlc-enumeration-fun_00ec15d0)):
  `GetDLCCount`, then `BGetDLCDataByIndex` and `BIsSubscribedApp` per DLC. Its completion fires
  `OnReadDownloadableContentListComplete`; the delegate names `OnReadHiddenDownloadableContentListComplete`
  and `OnReadCriticalDownloadableContentListComplete` (`FUN_00eace00`) show three lists are read.

## PatcherDownload and SparkAuthentication: network waits

- Spark config (`FUN_00e19dc0`) builds the service table with `HttpTimeout = "10"` and the TMS file
  `http://cdn.services.gearboxsoftware.com/sparktms/WillowTMS-prod.cfg` (`-qa` with
  `sparkenv=` other than `stable`; `tmsfile=` overrides the file).
- Spark/TMS HTTP goes through WinHTTP: `FUN_00ed8c30` opens `"GBXHTTP Client/1.0"` with a status
  callback; `FUN_00ed94a0` opens each request and calls `WinHttpSetTimeouts(h, t, t, t, t)` with one
  caller-supplied value for resolve, connect, send and receive.
- `WININET` (`FUN_00f1d9d0`, `InternetSetOptionW`) is a second HTTP client, used from a vtable
  (`0x017d55ac`); its use at boot is not yet known.
- Spark has a `RestartSparkInitialization` path and an `OnSparkInitialized` delegate
  (`FUN_00d63790`); whether a failed request is retried at boot is not yet known.

## Measured

On the port, with the machine at load 2 (`docs/project-state.md`, S005 and S007), the boot opens the
`GuidCache_*` packages of all DLC at once and then each DLC's `*_Startup_SF` package. No startup
step waited on the network: the only HTTP request was the Gearbox news feed, answered before the
DLC step.

- With asynchronous installation (`0x019ba7d0` = 1, the retail default), `FUN_00f86ce0` queues each
  startup package with LoadPackageAsync (`FUN_00436eb0`, completion `FUN_00f86c80`). UE3 runs async
  loading from the game tick through `FUN_004ac870`: `ProcessAsyncLoading(TRUE, 0.005)`
  (`FUN_00439a90`, limit `0x01658664` = 5 ms). At the 25 to 55 frames a second the title screen
  draws, that is 12 to 25% of wall time, and the process ran at about half a core. The 25 packages
  took 75 s.
- With `0x019ba7d0` = 0, `FUN_00f86ce0` loads each package in place (`FUN_004cd190`, then
  `FUN_00f7a140`): the same packages take about 15 s, with the title screen holding its last frame.
  The port selects that mode (`bl2::title::install_dlc_synchronously`).

## Open questions (runtime)

1. The wall time of each startup step after DlcEnumeration, online and offline. Measured above: DLC
   package installation dominated, and the Spark/TMS steps sent no request in these runs.
2. What a cached answer has to cover: the Steam DLC list, the per-DLC licence/install results, and
   the mounted package set, keyed on the installed DLC directories.
