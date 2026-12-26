"""Snow on trees. import_scans.py and import_features.py use it. Tools/preview/scene.py reads the numbers.

From photos of real forests after a storm:
- The wind blows the snow to one side of all trunks. It sticks to the plates of the bark. The deep cracks stay dark,
  so the edge of the snow is ragged and breaks into spots. Along the trunk there are gaps.
- Boughs have snow on top, a little more on the side of the wind. The underside stays dark.
- Some trees have so much snow that almost no green shows.
- The snow is heavy: boughs hang down. The tips drop the most, long low boughs more than short high ones.
"""
import unreal

# The mean colour of the snow on the ground (snow_with_textures in make_materials.py). The pictures have darker snow, because
# their light is in them. Parts lighter than FROM become snow, and are fully snow at FROM + 1 / GAIN.
TREE_SNOW, TREE_SNOW_FROM, TREE_SNOW_GAIN = (0.86, 0.89, 0.95), 0.16, 4.0
WIND_SIDE = (-0.75, -0.65, 0.12)  # The side with snow: up the hill and left. The same for all trees. The rider sees it.
BARK_FACE, BARK_SHIFT = 1.35, -0.72   # How far the snow goes around the trunk.
BARK_PLATES, BARK_GAPS, BARK_HARD = 1.1, 0.34, 5.0  # Strength of the cracks and of the gaps, and how hard the edge is.
WIND_BOUGH = 0.07      # More snow on the boughs at the side of the wind.
HEAVY_FROM = 0.78      # Trees with a random number above this are almost white: 22 %.
HEAVY_BOUGH, HEAVY_BARK = 0.34, 0.45
BEND_LEAST, BEND_RANDOM, HEAVY_BEND = 0.16, 0.16, 0.42  # How steep the tip of a long bough goes down: metres for each metre.
BEND_SOFT = 1.5        # Metres from the trunk to the place where half of this slope is reached.
# The mean red of each bark picture (linear). Bark that is lighter than this is a plate, darker bark is a crack.
BARK_MEAN = {"FeatureBark": 0.111, "FeatureBarkRed": 0.089, "M_fir_bark": 0.034}

Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty


class Nodes:
    def __init__(self, material):
        self.material, self.y = material, -900

    def node(self, kind, **values):
        self.y += 60
        made = Lib.create_material_expression(self.material, kind, 600, self.y)
        for key, value in values.items():
            made.set_editor_property(key, value)
        return made

    def link(self, source, target, pin=""):
        if not Lib.connect_material_expressions(source, "", target, pin):
            raise RuntimeError(f"no link from {source.get_name()} to {target.get_name()}.{pin}")

    def one(self, kind, source, **values):
        made = self.node(kind, **values)
        self.link(source, made)
        return made

    def two(self, kind, a, b):
        """b: a node or a number."""
        made = self.node(kind, **({} if isinstance(b, unreal.MaterialExpression) else {"const_b": b}))
        self.link(a, made, "A")
        if isinstance(b, unreal.MaterialExpression):
            self.link(b, made, "B")
        return made

    def add(self, a, b):
        return self.two(unreal.MaterialExpressionAdd, a, b)

    def times(self, a, b):
        return self.two(unreal.MaterialExpressionMultiply, a, b)

    def limited(self, source):
        return self.one(unreal.MaterialExpressionSaturate, source)

    def part(self, source, axis):
        return self.one(unreal.MaterialExpressionComponentMask, source, **{name: name == axis for name in "rgba"})

    def mix(self, a, b, part):
        made = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, made, "A")
        self.link(b, made, "B")
        self.link(part, made, "Alpha")
        return made

    def vector(self, x, y, z):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(x, y, z, 1.0))

    def wave(self, world, x, y, z):
        """A slow wave in the world. Metres for one period."""
        way = self.two(unreal.MaterialExpressionDotProduct, world, self.vector(*(0.01 / v for v in (x, y, z))))
        return self.one(unreal.MaterialExpressionSine, way, period=1.0)


