---
id: 0041
title: Torn cloth flickers dark
status: resolved
symptom: parts of a torn banner turn nearly black for single frames, whether anyone shoots or not
state_items: [S008]
tags: [physics, cloth, rendering]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player, from a film of the PC version.

## Cause

Two faults, one of the game's and one of ours. The cloth keeps its shape throughout; only its light, or the whole draw, goes wrong.

1. **The game's.** It works out a cloth's vertices on the processor, but gives those that tearing added neither a colour nor a tangent
   ([the decomp's notes](../../external/bl2-decomp/docs/notes/physx.md)): they keep what the memory held, in an array that is new each frame.
   Patches around a tear go dark.
2. **Ours.** Once a cloth is torn, the game writes its triangles anew each frame and locks 7200 bytes of an index buffer of 3600, filling
   only what fits. win32-guest copied all 7200 back on unlock, so 3600 bytes of junk went over whatever DXVK keeps behind the buffer. When that
   belonged to a frame still being drawn, mostly after a hitch, the whole banner went dark or black for that frame.

Ruled out: the solver's results, the normals `NxCloths` writes, the flash of the gun, the vertices, the shader constants and the set-up of the
sun's shadows, all of which are steady across a dark frame.

## Fix

1. `title::torn_cloth_overrides` goes on where the game's routine ends and gives each such vertex the colour and the tangent of the one it was
   torn from. The physics makes no difference to it, so the game's own PhysX has the fault and the fix too.
2. A lock in win32-guest gives the guest all it asked for and copies no more than the buffer holds.

Films of the same banner, torn by the same shots. After the first fix alone a banner still went dark in every film, for one frame to a dozen
in about 2300. After both: none in 2265, on a PC so busy that dozens of frames came late.
