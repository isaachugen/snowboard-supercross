"""Makes all Cornice Rush models again. Our own designs, no outside files.

    python Art/make_models.py            (Python with the "bpy" module), or
    blender -b -P Art/make_models.py

Output: Art/models/*.glb and Art/models/models.json (colours, sizes and triangle counts).
Scripts/make_materials.py reads both on the Mac.

Axes in this file are the Unreal axes, in metres: X = forward, Y = right, Z = up.
finish() changes them to Blender axes (Y = left). The glTF export and the Unreal import change them back.
Material names must exist in COLORS. The vertex colour multiplies the material colour and is never more than 1.
"""
import json
import math
import os
import random
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "models")

# Linear colours and roughness. The vertex colour makes the ice blue.
COLORS = {
    "Snow": (0.80, 0.85, 0.92, 0.75),
    "Ice": (0.30, 0.58, 0.76, 0.16),
    "Needles": (0.030, 0.108, 0.070, 0.85),
    "Branch": (0.30, 0.33, 0.30, 0.80),   # Unreal uses tree_color.jpg.
    "FarTree": (0.30, 0.33, 0.30, 0.85),  # Unreal uses far_color.jpg.
    "Bark": (0.085, 0.045, 0.028, 0.90),
    "Rock": (0.115, 0.105, 0.105, 0.90),
    "Steel": (0.30, 0.32, 0.35, 0.35),
    "Dark": (0.018, 0.020, 0.026, 0.60),
    "Orange": (0.85, 0.20, 0.02, 0.45),
    "Blue": (0.015, 0.11, 0.48, 0.50),
    "Red": (0.70, 0.025, 0.02, 0.50),
    "Green": (0.015, 0.32, 0.12, 0.50),
    "Cream": (0.82, 0.76, 0.62, 0.55),
    "Navy": (0.012, 0.030, 0.075, 0.55),
    "Teal": (0.010, 0.17, 0.19, 0.55),
    # The rider: muted colours of real outdoor clothes. The first five use the cloth texture.
    "Jacket": (0.46, 0.185, 0.040, 0.82),
    "Panel": (0.030, 0.036, 0.048, 0.80),
    "Trousers": (0.115, 0.100, 0.076, 0.86),
    "Glove": (0.020, 0.021, 0.024, 0.72),
    "Tube": (0.055, 0.095, 0.105, 0.90),
    "Accent": (0.56, 0.13, 0.025, 0.60),
    "Boot": (0.040, 0.041, 0.045, 0.62),
    "Sole": (0.38, 0.36, 0.32, 0.75),
    "Helmet": (0.52, 0.51, 0.48, 0.42),
    "Lens": (0.20, 0.050, 0.035, 0.07),
}


def lerp(a, b, t):
    return a + (b - a) * t


class Model:
    """Points and faces in Unreal axes. Faces are counter-clockwise from outside in a right-handed view."""

    def __init__(self, name, sharp=40.0):
        self.name, self.sharp = name, sharp
        self.points, self.shades, self.faces, self.mats = [], [], [], []
        self.uvs, self.normals = {}, {}  # Face number: UVs. Point number: a fixed normal.

    def add(self, points, faces, mat, shade=1.0, at=None, uvs=None, normals=None):
        first = len(self.points)
        if uvs:
            for index, f in enumerate(faces):
                self.uvs[len(self.faces) + index] = [uvs[i] for i in f]
        if normals:
            for index, n in enumerate(normals):
                self.normals[first + index] = n
        for index, p in enumerate(points):
            p = Vector(p)
            self.points.append(at @ p if at else p)
            self.shades.append(shade[index] if isinstance(shade, list) else shade)
        for index, f in enumerate(faces):
            self.faces.append([first + i for i in f])
            self.mats.append(mat[index] if isinstance(mat, (list, tuple)) else mat)

    def rings(self, rings, mat, caps=(True, True), shade=1.0, at=None):
        """Joins rings of equal size. Each ring turns counter-clockwise around the path."""
        n = len(rings[0])
        points = [p for ring in rings for p in ring]
        faces, mats, shades = [], [], []
        for r in range(len(rings)):
            shades += [shade[r] if isinstance(shade, list) else shade] * n
        for r in range(len(rings) - 1):
            for i in range(n):
                j = (i + 1) % n
                faces.append((r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i))
                mats.append(mat[r] if isinstance(mat, (list, tuple)) else mat)
        last = (len(rings) - 1) * n
        if caps[0]:
            faces.append(tuple(reversed(range(n))))
            mats.append(mats[0])
        if caps[1]:
            faces.append(tuple(last + i for i in range(n)))
            mats.append(mats[n * (len(rings) - 1) - 1])
        self.add(points, faces, mats, shades, at)

    def stack(self, levels, mat, n=12, power=2.0, shade=1.0, at=None, start=0.0):
        """Rings around Z. A level is (z, radius x, radius y[, centre x, centre y])."""
        rings = []
        for level in levels:
            z, rx, ry, cx, cy = (tuple(level) + (0.0, 0.0))[:5]
            ring = []
            for i in range(n):
                a = start + 2 * math.pi * i / n
                c, s = math.cos(a), math.sin(a)
                ring.append((cx + rx * math.copysign(abs(c) ** (2 / power), c),
                             cy + ry * math.copysign(abs(s) ** (2 / power), s), z))
            rings.append(ring)
        self.rings(rings, mat, shade=shade, at=at)

    def box(self, center, size, mat, at=None, bevel=0.0, shade=1.0):
        x, y, z = (v * 0.5 for v in size)
        move = Matrix.Translation(center)
        at = at @ move if at else move
        b = min(bevel, x * 0.9, y * 0.9, z * 0.9)
        if b <= 0:
            ring = [(-x, -y), (x, -y), (x, y), (-x, y)]
            self.rings([[(p, q, h) for p, q in ring] for h in (-z, z)], mat, at=at, shade=shade)
            return
        ring = [(-x + b, -y), (x - b, -y), (x, -y + b), (x, y - b), (x - b, y), (-x + b, y), (-x, y - b), (-x, -y + b)]
        small = [(p * (x - b) / x, q * (y - b) / y) for p, q in ring]
        self.rings([[(p, q, h) for p, q in r] for r, h in ((small, -z), (ring, -z + b), (ring, z - b), (small, z))],
                   mat, at=at, shade=shade)

    def beam(self, a, b, width, mat, height=None, n=4, shade=1.0):
        """A straight bar from a to b."""
        a, b = Vector(a), Vector(b)
        along = (b - a).normalized()
        side = Vector((0, 0, 1)) if abs(along.z) < 0.95 else Vector((1, 0, 0))
        u = along.cross(side).normalized()
        v = along.cross(u)
        h = height or width
        rings = []
        for p in (a, b):
            ring = []
            for i in range(n):
                t = 2 * math.pi * (i + 0.5) / n
                k = 1 / math.cos(math.pi / n) if n == 4 else 1.0
                ring.append(p + u * (math.cos(t) * k * width / 2) + v * (math.sin(t) * k * h / 2))
            rings.append(ring)
        self.rings(rings, mat, shade=shade)

    def finish(self):
        """Makes the Blender object."""
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata([(p.x, -p.y, p.z) for p in self.points], [], [tuple(reversed(f)) for f in self.faces])
        used = [m for m in COLORS if m in self.mats]
        for m in used:
            mesh.materials.append(material(m))
        for poly, m in zip(mesh.polygons, self.mats):
            poly.material_index = used.index(m)
            poly.use_smooth = True
        layer = mesh.color_attributes.new("Shade", "FLOAT_COLOR", "POINT")
        for i, s in enumerate(self.shades):
            r, g, b, a = (tuple(s) + (1.0,))[:4] if isinstance(s, tuple) else (s, s, s, 1.0)
            layer.data[i].color = (min(1, r), min(1, g), min(1, b), min(1, a))
        mesh.color_attributes.active_color = layer
        mesh.color_attributes.render_color_index = 0
        # Simple box UVs: 1 unit = 1 m.
        uv = mesh.uv_layers.new(name="UVMap")
        for poly in mesh.polygons:
            n = [abs(c) for c in poly.normal]
            keep = [(1, 2), (0, 2), (0, 1)][n.index(max(n))]
            own = self.uvs.get(poly.index)
            if own:
                # finish() turns the face, so its UVs turn too.
                for loop, value in zip(poly.loop_indices, reversed(own)):
                    uv.data[loop].uv = value
                continue
            for loop in poly.loop_indices:
                p = mesh.vertices[mesh.loops[loop].vertex_index].co
                uv.data[loop].uv = (p[keep[0]], p[keep[1]])
        if self.normals:
            fixed = mesh.attributes.new("Fixed", "FLOAT_VECTOR", "POINT")
            for i, n in self.normals.items():
                fixed.data[i].vector = (n[0], -n[1], n[2])
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="BEAUTY", ngon_method="BEAUTY")
        bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges[:])
        bm.to_mesh(mesh)
        bm.free()
        if self.sharp < 180:
            mesh.set_sharp_from_angle(angle=math.radians(self.sharp))
            self.soften_snow(mesh)
        mesh.validate()
        if self.normals:
            # A zero normal means: calculate it from the faces.
            mesh.normals_split_custom_set_from_vertices([tuple(d.vector) for d in mesh.attributes["Fixed"].data])
            mesh.attributes.remove(mesh.attributes["Fixed"])
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


    @staticmethod
    def soften_snow(mesh):
        """Snow has round shapes: only very sharp snow edges stay hard."""
        soft, sides = {}, {}
        for poly in mesh.polygons:
            for key in poly.edge_keys:
                sides.setdefault(key, []).append(poly)
        for key, polys in sides.items():
            soft[key] = (len(polys) == 2 and all(mesh.materials[p.material_index].name == "Snow" for p in polys)
                         and polys[0].normal.dot(polys[1].normal) > 0.1)
        layer = mesh.attributes.get("sharp_edge")
        for edge in mesh.edges:
            if layer and soft.get(edge.key):
                layer.data[edge.index].value = False


