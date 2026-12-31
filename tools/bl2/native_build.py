"""Configure and build one native tree under build/ with Clang and Ninja."""

from __future__ import annotations

from pathlib import Path
import platform
import re
import shutil
import subprocess

from bl2 import decomp, dxvk_native, shared_repos
from bl2.paths import BUILD, ROOT
from bl2.refusal import refuse

TREES = ("agent", "player")
CLANG_INSTALL = {
    "Linux": "sudo dnf install clang (Fedora) or sudo apt install clang (Debian/Ubuntu)",
    "Darwin": "xcode-select --install",
}


def _require_clang() -> tuple[str, str]:
    cc, cxx = shutil.which("clang"), shutil.which("clang++")
    if not cc or not cxx:
        refuse("clang and clang++ are required: " + CLANG_INSTALL.get(platform.system(), "install LLVM clang"))
    return cc, cxx


def _compiler_id(tree: Path) -> str:
    """CMAKE_CXX_COMPILER_ID as CMake detected it for this tree."""
    for detected in sorted(tree.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")):
        match = re.search(r'^set\(CMAKE_CXX_COMPILER_ID "([^"]*)"\)', detected.read_text(), re.MULTILINE)
        if match:
            return match.group(1)
    return "unknown"


def shared_repo_options(shared: dict[str, Path]) -> list[str]:
    """CMake's options naming each shared repository's checkout."""
    return [
        f"-DBL2_X86PORT_DIR={shared['x86port']}",
        f"-DBL2_JITCOMMON_DIR={shared['jit-common']}",
        f"-DBL2_LUCENT_DIR={shared['lucent']}",
        f"-DBL2_GAME_SUSPEND_DIR={shared['game-suspend']}",
        f"-DBL2_WIN32GUEST_DIR={shared['win32-guest']}",
        f"-DBL2_JOLT_DIR={shared['jolt']}",
        f"-DBL2_SYMBOL_CONSTANTS_DIR={shared['symbol-constants']}",
        f"-DBL2_TOUCH_UI_DIR={shared['touch-ui']}",
        f"-DBL2_PORT_ASSETS_DIR={shared['port-assets']}",
    ]


def build(tree_name: str) -> Path:
    """Build `build/<tree_name>` and return the bl2native path."""
    if tree_name not in TREES:
        refuse(f"unknown build tree {tree_name}; the trees are {', '.join(TREES)}")
    shared = shared_repos.ensure()
    decomp.ensure()
    cc, cxx = _require_clang()
    dxvk = dxvk_native.provision(cc, cxx)
    tree = BUILD / tree_name
    configure = [
        "cmake", "-S", str(ROOT), "-B", str(tree), "-G", "Ninja",
        f"-DCMAKE_C_COMPILER={cc}", f"-DCMAKE_CXX_COMPILER={cxx}",
        # Both trees are optimised: an unoptimised runtime boots several times slower (issue 0005),
        # and every run the agent proves a change with must measure what the player gets.
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        *shared_repo_options(shared),
        f"-DCMAKE_PREFIX_PATH={dxvk}",
    ]
    if subprocess.run(configure, stdout=subprocess.DEVNULL).returncode != 0:
        refuse(f"configuring {tree} failed")
    compiler = _compiler_id(tree)
    if compiler != "Clang":
        refuse(f"{tree} is configured with {compiler}, not Clang; delete the tree and rebuild")
    if subprocess.run(["cmake", "--build", str(tree)]).returncode != 0:
        refuse(f"building {tree} failed")
    return tree / "bl2native"
