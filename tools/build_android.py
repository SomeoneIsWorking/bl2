"""Maintainer build for Android: `ANDROID_HOME=<sdk> uv run --frozen python tools/build_android.py`.

Builds the debug APK and prints its path. The app reads the game from its external files
(`Android/data/com.someoneisworking.bl2/files`): `steamapps/` as Steam lays it out, and `system32/`
as `tools/build.py --run` prepares it under build/guest.
"""

from __future__ import annotations

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bl2 import android_build  # noqa: E402

if __name__ == "__main__":
    print(android_build.build())
