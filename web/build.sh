#!/usr/bin/env bash
set -euo pipefail
# Export Wanderyn for the browser, into build/web.
#
# goldsrc-godot and hop-godot are GDExtensions, so the page needs them as WebAssembly too: this
# compiles each with Emscripten as a side module, names it in the extension's .gdextension, and
# exports with Godot's web template for extensions (dlink), without threads, so the page runs on
# GitHub Pages, which cannot send the headers threads need.
#
# The page loads both libraries into one symbol namespace, so each is built with its symbols hidden
# but its entry point (as godot-cpp's SCons build does): left visible, the second library's
# godot-cpp would bind to the first's, and its first object would fail to construct.
#
# Needs: ./setup.sh run first (the import), emcmake on PATH from Emscripten 4.0.20 (the version
# Godot 4.7's web templates are built with: a side module from another version may not load),
# cmake, and Godot 4.7 with its web export templates. With Python 3 and Chrome there too, a first visit
# loads faster (web/capture_shaders.py).
#
# Usage: web/build.sh          (GODOT=/path/to/godot to pick the editor binary)
#        web/build.sh --libs   (only compile the WebAssembly libraries)

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
# repo:addon:library basename:the CMake option that names the platform in the file name
NATIVE=(goldsrc-godot:goldsrc:libgoldsrc:GOLDSRC_PLATFORM_NAME hop-godot:hop-physics:libhop-physics:HOP_PLATFORM_NAME)
WASM_SUFFIX="web.template_release.wasm32.nothreads.wasm"

die() { echo "ERROR: $*" >&2; exit 1; }

for entry in "${NATIVE[@]}"; do
    IFS=: read -r repo addon lib platform_opt <<< "$entry"
    src="extern/$repo"
    [ -f "$src/CMakeLists.txt" ] || die "$src is empty: run ./setup.sh"
    bin="$src/addons/$addon/bin"
    # A library already built from the commit the submodule is at is kept.
    stamp="$bin/$lib.$WASM_SUFFIX.commit"
    commit="$(git -C "$src" rev-parse HEAD)"
    if [ -f "$bin/$lib.$WASM_SUFFIX" ] && [ "$(cat "$stamp" 2>/dev/null)" = "$commit" ]; then
        echo "==> $repo (WebAssembly): built at ${commit:0:7}"
    else
        command -v emcmake &>/dev/null || die "'emcmake' not found: install and activate Emscripten 4.0.20 (emsdk)"
        command -v cmake &>/dev/null || die "'cmake' not found"
        git submodule update --init --recursive "$src" > /dev/null
        echo ""; echo "==> $repo (WebAssembly)"
        emcmake cmake -S "$src" -B "$src/build-web" -DCMAKE_BUILD_TYPE=Release \
            -DGODOTCPP_TARGET=template_release -DGODOTCPP_THREADS=OFF \
            -D"$platform_opt"=web -DCMAKE_SHARED_LINKER_FLAGS="-sSIDE_MODULE=1" \
            -DCMAKE_CXX_VISIBILITY_PRESET=hidden -DCMAKE_VISIBILITY_INLINES_HIDDEN=ON
        cmake --build "$src/build-web" --parallel ${BUILD_JOBS:-}

        # The library's CMake names the file for the host's architecture and Emscripten's suffix;
        # Godot looks it up by the name the .gdextension gives it, so give it Godot's web name.
        built="$(find "$bin" -maxdepth 1 -type f -name "$lib.web.template_release.*" ! -name "*.$WASM_SUFFIX" ! -name "*.commit" | head -n 1)"
        [ -n "$built" ] || die "no $lib.web.template_release.* built in $bin"
        mv -f "$built" "$bin/$lib.$WASM_SUFFIX"
        echo "$commit" > "$stamp"
        echo "    wrote $bin/$lib.$WASM_SUFFIX"
    fi

    # Name it in the .gdextension, once.
    ext="$(find "$src/addons/$addon" -maxdepth 1 -name '*.gdextension' | head -n 1)"
    [ -n "$ext" ] || die "no .gdextension in $src/addons/$addon"
    if ! grep -q '^web\.' "$ext"; then
        awk -v lib="res://addons/$addon/bin/$lib.$WASM_SUFFIX" '
            { print }
            /^\[libraries\]/ {
                print "web.debug.wasm32.nothreads = \"" lib "\""
                print "web.release.wasm32.nothreads = \"" lib "\""
            }' "$ext" > "$ext.tmp" && mv "$ext.tmp" "$ext"
        echo "    named it in $ext"
    fi
done

[ "${1:-}" = "--libs" ] && exit 0

GODOT="${GODOT:-$(command -v godot 2>/dev/null || true)}"
[ -n "$GODOT" ] || die "Godot not found: set GODOT"
mkdir -p build/web
touch build/.gdignore   # keep the export out of the project's import
"$GODOT" --headless --path "$ROOT" --import > /dev/null 2>&1 || die "import failed: run $GODOT --headless --path . --import"
# Where rain stops and the grass grows, worked out ahead: the browser would take seconds over it.
"$GODOT" --headless --path "$ROOT" -s res://tools/bake_level.gd || die "the bake of the level failed"
"$GODOT" --headless --path "$ROOT" --export-release "Web" build/web/index.html
test -s build/web/index.pck || die "the export made no index.pck"
# The sharper map textures (scripts/hd_textures.gd), fetched by the page once the game runs. Named
# for what is in them, so a browser that kept an older pack fetches the new one.
rm -f build/web/textures-*.zip
# The pack's preset lists its files one by one: list what is in assets/textures_web now.
files="$(printf '"res://%s", ' assets/textures_web/*.webp)"
sed -i "s|^export_files=PackedStringArray(.*)\$|export_files=PackedStringArray(${files%, })|" export_presets.cfg
"$GODOT" --headless --path "$ROOT" --export-pack "Web textures" build/web/textures.zip
test -s build/web/textures.zip || die "the export made no textures.zip"
pack="textures-$(sha256sum build/web/textures.zip | cut -c1-12).zip"
mv build/web/textures.zip "build/web/$pack"
echo "$pack" > build/web/textures.txt
# The shaders the game compiles as it loads, for the page to compile all at once while it downloads.
# Without them the page works, and only a first visit's loading is longer.
echo "==> Shaders"
python3 web/capture_shaders.py build/web || echo "WARNING: no list of shaders: a first visit will load slowly" >&2
echo ""; echo "Exported to build/web: serve it over http, e.g. python3 -m http.server -d build/web"
