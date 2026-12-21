#!/usr/bin/env bash
set -euo pipefail
# Build the fx-CG50 add-in (build_casio.sh) and copy it, with its resource pack, to the
# calculator's storage, then eject it.
#
# Usage:
#   ./release_casio.sh               # build, copy to /Volumes/NO NAME, eject
#   ./release_casio.sh --no-build    # copy what was built last
#   ./release_casio.sh --no-eject    # leave the calculator mounted
#   ./release_casio.sh --clean       # passed to build_casio.sh: a full rebuild
#   ./release_casio.sh --hop         # the full-hop add-in, WandHop.g3a (beside Wanderyn.g3a)
#   ./release_casio.sh --install     # passed to build_casio.sh: install missing tools unasked
#                                    #   (it asks first otherwise; --no-install never installs)
#   CASIO_VOLUME=/path ./release_casio.sh    # the calculator is mounted elsewhere
#
# Connect the calculator by USB and pick "USB Flash" (F1) on its "Select Connection Mode" screen
# first: it mounts as a drive named NO NAME. Once ejected, unplug it, and Wanderyn is at the end
# of the main menu (MENU).

ROOT="$(cd "$(dirname "$0")" && pwd)"
VOL="${CASIO_VOLUME:-/Volumes/NO NAME}"

die() { echo "ERROR: $*" >&2; exit 1; }

build=1
eject=1
name=Wanderyn.g3a
build_args=()
while [ $# -gt 0 ]; do
    case "$1" in
        --no-build) build=0; shift ;;
        --no-eject) eject=0; shift ;;
        -c|--clean|--install|--no-install) build_args+=("$1"); shift ;;
        --hop) build_args+=("$1"); name=WandHop.g3a; shift ;;
        -h|--help) sed -n '3,19p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option '$1' (try --help)" ;;
    esac
done

# The calculator first, so a build isn't wasted when it isn't plugged in.
[ -d "$VOL" ] || die "the calculator isn't mounted at $VOL. Connect it by USB and pick USB Flash (F1) on it,
or set CASIO_VOLUME to where it is mounted."
[ -w "$VOL" ] || die "$VOL isn't writable"

if [ "$build" = 1 ]; then
    "$ROOT/build_casio.sh" ${build_args[@]+"${build_args[@]}"}
fi

CG="$ROOT/cg50"
g3a=""
for f in "$CG/$name" "$CG/build-cg/$name"; do
    if [ -f "$f" ] && { [ -z "$g3a" ] || [ "$f" -nt "$g3a" ]; }; then g3a="$f"; fi
done
[ -n "$g3a" ] || die "no $name: run ./build_casio.sh"
res="$CG/Wanderyn.res"
[ -f "$res" ] || die "no cg50/Wanderyn.res: run ./build_casio.sh"

# Room on the calculator, counting the copies already there, which these replace.
size() { wc -c < "$1" | tr -d ' '; }
need=$(( $(size "$g3a") + $(size "$res") ))
for f in "$VOL/$name" "$VOL/Wanderyn.res"; do
    [ -f "$f" ] && need=$(( need - $(size "$f") ))
done
free=$(( $(df -Pk "$VOL" | awk 'NR == 2 { print $4 }') * 1024 ))
[ "$need" -le "$free" ] || die "not enough room on the calculator: $need more bytes needed, $free free"

# On macOS, -X leaves out extended attributes, which on the calculator's FAT drive would become
# ._ files beside each copy.
cp_args=()
[ "$(uname -s)" = Darwin ] && cp_args=(-X)
echo "Copying to $VOL"
for f in "$g3a" "$res"; do
    cp ${cp_args[@]+"${cp_args[@]}"} "$f" "$VOL/"
    rm -f "$VOL/._$(basename "$f")"
    echo "  $(basename "$f")  $(size "$f") bytes"
done
sync

if [ "$eject" = 1 ]; then
    if command -v diskutil > /dev/null; then
        echo "Ejecting $VOL"
        diskutil eject "$VOL" > /dev/null || die "couldn't eject $VOL: eject it in Finder before unplugging"
        echo "Done: unplug the calculator, then find Wanderyn at the end of its main menu (MENU)."
    else
        echo "Done: unmount $VOL before unplugging the calculator."
    fi
else
    echo "Done: eject $VOL before unplugging the calculator."
fi
