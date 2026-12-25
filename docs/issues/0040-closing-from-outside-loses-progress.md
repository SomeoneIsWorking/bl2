---
id: 0040
title: Closing the game from outside loses the progress since the last save
status: investigating
symptom: swiping the app away on Android, or Alt+F4 on the PC, ends the game without saving
state_items: [S023]
tags: [android, pc, saves]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player, on the phone.

## Cause

The game saves at its stations, on a mission's turn-in and on "Save and quit" only.

## Fix

`title::leaving_save` runs the player's own `SaveGame`, as "Save and quit" does, when the window is told to close and when the app is about to
leave Android's screen, which comes before it is swiped away. SDL holds the game's thread as soon as the app leaves, so win32-guest
hands that one event over from within SDL's own call. The file is written when `SaveGame` returns: 45 ms on the tablet.

Seen 2026-12-25: the PC's window closed as a window manager does it, and the app put behind another on the tablet, each with a save
written by then, on the tablet with the pause menu open too.
