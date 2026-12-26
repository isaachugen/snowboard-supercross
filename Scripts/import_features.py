"""Imports Art/features/*.glb into /Game/Features: mine railway, trunks, wrecks, old trees. It is safe to run again.

Scripts/mac.sh starts it with Scripts/in_unreal.py, in the same way as import_scans.py.

materials.glb has the shared surfaces (bark, timber, rust, snow ...). Each becomes /Game/Features/Materials/MI_<name>.
Result: /Game/Features/<name> is the mesh with all detail levels. Other parts are in /Game/Features/Parts/<name>.
A file that did not change is not imported again.
"""
import hashlib
import json
import os
import struct
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from see_through import see_through  # Needs the path above.

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Art", "features")
GAME = "/Game/Features"
TAG = "FeatureHash"
VERSION = "1"  # Change it to import everything again.
PARENT_TAG = "FeatureParent"
PARENT_VERSION = "3"  # Change it to make the two parent materials again. The meshes stay.

Assets = unreal.EditorAssetLibrary
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty
Tools = unreal.AssetToolsHelpers.get_asset_tools()


def attempt(what, action):
    """A setting that changed its name in a new Unreal version must not stop the import."""
    try:
        return action()
    except Exception as error:
        unreal.log_warning(f"Features: {what}: {error}")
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
                unreal.log_warning(f"Features: {name}: {error}")
    material.set_editor_property("used_with_instanced_static_meshes", True)


def default_orm():
    """Occlusion 1, roughness 0.8, no metal, for a material without its own picture. It must be linear, as the sampler."""
    path = f"{GAME}/T_DefaultORM"
    if not Assets.does_asset_exist(path):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(os.path.dirname(ROOT), "scans", "orm_default.jpg"))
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


# Snow on trees: the mean colour of the snow on the ground (snow_with_textures in make_materials.py). The pictures have
# darker snow, because their light is in them. Parts lighter than FROM become snow, and are fully snow at FROM + 1 / GAIN.
TREE_SNOW, TREE_SNOW_FROM, TREE_SNOW_GAIN = (0.86, 0.89, 0.95), 0.16, 4.0


