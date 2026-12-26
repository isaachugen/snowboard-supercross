"""Makes the three materials of the skinned rider and imports their textures. One group of Scripts/in_unreal.py.

An error stops the script. import_rider.py uses the functions of this file too.

M_Rider      cloth, boots, gloves, goggles frame
M_RiderHair  hair cards, with holes from a mask
M_RiderLens  the lens of the goggles

The small ripples move the points in the material. The wave is the code between the two <ripple> marks in
ClothWind.h, so the game, the tests and Art/render_rider.py use the same formula. SnowRiderPawn.cpp sets:
  RipplePhase   from ClothWind::Sim::Phase (added up in C++, so a change of speed gives no jump)
  RippleSize    height in cm at full mask
  InflateSize   cm of air below the back of the jacket
The mesh has UV1 = (ripple amount, metres along the cloth) and UV2 = (metres across, inflate amount).
"""
import os

import unreal

RiderLib = unreal.MaterialEditingLibrary
RiderAssets = unreal.EditorAssetLibrary
RIDER_FOLDER = "/Game/Generated"
RIDER_TEXTURES = f"{RIDER_FOLDER}/Textures"
RIDER_ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def rm_node(material, kind, x, y, **values):
    made = RiderLib.create_material_expression(material, kind, x, y)
    for name, value in values.items():
        made.set_editor_property(name, value)
    return made


def rm_link(source, target, pin="", output=""):
    if not RiderLib.connect_material_expressions(source, output, target, pin):
        raise RuntimeError(f"no link from {source.get_name()}.{output} to {target.get_name()}.{pin}")


def rm_out(source, prop, output=""):
    if not RiderLib.connect_material_property(source, output, prop):
        raise RuntimeError(f"no link to {prop}")


def rm_picture(material, texture, x, y, kind, uv=None):
    made = rm_node(material, unreal.MaterialExpressionTextureSample, x, y, texture=texture, sampler_type=kind)
    if uv:
        rm_link(uv, made, "UVs")
    return made


def ripple_code():
    with open(os.path.join(RIDER_ROOT, "Source", "SnowboardSupercross", "ClothWind.h"), encoding="utf-8") as file:
        text = file.read()
    if text.count("// <ripple>") != 1 or text.count("// </ripple>") != 1:
        raise RuntimeError("ClothWind.h must have one pair of <ripple> marks")
    lines = text.split("// <ripple>")[1].split("// </ripple>")[0].strip().splitlines()
    return "\n".join(line.strip() for line in lines)


def rm_custom(material, code, inputs, kind, x, y):
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    made = rm_node(material, unreal.MaterialExpressionCustom, x, y, code=code, output_type=kind, inputs=pins)
    for name, (source, output) in inputs.items():
        rm_link(source, made, name, output)
    return made


