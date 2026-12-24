---
id: 0028
title: Borderlands 2 on an Android phone
status: in-progress
created: 2026-12-23
---

# 0028 - Borderlands 2 on an Android phone

Asked for 2026-12-23, when the JIT's speed was discussed: the player wants it and offers a phone for tests. A phone has only the JIT, never the
host CPU engine. There is no Android build, so nothing can be measured there yet.

## What the phone offers (read 2026-12-23)

Snapdragon SM7750, eight cores up to 2.8 GHz, 7.6 GB of memory with 2.4 GB free, Android 17, 382 GB of free storage. Its Adreno 722
driver has what was looked up of DXVK's needs: BC textures, robust buffer access 2, null descriptors, transform feedback, clip and
cull distances, dynamic rendering, maintenance 5 and 6. The game without its DLC is about 6 GB.

## Order

1. The JIT alone: x86port's own tests and a timed block of the game's code on the phone, against the PC. The ARM64 forms
   the game needs and x86port lacked are added there, in agreement with the xmen2 project.
2. win32-guest and DXVK native built for Android; neither has been. The game to its main menu.
3. A level, its frame rate, heat and memory. This decides whether the rest is worth doing.
4. Touch controls, picking the game's files, packaging.

## Progress

2026-12-23, step 1: before the change x86port's JIT tests failed on the phone only for instructions its ARM64 side did not have (SSE and MMX,
bit scans, CMOVcc, PUSHAD, CMPXCHG8B). With them added its tests pass there. Two things to keep in mind: a locked exchange on
an unaligned address stops an ARM processor where a PC allows it, and x86port now handles it; and the JIT runs guest threads one at
a time, so of the phone's eight cores one carries the game's code.

2026-12-24, steps 2 and 3: the game runs on the phone from boot into Windshear Waste, with the right picture.
`tools/build_android.py` builds the APK. Three things made the difference to its speed:

- guest threads run in parallel, each host thread with its own JIT engine (x86port `893a5d8`, win32-guest `b908e23`): the main menu
  at 1280x592 went from about 25 to 51-56 fps;
- Direct3D calls run without the lock that keeps other Windows services in turns (win32-guest `5a9b4f2`): the level went from 37 to
  43 fps where the processor is the limit;
- the picture and the settings: the menu runs at 16 fps at the screen's 2728x1264, at 40 at 1552x720, and at 47 there without ambient
  occlusion. So on a phone Auto is 720 lines in the screen's shape and the first settings are the game's level 3 of 5.

In the level the game's render thread is the limit (95% of one core at 1036x480); two thirds of it is the game's own code. About 1.7 GB of
memory; the phone reported at most light heat in runs of a few minutes. Not shown yet: a long session, play by hand, sound.

2026-12-24, speed: the translated code did not fit the processor's 64 KB instruction cache. x86port `0d1e23c` makes the average block
382 bytes instead of 707 (code shared between blocks, addresses kept in registers, flags nobody reads left out). In the level at
1036x480 the render thread goes from 54.6 to 47.0 million cycles a frame, and the phone from 45 to 52 fps while it is cool; warm, it
lowers its clock and gives about 45. The system already runs that thread on the fastest core, so choosing the core gains nothing. At the phone's own defaults (1552x720, level 3) the same place
in the level runs at 46 fps.

2026-12-24, calls to the host: in the level the render thread calls Direct3D and Windows locks about 35,000 times a frame, and every call
left the translated code and came back. `tests/guest_call_bench.cpp` replays that mix through the shipping call path against a device
that does nothing, with no game, in under a second. It showed 640 instructions a call on the PC; with the calls made in place and the locks
kept in guest memory (win32-guest `6fc7e3e`) it shows 202, and 56 cycles on the tablet. In the level on the tablet the render thread goes from 64
to 47 million instructions a frame and from 46 to about 42 million cycles, and the frame rate from 35-39 to 40-45 at 480 lines. The phone is not
measured with it yet. What remains is mostly the game's own code, and much of its time is waiting: about 1.5 million
instruction cache misses a frame.
