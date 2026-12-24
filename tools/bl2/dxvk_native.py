"""DXVK native's D3D9, built once per revision and toolchain into a prefix outside the repository.

The sources are pinned GitHub commit archives checked by SHA-256; DXVK's git submodules are laid into
the unpacked tree at their submodule paths. Only D3D9 is built, with the SDL3 window system.
The prefix is `$RE_DEPS_DIR/<name>`, default `~/.local/share/re-deps`, and is consumed through
pkg-config (`dxvk-d3d9.pc`). An Android prefix also holds the pinned Vulkan headers.
"""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request

from bl2.refusal import refuse

PACKAGE = "dxvk-native"


@dataclass(frozen=True)
class Archive:
    owner: str
    repository: str
    commit: str
    sha256: str
    path: str

    @property
    def url(self) -> str:
        return f"https://github.com/{self.owner}/{self.repository}/archive/{self.commit}.tar.gz"


# v3.1.1 and its submodules at the commits that tag records.
DXVK = Archive("doitsujin", "dxvk", "1e0f92318d6ec7b7286e050d9e24fd01a2d09c92",
               "5a81a12c5c18d18856dbd05769ba14ac25ff23b457b4e941d8c332de1a9a8d9a", ".")
SUBMODULES = (
    Archive("Joshua-Ashton", "mingw-directx-headers", "9df86f2341616ef1888ae59919feaa6d4fad693d",
            "9c1b8bbfd2d6c758fac4d93c2808a46bc1eee429fe656b4f21b29e02615aa8aa", "include/native/directx"),
    Archive("KhronosGroup", "Vulkan-Headers", "8864cdc896bbc2a9b6eb36b3218fc9ef57908d77",
            "35824117f649befc664a12622bc801eddbba036ac03d906db400ee1c1e7903e9", "include/vulkan"),
    Archive("KhronosGroup", "SPIRV-Headers", "04f10f650d514df88b76d25e83db360142c7b174",
            "1b220e3eec1714f0451b0e3652979bd280edf10893f617837b88e6359a804ded", "include/spirv"),
    Archive("doitsujin", "libdisplay-info", "275e6459c7ab1ddd4b125f28d0440716e4888078",
            "c83c3e600f90a3ac98932e9259de62ad8ad3a65dd5efb1d2abcb1e4d1c8f494a", "subprojects/libdisplay-info"),
    Archive("doitsujin", "dxbc-spirv", "bf14419e5fa7eacb817b7b632f03cb61d61bbad7",
            "7a2bd35d2a2186f5f77137c00302b0d9364ac01017e8ae41e30f61850d7cc2f4", "subprojects/dxbc-spirv"),
    Archive("KhronosGroup", "SPIRV-Headers", "c8ad050fcb29e42a2f57d9f59e97488f465c436d",
            "5b6f38b430f1c68c7395c570053403da14eb4cecc7fcb4040e7a5248c2f63874",
            "subprojects/dxbc-spirv/submodules/spirv_headers"),
)
MESON_OPTIONS = (
    "-Denable_d3d9=true", "-Denable_d3d8=false", "-Denable_dxgi=false", "-Denable_d3d10=false",
    "-Denable_d3d11=false", "-Dnative_sdl3=enabled", "-Dnative_sdl2=disabled", "-Dnative_glfw=disabled",
)
MESON_INSTALL = "pip install --user meson, or sudo dnf install meson (Fedora) / sudo apt install meson (Debian/Ubuntu)"
NATIVE_TOOLS = {
    "ninja": "sudo dnf install ninja-build (Fedora) or sudo apt install ninja-build (Debian/Ubuntu)",
    "glslangValidator": "sudo dnf install glslang (Fedora) or sudo apt install glslang-tools (Debian/Ubuntu)",
    "pkg-config": "sudo dnf install pkgconf (Fedora) or sudo apt install pkg-config (Debian/Ubuntu)",
}
# DXVK loads SDL by file name and knows none for Android, where the package holds it as libSDL3.so.
ANDROID_SDL_NAME = (
    "src/wsi/sdl3/wsi_platform_sdl3.cpp",
    '#elif defined(__APPLE__)\n',
    '#elif defined(__ANDROID__)\n        "libSDL3.so"\n#elif defined(__APPLE__)\n',
)
# Every phone whose GPU runs DXVK has it; its atomics are single instructions, not calls.
ANDROID_ARCH = "-march=armv8.2-a"
ANDROID_VULKAN_HEADERS = "vulkan-headers"
SDL3_INSTALL = "sudo dnf install SDL3-devel (Fedora) or sudo apt install libsdl3-dev (Debian/Ubuntu)"


def _deps_root() -> Path:
    explicit = os.environ.get("RE_DEPS_DIR")
    if explicit:
        return Path(explicit).expanduser()
    return Path.home() / ".local" / "share" / "re-deps"


def _tool(name: str, install: str) -> str:
    found = shutil.which(name)
    if not found:
        refuse(f"{name} is required to build {PACKAGE}: {install}")
    return found


def _version(command: list[str]) -> str:
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.splitlines()[0].strip()


def _contract(cc: str, cxx: str, meson: str) -> dict[str, object]:
    return {
        "archives": [f"{archive.repository}@{archive.commit}" for archive in (DXVK, *SUBMODULES)],
        "options": list(MESON_OPTIONS),
        "cc": _version([cc, "--version"]),
        "cxx": _version([cxx, "--version"]),
        "meson": _version([meson, "--version"]),
    }


