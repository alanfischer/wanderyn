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
#   - the darklings' brain the same way: scripts/darkling/darkling_brain.gd, its C++
#     (native/src/darkling_gen.h, which must be up to date), each scenario in darkling/ and FUZZ
#     random ones (darkling_fuzz.py), on a body that does as each scenario says it sees;
#   - the small brains in scripts/brains/ (a pickup's, a weapon's, a creature's health) the same
#     way: their C++ up to date, the scenarios in brains/ and FUZZ random ones;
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

python3 "$root/native/tools/gdsub.py" "$root/scripts/darkling/darkling_brain.gd" \
    "$root/native/src/darkling_gen.h" --namespace darkling --check
"$cxx" "${flags[@]}" -I"$root/native/src" "$here/darkling_trace.cpp" -o "$out/darkling_trace"
darklings=("$here"/darkling/*.scenario)
for s in "${darklings[@]}"; do
    n="$(basename "$s" .scenario)"
    "$out/darkling_trace" "$s" > "$out/$n.darkling"
    expect_same "$out/$n.darkling" "$here/darkling/$n.trace" "darkling $n"
done
mkdir -p "$out/dfuzz"
python3 "$here/darkling_fuzz.py" "$out/dfuzz" "$fuzz" "${FUZZ_SEED:-1}"
for s in "$out"/dfuzz/*.scenario; do
    "$out/darkling_trace" "$s" > "${s%.scenario}.cpp"
done

for b in pickup weapon health; do
    python3 "$root/native/tools/gdsub.py" "$root/scripts/brains/${b}_brain.gd" "$root/native/src/${b}_gen.h" \
        --namespace "$b" --check
done
"$cxx" "${flags[@]}" -I"$root/native/src" "$here/brains_trace.cpp" -o "$out/brains_trace"
brains=("$here"/brains/*.scenario)
for s in "${brains[@]}"; do
    n="$(basename "$s" .scenario)"
    "$out/brains_trace" "$s" > "$out/$n.brains"
    expect_same "$out/$n.brains" "$here/brains/$n.trace" "brain $n"
done
mkdir -p "$out/bfuzz"
python3 "$here/brains_fuzz.py" "$out/bfuzz" "$fuzz" "${FUZZ_SEED:-1}"
for s in "$out"/bfuzz/*.scenario; do
    "$out/brains_trace" "$s" > "${s%.scenario}.cpp"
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
    mkdir -p "$out/dgd" "$out/dgdfuzz"
    run_godot "$here/darkling_trace.gd" -- "$root/scripts/darkling/darkling_brain.gd" "$out/dgd" "${darklings[@]}"
    run_godot "$here/darkling_trace.gd" -- "$root/scripts/darkling/darkling_brain.gd" "$out/dgdfuzz" "$out"/dfuzz/*.scenario
    for s in "${darklings[@]}"; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/dgd/$n.trace" "$here/darkling/$n.trace" "darkling $n (GDScript)"
    done
    for s in "$out"/dfuzz/*.scenario; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/dgdfuzz/$n.trace" "$out/dfuzz/$n.cpp" "random darkling $n (GDScript against C++)"
    done
    mkdir -p "$out/bgd" "$out/bgdfuzz"
    run_godot "$here/brains_trace.gd" -- "$root/scripts/brains" "$out/bgd" "${brains[@]}"
    run_godot "$here/brains_trace.gd" -- "$root/scripts/brains" "$out/bgdfuzz" "$out"/bfuzz/*.scenario
    for s in "${brains[@]}"; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/bgd/$n.trace" "$here/brains/$n.trace" "brain $n (GDScript)"
    done
    for s in "$out"/bfuzz/*.scenario; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/bgdfuzz/$n.trace" "$out/bfuzz/$n.cpp" "random brain $n (GDScript against C++)"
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
echo "darklings: ${#darklings[@]} scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
echo "pickup, weapon, health: ${#brains[@]} scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
