#!/bin/bash
# Tests the places of the cliffs, rocks, dead wood and young firs without Unreal.
# "nature.sh dump 1 > FILE" writes the places of course 1 for Tools/preview/top.py.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow NatureLayoutTest.cpp -o "$OUT/test"
"$OUT/test" "$@"
