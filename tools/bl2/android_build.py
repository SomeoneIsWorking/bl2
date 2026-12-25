"""The Android build under build/android: the native library, then the debug APK around it.

SDL comes from android-port's dependency prefix, which all ports on the machine share
(`$ANDROID_PORT_DEPS_DIR`, default `~/.local/share/android-port-deps`). The library in the CMake tree keeps the
function names and lines a crash is read with; the APK's has none.
"""

from __future__ import annotations

import importlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

from bl2 import decomp, dxvk_native, native_build, shared_repos
from bl2.paths import BUILD, ROOT
from bl2.refusal import refuse

NDK_VERSION = "29.0.14206865"  # the first whose C++ library has std::atomic_ref
DEPS_NDK_VERSION = "28.2.13676358"  # what the ports share a prefix for
ABI = "arm64-v8a"
DEPS_API = 21
API = 31  # the package's minSdk
NATIVE = BUILD / "android" / "native"
LIBRARIES = BUILD / "android" / "libraries"
PROJECT = ROOT / "platform" / "android"
APK = PROJECT / "app" / "build" / "outputs" / "apk" / "debug" / "app-debug.apk"


def _sdk() -> Path:
    sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    if not sdk or not Path(sdk).is_dir():
        refuse("set ANDROID_HOME to the Android SDK's folder")
    for version in (NDK_VERSION, DEPS_NDK_VERSION):
        if not (Path(sdk) / "ndk" / version / "build" / "cmake" / "android.toolchain.cmake").is_file():
            refuse(f"NDK {version} is missing: sdkmanager 'ndk;{version}'")
    return Path(sdk)


def _toolchain(ndk: Path) -> Path:
    host = {"Linux": "linux", "Darwin": "darwin", "Windows": "windows"}[platform.system()]
    return ndk / "toolchains" / "llvm" / "prebuilt" / f"{host}-x86_64"


def _android_tools(android_port: Path) -> None:
    """Makes android-port's own modules importable from its checkout, which `ensure_one` has put at the pin."""
    sys.path.insert(0, str(android_port / "tools"))


def _dependency_prefix(android_port: Path, ndk: Path) -> Path:
    contract = importlib.import_module("android_native_contract")
    prefix = contract.shared_prefix(DEPS_NDK_VERSION, ABI, DEPS_API)
    command = [sys.executable, "tools/android_port.py", "build-native-deps", "--ndk", str(ndk),
               "--abi", ABI, "--api", str(DEPS_API)]
    # Its name holds what shaped it, so one that is there is the right one.
    if not (prefix / "android-port-dependencies.json").is_file() and subprocess.run(command, cwd=android_port).returncode:
        refuse(f"android-port could not build {prefix}")
    return prefix


def _native_library(ndk: Path, shared: dict[str, Path], android_port: Path, prefix: Path, dxvk: Path) -> Path:
    contract = importlib.import_module("android_native_contract")
    configure = [
        "cmake", "-S", str(ROOT), "-B", str(NATIVE), "-G", "Ninja",
        *contract.toolchain_arguments(ndk, ABI, API),
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        # Without CMake's own -g, which would undo the toolchain file's smaller debug information.
        *(f"-DCMAKE_{language}_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG" for language in ("C", "CXX", "ASM")),
        f"-DCMAKE_FIND_ROOT_PATH={prefix};{dxvk}",
        f"-DBL2_VULKAN_INCLUDE_DIR={dxvk / dxvk_native.ANDROID_VULKAN_HEADERS}",
        f"-DBL2_GLSLANG={shutil.which('glslangValidator')}",
        f"-DBL2_ANDROID_PORT_DIR={android_port}",
        *native_build.shared_repo_options(shared),
    ]
    environment = {**os.environ, "PKG_CONFIG_LIBDIR": str(dxvk / "lib" / "pkgconfig")}
    if subprocess.run(configure, env=environment, stdout=subprocess.DEVNULL).returncode != 0:
        refuse(f"configuring {NATIVE} failed")
    if subprocess.run(["cmake", "--build", str(NATIVE), "--target", "bl2native"]).returncode != 0:
        refuse(f"building {NATIVE} failed")
    return NATIVE / "libmain.so"


def build() -> Path:
    """Build the debug APK and return its path."""
    sdk = _sdk()
    ndk = sdk / "ndk" / NDK_VERSION
    shared = shared_repos.ensure()
    android_port = shared_repos.ensure_one(shared_repos.ANDROID_PORT)
    _android_tools(android_port)
    decomp.ensure()
    prefix = _dependency_prefix(android_port, sdk / "ndk" / DEPS_NDK_VERSION)
    toolchain = _toolchain(ndk)
    dxvk = dxvk_native.provision_android(toolchain, API, prefix)
    packaged = (_native_library(ndk, shared, android_port, prefix, dxvk), dxvk / "lib" / "libdxvk_d3d9.so", prefix / "lib" / "libSDL3.so",
                toolchain / "sysroot" / "usr" / "lib" / "aarch64-linux-android" / "libc++_shared.so")
    package = importlib.import_module("android_package")
    for library in packaged:
        package.stage_stripped_library(library, LIBRARIES / ABI / library.name, ndk)
    gradle = ["sh", str(PROJECT / "gradlew"), "-p", str(PROJECT), "--no-daemon", "-q", "assembleDebug",
              "--project-cache-dir", str(BUILD / "android" / "gradle"), f"-Pbl2JniLibs={LIBRARIES}",
              f"-Pbl2SdlJava={prefix / 'share' / 'android-port' / 'sdl3-java'}",
              f"-Pbl2FrameworkJava={android_port / 'android_port' / 'java'}"]
    java = importlib.import_module("android_java").select_java_home()
    environment = {**os.environ, "ANDROID_HOME": str(sdk), "JAVA_HOME": str(java)}
    if subprocess.run(gradle, env=environment).returncode != 0:
        refuse("Gradle could not assemble the APK")
    return APK
