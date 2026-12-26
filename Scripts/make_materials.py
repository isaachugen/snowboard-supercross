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


ROCK_TINT = (0.76, 0.74, 0.76)  # x the mean of rock_color.jpg = 0.17, 0.155, 0.155.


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


def add(material, a, b, x, y, a_output="", b_output=""):
    made = node(material, unreal.MaterialExpressionAdd, x, y)
    link(a, made, "A", a_output)
    link(b, made, "B", b_output)
    return made


def limited(material, source, gain, shift, x, y, output=""):
    """source * gain + shift, kept between 0 and 1."""
    made = node(material, unreal.MaterialExpressionAdd, x + 150, y, const_b=shift)
    link(scaled(material, source, gain, x, y, output), made, "A")
    clamp = node(material, unreal.MaterialExpressionSaturate, x + 300, y)
    link(made, clamp, "")
    return clamp


def mix(material, a, b, part, x, y, a_output="", b_output="", part_output=""):
    made = node(material, unreal.MaterialExpressionLinearInterpolate, x, y)
    link(a, made, "A", a_output)
    link(b, made, "B", b_output)
    link(part, made, "Alpha", part_output)
    return made


def tint(material, r, g, b, x, y):
    return node(material, unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(r, g, b, 1.0))


def pick(material, source, axes, x, y):
    """Some of the numbers of a vector: "x", "xy", "yz" and so on."""
    made = node(material, unreal.MaterialExpressionComponentMask, x, y, r="x" in axes, g="y" in axes, b="z" in axes, a=False)
    link(source, made, "")
    return made


def need(*names):
    missing = [n for n in names if not Textures.get(n)]
    if missing:
        raise RuntimeError(f"missing textures: {missing}")


def flatter_normal(material, normal, amount, x, y):
    """0 = the full texture, 1 = flat."""
    flat = tint(material, 0.0, 0.0, 1.0, x - 250, y + 120)
    made = node(material, unreal.MaterialExpressionLinearInterpolate, x, y, const_alpha=amount)
    link(normal, made, "A")
    link(flat, made, "B")
    out(made, Prop.MP_NORMAL)