def material(name):
    found = bpy.data.materials.get(name)
    if found:
        return found
    r, g, b, rough = COLORS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    shader = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (r, g, b, 1)
    shader.inputs["Roughness"].default_value = rough
    m.diffuse_color = (r, g, b, 1)
    return m


def turn(axis, degrees):
    return Matrix.Rotation(math.radians(degrees), 4, axis)


# ---------------------------------------------------------------- Trees

def mound(m, rng, radius=0.95, top=0.36, deep=-0.9, n=10):
    """Snow around the foot. Its size shows the hit radius, 0.9 m at size 1. It goes below the ground for slopes."""
    bumps = [rng.uniform(0.9, 1.1) for _ in range(n)]
    rings = []
    for z, r in ((deep, 1.5), (0.0, 1.0), (top * 0.7, 0.72), (top, 0.32)):
        rings.append([(radius * r * bumps[i] * math.cos(2 * math.pi * i / n),
                       radius * r * bumps[i] * math.sin(2 * math.pi * i / n), z) for i in range(n)])
    m.rings(rings, "Snow", caps=(False, True), shade=[0.75, 0.88, 1, 1])


COLUMNS, ROWS = 3, 2  # Branches in tree_color.jpg, from little snow to much snow. See make_foliage.py.


def branch_uv(cell, side, t):
    """Side -1 to 1 across the branch, t 0 to 1 along it."""
    column, row = cell % COLUMNS, cell // COLUMNS
    return ((column + 0.5 + 0.49 * side) / COLUMNS, (row + 0.015 + 0.965 * t) / ROWS)


def branch(m, rng, foot, yaw, length, pitch, cell, segments, axis, dark, pad=False, wide=0.33, fold=None):
    """A branch bends down below its snow and up at the tip. The twigs hang at both sides, like a roof."""
    out = Vector((math.cos(yaw), math.sin(yaw), 0))
    flat = Vector((-out.y, out.x, 0))
    fold = fold if fold is not None else rng.uniform(0.55, 0.95)
    sag, lift = rng.uniform(0.10, 0.22), rng.uniform(0.05, 0.16)
    points, uvs, shades, normals, spine = [], [], [], [], []
    for k in range(segments + 1):
        t = k / segments
        p = foot + out * (length * t * math.cos(pitch)) + Vector((0, 0, length * (t * math.sin(pitch) - sag * math.sin(math.pi * min(1, t * 1.15)) + lift * t ** 3)))
        spine.append(p)
        half = wide * length
        for side in (-1, 0, 1):
            q = p + (flat * side * math.cos(fold) + Vector((0, 0, -abs(side) * math.sin(fold)))) * half
            points.append(q)
            uvs.append(branch_uv(cell, side, t))
            shades.append(dark * lerp(0.42, 1.0, min(1, t * 1.5)) * (1.0 if side else 0.92))
            away = q - axis
            away.z = 0
            n = (away.normalized() if away.length > 0.05 else out) * 0.75 + Vector((0, 0, 0.62)) + flat * side * 0.35
            normals.append(n.normalized())
    faces = []
    for k in range(segments):
        a, b = k * 3, (k + 1) * 3
        faces += [(a, b, b + 1, a + 1), (a + 1, b + 1, b + 2, a + 2)]
    m.add(points, faces, "Branch", shades, uvs=uvs, normals=normals)
    if pad:
        # A cushion of snow on the branch.
        first, last = rng.uniform(0.15, 0.40), rng.uniform(0.74, 0.97)
        steps, across = 6, 4
        rings, soft = [], []
        for k in range(steps):
            u = k / (steps - 1)
            t = lerp(first, last, u)
            x = t * segments
            i = min(segments - 1, int(x))
            p = spine[i].lerp(spine[i + 1], x - i)
            body = math.sin(math.pi * lerp(0.05, 0.95, u)) ** 0.7
            half = wide * length * body * rng.uniform(0.26, 0.52)
            high = min(0.15, 0.07 + 0.05 * length) * body * rng.uniform(0.8, 1.25)
            shift = rng.uniform(-0.15, 0.15) * half
            for c in range(across):
                side = c / (across - 1) * 2 - 1
                drop = abs(side) * half * math.sin(fold) * 0.92
                z = high * (1 - abs(side) ** 2.2) - drop - (0.035 if abs(side) == 1 else 0) + rng.uniform(-0.015, 0.015)
                if k in (0, steps - 1):
                    z = -drop - 0.02
                rings.append(p + flat * (side * half * math.cos(fold) + shift) + Vector((0, 0, z)))
                soft.append(0.80 if abs(side) == 1 else 1.0)
        faces = [(k * across + c, (k + 1) * across + c, (k + 1) * across + c + 1, k * across + c + 1) for k in range(steps - 1) for c in range(across - 1)]
        m.add(rings, faces, "Snow", soft)


def conifer(name, seed, height, reach, first=1.35, whorl=0.42, per=6, snow=0.5, lean=0.0, thin=0.0, light=False):
    """A spruce from single branches. Light = the version for the middle distance."""
    rng = random.Random(seed)
    m = Model(name, sharp=80)
    bend = rng.uniform(0, 6.28)

    def spine(z):
        t = max(0.0, z) / height
        x = lean * t ** 1.6 + 0.10 * math.sin(t * 5 + bend) * t
        return Vector((x, 0.08 * math.sin(t * 4 + 2 * bend) * t, z))

    girth = 0.017 * height
    sides, levels = (4, 3) if light else (8, 7)
    rings = []
    for k in range(levels):
        t = k / (levels - 1)
        z = lerp(-0.7, height * 0.97, t)
        r = girth * (1 - 0.93 * t) * (1.25 if k == 0 else 1)
        c = spine(z)
        rings.append([Vector((c.x + r * math.cos(2 * math.pi * i / sides), c.y + r * math.sin(2 * math.pi * i / sides), z)) for i in range(sides)])
    m.rings(rings, "Bark", caps=(False, False), shade=[0.8] * levels)
    mound(m, rng, n=6 if light else 12)

    holes = [(rng.uniform(0.15, 0.75) * height, rng.uniform(0, 6.28)) for _ in range(3)]  # Places with few branches.
    z = first
    turn_now = rng.uniform(0, 6.28)
    step = whorl * (1.9 if light else 1.0)
    while z < height - 0.35:
        t = (z - first) / (height - first)
        count = max(3, round(per * (1 - 0.35 * t))) - (1 if light and t < 0.7 else 0)
        size = reach * (1 - t) ** 0.80 * (0.80 + 0.20 * min(1, t * 6)) + 0.30
        turn_now += 2.4
        for b in range(count):
            yaw = turn_now + 2 * math.pi * (b + rng.uniform(-0.28, 0.28)) / count
            if rng.random() < thin:
                continue
            length = size * rng.uniform(0.74, 1.16)
            for hole_z, hole_yaw in holes:
                if abs(z - hole_z) < 0.7 and math.cos(yaw - hole_yaw) > 0.7:
                    length *= 0.60
            pitch = math.radians(lerp(-20, 42, t ** 1.3) + rng.uniform(-9, 9))
            level = z + rng.uniform(-0.45, 0.45) * step
            cell = min(5, max(0, int(rng.gauss(snow * 5 + 1.2, 1.1))))
            pad = not light and length > 0.55 and rng.random() < 0.25 + 0.45 * snow
            branch(m, rng, spine(level) , yaw, length * (1.12 if light else 1.0), pitch, cell, 2 if light else 3, spine(level), lerp(0.72, 1.0, t), pad,
                   wide=0.50 if light else 0.40)
            if length > (1.0 if light else 0.45):
                # Short branches close to the stem fill the middle.
                branch(m, rng, spine(level + 0.5 * step), yaw + rng.uniform(0.3, 0.7), length * 0.62, pitch - 0.10, rng.choice((0, 0, 1)), 1, spine(level), 0.62, False, wide=0.50, fold=0.7)
        z += step * lerp(1.0, 0.72, t)
    # The top: steep small branches and a cap of snow.
    for b in range(6 if light else 9):
        part = b / (5 if light else 8)
        foot = spine(height - 0.85 + 0.45 * part)
        branch(m, rng, foot, 2.4 * b, 0.42 - 0.10 * part, math.radians(lerp(40, 86, part)), 1 if snow < 0.6 else 3, 1, foot, 1.0, False, wide=0.26, fold=0.5)
    return m


