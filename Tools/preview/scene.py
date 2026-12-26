"""Shows the view of the player without Unreal. See README.md in this folder.

    python scene.py --out FOLDER [--source DIR] [--assets DIR ...] [--course 1] [--view start,jump,bend,finish]
"""
import argparse
import ast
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
    p.add_argument("--course", default="0,1,2,3,4", help="numbers, with commas")
    p.add_argument("--view", default="start,jump,bend,finish", help="these names, drift (a hard turn), mine, grind, wreck, bigtree, or metres from the start, with commas")
    p.add_argument("--snow", default="auto", choices=["auto", "plain", "textured"])
    p.add_argument("--rider", default=os.path.join(ROOT, "Art"), help="folder with render_rider.py and rider/rider.glb: the skinned rider")
    p.add_argument("--swap", default="", help="use another model: tree_a=fir_01,rock_a=cliff_02")
    p.add_argument("--place", action="append", default=[], help="one more model: name,metres,side,turn,scale")
    p.add_argument("--exposure", type=float, help="stops, instead of the value from CourseSky.cpp")
    p.add_argument("--camera", help="eye,target: other heights above the rider than 2.5,3.4 metres")
    p.add_argument("--no-clouds", action="store_true", help="the sky when M_ThinCloud does not exist")
    p.add_argument("--samples", type=int, default=8)
    p.add_argument("--raw", action="store_true", help="no noise filter: it makes small detail soft. Use 16 samples or more")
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
                    if os.path.basename(base) == "venue":  # Both folders have a finish_arch.
                        stem = "venue_" + stem
                    elif os.path.basename(base) == "scans":
                        stem = "scan_" + stem
                    elif os.path.basename(base) == "features":
                        stem = "feature_" + stem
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

    def surface(self, s, color, rough=0.7, specular=0.5, normal=None, opacity=None, inside=None, thick=1.0):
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
        if k["Glow"].max() > 0:
            facing = s.math("MAXIMUM", s.vec("DOT_PRODUCT", toward, (self.sun[0], -self.sun[1], self.sun[2])), 0.0)
            amount = s.math("SUBTRACT", 1.0, s.math("POWER", 2.0, s.math("MULTIPLY", integral(k["GlowStart"]), -1.0)))
            light = s.vec("ADD", light, s.vec("SCALE", tuple(k["Glow"]), s.math("MULTIPLY", s.math("POWER", facing, k["GlowPower"]), amount)))
        through = s.vec("SCALE", air, clear)
        light = s.vec("ADD", light, s.vec("SCALE", haze, clear))
        fog_light = light
        # Sky light without shadows, as in Unreal without Lumen. Only the small ambient occlusion makes it darker.
        corner = s.node("AmbientOcclusion", samples=1)
        s.put(k["OcclusionRadius"], corner.inputs["Distance"])
        s.put(normal, corner.inputs["Normal"])
        open_part = s.lerp(1.0, corner.outputs["AO"], min(1.0, k["Occlusion"]))
        ambient = s.vec("MULTIPLY", color if inside is None else s.vec("ADD", color, inside), s.panorama(self.ambient_image, normal))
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
        if opacity is not None:  # Not lit, like M_CloudSea. The air and the fog lie in front of it.
            s.put(s.vec("ADD", s.vec("MULTIPLY", color, through), fog_light), glow.inputs["Color"])
            seen = s.node("MixShader")
            s.put(opacity, seen.inputs[0])
            s.put(s.node("BsdfTransparent").outputs[0], seen.inputs[1])
            s.put(glow.outputs[0], seen.inputs[2])
            return seen.outputs[0]
        if inside is not None:
            # The Subsurface model of Unreal: light through the snow, the same on all sides, and stronger toward the sun.
            sun = (self.sun[0], -self.sun[1], self.sun[2])
            half = s.vec("NORMALIZE", s.vec("ADD", s.vec("SCALE", toward, -1.0), sun))
            back = s.math("MULTIPLY", limited(s, s.vec("DOT_PRODUCT", normal, half), thick, 1 - thick), 0.5)
            ahead = s.math("MULTIPLY", s.math("POWER", s.math("MAXIMUM", s.vec("DOT_PRODUCT", toward, sun), 0.0), 12.0), 3.0 + (0.1 - 3.0) * thick)
            deep = s.node("BsdfDiffuse")
            s.put(s.vec("SCALE", s.vec("MULTIPLY", inside, through), s.lerp(back, math.pi, ahead)), deep.inputs["Color"])
            s.put(sun, deep.inputs["Normal"])
            more = s.node("AddShader")
            s.put(both.outputs[0], more.inputs[0])
            s.put(deep.outputs[0], more.inputs[1])
            return more.outputs[0]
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


def far_mean(s, value, mean, size):
    """Unreal uses small copies of a texture far away, so the detail goes to its mean value. Cycles has no small copies.
    size: metres for one repeat of the picture. One pixel is about 1/500 of the distance."""
    return s.mix(value, mean, s.step(s.node("CameraData").outputs["View Distance"], size * 25, size * 160))


def limited(s, value, gain, shift):
    return s.math("MINIMUM", s.math("MAXIMUM", s.math("ADD", s.math("MULTIPLY", value, gain), shift), 0.0), 1.0)


