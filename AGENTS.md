# AGENTS.md

This is the project-specific authority; `CLAUDE.md` points here.

## What this is

A native port of **Borderlands 2** (Windows PC build). The x86-32 machine code
of the player's own `Borderlands2.exe` is executed at runtime by
`shared/x86port`'s engine, the way `~/repo/pc/xmen2` runs `XMen2.exe`; then
subsystems are replaced with hand-written native code while the rest keeps
working. `docs/project-goals.md` owns the outcomes.

## Setup

`GAME_PC_DIR` in `.env` (gitignored) names the Windows install. The Ghidra
project of the Windows exe is `env-assets/ghidra/openbl2.gpr` (program
`Borderlands2.exe`).

## Prior work

`https://github.com/SomeoneIsWorking/openbl2` is a retired from-scratch engine
reimplementation of the same build. Its `docs/` hold reverse-engineering notes
(boot and front-end flow, UPK and UnrealScript formats, Ghidra natives);
the decomp's `docs/prior-art.md` records what is taken from it.

## Build and run

`./run.sh` is the player's path (provision, build `build/player`, launch).
Maintainer commands:

```sh
uv run --frozen python tools/build.py          # build build/agent with Clang + Ninja
uv run --frozen python tools/build.py --run    # then map the install in GAME_PC_DIR and report
build/agent/bl2native --exe <path>             # direct; refuses any exe but the supported build
ANDROID_HOME=<sdk> uv run --frozen python tools/build_android.py   # the debug APK
```

Shared repositories are pinned in `tools/bl2/shared_repos.py` and cloned into `vendor/shared/`.
Build against a dev checkout with `X86PORT_DIR=~/repo/shared/x86port` (or `SHARED_DIR=~/repo/shared`).

## Where things are

`docs/codemap.md` (modules), `docs/project-state.md` (what works), `docs/physics.md`,
`docs/audio.md` and `docs/steam.md` (how our replacements work).

What we know of the game itself is in the decomp, the submodule `external/bl2-decomp`
(`git submodule update --init`): notes, symbol map, RE frontier, prior art. A finding or a new guest
address is committed there first, and the submodule is bumped in the change that uses it. Its
`tools/re/ghidra_scripts/Bl2Query.java` answers Ghidra questions headlessly:

```sh
analyzeHeadless env-assets/ghidra openbl2 -process Borderlands2.exe -noanalysis -readOnly \
  -scriptPath external/bl2-decomp/tools/re/ghidra_scripts -postScript Bl2Query.java scratch/re/out.txt batch scratch/re/queries.txt
```

- Per-operation cost metering is missing and needs building: Lucent `lucent::perf` scopes (`OperationMeter`) reporting the run-end lines of the re-harness `perf-units` skill.
