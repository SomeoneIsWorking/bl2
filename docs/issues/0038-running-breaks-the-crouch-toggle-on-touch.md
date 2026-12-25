---
id: 0038
title: Running breaks the crouch toggle on touch
status: investigating
symptom: on the phone, crouch no longer toggles as it should once the player has run
state_items: [S023]
tags: [android, touch, input]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player, on the phone.

## Cause

While the stick is pushed all the way forward the port pressed the run button four times a second, because the game ends a run at a shot.
The game's script for that button (`WillowPlayerInput.SprintPressed`) also stands a crouched player up, so a crouch lasted a quarter
of a second.

## Fix

No button: before each tick of the player the port sets `bPressedSprint`, all that the button leaves for the tick, unless the player is
crouched (`title::ways_by_touch`). The game's tick then starts the run by its own rules (`WillowPlayerPawn.CanSprint`): not while it
goes on already, nor during a shot. Behind the wheel the button is held, for the vehicle's speed.
