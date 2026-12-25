---
id: 0045
title: The port's changes as a mod of the regular game, installed by a patcher
status: planned
created: 2026-12-25
---

# 0045 — The port's changes as a mod of the regular game, installed by a patcher

Decided 2026-12-26: the changes to the game are offered twice, in the port as now and for the regular PC version, where a
small program puts them in. It began as a maybe beside [0044](0044-started-from-steam.md).

## Why

The regular game keeps Steam's online play, friends and overlay, which the port does not have, and it is what most
players run.

## Design

- One implementation for both. A change is written once and reached from the port through x86port's overrides and from the
  mod through hooks at the same addresses, as the port's own host-CPU mode does already (plan 0013).
- The mod is a 32-bit Windows DLL, for Windows and Proton. It changes the game in memory only, and only when the executable
  is the build it knows; with any other it does nothing and says so.
- The patcher finds the installed game, puts the DLL and its settings beside it, keeps what it replaces, and takes all of
  it out again. It carries no file of the game's and leaves the executable on disk as it is, so Steam's own check of the
  files and its updates keep working.
- Each change can be turned off by itself, in the game's option pages where the port has a row for it.

## What goes in

| Change | In the mod |
|---|---|
| start in the main menu, skippable scenes, the Claptrap option, no SHiFT news | hooks on the game's functions only |
| scope sensitivity, crouch as a toggle, resolutions, frame rate limit, option rows | the same, plus what the port asks its own window for |
| split screen ([0029](0029-split-screen.md)) | the game's own mode; the second pad has to come from Windows |
| physics on the graphics card ([0015](0015-physics-on-the-gpu.md)) | in place of `PhysXLoader`, with Vulkan inside the game's 32-bit memory |
| lighting ([0022](0022-lighting-that-replaces-the-cel-shading.md)) | once the port has it |
| touch, Android, the translator, Steam start | port only |

## Steps

1. Split the changes from the port's host: guest memory, calls into the game, window, input and settings behind one small
   interface, with the port as its first user.
2. The DLL with one simple change, the start in the main menu, in the regular game under Proton.
3. The patcher: in, out, and refusing an unknown build.
4. The other changes that are only hooks, then the physics.
5. Windows itself, and online play with a player who does not have the mod.

## Open

- Whether each change is safe online: skipped scenes and resolutions are the player's own, but split screen and anything
  that touches the world must be looked at first.
- Living beside other mod loaders players already use.
- Whether the physics fits in the memory a 32-bit game has left with the high resolution textures.