def far_tree(name, index, height):
    """Three crossed pictures of the complete tree, for the far distance."""
    m = Model(name)
    half = height / 4
    for k in range(3):
        a = math.pi * k / 3 + 0.2
        d = Vector((math.cos(a), math.sin(a), 0))
        points = [d * -half, d * half, d * half + Vector((0, 0, height)), d * -half + Vector((0, 0, height))]
        u0, u1 = index / 4 + 0.002, (index + 1) / 4 - 0.002
        uvs = [(u0, 0.003), (u1, 0.003), (u1, 0.997), (u0, 0.997)]
        normals = [(-d * 0.6 + Vector((0, 0, 0.7))).normalized(), (d * 0.6 + Vector((0, 0, 0.7))).normalized()]
        m.add(points, [(0, 1, 2, 3)], "FarTree", uvs=uvs, normals=[normals[0], normals[1], normals[1], normals[0]])
    return m


TREES = {
    "tree_a": dict(seed=3, height=10.6, reach=2.15, snow=0.42),
    "tree_b": dict(seed=12, height=12.6, reach=1.55, snow=0.62, whorl=0.40, per=6),
    "tree_c": dict(seed=27, height=9.2, reach=2.3, snow=0.25, lean=0.55, thin=0.20, whorl=0.46),
    "tree_d": dict(seed=41, height=6.4, reach=1.75, snow=0.85, whorl=0.34, per=7, first=0.9),
}


def trees():
    made = []
    for index, (name, look) in enumerate(TREES.items()):
        made += [conifer(name, **look), conifer(name + "_lod1", light=True, **look), far_tree(name + "_lod2", index, look["height"])]
    return made


# ---------------------------------------------------------------- Ice and rock

def crystal(m, rng, foot, height, radius, lean, sides=6, cut=None, n=18, rows=14):
    """One piece of glacier ice: flat broken sides, chips out of the edges, and a slanted break in place of a point.
    cut: part of the height that is left after the break (None = a thin tip)."""
    phase = rng.uniform(0, 6.28)
    planes = [(phase + 2 * math.pi * (i + rng.uniform(-0.38, 0.38)) / sides, rng.uniform(0.62, 0.98), rng.uniform(-0.16, 0.16)) for i in range(sides)]
    # A chip: from this height up, one side is gone.
    chips = [(rng.uniform(0, 6.28), rng.uniform(0.25, 0.8), rng.uniform(0.18, 0.42), rng.uniform(0.5, 1.0)) for _ in range(3)]
    bend, shift = Vector(lean), Vector((rng.uniform(-50, 50), rng.uniform(-50, 50), 0))
    tip = (rng.uniform(-0.45, 0.45), rng.uniform(-0.45, 0.45))
    slant, toward = rng.uniform(0.5, 1.3), rng.uniform(0, 6.28)
    rings, shades = [], []
    for k in range(rows):
        t = k / (rows - 1) * (cut or 1.0)
        size = radius * ((1 - t) ** (0.75 if cut is None else 0.55) * 0.96 + 0.03) * (1 + 0.22 * noise.noise(Vector((t * 5, 0.3, 0)) + shift))
        ring = []
        for i in range(n):
            a = 2 * math.pi * i / n
            far = 1.12
            for side, near, tilt in planes:
                c = math.cos(a - side)
                if c > 0.05:
                    far = min(far, (near + tilt * math.sin(t * 7 + side)) / c)
            for side, start, deep, wide in chips:
                if t > start and math.cos(a - side) > 1 - wide:
                    far *= 1 - deep * min(1, (t - start) * 14)
            spot = Vector((math.cos(a) * 1.3, math.sin(a) * 1.3, height * t * 1.1)) + shift
            far *= 1 + 0.16 * noise.noise(spot) + 0.07 * noise.noise(spot * 3.1)
            z = height * t - (1.0 if k == 0 else 0) + height * 0.030 * noise.noise(spot * 1.7) * (k > 0)
            if cut:  # The top ring lies on the slanted break; the rings below it get out of the way.
                z -= slant * size * far * (1 + math.cos(a - toward)) * max(0, k / (rows - 1) - 0.6) / 0.4
            ring.append(Vector(foot) + bend * (t ** 1.3) + Vector((size * far * math.cos(a) + tip[0] * size * t, size * far * math.sin(a) * 0.88 + tip[1] * size * t, z)))
        rings.append(ring)
        # Alpha is the thickness for the light inside the ice: 1 = 0.8 m or more.
        shades.append(tuple(lerp(low, high, min(1, t * 1.3) ** 1.2) for low, high in ((0.66, 1.0), (0.78, 1.0), (0.86, 1.0))) + (min(1, size / 0.8),))
    m.rings(rings, "Ice", caps=(False, True), shade=shades)


def spire(name, seed, blades, base=1.35):
    """Pieces of ice that come out of one broken block, with snow between them.
    blades: foot, height, radius, lean and, for a broken top, the part that is left."""
    rng = random.Random(seed)
    m = Model(name, sharp=24)
    for blade in blades:
        foot, height, radius, lean = blade[:4]
        crystal(m, rng, foot, height, radius, lean, sides=6 if height > 4 else 5, cut=blade[4] if len(blade) > 4 else None, n=16 if height > 4 else 11, rows=14 if height > 4 else 10)
    # The joined foot: low blocks between the blades.
    for k in range(5):
        a = 2 * math.pi * (k + rng.uniform(-0.3, 0.3)) / 5
        far = base * rng.uniform(0.35, 0.70)
        crystal(m, rng, (far * math.cos(a), far * math.sin(a), 0), rng.uniform(0.9, 1.9), base * rng.uniform(0.38, 0.52),
                (0.35 * math.cos(a), 0.35 * math.sin(a), 0), sides=5, cut=rng.uniform(0.6, 0.85), n=9, rows=6)
    # Snow: a wide low drift, longer on the side away from the wind, and heaps in the gaps.
    n, wind = 16, rng.uniform(0, 6.28)
    wide = [1.0 + 0.30 * noise.noise(Vector((math.cos(2 * math.pi * i / n) * 1.6, math.sin(2 * math.pi * i / n) * 1.6, seed))) + 0.28 * max(0, math.cos(2 * math.pi * i / n - wind)) ** 2 for i in range(n)]
    m.rings([[(base * r * wide[i] * math.cos(2 * math.pi * i / n), base * r * wide[i] * math.sin(2 * math.pi * i / n), z * (0.7 + 0.5 * wide[(i + 5) % n] if z > 0 else 1))
              for i in range(n)] for z, r in ((-1.0, 1.55), (0.03, 1.22), (0.20, 0.98), (0.36, 0.66), (0.44, 0.30))],
            "Snow", caps=(False, True), shade=[0.75, 0.9, 1, 1, 1])
    for k in range(4):
        a, far, size = rng.uniform(0, 6.28), base * rng.uniform(0.25, 0.7), rng.uniform(0.28, 0.46)
        spot = Vector((far * math.cos(a), far * math.sin(a), 0))
        m.rings([[spot + Vector((size * r * math.cos(2 * math.pi * i / 9) * 1.25, size * r * math.sin(2 * math.pi * i / 9), z * size * 1.9)) for i in range(9)]
                 for z, r in ((0, 1.3), (0.35, 1.05), (0.62, 0.70), (0.75, 0.30))], "Snow", caps=(False, True), shade=[1, 1, 1, 1])
    return m


