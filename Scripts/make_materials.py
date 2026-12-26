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


def append(material, a, b, x, y):
    made = node(material, unreal.MaterialExpressionAppendVector, x, y)
    link(a, made, "A")
    link(b, made, "B")
    return made


class Walls:
    """Pictures on steep surfaces, from the X and the Y direction, without stretching. Up in the picture is up in the world.
    Surfaces that look up have snow or frost, so they need no third direction. Inside: moves the picture behind the
    surface by this distance in centimetres, along the view (parallax). Bent: for rock layers that wave, tilt and break.
    Single: a hard change between the two directions, so each picture needs one read and not two. The rock hides the edge.
    Normal: another direction of the surface than the one of the mesh. Tilt: the layers go down along X and Y."""

    def __init__(self, material, x, y, inside=0.0, bent=False, single=False, normal=None, tilt=None):
        self.material, self.x, self.y = material, x, y
        self.world = node(material, unreal.MaterialExpressionWorldPosition, x, y)
        if inside:
            view = node(material, unreal.MaterialExpressionCameraVectorWS, x, y + 150)
            self.world = add(material, self.world, scaled(material, view, -inside, x + 150, y + 150), x + 300, y)
        self.height = self.bent_height(x, y - 900) if bent else pick(material, self.world, "z", x + 300, y + 300)
        if tilt:
            lean = add(material, scaled(material, pick(material, self.world, "x", x, y - 1100), tilt[0], x + 150, y - 1100),
                       scaled(material, pick(material, self.world, "y", x, y - 1000), tilt[1], x + 150, y - 1000), x + 300, y - 1050)
            self.height = add(material, self.height, lean, x + 1650, y - 900)
        side = node(material, unreal.MaterialExpressionAbs, x + 300, y + 500)
        link(pick(material, normal or node(material, unreal.MaterialExpressionVertexNormalWS, x, y + 500), "x", x + 150, y + 500), side, "")
        self.single = single
        self.face = limited(material, side, *((300.0, -204.0) if single else (5.0, -2.9)), x + 450, y + 500)  # 1 = the surface looks along X.

    def bent_height(self, x, y):
        """Height + two long waves (17 m and 10 m, up to 20 degrees) + a jump of up to 14 m at each fault, about 90 m apart."""
        m = self.material

        def wave(value, dx, dy):
            made = node(m, unreal.MaterialExpressionSine, x + dx, y + dy, period=1.0)
            link(value, made, "")
            return made
        east, side, up = (pick(m, self.world, axis, x, y + 150 * k) for k, axis in enumerate("xyz"))
        first = wave(add(m, scaled(m, east, 1 / 52000, x + 150, y), scaled(m, wave(scaled(m, side, 1 / 37000, x + 150, y + 150), 300, 150), 0.3, x + 450, y + 150), x + 600, y), 750, 0)
        second = wave(scaled(m, side, 1 / 29000, x + 150, y + 300), 750, 300)
        block = add(m, scaled(m, east, 1 / 9000, x + 150, y + 450), scaled(m, side, 1 / 14000, x + 150, y + 550), x + 300, y + 450)
        block = add(m, block, scaled(m, wave(scaled(m, up, 1 / 20000, x + 300, y + 650), 450, 650), 0.2, x + 600, y + 650), x + 750, y + 450)
        whole = node(m, unreal.MaterialExpressionFloor, x + 900, y + 450)
        link(block, whole, "")
        jump = wave(scaled(m, whole, 0.37, x + 1000, y + 450), 1100, 450)
        return add(m, add(m, up, scaled(m, first, 1700.0, x + 900, y), x + 1050, y),
                   add(m, scaled(m, second, 1000.0, x + 900, y + 300), scaled(m, jump, 1400.0, x + 1250, y + 450), x + 1400, y + 300), x + 1500, y)

    def both(self, texture, size, kind, y, tall=None):
        """The picture for the X side and for the Y side. Tall: another size for the height."""
        m, made = self.material, []
        if self.single:
            across = mix(m, pick(m, self.world, "x", self.x + 450, y), pick(m, self.world, "y", self.x + 450, y + 100), self.face, self.x + 550, y)
            uv = append(m, scaled(m, across, 1.0 / size, self.x + 650, y), scaled(m, self.height, -1.0 / (tall or size), self.x + 650, y + 100), self.x + 780, y)
            return [sample(m, texture, uv, self.x + 900, y, kind)] * 2
        for axis, down in (("y", 0), ("x", 250)):
            u = scaled(m, pick(m, self.world, axis, self.x + 450, y + down), 1.0 / size, self.x + 600, y + down)
            v = scaled(m, self.height, -1.0 / (tall or size), self.x + 600, y + down + 100)
            made.append(sample(m, texture, append(m, u, v, self.x + 750, y + down), self.x + 900, y + down, kind))
        return made

    def color(self, texture, size, kind, y, tall=None):
        a, b = self.both(texture, size, kind, y, tall)
        if self.single:
            return a
        return mix(self.material, b, a, self.face, self.x + 1150, y, "RGB", "RGB")

    def slope(self, texture, size, y):
        """The normal picture as a change of the world normal."""
        m, x = self.material, self.x + 1150
        a, b = self.both(texture, size, Sampler.SAMPLERTYPE_NORMAL, y)
        other = node(m, unreal.MaterialExpressionOneMinus, x, y + 300)
        link(self.face, other, "")
        along_x = multiply(m, pick(m, b, "x", x, y + 200), other, x + 150, y + 200)
        along_y = multiply(m, pick(m, a, "x", x, y), self.face, x + 150, y)
        up = scaled(m, mix(m, pick(m, b, "y", x, y + 400), pick(m, a, "y", x, y + 500), self.face, x + 150, y + 400), -1.0, x + 300, y + 400)
        return append(m, append(m, along_x, along_y, x + 300, y + 100), up, x + 450, y + 200)


