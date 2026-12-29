---
id: 0054
title: Auto resolution follows the window as it changes
status: planned
created: 2026-12-29
---

# 0054 - Auto resolution follows the window

Asked for 2026-12-29, for all ports. Auto is the default already ([0019](0019-resolutions-that-follow-the-display.md)), but it is the
primary screen's size, read once at start.

- Auto is the window's size in real pixels, and follows it while the game runs: a resize, full screen on or off, another display, another
  display scaling.
- Where an upscaler is on, its output has the window's size and the game draws at the size its quality needs. The port has none yet.
- A size the player chose stays as it is.

Order: after the once-a-minute stutter and the page for players and controllers ([0051](0051-which-device-plays-for-whom.md)).
