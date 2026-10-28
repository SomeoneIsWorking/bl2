# AGENTS.md

This is the project-specific authority; `CLAUDE.md` points here.

## What this is

A native port of **Borderlands 2** (Windows PC build). The x86-32 machine code
of the player's own `Borderlands2.exe` is executed at runtime by
`shared/x86port`'s engine, the way `~/repo/pc/xmen2` runs `XMen2.exe`; then
subsystems are replaced with hand-written native code while the rest keeps
working. `docs/project-goals.md` owns the outcomes.

## Setup

`GAME_PC_DIR` in `.env` (gitignored) names the Windows install. Game files never
enter git. The Ghidra project of the Windows exe is `build/ghidra/openbl2.gpr`
(inherited from the retired openbl2 reimplementation; program `Borderlands2.exe`).

## Prior work

`https://github.com/SomeoneIsWorking/openbl2` is a retired from-scratch engine
reimplementation of the same build. Its `docs/` hold reverse-engineering notes
(boot and front-end flow, UPK and UnrealScript formats, Ghidra natives); read
them through `gh api` and move what is used into this repo's own docs, recorded
in `docs/prior-art.md`.

## Build and run

`./run.sh` is the player's path (provision, build `build/player`, launch); agents never run it.
Maintainers use the same modules headlessly:

```sh
uv run --frozen python tools/build.py          # build build/agent with Clang + Ninja
uv run --frozen python tools/build.py --run    # then map the install in GAME_PC_DIR and report
build/agent/bl2native --exe <path>             # direct; refuses any exe but the supported build
```

Shared repositories are pinned in `tools/bl2/shared_repos.py` and cloned into `vendor/shared/`.
To work on one, edit its dev checkout under `~/repo/shared/<name>` and build against it with
`X86PORT_DIR=~/repo/shared/x86port` (or `SHARED_DIR=~/repo/shared`); land it there, then move the pin.

## Where things are

`docs/codemap.md` (modules), `docs/project-state.md` (what works), `docs/re-frontier.md`
(`re_frontier.py next`), `docs/RE/` (binary evidence), `docs/prior-art.md`.
`tools/ghidra/Bl2Query.java` answers Ghidra questions headlessly:

```sh
analyzeHeadless build/ghidra openbl2 -process Borderlands2.exe -noanalysis -readOnly \
  -scriptPath tools/ghidra -postScript Bl2Query.java scratch/re/out.txt batch scratch/re/queries.txt
```
