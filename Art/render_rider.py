"""Test pictures of the skinned rider without Unreal. It loads the exported rider.glb and moves it with RiderPose.h,
ClothWind.h and the ripple formula of the material (through rider_tool.cpp), so the pictures show the motion of the game.

    python Art/render_rider.py OUT_FOLDER sheet|close|film [--same]
    python Art/render_rider.py OUT_FOLDER one NAME SCENE [back|side|front|near|hair] [PIXELS]
    python Art/render_rider.py OUT_FOLDER many NAME PIXELS COLUMNS SCENE/VIEW ...

SCENE is a pose with a speed in km/h, for example "tuck:80" or "Method:80". A film needs the package imageio-ffmpeg.
The light and the skin of the picture are those of Blender (Cycles), so colours in the game can look different.
"""
import math
import os
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
RIDER = os.path.join(HERE, "rider")
FLIP = Matrix.Diagonal((1, -1, 1, 1))
HEAD_FLOATS = 16


def tool(work):
    path = os.path.join(work, "rider_tool_render")
    source = os.path.join(HERE, "rider_tool.cpp")
    game = os.path.join(HERE, "..", "Source", "SnowboardSupercross")
    newest = max(os.path.getmtime(f) for f in [source] + [os.path.join(game, n) for n in ("RiderPose.h", "ClothWind.h", "RiderSim.h")])
    if not os.path.exists(path) or os.path.getmtime(path) < newest:
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O2", source, "-o", path], check=True)
    return path


def image(name, data=False):
    folder = RIDER if os.path.exists(os.path.join(RIDER, name)) else os.path.join(HERE, "textures")
    i = bpy.data.images.load(os.path.join(folder, name), check_existing=True)
    if data:
        i.colorspace_settings.name = "Non-Color"
    return i


class Nodes:
    def __init__(self, material):
        material.use_nodes = True
        self.tree = material.node_tree
        self.shader = next(n for n in self.tree.nodes if n.type == "BSDF_PRINCIPLED")

    def new(self, kind, **values):
        n = self.tree.nodes.new(kind)
        for k, v in values.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.tree.links.new(a, b)

    def picture(self, name, uv, data=False, scale=None):
        n = self.new("ShaderNodeTexImage", image=image(name, data))
        if scale:
            m = self.new("ShaderNodeMapping")
            m.inputs["Scale"].default_value = (scale, scale, scale)
            self.link(uv, m.inputs[0])
            uv = m.outputs[0]
        self.link(uv, n.inputs[0])
        return n

    def normal(self, color, strength=1.0):
        """DirectX normal picture: green looks down."""
        cut, mix, inv = self.new("ShaderNodeSeparateColor"), self.new("ShaderNodeCombineColor"), self.new("ShaderNodeMath", operation="SUBTRACT")
        inv.inputs[0].default_value = 1
        self.link(color, cut.inputs[0])
        self.link(cut.outputs[1], inv.inputs[1])
        self.link(cut.outputs[0], mix.inputs[0]); self.link(inv.outputs[0], mix.inputs[1]); self.link(cut.outputs[2], mix.inputs[2])
        n = self.new("ShaderNodeNormalMap")
        n.inputs["Strength"].default_value = strength
        self.link(mix.outputs[0], n.inputs["Color"])
        return n


