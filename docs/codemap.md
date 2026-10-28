# Codemap

Where each concept lives. State is in [project-state.md](project-state.md), goals in
[project-goals.md](project-goals.md), RE evidence in [RE/](RE/) and the ordered RE chain in
[re-frontier.md](re-frontier.md).

Dependency direction: `app -> config, title, loader -> pe -> guest -> x86port`. `lucent` (logging,
config, hashing) may be used by any layer; nothing below `app` reads the environment.

| Module | Owns | Entry point |
|---|---|---|
| `src/app/` | composition of one run: config, identity check, address space, loader, run-end reports | `main` |
| `src/config/` | the command line and environment, read once into `RunConfig` (`--exe`, `GAME_PC_DIR`) | `bl2::config::load_run_config` |
| `src/title/` | the supported retail build: exe path inside the install, SHA-256 identity | `bl2::title::require_retail_build` |
| `src/guest/` | the 32-bit guest address space: 4 GiB host reservation, page commit, the `X86pMem` x86port executes against, the checked store that binds import slots | `bl2::guest::AddressSpace` |
| `src/pe/` | PE32 files read from disk and images placed in the guest address space (preferred base, else the floating range); parsing, relocation and the import and export tables are x86port's `pe_image` | `bl2::pe::ImageFile`, `bl2::pe::MappedImage` |
| `src/loader/` | which modules get mapped, import binding to guest exports and forwarders, the run-end unresolved-import report | `bl2::loader::ModuleLoader`, `bl2::loader::UnresolvedImports` |
| `tools/bl2/` | Python: shared-repo pins and resolution, the install location, the Clang/Ninja build of `build/agent` and `build/player` | `shared_repos.ensure`, `native_build.build` |
| `tools/build.py` | maintainer build and headless run | `main` |
| `bootstrap.py` | `./run.sh`: build `build/player` and launch | `main` |
| `tools/ghidra/Bl2Query.java` | read-only Ghidra queries over `build/ghidra/openbl2.gpr` | `analyzeHeadless … -postScript Bl2Query.java <out> <mode> …` |

Shared repositories (consumed, never edited in `vendor/`): `x86port` (x86-32 CPU, memory, JIT, PE32 images),
`jit-common` (code cache, consumed by x86port), `lucent` (logging, config, SHA-256).
