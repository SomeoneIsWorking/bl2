"""`./run.sh`: provision the shared repositories, build the player tree and launch the port.

A player supplies the matching Windows install (`GAME_PC_DIR` in `.env`, or `./game`) and Clang.
"""

from __future__ import annotations

import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent / "tools"))

from bl2 import game_install, guest_system, native_build  # noqa: E402


def main() -> int:
    if len(sys.argv) != 1:
        raise SystemExit("bootstrap: takes no arguments")
    game = game_install.game_dir()
    binary = native_build.build("player")
    system32 = guest_system.ensure(game)
    os.execve(binary, [str(binary)],
              {**os.environ, "GAME_PC_DIR": str(game), "BL2_GUEST_SYSTEM32": str(system32)})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
