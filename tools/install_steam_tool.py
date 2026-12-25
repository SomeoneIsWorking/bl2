"""Makes the port startable from Steam: `uv run --frozen python tools/install_steam_tool.py`.

Builds the tree (default `player`) and puts the port into Steam's compatibility tools. Then, in Steam: restart it once,
open Borderlands 2's Properties, Compatibility, and choose "Borderlands 2 native port". Play starts the port, with the
saves Steam Cloud syncs.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import game_install, guest_system, native_build, steam_tool  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tree", default="player", choices=native_build.TREES)
    parser.add_argument("--into", type=Path, help="the folder to put the tool in, instead of Steam's")
    parser.add_argument("--every-library", action="store_true",
                        help="take along all libraries but the C library, for another computer")
    options = parser.parse_args()
    binary = native_build.build(options.tree)
    system32 = guest_system.ensure(game_install.game_dir())
    tools = options.into or steam_tool.steam_tools()
    print(f"installed: {steam_tool.install(binary, system32, tools, options.every_library)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
