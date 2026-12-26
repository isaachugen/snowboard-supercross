"""Imports the race venue into /Game/Venue. Run it in the Unreal editor, after Art/make_venue.py made Art/venue:

    UnrealEditor-Cmd SnowboardSupercross.uproject -run=pythonscript -script=Scripts/import_venue.py -AllowCommandletRendering

It is safe to repeat: a model that did not change is not imported again.
Each .glb holds its pictures. Many models share the same pictures and materials, so this script takes the pictures out,
imports each one once, and makes the materials itself. The materials of the importer are not used: they would be made
again for each model, and they are not marked for instanced meshes.
The <name>_far model becomes detail level 1 of SM_<name>. Search the log for VENUE IMPORT.
"""
import hashlib
import json
import os
import struct

import unreal

FOLDER = "/Game/Venue"
WORK = FOLDER + "/Work"
ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SOURCE = os.path.join(ROOT, "Art", "venue")
TEMPORARY = os.path.join(ROOT, "Saved", "VenueImport")
FAR_SCREEN_SIZE = 0.14  # The far model replaces the full one when it is smaller than this part of the screen.
TAG = "VenueSource"

Assets = unreal.EditorAssetLibrary
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty
Sampler = unreal.MaterialSamplerType
Tools = unreal.AssetToolsHelpers.get_asset_tools()


def say(text):
    unreal.log(f"VENUE IMPORT: {text}")


def warn(text):
    unreal.log_warning(f"VENUE IMPORT: {text}")


with open(os.path.abspath(__file__) if "__file__" in globals() else os.path.join(ROOT, "Scripts", "import_venue.py"), "rb") as script:
    SCRIPT = script.read()


def stamp(*parts):
    """A short text that changes when a source file or this script changes."""
    total = hashlib.sha1(SCRIPT)
    for part in parts:
        total.update(part)
    return total.hexdigest()[:16]


def is_new(path, mark):
    """True if the asset is missing or was made from different files."""
    if not Assets.does_asset_exist(path):
        return True
    asset = unreal.load_asset(path)
    return not asset or str(Assets.get_metadata_tag(asset, TAG)) != mark


def keep(asset, path, mark):
    Assets.set_metadata_tag(asset, TAG, mark)
    if not Assets.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError(f"{path} was not saved")


# ---------------------------------------------------------------- Reading .glb files

def read_glb(path):
    with open(path, "rb") as file:
        data = file.read()
    size, kind = struct.unpack_from("<II", data, 12)
    if data[:4] != b"glTF" or kind != 0x4E4F534A:
        raise RuntimeError(f"{path} is not a .glb file")
    info = json.loads(data[20:20 + size])
    return data, info, data[20 + size + 8:]


def picture(info, blob, texture):
    """Returns (file name ending, bytes) of a glTF texture."""
    image = info["images"][info["textures"][texture["index"]]["source"]]
    view = info["bufferViews"][image["bufferView"]]
    start = view.get("byteOffset", 0)
    return ".png" if image["mimeType"] == "image/png" else ".jpg", blob[start:start + view["byteLength"]]


def read_materials(info, blob, found):
    """Adds the materials of one file to found. The names are the same in all files."""
    for entry in info.get("materials", []):
        if entry["name"] in found:
            continue
        base = entry.get("pbrMetallicRoughness", {})
        look = {"tint": base.get("baseColorFactor", [1, 1, 1, 1]), "roughness": base.get("roughnessFactor", 1.0),
                "metal": base.get("metallicFactor", 1.0), "masked": entry.get("alphaMode") == "MASK", "two_sided": entry.get("doubleSided", False),
                "light": 0.0, "color": None, "normal": None, "move": entry.get("extras", {}).get("move", "")}
        glow = entry.get("emissiveFactor", [0, 0, 0])
        if max(glow) > 0:
            look["light"] = entry.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0)
            if "emissiveTexture" not in entry:
                look["tint"] = glow + [1]
        if "baseColorTexture" in base:
            look["color"] = picture(info, blob, base["baseColorTexture"])
        if "normalTexture" in entry:
            look["normal"] = picture(info, blob, entry["normalTexture"])
        found[entry["name"]] = look


