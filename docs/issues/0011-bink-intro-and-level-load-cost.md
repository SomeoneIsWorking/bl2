---
id: 0011
title: New Game's intro movie and level load cost many times real time
status: open
symptom: MegaIntro.bik (316 s of video) took about 60 min to play to its end; Glacial_P took 3.5 to 4 min to load behind it
state_items: [S004, S005, S012]
tags: [performance, movie, loading]
created: 2026-12-15
updated: 2026-12-16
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

## Movie sound's cost (2026-12-16)

These are counts of user-space instructions retired per thread (`perf stat --per-thread -e
instructions:u`). They run over MegaIntro's frames 50 to 300, counted by the calls of `0x00595660`
(the movie player's per-frame call into `_BinkDoFrame@4`, with `BL2_TRACE_CALLS=0x00595660`). The
runs are hidden, on a fresh guest profile with `BL2_RETAIL_MOVIES=1` and win32-guest d4a76f2. Each
run's host threads are named `guest-<id>`, and guest ids follow creation order. "Sound" is Bink
opening its own DirectSound device, and "silent" is `BL2_SILENT_MOVIES=1` (DirectSoundCreate fails
with DSERR_NODRIVER). There were three runs of each, interleaved.

| Thread (start routine) | Sound, 3 runs | Silent, 3 runs | Change |
| --- | --- | --- | --- |
| movie and render thread (`guest-1060`, `0x004d3620`) | 165.33, 165.18, 163.77 G (spread 0.95%) | 168.45, 168.66, 168.62 G (spread 0.12%) | -2.3%, with sound cheaper |
| Bink's own threads (`0x10aac730`: two with sound, one silent) | 112, 242, 116 M | 16.5, 16.0, 16.2 M | +100 to +225 M, 0.4 to 0.9 M a frame |
| SDL's audio thread (dummy driver, paced by wall time) | 231, 575, 242 M | 205, 446, 340 M | inside the spread |
| whole process | 181.30, 181.93, 176.43 G (spread 3.1%) | 185.49, 185.78, 189.43 G (spread 2.1%) | -3.9% |

- Movie sound costs nothing measurable. Bink's sound threads add under 0.15% of the process, and
  the movie thread retires 2.3% fewer instructions over the same frames with sound. That drop is
  beyond both spreads, but its cause is not investigated. Bink may pace its decode to the audio
  clock, and it stops and restarts its buffers when decoding falls behind.
- The movie thread retires about 660 M instructions per movie frame with sound and 674 M without.
- The process totals include threads paced by wall time, such as DXVK's and SDL's. Those threads
  count more in the slower spans, so their deltas are not a result. Wall time for the span was 27.8,
  69.5 and 29.2 s with sound (load 6 to 28) and 42.2, 91.7 and 70.1 s silent (load 22 to 45).
- At load 7, the 250 frames took 24.6 s: 12 decoded frames a second against the movie's 29.97.

## To do

Measure the rest with the `perf-units` skill before any change: instructions retired per guest thread
(render thread, game thread, Wwise, streaming) for the intro and for the level load, compared
between builds against their run-to-run spread. Wall time on this machine moves with other
projects' load. Not investigated yet.
