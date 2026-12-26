"""Makes two pictures to check the models: all models, and the rider poses from the C++ code.

    python Art/render_sheets.py OUTPUT_FOLDER [contact] [poses] [grabs] [signature] [game] [wall] [mountain] [levels] [ice-front] [ice-back]

It loads the exported .glb files, so it also tests the export. It needs a C++ compiler for the poses.
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile

import bpy
from mathutils import Matrix, Quaternion, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "models")
FLIP = Matrix.Diagonal((1, -1, 1, 1))  # Unreal axes to Blender axes.
Meshes = {}
Light = {"to": (1, 0, 0), "color": (1, 1, 1)}  # The sun of the scene, for the light in the ice.


def mesh_of(name):
    if name not in Meshes:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(MODELS, name + ".glb"))
        new = [o for o in bpy.data.objects if o not in before]
        obj = next(o for o in new if o.type == "MESH")
        mesh = obj.data
        mesh.transform(obj.matrix_world)
        shade = mesh.color_attributes[0].name if mesh.color_attributes else None
        for m in mesh.materials:
            multiply_shade(m, shade)
        Meshes[name] = mesh
        for o in new:
            bpy.data.objects.remove(o)
    return Meshes[name]


def multiply_shade(m, shade):
    """The importer can leave out the vertex colour. Unreal multiplies it, so do the same here."""
    tree = m.node_tree
    shader = next(n for n in tree.nodes if n.type == "BSDF_PRINCIPLED")
    socket = shader.inputs["Base Color"]
    slot = m.name.split(".")[0]
    if slot in ("Branch", "FarTree"):
        textured(m, shader, "tree" if slot == "Branch" else "far", shade)
        return
    if slot in CLOTH:
        cloth(tree, shader)
    elif slot == "Rock":
        stone(tree, shader, shade)
        return
    elif slot == "Ice":
        frozen(tree, shader, shade)
        return
    if shade is None or socket.is_linked:
        return
    color = tree.nodes.new("ShaderNodeVertexColor")
    color.layer_name = shade
    mix = tree.nodes.new("ShaderNodeVectorMath")
    mix.operation = "MULTIPLY"
    mix.inputs[1].default_value = socket.default_value[:3]
    tree.links.new(color.outputs[0], mix.inputs[0])
    tree.links.new(mix.outputs[0], socket)


def math_node(tree, kind, a, b=0.5, c=None, clamp=False):
    made = tree.nodes.new("ShaderNodeMath")
    made.operation, made.use_clamp = kind, clamp
    for index, value in enumerate((a, b, c)):
        if value is None:
            continue
        if isinstance(value, (int, float)):
            made.inputs[index].default_value = value
        else:
            tree.links.new(value, made.inputs[index])
    return made.outputs[0]


def mix_color(tree, part, a, b, kind="MIX"):
    made = tree.nodes.new("ShaderNodeMix")
    made.data_type, made.blend_type = "RGBA", kind
    sockets = [i for i in made.inputs if i.enabled]
    for socket, value in zip(sockets, (part, a, b)):
        if isinstance(value, (int, float, tuple)):
            socket.default_value = value
        else:
            tree.links.new(value, socket)
    return next(o for o in made.outputs if o.enabled)


def relink(tree, source, socket):
    for old in list(socket.links):
        tree.links.remove(old)
    tree.links.new(source, socket)


def ground_uv(tree, size, axes=(0, 1)):
    """Position in the world divided by the size of the picture, as in Unreal."""
    place_node = tree.nodes.new("ShaderNodeNewGeometry")
    parts = tree.nodes.new("ShaderNodeSeparateXYZ")
    tree.links.new(place_node.outputs["Position"], parts.inputs[0])
    both = tree.nodes.new("ShaderNodeCombineXYZ")
    for index, axis in enumerate(axes):
        tree.links.new(math_node(tree, "DIVIDE", parts.outputs[axis], size), both.inputs[index])
    return both.outputs[0]


def split(tree, source):
    parts = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(source, parts.inputs[0])
    return parts.outputs


def bend(tree, source, strength, uv=None, space="TANGENT"):
    """A normal picture with the DirectX direction."""
    r, g, b = split(tree, source)[:3]
    turned = tree.nodes.new("ShaderNodeCombineColor")
    tree.links.new(r, turned.inputs[0])
    tree.links.new(math_node(tree, "SUBTRACT", 1.0, g), turned.inputs[1])
    tree.links.new(b, turned.inputs[2])
    made = tree.nodes.new("ShaderNodeNormalMap")
    made.space = space
    made.inputs["Strength"].default_value = strength
    tree.links.new(turned.outputs[0], made.inputs["Color"])
    return made.outputs[0]


CLOTH = ("Jacket", "Panel", "Trousers", "Tube")


def cloth(tree, shader):
    tree.links.new(bend(tree, picture(tree, "cloth_normal", True).outputs[0], 0.55), shader.inputs["Normal"])
    shader.inputs["Sheen Weight"].default_value = 0.15


def xyz(tree, source):
    parts = tree.nodes.new("ShaderNodeSeparateXYZ")
    tree.links.new(source, parts.inputs[0])
    return parts.outputs


def total(tree, *values):
    made = values[0]
    for value in values[1:]:
        made = math_node(tree, "ADD", made, value)
    return made


def times(tree, *values):
    made = values[0]
    for value in values[1:]:
        made = math_node(tree, "MULTIPLY", made, value)
    return made


def limited(tree, source, gain, shift):
    return math_node(tree, "MULTIPLY_ADD", source, gain, shift, clamp=True)


class Walls:
    """The same as in Scripts/make_materials.py."""

    def __init__(self, tree, inside=0.0, bent=False):
        self.tree = tree
        where = tree.nodes.new("ShaderNodeNewGeometry")
        place_out = where.outputs["Position"]
        if inside:
            back = tree.nodes.new("ShaderNodeVectorMath")
            back.operation = "MULTIPLY_ADD"
            back.inputs[1].default_value = (-inside,) * 3
            tree.links.new(where.outputs["Incoming"], back.inputs[0])
            tree.links.new(place_out, back.inputs[2])
            place_out = back.outputs[0]
        self.place = xyz(tree, place_out)
        self.normal = xyz(tree, where.outputs["Normal"])
        self.height = self.bent_height() if bent else self.place[2]
        self.face = limited(tree, math_node(tree, "ABSOLUTE", self.normal[0], 0), 5.0, -2.9)

    def bent_height(self):
        tree = self.tree
        wave = lambda value: math_node(tree, "SINE", times(tree, value, 2 * math.pi), 0)
        x, y, z = self.place[0], times(tree, self.place[1], -1.0), self.place[2]
        first = wave(total(tree, times(tree, x, 1 / 520), times(tree, wave(times(tree, y, 1 / 370)), 0.3)))
        second = wave(times(tree, y, 1 / 290))
        block = total(tree, times(tree, x, 1 / 90), times(tree, y, 1 / 140), times(tree, wave(times(tree, z, 1 / 200)), 0.2))
        jump = wave(times(tree, math_node(tree, "FLOOR", block, 0), 0.37))
        return total(tree, z, times(tree, first, 17.0), times(tree, second, 10.0), times(tree, jump, 14.0))

    def both(self, name, size, tall=None):
        made = []
        for axis in (1, 0):
            uv = self.tree.nodes.new("ShaderNodeCombineXYZ")
            self.tree.links.new(times(self.tree, self.place[axis], 1 / size), uv.inputs[0])
            self.tree.links.new(times(self.tree, self.height, 1 / (tall or size)), uv.inputs[1])
            node = picture(self.tree, name, True)
            self.tree.links.new(uv.outputs[0], node.inputs[0])
            made.append(node.outputs[0])
        return made

    def color(self, name, size, tall=None):
        a, b = self.both(name, size, tall)
        return split(self.tree, mix_color(self.tree, self.face, b, a))

    def slope(self, name, size):
        tree = self.tree
        a, b = (split(tree, side) for side in self.both(name, size))
        num = lambda v: math_node(tree, "MULTIPLY_ADD", v, 2.0, -1.0)
        both = tree.nodes.new("ShaderNodeCombineXYZ")
        tree.links.new(times(tree, num(b[0]), math_node(tree, "SUBTRACT", 1.0, self.face)), both.inputs[0])
        tree.links.new(times(tree, num(a[0]), self.face), both.inputs[1])
        up = total(tree, times(tree, num(a[1]), self.face), times(tree, num(b[1]), math_node(tree, "SUBTRACT", 1.0, self.face)))
        tree.links.new(times(tree, up, -1.0), both.inputs[2])
        return both.outputs[0]


def bent_normal(tree, shader, slope, part=1.0):
    where = tree.nodes.new("ShaderNodeNewGeometry")
    made = tree.nodes.new("ShaderNodeVectorMath")
    made.operation = "MULTIPLY_ADD"
    tree.links.new(slope, made.inputs[0])
    spread = tree.nodes.new("ShaderNodeCombineXYZ")
    for socket in spread.inputs:
        if isinstance(part, float):
            socket.default_value = part
        else:
            tree.links.new(part, socket)
    tree.links.new(spread.outputs[0], made.inputs[1])
    tree.links.new(where.outputs["Normal"], made.inputs[2])
    unit = tree.nodes.new("ShaderNodeVectorMath")
    unit.operation = "NORMALIZE"
    tree.links.new(made.outputs[0], unit.inputs[0])
    relink(tree, unit.outputs[0], shader.inputs["Normal"])


def grey(tree, value, color):
    """color x number"""
    made = tree.nodes.new("ShaderNodeVectorMath")
    made.operation = "SCALE"
    made.inputs[0].default_value = color
    tree.links.new(value, made.inputs["Scale"])
    return made.outputs[0]


COVER_UP, COVER_GULLY, COVER_SHIFT = 8.0, 2.3, -3.65
STONE = (0.104, 0.106, 0.120)


def stone(tree, shader, shade):
    walls = Walls(tree)
    layers = walls.color("cliff", 4.2)
    tint = tree.nodes.new("ShaderNodeVertexColor")
    tint.layer_name = shade
    dark = mix_color(tree, 1.0, grey(tree, times(tree, layers[0], 2.0), STONE), tint.outputs[0], "MULTIPLY")
    snow = total(tree, times(tree, layers[1], 0.9), limited(tree, walls.normal[2], 3.0, -1.65), times(tree, layers[0], -0.5))
    snow = limited(tree, snow, 5.0, -1.0)
    relink(tree, mix_color(tree, snow, dark, (0.80, 0.85, 0.92, 1)), shader.inputs["Base Color"])
    bent_normal(tree, shader, walls.slope("cliff_normal", 4.2), math_node(tree, "SUBTRACT", 1.0, snow))
    shader.inputs["Roughness"].default_value = 0.86


def frozen(tree, shader, shade):
    """M_Ice. Cycles has no Subsurface model of Unreal, so a translucent layer shows the light from behind."""
    walls = Walls(tree)
    top, deep = walls.color("ice_mask", 5.2), Walls(tree, 0.35).color("ice_mask", 6.4)
    tint = tree.nodes.new("ShaderNodeVertexColor")
    tint.layer_name = shade
    layer = tree.nodes.new("ShaderNodeLayerWeight")
    layer.inputs[0].default_value = 0.5
    rim = math_node(tree, "POWER", layer.outputs["Facing"], 2.5)
    thin = total(tree, math_node(tree, "SUBTRACT", 1.0, tint.outputs["Alpha"]), times(tree, rim, 0.60), times(tree, deep[1], 0.55))
    thin = limited(tree, thin, 1.0, -0.20)
    pale = total(tree, times(tree, rim, 0.55), times(tree, top[0], 0.34), times(tree, deep[0], 0.16), times(tree, deep[2], 0.12), times(tree, thin, 0.22))
    inner = mix_color(tree, deep[1], (0.055, 0.125, 0.165, 1), (0.190, 0.320, 0.370, 1))
    color = mix_color(tree, limited(tree, pale, 1.0, 0.0), inner, (0.70, 0.84, 0.88, 1))
    color = mix_color(tree, 1.0, color, tint.outputs[0], "MULTIPLY")
    frost = limited(tree, total(tree, limited(tree, walls.normal[2], 2.6, -0.95), times(tree, top[1], 0.7)), 2.6, -1.35)
    relink(tree, mix_color(tree, frost, color, (0.82, 0.88, 0.95, 1)), shader.inputs["Base Color"])
    tree.links.new(total(tree, math_node(tree, "MULTIPLY_ADD", top[1], 0.20, 0.04), times(tree, frost, 0.55)), shader.inputs["Roughness"])

    # through_ice()
    where = tree.nodes.new("ShaderNodeNewGeometry")

    def facing(source):
        made = tree.nodes.new("ShaderNodeVectorMath")
        made.operation = "DOT_PRODUCT"
        tree.links.new(where.outputs[source], made.inputs[0])
        made.inputs[1].default_value = Light["to"]
        return made.outputs["Value"]
    halo = limited(tree, facing("Incoming"), -1.0, 0.0)
    passing = total(tree, times(tree, halo, halo, 0.60), times(tree, limited(tree, facing("Normal"), -0.55, 0.40), 0.55))
    glow = mix_color(tree, limited(tree, thin, 2.0, 0.0), (0.020, 0.120, 0.180, 1), (0.130, 0.480, 0.560, 1))
    glow = mix_color(tree, limited(tree, thin, 2.0, -1.0), glow, (0.640, 0.960, 0.930, 1))
    detail = total(tree, times(tree, deep[0], 1.2), times(tree, top[0], 0.60), times(tree, deep[2], 0.6), 0.75)
    bright = tuple(min(1.4, 0.318 * c) for c in Light["color"]) + (1,)
    relink(tree, mix_color(tree, 1.0, glow, bright, "MULTIPLY"), shader.inputs["Emission Color"])
    relink(tree, times(tree, passing, detail, math_node(tree, "MULTIPLY_ADD", frost, -0.75, 1.0)), shader.inputs["Emission Strength"])

    # A little of the Subsurface model of Unreal.
    back = tree.nodes.new("ShaderNodeBsdfTranslucent")
    tree.links.new(mix_color(tree, thin, (0.020, 0.090, 0.140, 1), (0.40, 0.66, 0.66, 1)), back.inputs[0])
    both = tree.nodes.new("ShaderNodeMixShader")
    tree.links.new(times(tree, thin, 0.25, math_node(tree, "SUBTRACT", 1.0, frost)), both.inputs[0])
    tree.links.new(shader.outputs[0], both.inputs[1])
    tree.links.new(back.outputs[0], both.inputs[2])
    end = next(n for n in tree.nodes if n.type == "OUTPUT_MATERIAL")
    relink(tree, both.outputs[0], end.inputs[0])


def snow_ground(tree, shader, rock=None):
    """Same as M_Snow, without the camera part of the sparkle. Rock: name of the colour layer with the rock in alpha."""
    near, far = picture(tree, "snow_pack", True), picture(tree, "snow_pack", True)
    tree.links.new(ground_uv(tree, 2.5), near.inputs[0])
    tree.links.new(ground_uv(tree, 17.3), far.inputs[0])
    ripple, fine = picture(tree, "snow_ripple", True), picture(tree, "snow_normal", True)
    tree.links.new(ground_uv(tree, 5.0), ripple.inputs[0])
    tree.links.new(ground_uv(tree, 1.7), fine.inputs[0])
    light = times(tree, split(tree, near.outputs[0])[0], split(tree, far.outputs[0])[0])
    white = mix_color(tree, limited(tree, light, 4.0, -0.5), (0.80 * 0.80, 0.84 * 0.87, 0.90 * 0.97, 1), (0.80 * 1.08, 0.84 * 1.08, 0.90 * 1.08, 1))
    a, b = split(tree, ripple.outputs[0]), split(tree, fine.outputs[0])
    slope = tree.nodes.new("ShaderNodeCombineXYZ")
    for k in range(2):
        made = total(tree, math_node(tree, "MULTIPLY_ADD", a[k], 2.0, -1.0), times(tree, math_node(tree, "MULTIPLY_ADD", b[k], 2.0, -1.0), 0.45))
        tree.links.new(made, slope.inputs[k])
    glint = times(tree, split(tree, near.outputs[0])[2], 1.2)
    slope, color = slope.outputs[0], white
    if rock:
        walls = Walls(tree, bent=True)
        small, large = walls.color("cliff", 8.0), walls.color("cliff", 140.0)
        dark = grey(tree, times(tree, small[0], large[0], 4.0), STONE)
        gully = walls.color("ice_mask", 110.0, 240.0)
        cover = limited(tree, total(tree, times(tree, walls.normal[2], COVER_UP), times(tree, gully[1], COVER_GULLY),
                                    times(tree, small[1], 0.35), times(tree, large[1], 0.9)), 1.0, COVER_SHIFT)
        amount = tree.nodes.new("ShaderNodeVertexColor")
        amount.layer_name = rock
        rocky = limited(tree, total(tree, times(tree, amount.outputs["Alpha"], 1.1), times(tree, cover, -1.2)), 5.0, 0.0)
        color = mix_color(tree, rocky, white, dark)
        slope = mix_color(tree, rocky, slope, walls.slope("cliff_normal", 8.0))
        glint = times(tree, glint, math_node(tree, "SUBTRACT", 1.0, rocky))
    relink(tree, color, shader.inputs["Base Color"])
    bent_normal(tree, shader, slope)
    tree.links.new(glint, shader.inputs["Emission Strength"])
    shader.inputs["Emission Color"].default_value = (1, 1, 1, 1)
    shader.inputs["Roughness"].default_value = 0.65


def picture(tree, name, data=False):
    made = tree.nodes.new("ShaderNodeTexImage")
    made.image = bpy.data.images.load(os.path.join(HERE, "textures", name + ".jpg"), check_existing=True)
    made.image.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return made


def textured(m, shader, name, shade):
    """Same as M_Tree in Scripts/make_materials.py: colour x vertex colour, and a hard mask."""
    tree = m.node_tree
    m.use_backface_culling = False
    color, mask = picture(tree, name + "_color"), picture(tree, name + "_mask", True)
    tint = tree.nodes.new("ShaderNodeVertexColor")
    tint.layer_name = shade
    mix = tree.nodes.new("ShaderNodeVectorMath")
    mix.operation = "MULTIPLY"
    tree.links.new(color.outputs[0], mix.inputs[0])
    tree.links.new(tint.outputs[0], mix.inputs[1])
    for old in list(shader.inputs["Base Color"].links) + list(shader.inputs["Alpha"].links):
        tree.links.remove(old)
    tree.links.new(mix.outputs[0], shader.inputs["Base Color"])
    cut = tree.nodes.new("ShaderNodeMath")
    cut.operation = "GREATER_THAN"
    cut.inputs[1].default_value = 0.33
    tree.links.new(mask.outputs[0], cut.inputs[0])
    tree.links.new(cut.outputs[0], shader.inputs["Alpha"])


def place(name, matrix):
    """The matrix uses Unreal axes in metres."""
    obj = bpy.data.objects.new(name, mesh_of(name))
    bpy.context.scene.collection.objects.link(obj)
    obj.matrix_world = FLIP @ matrix @ FLIP
    return obj


def at(x, y, z=0.0, yaw=0.0, scale=(1, 1, 1)):
    if isinstance(scale, (int, float)):
        scale = (scale,) * 3
    return Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Diagonal((*scale, 1))


def label(text, x, y, size, z=0.003):
    """Text on the ground for a camera that looks toward +X."""
    curve = bpy.data.curves.new(text, "FONT")
    curve.body = text
    curve.size = size
    curve.align_x = "CENTER"
    obj = bpy.data.objects.new(text, curve)
    bpy.context.scene.collection.objects.link(obj)
    obj.matrix_world = Matrix.Translation((x, -y, z)) @ Matrix.Rotation(math.radians(-90), 4, "Z")
    ink = bpy.data.materials.get("Ink") or bpy.data.materials.new("Ink")
    ink.use_nodes = True
    next(n for n in ink.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.03, 0.04, 0.07, 1)
    curve.materials.append(ink)


def scene(sky=0.75, height=40, power=3.6, warm=(1, 1, 1), side=60):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    Meshes.clear()
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.render.threads_mode = "FIXED"
    s.render.threads = 2
    s.cycles.transparent_max_bounces = 16
    s.cycles.samples = 40
    s.cycles.use_denoising = True
    s.view_settings.view_transform = "AgX"
    s.view_settings.look = "AgX - Medium High Contrast"
    world = bpy.data.worlds.new("Sky")
    s.world = world
    world.use_nodes = True
    back = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    back.inputs[0].default_value = (0.36, 0.52, 0.78, 1)
    back.inputs[1].default_value = sky
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = power
    sun.data.color = warm
    sun.data.angle = 0.02
    s.collection.objects.link(sun)
    # The same direction as in SlopeGameMode.cpp: side = degrees to the right of +X.
    d = Vector((math.cos(math.radians(height)) * math.cos(math.radians(side)), -math.cos(math.radians(height)) * math.sin(math.radians(side)), -math.sin(math.radians(height))))
    sun.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    Light["to"], Light["color"] = tuple(-d), tuple(power * c for c in warm)
    ground = bpy.data.meshes.new("Ground")
    ground.from_pydata([(-400, -400, 0), (400, -400, 0), (400, 400, 0), (-400, 400, 0)], [], [(0, 1, 2, 3)])
    white = bpy.data.materials.new("Ground")
    white.use_nodes = True
    next(n for n in white.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.78, 0.83, 0.90, 1)
    snow_ground(white.node_tree, next(n for n in white.node_tree.nodes if n.type == "BSDF_PRINCIPLED"))
    ground.materials.append(white)
    s.collection.objects.link(bpy.data.objects.new("Ground", ground))


def grid(name, columns, rows, point, material_of, shade=None):
    """A sheet for the preview only. point(u, v) gives a place in Unreal axes, shade(place, normal) the colour with alpha."""
    points = [point(i / columns, k / rows) for k in range(rows + 1) for i in range(columns + 1)]
    faces = [(k * (columns + 1) + i, k * (columns + 1) + i + 1, (k + 1) * (columns + 1) + i + 1, (k + 1) * (columns + 1) + i) for k in range(rows) for i in range(columns)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([(x, -y, z) for x, y, z in points], [], [f[::-1] for f in faces])
    for poly in mesh.polygons:
        poly.use_smooth = True
    layer = mesh.color_attributes.new("Shade", "FLOAT_COLOR", "POINT")
    for i, v in enumerate(mesh.vertices):
        layer.data[i].color = shade(v.co, v.normal) if shade else (1, 1, 1, 1)
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    material_of(made.node_tree, next(n for n in made.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), "Shade")
    mesh.materials.append(made)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def land(course, x, side, size, step):
    """The real land of a course (CourseMesh.h) with its snow colours and rock amount. Returns its points."""
    with tempfile.TemporaryDirectory() as folder:
        tool = os.path.join(folder, "dump")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O2", os.path.join(HERE, "terrain_dump.cpp"), "-o", tool], check=True)
        data = subprocess.run([tool, *map(str, (course, x, side, size, step))], check=True, capture_output=True).stdout
    n = int.from_bytes(data[:4], "little")
    rows = [struct.unpack_from("<10f", data, 4 + 40 * k) for k in range((n + 1) ** 2)]
    look_up = lambda u, v: rows[round(v * n) * (n + 1) + round(u * n)]
    made = grid("Land", n, n, lambda u, v: look_up(u, v)[:3], lambda tree, shader, name: snow_ground(tree, shader, name))
    layer = made.data.color_attributes["Shade"]
    for k, row in enumerate(rows):
        layer.data[k].color = (row[6] / 0.80, row[7] / 0.84, row[8] / 0.90, row[9])
    return rows


def ice_wall(x, y0, y1, height):
    """An ice wall with icicles, like the ones in SnowField.cpp."""
    def point(u, v):
        y, z = y0 + (y1 - y0) * u, height * v
        return x + 1.6 * v ** 2 * -1 + 0.8 * noise.noise(Vector((y * 0.5, z * 0.35, 2))) + 0.25 * noise.noise(Vector((y * 1.7, z * 1.1, 5))), y, z
    grid("Wall", 160, 60, point, frozen)
    for k in range(int((y1 - y0) / 0.7)):
        y, length = y0 + 0.3 + k * 0.7 + 0.2 * math.sin(k * 5.1), 0.7 + 1.1 * abs(math.sin(k * 2.3))
        wide = 0.05 + length * 0.05
        def cone(u, v, y=y, length=length, wide=wide):
            a = 2 * math.pi * u
            far = wide * (1 - v) ** 0.8
            return x - 1.75 + far * math.cos(a), y + far * math.sin(a), height - length * v
        # In Unreal the small object radius makes them thin.
        grid("Icicle", 14, 10, cone, frozen, lambda p, n, part=min(1, length / 4.4): (1, 1, 1, part))


def shoot(path, eye, target, lens, width, height, ortho=None):
    s = bpy.context.scene
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    s.collection.objects.link(camera)
    camera.data.lens = lens
    camera.data.clip_end = 2000
    if ortho:
        camera.data.type = "ORTHO"
        camera.data.ortho_scale = ortho
    eye, target = Vector((eye[0], -eye[1], eye[2])), Vector((target[0], -target[1], target[2]))
    camera.location = eye
    camera.rotation_euler = (target - eye).to_track_quat("-Z", "Y").to_euler()
    s.camera = camera
    s.render.resolution_x, s.render.resolution_y = width, height
    s.render.resolution_percentage = int(os.environ.get("PERCENT", 100))  # Less for a fast draft.
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("Made", path)


def poses():
    with tempfile.TemporaryDirectory() as folder:
        tool = os.path.join(folder, "dump")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Wshadow", os.path.join(HERE, "pose_dump.cpp"), "-o", tool], check=True)
        return json.loads(subprocess.run([tool], check=True, capture_output=True, text=True).stdout)


def rider(pose, base):
    for name, x, y, z, qx, qy, qz, qw in pose["parts"]:
        # Same formula in Unreal: a FQuat turns the numbers of a vector in the same way.
        place(name, base @ Matrix.Translation((x, y, z)) @ Quaternion((qw, qx, qy, qz)).to_matrix().to_4x4())


def crash_base(pose, base):
    """SnowRiderPawn turns the whole pawn on its side in a crash: FRotator roll 90 around 20 cm."""
    if pose["name"] != "crash":
        return base
    middle = Matrix.Translation((0, 0, 0.20))
    return base @ middle @ Matrix.Rotation(math.radians(-90), 4, "X") @ middle.inverted()


def pose_sheet(path, names, columns, wide, down=2.75, middle_up=0.75):
    """down is the height of one row in metres. Two rows for each group of poses: first from the front (chest side), then from behind, as in the game."""
    scene()
    everything = {p["name"]: p for p in poses()}
    tilt = 20.0  # Camera angle, degrees down.
    deep = down / math.sin(math.radians(tilt))
    row = 0
    for first in range(0, len(names), columns):
        for yaw in (62, 0):
            for i, name in enumerate(names[first:first + columns]):
                x, y = -row * deep, (i - (columns - 1) / 2) * wide
                pose = everything[name]
                lift = 0.35 if name in ("air", "spin right", "spin left", "flip") or name[0].isupper() else 0.0
                rider(pose, crash_base(pose, at(x, y, lift, yaw)))
                label(name if yaw else name + ", rear", x - 1.35, y, 0.20)
            row += 1
    high = down * row
    eye = Vector((-math.cos(math.radians(tilt)), 0, math.sin(math.radians(tilt)))) * (60 + deep * row)
    middle = Vector((-(row - 1) * deep / 2, 0, middle_up))
    width = columns * wide + 0.3
    pixels = 2000
    bpy.context.scene.cycles.samples = 24
    shoot(path, middle + eye, middle, 50, pixels, int(pixels * high / width), ortho=max(width, high))


def contact(path):
    scene()
    # Large objects in the back.
    place("finish_arch", at(62, 0))
    place("start_gate", at(36, -23, 0, 0))
    row = [("tree_a", 3.6), ("tree_b", 9.0), ("tree_c", 14.2), ("ice_a", 20.0), ("ice_b", 26.0), ("ice_c", 32.0)]
    for name, y in row:
        place(name, at(26, y + 1, 0, 25))
    for name, y in (("rock_a", -13.0), ("rock_b", -7.5), ("rock_c", -2.4)):
        place(name, at(10, y, 0, 20))
    place("marker_edge", at(8, 2.4))
    place("marker_ramp", at(8, 5.4))
    # One rail: a stretched bar with posts.
    place("rail_bar", at(8, 12.0, 0.95, 65, (7, 1, 1)))
    for k in (-3.2, -1.1, 1.1, 3.2):
        c, s = math.cos(math.radians(65)), math.sin(math.radians(65))
        place("rail_post", at(8 + k * c, 12.0 + k * s, 0.90, 65, (1, 1, 1.2)))
    shoot(path.replace(".png", "-course.png"), (-24, 0, 11), (24, 0, 4.6), 30, 2000, 1050)

    # Small objects in a second picture.
    scene()
    parts = ["rider_head", "rider_torso", "rider_pelvis", "rider_upper_arm", "rider_lower_arm", "rider_hand_l", "rider_hand_r", "rider_upper_leg", "rider_lower_leg", "rider_boot"]
    with open(os.path.join(MODELS, "models.json"), encoding="utf-8") as file:
        info = json.load(file)["models"]
    y = -2.35
    for name in parts:
        place(name, at(0, y, 0.12 - info[name]["min"][2] / 100, 150))
        label(name.replace("rider_", ""), -0.42, y, 0.085)
        y += 0.42
    board = at(0.35, 2.6) @ Matrix.Translation((0, 0, 0.9)) @ Matrix.Rotation(math.radians(-78), 4, "Y") @ Matrix.Rotation(math.radians(180), 4, "Z")
    place("board", board)
    everything = {p["name"]: p for p in poses()}
    rider(everything["ride"], at(1.9, -1.9, 0, 60))
    rider(everything["ride"], at(1.9, 0.0, 0, 0))
    rider(everything["tuck"], at(1.9, 1.75, 0, 40))
    shoot(path.replace(".png", "-rider.png"), (-6, 0.15, 2.3), (0.6, 0.15, 0.72), 38, 2000, 1050)


WARM = (1.0, 0.93, 0.84)


def scan(name, matrix):
    """One model from Art/scans, with its own pictures."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "scans", name + ".glb"))
    for made in set(bpy.data.objects) - before:
        if made.parent is None:
            made.matrix_world = matrix @ made.matrix_world


