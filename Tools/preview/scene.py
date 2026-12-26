"""Shows the view of the player without Unreal. See README.md in this folder.

    python scene.py --out FOLDER [--source DIR] [--assets DIR ...] [--course 1] [--view start,jump,bend,finish]
"""
import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
import time

import bpy
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import look as Look  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
FLIP = np.diag([1.0, -1.0, 1.0])  # Unreal has Y on the right, Blender on the left.


def options():
    p = argparse.ArgumentParser()
    p.add_argument("--out", required=True)
    p.add_argument("--source", default=os.path.join(ROOT, "Source/SnowboardSupercross"), help="folder with Course.h")
    p.add_argument("--pose", help="folder with RiderPose.h, if it is not in --source")
    p.add_argument("--sky", help="CourseSky.cpp to use, standard: the one of this repository")
    p.add_argument("--assets", nargs="*", default=[os.path.join(ROOT, "Art")], help="folders with .glb files and textures")
    p.add_argument("--course", default="0,1,2,3", help="numbers, with commas")
    p.add_argument("--view", default="start,jump,bend,finish", help="these names or metres from the start, with commas")
    p.add_argument("--snow", default="auto", choices=["auto", "plain", "textured", "proposed"])
    p.add_argument("--swap", default="", help="use another model: tree_a=fir_01,rock_a=cliff_02")
    p.add_argument("--place", action="append", default=[], help="one more model: name,metres,side,turn,scale")
    p.add_argument("--exposure", type=float, help="stops, instead of the value from CourseSky.cpp")
    p.add_argument("--samples", type=int, default=8)
    p.add_argument("--size", default="960x540")
    p.add_argument("--threads", type=int, default=2)
    p.add_argument("--tag", default="")
    return p.parse_args()


# ---------------------------------------------------------------- Files

def find_assets(folders):
    """Name of the file without .glb -> path. A later folder has priority. Also finds the textures."""
    models, textures = {}, {}
    for folder in folders:
        for base, _, files in sorted(os.walk(folder)):
            for name in sorted(files):
                stem, end = os.path.splitext(name)
                if end.lower() == ".glb":
                    models[stem] = os.path.join(base, name)
                elif end.lower() in (".jpg", ".png") and os.path.basename(base) == "textures":
                    textures[stem] = os.path.join(base, name)
    return models, textures


def compile_dump(o, folder):
    tool = os.path.join(folder, "dump")
    extra = ["-I" + o.pose] if o.pose else []
    subprocess.run(["c++", "-std=c++20", "-O2", "-I" + o.source, *extra, os.path.join(HERE, "dump.cpp"), "-o", tool], check=True)
    return tool


# ---------------------------------------------------------------- Materials

