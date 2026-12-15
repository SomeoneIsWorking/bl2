"""Decode the player profile, `SaveData/<Steam ID>/profile.bin`, into its profile settings.

The file is a SHA-1 of the rest, the payload size (big-endian), then the LZO1X payload: a big-endian
setting count and per setting an owner byte, the setting ID, the UE3 settings-data type and value,
and an advertisement byte. Setting IDs are the `WPS_*` constants of WillowProfileSettings
(`tools/upk.py WillowGame consts WillowProfileSettings`); `--names` reads them from the install.

usage: uv run --frozen --project ~/repo/pc/bl2 python tools/profile_bin.py [PROFILE] [--names] [ID ...]
  PROFILE  a profile.bin; default: the one under the port's guest profile
           ($XDG_CONFIG_HOME or ~/.config)/bl2/guest-profile/Documents/My Games/Borderlands 2/...
  --names  name each ID from WillowGame.upk (the install is GAME_PC_DIR, then .env, then ./game)
  ID ...   print only these setting IDs (decimal)
"""

from __future__ import annotations

import hashlib
import os
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import lzo  # noqa: E402
from bl2.refusal import refuse  # noqa: E402

# UE3 ESettingsDataType
_TYPES = {
    0: "empty",
    1: "int",
    2: "int64",
    3: "double",
    4: "string",
    5: "float",
    6: "blob",
    7: "datetime",
    8: "byte",
}


def default_profile() -> Path:
    config = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    saves = (
        config
        / "bl2"
        / "guest-profile"
        / "Documents"
        / "My Games"
        / "Borderlands 2"
        / "WillowGame"
        / "SaveData"
    )
    found = sorted(saves.glob("*/profile.bin"))
    if not found:
        refuse(f"no profile.bin under {saves}; name one")
    return found[0]


def read_settings(raw: bytes) -> list[tuple[int, int, str, object]]:
    """(owner, ID, type, value) for each setting; refuses a file whose SHA-1 does not match."""
    if hashlib.sha1(raw[20:]).digest() != raw[:20]:
        refuse("profile.bin's SHA-1 does not match its contents")
    size = struct.unpack_from(">I", raw, 20)[0]
    payload = lzo.decompress(raw[24:], size)
    count = struct.unpack_from(">i", payload, 0)[0]
    at = 4
    settings = []
    for _ in range(count):
        owner, setting, kind = struct.unpack_from(">BiB", payload, at)
        at += 6
        value: object
        if kind in (1, 5):
            value = struct.unpack_from(">i" if kind == 1 else ">f", payload, at)[0]
            at += 4
        elif kind in (2, 3, 7):
            value = struct.unpack_from(">q" if kind != 3 else ">d", payload, at)[0]
            at += 8
        elif kind == 8:
            value = payload[at]
            at += 1
        elif kind in (4, 6):
            length = struct.unpack_from(">i", payload, at)[0]
            blob = payload[at + 4 : at + 4 + length]
            value = blob.decode("latin1") if kind == 4 else blob.hex()
            at += 4 + length
        elif kind == 0:
            value = None
        else:
            refuse(f"setting {setting} has unknown data type {kind}")
        at += 1  # advertisement
        settings.append((owner, setting, _TYPES[kind], value))
    return settings


def setting_names() -> dict[int, str]:
    from bl2 import game_install
    from bl2.ue3_package import Package

    package = Package(game_install.game_dir() / "WillowGame" / "CookedPCConsole" / "WillowGame.upk")
    names = {}
    for export in package.exports:
        if package.class_name(export) == "Const" and export.name.startswith("WPS_"):
            value = package.const_value(export)
            if value and value.lstrip("-").isdigit():
                names[int(value)] = export.name
    return names


def main(argv: list[str]) -> int:
    paths = [a for a in argv if not a.startswith("--") and not a.isdigit()]
    wanted = {int(a) for a in argv if a.isdigit()}
    path = Path(paths[0]) if paths else default_profile()
    names = setting_names() if "--names" in argv else {}
    print(f"# {path}")
    for owner, setting, kind, value in read_settings(path.read_bytes()):
        if not wanted or setting in wanted:
            print(f"{setting}\t{names.get(setting, '')}\t{kind}\t{value}\towner {owner}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
