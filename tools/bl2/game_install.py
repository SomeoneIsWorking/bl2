"""Where the player's Windows install is. bl2native owns the executable path and its identity check."""

from __future__ import annotations

import os
from pathlib import Path
import re

from bl2.paths import DOTENV, ROOT
from bl2.refusal import refuse


def _dotenv(key: str) -> str | None:
    if not DOTENV.is_file():
        return None
    pattern = re.compile(rf"\s*(?:export\s+)?{re.escape(key)}=(.*)\s*$")
    for line in DOTENV.read_text().splitlines():
        match = pattern.fullmatch(line)
        if match:
            return match.group(1).strip().strip('"').strip("'") or None
    return None


def game_dir() -> Path:
    """`GAME_PC_DIR` from the environment, then `.env`, then `./game`."""
    value = os.environ.get("GAME_PC_DIR") or _dotenv("GAME_PC_DIR")
    if value:
        return Path(value).expanduser()
    local = ROOT / "game"
    if local.is_dir():
        return local
    refuse("set GAME_PC_DIR in .env to the Windows Borderlands 2 install, or place it at ./game")
