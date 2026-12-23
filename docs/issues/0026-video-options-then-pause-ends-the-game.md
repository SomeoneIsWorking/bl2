---
id: 0026
title: The game ends some time after an options page was open
status: resolved
symptom: the game closes when the menu opens or closes, after an options page was open; the log says SystemSettings_ConsoleCommand, guest pointer is unmapped
state_items: [S009]
tags: [menu, options, crash]
created: 2026-12-23
updated: 2026-12-23
---

Found 2026-12-23 on the Fedora PC by opening and closing the pause menu after the Video page had been open; there since the
port's own Resolution page (plan 0019).

`DisplayMenu` remembers the options page's `WillowSystemSettings` to read the size that waits for the player's yes. The
engine collects that object once the page is closed, and the next system setting to be written made the port read its memory,
which could be gone. Each read now accepts that the memory is gone.

Shown 2026-12-23: the same steps, the Video page and then pauses in the level, run on.
