---
id: 0019
title: The game's own resolution and window mode settings follow the display
status: done
created: 2026-12-23
---

# 0019 - Resolution and window mode

Asked for 2026-12-23: the game's Resolution and Window Mode settings often show "undefined". Replace them in the
game's own menu: no list of pixel sizes but 720p, 1080p and so on, as wide as the screen's shape makes them, with
Auto, the screen's own size, as the default.

## Why they show "undefined"

The game marks the current choice only when the current size is one of the display's modes
([options menu](../../external/bl2-decomp/docs/notes/options-menu.md)). A window, a scaled desktop or a size from
elsewhere leaves a choice past the end of the list.

## Design

- **Resolution**: Auto, then 720p, 900p, 1080p, 1440p, 2160p and 4320p up to the screen's height, each with the
  screen's shape (1080p is 1920x1080 on a 16:9 screen, 2580x1080 on 3440x1440) (`title::DisplayModes`).
- **Window Mode**: Fullscreen or Windowed. Full screen is a borderless window over the whole display that the picture
  is scaled to, so any resolution works and the display's mode never changes. The game's third mode, "Fullscreen
  windowed", is the same thing and goes.
- A window keeps the resolution when it fits the desktop, else it takes the largest listed one that does.
- Sizes are the display's real pixels, also on a scaled desktop (`ProcessOptions::display_modes` in win32-guest).
- The choice is the port's own setting (`settings.json` beside the guest profile), handed to the game at start on its
  command line; the game's saved size no longer counts.
- `title::display_overrides` fills the two pages as the game opens them; its rows, Apply button and 15-second
  confirmation stay.
- `BL2_RETAIL_RESOLUTIONS=1` gives the game's own lists back; `BL2_SCREEN=WIDTHxHEIGHT` sets the screen the game sees.

Known limits: the display is read once, at start, and the primary one counts.

## Progress

2026-12-23, driven through the menu:

- 3440x1440, hidden, host CPU: the page opens on Auto and lists 720p to 1440p; 1080p draws 2580x1080. No and the
  15-second time-out go back; Yes is saved. Windowed 1080p opens a 2580x1080 window.
- 2560x1440, shown in a headless Gamescope, JIT: the saved 1080p window comes back after a relaunch as 1920x1080. 720p
  full screen, Auto, and 1080p set from the pause menu inside a level all draw.
- A virtual KWin at 2.5x scale (9600x5400 pixels): 1080p fills the display; windowed it is 1920x1080 real pixels.

Applying a size used to end the game: d3dx9 was handed a stale stand-in for a new surface. Fixed in win32-guest
(`HostProxies::forget_host`).
