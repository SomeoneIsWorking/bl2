---
id: 0058
title: Changing PhysX Effects asks for a restart
status: resolved
symptom: leaving the video options after a change of PhysX Effects shows "Restart Required"
state_items: []
tags: [options, physics]
created: 2026-12-29
updated: 2026-12-30
---

# 0058 — Changing PhysX Effects asks for a restart

No option may need a restart (rule for all ports, 2026-12-29). Every option the port adds takes effect at once. Of the game's own,
PhysX Effects alone is listed with `bRequiresRestart` (`AddSystemSettingListItem`), and closing the page after a change shows the
game's dialog `dlgOptionsRequireRestart`.

## Root cause

The game keeps the level three times over, and only one of them follows the setting ([notes](../../external/bl2-decomp/docs/notes/physx.md)):

- The engine object gets a copy (`Engine.physXLevel`) once, at the start, and `Engine.GetPhysXLevel` answers from that copy.
- `PhysX_CreateScene` makes the parts of a scene that fluids and cloth need only when the level at that moment asks for them.
- `EmitterPool.PostBeginPlay` asks once whether it will draw fluids.

The level's own cloth (the `_Px` sublevels) is streamed in and out by the level already.

## Fix

- `physics_level_follows` gives the engine object the setting before every frame.
- `fluids_in_every_scene_patches` makes every scene with room for fluids and cloth, whatever the level.
- `fluids_drawn_at_any_level_override` tells the emitter pool alone that fluids are wanted.
- `physics_without_restart` lists the row without `bRequiresRestart`.

Seen on the ROG Ally on Windshear Waste's ice, 2026-12-30, bursts of ice chips from the same shots: entered on High 11, then on Low 0; entered
on Low 0, then on High 15, with the level's cloth loaded in play.

On the desktop PC, 2026-12-30, the page was left after a change from Low to Medium in a level: no dialog, and the level's cloth was there.
