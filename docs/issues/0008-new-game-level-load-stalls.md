---
id: 0008
title: New Game's intro movie plays at a third of real time, and the game waits for it
status: investigating
symptom: after New Game, MegaIntro.bik plays for many minutes and the level never appears; no key skips it
state_items: [S004]
tags: [loading, movie, performance]
created: 2026-12-08
updated: 2026-12-09
---

## What happens

The load does not stall. On bl2 5db1729 with x86port af4ecf5, New Game opened `Glacial_P.upk`
at 140 s and its last package, `Glacial_Tundra.upk`, at 206 s. After that the game thread keeps
ticking: it waits in FFrameEndSync (`FUN_00f34ae0`) on the render thread and sleeps in the frame
limiter (`FUN_00f35410`). It is waiting for the movie to end.

`MegaIntro.bik` is 9480 frames at 29.97 fps (1280x720), 316 s of real time. Its subtitles
(`MegaIntro.txt`) follow movie time. The port decodes it on the render thread at about 10 frames
a second, so it would take about 16 minutes. The earlier reading that it "loops" came from the
globe shot, which recurs in the movie. In one run the live movie object showed frame
2505 of 9481 after about 450 s of playback, slowed by machine load.

## Speed

- Fixed: x86port af4ecf5. The XMM forms of MOVQ and MOVD went through `simd_call`, about 40% of
  the render thread's samples. Presents went from 6/s to 10/s.
- Open: the render thread is now 85% translated code (Bink 2's decoder in `bink2w32.dll`,
  `0x10a8xxxx`). Wwise's AK::EventManager thread (`0x1058`, start `0x01315cf0`) takes about 45%
  of another core.

## Why no key skips it

`GFullScreenMovie` (`0x01acafb0`, made by `FUN_005afa30`) gives keys to its viewport-client
InputKey (`FUN_005ab2b0`, vtable `0x0167ea88` slot 5). On a release of Escape, LeftMouseButton or
XboxTypeS_Back/A/Start it skips only while `[movie+0x64]` is set. GameThreadPlayMovie
(`FUN_005b0b30`, slot 4) sets that flag only when the name is in `SkippableMovies` and the mode
lacks bit 0x400. MegaIntro is in the list, but the live mode is 0x400. That bit comes from the
native at `0x0116deb0` (vtable `0x018749b0`), whose fourth argument sets 0x400: the game plays
this movie as unskippable on purpose. Plan 0007 owns making it skippable.