class Shader:
    """Short names for shader nodes."""

    def __init__(self, tree):
        self.tree = tree

    def node(self, kind, **values):
        made = self.tree.nodes.new("ShaderNode" + kind)
        for name, value in values.items():
            setattr(made, name, value)
        return made

    def put(self, value, pin):
        if hasattr(value, "is_output"):
            self.tree.links.new(value, pin)
        elif isinstance(value, (tuple, list, np.ndarray)):
            value = [float(v) for v in value]
            pin.default_value = value + [1.0] if pin.type == "RGBA" and len(value) == 3 else value
        else:
            pin.default_value = (value,) * len(pin.default_value) if pin.type in ("VECTOR", "RGBA") else value

    def math(self, what, *args):
        made = self.node("Math", operation=what)
        for k, a in enumerate(args):
            self.put(a, made.inputs[k])
        return made.outputs[0]

    def vec(self, what, *args):
        made = self.node("VectorMath", operation=what)
        for k, a in enumerate(args):
            self.put(a, made.inputs["Scale"] if what == "SCALE" and k == 1 else made.inputs[k])
        return made.outputs["Value" if what in ("DOT_PRODUCT", "LENGTH", "DISTANCE") else "Vector"]

    def mix(self, a, b, t):
        """a + (b - a) * t for colours and vectors."""
        return self.vec("ADD", self.vec("SCALE", a, self.math("SUBTRACT", 1.0, t)), self.vec("SCALE", b, t))

    def lerp(self, a, b, t):
        return self.math("ADD", a, self.math("MULTIPLY", self.math("SUBTRACT", b, a), t))

    def step(self, x, low, high):
        made = self.node("MapRange", interpolation_type="SMOOTHSTEP")
        for k, a in enumerate((x, low, high, 0.0, 1.0)):
            self.put(a, made.inputs[k])
        return made.outputs[0]

    def picture(self, image, uv, box=0.0):
        made = self.node("TexImage", image=image)
        self.put(uv, made.inputs[0])
        return made.outputs[0]

    def panorama(self, image, direction):
        made = self.node("TexEnvironment", image=image, interpolation="Linear")
        self.put(direction, made.inputs[0])
        return made.outputs[0]

    def split(self, vector):
        made = self.node("SeparateXYZ")
        self.put(vector, made.inputs[0])
        return made.outputs

    def join(self, x, y, z):
        made = self.node("CombineXYZ")
        for k, a in enumerate((x, y, z)):
            self.put(a, made.inputs[k])
        return made.outputs[0]

    def noise(self, position, size, detail=1.0):
        """Smooth noise near 0.5. size: metres."""
        made = self.node("TexNoise")
        self.put(self.vec("SCALE", position, 1.0 / size), made.inputs["Vector"])
        self.put(1.0, made.inputs["Scale"])
        self.put(detail, made.inputs["Detail"])
        return made.outputs[0]


def new_image(name, array):
    h, w = array.shape[:2]
    image = bpy.data.images.new(name, w, h, float_buffer=True, is_data=True)
    image.pixels.foreach_set(np.dstack([array, np.ones((h, w))]).astype(np.float32).ravel())
    image.pack()
    return image


