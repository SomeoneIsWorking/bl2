---
id: 0001
title: The UE3 splash screen does not run
status: open
symptom: the splash thread stops at LoadImageW from file
state_items: [S003, S004]
tags: []
created: 2026-11-03
updated: 2026-12-08
---

# The UE3 splash screen does not run

**Observed.** With the splash on (no `-nosplash`), on win32-guest d72fa07 the boot stops on thread
0x1050 at `USER32.dll!LoadImageW: LoadImageW(type 0, flags 0x10) is not modelled`, the moment the
splash thread starts.

**Cause.** `FUN_0068b950` (UE3's `appShowSplash`) skips the splash only on `-NOSPLASH`; otherwise it
starts `FUN_0068b330` on its own thread. That thread registers `SplashScreenClass`
(`FUN_006800e0` as its procedure, a stock brush), loads `WillowGame\Splash\PC\Splash.bmp` with
`LoadImageW(0, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE)`, reads its size with `GetObjectW`,
creates a `WS_POPUP | WS_BORDER` window on that thread, makes two fonts with
`CreateFontIndirectW` from `DEFAULT_GUI_FONT`, and runs its own `GetMessageW` loop. The procedure
paints in `WM_PAINT`: `BeginPaint`, `DrawStateW` of the bitmap, `SetBkMode`, `SetTextColor` and
`TextOutW` of the progress and version text, `EndPaint`.

**Needed.** In win32-guest, none of which a title can supply:

1. `LoadImageW` of `IMAGE_BITMAP` with `LR_LOADFROMFILE`: a GDI bitmap from a BMP file.
2. `GetObjectW` of a bitmap and a font; `BeginPaint`, `EndPaint`, `DrawStateW` (`DST_BITMAP`) and
   `TextOutW` on a device context that reaches the host window.
3. Windows created and pumped on a guest thread other than the main thread; `HostWindows` is used
   only from the host's main thread, where SDL delivers its events.

**Meanwhile.** `tools/build.py --run` passes `-nosplash` to the game (marked STOPGAP there), so the
maintainer boot skips the splash; `./run.sh` does not.
