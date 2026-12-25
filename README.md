# Borderlands 2 native port

Runs the player's own Windows `Borderlands2.exe` (Steam, changelist 2863302) natively on Linux: its
x86-32 code is executed by [x86port](https://github.com/SomeoneIsWorking/x86port)'s JIT, without Wine
or Proton, and subsystems are replaced with native code over time.

## Status

Early. The game boots to its menus and plays its first level, with gaps; see
[docs/project-state.md](docs/project-state.md). What we know of the game itself is in
[bl2-decomp](https://github.com/SomeoneIsWorking/bl2-decomp), a submodule here.

Planned enhancements over the original, each an addition rather than original behaviour:

- a boot that does not wait on the DLC checks;
- resolutions as 720p, 1080p and so on in the screen's own shape, Auto by default (done);
- a right stick that keeps up while a scope is up, with its own sensitivity slider (done);
- character introductions and other in-engine scenes that Escape, Space or the gamepad's A skips, and waits for Claptrap
  cut short by holding Backspace or both sticks in (done; tried in the first level so far);
- an "I don't think Claptrap is funny" option that ends his lines at once and doubles his pace (done);
- two players on one screen, the console versions' mode: press Start on a second controller in the main menu (done);
- physics that runs well without an NVIDIA GPU (PhysX 2.8.4 replaced behind its own API).

## Setup

Needs Linux x86-64, Clang, Git and [uv](https://docs.astral.sh/uv/), and your own Steam copy of
Borderlands 2 installed as the Windows build (Steam: force Proton for the game, so the Windows
depot downloads). Copy `.env.example` to `.env` and set `GAME_PC_DIR` to that install, then:

```sh
./run.sh
```

To start it with Steam's Play button: `uv run --frozen python tools/install_steam_tool.py`, restart Steam, and choose
"Borderlands 2 native port" under the game's Properties, Compatibility. It uses the characters Steam Cloud syncs.

No game files are part of this repository.

Built with AI assistance (Claude and other LLMs).
