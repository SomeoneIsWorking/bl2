---
id: 0011
title: New Game's intro movie and level load cost many times real time
status: open
symptom: MegaIntro.bik (316 s of video) took about 60 min to play to its end; Glacial_P took 3.5 to 4 min to load behind it
state_items: [S004, S005, S012]
tags: [performance, movie, loading]
created: 2026-12-15
updated: 2026-12-23
---

## What happens

These are wall-clock times from the 0008 runs on 2026-12-15. They used a bl2native built at 17:51
from main 9f001c0 plus the bug-report agent's uncommitted work, with win32-guest b36c04f and
`BL2_RETAIL_MOVIES=1`. The machine was shared, with a load average of 20 to 95, so they are rough:

- `MegaIntro.bik` is 9480 frames at 29.97 fps (1280x720), 316 s of real time. Played to its end
  on a profile's first New Game, it reached Class Select about 60 min after New Game (21:04:56 to
  about 22:04:45, load 20 to 95).
- On the next New Game, the game refused the skip ("Loading...") while `Glacial_P` loaded, which took
  3.5 to 4 min after New Game (load 19 to 32).
- Earlier figures, also wall time: issue 0008 measured about 10 decoded frames a second on the
  render thread, with Bink 2's decoder in `bink2w32.dll` taking 85% of that thread. Wwise's
  AK::EventManager thread took about 45% of another core.

## Movie sound's cost (2026-12-16)

