"""Imports Art/scans/*.glb into /Game/Scans. Run it in the full Unreal editor; it is safe to run again.

"$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" SnowboardSupercross.uproject \
    -ExecutePythonScript="$PWD/Scripts/import_scans.py" -unattended -nosplash

Do not use -run=pythonscript: people report that the glb import (Interchange) crashes in a commandlet.

Result: /Game/Scans/<name> is the mesh, with the far version as LOD 1. Other parts are in /Game/Scans/Parts/<name>.
A file that did not change is not imported again.
"""
import hashlib
import json
import os
import struct

import unreal

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Art", "scans")
GAME = "/Game/Scans"
TAG = "ScanHash"
VERSION = "1"  # Change it to import everything again.
FAR_SCREEN_SIZE = 0.12  # The far version starts when the object fills this part of the screen height.

Assets = unreal.EditorAssetLibrary
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty
Tools = unreal.AssetToolsHelpers.get_asset_tools()
Meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def attempt(what, action):
    """A setting that changed its name in a new Unreal version must not stop the import."""
    try:
        return action()
    except Exception as error:
        unreal.log_warning(f"Scans: {what}: {error}")
        return None


def parent_material(name, masked):
    """Our own parents: the engine's glTF materials may not permit instanced meshes in the game."""
    path = f"{GAME}/{name}"
    if Assets.does_asset_exist(path):
        return Assets.load_asset(path)
    material = Tools.create_asset(name, GAME, unreal.Material, unreal.MaterialFactoryNew())

    def node(kind, x, y):
        return Lib.create_material_expression(material, kind, x, y)

    uv = node(unreal.MaterialExpressionTextureCoordinate, -1300, 0)
    tiling = node(unreal.MaterialExpressionScalarParameter, -1300, 150)
    tiling.set_editor_property("parameter_name", "Tiling")
    tiling.set_editor_property("default_value", 1.0)
    scaled = node(unreal.MaterialExpressionMultiply, -1100, 0)
    Lib.connect_material_expressions(uv, "", scaled, "A")
    Lib.connect_material_expressions(tiling, "", scaled, "B")

    def texture(parameter, y, kind, default):
        sample = node(unreal.MaterialExpressionTextureSampleParameter2D, -800, y)
        sample.set_editor_property("parameter_name", parameter)
        sample.set_editor_property("texture", unreal.load_asset(default))
        sample.set_editor_property("sampler_type", kind)
        Lib.connect_material_expressions(scaled, "", sample, "UVs")
        return sample

    kinds = unreal.MaterialSamplerType
    color = texture("Color", -300, kinds.SAMPLERTYPE_COLOR, "/Engine/EngineResources/WhiteSquareTexture")
    normal = texture("Normal", 0, kinds.SAMPLERTYPE_NORMAL, "/Engine/EngineMaterials/DefaultNormal")
    # Linear Color, not Masks: this fits the default texture and the settings in fix_textures.
    packed = texture("ORM", 300, kinds.SAMPLERTYPE_LINEAR_COLOR, "/Engine/EngineResources/WhiteSquareTexture")
    tint = node(unreal.MaterialExpressionVectorParameter, -800, -500)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    tinted = node(unreal.MaterialExpressionMultiply, -400, -300)
    Lib.connect_material_expressions(color, "RGB", tinted, "A")
    Lib.connect_material_expressions(tint, "", tinted, "B")
    glow = node(unreal.MaterialExpressionVectorParameter, -800, 600)
    glow.set_editor_property("parameter_name", "Glow")
    glow.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    Lib.connect_material_property(tinted, "", Prop.MP_BASE_COLOR)
    Lib.connect_material_property(normal, "RGB", Prop.MP_NORMAL)
    Lib.connect_material_property(packed, "R", Prop.MP_AMBIENT_OCCLUSION)
    Lib.connect_material_property(packed, "G", Prop.MP_ROUGHNESS)
    Lib.connect_material_property(packed, "B", Prop.MP_METALLIC)
    Lib.connect_material_property(glow, "", Prop.MP_EMISSIVE_COLOR)
    if masked:
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        material.set_editor_property("opacity_mask_clip_value", 0.35)
        Lib.connect_material_property(color, "A", Prop.MP_OPACITY_MASK)
    Lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    Lib.recompile_material(material)
    Assets.save_loaded_asset(material)
    return material


def read_materials(path):
    """Material name -> texture names, whether it is cut out, and its light, from the glb file."""
    with open(path, "rb") as file:
        file.seek(12)
        length = struct.unpack("<I", file.read(4))[0]
        file.seek(20)
        data = json.loads(file.read(length))

    def image(info):
        if not info:
            return None
        return data["images"][data["textures"][info["index"]]["source"]]["name"]

    result = {}
    for material in data.get("materials", []):
        base = material.get("pbrMetallicRoughness", {})
        strength = material.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0)
        result[material["name"]] = {
            "Color": image(base.get("baseColorTexture")),
            "ORM": image(base.get("metallicRoughnessTexture")),
            "Normal": image(material.get("normalTexture")),
            "masked": material.get("alphaMode") == "MASK",
            "glow": [part * strength for part in material.get("emissiveFactor", [0.0, 0.0, 0.0])],
        }
    return result