class Walls:
    """The class Walls of Scripts/make_materials.py: pictures on steep surfaces, with bent rock layers. Metres."""

    def __init__(self, s, bent=False, single=False, normal=None, tilt=None):
        self.s = s
        place = s.node("NewGeometry")
        x, y, z = s.split(place.outputs["Position"])
        self.x, self.y = x, s.math("MULTIPLY", y, -1.0)
        self.height = self.bent_height(z) if bent else z
        if tilt:
            self.height = s.math("ADD", self.height, s.math("ADD", s.math("MULTIPLY", self.x, tilt[0]), s.math("MULTIPLY", self.y, tilt[1])))
        nx, _, self.up = s.split(normal or place.outputs["Normal"])
        self.face = limited(s, s.math("ABSOLUTE", nx), *((300.0, -204.0) if single else (5.0, -2.9)))

    def bent_height(self, z):
        s = self.s
        wave = lambda v: s.math("SINE", s.math("MULTIPLY", v, 2 * math.pi))
        total = lambda *v: v[0] if len(v) == 1 else s.math("ADD", v[0], total(*v[1:]))
        times = lambda v, k: s.math("MULTIPLY", v, k)
        first = wave(total(times(self.x, 1 / 520), times(wave(times(self.y, 1 / 370)), 0.3)))
        second = wave(times(self.y, 1 / 290))
        block = total(times(self.x, 1 / 90), times(self.y, 1 / 140), times(wave(times(z, 1 / 200)), 0.2))
        jump = wave(times(s.math("FLOOR", block), 0.37))
        return total(z, times(first, 17.0), times(second, 10.0), times(jump, 14.0))

    def both(self, image, size, tall=None):
        v = self.s.math("MULTIPLY", self.height, 1.0 / (tall or size))
        return [self.s.picture(image, self.s.join(self.s.math("MULTIPLY", u, 1.0 / size), v, 0.0)) for u in (self.y, self.x)]

    def color(self, image, size, mean, tall=None):
        a, b = self.both(image, size, tall)
        return self.s.split(far_mean(self.s, self.s.mix(b, a, self.face), mean, size))

    def slope(self, image, size):
        """The normal picture as a change of the world normal, in Unreal axes."""
        s = self.s
        a, b = (s.split(far_mean(s, v, (0.5, 0.5, 1.0), size)) for v in self.both(image, size))
        full = lambda v: s.math("SUBTRACT", s.math("MULTIPLY", v, 2.0), 1.0)
        other = s.math("SUBTRACT", 1.0, self.face)
        up = s.math("MULTIPLY", s.lerp(full(b[1]), full(a[1]), self.face), -1.0)
        return s.math("MULTIPLY", full(b[0]), other), s.math("MULTIPLY", full(a[0]), self.face), up


CLIFF_MEAN, MASK_MEAN = (0.49, 0.04, 0.50), (0.1, 0.5, 0.1)


def turned(s, slope):
    """The normal of the mesh + a slope in Unreal axes."""
    return s.vec("NORMALIZE", s.vec("ADD", s.node("NewGeometry").outputs["Normal"], s.join(slope[0], s.math("MULTIPLY", slope[1], -1.0), slope[2])))


def unreal_numbers(name, script="make_materials"):
    """The value of a line `NAME = ...` or `A, NAME = ...` in a script for Unreal."""
    with open(os.path.join(ROOT, "Scripts", script + ".py"), encoding="utf-8") as file:
        for line in file:
            names = [part.strip() for part in line.split("=")[0].split(",")]
            if "=" in line and name in names and not line.startswith(" "):
                value = ast.literal_eval(line.split("=", 1)[1].split("#")[0].strip())
                return value[names.index(name)] if len(names) > 1 else value
    raise SystemExit(f"{name} is not in {script}.py")


def snow_flakes(s, sun, layers=None, at=None):
    """snow_flakes() of Scripts/make_materials.py. Metres. Unreal axes for the tilt."""
    close, most = unreal_numbers("FLAKE_CLOSE"), unreal_numbers("FLAKE_TILT")
    times = lambda *v: s.math("MULTIPLY", *v)
    place = s.node("NewGeometry")
    mirror = s.vec("NORMALIZE", s.vec("ADD", place.outputs["Incoming"], (sun[0], -sun[1], sun[2])))
    mx, my, mz = s.split(mirror)
    up = s.math("MAXIMUM", mz, 0.05)
    tilt = s.math("DIVIDE", mx, up), s.math("DIVIDE", times(my, -1.0), up)
    x, y, _ = s.split(place.outputs["Position"])
    at = at or (x, times(y, -1.0))
    away, amount = s.node("CameraData").outputs["View Z Depth"], 0.0
    length = lambda a, b: s.math("SQRT", s.math("ADD", times(a, a), times(b, b)))
    for cell, near, far in layers or unreal_numbers("FLAKE_LAYERS"):
        spot = [times(s.math("FRACT", times(v, 100 / (256 * cell))), 256.0) for v in at]
        whole = [s.math("FLOOR", v) for v in spot]
        miss = []
        for k, (a, b, c) in enumerate(((0.1271, 0.3117, 437.585), (0.2695, 0.1833, 621.231))):
            wave = s.math("SINE", times(s.math("ADD", times(whole[0], a), times(whole[1], b)), 2 * math.pi))
            own = times(s.math("SUBTRACT", s.math("FRACT", times(wave, c)), 0.5), most)
            miss.append(s.math("SUBTRACT", own, tilt[k]))
        part = limited(s, length(*miss), -2.0 / close, 2.0)
        part = times(part, limited(s, length(*(s.math("SUBTRACT", s.math("FRACT", v), 0.5) for v in spot)), -4.0, 1.9))
        part = times(part, limited(s, away, -100 / (far[1] - far[0]), far[1] / (far[1] - far[0])))
        if near:
            part = times(part, limited(s, away, 100 / (near[1] - near[0]), -near[0] / (near[1] - near[0])))
        amount = s.math("ADD", amount, part)
    return mirror, amount