def two_walls(material, texture, size, x, y, kind):
    """A picture on steep surfaces, from the X or the Y direction. Size in centimetres."""
    world = node(material, unreal.MaterialExpressionWorldPosition, x, y)
    small = scaled(material, world, 1.0 / size, x + 150, y)
    from_x = sample(material, texture, pick(material, small, "yz", x + 300, y), x + 450, y, kind)
    from_y = sample(material, texture, pick(material, small, "xz", x + 300, y + 250), x + 450, y + 250, kind)
    normal = node(material, unreal.MaterialExpressionVertexNormalWS, x, y + 500)
    side = node(material, unreal.MaterialExpressionAbs, x + 300, y + 500)
    link(pick(material, normal, "x", x + 150, y + 500), side, "")
    return mix(material, from_y, from_x, limited(material, side, 5.0, -2.9, x + 450, y + 500), x + 900, y, "RGB", "RGB")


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
    """White snow with grain, wind ripples and sparkle. The vertex colour gives the course tint and the pressed tracks.
    The vertex ALPHA is the amount of rock: 0 = snow, 1 = rock (CourseMesh.h writes it)."""
    need("snow_pack", "snow_ripple", "snow_normal", "rock_color")
    material.set_editor_property("tangent_space_normal", False)  # The snow meshes have no tangents.
    # The snow meshes have no UVs, so the position in the world is the UV.
    world = node(material, unreal.MaterialExpressionWorldPosition, -2600, 0)
    flat = pick(material, world, "xy", -2400, 0)
    near_uv = scaled(material, flat, 1.0 / 250.0, -2200, 0)
    linear, normals = Sampler.SAMPLERTYPE_LINEAR_COLOR, Sampler.SAMPLERTYPE_NORMAL
    near = sample(material, Textures["snow_pack"], near_uv, -1900, 0, linear)
    far = sample(material, Textures["snow_pack"], scaled(material, flat, 1.0 / 1730.0, -2200, 250), -1900, 250, linear)
    ripple = sample(material, Textures["snow_ripple"], scaled(material, flat, 1.0 / 500.0, -2200, 500), -1900, 500, normals)
    fine = sample(material, Textures["snow_normal"], scaled(material, flat, 1.0 / 170.0, -2200, 750), -1900, 750, normals)

    # Colour: the light parts are pure white x tint, the dark parts are a little blue. Middle grey of the picture is 0.5.
    grain_part = limited(material, multiply(material, near, far, -1600, 100, "R", "R"), 4.0, -0.5, -1450, 100)
    white = mix(material, tint(material, 0.80, 0.87, 0.97, -1300, 250), tint(material, 1.08, 1.08, 1.08, -1300, 400), grain_part, -1000, 200)
    course = node(material, unreal.MaterialExpressionVertexColor, -1300, -200)
    snow = multiply(material, course, white, -800, 0)

    # Rock. A missing link gives 0, which is snow. The rock picture makes the edge irregular.
    stone = two_walls(material, Textures["rock_color"], 900.0, -2600, 1300, Sampler.SAMPLERTYPE_COLOR)
    amount = node(material, unreal.MaterialExpressionMultiply, -1300, 1000, const_a=0.0, const_b=1.0)
    link(course, amount, "A", "A")
    height = pick(material, stone, "x", -1500, 1150)
    # amount * (2 + 4 * picture) - 1: exactly no rock at 0, and all rock at 1.
    push = node(material, unreal.MaterialExpressionAdd, -1200, 1150, const_b=2.0)
    link(scaled(material, height, 4.0, -1350, 1150), push, "A")
    rocky = limited(material, multiply(material, amount, push, -1050, 1000), 1.4, -0.7, -900, 1000)
    dark = multiply(material, stone, tint(material, ROCK_TINT[0], ROCK_TINT[1], ROCK_TINT[2], -1100, 1500), -900, 1300)
    out(mix(material, snow, dark, rocky, -300, 0), Prop.MP_BASE_COLOR)

    # Small slopes from both normal pictures, added to the normal of the mesh.
    slopes = add(material, scaled(material, ripple, 1.0, -1600, 500), scaled(material, fine, 0.45, -1600, 700), -1400, 550)
    level = node(material, unreal.MaterialExpressionAppendVector, -1100, 550)
    link(pick(material, slopes, "xy", -1250, 550), level, "A")
    link(node(material, unreal.MaterialExpressionConstant, -1250, 680, r=0.0), level, "B")
    summed = add(material, node(material, unreal.MaterialExpressionVertexNormalWS, -1100, 750), level, -900, 600)
    unit = node(material, unreal.MaterialExpressionNormalize, -700, 600)
    link(summed, unit, "")
    out(unit, Prop.MP_NORMAL)

    rough = between(material, 0.50, 0.85, near, -700, 800, "G")
    out(mix(material, rough, node(material, unreal.MaterialExpressionConstant, -700, 950, r=0.88), rocky, -300, 800), Prop.MP_ROUGHNESS)
    constant(material, 0.35, Prop.MP_SPECULAR, 1000)

    # Sparkle: single grains that light up and go out when the camera moves. Far away the picture gets soft, so they go.
    camera = pick(material, node(material, unreal.MaterialExpressionCameraVectorWS, -2600, 2100), "xy", -2400, 2100)
    moved = add(material, scaled(material, flat, 1.0 / 610.0, -2200, 2000), scaled(material, camera, 0.8, -2200, 2150), -2000, 2050)
    window = sample(material, Textures["snow_pack"], moved, -1800, 2050, linear)
    glint = multiply(material, near, limited(material, window, 9.0, -4.6, -1500, 2050, "R"), -1000, 2000, "B")
    snowy = node(material, unreal.MaterialExpressionOneMinus, -900, 2200)
    link(rocky, snowy, "")
    out(scaled(material, multiply(material, glint, snowy, -700, 2050), 1.6, -500, 2050), Prop.MP_EMISSIVE_COLOR)


