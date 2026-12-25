#!/bin/bash
# Usage: Scripts/mac.sh check | build | slope | controllers | package
# Set UE_ROOT if Unreal is not in "/Users/Shared/Epic Games".
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT="$ROOT/SnowboardSupercross.uproject"

if [[ -z "${UE_ROOT:-}" ]]; then
  UE_ROOT="$(ls -d "/Users/Shared/Epic Games"/UE_5.* 2>/dev/null | sort -t. -k2 -n | tail -1 || true)"
fi
if [[ ! -d "${UE_ROOT:-}/Engine" ]]; then
  echo "Unreal was not found. Example: UE_ROOT='/path/to/UE_5.9' $0 ${1:-check}" >&2
  exit 1
fi

build() {
  "$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" SnowboardSupercrossEditor Mac Development -project="$PROJECT" -waitmutex
}

case "${1:-}" in
  check)
    echo "Unreal: $UE_ROOT"
    xcodebuild -version || echo "Full Xcode is not installed or not selected."
    sw_vers
    df -h "$ROOT" | tail -1
    ;;
  build) build ;;
  slope | controllers)
    MODE=SlopeGameMode
    [[ "$1" == controllers ]] && MODE=TestGameMode
    build
    "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJECT" \
      "/Engine/Maps/Entry?game=/Script/SnowboardSupercross.$MODE" -game -windowed -ResX=1600 -ResY=900 -log
    ;;
  package)
    "$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PROJECT" \
      -platform=Mac -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="$ROOT/Packaged"
    ;;
  *) echo "Usage: $0 check | build | slope | controllers | package" >&2; exit 1 ;;
esac
