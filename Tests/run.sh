#!/bin/bash
# Tests the rider movement without Unreal.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow RiderSimTest.cpp -o "$OUT/test"
"$OUT/test"
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow EffectsTest.cpp -o "$OUT/effects"
"$OUT/effects"
