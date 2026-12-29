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
- The mod is the port itself, built for Windows, standing in for `Borderlands2.exe` (the user's idea, 2026-12-26, in place
  of a DLL the game loads). It maps the player's own executable, puts the changes in before any of the game's code runs,
  and starts it.
- It is a 64-bit program, as on Linux, so its own code and the physics are outside the game's 4 GB. The game's 32-bit code
  runs on the processor directly where Windows allows that inside a 64-bit program, and through the translator where it
  does not; the user is fine with either.
- Online play then needs a bridge: the port answers the game's Steam calls by asking the running Steam client through its
  64-bit library. The same bridge gives the Linux port online play, friends and invitations (0044's to-do).
  fumarole brings a library of the same interface (`steamclient.so`, `steamclient64.dll`), so the bridge loads whichever
  started the game: the Steam client's, or fumarole's with no Steam client running. The user wants both.
- If the bridge cannot be made, the other way is a 32-bit program that hands the game the real Windows and the game's own
  `steam_api.dll`, with the physics in a 64-bit program beside it.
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
| physics on the graphics card ([0015](0015-physics-on-the-gpu.md)) | behind the game's PhysX imports, as in the port |
| lighting ([0022](0022-lighting-that-replaces-the-cel-shading.md)) | once the port has it |
| touch, Android, Steam's compatibility tool | port only |

## Steps

1. Split the changes from the port's host: guest memory, calls into the game, window, input and settings behind one small
   interface, with the port as its first user.
2. The Steam bridge in the Linux port: name, friends, then joining a game of the regular version.
3. The Windows build of the port, first through the translator, then with the game's code on the processor directly. Then
   one simple change, the start in the main menu.
4. The patcher: in, out, and refusing an unknown build.
5. The other changes, then the physics.
6. Every change on Windows itself, and online play with a player who does not have the mod.

## Open

- Whether each change is safe online: skipped scenes and resolutions are the player's own, but split screen and anything
  that touches the world must be looked at first.
- Living beside other mod loaders players already use, which look for the game's module in the process.
- What virus scanners say of a program that maps another one into itself.
- Whether Windows keeps a 64-bit program's 32-bit code running correctly over task switches and errors; it is not a
  documented use. The translator is the way that needs nothing of Windows.
- fumarole's library answers name, friends and DLC; lobbies and Steam's connections between players are to be added there,
  by its owner, once the bridge works with the Steam client.
- How much of the game's network code goes through Steam and how much through Windows sockets.

## With the first package

The port has no `.desktop` entry yet. The first package's names its game for openSU, `X-OpenSU-BoxArt=steam/49520/Borderlands 2`, so the
port joins the game's page there with its own Play; `X-OpenSU-Label` is at most 24 characters, no platform or version.

Its first-run screen is the shared setup-ui's (38dcec3 or later, approved 2026-12-29), not one of our own: the port gives it a picture, an
emblem and an accent colour (`docs/design.md` there).