def bent_normal(material, slope, x, y):
    """Mesh normal + slope, for a material with world normals."""
    summed = add(material, node(material, unreal.MaterialExpressionVertexNormalWS, x, y + 150), slope, x + 200, y)
    unit = node(material, unreal.MaterialExpressionNormalize, x + 400, y)
    link(summed, unit, "")
    out(unit, Prop.MP_NORMAL)


def looks_up(material, gain, shift, x, y):
    """0 on a wall, 1 on a surface that looks up."""
    return limited(material, pick(material, node(material, unreal.MaterialExpressionVertexNormalWS, x, y), "z", x + 150, y), gain, shift, x + 300, y)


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


def stone_color(material, bright, gain, x, y):
    """Dark blue-grey. Bright: a number with the middle 1 / gain."""
    return multiply(material, scaled(material, bright, gain, x, y), tint(material, 0.104, 0.106, 0.120, x, y + 100), x + 150, y)


# How much snow stays on rock (vertex alpha 1). More COVER_SHIFT = more snow. Art/render_sheets.py has its own numbers for its older picture.
# Snow lies up to 45 degrees, only on ledges and in gullies at 55, and slides off above 65.
COVER_UP, COVER_GULLY, COVER_LEDGE, COVER_SHIFT = 8.0, 2.3, 2.2, -5.8
# From 900 m to 2.4 km the gullies of the picture go away, because the picture repeats each 60 m and that shows on a far wall.
COVER_FAR = 2.9
# Size of the rock layers beside the course in cm: the beds are 1 to 6 m thick. Ice hangs where the picture is higher than ICE_FROM.
ROCK_BESIDE, ICE_FROM = 6000.0, 2.85


# Snow lets light through. Unreal uses SNOW_THICK (opacity) for the glow toward the sun. Tools/preview reads these values.
SNOW_INSIDE, SNOW_THICK = (0.11, 0.18, 0.28), 0.68
# A flake is a mirror when its tilt is this close to the tilt between the eye and the sun. Larger = more sparkle.
FLAKE_CLOSE, FLAKE_TILT, FLAKE_ROUGH = 0.15, 3.2, 0.26
# Size of the flakes in cm, and where they fade in and out (from, to), in cm from the camera.
FLAKE_LAYERS = ((2.0, None, (700.0, 1500.0)), (6.0, (700.0, 1500.0), (3000.0, 7000.0)))


def snow_flakes(material, world, x, y):
    """Each small cell of the snow has one flake with a tilt of its own. Only a few have the correct tilt, and other ones when
    the camera moves. Returns the direction of the mirror and the amount (0 to 1). No picture, only numbers from a sine."""
    m = material

    def one(kind, source, dx, dy, **values):
        made = node(m, kind, x + dx, y + dy, **values)
        link(source, made, "")
        return made

    def size(source, dx, dy):
        dot = node(m, unreal.MaterialExpressionDotProduct, x + dx, y + dy)
        link(source, dot, "A")
        link(source, dot, "B")
        return one(unreal.MaterialExpressionSquareRoot, dot, dx + 120, dy)

    to_sun, _ = sun(m, x, y - 300)
    mirror = one(unreal.MaterialExpressionNormalize, add(m, to_sun, node(m, unreal.MaterialExpressionCameraVectorWS, x, y), x + 200, y - 200), 350, -200)
    up = node(m, unreal.MaterialExpressionMax, x + 650, y - 100, const_b=0.05)
    link(pick(m, mirror, "z", x + 500, y - 100), up, "A")
    tilt = node(m, unreal.MaterialExpressionDivide, x + 800, y - 200)
    link(pick(m, mirror, "xy", x + 500, y - 200), tilt, "A")
    link(up, tilt, "B")
    away = node(m, unreal.MaterialExpressionPixelDepth, x, y + 200)
    flat, total = pick(m, world, "xy", x, y + 400), None
    for row, (cell, near, far) in enumerate(FLAKE_LAYERS):
        dy = 500 + 700 * row
        # The pattern repeats after 256 cells, so that the numbers stay small and exact.
        place = scaled(m, one(unreal.MaterialExpressionFrac, scaled(m, flat, 1.0 / (256 * cell), x + 150, y + dy), 300, dy), 256.0, x + 450, y + dy)
        whole = one(unreal.MaterialExpressionFloor, place, 600, dy)
        parts = []
        for k, (a, b, c) in enumerate(((0.1271, 0.3117, 437.585), (0.2695, 0.1833, 621.231))):
            dot = node(m, unreal.MaterialExpressionDotProduct, x + 750, y + dy + 150 * k)
            link(whole, dot, "A")
            link(node(m, unreal.MaterialExpressionConstant2Vector, x + 600, y + dy + 150 * k + 80, r=a, g=b), dot, "B")
            wave = one(unreal.MaterialExpressionSine, dot, 900, dy + 150 * k, period=1.0)
            parts.append(one(unreal.MaterialExpressionFrac, scaled(m, wave, c, x + 1050, y + dy + 150 * k), 1200, dy + 150 * k))
        own = scaled(m, append(m, *parts, x + 1350, y + dy), FLAKE_TILT, x + 1500, y + dy)
        middle = node(m, unreal.MaterialExpressionConstant2Vector, x + 1500, y + dy + 100, r=FLAKE_TILT / 2, g=FLAKE_TILT / 2)
        miss = node(m, unreal.MaterialExpressionSubtract, x + 1650, y + dy)
        link(own, miss, "A")
        link(add(m, tilt, middle, x + 1600, y + dy + 150), miss, "B")
        right = limited(m, size(miss, 1800, dy), -2.0 / FLAKE_CLOSE, 2.0, x + 2050, y + dy)
        # A small round spot in the middle of the cell.
        off = node(m, unreal.MaterialExpressionSubtract, x + 750, y + dy + 350)
        link(one(unreal.MaterialExpressionFrac, place, 600, dy + 350), off, "A")
        link(node(m, unreal.MaterialExpressionConstant2Vector, x + 600, y + dy + 450, r=0.5, g=0.5), off, "B")
        spot = multiply(m, right, limited(m, size(off, 900, dy + 350), -4.0, 1.9, x + 1200, y + dy + 350), x + 2300, y + dy)
        spot = multiply(m, spot, limited(m, away, -1.0 / (far[1] - far[0]), far[1] / (far[1] - far[0]), x + 1200, y + dy + 500), x + 2450, y + dy)
        if near:
            spot = multiply(m, spot, limited(m, away, 1.0 / (near[1] - near[0]), -near[0] / (near[1] - near[0]), x + 1200, y + dy + 600), x + 2600, y + dy)
        total = add(m, total, spot, x + 2750, y + dy) if total else spot
    return mirror, total