These are counts of user-space instructions retired per thread (`perf stat --per-thread -e
instructions:u`). They run over MegaIntro's frames 50 to 300, counted by the calls of `0x00595660`
(the movie player's per-frame call into `_BinkDoFrame@4`, with `BL2_TRACE_CALLS=0x00595660`). The
runs are hidden, on a fresh guest profile with `BL2_RETAIL_MOVIES=1` and win32-guest d4a76f2. Each
run's host threads are named `guest-<id>`, and guest ids follow creation order. "Sound" is Bink
opening its own DirectSound device, and "silent" is `BL2_SILENT_MOVIES=1` (DirectSoundCreate fails
with DSERR_NODRIVER). There were three runs of each, interleaved.

| Thread (start routine) | Sound, 3 runs | Silent, 3 runs | Change |
| --- | --- | --- | --- |
| movie and render thread (`guest-1060`, `0x004d3620`) | 165.33, 165.18, 163.77 G (spread 0.95%) | 168.45, 168.66, 168.62 G (spread 0.12%) | -2.3%, with sound cheaper |
| Bink's own threads (`0x10aac730`: two with sound, one silent) | 112, 242, 116 M | 16.5, 16.0, 16.2 M | +100 to +225 M, 0.4 to 0.9 M a frame |
| SDL's audio thread (dummy driver, paced by wall time) | 231, 575, 242 M | 205, 446, 340 M | inside the spread |
| whole process | 181.30, 181.93, 176.43 G (spread 3.1%) | 185.49, 185.78, 189.43 G (spread 2.1%) | -3.9% |

- Movie sound costs nothing measurable. Bink's sound threads add under 0.15% of the process.
- With sound, the movie thread's count over the same frames follows the pace, so it is not a
  load-independent number. Bink keeps time by the audio clock, and it stops and restarts its buffers
  when decoding falls behind. Two later runs of the same build with sound, at load 43 to 55, put the
  movie thread at 233.3 G and 116.8 G, against 164.7 to 165.1 G in the quieter runs; the thread started in Wwise's code at `0x01315cf0`
  (`guest-1058`) retired 47.8 G and 44.7 G in those two, against under 1 G otherwise. The 2.3% drop
  in the table is therefore not a saving. Silent runs repeat to 0.15%, so builds are compared silent
  (`BL2_SILENT_MOVIES=1`).
- The movie thread retires about 660 M instructions per movie frame with sound and 674 M without.
- The process totals include threads paced by wall time, such as DXVK's and SDL's. Those threads
  count more in the slower spans, so their deltas are not a result. Wall time for the span was 27.8,
  69.5 and 29.2 s with sound (load 6 to 28) and 42.2, 91.7 and 70.1 s silent (load 22 to 45).
- At load 7, the 250 frames took 24.6 s: 12 decoded frames a second against the movie's 29.97.

## Where the movie thread's instructions go (2026-12-16)

These are samples of `perf record -e instructions:u -c 500000 -t <guest-1060>` over the same frames
50 to 300, with sound, on bl2 a20346a (x86port a5a83d8). That is 329018 samples, one per 500000
instructions retired. `BL2_PERF_MAP=1` names translated code by guest block, so samples were
charged to blocks through `/tmp/perf-<pid>.map`. The translated code lives in deleted memfd
mappings, so perf cannot read it afterwards; each block's host code was copied from
`/proc/<pid>/mem` before the kill and disassembled.

- 92.4% of the instructions are translated guest code, and 7.6% are x86port helpers. The helpers
  are `x86p_eflags` 1.6%, `x86p_flag_cf` 1.4%, `x86p_alu_imul` 1.1%, `x86p_cpu_bit_scan` 0.8%,
  `x86p_flag_of` 0.8%, `x86p_imul_to_register` 0.6% and `x86p_reg_write` 0.3%. Nothing went to the
  interpreter.
- Almost all of it is `bink2w32.dll`, loaded at `0x10a80000`. Only 0.8% of the top 600 blocks lie
  outside it. These are the hottest functions (RVA, share of the thread, and what they are):
  - `0x11f30`: 11.1%, a 6-tap SSE2 interpolation filter (100 of its 137 instructions are XMM).
  - `0x121a0`: 9.1%, integer code (9 XMM forms in 333 instructions).
  - `0x0e3e0`: 7.7%, SSE2 (81 of 116).
  - `0x11dc0` 4.8%, `0x12a30` 4.6% and `0x11c40` 4.5%, more of the same filter family.
  - `0x12b10`: 4.3%, SSE2 (993 of 1342).
  - `0x145b0` 4.2% and `0x15630` 4.1%, integer bitstream code (no XMM).
  - `0x22c10`: 3.9%, mixed (25 IMUL).
  - `0x0edf0`: 3.6%, SSE2.
  - `0x1dce0` 3.4% and `0x1e210` 2.8%, integer.
- The hottest block, `0x10011fa2` (6.4%), is that filter's loop body. It has 64 guest instructions
  and runs 328 host instructions per iteration.

The causes, ranked by their share of the thread's instructions. Each block's host-instruction mix
is weighted by its samples, over the top 500 blocks, which cover 89.2% of the thread:

| Rank | Cause | Share |
| --- | --- | --- |
| 1 | Guest XMM registers loaded from and stored to `X86pCpu.xmm` around every SSE form | 17.0% |
| 2 | Guest GPRs read and written in `X86pCpu`: only three have a host register (R12, R13, RBP) | 10.8% |
| 3 | Register copies, mostly into EAX to form an address | 10.6% |
| 4 | The guest memory base, a 64-bit immediate load and an add per access (the mapping is above 2 GB) | 9.9% |
| 5 | Lazy flag records (operands and kind word) | 8.5% |
| 6 | x86port helpers: EFLAGS and CF/OF materialisation 3.8%, IMUL 1.7%, BSR/BSF 1.0% | 7.6% |
| 7 | The SSE forms themselves, and vector guest memory accesses | 7.4% |
|   | Integer ALU, branches and the rest | 25.0% |

**Fixed: cause 1** (x86port 806abbd, 8805c7b since x86port's history was rewritten). The guest register cache now keeps guest XMM registers in
host XMM registers across a block, write-through. Over frames 50 to 300 with `BL2_SILENT_MOVIES=1`,
in three interleaved runs each:

| Thread | Before (x86port a5a83d8) | After (806abbd) | Change |
| --- | --- | --- | --- |
| movie thread (`guest-1060`) | 168.76, 169.02, 168.76 G (spread 0.15%) | 155.58, 154.71, 155.72 G (spread 0.65%) | -8.0%, 675 to 621 M a frame |
| whole process | 185.18, 197.39, 185.24 G (spread 6.4%) | 171.76, 175.74, 173.17 G (spread 2.3%) | -8.3% |

The runs were at load 5 to 37. Three interleaved runs of each with sound gave the same direction:
the movie thread fell from 165.10 and 164.70 G to 151.96, 151.30, 150.83 and 150.77 G. The other two
runs with sound are pace-dependent, as described above.

**Fixed: cause 4** (x86port 408e86e). The block keeps the mapping's base in R10 from its first
access to its next call or join, so each access forms its host address with one
`lea r11, [r10 + offset]`. Before, every access loaded the base as a 64-bit immediate and added the
offset. No guest register lost its host register, because R10 is volatile and is an argument
register under neither host ABI. Over frames 50 to 300 with `BL2_SILENT_MOVIES=1`, in three
interleaved runs each:

| Thread | Before (x86port 806abbd) | After (408e86e) | Change |
| --- | --- | --- | --- |
| movie thread (`guest-1060`) | 155.48, 155.55, 155.93 G (spread 0.29%) | 146.70, 146.04, 147.35 G (spread 0.89%) | -5.8%, 622 to 587 M a frame |
| whole process | 168.52, 177.44, 169.70 G (spread 5.2%) | 180.77, 161.61, 163.41 G (spread 11.4%) | -1.9%, inside the spread |

The whole-process total moved inside its spread because pace-dependent threads swing between runs.
Those threads are DXVK's shader compilers, the loading threads and the unnamed host threads. The
runs were at load 12 to 54.

### The ranking after causes 1 and 4 (2026-12-16)

This profile was taken like the first one, but silent, on the 408e86e build. It holds 295174
samples. Translated code is 91.2% and helpers are 8.8%. The top 500 blocks cover 87.7% of the
thread:

| Rank | Cause | Share | Before the fixes |
| --- | --- | --- | --- |
| 1 | Guest GPRs read and written in `X86pCpu` (only R12, R13 and RBP hold guest registers) | 13.8% | 10.8% |
| 2 | Register copies, mostly into EAX to form an address | 12.9% | 10.6% |
| 3 | Lazy flag records (operands and kind word) | 10.6% | 8.5% |
| 4 | The SSE forms themselves, and vector guest memory accesses | 9.2% | 7.4% |
| 5 | x86port helpers: `x86p_flag_cf` 1.5%, `x86p_eflags` 1.5%, `x86p_alu_imul` 1.4%, BSR/BSF 1.1%, `x86p_flag_of` 0.8% | 8.8% | 7.6% |
| 6 | Guest XMM write-through stores to `X86pCpu.xmm` | 8.5% | 17.0% (loads and stores) |
| 7 | The guest memory base: the `lea` per access 6.2%, and reloading R10 after a call or join 0.9% | 7.1% | 9.9% |
|   | Integer ALU, branches and the rest | 25.7% | 25.0% |

The shares are of a thread that is now 13% smaller, so a cause that was not touched grows in
share. The remaining base cost is one instruction per access. Folding `[r10 + offset]` into each
access emitter would remove it (see x86port's `jit_x64_internal.h`).

### Which change for causes 1 and 2 (2026-12-16)

The hot blocks of the 408e86e profile were split by host-instruction pattern. Each share below is
of the thread, over the top 500 blocks:

| Pattern | Share |
| --- | --- |
| Forming an address: a copy of the base register into EAX 3.5%, an add of the displacement 3.9%, an uncached base loaded 1.1%, `lea r11, [r10 + rax]` 6.2%, R10 reloads 0.9% | 15.5% |
| Copies that marshal ALU operands into ESI and EDX and the result back into a cache register | 9.4% |
| Lazy flag record stores | 9.0% |
| Guest GPR loads from `X86pCpu` | 6.1% |
| Guest GPR stores to `X86pCpu` (write-through) | 6.1% |

Calls were rare: blocks containing a call hold 10.1% of the samples, and calls are 0.1% of the
instructions.

- (a) Caching more guest GPRs in volatile host registers could remove at most the 6.1% of loads,
  because the stores are write-through. Every volatile host register is already scratch to some
  emitter, so it would also mean reworking those emitters and spilling around calls.
- (b) Forming the address directly and folding `[r10 + offset]` into each access removes the copy,
  the lea and most of the adds, about 10% of the thread. It changes no guest-visible semantics.
- (c) The profile also shows lazy flag records overwritten by the next record with only memory
  accesses between them (4.1%). Removing them would need the flags to be stale at an access that
  faults. That is a change to fault precision, so it was not taken.

**Fixed: (b)** (x86port f803513). A guest address is now one 32-bit `lea` from the registers where
they are, which wraps as the guest's does. The access addresses `[r10 + offset]` itself. In a
guarded whole-space mapping, an address that is one cached register alone is the offset as it
stands, with nothing copied. A read-modify-write still forms the host pointer, because it computes
into EAX before writing back. Over frames 50 to 300 with `BL2_SILENT_MOVIES=1`, in three
interleaved runs each:

| Thread | Before (x86port 408e86e) | After (f803513) | Change |
| --- | --- | --- | --- |
| movie thread (`guest-1060`) | 148.50, 148.56, 148.06 G (spread 0.34%) | 131.78, 131.66, 130.46 G (spread 1.0%) | -11.5%, 594 to 525 M a frame |
| whole process | spread 2.8% | spread 6.4% | -7.6% |

The runs were at load 8 to 20. The same 408e86e binary measured 146.70 G in the previous
iteration's runs. That puts the drift between sessions at about 1%, well under this change.

### The ranking after causes 1, 4 and the address forming (2026-12-16)

This profile was taken silent on the f803513 build. It holds 263619 samples. Translated code is
91.1% and helpers are 8.9%. The top 500 blocks cover 87.7% of the thread:

| Rank | Cause | Share |
| --- | --- | --- |
| 1 | Guest GPRs in `X86pCpu`: loads 7.8%, write-through stores 6.9% | 15.8% |
| 2 | Lazy flag records; 4.7% are overwritten with only memory accesses between, 4.5% are the last in their block | 12.1% |
| 3 | The SSE forms themselves, and vector guest memory accesses | 10.8% |
| 4 | Guest XMM write-through stores to `X86pCpu.xmm` | 9.9% |
| 5 | Register copies, now mostly ALU operands marshalled into ESI and EDX | 9.2% |
| 6 | x86port helpers: `x86p_eflags` 1.6%, `x86p_flag_cf` 1.6%, `x86p_alu_imul` 1.5%, BSR/BSF 1.1%, `x86p_flag_of` 0.8% | 8.9% |
| 7 | The guest memory base: R10 reloads after a call or join | 1.2% |
|   | Integer ALU, branches, address `lea`s and the rest | 28.6% |

### Which change for causes 1, 2 and 4: fault precision (2026-12-16)

Both remaining candidates make guest state stale somewhere inside a block, so the decision came first.
Where a host fault cannot reach the guest, guest state only has to be exact where something can
observe it. Where a fault is delivered to the guest, today's exact behaviour stays. The observation
points were audited in win32-guest and this port:

- Preemption: one guest thread runs at a time, under the guest lock. The scheduler yields only when a
  run returns on its step budget, so between blocks.
- SuspendThread only changes a count. The target stops at its next budget return or service call,
  both block exits. GetThreadContext and SetThreadContext are not implemented. No APC is ever queued
  to a guest thread.
- This port reads `call.cpu()` only inside services and intercepts, which are block exits.
- No SIGSEGV handler exists in x86port, win32-guest or bl2, so a host fault in the guarded mapping is
  fatal.

Nothing stops a thread inside a block. The observation points are block exits, helper calls and
faults delivered to the guest. The audit is written in x86port's `jit_x64_internal.h` (DEFERRED
WRITE-BACK) and `cpu.h`.

- (1) Dropping flag records overwritten with only memory accesses between them would remove 4.7%.
- (2) Leaving GPR and XMM writes in their host registers until an observation point would remove
  up to 7.7% (XMM stores less distinct targets) plus 4.0% (GPR), on the f803513 profile.

**Fixed: (2)** (x86port 8d8e5e6). The mapping-kind condition is explicit in code
(`plan_defers_writes`: lo 0, size UINT32_MAX, guard_above at least 16). win32-guest's mapping
meets it with its 0x10000-byte guard. A block's dword GPR and whole XMM writes stay in the cache
registers and are stored before any instruction that is not on the deferring list, and before the
block's exit. The deferring list is moves, inline ALU forms, PUSH and POP, and the SSE forms emitted
inline. A narrow GPR write, and an SSE form that reads one register's slot directly, store that
register first. If a deferring instruction ever calls or joins with a register unstored, the block
is translated again with every write stored. x86port's checked build traps unless `X86pCpu` is exact
after every write-back. Its new differential `test_jit_x64_deferred` runs 4000 random programs
against the interpreter across every kind of observation point, and catches ten mutations. Over
frames 50 to 300 with `BL2_SILENT_MOVIES=1`, in three interleaved runs each:

| Thread | Before (x86port f803513) | After (8d8e5e6) | Change |
| --- | --- | --- | --- |
| movie thread (`guest-1060`) | 132.07, 131.74, 131.89 G (spread 0.25%) | 120.06, 120.76, 121.09 G (spread 0.85%) | -8.5%, 528 to 483 M a frame |
| whole process | spread 2.7% | spread 6.3% | -4.9%, inside the spread |

The runs were at load 6 to 20. DXVK's shader threads moved with pace, as before.

### The ranking after deferred write-back (2026-12-16)

This profile was taken silent on the 8d8e5e6 build. It holds 241359 samples. Translated code is
89.3% and helpers are 10.7%. The top 500 blocks cover 85.1% of the thread:

| Rank | Cause | Share | On f803513 |
| --- | --- | --- | --- |
| 1 | Guest GPRs in `X86pCpu`: loads about 9%, stores 5.7% (2.5% still more than one per register in a block) | 14.7% | 15.8% |
| 2 | Lazy flag records; 4.7% are overwritten with only memory accesses between, 5.3% are the last in their block | 13.4% | 12.1% |
| 3 | The SSE forms themselves, and vector guest memory accesses | 10.7% | 10.8% |
| 4 | Register copies, mostly ALU operands marshalled into ESI and EDX | 10.4% | 9.2% |
| 5 | x86port helpers: `x86p_eflags` 2.1%, `x86p_flag_cf` 1.9%, `x86p_flag_of` 1.6%, `x86p_alu_imul` 1.4%, BSR/BSF 1.1% | 10.7% | 8.9% |
| 6 | Guest XMM loads and stores in `X86pCpu.xmm`: stores 1.9% | 2.7% | 9.9% |
| 7 | The guest memory base: R10 reloads after a call or join | 1.3% | 1.2% |
|   | Integer ALU, branches, address `lea`s and the rest | 31.7% | 28.6% |

The shares are of a thread that is 8.5% smaller, so a cause that was not touched grows in share.
The GPR stores left are mostly the write-back before an instruction that does not defer: a SETcc,
a shift, a carry form or a helper.

### Flag records across memory moves, and more deferring forms (2026-12-16)

Both follow-ups use the same fault-precision rule as deferred write-back, and both were measured on
their own, over frames 50 to 300 with `BL2_SILENT_MOVIES=1`.

**Fixed: flag records overwritten with only memory accesses between them** (x86port ae7d4d4). The
dead-flag scan stopped at any memory operand. In the guarded whole-space mapping it now passes
data-only forms with any operands: MOV, MOVZX, MOVSX, XCHG, PUSH, POP, and SIMD forms that touch no
flags. It also takes an ALU, shift or NEG killer with a memory operand. The gain is larger than the
4.7% of record stores, because a dead record also skips its helpers. `x86p_flag_cf` fell from 1.9%
of the thread to 0.3%, `x86p_flag_of` from 1.6% to 0.3%, and `x86p_alu_imul` from 1.4% to 0.5%.

| Thread | Before (x86port 8d8e5e6) | After (ae7d4d4) | Change |
| --- | --- | --- | --- |
| movie thread (`guest-1060`) | 121.08, 119.28, 120.66 G (spread 1.5%) | 104.30, 103.80, 104.90 G (spread 1.1%) | -13.3%, 481 to 417 M a frame |

**Added, gain not shown: constant shifts, and SETcc and CMOVcc on a proven flag kind, defer their
writes** (x86port c351f16). Six runs of each build, interleaved, gave a movie-thread change of
-1.0% (6 against 5) against spreads of 0.7% and 2.3%. Three of those pairs alone gave -1.4%. That
is inside the noise, so the change is kept for correctness and coverage, not as a measured win.

One of the seven c351f16 runs, counting the profile, retired 188.1 G on the movie thread instead of
about 104 G. Its frames came at a steady 0.113 s, not in bursts. The next section finds the cause:
the game's own GPU wait.

### The outlier: the game's own GPU wait (2026-12-16)

The c351f16 build was run again with per-thread counts and with `perf record -e instructions:u
-c 2000000` on the movie thread. Samples were kept only for a high run. Each run also sampled every
guest thread's state and blocking futex from `/proc` every 2 ms, read `schedstat` at both ends, and
took one gdb backtrace of every thread afterwards. The script is `run_hunt.py` in the job's tmp. Of
the six runs planned, three finished. The tool stopped the series during the fourth because the
machine was low on memory, and it was not restarted.

| Run | Movie thread | Window | Load |
| --- | --- | --- | --- |
| 1 | 103.8 G | 15.4 s | 6.7 to 7.2 |
| 2 | 106.1 G | 27.1 s | 7.0 to 8.4 |
| 3 | **1102.5 G** (10.6 times) | 120.2 s | 13.0 to 14.7 |

Run 3 is the outlier again, larger this time. Its samples show the extra work. 76% of the movie
thread's samples are in host code, led by `engine_run`, the service path, `dxvk::D3D9Query::GetData`,
`dxvk::DxvkEvent::test` and win32-guest's `query_get_data`. 17.6% are in three guest blocks at
`0x00EF7CF1` to `0x00EF7D37` in `Borderlands2.exe`. That code is a polling loop with a
timeout:

- It calls `IDirect3DQuery9::GetData(query, &result, 4, D3DGETDATA_FLUSH)` and
  `QueryPerformanceCounter`.
- It stops on success, or after 0.5 s (the constant at `0x0166BF08`).
- It loops while the result is `S_FALSE`.

So the game busy-waits on an event query until the GPU finishes. The same loop spins on Windows.
win32-guest passes `GetData` straight to DXVK with the guest's flags, including the flush.

The GPU finished late in that run. The unnamed host threads, which are the driver's, retired
113.2 G. DXVK's shader threads retired 5.5 G. In normal runs those figures are about 11 G and
almost nothing. So pipelines were being compiled during the movie. Run 2 also compiled (91.1 G and
5.1 G) but stayed normal, and the earlier 188 G outlier compiled little (12.7 G and 0.25 G). Other
programs were using this machine's GPU in the same period.

Mesa's shader cache (`~/.cache/mesa_shader_cache`) is at 1.1 G, past Mesa's 1 G default, and it is
shared with every other program here. So it evicts this game's pipelines from time to time.

**Verdict:** this is the game's own GPU wait, stretched by GPU latency that comes from outside the
translated code: driver shader compiles and a shared GPU. It is not a codegen defect. It is not a
win32-guest timing or wake-up defect either, because the spinning thread waits on the GPU, not on
another guest thread. It is not Bink's code: the loop is in the game's renderer, which plays Bink
on the same thread. No issue was opened. Movie-thread instruction counts on this machine can
therefore jump whenever the GPU is slow. A comparison should check the driver threads' total and
drop runs where they compiled.

### Bink's threads and the one-guest-thread rule (2026-12-16)

Bink decodes MegaIntro on the movie thread (`guest-1060`) alone:

- `bink2w32.dll` creates one thread of its own (`0x1098`, at `0x10AAC730`). It retires about 66 K
  instructions a frame, 0.016% of the movie thread's 415 M.
- Every other guest thread together retires under 1.3% of it.

So there is no decode parallelism for the one-thread rule to serialise.

What the rule costs is the movie thread's turns. win32-guest's `GuestLock` is a ticket lock. The
movie thread yields it every 65536-step run budget whenever another thread is queued, and then
waits for its next turn. From the `/proc` samples, with the futex words named as
`GuestLock::turn_` (`Process` + 0xE18, from gdb):

| Run | Movie thread on-CPU | Waiting for its lock turn | Other waits | Other guest threads on-CPU |
| --- | --- | --- | --- | --- |
| 1 (normal) | 79.3% | 9.1% | 10.7% | about 2% together |
| 2 (compiling) | 52.1% | 29.0% | 17.3% | 4.1% (`guest-1058`) and about 2% |
| 3 (outlier) | 77.7% | 18.2% | 2.1% | 4.3% (`guest-1058`) and about 1% |

The movie thread waits for its turn far longer than the other guest threads run. Most of that
wait is the hand-off itself: one thread is woken, runs briefly, yields, and the movie thread is
woken again. That is 9% of the movie thread's wall time in a clean run, and up to 29% when the
host is busy. Codegen still sets most of the limit: the thread is on a CPU 79% of the time in a
clean run. The lock hand-off is the next limit, ahead of everything in the codegen ranking but
its first two causes.

The next section corrects this. The "about 2%" missed the game thread, which runs on the host's main
thread and is named after the binary rather than `guest-1004`. Most of the turn wait is that
thread's own work, not the hand-off.

### Who takes the guest lock's turns during the movie (2026-12-16)

win32-guest f099605 adds `LUCENT_DEBUG=sched`, which reports the guest lock's turns once a second.
For each thread it gives the turns and the held share. For each reason a thread gave the lock up
it gives the rate, the time in the wait, the time queued for the next turn, the time the lock lay
free before the turn, and the turns that followed. A reason is a run budget, Sleep(0), or the
service it blocked in, with its guest caller and whether the wait was signalled or timed out.

The runs covered frames 50 to 300, silent, on a fresh profile, on x86port c351f16. Each run read
every thread's `schedstat` and context switches at both ends, sampled the guest threads' states
every 2 ms, and ran `perf stat --per-thread`. Ten runs were taken:

- Four were GPU-bound. Other programs held the GPU at 99%, and the movie thread retired 207 to 724 G
  in the game's `GetData` spin (see the outlier above).
- Three compiled pipelines, so their driver or DXVK shader threads retired far more than usual.
- Three were clean: they had the usual movie-thread count (104 G), little driver work, and the GPU
  mostly idle. Their numbers follow.

| | Run A | Run B | Run C |
| --- | --- | --- | --- |
| load, fps (frames 50 to 300) | 7.4 to 8.0, 12.8 fps | 15.7 to 16.1, 16.2 fps | 16.0 to 16.5, 12.1 fps |
| movie thread (`0x1060`): holds the lock (on a CPU) | 76.8% (77.3%) | 78.6% (78.7%) | 76.0% (75.5%) |
| movie thread: queued for its turn | 12.1% | 12.7% | 13.6% |
| of that, the lock free before its turn | 0.5% | 0.5% | 0.8% |
| movie thread: in its own guest waits | 11.1% | 8.7% | 10.4% |
| game thread (`0x1004`, main): holds the lock (on a CPU) | 12.8% (11.2%) | 13.3% (9.5%) | 12.8% (11.9%) |
| every other guest thread: holds the lock | 2.3% | 2.5% | 4.1% |
| lock free with a thread queued, any thread | 1.2% | 1.3% | 2.3% |
| lock free before a thread returning from a wait asked | not measured | 4.3% | 4.8% |
| hand-offs a second | 1039 | 1133 | 967 |
| movie thread's voluntary context switches a second | 562 | 639 | 527 |

These are the threads that take turns, at Run B's rates, and why each one wakes:

- **The movie and render thread (`0x1060`)** gives the lock up at about 400 run budgets a second,
  each after about 1.9 ms. It also waits about 13 times a second in `0x004ce441`, a
  WaitForSingleObject wrapper with a timeout. That is the render thread waiting for the game thread's
  next commands, and it is the movie thread's "other waits" (8.7 to 11.1%).
- **The game thread (`0x1004`)**:
  - It runs 156 to 186 run budgets a second, of about 0.6 ms each.
  - It waits 15 to 23 times a second in `0x004ce441`, signalled, for the render thread.
  - It calls Sleep about 30 times a second, through `0x004ce8c1`, in the wrapper that takes seconds.
    Sleep(0) makes up most of those calls, and a few Sleep(n) calls time out.
  - A `perf record` of it over the same frames found 8.9 G instructions spread over the game's code,
    with the hottest block at 2.7%. That is game work, not a poll.
- **Wwise (`0x1058`)** wakes on a 10 ms WaitForSingleObject timeout at `0x01315d4c`, 92 to 93 times
  a second. Each time it waits about 0.65 ms for a turn and then runs 25 to 45 us.
- **Bink's thread (`0x1098`)** and the pool threads (`0x10b0`, `0x10bc`, `0x10c0`, `0x1024`, `0x1048`)
  each wake 6 to 20 times a second on signalled events and run under 0.3 ms.
- No message-queue poll, DirectSound poll or DXVK callback takes a turn.

What the lock costs the movie thread is therefore the game thread's turns: 10 to 13% of wall time
that Windows would run on another core. The hand-off itself is the lock lying free while a woken
thread gets back to a CPU, 11 to 20 us a turn. That comes to 0.5 to 0.8 points of the movie thread's
wait in clean runs. It grows with host load. At load 12 it was 3.1 points. At load 27 it was 4.3
points, plus 5.1 points at the budget yield itself, because the woken thread preempts the yielding
one. The lock lies idle with no thread queued 4.3 to 4.8% of the time, while every thread waits on a
timer.

**Verdict: no change to the lock.** A spin before the futex sleep or a direct hand-off to the next
ticket could remove at most the 0.5 to 0.8 points. That is well inside the run-to-run spread of the
clean runs (12.1 to 16.2 fps), and it is not the player's limit on an unloaded machine. Sleep(0),
SwitchToThread and the arrival order stay as they are. Parallel guest execution would help: the game
thread running beside the render thread. That is recorded in win32-guest's `docs/ideas.md`.

The channel's own cost is small. With it on, the movie thread retired 104.1 to 105.3 G in the clean
runs, against 103.8 to 106.1 G on the same x86port without it. Off, each hook is one cached branch.
On the pinned build with the channel on, the boot reached the main menu, Options and Extras opened
and closed (the walk ended 117 s after launch), and Quit exited 0.

### Wall time after these fixes (2026-12-16)

This is wall time, not a perf-units result. It was one run of the c351f16 build with movie sound
on, as shipped, on this 16-thread machine at load 7.0 to 9.2. MegaIntro decoded frames 50 to 2000
at **18.6 fps** on average. The running average rose from 13.9 fps at frame 150 to 18.6 fps at
frame 2000, as the load fell from 9.2 to 7.0. The movie is 29.97 fps. The earlier figures, also wall time, were about 12 fps
(the coordinator's reading before this work) and about 10 fps (issue 0008, at load 20 to 95).

### The ranking after these fixes (2026-12-16)

This profile was taken silent on the c351f16 build. It holds 209039 samples. Translated code is
94.2% and helpers are 5.8%. The top 500 blocks cover 90.4% of the thread:

| Rank | Cause | Share | On 8d8e5e6 |
| --- | --- | --- | --- |
| 1 | Guest GPRs in `X86pCpu`: stores 6.5% (2.9% more than one per register in a block), loads the rest | 17.7% | 14.7% |
| 2 | The SSE forms themselves, and vector guest memory accesses | 12.6% | 10.7% |
| 3 | Register copies, mostly ALU operands marshalled into ESI and EDX | 11.5% | 10.4% |
| 4 | Lazy flag records: 5.5% are the last in their block, 0.8% still dead with memory between | 9.0% | 13.4% |
| 5 | x86port helpers: BSR/BSF 1.6%, `x86p_eflags` 1.1%, `x86p_alu_imul` 0.5% | 5.8% | 10.7% |
| 6 | Guest XMM loads and stores in `X86pCpu.xmm` | 3.1% | 2.7% |
| 7 | The guest memory base: R10 reloads after a call or join | 1.3% | 1.3% |
|   | Integer ALU, branches, address `lea`s and the rest | 35.0% | 31.7% |

## Loops, long blocks and side exits (2026-12-23)

x86port kept the guest's registers in host registers across more of the decoder: forward branches leave a
block out of line, a block that loops on itself keeps its registers in place, blocks hold up to 256
instructions, and flag records die across the forms that keep some flags. win32-guest guards both edges of
guest memory, so a displacement stays in the host's addressing. Same method as above (movie thread, frames
50 to 300, silent), one run a step unless two are given, machine load 16 to 40:

| Step | Movie thread, G instructions |
|---|---|
| af734c0 | 103.3 |
| forward branches out of line, displacements folded (6c90775, a6dd750) | 80, then 66.7 |
| loops in place (4d4b265) | 65.4 |
| long blocks, dead flags, narrow SSE moves in registers (a1cfa1f) | 54.1, 53.7 |
| the same frames on the host CPU, the floor | 24.0 |

The thread now runs at 2.2 times the floor. Guest memory accesses are 18% of it, the SSE forms 7.5%, jumps
7.5%, guest register loads 7% and stores 5%, register copies 5.5%, flag records 5%.
Wall time was not comparable: the runs gave 3.5 to 13.5 frames a second with the machine's load.

**Tried and dropped:** making a compare's flag record only where the branch after it leaves the block. Two
pairs of runs gave 218.0 and 213.9 M a frame without it, 215.1 and 210.5 M with it, 1.5%, and the level's
frame showed no gain. It is not worth its 250 lines.

## The level load alone (2026-12-23)

Continue into Glacial_P on the JIT, one run, screenshots about every second, machine load 15 to 20: the loading
screen ends 16 s after the key press and the level is playable at 20 s. It took 3.5 to 4 minutes behind the
movie on 2026-12-15. In a profiled run the game thread did most of the guest's work in the first ten seconds
(36 G instructions), and DXVK's shader threads another 42 G.

## Wall time on a quiet machine (2026-12-23)

New Game's intro from its frame 300 on, 60 s in four parts, movie sound on, no profiler, the builds in turn:

| Build (x86port) | Frames a second | Machine load at the end |
|---|---|---|
| eaf4f9e | 29.6, 29.5, 28.0, 30.0 | 1.8 |
| af734c0 | 13.2, 12.3, 14.3, 16.6 | 7.4 |
| eaf4f9e | 21.4, 26.3, 16.4, 10.1 | 14.5 |
| af734c0 | 11.7, 9.4, 10.4, 19.4 | 13.4 |

So the movie (29.97) plays in real time on this desktop when nothing else runs, in one run, with nothing to
spare: any other load slows it. The old build was not measured at a load as low.

## To do

- Headroom: a slower machine will not hold the movie's rate. The next causes in the generated code are each a
  few percent; the game thread's turns under the one-thread rule are 10 to 13% of wall time.
- The level load behind the movie, which shares the guest lock with the decoder, is still to be timed.
