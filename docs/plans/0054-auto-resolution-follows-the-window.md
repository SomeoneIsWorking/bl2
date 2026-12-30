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

Works on the ROG Ally, main menu, 2026-12-29 (`DisplayMenu::follow`): a window made 1003x701, 800x600 and 1280x600 from outside gave
pictures of 1000x696, 800x600 and 1280x600, the menu whole in each; back to full screen it was the display's 1920x1080 at once.

The second change crashed the game at first. The game's Direct3D objects have stand-ins in win32-guest, and that of a texture freed
with its surface stayed; a new surface at the same address got it, and with it a texture's methods. Any level change could have met it.
Fixed there; 11 changes in a row went through.

A change used to stop the game for 3 to 8 seconds. Nearly all of it was the game's crossplay friends overlay: it reads some 170 pictures
through D3DX, and again after every device reset, whether it was opened or not. The port has no service to sign it in to, so it is left
out (`no_crossplay_overlay_overrides`). 2026-12-30, the longest frame of each change: 71 to 101 ms in the main menu and 104 to 148 ms
in a level, once 499 ms, both once loaded; windowed and full screen, the picture right after them. The start is spared the same work.

A window as large as the display, as Gamescope makes them, never came to rest: the game shrinks a window that has no room for its frame
on the screen, the port took that for a new wish, and window and picture changed each other three times a second. A size that comes from
the window itself is no longer shrunk (`room_for_windows`); on the desktop PC, 2026-12-30, each change came to rest in one step.

The first change after a load still took 1.4 to 10 seconds, and 25 with the drive busy: the game waited for every texture on order, about a
gigabyte after a level load. It no longer waits (`resize_while_streaming_patches`). On the desktop PC, 2026-12-30: 13 changes in the
seconds after a load took 56 to 453 ms each, the pictures right during and after them, and quitting right after a load 2.8 s.

## Left

- Not tried: maximizing by hand, another display, another scaling, the video page's 15-second question, the mouse in menus after.
- The "screen" frame rate limit is still the primary display's at start.
- Android: Auto is a height for the graphics chip there, and a split or folded screen is not followed.
