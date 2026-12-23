"""Read the game's cooked UE3 packages: unpack them, list names, exports and constants, scan scripts.

usage: uv run --frozen --project ~/repo/pc/bl2 python tools/upk.py PACKAGE COMMAND [ARG]
  PACKAGE   a path to a .upk, or a package name looked up in <install>/WillowGame/CookedPCConsole
            (the install is GAME_PC_DIR, then .env, then ./game)
  unpack OUT          write the unpacked package bytes to OUT
  names REGEX         names in the name table matching REGEX
  exports REGEX       exports whose Outer.Name path matches REGEX, with class, size and offset
  properties REGEX    the properties set by exports whose class or Outer.Name path matches REGEX
  consts REGEX        Const exports matching REGEX with their values (e.g. WPS_ profile setting IDs)
  script PATH         calls and int constants in the function export ending in PATH
                      (e.g. FrontendGFxMovie.ConditionalLookForCrossTitleSaveGames)
"""

from __future__ import annotations

from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import game_install  # noqa: E402
from bl2.refusal import refuse  # noqa: E402
from bl2.ue3_package import Package  # noqa: E402


def package_path(name: str) -> Path:
    path = Path(name)
    if path.suffix.lower() == ".upk" or path.exists():
        return path
    return game_install.game_dir() / "WillowGame" / "CookedPCConsole" / f"{name}.upk"


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        refuse(__doc__.split("\n\n", 1)[1])
    path = package_path(argv[0])
    if not path.is_file():
        refuse(f"no package at {path}")
    package = Package(path)
    command, arg = argv[1], argv[2] if len(argv) > 2 else ""
    if command == "unpack":
        Path(arg).write_bytes(package.data)
        print(f"{path.name}: {len(package.data)} bytes to {arg}")
    elif command == "names":
        for name in package.names:
            if re.search(arg, name):
                print(name)
    elif command == "exports":
        for export in package.exports:
            full = package.object_name(export.index)
            if re.search(arg, full):
                print(
                    f"{export.index}\t{package.class_name(export)}\t{full}\t{export.size}\t{export.offset:#x}"
                )
    elif command == "properties":
        for export in package.exports:
            full, kind = package.object_name(export.index), package.class_name(export)
            if re.search(arg, full) or re.search(arg, kind):
                print(f"{kind} {full}")
                for name, value in package.properties(export):
                    print(f"  {name} = {value}")
    elif command == "consts":
        for export in package.exports:
            full = package.object_name(export.index)
            if package.class_name(export) == "Const" and re.search(arg, full):
                print(f"{full}\t{package.const_value(export)}")
    elif command == "script":
        functions = [e for e in package.find(arg) if package.class_name(e) == "Function"]
        if not functions:
            refuse(f"no function export ends in {arg}")
        for export in functions:
            print(f"# {package.object_name(export.index)} ({export.size} bytes)")
            print("\n".join(package.script_tokens(export)))
    else:
        refuse(f"unknown command {command}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
