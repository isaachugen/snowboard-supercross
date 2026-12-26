#!/bin/bash
# Tests the places of the cliffs, rocks, dead wood and young firs without Unreal.
# "nature.sh dump 1 > FILE" writes the places of course 1 for Tools/preview/top.py.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow NatureLayoutTest.cpp -o "$OUT/test"
"$OUT/test" "$@"
# The game on the Mac uses clang. The places must not depend on the compiler.
if [[ $# == 0 ]] && command -v g++ > /dev/null && command -v clang++ > /dev/null; then
	g++ -std=c++20 -O2 NatureLayoutTest.cpp -o "$OUT/gnu" & clang++ -std=c++20 -O2 NatureLayoutTest.cpp -o "$OUT/clang" & wait
	for COURSE in 0 1 2 3 4; do
		if ! cmp -s <("$OUT/gnu" dump "$COURSE") <("$OUT/clang" dump "$COURSE"); then echo "FAILED: g++ and clang++ give other places on course $COURSE"; exit 1; fi
	done
	echo "g++ and clang++ give the same places."
fi
