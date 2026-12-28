#!/usr/bin/env bash
set -euo pipefail
# Build the fx-CG50 add-in: cg50/Wanderyn.g3a and the resource pack beside it, cg50/Wanderyn.res
# (the sprites). Both go on the calculator; release_casio.sh builds and copies them there.
#
# Usage:
#   ./build_casio.sh              # build (fxsdk build-cg, which converts the maps as needed)
#   ./build_casio.sh --clean      # delete the add-in's build first (cg50/build-cg): a full rebuild
#   ./build_casio.sh --hop        # walk on full hop: cg50/WandHop.g3a, "Wanderyn hop" (PHYSICS=hop)
#   ./build_casio.sh --install    # install what is missing without asking first
#   ./build_casio.sh --no-install # never install: stop and say what is missing
#
# Needs the fxSDK with sh-elf-gcc and gint (installed with GiteaPC, see cg50/README.md, "Build"),
# python3 with numpy and Pillow, a host C++ compiler, and the git submodules. If any of the tools
# are missing it offers to install them: on macOS with Homebrew (and Xcode's Command Line Tools),
# on Debian or Ubuntu with apt, then GiteaPC and through it the fxSDK, which builds a
# cross-compiler from source (30 to 60 minutes, once). GiteaPC installs into ~/.local
# (GITEAPC_PREFIX), which this script puts on its own PATH.

ROOT="$(cd "$(dirname "$0")" && pwd)"
CG="$ROOT/cg50"
G3A_MAX=$((2 * 1024 * 1024)) # the most an add-in may be

die() { echo "ERROR: $*" >&2; exit 1; }

clean=0
install=ask
physics=lite
while [ $# -gt 0 ]; do
    case "$1" in
        -c|--clean) clean=1; shift ;;
        --install) install=yes; shift ;;
        --no-install) install=no; shift ;;
        --hop) physics=hop; shift ;;
        -h|--help) sed -n '3,18p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option '$1' (try --help)" ;;
    esac
done

# GiteaPC's programs, on this script's PATH whether or not the shell's has them.
GITEAPC_BIN="${GITEAPC_PREFIX:-$HOME/.local}/bin"
case ":$PATH:" in *":$GITEAPC_BIN:"*) ;; *) export PATH="$GITEAPC_BIN:$PATH" ;; esac
OS="$(uname -s)"
# On macOS, Homebrew's ncurses is keg-only: the fxSDK's CMake finds it through pkg-config.
if [ "$OS" = Darwin ] && command -v brew > /dev/null; then
    export PKG_CONFIG_PATH="$(brew --prefix)/opt/ncurses/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
fi

[ -d "$ROOT/extern/lite-godot/src" ] && [ -d "$ROOT/extern/hop-godot/extern/hop/include" ] &&
    [ -d "$ROOT/extern/pmove-godot/src" ] ||
    die "the submodules are missing: run git submodule update --init --recursive"

# What is missing of what the build needs, one item a line.
missing() {
    command -v python3 > /dev/null || { echo "python3"; return; }
    python3 -c 'import numpy, PIL' 2> /dev/null || echo "numpy and Pillow for python3"
    command -v "${HOSTCXX:-g++}" > /dev/null || echo "a host C++ compiler (${HOSTCXX:-g++})"
    command -v fxsdk > /dev/null || echo "the fxSDK (fxsdk)"
    if ! command -v sh-elf-g++ > /dev/null; then
        echo "the SuperH cross-compiler (sh-elf-gcc)"
    elif ! echo '#include <cstdint>' | sh-elf-g++ -x c++ -fsyntax-only - 2> /dev/null; then
        echo "the cross-compiler's C++ library (sh-elf-gcc's second stage)"
    elif [ "$(sh-elf-gcc -print-file-name=libgint-cg.a)" = libgint-cg.a ]; then
        echo "the gint kernel"
    fi
}

