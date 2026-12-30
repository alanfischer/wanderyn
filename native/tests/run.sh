#!/usr/bin/env bash
# Tests the code the builds share: ./native/tests/run.sh (the submodules under extern/ checked out)
#
# The story is one copy, scripts/story/story.gd, which Godot runs as it is and the native builds
# run as the C++ lite-godot's gdsub.py makes of it (native/wanderyn/story_gen.h). This checks:
#
#   - that story_gen.h is what gdsub.py makes of story.gd now, and lines_gen.h what lines.py makes of
#     lines.gd (the captions);
#   - each scenario in story/ (what the game sees, think by think) through the C++ story, in
#     Godot's float metres and in the calculator's Q16 map units: each must say what the
#     scenario's .trace holds, word for word;
#   - FUZZ (300) random scenarios (story_fuzz.py), which float and Q16 must agree on;
#   - with Godot (GODOT=path, or godot on the path), all of those through story.gd itself, which
#     must say the same as the C++;
#   - the creatures (scripts/soldier.gd, darkling.gd and golem.gd, on creature.gd): their C++ (native/wanderyn/*_gen.h) up to
#     date, and each scenario in creatures/ and FUZZ random ones (creature_fuzz.py) through it and, with
#     Godot, through the GDScript, over an actor that senses what each scenario says (creature_trace.cpp);
#   - the items' and weapons' brains (scripts/brains/) the same way, on a body: brains/, brain_fuzz.py and
#     brain_trace.cpp;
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

python3 "$lite/tools/gdsub.py" "$root/scripts/story/story.gd" "$root/native/wanderyn/story_gen.h" \
    --namespace story --check
python3 "$root/native/tools/lines.py" "$root/scripts/story/lines.gd" "$root/native/wanderyn/lines_gen.h" --check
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

# The creatures: their C++ up to date, then every scenario in creatures/ and FUZZ random ones through it (all at
# once: creature_trace takes many).
for c in soldier darkling golem; do
    python3 "$lite/tools/gdsub.py" "$root/scripts/$c.gd" "$root/native/wanderyn/${c}_gen.h" --namespace "$c" --check
done
"$cxx" "${flags[@]}" -I"$root/native/wanderyn" -I"$lite/src" "$here/creature_trace.cpp" -o "$out/creature_trace"
creatures=("$here"/creatures/*.scenario)
mkdir -p "$out/creatures" "$out/cfuzz" "$out/cfuzz.cpp"
"$out/creature_trace" "$out/creatures" "${creatures[@]}"
for s in "${creatures[@]}"; do
    n="$(basename "$s" .scenario)"
    expect_same "$out/creatures/$n.trace" "$here/creatures/$n.trace" "creature $n"
done
python3 "$here/creature_fuzz.py" "$out/cfuzz" "$fuzz" "${FUZZ_SEED:-1}"
"$out/creature_trace" "$out/cfuzz.cpp" "$out"/cfuzz/*.scenario

# The items' and weapons' brains, the same way.
for b in pickup weapon crossbow; do
    python3 "$lite/tools/gdsub.py" "$root/scripts/brains/${b}_brain.gd" "$root/native/wanderyn/${b}_gen.h" --namespace "$b" --forward --check
done
"$cxx" "${flags[@]}" -I"$root/native/wanderyn" -I"$lite/src" "$here/brain_trace.cpp" -o "$out/brain_trace"
brains=("$here"/brains/*.scenario)
mkdir -p "$out/brains" "$out/bfuzz" "$out/bfuzz.cpp"
"$out/brain_trace" "$out/brains" "${brains[@]}"
for s in "${brains[@]}"; do
    n="$(basename "$s" .scenario)"
    expect_same "$out/brains/$n.trace" "$here/brains/$n.trace" "brain $n"
done
python3 "$here/brain_fuzz.py" "$out/bfuzz" "$fuzz" "${FUZZ_SEED:-1}"
"$out/brain_trace" "$out/bfuzz.cpp" "$out"/bfuzz/*.scenario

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
    # The shared creature scripts, in a project of their own with creature_trace.gd's actor.
    cp -R "$here/creature_project" "$out/project"
    mkdir -p "$out/project/scripts" "$out/cgd" "$out/cgdfuzz"
    cp "$root"/scripts/{creature,soldier,darkling,golem}.gd "$out/project/scripts/"
    run_godot "$here/creature_trace.gd" --path "$out/project" -- "$out/cgd" "${creatures[@]}"
    run_godot "$here/creature_trace.gd" --path "$out/project" -- "$out/cgdfuzz" "$out"/cfuzz/*.scenario
    # Near enough: the C++ counts in whole thousandths.
    python3 "$here/near.py" "$here/creatures" "$out/cgd" || fails=$((fails + 1))
    python3 "$here/near.py" "$out/cfuzz.cpp" "$out/cgdfuzz" || fails=$((fails + 1))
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
    played="C++ in float and Q16, and GDScript in Godot"
else
    played="C++ in float and Q16 (no Godot: GODOT=path plays story.gd too)"
fi

if [ "$fails" -gt 0 ]; then
    echo "story: $fails failed"
    exit 1
fi
echo "story: ${#scenarios[@]} scenarios and $fuzz random ones say the same, through $played"
echo "creatures (soldier, darkling, golem): ${#creatures[@]} scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
echo "brains (pickup, weapon, crossbow): ${#brains[@]} scenarios and $fuzz random ones do the same, through C++${godot:+ and GDScript}"
