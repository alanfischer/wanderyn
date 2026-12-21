#!/usr/bin/env bash
set -euo pipefail
# Build the fx-CG50 add-in: cg50/Wanderyn.g3a and the resource pack beside it, cg50/Wanderyn.res
# (the sprites). Both go on the calculator; release_casio.sh builds and copies them there.
#
# Usage:
#   ./build_casio.sh            # build (fxsdk build-cg, which converts the maps as needed)
#   ./build_casio.sh --clean    # delete the add-in's build first (cg50/build-cg): a full rebuild
#
# Needs the fxSDK with sh-elf-gcc and gint (GiteaPC: see cg50/README.md, "Build"), python3 with
# numpy and Pillow, a host C++ compiler (g++, or macOS's clang as g++), and the git submodules.

ROOT="$(cd "$(dirname "$0")" && pwd)"
CG="$ROOT/cg50"
G3A_MAX=$((2 * 1024 * 1024)) # the most an add-in may be

die() { echo "ERROR: $*" >&2; exit 1; }

clean=0
while [ $# -gt 0 ]; do
    case "$1" in
        -c|--clean) clean=1; shift ;;
        -h|--help) sed -n '3,11p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option '$1' (try --help)" ;;
    esac
done

# What the build needs, checked first so that a missing piece says what to do.
command -v fxsdk > /dev/null || die "fxsdk not found. Install the fxSDK, sh-elf-gcc and gint with GiteaPC:
  giteapc install Lephenixnoir/fxsdk Lephenixnoir/sh-elf-binutils Lephenixnoir/sh-elf-gcc
  giteapc install Lephenixnoir/OpenLibm Vhex-Kernel-Core/fxlibc Lephenixnoir/gint
(see cg50/README.md, \"Build\"; GiteaPC installs into ~/.local/bin, which must be on PATH)"
command -v python3 > /dev/null || die "python3 not found"
python3 -c 'import numpy, PIL' 2> /dev/null || die "python3 needs numpy and Pillow: pip3 install numpy pillow"
command -v "${HOSTCXX:-g++}" > /dev/null || die "no host C++ compiler (${HOSTCXX:-g++}): the build compiles a map tool"
[ -d "$ROOT/extern/hop-godot/extern/hop/include" ] && [ -d "$ROOT/extern/pmove-godot/src" ] ||
    die "the submodules are missing: run git submodule update --init --recursive"

cd "$CG"
if [ "$clean" = 1 ]; then
    echo "Removing cg50/build-cg"
    rm -rf build-cg
fi
fxsdk build-cg

# fxsdk build-cg leaves the add-in beside CMakeLists.txt; look in its build folder too.
g3a=""
for f in "$CG/Wanderyn.g3a" "$CG/build-cg/Wanderyn.g3a"; do
    if [ -f "$f" ] && { [ -z "$g3a" ] || [ "$f" -nt "$g3a" ]; }; then g3a="$f"; fi
done
[ -n "$g3a" ] || die "the build finished but no Wanderyn.g3a was found"
[ -f "$CG/Wanderyn.res" ] || die "the build finished but cg50/Wanderyn.res is missing"

size() { wc -c < "$1" | tr -d ' '; }
echo
echo "Built:"
echo "  ${g3a#"$ROOT/"}  $(size "$g3a") bytes"
echo "  cg50/Wanderyn.res  $(size "$CG/Wanderyn.res") bytes"
if [ "$(size "$g3a")" -gt "$G3A_MAX" ]; then
    echo "WARNING: the add-in is over 2 MB, the most the calculator takes" >&2
fi
