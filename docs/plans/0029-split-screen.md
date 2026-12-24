---
id: 0029
title: Two players on one screen
status: planned
created: 2026-12-24
---

# 0029 - Two players on one screen

Asked for 2026-12-24: split screen, which the console versions have and the PC version does not offer.

## What the PC version still holds

Read from its packages and executable, not yet run:

- The mode's switch: `WillowGameViewportClient.IsPCSplitscreenEnabled` and `SetPCSplitscreenEnabled`, native functions
  that read and write one global (0x1ad0bf0) nothing else in the executable touches. The one script that asks is
  `WillowGameViewportClient.PlatformSupportsSplitscreen`; `WillowPlayerController.DebugEnablePCSplitscreen` sets it.
- Joining and leaving: `WillowPlayerController.SplitScreenJoin`, `ServerSplitScreenJoin`, `ClientSplitScreenJoin`,
  `SplitScreenLeave`; `SplitscreenHelper` runs them from the main menu (`FrontendGFxMovie.HandleSplitscreenJoinAttempt`,
  `AddSplitscreenPlayer`, `OnSplitLeaveClicked`), and the pause menu leaves through the same.
- The picture: `GameViewportClient.SetSplitscreenConfiguration` and its layouts side by side and one above the other,
  the view angles for each (`FOVScalar_*Split_*` in DefaultGame.ini), and the video settings that `SystemSettingsSplitScreen2`
  lowers. `MAX_SPLITSCREEN_PLAYERS` is 2.

The known community ways run two copies of the game. The port owns the runtime, so it can use the game's own mode, which
costs one copy's memory and simulates the world once.

## Design

1. Turn the switch on at start and see what a second controller's Start button does on the main menu and in a level.
2. Two input devices: the runtime gives the game two XInput controllers, or keyboard and mouse for the first player and a
   controller for the second.
3. The second player's profile and save: a character of their own from the same save folder, without a second Steam
   account.
4. A video option for the layout, side by side by default on a wide screen, beside the port's other options.
5. What the PC version never drew split: menus, inventory, the texture pack's memory, the port's own pages, the physics
   renderer's particles in both views.

Open: whether the PC menus' layouts, made for the mouse, fit half a screen.
