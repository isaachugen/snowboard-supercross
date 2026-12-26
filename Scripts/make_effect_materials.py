"""Makes the materials for snow spray, light and speed lines. Runs in the Unreal editor, after make_materials.py.

They get colour and opacity from the vertices. All are unlit, but M_FxSnow gets the light of the snow below it. SnowEffects.cpp skips an effect when its material
is missing. Tests/EffectsPreview.cpp has the same formulas, to draw test pictures without Unreal.
"""
import unreal

FX_FOLDER = "/Game/Generated"
FxLib = unreal.MaterialEditingLibrary
FX_SNOW_GAIN = 0.85  # Light of the snow clouds in an ice tunnel, where SnowFx.h calculates it. Tools/preview reads it.


def fx_node(material, kind, x, y, **values):
    node = FxLib.create_material_expression(material, kind, x, y)
    for name, value in values.items():
        node.set_editor_property(name, value)
    return node


def fx_link(source, target, pin="", output=""):
    # An empty name means the first output or the first input.
    if not FxLib.connect_material_expressions(source, output, target, pin):
        raise RuntimeError(f"No link from {source.get_name()} to {target.get_name()}.{pin}")


def fx_multiply(material, a, b, x, y, output_b=""):
    node = fx_node(material, unreal.MaterialExpressionMultiply, x, y)
    fx_link(a, node, "A")
    fx_link(b, node, "B", output_b)
    return node


def fx_channel(material, uv, first, x, y):
    node = fx_node(material, unreal.MaterialExpressionComponentMask, x, y, r=first, g=not first, b=False, a=False)
    fx_link(uv, node)
    return node


def fx_square(material, source, x, y):
    return fx_multiply(material, source, source, x, y)


def fx_round(material):
    """(1 - 4 d^2)^2: 1 in the middle, 0 at the edge of the sprite."""
    uv = fx_node(material, unreal.MaterialExpressionTextureCoordinate, -1700, 0)
    middle = fx_node(material, unreal.MaterialExpressionConstant2Vector, -1700, 120, r=0.5, g=0.5)
    off = fx_node(material, unreal.MaterialExpressionSubtract, -1500, 0)
    fx_link(uv, off, "A")
    fx_link(middle, off, "B")
    distance = fx_node(material, unreal.MaterialExpressionDotProduct, -1350, 0)
    fx_link(off, distance, "A")
    fx_link(off, distance, "B")
    wide = fx_node(material, unreal.MaterialExpressionMultiply, -1200, 0, const_b=4.0)
    fx_link(distance, wide, "A")
    inverse = fx_node(material, unreal.MaterialExpressionOneMinus, -1050, 0)
    fx_link(wide, inverse)
    clamp = fx_node(material, unreal.MaterialExpressionSaturate, -900, 0)
    fx_link(inverse, clamp)
    return fx_square(material, clamp, -750, 0)


def fx_cloud(material):
    """The round sprite with soft lumps. Each particle has its own rotation, so the lumps do not repeat."""
    uv = fx_node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 300, u_tiling=1.7, v_tiling=1.7)
    waves = []
    for index, first in enumerate((True, False)):
        wave = fx_node(material, unreal.MaterialExpressionSine, -1150, 300 + 120 * index, period=1.0)
        fx_link(fx_channel(material, uv, first, -1300, 300 + 120 * index), wave)
        waves.append(wave)
    lumps = fx_multiply(material, waves[0], waves[1], -1000, 340)
    part = fx_node(material, unreal.MaterialExpressionMultiply, -880, 340, const_b=0.28)
    fx_link(lumps, part, "A")
    add = fx_node(material, unreal.MaterialExpressionAdd, -760, 340, const_b=0.72)
    fx_link(part, add, "A")
    return fx_multiply(material, fx_round(material), add, -600, 100)


