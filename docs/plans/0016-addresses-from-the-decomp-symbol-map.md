---
id: 0016
title: A decomp for this build, and guest addresses from its symbol map
status: in-progress
created: 2026-12-23
---

The user asked on 2026-12-23 that every port stand on a decomp of its exact build, with our
reverse engineering kept there and not in the port, before other work on the title goes on.

## Goal

[bl2-decomp](../../external/bl2-decomp/README.md) holds what we know of the game: notes, symbol map, RE
frontier, prior art. The port reads every guest address, structure size and field offset from
constants generated from `external/bl2-decomp/config/`, never a hand copy. A finding is
committed to the decomp first; the port bumps the submodule in the change that uses it.

## Stages

1. **The split** (done 2026-12-23): bl2-decomp is public and pinned as a submodule. `docs/RE/`,
   the frontier and prior art moved there and left pointers. How our replacements work stays here
   ([physics](../physics.md), [audio](../audio.md), [Steam](../steam.md)).
2. **Generated constants.** symbol-constants, pinned in `tools/bl2/shared_repos.py` at
   3c19601628f6f4a6293016c6e0721fb8dc85b5eb, generates `bl2::symbols::<image>` into the build tree and
   checks the maps against `config/images.toml` on every build. `bootstrap.py` and `tools/build.py` fetch
   the submodule when it is absent, since the build then needs it.
3. **Named addresses**, in this order. Each takes the map's name
   ([the differences](../../external/bl2-decomp/docs/our-names.md)):
   1. `src/title/engine_objects.cpp`: `g_Names`, `g_Objects`
   2. `src/title/startup_overrides.cpp`: `UObject_ProcessEvent`
   3. `src/title/movie_overrides.cpp`: `FullScreenMovie_Play`; `GameThreadPlayMovie` and
      `FFullScreenMovieBink` go from the code, the log and the docs, since the game's own files do not
      hold those names
   4. `src/title/dlc_installation.cpp`: `g_DlcAsynchronousInstallation`
   5. `src/physics/nx_module.cpp`, `src/physics/nx_census.cpp`: `PhysX_CreateScene`, `g_PhysicsSdk`
   6. `src/physics/nx_abi.hpp`: `RadialForceFieldKernel_vtable`
   7. `tools/place_player.py`: `g_Names`, `g_Objects`, read from the symbol file
4. **Layouts.** `src/title/engine_objects.hpp` and `src/physics/nx_abi.hpp` take their field offsets from
   the decomp's `config/layouts/`, which already holds them; the flags and types stay in `nx_abi.hpp`.

Until stage 3 reaches a file, a new address still goes to the symbol map first.

## Done when

No guest address or field offset is a literal in `src/` or `tools/` outside generated code, and the
boot, Continue, a skipped intro and the Jolt level still work.
