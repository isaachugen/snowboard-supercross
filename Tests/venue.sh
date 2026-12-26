#!/bin/bash
# Tests the places of the race venue without Unreal.
# Tests/venue.sh dump 1 > places.json   writes all places of course 1.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
c++ -std=c++20 -O2 -Wall -Wextra -Wshadow VenueLayoutTest.cpp -o "$OUT/test"
if [[ "${1:-}" == dump ]]; then "$OUT/test" "${2:-1}" dump; else "$OUT/test"; fi