def snow_with_textures(material):
    """White snow with grain, wind ripples and sparkle. The vertex colour gives the course tint and the pressed tracks.
    The vertex ALPHA is the amount of rock: 0 = snow, 1 = rock (CourseMesh.h writes it).
    This material covers most of the screen, so it reads only 7 pictures: 3 for snow and 4 for rock."""
    need("snow_pack", "snow_ripple", "cliff", "cliff_normal", "crag", "crag_normal")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)
    material.set_editor_property("tangent_space_normal", False)  # The snow meshes have no tangents.
    # The snow meshes have no UVs, so the position in the world is the UV.
    world = node(material, unreal.MaterialExpressionWorldPosition, -2600, 0)
    flat = pick(material, world, "xy", -2400, 0)
    near_uv = scaled(material, flat, 1.0 / 400.0, -2200, 0)
    linear, normals = Sampler.SAMPLERTYPE_LINEAR_COLOR, Sampler.SAMPLERTYPE_NORMAL
    near = sample(material, Textures["snow_pack"], near_uv, -1900, 0, linear)
    far = sample(material, Textures["snow_pack"], scaled(material, flat, 1.0 / 1730.0, -2200, 250), -1900, 250, linear)
    ripple = sample(material, Textures["snow_ripple"], near_uv, -1900, 500, normals)

    # Colour: the light parts are pure white x tint, the dark parts are a little blue. Middle grey of the picture is 0.5.
    grain_part = limited(material, multiply(material, near, far, -1600, 100, "R", "R"), 4.0, -0.5, -1450, 100)
    white = mix(material, tint(material, 0.73, 0.80, 0.91, -1300, 250), tint(material, 0.98, 0.98, 0.98, -1300, 400), grain_part, -1000, 200)
    course = node(material, unreal.MaterialExpressionVertexColor, -1300, -200)
    snow = multiply(material, course, white, -800, 0)

    # Fine cracks each 8 m, and layers with blocks and ledges each 60 m.
    walls = Walls(material, -3200, 1300, bent=True, single=True)
    linear_near = walls.color(Textures["cliff"], 800.0, linear, 1300)
    linear_far = walls.color(Textures["crag"], ROCK_BESIDE, linear, 1900)
    dark = stone_color(material, multiply(material, pick(material, linear_near, "x", -1900, 1300), pick(material, linear_far, "x", -1900, 1900), -1700, 1400), 4.0, -1500, 1400)
    # Ice from water that came out of the ledges.
    icy = add(material, scaled(material, pick(material, linear_far, "z", -1900, 3700), 2.0, -1700, 3700), scaled(material, pick(material, linear_far, "y", -1900, 3800), 1.6, -1700, 3800), -1550, 3700)
    icy = add(material, icy, scaled(material, linear_near, 0.7, -1700, 3950, output="R"), -1500, 3800)
    icy = limited(material, icy, 10.0, -10.0 * ICE_FROM, -1400, 3700)
    dark = mix(material, dark, mix(material, tint(material, 0.10, 0.24, 0.33, -1400, 3900), tint(material, 0.42, 0.60, 0.68, -1400, 4050), linear_near, -1200, 3900, part_output="R"),
               icy, -1000, 3700)
    # Snow everywhere, but not on steep faces: COVER_UP. The gullies and the ledges move the edge.
    cover = scaled(material, pick(material, node(material, unreal.MaterialExpressionVertexNormalWS, -2100, 1750), "z", -1950, 1750), COVER_UP, -1800, 1750)
    gully = scaled(material, pick(material, linear_far, "z", -1900, 3200), COVER_GULLY, -1700, 3200)
    gully = add(material, gully, add(material, scaled(material, pick(material, linear_near, "y", -1900, 1450), 0.35, -1700, 1550),
                                     scaled(material, pick(material, linear_far, "y", -1900, 2050), COVER_LEDGE, -1700, 2050), -1500, 1600), -1600, 1900)
    distant = limited(material, node(material, unreal.MaterialExpressionPixelDepth, -2100, 3400), 1.0 / 150000.0, -0.6, -1950, 3400)
    gully = mix(material, gully, node(material, unreal.MaterialExpressionConstant, -1700, 3350, r=COVER_FAR), distant, -1500, 1900)
    cover = add(material, cover, gully, -1400, 1700)
    cover = limited(material, cover, 1.0, COVER_SHIFT, -1300, 1700)
    # A missing link of the vertex alpha gives 0, which is snow.
    amount = node(material, unreal.MaterialExpressionMultiply, -1300, 1000, const_a=0.0, const_b=1.1)
    link(course, amount, "A", "A")
    rocky = limited(material, add(material, amount, scaled(material, cover, -1.2, -1200, 1200), -1050, 1000), 5.0, 0.0, -900, 1000)
    out(mix(material, snow, dark, rocky, -300, 0), Prop.MP_BASE_COLOR)

    # Small slopes from the pictures, added to the normal of the mesh.
    level = append(material, pick(material, ripple, "xy", -1250, 550), node(material, unreal.MaterialExpressionConstant, -1250, 680, r=0.0), -1100, 550)
    # The large picture gives the ledges and blocks, the small one the cracks that show from 5 m.
    relief = add(material, walls.slope(Textures["cliff_normal"], 800.0, 2500), walls.slope(Textures["crag_normal"], ROCK_BESIDE, 3500), -1100, 900)
    slope = mix(material, level, relief, rocky, -900, 600)
    snowy = node(material, unreal.MaterialExpressionOneMinus, -900, 2200)
    link(rocky, snowy, "")

    rough = between(material, 0.50, 0.85, near, -700, 800, "G")
    rough = mix(material, rough, between(material, 0.88, 0.30, icy, -700, 950), rocky, -300, 800)

    # Sparkle: a flake that points the right way becomes a small mirror. The real sun lights it, so there is none in a shadow.
    mirror, flake = snow_flakes(material, world, -3000, 4600)
    flake = multiply(material, flake, snowy, -1000, 4600)
    out(mix(material, rough, node(material, unreal.MaterialExpressionConstant, -500, 900, r=FLAKE_ROUGH), flake, -100, 800), Prop.MP_ROUGHNESS)
    out(between(material, 0.35, 1.0, flake, -100, 1000), Prop.MP_SPECULAR)
    summed = add(material, node(material, unreal.MaterialExpressionVertexNormalWS, -700, 750), slope, -500, 600)
    unit = node(material, unreal.MaterialExpressionNormalize, -350, 600)
    link(summed, unit, "")
    out(mix(material, unit, mirror, flake, -100, 600), Prop.MP_NORMAL)

    # Light goes into the snow and comes out beside it: soft borders of shadows, blue in the shade, a glow toward the sun.
    out(multiply(material, scaled(material, course, 1.0, -700, 1300), multiply(material, tint(material, *SNOW_INSIDE, -900, 1400), snowy, -700, 1400), -500, 1300),
        Prop.MP_SUBSURFACE_COLOR)
    constant(material, SNOW_THICK, Prop.MP_OPACITY, 1500)