def materials(mesh):
    for m in mesh.materials:
        k = Nodes(m)
        uv = k.new("ShaderNodeUVMap", uv_map=mesh.uv_layers[0].name).outputs[0]
        s = k.shader.inputs
        if m.name.startswith("RiderHair"):
            k.link(k.picture("hair_color.jpg", uv).outputs[0], s["Base Color"])
            cut = k.new("ShaderNodeMath", operation="GREATER_THAN")
            cut.inputs[1].default_value = 0.38
            k.link(k.picture("hair_mask.jpg", uv, True).outputs[0], cut.inputs[0])
            k.link(cut.outputs[0], s["Alpha"])
            s["Roughness"].default_value = 0.6
            s["Specular IOR Level"].default_value = 0.35
            s["Anisotropic"].default_value = 0.6
        elif m.name.startswith("RiderLens"):
            k.link(k.picture("rider_color.jpg", uv).outputs[0], s["Base Color"])
            s["Roughness"].default_value = 0.06
            s["Metallic"].default_value = 0.6
        else:
            k.link(k.picture("rider_color.jpg", uv).outputs[0], s["Base Color"])
            k.link(k.picture("rider_rough.jpg", uv, True).outputs[0], s["Roughness"])
            s["Specular IOR Level"].default_value = 0.35
            s["Sheen Weight"].default_value = 0.12
            big = k.normal(k.picture("rider_normal.jpg", uv, True).outputs[0])
            small = k.normal(k.picture("weave_normal.jpg", uv, True, 50).outputs[0], 0.35)
            add, sub = k.new("ShaderNodeVectorMath", operation="ADD"), k.new("ShaderNodeVectorMath", operation="SUBTRACT")
            k.link(small.outputs[0], sub.inputs[0]); k.link(k.new("ShaderNodeNewGeometry").outputs["Normal"], sub.inputs[1])
            k.link(big.outputs[0], add.inputs[0]); k.link(sub.outputs[0], add.inputs[1])
            k.link(add.outputs[0], s["Normal"])


class Rider:
    def __init__(self, work, file="rider.glb"):
        self.work = work
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(RIDER, file))
        new = [o for o in bpy.data.objects if o not in before]
        obj = max((o for o in new if o.type == "MESH"), key=lambda o: len(o.data.vertices))  # The importer also makes a small bone shape.
        mesh = obj.data
        mesh.transform(obj.matrix_world)
        n = len(mesh.vertices)
        p = np.empty(n * 3, "f4"); mesh.vertices.foreach_get("co", p)
        self.bind = p.reshape(-1, 3) * (1, -1, 1)
        loops = np.empty(len(mesh.loops), "i4"); mesh.loops.foreach_get("vertex_index", loops)
        nl = np.empty(len(loops) * 3, "f4"); mesh.corner_normals.foreach_get("vector", nl)
        normal = np.zeros((n, 3)); normal[loops] = nl.reshape(-1, 3) * (1, -1, 1)
        marks = np.zeros((n, 4), "f4")
        for k, layer in enumerate(mesh.uv_layers[1:3]):
            uv = np.empty(len(loops) * 2, "f4"); layer.data.foreach_get("uv", uv)
            uv = uv.reshape(-1, 2)
            marks[loops, 2 * k], marks[loops, 2 * k + 1] = uv[:, 0], 1 - uv[:, 1]
        names = {}
        for line in subprocess.run([tool(work), "bones"], capture_output=True, text=True, check=True).stdout.splitlines():
            if not line.startswith("part "):
                names[line.split()[0]] = len(names)
        group = {g.index: names[g.name] for g in obj.vertex_groups}
        j, w = np.zeros((n, 4), "i4"), np.zeros((n, 4), "f4")
        for v in mesh.vertices:
            for k, g in enumerate(sorted(v.groups, key=lambda e: -e.weight)[:4]):
                j[v.index, k], w[v.index, k] = group[g.group], g.weight
        w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
        self.mesh_file = os.path.join(work, "mesh.bin")
        with open(self.mesh_file, "wb") as f:
            np.array([n], "<i4").tofile(f)
            for a, t in ((self.bind, "<f4"), (normal, "<f4"), (j, "<i4"), (w, "<f4"), (marks, "<f4")):
                np.ascontiguousarray(a).astype(t).tofile(f)
        # The export divides points at UV seams. The light must not show that, so join them for the normals.
        _, self.same = np.unique(np.round(self.bind * 20000).astype(int), axis=0, return_inverse=True)
        self.same = self.same.reshape(-1)
        mesh.calc_loop_triangles()
        t = np.empty(len(mesh.loop_triangles) * 3, "i4"); mesh.loop_triangles.foreach_get("vertices", t)
        self.tris = t.reshape(-1, 3)
        slots = np.empty(len(mesh.polygons), "i4"); mesh.polygons.foreach_get("material_index", slots)
        hair = [i for i, m in enumerate(mesh.materials) if m.name.startswith("RiderHair")]
        self.hair = np.zeros(n, bool)
        polys = np.empty(len(mesh.loop_triangles), "i4"); mesh.loop_triangles.foreach_get("polygon_index", polys)
        self.hair[self.tris[np.isin(slots[polys], hair)].ravel()] = True
        materials(mesh)
        self.mesh = mesh
        for o in new:
            bpy.data.objects.remove(o)
        self.object = bpy.data.objects.new("RiderNow", mesh)
        bpy.context.scene.collection.objects.link(self.object)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "models", "board.glb"))
        self.board = next(o for o in bpy.data.objects if o not in before and o.type == "MESH")
        self.board.data.transform(self.board.matrix_world)
        self.count = n

    def frames(self, scenes):
        out = os.path.join(self.work, "frames.bin")
        subprocess.run([tool(self.work), "shots", self.mesh_file, out, *scenes], check=True)
        return np.fromfile(out, "<f4").reshape(-1, HEAD_FLOATS + self.count * 6)

    def show(self, frame, base=Matrix.Identity(4)):
        head, p = frame[:HEAD_FLOATS], frame[HEAD_FLOATS:].reshape(2, -1, 3)
        p, skinned = p[0].astype(float), p[1]
        f = np.cross(p[self.tris[:, 0]] * (1, -1, 1), p[self.tris[:, 1]] * (1, -1, 1)) * 0
        a, b, c = (p[self.tris[:, k]] * (1, -1, 1) for k in range(3))
        f = np.cross(b - a, c - a)
        n = np.zeros((self.same.max() + 1, 3))
        for k in range(3):
            np.add.at(n, self.same[self.tris[:, k]], f)
        n = n[self.same]
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        n[self.hair] = skinned[self.hair] * (1, -1, 1)
        self.mesh.vertices.foreach_set("co", (p * (1, -1, 1)).astype("f4").ravel())
        self.mesh.normals_split_custom_set_from_vertices(n.tolist())
        self.mesh.update()
        self.object.matrix_world = base
        q = Quaternion((head[6], head[3], head[4], head[5])).to_matrix().to_4x4()
        self.board.matrix_world = base @ FLIP @ Matrix.Translation(head[:3].tolist()) @ q @ FLIP
        return head


