---
id: 0024
title: The Framerate setting is a plain limit that follows the display
status: done
created: 2026-12-23
---

# 0024 - Frame rate limit

Raised 2026-12-23: the game's Framerate row says "Smoothed 22-62 FPS", which tells a player nothing and holds the game to
62 frames a second on a faster display.

Unreal Engine 3's smoothing limits the rate to a running average of the last frames, between 22 and 62. The row's other
choices are fixed limits (30, 50, 60, 72, 120) and none.

## Design

- The row, still named Framerate, offers the screen's own rate (the default, shown as "Screen (144 FPS)") and, on a display
  faster than that, 60 FPS (`title::FrameRates`). Nothing is smoothed, and there is no unlimited: it only loads the GPU.
- VSync is always on (the game's own `-vsync`) and its row is gone. It was off by default, and a full-screen picture
  can tear without it.
- The limit for the screen's rate stands 2 above it, as the game's 62 did for 60: at the very rate it would now and then miss a refresh
  that VSync waits for.
- The choice is the port's own (`settings.json`). `title::display_overrides` puts it where the game looks for a limit from its command
  line, before its own setting (`GameEngine_GetMaxTickRate`), so it holds from the first frame and changes at once.
- `BL2_RETAIL_RESOLUTIONS=1` gives the game's own list back, as for the resolutions.

Known limits: 60 FPS on a display whose rate is no multiple of it (144) shows some frames longer than others. The display is read once, at start, and the primary one counts.

## Progress

2026-12-23, host CPU, shown in a headless Gamescope: at 144 Hz the row opens on Screen (144 FPS), offers 60 FPS, and the game went
past 62 to 80 on a loaded machine; at 60 Hz the row has the one choice. DXVK presents with FIFO, where it was immediate
before. A hidden run has no VSync: its window is never on screen and hears of few refreshes (20 a second).
