---
id: 0051
title: Choosing which device plays for which player
status: planned
created: 2026-12-26
---

# 0051 — Choosing which device plays for which player

Asked for 2026-12-26 with split screen ([0029](0029-split-screen.md)): Start on the pad of someone who plays alone with mouse and
keyboard makes them player two without a question.

## Design

- Start on a device that plays for nobody yet, or for a player who last used another one, asks: go on as player one, or join as
  player two. The device that asked answers.
- A page "Players and controllers", in the options and the pause menu, lists the keyboard with the mouse and each gamepad with the
  player it plays for. A change counts at once, in play too: a gamepad from one player to the other, the keyboard to player two.
- A device that is moved shows itself: its row lights up when a button on it is pressed.
- One that is unplugged keeps its player for when it comes back; the game pauses if that player has no other.

X-Men Legends II's port wants such a page too, so what assigns devices to players is kept apart from this game's page.

## Open

- Whether the game takes keyboard and mouse for its second player, or the port has to turn them into a gamepad's input.
