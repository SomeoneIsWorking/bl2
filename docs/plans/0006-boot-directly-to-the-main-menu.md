---
id: 0006
title: Boot directly to the main menu
status: in-progress
created: 2026-12-08
---

The user, 2026-12-08: "Why don't you skip the intro? One of the goals is to boot directly to the
main menu anyway."

The product starts on the main menu: no logo movies, no press-start screen, no attract movie
(G1). The New Game intro cinematic is not part of the boot; only the agent's key presses reached
it.

## Design

1. The logo movies: the exe reads UE3's own `-nostartupmovies` switch.
2. The press-start screen (`WillowGFxMoviePressStart`): no switch skips it. A key makes the movie
   play its "out" frame, whose `extContinue` calls `BeginStartupProcess()` (DLC search and the other
   startup steps, then `ContinueToMenu()`). The game's own `ConditionalSkipToMenu()` reads
   `<Registry:GoStraightToMainMenu>`, set only on return from a game, and skips the startup steps
   with it, DLC search included. The port is to call `BeginStartupProcess()` itself once the title
   screen is ready (`extBeginWait`), as the community "Quick Startup" mod does; that needs UE3's
   script-call entry (`UObject::ProcessEvent`) and the function located in the exe. (openbl2
   `docs/frontend-flow.md`, `docs/menu-boot-spine.md`.)

## Progress

- Step 1 shown: with `-nostartupmovies` (`title::kBootArguments`), the first frame comes at 50 s
  and "Press any key" is on screen at 60 s, with no logo movie.
