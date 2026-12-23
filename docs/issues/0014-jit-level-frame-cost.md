---
id: 0014
title: A level frame costs the JIT three times the host CPU's instructions
status: investigating
symptom: 14 to 24 fps on a loaded machine (8 to 12 at first) standing in Claptrap's Place under the JIT, against 53 on the host CPU
state_items: [S004, S012]
tags: [performance, jit, x87, audio]
created: 2026-12-22
updated: 2026-12-23
---

## Measured (2026-12-22)

Continue from the same save, standing still in Claptrap's Place with the view unmoved, retail PhysX,
hidden, bl2 3a739ea (x86port c351f16, win32-guest 10b1899). `perf record -e instructions:u -c 500009`
for 20 s, twice each, divided by the frames `/status` counted. Millions of instructions a frame:

| Thread | JIT, 2 runs | Host CPU, 2 runs |
|---|---|---|
| Wwise's mixer (`guest-1058`, start `0x01315cf0`) | 158.2, 155.4 | 4.2, 4.3 |
| render thread (`guest-1060`, `0x004d3620`) | 110.0, 106.1 | 45.2, 46.4 |
| game thread | 43.8, 41.1 | 11.2, 11.7 |
| whole process | 326.1, 316.7 | 65.4, 67.3 |
| frames in 20 s (machine load 17 to 24) | 245, 166 | 1053, 1078 |

About 20 of the host CPU's 66 M are the switches in and out of guest code
(`win32guest_host_cpu_enter` and `_leave`), which the JIT does not have.

## The largest part: Wwise's mixer

The mixer is half of a JIT frame. Its work follows time, not frames, so the per-frame ratio overstates
it; a second of it costs 1.3 to 1.9 G instructions on the JIT and about 0.23 G on the host CPU, 6 to 9
times. One guest thread runs at a time (the guest lock), so what it takes, the frame loses. Whether
the mixer keeps up with real time on the JIT was not checked.

53% of the thread's translated instructions are in code page `0x01370000`. Its hottest loop, at
`0x01370938`, is a peak meter unrolled by four. Each sample is `FLD`, `FST`, `FABS`, `FLD`, `FABS`,
`FXCH`, `FCOMIP`, `FSTP` and a branch. `FCOMIP` leaves the translated code for
`x86p_x87_compare_flags_pop`, and the x87 helpers `x86p_x87_get`, `x86p_x87_compare_flags_pop` and
`x86p_x87_pop` are another 32 M a frame on this thread.

The render thread has no such peak: its largest block, `0x005041e0`, is 7% of its translated code.

## FCOMI inline (2026-12-22)

x86port c783ef5 compares FCOMI and FUCOMI(P) on the host x87 stack and reads the branch after them
off the recorded flag word. Same save, place and method, two runs of 20 s, machine load 18 to 20:

| Thread | Before | After |
|---|---|---|
| Wwise's mixer | 158.2, 155.4 | 85.2, 84.1 |
| render thread | 110.0, 106.1 | 107.5, 111.0 |
| game thread | 43.8, 41.1 | 46.6, 44.0 |
| whole process | 326.1, 316.7 | 249.3, 251.7 |
| frames in 20 s | 245, 166 | 361, 379 |

## The mixer falls behind real time

Wwise hands its DirectSound sink one 1024-frame buffer a call (`FUN_01326a90`, traced with
`BL2_TRACE_CALLS=1326a90,1326b30`), so real time is 46.9 calls a second. Over 40 s standing in the
same place, after the FCOMI change:

| | Buffers a second | Longest gap | Gaps over the ring's 85 ms |
|---|---|---|---|
| JIT (machine load 17) | 38.4 | 933 ms | 39 |
| host CPU (machine load 25) | 49.1 | 118 ms | 1 |

So on the JIT the sound has gaps, and a cheaper mixer is spent on more sound before it is spent on
frames. That is why a second of it still costs about 1.6 G instructions. One run each.

## x87 state in the translator, SSE forms inline (2026-12-22)

x86port a245fb6 keeps the x87 stack top and its tags in the translator through a block; af734c0 emits the
SSE and SSE2 float forms that still called a helper (compares, unpacks, sign masks, conversions, doubles).
Same save, place and method, two runs of 20 s each, machine load 9 to 17:

| Thread | After FCOMI | a245fb6 | af734c0 |
|---|---|---|---|
| Wwise's mixer | 85.2, 84.1 | 49.5, 73.6 | 58.7, 61.4 |
| render thread | 107.5, 111.0 | 106.0, 106.8 | 83.8, 83.5 |
| game thread | 46.6, 44.0 | 34.9, 35.7 | 30.2, 35.8 |
| whole process | 249.3, 251.7 | 199.6, 228.7 | 181.0, 189.8 |
| frames in 20 s | 361, 379 | 486, 332 | 402, 277 |

