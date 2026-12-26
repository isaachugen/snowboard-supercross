"""Makes the thin clouds and the sea of cloud for CourseSky.cpp. Runs in the Unreal editor, after make_materials.py.

M_ThinCloud: one sheet, no texture, no volume, two noise nodes on the pixels of the sky.
M_CloudSea: for the mesh of CourseMesh::MakeCloudSea in the valley. The vertices have the light, so it is not lit. CourseSky.cpp shows no clouds when the
material is missing. Tools/preview (look.py, scene.py) has the same formulas, to see them without Unreal.
"""
import unreal

SKY_PATH = "/Game/Generated"
SkyLib = unreal.MaterialEditingLibrary


def sky_node(material, kind, x, y, **values):
    made = SkyLib.create_material_expression(material, kind, x, y)
    for name, value in values.items():
        made.set_editor_property(name, value)
    return made


def sky_link(source, target, pin="", output=""):
    if not SkyLib.connect_material_expressions(source, output, target, pin):
        raise RuntimeError(f"No link from {source.get_name()} to {target.get_name()}.{pin}")


def sky_join(material, kind, a, b, x, y):
    made = sky_node(material, kind, x, y)
    sky_link(a, made, "A")
    sky_link(b, made, "B")
    return made


def sky_step(material, value, low, high, x, y):
    made = sky_node(material, unreal.MaterialExpressionSmoothStep, x, y, const_min=low, const_max=high)
    sky_link(value, made, "Value")
    return made


def sky_noise(material, world, stretch, levels, y):
    """stretch: size of one patch in metres, along and across the course, and up (default: the same at all heights)."""
    size = sky_node(material, unreal.MaterialExpressionConstant3Vector, -1500, y + 100,
                    constant=unreal.LinearColor(0.01 / stretch[0], 0.01 / stretch[1], 0.01 / stretch[2] if len(stretch) > 2 else 0.0, 1.0))
    place = sky_join(material, unreal.MaterialExpressionMultiply, world, size, -1300, y)
    made = sky_node(material, unreal.MaterialExpressionNoise, -1100, y, scale=1.0, levels=levels, output_min=0.0, output_max=1.0)
    try:
        made.set_editor_property("turbulence", False)  # Soft noise. The default has sharp lines.
    except Exception as error:
        unreal.log_warning(f"The clouds have sharp lines: {error}")
    sky_link(place, made, "World Position")  # The name in UE 5.9, confirmed on a Mac.
    return made


