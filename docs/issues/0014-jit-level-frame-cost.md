---
id: 0014
title: A level frame costs the JIT five times the host CPU's instructions, half of it Wwise's mixer
status: investigating
symptom: 8 to 12 fps standing in Claptrap's Place under the JIT, against 53 on the host CPU
state_items: [S004, S012]
tags: [performance, jit, x87, audio]
created: 2026-12-22
updated: 2026-12-22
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

Next: compile the x87 compare inline in x86port's x64 backend, then measure this again. The render
thread has no such peak: its largest block, `0x005041e0`, is 7% of its translated code.
