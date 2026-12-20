#!/usr/bin/env bash
set -euo pipefail
# Rebuild every native library Wanderyn loads, by running each extern's own build.sh, then
# Wanderyn's own (native/godot/build.sh: its shared native code, such as the story).
# pmove-godot and overcast-godot are GDScript, so they have nothing to build.
#
# Usage:
#   ./build.sh                  # macOS (all four slices + universals), both libraries
#   ./build.sh macos linux      # the listed platform(s): macos linux windows android
#   ./build.sh all              # every platform the externs build by default
#   ./build.sh -j 4 macos       # cap parallel compile jobs (default: CPU count)
#   ./build.sh --clean macos    # delete the platform's build dirs first (full rebuild)
#
# The job cap matters: each extern compiles its own godot-cpp, and an uncapped `make -j`
# can exhaust memory. An interrupted build can leave a truncated godot-cpp archive behind;
# if a later link fails with "unknown cpu architecture", rebuild with --clean.

ROOT="$(cd "$(dirname "$0")" && pwd)"
LIBS=(goldsrc-godot hop-godot)

die() { echo "ERROR: $*" >&2; exit 1; }

jobs="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"
platforms=()
clean=0
while [ $# -gt 0 ]; do
    case "$1" in
        -j) [ $# -ge 2 ] || die "-j needs a job count"; jobs="$2"; shift 2 ;;
        -j*) jobs="${1#-j}"; shift ;;
        -c|--clean) clean=1; shift ;;
        -h|--help) sed -n '3,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        all) platforms=(); all=1; shift ;;
        *) platforms+=("$1"); shift ;;
    esac
done
# No platform named builds macOS, the platform this project is developed on; `all` passes
# nothing through so each extern falls back to its own default platform list.
if [ "${all:-0}" = 0 ] && [ ${#platforms[@]} -eq 0 ]; then
    platforms=(macos)
fi
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || die "job count must be a positive integer, got '$jobs'"

for lib in "${LIBS[@]}"; do
    script="$ROOT/extern/$lib/build.sh"
    [ -x "$script" ] || die "$script missing — run: git submodule update --init"
    if [ "$clean" = 1 ]; then
        # `all` clears every build dir; otherwise only those of the named platforms.
        patterns=(); for p in ${platforms[@]+"${platforms[@]}"}; do patterns+=("build-$p"); done
        [ ${#patterns[@]} -eq 0 ] && patterns=("build-")
        for pat in "${patterns[@]}"; do
            for dir in "$ROOT/extern/$lib/$pat"*/; do
                [ -d "$dir" ] || continue
                echo "    removing ${dir#"$ROOT/"}"; rm -rf "$dir"
            done
        done
    fi
    echo ""; echo "==> $lib (${platforms[*]:-default platforms}, $jobs jobs)"
    BUILD_JOBS="$jobs" "$script" ${platforms[@]+"${platforms[@]}"}
done

# Wanderyn's own, for the same platforms (all: its defaults).
if [ "$clean" = 1 ]; then
    for dir in "$ROOT/native/godot/build-"*/; do
        [ -d "$dir" ] && { echo "    removing ${dir#"$ROOT/"}"; rm -rf "$dir"; }
    done
fi
echo ""; echo "==> wanderyn (${platforms[*]:-default platforms}, $jobs jobs)"
BUILD_JOBS="$jobs" "$ROOT/native/godot/build.sh" ${platforms[@]+"${platforms[@]}"}

echo ""; echo "==> All libraries built."
