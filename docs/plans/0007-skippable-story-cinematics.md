---
id: 0007
title: Story cinematics can be skipped
status: in-progress
created: 2026-12-08
---

The user, 2026-12-08: "You can make the story cinematics skipable too".

A story cinematic (New Game's intro movie, and the others the story plays) ends on a key press and
the game continues from where the cinematic would have left it.

## Design

What the game already has (`WillowGame/Config/DefaultEngine.ini`, `[FullScreenMovie]`): Bink movies
named in `SkippableMovies` end on a key, and those also in `ConfirmSkipMovies` ask for a second
press first (`BinkSkipDelay=0.5`, `BinkSkipTimeout=5.0`). New Game's intro is `MegaIntro.bik`,
listed in both. The other story movies in `WillowGame/Movies` (`Ep03_VanOwenA..C`,
`Ep10_AngelEvent`, `Ep10_JackProjector`, `Ep13_Recap`, `Ep16_Mordecai`, the `TC_*` and `SQ_*`
movies) are not listed.

1. Make the game's own skip work in the port. The skip input does reach the movie: its InputKey
   (`FUN_005ab2b0`) skips on a release of Escape, LeftMouseButton or XboxTypeS_Back/A/Start (not
   Enter). It ignores them because the game plays MegaIntro with mode bit 0x400, which makes
   FullScreenMovie_Play (`FUN_005b0b30`) leave the skippable flag `[movie+0x64]` clear even for a
   listed movie (issue 0008). The bit comes from the native at `0x0116deb0`, whose fourth argument
   sets it. The port has to clear that bit for the story movies: an override at the play call,
   not an edit of the install.
2. Make the unlisted story movies skippable the same way, by adding them to the movie list the
   game reads, from the port and without editing the install.

## Progress

- Step 1 shown (win32-guest af13767): `bl2::title::skippable_movies_override` owns
  FullScreenMovie_Play's skip decision. It clears mode bit 0x400, so `SkippableMovies` alone decides,
  and Escape ends MegaIntro on Class Select. `BL2_RETAIL_MOVIES=1` runs without it.
- Step 2 open: add the unlisted story movies.
- The game's own rule (issue 0008): `ClientPlayIntroMovie` plays MegaIntro unskippable only while
  profile setting 106 (`WPS_IntroMovieViewed`) is 0, and then sets it to 1. Since the profile is kept
  (issue 0009), a second New Game with `BL2_RETAIL_MOVIES=1` gets play mode `0x0`. Escape then skips
  MegaIntro through `SkippableMovies` and `ConfirmSkipMovies` ("Press Escape to skip", then a second
  press) once the level has loaded. Windows does the same. For MegaIntro, the override is therefore
  needed only for a profile's first New Game, which is the one place where the port's rule (S010)
  still differs from Windows. Step 2 is unaffected: the unlisted story movies are not in
  `SkippableMovies`, so they need the port whatever the profile holds.
