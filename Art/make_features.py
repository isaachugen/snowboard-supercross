"""Makes the mine railway, the giant trunk, the wrecks and the very old trees of Cornice Rush. All designs are our own.

    python Art/make_features.py                      all models (Python with "bpy", "numpy" and "Pillow")
    python Art/make_features.py mine_cart wreck_bus  only these models
    python Art/make_features.py --out DIR ...        writes to a different folder
    python Art/make_features.py --sheet DIR ...      also makes a picture of each model

Output: Art/features/<name>.glb, <name>_lod1.glb, <name>_lod2.glb (or <name>_far.glb for trees) and features.json.
Scripts/import_features.py reads them on the Mac. The lower detail levels have no pictures: they use the same materials.

Axes: X = downhill, Y = LEFT, Z = up (Blender). Unreal then has Y = right. Units: metres.
Source/SnowboardSupercross/FeatureLayout.h has the same sizes. For things to grind, Z = 0 is the line of the board.
Two kinds of surfaces:
- Shared ones that repeat each 1 to 2 metres with 2048 pixels (bark, timber, rust, snow). They are in materials.glb. Models have only their names.
- Painted things (wrecks, cart, sign) get their own picture set with paint, rust, dirt, frost and shade.
CC0 sources (see assets/CREDITS.md): branches from Art/scans/fir_tall.glb, and pictures from Poly Haven in the folder FEATURE_TEXTURES. Get them with
    python Tools/scans/texfetch.py DIR 2k pine_bark metasequoia_bark rust_coarse_01 rusty_metal_04 snow_02 rock_08
"""
import io
import json
import math
import os
import random
import struct
import sys
import tempfile

import bpy
import bmesh  # Only after bpy.
import numpy as np
from mathutils import Matrix, Vector, noise
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_venue as venue

OUT = os.path.join(HERE, "features")
TEMP = os.path.join(tempfile.gettempdir(), "cornice_feature_textures")
MARKER = os.path.join(os.path.dirname(HERE), "Content", "Fonts", "PermanentMarker-Regular.ttf")
GAUGE, PIECE = 0.76, 4.0
SOURCE = os.environ.get("FEATURE_TEXTURES", os.path.join(tempfile.gettempdir(), "feature_textures"))
MODELS = {}


def model(tris, texture=0, snow=None, middle=0.28, far=0.06):
    """tris: the most triangles of the near version. snow: settings for snow_cover."""
    def add(function):
        MODELS[function.__name__] = dict(make=function, tris=tris, texture=texture, snow=snow, middle=middle, far=far)
        return function
    return add


# ---------------------------------------------------------------- Shapes

