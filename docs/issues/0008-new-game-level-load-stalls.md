---
id: 0008
title: New Game's intro movie plays at a third of real time, and the game waits for it
status: investigating
symptom: after New Game, MegaIntro.bik plays for many minutes and the level never appears; no key skips it
state_items: [S004]
tags: [loading, movie, performance]
created: 2026-12-08
updated: 2026-12-15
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

## What the game waits on (static)

Read from WillowGame.upk with `tools/upk.py` and from the exe with Ghidra; no run.

- New Game is `WillowGameInfo.StartNewGame`. It calls `ClientPlayIntroMovie` on each player
  controller and then opens the level, so the level loads while the movie plays.
- `WillowPlayerController.ClientPlayIntroMovie` calls `SetLoadingMovieSkipEnabled(false)` and reads
  profile setting 106 (`WPS_IntroMovieViewed`, [RE/profile.md](../RE/profile.md)). It sets 106 to 1 and
  asks for a profile write. Then it starts the movie as a loading movie (`WillowShowLoadingMovie`) and
  calls `ClientPlayBinkMovie(IntroMovieName, bStreamed, bLooping, bForceNoSkip)`. `bForceNoSkip` is a
  local set from the setting being 0 (the token scan shows `local = (setting == 0)`). Under it are
  checks for the primary player, a single player and a non-developer name.
- The native `execClientPlayBinkMovie` (`FUN_01299d00`) calls vtable `+0x6d8`, which is `0x0116deb0`.
  `0x0116deb0` turns `bForceNoSkip` into mode bit 0x400 for `GFullScreenMovie` (vtable `+0x10`). So
  the intro is unskippable only while `WPS_IntroMovieViewed` is 0, that is, on the first New Game.
  Before 0009 no `profile.bin` was kept, so every New Game on the port was a first one. The profile
  kept since then still holds 106 = 0 because no New Game has run with it. The next New Game should
  write 1, and the one after it should play MegaIntro as skippable through `SkippableMovies`. This
  has not been run yet.
- What holds the game afterwards is `CharacterSelectionReduxGFxMovie.Start`. It calls
  `CheckIntroMovieComplete`, which re-arms itself on a 0.1 s timer while
  `IsBinkMoviePlaying(IntroMovieName)` is true. Only after that does it go on to
  `ServerPlayerOpenedCharacterSelect` and the loading notification. The native
  `execIsBinkMoviePlaying` (`FUN_01298dd0` -> `FUN_01167560`) asks `GFullScreenMovie` (`0x01acafb0`,
  vtable `+0x20`) whether the named movie is playing. The game therefore waits for the Bink decode on
  the render thread to reach the movie's last frame, not for anything in the level load. The
  movie's decode speed is the whole wait.
