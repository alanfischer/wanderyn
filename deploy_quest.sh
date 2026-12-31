#!/usr/bin/env bash
set -euo pipefail
# Build Wanderyn for a Meta Quest, put it on the one plugged in over USB (developer mode on), and start it.
#
# goldsrc-godot and hop-godot are compiled for Android when their submodules have moved (./build.sh android), the
# Godot OpenXR Vendors add-on, which knows the Quest, is fetched into addons/ the first time, and Godot's own
# Android project is unpacked into android/. None of these are in git.
#
# Needs: ./setup.sh run first, cmake and zig, Godot 4.7 with its Android export templates, and the Android SDK, a
# Java 17 and a debug keystore, all three named in Godot's editor settings (Export, Android).
#
# Usage: ./deploy_quest.sh              (GODOT=/path/to/godot to pick the editor binary)
#        ./deploy_quest.sh --build      only build build/quest/wanderyn.apk
#        ./deploy_quest.sh --no-build   only install and start the one built last
#        ./deploy_quest.sh --debug      with Godot's debug template: slower, and says where a script went wrong

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"
APK="build/quest/wanderyn.apk"
PACKAGE="net.spearfisher.wanderyn"
VENDORS="5.1.0-stable"
VENDORS_SHA="6a838dbdf4115549e4511ebee0da9a5dcc8f9f6258d4cc2f2ee57a907a3e2911"

die() { echo "ERROR: $*" >&2; exit 1; }

build=1; install=1; kind=release
for arg in "$@"; do
    case "$arg" in
        --build) install=0 ;;
        --no-build) build=0 ;;
        --debug) kind=debug ;;
        -h|--help) sed -n '3,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown argument: $arg" ;;
    esac
done

if [ "$build" = 1 ]; then
    GODOT="${GODOT:-}"
    for candidate in "$(command -v godot 2>/dev/null || true)" \
            /Applications/Godot.app/Contents/MacOS/Godot "$HOME/Applications/Godot.app/Contents/MacOS/Godot"; do
        [ -z "$GODOT" ] && [ -n "$candidate" ] && [ -x "$candidate" ] && GODOT="$candidate"
    done
    [ -n "$GODOT" ] || die "Godot not found: set GODOT"

    # The libraries, if the submodules are at other commits than those they were built from.
    stamp="build/quest/libs.commit"
    commits="$(git -C extern/goldsrc-godot rev-parse HEAD) $(git -C extern/hop-godot rev-parse HEAD)"
    mkdir -p build/quest
    touch build/.gdignore  # keep the export out of the project's import
    if [ "$(cat "$stamp" 2>/dev/null)" != "$commits" ] \
            || ! ls extern/goldsrc-godot/addons/goldsrc/bin/*android.template_release.arm64.so \
                extern/hop-godot/addons/hop-physics/bin/*android.template_release.arm64.so > /dev/null 2>&1; then
        ./build.sh android
        echo "$commits" > "$stamp"
    fi

    if [ ! -f addons/godotopenxrvendors/plugin.gdextension ]; then
        echo "==> Godot OpenXR Vendors $VENDORS"
        tmp="$(mktemp -d)"
        trap 'rm -rf "$tmp"' EXIT
        curl -fsSL -o "$tmp/vendors.zip" \
            "https://github.com/GodotVR/godot_openxr_vendors/releases/download/$VENDORS/godotopenxrvendorsaddon.zip"
        echo "$VENDORS_SHA  $tmp/vendors.zip" | shasum -a 256 -c - > /dev/null || die "the add-on is not the one expected"
        unzip -q "$tmp/vendors.zip" 'asset/addons/godotopenxrvendors/*' -d "$tmp"
        mv "$tmp/asset/addons/godotopenxrvendors" addons/
    fi

    echo "==> Import and bake"
    "$GODOT" --headless --path "$ROOT" --import > build/quest/import.log 2>&1 || die "import failed: see build/quest/import.log"
    # Where rain stops and the grass grows, worked out ahead: the headset would take seconds over it.
    "$GODOT" --headless --path "$ROOT" -s res://tools/bake_level.gd || die "the bake of the level failed"

    echo "==> Export ($kind)"
    rm -f "$APK"
    template=()
    [ -d android/build ] || template=(--install-android-build-template)
    # Nothing here goes to a store: a release is signed with the debug key too, unless told of another.
    keys="$HOME/Library/Application Support/Godot/keystores/debug.keystore"
    [ -f "$keys" ] || keys="$HOME/.local/share/godot/keystores/debug.keystore"
    export GODOT_ANDROID_KEYSTORE_RELEASE_PATH="${GODOT_ANDROID_KEYSTORE_RELEASE_PATH:-$keys}"
    export GODOT_ANDROID_KEYSTORE_RELEASE_USER="${GODOT_ANDROID_KEYSTORE_RELEASE_USER:-androiddebugkey}"
    export GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD="${GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD:-android}"
    "$GODOT" --headless --path "$ROOT" ${template[@]+"${template[@]}"} "--export-$kind" "Quest" "$APK" \
        > build/quest/export.log 2>&1 || { tail -n 40 build/quest/export.log >&2; die "export failed: see build/quest/export.log"; }
    [ -s "$APK" ] || die "no APK came of the export: see build/quest/export.log"
    echo "Built $APK ($(du -h "$APK" | cut -f1 | tr -d ' '))"
fi

[ "$install" = 1 ] || exit 0
[ -s "$APK" ] || die "no $APK: run without --no-build"
adb="$(command -v adb || true)"
[ -n "$adb" ] || adb="${ANDROID_HOME:-$HOME/Library/Android/sdk}/platform-tools/adb"
[ -x "$adb" ] || die "adb not found: add the Android SDK's platform-tools to PATH"
case "$("$adb" get-state 2>&1 || true)" in
    device) ;;
    *unauthorized*) die "the headset has not allowed this computer: put it on and answer Allow" ;;
    *) die "no headset over USB: a cable that carries data, developer mode on, the headset awake" ;;
esac
echo "==> Install and start"
"$adb" install -r "$APK"
"$adb" shell am force-stop "$PACKAGE"
"$adb" shell am start -n "$PACKAGE/com.godot.game.GodotAppLauncher"
