"""Pinned shared repositories and where each one is checked out.

Resolution for `<name>`: `$<NAME>_DIR`, then `$SHARED_DIR/<name>`, then the pinned clone under
`vendor/shared/<name>`, which `ensure()` creates and moves to the pin. A developer checkout picked by
the environment is used as it is and its revision is printed; vendor clones are never edited.
"""

from __future__ import annotations

from dataclasses import dataclass
import os
from pathlib import Path
import subprocess

from bl2.paths import VENDOR_SHARED
from bl2.refusal import refuse


@dataclass(frozen=True)
class SharedRepo:
    name: str
    url: str
    revision: str
    marker: str


SHARED_REPOS = (
    SharedRepo("jit-common", "https://github.com/SomeoneIsWorking/jit-common.git",
               "f3847f8848fbe48320e62657872ce382e067e184", "src/jitcommon/block_cache.h"),
    SharedRepo("x86port", "https://github.com/SomeoneIsWorking/x86port.git",
               "a1b2a51b68c67aeba88ad3cf92b3122a897de15e", "src/x86port/jit_engine.h"),
    SharedRepo("lucent", "https://github.com/SomeoneIsWorking/lucent.git",
               "234f05a5d111d6365ec3a2d16e3f2fff3abac161", "include/lucent/log.h"),
    SharedRepo("win32-guest", "https://github.com/SomeoneIsWorking/win32-guest.git",
               "a177f691e392b750a6c08a446f5e16f4dd2f0585", "src/win32guest/process/process.hpp"),
    SharedRepo("game-suspend", "https://github.com/SomeoneIsWorking/game-suspend.git",
               "7e1a56c8bd970e6d86a526e7cb717f2c7acd6562", "include/game_suspend/store.hpp"),
    SharedRepo("jolt", "https://github.com/jrouwe/JoltPhysics.git",
               "cf16769bb0ede9c45d57d06068ff0689e9702f5c", "Jolt/Jolt.h"),
    SharedRepo("symbol-constants", "https://github.com/SomeoneIsWorking/symbol-constants.git",
               "3c19601628f6f4a6293016c6e0721fb8dc85b5eb", "symbol_constants.py"),
    SharedRepo("touch-ui", "https://github.com/SomeoneIsWorking/touch-ui.git",
               "b8ebe0039ec4ae7064b2264ee3159547903defee", "include/touch_ui/touch_ui.h"),
    SharedRepo("port-assets", "https://github.com/SomeoneIsWorking/port-assets.git",
               "12da2597a229156bdef6de0876dd39584660d841", "sets/touch-controls/set.json"),
)
# Taken by the Android build alone.
ANDROID_PORT = SharedRepo("android-port", "https://github.com/SomeoneIsWorking/android-port.git",
                          "22000f2cfccc3cb427af4a584c010ab43f4e86b2", "tools/android_port.py")


def git(arguments: list[str], cwd: Path | None = None) -> str:
    result = subprocess.run(["git", *arguments], cwd=cwd, capture_output=True, text=True)
    if result.returncode != 0:
        refuse(f"git {' '.join(arguments)} failed: {result.stderr.strip()}")
    return result.stdout.strip()


def _override(repo: SharedRepo) -> Path | None:
    explicit = os.environ.get(repo.name.replace("-", "_").upper() + "_DIR")
    if explicit:
        return Path(explicit).expanduser().resolve()
    shared = os.environ.get("SHARED_DIR")
    if shared:
        return (Path(shared).expanduser() / repo.name).resolve()
    return None


def resolve(repo: SharedRepo) -> Path:
    target = _override(repo) or VENDOR_SHARED / repo.name
    if not (target / repo.marker).exists():
        refuse(f"no checkout of {repo.name} at {target} (it must contain {repo.marker}); "
               "run `uv run --frozen python tools/build.py`, or set "
               f"{repo.name.replace('-', '_').upper()}_DIR or SHARED_DIR")
    return target


def _ensure_vendor_clone(repo: SharedRepo) -> None:
    target = VENDOR_SHARED / repo.name
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        git(["clone", "--quiet", repo.url, str(target)])
    if git(["rev-parse", "HEAD"], target) != repo.revision:
        if git(["status", "--porcelain"], target):
            refuse(f"{target} has local changes; vendor clones are never edited. "
                   f"Change the dev checkout under ~/repo/shared/{repo.name} instead.")
        git(["fetch", "--quiet", "origin"], target)
        git(["checkout", "--quiet", "--detach", repo.revision], target)
    git(["submodule", "--quiet", "update", "--init", "--recursive"], target)


def ensure_one(repo: SharedRepo) -> Path:
    """The repo's checkout, at its pin unless the environment names a developer checkout."""
    if _override(repo) is None:
        _ensure_vendor_clone(repo)
    path = resolve(repo)
    revision = git(["rev-parse", "HEAD"], path)
    note = "" if revision == repo.revision else f" (pin is {repo.revision[:12]})"
    print(f"bl2: {repo.name} {revision[:12]} at {path}{note}")
    return path


def ensure() -> dict[str, Path]:
    """Every shared repo the native build takes."""
    return {repo.name: ensure_one(repo) for repo in SHARED_REPOS}