def snow_plain(material):
    color = node(material, unreal.MaterialExpressionVertexColor, -800, 0)
    out(multiply(material, color, grain(material, 0.12, 0.86, 1.0, 200), -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.72, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.35, Prop.MP_SPECULAR, 400)


def ice_with_textures(material):
    """Dark blue inside, a pale rim, white cracks. For the ice walls and the spires."""
    need("ice_mask")
    mask = two_walls(material, Textures["ice_mask"], 260.0, -2600, 0, Sampler.SAMPLERTYPE_LINEAR_COLOR)
    rim = node(material, unreal.MaterialExpressionFresnel, -1500, 400, exponent=2.5, base_reflect_fraction=0.03)
    pale = add(material, scaled(material, rim, 0.8, -1300, 400), scaled(material, pick(material, mask, "x", -1450, 0), 0.55, -1300, 0), -1100, 200)
    pale = limited(material, add(material, pale, scaled(material, pick(material, mask, "y", -1450, 150), 0.22, -1300, 150), -950, 200), 1.0, 0.0, -800, 200)
    color = mix(material, tint(material, 0.050, 0.170, 0.270, -800, -200), tint(material, 0.66, 0.82, 0.90, -800, -50), pale, -400, 0)
    shade = node(material, unreal.MaterialExpressionVertexColor, -400, -250)  # White on the walls.
    out(multiply(material, color, shade, -200, 0), Prop.MP_BASE_COLOR)
    # Light goes into the ice. Vertex alpha is the thickness: 1 = thick (also for a mesh without colours), 0 = thin.
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)
    glow = mix(material, tint(material, 0.45, 0.85, 0.95, -800, 900), tint(material, 0.02, 0.16, 0.36, -800, 1050), shade, -400, 900, part_output="A")
    out(glow, Prop.MP_SUBSURFACE_COLOR)
    out(between(material, 0.15, 0.85, shade, -400, 1100, "A"), Prop.MP_OPACITY)
    out(between(material, 0.05, 0.27, pick(material, mask, "y", -1450, 300), -400, 500), Prop.MP_ROUGHNESS)
    constant(material, 0.6, Prop.MP_SPECULAR, 650)


def ice_plain(material):
    color = tint(material, 0.12, 0.34, 0.50, -800, 0)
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


def cloth(material):
    """Color x vertex colour, with small folds. Parent of the clothes."""
    need("cloth_normal")
    model(material)
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -1100, 500)
    flatter_normal(material, sample(material, Textures["cloth_normal"], uv, -900, 500, Sampler.SAMPLERTYPE_NORMAL), 0.45, -400, 500)
    constant(material, 0.25, Prop.MP_SPECULAR, 800)


def rock_with_textures(material):
    """For models with UVs in metres. Snow lies where the surface looks up."""
    need("rock_color", "rock_normal", "rock_rough")
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 0, u_tiling=0.30, v_tiling=0.30)
    color = sample(material, Textures["rock_color"], uv, -1200, 0, Sampler.SAMPLERTYPE_COLOR)
    shade = node(material, unreal.MaterialExpressionVertexColor, -1200, -250)
    stone = multiply(material, color, shade, -800, 0, "RGB")
    up = pick(material, node(material, unreal.MaterialExpressionVertexNormalWS, -1200, 900), "z", -1050, 900)
    # 7 * (up - 1.1 * picture - 0.36)
    snow = limited(material, add(material, up, scaled(material, color, -1.1, -1050, 1000, "R"), -900, 900), 7.0, -2.52, -750, 900)
    out(mix(material, stone, tint(material, 0.80, 0.85, 0.92, -600, 150), snow, -300, 0), Prop.MP_BASE_COLOR)
    normal = sample(material, Textures["rock_normal"], uv, -1200, 300, Sampler.SAMPLERTYPE_NORMAL)
    flatter_normal(material, normal, 0.15, -500, 300)
    out(sample(material, Textures["rock_rough"], uv, -1200, 600, Sampler.SAMPLERTYPE_LINEAR_COLOR), Prop.MP_ROUGHNESS, "R")