# ---------------------------------------------------------------- Import

def run_task(path, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("async_", False)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("options", options)
    Tools.import_asset_tasks([task])
    # The importer can use subfolders, so look in the folder and not only in the task.
    return [str(p).split(".")[0] for p in Assets.list_assets(folder, recursive=True, include_folder=False)]


Textures = {}


def import_texture(source, kind):
    """kind = color, mask or normal. The same picture is imported only one time."""
    ending, data = source
    short = hashlib.sha1(data).hexdigest()[:10]
    if short in Textures:
        return Textures[short]
    name = f"T_{kind}_{short}"
    path = f"{FOLDER}/Textures/{name}"
    mark = stamp(data)
    if is_new(path, mark):
        os.makedirs(TEMPORARY, exist_ok=True)
        file_path = os.path.join(TEMPORARY, name + ending)
        with open(file_path, "wb") as file:
            file.write(data)
        run_task(file_path, f"{FOLDER}/Textures", name)
        texture = unreal.load_asset(path)
        if not isinstance(texture, unreal.Texture2D):
            raise RuntimeError(f"no texture was made at {path}")
        normal = kind == "normal"
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_DEFAULT)
        texture.set_editor_property("srgb", not normal)
        texture.set_editor_property("flip_green_channel", normal)  # glTF: green is up. Unreal: green is down.
        if kind == "mask":
            # Without this, a net disappears at a distance.
            texture.set_editor_property("do_scale_mips_for_alpha_coverage", True)
            texture.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.5))
        keep(texture, path, mark)
    Textures[short] = unreal.load_asset(path)
    return Textures[short]


def node(material, kind, x, y, **values):
    made = Lib.create_material_expression(material, kind, x, y)
    if not made:
        raise RuntimeError(f"{kind} was not made")
    for name, value in values.items():
        made.set_editor_property(name, value)
    return made


def link(source, output, target, name):
    if not Lib.connect_material_expressions(source, output, target, name):
        raise RuntimeError(f"no connection to {name}")


def result(source, output, prop):
    if not Lib.connect_material_property(source, output, prop):
        raise RuntimeError(f"no connection to {prop}")


def allow_instances(material):
    """Unreal 5.9 can have a new name for this call. Without this setting, instanced meshes are grey."""
    usage = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
    for name in ("set_base_material_usage", "set_material_usage"):
        call = getattr(Lib, name, None)
        if call:
            try:
                call(material, usage)
                return
            except Exception as error:
                warn(f"{name} did not work: {error}")
    try:
        material.set_editor_property("used_with_instanced_static_meshes", True)
    except Exception as error:
        warn(f"instanced use was not set: {error}")


