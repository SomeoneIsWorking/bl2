---
id: 0035
title: On the PC the desktop's pointer is not held by the game
status: open
symptom: the desktop's own pointer and the game's cursor are two, and a turn of the view may stop where the pointer meets the screen's edge
state_items: [S005]
tags: [input, windows]
created: 2026-12-24
updated: 2026-12-24
---

Found 2026-12-24 while reading how the mouse reaches the game, not yet seen by a player: nothing puts SDL's window into relative mouse
mode while the game steers the view, or hides the desktop's pointer while the game draws its own.

To do: see it on the PC, then hold the pointer while the game asks for it (win32-guest).
