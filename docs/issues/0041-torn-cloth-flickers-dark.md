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

The game's own fault. It works out a cloth's vertices on the processor, but gives those that tearing added neither a colour nor a tangent
([the decomp's notes](../../external/bl2-decomp/docs/notes/physx.md)): they keep what the memory held, in an array that is new each frame.
The positions are right all the while, so the cloth keeps its shape and only its light changes.

Ruled out: the solver's results, the normals `NxCloths` writes, the flash of the gun.

## Fix

`title::torn_cloth_overrides` goes on where the game's routine ends and gives each such vertex the colour and the tangent of the one it was
torn from. The physics makes no difference to it, so the game's own PhysX has the fault and the fix too.

Films of the same banner, torn by the same shots: pictures with a dark patch that neither neighbour has, in the seconds after the last shot, went from
16 of 410 to none of 884.