def look(kind, path):
    """The materials in a low sun, from the height of the game camera."""
    samples = 16
    if kind == "wall":
        # The nearest high rock beside Blue Hollow, to see if the picture repeats.
        scene(0.6, 22, 4.2, WARM)
        bpy.data.objects.remove(bpy.data.objects["Ground"])
        rows = land(2, 1050, -20, 400, 2)
        x, y, z = min(rows, key=lambda r: math.hypot(r[0] - 1200, r[1] - rows[0][1] - 45))[:3]
        view = (x, y, z + 5), (x + 30, y + 60, z + 45), 26
    elif kind == "game":
        scene(0.7, 22, 4.2, WARM)
        everything = {p["name"]: p for p in poses()}
        for name, base in (("ride", at(0, 0, 0, 0)), ("carve right", at(1.5, 2.6, 0, -20)), ("Indy", at(2, -2.8, 0.8, -40))):
            rider(everything[name], base)
        for name, x, y, size in (("fir_tall", 15, -9, 0.8), ("fir_mid", 18, 8.5, 1.1), ("fir_mid", 27, 15, 0.9), ("fir_tall", 34, -15, 0.9)):
            scan(name, at(x, y, 0, 0) @ Matrix.Scale(size, 4))
        for name, x, y, yaw in (("rock_a", 9, 5.5, 40), ("rock_c", 12, -5, 0), ("ice_a", 24, 2.5, 10), ("ice_c", 22, -3, 50)):
            place(name, at(x, y, 0, yaw))
        view = (-5.0, 0, 2.3), (3, 0, 1.0), 24
    elif kind == "mountain":
        scene(0.6, 22, 4.2, WARM)
        # The right side of Blue Hollow, seen from the left side of the valley. The land keeps its position.
        bpy.data.objects.remove(bpy.data.objects["Ground"])
        rows = land(2, 700, -330, 1300, 5)
        near = lambda x, y: min(rows, key=lambda r: math.hypot(r[0] - x, r[1] - rows[0][1] - y))[:3]
        x, y, z = near(1180, 40)
        view = (x, y, z + 6), (x + 6, y + 40, z + 6), 26
    elif kind == "levels":
        # Each tree at three detail levels, at the distance where the level starts.
        scene(0.7, 22, 4.2, WARM)
        for k, name in enumerate(("tree_a", "tree_b", "tree_c")):
            for part, far, shift in (("", 16, -8.5), ("_lod1", 32, 0), ("_lod2", 75, 24)):
                place(name + part, at(far, shift + (k - 1) * 5.2 * (far / 16) ** 0.35, 0, 30 + 50 * k))
        for k, (name, size) in enumerate((("fir_tall_far", 0.8), ("fir_mid_far", 1.1))):
            scan(name, at(75, 42 + k * 8, 0, 0) @ Matrix.Scale(size, 4))
        view = (0, 0, 2.6), (30, 0, 7.0), 24
    else:
        scene(0.6, 20, 4.4, WARM, 20 if kind == "ice-front" else 165)
        ice_wall(11, 1.5, 12, 5.2)
        for name, x, y, yaw in (("ice_a", 13, -3.2, 10), ("ice_c", 9, -7.2, 50), ("ice_b", 20, -10, 0)):
            place(name, at(x, y, 0, yaw))
        view = (0, 0, 2.2), (11, 0, 3.3), 24
    bpy.context.scene.cycles.samples = samples
    shoot(path, *view, 1400, 788)