def snow_textured(textures, sun):
    """snow_with_textures() of Scripts/make_materials.py, with the same constants."""
    def build(s):
        at = s.node("NewGeometry").outputs["Position"]
        x, y, _ = s.split(at)
        flat = lambda size: s.vec("SCALE", s.join(x, y, 0.0), 1.0 / size)
        total = lambda *v: v[0] if len(v) == 1 else s.math("ADD", v[0], total(*v[1:]))
        times = lambda *v: s.math("MULTIPLY", *v)
        pack = load(textures["snow_pack"], True)
        near = s.split(far_mean(s, s.picture(pack, flat(4.0)), (0.5, 0.5, 0.5), 4.0))
        far = s.split(far_mean(s, s.picture(pack, flat(17.3)), (0.5, 0.5, 0.5), 17.3))[0]
        grain = limited(s, times(near[0], far), 4.0, -0.5)
        vertex = s.node("VertexColor", layer_name="Color")
        white = s.vec("MULTIPLY", vertex.outputs[0], s.mix((0.73, 0.80, 0.91), (0.98, 0.98, 0.98), grain))

        walls = Walls(s, bent=True, single=True)
        cliff = load(textures["cliff"], True)
        beside = unreal_numbers("ROCK_BESIDE") / 100
        small, large = walls.color(cliff, 8.0, CLIFF_MEAN), walls.color(load(textures["crag"], True), beside, (0.5, 0.5, 0.5))
        dark = s.vec("SCALE", (0.104, 0.106, 0.120), times(times(small[0], large[0]), 4.0))
        icy = limited(s, total(times(large[2], 2.0), times(large[1], 1.6), times(small[0], 0.7)), 10.0, -10.0 * unreal_numbers("ICE_FROM"))
        dark = s.mix(dark, s.mix((0.10, 0.24, 0.33), (0.42, 0.60, 0.68), small[0]), icy)
        gully = total(times(large[2], 2.3), times(small[1], 0.35), times(large[1], unreal_numbers("COVER_LEDGE")))
        gully = s.lerp(gully, unreal_numbers("COVER_FAR"), limited(s, s.node("CameraData").outputs["View Z Depth"], 1 / 1500, -0.6))
        cover = limited(s, total(times(walls.up, 8.0), gully), 1.0, unreal_numbers("COVER_SHIFT"))
        rock = limited(s, total(times(vertex.outputs["Alpha"], 1.1), times(cover, -1.2)), 5.0, 0.0)

        n = s.split(far_mean(s, s.picture(load(textures["snow_ripple"], True), flat(4.0)), (0.5, 0.5, 1.0), 4.0))
        slope = [*(times(s.math("SUBTRACT", n[k], 0.5), 2.0) for k in (0, 1)), 0.0]
        relief = load(textures["cliff_normal"], True)
        stone = [s.math("ADD", *pair) for pair in zip(walls.slope(relief, 8.0), walls.slope(load(textures["crag_normal"], True), beside))]
        slope = [s.lerp(slope[k], stone[k], rock) for k in range(3)]
        rough = s.lerp(s.lerp(0.50, 0.85, near[1]), s.lerp(0.88, 0.30, icy), rock)
        mirror, flake = snow_flakes(s, sun)
        snowy = s.math("SUBTRACT", 1.0, rock)
        flake = times(flake, snowy)
        inside = s.vec("SCALE", s.vec("MULTIPLY", vertex.outputs[0], unreal_numbers("SNOW_INSIDE")), snowy)
        return dict(color=s.mix(white, dark, rock), rough=s.lerp(rough, unreal_numbers("FLAKE_ROUGH"), flake), specular=s.lerp(0.35, 1.0, flake),
                    normal=s.mix(turned(s, slope), mirror, flake), inside=inside, thick=unreal_numbers("SNOW_THICK"))
    return build


def mountain(textures, index):
    """M_Mountain of Scripts/make_materials.py, with the same constants."""
    def build(s):
        times = lambda *v: s.math("MULTIPLY", *v)
        total = lambda *v: v[0] if len(v) == 1 else s.math("ADD", v[0], total(*v[1:]))
        # Blender has the first row at the bottom, Unreal at the top.
        u, v, _ = s.split(s.node("UVMap", uv_map="UV").outputs[0])
        uv = s.join(total(u, 0.5), s.math("SUBTRACT", 0.5, v), 0.0)
        shape, cover = (load(textures[f"mountain_{index}_{end}"], True) for end in "ab")
        nx, ny, snow = s.split(s.picture(shape, uv))
        ice, open_sky, shade = s.split(s.picture(cover, uv))
        vertex = s.node("VertexColor", layer_name="Color")
        use = vertex.outputs["Alpha"]

        # The direction of the surface from the picture, beside the course the one of the mesh.
        nx, ny = (total(times(value, 2.0), -1.0) for value in (nx, ny))
        nz = s.math("SQRT", limited(s, total(times(nx, nx), times(ny, ny)), -1.0, 1.0))
        normal = s.mix(s.node("NewGeometry").outputs["Normal"], s.join(nx, times(ny, -1.0), nz), use)

        walls = Walls(s, bent=True, single=True, normal=normal, tilt=ROCK_TILT)
        crag, half = load(textures["crag"], True), (0.5, 0.5, 0.5)
        small, large = walls.color(crag, ROCK_SMALL, half), walls.color(crag, ROCK_LARGE, half)
        layers = times(small[0], large[0])
        # Snow stays longest on the ledges and in the corners of the rock.
        edge = total(times(small[1], 0.8), large[1])
        white = limited(s, total(snow, times(edge, 0.9)), 7.0, -8.9)
        white = s.lerp(1.0, white, use)
        frozen = times(limited(s, total(ice, times(small[1], 0.8)), 3.0, -2.0), use)

        stone = s.vec("SCALE", s.mix((0.125, 0.112, 0.104), (0.092, 0.097, 0.110), large[2]), times(layers, 4.0))
        stone = s.mix(stone, s.mix((0.10, 0.24, 0.33), (0.42, 0.60, 0.68), small[0]), frozen)
        snowy = s.vec("MULTIPLY", vertex.outputs[0], (0.94, 0.975, 1.025))
        color = s.mix(stone, snowy, white)
        dark = times(s.lerp(1.0, shade, use), s.lerp(1.0, s.lerp(0.45, 1.0, open_sky), use))
        color = s.vec("SCALE", color, dark)

        relief = load(textures["crag_normal"], True)
        rocky = times(s.math("SUBTRACT", 1.0, white), 1.0)
        slope = [times(s.math("ADD", *pair), rocky) for pair in zip(walls.slope(relief, ROCK_SMALL), walls.slope(relief, ROCK_LARGE))]
        normal = s.vec("NORMALIZE", s.vec("ADD", normal, s.join(slope[0], times(slope[1], -1.0), slope[2])))
        return dict(color=color, rough=s.lerp(s.lerp(0.88, 0.30, frozen), 0.68, white), specular=0.35, normal=normal)
    return build