def tree_snow(material, tinted, normal):
    """Gives the snow on a tree the colour and the direction of the snow on the ground. So both match in the sun and in the shade."""
    def node(kind, x, y, **values):
        made = Lib.create_material_expression(material, kind, x, y)
        for key, value in values.items():
            made.set_editor_property(key, value)
        return made

    def link(source, target, pin):
        if not Lib.connect_material_expressions(source, "", target, pin):
            raise RuntimeError(f"no link from {source.get_name()} to {target.get_name()}.{pin}")

    # Green needles have little red, snow has much of it.
    red = node(unreal.MaterialExpressionComponentMask, -250, -600, r=True, g=False, b=False, a=False)
    link(tinted, red, "")
    less = node(unreal.MaterialExpressionSubtract, -100, -600, const_b=TREE_SNOW_FROM)
    link(red, less, "A")
    more = node(unreal.MaterialExpressionMultiply, 50, -600, const_b=TREE_SNOW_GAIN)
    link(less, more, "A")
    snow = node(unreal.MaterialExpressionSaturate, 200, -600)
    link(more, snow, "")
    white = node(unreal.MaterialExpressionConstant3Vector, 200, -450, constant=unreal.LinearColor(*TREE_SNOW, 1.0))
    color = node(unreal.MaterialExpressionLinearInterpolate, 400, -400)
    link(tinted, color, "A")
    link(white, color, "B")
    link(snow, color, "Alpha")
    up = node(unreal.MaterialExpressionConstant3Vector, -100, 100, constant=unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
    turned = node(unreal.MaterialExpressionTransform, 50, 100,
                  transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    link(up, turned, "")
    part = node(unreal.MaterialExpressionMultiply, 200, 200, const_b=0.75)  # A rest of the relief stays.
    link(snow, part, "A")
    slope = node(unreal.MaterialExpressionLinearInterpolate, 400, 100)
    link(normal, slope, "A")
    link(turned, slope, "B")
    link(part, slope, "Alpha")
    Lib.connect_material_property(color, "", Prop.MP_BASE_COLOR)
    Lib.connect_material_property(slope, "", Prop.MP_NORMAL)


def parent_material(name, masked):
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
        attempt("snow on trees", lambda: tree_snow(material, tinted, normal))  # Only trees are cut out.
        attempt("see through", lambda: see_through(material, color, "A"))
    else:
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        attempt("see through", lambda: see_through(material, None))
    allow_instances(material)
    Lib.recompile_material(material)
    if hasattr(Lib, "get_statistics"):
        Lib.get_statistics(material)  # Raises an error if the material does not compile (UE 5.9).
    Assets.set_metadata_tag(material, PARENT_TAG, PARENT_VERSION)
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


def nanite_off(mesh):
    settings = mesh.get_editor_property("nanite_settings")
    if settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", settings)


def shared_materials():
    """The names and pictures of the surfaces that many models use."""
    return read_materials(os.path.join(ROOT, "materials.glb"))


def file_hash(*names):
    text = hashlib.sha1(VERSION.encode())
    for name in names:
        with open(os.path.join(ROOT, name + ".glb"), "rb") as file:
            text.update(file.read())
    return text.hexdigest()


def import_glb(name, folder):
    """Returns all assets of the file."""
    if Assets.does_directory_exist(folder):
        Assets.delete_directory(folder)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(ROOT, name + ".glb"))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    attempt("async_", lambda: task.set_editor_property("async_", False))
    Tools.import_asset_tasks([task])
    return [Assets.load_asset(p) for p in Assets.list_assets(folder, recursive=True, include_folder=False)]


def make_instance(name, folder, info, assets):
    """A material instance with the pictures that came with the same file."""
    path = f"{folder}/{name}"
    if Assets.does_asset_exist(path):
        instance = Assets.load_asset(path)  # Keep it, because finished meshes use it.
    else:
        instance = Tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    Lib.set_material_instance_parent(instance, parent_material("M_FeatureCut" if info["masked"] else "M_Feature", info["masked"]))
    textures = {str(a.get_name()): a for a in assets if isinstance(a, unreal.Texture2D)}
    for role in ("Color", "Normal", "ORM"):
        wanted = info[role]
        texture = textures.get(wanted) or next((t for n, t in textures.items() if wanted and wanted in n), None)
        if texture:
            fix_texture(texture, role)
            Lib.set_material_instance_texture_parameter_value(instance, role, texture)
        elif wanted:
            raise RuntimeError(f"the texture {wanted} was not found")
    Lib.update_material_instance(instance)
    Assets.save_loaded_asset(instance)
    return instance


def make_shared():
    """Imports materials.glb if it changed."""
    folder = f"{GAME}/Materials"
    mark = file_hash("materials")
    names = shared_materials()
    done = all(Assets.does_asset_exist(f"{folder}/MI_{name}") and str(Assets.get_metadata_tag(Assets.load_asset(f"{folder}/MI_{name}"), TAG)) == mark for name in names)
    if done:
        return
    assets = import_glb("materials", f"{folder}/Parts")
    for name, info in names.items():
        instance = make_instance(f"MI_{name}", folder, info, assets)
        Assets.set_metadata_tag(instance, TAG, mark)
        Assets.save_loaded_asset(instance)


def set_materials(mesh, name, file, assets, own):
    """own: material name -> instance, for all detail levels of one model."""
    described = read_materials(os.path.join(ROOT, file + ".glb"))
    shared = shared_materials()
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        if slot_name not in described and index < len(described):
            slot_name = list(described)[index]
        if slot_name in shared:
            material = Assets.load_asset(f"{GAME}/Materials/MI_{slot_name}")
        else:
            if slot_name not in own:
                own[slot_name] = make_instance(f"MI_{slot_name}", f"{GAME}/Parts/{name}", described[slot_name], assets)
            material = own[slot_name]
        mesh.set_material(index, material)


def import_one(name, info):
    """Returns True if the model was imported, False if it did not change."""
    files = [name] + [name + end for end in ("_lod1", "_lod2", "_far") if os.path.exists(os.path.join(ROOT, name + end + ".glb"))]
    target = f"{GAME}/{name}"
    mark = file_hash(*files) + "-".join(str(size) for size in info["screens"])
    if Assets.does_asset_exist(target):
        if str(Assets.get_metadata_tag(Assets.load_asset(target), TAG)) == mark:
            return False
        Assets.delete_asset(target)
    own, meshes = {}, []
    if Assets.does_directory_exist(f"{GAME}/Parts/{name}"):
        Assets.delete_directory(f"{GAME}/Parts/{name}")
    for level, file in enumerate(files):
        assets = import_glb(file, f"{GAME}/Parts/{name}/Level{level}")
        mesh = next((a for a in assets if isinstance(a, unreal.StaticMesh)), None)
        if not mesh:
            raise RuntimeError(f"the import of {file} made no mesh")
        attempt(f"{name}: Nanite", lambda: nanite_off(mesh))
        set_materials(mesh, name, file, assets, own)
        Assets.save_loaded_asset(mesh)
        meshes.append(mesh)
    if len(meshes) - 1 != len(info["screens"]):
        raise RuntimeError("features.json does not fit the files")
    for level, size in enumerate(info["screens"], 1):
        # Source/SnowboardSupercross/ArtImport.cpp: the engine's own call has no instance in a commandlet.
        if not unreal.ArtImport.set_far_mesh(meshes[0], meshes[level], size, level):
            raise RuntimeError("a detail level was not added. Search the log for ART IMPORT")
    if not Assets.rename_loaded_asset(meshes[0], target):
        raise RuntimeError("the mesh could not be moved")
    mesh = Assets.load_asset(target)
    Assets.set_metadata_tag(mesh, TAG, mark)  # Last: without the mark, the next run tries again.
    Assets.save_loaded_asset(mesh)
    return True


def main():
    with open(os.path.join(ROOT, "features.json"), encoding="utf-8") as file:
        models = json.load(file)
    unreal.AssetRegistryHelpers.get_asset_registry().search_all_assets(True)
    for name, masked in (("M_Feature", False), ("M_FeatureCut", True)):
        parent_material(name, masked)
    make_shared()
    done, failed = 0, []
    with unreal.ScopedSlowTask(len(models), "Importing features") as progress:
        for name, info in models.items():
            progress.enter_progress_frame(1, name)
            try:
                done += import_one(name, info)
            except Exception as error:
                failed.append(name)
                unreal.log_error(f"Features: {name}: {error}")
    unreal.log(f"Features: {done} imported, {len(models) - done - len(failed)} unchanged, failed: {failed or 'none'}")
    if failed:
        raise RuntimeError(f"{len(failed)} models failed: {' '.join(failed)}")


main()
