#!/usr/bin/env bash
# Tests the code the builds share: ./native/tests/run.sh
#
# The story is one copy, scripts/story/story.gd, which Godot runs as it is and the native builds
# run as the C++ native/tools/gdsub.py makes of it (native/src/story_gen.h). This checks:
#
#   - that story_gen.h is what gdsub.py makes of story.gd now;
#   - each scenario in story/ (what the game sees, think by think) through the C++ story, in
#     Godot's float metres and in the calculator's Q16 map units: each must say what the
#     scenario's .trace holds, word for word;
#   - FUZZ (300) random scenarios (story_fuzz.py), which float and Q16 must agree on;
#   - with Godot (GODOT=path, or godot on the path), all of those through story.gd itself, which
#     must say the same as the C++;
#   - gdsub.py itself: gdsub/sample.gd, every construct of its subset, prints the same in C++ as
#     in Godot, and gdsub/errors.py, scripts outside the subset, are each refused.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
cxx="${CXX:-g++}"
flags=(-std=c++17 -O1 -Wall -Wextra -Werror -pedantic)
fails=0

expect_same() { # got want what
    if ! cmp -s "$1" "$2"; then
        echo "FAIL: $3"
        diff "$2" "$1" | head -n 8 || true
        fails=$((fails + 1))
    fi
}

python3 "$root/native/tools/gdsub.py" "$root/scripts/story/story.gd" "$root/native/src/story_gen.h" \
    --namespace story --check
"$cxx" "${flags[@]}" -I"$root/native/src" "$here/story_trace.cpp" -o "$out/story_trace"

scenarios=("$here"/story/*.scenario)
for s in "${scenarios[@]}"; do
    n="$(basename "$s" .scenario)"
    for space in float q16; do
        "$out/story_trace" "$space" "$s" > "$out/$n.$space"
        expect_same "$out/$n.$space" "$here/story/$n.trace" "$n ($space)"
    done
done

fuzz="${FUZZ:-300}"
mkdir -p "$out/fuzz"
python3 "$here/story_fuzz.py" "$out/fuzz" "$fuzz" "${FUZZ_SEED:-1}"
for s in "$out"/fuzz/*.scenario; do
    n="$(basename "$s" .scenario)"
    "$out/story_trace" float "$s" > "$out/fuzz/$n.float"
    "$out/story_trace" q16 "$s" > "$out/fuzz/$n.q16"
    expect_same "$out/fuzz/$n.q16" "$out/fuzz/$n.float" "random $n (q16 against float)"
done

python3 "$root/native/tools/gdsub.py" "$here/gdsub/sample.gd" "$out/sample_gen.h" --namespace sample
"$cxx" "${flags[@]}" -I"$out" "$here/gdsub/sample.cpp" -o "$out/sample"
"$out/sample" > "$out/sample.cpp.txt"
python3 "$here/gdsub/errors.py"

godot="${GODOT:-$(command -v godot || command -v godot4 || true)}"
if [ -n "$godot" ]; then
    # Outside any project, so nothing but the scripts named loads.
    mkdir -p "$out/gd" "$out/gdfuzz" "$out/empty"
    run_godot() { (cd "$out/empty" && "$godot" --headless --script "$@" 2>&1 | grep -v '^Godot Engine\|^$' || true); }
    run_godot "$here/story_trace.gd" -- "$root/scripts/story/story.gd" "$out/gd" "${scenarios[@]}"
    run_godot "$here/story_trace.gd" -- "$root/scripts/story/story.gd" "$out/gdfuzz" "$out"/fuzz/*.scenario
    for s in "${scenarios[@]}"; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/gd/$n.trace" "$here/story/$n.trace" "$n (GDScript)"
    done
    for s in "$out"/fuzz/*.scenario; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/gdfuzz/$n.trace" "$out/fuzz/$n.float" "random $n (GDScript against C++)"
    done
    run_godot "$here/gdsub/run_sample.gd" -- "$here/gdsub/sample.gd" > "$out/sample.gd.txt"
    expect_same "$out/sample.cpp.txt" "$out/sample.gd.txt" "gdsub/sample.gd (C++ against GDScript)"
    played="C++ in float and Q16, and GDScript in Godot"
else
    played="C++ in float and Q16 (no Godot: GODOT=path plays story.gd too)"
fi

if [ "$fails" -gt 0 ]; then
    echo "story: $fails failed"
    exit 1
fi
echo "story: ${#scenarios[@]} scenarios and $fuzz random ones say the same, through $played"
