---
id: 0003
title: Attract movie draws green and blocky
status: resolved
symptom: Attract_4K.bik shows green edges and blocky luma
state_items: [S004]
tags: []
created: 2026-11-10
updated: 2026-12-08
---

# Attract movie draws green and blocky (resolved)

**Observed.** The logos (`2K_logo_4K.bik`, `Gearbox_logo_4K.bik`, Bink 1, `binkw32.dll`) played
correctly. `Attract_4K.bik` (Bink 2 `KB2j`, 3840x2160, `bink2w32.dll`), which the press-start screen
plays after about 30 s without a key, showed the picture's edges in green, with blocky luma.

**Cause.** Two x86port defects, in order:

1. `cpu.c:x86p_cpu_set_eflags` dropped EFLAGS.ID, so bink2w32's CPUID probe (`FUN_1002ed30`) found
   no SSE2 and Bink 2 skipped video decode (`FUN_10006310`, `FUN_1002c360`). Fixed in x86port 085bce6.
2. `simd_int.c:unpack` interleaved the 128-bit `PUNPCKL/H{BW,WD,DQ}` forms per quadword; SSE2
   interleaves the low (or high) half of the whole register. Bink 2's SSE2 slice decode unpacks bytes
   to words with them, so every block came out scrambled. Fixed in x86port 2e33c0d.

**Check.** `/screenshot` of the attract movie about 7 minutes into a boot shows the desert billboard
and thresher scenes in full colour. To check x86port against a DLL's SIMD code, run each distinct
MMX/SSE encoding the DLL contains, memory operands rewritten to `[esi]`, on the host CPU and through the
interpreter, and compare registers and memory: every bink2w32 encoding x86port's CPUID admits
(SSE2, no SSE3) matches.