def add_movement(material, kind):
    """Wind for cloth, and a little life for people, on the graphics processor. If a step fails, the material stays still.

    The second UV set holds U = how far a point moves (0 to 1) and V = its delay. Custom data 0 = the delay of each object.
    """
    if kind not in ("cloth", "people"):
        return
    try:
        def made(cls, y, **values):
            return node(material, getattr(unreal, "MaterialExpression" + cls), -1400, 1400 + y, **values)

        def join(cls, a, b, y):
            """a and b are nodes or numbers."""
            values = {"const_" + side: float(v) for side, v in (("a", a), ("b", b)) if isinstance(v, (int, float))}
            out = made(cls, y, **values)
            for v, pin in ((a, "A"), (b, "B")):
                if not isinstance(v, (int, float)):
                    link(v, "", out, pin)
            return out

        def one(cls, source, y, **values):
            out = made(cls, y, **values)
            link(source, "", out, "")
            return out

        def direction(x, y, z):
            return made("Constant3Vector", 0, constant=unreal.LinearColor(x, y, z, 0))

        move = made("TextureCoordinate", 0, coordinate_index=1)
        far = one("ComponentMask", move, 100, r=True, g=False, b=False, a=False)
        delay = one("ComponentMask", move, 200, r=False, g=True, b=False, a=False)
        own = made("PerInstanceCustomData", 300, data_index=0, const_default_value=0.0)
        power = made("ScalarParameter", 400, parameter_name="Movement", default_value=1.0)
        # One turn of Sine is 1. A delay that grows along the cloth makes a wave that travels.
        phase = join("Subtract", own, delay, 500)
        turn = lambda speed, more: join("Add", join("Multiply", made("Time", 600), speed, 650), join("Multiply", phase, more, 700), 750)
        if kind == "cloth":
            wave = join("Add", one("Sine", turn(1.1, 1.0), 800), join("Multiply", one("Sine", turn(2.7, 2.3), 900), 0.35, 950), 1000)
            offset = join("Multiply", made("VertexNormalWS", 1100), join("Multiply", join("Multiply", wave, far, 1200), 9.0, 1250), 1300)
        else:
            # People move from side to side (along the course) and go up and down with their knees. The feet stay on the snow.
            side = join("Multiply", one("Sine", turn(0.55, 1.0), 800), join("Multiply", join("Multiply", far, far, 850), 11.0, 900), 950)
            up = join("Multiply", one("Abs", one("Sine", turn(0.62, 3.0), 1000), 1050), join("Multiply", far, 7.0, 1100), 1150)
            offset = join("Add", join("Multiply", direction(1, 0, 0), side, 1200), join("Multiply", direction(0, 0, 1), up, 1250), 1300)
        result(join("Multiply", offset, power, 1400), "", Prop.MP_WORLD_POSITION_OFFSET)
    except Exception as error:
        warn(f"{kind} does not move: {error}")


Parents = {}


def parent_material(look, color, normal):
    """One parent for each combination of pictures. Values: Color, Normal, Tint, Roughness, Metal, Light."""
    light = look["light"] > 0
    parts = [part for part, on in (("Color", color), ("Normal", normal), ("Masked", look["masked"]), ("TwoSided", look["two_sided"]), ("Light", light),
                                 (look["move"].title(), look["move"])) if on]
    name = "M_Venue" + ("".join(parts) or "Plain")
    if name in Parents:
        return Parents[name]
    path = f"{FOLDER}/Materials/{name}"
    mark = stamp()
    if is_new(path, mark):
        if Assets.does_asset_exist(path):
            material = unreal.load_asset(path)
            Lib.delete_all_material_expressions(material)
        else:
            material = Tools.create_asset(name, f"{FOLDER}/Materials", unreal.Material, unreal.MaterialFactoryNew())
        material.set_editor_property("two_sided", look["two_sided"])
        if look["masked"]:
            material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            material.set_editor_property("opacity_mask_clip_value", 0.4)
        tint = node(material, unreal.MaterialExpressionVectorParameter, -800, -200, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
        final, output = tint, ""
        if color:
            image = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -800, 100, parameter_name="Color", texture=color, sampler_type=Sampler.SAMPLERTYPE_COLOR)
            final = node(material, unreal.MaterialExpressionMultiply, -400, 0)
            link(image, "RGB", final, "A")
            link(tint, "", final, "B")
            if look["masked"]:
                result(image, "A", Prop.MP_OPACITY_MASK)
        result(final, output, Prop.MP_BASE_COLOR)
        if light:
            power = node(material, unreal.MaterialExpressionScalarParameter, -800, 500, parameter_name="Light", default_value=1.0)
            glow = node(material, unreal.MaterialExpressionMultiply, -300, 300)
            link(final, output, glow, "A")
            link(power, "", glow, "B")
            result(glow, "", Prop.MP_EMISSIVE_COLOR)
        if normal:
            bump = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -800, 700, parameter_name="Normal", texture=normal, sampler_type=Sampler.SAMPLERTYPE_NORMAL)
            result(bump, "RGB", Prop.MP_NORMAL)
        for word, prop, y in (("Roughness", Prop.MP_ROUGHNESS, 1000), ("Metal", Prop.MP_METALLIC, 1150)):
            result(node(material, unreal.MaterialExpressionScalarParameter, -400, y, parameter_name=word, default_value=0.5 if word == "Roughness" else 0.0), "", prop)
        add_movement(material, look["move"])
        allow_instances(material)
        Lib.recompile_material(material)
        keep(material, path, mark)
    Parents[name] = unreal.load_asset(path)
    return Parents[name]


