"""Maintainer build: `uv run --frozen python tools/build.py [--tree agent|player] [--run]`.

Builds the named tree (default `agent`) with the same modules `./run.sh` uses. `--run` then maps the
install named by GAME_PC_DIR headlessly, with the guest system32 prepared from its redistributables.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import game_install, guest_system, native_build  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tree", default="agent", choices=native_build.TREES)
    parser.add_argument("--run", action="store_true", help="run bl2native on the install")
    options = parser.parse_args()
    binary = native_build.build(options.tree)
    if not options.run:
        return 0
    game = game_install.game_dir()
    environment = {**os.environ, "GAME_PC_DIR": str(game),
                   "BL2_GUEST_SYSTEM32": str(guest_system.ensure(game))}
    return subprocess.run([str(binary)], env=environment).returncode


if __name__ == "__main__":
    raise SystemExit(main())
