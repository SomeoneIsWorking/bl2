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
- The mod is the port built as a 32-bit Windows program without the translator, standing in for `Borderlands2.exe` (the
  user's idea, 2026-12-26, in place of a DLL the game loads). It maps the player's own executable into its process, as the
  port does in host-CPU mode, puts the changes in before any of the game's code runs, and starts it. The game's imports go
  to Windows itself and to the DLLs it ships, `steam_api.dll` among them, not to win32-guest: that is what should keep
  online play.
- The game's executable has to lie at its own address, 0x400000. The program keeps that range free in its own image.
- The patcher finds the installed game, renames its executable, puts ours in its place, and undoes both. It carries no file
  of the game's. An executable of a build it does not know is started unchanged, or not replaced at all. When Steam checks
  or updates the files it puts the original back, and the patcher has to run again.
- Each change can be turned off by itself, in the game's option pages where the port has a row for it.

## What goes in

| Change | In the mod |
|---|---|
| start in the main menu, skippable scenes, the Claptrap option, no SHiFT news | hooks on the game's functions only |
| scope sensitivity, crouch as a toggle, resolutions, frame rate limit, option rows | the same, plus what the port asks its own window for |
| split screen ([0029](0029-split-screen.md)) | the game's own mode; the second pad has to come from Windows |
| physics on the graphics card ([0015](0015-physics-on-the-gpu.md)) | behind the game's PhysX imports, with Vulkan inside the game's 32-bit memory |
| lighting ([0022](0022-lighting-that-replaces-the-cel-shading.md)) | once the port has it |
| touch, Android, the translator, Steam start | port only |

## Steps

1. Split the changes from the port's host: guest memory, calls into the game, window, input and settings behind one small
   interface, with the port as its first user.
2. The Windows program that maps and starts the unchanged game under Proton: menu, level, Steam's name and friends. Then
   one simple change, the start in the main menu.
3. The patcher: in, out, and refusing an unknown build.
4. The other changes that are only hooks, then the physics.
5. Windows itself, and online play with a player who does not have the mod.

## Open

- Whether each change is safe online: skipped scenes and resolutions are the player's own, but split screen and anything
  that touches the world must be looked at first.
- Living beside other mod loaders players already use, which look for the game's module in the process.
- What virus scanners say of a program that maps another one into itself.
- Whether the physics fits in the memory a 32-bit program has left with the high resolution textures. The limit is the
  address space of one process (4 GB), not the graphics card's memory, where the particles mostly are. If it does not
  fit, the physics runs in a 64-bit program beside the game and shares its buffers. The whole mod as a 64-bit program, as
  the port is on Linux, would need the port's own stand-ins for Windows and Steam again, which loses online play.
