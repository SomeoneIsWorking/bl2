"""Puts the built APK and the player's copy on an Android device over adb, with nothing to tap there.

android-port's `set-up` does it (its docs/remote-setup.md); this gathers what the app expects (src/app/handed_game.cpp).
"""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import sys

from . import android_build, game_install, guest_system, shared_repos
from .paths import BUILD
from .refusal import refuse

PACKAGE = "com.someoneisworking.bl2"
MANIFEST = "appmanifest_49520.acf"
# The names src/app/handed_game.cpp looks for; android-port takes plain words only.
INSTALL, SYSTEM32 = "Borderlands2", "system32"


def _stage(install: Path, stage: Path, dlc: bool) -> None:
    """The files that go, as adb takes them, no links: all of the install, its DLC folder (three quarters of it) only when
    asked for. Hard links where the disk is the same, copies elsewhere; the caller deletes them."""
    for source in sorted(install.rglob("*")):
        below = source.relative_to(install)
        if source.is_dir() or (below.parts[0] == "DLC" and not dlc):
            continue
        target = stage / below
        target.parent.mkdir(parents=True, exist_ok=True)
        try:
            os.link(source, target)
        except OSError:
            shutil.copyfile(source, target)


def set_up(serial: str, *, dlc: bool, start: bool) -> None:
    if not android_build.APK.is_file():
        refuse("no APK yet; tools/build_android.py builds it")
    install = game_install.game_dir()
    stage = BUILD / "android" / "handed"
    shutil.rmtree(stage, ignore_errors=True)
    files = {INSTALL: stage / INSTALL, SYSTEM32: guest_system.ensure(install)}
    manifest = install.parent.parent / MANIFEST
    if manifest.is_file():
        files[MANIFEST] = manifest
    android_port = shared_repos.ensure_one(shared_repos.ANDROID_PORT)
    command = [sys.executable, "tools/android_port.py", "set-up", "--serial", serial, "--package", PACKAGE,
               "--apk", str(android_build.APK), *(f"--file={name}={path}" for name, path in files.items()),
               *(["--start"] if start else [])]
    try:
        _stage(install, stage / INSTALL, dlc)
        done = subprocess.run(command, cwd=android_port)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
    if done.returncode != 0:
        refuse("the device is not set up")
