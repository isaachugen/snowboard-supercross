#!/bin/bash
# Usage: Scripts/mac.sh check | build | materials | slope | controllers | package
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

# One line for each file that the materials, textures and models come from.
art_stamp() {
  (cd "$ROOT" && shasum Scripts/make_materials.py Art/models/* Art/textures/*)
}

# Makes the materials and imports the models when one of these files changes.
# The game uses plain colours and simple shapes if this fails.
materials() {
  local out="$ROOT/Content/Generated"
  [[ -f "$out/made_by.txt" && "$(art_stamp)" == "$(cat "$out/made_by.txt")" ]] && return 0
  local editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
  [[ -x "$editor" ]] || editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
  rm -rf "$out" # Only generated files are here.
  # The import can report an error for one model, so examine the files and not only the exit code.
  "$editor" "$PROJECT" -run=pythonscript -script="$ROOT/Scripts/make_materials.py" -unattended -nosplash \
      -AllowCommandletRendering || echo "The import reported a problem. Search the log for SNOW ART." >&2
  if [[ -f "$out/M_Snow.uasset" && -f "$out/M_Ice.uasset" && -f "$out/M_Block.uasset" ]]; then
    art_stamp > "$out/made_by.txt"
    echo "Models imported: $(ls "$out"/SM_*.uasset 2>/dev/null | wc -l | tr -d ' ') of $(ls "$ROOT"/Art/models/*.glb | wc -l | tr -d ' ')"
  else
    echo "WARNING: the materials were not made. The game will use plain colours." >&2
  fi
}

case "${1:-}" in
  check)
    echo "Unreal: $UE_ROOT"
    xcodebuild -version || echo "Full Xcode is not installed or not selected."
    sw_vers
    df -h "$ROOT" | tail -1
    ;;
  build) build ;;
  materials) build; materials ;;
  slope | controllers)
    MODE=SlopeGameMode
    [[ "$1" == controllers ]] && MODE=TestGameMode
    build
    materials
    "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJECT" \
      "/Engine/Maps/Entry?game=/Script/SnowboardSupercross.$MODE" -game -windowed -ResX=1600 -ResY=900 -log
    ;;
  package)
    build
    materials
    "$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PROJECT" \
      -platform=Mac -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="$ROOT/Packaged"
    ;;
  *) echo "Usage: $0 check | build | materials | slope | controllers | package" >&2; exit 1 ;;
esac
