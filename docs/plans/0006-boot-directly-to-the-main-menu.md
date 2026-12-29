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
   script-call entry (`UObject_RunFunction`) and the function located in the exe. (openbl2
   `docs/frontend-flow.md`, `docs/menu-boot-spine.md`.)

## Progress

- Step 2 shown: an override of `UObject_RunFunction` (`0x00592bd0`) sees the title screen raise
  `extBeginWait` and, once that event returns, calls the movie's own `BeginStartupProcess()` through
  UObject_RunFunction (`bl2::title::startup_without_press_start`; `BL2_RETAIL_PRESS_START` turns it
  off). With no key pressed the main menu shows about 75 s after launch (about 56 s on the later JIT,
  kernel and file-path work) and works (S005). Left: the
  title screen and its loading frame still show from about 45 s until the startup steps finish.
- Step 1 shown: with `-nostartupmovies` (`title::kBootArguments`), the first frame comes at 50 s
  and "Press any key" is on screen at 60 s, with no logo movie.
- 2026-12-26, asked for again after playing on the tablet: the main menu follows the start picture, with nothing between. `app::StartPicture`
  covers every frame with the game's own start picture (`WillowGame/Splash/PC/Splash.bmp`) and a moving bar until the main menu takes
  input and its frame is lit; on Android the app's own start screen stays that long instead. After three minutes it gives way whatever
  shows. `BL2_RETAIL_PRESS_START` shows the title screen again.
  Shown on the Ally, a picture each second from the first frame: the start picture for 27 s, then the menu.
