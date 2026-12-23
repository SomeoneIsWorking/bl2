---
id: 0012
title: Quit can wait minutes for Wwise's mixer to catch up on the time it fell behind
status: resolved
symptom: after New Game with the intro played to its end, Class Select, Escape back to the menu and Quit, the process stays alive for minutes with its main thread in WaitForSingleObject
state_items: [S003, S004, S012]
tags: [audio, shutdown, performance]
created: 2026-12-15
updated: 2026-12-16
---

## What happens

Path: New Game on a profile whose setting 106 is 0, so MegaIntro cannot be skipped. Let the intro
play to its end, then Class Select, Escape, Quit (back to the main menu), dismiss the SHiFT
dialog, and Quit, Yes.

| Run | Build, conditions | Intro | Quit to exit |
| --- | --- | --- | --- |
| A, 0008 | main 9f001c0 plus local work, load 36 to 56, a second bl2native at 21:00 to 21:05 | played to its end (60 min) | still alive 7 min after Quit; killed by its PID |
| B, 0008 | same build, alone | skipped after the load | 40 s, exit 0 |
| C | main 02dc19a, win32-guest ddba73b plus the `sync` channel, alone, kept profile | skipped after the load | 5 s, exit 0 |
| D | same build as C, alone, a fresh guest profile (`XDG_CONFIG_HOME` in the job directory), `BL2_RETAIL_MOVIES=1`, load 9 to 25 | played to its end (23 min) | 10 min 35 s, exit 0 (gdb attaches paused it for a few seconds) |

It is not a deadlock. Run D, given time, exited 0 by itself. Run A was killed before its stall
ended.

## Who waits on whom (run D, `LUCENT_DEBUG=sync` and gdb)

- The main thread (`0x1004`) waits at `0x012e1532` (`FUN_012e1500`, Wwise's wait for a queued
  request's result) on an event (`0xbe10`) from 20:29:01. It woke at 20:39:24. In run C the same
  waits ended within milliseconds.
- The thread that answers those requests (`0x1054`, start `0x012f8d60`) took the request at
  20:29:01 and then blocked in EnterCriticalSection from `0x012f5000` (`FUN_012f4fe0`) on Wwise's
  global lock `g_csMain` (`0x01ad3348`) until 20:39:24.
- In every gdb sample (six over 2 min), `g_csMain` was owned by `0x1058` (start `0x01315cf0`) with
  recursion 1. `0x1058` was running translated code at the same stack depth each time. Its frames
  were Wwise's PerformOneFrame (`FUN_012f0430`) and its mixing graph, down to a DSP effect's
  per-sample loop (`FUN_01370730`).
- PerformOneFrame holds `g_csMain` while it renders the number of buffers the sink asks for
  (`FUN_012ec760`, sink vtable slot 0x1c). The sink in use (`0x01ad3540`, vtable `0x018d0aa0`) is
  Wwise's dummy sink. Its count (`FUN_013142e0`) is `(GetTickCount() - last) / 21`: one 1024-sample
  buffer per 21 ms of wall time since the last frame. Between samples 20 s apart, its `last` went
  from `0x267a07` to `0x276206`, so one frame rendered about 59 s of audio.
- Wwise uses the dummy sink because the port has no audio device. At boot, `CoCreateInstance`
  for MMDeviceEnumerator (`BCDE0395-…`) and `{3901CC3F-84B5-4FA4-BA35-AA8172B8A09B}` answers
  "class not registered", and `DSOUND.DLL` is not found.

Cause: with no device, Wwise's mixer is paced by the wall clock, not by a device consuming
buffers. When mixing under the JIT falls behind real time (here, after the intro movie's Bink
decode took the CPU for tens of minutes), each frame renders the whole backlog while holding
`g_csMain`. Any request that needs that lock waits for it, and so does Quit. Two things grow the
stall: how far behind the mixer is, and the machine's load. That fits B's 40 s and A's
unfinished stall at load 36 to 56.

Not shown: whether `0x1054` also lost the lock between frames to `0x1058` re-entering at once.
`g_csMain` was released between frames (the sink's `last` moved), but `0x1054` waited about
10 min, several frames long. The port's EnterCriticalSection does not hand ownership to a waiter,
and Windows does not either.

## Ruled out

- The second bl2native at 21:00 to 21:05 during run A was the bug-report agent's proof run
  (port 47593, ~/.claude/jobs/877bfc19/tmp/run4). It shared the guest profile and `Launch.log`.
  It quit at 21:05:49, 66 min before run A's Quit, and left `profile.bin` untouched. Run D
  reproduced the stall alone, with its own fresh profile.
- The render thread (`0x1060`) is not involved. In runs C and D it exits within 20 ms of the main
  thread's wait for it, which comes after the Wwise requests.

## Root cause

Wwise in this build has two sinks: DirectSound 8 and a dummy ([audio](../../external/bl2-decomp/docs/notes/audio.md)). It has no
XAudio2 sink. The `{3901CC3F-…}` class in the log is `CLSID_DirectSound8`. The port answered it
"class not registered", so Wwise used its dummy sink, which counts buffers by the wall clock
(`FUN_013142e0`). When the JIT's mixing fell behind real time, every frame rendered the whole
backlog while holding `g_csMain`, and Quit's requests waited for that lock.

## Fix

win32-guest 772d799 implements DirectSound 8 over SDL3 audio, and `CoCreateInstance` makes
`CLSID_DirectSound8`. Wwise's DirectSound sink counts free buffers in its 16 KiB ring (four
1024-frame buffers) from the play cursor. The host device moves that cursor as it takes data. A
frame therefore renders at most four buffers, however far the mixer is behind. Hidden runs play
through SDL's dummy driver (`ProcessOptions::silent_audio`), which takes data at the device's rate,
so tool runs are paced the same way and stay silent.

## Proof

Each run was hidden and alone, on bl2 main with win32-guest 772d799 (`audio`) or 6af52c0 (`base`).
Times run from Quit's Yes to process exit. All runs exited 0.

| Run | Path | Load at Yes | Yes to exit |
| --- | --- | --- | --- |
| base 1 | boot, main menu, Quit | 39 | 184.8 s |
| base 2 | same | 27 | 303.9 s |
| audio 1 | same | 27 | 5.0 s |
| audio 2 | same | 14 | 8.8 s |
| audio, `LUCENT_DEBUG=audio,audio-dump` | same, 60 s at the menu | 69 | 38.3 s |
| audio, D's path | fresh guest profile (`XDG_CONFIG_HOME`), `BL2_RETAIL_MOVIES=1`, New Game, MegaIntro played to its end (29 min), Class Select, Escape, Quit, SHiFT dialog OK, Quit, Yes | 47 | 37.6 s |

On D's path the sink's buffer played 2016 s of audio in the 2010 s between its creation and the
Quit. Wwise's threads `0x1054` and `0x1058` exited 22 s after Yes, in the game's own shutdown order
behind the render thread. At load 47 that order takes about 35 s whatever the sink. The rest of the
37.6 s was the pool threads and process exit. Before the fix, D took 10 min 35 s on the same path.
