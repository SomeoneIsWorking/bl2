"""The Android build under build/android: the native library, then the debug APK around it.

SDL comes from android-port's dependency prefix, which all ports on the machine share
(`$ANDROID_PORT_DEPS_DIR`, default `~/.local/share/android-port-deps`).
"""

from __future__ import annotations

import os
from pathlib import Path
import platform
import re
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


def _dependency_prefix(android_port: Path, ndk: Path) -> Path:
    root = os.environ.get("ANDROID_PORT_DEPS_DIR")
    deps = Path(root).expanduser() if root else Path.home() / ".local" / "share" / "android-port-deps"
    prefix = deps / f"ndk-{DEPS_NDK_VERSION}" / f"android-{DEPS_API}" / ABI
    manifest = prefix / "android-port-dependencies.json"
    # The port's own check of a prefix against its pins needs a package profile; SDL's pin is what this package takes.
    pins = (android_port / "android_port" / "native_deps" / "CMakeLists.txt").read_text()
    if manifest.is_file():
        built = re.search(r'"sdl3Revision": "([0-9a-f]+)"', manifest.read_text())
        if built and built.group(1) in pins:
            return prefix
    command = [sys.executable, "tools/android_port.py", "build-native-deps", "--ndk", str(ndk),
               "--abi", ABI, "--api", str(DEPS_API), "--prefix", str(prefix)]
    if subprocess.run(command, cwd=android_port).returncode != 0:
        refuse(f"android-port could not build {prefix}")
    return prefix


def _java_home(android_port: Path) -> str:
    code = "import android_java; print(android_java.select_java_home())"
    result = subprocess.run([sys.executable, "-c", code], cwd=android_port / "tools", capture_output=True, text=True)
    if result.returncode != 0:
        refuse(result.stderr.strip())
    return result.stdout.strip()


def _native_library(ndk: Path, shared: dict[str, Path], prefix: Path, dxvk: Path) -> Path:
    configure = [
        "cmake", "-S", str(ROOT), "-B", str(NATIVE), "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={ndk / 'build' / 'cmake' / 'android.toolchain.cmake'}",
        f"-DANDROID_ABI={ABI}", f"-DANDROID_PLATFORM=android-{API}", "-DANDROID_STL=c++_shared",
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        f"-DCMAKE_FIND_ROOT_PATH={prefix};{dxvk}",
        f"-DBL2_VULKAN_INCLUDE_DIR={dxvk / dxvk_native.ANDROID_VULKAN_HEADERS}",
        f"-DBL2_GLSLANG={shutil.which('glslangValidator')}",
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
    decomp.ensure()
    prefix = _dependency_prefix(android_port, sdk / "ndk" / DEPS_NDK_VERSION)
    toolchain = _toolchain(ndk)
    dxvk = dxvk_native.provision_android(toolchain, API, prefix)
    packaged = (_native_library(ndk, shared, prefix, dxvk), dxvk / "lib" / "libdxvk_d3d9.so", prefix / "lib" / "libSDL3.so",
                toolchain / "sysroot" / "usr" / "lib" / "aarch64-linux-android" / "libc++_shared.so")
    staged = LIBRARIES / ABI
    staged.mkdir(parents=True, exist_ok=True)
    for library in packaged:
        strip = [str(toolchain / "bin" / "llvm-strip"), "--strip-debug", "-o", str(staged / library.name), str(library)]
        if subprocess.run(strip).returncode != 0:
            refuse(f"stripping {library} failed")
    share = prefix / "share" / "android-port"
    gradle = ["sh", str(PROJECT / "gradlew"), "-p", str(PROJECT), "--no-daemon", "-q", "assembleDebug",
              "--project-cache-dir", str(BUILD / "android" / "gradle"), f"-Pbl2JniLibs={LIBRARIES}",
              f"-Pbl2SdlJava={share / 'sdl3-java'}", f"-Pbl2FrameworkJava={share / 'framework-java'}"]
    environment = {**os.environ, "ANDROID_HOME": str(sdk), "JAVA_HOME": _java_home(android_port)}
    if subprocess.run(gradle, env=environment).returncode != 0:
        refuse("Gradle could not assemble the APK")
    return APK
