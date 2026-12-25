"""Maintainer tool: puts the game on an Android device: `uv run --frozen python tools/set_up_android.py SERIAL`.

Installs the APK that tools/build_android.py built and hands over the player's copy (GAME_PC_DIR), about 6 GB without its
DLC. The app takes the files at its next start, if it has no game yet; saves are not touched. SERIAL is adb's name for the
device, and adb has to be on the PATH.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import android_set_up  # noqa: E402

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("serial")
    parser.add_argument("--dlc", action="store_true", help="the DLC folder too, about 20 GB more")
    parser.add_argument("--start", action="store_true", help="open the app until it has taken the files; it shows on the screen")
    options = parser.parse_args()
    android_set_up.set_up(options.serial, dlc=options.dlc, start=options.start)
