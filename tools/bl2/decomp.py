"""The decomp of this build, the submodule external/bl2-decomp: the maps the build generates its constants from."""

from __future__ import annotations

import subprocess

from bl2.paths import DECOMP, ROOT
from bl2.shared_repos import git


def _contains(revision: str) -> bool:
    """Whether the checkout has `revision` in its history, as one with newer findings on top does."""
    return subprocess.run(["git", "merge-base", "--is-ancestor", revision, "HEAD"], cwd=DECOMP,
                          capture_output=True).returncode == 0


def ensure() -> None:
    """Checks the submodule out at its pin. One with changes or commits of its own is used as it is."""
    pin = git(["ls-files", "--stage", str(DECOMP)], ROOT).split()[1]
    if (DECOMP / ".git").exists():
        head = git(["rev-parse", "HEAD"], DECOMP)
        if head == pin:
            return
        if git(["status", "--porcelain"], DECOMP) or _contains(pin):
            print(f"bl2: bl2-decomp {head[:12]} (pin is {pin[:12]})")
            return
    git(["submodule", "--quiet", "update", "--init", str(DECOMP)], ROOT)
