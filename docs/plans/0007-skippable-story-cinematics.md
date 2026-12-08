---
id: 0007
title: Story cinematics can be skipped
status: planned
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

1. Make the game's own skip work in the port: Enter every 2 s through the first part of
   `MegaIntro` did not skip it, so the movie player's skip input does not reach the guest. To find:
   which input it reads (the exe names `SkipMovie`, `SkipBinkMovieCommand`, `SkipMovieGlyph`).
2. Make the unlisted story movies skippable the same way, by adding them to the movie list the
   game reads, from the port and without editing the install.

## Progress

Nothing shown yet.
