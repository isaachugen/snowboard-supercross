"""Makes two pictures to check the models: all models, and the rider poses from the C++ code.

    python Art/render_sheets.py OUTPUT_FOLDER [contact] [poses] [grabs]

It loads the exported .glb files, so it also tests the export. It needs a C++ compiler for the poses.
"""
import json
import math
import os
import subprocess
import sys
import tempfile

import bpy
from mathutils import Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "models")
FLIP = Matrix.Diagonal((1, -1, 1, 1))  # Unreal axes to Blender axes.
Meshes = {}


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


def stone(tree, shader, shade):
    uv = tree.nodes.new("ShaderNodeUVMap")
    size = tree.nodes.new("ShaderNodeVectorMath")
    size.operation = "SCALE"
    size.inputs["Scale"].default_value = 0.30
    tree.links.new(uv.outputs[0], size.inputs[0])
    color, normal = picture(tree, "rock_color"), picture(tree, "rock_normal", True)
    tree.links.new(size.outputs[0], color.inputs[0])
    tree.links.new(size.outputs[0], normal.inputs[0])
    tint = tree.nodes.new("ShaderNodeVertexColor")
    tint.layer_name = shade
    dark = mix_color(tree, 1.0, color.outputs[0], tint.outputs[0], "MULTIPLY")
    where = tree.nodes.new("ShaderNodeNewGeometry")
    parts = tree.nodes.new("ShaderNodeSeparateXYZ")
    tree.links.new(where.outputs["Normal"], parts.inputs[0])
    # Snow where the normal looks up. The rock picture makes the edge irregular.
    up = math_node(tree, "ADD", parts.outputs[2], math_node(tree, "MULTIPLY", split(tree, color.outputs[0])[0], -1.1))
    snow = math_node(tree, "MULTIPLY", math_node(tree, "SUBTRACT", up, 0.36), 7.0, clamp=True)
    relink(tree, mix_color(tree, snow, dark, (0.80, 0.85, 0.92, 1)), shader.inputs["Base Color"])
    tree.links.new(bend(tree, normal.outputs[0], 0.8), shader.inputs["Normal"])


def frozen(tree, shader, shade):
    where = tree.nodes.new("ShaderNodeNewGeometry")
    parts = tree.nodes.new("ShaderNodeSeparateXYZ")
    tree.links.new(where.outputs["Normal"], parts.inputs[0])
    sides = []
    for axes in ((1, 2), (0, 2)):
        mask = picture(tree, "ice_mask", True)
        tree.links.new(ground_uv(tree, 2.6, axes), mask.inputs[0])
        sides.append(mask.outputs[0])
    facing = math_node(tree, "GREATER_THAN", math_node(tree, "ABSOLUTE", parts.outputs[1], 0), math_node(tree, "ABSOLUTE", parts.outputs[0], 0))
    crack, cloud, bump = split(tree, mix_color(tree, facing, *sides))[:3]
    rim = tree.nodes.new("ShaderNodeLayerWeight")
    rim.inputs[0].default_value = 0.35
    pale = math_node(tree, "ADD", math_node(tree, "MULTIPLY", rim.outputs["Facing"], 0.75), math_node(tree, "MULTIPLY", crack, 0.55))
    pale = math_node(tree, "ADD", pale, math_node(tree, "MULTIPLY", cloud, 0.22), clamp=True)
    color = mix_color(tree, pale, (0.050, 0.170, 0.270, 1), (0.66, 0.82, 0.90, 1))
    tint = tree.nodes.new("ShaderNodeVertexColor")
    tint.layer_name = shade
    relink(tree, mix_color(tree, 1.0, color, tint.outputs[0], "MULTIPLY"), shader.inputs["Base Color"])
    tree.links.new(math_node(tree, "MULTIPLY_ADD", bump, 0.22, 0.05), shader.inputs["Roughness"])


