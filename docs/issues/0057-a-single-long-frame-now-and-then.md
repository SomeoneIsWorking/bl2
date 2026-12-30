---
id: 0057
title: A single long frame now and then while standing still
status: resolved
symptom: one frame of 120 to 150 ms every several minutes of play
state_items: []
tags: [performance, stutter]
created: 2026-12-29
updated: 2026-12-30
---

# 0057 — A single long frame now and then

Two measurements on the ROG Ally while standing still, 2026-12-29: one frame of 150 ms in 200 seconds, one of 123 ms in 420 seconds. The
second one was 44 seconds after one garbage mark and 16 before the next, so it is not [0055](0055-the-game-stops-for-a-moment-once-a-minute.md). The
game's log has nothing at that moment.

Other projects' work ran on the machine both times.

## Root cause

Other programs on the machine, not the port. Measured on the desktop PC, 2026-12-30, standing still in a level for 1450 seconds, with what the
machine did in each half second beside the longest frame of it:

- 1093 of those seconds were quiet, meaning that programs waited little for a core, memory or the drive. The longest frame in them was
  76 ms, the only one over 60. At the rate seen before, three to five of 120 to 150 ms would have been among them.
- Every frame over 100 ms came in one stretch of 80 seconds in which the game's main thread was kept waiting for a core, up to 800 ms in a second.

The two frames on the ROG Ally were not measured this way; that they have the same cause is concluded from this. Nothing was changed in the port.
