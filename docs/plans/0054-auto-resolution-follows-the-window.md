---
id: 0054
title: Auto resolution follows the window as it changes
status: in-progress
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

## How

- The game reads its screen once, at start, so the port keeps that current (`g_ScreenWidth` and its neighbours, the list of modes) when
  the window is on another display.
- Windowed and on Auto, the window can be dragged to any size from 640x480. Once its size has stood still for a quarter of a second the
  game gets it through its own `SetRes`. Its picture has sides that are multiples of 8, and the window takes that size too, so nothing is
  scaled; a maximized window keeps its own size and the picture is stretched by at most 7 pixels.
- Full screen, a choice is worth the size it has on the display the window is on. On Auto, full screen on or off gives the display's
  size or the window's, not the other's.
- While the video page still asks whether to keep a new size, nothing follows.
- A fixed choice keeps its window's size: it cannot be dragged.

## Progress

Written 2026-12-29 (`DisplayMenu::follow`, and win32-guest's `HostWindows::let_resize`, `free_pixels`, `display_pixels_of`,
`Desktop::change_screen`), not built or run yet, so not on `main`.

To see in the game: dragging, maximizing, full screen both ways, another display, another scaling, the 15-second question, and the
mouse in the menus after each.

## Left

- The "screen" frame rate limit is still the primary display's at start.
- Android: Auto is a height for the graphics chip there, and a split or folded screen is not followed.
