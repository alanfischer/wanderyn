#!/usr/bin/env bash
# Builds the wanderyn GDExtension (native/godot) into addons/wanderyn/bin, release only, for the
# platforms named (macos linux windows android; default the four). It cross-compiles as hop-godot
# does, with hop-godot's zig toolchains (extern/hop-godot/cmake). The web build is web/build.sh's.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
CMAKE_DIR="$ROOT/extern/hop-godot/cmake"
die() { echo "ERROR: $*" >&2; exit 1; }
command -v cmake &>/dev/null || die "'cmake' not found"
[ -f "$ROOT/extern/hop-godot/extern/godot-cpp/CMakeLists.txt" ] \
    || die "godot-cpp is missing: git submodule update --init --recursive extern/hop-godot"

build() {
    local dir="$1" toolchain="$2"; shift 2
    local args=(-S "$SCRIPT_DIR" -B "$SCRIPT_DIR/$dir" -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release "$@")
    if [ -n "$toolchain" ]; then
        command -v zig &>/dev/null || die "'zig' not found (the cross toolchains need it)"
        args+=(-DCMAKE_TOOLCHAIN_FILE="$CMAKE_DIR/$toolchain")
    fi
    echo ""; echo "--- $dir ---"
    cmake "${args[@]}"
    cmake --build "$SCRIPT_DIR/$dir" --parallel ${BUILD_JOBS:-}
}

build_macos() {
    build build-macos-arm64 toolchain-macos-arm64.cmake
    build build-macos-x86_64 toolchain-macos-x86_64.cmake
}
build_linux() { build build-linux-x86_64 toolchain-linux-x86_64.cmake; }
build_windows() { build build-windows-x86_64 toolchain-windows-x86_64.cmake -DGODOTCPP_USE_STATIC_CPP=OFF; }
build_android() {
    if [ -z "${ANDROID_NDK:-}" ] && [ -n "${ANDROID_HOME:-}" ]; then
        ANDROID_NDK=$(ls -d "$ANDROID_HOME/ndk/"* 2>/dev/null | sort -V | tail -1)
    fi
    if [ -z "${ANDROID_NDK:-}" ] || [ ! -d "${ANDROID_NDK:-}" ]; then
        echo ""; echo "--- android (skipped: set ANDROID_NDK) ---"
        return
    fi
    export ANDROID_NDK
    build build-android-arm64 toolchain-android-arm64.cmake
}
# The host, with its own compiler: no toolchain file.
build_host() { build build-host ""; }

targets=("$@"); [ $# -eq 0 ] && targets=(macos linux windows android)
for t in "${targets[@]}"; do
    case "$t" in
        macos|linux|windows|android|host) "build_$t" ;;
        *) die "unknown target '$t' (macos|linux|windows|android|host)" ;;
    esac
done
echo ""; echo "==> wanderyn: $ROOT/addons/wanderyn/bin"
ls -lh "$ROOT/addons/wanderyn/bin"
