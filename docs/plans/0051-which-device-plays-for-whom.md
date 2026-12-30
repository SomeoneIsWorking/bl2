---
id: 0051
title: Choosing which device plays for which player
status: in-progress
created: 2026-12-26
---

# 0051 — Choosing which device plays for which player

Asked for 2026-12-26 with split screen ([0029](0029-split-screen.md)): Start on the pad of someone who plays alone with mouse and
keyboard makes them player two without a question.

## Design

- Start on a device that plays for nobody yet, or for a player who last used another one, asks: go on as player one, or join as
  player two. The device that asked answers.
- The options' controller page, also in the pause menu, lists the keyboard with the mouse and each gamepad with the player it plays
  for: player 1, player 2 or nobody. A change counts at once, in play too: a gamepad from one player to the other, the keyboard to player two.
- One that is unplugged keeps its player for when it comes back; the game pauses if that player has no other.

X-Men Legends II's port wants such a page too, so what assigns devices to players is kept apart from this game's page.

## How

Lucent's `player_devices` keeps who plays with what and decides about Start; `player_seats` reads the devices, moves gamepads between
XInput's users and hands the keyboard's and mouse's input to the second player; `question` asks in the game's own dialog;
`option_rows` adds the rows. The game takes keyboard and mouse for its second player as they are: only the controller number of the
input has to change.

## Shown

On the ROG Ally with a simulated controller, 2026-12-29: Start asks in the main menu and in a paused level, and joining from there; keyboard
and controller swapped on the page, both ways; mouse and keyboard turning, walking and opening the map for player 2 while the stick
turns player 1's view, each with their own buttons in the prompts.
A device given to player 2 on the page brings them in once the options are closed, and the keyboard leaves the options with Escape
while it is player 2's.

On a desktop PC with a simulated controller, 2026-12-30: the same from the pause menu in a level, with the text under the list
staying when one choice moves two devices; split screen with player 1 on the controller and player 2 on the keyboard; unplugging
player 1's only controller opens the pause menu, and plugged in again it is player 1's and closes it.

## Left

- Real controllers.
- The pause menu while player 2 has the keyboard: its line of buttons names X for player 2's options, and nothing player 2 has
  opens them.
