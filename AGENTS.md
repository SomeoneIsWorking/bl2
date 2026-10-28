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
