"""Puts the skinned rider in the project: Art/rider/rider.glb -> /Game/Generated/SK_Rider.

One group of Scripts/in_unreal.py, after make_rider_materials.py. It is safe to run it again: a finished rider stays, and
Scripts/mac.sh removes it first when a file in Art/rider changes. It uses no editor subsystems, because the command line
has none. Search the log for "SNOW ART". An error stops the script, and then the game shows the rider of separate parts.
"""
import json
import os
import runpy

import unreal

IR_ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
IR_ART = os.path.join(IR_ROOT, "Art", "rider")
IR_FOLDER = "/Game/Generated"
IR_WORK = f"{IR_FOLDER}/Rider"          # The skeleton stays here, because the mesh needs it.
IR_FINAL = f"{IR_FOLDER}/SK_Rider"
IrAssets = unreal.EditorAssetLibrary


def ir_import(file, folder, name):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(IR_ART, file)), ("destination_path", folder), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p).split(".")[0] for p in IrAssets.list_assets(folder, recursive=True, include_folder=False)]


def ir_check(mesh, info):
    """A wrong axis, side or unit shows in the box around the mesh."""
    ball = mesh.get_bounds()
    middle, half = ball.origin, ball.box_extent
    got = [middle.x - half.x, middle.y - half.y, middle.z - half.z, middle.x + half.x, middle.y + half.y, middle.z + half.z]
    need = info["min"] + info["max"]
    if any(abs(a - b) > 4.0 for a, b in zip(got, need)):
        raise RuntimeError(f"the rider has a wrong size or direction. Expected {need}, got {[round(v, 1) for v in got]}")


def ir_materials(mesh, info, looks):
    slots = list(mesh.get_editor_property("materials"))
    if len(slots) != len(info["slots"]):
        raise RuntimeError(f"expected the slots {info['slots']}, got {len(slots)}")
    for index, slot in enumerate(slots):
        names = [str(slot.get_editor_property(field)).lower() for field in ("material_slot_name", "imported_material_slot_name")]
        known = [name for name in looks if name.lower() in names]
        slot.set_editor_property("material_interface", looks[known[0] if known else info["slots"][index]])
    mesh.set_editor_property("materials", slots)


def ir_no_nanite(mesh):
    try:
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
    except Exception as error:
        unreal.log(f"SNOW ART: the rider has no Nanite setting to turn off: {error}")


def import_rider():
    # The pictures can be new, so import them also here. The materials keep their links.
    look = runpy.run_path(os.path.join(IR_ROOT, "Scripts", "make_rider_materials.py"), run_name="rider_materials")
    looks = look["make_rider_materials"](look["import_rider_textures"]())
    if IrAssets.does_asset_exist(IR_FINAL):
        unreal.log("SNOW ART: the skinned rider is ready")
        return
    with open(os.path.join(IR_ART, "rider.json"), encoding="utf-8") as file:
        info = json.load(file)
    if IrAssets.does_directory_exist(IR_WORK):
        IrAssets.delete_directory(IR_WORK)   # Left from a run that failed.
    made = ir_import("rider.glb", IR_WORK, "SK_Rider")
    meshes = [p for p in made if isinstance(unreal.load_asset(p), unreal.SkeletalMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"expected 1 skinned mesh, got {meshes} in {made}")
    mesh = unreal.load_asset(meshes[0])
    ir_check(mesh, info)
    ir_materials(mesh, info, looks)
    ir_no_nanite(mesh)
    if not IrAssets.rename_asset(meshes[0], IR_FINAL):
        raise RuntimeError(f"{meshes[0]} was not renamed")
    IrAssets.save_asset(IR_FINAL, only_if_is_dirty=False)
    IrAssets.save_directory(IR_WORK, only_if_is_dirty=False, recursive=True)
    unreal.log(f"SNOW ART: the skinned rider is ready: {info['triangles']} triangles, {info['bones']} bones")


if __name__ == "__main__":
    import_rider()