# Size of the rock pictures on the far mountains in centimetres, and the tilt of the layers (Scripts/terrain/erosion.py has the same).
# Tools/preview/scene.py has the same numbers in metres.
ROCK_SMALL, ROCK_LARGE, ROCK_TILT = 8500.0, 39000.0, (0.13, 0.24)


def mountain(material):
    """The far mountains. Scripts/terrain/mountains.py calculates where snow lies, where ice is and how the surface turns.
    SnowField.cpp gives the two pictures of the course. The vertex ALPHA is how much they count: 0 beside the course,
    where this material must look like M_Snow. It reads 6 pictures: 2 of the course, and 4 of rock with layers."""
    need("mountain_0_a", "mountain_0_b", "crag", "crag_normal")
    material.set_editor_property("tangent_space_normal", False)
    linear = Sampler.SAMPLERTYPE_LINEAR_COLOR
    # The mesh has -0.5 to 0.5, because the engine keeps small numbers more exactly.
    uv = node(material, unreal.MaterialExpressionAdd, -4600, 0, const_b=0.5)
    link(node(material, unreal.MaterialExpressionTextureCoordinate, -4800, 0), uv, "A")

    def picture(name, end, y):
        made = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -4400, y, parameter_name=name,
                    texture=Textures[f"mountain_0_{end}"], sampler_type=linear)
        link(uv, made, "UVs")
        return made
    shape, cover = picture("Shape", "a", 0), picture("Cover", "b", 300)
    course = node(material, unreal.MaterialExpressionVertexColor, -4400, -300)
    one = node(material, unreal.MaterialExpressionConstant, -1500, -500, r=1.0)

    def used(value, y):
        """The value on the mountains, 1 beside the course."""
        return mix(material, one, value, course, -700, y, part_output="A")

    # The direction of the surface from the picture, beside the course the one of the mesh.
    level = node(material, unreal.MaterialExpressionAdd, -3950, 0, const_b=-1.0)
    link(scaled(material, pick(material, shape, "xy", -4200, 0), 2.0, -4050, 0), level, "A")
    square = node(material, unreal.MaterialExpressionDotProduct, -3800, 100)
    link(level, square, "A")
    link(level, square, "B")
    up = node(material, unreal.MaterialExpressionSquareRoot, -3400, 100)
    link(limited(material, square, -1.0, 1.0, -3700, 100), up, "")
    normal = mix(material, node(material, unreal.MaterialExpressionVertexNormalWS, -3500, -150), append(material, level, up, -3300, 0),
                 course, -3150, -100, part_output="A")

    walls = Walls(material, -3000, 1300, bent=True, single=True, normal=normal, tilt=ROCK_TILT)
    small = walls.color(Textures["crag"], ROCK_SMALL, linear, 1300)
    large = walls.color(Textures["crag"], ROCK_LARGE, linear, 1700)
    light, ledge = pick(material, small, "x", -1900, 1300), scaled(material, pick(material, small, "y", -1900, 1400), 0.8, -1750, 1400)
    # Snow stays longest on the ledges and in the corners of the rock.
    edge = add(material, ledge, pick(material, large, "y", -1900, 1800), -1500, 1500)
    white = limited(material, add(material, pick(material, shape, "z", -1900, 1000), scaled(material, edge, 0.9, -1200, 1500), -1050, 1000), 7.0, -8.9, -950, 1000)
    white = used(white, 1000)
    frozen = limited(material, add(material, pick(material, cover, "x", -1900, 2200), ledge, -1500, 2200), 3.0, -2.0, -1350, 2200)
    frozen = multiply(material, frozen, course, -900, 2200, b_output="A")

    # Brown-grey and blue-grey rock, darker in the cracks.
    stone = mix(material, tint(material, 0.125, 0.112, 0.104, -1500, 2000), tint(material, 0.092, 0.097, 0.110, -1500, 2100),
                pick(material, large, "z", -1900, 2000), -1300, 2000)
    stone = multiply(material, stone, scaled(material, multiply(material, light, pick(material, large, "x", -1900, 1900), -1700, 1900), 4.0, -1550, 1900), -1050, 1900)
    ice = mix(material, tint(material, 0.10, 0.24, 0.33, -1100, 2450), tint(material, 0.42, 0.60, 0.68, -1100, 2600), light, -900, 2450)
    stone = mix(material, stone, ice, frozen, -650, 2000)
    # The mean colour of the snow of M_Snow, which has no grain at this distance.
    snow = multiply(material, course, tint(material, 0.94, 0.975, 1.025, -900, 300), -700, 200)
    color = mix(material, stone, snow, white, -450, 200)
    # The far meshes have no shadows from the engine. The picture has the shadow of the sun, and how much sky a place sees.
    open_sky = between(material, 0.45, 1.0, pick(material, cover, "y", -1900, 2800), -1700, 2800)
    dark = used(multiply(material, open_sky, pick(material, cover, "z", -1900, 2950), -1500, 2850), 2800)
    out(multiply(material, color, dark, -250, 200), Prop.MP_BASE_COLOR)

    bare = node(material, unreal.MaterialExpressionOneMinus, -450, 1200)
    link(white, bare, "")
    slope = add(material, walls.slope(Textures["crag_normal"], ROCK_SMALL, 3300), walls.slope(Textures["crag_normal"], ROCK_LARGE, 4200), -400, 1350)
    slope = multiply(material, slope, bare, -250, 1300)
    unit = node(material, unreal.MaterialExpressionNormalize, 0, 1200)
    link(add(material, normal, slope, -100, 1200), unit, "")
    out(unit, Prop.MP_NORMAL)
    rough = between(material, 0.88, 0.30, frozen, -450, 900)
    out(mix(material, rough, node(material, unreal.MaterialExpressionConstant, -450, 800, r=0.68), white, -250, 900), Prop.MP_ROUGHNESS)
    constant(material, 0.35, Prop.MP_SPECULAR, 700)