def rock(name, seed, lumps, faces):
    """Broken stone: balls cut by planes in three main directions, with layers and small breaks.
    The material puts snow on the faces that look up."""
    rng = random.Random(seed)
    m = Model(name, sharp=32)
    bpy.ops.object.select_all(action="DESELECT")
    # Real rock breaks along a few directions.
    # The first one is almost level, like the layers in the picture.
    a = rng.uniform(0, math.pi)
    grain = [Vector((rng.uniform(-0.14, 0.14), rng.uniform(-0.14, 0.14), 1)).normalized(), Vector((math.cos(a), math.sin(a), 0.12)), Vector((-math.sin(a), math.cos(a), -0.1))]
    for center, size in lumps:
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=5, radius=1.0)
        cuts = []
        for k in range(20):
            wild = Vector((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized()
            d = (grain[k % 3] * rng.choice((-1, 1)) + wild * (0.60 if k < 11 else 2.5)).normalized()
            cuts.append((d, rng.uniform(0.60, 0.90)))
        shift = Vector((rng.uniform(-50, 50), rng.uniform(-50, 50), 0))
        shade = {}
        for v in bm.verts:
            for d, far in cuts:
                over = v.co.dot(d) - far
                if over > 0:
                    v.co -= d * over
            layer = v.co.dot(grain[0]) * 5.5 + 1.2 * noise.noise(v.co * 1.4 + shift)
            step = layer - math.floor(layer)
            crack = max(0.0, 1 - abs(step - 0.5) * 9)          # Narrow lines between the layers.
            rough = noise.noise(v.co * 3.0 + shift) * 0.055 + noise.noise(v.co * 8.0 + shift) * 0.022
            v.co *= 1 + rough + 0.055 * (math.floor(layer) % 2) - 0.05 * crack
            v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2])) + Vector(center)
        mesh = bpy.data.meshes.new("work")
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new("work", mesh)
        bpy.context.scene.collection.objects.link(obj)
        less = obj.modifiers.new("Less", "DECIMATE")
        less.ratio = min(1.0, faces / len(mesh.polygons))
        mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        bpy.data.objects.remove(obj)
        points = [v.co.copy() for v in mesh.vertices]
        low = min(p.z for p in points)
        m.add(points, [tuple(p.vertices) for p in mesh.polygons], "Rock", [lerp(0.60, 1.0, min(1, max(0, (p.z - low) / (1.6 * size[2])))) for p in points])
        bpy.data.meshes.remove(mesh)
    return m


# ---------------------------------------------------------------- Course objects

