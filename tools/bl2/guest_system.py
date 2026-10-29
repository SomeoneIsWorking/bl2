"""The guest's C:\\Windows\\system32: Microsoft runtime DLLs taken from the game's own redistributables.

Borderlands 2 ships the VC++ 2010 SP1 and DirectX June 2010 installers in Binaries/Redist. The DLLs
inside run as ordinary guest modules; this extracts them once into build/guest/system32 and checks
each against the build this port was proven with.
"""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

from bl2.paths import BUILD
from bl2.refusal import refuse

SYSTEM32 = BUILD / "guest" / "system32"


@dataclass(frozen=True)
class RuntimeDll:
    name: str
    archive: str  # inside the install
    inner_cab: str | None  # a cabinet inside `archive`, when the DLL is nested one level deeper
    member: str
    sha256: str


DLLS = (
    RuntimeDll("msvcr100.dll", "Binaries/Redist/vcredist_x86_vs2010sp1.exe", "vc_red.cab",
               "F_CENTRAL_msvcr100_x86",
               "60c06e0fa4449314da3a0a87c1a9d9577df99226f943637e06f61188e5862efa"),
    RuntimeDll("msvcp100.dll", "Binaries/Redist/vcredist_x86_vs2010sp1.exe", "vc_red.cab",
               "F_CENTRAL_msvcp100_x86",
               "d769fafa2b3232de9fa7153212ba287f68e745257f1c00fafb511e7a02de7adf"),
    # Windows' own msvcrt.dll is not redistributable. The VC10 CRT exports every symbol the DirectX
    # DLLs import from it, so a second copy is the system CRT, with its own CRT state as on Windows.
    RuntimeDll("msvcrt.dll", "Binaries/Redist/vcredist_x86_vs2010sp1.exe", "vc_red.cab",
               "F_CENTRAL_msvcr100_x86",
               "60c06e0fa4449314da3a0a87c1a9d9577df99226f943637e06f61188e5862efa"),
    RuntimeDll("d3dx9_43.dll", "Binaries/Redist/DXRedistCutdown/Jun2010_d3dx9_43_x86.cab", None,
               "d3dx9_43.dll", "0b28546be22c71834501f7d7185ede5d79742457331c7ee09efc14490dd64f5f"),
    RuntimeDll("X3DAudio1_7.dll", "Binaries/Redist/DXRedistCutdown/Feb2010_X3DAudio_x86.cab", None,
               "X3DAudio1_7.dll", "288c701bdedf1d45c63dd0b7d424a752f8819f90feb5088c582f76bc98970ba3"),
    RuntimeDll("XAPOFX1_5.dll", "Binaries/Redist/DXRedistCutdown/Jun2010_XAudio_x86.cab", None,
               "XAPOFX1_5.dll", "becfdcd6b16523573cb52df87aa7d993f1b345ba903d0618c3b36535c3800197"),
)


def _seven_zip() -> str:
    tool = shutil.which("7z")
    if tool is None:
        refuse("7-Zip is needed to unpack the game's runtime redistributables; install it with "
               "`sudo dnf install p7zip-plugins` (Fedora), `sudo apt install p7zip-full` (Debian, "
               "Ubuntu) or `brew install p7zip` (macOS)")
    return tool


def _extract(archive: Path, members: list[str], into: Path) -> None:
    # -r: the VC++ installer stores its cabinet under ./././.
    result = subprocess.run([_seven_zip(), "e", "-y", f"-o{into}", str(archive), "-r", *members],
                            capture_output=True, text=True)
    if result.returncode != 0:
        refuse(f"7-Zip could not unpack {archive}: {result.stderr.strip() or result.stdout.strip()}")


def _digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def ensure(install: Path) -> Path:
    """build/guest/system32 holding every runtime DLL, extracted from `install` when missing."""
    SYSTEM32.mkdir(parents=True, exist_ok=True)
    for dll in DLLS:
        target = SYSTEM32 / dll.name
        if target.exists() and _digest(target) == dll.sha256:
            continue
        archive = install / dll.archive
        if not archive.exists():
            refuse(f"{archive} is missing; verify the game's files in Steam")
        with tempfile.TemporaryDirectory(dir=SYSTEM32.parent) as work:
            work_dir = Path(work)
            source = archive
            if dll.inner_cab is not None:
                _extract(archive, [dll.inner_cab], work_dir)
                source = work_dir / dll.inner_cab
            _extract(source, [dll.member], work_dir)
            extracted = work_dir / dll.member
            if _digest(extracted) != dll.sha256:
                refuse(f"{dll.name} from {archive} has SHA-256 {_digest(extracted)}, not the "
                       f"supported {dll.sha256}")
            extracted.replace(target)
    return SYSTEM32
