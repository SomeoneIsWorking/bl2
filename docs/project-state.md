# Project state

## Comparison baseline

The retail Windows `Borderlands2.exe` (CL 2863302) under Proton: boot movies, the press-start screen,
the startup steps (DLC enumeration, patcher download, SHiFT sign-in) and the main menu, with
NVIDIA's PhysX 2.8.4 on the CPU. Intended deltas: no Wine or Proton (S001-S005), a boot that does not
wait on DLC checks (S007), and physics that runs well without an NVIDIA GPU (S008).

## Current focus

**S002 — map the retail exe.** Blocked until the Windows depot is on disk; static RE continues
meanwhile.

## Capability inventory

| ID | Capability or outcome | State | Depends on | Goals |
|---|---|---|---|---|
| S001 | Native build: Clang and Ninja under `build/`, pinned shared repos, `./run.sh` | partial: builds `bl2native`; launches only to its refusal while the exe is absent | — | G1 |
| S002 | The retail exe and its shipped DLLs mapped into guest memory, imports bound, unresolved imports reported at run end | blocked: `Binaries/Win32/Borderlands2.exe` absent; the Windows depot is downloading | S001 | G1 |
| S003 | Host Win32, CRT and DirectX services for the imports S002 reports | missing | S002 | G1 |
| S004 | Guest execution from the exe entry point under the x86port JIT | missing | S002, S003 | G1 |
| S005 | Main menu reached and usable | missing | S004 | G1 |
| S006 | Control channel (`lucent::http`), hidden-window mode, live case harness | missing | S004 | G1 |
| S007 | DLC checks at boot measured, then made fast or cached | partial: static path documented ([DLC at boot](RE/dlc-boot.md)); not measured | S005 | G2 |
| S008 | Physics replacement behind the PhysX 2.8.4 API | partial: surface and options documented ([PhysX](RE/physx.md)); engine choice pending | S004 | G3 |
| S009 | Steam API answered so pre-init passes its gate | missing ([Steam](RE/steam.md)) | S002 | G1 |

## Evidence

- S001: `uv run --frozen python tools/build.py` builds `build/agent/bl2native` with Clang;
  `bl2native` refuses a missing exe, a missing `GAME_PC_DIR` and a wrong build by SHA-256.
- S002: the loader (`src/loader/`) maps through x86port's `pe_image`, covered by x86port's
  `test_pe_image`; it has not run on the retail exe.