class World:
    """All light that Unreal adds in the shader: sky light, haze and fog. The sun is a normal lamp."""

    def __init__(self, sky, view):
        up, yaw = math.radians(sky["SunHeight"]), math.radians(sky["SunFrom"])
        self.sun = np.array([math.cos(up) * math.cos(yaw), math.cos(up) * math.sin(yaw), math.sin(up)])
        self.sky, self.view = sky, view
        self.eye, self.fog_z = np.array(view["eye"]), view["fogz"]
        lux = sky["SunPower"] * sky["SunColor"]
        self.air = Look.Sky(self.sun, sky["Dust"])
        self.height = max(0.05, (self.eye[2] + sky["PlanetTop"]) / 1000)
        dirs, _ = Look.sphere(512)
        self.panorama = self.air.march(Look.GROUND + self.height, dirs)[0] * lux
        self.sun_light = lux * self.air.through(np.array(Look.GROUND), np.array(self.sun[2]))
        added, clear = self.fog(dirs, np.full(dirs.shape[:2], 3e5))
        self.seen = self.panorama * clear + added  # The sky light camera also sees the fog.
        half, _ = Look.sphere(64)
        self.ambient = Look.around(self.seen, half) * sky["SkyPower"] * sky["SkyTint"]
        colour, self.lost = self.air.haze(self.height, dirs)
        self.haze = colour * lux

    def fog(self, dirs, length):
        return Look.fog(self.sky, self.eye[2], self.fog_z, dirs[..., 2] * length, length, dirs @ self.sun)

    def images(self):
        self.ambient_image = new_image("ambient", self.ambient)
        self.haze_image = new_image("haze", self.haze)
        self.mirror_image = new_image("mirror", self.seen * self.sky["SkyPower"] * self.sky["SkyTint"])

    def surface(self, s, color, rough=0.7, specular=0.5, normal=None):
        """Finishes a material: sun, sky light, haze and fog on top of a base colour."""
        k = self.sky
        place = s.node("NewGeometry")
        normal = normal or place.outputs["Normal"]
        ray = s.vec("SUBTRACT", place.outputs["Position"], (self.eye[0], -self.eye[1], self.eye[2]))
        length = s.vec("LENGTH", ray)
        toward = s.vec("NORMALIZE", ray)
        # Air.
        far = [s.math("EXPONENT", s.math("MULTIPLY", length, -float(v))) for v in self.lost]
        air = s.join(*far)
        haze = s.vec("MULTIPLY", s.panorama(self.haze_image, toward), s.vec("SUBTRACT", (1, 1, 1), air))
        # Height fog, the same as Look.fog.
        layers = [(k["FogDensity"] / 10, k["Falloff"] / 10, self.fog_z), (k["LowDensity"] / 10, k["LowFalloff"] / 10, self.fog_z + k["LowOffset"])]
        dz = s.split(ray)[2]

        def layer(start, density, falloff, fog_z):
            part = s.math("MINIMUM", s.math("DIVIDE", start, length), 1.0)
            rise = s.math("MULTIPLY", s.math("MULTIPLY", dz, s.math("SUBTRACT", 1.0, part)), falloff)
            rise = s.math("ADD", rise, 1e-4)
            z = s.math("ADD", s.math("MULTIPLY", dz, part), self.eye[2] - fog_z)
            first = s.math("MULTIPLY", s.math("POWER", 2.0, s.math("MULTIPLY", z, -falloff)), density)
            shape = s.math("DIVIDE", s.math("SUBTRACT", 1.0, s.math("POWER", 2.0, s.math("MULTIPLY", rise, -1.0))), rise)
            return s.math("MULTIPLY", s.math("MULTIPLY", first, shape), s.math("MAXIMUM", s.math("SUBTRACT", length, start), 0.0))

        def integral(start):
            parts = [layer(start, *one) for one in layers if one[0] > 0]
            return parts[0] if len(parts) == 1 else s.math("ADD", *parts)

        clear = s.math("MAXIMUM", s.math("POWER", 2.0, s.math("MULTIPLY", integral(k["Start"]), -1.0)), 1 - k["MaxOpacity"])
        light = s.vec("SCALE", tuple(k["FogColor"]), s.math("SUBTRACT", 1.0, clear))
        if k["GlowScale"] > 0:
            facing = s.math("MAXIMUM", s.vec("DOT_PRODUCT", toward, (self.sun[0], -self.sun[1], self.sun[2])), 0.0)
            amount = s.math("SUBTRACT", 1.0, s.math("POWER", 2.0, s.math("MULTIPLY", integral(k["GlowStart"]), -1.0)))
            light = s.vec("ADD", light, s.vec("SCALE", tuple(k["SunColor"] * k["GlowScale"]), s.math("MULTIPLY", s.math("POWER", facing, k["GlowPower"]), amount)))
        through = s.vec("SCALE", air, clear)
        light = s.vec("ADD", light, s.vec("SCALE", haze, clear))
        # Sky light without shadows, as in Unreal without Lumen. Only the small ambient occlusion makes it darker.
        corner = s.node("AmbientOcclusion", samples=1)
        s.put(k["OcclusionRadius"], corner.inputs["Distance"])
        s.put(normal, corner.inputs["Normal"])
        open_part = s.lerp(1.0, corner.outputs["AO"], min(1.0, k["Occlusion"]))
        ambient = s.vec("MULTIPLY", color, s.panorama(self.ambient_image, normal))
        # The mirror part of the sky light. Rough surfaces see the average sky.
        view = s.vec("SCALE", toward, -1.0)
        edge = s.math("SUBTRACT", 1.0, s.math("MAXIMUM", s.vec("DOT_PRODUCT", normal, view), 0.0))
        fresnel = s.math("MULTIPLY", s.math("POWER", edge, 5.0), s.math("MULTIPLY", s.math("SUBTRACT", 1.0, rough), 1.0))
        back = s.vec("REFLECT", toward, normal)
        mirror = s.mix(s.panorama(self.mirror_image, back), s.panorama(self.ambient_image, back), s.math("MINIMUM", s.math("MULTIPLY", rough, 1.6), 1.0))
        ambient = s.vec("ADD", ambient, s.vec("SCALE", mirror, s.math("ADD", s.math("MULTIPLY", specular, 0.08), fresnel)))
        light = s.vec("ADD", light, s.vec("MULTIPLY", s.vec("SCALE", ambient, open_part), through))

        body = s.node("BsdfPrincipled")
        s.put(s.vec("MULTIPLY", color, through), body.inputs["Base Color"])
        s.put(rough, body.inputs["Roughness"])
        s.put(specular, body.inputs["Specular IOR Level"])
        s.put(through, body.inputs["Specular Tint"])
        s.put(normal, body.inputs["Normal"])
        glow = s.node("Emission")
        s.put(light, glow.inputs["Color"])
        both = s.node("AddShader")
        s.put(body.outputs[0], both.inputs[0])
        s.put(glow.outputs[0], both.inputs[1])
        return both.outputs[0]

    def material(self, name, build):
        made = bpy.data.materials.new(name)
        made.cycles.emission_sampling = "NONE"
        made.node_tree.nodes.clear()
        s = Shader(made.node_tree)
        s.put(self.surface(s, **build(s)), s.node("OutputMaterial").inputs["Surface"])
        return made


