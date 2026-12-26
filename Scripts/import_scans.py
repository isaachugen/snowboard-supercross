"""Imports Art/scans/*.glb into /Game/Scans. It is safe to run again.

Scripts/mac.sh starts it with Scripts/in_unreal.py. The glb import works in a commandlet (tested on a Mac with 5.9).

Result: /Game/Scans/<name> is the mesh, with the far version as LOD 1. Other parts are in /Game/Scans/Parts/<name>.
A file that did not change is not imported again.
"""
import hashlib
import json
import os
import struct
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from keep_asset import keep_asset  # noqa: E402
from see_through import see_through, soft_levels  # noqa: E402  Needs the path above.
from tree_snow import bend, set_bark, tree_snow  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Art", "scans")
GAME = "/Game/Scans"
TAG = "ScanHash"
VERSION = "1"  # Change it to import everything again.
PARENT_TAG = "ScanParent"
PARENT_VERSION = "8"  # Change it to make the two parent materials again. The meshes stay.
FADES = ("fir", "rock", "log", "stump")  # These fade in front of the rider: see_through.py. Cliffs do not, because they fill much of the picture.
FAR_SCREEN_SIZE = 0.15  # The far version starts when the object fills this part of the screen height.

Assets = unreal.EditorAssetLibrary
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty
Tools = unreal.AssetToolsHelpers.get_asset_tools()


def attempt(what, action):
    """A setting that changed its name in a new Unreal version must not stop the import."""
    try:
        return action()
    except Exception as error:
        unreal.log_warning(f"Scans: {what}: {error}")
        return None


def allow_instances(material):
    """The call has two names in different versions. Without it, instanced meshes are grey."""
    for name in ("set_base_material_usage", "set_material_usage"):
        call = getattr(Lib, name, None)
        if call:
            try:
                call(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
                return
            except Exception as error:
                unreal.log_warning(f"Scans: {name}: {error}")
    material.set_editor_property("used_with_instanced_static_meshes", True)


def default_orm():
    """Occlusion 1, roughness 0.8, no metal, for a material without its own picture. It must be linear, as the sampler."""
    path = f"{GAME}/T_DefaultORM"
    if not Assets.does_asset_exist(path):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(ROOT, "orm_default.jpg"))
        task.set_editor_property("destination_path", GAME)
        task.set_editor_property("destination_name", "T_DefaultORM")
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        attempt("async_", lambda: task.set_editor_property("async_", False))
        Tools.import_asset_tasks([task])
    texture = Assets.load_asset(path)
    if not texture:
        raise RuntimeError("orm_default.jpg was not imported")
    fix_texture(texture, "ORM")
    return texture


def parent_material(name, masked, fade=False):
    """Our own parents: the engine's glTF materials may not permit instanced meshes in the game."""
    path = f"{GAME}/{name}"
    material = Assets.load_asset(path) if Assets.does_asset_exist(path) else None
    if material:
        if str(Assets.get_metadata_tag(material, PARENT_TAG)) == PARENT_VERSION:
            return material
        Lib.delete_all_material_expressions(material)  # Repair it here, so that the instances keep their parent.
    else:
        material = Tools.create_asset(name, GAME, unreal.Material, unreal.MaterialFactoryNew())
    plain_orm = default_orm()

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
        sample.set_editor_property("texture", unreal.load_asset(default) if isinstance(default, str) else default)
        sample.set_editor_property("sampler_type", kind)
        Lib.connect_material_expressions(scaled, "", sample, "UVs")
        return sample

    kinds = unreal.MaterialSamplerType
    color = texture("Color", -300, kinds.SAMPLERTYPE_COLOR, "/Engine/EngineResources/WhiteSquareTexture")
    normal = texture("Normal", 0, kinds.SAMPLERTYPE_NORMAL, "/Engine/EngineMaterials/DefaultNormal")
    # Linear Color, not Masks: this fits the default texture and the settings in fix_textures.
    packed = texture("ORM", 300, kinds.SAMPLERTYPE_LINEAR_COLOR, plain_orm)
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
        attempt("snow on trees", lambda: tree_snow(material, tinted, normal, packed, True))  # Only trees are cut out.
        attempt("boughs hang down", lambda: bend(material, False))
        attempt("see through", lambda: see_through(material, color, "A"))
    elif fade:
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        attempt("snow on bark", lambda: tree_snow(material, tinted, normal, packed, False))
        attempt("boughs hang down", lambda: bend(material, True))
        attempt("see through", lambda: see_through(material, None))
    attempt("soft change of the detail levels", lambda: soft_levels(material))
    allow_instances(material)
    Lib.recompile_material(material)
    if hasattr(Lib, "get_statistics"):
        Lib.get_statistics(material)  # Raises an error if the material does not compile (UE 5.9).
    Assets.set_metadata_tag(material, PARENT_TAG, PARENT_VERSION)
    keep_asset(material)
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
    keep_asset(texture)


