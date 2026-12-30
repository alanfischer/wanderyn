#!/usr/bin/env bash
# Makes the C++ of every script the builds share (native/wanderyn/*_gen.h), after one is edited:
#
#   native/tools/gen.sh             writes them
#   native/tools/gen.sh --check     only fails if one is out of date (tests/run.sh)
set -euo pipefail
cd "$(dirname "$0")/../.."
scripts=(story/story soldier darkling golem weapon bolt player_speeds)

for s in "${scripts[@]}"; do
    n="$(basename "$s")"
    python3 extern/lite-godot/tools/gdsub.py "scripts/$s.gd" "native/wanderyn/${n}_gen.h" --namespace "$n" "$@"
done
python3 native/tools/lines.py scripts/story/lines.gd native/wanderyn/lines_gen.h "$@"