# The same numbers as in Scripts/make_materials.py. Metres.
ROCK_SMALL, ROCK_LARGE, ROCK_TILT = 85.0, 390.0, (0.13, 0.24)


def ice_plain(s):
    grain = s.noise(s.node("NewGeometry").outputs["Position"], 1 / 1.5, 2.0)
    return dict(color=s.vec("SCALE", (0.12, 0.34, 0.50), s.lerp(0.55, 1.5, s.step(grain, 0.2, 0.8))), rough=0.12, specular=0.9)


def ice_textured(textures):
    """ice_with_textures() without the light that goes into the ice."""
    def build(s):
        walls = Walls(s)
        image = load(textures["ice_mask"], True)
        top, deep = walls.color(image, 5.2, MASK_MEAN), walls.color(image, 6.4, MASK_MEAN)
        place = s.node("NewGeometry")
        edge = s.math("SUBTRACT", 1.0, s.math("ABSOLUTE", s.vec("DOT_PRODUCT", place.outputs["Normal"], place.outputs["Incoming"])))
        rim = s.math("POWER", edge, 2.5)
        pale = s.math("ADD", s.math("MULTIPLY", rim, 0.55), s.math("ADD", s.math("MULTIPLY", top[0], 0.34), s.math("MULTIPLY", deep[0], 0.16)))
        inner = s.mix((0.055, 0.125, 0.165), (0.190, 0.320, 0.370), deep[1])
        frost = limited(s, s.math("ADD", limited(s, walls.up, 2.6, -0.95), s.math("MULTIPLY", top[1], 0.7)), 2.6, -1.35)
        color = s.mix(s.mix(inner, (0.70, 0.84, 0.88), limited(s, pale, 1.0, 0.0)), (0.82, 0.88, 0.95), frost)
        return dict(color=color, rough=s.lerp(s.lerp(0.04, 0.24, top[1]), 0.75, frost), specular=0.7)
    return build


def cave(textures):
    """M_IceCave of Scripts/make_materials.py: the light is in the vertex colour, and the pictures add cracks, clouds and frost."""
    def build(s):
        vertex = s.node("VertexColor", layer_name="Color")
        light = s.vec("SCALE", s.vec("MULTIPLY", vertex.outputs[0], vertex.outputs[0]), 3.0)
        if "ice_mask" not in textures or "snow_pack" not in textures:
            return dict(color=light, opacity=1.0)
        walls = Walls(s)
        x, y, _ = s.split(s.node("NewGeometry").outputs["Position"])
        flat = lambda size: s.vec("SCALE", s.join(x, y, 0.0), 1.0 / size)
        level = limited(s, s.math("ABSOLUTE", walls.up), 4.0, -2.2)
        image = load(textures["ice_mask"], True)
        top, deep = (s.split(s.mix(s.join(*walls.color(image, size, MASK_MEAN)), far_mean(s, s.picture(image, flat(size)), MASK_MEAN, size), level)) for size in (4.2, 6.4))
        total = lambda *v: v[0] if len(v) == 1 else s.math("ADD", v[0], total(*v[1:]))
        place = s.node("NewGeometry")
        edge = s.math("SUBTRACT", 1.0, s.math("ABSOLUTE", s.vec("DOT_PRODUCT", place.outputs["Normal"], place.outputs["Incoming"])))
        parts = ((top[1], 0.85), (deep[1], 0.60), (top[0], 0.30), (deep[0], 0.20), (s.math("POWER", edge, 3.0), 0.6))
        ice = total(0.20, *(s.math("MULTIPLY", v, k) for v, k in parts))
        pack = s.split(far_mean(s, s.picture(load(textures["snow_pack"], True), flat(2.5)), (0.5, 0.5, 0.0), 2.5))[0]
        return dict(color=s.vec("SCALE", light, s.lerp(ice, s.lerp(0.72, 1.28, pack), vertex.outputs["Alpha"])), opacity=1.0)
    return build


def beam(s):
    """M_FxStreak in the middle of its picture."""
    vertex = s.node("VertexColor", layer_name="Color")
    return dict(color=vertex.outputs[0], opacity=vertex.outputs["Alpha"])