def rail_bar():
    """1 m long, centre in the middle, along X. The code changes the length only."""
    m = Model("rail_bar", sharp=50)
    half = [(-0.08, -0.080), (0.08, -0.080), (0.11, -0.05), (0.11, 0.045), (0.085, 0.075), (0.045, 0.085), (-0.045, 0.085), (-0.085, 0.075), (-0.11, 0.045), (-0.11, -0.05)]
    rings = [[(x, y, z) for y, z in half] for x in (-0.5, 0.5)]
    points = rings[0] + rings[1]
    n = len(half)
    faces, mats = [], []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        mats.append("Steel" if 3 <= i <= 7 else "Orange" if i in (2, 8) else "Dark")
    faces += [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
    m.add(points, faces, mats + ["Orange", "Orange"])
    return m


def rail_post():
    """Two legs. The top is at 0 and the feet are at -1 m: the code changes the height."""
    m = Model("rail_post")
    for side in (-1, 1):
        m.beam((0, side * 0.05, 0.0), (0, side * 0.30, -1.0), 0.07, "Dark")
    m.box((0, 0, -0.03), (0.16, 0.18, 0.06), "Orange")
    m.box((0, 0, -0.55), (0.045, 0.36, 0.05), "Dark")
    return m


def cloth(m, outline, mat, y0, length, thick=0.02, waves=1.0, stripe=None):
    """A thick flag from the pole toward +Y. outline(t) gives the low and high edge."""
    steps = 7
    rings = []
    for i in range(steps + 1):
        t = i / steps
        low, high = outline(t)
        x = 0.07 * waves * math.sin(t * 5.0) * t ** 0.5
        y = y0 + length * t
        rings.append([(x - thick, y, low), (x - thick, y, high), (x + thick, y, high), (x + thick, y, low)])
    mats = [stripe if stripe and i in (2, 3) else mat for i in range(steps)]
    m.rings([[p for p in reversed(ring)] for ring in rings][::1], mats)


def marker_edge():
    """Edge of the course: blue pennant toward +Y."""
    m = Model("marker_edge")
    m.stack([(-0.8, 0.045, 0.045), (3.1, 0.030, 0.030)], "Cream", n=6)
    for z in (0.7, 1.4):
        m.stack([(z, 0.05, 0.05), (z + 0.28, 0.047, 0.047)], "Blue", n=6)
    m.stack([(3.08, 0.05, 0.05), (3.16, 0.06, 0.06), (3.24, 0.03, 0.03)], "Blue", n=6)
    cloth(m, lambda t: (lerp(2.15, 2.52, t), lerp(3.0, 2.60, t)), "Blue", 0.02, 1.15)
    m.stack([(-0.4, 0.42, 0.42), (0.05, 0.30, 0.30), (0.20, 0.08, 0.08)], "Snow", n=8)
    return m


def marker_ramp():
    """Side of a ramp lip: a tall red banner toward +Y, with two arrows that point up."""
    m = Model("marker_ramp")
    m.stack([(-0.8, 0.055, 0.055), (3.9, 0.035, 0.035)], "Dark", n=6)
    m.beam((0, 0, 3.75), (0, 0.92, 3.82), 0.05, "Dark")
    cloth(m, lambda t: (lerp(1.20, 0.95, t), 3.72 + 0.06 * t), "Red", 0.05, 0.85, waves=0.5)
    for z in (1.75, 2.55):
        for face in (-1, 1):
            x = face * 0.055
            a, b, c = Vector((x, 0.12, z)), Vector((x, 0.47, z + 0.48)), Vector((x, 0.82, z))
            up = Vector((0, 0, 0.26))
            push = Vector((face * 0.03, 0, 0))
            for p, q in ((a, b), (b, c)):
                ring = [p, q, q + up, p + up]
                if face < 0:
                    ring.reverse()
                m.rings([[v - push for v in ring], [v + push for v in ring]], "Cream")
    m.stack([(-0.4, 0.45, 0.45), (0.05, 0.32, 0.32), (0.22, 0.09, 0.09)], "Snow", n=8)
    return m


# Our own block letters: lines on a grid that is 4 wide and 6 high.
LETTERS = {
    "C": ([[(4, 5), (3, 6), (1, 6), (0, 5), (0, 1), (1, 0), (3, 0), (4, 1)]], 4),
    "O": ([[(1, 0), (3, 0), (4, 1), (4, 5), (3, 6), (1, 6), (0, 5), (0, 1), (1, 0)]], 4),
    "R": ([[(0, -0.5), (0, 6), (3, 6), (4, 5), (4, 3.8), (3, 2.8), (0, 2.8)], [(1.9, 2.8), (4, -0.5)]], 4),
    "N": ([[(0, -0.5), (0, 6), (4, 0), (4, 6.5)]], 4),
    "I": ([[(0, -0.5), (0, 6.5)]], 0),
    "E": ([[(4.3, 6), (0, 6), (0, 0), (4.3, 0)], [(0, 3), (3.4, 3)]], 4),
    "U": ([[(0, 6.5), (0, 1), (1, 0), (3, 0), (4, 1), (4, 6.5)]], 4),
    "S": ([[(4, 5), (3, 6), (1, 6), (0, 5), (0, 4), (1, 3.1), (3, 2.9), (4, 2), (4, 1), (3, 0), (1, 0), (0, 1)]], 4),
    "H": ([[(0, -0.5), (0, 6.5)], [(4, -0.5), (4, 6.5)], [(0, 3), (4, 3)]], 4),
}


def words(m, text, center, height, mat, x, deep=0.12, slant=0.18):
    """Letters on a face that looks toward -X, so a rider who arrives can read them."""
    unit = height / 7.0
    wide = 0.62 * unit
    total = sum((LETTERS[c][1] + 2.1) if c != " " else 3.0 for c in text) - 2.1
    pen = -total / 2
    layer = 0
    for c in text:
        if c == " ":
            pen += 3.0
            continue
        lines, step = LETTERS[c]
        for line in lines:
            layer += 1
            out = deep + 0.012 * (layer % 2)  # Lines that cross do not share a plane.
            pts = [Vector(((pen + px) * unit + (py - 3) * unit * slant, (py - 3) * unit)) for px, py in line]
            closed = (pts[0] - pts[-1]).length < 1e-6
            left, right = [], []
            for i, p in enumerate(pts):
                before = pts[i - 1] if i > 0 else (pts[-2] if closed else None)
                after = pts[i + 1] if i + 1 < len(pts) else (pts[1] if closed else None)
                d1 = (p - before).normalized() if before else (after - p).normalized()
                d2 = (after - p).normalized() if after else d1
                n1, n2 = Vector((-d1.y, d1.x)), Vector((-d2.y, d2.x))
                joint = (n1 + n2).normalized()
                k = wide / max(0.45, joint.dot(n1))
                left.append(p + joint * k)
                right.append(p - joint * k)
            for i in range(len(pts) - 1):
                quad = [right[i], right[i + 1], left[i + 1], left[i]]
                front = [Vector((x - out, center[0] + q.x, center[1] + q.y)) for q in quad]
                back = [Vector((x, center[0] + q.x, center[1] + q.y)) for q in quad]
                # Seen from -X with Y to the right, the turn is clockwise in these axes.
                m.rings([back[::-1], front[::-1]], mat)
        pen += step + 2.1


def truss(m, a, b, size, mat, bays, thick=0.16):
    """A square lattice beam from a to b."""
    a, b = Vector(a), Vector(b)
    along = (b - a).normalized()
    u = Vector((1, 0, 0))
    v = along.cross(u).normalized()
    corners = [(u * s + v * t) * size / 2 for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    for c in corners:
        m.beam(a + c, b + c, thick, mat)
    for i in range(bays):
        p, q = lerp(a, b, i / bays), lerp(a, b, (i + 1) / bays)
        for k in range(4):
            c, d = corners[k], corners[(k + 1) % 4]
            m.beam(p + (c if i % 2 else d), q + (d if i % 2 else c), thick * 0.55, mat)


def start_gate():
    """A low timber gate with a snow roof. The clear width is 30 m and the clear height is 5.5 m."""
    m = Model("start_gate")
    for side in (-1, 1):
        y = side * 16.0
        for x in (-1.0, 1.0):
            m.beam((x * 1.25, y, -3.0), (x * 0.75, y, 7.0), 0.5, "Bark")
        m.beam((-1.2, y, 0.8), (0.9, y, 5.2), 0.24, "Bark")
        m.beam((1.2, y, 0.8), (-0.9, y, 5.2), 0.24, "Bark")
        m.box((0, y, 6.1), (2.3, 0.7, 0.35), "Dark")
        m.beam((0, y * 0.985, 3.6), (0, side * 12.6, 6.7), 0.32, "Bark")
        for i in range(3):
            m.stack([(-1.5, 1.9 - i * 0.2, 1.5), (0.25 + 0.1 * i, 1.35 - i * 0.2, 1.05), (0.65, 0.6, 0.5)], "Snow", n=9, at=Matrix.Translation((-0.4 + i * 0.5, y + 0.3 * i, -0.09 * i)))
    for x in (-0.75, 0.75):
        m.beam((x, -18.0, 6.9), (x, 18.0, 6.9), 0.45, "Bark", height=0.6)
    m.box((-1.05, 0, 7.0), (0.16, 25.0, 1.9), "Navy", bevel=0.05)
    m.box((-1.05, 0, 6.12), (0.24, 25.2, 0.16), "Orange")
    words(m, "CORNICE RUSH", (0, 7.05), 1.35, "Cream", -1.13, deep=0.10)
    for y in (-17.5, -8.8, 0, 8.8, 17.5):
        for x in (-0.75, 0.75):
            m.beam((x, y, 7.1), (x * 0.4, y, 9.6), 0.3, "Bark")
    # Roof planes with thick snow that hangs over the edge like a cornice.
    for side in (-1, 1):
        m.rings([[(side * 0.0, y, 9.9), (side * 2.5, y, 8.65), (side * 2.5, y, 8.45), (0, y, 9.7)][::side] for y in (-18.6, 18.6)][::1], "Bark")
    rng = random.Random(5)
    rings = []
    for i in range(25):
        y = lerp(-18.9, 18.9, i / 24)
        k = 0.45 if i in (0, 24) else rng.uniform(0.85, 1.2)
        hang = rng.uniform(0.0, 0.25)
        rings.append([(-2.75, y, 8.62 - hang), (-2.85, y, 8.62 + 0.35 * k), (-1.4, y, 9.35 + 0.50 * k), (0, y, 9.95 + 0.55 * k),
                      (1.4, y, 9.35 + 0.50 * k), (2.75, y, 8.75 + 0.35 * k), (2.6, y, 8.58), (0, y, 9.85)])
    m.rings([ring[::-1] for ring in rings], "Snow")
    return m


def finish_arch():
    """64 m wide, as before. Two lattice towers, a beam with our title, and a check band on both sides."""
    m = Model("finish_arch")
    for side in (-1, 1):
        y = side * 32.0
        truss(m, (0, y, -3.0), (0, y, 17.6), 2.2, "Steel", 9)
        m.box((0, y, 18.0), (2.9, 2.9, 0.8), "Navy", bevel=0.12)
        m.stack([(18.3, 1.35, 1.35), (18.7, 1.25, 1.25), (19.0, 0.6, 0.6)], "Snow", n=10, at=Matrix.Translation((0, y, 0)))
        m.box((0, y, 0.3), (3.4, 3.4, 3.4), "Navy", bevel=0.25)
        m.box((0, y, 2.1), (3.5, 3.5, 0.3), "Orange")
        m.stack([(-1.5, 3.4, 3.2), (0.3, 2.9, 2.8), (0.75, 1.9, 1.9)], "Snow", n=10, at=Matrix.Translation((0, y, 0)))
        # A long banner on each tower.
        m.box((-1.35, y, 8.6), (0.12, 1.9, 9.6), "Orange")
        for i in range(5):
            z = 5.2 + i * 1.7
            for s in (-1, 1):
                a, b = Vector((-1.42, y + s * 0.75, z)), Vector((-1.42, y, z + 0.7))
                ring = [a, b, b + Vector((0, 0, 0.5)), a + Vector((0, 0, 0.5))]
                if s < 0:
                    ring.reverse()
                m.rings([[p + Vector((0.03, 0, 0)) for p in ring], [p - Vector((0.03, 0, 0)) for p in ring]], "Cream")
    for i in range(2):
        truss(m, (0, -31.0, 12.1 + i * 4.4), (0, 31.0, 12.1 + i * 4.4), 1.5, "Steel", 26, thick=0.13)
    m.box((0, 0, 14.3), (1.8, 52.0, 3.7), "Navy", bevel=0.1)
    words(m, "CORNICE RUSH", (0, 14.6), 2.75, "Cream", -0.9, deep=0.16)
    count = 52
    for i in range(count):
        for row in range(2):
            y = lerp(-26, 26, (i + 0.5) / count)
            for x in (-0.93, 0.93):
                if x > 0 or row < 1:
                    m.box((x, y, 12.75 + row * 0.5), (0.06, 52 / count, 0.5), "Cream" if (i + row) % 2 else "Dark")
    rng = random.Random(8)
    rings = []
    for i in range(33):
        y = lerp(-31.0, 31.0, i / 32)
        k = 0.25 if i in (0, 32) else rng.uniform(0.75, 1.2)
        rings.append([(0.85, y, 17.20), (0.95, y, 17.3 + 0.3 * k), (0.4, y, 17.3 + 0.75 * k), (-0.4, y, 17.3 + 0.75 * k), (-1.0, y, 17.3 + 0.3 * k), (-0.95, y, 17.05 - 0.15 * k)])
    m.rings(rings, "Snow")
    return m


# ---------------------------------------------------------------- Board and rider

BOARD_HALF = 0.80
STANCE, DUCK, ANKLE_Y, ANKLE_Z = 0.25, 15.0, -0.055, 0.150  # The same values are in RiderPose.h.


def board_width(x):
    t = abs(x) / BOARD_HALF
    if t < 0.72:
        return lerp(0.122, 0.146, (t / 0.72) ** 2)
    k = (t - 0.72) / 0.28
    return 0.146 * math.sqrt(max(0.0, 1 - k ** 2.4))


def board_rise(x):
    k = max(0.0, abs(x) - 0.55) / (BOARD_HALF - 0.55)
    return 0.105 * k * k


def snowboard():
    """Bottom of the board at 0, nose toward +X, toes toward +Y."""
    m = Model("board", sharp=45)
    xs = [-0.80, -0.785, -0.755, -0.71, -0.65, -0.575, -0.50, -0.40, -0.29, -0.16, -0.05, 0.05, 0.16, 0.29, 0.40, 0.50, 0.575, 0.65, 0.71, 0.755, 0.785, 0.80]
    across = [-1.0, -0.6, -0.2, 0.2, 0.6, 1.0]
    thick = 0.020
    points = []
    k = len(across)
    for x in xs:
        w = max(board_width(x), 0.028)
        z = board_rise(x)
        # Across the tip the end is round, so move the middle points out.
        points += [(x, a * w, z) for a in across]
        points += [(x, a * (w - 0.004), z + thick) for a in across]
    faces, mats = [], []
    for i in range(len(xs) - 1):
        a, b = i * 2 * k, (i + 1) * 2 * k
        x = (xs[i] + xs[i + 1]) / 2
        for j in range(k - 1):
            y = (across[j] + across[j + 1]) / 2
            faces.append((a + j, a + j + 1, b + j + 1, b + j))  # Base.
            mats.append("Accent" if (abs(x) < 0.45) == (j in (1, 2, 3)) else "Navy")
            faces.append((a + k + j, b + k + j, b + k + j + 1, a + k + j + 1))  # Top.
            top = "Panel"
            if x > 0.52:
                top = "Accent"
            elif x < -0.60:
                top = "Navy"
            elif j == 2 or 0.40 < x < 0.52:
                top = "Cream"
            mats.append(top)
        faces += [(a, b, b + k, a + k), (a + k - 1, a + 2 * k - 1, b + 2 * k - 1, b + k - 1)]
        mats += ["Dark", "Dark"]
    last = (len(xs) - 1) * 2 * k
    faces += [tuple(range(k)) [::-1] + tuple(range(k, 2 * k)), tuple(last + j for j in range(k)) + tuple(last + j for j in range(2 * k - 1, k - 1, -1))]
    mats += ["Dark", "Dark"]
    m.add(points, faces, mats)

    for side in (-1, 1):
        # A binding: X toward the toes, centre on the board.
        at = Matrix.Translation((side * STANCE, 0, thick)) @ turn("Z", 90 - side * DUCK)
        m.box((0, 0, 0.013), (0.25, 0.115, 0.026), "Dark", at=at, bevel=0.008)
        m.stack([(0.026, 0.05, 0.05), (0.031, 0.045, 0.045)], "Steel", n=10, at=at)
        for s in (-1, 1):  # Side rails.
            m.box((-0.03, s * 0.064, 0.035), (0.19, 0.012, 0.055), "Dark", at=at, bevel=0.004)
        # The high back leans a little toward the toes.
        back = at @ Matrix.Translation((-0.125, 0, 0.03)) @ turn("Y", 8)
        rings = []
        for z, w, d in ((0.0, 0.060, 0.030), (0.08, 0.062, 0.034), (0.18, 0.056, 0.030), (0.245, 0.034, 0.018)):
            rings.append([(-0.012 + 0.0, -w, z), (0.010, -w * 0.96, z), (-0.008 - d * 0.35, -w * 0.35, z), (-0.008 - d * 0.35, w * 0.35, z), (0.010, w * 0.96, z),
                          (-0.012, w, z), (-0.028 - d * 0.35, w * 0.4, z), (-0.028 - d * 0.35, -w * 0.4, z)])
        m.rings([r[::-1] for r in rings][::1], "Dark", at=back)
        # Straps over the ankle and the toes.
        for x, high, wide in ((0.035, 0.125, 0.045), (0.125, 0.098, 0.034)):
            half = 0.062
            arc = [(-half - 0.006, 0.045), (-half - 0.002, high * 0.72), (-half * 0.55, high + 0.002), (half * 0.55, high + 0.002), (half + 0.002, high * 0.72), (half + 0.006, 0.045)]
            rings = []
            for y, z in arc:
                n = Vector((y, z - 0.05)).normalized() * 0.012
                rings.append([(x - wide / 2, y, z), (x + wide / 2, y, z), (x + wide / 2, y + n.x, z + n.y), (x - wide / 2, y + n.x, z + n.y)])
            m.rings([r[::-1] for r in rings], ["Dark", "Accent", "Dark", "Dark", "Dark"], at=at)
    return m


def boot():
    """Pivot at the ankle. The sole is 0.10 m below. Toes toward +X."""
    m = Model("rider_boot", sharp=50)
    def foot(z, back, front, half, power=2.6):
        ring = []
        for i in range(24):
            a = 2 * math.pi * i / 24
            c, s = math.cos(a), math.sin(a)
            wide = half * (1.0 if c > -0.2 else 0.88)
            ring.append((lerp(back, front, 0.5) + (front - back) / 2 * math.copysign(abs(c) ** (2 / power), c), wide * math.copysign(abs(s) ** (2 / power), s), z))
        return ring
    m.rings([foot(-0.100, -0.092, 0.190, 0.048), foot(-0.092, -0.098, 0.198, 0.054), foot(-0.070, -0.098, 0.200, 0.055)], "Sole")
    m.rings([foot(-0.072, -0.094, 0.194, 0.051), foot(-0.045, -0.094, 0.192, 0.052), foot(-0.018, -0.092, 0.165, 0.050), foot(0.008, -0.088, 0.105, 0.050), foot(0.040, -0.082, 0.078, 0.052, 2.2),
             foot(0.10, -0.076, 0.074, 0.056, 2.1), foot(0.15, -0.076, 0.078, 0.060, 2.0), foot(0.155, -0.060, 0.062, 0.046, 2.0)], ["Boot", "Boot", "Boot", "Boot", "Boot", "Boot", "Boot"])
    for z, x in ((-0.002, 0.118), (0.022, 0.092), (0.055, 0.080), (0.090, 0.078)):
        m.box((x, 0, z), (0.018, 0.055, 0.010), "Sole", at=None)
    return m


def fabric(m, levels, mats, folds, n=24, rows=3, power=2.2, seed=1, slant=0.5):
    """Cloth around Z: a smooth curve through the levels with real folds. Folds: (z, depth in metres) points.
    The UVs go around and along, 1 unit = 0.4 m, so that the cloth texture has no seams."""
    levels = [(tuple(level) + (0.0, 0.0))[:5] for level in levels]
    if not isinstance(mats, (list, tuple)):
        mats = [mats] * (len(levels) - 1)
    curve, slots = [], []
    for i in range(len(levels) - 1):
        a, b, c, d = levels[max(0, i - 1)], levels[i], levels[i + 1], levels[min(len(levels) - 1, i + 2)]
        long = abs(c[0] - b[0]) > 0.022
        steps = rows if long else 1
        for k in range(steps):
            t = k / steps
            if long:
                # Catmull-Rom, but the tight ends do not pull the curve.
                curve.append([0.5 * (2 * q + (u - p) * t + (2 * p - 5 * q + 4 * u - v) * t * t + (3 * q - p - 3 * u + v) * t ** 3) if abs(a[0] - b[0]) > 0.022 and abs(c[0] - d[0]) > 0.022
                              else lerp(q, u, t) + 0.25 * t * (1 - t) * abs(u - q) * (1 if j in (1, 2) else 0) for j, (p, q, u, v) in enumerate(zip(a, b, c, d))])
            else:
                curve.append(list(b))
            slots.append(mats[i])
    curve.append(list(levels[-1]))

    def depth(z):
        best = 0.0
        pairs = sorted(folds)
        for (z0, d0), (z1, d1) in zip(pairs, pairs[1:]):
            if z0 <= z <= z1:
                best = lerp(d0, d1, (z - z0) / (z1 - z0))
        return best

    shift = Vector((seed * 7.3, seed * 3.1, seed * 5.7))
    points, shades, uvs = [], [], []
    for z, rx, ry, cx, cy in curve:
        deep = depth(z)
        for i in range(n):
            a = 2 * math.pi * i / n
            c, d = math.cos(a), math.sin(a)
            # Long folds that go around the limb at an angle. Thick tops and narrow valleys.
            spot = Vector((c * 0.9, d * 0.9, z * 15 + slant * 1.6 * math.sin(a + seed))) + shift
            fold = 1 - min(1, abs(noise.noise(spot)) * 3.2)
            fold = 0.75 * (0.45 - fold ** 1.5) + 0.35 * noise.noise(spot * 2.1)
            grow = deep * fold * 1.6
            points.append((cx + (rx + grow) * math.copysign(abs(c) ** (2 / power), c), cy + (ry + grow) * math.copysign(abs(d) ** (2 / power), d), z))
            shades.append(1.0 - min(0.38, max(0.0, -fold) * 0.75 * min(1, deep / 0.006)))
    around = max(1, round(2 * math.pi * max(level[1] for level in levels) / 0.4 * 2)) / 2
    faces, kinds = [], []
    count = len(curve)
    for k in range(count - 1):
        for i in range(n):
            j = (i + 1) % n
            face = (k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i)
            m.uvs[len(m.faces) + len(faces)] = [(u / n * around, curve[row][0] / 0.4) for u, row in ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1))]
            faces.append(face)
            kinds.append(slots[k])
    faces += [tuple(reversed(range(n))), tuple((count - 1) * n + i for i in range(n))]
    kinds += [slots[0], slots[-1]]
    m.add(points, faces, kinds, shades)


