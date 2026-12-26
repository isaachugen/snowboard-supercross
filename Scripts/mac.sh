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

# One group for each script. The first group makes the materials that others can use.
art_groups() {
  (cd "$ROOT/Scripts" && echo make_materials && ls make_*_materials.py import_*.py 2>/dev/null | sed 's/\.py$//' || true)
}

# The script of one group and its sources: Art/<name> for import_<name>, Art/models and Art/textures for make_materials.
art_stamp() {
  local sources=("Scripts/$1.py") folder
  case "$1" in import_scans|import_features) sources+=(Scripts/keep_asset.py Scripts/see_through.py Scripts/tree_snow.py) ;; esac
  case "$1" in
    make_materials) folder="models textures" ;;
    import_*) folder="${1#import_}" ;;
    make_rider_materials) folder=""; sources+=("Source/SnowboardSupercross/ClothWind.h") ;;
    make_effect_materials) folder=""; sources+=("Art/textures/snow_puff.jpg") ;;
    *) folder="" ;;
  esac
  (cd "$ROOT" && {
    printf '%s\n' "${sources[@]}"
    for folder in $folder; do
      [[ -d "Art/$folder" ]] && find "Art/$folder" -type f \( -iname '*.glb' -o -iname '*.jpg' -o -iname '*.png' -o -iname '*.json' -o -iname '*.ogg' \)
    done
    true
  } | LC_ALL=C sort | tr '\n' '\0' | xargs -0 shasum)
}

# Runs only the groups with a changed file. The game uses plain colours and simple shapes for a missing asset.
materials() {
  local stamps="$ROOT/Content/Generated/Stamps" results="$ROOT/Saved/ArtImport" group asset todo=""
  # Without this list, the origin of the generated files is not known (an older version, or the editor stopped).
  [[ -f "$stamps/make_materials.assets" ]] || rm -rf "$ROOT/Content/Generated"
  mkdir -p "$stamps" "$results"
  for group in $(art_groups); do
    if [[ -f "$stamps/$group.txt" && "$(art_stamp "$group")" == "$(cat "$stamps/$group.txt")" ]]; then continue; fi
    todo="$todo $group"
    rm -f "$stamps/$group.txt" "$results/$group".*
    # Removes what this group made before, because the make scripts keep an asset that exists.
    if [[ -f "$stamps/$group.assets" ]]; then
      while read -r asset; do
        [[ "$asset" == /Game/Generated/* ]] && rm -f "$ROOT/Content/${asset#/Game/}.uasset"
      done < "$stamps/$group.assets"
    fi
  done
  [[ -z "$todo" ]] && return 0
  echo "Art to import:$todo"
  local editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
  [[ -x "$editor" ]] || editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
  SNOW_GROUPS="$todo" "$editor" "$PROJECT" -run=pythonscript -script="$ROOT/Scripts/in_unreal.py" -unattended -nosplash \
      -AllowCommandletRendering || true # The result files below are more exact than the exit code.
  for group in $todo; do
    if [[ -f "$results/$group.assets" ]]; then cp "$results/$group.assets" "$stamps/"; fi
    if [[ -f "$results/$group.ok" ]]; then
      art_stamp "$group" > "$stamps/$group.txt"
      echo "Art group $group: ready"
    else
      echo "WARNING: art group $group FAILED: $(head -c 400 "$results/$group.failed" 2>/dev/null || echo 'the editor stopped')" >&2
      echo "  The game works without it. The next start tries again. Search the log for SNOW ART." >&2
    fi
  done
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