def load(path, data):
    image = bpy.data.images.load(path, check_existing=True)
    image.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return image


def bent(s, bump_x, bump_y):
    """Adds a slope (Unreal X and Y) to the normal of the mesh."""
    n = s.node("NewGeometry").outputs["Normal"]
    return s.vec("NORMALIZE", s.vec("ADD", n, s.join(bump_x, s.math("MULTIPLY", bump_y, -1.0), 0.0)))


def snow_plain(textures):
    def build(s):
        color = s.node("VertexColor", layer_name="Color").outputs[0]
        grain = s.noise(s.node("NewGeometry").outputs["Position"], 1 / 12.0, 2.0)
        grain = s.lerp(0.86, 1.0, s.step(grain, 0.2, 0.8))
        return dict(color=s.vec("SCALE", color, grain), rough=0.72, specular=0.35)
    return build


def snow_textured(textures):
    """snow_with_textures() of Scripts/make_materials.py on the art branch."""
    def build(s):
        at = s.node("NewGeometry").outputs["Position"]
        near, far = s.vec("SCALE", at, 1 / 3.0), s.vec("SCALE", at, 1 / 19.3)
        red = lambda uv: s.split(s.picture(load(textures["snow_color"], False), uv))[0]
        bright = s.lerp(0.80, 1.12, s.math("MULTIPLY", red(near), red(far)))
        n = s.split(s.picture(load(textures["snow_normal"], True), near))
        slope = [s.math("MULTIPLY", s.math("SUBTRACT", n[k], 0.5), 2 * 0.65) for k in (0, 1)]
        rough = s.lerp(0.52, 0.86, s.split(s.picture(load(textures["snow_rough"], True), near))[0])
        color = s.node("VertexColor", layer_name="Color").outputs[0]
        return dict(color=s.vec("SCALE", color, bright), rough=rough, specular=0.35, normal=bent(s, slope[0], slope[1]))
    return build


def ice(s):
    grain = s.noise(s.node("NewGeometry").outputs["Position"], 1 / 1.5, 2.0)
    return dict(color=s.vec("SCALE", (0.14, 0.42, 0.66), s.lerp(0.55, 1.5, s.step(grain, 0.2, 0.8))), rough=0.12, specular=0.9)


# ---------------------------------------------------------------- Objects