def mountain_plain(material):
    """Without pictures: snow, and rock on steep faces."""
    white = looks_up(material, 6.0, -3.6, -1200, 300)
    out(mix(material, tint(material, 0.10, 0.10, 0.11, -800, 200), node(material, unreal.MaterialExpressionVertexColor, -800, 0), white, -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.75, Prop.MP_ROUGHNESS, 400)
    constant(material, 0.35, Prop.MP_SPECULAR, 500)


def snow_plain(material):
    color = node(material, unreal.MaterialExpressionVertexColor, -800, 0)
    out(multiply(material, color, grain(material, 0.12, 0.86, 1.0, 200), -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.72, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.35, Prop.MP_SPECULAR, 400)


def sun(material, x, y):
    """Direction to the sun, and its light at this place after the air (the units of the light component).
    The nodes read the sun of ACourseSky. Without them: a low sun in front, as on most courses."""
    try:
        return (node(material, unreal.MaterialExpressionSkyAtmosphereLightDirection, x, y),
                node(material, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, x, y + 150))
    except Exception as error:
        warn(f"The ice uses a fixed sun: {error}")
        return tint(material, 0.80, 0.48, 0.36, x, y), tint(material, 2.6, 2.2, 1.7, x, y + 150)


def through_ice(material, thin, real, cracks, bubbles, frost):
    """Light of the sun that comes through the ice to the eye. The cheap Subsurface model alone gives too little.
    It has no shadow, so only really thin ice (real: from the mesh, not from the clouds in the picture) gets it, and only
    when the eye looks toward the sun. A thick wall in the shade is dark."""
    to_sun, light = sun(material, -2600, 3000)
    view = node(material, unreal.MaterialExpressionCameraVectorWS, -2600, 3300)

    def facing(a, y):
        made = node(material, unreal.MaterialExpressionDotProduct, -2400, y)
        link(a, made, "A")
        link(to_sun, made, "B")
        return made
    # Looking into the sun, and a surface with the sun behind it.
    halo = limited(material, facing(view, 3000), -1.0, 0.0, -2250, 3000)
    halo = multiply(material, halo, halo, -1800, 3000)
    far_side = limited(material, facing(node(material, unreal.MaterialExpressionVertexNormalWS, -2600, 3450), 3300), -0.55, 0.40, -2250, 3300)
    passing = add(material, scaled(material, halo, 0.55, -1650, 3000), scaled(material, multiply(material, far_side, halo, -1750, 3400), 0.45, -1650, 3300), -1500, 3100)
    passing = multiply(material, passing, multiply(material, real, real, -1650, 3200), -1400, 3150)
    # Deep blue, then green-blue, then pale: the ice takes red away first.
    color = mix(material, tint(material, 0.020, 0.120, 0.180, -1700, 3500), tint(material, 0.130, 0.480, 0.560, -1700, 3650),
                limited(material, thin, 2.0, 0.0, -1700, 3800), -1300, 3500)
    color = mix(material, color, tint(material, 0.640, 0.960, 0.930, -1300, 3650), limited(material, thin, 2.0, -1.0, -1700, 3950), -1100, 3500)
    # Cracks and bubbles catch the light.
    detail = add(material, scaled(material, cracks, 1.2, -1300, 3800), scaled(material, bubbles, 0.6, -1300, 3950), -1150, 3800)
    ground = node(material, unreal.MaterialExpressionAdd, -1000, 3800, const_b=0.75)
    link(detail, ground, "A")
    bright = node(material, unreal.MaterialExpressionMin, -2000, 3150, const_b=1.4)
    link(scaled(material, light, 0.318, -2200, 3150), bright, "A")
    made = multiply(material, multiply(material, color, ground, -900, 3500), multiply(material, bright, passing, -1300, 3100), -700, 3400)
    return multiply(material, made, between(material, 1.0, 0.25, frost, -700, 3600), -500, 3400)


def ice_with_textures(material):
    """Light goes into the ice: thin parts glow pale cyan with the sun behind them, thick parts stay deep blue.
    Vertex alpha is the thickness: 1 = thick, 0 = thin. A mesh without vertex colours gives 1; then the size of the
    object counts, so that a small icicle is thin and a wall is thick."""
    need("ice_mask")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)
    linear = Sampler.SAMPLERTYPE_LINEAR_COLOR
    top = Walls(material, -3200, 0).color(Textures["ice_mask"], 520.0, linear, 0)
    # The second layer is 35 cm behind the surface: soft dark clouds, cracks and trapped air.
    deep = Walls(material, -3200, 900, 35.0).color(Textures["ice_mask"], 640.0, linear, 900)
    shade = node(material, unreal.MaterialExpressionVertexColor, -1900, 1700)

    size = limited(material, node(material, unreal.MaterialExpressionObjectRadius, -1900, 1900), 1.0 / 220.0, 0.0, -1700, 1900)
    thick = multiply(material, size, shade, -1300, 1800, b_output="A")
    rim = node(material, unreal.MaterialExpressionFresnel, -1700, 2100, exponent=2.5, base_reflect_fraction=0.03)
    thin = node(material, unreal.MaterialExpressionOneMinus, -1150, 1800)
    link(thick, thin, "")
    real = thin
    # Ice is never the same everywhere: the clouds make lighter and darker places in a thick wall.
    uneven = add(material, scaled(material, rim, 0.60, -1300, 2100), scaled(material, pick(material, deep, "y", -1450, 2250), 0.55, -1300, 2250), -1100, 2150)
    thin = limited(material, add(material, thin, uneven, -1000, 1900), 1.0, -0.20, -850, 1900)

    # Surface: white cracks and a pale rim. Inside: darker clouds, soft cracks and bubbles.
    pale = add(material, scaled(material, rim, 0.55, -1300, 400), scaled(material, pick(material, top, "x", -1450, 0), 0.34, -1300, 0), -1100, 200)
    pale = add(material, pale, scaled(material, pick(material, deep, "x", -1450, 900), 0.16, -1300, 900), -1000, 300)
    pale = add(material, pale, scaled(material, pick(material, deep, "z", -1450, 1000), 0.12, -1300, 1000), -900, 400)
    pale = limited(material, add(material, pale, scaled(material, thin, 0.22, -900, 550), -800, 400), 1.0, 0.0, -700, 400)
    inner = mix(material, tint(material, 0.055, 0.125, 0.165, -800, -350), tint(material, 0.190, 0.320, 0.370, -800, -200),
                pick(material, deep, "y", -1450, 1100), -600, -250)
    color = multiply(material, mix(material, inner, tint(material, 0.70, 0.84, 0.88, -600, -100), pale, -400, 0), shade, -250, 0)

    # Frost and snow lie on the parts that look up. The clouds make the edge irregular.
    frost = add(material, looks_up(material, 2.6, -0.95, -1500, 2400), scaled(material, pick(material, top, "y", -1300, 2500), 0.7, -1150, 2500), -1000, 2400)
    frost = limited(material, frost, 2.6, -1.35, -850, 2400)
    out(mix(material, color, tint(material, 0.82, 0.88, 0.95, -400, 200), frost, -100, 0), Prop.MP_BASE_COLOR)
    # The smooth surface under a thin film of water: low roughness and strong specular, without a clear coat layer.
    smooth = between(material, 0.04, 0.24, pick(material, top, "y", -1300, 2650), -600, 2600)
    out(mix(material, smooth, node(material, unreal.MaterialExpressionConstant, -600, 2750, r=0.75), frost, -100, 500), Prop.MP_ROUGHNESS)
    constant(material, 0.7, Prop.MP_SPECULAR, 650)

    glow = mix(material, tint(material, 0.020, 0.090, 0.140, -800, 1500), tint(material, 0.40, 0.66, 0.66, -800, 1650), multiply(material, thin, between(material, 0.25, 1.0, real, -900, 1750), -700, 1750), -400, 1500)
    veil = between(material, 1.0, 0.45, pick(material, deep, "y", -1450, 1250), -600, 1350)  # Dark clouds inside.
    out(multiply(material, glow, veil, -200, 1500), Prop.MP_SUBSURFACE_COLOR)
    # Low opacity lets more light through.
    out(limited(material, add(material, between(material, 0.90, 0.12, thin, -600, 1800), frost, -400, 1800), 1.0, 0.0, -250, 1800), Prop.MP_OPACITY)
    cracks = add(material, pick(material, deep, "x", -1450, 3900), scaled(material, pick(material, top, "x", -1450, 4000), 0.5, -1350, 4000), -1200, 4000)
    out(through_ice(material, thin, real, cracks, pick(material, deep, "z", -1450, 4100), frost), Prop.MP_EMISSIVE_COLOR)


def ice_plain(material):
    color = tint(material, 0.12, 0.34, 0.50, -800, 0)
    out(multiply(material, color, grain(material, 0.015, 0.55, 1.5, 200), -300, 0), Prop.MP_BASE_COLOR)
    constant(material, 0.12, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.9, Prop.MP_SPECULAR, 400)


def cave_light(material):
    """The light of a tunnel is in the vertex colour (TunnelMesh.h): the root of the light / 3, because the colour has 8 bits."""
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    vertex = node(material, unreal.MaterialExpressionVertexColor, -900, -300)
    return vertex, scaled(material, multiply(material, vertex, vertex, -700, -300), 3.0, -550, -300)


def cave_with_textures(material):
    """The ice tunnels. They have no lamps: the light is in the mesh, and the pictures add cracks, clouds and frost.
    Vertex alpha: 0 = ice, 1 = snow. Tools/preview/scene.py has the same numbers."""
    need("ice_mask", "snow_pack")
    vertex, light = cave_light(material)
    linear = Sampler.SAMPLERTYPE_LINEAR_COLOR
    flat = pick(material, node(material, unreal.MaterialExpressionWorldPosition, -3200, 1900), "xy", -3000, 1900)
    # The roof needs a picture from above.
    level = node(material, unreal.MaterialExpressionAbs, -2800, 2200)
    link(pick(material, node(material, unreal.MaterialExpressionVertexNormalWS, -3200, 2200), "z", -3000, 2200), level, "")
    level = limited(material, level, 4.0, -2.2, -2600, 2200)
    layers = []
    for size, inside, y in ((420.0, 0.0, 0), (640.0, 35.0, 900)):
        side = Walls(material, -3200, y, inside).color(Textures["ice_mask"], size, linear, y)
        above = sample(material, Textures["ice_mask"], scaled(material, flat, 1.0 / size, -2800, y + 1900), -2500, y + 1900, linear)
        layers.append(mix(material, side, above, level, -1800, y, "", "RGB"))
    top, deep = layers
    ice = add(material, scaled(material, pick(material, top, "y", -1500, 0), 0.85, -1350, 0), scaled(material, pick(material, deep, "y", -1500, 200), 0.60, -1350, 200), -1200, 100)
    ice = add(material, ice, add(material, scaled(material, pick(material, top, "x", -1500, 400), 0.30, -1350, 400),
                                 scaled(material, pick(material, deep, "x", -1500, 600), 0.20, -1350, 600), -1200, 500), -1050, 200)
    rim = node(material, unreal.MaterialExpressionFresnel, -1350, 800, exponent=3.0, base_reflect_fraction=0.0)
    ice = add(material, ice, scaled(material, rim, 0.6, -1200, 800), -900, 300)
    whole = node(material, unreal.MaterialExpressionAdd, -800, 300, const_b=0.20)
    link(ice, whole, "A")
    pack = sample(material, Textures["snow_pack"], scaled(material, flat, 1.0 / 250.0, -2800, 2600), -2500, 2600, linear)
    out(multiply(material, light, mix(material, whole, between(material, 0.72, 1.28, pack, -1000, 1000, "R"), vertex, -500, 300, "", "", "A"), -300, 0), Prop.MP_EMISSIVE_COLOR)


def cave_plain(material):
    out(cave_light(material)[1], Prop.MP_EMISSIVE_COLOR)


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


def model_snow(material):
    """Snow on our own models: the colour, grain and inner light of the snow on the ground, without the rock."""
    need("snow_pack")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)
    world = node(material, unreal.MaterialExpressionWorldPosition, -1900, 0)
    picture = sample(material, Textures["snow_pack"], scaled(material, pick(material, world, "xy", -1700, 0), 1.0 / 400.0, -1500, 0),
                     -1250, 0, Sampler.SAMPLERTYPE_LINEAR_COLOR)
    out(mix(material, tint(material, 0.73, 0.80, 0.91, -900, 200), tint(material, 0.98, 0.98, 0.98, -900, 350), picture, -500, 100, part_output="R"), Prop.MP_BASE_COLOR)
    out(between(material, 0.50, 0.85, picture, -500, 400, "G"), Prop.MP_ROUGHNESS)
    constant(material, 0.35, Prop.MP_SPECULAR, 600)
    out(tint(material, *SNOW_INSIDE, -500, 750), Prop.MP_SUBSURFACE_COLOR)
    constant(material, SNOW_THICK, Prop.MP_OPACITY, 900)