# Installs the system's packages, then GiteaPC, then through it the fxSDK, the cross-compiler,
# its libraries and gint, in the order its README gives. Each giteapc step skips what is built.
install_tools() {
    local fxsdk_repo=Lephenixnoir/fxsdk:noudisks2 # fxlink's UDisks2 copying is Linux's, and unneeded
    case "$OS" in
    Darwin)
        xcode-select -p > /dev/null 2>&1 || {
            xcode-select --install || true
            die "install Xcode's Command Line Tools (the window that just opened), then run this again"
        }
        command -v brew > /dev/null || die "install Homebrew first (https://brew.sh), then run this again"
        echo "Installing Homebrew's packages"
        # texinfo: binutils' build runs makeinfo, which macOS no longer has.
        brew install cmake pkg-config libpng libusb sdl2 ncurses xz wget texinfo
        export PKG_CONFIG_PATH="$(brew --prefix)/opt/ncurses/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
        ;;
    Linux)
        command -v apt-get > /dev/null || die "only Debian and Ubuntu (apt) are set up here: install the packages in cg50/README.md by hand"
        local sudo=""
        [ "$(id -u)" = 0 ] || sudo=sudo
        echo "Installing apt's packages"
        # The fxSDK's README's packages, and those sh-elf-binutils' configure would stop to ask for.
        $sudo apt-get install -y curl git python3 python3-pip build-essential pkg-config patch wget xz-utils texinfo \
            cmake python3-numpy python3-pil libusb-1.0-0-dev libsdl2-dev libpng-dev libncurses-dev \
            libmpfr-dev libmpc-dev libgmp-dev libppl-dev flex bison
        ;;
    *) die "don't know how to install the tools on $OS: see cg50/README.md" ;;
    esac

    if ! python3 -c 'import numpy, PIL' 2> /dev/null; then
        echo "Installing numpy and Pillow for python3"
        python3 -m pip install --user numpy pillow ||
            { [ "$OS" = Darwin ] && brew install numpy pillow; } ||
            die "couldn't install numpy and Pillow for $(command -v python3)"
    fi

    if ! command -v giteapc > /dev/null; then
        echo "Installing GiteaPC into ${GITEAPC_BIN%/bin}"
        local tmp
        tmp="$(mktemp -d)"
        git clone --depth=1 https://git.planet-casio.com/Lephenixnoir/GiteaPC.git "$tmp/giteapc"
        (cd "$tmp/giteapc" && python3 giteapc.py install -y Lephenixnoir/GiteaPC)
        rm -rf "$tmp"
    fi

    echo "Installing the fxSDK and the cross-compiler: this takes 30 to 60 minutes the first time"
    # fxSDK 2.11.0's gdb-bridge.c calls strncpy, memcpy and strcmp without <string.h>, which
    # clang (Xcode 16 on) refuses; its dev branch adds the include (6d75c3a). Until a release
    # has it, let those calls through as warnings. GiteaPC's makefile appends to this variable.
    FXSDK_CONFIGURE="${FXSDK_CONFIGURE:+$FXSDK_CONFIGURE }-DCMAKE_C_FLAGS=-Wno-error=implicit-function-declaration" \
        giteapc install -y "$fxsdk_repo" Lephenixnoir/sh-elf-binutils Lephenixnoir/sh-elf-gcc
    # The C library, then the compiler again for its C++ library, which needs it; then gint.
    giteapc install -y Lephenixnoir/OpenLibm Vhex-Kernel-Core/fxlibc
    giteapc install -y Lephenixnoir/sh-elf-gcc
    giteapc install -y Lephenixnoir/gint
    echo
    echo "Installed. To use fxsdk outside these scripts, add this to your shell's startup file:"
    echo "  export PATH=\"\$PATH:$GITEAPC_BIN\""
    echo
}

need="$(missing)"
if [ -n "$need" ]; then
    echo "Missing for the fx-CG50 build:"
    echo "$need" | sed 's/^/  /'
    if [ "$install" = ask ]; then
        if [ -t 0 ]; then
            printf "Install them now? The cross-compiler builds from source, 30 to 60 minutes. [y/N] "
            read -r answer
            case "$answer" in [yY]*) install=yes ;; *) install=no ;; esac
        else
            install=no
        fi
    fi
    [ "$install" = yes ] || die "not installing: run with --install to install them, or see cg50/README.md, \"Build\""
    install_tools
    need="$(missing)"
    [ -z "$need" ] || die "still missing after the install:
$need"
fi

cd "$CG"
if [ "$clean" = 1 ]; then
    echo "Removing cg50/build-cg"
    rm -rf build-cg
fi
# Configured each time: CMake keeps PHYSICS from the last run (cg50/README.md, "Full hop or hop::lite").
# The python3 checked above for numpy and Pillow: CMake's own search may find another (Homebrew's
# newest, say, before pyenv's on the PATH).
fxsdk build-cg -c -DPHYSICS="$physics" -DPython3_EXECUTABLE="$(command -v python3)"
fxsdk build-cg

# fxsdk build-cg leaves the add-in beside CMakeLists.txt; look in its build folder too.
name=Wanderyn.g3a
[ "$physics" = hop ] && name=WandHop.g3a
g3a=""
for f in "$CG/$name" "$CG/build-cg/$name"; do
    if [ -f "$f" ] && { [ -z "$g3a" ] || [ "$f" -nt "$g3a" ]; }; then g3a="$f"; fi
done
[ -n "$g3a" ] || die "the build finished but no $name was found"
[ -f "$CG/Wanderyn.res" ] || die "the build finished but cg50/Wanderyn.res is missing"

size() { wc -c < "$1" | tr -d ' '; }
echo
echo "Built:"
echo "  ${g3a#"$ROOT/"}  $(size "$g3a") bytes"
echo "  cg50/Wanderyn.res  $(size "$CG/Wanderyn.res") bytes"
if [ "$(size "$g3a")" -gt "$G3A_MAX" ]; then
    echo "WARNING: the add-in is over 2 MB, the most the calculator takes" >&2
fi