def fx_snow(material):
    """The picture of a small snow cloud. Each particle has its own rotation. Without the picture: fx_cloud."""
    picture = unreal.load_asset(f"{FX_FOLDER}/Textures/snow_puff") if unreal.EditorAssetLibrary.does_asset_exist(f"{FX_FOLDER}/Textures/snow_puff") else None
    if not picture:
        unreal.log_warning("M_FxSnow: the picture snow_puff is missing, so the snow clouds are simple")
        return fx_cloud(material)
    sample = fx_node(material, unreal.MaterialExpressionTextureSample, -900, 100, texture=picture,
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    return fx_channel(material, sample, True, -600, 100)


def fx_streak(material):
    """Soft across V. Thin at both ends of U. Ribbons keep U = 0.5, so they have no ends."""
    uv = fx_node(material, unreal.MaterialExpressionTextureCoordinate, -1700, 0)
    parts = []
    for index, first in enumerate((True, False)):
        y = 220 * index
        value = fx_channel(material, uv, first, -1500, y)
        inverse = fx_node(material, unreal.MaterialExpressionOneMinus, -1350, y + 80)
        fx_link(value, inverse)
        product = fx_multiply(material, value, inverse, -1200, y)
        wide = fx_node(material, unreal.MaterialExpressionMultiply, -1050, y, const_b=4.0)
        fx_link(product, wide, "A")
        clamp = fx_node(material, unreal.MaterialExpressionSaturate, -900, y)
        fx_link(wide, clamp)
        parts.append(clamp)
    return fx_multiply(material, parts[0], fx_square(material, parts[1], -750, 220), -600, 100)


def fx_light(material, light, color):
    """The light of the snow below the rider: its direction, the sun and its shadows. Then spray in the shade is as dark as
    the snow there. In an ice tunnel (Cave = 1) the vertices already have the light."""
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    material.set_editor_property("tangent_space_normal", False)
    up = fx_node(material, unreal.MaterialExpressionVectorParameter, -600, 400, parameter_name="GroundUp",
                 default_value=unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
    direction = fx_node(material, unreal.MaterialExpressionComponentMask, -400, 400, r=True, g=True, b=True, a=False)
    fx_link(up, direction)
    cave = fx_node(material, unreal.MaterialExpressionScalarParameter, -600, -450, parameter_name="Cave", default_value=0.0)
    outside = fx_node(material, unreal.MaterialExpressionOneMinus, -400, -450)
    fx_link(cave, outside)
    prop = unreal.MaterialProperty
    for source, target in ((fx_multiply(material, light, cave, -150, -200), prop.MP_EMISSIVE_COLOR),
                           (fx_multiply(material, color, outside, -150, -400), prop.MP_BASE_COLOR),
                           (direction, prop.MP_NORMAL),
                           (fx_node(material, unreal.MaterialExpressionConstant, -150, 500, r=0.0), prop.MP_SPECULAR),
                           (fx_node(material, unreal.MaterialExpressionConstant, -150, 600, r=1.0), prop.MP_ROUGHNESS)):
        if not FxLib.connect_material_property(source, "", target):
            raise RuntimeError(f"No link to {target}")


def fx_make(name, shape, gain, soft=True, lit=False):
    path = f"{FX_FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, FX_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    color = fx_node(material, unreal.MaterialExpressionVertexColor, -600, -300)
    power = fx_node(material, unreal.MaterialExpressionScalarParameter, -600, -120, parameter_name="Gain", default_value=gain)
    light = fx_multiply(material, color, power, -300, -200)
    if lit:
        fx_light(material, light, color)
    else:
        FxLib.connect_material_property(light, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    opacity = fx_multiply(material, shape(material), color, -400, 100, output_b="A")
    if soft:
        # The last 30 cm before a surface are soft, so that sprites do not cut the snow in a hard line.
        fade = fx_node(material, unreal.MaterialExpressionDepthFade, -200, 100, fade_distance_default=30.0)
        fx_link(opacity, fade)
        opacity = fade
    FxLib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)

    FxLib.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log(f"Made {path}")


# The shadow and the landing ring lie on the snow, so they must not become soft near it.
for fx_name, fx_shape, fx_gain, fx_soft in (("M_FxSnow", fx_snow, FX_SNOW_GAIN, True), ("M_FxGlow", fx_round, 2.0, True),
                                            ("M_FxStreak", fx_streak, 1.0, True), ("M_FxShadow", fx_round, 1.0, False)):
    try:
        fx_make(fx_name, fx_shape, fx_gain, fx_soft, fx_name == "M_FxSnow")
    except Exception as error:  # The game also works without these materials.
        unreal.log_warning(f"{fx_name} was not made: {error}")
        unreal.EditorAssetLibrary.delete_asset(f"{FX_FOLDER}/{fx_name}")