def thin_cloud(material):
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    multiply = unreal.MaterialExpressionMultiply
    world = sky_node(material, unreal.MaterialExpressionWorldPosition, -1700, 0)
    lines = sky_step(material, sky_noise(material, world, (5200, 1500), 4, 0), 0.40, 0.80, -850, 0)
    groups = sky_step(material, sky_noise(material, world, (15000, 11000), 1, 300), 0.35, 0.65, -850, 300)

    # Hides the far edge of the sheet: full at 12 km, nothing at 27 km.
    eye = sky_node(material, unreal.MaterialExpressionCameraPositionWS, -1300, 600)
    distance = sky_join(material, unreal.MaterialExpressionDistance, world, eye, -1100, 600)
    far = sky_node(material, unreal.MaterialExpressionOneMinus, -700, 600)
    sky_link(sky_step(material, distance, 1200000.0, 2700000.0, -850, 600), far)
    shape = sky_join(material, multiply, lines, groups, -600, 100)
    shape = sky_join(material, multiply, shape, far, -450, 200)
    thin = sky_node(material, multiply, -300, 200, const_b=0.55)
    sky_link(shape, thin, "A")
    if not SkyLib.connect_material_property(thin, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("The opacity was not connected")

    # Colour x (1 + 2.5 x glow near the sun). The camera vector goes from the cloud to the camera.
    camera = sky_node(material, unreal.MaterialExpressionCameraVectorWS, -1300, 900)
    sun = sky_node(material, unreal.MaterialExpressionVectorParameter, -1300, 1050, parameter_name="ToSun",
                   default_value=unreal.LinearColor(1.0, 0.0, 0.3, 0.0))
    facing = sky_join(material, unreal.MaterialExpressionDotProduct, camera, sun, -1100, 900)
    toward = sky_node(material, multiply, -950, 900, const_b=-1.0)
    sky_link(facing, toward, "A")
    limit = sky_node(material, unreal.MaterialExpressionSaturate, -800, 900)
    sky_link(toward, limit)
    power = sky_node(material, unreal.MaterialExpressionPower, -650, 900, const_exponent=12.0)
    sky_link(limit, power, "Base")
    strong = sky_node(material, multiply, -500, 900, const_b=2.5)
    sky_link(power, strong, "A")
    glow = sky_node(material, unreal.MaterialExpressionAdd, -350, 900, const_b=1.0)
    sky_link(strong, glow, "A")
    color = sky_node(material, unreal.MaterialExpressionVectorParameter, -500, 700, parameter_name="CloudColor",
                     default_value=unreal.LinearColor(0.45, 0.48, 0.54, 1.0))
    light = sky_join(material, multiply, color, glow, -200, 800)
    if not SkyLib.connect_material_property(light, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("The colour was not connected")


def cloud_sea(material):
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    add, multiply, clamp = unreal.MaterialExpressionAdd, unreal.MaterialExpressionMultiply, unreal.MaterialExpressionSaturate

    def changed(value, factor, shift, x, y, output=""):
        """value x factor + shift."""
        times = sky_node(material, multiply, x, y, const_b=factor)
        sky_link(value, times, "A", output)
        made = sky_node(material, add, x + 150, y, const_b=shift)
        sky_link(times, made, "A")
        return made

    vertex = sky_node(material, unreal.MaterialExpressionVertexColor, -1100, 400)  # Red = light, alpha = opacity.
    world = sky_node(material, unreal.MaterialExpressionWorldPosition, -1700, 0)
    puff = sky_noise(material, world, (95, 95, 95), 3, 0)

    light = sky_join(material, add, changed(vertex, 1.0, 0.0, -800, 300, "R"), changed(puff, 0.5, -0.25, -800, 0), -450, 100)
    bright = sky_node(material, clamp, -300, 100)
    sky_link(light, bright)
    lit = sky_node(material, unreal.MaterialExpressionVectorParameter, -450, -250, parameter_name="LitColor",
                   default_value=unreal.LinearColor(0.56, 0.49, 0.43, 1.0))
    shade = sky_node(material, unreal.MaterialExpressionVectorParameter, -450, -450, parameter_name="ShadeColor",
                     default_value=unreal.LinearColor(0.13, 0.16, 0.25, 1.0))
    color = sky_node(material, unreal.MaterialExpressionLinearInterpolate, -100, -200)
    sky_link(shade, color, "A")
    sky_link(lit, color, "B")
    sky_link(bright, color, "Alpha")
    if not SkyLib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("The colour was not connected")

    thick = sky_join(material, add, changed(vertex, 1.6, -0.15, -800, 600, "A"), changed(puff, 0.8, -0.4, -800, 800), -450, 600)
    cover = sky_node(material, clamp, -300, 600)
    sky_link(thick, cover)
    if not SkyLib.connect_material_property(cover, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("The opacity was not connected")


def make_sky(name, build):
    path = f"{SKY_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, SKY_PATH, unreal.Material, unreal.MaterialFactoryNew())
    try:
        build(material)
        SkyLib.recompile_material(material)
        if not unreal.EditorAssetLibrary.save_asset(path):
            raise RuntimeError("the asset was not saved")
        unreal.log(f"Made {path}")
    except Exception as error:
        # Without the asset, the game shows the sky without these clouds.
        unreal.EditorAssetLibrary.delete_asset(path)
        unreal.log_error(f"{name} was not made: {error}")
        raise  # The import must end with an error.


make_sky("M_ThinCloud", thin_cloud)
make_sky("M_CloudSea", cloud_sea)
