# The UE3 splash screen does not run

**Observed.** With the splash on, the boot stops on thread 0x1050 at
`unimplemented import GDI32.dll!GetStockObject called from 0x0068b3dc`.

**Cause.** `FUN_0068b950` (UE3's `appShowSplash`) skips the splash only on `-NOSPLASH`; otherwise it
starts `FUN_0068b330` on its own thread. That thread registers `SplashScreenClass` with a stock
brush, loads the splash bitmap from a file (`LoadImageW(..., IMAGE_BITMAP, LR_LOADFROMFILE)`),
creates a `WS_POPUP | WS_BORDER` window on that thread, makes two fonts from `DEFAULT_GUI_FONT`,
and paints the bitmap and its progress text through GDI from its own message loop.

**Needed.** In win32-guest: GDI objects (stock objects, DIB bitmaps from BMP files, fonts,
`GetObjectW`), a device context that draws into the host window, and windows and message pumping
on a thread other than the main thread, whose events SDL delivers only to the main thread.

**Meanwhile.** `tools/build.py --run` passes `-nosplash` to the game (marked STOPGAP there), so the
maintainer boot skips the splash; `./run.sh` does not.
