---
id: 0029
title: Two players on one screen
status: in-progress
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

## Progress

2026-12-25, on the Ally at 1080p with two controllers (steps 1 to 4):

- The switch is one global, and what then stood in the way was the Steam service, which knows one player: the join waited
  for a sign-in page that does not exist, and leaving waited for a profile that is only reported to the first player.
  `split_screen` answers both. The second player's own settings are in `profile2.bin` beside the first's
  (bl2-decomp docs/notes/split-screen.md).
- Seen: joining and leaving in the main menu and in the middle of a level, the second player's character picked from the
  same folder, both characters saved when the first player quits, the map, inventory and skills open in each half at once,
  shots and their smoke in both views.
- The layout is the game's own SPLITSCREEN ORIENTATION row, which the PC's video page leaves out. The port keeps the choice,
  since the profile says "horizontal" for a player who never saw it. It changes at once, in play too. A screen the game does
  not count as wide always has the views one above the other.
- 60 frames a second in both layouts at the start of A Dam Fine Rescue, the display's limit.
- The PC menus fit: the status menu draws whole in a half when side by side, and crops at the top and bottom, following the
  cursor, when one above the other.

Open: keyboard and mouse for the first player with one controller for the second; vendors; the prompts' controller names
while the first player uses the keyboard.