def leaves(name):
    """A build function for tree pictures with a mask."""
    def tree_cards(material):
        need(name + "_color", name + "_mask")
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        material.set_editor_property("two_sided", True)
        material.set_editor_property("opacity_mask_clip_value", 0.33)
        uv = node(material, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
        color = sample(material, Textures[name + "_color"], uv, -900, 0, Sampler.SAMPLERTYPE_COLOR)
        shade = node(material, unreal.MaterialExpressionVertexColor, -900, -250)
        out(multiply(material, color, shade, -400, 0, "RGB"), Prop.MP_BASE_COLOR)
        out(sample(material, Textures[name + "_mask"], uv, -900, 300, Sampler.SAMPLERTYPE_LINEAR_COLOR), Prop.MP_OPACITY_MASK, "R")
        # The normals of the model point out of the tree. This keeps them on the back of a card too.
        sign = node(material, unreal.MaterialExpressionTwoSidedSign, -900, 600)
        out(multiply(material, tint(material, 0.0, 0.0, 1.0, -900, 700), sign, -400, 600), Prop.MP_NORMAL)
        constant(material, 0.85, Prop.MP_ROUGHNESS, 850)
        constant(material, 0.2, Prop.MP_SPECULAR, 950)
    return tree_cards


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
    # Kind of each file: c = colour, n = normal, d = numbers. snow_color and snow_rough are inside snow_pack.
    kinds = {"snow_pack": "d", "snow_ripple": "n", "snow_normal": "n", "rock_color": "c", "rock_normal": "n", "rock_rough": "d",
             "ice_mask": "d", "cloth_normal": "n", "tree_color": "c", "tree_mask": "d", "far_color": "c", "far_mask": "d"}
    for name, kind in kinds.items():
        try:
            import_file(os.path.join(ART, "textures", name + ".jpg"), TEXTURES, name)
            texture = unreal.load_asset(f"{TEXTURES}/{name}")
            if not isinstance(texture, unreal.Texture2D):
                raise RuntimeError("no texture was made")
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "n"
                                        else unreal.TextureCompressionSettings.TC_DEFAULT)
            texture.set_editor_property("srgb", kind == "c")
            texture.set_editor_property("flip_green_channel", False)  # The files already use the DirectX direction.
            Assets.save_asset(f"{TEXTURES}/{name}")
            Textures[name] = texture
        except Exception as error:
            warn(f"texture {name} failed: {error}")


CLOTH = ("Jacket", "Panel", "Trousers", "Tube")


def model_materials(info):
    parent = make("M_Model", model)
    fabric = make("M_Cloth", cloth, model)
    # These slots have a material of their own. The plain colour is only for a missing texture.
    own = {"Rock": ("M_Rock", rock_with_textures, ("rock_color", "rock_normal", "rock_rough")),
           "Ice": ("M_Ice", None, ("ice_mask",)),
           "Branch": ("M_Tree", leaves("tree"), ("tree_color", "tree_mask")),
           "FarTree": ("M_FarTree", leaves("far"), ("far_color", "far_mask"))}
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    made = {}
    for slot, look in info["materials"].items():
        try:
            if slot in own and all(Textures.get(n) for n in own[slot][2]):
                name, build, _ = own[slot]
                made[slot] = make(name, build, model) if build else unreal.load_asset(f"{FOLDER}/{name}")
                continue
            path = f"{FOLDER}/MI_{slot}"
            if Assets.does_asset_exist(path):
                made[slot] = unreal.load_asset(path)
                continue
            instance = tools.create_asset(f"MI_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            Lib.set_material_instance_parent(instance, fabric if slot in CLOTH else parent)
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


# Part of the screen height where each detail level starts. A tree of 10 m: level 1 from about 30 m, level 2 from about 110 m.
SCREEN_SIZES = [1.0, 0.20, 0.055]


def join_levels(name, info):
    """Puts SM_name_lod1 and _lod2 into SM_name. If this fails, the full model shows at each distance."""
    levels = [f"{name}_lod{k}" for k in (1, 2) if f"{name}_lod{k}" in info["models"]]
    if not levels:
        return
    tool = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    mesh = unreal.load_asset(f"{FOLDER}/SM_{name}")
    if mesh.get_num_lods() > len(levels):
        return
    for index, level in enumerate(levels, 1):
        source = unreal.load_asset(f"{FOLDER}/SM_{level}")
        if not source or tool.set_lod_from_static_mesh(mesh, index, source, 0, True) != index:
            raise RuntimeError(f"level {index} was not added")
    # The name of this call is not the same in all versions. Without it, the engine selects the distances.
    done = False
    for call in ("set_lod_screen_sizes", "set_lods_screen_sizes"):
        if hasattr(tool, call):
            try:
                getattr(tool, call)(mesh, SCREEN_SIZES[:len(levels) + 1])
                done = True
                break
            except Exception as error:
                warn(f"{name}: {call} did not work: {error}")
    if not done:
        warn(f"{name}: the engine selects the detail distances")
    Assets.save_asset(f"{FOLDER}/SM_{name}", only_if_is_dirty=False)
    say(f"{name} has {mesh.get_num_lods()} detail levels")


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
    for name in info["models"]:
        try:
            if "_lod" not in name:
                join_levels(name, info)
        except Exception as error:
            warn(f"model {name} has no detail levels: {error}")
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
make("M_Ice", ice_with_textures, ice_plain)
try:
    import_models()
except Exception as failure:
    warn(f"models failed: {failure}")
