---
id: 0016
title: A decomp for this build, and guest addresses from its symbol map
status: done
created: 2026-12-23
---

The user asked on 2026-12-23 that every port stand on a decomp of its exact build, with our
reverse engineering kept there and not in the port, before other work on the title goes on.

## Goal

[bl2-decomp](../../external/bl2-decomp/README.md) holds what we know of the game: notes, symbol map, RE
frontier, prior art. The port reads every guest address, structure size and field offset from
constants generated from `external/bl2-decomp/config/`, never a hand copy. A finding is
committed to the decomp first; the port bumps the submodule in the change that uses it.

## What was done (2026-12-23)

1. **The split.** bl2-decomp is public and pinned as a submodule. `docs/RE/`, the frontier and prior
   art moved there and left pointers. How our replacements work stays here ([physics](../physics.md),
   [audio](../audio.md), [Steam](../steam.md)).
2. **Generated constants.** symbol-constants, pinned in `tools/bl2/shared_repos.py`, generates
   `bl2::symbols::<image>` into the build tree and checks the maps against `config/images.toml` on every
   build. `tools/bl2/decomp.py` checks the submodule out at its pin, and leaves one with newer work alone.
3. **Addresses, field offsets and PhysX vtable slots** in `src/title/`, `src/physics/` and
   `tools/place_player.py` come from the maps. PhysX's types and flags stay in `nx_abi.hpp`.
4. **Names.** The names that are not in the game's own files are gone from the code, the log and the
   docs, old issues included; ours say what the function does.

Proof: the 19 changed source files that compile were built from the old and the new source with the same
flags. 17 give the same machine code and data. The other two, `movie_overrides.cpp` and `bug_reports.cpp`,
had text renamed. In runs, Continue loads Windshear Waste over Jolt on the host CPU and `place_player.py`
moves the player; on the JIT with a fresh profile Escape skips New Game's intro, Class Select follows, and
Quit exits with 0.

A new address or offset is named in the decomp's maps first and used through the generated constant.
