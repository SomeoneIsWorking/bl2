---
id: 0005
title: The boot takes twenty minutes of guest CPU before the DLC search ends
status: resolved
symptom: about 20 minutes and one core busy from launch to the DLC search's Steam stats request; Windows reaches the main menu in under a minute
state_items: [S004, S005, S007]
tags: [performance, boot, jit]
created: 2026-12-08
updated: 2026-12-08
---

The user, 2026-12-08: "Fix 20 minutes boot first please".

## Cause

Three costs, found by sampling the running boot (gdb frames, then `perf record -e cpu-clock:u`):

1. **The measured build was unoptimised.** `tools/build.py` built the agent tree as `Debug`, and
   every run behind "twenty minutes" was that tree: the JIT's helpers, win32-guest's services and
   Lucent at `-O0`, with `std::vector::size` and `std::optional` accessors as real calls in the
   profile. The player tree was already RelWithDebInfo.
2. **Scalar SSE went through the generic SIMD helper.** About 58% of the busiest guest thread's
   samples were `simd_call`, which rebuilt a decoded instruction per execution; the ops were
   MULSS, ADDSS and SUBSS, then CVTSI2SS and PREFETCH.
3. **The JIT's inline x87 never ran for this guest.** It requires the guest's x87 control word to
   equal the host's; a Windows thread runs at 0x027F and the Linux host at 0x037F, so every x87
   operation took its helper (about 22% of samples).

## Fix

- x86port 9df6466: ADDSS, SUBSS, MULSS, DIVSS, MINSS, MAXSS and SQRTSS run as the host
  instruction, and PREFETCH emits nothing.
- x86port d56c2eb and win32-guest 7975eca: the engine runs translated code in the host state its
  embedder names, and win32-guest names a Windows thread's 0x027F.
- `tools/bl2/native_build.py`: both trees build RelWithDebInfo.

Optimised, with both fixes, the main menu follows about 2 min 40 s after launch, and New Game's
first level is loading about 4 minutes in (project-state evidence, S004/S005/S007). Each part's
share was not measured separately. The remaining gap to Windows is the current focus.
