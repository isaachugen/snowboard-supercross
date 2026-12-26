#!/bin/bash
# Tests the game logic without Unreal. The test programs run at the same time.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
TESTS="RiderSimTest EffectsTest CameraTest ClothWindTest RiderMotionTest TunnelTest TunnelLookTest"
for NAME in $TESTS; do
	(c++ -std=c++20 -O2 -Wall -Wextra -Wshadow "$NAME.cpp" -o "$OUT/$NAME" && "$OUT/$NAME" && touch "$OUT/$NAME.ok") > "$OUT/$NAME.log" 2>&1 &
done
wait
STATUS=0
for NAME in $TESTS; do
	cat "$OUT/$NAME.log"
	[ -f "$OUT/$NAME.ok" ] || { echo "$NAME FAILED"; STATUS=1; }
done
exit $STATUS
