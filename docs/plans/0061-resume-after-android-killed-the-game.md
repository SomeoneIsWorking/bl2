---
id: 0061
title: The game suspends and resumes where it was
status: in-progress
created: 2026-12-31
---

# 0061 — The game suspends and resumes where it was

Asked for 2026-12-31, for every port on phones and tablets: when Android has ended the game in the background, opening it again goes on where the
player left it, as if it had only been away. The aim is the exact moment: the same enemies, shots, loot and scene. The rule is in the re-harness
`android` skill.

Suspending a game in openSU is the same feature (2026-12-31). One owner in the port writes the state and reads it, and two things use it:

- Android's leave, which writes it each time, in case the game is ended.
- openSU's `suspend` and `resume` (opensu `sdk/port/README.md`, item 8): `suspend` writes it into the port's own folder and the game is closed
  afterwards; `resume` comes in the first `poll()` of the next start. A suspended game then takes no memory and outlives a restart of the machine.
  The port has no link to openSU yet, so that comes with it.

On the PC there is no hurry in the write, so the full state is shown to work there first, and made small and fast for the tablet afterwards.

## Who owns what

What other ports need too is made once (2026-12-31):

- `shared/x86port`: guest memory and the processor's contexts, written and read, with the pages that changed since a mark. Written here, unless
  xmen2 gets to it first; its interface is agreed with xmen2 before.
- `shared/win32-guest`: guest threads, handles, files and the other kernel objects, and the table of its address space. xmen2 has a Windows layer
  of its own; whether the description of such objects can be shared is asked there.
- `shared/game-suspend`, new, made by opensu's session: the file, compression, versions, Android's leave and the link to openSU.
- This port: its pictures, sounds, physics and overrides. Direct3D objects are shared with xmen2 if they take the same shape.

## Why it can be tried

The port runs the original program: its memory, the registers of its threads and every system call pass through win32-guest. So the state can be kept
the way an emulator keeps one, stopped at a point where no thread is in the middle of a call, with what lies outside the guest's memory written
as what is needed to make it again.

The guest has up to 4 GB of addresses, and one region takes about 2 GB of them. That is not what has to be written, and how much it is has
measured below. Left out are pages never touched, those that are the same as in the program's or the game's own files, and perhaps those unchanged
since the region was loaded, if they can be made again; the rest is compressed.

On a tablet, Android gives no notice of the kill, so what is small is on disk before the call that reports the leave returns, and the rest is finished right
after, under a short foreground service. A new file, renamed over the old one, never among the player's saves; it names the build that wrote it,
and quitting from the game's menu removes it. It is of no use after it was resumed from, and goes then.

## Measured

2026-12-31, on the PC, in one region:

| what | size |
|---|---|
| Mapped by the guest | 1415 MB |
| Ever touched | 1361 to 1414 MB |
| Of it all zero | 190 to 218 MB |
| To keep | 1171 to 1196 MB |
| Compressed with zstd at level 1 | 557 to 577 MB, 2.6 to 2.9 s on one thread |
| Compressed with LZ4 | 684 to 706 MB, 1.5 to 1.6 s |
| Changed after 20 s of play in the region | 40 MB, 18 MB compressed |
| Changed after 100 s | 43 MB, 28 MB compressed |

So for a tablet, a full image written once after a region has loaded and only what changed since at each leave is the way to try.

The point to stop at: every guest thread rests where no host function is below it. Five stops in play took 0.02 to 4.4 ms, 45 stops during a
region's load 25 microseconds to 110 ms, and none was refused.

## Where it stands

2026-12-31, on the PC, on the branch `suspend` here and in win32-guest:

- A game saved in the middle of play goes on in a new process where it was: the same picture, at the usual pace, and the keyboard and mouse work.
  Saving took 5 to 12 s for 1516 to 1903 MB (663 to 809 MB as a file), going on 7 to 9 s.
- openSU's `tools.port_check --suspend` passes: the game suspends itself, closes and goes on at its next start. That was in the main menu; from
  openSU itself it was not tried.
- A state is only taken by the very build that wrote it, since the game's memory holds addresses which that build gave out.
- Not checked: sound after going on, enemies and physics in motion, split screen, an open pause menu, a second save after going on.

Before it goes to main: clang-tidy, a build with the pinned x86port (these runs used its working checkout), and an Android build, whose
libraries may lack zstd.

## What lies outside the guest's memory

From win32-guest's and the port's sources, to be gone through one by one:

| what | made again from |
|---|---|
| Threads, critical sections, events, waits, timers, thread pool | registers, guest stack and what each waits for. A thread that is in a host call, or in guest code that one of our overrides called, also has a host stack: the point to stop at is where none has |
| Handles, files, file mappings, searches | the number, path, place in the file and mode |
| Heaps, address space, thread-local slots | their own tables, beside the memory |
| Direct3D 9: textures, buffers, shaders, states, queries | how each was made, its states, and its content where the game cannot fill it again. Guest memory holds its objects' addresses, which have to stay. A picture drawn by the GPU has to be read back |
| Sound: DirectSound buffers, places in them | format, content and place. Wwise itself is part of the program and lies in guest memory |
| Physics: Jolt's scenes, bodies, joints, cloth, particles, debris on the GPU | Jolt can write a scene's state; which of our own objects need the same is open |
| Windows, input, fonts, registry, clocks | their settings; the game's clock goes on from where it was |
| Sockets, web requests | not made again: closed, as if the other side had gone. A co-op session ends |
| Translated code | not kept, it is made again |

Any host address held in guest memory has to be found: it is another one in the next run.

## Next

The network part of [0053](0053-two-players-in-different-regions.md) comes first.

1. Measure on the PC, in a level: memory really in use, how much of it changed since the region loaded, how much is content of the game's
   files, and what is left after fast compression, with the time it takes.
2. Go through the table: which objects are alive in a level, and what each needs.
3. Try it on the PC: save, end, start, load, with everything written as it is, however large. First without a picture and sound that are right,
   then with them.
4. openSU's `suspend` and `resume` on it, checked with its `tools.port_check --suspend` and from openSU itself.
5. Make it small and fast enough for a tablet's leave.
6. On a device: leave with Home, `adb shell am kill` the app, open it from the launcher. Several times, with a picture after each. In the same
   check, sound stops at once on leaving, with what is already in the device's buffer, and comes back on return.

## Only if the try fails

If step 3 shows what cannot be brought back, that part is named here, and until it is solved the game starts straight into the same region and puts the
player back at their place with health, shield and loaded ammo; the character is saved on leaving already
([0040](../issues/0040-closing-from-outside-loses-progress.md)). Enemies, chests and loot would then be as on entering the region.