def tree_snow(material, tinted, normal, boughs):
    """Gives the snow on a tree the colour and the direction of the snow on the ground, so both match in the sun and in the shade.
    boughs: True for cut-out boughs. False for solid things: only bark gets snow, by the parameters Bark and BarkMean."""
    n = Nodes(material)
    world = n.node(unreal.MaterialExpressionVertexNormalWS)
    facing = n.two(unreal.MaterialExpressionDotProduct, world, n.vector(*WIND_SIDE))
    heavy = n.limited(n.times(n.add(n.node(unreal.MaterialExpressionPerInstanceRandom), -HEAVY_FROM), 25.0))
    red = n.part(tinted, "r")  # Green needles have little red, snow has much of it.
    if boughs:
        open_part = n.limited(n.add(n.part(world, "b"), 0.6))  # Not below the boughs.
        more = n.add(n.times(facing, WIND_BOUGH), n.times(n.times(heavy, open_part), HEAVY_BOUGH))
        snow = n.limited(n.times(n.add(n.add(red, more), -TREE_SNOW_FROM), TREE_SNOW_GAIN))
    else:
        bark = n.node(unreal.MaterialExpressionScalarParameter, parameter_name="Bark", default_value=0.0)
        mean = n.node(unreal.MaterialExpressionScalarParameter, parameter_name="BarkMean", default_value=0.1)
        plates = n.times(n.add(n.two(unreal.MaterialExpressionDivide, red, mean), -1.0), BARK_PLATES)
        place = n.node(unreal.MaterialExpressionWorldPosition)
        gaps = n.times(n.times(n.wave(place, 11.0, 9.0, 2.9), n.wave(place, -7.0, 12.0, 7.3)), BARK_GAPS)
        amount = n.add(n.add(n.times(facing, BARK_FACE), BARK_SHIFT), n.add(n.add(plates, gaps), n.times(heavy, HEAVY_BARK)))
        snow = n.times(n.limited(n.times(amount, BARK_HARD)), bark)
    turned = n.one(unreal.MaterialExpressionTransform, n.vector(0.0, 0.0, 1.0) if boughs else n.vector(*WIND_SIDE),
                   transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                   transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    ok = Lib.connect_material_property(n.mix(tinted, n.vector(*TREE_SNOW), snow), "", Prop.MP_BASE_COLOR)
    # A rest of the relief stays.
    ok = Lib.connect_material_property(n.mix(normal, turned, n.times(snow, 0.75 if boughs else 0.4)), "", Prop.MP_NORMAL) and ok
    if not ok:
        raise RuntimeError("no link to the colour or the normal")


def bend(material, solid):
    """The boughs of a tree hang down. solid: only things with the parameter Bend = 1, so that a log on the ground stays straight."""
    n = Nodes(material)
    centre = n.one(unreal.MaterialExpressionTransformPosition, n.vector(0.0, 0.0, 0.0),
                   transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
                   transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    place = n.node(unreal.MaterialExpressionWorldPosition,
                   world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    way = n.times(n.two(unreal.MaterialExpressionSubtract, place, centre), n.vector(1.0, 1.0, 0.0))
    long = n.one(unreal.MaterialExpressionLength, way)
    random = n.node(unreal.MaterialExpressionPerInstanceRandom)
    heavy = n.limited(n.times(n.add(random, -HEAVY_FROM), 25.0))
    most = n.add(n.add(n.times(random, BEND_RANDOM), BEND_LEAST), n.times(heavy, HEAVY_BEND))
    if solid:
        most = n.times(most, n.node(unreal.MaterialExpressionScalarParameter, parameter_name="Bend", default_value=0.0))
    slope = n.times(most, n.two(unreal.MaterialExpressionDivide, long, n.add(long, BEND_SOFT * 100.0)))
    down = n.times(n.vector(0.0, 0.0, -1.0), n.times(slope, long))
    nearer = n.times(way, n.times(n.times(slope, slope), -0.5))  # A bough does not become longer.
    if not Lib.connect_material_property(n.add(down, nearer), "", Prop.MP_WORLD_POSITION_OFFSET):
        raise RuntimeError("no link to the position")


def set_bark(instance, name, tree=False):
    """name: of the material in the glb file. Only bark gets snow from the wind. tree: its boughs hang down."""
    Lib.set_material_instance_scalar_parameter_value(instance, "Bend", 1.0 if tree else 0.0)
    if name in BARK_MEAN:
        Lib.set_material_instance_scalar_parameter_value(instance, "Bark", 1.0)
        Lib.set_material_instance_scalar_parameter_value(instance, "BarkMean", BARK_MEAN[name])
