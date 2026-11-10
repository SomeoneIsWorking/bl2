"""Maintainer build: `uv run --frozen python tools/build.py [--tree agent|player] [--run]`.

Builds the named tree (default `agent`) with the same modules `./run.sh` uses. `--run` then maps the
install named by GAME_PC_DIR with its window hidden, with the guest system32 prepared from its redistributables.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import game_install, guest_system, native_build  # noqa: E402
from bl2.refusal import refuse  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tree", default="agent", choices=native_build.TREES)
    parser.add_argument("--run", action="store_true", help="run bl2native on the install")
    options = parser.parse_args()
    binary = native_build.build(options.tree)
    if not options.run:
        return 0
    if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        refuse("the hidden window opens on the desktop session: run from a shell with DISPLAY or WAYLAND_DISPLAY set")
    game = game_install.game_dir()
    environment = {**os.environ, "GAME_PC_DIR": str(game),
                   "BL2_GUEST_SYSTEM32": str(guest_system.ensure(game)), "BL2_HIDDEN_WINDOW": "1"}
    # STOPGAP: show the splash once win32-guest has GDI and windows off the main thread, because
    # UE3's splash paints a file bitmap through GDI on its own thread and neither exists yet.
    os.execve(binary, [str(binary), "--", "-nosplash"], environment)


if __name__ == "__main__":
    raise SystemExit(main())
