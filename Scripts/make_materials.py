"""Makes the materials and imports the textures and models. Scripts/mac.sh runs this in the Unreal editor.

Each step can fail alone: the materials then use no textures, and the game uses simple shapes for a missing model.
Search the log for "SNOW ART" to see the result.
"""
import json
import os

import unreal

FOLDER = "/Game/Generated"
TEXTURES = f"{FOLDER}/Textures"
WORK = f"{FOLDER}/Import"
ART = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Art")
Assets = unreal.EditorAssetLibrary
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty
Sampler = unreal.MaterialSamplerType


def say(text):
    unreal.log(f"SNOW ART: {text}")


def warn(text):
    # Not log_error, because the commandlet can report a failure after an error.
    unreal.log_warning(f"SNOW ART: {text}")


# ---------------------------------------------------------------- Nodes

def node(material, kind, x, y, **values):
    made = Lib.create_material_expression(material, kind, x, y)
    for name, value in values.items():
        made.set_editor_property(name, value)
    return made


def link(source, target, pin, output=""):
    if not Lib.connect_material_expressions(source, output, target, pin):
        warn(f"A material pin was not connected: {pin}")


def out(source, prop, output=""):
    if not Lib.connect_material_property(source, output, prop):
        warn(f"A material output was not connected: {prop}")


def constant(material, value, prop, y):
    out(node(material, unreal.MaterialExpressionConstant, -300, y, r=value), prop)


def multiply(material, a, b, x, y, a_output="", b_output=""):
    made = node(material, unreal.MaterialExpressionMultiply, x, y)
    link(a, made, "A", a_output)
    link(b, made, "B", b_output)
    return made


def scaled(material, source, value, x, y, output=""):
    """source * value"""
    made = node(material, unreal.MaterialExpressionMultiply, x, y, const_b=value)
    link(source, made, "A", output)
    return made


def between(material, low, high, alpha, x, y, output=""):
    """A number between low and high."""
    made = node(material, unreal.MaterialExpressionLinearInterpolate, x, y, const_a=low, const_b=high)
    link(alpha, made, "Alpha", output)
    return made


def sample(material, texture, uv, x, y, kind):
    made = node(material, unreal.MaterialExpressionTextureSample, x, y, texture=texture, sampler_type=kind)
    link(uv, made, "UVs")
    return made