The mixer works by the second, so its share of a frame follows the frame rate, and the frame counts
follow the machine's load: compare the render and game threads.

With a245fb6 the sink gets 46.7 buffers a second over 40 s, against 46.9 for real time, so the mixer keeps
up. 5 gaps are still over the ring's 85 ms, the longest 636 ms (was 39 and 933 ms). One run, machine load 12.

What is left is spread thin: the largest block is 3.9% of the mixer's translated code and 4.3% of the
render thread's (`0x005041e0`), which has 4,700 of them.

## Side exits, loops, long blocks (2026-12-23)

x86port a6dd750 lets forward branches leave a block out of line and folds displacements; eaf4f9e adds loops in
place, 256-instruction blocks and more dead flags (issue 0011 has the steps). Same save, place and method, two
runs of 20 s each, millions of instructions a frame:

| Thread | af734c0 | a6dd750 | eaf4f9e |
|---|---|---|---|
| render thread | 83.8, 83.5 | 61.2, 58.2 | 57.7, 64.1 |
| Wwise's mixer | 58.7, 61.4 | 30.0, 28.8 | 15.6, 14.5 |
| game thread | 30.2, 35.8 | 26.0, 27.8 | 21.9, 24.1 |
| whole process | 181.0, 189.8 | 123.4, 123.7 | 100.8, 108.7 |
| frames in 20 s | 402, 277 | 551, 274 | 875, 937 |
| machine load | 9 to 17 | 28 to 32 | 20 to 23 |

The render thread gained from the first step and nothing measurable from the second. The mixer's fall in the
last column is mostly the higher frame rate. The render thread's own spread is wide: the same translator with
an earlier win32-guest gave 40.4 and 49.3 in another run.

The sound was measured again on af734c0 and a6dd750, two runs each: 42.0 and 46.5 buffers a second against
44.5 and 40.9, with 10 to 27 gaps over 85 ms. It follows the machine's load and tells the builds apart no more
than that; the 46.7 above is the best case, not the rule.

A run whose view was turned away was void: hidden runs read the gamepads of whoever was playing beside them.
win32-guest 07da9b3 gives a hidden run none.

## The sound on a quiet machine (2026-12-23)

40 s standing in the same place, the builds in turn, three runs each, machine load 3 to 8:

| Build (x86port) | Buffers a second | Gaps over 85 ms |
|---|---|---|
| eaf4f9e | 49.1, 49.1, 48.7 | 0, 0, 0 |
| af734c0 | 48.5, 45.7, 48.3 | 0, 4, 1 |

The mixer keeps up with real time (46.9), without a gap. In busier runs before (load 7 to 19) eaf4f9e gave 29.0,
39.2 and 48.9 with 17, 18 and 0 gaps, and af734c0 35.9 and 48.7 with 4 and 1; single gaps lasted up to 4 s.
Paging is ruled out for the gaps traced: the game had no major fault in any. In the longest (1.8 s) it used a tenth
of a core while the disk was busy, and the next section has the cause.

## What the gaps were (2026-12-23)

The threads in uninterruptible sleep were sampled every 20 ms with their system call and file, while a helper
pushed the game's files out of the page cache each second. Three causes:

- **ReadFile held the guest lock while it waited for the disk.** With the trace's log in memory, all 5 gaps of
  three runs (120 to 310 ms) had the game's file thread in a read of `Audio_Streaming.pck` or a texture file.
  Fixed: win32-guest reads with the lock released. No gap since had such a read alone. A level load is no slower:
  12.0, 5.3 and 5.3 s against 37.9, 7.1 and 5.6 s, in turn.
- **The measurement itself.** `BL2_TRACE_CALLS` writes a line a buffer from the mixer's thread, and the log's disk
  was busy. The gaps counted before this section include those. Put `LUCENT_LOG_FILE` on a tmpfs for this.
- **The machine short of memory.** In two later runs (72 and 42 gaps, up to 6.8 s) every kind of thread, the
  game's and DXVK's, waited in page faults. That is the machine's, not the port's.

Tried and dropped: answering cached reads under the lock with `RWF_NOWAIT`. It starts read-ahead and then waits for
room in the disk's queue (gaps of 453 and 87 ms).

## Next

- The code the JIT emits in general: no single loop is worth a form of its own any more.