def cloud_sea(world):
    """M_CloudSea of Scripts/make_sky_materials.py, and the light that CourseSky.cpp writes into the vertices."""
    def build(s):
        place, vertex = s.node("NewGeometry"), s.node("VertexColor", layer_name="Color")
        facing = s.vec("DOT_PRODUCT", place.outputs["Normal"], (world.sun[0], -world.sun[1], world.sun[2]))
        light = limited(s, facing, 1.5, 0.10)
        light = s.math("MULTIPLY", light, s.lerp(0.85, 1.15, s.split(vertex.outputs[0])[0]))
        puff = s.noise(place.outputs["Position"], 95.0, 3.0)
        light = limited(s, s.math("ADD", light, s.math("MULTIPLY", s.math("SUBTRACT", puff, 0.5), 0.5)), 1.0, 0.0)
        thick = limited(s, s.math("ADD", s.math("MULTIPLY", vertex.outputs["Alpha"], 1.6), s.math("MULTIPLY", s.math("SUBTRACT", puff, 0.5), 0.8)), 1.0, -0.15)
        return dict(color=s.mix(tuple(world.sky["CloudSeaShade"]), tuple(world.sky["CloudSeaLit"]), light), opacity=thick)
    return build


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
            style = "textured" if "snow_pack" in self.textures else "plain"
        if style == "textured" and "snow_pack" not in self.textures:
            raise SystemExit("--snow textured needs textures/snow_pack.jpg in an asset folder")
        return snow_plain(self.textures) if style == "plain" else snow_textured(self.textures, self.world.sun)

    def material(self, kind, color=None):
        key = (kind, tuple(color or ()))
        if key not in self.cache:
            build = {"snow": self.snow_material, "mountain": lambda: mountain(self.textures, self.view["index"]) if f"mountain_{self.view['index']}_a" in self.textures else self.snow_material(), "ice": lambda: ice_textured(self.textures) if "ice_mask" in self.textures else ice_plain, "cloud": lambda: cloud_sea(self.world), "cave": lambda: cave(self.textures), "beam": lambda: beam, "block": lambda: lambda s: dict(color=tuple(color))}[kind]()
            self.cache[key] = self.world.material(kind, build)
        return self.cache[key]

    def terrain(self, folder, item):
        raw = np.fromfile(os.path.join(folder, item["name"] + ".bin"), np.float32)
        points = raw[:item["points"] * 10].reshape(-1, 10)
        count = item["points"] * 10 + item["triangles"] * 3
        faces = raw[item["points"] * 10:count].view(np.int32).reshape(-1, 3)  # The mirror also turns Unreal's triangles.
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
        if item.get("uvs"):
            mesh.uv_layers.new(name="UV").data.foreach_set("uv", raw[count:].reshape(-1, 2)[faces.ravel()].copy().ravel())
        mesh.normals_split_custom_set_from_vertices((points[:, 3:6] * [1, -1, 1]).tolist())
        mesh.materials.append(self.material(item["kind"]))
        used = points[np.unique(faces)][:, :3] * [1, -1, 1]
        gap = np.linalg.norm(used[:, :2] - self.eye[:2], axis=1).min()
        self.add(mesh, Matrix(), item["cast"], gap < self.world.sky["ShadowFar"] and not item["name"].startswith("far"))

    def spray(self, folder):
        """Particles of SnowFx.h with M_FxSnow of Scripts/make_effect_materials.py."""
        points = np.fromfile(os.path.join(folder, "spray.bin"), np.float32).reshape(-1, 7)
        gain = unreal_numbers("FX_SNOW_GAIN", "make_effect_materials")
        mesh = bpy.data.meshes.new("spray")
        mesh.from_pydata((points[:, :3] * [1, -1, 1]).tolist(), [], np.arange(len(points)).reshape(-1, 4).tolist())
        mesh.color_attributes.new("Color", "FLOAT_COLOR", "POINT").data.foreach_set("color", points[:, 3:].copy().ravel())
        mesh.uv_layers.new(name="UV").data.foreach_set("uv", np.tile(np.float32([0, 0, 1, 0, 1, 1, 0, 1]), len(points) // 4))

        def build(s):
            vertex = s.node("VertexColor", layer_name="Color")
            shape = s.split(s.picture(load(self.textures["snow_puff"], True), s.node("UVMap", uv_map="UV").outputs[0]))[0]
            return dict(color=s.vec("SCALE", vertex.outputs[0], gain), opacity=s.math("MULTIPLY", shape, vertex.outputs["Alpha"]))
        mesh.materials.append(self.world.material("spray", build))
        self.add(mesh, Matrix(), False, True)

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
            if name.startswith("feature_") and name != "feature_materials":
                self.model("feature_materials")  # It has the pictures of all shared materials.
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=self.models[name], loglevel=50)
            parts = []
            made = [o for o in bpy.data.objects if o not in before]
            bpy.context.view_layer.update()
            for part in made:
                if part.type == "MESH":
                    for k, slot in enumerate(part.data.materials):
                        if slot:
                            # Models of one folder share their materials.
                            same = (os.path.dirname(self.models[name]), slot.name.split(".")[0], bool(part.data.color_attributes))
                            if same not in self.cache:
                                self.convert(slot, name.startswith(("feature_", *("scan_" + kind for kind in unreal_numbers("FADES", "import_scans")))))
                                self.cache[same] = slot
                            part.data.materials[k] = self.cache[same]
                    parts.append((part.data, part.matrix_world.copy()))
            for part in made:
                bpy.data.objects.remove(part)
            self.cache[key] = parts
        return self.cache[key]

    def convert(self, material, fade=False):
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
        if material.name.split(".")[0] == "Rock" and "cliff" in self.textures:
            walls = Walls(s)
            layers = walls.color(load(self.textures["cliff"], True), 4.2, CLIFF_MEAN)
            stone = s.vec("MULTIPLY", s.vec("SCALE", (0.104, 0.106, 0.120), s.math("MULTIPLY", layers[0], 2.0)), s.node("VertexColor").outputs[0])
            lies = s.math("ADD", s.math("MULTIPLY", layers[1], 0.9), limited(s, walls.up, 3.0, -1.65))
            lies = limited(s, s.math("ADD", lies, s.math("MULTIPLY", layers[0], -0.5)), 5.0, -1.0)
            color = s.mix(stone, (0.80, 0.85, 0.92), lies)
            rough = 0.86
        elif material.name.split(".")[0] == "Ice" and "ice_mask" in self.textures:
            built = ice_textured(self.textures)(s)
            color, rough = built["color"], built["rough"]
        elif not old.inputs["Base Color"].is_linked:
            # M_Model multiplies with the vertex colour. Blender gives black when a mesh has none.
            if any(m.color_attributes for m in bpy.data.meshes if m.materials.get(material.name)):
                color = s.vec("MULTIPLY", color, s.node("VertexColor").outputs[0])
        normal = read(old.inputs["Normal"]) if old.inputs["Normal"].is_linked else None
        named = material.name.split(".")[0]
        boughs = old.inputs["Alpha"].is_linked
        specular, extra = 0.5, {}
        if fade and (boughs or named in unreal_numbers("BARK_MEAN", "tree_snow")):
            # tree_snow.py: snow on trees has the colour of the snow on the ground, and lies on the side of the wind.
            number = lambda name: unreal_numbers(name, "tree_snow")
            times, plus = (lambda a, b: s.math("MULTIPLY", a, b)), (lambda a, b: s.math("ADD", a, b))
            place, side = s.node("NewGeometry"), number("WIND_SIDE")
            side = (side[0], -side[1], side[2])
            facing = s.vec("DOT_PRODUCT", place.outputs["Normal"], side)
            heavy = limited(s, s.split(s.node("ObjectInfo").outputs["Color"])[0], 25.0, -25.0 * number("HEAVY_FROM"))
            red = s.split(color)[0]
            if boughs:
                open_part = limited(s, s.split(place.outputs["Normal"])[2], 1.0, 0.6)
                more = plus(times(facing, number("WIND_BOUGH")), times(times(heavy, open_part), number("HEAVY_BOUGH")))
                snow = limited(s, plus(red, more), number("TREE_SNOW_GAIN"), -number("TREE_SNOW_FROM") * number("TREE_SNOW_GAIN"))
            else:
                plates = times(plus(s.math("DIVIDE", red, number("BARK_MEAN")[named]), -1.0), number("BARK_PLATES"))
                wave = lambda x, y, z: s.math("SINE", times(s.vec("DOT_PRODUCT", place.outputs["Position"], (1 / x, -1 / y, 1 / z)), 2 * math.pi))
                gaps = times(times(wave(11.0, 9.0, 2.9), wave(-7.0, 12.0, 7.3)), number("BARK_GAPS"))
                amount = plus(plus(times(facing, number("BARK_FACE")), number("BARK_SHIFT")), plus(plus(plates, gaps), times(heavy, number("HEAVY_BARK"))))
                snow = limited(s, amount, number("BARK_HARD"), 0.0)
            for name in ("SNOW_INSIDE", "SNOW_THICK", "FLAKE_CLOSE", "FLAKE_TILT", "FLAKE_ROUGH"):
                if number(name) != unreal_numbers(name):
                    raise SystemExit(f"{name} in tree_snow.py is not the same as in make_materials.py")
            px, py, pz = s.split(place.outputs["Position"])
            at = plus(px, times(pz, 0.7)), plus(times(py, -1.0), times(pz, 0.7))
            size = number("TREE_GRAIN") / 100
            pack = s.split(far_mean(s, s.picture(load(self.textures["snow_pack"], True), s.join(times(at[0], 1 / size), times(at[1], 1 / size), 0.0)), (0.5, 0.5, 0.5), size))
            white = s.mix(number("SNOW_DARK"), number("SNOW_LIGHT"), limited(s, pack[0], 2.0, -0.5))
            if boughs:
                white = s.vec("MULTIPLY", white, s.mix(number("SNOW_HOLLOW"), (1.0, 1.0, 1.0), limited(s, red, number("HOLLOW_GAIN"), 0.0)))
            wave = s.split(far_mean(s, s.picture(load(self.textures["snow_ripple"], True), s.join(times(at[0], 1 / size), times(at[1], 1 / size), 0.0)), (0.5, 0.5, 1.0), size))
            level = s.join(times(plus(wave[0], -0.5), 2.0), times(plus(wave[1], -0.5), -2.0), 0.0)
            color = s.mix(color, white, snow)
            mirror, flake = snow_flakes(s, self.world.sun, ((number("TREE_FLAKE"), None, number("TREE_FLAKE_FAR")),), at)
            flake = times(flake, snow)
            rough = s.lerp(s.lerp(rough, s.lerp(0.50, 0.85, pack[1]), snow), number("FLAKE_ROUGH"), flake)
            extra = dict(inside=s.vec("SCALE", number("SNOW_INSIDE"), snow), thick=number("SNOW_THICK"))
            specular = s.lerp(s.lerp(0.5, 0.35, snow), 1.0, flake)
            bump = place.outputs["Normal"] if normal is None else normal
            normal = s.vec("NORMALIZE", s.mix(s.mix(bump, s.vec("ADD", (0.0, 0.0, 1.0) if boughs else side, level), times(snow, 0.65 if boughs else 0.4)), mirror, flake))
        result = self.world.surface(s, color, rough, specular, normal, **extra)
        power = read(old.inputs["Emission Strength"])
        if old.inputs["Emission Color"].is_linked or max(read(old.inputs["Emission Color"])) * power > 0:
            glow, sum_ = s.node("Emission"), s.node("AddShader")
            s.put(read(old.inputs["Emission Color"]), glow.inputs["Color"])
            s.put(power, glow.inputs["Strength"])
            s.put(result, sum_.inputs[0])
            s.put(glow.outputs[0], sum_.inputs[1])
            result = sum_.outputs[0]
        alpha = old.inputs["Alpha"]
        mask = {"Branch": "tree_mask", "FarTree": "far_mask"}.get(material.name.split(".")[0])
        if mask in self.textures or alpha.is_linked:
            hide, both = s.node("BsdfTransparent"), s.node("MixShader")
            seen = s.split(s.picture(load(self.textures[mask], True), s.node("TexCoord").outputs["UV"]))[0] if mask in self.textures else read(alpha)
            s.put(s.math("GREATER_THAN", seen, 0.33), both.inputs[0])
            s.put(hide.outputs[0], both.inputs[1])
            s.put(result, both.inputs[2])
            result = both.outputs[0]
        if fade:
            # see_through.py: things between the camera and the rider. Unreal draws dots, this is the same part of the light.
            number = lambda name: unreal_numbers(name, "see_through")
            view = s.node("CameraData")
            down = math.radians(number("RIDER_DOWN"))
            facing = s.vec("DOT_PRODUCT", s.vec("NORMALIZE", view.outputs["View Vector"]), (0.0, -math.sin(down), math.cos(down)))
            ramp = lambda v, a, b: limited(s, v, 1 / (b - a), -a / (b - a))
            clear = s.math("MAXIMUM", ramp(facing, *(math.cos(math.radians(number(name))) for name in ("CONE_IN", "CONE_OUT"))),
                           ramp(view.outputs["View Distance"], number("RIDER_NEAR"), number("RIDER_FAR")))
            clear = s.math("MULTIPLY", s.math("MAXIMUM", clear, number("LEAST")), ramp(view.outputs["View Distance"], number("LENS_NEAR"), number("LENS_FAR")))
            # The same dots for all layers, as in the game. 1600 x 900 is the picture of the game.
            pixel = s.vec("FLOOR", s.vec("MULTIPLY", s.node("TexCoord").outputs["Window"], (1600.0, 900.0, 0.0)))
            dots = s.math("FRACT", s.math("MULTIPLY", s.math("FRACT", s.vec("DOT_PRODUCT", pixel, (0.06711056, 0.00583715, 0.0))), 52.9829189))
            clear = s.math("GREATER_THAN", clear, dots)
            gone, both = s.node("BsdfTransparent"), s.node("MixShader")
            s.put(s.math("MULTIPLY", s.math("SUBTRACT", 1.0, clear), s.node("LightPath").outputs["Is Camera Ray"]), both.inputs[0])
            s.put(result, both.inputs[1])
            s.put(gone.outputs[0], both.inputs[2])
            result = both.outputs[0]
        s.put(result, out.inputs["Surface"])

    def place(self, parts, unreal, cast, random=0.0):
        """unreal: three axes and a position, in rows."""
        world = np.eye(4)
        world[:3, :3] = FLIP @ unreal[:3].T @ FLIP
        world[:3, 3] = FLIP @ unreal[3]
        near = np.linalg.norm(world[:2, 3] - self.eye[:2]) < self.world.sky["ShadowFar"]
        for mesh, local in parts:
            self.add(mesh, Matrix(world.tolist()) @ local, cast, near).color = (random, 0, 0, 1)

    def bent(self, parts, random, size):
        """bend() of tree_snow.py: boughs hang down. Four steps, so that few meshes are made."""
        number = lambda name: unreal_numbers(name, "tree_snow")
        heavy = random > number("HEAVY_FROM")
        step = 3 if heavy else int(random / number("HEAVY_FROM") * 2.999)
        key = ("bent", parts[0][0].name, step)
        if key not in self.cache:
            most = number("BEND_LEAST") + number("BEND_RANDOM") * (0.9 if heavy else (step + 0.5) / 3 * number("HEAVY_FROM")) + heavy * number("HEAVY_BEND")
            made = []
            for mesh, local in parts:
                mesh, turn = mesh.copy(), np.array(local)
                v = np.empty(len(mesh.vertices) * 3)
                mesh.vertices.foreach_get("co", v)
                v = v.reshape(-1, 3) @ turn[:3, :3].T + turn[:3, 3]
                long = np.linalg.norm(v[:, :2], axis=1)
                slope = most * long / (long + number("BEND_SOFT") / size)
                v[:, 2] -= slope * long
                v[:, :2] *= (1 - slope ** 2 / 2)[:, None]
                mesh.vertices.foreach_set("co", ((v - turn[:3, 3]) @ np.linalg.inv(turn[:3, :3]).T).ravel())
                mesh.update()
                made.append((mesh, local))
            self.cache[key] = made
        return self.cache[key]

    def instances(self, folder, item):
        rows = np.fromfile(os.path.join(folder, item["name"] + ".bin"), np.float64).reshape(-1, 4, 3)
        parts = self.model(item["shape"]) if item["material"] == "model" else self.shape(item["shape"], self.material(item["material"], item["color"]))
        # Detail levels, as SCREEN_SIZES and FAR_SCREEN_SIZE of the import scripts. (distance, parts), the last one that fits.
        levels = [(0.0, parts)]
        if item["material"] == "model":
            name = item["shape"]
            tall = max(np.linalg.norm(np.ptp(np.array([matrix @ v.co for v in mesh.vertices]), axis=0)) for mesh, matrix in parts)
            sizes = (("_lod1", 0.20), ("_lod2", 0.055), ("_far", 0.14))
            if name.startswith("feature_"):
                with open(os.path.join(os.path.dirname(self.models[name]), "features.json"), encoding="utf-8") as file:
                    screens = json.load(file)[name[8:]]["screens"]
                sizes = list(zip([end for end in ("_lod1", "_lod2", "_far") if name + end in self.models], screens))
            for end, part in sizes:
                if name + end in self.models:
                    levels.append((tall / (2 * part * math.tan(math.radians(self.view["fov"] / 2))) * 16 / 9, self.model(name + end)))
        tree = item["shape"].startswith(("feature_big_tree", "scan_fir"))
        chance = np.random.default_rng(len(rows)).random(len(rows))
        for row, random in zip(rows, chance):
            size = np.abs(row[:3]).sum()
            if row[3][0] + size * 20 < self.eye[0] - 60:
                continue  # Far behind the camera.
            away = np.linalg.norm(row[3] * [1, -1, 1] - self.eye) / np.linalg.norm(row[0])
            fits = [level for start, level in levels if away >= start][-1]
            self.place(self.bent(fits, random, np.linalg.norm(row[0])) if tree else fits, row, item["cast"], random)

    def skinned_rider(self, art, folder, rider):
        """The rider of Art/make_rider.py. Art/render_rider.py moves it with the code of the game."""
        sys.path.insert(0, art)
        import render_rider
        skin = render_rider.Rider(folder)
        base = np.eye(4)
        rows = np.array(rider["place"]).reshape(4, 3)
        base[:3, :3], base[:3, 3] = FLIP @ rows[:3].T @ FLIP, FLIP @ rows[3]
        skin.show(skin.frames([rider["pose"]])[-1], Matrix(base.tolist()) @ Matrix.Translation((0, 0, -0.5 if rider["air"] else 0)))  # The tool lifts it by 0.5 m.
        for part in (skin.object, skin.board):
            for collection in list(part.users_collection):
                collection.objects.unlink(part)
            self.scene.collection.objects.link(part)
            self.near.objects.link(part)
            self.casts.objects.link(part)
            for slot in part.data.materials:
                self.convert(slot)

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
    if view["cloudsea"] < 0:
        sky["LowOffset"] = view["cloudsea"] - 40 - view["fogz"]  # As in ACourseSky::Apply.
    if o.exposure is not None:
        sky["Exposure"] = o.exposure
    world = World(sky, view)
    world.images()
    scene = bpy.context.scene
    stage = Stage(view, world, models, textures, o)
    for item in view["items"]:  # First, because Blender is slow at this when many objects exist.
        if item["type"] == "set" and item["material"] == "model":
            for end in ("", "_lod1", "_lod2", "_far"):
                if item["shape"] + end in models:
                    stage.model(item["shape"] + end)
    for item in view["items"]:
        if item["type"] != "spray":
            (stage.terrain if item["type"] == "mesh" else stage.instances)(folder, item)
    for text, spot in zip(o.place, view["spots"]):
        name, _, _, turn, scale = text.split(",")
        a, k = math.radians(float(turn)), float(scale)
        row = np.array([[math.cos(a) * k, math.sin(a) * k, 0], [-math.sin(a) * k, math.cos(a) * k, 0], [0, 0, k], spot])
        stage.place(stage.model(name), row, True)
    if os.environ.get("PREVIEW_SKIN"):
        stage.skinned_rider(o.rider, folder, view["rider"])
    stage.lights()
    front, right, up = camera(scene, view)

    width, height = map(int, o.size.split("x"))
    scene.world = bpy.data.worlds.new("black")
    scene.render.engine = "CYCLES"
    c = scene.cycles
    c.samples, c.use_denoising, c.use_adaptive_sampling = o.samples, not o.raw, False
    c.max_bounces = 0
    c.transparent_max_bounces = 48  # Many tree cards stand behind each other.
    scene.render.threads_mode, scene.render.threads = "FIXED", o.threads
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.render.image_settings.file_format = "OPEN_EXR"
    scene.render.image_settings.color_mode = "RGBA"
    path = os.path.join(folder, "light.exr")
    scene.render.filepath = path

    def shot():
        bpy.ops.render.render(write_still=True)
        image = bpy.data.images.load(path)
        pixels = np.empty(width * height * 4, np.float32)
        image.pixels.foreach_get(pixels)
        bpy.data.images.remove(image)
        return pixels.reshape(height, width, 4)[::-1].astype(float)

    pixels, spray = shot(), None
    if any(item["type"] == "spray" for item in view["items"]) and "snow_puff" in textures:
        # Particles have no shadow and do not make corners darker. So they get a picture of their own, behind solid objects.
        for thing in scene.objects:
            thing.is_holdout = True
        for simple in ("snow", "ice"):  # Only their outline counts now, so they need no costly material.
            if simple in bpy.data.materials:
                tree = bpy.data.materials[simple].node_tree
                pin = next(n for n in tree.nodes if n.type == "OUTPUT_MATERIAL").inputs["Surface"]
                tree.links.new(tree.nodes.new("ShaderNodeBsdfDiffuse").outputs[0], pin)
        stage.spray(folder)
        c.transparent_max_bounces, c.use_denoising, c.samples = 256, False, 32  # Few samples would show the soft particles as dots.
        spray = shot()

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
    if "CloudColor" in sky and not o.no_clouds:
        color, cover = Look.clouds(sky, world.eye, dirs, world.sun)
        back = back + (color - back) * cover
    light = pixels[..., :3] + (1 - pixels[..., 3:]) * back
    if spray is not None:
        light = spray[..., :3] + (1 - spray[..., 3:]) * light
    return light, sky, world


def main():
    o = options()
    os.makedirs(o.out, exist_ok=True)
    if o.camera:
        os.environ["PREVIEW_CAMERA"] = o.camera
    if os.path.exists(os.path.join(o.rider, "rider", "rider.glb")):
        os.environ["PREVIEW_SKIN"] = "1"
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
