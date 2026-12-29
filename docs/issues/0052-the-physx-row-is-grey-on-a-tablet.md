---
id: 0052
title: The PhysX row is grey on a tablet
status: investigating
symptom: on Android the video page's PhysX setting cannot be chosen
state_items: [S008, S023]
tags: [android, physics, menus]
created: 2026-12-26
updated: 2026-12-29
---

# 0052 — The PhysX row is grey on a tablet

Reported 2026-12-26 by the player, on the tablet.

## Cause

The game asks PhysX's own check of the graphics card (`PhysXDevice_Detect`) whether an NVIDIA card can run the effects, and greys the
row where there is none. Besides, the port's own physics, which runs them on any graphics card, was on only with an environment
variable, which the app never set.

## Fix

- The port's physics is what runs on every platform; `BL2_RETAIL_PHYSICS=1` gives the game's own back.
- With it `title::physics_row_override` answers the check with yes.
- It lacked wheels, so cars would not have driven: `physics::NxWheels`.

## Shown

On a PC with an AMD graphics card, 2026-12-29: the row can be chosen, and a car spawns, is entered, drives, steers and collides.

The car sat 1.5 m low and drove slower at first: the game gives its springs a target of -0.8, which PhysX adds to how far the spring is
pressed and `NxWheels` took off. Now it stands within 0.1 m of where the game's own physics has it, and passes the same place on the same
course as fast (58 m/s) and as high.

## Left

- The tablet itself.
