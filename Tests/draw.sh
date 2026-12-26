#!/bin/bash
# Draws the courses without Unreal. Usage: Tests/draw.sh FOLDER [COURSE [X OFF HEIGHT]...]
set -euo pipefail
OUT="$(mkdir -p "$1" && cd "$1" && pwd)"
shift
BIN="$(mktemp -d)"
trap 'rm -rf "$BIN"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow "$(dirname "$0")/DrawCourses.cpp" -o "$BIN/draw"
"$BIN/draw" "$OUT" "$@"