def cloth(material):
    """Color x vertex colour, with small folds. Parent of the clothes."""
    need("cloth_normal")
    model(material)
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -1100, 500)
    flatter_normal(material, sample(material, Textures["cloth_normal"], uv, -900, 500, Sampler.SAMPLERTYPE_NORMAL), 0.45, -400, 500)
    constant(material, 0.25, Prop.MP_SPECULAR, 800)


def rock_with_textures(material):
    """The same layered rock as on the mountains. Snow lies on the ledges and on the top."""
    need("cliff", "cliff_normal")
    material.set_editor_property("tangent_space_normal", False)
    walls = Walls(material, -3000, 0)
    layers = walls.color(Textures["cliff"], 420.0, Sampler.SAMPLERTYPE_LINEAR_COLOR, 0)
    shade = node(material, unreal.MaterialExpressionVertexColor, -1300, -250)
    stone = multiply(material, stone_color(material, pick(material, layers, "x", -1600, 0), 2.0, -1400, 0), shade, -900, 0)
    snow = add(material, scaled(material, pick(material, layers, "y", -1600, 300), 0.9, -1400, 300), looks_up(material, 3.0, -1.65, -1900, 500), -1100, 400)
    snow = limited(material, add(material, snow, scaled(material, pick(material, layers, "x", -1600, 450), -0.5, -1400, 450), -950, 400), 5.0, -1.0, -800, 400)
    out(mix(material, stone, tint(material, 0.80, 0.85, 0.92, -600, 150), snow, -300, 0), Prop.MP_BASE_COLOR)
    slope = walls.slope(Textures["cliff_normal"], 420.0, 900)
    bare = node(material, unreal.MaterialExpressionOneMinus, -500, 700)
    link(snow, bare, "")
    bent_normal(material, multiply(material, slope, bare, -300, 900), -100, 900)
    constant(material, 0.86, Prop.MP_ROUGHNESS, 600)
    constant(material, 0.3, Prop.MP_SPECULAR, 700)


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
    # Kind of each file: c = colour, n = normal, d = numbers, m = three numbers that must stay exact.
    # snow_pack and cliff contain the other pictures.
    kinds = {"snow_pack": "d", "snow_ripple": "n", "cliff": "d", "cliff_normal": "n", "crag": "d", "crag_normal": "n",
             "snow_puff": "d", "ice_mask": "d", "cloth_normal": "n", "tree_color": "c", "tree_mask": "d", "far_color": "c", "far_mask": "d"}
    kinds.update({f"mountain_{course}_{end}": "m" for course in range(5) for end in "ab"})
    compression = unreal.TextureCompressionSettings
    settings = {"n": compression.TC_NORMALMAP, "m": compression.TC_BC7}
    for name, kind in kinds.items():
        try:
            import_file(os.path.join(ART, "textures", name + ".jpg"), TEXTURES, name)
            texture = unreal.load_asset(f"{TEXTURES}/{name}")
            if not isinstance(texture, unreal.Texture2D):
                raise RuntimeError("no texture was made")
            texture.set_editor_property("compression_settings", settings.get(kind, compression.TC_DEFAULT))
            texture.set_editor_property("srgb", kind == "c")
            texture.set_editor_property("flip_green_channel", False)  # The files already use the DirectX direction.
            Assets.save_asset(f"{TEXTURES}/{name}")
            Textures[name] = texture
        except Exception as error:
            Problems.append(f"texture {name}")
            warn(f"texture {name} failed: {error}")


