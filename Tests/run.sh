#!/bin/bash
# Tests the game logic without Unreal. The test programs run at the same time.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
TESTS="RiderSimTest EffectsTest CameraTest ClothWindTest RiderMotionTest TunnelTest TunnelLookTest MusicTest"
# Runs one program, or its parts at the same time. Fails if one part fails.
parts()
{
	local NAME="$1" PART PIDS="" BAD=0
	shift
	if [ "$1" = all ]; then "$OUT/$NAME"; return; fi
	for PART in "$@"; do "$OUT/$NAME" "$PART" > "$OUT/$NAME.$PART.txt" 2>&1 & PIDS="$PIDS $!"; done
	for PART in $PIDS; do wait "$PART" || BAD=1; done
	for PART in "$@"; do cat "$OUT/$NAME.$PART.txt"; done
	return $BAD
}
for NAME in $TESTS; do
	# The course tests are slow, so each course is a separate run.
	PARTS="all"
	[ "$NAME" = RiderSimTest ] && PARTS="feel 0 1 2 3 4"
	(c++ -std=c++20 -O2 -Wall -Wextra -Wshadow "$NAME.cpp" -o "$OUT/$NAME" && parts "$NAME" $PARTS && touch "$OUT/$NAME.ok") > "$OUT/$NAME.log" 2>&1 &
done
wait
STATUS=0
for NAME in $TESTS; do
	cat "$OUT/$NAME.log"
	[ -f "$OUT/$NAME.ok" ] || { echo "$NAME FAILED"; STATUS=1; }
done
exit $STATUS
