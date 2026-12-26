"""Trees and obstacles between the camera and the rider become a fine pattern of dots, so the player can always see the rider.
import_scans.py and import_features.py use it. Tools/preview/scene.py reads the numbers.

The camera of SnowRiderPawn.cpp keeps the rider at the same place in the picture, also in a tuck. So the material needs only the
place of a pixel in the picture and its distance. This also works for each player in a split screen.
"""
import math

import unreal

RIDER_DOWN = 13.0          # Degrees below the middle of the picture: a little above the chest of the rider.
CONE_IN, CONE_OUT = 8.0, 15.0  # Degrees around the rider: fully faded, and not faded.
RIDER_NEAR, RIDER_FAR = 6.3, 7.3   # Metres from the camera. Things behind the rider do not fade.
LENS_NEAR, LENS_FAR = 0.8, 2.5     # Metres. All things this near to the camera fade.
LEAST = 0.15               # This part stays, so that the player still sees an obstacle.

Lib = unreal.MaterialEditingLibrary


def far_dots(node, link, two, dots):
    """1 = shown. PerInstanceFadeAmount goes from 1 to 0 between the two distances of SetCullDistances."""
    left = two(unreal.MaterialExpressionSubtract, node(unreal.MaterialExpressionPerInstanceFadeAmount, 1625), dots, 1630)
    hard = node(unreal.MaterialExpressionMultiply, 1635, const_b=1000.0)
    link(left, hard, "A")
    made = node(unreal.MaterialExpressionSaturate, 1640)
    link(hard, made)
    return made


def soft_levels(material):
    """Two detail levels show together in dots for a moment, so that the change does not jump."""
    material.set_editor_property("dithered_lod_transition", True)


def see_through(material, alpha, alpha_output=""):
    """Connects the opacity mask. alpha: the cut-out of leaves, or None for a solid thing. The shadow does not change."""
    def node(kind, y, **values):
        made = Lib.create_material_expression(material, kind, -500, 1000 + y)
        for key, value in values.items():
            made.set_editor_property(key, value)
        return made

    def link(source, target, pin="", output=""):
        if not Lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError(f"no link from {source.get_name()} to {target.get_name()}.{pin}")

    def two(kind, a, b, y):
        made = node(kind, y)
        link(a, made, "A")
        link(b, made, "B")
        return made

    def ramp(value, start, end, y):
        """0 at the start, 1 at the end."""
        less = node(unreal.MaterialExpressionSubtract, y, const_b=start)
        link(value, less, "A")
        more = node(unreal.MaterialExpressionMultiply, y + 50, const_b=1.0 / (end - start))
        link(less, more, "A")
        made = node(unreal.MaterialExpressionSaturate, y + 100)
        link(more, made)
        return made

    way = two(unreal.MaterialExpressionSubtract, node(unreal.MaterialExpressionWorldPosition, 0),
              node(unreal.MaterialExpressionCameraPositionWS, 50), 100)
    away = node(unreal.MaterialExpressionLength, 150)
    link(way, away)
    unit = node(unreal.MaterialExpressionNormalize, 200)
    link(way, unit)
    seen = node(unreal.MaterialExpressionTransform, 250, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_VIEW)  # X = right, Y = up, Z = into the picture.
    link(unit, seen)
    down = math.radians(RIDER_DOWN)
    rider = node(unreal.MaterialExpressionConstant3Vector, 300, constant=unreal.LinearColor(0.0, -math.sin(down), math.cos(down), 0.0))
    facing = two(unreal.MaterialExpressionDotProduct, seen, rider, 350)
    beside = ramp(facing, math.cos(math.radians(CONE_IN)), math.cos(math.radians(CONE_OUT)), 400)
    behind = ramp(away, RIDER_NEAR * 100.0, RIDER_FAR * 100.0, 600)
    clear = two(unreal.MaterialExpressionMax, beside, behind, 800)
    clear = two(unreal.MaterialExpressionMax, clear, node(unreal.MaterialExpressionConstant, 850, r=LEAST), 900)
    clear = two(unreal.MaterialExpressionMultiply, clear, ramp(away, LENS_NEAR * 100.0, LENS_FAR * 100.0, 950), 1150)

    # A fixed pattern of dots from the place of the pixel, with all values from 0 to 1.
    screen = node(unreal.MaterialExpressionScreenPosition, 1200)
    lines = node(unreal.MaterialExpressionDotProduct, 1300)
    link(screen, lines, "A", "PixelPosition")
    link(node(unreal.MaterialExpressionConstant2Vector, 1250, r=0.06711056, g=0.00583715), lines, "B")
    first = node(unreal.MaterialExpressionFrac, 1350)
    link(lines, first)
    large = node(unreal.MaterialExpressionMultiply, 1400, const_b=52.9829189)
    link(first, large, "A")
    dots = node(unreal.MaterialExpressionFrac, 1450)
    link(large, dots)
    more = two(unreal.MaterialExpressionSubtract, clear, dots, 1500)
    hard = node(unreal.MaterialExpressionMultiply, 1550, const_b=1000.0)
    link(more, hard, "A")
    shown = node(unreal.MaterialExpressionSaturate, 1600)
    link(hard, shown)

    # At its largest distance, a thing also goes away in dots.
    shown = two(unreal.MaterialExpressionMultiply, shown, far_dots(node, link, two, dots), 1620)
    if alpha is None:
        alpha, alpha_output = node(unreal.MaterialExpressionConstant, 1650, r=1.0), ""
    both = node(unreal.MaterialExpressionMultiply, 1700)
    link(shown, both, "A")
    link(alpha, both, "B", alpha_output)
    result = node(unreal.MaterialExpressionShadowReplace, 1750)
    link(both, result, "Default")
    link(alpha, result, "Shadow", alpha_output)
    if not Lib.connect_material_property(result, "", unreal.MaterialProperty.MP_OPACITY_MASK):
        raise RuntimeError("no link to the opacity mask")