CLOTH = ("Jacket", "Panel", "Trousers", "Tube")


def model_materials(info):
    parent = make("M_Model", model)
    fabric = make("M_Cloth", cloth, model)
    # These slots have a material of their own. The plain colour is only for a missing texture.
    own = {"Snow": ("M_ModelSnow", model_snow, ("snow_pack",)),
           "Rock": ("M_Rock", rock_with_textures, ("cliff", "cliff_normal")),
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


def set_far(near, far, screen_size, level=1):
    """Source/SnowboardSupercross/ArtImport.cpp: the engine's own call has no instance in a commandlet."""
    if not unreal.ArtImport.set_far_mesh(near, far, screen_size, level):
        raise RuntimeError(f"detail level {level} was not added. Search the log for ART IMPORT")


def join_levels(name, info):
    """Puts SM_name_lod1 and _lod2 into SM_name. If this fails, the full model shows at each distance."""
    levels = [f"{name}_lod{k}" for k in (1, 2) if f"{name}_lod{k}" in info["models"]]
    if not levels:
        return
    mesh = unreal.load_asset(f"{FOLDER}/SM_{name}")
    if mesh.get_num_lods() > len(levels):
        return
    for index, level in enumerate(levels, 1):
        set_far(mesh, unreal.load_asset(f"{FOLDER}/SM_{level}"), SCREEN_SIZES[index], index)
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
            Problems.append(name)
            warn(f"model {name} failed: {error}")
    for name in info["models"]:
        try:
            if "_lod" not in name:
                join_levels(name, info)
        except Exception as error:
            Problems.append(f"{name}: levels")
            warn(f"model {name} has no detail levels: {error}")
    try:
        # Only the materials that the importer made are left here.
        if Assets.does_directory_exist(WORK):
            Assets.delete_directory(WORK)
    except Exception as error:
        warn(f"{WORK} was not deleted: {error}")
    say(f"{good} of {len(info['models'])} models are ready")


Textures = {}
Problems = []
try:
    import_textures()
except Exception as failure:
    Problems.append("textures")
    warn(f"textures failed: {failure}")
make("M_Block", block)
make("M_Snow", snow_with_textures, snow_plain)
make("M_Mountain", mountain, mountain_plain)
make("M_Ice", ice_with_textures, ice_plain)
make("M_IceCave", cave_with_textures, cave_plain)
try:
    import_models()
except Exception as failure:
    Problems.append("models")
    warn(f"models failed: {failure}")
if Problems:
    # The game uses what is good. The error makes Scripts/mac.sh try again at the next start.
    raise RuntimeError("failed: " + ", ".join(Problems))
