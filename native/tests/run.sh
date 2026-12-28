#!/usr/bin/env bash
# Tests the code the builds share: ./native/tests/run.sh
#
# The story is one copy, scripts/story/story.gd, which Godot runs as it is and the native builds
# run as the C++ native/tools/gdsub.py makes of it (native/wanderyn/story_gen.h). This checks:
#
#   - that story_gen.h is what gdsub.py makes of story.gd now, and lines_gen.h what lines.py makes of
#     lines.gd (the captions);
#   - each scenario in story/ (what the game sees, think by think) through the C++ story, in
#     Godot's float metres and in the calculator's Q16 map units: each must say what the
#     scenario's .trace holds, word for word;
#   - FUZZ (300) random scenarios (story_fuzz.py), which float and Q16 must agree on;
#   - with Godot (GODOT=path, or godot on the path), all of those through story.gd itself, which
#     must say the same as the C++;
#   - the game objects' brains the same way (the darkling's, scripts/darkling/darkling_brain.gd,
#     the golem's, scripts/golem/golem_brain.gd,
#     and scripts/brains/' pickup, weapon, health and crossbow): their C++ (native/wanderyn/*_gen.h) up to date,
#     and each scenario in brains/ and FUZZ random ones (brain_fuzz.py) through it and, with
#     Godot, through the GDScript, on a body that does as each scenario says it senses;
#   - the engine (native/engine) compiles with nothing of a game's but a player_config.h, so that
#     another game can use it (skipped without the submodules, which it walks with);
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

python3 "$root/native/tools/gdsub.py" "$root/scripts/story/story.gd" "$root/native/wanderyn/story_gen.h" \
    --namespace story --check
python3 "$root/native/tools/lines.py" "$root/scripts/story/lines.gd" "$root/native/wanderyn/lines_gen.h" --check
"$cxx" "${flags[@]}" -I"$root/native/wanderyn" "$here/story_trace.cpp" -o "$out/story_trace"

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

# The game objects' brains: their C++ up to date, then every scenario in brains/ and FUZZ random
# ones through it (all at once: brain_trace takes many).
gdsub_brain() { # script namespace
    python3 "$root/native/tools/gdsub.py" "$root/$1" "$root/native/wanderyn/$2_gen.h" --namespace "$2" --forward --check
}
gdsub_brain scripts/darkling/darkling_brain.gd darkling
gdsub_brain scripts/golem/golem_brain.gd golem
for b in pickup weapon health crossbow; do
    gdsub_brain "scripts/brains/${b}_brain.gd" "$b"
done
"$cxx" "${flags[@]}" -I"$root/native/wanderyn" -I"$root/native/engine" "$here/brain_trace.cpp" -o "$out/brain_trace"
brains=("$here"/brains/*.scenario)
mkdir -p "$out/brains" "$out/bfuzz" "$out/bfuzz.cpp"
"$out/brain_trace" "$out/brains" "${brains[@]}"
for s in "${brains[@]}"; do
    n="$(basename "$s" .scenario)"
    expect_same "$out/brains/$n.trace" "$here/brains/$n.trace" "brain $n"
done
python3 "$here/brain_fuzz.py" "$out/bfuzz" "$fuzz" "${FUZZ_SEED:-1}"
"$out/brain_trace" "$out/bfuzz.cpp" "$out"/bfuzz/*.scenario

hop="$root/extern/hop-godot"
if [ -d "$hop/extern/hop/include" ] && [ -d "$root/extern/pmove-godot/src" ]; then
    mkdir -p "$out/engine"
    python3 "$root/native/tools/gen_tables.py" "$out/engine/tables.h"
    printf '#pragma once\n#include <pmove.h>\ninline constexpr pmove::config player_config() { return {}; }\n' \
        > "$out/engine/player_config.h"
    for f in "$root"/native/engine/*.h; do echo "#include \"$(basename "$f")\""; done > "$out/engine/headers.cpp"
    for f in "$root"/native/engine/*.cpp "$out/engine/headers.cpp"; do
        "$cxx" -std=c++20 -DHOPBSP_UP=1 -DPMOVE_UP=1 -fsyntax-only -Wall -Wextra -Wno-unused-parameter -I"$root/native/engine" -I"$out/engine" \
            -I"$hop/extern/hop/include" -I"$hop/src" -I"$root/extern/pmove-godot/src" "$f" &
    done
    alone=1
    for job in $(jobs -p); do
        wait "$job" || alone=0
    done
    if [ "$alone" = 1 ]; then
        echo "engine: compiles without a game"
    else
        echo "FAIL: native/engine doesn't compile without a game"
        fails=$((fails + 1))
    fi
fi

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
    mkdir -p "$out/bgd"
    run_godot "$here/brain_trace.gd" -- "$root" "$out/bgd" "${brains[@]}" "$out"/bfuzz/*.scenario
    for s in "${brains[@]}"; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/bgd/$n.trace" "$here/brains/$n.trace" "brain $n (GDScript)"
    done
    for s in "$out"/bfuzz/*.scenario; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/bgd/$n.trace" "$out/bfuzz.cpp/$n.trace" "random brain $n (GDScript against C++)"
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
echo "brains (darkling, golem, pickup, weapon, health, crossbow): ${#brains[@]} scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