class Shape:
    """Collects parts. Each face has a surface name and a picture position in metres (U along the grain)."""

    def __init__(self, seed=1):
        self.points, self.faces, self.uvs, self.surfaces, self.smooth = [], [], [], [], []
        self.rnd = random.Random(seed)
        self.stack = [Matrix()]

    def at(self, x=0, y=0, z=0, rx=0, ry=0, rz=0):
        m = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rz), 4, "Z") @ Matrix.Rotation(math.radians(ry), 4, "Y") @ Matrix.Rotation(math.radians(rx), 4, "X")
        return self.under(m)

    def under(self, matrix):
        shape = self

        class Move:
            def __enter__(self):
                shape.stack.append(shape.stack[-1] @ matrix)

            def __exit__(self, *_):
                shape.stack.pop()
        return Move()

    def add(self, points, faces, uvs, surface, smooth=False):
        first = len(self.points)
        m = self.stack[-1]
        self.points += [m @ Vector(p) for p in points]
        for face, uv in zip(faces, uvs):
            self.faces.append([first + i for i in face])
            self.uvs.append(uv)
            self.surfaces.append(surface)
            self.smooth.append(smooth)

    def box(self, size, surface, bevel=0.015, warp=0.0, dent=0.0, cuts=0):
        """A box around the origin with rounded edges. The grain follows its longest side."""
        b = bmesh.new()
        bmesh.ops.create_cube(b, size=1)
        for v in b.verts:
            v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
        if bevel > 0:
            bmesh.ops.bevel(b, geom=b.edges[:], offset=min(bevel, min(size) * 0.45), segments=1, affect="EDGES", profile=0.5)
        if cuts:
            long = [e for e in b.edges if e.calc_length() > 0.6 * max(size)]
            bmesh.ops.subdivide_edges(b, edges=long, cuts=cuts, use_grid_fill=True)
        if warp or dent:
            o = Vector([self.rnd.uniform(-50, 50) for _ in range(3)])
            for v in b.verts:
                v.co += noise.noise_vector(v.co * 0.9 + o) * warp + noise.noise_vector(v.co * 2.6 + o) * dent
        self.take(b, surface, max(range(3), key=lambda i: size[i]))

    def take(self, b, surface, grain=0, smooth=False):
        b.normal_update()
        b.verts.index_update()
        shift = (self.rnd.random() * 7, self.rnd.random() * 7)
        faces, uvs = [], []
        for f in b.faces:
            n = f.normal
            across = [i for i in range(3) if i != grain]
            side = across[0] if abs(n[across[1]]) > abs(n[across[0]]) else across[1]
            end = abs(n[grain]) > 0.8
            a, c = (across[0], across[1]) if end else (grain, side)
            faces.append([v.index for v in f.verts])
            uvs.append([(v.co[a] * (0.25 if end else 1) + shift[0], v.co[c] + shift[1]) for v in f.verts])
        self.add([v.co.copy() for v in b.verts], faces, uvs, surface, smooth)
        b.free()

    def beam(self, a, b, wide, high=None, surface="wood", bevel=0.02, warp=0.012, up=(0, 0, 1), over=0.0, cuts=2):
        """A timber from a to b."""
        a, b = Vector(a), Vector(b)
        way = (b - a).normalized()
        a, b = a - way * over, b + way * over
        up = Vector(up)
        if abs(way.dot(up)) > 0.97:
            up = Vector((1, 0, 0))
        y = up.cross(way).normalized()
        z = way.cross(y)
        m = Matrix((way, y, z)).transposed().to_4x4()
        m.translation = (a + b) / 2
        with self.under(m):
            self.box(((b - a).length, wide, high or wide), surface, bevel, warp, cuts=cuts)

    def rings(self, rings, surface, caps=(True, True), smooth=True, around=1.0, cap=None):
        """A skin over rings with equal numbers of points."""
        n = len(rings[0])
        points = [Vector(p) for r in rings for p in r]
        faces, uvs = [], []
        far = 0.0
        shift = self.rnd.random() * 5
        for i in range(len(rings) - 1):
            step = sum((Vector(rings[i + 1][k]) - Vector(rings[i][k])).length for k in range(n)) / n
            girth = [0.0]
            for k in range(n):
                girth.append(girth[-1] + (Vector(rings[i][(k + 1) % n]) - Vector(rings[i][k])).length)
            for k in range(n):
                q = (k + 1) % n
                faces.append([i * n + k, i * n + q, (i + 1) * n + q, (i + 1) * n + k])
                uvs.append([(far + shift, girth[k] * around), (far + shift, girth[k + 1] * around), (far + step + shift, girth[k + 1] * around), (far + step + shift, girth[k] * around)])
            far += step
        self.add(points, faces, uvs, surface, smooth)
        for on, ring, turn in ((caps[0], rings[0], -1), (caps[1], rings[-1], 1)):
            if on:
                c = sum((Vector(p) for p in ring), Vector()) / n
                pts = [Vector(p) for p in ring] + [c]
                order = [[k, (k + 1) % n, n] if turn > 0 else [(k + 1) % n, k, n] for k in range(n)]
                self.add(pts, order, [[(pts[i] - c).to_2d()[:] if abs((pts[i] - c).z) < 1e-4 else ((pts[i] - c).y, (pts[i] - c).z) for i in f] for f in order], cap or surface)

    def tube(self, path, radius, surface, sides=8, caps=(True, True), rough=0.0, cap=None):
        path = [Vector(p) for p in path]
        radius = radius if isinstance(radius, (list, tuple)) else [radius] * len(path)
        rings, side = [], None
        o = Vector([self.rnd.uniform(-50, 50) for _ in range(3)])
        for i, p in enumerate(path):
            way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
            if side is None:
                side = way.orthogonal().normalized()
            side = (side - way * side.dot(way)).normalized()
            other = way.cross(side)
            ring = []
            for k in range(sides):
                w = 2 * math.pi * k / sides
                d = side * math.cos(w) + other * math.sin(w)
                ring.append(p + d * radius[i] * (1 + rough * noise.noise(p * 0.8 + d * 1.5 + o)))
            rings.append(ring)
        self.rings(rings, surface, caps, cap=cap)

    def wheel(self, r, wide, surface, sides=16, hub=None):
        """A turned disc around the Y axis, at the origin."""
        profile = [(-wide / 2, r * 0.25), (-wide / 2, r * 0.8), (-wide / 2 + 0.01, r * 0.97), (0, r), (wide / 2 - 0.01, r * 0.97), (wide / 2, r * 0.8), (wide / 2 * 0.6, r * 0.72), (wide / 2 * 0.6, r * 0.25)] if hub is None else hub
        rings = [[(q * math.cos(2 * math.pi * k / sides), y, -q * math.sin(2 * math.pi * k / sides)) for k in range(sides)] for y, q in profile]
        self.rings(rings, surface)

    def sheet(self, nu, nv, at, surface, thick=0.0, skip=None, smooth=True, size=(1, 1)):
        """A bent plate: at(u, v) with u, v from 0 to 1. skip(i, j) makes holes."""
        def one(off):
            pts = [Vector(at(i / nu, j / nv)) + Vector(off) for j in range(nv + 1) for i in range(nu + 1)]
            cells = [(i, j) for j in range(nv) for i in range(nu) if not (skip and skip(i, j))]
            f = [[j * (nu + 1) + i, j * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i] for i, j in cells]
            uv = [[(size[0] * (k % (nu + 1)) / nu, size[1] * (k // (nu + 1)) / nv) for k in q] for q in f]
            return pts, f, uv
        p, f, uv = one((0, 0, 0))
        self.add(p, f, uv, surface, smooth)
        if thick:
            n = (Vector(at(0.5, 0.52)) - Vector(at(0.5, 0.48))).cross(Vector(at(0.52, 0.5)) - Vector(at(0.48, 0.5))).normalized() * thick
            p, f, uv = one(n)
            self.add(p, [q[::-1] for q in f], [q[::-1] for q in uv], surface, smooth)

    def build(self, name, shared):
        """shared: the faces with the materials that repeat. If not: the faces that get their own pictures."""
        pick = [i for i, s in enumerate(self.surfaces) if (s in SHARED) == shared]
        if not pick:
            return None
        kinds = [SHARED[self.surfaces[i]] if shared else (self.surfaces[i], 1, False, None) for i in pick]
        names = sorted({k[0] for k in kinds})
        me = bpy.data.meshes.new(name)
        me.from_pydata([p[:] for p in self.points], [], [self.faces[i] for i in pick])
        layer = me.uv_layers.new(name="UVMap" if shared else "grain")
        for polygon, i, (_, size, turned, _) in zip(me.polygons, pick, kinds):
            for loop, co in zip(polygon.loop_indices, self.uvs[i]):
                layer.data[loop].uv = (co[1] / size, co[0] / size) if turned else (co[0] / size, co[1] / size)
        me.polygons.foreach_set("material_index", [names.index(k[0]) for k in kinds])
        me.polygons.foreach_set("use_smooth", [self.smooth[i] for i in pick])
        for s in names:
            me.materials.append(shared_material(s) if shared else surface_material(s))
        b = bmesh.new()
        b.from_mesh(me)
        bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context="VERTS")
        bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=0.0004)
        b.to_mesh(me)
        b.free()
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o


def snow_cover(o, thick=0.10, step=0.10, steep=0.72, keep=None, holes=0.42, seed=3, low=-1e9, edge=0.28):
    """Snow on all faces that see the sky: a soft skin over the shape, thin at each edge."""
    lo, hi = np.array([v[:] for v in o.bound_box]).min(0), np.array([v[:] for v in o.bound_box]).max(0)
    nx, ny = int((hi[0] - lo[0]) / step) + 5, int((hi[1] - lo[1]) / step) + 5
    high = np.full((ny, nx), -1e9)
    good = np.zeros((ny, nx), bool)
    full = np.zeros((ny, nx))
    bpy.context.view_layer.update()
    off = Vector((seed * 7.3, seed * 3.1, 0))
    for j in range(ny):
        for i in range(nx):
            x, y = lo[0] + (i - 2) * step, lo[1] + (j - 2) * step
            hit, p, n, _ = o.ray_cast(Vector((x, y, hi[2] + 1)), Vector((0, 0, -1)))
            if not hit or p.z < low:
                continue
            high[j, i] = p.z
            patch = 0.5 + 0.5 * noise.noise(Vector((x * 0.7, y * 1.1, 0)) + off) + 0.2 * noise.noise(Vector((x * 3, y * 3, 0)) + off)
            good[j, i] = abs(n.z) > steep and patch > holes - 0.12 and not (keep and keep(x, y, p.z))
            full[j, i] = min(1.0, max(0.0, (patch - holes) * 5))
    # Steps in the height are edges too.
    inside = good.copy()
    for dj, di in ((0, 1), (1, 0), (0, -1), (-1, 0)):
        other, where = np.roll(high, (dj, di), (0, 1)), np.roll(good, (dj, di), (0, 1))
        inside &= where & (np.abs(other - high) < step * 1.6)
    away = np.where(inside, 1.0, 0.0)
    depth = away.copy()
    for _ in range(int(edge / step) + 1):
        away = np.minimum.reduce([away] + [np.roll(away, s, (0, 1)) for s in ((0, 1), (1, 0), (0, -1), (-1, 0))])
        depth += away
    depth /= max(1, int(edge / step) + 2)
    lift = thick * np.sqrt(np.clip(np.minimum(depth, full), 0, 1))
    cells = [(j, i) for j in range(ny - 1) for i in range(nx - 1) if good[j, i] and good[j, i + 1] and good[j + 1, i] and good[j + 1, i + 1]
             and max(high[j:j + 2, i:i + 2].ravel()) - min(high[j:j + 2, i:i + 2].ravel()) < step * 2 and inside[j:j + 2, i:i + 2].any()]
    # Small spots do not look like snow.
    left, cells = set(cells), []
    while left:
        group, line = [], [left.pop()]
        while line:
            j, i = line.pop()
            group.append((j, i))
            for near in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                if near in left:
                    left.remove(near)
                    line.append(near)
        if len(group) >= 7:
            cells += sorted(group)
    index, points, faces = {}, [], []
    for j, i in cells:
        face = []
        for b, a in ((j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)):
            if (b, a) not in index:
                index[(b, a)] = len(points)
                x, y = lo[0] + (a - 2) * step, lo[1] + (b - 2) * step
                wave = 1 + 0.45 * noise.noise(Vector((x * 1.7, y * 1.7, 5)) + off)
                points.append((x, y, high[b, a] + (lift[b, a] * wave if inside[b, a] and lift[b, a] > 0 else -0.03)))
            face.append(index[(b, a)])
        faces.append(face)
    if not faces:
        return None
    # The border follows the cells like a stair. Pull it into a smooth line, and put it on the surface again.
    count = {}
    for f in faces:
        for a, b in zip(f, f[1:] + f[:1]):
            count[(min(a, b), max(a, b))] = count.get((min(a, b), max(a, b)), 0) + 1
    beside = {}
    for (a, b), n in count.items():
        if n == 1:
            beside.setdefault(a, []).append(b)
            beside.setdefault(b, []).append(a)
    for _ in range(7):
        moved = {k: tuple(0.5 * points[k][c] + 0.5 * sum(points[q][c] for q in other) / len(other) for c in (0, 1)) for k, other in beside.items()}
        for k, (x, y) in moved.items():
            points[k] = (x, y, points[k][2])
    for k in beside:
        x, y, z = points[k]
        hit, p, _, _ = o.ray_cast(Vector((x, y, hi[2] + 1)), Vector((0, 0, -1)))
        points[k] = (x, y, p.z - 0.025 if hit and abs(p.z - z) < step * 3 else z - 0.02)
    me = bpy.data.meshes.new(o.name + "_snow")
    me.from_pydata(points, [], faces)
    layer = me.uv_layers.new(name="UVMap")
    for loop in me.loops:
        p = points[loop.vertex_index]
        layer.data[loop.index].uv = (p[0] / 1.5, (p[1] + 0.7 * p[2]) / 1.5)
    me.shade_smooth()
    me.materials.append(shared_material("FeatureSnow"))
    s = bpy.data.objects.new(o.name + "_snow", me)
    bpy.context.scene.collection.objects.link(s)
    return s


# ---------------------------------------------------------------- Surfaces

class Graph:
    """Short names for shader nodes."""

    def __init__(self, material):
        material.use_nodes = True
        self.tree = material.node_tree
        self.tree.nodes.clear()

    def node(self, kind, **settings):
        n = self.tree.nodes.new(kind)
        for key, value in settings.items():
            setattr(n, key, value)
        return n

    def put(self, socket, value):
        if isinstance(value, bpy.types.NodeSocket):
            self.tree.links.new(value, socket)
        elif isinstance(value, (tuple, list)) and socket.type == "RGBA" and len(value) == 3:
            socket.default_value = (*value, 1)
        else:
            socket.default_value = value

    def math(self, how, a, b=0.0, c=0.0, clamp=False):
        n = self.node("ShaderNodeMath", operation=how, use_clamp=clamp)
        for s, v in zip(n.inputs, (a, b, c)):
            self.put(s, v)
        return n.outputs[0]

    def step(self, value, low, high):
        n = self.node("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        for i, v in enumerate((value, low, high)):
            self.put(n.inputs[i], v)
        return n.outputs[0]

    def mix(self, a, b, t):
        n = self.node("ShaderNodeMix", data_type="RGBA")
        self.put(n.inputs[0], t)
        self.put(n.inputs[6], a)
        self.put(n.inputs[7], b)
        return n.outputs[2]

    def blend(self, a, b, t):
        return self.math("ADD", self.math("MULTIPLY", a, self.math("SUBTRACT", 1.0, t)), self.math("MULTIPLY", b, t))

    def position(self):
        return self.node("ShaderNodeTexCoord").outputs["Object"]

    def grain(self):
        return self.node("ShaderNodeUVMap", uv_map="grain").outputs[0]

    def scaled(self, vector, size):
        n = self.node("ShaderNodeVectorMath", operation="MULTIPLY")
        self.put(n.inputs[0], vector)
        n.inputs[1].default_value = size
        return n.outputs[0]

    def noise(self, vector, scale, detail=5.0, rough=0.6):
        n = self.node("ShaderNodeTexNoise")
        self.put(n.inputs["Vector"], vector)
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        return n.outputs[0]

    def picture(self, file, vector, linear=False):
        n = self.node("ShaderNodeTexImage")
        n.image = bpy.data.images.load(file, check_existing=True)
        n.image.colorspace_settings.name = "Non-Color" if linear else "sRGB"
        self.put(n.inputs[0], vector)
        return n

    def around(self, p, file, scale, linear=False):
        """A scanned picture from all six sides."""
        n = self.picture(source(file), self.scaled(p, (scale, scale, scale)), linear)
        n.projection = "BOX"
        n.projection_blend = 0.25
        return n.outputs[0]

    def split(self, vector):
        n = self.node("ShaderNodeSeparateXYZ")
        self.put(n.inputs[0], vector)
        return n.outputs

    def edges(self, radius=0.03):
        """1 at worn edges."""
        b = self.node("ShaderNodeBevel", samples=4)
        b.inputs[0].default_value = radius
        g = self.node("ShaderNodeNewGeometry")
        d = self.node("ShaderNodeVectorMath", operation="DOT_PRODUCT")
        self.put(d.inputs[0], b.outputs[0])
        self.put(d.inputs[1], g.outputs["Normal"])
        return self.step(d.outputs["Value"], 0.985, 0.80)

    def shade(self, distance=0.7):
        a = self.node("ShaderNodeAmbientOcclusion", samples=5)
        a.inputs["Distance"].default_value = distance
        return a.outputs["AO"]

    def up(self):
        return self.split(self.node("ShaderNodeNewGeometry").outputs["Normal"])[2]


def linear(r, g, b):
    return tuple((c / 255 / 12.92) if c <= 10 else ((c / 255 + 0.055) / 1.055) ** 2.4 for c in (r, g, b))


DECALS = {}


def frost(g, p, color, rough, amount=0.5):
    """White ice crystals on upper and open faces."""
    a = g.math("ADD", g.math("MULTIPLY", g.up(), 0.30), g.math("MULTIPLY", g.noise(p, 5.0, 10, 0.75), 1.0))
    t = g.math("MULTIPLY", g.step(a, 0.56, 0.86), amount)
    return g.mix(color, linear(222, 230, 238), t), g.blend(rough, 0.65, t)


def surface_paint(g, base, worn=0.5, second=None, split=None, decal=None):
    """Old paint: faded, dirty, with rust at the edges, in streaks and in patches."""
    p = g.position()
    color = g.mix(tuple(c * 0.72 for c in base), tuple(min(1, c * 1.15 + 0.03) for c in base), g.noise(p, 0.9, 4))
    if second:
        x = g.split(p)[split[0]]
        color = g.mix(color, second, g.math("MULTIPLY", g.step(x, split[1] - 0.004, split[1] + 0.004), g.step(x, split[2] + 0.004, split[2] - 0.004)))
    if decal:
        art, alpha = decal_nodes(g, p, decal)
        color = g.mix(color, art, alpha)
    dirt = g.step(g.noise(g.scaled(p, (3.0, 3.0, 0.35)), 1.6, 7), 0.50, 0.85)
    color = g.mix(color, linear(74, 62, 50), g.math("MULTIPLY", dirt, 0.55))
    # Chips and scratches come from a scan of old painted steel: red minus blue is high where the paint is gone.
    scan = g.around(p, "rusty_metal_04_diff.jpg", 0.5)
    part = g.node("ShaderNodeSeparateColor")
    g.put(part.inputs[0], scan)
    chip = g.math("SUBTRACT", 1.0, g.math("DIVIDE", part.outputs[2], g.math("ADD", part.outputs[0], 0.01)))
    rust = g.math("ADD", g.math("MULTIPLY", g.edges(), 0.30), g.math("MULTIPLY", g.noise(p, 0.9, 6, 0.6), 0.9))
    rust = g.math("ADD", rust, g.math("MULTIPLY", g.noise(g.scaled(p, (6.0, 6.0, 0.5)), 1.5, 6), 0.25))
    rust = g.math("ADD", rust, g.math("MULTIPLY", chip, 0.42))
    rust = g.step(rust, 1.10 - 0.16 * worn, 1.13 - 0.16 * worn)
    m = g.node("ShaderNodeMix", data_type="RGBA", blend_type="MULTIPLY")
    m.inputs[0].default_value = 0.35
    g.put(m.inputs[6], color)
    g.put(m.inputs[7], g.mix((0.75, 0.75, 0.75), (1.2, 1.2, 1.2), g.noise(p, 60.0, 4, 0.7)))
    color = m.outputs[2]
    color = g.mix(color, g.around(p, "rust_coarse_01_diff.jpg", 0.45), rust)
    rough = g.blend(g.blend(0.42, 0.75, dirt), 0.88, rust)
    color, rough = frost(g, p, color, rough, 0.45)
    height = g.math("MULTIPLY", rust, -0.35)
    height = g.math("ADD", height, g.math("MULTIPLY", g.math("MULTIPLY", g.noise(p, 28.0, 5), rust), 0.5))
    return color, rough, 0.0, height, 0.006


def surface_wood(g, tone=(1.0, 1.0, 1.0), grey=0.45, icy=0.5):
    p, uv = g.position(), g.grain()
    im = g.picture(texture("plank_color.jpg"), g.scaled(uv, (0.66, 0.66, 1)))
    low = g.picture(texture("plank_color.jpg"), g.scaled(uv, (0.29, 0.93, 1)))
    color = g.mix(im.outputs[0], low.outputs[0], 0.35)
    m = g.node("ShaderNodeMix", data_type="RGBA", blend_type="MULTIPLY")
    m.inputs[0].default_value = 1
    g.put(m.inputs[6], color)
    m.inputs[7].default_value = (*tone, 1)
    bright = g.node("ShaderNodeRGBToBW")
    g.put(bright.inputs[0], im.outputs[0])
    h = bright.outputs[0]
    color = g.mix(m.outputs[2], g.mix(linear(70, 68, 66), linear(168, 162, 152), g.step(h, 0.04, 0.34)), g.math("MULTIPLY", g.step(g.noise(p, 1.3, 4), 0.3, 0.7), grey))
    color = g.mix(color, linear(120, 100, 78), g.math("MULTIPLY", g.edges(0.02), 0.5))
    color, rough = frost(g, p, color, 0.82, icy)
    return color, rough, 0.0, h, 0.022


def surface_glass(g):
    p = g.position()
    ice = g.step(g.noise(p, 3.2, 12, 0.75), 0.40, 0.66)
    ray = g.node("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE")
    g.put(ray.inputs["Vector"], p)
    ray.inputs["Scale"].default_value = 2.4
    crack = g.step(ray.outputs["Distance"], 0.012, 0.004)
    c = g.mix(linear(22, 32, 40), linear(178, 194, 206), g.math("MULTIPLY", ice, 0.8))
    c = g.mix(c, linear(215, 225, 232), g.math("MULTIPLY", crack, 0.8))
    return c, g.blend(0.08, 0.6, ice), 0.0, g.math("MULTIPLY", crack, -0.5), 0.004


def surface_art(g, name):
    p = g.position()
    art, alpha = decal_nodes(g, p, name)
    wood, rough, _, h, d = surface_wood(g, (0.75, 0.7, 0.65), 0.35, 0.35)
    wear = g.step(g.noise(p, 3.0, 9, 0.7), 0.64, 0.56)
    return g.mix(wood, art, g.math("MULTIPLY", alpha, wear)), rough, 0.0, h, d


def decal_nodes(g, p, name):
    """A picture on faces that look to one side. DECALS: name -> (file, axis across, axis up, x0, z0, wide, high, side)."""
    file, a, b, x0, z0, wide, high, side = DECALS[name]
    s = g.split(p)
    n = g.split(g.node("ShaderNodeNewGeometry").outputs["Normal"])
    v = g.node("ShaderNodeCombineXYZ")
    g.put(v.inputs[0], g.math("DIVIDE", g.math("SUBTRACT", s[a], x0), wide))
    g.put(v.inputs[1], g.math("DIVIDE", g.math("SUBTRACT", s[b], z0), high))
    im = g.picture(file, v.outputs[0])
    im.extension = "CLIP"
    third = 3 - a - b
    facing = g.math("GREATER_THAN", g.math("MULTIPLY", n[third], float(side)), 0.35)
    return im.outputs[0], g.math("MULTIPLY", im.outputs[1], facing)


SURFACES = {
    "sign": lambda g: surface_art(g, "sign"),
    "cart": lambda g: surface_paint(g, linear(92, 96, 92), 1.5, decal="cart"),
    "bus": lambda g: surface_paint(g, linear(34, 116, 122), 0.75, linear(226, 214, 186), (2, -1.32, 0.5), "bus"),
    "busroof": lambda g: surface_paint(g, linear(226, 214, 186), 0.9),
    "chrome": lambda g: surface_paint(g, linear(150, 152, 156), 0.7),
    "plane": lambda g: surface_paint(g, linear(228, 222, 210), 0.05, linear(212, 84, 26), (2, -0.95, -0.66), "plane"),
    "wing": lambda g: surface_paint(g, linear(228, 222, 210), 0.05, linear(212, 84, 26), (0, 10.6, 13.0)),
    "groomer": lambda g: surface_paint(g, linear(186, 44, 34), 0.7, decal="groomer"),
    "cabin": lambda g: surface_paint(g, linear(224, 162, 34), 0.45, linear(232, 226, 212), (2, 0.78, 0.90), "cabin"),
    "glass": surface_glass,
}


# Surface -> material, metres for one picture, turned by 90 degrees, tint.
SHARED = {
    "wood": ("FeatureTimber", 1.5, False, None), "tar": ("FeatureTimber", 1.5, False, None), "plank": ("FeaturePlank", 1.5, False, None),
    "broken": ("FeatureSplinter", 1.0, False, None), "rust": ("FeatureRust", 1.4, False, None), "bolt": ("FeatureRust", 1.4, False, None), "rail": ("FeatureRust", 1.4, False, None),
    "steel": ("FeatureSteel", 0.7, False, None), "tin": ("FeatureTin", 2.0, True, None), "ore": ("FeatureStone", 1.6, False, None), "earth": ("FeatureEarth", 1.6, False, None),
    "bark": ("FeatureBark", 2.0, True, None), "barkred": ("FeatureBarkRed", 1.9, True, None), "bare": ("FeaturePlank", 1.8, False, None), "rotten": ("FeatureTimber", 2.2, False, None),
    "bough": ("FeatureBough", 1.0, False, None), "snow": ("FeatureSnow", 1.5, False, None), "dark": ("FeatureDark", 1.0, False, None), "seat": ("FeatureSeat", 1.0, False, None), "rubber": ("FeatureDark", 1.0, False, None),
}
SHARED_FILES = {"FeatureBark": "bark", "FeatureBarkRed": "barkred", "FeatureTimber": "timber", "FeaturePlank": "plank", "FeatureSplinter": "splinter", "FeatureRust": "rust", "FeatureSteel": "steel",
                "FeatureTin": "tin", "FeatureStone": "stone", "FeatureEarth": "earth", "FeatureSnow": "snow", "FeatureDark": "dark", "FeatureSeat": "seat", "FeatureBough": "bough"}


def shared_material(name):
    f = SHARED_FILES[name]
    cut = name == "FeatureBough"
    return glb_material(name, texture(f + ("_color.png" if cut else "_color.jpg")), texture(f + "_normal.jpg"), texture(f + "_orm.jpg"), cut)


def surface_material(name):
    m = bpy.data.materials.get("surface_" + name)
    if m:
        return m
    m = bpy.data.materials.new("surface_" + name)
    g = Graph(m)
    color, rough, metal, height, deep = SURFACES[name](g)
    shade = g.shade()
    bump = g.node("ShaderNodeBump")
    bump.inputs["Distance"].default_value = deep
    bump.inputs["Strength"].default_value = 1.0
    g.put(bump.inputs["Height"], height)
    dull = g.node("ShaderNodeMix", data_type="RGBA", blend_type="MULTIPLY")
    dull.inputs[0].default_value = 0.55
    g.put(dull.inputs[6], color)
    g.put(dull.inputs[7], shade)
    packed = g.node("ShaderNodeCombineColor")
    for s, v in zip(packed.inputs, (shade, rough, metal)):
        g.put(s, v)
    b = g.node("ShaderNodeBsdfPrincipled", name="shader")
    b.inputs["Emission Strength"].default_value = 1
    b.inputs["Emission Color"].default_value = (0, 0, 0, 1)
    g.put(b.inputs["Normal"], bump.outputs[0])
    o = g.node("ShaderNodeOutputMaterial")
    g.put(o.inputs[0], b.outputs[0])
    for key, value in (("color", dull.outputs[2]), ("orm", packed.outputs[0])):
        r = g.node("NodeReroute", name="bake_" + key)
        g.put(r.inputs[0], value)
    return m


# ---------------------------------------------------------------- Pictures

def texture(name):
    return os.path.join(TEMP, name)


def source(name):
    path = os.path.join(SOURCE, name)
    if not os.path.exists(path):
        raise SystemExit(f"{path} is missing. The text at the top of make_features.py says how to get it.")
    return path


def scan_pictures(file):
    """Name -> picture of a glb file in Art/scans."""
    with open(os.path.join(HERE, "scans", file), "rb") as f:
        data = f.read()
    length = struct.unpack_from("<I", data, 12)[0]
    head = json.loads(data[20:20 + length])
    body = 28 + length
    out = {}
    for i in head["images"]:
        v = head["bufferViews"][i["bufferView"]]
        start = body + v.get("byteOffset", 0)
        out[i["name"]] = data[start:start + v["byteLength"]]
    return out


def spray(size, words, colors, seed, tag="", crown=False):
    """Graffiti in our own style: tall leaning letters with a hard shadow, drops and a small mountain."""
    w, h = size
    rnd = random.Random(seed)
    back, front, line = Image.new("L", size, 0), Image.new("L", size, 0), Image.new("L", size, 0)
    letters = ImageFont.truetype(MARKER, int(h * 0.62))
    x = int(w * 0.04)
    spot = []
    for k, c in enumerate(words):
        cell = Image.new("L", (h, int(h * 1.1)), 0)
        ImageDraw.Draw(cell).text((h * 0.16, h * 0.06), c, fill=255, font=letters)
        cell = cell.rotate(rnd.uniform(-9, 9), resample=Image.BICUBIC)
        box = cell.getbbox()
        if not box:
            x += int(h * 0.22)
            continue
        cell = cell.crop(box)
        cell = cell.resize((max(4, int(cell.width * 1.15)), int(cell.height * rnd.uniform(1.05, 1.25))))
        y = int(h * 0.48 - cell.height / 2 + rnd.uniform(-0.05, 0.05) * h)
        front.paste(255, (x, y), cell)
        spot.append((x, y, cell.width, cell.height))
        x += int(cell.width * 0.90)
    wide = max(3, int(h * 0.018)) * 2 + 1
    fat = front.filter(ImageFilter.MaxFilter(wide))
    line = fat.filter(ImageFilter.MaxFilter(wide))
    for d in range(1, int(h * 0.07)):
        back.paste(255, (d, d), line)
    y0 = np.linspace(0, 1, h)[:, None, None]
    fill = np.asarray(colors[0], float) * (1 - y0) + np.asarray(colors[1], float) * y0
    fill = np.repeat(fill, w, 1)
    out = np.zeros((h, w, 4))

    def lay(mask, color):
        a = np.asarray(mask, float)[..., None] / 255
        out[..., :3] = out[..., :3] * (1 - a) + np.asarray(color, float) * a
        out[..., 3:] = np.maximum(out[..., 3:], a * 255)
    fog = line.filter(ImageFilter.GaussianBlur(h * 0.06))
    out[..., :3] = colors[2]
    lay(back, colors[2])
    lay(line, (244, 240, 230))
    lay(fat, colors[2])
    lay(front, fill)
    pen_mask = Image.new("L", size, 0)
    pen = ImageDraw.Draw(pen_mask)
    for x, y, cw, ch in spot:
        if rnd.random() < 0.6:
            a, n = x + rnd.uniform(0.2, 0.8) * cw, rnd.uniform(0.08, 0.22) * h
            pen.line((a, y + ch * 0.9, a, y + ch * 0.9 + n), fill=230, width=max(2, h // 90))
    lay(pen_mask, colors[1])
    extra = Image.new("L", size, 0)
    pen = ImageDraw.Draw(extra)
    if tag:
        pen.text((w * 0.60, h * 0.80), tag, fill=255, font=ImageFont.truetype(MARKER, int(h * 0.15)))
    if crown:
        cx, cy, r = w * 0.93, h * 0.25, h * 0.2
        pen.line([(cx - r, cy + r * 0.7), (cx - r * 0.35, cy - r * 0.5), (cx, cy + r * 0.05), (cx + r * 0.4, cy - r), (cx + r, cy + r * 0.7), (cx - r, cy + r * 0.7)], fill=255, width=max(3, h // 45), joint="curve")
    lay(extra, colors[2])
    out[..., 3] = np.maximum(out[..., 3], np.asarray(fog, float) * 0.25)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")


def tint(rgb, color, grey=0.0, gain=1.0):
    """Keeps the detail of a picture and moves its colour."""
    light = rgb @ np.array([0.30, 0.59, 0.11])
    rgb = rgb * (1 - grey) + light[..., None] * np.asarray(color, float) / np.dot(color, [0.30, 0.59, 0.11]) * grey
    return np.clip(rgb * gain, 0, 255)


def tile(name, rgb, normal, rough, metal=0.0, light=None, quality=84):
    """Writes the three pictures of a shared surface. normal: a picture, or a height with its strength."""
    s = rgb.shape[0]
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(texture(name + "_color.jpg"), quality=quality, optimize=True)
    if isinstance(normal, tuple):
        height, strength = normal
        dx, dy = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength, (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
        n = np.stack([-dx, dy, np.ones_like(dx)], -1)
        normal = n / np.linalg.norm(n, axis=-1, keepdims=True) * 127.5 + 127.5
    Image.fromarray(np.clip(normal, 0, 255).astype(np.uint8)).save(texture(name + "_normal.jpg"), quality=82, optimize=True)
    orm = np.stack([np.broadcast_to(255 * (1.0 if light is None else light), (s, s)), np.broadcast_to(255 * rough, (s, s)), np.broadcast_to(255 * metal, (s, s))], -1)
    Image.fromarray(np.clip(orm, 0, 255).astype(np.uint8)).resize((s // 2, s // 2), Image.BILINEAR).save(texture(name + "_orm.jpg"), quality=76, optimize=True)


def scanned(name, size=2048):
    out = []
    for kind in ("diff", "nor", "arm"):
        out.append(np.asarray(Image.open(source(f"{name}_{kind}.jpg")).convert("RGB").resize((size, size), Image.LANCZOS), float))
    return out


def timber_pictures():
    """Sawn old timber, 1.5 m with 2048 pixels: fibres, cracks, knots and nail stains. U follows the grain."""
    s = 2048
    fibre = venue.cloud(s, 0.65, 101, (22.0, 1.0))
    ring = venue.cloud(s, 1.5, 102, (9.0, 1.0))
    soft = venue.cloud(s, 1.9, 103, (3.0, 1.0))
    line = np.abs(venue.cloud(s, 1.25, 104, (15.0, 1.0)) - 0.5)
    crack = np.clip(1 - line / 0.012, 0, 1) * np.clip(venue.cloud(s, 1.8, 105, (3.0, 1.0)) * 4 - 1.8, 0, 1)
    fine = np.clip(1 - np.abs(venue.cloud(s, 1.05, 106, (26.0, 1.0)) - 0.5) / 0.02, 0, 1) * 0.5
    rng = np.random.default_rng(7)
    y, x = np.mgrid[0:s, 0:s]
    knot = np.zeros((s, s))
    for _ in range(12):
        cx, cy, q = rng.integers(0, s), rng.integers(0, s), rng.uniform(16, 38)
        d = np.hypot((((x - cx + s / 2) % s) - s / 2) / 1.5, ((y - cy + s / 2) % s) - s / 2)
        knot = np.maximum(knot, np.clip(1.25 - d / q, 0, 1) * (0.7 + 0.3 * np.cos(d * 0.55)))
    v = np.clip(0.42 * fibre + 0.38 * ring + 0.20 * soft, 0, 1)
    height = fibre * 0.9 + ring * 0.8 - crack * 4.0 - fine * 0.9 + knot * 0.5
    grey = np.clip(venue.cloud(s, 1.7, 108, (4.0, 1.0)) * 1.5 - 0.4, 0, 1)
    rough = 0.80 + 0.14 * (1 - v)
    for name, dark, bright, old, share in (("timber", (38, 27, 21), (112, 84, 62), (120, 112, 104), 0.45), ("plank", (74, 60, 48), (158, 138, 116), (166, 162, 156), 0.75), ("splinter", (116, 78, 44), (214, 172, 120), (190, 160, 120), 0.2)):
        c = venue.mix(dark, bright, v)
        c = venue.mix(c, np.asarray(old, float) * (0.62 + 0.5 * v)[..., None], grey * share)
        c = venue.mix(c, np.asarray(dark, float) * 0.6, np.clip(knot * 0.8 + fine * 0.35, 0, 1))
        c = venue.mix(c, np.asarray(dark, float) * 0.25, crack * 0.92)
        small = name == "splinter"
        tile(name, c[::2, ::2] if small else c, (height[::2, ::2] if small else height, 1.7), rough[::2, ::2] if small else rough, light=(1 - 0.6 * crack)[::2, ::2] if small else 1 - 0.6 * crack)


def make_pictures():
    if os.path.exists(texture("ready.txt")):
        return add_decals()
    os.makedirs(TEMP, exist_ok=True)
    os.makedirs(venue.PICTURES, exist_ok=True)
    timber_pictures()
    c, n, a = scanned("pine_bark")
    tile("bark", tint(c, (118, 96, 80), 0.35, 0.92), n, a[..., 1] / 255, light=a[..., 0] / 255)
    c, n, a = scanned("metasequoia_bark")
    tile("barkred", tint(c, (124, 82, 60), 0.25, 1.0), n, a[..., 1] / 255, light=a[..., 0] / 255)
    c, n, a = scanned("rust_coarse_01")
    tile("rust", tint(c, (112, 66, 44), 0.35, 0.80), n, a[..., 1] / 255, light=a[..., 0] / 255)
    c, n, a = scanned("rusty_metal_04")
    tile("tin", tint(c, (110, 100, 92), 0.25, 0.9), n, a[..., 1] / 255, light=a[..., 0] / 255)
    c, n, a = scanned("rock_08", 1024)
    tile("stone", tint(c, (116, 110, 106), 0.7, 0.85), n, a[..., 1] / 255, light=a[..., 0] / 255)
    tile("earth", tint(c, (92, 66, 48), 0.9, 0.62), n, 0.95, light=a[..., 0] / 255)
    c, n, a = scanned("snow_02", 1024)
    c = c * (np.array([228, 236, 246]) / c.mean((0, 1)))
    # The scan has deep folds. Fallen snow on things is softer.
    c = c.mean((0, 1)) + 0.45 * (c - c.mean((0, 1)))
    n = np.array([127.5, 127.5, 255.0]) + 0.45 * (n - np.array([127.5, 127.5, 255.0]))
    tile("snow", c, n, 0.72)
    s = 1024
    scratch = venue.cloud(s, 0.6, 121, (40.0, 1.0))
    tile("steel", venue.mix((104, 104, 108), (188, 190, 196), scratch), (scratch, 0.5), 0.26 + 0.2 * venue.cloud(s, 1.4, 122), 1.0)
    weave = venue.cloud(512, 0.9, 131)
    tile("dark", venue.mix((16, 16, 18), (44, 43, 44), weave), (weave, 0.8), 0.85)
    tile("seat", venue.mix((66, 30, 24), (124, 62, 46), weave), (weave, 0.8), 0.7)
    for key, data in scan_pictures("fir_tall.glb").items():
        name = {"T_fir_color": "bough_color.png", "T_fir_normal": "bough_normal.jpg", "T_fir_orm": "bough_orm.jpg"}.get(key)
        if name:
            with open(texture(name), "wb") as f:
                f.write(data)

    spray((1536, 384), "ROPE DROP", [(255, 196, 40), (240, 70, 90), (24, 22, 40)], 4, "no brakes / 88", True).save(texture("bus_art.png"))
    spray((768, 384), "HUSH", [(120, 240, 230), (30, 120, 210), (20, 20, 44)], 8, "powder club").save(texture("groomer_art.png"))
    spray((768, 384), "LOFTY", [(250, 120, 190), (130, 60, 200), (24, 20, 40)], 5, "", True).save(texture("cabin_art.png"))
    spray((768, 384), "ORE!", [(250, 230, 90), (250, 120, 40), (26, 22, 22)], 9).save(texture("cart_art.png"))
    plane = Image.new("RGBA", (1024, 256), (0, 0, 0, 0))
    pen = ImageDraw.Draw(plane)
    pen.text((40, 30), "CR-K07", fill=(28, 34, 52, 255), font=venue.font(190))
    plane.save(texture("plane_art.png"))
    sign = Image.new("RGBA", (1536, 320), (0, 0, 0, 0))
    pen = ImageDraw.Draw(sign)
    pen.rectangle((14, 14, 1521, 305), outline=(230, 222, 200, 255), width=10)
    big, small = venue.font(130, False), venue.font(62, False)
    for words, y, f in (("COPPER WREN MINE", 40, big), ("INCLINE No. 3   -   NO PASSENGERS", 208, small)):
        a = pen.textbbox((0, 0), words, font=f)
        pen.text((768 - (a[2] - a[0]) / 2 - a[0], y), words, fill=(230, 222, 200, 255), font=f)
    sign.save(texture("sign_art.png"))
    with open(texture("ready.txt"), "w") as f:
        f.write("Delete this file to make the pictures again.")
    add_decals()


def add_decals():
    # name: file, axis across, axis up, start across, start up, wide, high, side the face looks to. A negative width mirrors it for the other side.
    DECALS.update(
        bus=(texture("bus_art.png"), 0, 2, 7.6, -2.45, -5.6, 1.45, 1), plane=(texture("plane_art.png"), 1, 2, 3.0, -1.12, 1.9, 0.5, 1),
        groomer=(texture("groomer_art.png"), 0, 2, 0.2, 0.55, -1.9, 0.95, 1), cabin=(texture("cabin_art.png"), 0, 2, 1.0, 0.12, -2.0, 0.8, 1),
        cart=(texture("cart_art.png"), 0, 2, 0.55, 0.45, -1.1, 0.55, 1), sign=(texture("sign_art.png"), 1, 2, 2.3, 4.95, -4.6, 0.96, -1))


def glb_material(name, color, normal, orm, cut=False):
    """The finished material. Unreal finds the pictures by their names."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    g = Graph(m)
    b = g.node("ShaderNodeBsdfPrincipled")
    o = g.node("ShaderNodeOutputMaterial")
    g.put(o.inputs[0], b.outputs[0])

    def load(file, linear_file):
        n = g.node("ShaderNodeTexImage")
        n.image = bpy.data.images.load(file, check_existing=True)
        n.image.name = "T_" + os.path.splitext(os.path.basename(file))[0]
        n.image.colorspace_settings.name = "Non-Color" if linear_file else "sRGB"
        return n
    c = load(color, False)
    g.put(b.inputs["Base Color"], c.outputs[0])
    if cut:
        g.put(b.inputs["Alpha"], g.math("GREATER_THAN", c.outputs[1], 0.4))
        m.use_backface_culling = True
    s = g.node("ShaderNodeSeparateColor")
    g.put(s.inputs[0], load(orm, True).outputs[0])
    g.put(b.inputs["Roughness"], s.outputs[1])
    g.put(b.inputs["Metallic"], s.outputs[2])
    n = g.node("ShaderNodeNormalMap")
    g.put(n.inputs["Color"], load(normal, True).outputs[0])
    g.put(b.inputs["Normal"], n.outputs[0])
    return m


# ---------------------------------------------------------------- Mine railway

def rail_bar(m, y, path, side=1):
    """A steel rail: wide foot, thin web, round head. path: (x, sideways, height) of the top."""
    profile = [(-0.045, -0.11), (0.045, -0.11), (0.045, -0.098), (0.010, -0.085), (0.010, -0.038), (0.028, -0.030), (0.028, -0.008), (0.018, 0.0), (-0.018, 0.0), (-0.028, -0.008), (-0.028, -0.030), (-0.010, -0.038), (-0.010, -0.085), (-0.045, -0.098)]
    rings = []
    for x, dy, z, roll in path:
        c, s = math.cos(roll), math.sin(roll)
        rings.append([(x, y + dy + a * c - b * s, z + a * s + b * c) for a, b in profile])
    first = len(m.faces)
    m.rings(rings, "rail", smooth=False)
    for i in range(first, len(m.faces)):
        a, b, c = (m.points[k] for k in m.faces[i][:3])
        if (b - a).cross(c - b).normalized().z > 0.93 and max(p.z for p in (a, b, c)) > -0.012 - 0.4 * max(0, a.x - 0.5):
            m.surfaces[i] = "steel"


def track(m, sleepers=6, wide=1.45, bad=(), bank=True):
    for y in (-GAUGE / 2, GAUGE / 2):
        rail_bar(m, y, [(-0.03, 0, 0, 0), (PIECE + 0.03, 0, 0, 0)])
    for k in range(sleepers):
        x = (k + 0.5) * PIECE / sleepers + m.rnd.uniform(-0.05, 0.05)
        long = wide * m.rnd.uniform(0.92, 1.08)
        turn, shift = m.rnd.uniform(-3, 3), m.rnd.uniform(-0.06, 0.06)
        if k in bad:
            turn, shift = m.rnd.choice((-17, 15)), 0.22
        with m.at(x, shift, -0.185, m.rnd.uniform(-1, 1), 0, turn):
            m.box((0.21, long, 0.15), "tar", 0.022, 0.02, cuts=2)
        for y in (-GAUGE / 2, GAUGE / 2):
            if k in bad:
                continue
            for d in (-0.062, 0.062):
                with m.at(x + m.rnd.uniform(-0.03, 0.03), y + d, -0.092, 0, 0, m.rnd.uniform(-20, 20)):
                    m.box((0.030, 0.034, 0.03), "bolt", 0.006)
    if bank:
        # A low bank below the snow holds the track.
        def side(u, v):
            t = v * 2 - 1
            y = t * 1.9
            top = -0.20 - 0.03 * noise.noise(Vector((u * 4, y * 2, 3))) if abs(y) < 0.62 else -0.20 - (abs(y) - 0.62) * 0.98
            rough = 0.05 * noise.noise(Vector((u * 9, y * 4, 1))) * math.sin(math.pi * u)
            return (u * PIECE, y, top + rough)
        m.sheet(8, 12, side, "snow", smooth=True, size=(4, 4))


@model(1700, snow=dict(thick=0.07, step=0.09, holes=0.30, keep=lambda x, y, z: abs(abs(y) - GAUGE / 2) < 0.10, low=-0.175))
def mine_track_a(m):
    track(m)


@model(1700, snow=dict(thick=0.09, step=0.09, holes=0.40, seed=9, keep=lambda x, y, z: abs(abs(y) - GAUGE / 2) < 0.10, low=-0.175))
def mine_track_b(m):
    m.rnd.seed(12)
    track(m, bad=(3,))


@model(1700, snow=dict(thick=0.06, step=0.08, holes=0.50, seed=5, keep=lambda x, y, z: abs(abs(y) - GAUGE / 2) < 0.09))
def mine_deck(m):
    m.rnd.seed(5)
    track(m, 7, 1.7, (2,), bank=False)
    for y in (-0.42, 0.42):
        m.beam((-0.12, y, -0.43), (PIECE + 0.12, y, -0.43), 0.22, 0.34, "wood", 0.025)
    for y in (0.72, 0.95):
        m.beam((0, y, -0.09), (PIECE, y + m.rnd.uniform(-0.03, 0.03), -0.09), 0.2, 0.045, "plank", 0.008, 0.02)


@model(1500, snow=dict(thick=0.05, step=0.07, holes=0.45))
def mine_end(m):
    """The last piece hangs in the air: bent rails, broken timbers."""
    m.rnd.seed(8)
    left = [(-0.03, 0, 0, 0), (0.5, 0, -0.005, 0), (1.0, 0.02, -0.04, 0.1), (1.5, 0.08, -0.13, 0.3), (2.0, 0.20, -0.30, 0.55), (2.45, 0.38, -0.56, 0.8), (2.8, 0.60, -0.92, 1.0)]
    right = [(-0.03, 0, 0, 0), (0.4, 0, -0.004, 0), (0.8, -0.02, -0.03, -0.1), (1.15, -0.07, -0.09, -0.25), (1.45, -0.16, -0.19, -0.4)]
    rail_bar(m, GAUGE / 2, left)
    rail_bar(m, -GAUGE / 2, right)
    for x, turn, drop, roll in ((0.25, 3, 0, 0), (0.85, -6, -0.02, 2), (1.45, 14, -0.14, 9)):
        with m.at(x, 0.05, -0.185 + drop, roll, 0, turn):
            m.box((0.2, 1.5, 0.15), "tar", 0.022, 0.02, cuts=2)
    for y, long in ((-0.42, 0.9), (0.42, 1.7)):
        m.beam((-0.12, y, -0.43), (long, y, -0.45), 0.22, 0.34, "wood", 0.025)
        for _ in range(7):  # Splinters.
            a = Vector((long - 0.05, y + m.rnd.uniform(-0.09, 0.09), -0.45 + m.rnd.uniform(-0.15, 0.15)))
            m.beam(a, a + Vector((m.rnd.uniform(0.15, 0.5), m.rnd.uniform(-0.04, 0.04), m.rnd.uniform(-0.08, 0.05))), 0.045, 0.03, "broken", 0.012, 0.01, cuts=0)


def bent(m, tall, levels, inner):
    """A timber support. Z = 0 is the top of the rails."""
    half = lambda z: 0.75 + 0.17 * -z
    foot = -(tall + 1.2)
    m.beam((0, -1.05, -0.74), (0, 1.05, -0.74), 0.30, 0.30, "wood", 0.03)
    for s in (-1, 1):
        m.beam((0, s * (half(-0.9) - 0.15), -0.88), (0, s * half(foot), foot), 0.27, 0.27, "wood", 0.03, 0.03, cuts=3)
        if inner:
            m.beam((0, s * 0.34, -0.88), (0, s * 0.44, foot), 0.24, 0.24, "wood", 0.03, 0.03, cuts=3)
    zs = [-0.95 - (tall - 0.75) * k / levels for k in range(levels + 1)]
    for a, b in zip(zs, zs[1:]):
        for s, x in ((-1, 0.17), (1, -0.17)):
            m.beam((x, s * half(a), a - 0.12), (x, -s * half(b), b + 0.12), 0.07, 0.20, "plank", 0.012, 0.01, up=(1, 0, 0), over=0.15)
    for z in zs[1:]:
        for x in (-0.17, 0.17) if z != zs[-1] else (0.17,):
            m.beam((x, -half(z), z), (x, half(z), z), 0.07, 0.22, "wood", 0.012, 0.02, over=0.22)
    for z in zs:
        for s in (-1, 1):
            with m.at(0.215, s * (half(z) - 0.03), z, 0, 90, 0):
                m.box((0.05, 0.05, 0.03), "bolt", 0.008)


@model(1000, snow=dict(thick=0.05, step=0.07, holes=0.25), far=0.08)
def mine_bent(m):
    bent(m, 3.0, 1, False)


@model(1600, snow=dict(thick=0.05, step=0.07, holes=0.25), far=0.08)
def mine_bent_high(m):
    m.rnd.seed(4)
    bent(m, 7.0, 3, True)


@model(1700, 1024, snow=dict(thick=0.16, step=0.12, holes=0.05), far=0)
def mine_portal(m):
    """A timber gate with a sign over the start of the track. The origin is on the snow."""
    for s in (-1, 1):
        m.beam((0, s * 2.9, -1.2), (0, s * 2.75, 6.1), 0.34, 0.34, "wood", 0.035, 0.05, cuts=4)
        m.beam((-1.5, s * 2.95, -0.9), (-0.1, s * 2.82, 3.4), 0.2, 0.2, "wood", 0.03, 0.03)
        m.beam((0, s * 2.7, 4.0), (0, s * 1.6, 5.75), 0.18, 0.2, "wood", 0.025, 0.02)
        with m.at(-0.19, s * 2.82, 5.9):
            m.box((0.04, 0.42, 0.5), "rust", 0.01)
    m.beam((0, -3.7, 6.1), (0, 3.7, 6.02), 0.36, 0.40, "wood", 0.035, 0.05, cuts=5)
    for k in range(3):
        m.beam((-0.24, -2.45, 5.10 + k * 0.33), (-0.24, 2.45, 5.12 + k * 0.33), 0.05, 0.31, "sign", 0.01, 0.015, up=(0, 0, 1))
    for y in (-1.9, 1.9):
        m.beam((-0.19, y, 4.9), (-0.19, y, 6.0), 0.06, 0.12, "wood", 0.01)
    m.tube([(-0.3, 3.2, 5.8), (-0.33, 3.2, 5.45)], 0.02, "rust", 6)
    m.tube([(-0.33, 3.2, 5.45), (-0.33, 3.2, 5.4), (-0.33, 3.2, 5.18), (-0.33, 3.2, 5.12)], [0.05, 0.12, 0.13, 0.04], "rust", 10)


@model(3200, 1024, snow=dict(thick=0.05, step=0.05, holes=0.35, low=0.2))
def mine_cart(m):
    """An ore cart. Z = 0 is the top of the rails."""
    m.rnd.seed(3)
    half, wide = 0.82, 0.52

    def ring(z, a, b, r):
        pts = []
        for sx, sy, w0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            for k in range(4):
                w = math.radians(w0 + k * 30)
                pts.append((sx * (a - r) + r * math.cos(w), sy * (b - r) + r * math.sin(w), z))
        return [Vector(p) + noise.noise_vector(Vector(p) * 2.2) * 0.035 for p in pts]
    outer = [ring(0.38, 0.52, 0.30, 0.12), ring(0.46, 0.66, 0.40, 0.12), ring(0.70, 0.74, 0.47, 0.12), ring(0.95, half - 0.01, wide - 0.01, 0.12), ring(1.20, half + 0.03, wide + 0.03, 0.12)]
    m.rings(outer, "cart", (True, False))
    inner = [[p * 0.955 + Vector((0, 0, 0.045 * p.z)) for p in r] for r in outer[::-1]]
    m.rings(inner[:3], "rust", (False, False))
    lip = ring(1.21, half + 0.045, wide + 0.045, 0.13)
    m.tube(lip + [lip[0]], 0.028, "rust", 6, (False, False))
    m.sheet(8, 6, lambda u, v: ((u - 0.5) * 1.5, (v - 0.5) * 0.95, 0.98 + 0.13 * math.sin(math.pi * u) * math.sin(math.pi * v) + 0.12 * noise.noise(Vector((u * 5, v * 4, 2)))), "ore")
    for x in (-0.42, 0.0, 0.42):
        for s in (-1, 1):
            m.beam((x, s * 0.485, 0.55), (x * 1.03, s * 0.56, 1.18), 0.05, 0.02, "rust", 0.004, 0, up=(0, s, 0), cuts=0)
            for z in (0.62, 0.85, 1.1):
                with m.at(x * 1.01, s * (0.505 + (z - 0.55) * 0.11), z):
                    m.box((0.03, 0.03, 0.03), "bolt", 0.009)
    for s in (-1, 1):
        m.beam((-0.95, s * 0.22, 0.30), (0.95, s * 0.22, 0.30), 0.09, 0.14, "rust", 0.01, 0.004)
        with m.at(s * 1.0, 0, 0.32):
            m.box((0.1, 0.62, 0.16), "wood", 0.02)
        m.tube([(s * 1.04, 0, 0.32), (s * 1.14, 0, 0.33), (s * 1.17, 0.06, 0.33), (s * 1.12, 0.09, 0.33)], 0.02, "rust", 6)
    for x in (-0.42, 0.42):
        m.tube([(x, -0.45, 0.185), (x, 0.45, 0.185)], 0.035, "rust", 8)
        for s in (-1, 1):
            with m.at(x, s * GAUGE / 2, 0.185, 0, m.rnd.uniform(0, 90)):
                m.wheel(0.19, 0.07, "rust", 14)
                with m.at(0, -s * 0.045):
                    m.wheel(0.222, 0.02, "rust", 14, [(-0.01, 0.05), (-0.01, 0.222), (0.01, 0.222), (0.01, 0.05)])
            with m.at(x, s * 0.30, 0.22):
                m.box((0.14, 0.07, 0.14), "rust", 0.02)


@model(4200, snow=dict(thick=0.22, step=0.16, holes=0.05), far=0)
def mine_hopper(m):
    """The ore bin on legs beside the track. The origin is on the snow."""
    m.rnd.seed(6)
    for x in (-2.2, 0, 2.2):
        for s in (-1, 1):
            m.beam((x, s * 1.95, -1.6), (x, s * 1.8, 6.8 if s < 0 else 6.2), 0.28, 0.28, "wood", 0.03, 0.04, cuts=4)
        m.beam((x, -2.1, 3.2), (x, 2.1, 3.2), 0.26, 0.3, "wood", 0.03, 0.02)
    for s in (-1, 1):
        for a, b in ((-2.2, 0), (0, 2.2)):
            m.beam((a, s * 2.06, 0.2), (b, s * 2.0, 3.0), 0.06, 0.2, "plank", 0.01, 0.02, up=(0, 1, 0))
            m.beam((b, s * 2.12, 0.2), (a, s * 2.06, 3.0), 0.06, 0.2, "plank", 0.01, 0.02, up=(0, 1, 0))
    rows = 8
    for k in range(rows):
        z = 3.5 + k * 0.345
        for s in (-1, 1):
            if (k, s) in ((5, -1), (2, 1)):
                m.beam((-2.4, s * 1.99, z), (0.4, s * 1.99, z - 0.03), 0.05, 0.32, "plank", 0.008, 0.02)
                continue
            m.beam((-2.4, s * 1.99, z + m.rnd.uniform(-0.01, 0.01)), (2.4, s * 1.99, z + m.rnd.uniform(-0.01, 0.01)), 0.05, 0.33, "plank", 0.008, 0.02)
            m.beam((s * 2.38, -1.95, z), (s * 2.38, 1.95, z), 0.05, 0.33, "plank", 0.008, 0.02)
    with m.at(0, 0, 3.4):
        m.box((4.6, 3.8, 0.1), "tar", 0.01)
    # Old iron roof with waves. One sheet hangs down.
    for k in range(5):
        x0 = -2.75 + k * 1.1
        hang = 0.0 if k != 3 else 0.35

        def plate(u, v, x0=x0, hang=hang):
            y = -2.35 + 4.7 * v
            return (x0 + u * 1.14, y, 7.05 - 0.62 * v + 0.028 * math.sin(u * 2 * math.pi * 6) - hang * v * v * v + 0.03 * noise.noise(Vector((u * 2 + k, v * 3, 7))))
        m.sheet(24, 4, plate, "tin", 0.012, size=(1.1, 4.7))
    m.beam((-2.7, -1.85, 6.92), (2.7, -1.85, 6.92), 0.12, 0.16, "wood")
    m.beam((-2.7, 1.85, 6.38), (2.7, 1.85, 6.38), 0.12, 0.16, "wood")
    # The chute.
    with m.at(0.6, 2.1, 2.9, 38, 0, 0):
        m.box((1.0, 1.8, 0.05), "rust", 0.008, dent=0.02, cuts=2)
        for s in (-1, 1):
            with m.at(s * 0.5, 0, 0.17):
                m.box((0.04, 1.8, 0.36), "rust", 0.008, dent=0.02, cuts=2)
    for s in (-0.22, 0.22):
        m.beam((-2.6, -1.0 + s, -0.6), (-2.55, -1.0 + s, 6.0), 0.07, 0.09, "wood", 0.01)
    for k in range(16):
        if k not in (5, 11):
            m.beam((-2.6, -1.25, 0.1 + k * 0.36), (-2.6, -0.75, 0.1 + k * 0.36 + m.rnd.uniform(-0.04, 0.04)), 0.05, 0.06, "plank", 0.01, cuts=0)


# ---------------------------------------------------------------- Trunks

def trunk_radius(t):
    return 0.55 + 0.80 * t


@model(14000, snow=dict(thick=0.17, step=0.11, holes=0.16, steep=0.55, edge=0.35, keep=lambda x, y, z: abs(y) < 0.30 + 0.004 * x or x > 32.2), middle=0.3, far=0.07)
def giant_trunk(m):
    """A fallen giant. The board slides on Z = 0 from the thin end (X = 0) to the roots (X = 32)."""
    m.rnd.seed(21)
    long, sides = 32.0, 40
    rings = []
    count = 84
    for i in range(count + 1):
        t = i / count
        x = t * long
        r = trunk_radius(t)
        ring = []
        for k in range(sides):
            w = 2 * math.pi * k / sides
            d = Vector((0, math.cos(w), math.sin(w)))
            flat = max(0.0, d.z) ** 6  # The top stays at the line of the board.
            wave = 0.07 * noise.noise(Vector((x * 0.35, d.y * 1.4, d.z * 1.4))) + 0.03 * math.sin(w * 7 + x * 0.12) + 0.03 * noise.noise(Vector((x * 1.3, d.y * 4, d.z * 4)))
            flare = 0.30 * max(0.0, (t - 0.86) / 0.14) ** 2 * (1 + 0.5 * math.sin(w * 5 + 1))
            plate = min(1.0, abs(noise.noise(Vector((x * 0.42, d.y * r * 3.2, d.z * r * 3.2 + 9)))) * 4.2) - 0.7
            q = r * (1 + (wave + flare) * (1 - flat)) + 0.09 * plate * (1 - flat)
            ring.append((x, d.y * q, -r + d.z * q - 0.02 * flat))
        rings.append(ring)
    first = len(m.faces)
    m.rings(rings, "bark", (False, True), cap="earth")
    for i in range(first, len(m.faces)):
        # No bark on the top: boards and sleds took it away.
        c = sum((m.points[k] for k in m.faces[i]), Vector()) / 4
        r = trunk_radius(c.x / long)
        if c.z > -0.30 * r and abs(c.y) < r * (0.42 + 0.35 * noise.noise(Vector((c.x * 0.5, c.y * 0.6, 4)))) + 0.12 and c.x < 30.5:
            m.surfaces[i] = "bare"
    # The thin end is broken: long splinters below the line.
    with m.at(0.02, 0, -0.55):
        for k in range(46):
            w, q = m.rnd.uniform(0, 2 * math.pi), 0.50 * math.sqrt(m.rnd.random())
            a = Vector((0.1, q * math.cos(w), q * math.sin(w)))
            n = m.rnd.uniform(0.15, 0.75) * (1.25 - q)
            m.beam(a, a + Vector((-n, m.rnd.uniform(-0.05, 0.05), -abs(a.z) * 0.1 - 0.03)), 0.10, 0.06, "broken", 0.02, 0.02, cuts=0)
        m.rings([[(0.12, 0.54 * math.cos(2 * math.pi * k / 12), 0.54 * math.sin(2 * math.pi * k / 12)) for k in range(12)], [(0.10, 0.02 * math.cos(2 * math.pi * k / 12), 0.02 * math.sin(2 * math.pi * k / 12)) for k in range(12)]][::-1], "broken", (False, False))
    # Broken branches at the sides. The top stays free.
    for k in range(17):
        x = 2.5 + k * 1.55 + m.rnd.uniform(-0.4, 0.4)
        s = 1 if k % 2 else -1
        up = m.rnd.uniform(-0.35, 0.30)
        r = trunk_radius(x / long)
        w = Vector((-0.45, s, up)).normalized()
        a = Vector((x, 0, -r)) + Vector((0, s * math.cos(up), math.sin(up))) * r * 0.9
        n = m.rnd.choice((0.35, 0.7, 1.4, 2.8, 4.0))
        thick = m.rnd.uniform(0.13, 0.25)
        path = [a, a + w * n * 0.35 + Vector((0, 0, 0.02)), a + w * n * 0.7 + Vector((-0.05 * n, 0, 0.05 * n)), a + w * n + Vector((-0.12 * n, 0, 0.02 * n))]
        m.tube(path, [thick * 1.5, thick, thick * 0.8, thick * 0.55], "bark", 7, (False, True), 0.12, "broken")
        if n > 2:
            for q in range(3):
                b = path[1 + q % 2].lerp(path[2 + q % 2], m.rnd.random())
                v = (w + Vector((m.rnd.uniform(-0.9, 0.3), 0, m.rnd.uniform(-0.6, 0.5)))).normalized() * m.rnd.uniform(0.4, 1.1)
                m.tube([b, b + v * 0.5, b + v + Vector((0, 0, 0.08))], [0.045, 0.03, 0.012], "bark", 5, (False, True), 0.1)
    # The root plate: earth and thick roots that go to the sides. Nothing stands in the way of the board.
    centre = Vector((32.4, 0, -1.55))

    def plate(u, v):
        w = u * 2 * math.pi
        r = v * (2.45 + 0.35 * math.sin(3 * w + 1) + 0.22 * noise.noise(Vector((math.cos(w) * 2, math.sin(w) * 2, 4))))
        top = 1.45 / max(0.35, math.sin(w)) if math.sin(w) > 0 else 99
        r = min(r, top * v)
        return centre + Vector((0.55 * (1 - v ** 2) + 0.22 * noise.noise(Vector((r * math.cos(w) * 1.6, r * math.sin(w) * 1.6, 9))), r * math.cos(w), r * math.sin(w)))
    m.sheet(34, 7, plate, "earth", size=(8, 2))
    for k in range(24):
        w = -math.pi / 2 + (k + 0.5) / 24 * 2 * math.pi + m.rnd.uniform(-0.08, 0.08)
        d = Vector((0, math.cos(w), math.sin(w)))
        n = m.rnd.uniform(1.3, 2.9) * (0.55 if d.z > 0.35 else 1)
        if d.z > 0.78:
            continue
        r0 = m.rnd.uniform(0.17, 0.36)
        path = [Vector((30.6, 0, -1.40)) + d * 1.35]
        for q in range(1, 6):
            t = q / 5
            path.append(centre + d * (1.55 + n * t) + Vector((-0.25 + 0.75 * t * t * m.rnd.uniform(0.2, 1.2), 0, 0)) + Vector((m.rnd.uniform(-1, 1), m.rnd.uniform(-1, 1), m.rnd.uniform(-1, 0.4))) * 0.16 * t)
        for p in path:
            p.z = min(p.z, -0.16)
        m.tube(path, [r0 * 1.7, r0 * 1.3, r0, r0 * 0.7, r0 * 0.42, r0 * 0.15], "bark", 7, (False, True), 0.25)
        for _ in range(2):
            i = m.rnd.randrange(2, 5)
            v = (d + Vector((m.rnd.uniform(-0.2, 0.9), m.rnd.uniform(-0.8, 0.8), m.rnd.uniform(-0.9, 0.3)))).normalized() * m.rnd.uniform(0.3, 0.8)
            m.tube([path[i], path[i] + v * 0.6, path[i] + v + Vector((0, 0, -0.1))], [r0 * 0.4, r0 * 0.22, 0.012], "bark", 5, (False, True), 0.2)


@model(9000, 0, snow=dict(thick=0.30, step=0.16, holes=0.12, steep=0.45, low=1.2), far=0.07)
def hollow_log(m):
    """A hollow trunk to ride through. The origin is on the snow."""
    m.rnd.seed(31)
    sides, count = 64, 16

    def ring(i, r, inside):
        t = i / count
        out = []
        for k in range(sides):
            w = 2 * math.pi * k / sides
            d = Vector((0, math.cos(w), math.sin(w)))
            tear = 0.0
            if i in (0, count):
                tear = 0.60 * noise.noise(Vector((d.y * 2, d.z * 2, 3 + i))) + 0.22 * noise.noise(Vector((d.y * 7, d.z * 7, i)))
            x = -7 + 14 * t + tear
            q = r * (1 + 0.05 * math.sin(6 * w + t) * (0 if inside else 1) + 0.05 * noise.noise(Vector((x * 0.6, d.y * 2, d.z * 2 + (7 if inside else 0)))) + (0 if inside else 0.10 * (1 - t) ** 3))
            out.append((x, d.y * q, 1.35 + d.z * q))
        return out
    outer = [ring(i, 2.25, False) for i in range(count + 1)]
    inner = [ring(i, 1.88, True) for i in range(count + 1)]
    m.rings(outer, "bark", (False, False))
    m.rings(inner[::-1], "rotten", (False, False))
    for a, b in ((inner[0], outer[0]), (outer[-1], inner[-1])):
        m.rings([a, b], "broken", (False, False))
    for k in range(9):
        x, w = -5 + k * 1.25, m.rnd.uniform(0.1, 1.0) if k % 2 else m.rnd.uniform(2.1, 3.0)
        d = Vector((0, math.cos(w), math.sin(w)))
        a = Vector((x, 0, 1.35)) + d * 2.1
        n = m.rnd.uniform(0.3, 1.3)
        v = (d + Vector((-0.5, 0, 0.1))).normalized()
        m.tube([a, a + v * n * 0.5, a + v * n], [0.26, 0.17, 0.12], "bark", 8, (False, True), 0.15, "broken")


# ---------------------------------------------------------------- Wrecks

def body_ring(x, half, bottom, top, corner, points=7, dent=0.0, foot=0.10):
    """A cross section with a round roof, from the left bottom over the roof to the right bottom."""
    out = [(half - foot, bottom), (half, bottom + foot)]
    for s in (1, -1):
        for k in range(points):
            w = math.radians(90 * k / (points - 1))
            if s > 0:
                out.append((half - corner + corner * math.cos(w), top - corner * 0.55 + corner * 0.55 * math.sin(w)))
            else:
                w = math.pi / 2 - w
                out.append((-(half - corner + corner * math.cos(w)), top - corner * 0.55 + corner * 0.55 * math.sin(w)))
    out += [(-half, bottom + foot), (-half + foot, bottom)]
    return [Vector((x, y, z)) + noise.noise_vector(Vector((x, y, z)) * 1.1) * dent for y, z in out]


@model(12000, 4096, snow=dict(thick=0.14, step=0.11, holes=0.36, keep=lambda x, y, z: abs(y) < 0.40 and z > -0.4), far=0.06)
def wreck_bus(m):
    """An old mountain bus with its nose in the snow. The board slides along the roof, Z = 0, from X = 0 to 10."""
    m.rnd.seed(41)
    half, low, belt, lintel = 1.22, -2.55, -1.42, -0.56
    # The roof with ribs and a dent beside the middle.
    def roof(u, v):
        x = -0.35 + 10.6 * u
        s = (v - 0.5) * 2
        y = half * math.sin(s * math.pi / 2) if abs(s) < 1 else half * s
        z = -0.50 * (1 - math.cos(s * math.pi / 2)) ** 1.0
        z -= 0.10 * max(0, 1 - abs(x - 6.6) / 1.2) * max(0, 1 - abs(y - 0.75) / 0.5)
        z -= 0.24 * max(0, -x / 0.35) ** 2 + 0.24 * max(0, (x - 9.9) / 0.35) ** 2
        z += 0.014 * (abs((x * 1.0) % 1.0 - 0.5) < 0.06) * (abs(s) < 0.9)
        return Vector((x, y, z - 0.012)) + noise.noise_vector(Vector((x, y, 0)) * 0.9) * (0.03 if abs(y) > 0.4 else 0.006)
    m.sheet(56, 16, roof, "busroof", 0.02, size=(10.6, 3.2))
    # The sides: panels with windows between posts.
    posts = [0.0, 1.35, 2.75, 4.15, 5.55, 6.95, 8.35, 9.75]
    for s in (-1, 1):
        def panel(u, v, s=s):
            x, z = -0.1 + 10.0 * u, low + (belt - low) * v
            bulge = 0.05 * math.sin(math.pi * v)
            hit = -0.16 * math.exp(-((x - 7.4) ** 2 / 0.5 + (z + 1.9) ** 2 / 0.12)) if s > 0 else -0.10 * math.exp(-((x - 4.0) ** 2 / 0.9 + (z + 1.8) ** 2 / 0.1))
            return Vector((x, s * (half + bulge + hit), z)) + noise.noise_vector(Vector((x, s, z)) * 1.4) * 0.02
        m.sheet(44, 8, panel if s < 0 else (lambda u, v, f=panel: f(1 - u, v)), "bus", 0, size=(10, 1.1))
        m.beam((-0.1, s * (half + 0.012), belt), (9.9, s * (half + 0.012), belt), 0.05, 0.05, "chrome", 0.012, 0.012, cuts=8)
        m.beam((-0.1, s * (half + 0.03), -1.95), (9.9, s * (half + 0.03), -1.95), 0.03, 0.04, "chrome", 0.01, 0.012, cuts=8)
        m.beam((-0.1, s * half, lintel + 0.03), (9.9, s * half, lintel + 0.03), 0.07, 0.14, "busroof", 0.02, 0.01, cuts=6)
        for k, x in enumerate(posts):
            m.beam((x, s * half, belt), (x, s * half, lintel), 0.10, 0.09, "busroof", 0.02, 0.008, up=(0, 1, 0), cuts=0)
            if k == len(posts) - 1:
                continue
            x1 = posts[k + 1]
            broken = (k, s) in ((2, 1), (5, 1), (3, -1), (6, -1))
            if broken:
                for q in range(7):  # Glass teeth in the frame.
                    a = x + 0.1 + (x1 - x - 0.2) * q / 6
                    n = m.rnd.uniform(0.05, 0.26)
                    top = q % 2
                    z = lintel if top else belt
                    pts = [(a - 0.12, s * (half - 0.02), z), (a + 0.12, s * (half - 0.02), z), (a + m.rnd.uniform(-0.05, 0.05), s * (half - 0.02), z + (-n if top else n))]
                    m.add(pts, [[0, 1, 2], [2, 1, 0]], [[(0, 0)] * 3] * 2, "glass")
            else:
                with m.at((x + x1) / 2, s * (half - 0.02), (belt + lintel) / 2):
                    m.box((x1 - x - 0.1, 0.012, lintel - belt - 0.02), "glass", 0)
        # Wheel arches and wheels.
        for x in (1.9, 7.7):
            arch = [(x + 0.58 * math.cos(w), s * (half + 0.055), low + 0.12 + 0.56 * math.sin(w)) for w in [math.pi * k / 10 for k in range(11)]]
            m.tube(arch, 0.045, "bus", 6)
            m.sheet(12, 2, lambda u, v, x=x, s=s: (x + 0.55 * v * math.cos(math.pi * (u if s < 0 else 1 - u)), s * (half + 0.045), low + 0.1 + 0.53 * v * math.sin(math.pi * u if s < 0 else math.pi * (1 - u))), "dark")
            if (x, s) != (7.7, 1):
                with m.at(x, s * (half - 0.05), low + 0.02):
                    m.wheel(0.48, 0.26, "rubber", 20, [(-0.13, 0.25), (-0.13, 0.42), (-0.09, 0.48), (0.09, 0.48), (0.13, 0.42), (0.13, 0.28), (0.09, 0.26)])
                    with m.at(0, s * 0.06):
                        m.wheel(0.26, 0.10, "chrome", 14)
    # The floor, the inside and the seats.
    with m.at(4.9, 0, low + 0.35):
        m.box((9.8, 2.3, 0.08), "dark", 0)
    m.sheet(10, 4, lambda u, v: (0.1 + 9.7 * (1 - u), (v - 0.5) * 2.2, -0.62 + 0.1 * math.sin(math.pi * v)), "dark")
    for k in range(6):
        for s in (-1, 1):
            with m.at(1.6 + k * 1.35, s * 0.68, -1.72, 0, m.rnd.uniform(-8, 14), 0):
                m.box((0.13, 0.85, 0.72), "seat", 0.05, 0.02)
                with m.at(-0.24, 0, -0.34):
                    m.box((0.5, 0.85, 0.12), "seat", 0.04)
    # Back end (uphill nose is in the snow, so the rear with its ladder is easy to see).
    for x, s in ((9.9, 1), (-0.12, -1)):
        def wall(u, v, x=x, s=s):
            y = (u - 0.5) * 2 * half
            z = low + (-0.42 - low) * v
            return Vector((x + s * 0.10 * (1 - (2 * u - 1) ** 2) * math.sin(math.pi * (0.15 + 0.7 * v)), y * s, z)) + noise.noise_vector(Vector((x, y, z)) * 1.3) * 0.025
        m.sheet(18, 14, wall, "bus", 0, skip=lambda i, j: 7 <= j <= 11 and (2 <= i <= 7 or 10 <= i <= 15), size=(2.4, 2.1))
        for y in (-0.62, 0.62):
            with m.at(x + s * 0.045, y, -1.02):
                m.box((0.012, 0.86, 0.72), "glass", 0)
    for y in (0.35, 0.72):
        m.tube([(9.95, y, -2.3), (10.14, y, -2.2), (10.14, y, -0.55), (9.98, y, -0.30)], 0.022, "chrome", 6)
    for k in range(6):
        m.tube([(10.14, 0.35, -2.1 + k * 0.29), (10.14, 0.72, -2.1 + k * 0.29 + (0.06 if k == 3 else 0))], 0.016, "chrome", 5)
    for s in (-1, 1):
        with m.at(10.02, s * 0.95, -1.85, 0, 90):
            m.tube([(0, 0, -0.02), (0, 0, 0.05)], [0.09, 0.08], "seat", 10)
    m.beam((10.02, -1.25, low + 0.12), (10.12, 1.2, low + 0.05), 0.09, 0.2, "chrome", 0.03, 0.03, cuts=4)
    # A roof rack that is torn off at one side.
    for s in (-1, 1):
        path = [(5.2, s * 0.86, -0.02), (5.3, s * 0.88, 0.16), (7.2, s * 0.90, 0.17 + (0.05 if s > 0 else 0)), (9.2, s * 0.88, 0.15), (9.3, s * 0.86, -0.02)]
        m.tube(path, 0.018, "rust", 6)
        for x in (6.2, 7.2, 8.2):
            m.tube([(x, s * 0.88, 0.16), (x, s * 0.86, -0.25)], 0.014, "rust", 5)


@model(12000, 4096, snow=dict(thick=0.10, step=0.10, holes=0.42, keep=lambda x, y, z: abs(y) < 0.34 and z > -0.3), far=0.06)
def wreck_plane(m):
    """A small bush plane. One wing tip is in the snow, so that the wing is a ramp: the board slides on Z = 0 from X = 0 to 14.
    The body goes across at X = 6.5: the nose to the right (-Y), the tail to the left (+Y)."""
    m.rnd.seed(51)
    mid = 6.5

    def section(u):
        """The wing: X along it, Y across it. 24 points around."""
        chord = 1.62 * (1 if 0.09 < u < 0.93 else max(0.55, 1 - ((0.09 - u) / 0.09 if u < 0.5 else (u - 0.93) / 0.07) ** 2 * 0.45))
        x = 14 * u
        out = []
        for k in range(24):
            w = 2 * math.pi * k / 24
            y = 0.5 * math.cos(w)
            thick = 0.5 * 0.16 * (1 - (2 * y) ** 4) ** 0.5 * (1.15 - 0.55 * y)
            z = thick * (1 if math.sin(w) >= 0 else -0.55)
            p = Vector((x, -y * chord * 0.999, z * chord * 0.75))
            p.z -= 0.16 * 0.5 * 1.62 * 0.75 * 1.1 - 0.0
            crush = max(0, 1 - x / 1.6)
            p += noise.noise_vector(Vector((x * 1.2, y * 3, 2))) * (0.015 + 0.10 * crush * (abs(p.y) > 0.3))
            out.append(p)
        return out
    m.rings([section(i / 60) for i in range(61)], "wing", (True, True))
    # Flaps: one hangs down.
    for x0, x1, drop in ((0.9, 3.4, 4), (3.6, 5.6, 26), (7.4, 9.5, 9), (9.7, 12.7, 2)):
        with m.at((x0 + x1) / 2, 0.80, -0.10, -drop):
            with m.at(0, 0.17, 0):
                m.box((x1 - x0, 0.36, 0.035), "wing", 0.012, 0.01, 0.01, 4)
    # The body. s goes from the nose to the tail.
    rings = []
    for s, w, bottom, top in ((-1.95, 0.30, -1.10, -0.52), (-1.90, 0.40, -1.22, -0.42), (-1.55, 0.50, -1.40, -0.36), (-1.0, 0.55, -1.52, -0.34), (-0.72, 0.58, -1.58, -0.33), (0.0, 0.60, -1.62, -0.16), (0.8, 0.58, -1.58, -0.14), (1.6, 0.48, -1.42, -0.26), (2.5, 0.36, -1.16, -0.38), (3.5, 0.24, -0.92, -0.42), (4.4, 0.14, -0.74, -0.42), (4.9, 0.05, -0.62, -0.42)):
        ring = []
        for k in range(20):
            a = 2 * math.pi * k / 20
            c, q = math.cos(a), math.sin(a)
            e = 0.62
            y = math.copysign(abs(c) ** e, c) * w
            z = (bottom + top) / 2 + math.copysign(abs(q) ** e, q) * (top - bottom) / 2
            p = Vector((mid + y, s, z))
            ring.append(p + noise.noise_vector(p * 1.5) * (0.05 if s < -1 else 0.022))
        rings.append(ring)
    m.rings(rings, "plane", (True, True))
    # Windows sit just outside of the skin.
    for side in (-1, 1):
        for s0, s1 in ((-0.55, 0.22), (0.30, 0.98)):
            m.sheet(3, 3, lambda u, v, side=side, s0=s0, s1=s1: (mid + side * (0.612 - 0.012 * abs(s0 + (s1 - s0) * u) - 0.10 * v * v), (s0 + (s1 - s0) * (u if side < 0 else 1 - u)) * 1.0 - 0.08 * v * (s0 < 0), -0.86 + 0.46 * v), "glass", 0)
    m.sheet(8, 4, lambda u, v: (mid - 0.54 + 1.08 * u, -1.08 + 0.40 * v, -0.375 + 0.21 * v + 0.02), "glass", 0)
    # Tail.
    with m.at(mid, 4.55, -0.52, 0, 0, 4):
        for side in (-1, 1):
            m.sheet(6, 5, lambda u, v, side=side: (side * (0.05 + 1.45 * u), -0.42 + 0.35 * u + (0.80 - 0.30 * u) * v, 0.05 + 0.02 * math.sin(math.pi * v) - (0.28 * u * u if side > 0 else -0.05 * u)), "wing", 0.035)
        m.sheet(5, 7, lambda u, v: (0.02 + 0.10 * v * v, -0.55 + 0.45 * v + (0.95 - 0.35 * v) * u, 0.05 + 1.15 * v), "wing", 0.04)
    # Struts.
    for x in (3.6, 9.4):
        for y in (-0.38, 0.25):
            a, b = Vector((mid + (0.56 if x > mid else -0.56), y * 0.6, -1.42)), Vector((x, y, -0.20))
            m.beam(a, b, 0.11, 0.035, "wing", 0.012, 0.0, up=(0, 0, 1), cuts=0)
    # Bent propeller and the open engine.
    m.tube([(mid, -1.92, -0.80), (mid, -2.10, -0.80), (mid, -2.26, -0.80)], [0.17, 0.14, 0.03], "chrome", 12)
    for s in (-1, 1):
        pts = [Vector((mid + s * 0.12, -2.06, -0.80)), Vector((mid + s * 0.45, -2.05, -0.74 if s > 0 else -0.92)), Vector((mid + s * 0.78, -1.92, -0.70 if s > 0 else -1.05)), Vector((mid + s * 0.98, -1.62, -0.72 if s > 0 else -1.12))]
        for a, b in zip(pts, pts[1:]):
            m.beam(a, b, 0.15, 0.03, "rust", 0.01, 0.0, up=(0, 1, 0.3), over=0.02, cuts=0)
    for k in range(3):
        with m.at(mid + 0.50, -1.72 + 0.26 * k, -1.02):
            m.box((0.10, 0.17, 0.12), "dark", 0.02)
    # One wheel is still there.
    m.tube([(mid + 0.4, -0.75, -1.5), (mid + 1.05, -0.85, -1.62)], [0.05, 0.035], "chrome", 6)
    with m.at(mid + 1.12, -0.85, -1.62, 0, 0, 90):
        m.wheel(0.32, 0.18, "rubber", 18, [(-0.09, 0.14), (-0.09, 0.26), (-0.05, 0.32), (0.05, 0.32), (0.09, 0.26), (0.09, 0.14)])


@model(12000, 2048, snow=dict(thick=0.20, step=0.11, holes=0.22, low=0.1), far=0.06)
def wreck_groomer(m):
    """A very old snow groomer, half in the snow. The origin is on the snow. The front looks downhill."""
    m.rnd.seed(61)
    with m.at(0, 0, -0.45, 7, 5, 0):
        for s in (-1, 1):
            # A track with plates around five wheels.
            path = []
            for k in range(44):
                t = k / 44
                per = 2 * 3.6 + 2 * math.pi * 0.42
                d = t * per
                if d < 3.6:
                    p, n = (-1.8 + d, 0.84), 90
                elif d < 3.6 + math.pi * 0.42:
                    w = (d - 3.6) / 0.42
                    p, n = (1.8 + 0.42 * math.sin(w), 0.42 + 0.42 * math.cos(w)), 90 - math.degrees(w)
                elif d < 7.2 + math.pi * 0.42:
                    p, n = (1.8 - (d - 3.6 - math.pi * 0.42), 0.0), -90
                else:
                    w = (d - 7.2 - math.pi * 0.42) / 0.42
                    p, n = (-1.8 - 0.42 * math.sin(w), 0.42 - 0.42 * math.cos(w)), -90 - math.degrees(w)
                sag = -0.06 * math.sin(math.pi * (p[0] + 1.8) / 3.6) if n == 90 else 0
                path.append((p[0], p[1] + sag, n))
            for x, z, n in path:
                with m.at(x, s * 1.18, z, 0, 90 - n, 0):
                    m.box((0.13, 0.92, 0.035), "rust", 0.008)
                    with m.at(0, 0, 0.045):
                        m.box((0.03, 0.86, 0.07), "rust", 0.006)
            for k in range(5):
                with m.at(-1.72 + k * 0.86, s * 1.18, 0.42):
                    m.wheel(0.34, 0.62, "rubber", 14)
                    m.wheel(0.17, 0.70, "groomer", 10)
            with m.at(0, s * 1.18, 1.02):
                m.box((4.0, 0.98, 0.05), "groomer", 0.015, 0.03, 0.02, 4)
            m.beam((-1.95, s * 1.66, 0.94), (1.95, s * 1.66, 0.96), 0.03, 0.18, "groomer", 0.01, 0.03, cuts=4)
        with m.at(0, 0, 0.62):
            m.box((4.1, 1.25, 0.62), "groomer", 0.04, 0.02)
        # Load floor and engine box.
        with m.at(-1.15, 0, 1.38):
            m.box((1.75, 1.5, 0.70), "groomer", 0.06, 0.03, 0.02, 3)
        for k in range(6):
            with m.at(-1.15, 0.765, 1.16 + k * 0.08):
                m.box((1.1, 0.03, 0.03), "dark", 0.004)
            with m.at(-1.15, -0.765, 1.16 + k * 0.08):
                m.box((1.1, 0.03, 0.03), "dark", 0.004)
        m.tube([(-0.6, 0.55, 1.7), (-0.6, 0.55, 2.35), (-0.68, 0.55, 2.5)], 0.055, "rust", 10)
        # The cabin: posts, roof, glass.
        a, b, z0, z1, h = -0.12, 1.55, 1.05, 2.62, 0.98
        lean = 0.32
        corner = {(-1, -1): (a, -h), (-1, 1): (a, h), (1, -1): (b, -h), (1, 1): (b, h)}
        for (e, s), (x, y) in corner.items():
            m.beam((x + (0.12 if e > 0 else 0), y, z0), (x - (lean if e > 0 else -0.05), y * 0.93, z1), 0.09, 0.09, "groomer", 0.02, 0.01)
        with m.at(0.62, 0, z1 + 0.05):
            m.box((1.62, 1.98, 0.13), "groomer", 0.05, 0.02, 0.02, 3)
        with m.at(0.78, 0, 1.28):
            m.box((1.8, 1.99, 0.55), "groomer", 0.05, 0.02, 0.015, 3)
        for s in (-1, 1):
            m.beam((0.75, s * 0.975, 1.5), (0.68, s * 0.92, z1), 0.05, 0.07, "groomer", 0.01, 0)
            if s < 0:
                m.sheet(3, 3, lambda u, v: (a + 0.05 + (0.72 - a) * u, -0.96 + 0.05 * v, 1.55 + 1.04 * v), "glass", 0.01)
            else:
                m.sheet(3, 3, lambda u, v: (1.52 - 0.76 * u - 0.28 * v * (1 - u), 0.96 - 0.05 * v, 1.55 + 1.04 * v), "glass", 0.01)
        m.sheet(6, 4, lambda u, v: (1.60 - 0.30 * v, -0.90 + 1.80 * u, 1.56 + 1.02 * v), "glass", 0.01, skip=lambda i, j: i > 3 and j > 0 and i + j > 5)
        with m.at(0.35, -0.35, 1.7, 0, -8):
            m.box((0.14, 0.52, 0.8), "seat", 0.05)
        m.tube([(1.1, -0.35, 1.5), (0.95, -0.35, 1.9)], 0.02, "dark", 6)
        for s in (-1, 1):
            with m.at(1.12, s * 0.7, z1 + 0.18, 0, 90):
                m.tube([(0, 0, -0.06), (0, 0, 0.05)], [0.07, 0.10], "chrome", 12)
        # The blade is bent and hangs at one side.
        with m.at(2.75, 0.1, 0.52, 9, 0, 7):
            def blade(u, v):
                y = -2.0 + 4.0 * u
                w = -0.9 + 1.8 * v
                return Vector((-0.42 * math.cos(w) + 0.32 + 0.22 * max(0, u - 0.7) ** 1 * 2, y, 0.5 * math.sin(w))) + noise.noise_vector(Vector((y, w, 1))) * 0.04
            m.sheet(20, 8, blade, "groomer", 0.04, size=(4, 1))
            for k in range(6):
                m.beam((0.02, -1.8 + k * 0.72, -0.38), (-0.13, -1.8 + k * 0.72, 0.0), 0.05, 0.12, "rust", 0.01, 0)
        for s in (-1, 1):
            m.beam((1.7, s * 0.55, 0.55), (2.5, s * 0.6, 0.45), 0.13, 0.13, "rust", 0.02)
        m.tube([(1.8, 0.2, 0.95), (2.45, 0.25, 0.75)], 0.045, "chrome", 8)


@model(8000, 2048, snow=dict(thick=0.18, step=0.08, holes=0.10, low=0.3), far=0.06)
def wreck_cabin(m):
    """A small cable car cabin that fell down. The origin is on the snow."""
    m.rnd.seed(71)
    with m.at(0, 0, -0.30, 14, -9, 0):
        long, half, high = 1.12, 0.92, 2.05
        rings = []
        for z, k in ((0.0, 0.80), (0.10, 0.93), (0.32, 1.0), (0.78, 1.04), (0.90, 1.04)):
            rings.append((z, k))

        def outline(z, k, dent=0.03):
            out = []
            for q in range(32):
                w = 2 * math.pi * q / 32
                c, s = math.cos(w), math.sin(w)
                e = 0.42
                p = Vector((math.copysign(abs(c) ** e, c) * long * k, math.copysign(abs(s) ** e, s) * half * k, z))
                p += noise.noise_vector(p * 1.7) * dent
                p.y -= 0.20 * math.exp(-((p.x - 0.4) ** 2 / 0.12 + (z - 0.55) ** 2 / 0.05)) * (p.y > 0)
                out.append(p)
            return out
        m.rings([outline(z, k) for z, k in rings], "cabin", (True, False))
        m.rings([outline(0.92, 0.99)] + [outline(z, k) for z, k in ((1.65, 0.955),)], "glass", (False, False))
        m.rings([outline(z, k) for z, k in ((1.63, 0.985), (1.74, 0.97), (1.92, 0.86), (2.02, 0.62), (2.05, 0.25))], "cabin", (False, True))
        for q in (2, 6, 10, 14, 18, 22, 26, 30):
            a, b = outline(0.86, 1.03)[q], outline(1.68, 0.985)[q]
            m.beam(a, b, 0.07, 0.06, "cabin", 0.015, 0, up=a.normalized(), cuts=0)
        # Door gap, handle, ski racks.
        for x in (-0.36, 0.36):
            m.beam((x, -half * 1.05, 0.1), (x, -half * 1.02, 1.66), 0.02, 0.03, "dark", 0.004, 0, cuts=0)
            m.beam((x * 1.2, half * 1.06, 0.45), (x * 1.2, half * 1.10, 0.75), 0.16, 0.05, "rust", 0.01)
        # The hanger: a bent arm with the clamp.
        m.tube([(0, 0, 2.0), (0, 0.02, 2.25), (0.05, 0.10, 2.6), (0.22, 0.35, 2.95), (0.55, 0.75, 3.05), (0.95, 1.05, 2.90)], [0.09, 0.06, 0.055, 0.055, 0.055, 0.05], "rust", 10)
        with m.at(1.05, 1.12, 2.86, 20, 25, 40):
            m.box((0.5, 0.16, 0.2), "rust", 0.03)
            for x in (-0.16, 0.16):
                with m.at(x, 0.12, 0.05):
                    m.wheel(0.10, 0.06, "rust", 12)


# ---------------------------------------------------------------- Giant evergreens

# height, trunk radius at 1.5 m, bark, first live branch (part of the height), crown radius, branches, seed, form of the top
TREES = {
    "big_tree_a": dict(high=42.0, r=1.50, bark="bark", first=0.20, crown=8.6, limbs=104, seed=3, top="point"),
    "big_tree_b": dict(high=34.0, r=1.20, bark="bark", first=0.24, crown=7.4, limbs=100, seed=11, top="twin"),
    "big_tree_c": dict(high=30.0, r=1.65, bark="barkred", first=0.30, crown=8.6, limbs=54, seed=23, top="broken"),
    "big_tree_d": dict(high=45.0, r=1.90, bark="barkred", first=0.36, crown=8.8, limbs=98, seed=37, top="point"),
}


class Boughs:
    """Cards with a branch picture: snow above, green below. They hang down at the tip."""

    def __init__(self):
        self.points, self.normals, self.faces, self.uvs = [], [], [], []

    def add(self, root, way, long, wide, droop, rnd, parts, snow=None):
        """way: direction of the bough. snow: a Shape that gets the pillow on top."""
        flat = Vector((way.x, way.y, 0)).normalized()
        side = Vector((-flat.y, flat.x, 0))
        up = Vector((0, 0, 1))
        rise = math.asin(max(-1, min(1, way.z)))
        roll, cell, flip = rnd.uniform(-0.25, 0.25), rnd.randrange(4), rnd.random() < 0.5

        def at(a, b, below=0.0):
            y = b * wide * 0.5
            return root + flat * (a * long * math.cos(rise)) + up * (a * long * math.sin(rise) - droop * a * a - abs(b) ** 1.4 * 0.20 * wide - below + y * roll) + side * y
        for under in (0, 1):
            parts = 1 if under else parts
            for i in range(parts):
                for b0, b1 in ((-1, 0), (0, 1)):
                    corners = [(i / parts, b0), ((i + 1) / parts, b0), ((i + 1) / parts, b1), (i / parts, b1)]
                    if under:
                        corners = corners[::-1]
                    k = len(self.points)
                    for a, b in corners:
                        self.points.append(at(a, b, 0.012 * long * under))
                        v = (-b if flip else b) * 0.5 + 0.5
                        self.uvs.append(((a * 0.985 + 0.004) * 0.5 + (0 if under else 0.5), 1 - (cell + 1 - v * 0.99 - 0.005) / 4))
                        self.normals.append((flat * (0.35 + 0.5 * a) + side * b * 0.55 + up * (-0.15 if under else 0.85)).normalized())
                    self.faces.append((k, k + 1, k + 2, k + 3))
        if snow is not None:
            a0, a1, w = 0.16, rnd.uniform(0.70, 0.86), rnd.uniform(0.34, 0.46)
            deep = (0.075 + 0.05 * rnd.random()) * long

            def pillow(u, v):
                a, b = a0 + (a1 - a0) * u, (v * 2 - 1) * w * (0.55 + 0.45 * math.sin(math.pi * min(1, u * 1.3)))
                full = math.sin(math.pi * u) ** 0.6 * math.sin(math.pi * v) ** 0.6 if 0 < u < 1 and 0 < v < 1 else 0
                return at(a, b, 0.03 - deep * full)
            snow.sheet(3, 2, lambda u, v: pillow(u, 1 - v), "snow", size=(long, wide))

    def build(self, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata([p[:] for p in self.points], [], self.faces)
        layer = me.uv_layers.new(name="UVMap")
        for loop in me.loops:
            layer.data[loop.index].uv = self.uvs[loop.vertex_index]
        me.materials.append(shared_material("FeatureBough"))
        me.shade_smooth()
        me.normals_split_custom_set_from_vertices([n[:] for n in self.normals])
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o


def tree(name, level):
    """level 0: the bark has real ridges and each branch has a tube. level 1: simple. level 2: one card for each branch."""
    t = TREES[name]
    high, r, seed = t["high"], t["r"], t["seed"]
    rnd = random.Random(seed)
    m, b = Shape(seed), Boughs()
    split = 0.52 * high

    def axis(z, second=False):
        k = z / high
        p = Vector((math.sin(k * 4 + seed) * 0.012 * high * k, math.cos(k * 3.3 + seed) * 0.012 * high * k, z))
        if t["top"] == "twin" and z > split:
            q = min(1, (z - split) / 7)
            p += Vector((0.8, 1.0, 0)) * (1.3 * q * q * (3 - 2 * q) * (1 if second else -0.55))
        return p

    def girth(z, second=False):
        k = max(0.0, z) / high
        g = r * (1 - k) ** (0.80 if t["top"] == "broken" else 0.85) + 0.03
        if t["top"] == "broken":
            g = max(g, 0.05 * r)  # A thin dead tip. A thick end looks like a box from far away.
        if t["top"] == "twin" and z > split:
            g *= 0.80 if not second else 0.66
        return g

    def ring(z, sides, deep, second=False):
        out = []
        c = axis(z, second)
        for k in range(sides):
            w = 2 * math.pi * k / sides
            d = Vector((math.cos(w), math.sin(w), 0))
            q = girth(z, second)
            low = math.exp(-max(0, z + 0.2) / 0.95)
            q += r * low * (0.42 + 0.34 * math.sin(5 * w + seed) + 0.16 * math.sin(9 * w + 2 * seed))
            q *= 1 + 0.045 * math.sin(3 * w + z * 0.16 + seed)
            if deep:
                # Plates of bark with deep cracks between them. They are long and twist a little.
                a = Vector((math.cos(w + z * 0.02) * 4.6, math.sin(w + z * 0.02) * 4.6, z * 0.42 + seed))
                plate = min(1.0, abs(noise.noise(a)) * 4.2)
                q += deep * (plate - 0.65) + deep * 0.45 * noise.noise(a * 2.7)
            out.append(c + d * q)
        return out
    if level == 0:
        zs = [-1.4, -0.5, -0.15] + [0.12 + 0.33 * i for i in range(20)]
        m.rings([ring(z, 42, 0.10 * min(1, 0.75 + 0.25 * r)) for z in zs], t["bark"], (False, False))
        base, sides, count = zs[-1] - 0.25, 14, 9
    else:
        base, sides, count = -1.2, 12 if level == 1 else 7, 8 if level == 1 else 4
    top = high * (0.985 if t["top"] != "broken" else 1.0)
    for second in ((False, True) if t["top"] == "twin" else (False,)):
        z0 = base if not second else split
        end = top if not second else top * 0.93
        zs = [z0 + (end - z0) * (i / count) ** (1.0 if level == 0 else 1.5) for i in range(count + 1)]
        m.rings([ring(z, sides, 0, second) for z in zs], t["bark"], (False, True))
    if t["top"] == "broken" and level == 0:
        for k in range(16):
            w = rnd.uniform(0, 6.28)
            q = girth(high) * rnd.uniform(0.5, 0.95)
            a = axis(high - 0.3) + Vector((math.cos(w) * q, math.sin(w) * q, 0))
            m.beam(a, a + Vector((rnd.uniform(-0.1, 0.1), rnd.uniform(-0.1, 0.1), rnd.uniform(0.6, 2.4))), 0.22, 0.12, "broken", 0.03, 0.03, cuts=0)
    if level == 0:
        # Dead branches below the crown.
        for k in range(9):
            z = high * rnd.uniform(0.10, t["first"] + 0.04)
            w = k * 2.4 + rnd.uniform(-0.3, 0.3)
            d = Vector((math.cos(w), math.sin(w), rnd.uniform(-0.25, 0.1)))
            a, n = axis(z) + d * girth(z) * 0.9, rnd.choice((0.4, 0.8, 1.6, 2.6))
            m.tube([a, a + d * n * 0.5, a + d * n + Vector((0, 0, -0.12 * n))], [0.10, 0.06, 0.025], t["bark"], 6, (False, True), 0.1, "broken")
    old = t["top"] == "broken"
    for k in range(t["limbs"]):
        f = (k + 0.5) / t["limbs"]
        zf = t["first"] + (0.975 - t["first"]) * (1 - (1 - f) ** 1.08)
        second = t["top"] == "twin" and k % 5 in (1, 3) and zf * high > split + 1.5
        z = zf * high * (0.95 if second else 1)
        go = (zf - t["first"]) / (1 - t["first"])
        if old:
            long = t["crown"] * (0.62 + 0.38 * math.sin(math.pi * min(1, go * 1.1 + 0.15))) * rnd.uniform(0.6, 1.1)
        else:
            long = max(1.1, t["crown"] * (1 - go) ** 0.62 * (0.80 if go < 0.06 else 1) * rnd.uniform(0.78, 1.12)) * (0.8 if t["top"] == "twin" and z > split else 1)
        w = k * 2.39996 + rnd.uniform(-0.3, 0.3)
        out = Vector((math.cos(w), math.sin(w), 0))
        side = Vector((-out.y, out.x, 0))
        lift = (0.34 if old else -0.02 + 0.42 * go * go) + rnd.uniform(-0.08, 0.08)
        fall = 0.10 if old else 0.36 * (1 - go) + 0.16
        bend = rnd.uniform(-0.12, 0.12) * (2.2 if old else 1)
        start_at = axis(z, second) + out * girth(z, second) * 0.6

        def limb(a):
            return start_at + out * long * a + side * long * bend * math.sin(a * 2.6) + Vector((0, 0, long * (lift * a - fall * a * a + 0.10 * a ** 4)))
        steps = 3 if level == 0 else 2
        thick = min(0.05 + 0.026 * long * (1.5 if old else 1), girth(z, second) * 0.55)
        if level == 0 or (level == 1 and long > 3):
            m.tube([limb(i / steps) for i in range(steps + 1)], [thick * (1 - 0.86 * (i / steps) ** 0.8) for i in range(steps + 1)], t["bark"], 4 if level == 0 else 3, (False, False), 0.10 if level == 0 else 0)
        if level == 0:
            spots = [0.24, 0.48, 0.72, 0.95] if long > 4.6 else [0.30, 0.62, 0.92] if long > 2.2 else [0.6]
            spots = [0.52, 0.66, 0.78, 0.88, 0.97] if old else spots
        else:
            spots = [0.42, 0.82] if long > 2.6 and level == 1 else [0.4] if level == 1 else [0.10]
        for i, a in enumerate(spots):
            s = 0 if i == len(spots) - 1 else (1 if i % 2 else -1)
            size = min(5.0, max(1.7, 0.34 * long + 2.0)) * rnd.uniform(0.85, 1.15) * (1.0 if a > 0.4 else 0.85)
            if long < 2.6:
                size = max(1.2, long * 0.95)
            if level:
                size = min(size * 1.55, long * 1.05 + 0.6) if level == 1 else long * 1.0 + 0.6
            way = (out + side * s * rnd.uniform(0.6, 1.0) + Vector((0, 0, rnd.uniform(-0.30, -0.02) + 0.55 * go))).normalized()
            spread = size * (1.0 if s else 0.9) * (1.0, 1.2, 1.15)[level]
            b.add(limb(a) - way * size * 0.10, way, size, spread, size * (0.34 * (1 - go) + 0.08), rnd, 3 - max(1, level), m if level == 0 and size > 1.4 else None)
    if not old:
        for second in ((False, True) if t["top"] == "twin" else (False,)):
            tip = axis(top * (0.93 if second else 1) - 0.4, second)
            for k in range(6):
                w = k * 1.047
                b.add(tip + Vector((0, 0, -0.25 * k)), Vector((math.cos(w), math.sin(w), 1.5 - 0.22 * k)).normalized(), 1.5, 0.8, 0.1, rnd, 1)
    parts = [m.build(name + "_wood", True), b.build(name + "_boughs")]
    choose(*parts)
    bpy.ops.object.join()
    return parts[0]


def tree_far(name, near):
    """Two crossed cards with pictures of the near tree."""
    s = bpy.context.scene
    for o in s.objects:
        o.hide_render = o is not near
    box = np.array([v.co[:] for v in near.data.vertices])
    size = float(max(box[:, 2].max() + 0.3, 2 * 2 * np.abs(box[:, :2]).max()))
    w = bpy.data.worlds.new("flat")
    s.world = w
    w.use_nodes = True
    back = w.node_tree.nodes.get("Background") or w.node_tree.nodes.new("ShaderNodeBackground")
    back.inputs[0].default_value, back.inputs[1].default_value = (1, 1, 1, 1), 1.9
    s.render.film_transparent = True
    s.view_settings.view_transform = "Standard"
    s.cycles.samples, s.cycles.use_denoising, s.cycles.transparent_max_bounces = 32, True, 32
    s.render.resolution_x, s.render.resolution_y = 512, 1024
    s.render.image_settings.file_format, s.render.image_settings.color_mode = "PNG", "RGBA"
    sheet = np.zeros((1024, 1024, 4))
    for k in (0, 1):
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        cam.data.type, cam.data.ortho_scale, cam.data.clip_end = "ORTHO", size, 500
        a = math.pi / 2 * k
        cam.location, cam.rotation_euler = (math.sin(a) * 100, -math.cos(a) * 100, size / 2), (math.pi / 2, 0, a)
        s.collection.objects.link(cam)
        s.camera = cam
        s.render.filepath = texture("far.png")
        bpy.ops.render.render(write_still=True)
        sheet[:, k * 512:(k + 1) * 512] = np.asarray(Image.open(texture("far.png")).convert("RGBA"), float)
    s.render.film_transparent = False
    alpha = sheet[..., 3] / 255
    solid = alpha > 0.35
    # Colour also outside of the tree, so that no bright line shows at the edge.
    color, done = sheet[..., :3].copy(), solid.copy()
    for radius in (2, 5, 12, 30, 80):
        part = np.dstack([np.asarray(Image.fromarray((sheet[..., i] * solid).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius)), float) for i in range(3)])
        weight = np.asarray(Image.fromarray((solid * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius)), float) / 255
        now = (weight > 0.04) & ~done
        color[now] = (part / np.maximum(weight, 0.02)[..., None])[now]
        done |= now
    color[~done] = sheet[..., :3][solid].mean(0)
    out = np.dstack([np.clip(color, 0, 255) // 4 * 4, np.clip((alpha - 0.1) * 1.35, 0, 1) * 255]).astype(np.uint8)
    Image.fromarray(out).save(texture(name + "_far_color.png"), optimize=True)
    Image.new("RGB", (16, 16), (128, 128, 255)).save(texture(name + "_far_normal.jpg"), quality=95)
    Image.new("RGB", (16, 16), (255, 215, 0)).save(texture(name + "_far_orm.jpg"), quality=95)
    points, faces, uvs, normals = [], [], [], []
    for k in (0, 1):
        a = math.pi / 2 * k
        x, f = Vector((math.cos(a), math.sin(a), 0)), Vector((math.sin(a), -math.cos(a), 0))
        for sign in (1, -1):
            corners = [(-1, 0), (1, 0), (1, 1), (-1, 1)][::sign]
            faces.append(tuple(range(len(points), len(points) + 4)))
            for u, v in corners:
                points.append(f * sign * 0.03 + x * u * size / 4 + Vector((0, 0, v * size)))
                uvs.append((k * 0.5 + (u * 0.495 + 0.5) * 0.5, 0.004 + v * 0.99))
                normals.append((f * sign * 0.5 + x * u * 0.6 + Vector((0, 0, 0.6))).normalized())
    me = bpy.data.meshes.new(name + "_far")
    me.from_pydata([p[:] for p in points], [], faces)
    layer = me.uv_layers.new(name="UVMap")
    for loop in me.loops:
        layer.data[loop.index].uv = uvs[loop.vertex_index]
    me.materials.append(glb_material("Feature_" + name + "_far", texture(name + "_far_color.png"), texture(name + "_far_normal.jpg"), texture(name + "_far_orm.jpg"), True))
    me.shade_smooth()
    me.normals_split_custom_set_from_vertices([n[:] for n in normals])
    o = bpy.data.objects.new(name + "_far", me)
    s.collection.objects.link(o)
    return o


def make_tree(name, sheet):
    start()
    near, middle, small = tree(name, 0), tree(name, 1), tree(name, 2)
    far = tree_far(name, near)
    info = facts(near, [write(near, name), write(middle, name + "_lod1"), write(small, name + "_lod2"), write(far, name + "_far")])
    if sheet:
        photo(near, os.path.join(sheet, name + ".jpg"), ((-38, 4), (140, 8)))
        photo(middle, os.path.join(sheet, name + "_lod1.jpg"), ((-38, 4),))
        photo(small, os.path.join(sheet, name + "_lod2.jpg"), ((-38, 4),))
    return info


# ---------------------------------------------------------------- Baking and files

def triangles(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def choose(*objects):
    for o in bpy.context.scene.objects:
        o.select_set(o in objects)
    bpy.context.view_layer.objects.active = objects[0]


def reduce(o, most):
    have = triangles(o)
    if have <= most:
        return
    choose(o)
    d = o.modifiers.new("less", "DECIMATE")
    d.ratio = most / have
    d.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier="less")


def copy(o, name):
    c = o.copy()
    c.data = o.data.copy()
    c.name = name
    bpy.context.scene.collection.objects.link(c)
    return c


def bake(o, name, size):
    """Paints all surfaces of the object into one picture set, and gives it the finished material."""
    choose(o)
    me = o.data
    layer = me.uv_layers.new(name="UVMap")
    me.uv_layers.active = layer
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=0.0025, area_weight=0.5, correct_aspect=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    scene = bpy.context.scene
    files = {}
    for kind in ("color", "orm", "normal"):
        image = bpy.data.images.new(kind, size, size)
        image.colorspace_settings.name = "sRGB" if kind == "color" else "Non-Color"
        for m in me.materials:
            t = m.node_tree
            target = t.nodes.get("target") or t.nodes.new("ShaderNodeTexImage")
            target.name = "target"
            target.image = image
            t.nodes.active = target
            if kind != "normal":
                t.links.new(t.nodes["bake_" + kind].outputs[0], t.nodes["shader"].inputs["Emission Color"])
        scene.cycles.samples = dict(color=3, orm=1, normal=2)[kind]
        scene.cycles.use_denoising = False
        scene.render.bake.margin = max(3, size // 256)
        bpy.ops.object.bake(type="NORMAL" if kind == "normal" else "EMIT", margin=max(3, size // 256))
        a = np.empty(size * size * 4, np.float32)
        image.pixels.foreach_get(a)
        a = (np.clip(a.reshape(size, size, 4)[::-1, :, :3], 0, 1) * 255 + 0.5).astype(np.uint8)
        files[kind] = texture(f"{name}_{kind}.jpg")
        Image.fromarray(a).save(files[kind], quality=dict(color=86, normal=82, orm=74)[kind], subsampling=0 if kind == "normal" else 2, optimize=True)
        bpy.data.images.remove(image)
    me.materials.clear()
    me.materials.append(glb_material("Feature_" + name, files["color"], files["normal"], files["orm"]))
    me.polygons.foreach_set("material_index", [0] * len(me.polygons))
    me.uv_layers.remove(me.uv_layers["grain"])


def write(o, name, plain=None):
    """Shared materials have only a name in the file (their pictures are in materials.glb). plain="all": the same for all materials."""
    away = [i for i, m in enumerate(o.data.materials) if plain == "all" or (m.name in SHARED_FILES and plain != "none")]
    if away:
        o.data = o.data.copy()
        for i in away:
            m = o.data.materials[i]
            real = m.name
            keep = m.name + "_full"
            m.name = keep
            p = bpy.data.materials.new(real)
            p.use_nodes = True
            o.data.materials[i] = p
    choose(o)
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True, export_image_format="AUTO", export_tangents=False,
                              export_animations=False, export_skins=False, export_morph=False, export_vertex_color="NONE")
    for i in away:
        p = o.data.materials[i]
        real = p.name
        full = bpy.data.materials[real + "_full"]
        o.data.materials[i] = full
        bpy.data.materials.remove(p)
        full.name = real
    return triangles(o)


def facts(o, levels):
    b = np.array([v.co[:] for v in o.data.vertices])
    # Unreal: centimetres, Y to the right.
    return dict(levels=levels, min=[round(float(v), 2) for v in b.min(0)], max=[round(float(v), 2) for v in b.max(0)])


def make(name, sheet):
    start()
    spec = MODELS[name]
    m = Shape()
    spec["make"](m)
    tiled, painted = m.build(name + "_tiled", True), m.build(name + "_painted", False)
    whole = [o for o in (tiled, painted) if o]
    white = None
    if spec["snow"]:
        both = [copy(o, "all") for o in whole]
        choose(*both)
        if len(both) > 1:
            bpy.ops.object.join()
        white = snow_cover(both[0], **spec["snow"])
        bpy.data.objects.remove(both[0])
    room = spec["tris"]
    if white:
        reduce(white, int(room * 0.26))
        room -= triangles(white)
    have = sum(triangles(o) for o in whole)
    for o in whole:
        reduce(o, int(room * triangles(o) / have))
    if painted:
        bake(painted, name, spec["texture"])
    whole += [white] if white else []
    levels = [(name, 1.0), (name + "_lod1", spec["middle"])] + ([(name + "_lod2", spec["far"])] if spec["far"] else [])
    done = {}
    for file, part in levels:
        parts = [copy(o, file) for o in whole]
        if part < 1:
            for p in parts:
                reduce(p, max(12, int(triangles(p) * part)))
        choose(*parts)
        if len(parts) > 1:
            bpy.ops.object.join()
        done[file] = write(parts[0], file, None if part == 1 else "all")
        if part == 1:
            info = facts(parts[0], [])
            near = parts[0]
        else:
            bpy.data.objects.remove(parts[0])
    info["levels"] = list(done.values())
    for o in whole:
        bpy.data.objects.remove(o)
    if sheet:
        photo(near, os.path.join(sheet, name + ".jpg"))
    return info


def write_materials():
    """One small square for each shared material, with all pictures."""
    start()
    parts = Shape()
    for k, name in enumerate(sorted(SHARED_FILES)):
        surface = next(s for s, v in SHARED.items() if v[0] == name)
        parts.add([(k, 0, 0), (k + 0.9, 0, 0), (k + 0.9, 0.9, 0), (k, 0.9, 0)], [[0, 1, 2, 3]], [[(0, 0), (1, 0), (1, 1), (0, 1)]], surface)
    write(parts.build("materials", True), "materials", "none")


def start():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.device = "CPU"
    s.render.threads_mode = "FIXED"
    s.render.threads = 2


def photo(o, path, angles=((-38, 14), (140, 20))):
    s = bpy.context.scene
    for other in s.objects:
        other.hide_render = other is not o
    w = bpy.data.worlds.new("sky")
    s.world = w
    w.use_nodes = True
    back = w.node_tree.nodes.get("Background") or w.node_tree.nodes.new("ShaderNodeBackground")
    back.inputs[0].default_value = (0.55, 0.68, 0.9, 1)
    back.inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.data.angle = 0.03
    sun.data.color = (1, 0.94, 0.85)
    sun.rotation_euler = (math.radians(50), 0, math.radians(-25))
    s.collection.objects.link(sun)
    b = np.array([v.co[:] for v in o.data.vertices])
    lo, hi = Vector(b.min(0)), Vector(b.max(0))
    shots = []
    for i, (az, el) in enumerate(angles):
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        cam.data.lens = 55
        cam.data.clip_end = 1000
        s.collection.objects.link(cam)
        a, e = math.radians(az), math.radians(el)
        d = Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))
        cam.location = (lo + hi) / 2 + d * ((hi - lo).length / 2 / math.sin(cam.data.angle / 2) * 1.0)
        cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        s.camera = cam
        s.render.resolution_x, s.render.resolution_y = 900, 620
        s.cycles.samples = 20
        s.cycles.use_denoising = True
        s.view_settings.view_transform = "AgX"
        s.render.image_settings.file_format = "JPEG"
        s.render.filepath = path[:-4] + f"_{i}.jpg"
        bpy.ops.render.render(write_still=True)
        shots.append(Image.open(s.render.filepath).copy())
        os.remove(s.render.filepath)
    both = Image.new("RGB", (900, 620 * len(shots)))
    for i, shot in enumerate(shots):
        both.paste(shot, (0, 620 * i))
    both.save(path, quality=88)


def main():
    global OUT
    args = sys.argv[1:]
    sheet = None
    names = []
    while args:
        a = args.pop(0)
        if a == "--out":
            OUT = args.pop(0)
        elif a == "--sheet":
            sheet = args.pop(0)
            os.makedirs(sheet, exist_ok=True)
        else:
            names.append(a)
    os.makedirs(OUT, exist_ok=True)
    start()
    make_pictures()
    table = os.path.join(OUT, "features.json")
    known = {}
    if os.path.exists(table):
        with open(table, encoding="utf-8") as f:
            known = json.load(f)
    if not names or "materials" in names:
        write_materials()
    for name in [n for n in names if n != "materials"] or ([] if names else [*MODELS, *TREES]):
        screens = [1.6, 0.7, 0.16] if name in TREES else [0.30, 0.09] if MODELS[name]["far"] else [0.30]
        known[name] = (make_tree if name in TREES else make)(name, sheet)
        known[name]["screens"] = screens
        size = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT) if f.startswith(name) and f.endswith(".glb"))
        print("##", name, known[name], round(size / 1e6, 2), "MB", flush=True)
        with open(table, "w", encoding="utf-8") as f:
            json.dump(dict(sorted(known.items())), f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    main()