def _fetch(archive: Archive, downloads: Path) -> Path:
    target = downloads / f"{archive.repository}-{archive.commit}.tar.gz"
    if not target.exists():
        downloads.mkdir(parents=True, exist_ok=True)
        partial = target.with_suffix(".part")
        with urllib.request.urlopen(archive.url) as response, partial.open("wb") as out:
            shutil.copyfileobj(response, out)
        partial.rename(target)
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    if digest != archive.sha256:
        target.unlink()
        refuse(f"{archive.url} has SHA-256 {digest}, the pin is {archive.sha256}")
    return target


def _unpack(bundle: Path, destination: Path) -> None:
    """Unpack a GitHub archive, dropping its single top-level directory."""
    with tarfile.open(bundle) as archive:
        members = archive.getmembers()
        top = members[0].name.split("/")[0]
        for member in members:
            relative = member.name.split("/", 1)[1] if "/" in member.name else ""
            if not relative or member.name.split("/")[0] != top:
                continue
            member.name = relative
            archive.extract(member, destination, filter="data")


def _source_tree(work: Path) -> Path:
    source = work / "source"
    if source.exists():
        shutil.rmtree(source)
    downloads = work / "downloads"
    _unpack(_fetch(DXVK, downloads), source)
    for module in SUBMODULES:
        _unpack(_fetch(module, downloads), source / module.path)
    return source


def _tools() -> str:
    """The meson to build with, once every tool the build needs is there."""
    meson = _tool("meson", MESON_INSTALL)
    for name, install in NATIVE_TOOLS.items():
        _tool(name, install)
    return meson


def _build(meson: str, contract: dict[str, object], environment: dict[str, str], setup_options: list[str],
           android: bool = False) -> Path:
    """The prefix of this contract, built unless its marker matches."""
    key = hashlib.sha256(json.dumps(contract, sort_keys=True).encode()).hexdigest()[:12]
    prefix = _deps_root() / f"{PACKAGE}-{DXVK.commit[:12]}-{key}"
    marker = prefix / f"{PACKAGE}.json"
    if marker.is_file() and json.loads(marker.read_text()) == contract:
        return prefix
    work = _deps_root() / "work" / prefix.name
    source = _source_tree(work)
    if android:
        _name_android_sdl(source)
    build = work / "build"
    if build.exists():
        shutil.rmtree(build)
    if prefix.exists():
        shutil.rmtree(prefix)
    setup = [meson, "setup", str(build), str(source), "--buildtype=release", "--libdir=lib",
             f"--prefix={prefix}", *MESON_OPTIONS, *setup_options]
    print(f"bl2: building {PACKAGE} {DXVK.commit[:12]} into {prefix}")
    for step in (setup, [meson, "compile", "-C", str(build)], [meson, "install", "-C", str(build)]):
        if subprocess.run(step, env=environment, stdout=subprocess.DEVNULL).returncode != 0:
            refuse(f"{' '.join(step[:2])} for {PACKAGE} failed; the log is under {build / 'meson-logs'}")
    if android:
        shutil.copytree(source / "include" / "vulkan" / "include", prefix / ANDROID_VULKAN_HEADERS)
    marker.write_text(json.dumps(contract, indent=2, sort_keys=True) + "\n")
    shutil.rmtree(work / "source")
    return prefix


def _name_android_sdl(source: Path) -> None:
    path, before, after = ANDROID_SDL_NAME
    text = (source / path).read_text()
    if text.count(before) != 1:
        refuse(f"{path} of DXVK {DXVK.commit[:12]} no longer names SDL's library where expected")
    (source / path).write_text(text.replace(before, after))


def provision(cc: str, cxx: str) -> Path:
    """The prefix for this machine."""
    meson = _tools()
    if subprocess.run(["pkg-config", "--exists", "sdl3"]).returncode != 0:
        refuse(f"SDL3 development files are required to build {PACKAGE}: {SDL3_INSTALL}")
    return _build(meson, _contract(cc, cxx, meson), {**os.environ, "CC": cc, "CXX": cxx}, [])


def provision_android(toolchain: Path, api: int, sdl_prefix: Path) -> Path:
    """The prefix for an ARM64 Android device, from the NDK's `toolchain` (its LLVM folder)."""
    meson = _tools()
    cc = str(toolchain / "bin" / f"aarch64-linux-android{api}-clang")
    contract = {**_contract(cc, cc + "++", meson), "android": api, "arch": ANDROID_ARCH, "change": list(ANDROID_SDL_NAME)}
    machine = _deps_root() / "work" / f"android-{api}-arm64.ini"
    machine.parent.mkdir(parents=True, exist_ok=True)
    machine.write_text(f"""[binaries]
c = '{cc}'
cpp = '{cc}++'
ar = '{toolchain / "bin" / "llvm-ar"}'
strip = '{toolchain / "bin" / "llvm-strip"}'
pkg-config = 'pkg-config'
[properties]
pkg_config_libdir = '{sdl_prefix / "lib" / "pkgconfig"}'
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
""")
    arch = [f"-D{language}_args={ANDROID_ARCH}" for language in ("c", "cpp")]
    return _build(meson, contract, dict(os.environ), [*arch, "--cross-file", str(machine)], android=True)
