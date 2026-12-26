"""Runs the material and import scripts in one start of the Unreal editor. Scripts/mac.sh starts this file.

Each script is one group with the name of the file. SNOW_GROUPS selects groups (names with spaces between them);
without it, all run. make_materials is first, because the others can use its materials.
A failure in one group does not stop the others. In Saved/ArtImport, a good group writes <group>.ok and a bad group
writes <group>.failed with the reason; <group>.assets lists what it made in /Game/Generated. After a failure, the exit code is not 0.
"""
import glob
import os
import runpy
import traceback

import unreal

root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
here = os.path.join(root, "Scripts")
results = os.path.join(root, "Saved", "ArtImport")
# import_music makes files in Content/Music, not assets, and it examines them itself.
# These scripts only write a warning when a material fails, so examine the assets.
NEEDED = {"make_materials": ("M_Snow", "M_Mountain", "M_Ice", "M_IceCave", "M_Block"),
          "make_effect_materials": ("M_FxSnow", "M_FxGlow", "M_FxStreak", "M_FxShadow"),
          "make_sky_materials": ("M_ThinCloud", "M_CloudSea"),
          "make_rider_materials": ("M_Rider", "M_RiderHair", "M_RiderLens"),
          "import_rider": ("SK_Rider",)}


# The folder with the parent materials of each group.
FOLDERS = {"import_scans": "/Game/Scans", "import_venue": "/Game/Venue", "import_features": "/Game/Features"}


def broken_materials(folder):
    """The materials directly in this folder that do not compile. The game shows them grey, without an error."""
    library, assets = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
    if not hasattr(library, "get_statistics") or not assets.does_directory_exist(folder):
        return []
    broken = []
    for path in assets.list_assets(folder, recursive=False, include_folder=False):
        if not str(path).split("/")[-1].startswith("M_"):
            continue
        asset = assets.load_asset(path)
        if isinstance(asset, unreal.Material):
            try:
                library.get_statistics(asset)
            except Exception as error:
                broken.append(f"{path}: {error}")
    return broken


def generated():
    folder = "/Game/Generated"
    if not unreal.EditorAssetLibrary.does_directory_exist(folder):
        return set()
    return {str(p).split(".")[0] for p in unreal.EditorAssetLibrary.list_assets(folder, recursive=True, include_folder=False)}


def run_group(group):
    before = generated()
    try:
        runpy.run_path(os.path.join(here, group + ".py"), run_name="__main__")
    finally:
        after = generated()
        write(group, ".assets", "".join(f"{path}\n" for path in sorted(after - before)))
    unsaved = [p for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages() if str(p.get_name()).startswith("/Game/")]
    if unsaved and not unreal.EditorLoadingAndSavingUtils.save_packages(unsaved, True):
        raise RuntimeError("not saved: " + " ".join(str(p.get_name()) for p in unsaved[:5]))
    missing = [name for name in NEEDED.get(group, ()) if f"/Game/Generated/{name}" not in after]
    if missing:
        raise RuntimeError("not made: " + " ".join(missing))
    broken = broken_materials(FOLDERS.get(group, "/Game/Generated"))
    if broken:
        raise RuntimeError("does not compile: " + " | ".join(broken))


def write(group, ending, text):
    with open(os.path.join(results, group + ending), "w", encoding="utf-8") as file:
        file.write(text)


os.makedirs(results, exist_ok=True)
found = sorted(glob.glob(os.path.join(here, "make_*materials.py"))) + sorted(glob.glob(os.path.join(here, "import_*.py")))
groups = sorted((os.path.basename(path)[:-3] for path in found), key=lambda name: name != "make_materials")
wanted = os.environ.get("SNOW_GROUPS", "").split()
failed = []
for name in [g for g in groups if not wanted or g in wanted]:
    for old in (".ok", ".failed", ".assets"):
        if os.path.exists(os.path.join(results, name + old)):
            os.remove(os.path.join(results, name + old))
    unreal.log(f"SNOW ART: start {name}")
    try:
        run_group(name)
        write(name, ".ok", "")
        unreal.log(f"SNOW ART: end {name}")
    except (Exception, SystemExit) as error:
        failed.append(name)
        write(name, ".failed", f"{error}\n")
        unreal.log_warning(f"SNOW ART: {name} FAILED: {traceback.format_exc()}")
if failed:
    raise RuntimeError(f"SNOW ART: failed groups: {' '.join(failed)}")
