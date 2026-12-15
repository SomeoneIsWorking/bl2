---
id: 0011
title: New Game's intro movie and level load cost many times real time
status: open
symptom: MegaIntro.bik (316 s of video) took about 60 min to play to its end; Glacial_P took 3.5 to 4 min to load behind it
state_items: [S004, S005]
tags: [performance, movie, loading]
created: 2026-12-15
updated: 2026-12-15
---

## What happens

These are wall-clock times from the 0008 runs on 2026-12-15. They used a bl2native built at 17:51
from main 9f001c0 plus the bug-report agent's uncommitted work, with win32-guest b36c04f and
`BL2_RETAIL_MOVIES=1`. The machine was shared, with a load average of 20 to 95, so they are rough:

- `MegaIntro.bik` is 9480 frames at 29.97 fps (1280x720), 316 s of real time. Played to its end
  on a profile's first New Game, it reached Class Select about 60 min after New Game (21:04:56 to
  about 22:04:45, load 20 to 95).
- On the next New Game, the game refused the skip ("Loading...") while `Glacial_P` loaded, which took
  3.5 to 4 min after New Game (load 19 to 32).
- Earlier figures, also wall time: issue 0008 measured about 10 decoded frames a second on the
  render thread, with Bink 2's decoder in `bink2w32.dll` taking 85% of that thread. Wwise's
  AK::EventManager thread took about 45% of another core.

## To do

Measure this with the `perf-units` skill before any change: instructions retired per guest thread
(render thread, game thread, Wwise, streaming) for the intro and for the level load, compared
between builds against their run-to-run spread. Wall time on this machine moves with other
projects' load. Not investigated yet.