def main():
    out = os.path.abspath(sys.argv[1])
    looks = ("game", "wall", "mountain", "levels", "ice-front", "ice-back")
    what = sys.argv[2:] or ["contact", "poses", "grabs", *looks]
    os.makedirs(out, exist_ok=True)
    for kind in looks:
        if kind in what:
            look(kind, os.path.join(out, f"look-{kind}.png"))
    if "contact" in what:
        contact(os.path.join(out, "contact-sheet.png"))
    if "poses" in what:
        pose_sheet(os.path.join(out, "poses.png"), ["ride", "carve right", "carve left", "tuck", "crouch", "charge right", "charge left", "charge flip",
                   "air", "spin right", "spin left", "flip", "before landing", "landing", "switch", "crash"], 8, 2.1)
    if "grabs" in what:
        pose_sheet(os.path.join(out, "poses-grabs.png"), ["Mute", "Indy", "Melon", "Stalefish", "Nose Grab", "Tail Grab", "Method", "rail",
                   "boardslide right", "boardslide left", "nose press", "tail press"], 6, 2.2)
    if "signature" in what:
        pose_sheet(os.path.join(out, "poses-signature.png"), ["CORNICE BREAKER", "WHITEOUT", "POLAR TWIST"], 3, 4.4, 4.4, 1.5)


if __name__ == "__main__":
    main()