def fix_texture(texture, role):
    compression = unreal.TextureCompressionSettings
    if role == "Normal":
        texture.set_editor_property("compression_settings", compression.TC_NORMALMAP)
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("flip_green_channel", True)  # glTF: green is up. Unreal: green is down.
    elif role == "ORM":
        texture.set_editor_property("compression_settings", compression.TC_DEFAULT)
        texture.set_editor_property("srgb", False)
    else:
        texture.set_editor_property("srgb", True)
    Assets.save_loaded_asset(texture)


def set_materials(mesh, name, path, assets):
    textures = {str(a.get_name()): a for a in assets if isinstance(a, unreal.Texture2D)}
    described = read_materials(path)
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        info = described.get(slot_name) or (list(described.values())[index] if index < len(described) else None)
        if not info:
            unreal.log_warning(f"Scans: {name}: no data for the material {slot_name}")
            continue
        parent = parent_material("M_ScanCut" if info["masked"] else "M_Scan", info["masked"])
        instance_name = f"MI_{name}_{index}"
        instance = Tools.create_asset(instance_name, f"{GAME}/Parts/{name}", unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
        Lib.set_material_instance_parent(instance, parent)
        for role in ("Color", "Normal", "ORM"):
            wanted = info[role]
            texture = textures.get(wanted) or next((t for n, t in textures.items() if wanted and wanted in n), None)
            if texture:
                fix_texture(texture, role)
                Lib.set_material_instance_texture_parameter_value(instance, role, texture)
            elif wanted:
                unreal.log_warning(f"Scans: {name}: texture {wanted} was not found")
        Lib.set_material_instance_vector_parameter_value(instance, "Glow", unreal.LinearColor(*info["glow"], 1.0))
        Lib.update_material_instance(instance)
        Assets.save_loaded_asset(instance)
        mesh.set_material(index, instance)


def nanite_off(mesh):
    settings = mesh.get_editor_property("nanite_settings")
    if settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", settings)


def file_hash(path):
    with open(path, "rb") as file:
        return VERSION + hashlib.sha1(file.read()).hexdigest()


def import_one(name):
    """Returns True if the mesh is new."""
    path = os.path.join(ROOT, name + ".glb")
    target, parts, new_hash = f"{GAME}/{name}", f"{GAME}/Parts/{name}", file_hash(path)
    if Assets.does_asset_exist(target):
        if Assets.get_metadata_tag(Assets.load_asset(target), TAG) == new_hash:
            return False
        Assets.delete_asset(target)
    if Assets.does_directory_exist(parts):
        Assets.delete_directory(parts)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", parts)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    attempt("async_", lambda: task.set_editor_property("async_", False))
    Tools.import_asset_tasks([task])

    assets = [Assets.load_asset(p) for p in Assets.list_assets(parts, recursive=True, include_folder=False)]
    mesh = next((a for a in assets if isinstance(a, unreal.StaticMesh)), None)
    if not mesh:
        raise RuntimeError("the import made no mesh")
    attempt(f"{name}: Nanite", lambda: nanite_off(mesh))
    set_materials(mesh, name, path, assets)
    if not Assets.rename_loaded_asset(mesh, target):
        raise RuntimeError("the mesh could not be moved")
    mesh = Assets.load_asset(target)
    Assets.set_metadata_tag(mesh, TAG, new_hash)
    Assets.save_loaded_asset(mesh)
    return True


def add_far(name):
    near, far = Assets.load_asset(f"{GAME}/{name}"), Assets.load_asset(f"{GAME}/{name}_far")
    # False: the far version keeps its own material.
    if Meshes.set_lod_from_static_mesh(near, 1, far, 0, False) < 0:
        raise RuntimeError("the far version was not added")
    attempt("LOD distance", lambda: Meshes.set_lod_screen_sizes(near, [1.0, FAR_SCREEN_SIZE]))
    Assets.save_loaded_asset(near)


def main():
    with open(os.path.join(ROOT, "manifest.json"), encoding="utf-8") as file:
        assets = json.load(file)["assets"]
    unreal.AssetRegistryHelpers.get_asset_registry().search_all_assets(True)
    new, failed = set(), []
    with unreal.ScopedSlowTask(len(assets), "Importing scans") as progress:
        for asset in assets:
            progress.enter_progress_frame(1, asset["name"])
            try:
                if import_one(asset["name"]):
                    new.add(asset["name"])
            except Exception as error:
                failed.append(asset["name"])
                unreal.log_error(f"Scans: {asset['name']}: {error}")
    for asset in assets:
        far = asset.get("far")
        if far and not {asset["name"], far} & set(failed):
            if asset["name"] in new or far in new:
                attempt(f"{asset['name']}: far version", lambda: add_far(asset["name"]))
    unreal.log(f"Scans: {len(new)} imported, {len(assets) - len(new) - len(failed)} unchanged, failed: {failed or 'none'}")


main()