def flatter_normal(material, normal, amount, x, y):
    """0 = the full texture, 1 = flat."""
    flat = node(material, unreal.MaterialExpressionConstant3Vector, x - 250, y + 120, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    mix = node(material, unreal.MaterialExpressionLinearInterpolate, x, y, const_alpha=amount)
    link(normal, mix, "A")
    link(flat, mix, "B")
    out(mix, Prop.MP_NORMAL)


def grain(material, scale, low, high, y):
    return node(material, unreal.MaterialExpressionNoise, -800, y, scale=scale, levels=3, output_min=low, output_max=high)


# ---------------------------------------------------------------- Materials

def allow_instances(material):
    """5.9 has a new name for this call. The exact Python form is not confirmed, so try the new one and then the old one."""
    usage = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
    for name in ("set_base_material_usage", "set_material_usage"):
        call = getattr(Lib, name, None)
        if not call:
            continue
        try:
            call(material, usage)
            return
        except Exception as error:
            warn(f"{name} did not work: {error}")
    try:
        material.set_editor_property("used_with_instanced_static_meshes", True)
    except Exception as error:
        warn(f"Instanced use was not set: {error}")


def make(name, *builds):
    """Tries each build in order. Returns the material, or None."""
    path = f"{FOLDER}/{name}"
    if Assets.does_asset_exist(path):
        return unreal.load_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    for build in builds:
        try:
            build(material)
            break
        except Exception as error:
            warn(f"{name}: {build.__name__} failed: {error}")
            Lib.delete_all_material_expressions(material)
    allow_instances(material)
    Lib.recompile_material(material)
    Assets.save_asset(path)
    say(f"made {path}")
    return material


def snow_with_textures(material):
    """The vertex colour gives the course tint and the pressed tracks. Four texture reads and no noise."""
    if not all(Textures.get(n) for n in ("snow_color", "snow_normal", "snow_rough")):
        raise RuntimeError("a snow texture is missing")
    # The snow meshes have no UVs, so the position in the world is the UV. The pack covers 3 m and 19 m.
    world = node(material, unreal.MaterialExpressionWorldPosition, -1900, 0)
    flat = node(material, unreal.MaterialExpressionComponentMask, -1700, 0, r=True, g=True, b=False, a=False)
    link(world, flat, "")
    near = scaled(material, flat, 1.0 / 300.0, -1500, 0)
    far = scaled(material, flat, 1.0 / 1930.0, -1500, 200)
    fine = sample(material, Textures["snow_color"], near, -1250, 0, Sampler.SAMPLERTYPE_COLOR)
    wide = sample(material, Textures["snow_color"], far, -1250, 250, Sampler.SAMPLERTYPE_COLOR)
    # The middle grey of the pictures is 0.80, which is 0.60 in linear colour. Low contrast hides the repeats.
    mixed = multiply(material, fine, wide, -950, 100, "R", "R")
    bright = between(material, 0.80, 1.12, mixed, -750, 100)
    color = node(material, unreal.MaterialExpressionVertexColor, -750, -150)
    out(multiply(material, color, bright, -450, 0), Prop.MP_BASE_COLOR)
    normal = sample(material, Textures["snow_normal"], near, -1250, 500, Sampler.SAMPLERTYPE_NORMAL)
    flatter_normal(material, normal, 0.35, -450, 500)
    rough = sample(material, Textures["snow_rough"], near, -1250, 800, Sampler.SAMPLERTYPE_LINEAR_COLOR)
    out(between(material, 0.52, 0.86, rough, -450, 800, "R"), Prop.MP_ROUGHNESS)
    constant(material, 0.35, Prop.MP_SPECULAR, 1000)


def snow_plain(material):
    color = node(material, unreal.MaterialExpressionVertexColor, -800, 0)
    out(multiply(material, color, grain(material, 0.12, 0.86, 1.0, 200), -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.72, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.35, Prop.MP_SPECULAR, 400)


def ice(material):
    color = node(material, unreal.MaterialExpressionConstant3Vector, -800, 0, constant=unreal.LinearColor(0.14, 0.42, 0.66, 1.0))
    out(multiply(material, color, grain(material, 0.015, 0.55, 1.5, 200), -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.12, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.9, Prop.MP_SPECULAR, 400)


def block(material):
    color = node(material, unreal.MaterialExpressionVectorParameter, -800, 0, parameter_name="Color")
    out(color, Prop.MP_BASE_COLOR)
    constant(material, 0.7, Prop.MP_ROUGHNESS, 300)


def model(material):
    """Parent of all plain model colours: Color x vertex colour. A mesh without vertex colour gives white."""
    color = node(material, unreal.MaterialExpressionVectorParameter, -800, 0, parameter_name="Color",
                 default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    shade = node(material, unreal.MaterialExpressionVertexColor, -800, 250)
    out(multiply(material, color, shade, -400, 0), Prop.MP_BASE_COLOR)
    out(node(material, unreal.MaterialExpressionScalarParameter, -400, 300, parameter_name="Roughness", default_value=0.6), Prop.MP_ROUGHNESS)


def rock_with_textures(material):
    """For models with UVs in metres."""
    if not all(Textures.get(n) for n in ("rock_color", "rock_normal", "rock_rough")):
        raise RuntimeError("a rock texture is missing")
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 0, u_tiling=0.30, v_tiling=0.30)
    color = sample(material, Textures["rock_color"], uv, -1200, 0, Sampler.SAMPLERTYPE_COLOR)
    shade = node(material, unreal.MaterialExpressionVertexColor, -1200, -250)
    out(multiply(material, color, shade, -500, 0, "RGB"), Prop.MP_BASE_COLOR)
    normal = sample(material, Textures["rock_normal"], uv, -1200, 300, Sampler.SAMPLERTYPE_NORMAL)
    flatter_normal(material, normal, 0.15, -500, 300)
    rough = sample(material, Textures["rock_rough"], uv, -1200, 600, Sampler.SAMPLERTYPE_LINEAR_COLOR)
    out(rough, Prop.MP_ROUGHNESS, "R")


# ---------------------------------------------------------------- Import

def import_file(path, folder, name):
    """Returns the asset paths that one file makes."""
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    # The importer can put assets in subfolders, so look in the folder and not only in the task.
    return [str(p).split(".")[0] for p in Assets.list_assets(folder, recursive=True, include_folder=False)]


def import_textures():
    kinds = {"color": (True, unreal.TextureCompressionSettings.TC_DEFAULT),
             "normal": (False, unreal.TextureCompressionSettings.TC_NORMALMAP),
             "rough": (False, unreal.TextureCompressionSettings.TC_DEFAULT)}
    for name in ("snow_color", "snow_normal", "snow_rough", "rock_color", "rock_normal", "rock_rough"):
        try:
            import_file(os.path.join(ART, "textures", name + ".jpg"), TEXTURES, name)
            texture = unreal.load_asset(f"{TEXTURES}/{name}")
            if not isinstance(texture, unreal.Texture2D):
                raise RuntimeError("no texture was made")
            srgb, compression = kinds[name.split("_")[1]]
            texture.set_editor_property("compression_settings", compression)
            texture.set_editor_property("srgb", srgb)
            texture.set_editor_property("flip_green_channel", False)  # The files already use the DirectX direction.
            Assets.save_asset(f"{TEXTURES}/{name}")
            Textures[name] = texture
        except Exception as error:
            warn(f"texture {name} failed: {error}")


def model_materials(info):
    parent = make("M_Model", model)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    made = {}
    for slot, look in info["materials"].items():
        try:
            if slot == "Rock" and all(Textures.get(n) for n in ("rock_color", "rock_normal", "rock_rough")):
                made[slot] = make("M_Rock", rock_with_textures, model)
                continue
            path = f"{FOLDER}/MI_{slot}"
            if Assets.does_asset_exist(path):
                made[slot] = unreal.load_asset(path)
                continue
            instance = tools.create_asset(f"MI_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            Lib.set_material_instance_parent(instance, parent)
            r, g, b = look["color"]
            Lib.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(r, g, b, 1.0))
            Lib.set_material_instance_scalar_parameter_value(instance, "Roughness", look["roughness"])
            Lib.update_material_instance(instance)
            Assets.save_asset(path)
            made[slot] = instance
        except Exception as error:
            warn(f"material {slot} failed: {error}")
    return made


def check_size(mesh, want):
    """The model must have the correct size and direction. A wrong axis or unit shows here."""
    box = mesh.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    need = want["min"] + want["max"]
    limit = 1.0 + 0.02 * max(abs(v) for v in need)
    if any(abs(a - b) > limit for a, b in zip(got, need)):
        raise RuntimeError(f"wrong size or direction. Expected {need}, got {[round(v, 1) for v in got]}")


def slot_names(entry):
    """All names that can show which colour a slot needs."""
    names = []
    for field in ("material_slot_name", "imported_material_slot_name", "material_interface"):
        try:
            value = entry.get_editor_property(field)
            names.append(str(value.get_name()) if field == "material_interface" and value else str(value))
        except Exception:
            pass
    return names


def import_model(name, want, materials):
    final = f"{FOLDER}/SM_{name}"
    if Assets.does_asset_exist(final):
        return
    folder = f"{WORK}/{name}"
    made = import_file(os.path.join(ART, "models", name + ".glb"), folder, name)
    meshes = [p for p in made if isinstance(unreal.load_asset(p), unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"expected 1 static mesh, got {meshes} in {made}")
    mesh = unreal.load_asset(meshes[0])
    check_size(mesh, want)
    entries = mesh.get_editor_property("static_materials")
    for index, entry in enumerate(entries):
        # First the slot name, then the order in the file.
        known = [slot for text in slot_names(entry) for slot in materials if text.lower() in (slot.lower(), f"mi_{slot}".lower(), f"m_{slot}".lower())]
        slot = known[0] if known else want["slots"][index] if len(entries) == len(want["slots"]) else None
        if slot in materials:
            mesh.set_material(index, materials[slot])
        else:
            warn(f"model {name}: no material for slot {index} {slot_names(entry)}")
    try:
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
    except Exception as error:
        warn(f"model {name}: Nanite was not turned off: {error}")
    if not Assets.rename_asset(meshes[0], final):
        raise RuntimeError(f"{meshes[0]} was not renamed")
    Assets.save_asset(final, only_if_is_dirty=False)


def import_models():
    with open(os.path.join(ART, "models", "models.json"), encoding="utf-8") as file:
        info = json.load(file)
    materials = model_materials(info)
    good = 0
    for name, want in info["models"].items():
        try:
            import_model(name, want, materials)
            good += 1
        except Exception as error:
            warn(f"model {name} failed: {error}")
    try:
        # Only the materials that the importer made are left here.
        if Assets.does_directory_exist(WORK):
            Assets.delete_directory(WORK)
    except Exception as error:
        warn(f"{WORK} was not deleted: {error}")
    say(f"{good} of {len(info['models'])} models are ready")


Textures = {}
try:
    import_textures()
except Exception as failure:
    warn(f"textures failed: {failure}")
make("M_Block", block)
make("M_Snow", snow_with_textures, snow_plain)
make("M_Ice", ice)
try:
    import_models()
except Exception as failure:
    warn(f"models failed: {failure}")

# Materials for snow, sparks and glow.
exec(open(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Scripts/make_effect_materials.py").read())