def rm_wind(material):
    """Moves the points. Returns the change of the normal by the same wave."""
    marks = rm_node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 900, coordinate_index=1)
    air = rm_node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 1050, coordinate_index=2)
    phase = rm_node(material, unreal.MaterialExpressionScalarParameter, -1500, 1200, parameter_name="RipplePhase", default_value=0.0)
    size = rm_node(material, unreal.MaterialExpressionScalarParameter, -1500, 1300, parameter_name="RippleSize", default_value=0.0)
    inflate = rm_node(material, unreal.MaterialExpressionScalarParameter, -1500, 1400, parameter_name="InflateSize", default_value=0.0)
    start = "float S = Marks.y; float X = Air.x; float P = Phase;\n" + ripple_code() + "\n"
    pins = {"Marks": (marks, ""), "Air": (air, ""), "Phase": (phase, ""), "Size": (size, "")}
    out = unreal.CustomMaterialOutputType
    normal = rm_node(material, unreal.MaterialExpressionVertexNormalWS, -1500, 1500)
    move = rm_custom(material, start + "return Normal * (Height * Marks.x * Size + Air.y * Inflate);",
                     {**pins, "Inflate": (inflate, ""), "Normal": (normal, "")}, out.CMOT_FLOAT3, -1000, 1200)
    rm_out(move, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # V of the texture goes along the cloth, and green points down V. Size is in cm and the slope in metres.
    return rm_custom(material, start + "return float3(0, -SlopeS * Marks.x * Size * 0.01, 0);", pins, out.CMOT_FLOAT3, -1000, 900)


def rm_cloth(material, textures):
    kind = unreal.MaterialSamplerType
    material.set_editor_property("two_sided", True)   # The inside of the hem and the hood shows in jumps.
    rm_out(rm_picture(material, textures["rider_color"], -600, -300, kind.SAMPLERTYPE_COLOR), unreal.MaterialProperty.MP_BASE_COLOR, "RGB")
    rm_out(rm_picture(material, textures["rider_rough"], -600, -50, kind.SAMPLERTYPE_LINEAR_COLOR), unreal.MaterialProperty.MP_ROUGHNESS, "R")
    rm_out(rm_node(material, unreal.MaterialExpressionConstant, -600, 150, r=0.3), unreal.MaterialProperty.MP_SPECULAR)
    big = rm_picture(material, textures["rider_normal"], -1000, 300, kind.SAMPLERTYPE_NORMAL)
    # The texture sheet is 2 m wide and the weave repeats each 4 cm.
    close = rm_node(material, unreal.MaterialExpressionTextureCoordinate, -1300, 550, u_tiling=50.0, v_tiling=50.0)
    weave = rm_picture(material, textures["weave_normal"], -1000, 550, kind.SAMPLERTYPE_NORMAL, close)
    mixed = rm_custom(material, "return normalize(float3(Big.xy + 0.35 * Weave.xy + Waves.xy, Big.z));",
                      {"Big": (big, "RGB"), "Weave": (weave, "RGB"), "Waves": (rm_wind(material), "")}, unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 400)
    rm_out(mixed, unreal.MaterialProperty.MP_NORMAL)


def rm_hair(material, textures):
    kind = unreal.MaterialSamplerType
    material.set_editor_property("two_sided", True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("opacity_mask_clip_value", 0.36)
    rm_out(rm_picture(material, textures["hair_color"], -600, -300, kind.SAMPLERTYPE_COLOR), unreal.MaterialProperty.MP_BASE_COLOR, "RGB")
    rm_out(rm_picture(material, textures["hair_mask"], -600, 0, kind.SAMPLERTYPE_LINEAR_COLOR), unreal.MaterialProperty.MP_OPACITY_MASK, "R")
    rm_out(rm_node(material, unreal.MaterialExpressionConstant, -600, 250, r=0.6), unreal.MaterialProperty.MP_ROUGHNESS)
    rm_out(rm_node(material, unreal.MaterialExpressionConstant, -600, 320, r=0.25), unreal.MaterialProperty.MP_SPECULAR)
    rm_wind(material)


def rm_lens(material, textures):
    kind = unreal.MaterialSamplerType
    rm_out(rm_picture(material, textures["rider_color"], -600, -300, kind.SAMPLERTYPE_COLOR), unreal.MaterialProperty.MP_BASE_COLOR, "RGB")
    rm_out(rm_node(material, unreal.MaterialExpressionConstant, -600, 0, r=0.08), unreal.MaterialProperty.MP_ROUGHNESS)
    rm_out(rm_node(material, unreal.MaterialExpressionConstant, -600, 100, r=0.6), unreal.MaterialProperty.MP_METALLIC)


def rm_allow_skeletal(material):
    """Without this mark a skinned mesh shows the grey default material in a packaged game."""
    usage, errors = unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH, []
    for name in ("set_base_material_usage", "set_material_usage"):   # 5.9 has the first name.
        call = getattr(RiderLib, name, None)
        if call:
            try:
                call(material, usage)
                break
            except Exception as error:
                errors.append(f"{name}: {error}")
    check = getattr(RiderLib, "has_material_usage", None)
    if check and not check(material, usage):
        raise RuntimeError(f"{material.get_name()} is not allowed on a skinned mesh {errors}")


def import_rider_textures():
    """Imports all again: a changed picture goes into the asset that the materials already use."""
    normal, plain = unreal.TextureCompressionSettings.TC_NORMALMAP, unreal.TextureCompressionSettings.TC_DEFAULT
    made = {}
    for name, srgb, kind in (("rider_color", True, plain), ("rider_normal", False, normal), ("rider_rough", False, plain),
                             ("weave_normal", False, normal), ("hair_color", True, plain), ("hair_mask", False, plain)):
        path, task = f"{RIDER_TEXTURES}/{name}", unreal.AssetImportTask()
        for key, value in (("filename", os.path.join(RIDER_ROOT, "Art", "rider", name + ".jpg")), ("destination_path", RIDER_TEXTURES),
                           ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.load_asset(path)
        if not isinstance(texture, unreal.Texture2D):
            raise RuntimeError(f"no texture {name} was made")
        texture.set_editor_property("compression_settings", kind)
        texture.set_editor_property("srgb", srgb)
        texture.set_editor_property("flip_green_channel", False)   # The files already use the DirectX direction.
        RiderAssets.save_asset(path, only_if_is_dirty=False)
        made[name] = texture
    return made


def make_rider_materials(textures):
    """Returns slot name -> material. A material that exists stays."""
    made = {}
    for slot, build in (("Rider", rm_cloth), ("RiderHair", rm_hair), ("RiderLens", rm_lens)):
        path = f"{RIDER_FOLDER}/M_{slot}"
        if RiderAssets.does_asset_exist(path):
            made[slot] = unreal.load_asset(path)
            continue
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(f"M_{slot}", RIDER_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        try:
            build(material, textures)
            rm_allow_skeletal(material)
            RiderLib.recompile_material(material)
        except Exception:
            RiderAssets.delete_asset(path)   # So that the next run tries again.
            raise
        RiderAssets.save_asset(path)
        made[slot] = material
    return made


if __name__ == "__main__":
    make_rider_materials(import_rider_textures())
    unreal.log("SNOW ART: the materials of the rider are ready")