def make_material(name, look):
    color = import_texture(look["color"], "mask" if look["masked"] else "color") if look["color"] else None
    normal = import_texture(look["normal"], "normal") if look["normal"] else None
    parent = parent_material(look, color, normal)
    path = f"{FOLDER}/Materials/MI_{name}"
    mark = stamp(repr([look[k] for k in ("tint", "roughness", "metal", "light")]).encode(), *(look[k][1] for k in ("color", "normal") if look[k]))
    if is_new(path, mark):
        made = unreal.load_asset(path) if Assets.does_asset_exist(path) else \
            Tools.create_asset(f"MI_{name}", f"{FOLDER}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        Lib.set_material_instance_parent(made, parent)
        Lib.set_material_instance_vector_parameter_value(made, "Tint", unreal.LinearColor(*look["tint"][:3], 1.0))
        Lib.set_material_instance_scalar_parameter_value(made, "Roughness", look["roughness"])
        Lib.set_material_instance_scalar_parameter_value(made, "Metal", look["metal"])
        if look["light"] > 0:
            Lib.set_material_instance_scalar_parameter_value(made, "Light", look["light"])
        if color:
            Lib.set_material_instance_texture_parameter_value(made, "Color", color)
        if normal:
            Lib.set_material_instance_texture_parameter_value(made, "Normal", normal)
        Lib.update_material_instance(made)
        keep(made, path, mark)
    return unreal.load_asset(path)


def combine_all(mesh):
    """One mesh for each file. The new setting has a list of choices; the old one was a yes or no."""
    try:
        mesh.set_editor_property("combine_static_meshes_behavior", unreal.InterchangeCombineStaticMeshesBehavior.ALL)
    except Exception:
        try:
            mesh.set_editor_property("combine_static_meshes", True)
        except Exception as error:
            warn(f"meshes are not combined: {error}")


def mesh_options():
    """Only the mesh: no materials, no pictures, no collision and no Nanite. Returns None if the settings have other names."""
    try:
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
        pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
        mesh = pipeline.get_editor_property("mesh_pipeline")
        for name, value in (("import_static_meshes", True), ("build_nanite", False), ("generate_lightmap_u_vs", False), ("collision", False)):
            try:
                mesh.set_editor_property(name, value)
            except Exception as error:
                warn(f"import setting {name}: {error}")
        combine_all(mesh)
        common = pipeline.get_editor_property("common_meshes_properties")
        common.set_editor_property("recompute_normals", False)
        common.set_editor_property("recompute_tangents", True)
        options = unreal.InterchangePipelineStackOverride()
        options.add_pipeline(pipeline)
        return options
    except Exception as error:
        warn(f"the import settings were not made, so the normal settings are used: {error}")
        return None


def check_size(mesh, want):
    """A wrong axis or unit shows here. The files must arrive as X = downhill, Y = right, in centimetres."""
    box = mesh.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    need = want["min"] + want["max"]
    limit = 1.0 + 0.02 * max(abs(v) for v in need)
    if any(abs(a - b) > limit for a, b in zip(got, need)):
        raise RuntimeError(f"wrong size or direction. Expected {need}, got {[round(v, 1) for v in got]}")


def slot_texts(entry):
    texts = []
    for field in ("material_slot_name", "imported_material_slot_name"):
        try:
            texts.append(str(entry.get_editor_property(field)).lower())
        except Exception:
            pass
    return texts


def import_mesh(name, want, materials):
    """Imports one .glb file into the work folder and gives it our materials."""
    folder = f"{WORK}/{name}"
    path = os.path.join(SOURCE, name + ".glb")
    found = run_task(path, folder, name, mesh_options())
    meshes = [p for p in found if isinstance(unreal.load_asset(p), unreal.StaticMesh)]
    if not meshes:  # Try again with the normal settings.
        found = run_task(path, folder, name)
        meshes = [p for p in found if isinstance(unreal.load_asset(p), unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"expected 1 static mesh, got {meshes} in {found}")
    mesh = unreal.load_asset(meshes[0])
    check_size(mesh, want)
    slots = list(mesh.get_editor_property("static_materials"))
    for index, entry in enumerate(slots):
        known = [m for text in slot_texts(entry) for m in want["slots"] if m.lower() == text]
        # Without a known name, use the order in the file.
        slot = known[0] if known else want["slots"][index] if len(slots) == len(want["slots"]) else None
        if slot in materials:
            mesh.set_material(index, materials[slot])
        else:
            warn(f"{name}: no material for slot {index} {slot_texts(entry)}")
    try:
        nanite = mesh.get_editor_property("nanite_settings")
        if nanite.get_editor_property("enabled"):
            nanite.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", nanite)
    except Exception as error:
        warn(f"{name}: Nanite was not turned off: {error}")
    return meshes[0], mesh


def set_far(near, far, screen_size, level=1):
    """Source/SnowboardSupercross/ArtImport.cpp: the engine's own call has no instance in a commandlet."""
    if not unreal.ArtImport.set_far_mesh(near, far, screen_size, level):
        raise RuntimeError(f"detail level {level} was not added. Search the log for ART IMPORT")


def add_far_version(name, mesh, want, materials):
    """The simple model becomes detail level 1."""
    _, simple = import_mesh(name + "_far", want, materials)
    set_far(mesh, simple, FAR_SCREEN_SIZE)


def import_model(name, want, materials):
    """Returns True if the model was imported again."""
    final = f"{FOLDER}/SM_{name}"
    data = []
    for part in [name] + ([name + "_far"] if "far" in want else []):
        with open(os.path.join(SOURCE, part + ".glb"), "rb") as file:
            data.append(file.read())
    mark = stamp(*data)
    if not is_new(final, mark):
        return False
    path, mesh = import_mesh(name, want, materials)
    problem = None
    if "far" in want:
        try:
            add_far_version(name, mesh, want["far"], materials)
        except Exception as error:
            problem = error
    if Assets.does_asset_exist(final) and not Assets.delete_asset(final):
        raise RuntimeError(f"the old {final} was not deleted")
    if not Assets.rename_asset(path, final):
        raise RuntimeError(f"{path} was not renamed")
    if problem:
        # Good for the game, but without the mark, so the next run tries again.
        Assets.save_asset(final, only_if_is_dirty=False)
        raise RuntimeError(f"only one detail level: {problem}")
    keep(unreal.load_asset(final), final, mark)
    return True


def clean():
    try:
        if Assets.does_directory_exist(WORK):
            Assets.delete_directory(WORK)
    except Exception as error:
        warn(f"{WORK} was not deleted: {error}")


def main():
    with open(os.path.join(SOURCE, "venue.json"), encoding="utf-8") as file:
        models = json.load(file)
    clean()
    looks = {}
    for name in models:
        try:
            _, info, blob = read_glb(os.path.join(SOURCE, name + ".glb"))
            read_materials(info, blob, looks)
        except Exception as error:
            warn(f"{name}.glb was not read: {error}")
    materials = {}
    for name, look in looks.items():
        try:
            materials[name] = make_material(name, look)
        except Exception as error:
            warn(f"material {name} failed: {error}")
    good = new = 0
    for name, want in models.items():
        try:
            new += import_model(name, want, materials)
            good += 1
        except Exception as error:
            warn(f"model {name} failed: {error}")
    clean()
    say(f"{good} of {len(models)} models are ready, {new} of them are new. {len(materials)} of {len(looks)} materials are ready.")
    if good < len(models) or len(materials) < len(looks):
        raise RuntimeError(f"{len(models) - good} models and {len(looks) - len(materials)} materials failed. Search the log for VENUE IMPORT")


main()
