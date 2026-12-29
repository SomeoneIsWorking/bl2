---
id: 0055
title: The game stops for a moment about once a minute
status: resolved
symptom: play freezes for a fraction of a second, about once a minute and after a level change
state_items: []
tags: [performance, stutter]
created: 2026-12-29
updated: 2026-12-29
---

# 0055 — The game stops for a moment about once a minute

Seen by the user in a recording made on the PC; it is in the original too.

## Cause

About once a minute the engine frees the objects nobody uses. First it has to find them: it follows every reference from every object it
keeps, some 90,000 objects, on the game thread, while the picture stands still
([how](../../external/bl2-decomp/docs/notes/garbage.md)).

## Fix

`title::object_mark_override` does the marking in place of the game's function, on up to four threads. The few classes with their own code for
their references are still asked on the game thread. `BL2_CHECK_MARK=1` has the game mark after ours each time and compares the two.

## Shown

On the ROG Ally, other work running beside it, 2026-12-29; first level, the Divide, a drive: in all ten marks the same objects were left as
with the game's own.

| | the game's mark | ours |
|---|---|---|
| in play | 70 to 82 ms | 15 to 25 ms |
| at a level change | 25 to 37 ms | 8 to 13 ms |

Ours ran first each time, so the game's had the objects in the cache already.

Standing for 420 seconds in the first level on the Ally with other work running, measured by the second: the marks came once a minute and
took 14 to 25 ms, and the longest frame around each was 30 to 47 ms, where a usual second's longest is 18. The one long frame of that time
(123 ms) came between two marks: [0057](0057-a-single-long-frame-now-and-then.md).
