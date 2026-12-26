#!/bin/bash
# Tests the mine railways, fallen trunks, wrecks and old trees without Unreal.
# "features.sh dump 1" writes the places of course 1.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow FeatureTest.cpp -o "$OUT/test"
"$OUT/test" "$@"
# The game on the Mac uses clang. The places must not depend on the compiler.
if [[ $# == 0 ]] && command -v g++ > /dev/null && command -v clang++ > /dev/null; then
	g++ -std=c++20 -O2 FeatureTest.cpp -o "$OUT/gnu" & clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow FeatureTest.cpp -o "$OUT/clang" & wait
	for COURSE in 1 2 3 4; do
		if ! cmp -s <("$OUT/gnu" dump "$COURSE") <("$OUT/clang" dump "$COURSE"); then echo "FAILED: g++ and clang++ give other places on course $COURSE"; exit 1; fi
	done
	echo "g++ and clang++ give the same places."
fi