def scene(samples=28, sun=(26, 62), warm=(1.0, 0.90, 0.78)):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.render.threads_mode = "FIXED"
    s.render.threads = 2
    s.cycles.samples = samples
    s.cycles.use_denoising = True
    s.cycles.max_bounces = 5
    s.cycles.transparent_max_bounces = 24
    s.render.use_persistent_data = True
    s.view_settings.view_transform = "AgX"
    s.view_settings.look = "AgX - Medium High Contrast"
    w = bpy.data.worlds.new("Sky")
    s.world = w
    w.use_nodes = True
    back = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    back.inputs[0].default_value = (0.32, 0.50, 0.80, 1)
    back.inputs[1].default_value = 0.85
    lamp = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    lamp.data.energy, lamp.data.angle, lamp.data.color = 4.2, 0.015, warm
    s.collection.objects.link(lamp)
    h, a = (math.radians(v) for v in sun)
    d = -Vector((math.cos(h) * math.cos(a), -math.cos(h) * math.sin(a), math.sin(h)))
    lamp.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    mesh = bpy.data.meshes.new("Snow")
    mesh.from_pydata([(-300, -300, 0), (300, -300, 0), (300, 300, 0), (-300, 300, 0)], [], [(0, 1, 2, 3)])
    m = bpy.data.materials.new("Snow")
    k = Nodes(m)
    k.shader.inputs["Base Color"].default_value = (0.80, 0.85, 0.91, 1)
    k.shader.inputs["Roughness"].default_value = 0.6
    at = k.new("ShaderNodeTexCoord")
    rough, fine, bump = k.new("ShaderNodeTexNoise"), k.new("ShaderNodeTexNoise"), k.new("ShaderNodeBump")
    rough.inputs["Scale"].default_value, fine.inputs["Scale"].default_value = 1.6, 22
    mix = k.new("ShaderNodeMath", operation="MULTIPLY_ADD")
    mix.inputs[1].default_value = 0.12
    k.link(at.outputs["Object"], rough.inputs["Vector"]); k.link(at.outputs["Object"], fine.inputs["Vector"])
    k.link(fine.outputs[0], mix.inputs[0]); k.link(rough.outputs[0], mix.inputs[2]); k.link(mix.outputs[0], bump.inputs["Height"])
    bump.inputs["Distance"].default_value = 0.18
    k.link(bump.outputs[0], k.shader.inputs["Normal"])
    mesh.materials.append(m)
    ground = bpy.data.objects.new("Snow", mesh)
    s.collection.objects.link(ground)
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    s.collection.objects.link(camera)
    s.camera = camera
    return ground


