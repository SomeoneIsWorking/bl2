---
id: 0045
title: The port's changes as a mod of the regular game
status: planned
created: 2026-12-25
---

# 0045 — The port's changes as a mod of the regular game

A maybe from 2026-12-25, beside [0044](0044-started-from-steam.md): the parts that change the game, such as the physics on the
graphics card and the start in the main menu, as a mod for the regular Windows game, under Windows or Proton.

## Why it could be worth it

The regular game keeps Steam's online play, friends and the overlay, which the port does not have.

## Design

- One DLL the game loads by itself in place of one it ships or asks for. The physics fits best: the game loads PhysX
  through `PhysXLoader`, so a DLL of that name with our scenes behind PhysX's own interface needs no change to the game.
- The hooks on the game's functions (start in the menu, skippable scenes, scope sensitivity, resolutions) are the same code
  the port runs on the host processor (plan 0013), built for 32-bit Windows.
- What has to change: the code reads guest memory through win32-guest and calls Vulkan and SDL for Linux. In the game's own
  process that memory is plain memory, and Vulkan is there on Windows and under Proton.
- Everyone in a shared game keeps their own physics, as effects are not shared; whether anything else differs between
  players has to be looked at before it is used online.
