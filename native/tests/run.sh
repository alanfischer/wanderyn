#!/usr/bin/env bash
# Builds and runs the native code's own tests: ./native/tests/run.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
"${CXX:-g++}" -std=c++17 -O1 -Wall -Wextra -Werror -I"$here/../src" "$here/test_story.cpp" -o "$out/test_story"
"$out/test_story"