class Stage:
    def __init__(self, view, world, models, textures, o):
        self.view, self.world, self.models, self.textures, self.o = view, world, models, textures, o
        self.scene = bpy.context.scene
        self.near = self.collection("near")   # Gets shadows.
        self.far = self.collection("far")     # Behind the shadow distance.
        self.casts = self.collection("casts")
        self.none = self.collection("none")
        self.cache = {}
        self.eye = np.array(view["eye"]) * [1, -1, 1]

    def collection(self, name):
        made = bpy.data.collections.new(name)
        return made

    def add(self, data, matrix, cast, near):
        made = bpy.data.objects.new(data.name, data)
        self.scene.collection.objects.link(made)
        made.matrix_world = matrix
        (self.near if near else self.far).objects.link(made)
        if cast:
            self.casts.objects.link(made)
        return made

    def snow_material(self):
        style = self.o.snow
        if style == "auto":
            style = "textured" if "snow_color" in self.textures else "plain"
        if style == "textured" and "snow_color" not in self.textures:
            raise SystemExit("--snow textured needs textures/snow_color.jpg in an asset folder")
        if style == "proposed":
            import proposed
            return proposed.snow(self.textures)
        return {"plain": snow_plain, "textured": snow_textured}[style](self.textures)

    def material(self, kind, color=None):
        key = (kind, tuple(color or ()))
        if key not in self.cache:
            build = {"snow": self.snow_material, "ice": lambda: ice, "block": lambda: lambda s: dict(color=tuple(color))}[kind]()
            self.cache[key] = self.world.material(kind, build)
        return self.cache[key]

    def terrain(self, folder, item):
        raw = np.fromfile(os.path.join(folder, item["name"] + ".bin"), np.float32)
        points = raw[:item["points"] * 10].reshape(-1, 10)
        faces = raw[item["points"] * 10:].view(np.int32).reshape(-1, 3)  # The mirror also turns Unreal's triangles.
        mesh = bpy.data.meshes.new(item["name"])
        mesh.vertices.add(len(points))
        mesh.vertices.foreach_set("co", (points[:, :3] * [1, -1, 1]).astype(np.float32).ravel())
        mesh.loops.add(faces.size)
        mesh.loops.foreach_set("vertex_index", faces.astype(np.int32).ravel())
        mesh.polygons.add(len(faces))
        mesh.polygons.foreach_set("loop_start", np.arange(0, faces.size, 3, dtype=np.int32))
        mesh.update(calc_edges=True)
        colors = mesh.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
        colors.data.foreach_set("color", points[:, 6:10].copy().ravel())
        mesh.normals_split_custom_set_from_vertices((points[:, 3:6] * [1, -1, 1]).tolist())
        mesh.materials.append(self.material(item["kind"]))
        used = points[np.unique(faces)][:, :3] * [1, -1, 1]
        gap = np.linalg.norm(used[:, :2] - self.eye[:2], axis=1).min()
        self.add(mesh, Matrix(), item["cast"], gap < self.world.sky["ShadowFar"] and item["name"] != "far")

    def shape(self, name, material):
        """The engine shapes: 1 m, with the centre in the middle."""
        key = ("shape", name, material.name)
        if key not in self.cache:
            make = {"Cube": lambda: bpy.ops.mesh.primitive_cube_add(size=1), "Sphere": lambda: bpy.ops.mesh.primitive_uv_sphere_add(radius=0.5, segments=24, ring_count=12),
                    "Cone": lambda: bpy.ops.mesh.primitive_cone_add(radius1=0.5, depth=1, vertices=40), "Cylinder": lambda: bpy.ops.mesh.primitive_cylinder_add(radius=0.5, depth=1, vertices=32)}
            make[name]()
            made = bpy.context.object
            mesh = made.data
            bpy.data.objects.remove(made)
            if name != "Cube":
                mesh.shade_smooth()
                mesh.set_sharp_from_angle(angle=math.radians(50))
            mesh.materials.append(material)
            self.cache[key] = [(mesh, Matrix())]
        return self.cache[key]

    def model(self, name):
        key = ("model", name)
        if key not in self.cache:
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=self.models[name], loglevel=50)
            parts = []
            made = [o for o in bpy.data.objects if o not in before]
            bpy.context.view_layer.update()
            for part in made:
                if part.type == "MESH":
                    for slot in part.data.materials:
                        if slot:
                            self.convert(slot)
                    parts.append((part.data, part.matrix_world.copy()))
            for part in made:
                bpy.data.objects.remove(part)
            self.cache[key] = parts
        return self.cache[key]

    def convert(self, material):
        """Keeps the colour, roughness and normal of an imported material, and adds the light of the game."""
        if material.get("ready"):
            return
        material["ready"] = True
        material.cycles.emission_sampling = "NONE"
        s = Shader(material.node_tree)
        old = next((n for n in s.tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        out = next(n for n in s.tree.nodes if n.type == "OUTPUT_MATERIAL")
        if not old:
            return
        read = lambda pin: pin.links[0].from_socket if pin.is_linked else tuple(pin.default_value)[:3] if pin.type == "RGBA" else pin.default_value
        color, rough = read(old.inputs["Base Color"]), read(old.inputs["Roughness"])
        if material.name.split(".")[0] == "Rock" and "rock_color" in self.textures:
            uv = s.vec("SCALE", s.node("TexCoord").outputs["UV"], 0.30)
            paint = s.node("VertexColor").outputs[0]
            color = s.vec("MULTIPLY", s.picture(load(self.textures["rock_color"], False), uv), paint)
        elif not old.inputs["Base Color"].is_linked:
            # M_Model multiplies with the vertex colour. Blender gives black when a mesh has none.
            if any(m.color_attributes for m in bpy.data.meshes if material.name in m.materials):
                color = s.vec("MULTIPLY", color, s.node("VertexColor").outputs[0])
        normal = read(old.inputs["Normal"]) if old.inputs["Normal"].is_linked else None
        result = self.world.surface(s, color, rough, 0.5, normal)
        alpha = old.inputs["Alpha"]
        if alpha.is_linked:
            hide, both = s.node("BsdfTransparent"), s.node("MixShader")
            s.put(s.math("GREATER_THAN", read(alpha), 0.33), both.inputs[0])
            s.put(hide.outputs[0], both.inputs[1])
            s.put(result, both.inputs[2])
            result = both.outputs[0]
        s.put(result, out.inputs["Surface"])

    def place(self, parts, unreal, cast):
        """unreal: three axes and a position, in rows."""
        world = np.eye(4)
        world[:3, :3] = FLIP @ unreal[:3].T @ FLIP
        world[:3, 3] = FLIP @ unreal[3]
        near = np.linalg.norm(world[:2, 3] - self.eye[:2]) < self.world.sky["ShadowFar"]
        for mesh, local in parts:
            self.add(mesh, Matrix(world.tolist()) @ local, cast, near)

    def instances(self, folder, item):
        rows = np.fromfile(os.path.join(folder, item["name"] + ".bin"), np.float64).reshape(-1, 4, 3)
        parts = self.model(item["shape"]) if item["material"] == "model" else self.shape(item["shape"], self.material(item["material"], item["color"]))
        for row in rows:
            size = np.abs(row[:3]).sum()
            if row[3][0] + size < self.eye[0] - 60:
                continue  # Far behind the camera.
            self.place(parts, row, item["cast"])

    def lights(self):
        w = self.world
        for name, receive, block in (("sun", self.near, self.casts), ("sun without shadows", self.far, self.none)):
            lamp = bpy.data.lights.new(name, "SUN")
            lamp.angle = math.radians(0.5)
            top = float(w.sun_light.max())
            lamp.energy, lamp.color = top, w.sun_light / top
            made = bpy.data.objects.new(name, lamp)
            self.scene.collection.objects.link(made)
            made.rotation_euler = Vector(w.sun * [1, -1, 1]).to_track_quat("Z", "Y").to_euler()
            made.light_linking.receiver_collection = receive
            made.light_linking.blocker_collection = block


def camera(scene, view):
    eye, target = np.array(view["eye"]), np.array(view["target"])
    front = (target - eye) / np.linalg.norm(target - eye)
    right = np.cross([0, 0, 1], front)
    right /= np.linalg.norm(right)
    up = np.cross(front, right)
    data = bpy.data.cameras.new("eye")
    data.sensor_fit, data.angle = "HORIZONTAL", math.radians(view["fov"])
    data.clip_start, data.clip_end = 0.1, 60000
    made = bpy.data.objects.new("eye", data)
    scene.collection.objects.link(made)
    world = np.eye(4)
    world[:3, :3] = np.stack([FLIP @ right, FLIP @ up, -(FLIP @ front)], 1)
    world[:3, 3] = FLIP @ eye
    made.matrix_world = Matrix(world.tolist())
    scene.camera = made
    return front, right, up


def render(view, folder, o, models, textures):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sky = Look.read_sky(o.sky or os.path.join(ROOT, "Source/SnowboardSupercross/CourseSky.cpp"), view["index"])
    if o.exposure is not None:
        sky["Exposure"] = o.exposure
    world = World(sky, view)
    world.images()
    scene = bpy.context.scene
    stage = Stage(view, world, models, textures, o)
    for item in view["items"]:
        (stage.terrain if item["type"] == "mesh" else stage.instances)(folder, item)
    for text, spot in zip(o.place, view["spots"]):
        name, _, _, turn, scale = text.split(",")
        a, k = math.radians(float(turn)), float(scale)
        row = np.array([[math.cos(a) * k, math.sin(a) * k, 0], [-math.sin(a) * k, math.cos(a) * k, 0], [0, 0, k], spot])
        stage.place(stage.model(name), row, True)
    stage.lights()
    front, right, up = camera(scene, view)

    width, height = map(int, o.size.split("x"))
    scene.world = bpy.data.worlds.new("black")
    scene.render.engine = "CYCLES"
    c = scene.cycles
    c.samples, c.use_denoising, c.use_adaptive_sampling = o.samples, True, False
    c.max_bounces = 0
    c.transparent_max_bounces = 8
    scene.render.threads_mode, scene.render.threads = "FIXED", o.threads
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.render.image_settings.file_format = "OPEN_EXR"
    scene.render.image_settings.color_mode = "RGBA"
    path = os.path.join(folder, "light.exr")
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(path)
    pixels = np.empty(width * height * 4, np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(height, width, 4)[::-1].astype(float)

    # The sky behind the scene, and the sun.
    half = math.tan(math.radians(view["fov"]) / 2)
    x, y = np.meshgrid(((np.arange(width) + 0.5) / width * 2 - 1) * half, (1 - (np.arange(height) + 0.5) / height * 2) * half * height / width)
    dirs = front + right * x[..., None] + up * y[..., None]
    dirs /= np.linalg.norm(dirs, axis=-1, keepdims=True)
    back = Look.read_panorama(world.panorama, dirs)
    disk = np.clip((np.cos(np.radians(0.27)) - dirs @ world.sun) / -2e-6 + 0.5, 0, 1)
    back = back + disk[..., None] * 400
    added, clear = world.fog(dirs, np.full(dirs.shape[:2], 3e5))
    back = back * clear + added
    if "CloudColor" in sky:
        color, cover = Look.clouds(sky, world.eye, dirs, world.sun)
        back = back + (color - back) * cover
    light = pixels[..., :3] + (1 - pixels[..., 3:]) * back
    return light, sky, world


def main():
    o = options()
    os.makedirs(o.out, exist_ok=True)
    models, textures = find_assets(o.assets)
    names = set(models)
    for pair in filter(None, o.swap.split(",")):
        old, new = pair.split("=")
        models[old] = models[new]
        names.add(old)
    print(f"{len(models)} models, {len(textures)} textures")
    with tempfile.TemporaryDirectory() as folder:
        tool = compile_dump(o, folder)
        for course in o.course.split(","):
            for name in o.view.split(","):
                begin = time.time()
                spots = [v for p in o.place for v in p.split(",")[1:3]]
                text = subprocess.run([tool, folder, course, name, ",".join(sorted(names)), *spots], check=True, capture_output=True, text=True).stdout
                with open(os.path.join(folder, "scene.json"), encoding="utf-8") as file:
                    view = json.load(file)
                light, sky, world = render(view, folder, o, models, textures)
                screen = Look.develop(light, sky)
                target = os.path.join(o.out, f"{view['course'].lower().replace(' ', '-')}_{name}{o.tag}.png")
                Image.fromarray((np.clip(screen, 0, 1) * 255 + 0.5).astype(np.uint8)).save(target)
                bright = screen.max(-1)
                print(f"{text.strip()} | exposure {sky['Exposure']:+.1f} | over 250: {(bright > 250 / 255).mean() * 100:.0f}% | middle {np.median(bright) * 255:.0f}"
                      f" | {time.time() - begin:.0f} s | {target}", flush=True)


if __name__ == "__main__":
    main()
