---
id: 0058
title: Changing PhysX Effects asks for a restart
status: open
symptom: leaving the video options after a change of PhysX Effects shows "Restart Required"
state_items: []
tags: [options, physics]
created: 2026-12-29
updated: 2026-12-29
---

# 0058 — Changing PhysX Effects asks for a restart

No option may need a restart (rule for all ports, 2026-12-29). Every option the port adds takes effect at once. Of the game's own,
PhysX Effects alone is listed with `bRequiresRestart` (`AddSystemSettingListItem`), and closing the page after a change shows the
game's dialog `dlgOptionsRequireRestart`.

What the game does with the level (`g_PhysXLevel`), read in its code, not tried:

- `Engine.GetPhysXLevel`, which the effects ask, reads it each time.
- The start of the physics reads it once (0x00B1DA90): it limits it to 0..2 and turns NVIDIA's own GPU support on, which the port does
  without.

To do: change it in play in each direction and see whether cloth, fluids and debris follow; make those that do not; then leave the dialog
out by listing the row without `bRequiresRestart`.
