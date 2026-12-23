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
