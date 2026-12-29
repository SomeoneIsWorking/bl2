---
id: 0056
title: A bug report carries a short recording of what went wrong
status: planned
created: 2026-12-29
---

# 0056 — A bug report carries a short recording

Asked for 2026-12-29, for all projects. The bug report ([0010](0010-in-game-bug-report.md)) has a picture and the log; a fault that moves or
is heard needs the seconds before it.

- Lucent's `clip_recorder` keeps the last 10 to 15 seconds, small pictures and sound, on its own thread. The shared bug report form
  plays them and attaches them when the player agrees.
- The pictures come from the presented frames, the sound from the audio mix, both copied without holding up the game.
- What it costs is measured on the Ally and on a phone or tablet, on against off; where it costs frames it takes smaller or fewer
  pictures.

Order: after Auto resolution ([0054](0054-auto-resolution-follows-the-window.md)).