def limb(name, levels, mat, folds, n=24, power=2.2, extra=None, seed=1):
    m = Model(name, sharp=100)
    fabric(m, levels, mat, folds, n=n, power=power, seed=seed)
    if extra:
        extra(m)
    return m


def pelvis():
    """Pivot in the middle between the hip joints."""
    m = Model("rider_pelvis", sharp=100)
    fabric(m, [(-0.135, 0.055, 0.075), (-0.115, 0.095, 0.135), (-0.05, 0.128, 0.182), (0.02, 0.118, 0.172), (0.07, 0.095, 0.145), (0.11, 0.070, 0.115)],
            "Trousers", [(-0.14, 0.002), (-0.05, 0.010), (0.06, 0.006), (0.11, 0.0)], n=28, power=2.4, seed=4)
    return m


def torso():
    """Pivot at the waist. The neck is at 0.47 and the shoulder joints are at 0.39, 0.19 to each side."""
    m = Model("rider_torso", sharp=75)
    fabric(m, [(-0.125, 0.132, 0.180), (-0.14, 0.152, 0.202), (-0.105, 0.155, 0.205), (-0.04, 0.143, 0.190), (0.05, 0.130, 0.176, 0.004), (0.16, 0.138, 0.190, 0.008), (0.245, 0.141, 0.202, 0.006), (0.27, 0.142, 0.205, 0.006),
             (0.345, 0.132, 0.212, 0.0), (0.405, 0.108, 0.185, -0.004), (0.445, 0.085, 0.125, -0.004), (0.475, 0.070, 0.082, 0.0), (0.525, 0.066, 0.074, 0.008), (0.53, 0.05, 0.055, 0.008)],
            ["Panel", "Panel", "Jacket", "Jacket", "Jacket", "Jacket", "Accent", "Panel", "Panel", "Panel", "Panel", "Panel", "Panel"],
           [(-0.14, 0.002), (-0.09, 0.009), (0.05, 0.011), (0.20, 0.006), (0.34, 0.005), (0.41, 0.002), (0.45, 0.0)], n=36, power=2.3, seed=2, slant=0.9)
    # Front zip, chest pocket and side pockets.
    m.rings([[(x + 0.010, 0.010, z), (x + 0.010, -0.010, z), (x - 0.03, -0.010, z), (x - 0.03, 0.010, z)][::-1] for z, x in ((-0.125, 0.156), (-0.04, 0.146), (0.05, 0.136), (0.16, 0.146), (0.27, 0.148), (0.345, 0.132), (0.45, 0.083))], "Dark")
    m.box((0.137, -0.092, 0.225), (0.022, 0.085, 0.018), "Accent", at=None, bevel=0.005)
    for s in (-1, 1):
        m.box((0.118, s * 0.108, -0.02), (0.030, 0.012, 0.085), "Dark", at=None)
    # The hood lies on the back.
    hood = []
    for z, r, d in ((0.335, 0.055, 0.020), (0.365, 0.115, 0.055), (0.415, 0.135, 0.078), (0.465, 0.130, 0.080), (0.500, 0.108, 0.062), (0.492, 0.07, 0.03)):
        hood.append((z, d, r, -0.098 + (z - 0.42) * 0.25, 0))
    fabric(m, hood, "Panel", [(0.33, 0.0), (0.38, 0.008), (0.45, 0.008), (0.51, 0.0)], n=24, rows=2, power=2.2, seed=6)
    # A small patch and a hem cord on the back. The camera sees the back most of the time.
    m.box((-0.146, 0.0, 0.215), (0.012, 0.085, 0.030), "Accent", bevel=0.004)
    return m


