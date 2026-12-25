---
id: 0043
title: Settled debris creeps downhill
status: resolved
symptom: chips and stones that have landed slide on together, slowly and without end
state_items: [S008]
tags: [physics, particles]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player, from a film of the PC version, where white chips drift over the ground.

## Cause

Two things in the GPU solver. A particle at rest had its speed set to nothing each step but kept the way that step's own fall had moved it along the
slope, sixty times a second. And the game gives some stones a friction of 0.05, on which nothing stays on a slope, while the original's
pieces settle within a second ([physics.md](../physics.md#what-the-ice-chips-cost-the-original)).

## Fix

`particles_move.comp`: what comes to rest keeps its place, and loose pieces have a least friction. `gpu_solver_test` had only looked at the speed; it now
compares where a slippery piece lies after one second and after six: 3.1 m apart before, 0 after.
