---
id: 0008
title: New Game's intro movie plays at a third of real time, and the game waits for it
status: resolved
symptom: after New Game, MegaIntro.bik plays for many minutes and the level never appears; no key skips it
state_items: [S004]
tags: [loading, movie, performance]
created: 2026-12-08
updated: 2026-12-15
---

## What happens

The load does not stall. On bl2 5db1729 with x86port af4ecf5, New Game opened `Glacial_P.upk`
at 140 s and its last package, `Glacial_Tundra.upk`, at 206 s. After that the game thread keeps
ticking: it waits for the render thread at the end of the frame (`FUN_00f34ae0`) and sleeps in the frame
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

`g_FullScreenMovie` (`0x01acafb0`, made by `FUN_005afa30`) gives keys to its viewport-client
InputKey (`FUN_005ab2b0`, vtable `0x0167ea88` slot 5). On a release of Escape, LeftMouseButton or
XboxTypeS_Back/A/Start it skips only while `[movie+0x64]` is set. FullScreenMovie_Play
(`FUN_005b0b30`, slot 4) sets that flag only when the name is in `SkippableMovies` and the mode
lacks bit 0x400. MegaIntro is in the list, but the live mode is 0x400. That bit comes from the
native at `0x0116deb0` (vtable `0x018749b0`), whose fourth argument sets 0x400: the game plays
this movie as unskippable on purpose. Plan 0007 owns making it skippable.

## What the game waits on (static)

Read from WillowGame.upk with `tools/upk.py` and from the exe with Ghidra; no run.

- New Game is `WillowGameInfo.StartNewGame`. It calls `ClientPlayIntroMovie` on each player
  controller and then opens the level, so the level loads while the movie plays.
- `WillowPlayerController.ClientPlayIntroMovie` calls `SetLoadingMovieSkipEnabled(false)` and reads
  profile setting 106 (`WPS_IntroMovieViewed`, [profile](../../external/bl2-decomp/docs/notes/profile.md)). It sets 106 to 1 and
  asks for a profile write. Then it starts the movie as a loading movie (`WillowShowLoadingMovie`) and
  calls `ClientPlayBinkMovie(IntroMovieName, bStreamed, bLooping, bForceNoSkip)`. `bForceNoSkip` is a
  local set from the setting being 0 (the token scan shows `local = (setting == 0)`). Under it are
  checks for the primary player, a single player and a non-developer name.
- The native `execClientPlayBinkMovie` (`FUN_01299d00`) calls vtable `+0x6d8`, which is `0x0116deb0`.
  `0x0116deb0` turns `bForceNoSkip` into mode bit 0x400 for `g_FullScreenMovie` (vtable `+0x10`). So
  the intro is unskippable only while `WPS_IntroMovieViewed` is 0, that is, on the first New Game.
  Before 0009 no `profile.bin` was kept, so every New Game on the port was a first one. The profile
  kept since then still holds 106 = 0 because no New Game has run with it. The next New Game should
  write 1, and the one after it should play MegaIntro as skippable through `SkippableMovies`. This
  has not been run yet.
- What holds the game afterwards is `CharacterSelectionReduxGFxMovie.Start`. It calls
  `CheckIntroMovieComplete`, which re-arms itself on a 0.1 s timer while
  `IsBinkMoviePlaying(IntroMovieName)` is true. Only after that does it go on to
  `ServerPlayerOpenedCharacterSelect` and the loading notification. The native
  `execIsBinkMoviePlaying` (`FUN_01298dd0` -> `FUN_01167560`) asks `g_FullScreenMovie` (`0x01acafb0`,
  vtable `+0x20`) whether the named movie is playing. The game therefore waits for the Bink decode on
  the render thread to reach the movie's last frame, not for anything in the level load. The
  movie's decode speed is the whole wait.

## Shown in runs (2026-12-15)

Both runs used `BL2_RETAIL_MOVIES=1`, so the game's own skip rule applied, and
`BL2_TRACE_CALLS=116deb0,5b0b30`. The bl2native was built at 17:51 from main 9f001c0 plus the
bug-report agent's uncommitted work, with win32-guest b36c04f. The load average was 20 to 95 on a
shared machine, so the times are rough.

- Run A started with `WPS_IntroMovieViewed` (106) = 0. New Game called `0x0116deb0` with
  `bForceNoSkip` = 1, and FullScreenMovie_Play got mode `0x400`. Escape, pressed three times at the
  start and once 44 min in, did nothing. MegaIntro played to its end, and Class Select showed about
  60 min after New Game. The profile on disk kept 106 = 0 while the movie played. The game wrote 106 = 1
  to `profile.bin` when Class Select's Quit took the game back to the main menu, about 4 min after
  Class Select. A Quit from the menu then hung after "Exiting.": the guest main thread sat in
  WaitForSingleObject until the process was stopped. That is not part of this issue.
- Run B was a relaunch that read 106 = 1. New Game called `0x0116deb0` with `bForceNoSkip` = 0, and
  the play mode was `0x0`. While `Glacial_P` loaded, Escape showed "Loading..." and the movie went on.
  The game refuses the skip until the level has loaded, which took 3.5 to 4 min. After that, Escape
  showed "Press Escape to skip" (`ConfirmSkipMovies`), a second Escape ended MegaIntro, and Class
  Select followed at once, about 5.5 min after New Game. Quit exited with 0.

## Fix

The game waits for MegaIntro's last frame because it plays the movie unskippable on the first New
Game of a profile, as Windows does. The port made every New Game the first one: before 0009 no
`profile.bin` was kept, so `WPS_IntroMovieViewed` was always 0. Since win32-guest b36c04f (issue
0009) the profile keeps 106 = 1 after the first viewing. From then on the game's own
`SkippableMovies` path skips MegaIntro once the level has loaded. On the first New Game, the port's
default `skippable_movies_override` (plan 0007) still lets Escape end it. Bink decoding is still
slow (S004 performance): an intro that is not skipped takes about 10 times its 316 s under this load.