def upper_arm():
    return limb("rider_upper_arm", [(0.072, 0.030, 0.030), (0.055, 0.060, 0.058), (0.02, 0.078, 0.074), (-0.04, 0.078, 0.072), (-0.12, 0.069, 0.064), (-0.20, 0.063, 0.059), (-0.27, 0.061, 0.057), (-0.315, 0.045, 0.042), (-0.33, 0.02, 0.02)][::-1],
                ["Jacket"] * 6 + ["Panel"] * 2, [(-0.33, 0.0), (-0.27, 0.009), (-0.14, 0.006), (-0.03, 0.007), (0.05, 0.002), (0.08, 0.0)], seed=3)


def lower_arm():
    return limb("rider_lower_arm", [(0.055, 0.025, 0.025), (0.038, 0.050, 0.047), (0.0, 0.062, 0.058), (-0.06, 0.060, 0.056), (-0.15, 0.053, 0.049), (-0.215, 0.050, 0.047), (-0.232, 0.044, 0.041), (-0.236, 0.034, 0.032)][::-1],
                ["Panel", "Panel"] + ["Jacket"] * 5, [(-0.24, 0.0), (-0.21, 0.003), (-0.17, 0.007), (-0.06, 0.007), (0.0, 0.010), (0.045, 0.002), (0.06, 0.0)], seed=5)


def hand(side):
    """Pivot at the wrist, fingers toward -Z, thumb toward +X. Side 1 = right: the palm looks toward -Y."""
    m = Model("rider_hand_r" if side > 0 else "rider_hand_l", sharp=60)
    p = -side
    m.stack([(0.066, 0.050, 0.047), (0.060, 0.063, 0.060), (0.005, 0.054, 0.049), (-0.008, 0.036, 0.030)][::-1], "Glove", n=18)
    m.stack([(0.0, 0.034, 0.026), (-0.03, 0.044, 0.029), (-0.075, 0.049, 0.027, 0.0, p * 0.004), (-0.10, 0.046, 0.026, 0.0, p * 0.012), (-0.135, 0.042, 0.023, 0.0, p * 0.028), (-0.165, 0.034, 0.018, 0.0, p * 0.048), (-0.178, 0.018, 0.010, 0.0, p * 0.056)][::-1],
            ["Glove", "Glove", "Glove", "Accent", "Glove", "Glove"][::1], n=18, power=2.7)
    thumb = Matrix.Translation((0.036, p * 0.006, -0.035)) @ turn("Y", -34)
    m.stack([(0.01, 0.014, 0.014), (-0.03, 0.019, 0.018), (-0.065, 0.017, 0.016), (-0.082, 0.008, 0.008)][::-1], "Glove", n=12, at=thumb)
    return m


def upper_leg():
    return limb("rider_upper_leg", [(0.075, 0.045, 0.045), (0.055, 0.080, 0.080), (0.0, 0.101, 0.097), (-0.08, 0.101, 0.094), (-0.20, 0.091, 0.084), (-0.32, 0.080, 0.075), (-0.40, 0.077, 0.073), (-0.455, 0.058, 0.056), (-0.478, 0.026, 0.026)][::-1],
                "Trousers", [(-0.48, 0.0), (-0.41, 0.010), (-0.32, 0.009), (-0.18, 0.006), (-0.02, 0.012), (0.05, 0.004), (0.08, 0.0)], n=26, seed=7)