def set_materials(mesh, name, path, assets):
    textures = {str(a.get_name()): a for a in assets if isinstance(a, unreal.Texture2D)}
    described = read_materials(path)
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        info = described.get(slot_name) or (list(described.values())[index] if index < len(described) else None)
        if not info:
            unreal.log_warning(f"Scans: {name}: no data for the material {slot_name}")
            continue
        fade = name.startswith(FADES)
        parent = parent_material("M_ScanCut" if info["masked"] else "M_ScanFade" if fade else "M_Scan", info["masked"], fade)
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
        set_bark(instance, slot_name, name.startswith("fir"))
        Lib.update_material_instance(instance)
        keep_asset(instance)
        mesh.set_material(index, instance)


def nanite_off(mesh):
    settings = mesh.get_editor_property("nanite_settings")
    if settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", settings)


def file_hash(path):
    with open(path, "rb") as file:
        return VERSION + "/%g/" % FAR_SCREEN_SIZE + hashlib.sha1(file.read()).hexdigest()


def import_one(name, far=None):
    """Returns the mark that the finished mesh must get, or None if the mesh is not new."""
    path = os.path.join(ROOT, name + ".glb")
    target, parts, new_hash = f"{GAME}/{name}", f"{GAME}/Parts/{name}", file_hash(path)
    if name.startswith(FADES):
        new_hash += "/fades3"
    if far:
        new_hash += file_hash(os.path.join(ROOT, far + ".glb"))
    if Assets.does_asset_exist(target):
        if Assets.get_metadata_tag(Assets.load_asset(target), TAG) == new_hash:
            return None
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
    keep_asset(Assets.load_asset(target))
    return new_hash


def finish(name, far, mark):
    """Adds the far version, then marks the mesh as finished. Without the mark, the next run tries again."""
    mesh = Assets.load_asset(f"{GAME}/{name}")
    if far:
        add_far(mesh, Assets.load_asset(f"{GAME}/{far}"))
    Assets.set_metadata_tag(mesh, TAG, mark)
    keep_asset(mesh)


def add_far(near, far):
    """Source/SnowboardSupercross/ArtImport.cpp: the engine's own call has no instance in a commandlet."""
    if not unreal.ArtImport.set_far_mesh(near, far, FAR_SCREEN_SIZE, 1):
        raise RuntimeError("the far version was not added. Search the log for ART IMPORT")


def main():
    with open(os.path.join(ROOT, "manifest.json"), encoding="utf-8") as file:
        assets = json.load(file)["assets"]
    unreal.AssetRegistryHelpers.get_asset_registry().search_all_assets(True)
    for name, masked, fade in (("M_Scan", False, False), ("M_ScanCut", True, False), ("M_ScanFade", False, True)):
        parent_material(name, masked, fade)  # Also repairs parents that an older version of this file made.
    new, failed = {}, []
    with unreal.ScopedSlowTask(len(assets), "Importing scans") as progress:
        for asset in assets:
            progress.enter_progress_frame(1, asset["name"])
            try:
                mark = import_one(asset["name"], asset.get("far"))
                if mark:
                    new[asset["name"]] = mark
            except Exception as error:
                failed.append(asset["name"])
                unreal.log_error(f"Scans: {asset['name']}: {error}")
    done = 0
    for asset in assets:
        name = asset["name"]
        if name in new:
            try:
                finish(name, asset.get("far"), new[name])
                done += 1
            except Exception as error:
                failed.append(name)
                unreal.log_error(f"Scans: {name}: {error}")
    unreal.log(f"Scans: {done} imported, {len(assets) - done - len(failed)} unchanged, failed: {failed or 'none'}")
    if failed:
        raise RuntimeError(f"{len(failed)} scans failed: {' '.join(failed)}")


main()
