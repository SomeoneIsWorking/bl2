"""The port as a compatibility tool of Steam's: a folder Steam lists under a game's Properties, Compatibility.

Steam then runs the port when the player presses Play, instead of Proton. The folder is complete in itself, so it stays
usable while the repository is rebuilt.
"""

from __future__ import annotations

from pathlib import Path
import re
import shutil
import subprocess

from bl2.refusal import refuse

NAME = "bl2-native"
TITLE = "Borderlands 2 native port"
LAUNCHER = "bl2-from-steam"

TOOL_MANIFEST = f'''"manifest"
{{
  "version" "2"
  "commandline" "/{LAUNCHER} %verb%"
}}
'''
COMPATIBILITY_TOOL = f'''"compatibilitytools"
{{
  "compat_tools"
  {{
    "{NAME}"
    {{
      "install_path" "."
      "display_name" "{TITLE}"
      "from_oslist" "windows"
      "to_oslist" "linux"
    }}
  }}
}}
'''
# Steam's own library folders hold older libraries than the port was built with.
SCRIPT = '''#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$here/lib"
export BL2_GUEST_SYSTEM32="$here/system32"
export BL2_JOLT_PHYSICS=1
exec "$here/bl2native" --steam "$@"
'''
# The host's own whatever else is taken along: the C library, and what must match it.
HOSTS = re.compile(r"(ld-linux.*|lib(c|m|dl|rt|pthread|resolv|util))\.so\..*")
DXVK = "libdxvk_d3d9.so.0"


def steam_tools() -> Path:
    """Where the Steam client of this account looks for the player's compatibility tools."""
    root = Path.home() / ".steam" / "root"
    if not root.is_dir():
        refuse("no Steam client is installed for this account (~/.steam/root); name a folder with --into")
    return root / "compatibilitytools.d"


def _libraries(binary: Path) -> dict[str, Path]:
    listing = subprocess.run(["ldd", str(binary)], capture_output=True, text=True, check=True).stdout
    return {name: Path(path) for name, path in re.findall(r"^\s*(\S+) => (/\S+)", listing, re.MULTILINE)}


def install(binary: Path, system32: Path, tools: Path, every_library: bool) -> Path:
    """Put the tool into `tools`, over an older one. With `every_library` it runs on another Linux too."""
    tool = tools / NAME
    fresh = tools / f".{NAME}.new"
    shutil.rmtree(fresh, ignore_errors=True)
    (fresh / "lib").mkdir(parents=True)
    shutil.copy2(binary, fresh / "bl2native")
    shutil.copytree(system32, fresh / "system32")
    for name, path in _libraries(binary).items():
        if name == DXVK or (every_library and not HOSTS.fullmatch(name)):
            shutil.copy2(path, fresh / "lib" / name)
    (fresh / "toolmanifest.vdf").write_text(TOOL_MANIFEST)
    (fresh / "compatibilitytool.vdf").write_text(COMPATIBILITY_TOOL)
    script = fresh / LAUNCHER
    script.write_text(SCRIPT)
    script.chmod(0o755)
    if tool.exists():
        shutil.rmtree(tool)
    fresh.rename(tool)
    return tool
