---
id: 0049
title: Aim help that bends the shot and leaves the view alone
status: in-progress
created: 2026-12-26
---

# 0049 — Aim help that bends the shot and leaves the view alone

Asked for 2026-12-26 after playing on the tablet: auto-fire ([0032](0032-touch-play-that-feels-made-for-a-phone.md)) misses a lot,
since it fires as soon as the crosshair touches an enemy, before the enemy is in its middle.

## Design

- A setting beside the touch controls'. While it is on, a shot fired with an enemy at the crosshair leaves as if the player had
  aimed at that enemy. The view does not move.
- Spread, recoil, range, the bullet's flight and cover stay the weapon's own, so shots can still miss.
- It applies to the player's own shots, by hand or by auto-fire; grenades and melee stay as they are.
- Which point is aimed at (the body, or the part nearest the crosshair) and how far from the middle an enemy may be are found by trying.
  A head shot has to stay the player's own doing.

## Open

- In a shared game the host decides hits; whether the help reaches a guest's shots has to be looked at.

## Built

- `title::AimHelp`: a shot fired with an enemy within three half widths of its body from the crosshair leaves towards the body; a crosshair
  already on the enemy is left as it is, so a head shot stays the player's own.
- First counts, 2026-12-26 on a PC, shots fired as the crosshair turned red: 7 of 17 hit without it, 11 of 17 with it. Too few to settle
  the reach.
- Until 2026-12-31 the check for cover always answered that something was in the way, so no shot was bent, and the counts above say nothing:
  the engine leaves out a function that script code calls by a number, and `run_script` now sees to that. Since then a shot beside an
  enemy goes to its body, and one with a wall between stays. The reach is still to be settled by counting.
