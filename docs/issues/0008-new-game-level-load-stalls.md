---
id: 0008
title: New Game's level load stalls and the intro movie loops
status: investigating
symptom: after New Game, Glacial_P's packages stop opening after Glacial_Tundra.upk (about 230-256 s after launch) and MegaIntro.bik plays on in a loop; no key skips it
state_items: [S004]
tags: [loading, threads, movie]
created: 2026-12-08
updated: 2026-12-08
---

Seen on bl2 5db1729 (x86port d56c2eb, win32-guest 7975eca), three runs. New Game starts
`MegaIntro.bik` as the loading movie while `Glacial_P` and its packages load. The last package
opened is `Glacial_Tundra.upk`. The log goes quiet right after the game starts a batch of worker
threads at `0x12472270` (bifrost.dll TLS callbacks, reason 2). The movie keeps playing: the same
globe frame shows at 183 s and 336 s.

At the stall, one thread runs at about 86% of a core in `bink2w32.dll` (guest `0x10a8xxxx`,
decoding the movie). Of the rest, 28 wait in `WaitForSingleObject`/`WaitForMultipleObjects`, two
sleep, and one waits in `GetMessageW`. Which wait holds the load is not yet known; finding it
needs each waiter's handle and guest call site.

The movie's own key handler (`FUN_005ab2b0`) skips on a key release, but shows
`SkipDisabledLoading` while a load is running (`FUN_00593ce0`). No prompt appeared at all, so the
key also does not reach it here (plan 0007).