VIEWS = {  # eye, target (rider axes), lens
    "back": ((-4.2, -0.5, 1.75), (0, 0, 0.92), 62), "side": ((-1.6, -3.9, 1.5), (0, 0, 0.9), 62), "front": ((2.6, 3.2, 1.5), (0, 0, 0.9), 62),
    "near": ((-1.9, -1.35, 1.75), (-0.08, -0.05, 1.12), 62), "hair": ((-1.25, -0.75, 1.75), (-0.10, 0.0, 1.42), 60), "chest": ((1.5, 1.7, 1.55), (0, 0, 1.22), 60), "hips": ((-2.2, -1.2, 1.25), (0, 0, 0.75), 50), "far": ((-7.5, 0, 3.0), (0, 0, 0.9), 40)}


def look(eye, target, lens):
    c = bpy.context.scene.camera
    eye, target = Vector((eye[0], -eye[1], eye[2])), Vector((target[0], -target[1], target[2]))
    c.location, c.data.lens = eye, lens
    c.rotation_euler = (target - eye).to_track_quat("-Z", "Y").to_euler()


def shoot(path, wide, high):
    s = bpy.context.scene
    s.render.resolution_x, s.render.resolution_y = wide, high
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def join(path, cells, columns, size):
    from PIL import Image, ImageDraw, ImageFont
    rows = (len(cells) + columns - 1) // columns
    out = Image.new("RGB", (columns * size, rows * size))
    font = ImageFont.load_default(size=max(14, size // 22))
    for i, (name, file) in enumerate(cells):
        tile = Image.open(file).convert("RGB")
        d = ImageDraw.Draw(tile)
        d.text((10, 8), name, fill=(20, 28, 40), font=font)
        out.paste(tile, (i % columns * size, i // columns * size))
    out.save(path, quality=92)
    print("Made", path, flush=True)


def still(rider, name, spec, view, path, size):
    frame = rider.frames([spec])[-1]
    rider.show(frame)
    eye, target, lens = VIEWS[view]
    lift = 0.35 if frame[2] > 0.25 else 0
    look((eye[0], eye[1], eye[2] + lift), (target[0], target[1], target[2] + lift), lens)
    shoot(path, size, size)


def main():
    out, what = os.path.abspath(sys.argv[1]), sys.argv[2]
    work = os.path.join(out, "work")
    os.makedirs(work, exist_ok=True)
    if what == "one":
        ground = scene()
        rider = Rider(work)
        size = int(sys.argv[6]) if len(sys.argv) > 6 else 700
        still(rider, sys.argv[3], sys.argv[4], sys.argv[5] if len(sys.argv) > 5 else "back", os.path.join(out, sys.argv[3] + ".png"), size)
    elif what == "many":
        # many NAME PIXELS COLUMNS SCENE/VIEW ...
        ground = scene(16)
        rider = Rider(work, os.environ.get("RIDER_FILE", "rider.glb"))
        size, cells = int(sys.argv[4]), []
        for i, spec in enumerate(sys.argv[6:]):
            file = os.path.join(work, f"many_{sys.argv[3]}_{i}.png")
            still(rider, spec, *spec.split("/"), file, size)
            cells.append((spec, file))
        join(os.path.join(out, sys.argv[3] + ".jpg"), cells, int(sys.argv[5]), size)
    elif what in ("sheet", "close"):
        ground = scene(20 if what == "sheet" else 48)
        rider = Rider(work)
        if what == "sheet":
            names = ["ride:0", "ride:80", "ride:200", "tuck:0", "tuck:80", "tuck:200", "right:0", "right:80", "right:200", "left:0", "left:80", "left:200", "spin:0", "spin:80", "spin:200",
                     "land:0", "land:80", "land:200", "Mute:80", "Indy:80", "Melon:80", "Stalefish:80", "Nose Grab:80", "Tail Grab:80", "Method:80", "CORNICE BREAKER:80", "WHITEOUT:80", "POLAR TWIST:80", "crouch:80", "push:0"]
            jobs, columns, size = [(n, n, "back") for n in names], 6, 400
        elif what == "close":
            jobs, columns, size = [("Jacket back, 80 km/h", "ride:80", "near"), ("Hair and scarf, 80 km/h", "ride:80", "hair"), ("Hair at rest", "ride:0", "hair"), ("Front", "ride:40", "front")], 2, 900
        cells = []
        for i, (label, spec, view) in enumerate(jobs):
            file = os.path.join(work, f"{what}_{i}.png")
            if not ("--same" in sys.argv and os.path.exists(file)):
                still(rider, label, spec, view, file, size)
            cells.append((label, file))
        join(os.path.join(out, f"{what}.jpg"), cells, columns, size)
    elif what == "film":
        film(out, work, "--same" in sys.argv)


def film(out, work, same):
    """The ride, the jump with a 540 Indy, and the landing. The camera is behind the rider, as in the game."""
    ground = scene(7)
    bpy.context.scene.cycles.max_bounces = 3
    rider = Rider(work)
    frames = rider.frames(["film"])
    print(len(frames), "frames", flush=True)
    eye, wide, high, eyes = None, 512, 512, []
    for frame in frames:
        vel = Vector((frame[13], -frame[14], 0)).normalized()
        # Behind the rider and 1.6 m above the snow at that place, also on a steep slope.
        up = Vector((frame[10], -frame[11], frame[12]))
        behind = -vel * 4.3
        snow = -float(frame[9]) - (behind.x * up.x + behind.y * up.y) / up.z
        snow = min(snow, 1.6)   # Not over the edge of a ramp.
        want = behind + Vector((0, 0, max(snow + 1.6, 0.9)))
        eye = want if eye is None else eye.lerp(want, 0.18)
        eye.z = max(eye.z, snow + 0.9)
        eyes.append(eye.copy())
    # First each 16th picture, so that faults show early.
    for i in sorted(range(len(frames)), key=lambda n: (n % 16 != 0, n % 4 != 0, n)):
        frame, eye = frames[i], eyes[i]
        head = frame[:HEAD_FLOATS]
        file = os.path.join(work, f"film_{i:04d}.png")
        up = Vector((head[10], -head[11], head[12]))
        target = Vector((0, 0, 0.85))
        # The rider stays in the middle and the snow moves below.
        slide = Matrix.Translation((-(head[7] % 100), (head[8] % 100), 0))
        turn = Vector((0, 0, 1)).rotation_difference(up).to_matrix().to_4x4()
        ground.matrix_world = Matrix.Translation((0, 0, -head[9])) @ turn @ slide
        c = bpy.context.scene.camera
        c.location, c.data.lens = eye, 50
        c.rotation_euler = (target - eye).to_track_quat("-Z", "Y").to_euler()
        if same and os.path.exists(file):
            continue
        rider.show(frame)
        shoot(file, wide, high)
    import imageio_ffmpeg
    path = os.path.join(out, "rider-motion.mp4")
    subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-y", "-loglevel", "error", "-framerate", "30", "-i", os.path.join(work, "film_%04d.png"),
                    "-c:v", "libx264", "-crf", "19", "-pix_fmt", "yuv420p", path], check=True)
    print("Made", path)


if __name__ == "__main__":
    main()
