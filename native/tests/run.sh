#!/usr/bin/env bash
# Tests the code the builds share: ./native/tests/run.sh (the submodules under extern/ checked out)
#
# The story is one copy, scripts/story/story.gd, which Godot runs as it is and the native builds
# run as the C++ lite-godot's gdsub.py makes of it (native/wanderyn/story_gen.h). This checks:
#
#   - that every *_gen.h is what tools/gen.sh makes now;
#   - each scenario in story/ (what the game sees, think by think) through the C++ story, in
#     Godot's float metres and in the calculator's Q16 map units: each must say what the
#     scenario's .trace holds, word for word;
#   - FUZZ (300) random scenarios (story_fuzz.py), which float and Q16 must agree on;
#   - with Godot (GODOT=path, or godot on the path), all of those through story.gd itself, which
#     must say the same as the C++;
#   - the creatures (scripts/soldier.gd, darkling.gd and golem.gd, on creature.gd): each scenario in
#     creatures/ and FUZZ random ones (creature_fuzz.py) through their C++ and, with Godot, through the
#     GDScript, over an actor that senses what each scenario says (creature_trace.cpp);
#   - the weapons and the crossbow's bolts (scripts/weapon.gd and bolt.gd) the same way, over a thing:
#     things/, thing_fuzz.py and thing_trace.cpp;
#   - lite-godot, the engine, with this game's hop-godot and pmove-godot (its own tests/run.sh).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
lite="$root/extern/lite-godot" # the engine and gdsub.py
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

"$root/native/tools/gen.sh" --check
"$cxx" "${flags[@]}" -I"$root/native/wanderyn" "$here/story_trace.cpp" -o "$out/story_trace"

"$lite/tests/run.sh" || fails=$((fails + 1))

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

# The creatures, and the weapons and bolts: every scenario in creatures/ or things/, and FUZZ random ones, through their C++
# (all at once: each program takes many), whose traces go in $out/creatures/cpp and $out/creatures/fuzz.
play_cpp() { # creature creatures
    mkdir -p "$out/$2/cpp" "$out/$2/random" "$out/$2/fuzz"
    "$out/$1_trace" "$out/$2/cpp" "$here/$2"/*.scenario
    for s in "$here/$2"/*.scenario; do
        n="$(basename "$s" .scenario)"
        expect_same "$out/$2/cpp/$n.trace" "$here/$2/$n.trace" "$1 $n"
    done
    python3 "$here/$1_fuzz.py" "$out/$2/random" "$fuzz" "${FUZZ_SEED:-1}"
    "$out/$1_trace" "$out/$2/fuzz" "$out/$2"/random/*.scenario
    cp "$out/$2"/cpp/*.trace "$out/$2/fuzz/" # with the rest, for play_gd
}
python3 "$lite/tools/gen_tables.py" "$out/tables.h" # the engine's sines
building=()
for t in creature thing; do
    "$cxx" "${flags[@]}" -I"$root/native/wanderyn" -I"$lite/src" -I"$out" "$here/${t}_trace.cpp" -o "$out/${t}_trace" &
    building+=($!)
done
for p in "${building[@]}"; do wait "$p"; done
play_cpp creature creatures
play_cpp thing things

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
    # The shared creature and thing scripts, in a project of their own with the traces' own actor and thing.
    cp -R "$here/shared_project" "$out/project"
    mkdir -p "$out/project/scripts"
    cp "$root"/scripts/{creature,soldier,darkling,golem,weapon,bolt}.gd "$out/project/scripts/"
    play_gd() { # creature creatures
        mkdir -p "$out/$2/gd"
        run_godot "$here/$1_trace.gd" --path "$out/project" -- "$out/$2/gd" "$here/$2"/*.scenario "$out/$2"/random/*.scenario
        # Near enough: the C++ counts in whole thousandths.
        python3 "$here/near.py" "$out/$2/fuzz" "$out/$2/gd" || fails=$((fails + 1))
    }
    play_gd creature creatures
    play_gd thing things
    played="C++ in float and Q16, and GDScript in Godot"
else
    played="C++ in float and Q16 (no Godot: GODOT=path plays story.gd too)"
fi

if [ "$fails" -gt 0 ]; then
    echo "story: $fails failed"
    exit 1
fi
echo "story: ${#scenarios[@]} scenarios and $fuzz random ones say the same, through $played"
echo "creatures (soldier, darkling, golem): $(ls "$here"/creatures/*.scenario | wc -l | tr -d ' ') scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
echo "things (weapon, bolt): $(ls "$here"/things/*.scenario | wc -l | tr -d ' ') scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
