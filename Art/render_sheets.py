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
    if shade is None or socket.is_linked:
        return
    color = tree.nodes.new("ShaderNodeVertexColor")
    color.layer_name = shade
    mix = tree.nodes.new("ShaderNodeVectorMath")
    mix.operation = "MULTIPLY"
    mix.inputs[1].default_value = socket.default_value[:3]
    tree.links.new(color.outputs[0], mix.inputs[0])
    tree.links.new(mix.outputs[0], socket)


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


def scene(sky=0.75):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    Meshes.clear()
    s = bpy.context.scene
    s.render.engine = "CYCLES"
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
    sun.data.energy = 3.6
    sun.data.angle = 0.02
    s.collection.objects.link(sun)
    # The same direction as in SlopeGameMode.cpp: 40 degrees down, 60 degrees to the right of +X.
    d = Vector((math.cos(math.radians(40)) * math.cos(math.radians(60)), -math.cos(math.radians(40)) * math.sin(math.radians(60)), -math.sin(math.radians(40))))
    sun.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    ground = bpy.data.meshes.new("Ground")
    ground.from_pydata([(-400, -400, 0), (400, -400, 0), (400, 400, 0), (-400, 400, 0)], [], [(0, 1, 2, 3)])
    white = bpy.data.materials.new("Ground")
    white.use_nodes = True
    next(n for n in white.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.78, 0.83, 0.90, 1)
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
