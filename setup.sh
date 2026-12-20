#!/usr/bin/env bash
set -euo pipefail
# Get a fresh clone ready to open in Godot: the submodules, the native libraries for this machine,
# and the first import.
#
# goldsrc-godot and hop-godot are GDExtensions. A submodule pinned at one of its release tags
# downloads that release's prebuilt binaries; one pinned anywhere else is compiled with ./build.sh,
# which needs cmake and zig. pmove-godot and overcast-godot are GDScript and need nothing.
#
# Usage: ./setup.sh            (GODOT=/path/to/godot to pick the editor binary)

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"
NATIVE=(goldsrc-godot:goldsrc hop-godot:hop-physics)

die() { echo "ERROR: $*" >&2; exit 1; }

case "$(uname -s)" in
    Darwin) platform=macos ;;
    Linux) platform=linux ;;
    MINGW*|MSYS*|CYGWIN*) platform=windows ;;
    *) die "unsupported platform $(uname -s)" ;;
esac

git submodule update --init

to_build=()
for entry in "${NATIVE[@]}"; do
    repo="${entry%%:*}"; addon="${entry##*:}"
    tag="$(git -C "extern/$repo" describe --tags --exact-match 2>/dev/null || true)"
    if [ -z "$tag" ]; then
        echo "$repo: not at a release tag, will build from source"
        to_build+=("$repo")
        continue
    fi
    url="https://github.com/alanfischer/$repo/releases/download/$tag/$repo-$tag.zip"
    echo "$repo: downloading $tag"
    zip="$(mktemp)"
    curl -fsSL -o "$zip" "$url" || die "could not download $url"
    unzip -o -q "$zip" "addons/$addon/bin/*" -d "extern/$repo"
    rm -f "$zip"
done

if [ ${#to_build[@]} -gt 0 ]; then
    for repo in "${to_build[@]}"; do
        git submodule update --init --recursive "extern/$repo"
    done
    "$ROOT/build.sh" "$platform"
fi

# Wanderyn's own extension (native/godot) has no release to download: build it for this machine,
# with its own compiler, against hop-godot's godot-cpp.
git -C extern/hop-godot submodule update --init extern/godot-cpp
"$ROOT/native/godot/build.sh" host

GODOT="${GODOT:-}"
if [ -z "$GODOT" ]; then
    for candidate in "$(command -v godot 2>/dev/null || true)" \
            /Applications/Godot.app/Contents/MacOS/Godot "$HOME/Applications/Godot.app/Contents/MacOS/Godot"; do
        if [ -n "$candidate" ] && [ -x "$candidate" ]; then GODOT="$candidate"; break; fi
    done
fi
if [ -z "$GODOT" ]; then
    echo "Godot not found: open the project in the Godot editor to finish the import (or set GODOT)."
    exit 0
fi
echo "Importing (the first import converts the maps, a minute or so)"
"$GODOT" --headless --path "$ROOT" --import > /dev/null 2>&1 || die "import failed: run $GODOT --headless --path . --import"
echo "Ready: $GODOT --path $ROOT"