def lower_leg():
    def pads(m):
        # A darker patch on the knee.
        m.stack([(-0.095, 0.012, 0.030, 0.062), (-0.075, 0.022, 0.044, 0.060), (0.0, 0.026, 0.050, 0.060), (0.040, 0.018, 0.038, 0.053), (0.052, 0.008, 0.02, 0.046)], "Panel", n=12)
    # The trouser leg is wide at the bottom and covers the top of the boot.
    return limb("rider_lower_leg", [(0.062, 0.028, 0.028), (0.045, 0.060, 0.057), (0.0, 0.078, 0.073), (-0.08, 0.077, 0.072), (-0.18, 0.079, 0.074, -0.006), (-0.28, 0.088, 0.082, -0.003), (-0.355, 0.094, 0.087), (-0.36, 0.080, 0.074)][::-1],
                "Trousers", [(-0.36, 0.0), (-0.34, 0.006), (-0.28, 0.014), (-0.18, 0.009), (-0.05, 0.008), (0.03, 0.004), (0.06, 0.0)], n=26, extra=pads, seed=9)


def head():
    """Pivot at the bottom of the neck. Face toward +X. Helmet, goggles and a warm tube over the face: no skin shows."""
    m = Model("rider_head", sharp=50)
    c = Vector((0.018, 0, 0.165))
    m.stack([(-0.03, 0.050, 0.050, -0.005), (0.0, 0.066, 0.066, 0.0), (0.045, 0.070, 0.066, 0.006), (0.075, 0.086, 0.070, 0.020), (0.11, 0.094, 0.074, 0.024), (0.15, 0.097, 0.078, 0.022), (0.20, 0.095, 0.080, 0.018), (0.24, 0.07, 0.06, 0.015)],
            ["Tube", "Tube", "Tube", "Tube", "Tube", "Tube", "Tube"], n=16)
    # Helmet shell: the lower edge is high at the face and low at the ears and the neck.
    n, rows = 36, 11
    rx, ry, rz = 0.128, 0.108, 0.128
    def shell(a, t, grow):
        face = max(0.0, math.cos(a)) ** 0.7
        side = math.sin(a) ** 2
        low = lerp(lerp(math.radians(-24), math.radians(-34), side), math.radians(26), face)
        e = lerp(math.pi / 2, low, t)
        ce = math.cos(e)
        return c + Vector((-0.012 + (rx + grow) * ce * math.cos(a), (ry + grow) * ce * math.sin(a), 0.012 + (rz + grow) * math.sin(e)))
    rings = []
    for r in range(rows):
        t = 0.10 + 0.90 * r / (rows - 1)
        rings.append([shell(2 * math.pi * i / n, t, 0.0) for i in range(n)])
    rings.append([shell(2 * math.pi * i / n, 1.03, -0.022) for i in range(n)])
    rings = rings[::-1]
    points = [p for ring in rings for p in ring] + [shell(0, 0, 0)]
    faces, mats = [], []
    for r in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            faces.append((r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i))
            mats.append("Dark" if r <= 1 else "Helmet")
    top = (len(rings) - 1) * n
    for i in range(n):
        faces.append((top + i, top + (i + 1) % n, len(points) - 1))
        mats.append("Helmet")
    m.add(points, faces, mats)
    # A crest line from front to back: part of our rider's look.
    rings = []
    for i in range(11):
        e = math.radians(lerp(40, 178, i / 10))
        w = 0.021 * (0.55 if i in (0, 10) else 1)
        p = [c + Vector((-0.012 + (rx + g) * math.cos(e), y, 0.012 + (rz + g) * math.sin(e))) for g, y in ((-0.02, -w), (0.004, -w), (0.008, 0), (0.004, w), (-0.02, w))]
        rings.append(p)
    m.rings(rings, "Accent")
    # Goggles: strap, frame and lens.
    def band(a0, a1, z0, z1, r0, r1, mat, steps, soft=0.0):
        rings = []
        for i in range(steps + 1):
            t = i / steps
            a = math.radians(lerp(a0, a1, t))
            edge = 1 - soft * (1 - math.sin(math.pi * lerp(0.12, 0.88, t))) * 1.4
            mid, half = (z0 + z1) / 2, (z1 - z0) / 2 * edge
            ring = []
            for z, r in ((mid - half, r0), (mid - half, r1 - 0.006), (mid - half * 0.55, r1), (mid + half * 0.55, r1), (mid + half, r1 - 0.006), (mid + half, r0)):
                # The nose bridge makes a small gap in the lower edge.
                if soft and z < mid and abs(t - 0.5) < 0.09:
                    z += half * 0.45
                ring.append(c + Vector((-0.004 + (r + 0.014) * math.cos(a), r * 0.90 * math.sin(a), z)))
            rings.append(ring)
        m.rings([ring for ring in rings], mat)
    band(-66, 66, -0.040, 0.054, 0.070, 0.124, "Dark", 12, soft=0.35)
    band(-56, 56, -0.029, 0.043, 0.10, 0.131, "Lens", 12, soft=0.35)
    band(58, 302, -0.004, 0.030, 0.095, 0.1225, "Accent", 16)
    return m


def all_models():
    return [
        snowboard(), pelvis(), torso(), head(), upper_arm(), lower_arm(), hand(-1), hand(1), upper_leg(), lower_leg(), boot(),
        *trees(),
        # Different kinds: one tall broken tower, two that lean apart, and a low wide group.
        spire("ice_a", 4, [((0, 0, 0), 9.4, 1.05, (0.6, 0.2, 0), 0.72), ((-0.70, 0.45, 0), 5.4, 0.62, (-0.5, 0.5, 0)), ((0.55, -0.60, 0), 4.4, 0.55, (0.8, -0.5, 0), 0.62), ((0.75, 0.55, 0), 2.3, 0.36, (0.7, 0.4, 0))]),
        spire("ice_b", 9, [((0.35, 0.1, 0), 7.4, 0.85, (1.3, 0.2, 0)), ((-0.45, -0.15, 0), 6.6, 0.95, (-1.1, -0.3, 0), 0.60), ((0.05, 0.8, 0), 2.6, 0.45, (0.1, 0.9, 0), 0.8), ((-0.1, -0.85, 0), 3.7, 0.40, (0.1, -1.0, 0))]),
        spire("ice_c", 15, [((-0.1, 0, 0), 5.6, 1.15, (0.3, -0.4, 0), 0.66), ((0.85, 0.35, 0), 4.1, 0.50, (0.9, 0.4, 0)), ((-0.8, 0.45, 0), 3.4, 0.62, (-0.9, 0.5, 0), 0.7), ((-0.35, -0.85, 0), 2.4, 0.36, (-0.5, -0.9, 0))], base=1.5),
        rock("rock_a", 5, [((0, 0, 0.75), (1.55, 1.25, 1.75))], 1500),
        rock("rock_b", 14, [((-0.25, 0, 0.55), (1.35, 1.2, 1.25)), ((0.85, 0.35, 0.2), (0.85, 0.9, 0.85))], 900),
        rock("rock_c", 31, [((0, 0.1, 1.0), (1.05, 0.95, 2.3)), ((-0.6, -0.55, 0.25), (0.9, 0.8, 1.0))], 900),
        rail_bar(), rail_post(), marker_edge(), marker_ramp(), start_gate(), finish_arch(),
    ]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(OUT, exist_ok=True)
    for old in os.listdir(OUT):
        if old.endswith(".glb"):
            os.remove(os.path.join(OUT, old))
    info = {"units": "Unreal axes, centimetres", "materials": {}, "models": {}}
    total = 0
    for model in all_models():
        obj = model.finish()
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        path = os.path.join(OUT, model.name + ".glb")
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=False,
                                  export_normals=True, export_texcoords=True, export_materials="EXPORT", export_vertex_color="ACTIVE",
                                  export_animations=False, export_skins=False, export_morph=False, export_cameras=False, export_lights=False)
        points = [(v.co.x * 100, -v.co.y * 100, v.co.z * 100) for v in obj.data.vertices]
        slots = [s.name for s in obj.data.materials]
        info["models"][model.name] = {
            "min": [round(min(p[i] for p in points), 2) for i in range(3)],
            "max": [round(max(p[i] for p in points), 2) for i in range(3)],
            "triangles": len(obj.data.polygons), "slots": slots}
        size = os.path.getsize(path)
        total += size
        print(f"{model.name:18} {len(obj.data.polygons):6} triangles {size / 1024:7.0f} KB  {', '.join(slots)}")
    for name in COLORS:
        if any(name in entry["slots"] for entry in info["models"].values()):
            r, g, b, rough = COLORS[name]
            info["materials"][name] = {"color": [r, g, b], "roughness": rough}
    with open(os.path.join(OUT, "models.json"), "w", encoding="utf-8") as file:
        json.dump(info, file, indent=1)
        file.write("\n")
    print(f"{len(info['models'])} models, {total / 1024:.0f} KB")


if __name__ == "__main__":
    main()
    sys.stdout.flush()