def snow_ground(tree, shader):
    """Same as M_Snow, without the camera part of the sparkle."""
    near, far = picture(tree, "snow_pack", True), picture(tree, "snow_pack", True)
    tree.links.new(ground_uv(tree, 2.5), near.inputs[0])
    tree.links.new(ground_uv(tree, 17.3), far.inputs[0])
    ripple, fine = picture(tree, "snow_ripple", True), picture(tree, "snow_normal", True)
    tree.links.new(ground_uv(tree, 5.0), ripple.inputs[0])
    tree.links.new(ground_uv(tree, 1.7), fine.inputs[0])
    light = math_node(tree, "MULTIPLY", split(tree, near.outputs[0])[0], split(tree, far.outputs[0])[0])
    part = math_node(tree, "MULTIPLY", light, 4.0)
    part = math_node(tree, "SUBTRACT", part, 0.5, clamp=True)
    relink(tree, mix_color(tree, part, (0.66, 0.74, 0.85, 1), (0.87, 0.91, 0.96, 1)), shader.inputs["Base Color"])
    a, b = split(tree, ripple.outputs[0]), split(tree, fine.outputs[0])
    both = tree.nodes.new("ShaderNodeCombineColor")
    for k in range(2):
        # The middle of the two pictures.
        tree.links.new(math_node(tree, "ADD", math_node(tree, "MULTIPLY", a[k], 0.62), math_node(tree, "MULTIPLY", b[k], 0.38)), both.inputs[k])
    both.inputs[2].default_value = 0.98
    tree.links.new(bend(tree, both.outputs[0], 1.0, space="WORLD"), shader.inputs["Normal"])
    glint = math_node(tree, "MULTIPLY", split(tree, near.outputs[0])[2], 1.2)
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


def scene(sky=0.75, height=40, power=3.6, warm=(1, 1, 1)):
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
    # The same direction as in SlopeGameMode.cpp: 60 degrees to the right of +X.
    d = Vector((math.cos(math.radians(height)) * math.cos(math.radians(60)), -math.cos(math.radians(height)) * math.sin(math.radians(60)), -math.sin(math.radians(height))))
    sun.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    ground = bpy.data.meshes.new("Ground")
    ground.from_pydata([(-400, -400, 0), (400, -400, 0), (400, 400, 0), (-400, 400, 0)], [], [(0, 1, 2, 3)])
    white = bpy.data.materials.new("Ground")
    white.use_nodes = True
    next(n for n in white.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.78, 0.83, 0.90, 1)
    snow_ground(white.node_tree, next(n for n in white.node_tree.nodes if n.type == "BSDF_PRINCIPLED"))
    ground.materials.append(white)
    s.collection.objects.link(bpy.data.objects.new("Ground", ground))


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


def pose_sheet(path, names, columns, wide):
    """Two rows for each group of poses: first from the front (chest side), then from behind, as in the game."""
    scene()
    everything = {p["name"]: p for p in poses()}
    tilt = 20.0  # Camera angle, degrees down.
    down = 2.75  # Height of one row in the picture, metres.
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
    middle = Vector((-(row - 1) * deep / 2, 0, 0.75))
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


def main():
    out = os.path.abspath(sys.argv[1])
    what = sys.argv[2:] or ["contact", "poses", "grabs"]
    os.makedirs(out, exist_ok=True)
    if "contact" in what:
        contact(os.path.join(out, "contact-sheet.png"))
    if "poses" in what:
        pose_sheet(os.path.join(out, "poses.png"), ["ride", "carve right", "carve left", "tuck", "crouch", "charge right", "charge left", "charge flip",
                   "air", "spin right", "spin left", "flip", "before landing", "landing", "rail", "crash"], 8, 2.1)
    if "grabs" in what:
        pose_sheet(os.path.join(out, "poses-grabs.png"), ["Mute", "Indy", "Melon", "Stalefish", "Nose", "Tail", "Method"], 4, 2.2)


if __name__ == "__main__":
    main()
