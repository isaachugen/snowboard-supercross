"""Makes the skinned rider: one mesh with bones for the body, the jacket hem, the hood, the hair and the scarf.

    python Art/make_rider.py [WORK_FOLDER]        (Python with the "bpy" module, and a C++ compiler)

Output in Art/rider: rider.glb, rider_lod1.glb, rider.json and the textures (JPG). Our own design, no outside files.
Then look at it with Art/render_rider.py. On the Mac, Scripts/import_rider.py imports it.

How it works:
1. rider_tool.cpp gives the bind pose from RiderPose.h and ClothWind.h.
2. The jacket and trousers are sewn from grids, as from a pattern. A cloth solver lets them hang on a simple body,
   first with few points and then with many. So the folds come from weight and extra length, not from noise.
3. The game mesh takes each fourth point. The other points become the normal map.
4. The pattern of each garment is also its UV map, so seams, pockets and prints are painted in metres.

Axes are those of RiderPose.h: X = nose of the board, Y = right (chest side), Z = up, metres.
"""
import json
import math
import os
import subprocess
import sys
import tempfile

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "rider")
SHEET = 2.0        # Metres of cloth on one side of the texture.
PIXELS = 2048
STEP = 0.038       # Grid of the far model. The near model has half of it.
rng = np.random.default_rng(7)


# ---------------------------------------------------------------- Bind pose

def turn(q, v):
    """Rotates vectors with a quaternion (x, y, z, w), as FQuat does."""
    v = np.asarray(v, float)
    u, w = np.asarray(q[:3]), q[3]
    t = 2 * np.cross(u, v)
    return v + w * t + np.cross(u, t)


def between(a, b, t):
    a, b = np.asarray(a), np.asarray(b)
    q = a * (1 - t) + b * (t if a @ b >= 0 else -t)
    return q / np.linalg.norm(q)


PARTS = ["Board", "Pelvis", "Torso", "Head", "UpperArmL", "UpperArmR", "LowerArmL", "LowerArmR", "HandL", "HandR",
         "UpperLegL", "UpperLegR", "LowerLegL", "LowerLegR", "BootL", "BootR"]
Part, Bones = {}, []


def read_bones(tool):
    for line in subprocess.run([tool, "bones"], check=True, capture_output=True, text=True).stdout.splitlines():
        words = line.split()
        if words[0] == "part":
            n = [float(w) for w in words[2:]]
            Part[PARTS[int(words[1])]] = (np.array(n[:3]), np.array(n[3:]))
        else:
            n = [float(w) for w in words[1:]]
            Bones.append((words[0], np.array(n[:3]), np.array(n[3:])))


def place(part, v):
    pos, rot = Part[part]
    return pos + turn(rot, v)


# ---------------------------------------------------------------- Meshes

def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def curve(knots, t):
    """Smooth values between knots. The first column of the knots is the position. Monotone (no swing past a knot)."""
    k = np.asarray(knots, float)
    x, y = k[:, 0], k[:, 1:]
    t = np.clip(np.atleast_1d(np.asarray(t, float)), x[0], x[-1])
    h = np.diff(x)[:, None]
    d = np.diff(y, axis=0) / h
    m = np.zeros_like(y)
    if len(x) > 2:
        same = d[:-1] * d[1:] > 0
        m[1:-1] = np.where(same, 2 * d[:-1] * d[1:] / np.where(same, d[:-1] + d[1:], 1), 0)
    m[0], m[-1] = d[0], d[-1]
    i = np.clip(np.searchsorted(x, t, "right") - 1, 0, len(x) - 2)
    s = ((t - x[i]) / (x[i + 1] - x[i]))[:, None]
    hi = h[i]
    return ((2 * s ** 3 - 3 * s ** 2 + 1) * y[i] + (s ** 3 - 2 * s ** 2 + s) * hi * m[i]
            + (-2 * s ** 3 + 3 * s ** 2) * y[i + 1] + (s ** 3 - s ** 2) * hi * m[i + 1])


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def normals(p, q):
    """Smooth normals. Faces are counter-clockwise from outside."""
    n = np.zeros_like(p)
    f = np.cross(p[q[:, 2]] - p[q[:, 0]], p[q[:, 3]] - p[q[:, 1]])
    for k in range(4):
        np.add.at(n, q[:, k], f)
    return unit(n)


class Cloth:
    """Quads with a pattern: length of each side in the flat cloth, and UV in metres for each corner."""

    def __init__(self):
        self.p, self.q, self.rest, self.uv, self.panel = [], [], [], [], []
        self.data = {}

    def freeze(self):
        # The patterns give: upper, lower, lower next, upper next. Turned here so that the face looks outward.
        self.p = np.array(self.p, float)
        self.q = np.array(self.q, int)[:, [3, 2, 1, 0]]
        self.rest = np.array(self.rest, float)[:, [2, 1, 0, 3]]
        self.uv = np.array(self.uv, float)[:, [3, 2, 1, 0]]
        self.panel = np.array(self.panel, int)

    def finer(self):
        """Divides each quad into four. The old points keep their numbers."""
        c = Cloth()
        n, m = len(self.p), len(self.q)
        a = self.q
        b = np.roll(a, -1, axis=1)
        pairs = np.sort(np.stack([a, b], -1).reshape(-1, 2), axis=1)
        edges, at = np.unique(pairs, axis=0, return_inverse=True)
        at = at.reshape(m, 4) + n
        middle = np.arange(m) + n + len(edges)

        def spread(v):
            return np.concatenate([v, (v[edges[:, 0]] + v[edges[:, 1]]) / 2, v[a].mean(1)])

        c.p = spread(self.p)
        c.data = {k: spread(v) for k, v in self.data.items()}
        r, uv = self.rest, self.uv
        q, rest, cuv = [], [], []
        for k in range(4):
            # Corner k, middle of its side, middle of the quad, middle of the side before.
            o = (k + 3) % 4
            q.append(np.stack([a[:, k], at[:, k], middle, at[:, o]], 1))
            side, across = (r[:, k] + r[:, (k + 2) % 4]) / 4, (r[:, o] + r[:, (k + 1) % 4]) / 4
            rest.append(np.stack([r[:, k] / 2, across, side, r[:, o] / 2], 1))
            here = uv[:, k]
            cuv.append(np.stack([here, (here + uv[:, (k + 1) % 4]) / 2, uv.mean(1), (here + uv[:, o]) / 2], 1))
        # All corners must start at the same corner of the pattern, so that "along" and "across" stay known.
        for k in range(4):
            q[k], rest[k], cuv[k] = (np.roll(v, k, axis=1) for v in (q[k], rest[k], cuv[k]))
        c.q, c.rest, c.uv = (np.stack(v, 1).reshape((-1,) + np.asarray(v[0]).shape[1:]) for v in (q, rest, cuv))
        c.panel = np.repeat(self.panel, 4)
        return c

    def links(self, bend):
        a = self.q
        b = np.roll(a, -1, axis=1)
        pairs = np.sort(np.stack([a, b], -1).reshape(-1, 2), axis=1)
        edges, first, at = np.unique(pairs, axis=0, return_index=True, return_inverse=True)
        length = self.rest.reshape(-1)[first]
        r = self.rest
        diagonal = np.sqrt(((r[:, 0] + r[:, 2]) / 2) ** 2 + ((r[:, 1] + r[:, 3]) / 2) ** 2)
        shear = np.concatenate([a[:, [0, 2]], a[:, [1, 3]]])
        # Bending: for a side that two quads share, join the points on both sides of it.
        at = at.reshape(-1)
        order = np.argsort(at, kind="stable")
        same = at[order][:-1] == at[order][1:]
        one, two = order[:-1][same], order[1:][same]
        skip, far = [], []
        for left in (True, False):
            for e, f in ((one, two),):
                qe, ke, qf, kf = e // 4, e % 4, f // 4, f % 4
                start = a[qe, ke] if left else a[qe, (ke + 1) % 4]
                pe = a[qe, (ke + 3) % 4] if left else a[qe, (ke + 2) % 4]
                re = r[qe, (ke + 3) % 4] if left else r[qe, (ke + 1) % 4]
                flip = a[qf, kf] == start
                pf = np.where(flip, a[qf, (kf + 3) % 4], a[qf, (kf + 2) % 4])
                rf = np.where(flip, r[qf, (kf + 3) % 4], r[qf, (kf + 1) % 4])
                skip.append(np.stack([pe, pf], 1))
                far.append(re + rf)
        skip, far = np.concatenate(skip), np.concatenate(far)
        skip, keep = np.unique(np.sort(skip, axis=1), axis=0, return_index=True)
        far = far[keep]
        good = skip[:, 0] != skip[:, 1]
        skip, far = skip[good], far[good]
        k = 1 / 360000.0
        pairs = np.concatenate([edges, shear, skip])
        rest = np.concatenate([length, diagonal, diagonal, far])
        soft = np.concatenate([np.full(len(edges), 0.02 * k), np.full(len(shear), 6 * k), np.full(len(skip), bend * k)])
        mixed = rng.permutation(len(pairs))
        return pairs[mixed], rest[mixed], soft[mixed]


def drape(tool, work, cloth, field, steps, bend, room, hold, gravity=9.8, thick=0.0, slip=0.25):
    pairs, rest, soft = cloth.links(bend)
    hold = hold | ~np.isin(np.arange(len(cloth.p)), cloth.q)   # Points without a face do not fall.
    low, cell, grid = field
    source, target = os.path.join(work, "cloth.in"), os.path.join(work, "cloth.out")
    with open(source, "wb") as f:
        np.array([len(cloth.p), len(pairs), steps], "<i4").tofile(f)
        np.array([gravity, thick, slip], "<f4").tofile(f)
        np.array(grid.shape, "<i4").tofile(f)
        np.array([*low, cell], "<f4").tofile(f)
        for v, kind in ((grid, "<f4"), (cloth.p, "<f4"), (np.where(hold, 0, 1), "<f4"), (room, "<f4"), (pairs, "<i4"), (rest, "<f4"), (soft, "<f4")):
            np.ascontiguousarray(v).astype(kind).tofile(f)
    subprocess.run([tool, "drape", source, target], check=True)
    cloth.p = np.fromfile(target, "<f4").reshape(-1, 3).astype(float)
    if not np.isfinite(cloth.p).all():
        raise RuntimeError("the cloth exploded")


# ---------------------------------------------------------------- The body below the clothes

BODY = [  # part, from, to, radius at both ends
    ("Torso", (0.0, -0.075, 0.0), (0.0, -0.085, 0.28), 0.105, 0.112), ("Torso", (0.0, 0.075, 0.0), (0.0, 0.085, 0.28), 0.105, 0.112),
    ("Torso", (-0.01, -0.150, 0.352), (-0.01, 0.150, 0.352), 0.056, 0.056), ("Torso", (-0.005, -0.06, 0.40), (-0.005, 0.06, 0.40), 0.066, 0.066),
    ("Torso", (0, 0, 0.40), (0.005, 0, 0.56), 0.062, 0.062),
    ("Pelvis", (-0.01, -0.075, 0.0), (-0.01, 0.075, 0.0), 0.112, 0.112), ("Pelvis", (0, -0.06, 0.09), (0, 0.06, 0.09), 0.102, 0.102)]
for _s in "LR":
    BODY += [("UpperArm" + _s, (0, 0, 0), (0, 0, -0.28), 0.058, 0.045), ("LowerArm" + _s, (0, 0, 0), (0, 0, -0.25), 0.045, 0.034),
             ("UpperLeg" + _s, (0, 0, 0), (0, 0, -0.40), 0.086, 0.062), ("LowerLeg" + _s, (0, 0, 0), (0, 0, -0.18), 0.062, 0.062),
             ("LowerLeg" + _s, (-0.012, 0, -0.10), (0, 0, -0.34), 0.060, 0.050)]
BOOTS = []
for _s in "LR":
    BOOTS += [("Boot" + _s, (-0.005, 0, 0.17), (0.0, 0, 0.0), 0.062, 0.055), ("Boot" + _s, (-0.045, 0, -0.045), (0.140, 0, -0.050), 0.050, 0.046)]


def body_field(capsules, grow=0.0, blend=0.035, cell=0.012):
    low, high = np.array([-0.62, -0.62, -0.02]), np.array([0.62, 0.48, 1.62])
    axes = [np.arange(a, b, cell) for a, b in zip(low, high)]
    p = np.stack(np.meshgrid(*axes, indexing="ij"), -1)
    total = None
    for part, a, b, ra, rb in capsules:
        a, b = place(part, a), place(part, b)
        line = b - a
        t = np.clip(((p - a) @ line) / (line @ line), 0, 1)
        d = np.linalg.norm(p - a - t[..., None] * line, axis=-1) - (ra + (rb - ra) * t) - grow
        if total is None:
            total = d
        else:
            h = np.clip(0.5 + 0.5 * (total - d) / blend, 0, 1)
            total = total * (1 - h) + d * h - blend * h * (1 - h)
    return low, cell, total


def push_out(p, field, room):
    """Moves points sideways until they are outside of the body."""
    low, cell, grid = field
    slope = np.stack(np.gradient(grid, cell), -1)
    p = p.copy()
    for _ in range(40):
        at = tuple(np.clip(np.round((p - low) / cell).astype(int), 0, np.array(grid.shape) - 1).T)
        way = slope[at] * (1, 1, 0)
        p += unit(way + 1e-9) * np.clip(room - grid[at], 0, 0.01)[:, None]
    return p


# ---------------------------------------------------------------- Patterns

# Texture places: panel name -> x, y, wide, high in metres of the sheet.
RECT = {
    "torso": (0.010, 0.010, 1.216, 0.850), "leg_l": (1.236, 0.010, 0.750, 0.850), "leg_r": (0.010, 0.870, 0.750, 0.850),
    "sleeve_l": (0.770, 0.870, 0.750, 0.545), "sleeve_r": (0.770, 1.425, 0.750, 0.545), "pelvis": (0.010, 1.730, 0.750, 0.120),
    "hood": (1.530, 0.870, 0.460, 0.330), "beanie": (1.530, 1.210, 0.460, 0.200), "head": (1.530, 1.420, 0.220, 0.170),
    "wrap": (1.760, 1.420, 0.230, 0.170), "scarf0": (1.530, 1.600, 0.110, 0.390), "scarf1": (1.650, 1.600, 0.110, 0.390),
    "boot": (1.770, 1.600, 0.220, 0.190), "glove": (1.770, 1.800, 0.110, 0.190), "finger": (1.890, 1.800, 0.100, 0.090),
    "strap": (0.010, 1.860, 0.750, 0.035), "frame": (0.010, 1.905, 0.360, 0.080), "lens": (0.380, 1.905, 0.160, 0.080), "dark": (1.900, 1.900, 0.080, 0.080)}
NAMES = list(RECT)


def put(panel, u, v):
    """Pattern place 0 to 1 -> metres on the sheet."""
    x, y, w, h = RECT[panel]
    return np.stack([x + w * np.asarray(u, float), y + h * np.asarray(v, float)], -1)


def ring(angle, side, front, back, power):
    """Cross-section of the body. Angle 0 = front (+X), then toward the left side (-Y)."""
    c, s = np.cos(angle), np.sin(angle)
    x = np.where(c >= 0, front, back) * np.sign(c) * np.abs(c) ** (2 / power)
    return x, -side * np.sign(s) * np.abs(s) ** (2 / power)


def middle_rot(z):
    """The jacket turns from the chest to the hips below the waist, as ClothWind does for the hem."""
    t = np.clip((0.05 - z) / 0.30, 0, 1)
    return between(Part["Torso"][1], Part["Pelvis"][1], 0.5 + 0.5 * t) if z < 0.05 else between(Part["Pelvis"][1], Part["Torso"][1], 0.5 + 0.5 * min(1, (z - 0.05) / 0.12))


JACKET = [  # Height from the waist, side, front, back, x of the middle, power.
    (-0.250, 0.228, 0.180, 0.192, -0.010, 2.2), (-0.160, 0.221, 0.164, 0.176, -0.010, 2.2), (-0.060, 0.208, 0.146, 0.156, -0.010, 2.2), (0.050, 0.196, 0.136, 0.142, -0.008, 2.2),
    (0.200, 0.202, 0.138, 0.144, 0.0, 2.3), (0.300, 0.204, 0.132, 0.140, 0.0, 2.3), (0.360, 0.190, 0.112, 0.120, -0.006, 2.2), (0.412, 0.140, 0.094, 0.104, -0.010, 2.1),
    (0.450, 0.110, 0.088, 0.096, -0.008, 2.0), (0.475, 0.088, 0.084, 0.088, 0.0, 2.0), (0.545, 0.086, 0.088, 0.084, 0.008, 2.0)]


def around(x, y):
    """Direction of a closed loop (from its area) and the angle of its first point."""
    x, y = x - x.mean(), y - y.mean()
    n = len(x)
    way = 1 if (x * np.roll(y, -1) - y * np.roll(x, -1)).sum() > 0 else -1
    turned = np.exp(1j * (np.arctan2(y, x) - way * 2 * math.pi * np.arange(n) / n))
    return way, float(np.angle((turned * np.hypot(x, y)).sum()))


def jacket_pattern():
    c = Cloth()
    cols, rows = 32, 22
    fine = np.linspace(-0.250, 0.545, 400)
    shape = curve(JACKET, fine)
    # Rows have the same distance on the cloth (measured at the side and the back).
    way = np.sqrt(np.diff(fine) ** 2 + (0.5 * np.diff(shape[:, 0]) + 0.5 * np.diff(shape[:, 2])) ** 2)
    long = np.concatenate([[0], np.cumsum(way)])
    heights = np.interp(np.linspace(long[-1], 0, rows + 1), long, fine)
    pitch = long[-1] / rows
    angles = 2 * math.pi * np.arange(cols) / cols
    at, girth, info = np.zeros((rows + 1, cols), int), [], []
    for r, z in enumerate(heights):
        side, front, back, cx, power = curve(JACKET, z)[0]
        a = 2 * math.pi * np.arange(256) / 256
        gx, gy = ring(a, side, front, back, power)
        whole = np.concatenate([[0], np.cumsum(np.hypot(np.diff(np.append(gx, gx[0])), np.diff(np.append(gy, gy[0]))))])
        girth.append(whole[-1])
        # Columns have equal cloth between them, with the first at the front zip.
        cut = np.interp(np.arange(cols) / cols * whole[-1], whole, np.append(a, 2 * math.pi))
        x, y = ring(cut, side, front, back, power)
        q = middle_rot(z)
        for i in range(cols):
            at[r, i] = len(c.p)
            c.p.append(Part["Torso"][0] + turn(q, (x[i] + cx, y[i], z)))
            info.append((0, z, i / cols, 0, r / rows))
    # Extra cloth: a loose jacket has more width than the body shape, most at the hem.
    ease = 1.07
    tall = 1.06       # And more length, so that it folds at the waist and the back.
    top = int(np.argmin(abs(heights - 0.400)))
    hole_rows, hole_cols = 6, 4
    holes = {}
    for name, centre in (("l", cols // 4), ("r", 3 * cols // 4)):
        holes[name] = (top, top + hole_rows, centre - hole_cols // 2, centre + hole_cols // 2)
    for r in range(rows):
        for i in range(cols):
            if any(a <= r < b and l <= i < h for a, b, l, h in holes.values()):
                continue
            j = (i + 1) % cols
            c.q.append((at[r, i], at[r + 1, i], at[r + 1, j], at[r, j]))
            # The rider leans forward, which pulls the back smooth. More cloth there, most at the waist, gives soft folds.
            down = [r / rows, (r + 1) / rows]
            long = [tall + 0.12 * max(0, -math.cos(2 * math.pi * k / cols)) ** 0.7 * math.exp(-(((down[0] + down[1]) / 2 - 0.62) / 0.20) ** 2) for k in (i, i + 1)]
            broad = [ease + 0.05 * math.exp(-((d - 0.52) / 0.22) ** 2) for d in down]
            c.rest.append((pitch * long[0], girth[r + 1] / cols * broad[1], pitch * long[1], girth[r] / cols * broad[0]))
            c.uv.append(put("torso", [i / cols, i / cols, (i + 1) / cols, (i + 1) / cols], [r / rows, (r + 1) / rows, (r + 1) / rows, r / rows]))
            c.panel.append(NAMES.index("torso"))
    c.collar = at[0].tolist() + at[1].tolist()
    c.hem = at[rows].tolist()

    seams = {}
    for name in "lr":
        r0, r1, l, h = holes[name]
        loop = [at[r0, i] for i in range(l, h)] + [at[r, h] for r in range(r0, r1)] + [at[r1, i] for i in range(h, l, -1)] + [at[r, l] for r in range(r1, r0, -1)]
        seams[name] = loop
        n, S = len(loop), name.upper()
        shoulder, elbow, wrist = Part["UpperArm" + S][0], Part["LowerArm" + S][0], Part["Hand" + S][0]
        length = 0.28 + 0.25
        sleeve_rows = 14
        starts = np.linspace(0.055, length - 0.005, sleeve_rows)
        # The sleeve is 4 cm longer than the arm, so that it makes folds.
        sleeve_pitch = 0.62 / sleeve_rows
        points = np.array([c.p[i] for i in loop])
        axis0 = unit(elbow - shoulder)
        u0 = unit(np.cross(axis0, [0, 1, 0]))
        v0 = np.cross(axis0, u0)
        out = points - shoulder
        way, offset = around(out @ u0, out @ v0)
        before, wide = loop, [np.linalg.norm(points - np.roll(points, -1, 0), axis=1).sum()]
        for k, t in enumerate(starts):
            r = curve([(0, 0.086), (0.10, 0.080), (0.28, 0.072), (0.42, 0.068), (0.49, 0.060), (0.53, 0.048)], t)[0, 0]
            bend = smooth((t - 0.22) / 0.12)
            axis = unit(axis0 * (1 - bend) + unit(wrist - elbow) * bend)
            centre = shoulder + axis0 * t if t < 0.28 else elbow + unit(wrist - elbow) * (t - 0.28)
            u = unit(u0 - axis * (u0 @ axis))
            v = np.cross(axis, u)
            now = []
            for i in range(n):
                g = offset + way * 2 * math.pi * i / n
                mixed = min(1, 0.45 + 0.35 * k) if k < 2 else 1
                p = centre + (u * math.cos(g) + v * math.sin(g)) * r
                if k < 2:
                    p = p * mixed + (points[i] + axis0 * t * 0.8) * (1 - mixed)
                now.append(len(c.p))
                c.p.append(p)
                info.append((1 if name == "l" else 2, 0, i / n, 0.02 + (k + 1) * sleeve_pitch, (k + 1) / sleeve_rows))
            wide.append(2 * math.pi * r * 1.03)
            for i in range(n):
                j = (i + 1) % n
                c.q.append((before[i], now[i], now[j], before[j]))
                top_side = np.linalg.norm(points[i] - points[j]) if k == 0 else wide[k] / n
                side = [max(sleeve_pitch, 1.04 * np.linalg.norm(c.p[now[e]] - c.p[before[e]])) if k < 2 else sleeve_pitch for e in (i, j)]
                c.rest.append((side[0], wide[k + 1] / n, side[1], top_side))
                c.uv.append(put("sleeve_" + name, [i / n, i / n, (i + 1) / n, (i + 1) / n], [k / sleeve_rows, (k + 1) / sleeve_rows, (k + 1) / sleeve_rows, k / sleeve_rows]))
                c.panel.append(NAMES.index("sleeve_" + name))
            before = now
        seams["cuff_" + name] = before
    c.freeze()
    c.seams = seams
    c.info = np.array(info)  # Garment (0 body, 1 left, 2 right), height, around 0 to 1, metres along the sleeve, down 0 to 1.
    c.long = pitch * rows
    return c


def trousers_pattern():
    c = Cloth()
    cols, rows = 32, 5
    shape = [(-0.105, 0.196, 0.142, 0.158, -0.012, 2.4), (-0.04, 0.194, 0.140, 0.158, -0.012, 2.4), (0.04, 0.176, 0.124, 0.136, -0.006, 2.3), (0.10, 0.158, 0.112, 0.118, 0.0, 2.2)]
    at, info = np.zeros((rows + 1, cols), int), []
    girth = []
    for r in range(rows + 1):
        z = 0.095 - 0.200 * r / rows
        side, front, back, cx, power = curve(shape, z)[0]
        a = 2 * math.pi * np.arange(cols) / cols
        x, y = ring(a, side, front, back, power)
        girth.append(np.hypot(np.diff(np.append(x, x[0])), np.diff(np.append(y, y[0]))))
        for i in range(cols):
            at[r, i] = len(c.p)
            c.p.append(place("Pelvis", (x[i] + cx, y[i], z)))
            info.append((0, -z, i / cols, 0, r / rows))
    for r in range(rows):
        for i in range(cols):
            j = (i + 1) % cols
            c.q.append((at[r, i], at[r + 1, i], at[r + 1, j], at[r, j]))
            c.rest.append((1.03 * np.linalg.norm(c.p[at[r + 1, i]] - c.p[at[r, i]]), girth[r + 1][i] * 1.03, 1.03 * np.linalg.norm(c.p[at[r + 1, j]] - c.p[at[r, j]]), girth[r][i] * 1.03))
            c.uv.append(put("pelvis", [i / cols, i / cols, (i + 1) / cols, (i + 1) / cols], [r / rows, (r + 1) / rows, (r + 1) / rows, r / rows]))
            c.panel.append(NAMES.index("pelvis"))
    c.waist = at[0].tolist()
    # The piece between the legs, from front to back.
    a, b = np.array(c.p[at[rows, 0]]), np.array(c.p[at[rows, cols // 2]])
    crotch = []
    for k in range(1, 4):
        crotch.append(len(c.p))
        c.p.append(a + (b - a) * k / 4 - turn(Part["Pelvis"][1], (0, 0, 0.010 * math.sin(math.pi * k / 4))))
        info.append((0, 0.13, 0, 0, 1))
    legs = {"l": [at[rows, i] for i in range(0, cols // 2 + 1)] + crotch[::-1], "r": [at[rows, i % cols] for i in range(cols // 2, cols + 1)] + crotch}
    ends = []
    for number, (name, loop) in enumerate(legs.items()):
        S, n, leg_rows = name.upper(), len(loop), 22
        hip, knee, ankle = Part["UpperLeg" + S][0], Part["LowerLeg" + S][0], Part["Boot" + S][0]
        axis0, axis1 = unit(knee - hip), unit(ankle - knee)
        points = np.array([c.p[i] for i in loop])
        u0 = unit(np.cross(axis0, [0, 1, 0]))
        v0 = np.cross(axis0, u0)
        out = points - (hip + axis0 * 0.10)
        way, offset = around(out @ u0, out @ v0)
        across = turn(Part["Pelvis"][1], (0, 1, 0))
        first, last = 0.185, 0.80 + 0.030   # The hem covers the top of the boot.
        pitch = 0.0365                      # 82 cm of cloth on 66 cm of leg: it stacks on the boot.
        before, wide = loop, [None]
        for k in range(leg_rows):
            t = first + (last - first) * (k / (leg_rows - 1)) ** 0.93
            r = curve([(0.1, 0.112), (0.25, 0.103), (0.40, 0.091), (0.60, 0.086), (0.76, 0.083), (0.85, 0.086)], t)[0, 0]
            bend = smooth((t - 0.32) / 0.16)
            axis = unit(axis0 * (1 - bend) + axis1 * bend)
            centre = hip + axis0 * t if t < 0.40 else knee + axis1 * (t - 0.40)
            u = unit(u0 - axis * (u0 @ axis))
            v = np.cross(axis, u)
            now = []
            for i in range(n):
                g = offset + way * 2 * math.pi * i / n
                p = centre + (u * math.cos(g) + v * math.sin(g)) * r
                if k < 4:
                    m = (0.40, 0.65, 0.85, 0.95)[k]
                    p = p * m + (points[i] + axis0 * (t - 0.12)) * (1 - m)
                side = (p - Part["Pelvis"][0]) @ across * (-1 if S == "L" else 1)
                if t < 0.45 and side < 0.018:
                    p = p + across * (-1 if S == "L" else 1) * (0.018 - side)
                now.append(len(c.p))
                c.p.append(p)
                info.append((1 + number, t, i / n, (k + 1) * pitch, (k + 1) / leg_rows))
            wide.append(2 * math.pi * r)
            for i in range(n):
                j = (i + 1) % n
                c.q.append((before[i], now[i], now[j], before[j]))
                top_side = np.linalg.norm(points[i] - points[j]) if k == 0 else wide[k] / n
                side = [max(0.02, 1.05 * np.linalg.norm(c.p[now[e]] - c.p[before[e]])) if k < 5 else pitch for e in (i, j)]
                c.rest.append((side[0], wide[k + 1] / n, side[1], top_side))
                c.uv.append(put("leg_" + name, [i / n, i / n, (i + 1) / n, (i + 1) / n], [k / leg_rows, (k + 1) / leg_rows, (k + 1) / leg_rows, k / leg_rows]))
                c.panel.append(NAMES.index("leg_" + name))
            before = now
        ends.append(before)
    c.freeze()
    c.info = np.array(info)  # Garment (0 hips, 1 left, 2 right), metres from the hip joint, around, metres of cloth, down 0 to 1.
    c.ends = ends
    return c


def hood_pattern():
    """A bag that lies on the back. Columns go around the neck, rows go down on the outside and up again on the inside."""
    c = Cloth()
    cols, rows = 14, 10
    at, info = np.zeros((rows, cols + 1), int), []
    for i in range(cols + 1):
        a = (i / cols * 2 - 1) * math.radians(128)       # 0 = back.
        back = max(0.0, math.cos(a * 0.62)) ** 2.2
        drop, thick = 0.060 + 0.180 * back, 0.022 + 0.040 * back
        base = np.array((-0.094 * math.cos(a) - 0.002, 0.100 * math.sin(a), 0.468 - 0.012 * math.cos(a)))
        out = np.array((-math.cos(a), math.sin(a) * 1.0, 0.0))
        for r in range(rows):
            g = 2 * math.pi * r / rows
            # An egg: thin at the neck and thick at the bottom.
            down = 0.5 - 0.5 * math.cos(g)
            belly = math.sin(g) * (0.45 + 0.75 * down)
            slope = 0.40 + 0.25 * abs(math.sin(a))
            p = base + out * (0.018 + slope * drop * down * (0.35 + 0.65 * abs(math.sin(a))) + thick * belly + 0.012) + np.array((0, 0, -drop * down + 0.02 * belly))
            at[r, i] = len(c.p)
            c.p.append(place("Torso", p))
            info.append((down, i / cols, r / rows, back, 0))
    for i in range(cols):
        for r in range(rows):
            s = (r + 1) % rows
            quad = (at[r, i], at[s, i], at[s, i + 1], at[r, i + 1])
            c.q.append(quad)
            p = [np.array(c.p[k]) for k in quad]
            c.rest.append([np.linalg.norm(p[k] - p[(k + 1) % 4]) * (1.10 if k % 2 == 0 else 1.06) for k in range(4)])
            c.uv.append(put("hood", [i / cols, i / cols, (i + 1) / cols, (i + 1) / cols], [r / rows, (r + 1) / rows, (r + 1) / rows, r / rows]))
            c.panel.append(NAMES.index("hood"))
    c.freeze()
    c.info = np.array(info)
    c.neck = at[0].tolist() + at[1].tolist() + at[rows - 1].tolist()
    c.ends = at[:, 0].tolist() + at[:, -1].tolist()
    return c


# ---------------------------------------------------------------- Bone weights

INDEX = {}


def levels(t, table):
    """Table: (position, {bone: weight}). Mixes the two rows next to t."""
    if t <= table[0][0]:
        return dict(table[0][1])
    for (a, one), (b, two) in zip(table, table[1:]):
        if t <= b:
            k = float(smooth((t - a) / (b - a)))
            mix = {n: w * (1 - k) for n, w in one.items()}
            for n, w in two.items():
                mix[n] = mix.get(n, 0) + w * k
            return mix
    return dict(table[-1][1])


def pack(rows):
    """The four strongest bones of each point."""
    joints, weights = np.zeros((len(rows), 4), int), np.zeros((len(rows), 4))
    for i, row in enumerate(rows):
        best = sorted(row.items(), key=lambda e: -e[1])[:4]
        total = sum(w for _, w in best)
        for k, (name, w) in enumerate(best):
            joints[i, k], weights[i, k] = INDEX[name], w / total
    return joints, weights


def hem_weights(z, around):
    """Place in the rings of hem chains. Around: 0 to 1, from the front to the left."""
    f = (around * 8) % 8
    a, k = int(f) % 8, f - int(f)
    b = (a + 1) % 8

    def pair(n):
        return {f"Hem_{a}_{n}": 1 - k, f"Hem_{b}_{n}": k}
    return levels(-z, [(-0.17, {"Torso": 1}), (-0.06, {"Waist": 1}), (0.0, pair(0)), (0.10, pair(1)), (0.20, pair(2))])


def jacket_weights(c, base):
    seam = {n: base[c.seams[n]] for n in "lr"}
    rows = []
    for p, (kind, z, around, along, _) in zip(base, c.info):
        if kind == 0:
            mix = hem_weights(z, around)
            for n in "lr":
                near = np.linalg.norm(seam[n] - p, axis=1).min()
                if near < 0.16:
                    k = 0.85 * float(1 - smooth(near / 0.16))
                    mix = {b: w * (1 - k) for b, w in mix.items()}
                    mix["Shoulder" + n.upper()] = mix.get("Shoulder" + n.upper(), 0) + k
        else:
            S = "L" if kind == 1 else "R"
            up, low = {"UpperArm" + S: 0.35, "SleeveUp" + S: 0.65}, {"LowerArm" + S: 0.35, "SleeveLow" + S: 0.65}
            t = along / 0.64 * 0.53
            mix = levels(t, [(0.0, {"Torso": 0.15, "Shoulder" + S: 0.85}), (0.13, {"ArmTop" + S: 1}), (0.22, up), (0.235, up), (0.28, {"Elbow" + S: 1}), (0.335, low), (0.44, low), (0.51, {"LowerArm" + S: 1})])
        rows.append(mix)
    # Around the arm holes, each point takes the mean of its neighbours, so that no fold is sharp when the arm goes up.
    full = np.array([[mix.get(name, 0.0) for name in INDEX] for mix in rows])
    soft = average(full, c.q, 5)
    near = np.minimum(*(np.linalg.norm(base[:, None] - seam[n][None], axis=2).min(1) for n in "lr"))
    k = (1 - smooth(near / 0.18))[:, None]
    full = full * (1 - k) + soft * k
    return pack([{name: row[i] for name, i in INDEX.items() if row[i] > 0} for row in full])


def trouser_weights(c, base):
    rows = []
    for p, (kind, t, around, _, _) in zip(base, c.info):
        side = turn(np.array([*-Part["Pelvis"][1][:3], Part["Pelvis"][1][3]]), p - Part["Pelvis"][0])[1]
        S = ("L" if side < 0 else "R") if kind == 0 else "L" if kind == 1 else "R"
        leg = levels(t, [(-0.07, {"Pelvis": 1}), (0.03, {"Hip" + S: 1}), (0.13, {"ThighTop" + S: 1}), (0.23, {"UpperLeg" + S: 0.4, "Thigh" + S: 0.6}), (0.33, {"UpperLeg" + S: 0.4, "Thigh" + S: 0.6}),
                         (0.40, {"Knee" + S: 1}), (0.47, {"LowerLeg" + S: 0.35, "Calf" + S: 0.65}), (0.68, {"LowerLeg" + S: 0.35, "Calf" + S: 0.65}), (0.79, {"LowerLeg" + S: 0.6, "Ankle" + S: 0.4}), (0.85, {"Ankle" + S: 0.8, "Boot" + S: 0.2})])
        # The middle seam stays on the hips.
        k = float(smooth(abs(side) / 0.075)) if t < 0.14 else float(smooth(abs(side) / 0.075)) * (1 - smooth((t - 0.14) / 0.12)) + float(smooth((t - 0.14) / 0.12))
        mix = {b: w * k for b, w in leg.items()}
        # Its low part goes with both legs, so that it does not hang down when the rider squats.
        low = 0.95 * float(smooth(t / 0.10)) * (1 - k)
        mix["Pelvis"] = mix.get("Pelvis", 0) + 1 - k - low
        for name in ("ThighTopL", "ThighTopR"):
            mix[name] = mix.get(name, 0) + low / 2
        rows.append(mix)
    return pack(rows)


def hood_weights(c):
    return pack([levels(down * (0.25 + 0.75 * back), [(0.0, {"Torso": 1}), (0.25, {"Torso": 0.5, "Hood_0": 0.5}), (0.55, {"Hood_0": 1}), (0.85, {"Hood_1": 1})]) for down, _, _, back, _ in c.info])


# ---------------------------------------------------------------- Mesh for the game

class Mesh:
    """All parts together. UV is in metres of the sheet, or 0 to 1 for the hair. Marks: ripple, along, across, inflate."""

    def __init__(self):
        self.p, self.n, self.j, self.w, self.marks, self.faces, self.uv, self.slot = [], [], [], [], [], [], [], []
        self.count = 0
        self.report = {}

    def add(self, name, p, quads, uv, weights, marks=None, n=None, slot=0):
        """Faces can have a corner two times: then it is a triangle."""
        p, quads = np.asarray(p, float), np.asarray(quads, int)
        n = normals(p, quads) if n is None else np.asarray(n)
        marks = np.zeros((len(p), 4)) if marks is None else np.asarray(marks, float)
        # Points without a face (inside the arm holes) stay out.
        used, quads = np.unique(quads, return_inverse=True)
        quads = quads.reshape(-1, 4)
        p = p[used]
        self.p.append(p)
        self.n.append(n[used])
        self.j.append(weights[0][used])
        self.w.append(weights[1][used])
        self.marks.append(marks[used])
        tris = 0
        for q, c in zip(quads, np.asarray(uv, float)):
            keep = [k for k in range(4) if q[k] != q[(k + 1) % 4]]
            if len(set(q[keep].tolist())) < 3:
                continue
            tris += len(keep) - 2
            self.faces.append((q[keep] + self.count).tolist())
            self.uv.append(c[keep])
            self.slot.append(slot)
        self.count += len(p)
        self.report[name] = self.report.get(name, 0) + tris


def grid(rings, panel, closed=True, flip=False, slot=0, part=(0, 1, 0, 1)):
    """Points, faces and UV of rings with an equal number of points. Row 0 is the top of the panel."""
    rings = np.asarray(rings, float)
    rows, cols = rings.shape[:2]
    u0, u1, v0, v1 = part
    quads, uv = [], []
    last = cols if closed else cols - 1
    for r in range(rows - 1):
        for i in range(last):
            j = (i + 1) % cols
            q = [r * cols + i, (r + 1) * cols + i, (r + 1) * cols + j, r * cols + j]
            a, b = u0 + (u1 - u0) * i / last, u0 + (u1 - u0) * (i + 1) / last
            c, d = v0 + (v1 - v0) * r / (rows - 1), v0 + (v1 - v0) * (r + 1) / (rows - 1)
            corner = [(a, c), (a, d), (b, d), (b, c)]
            if flip:
                q, corner = q[::-1], corner[::-1]
            quads.append(q)
            uv.append(put(panel, [e[0] for e in corner], [e[1] for e in corner]) if panel else np.array(corner))
    p = rings.reshape(-1, 3)
    # Closed shapes must look outward.
    if closed:
        n = np.array(quads)
        centre = rings.mean(1)[np.minimum(n[:, 0] // cols, rows - 1)]
        f = np.cross(p[n[:, 2]] - p[n[:, 0]], p[n[:, 3]] - p[n[:, 1]])
        if ((p[n].mean(1) - centre) * f).sum() < 0:
            quads = [q[::-1] for q in quads]
            uv = [c[::-1] for c in uv]
    return p, np.array(quads), np.array(uv)


def one_bone(name, count):
    j, w = np.zeros((count, 4), int), np.zeros((count, 4))
    j[:, 0], w[:, 0] = INDEX[name], 1
    return j, w


HEAD_AT = np.array((0.012, 0.0, 0.178))
HAT = (0.112, 0.094, 0.130)


def on_hat(a, e, extra=0.0):
    """Point of the hat. a: 0 = face, positive = right. e: angle above the middle."""
    up = np.maximum(0, np.sin(e))
    x = (HAT[0] + extra) * np.cos(e) * np.cos(a) - 0.020 * up ** 2
    y = (HAT[1] + extra) * np.cos(e) * np.sin(a)
    z = (HAT[2] + extra) * np.sin(e) * (1 - 0.06 * up)
    return HEAD_AT + np.stack(np.broadcast_arrays(x, y, z), -1)


def hat_low(a):
    """Lower edge: high at the face, low at the neck."""
    return np.radians(-9 - 14 * -np.cos(a) + 13 * np.maximum(0, np.cos(a)) ** 2)


def add_head(m, d):
    cols, rows = 24 // d, 14 // d
    a = 2 * math.pi * np.arange(cols) / cols
    # Face with a warm tube over the nose.
    shape = [(-0.03, 0.062, 0.062, 0.060, 0.0, 2), (0.04, 0.057, 0.062, 0.062, 0.002, 2), (0.075, 0.058, 0.086, 0.070, 0.002, 2), (0.105, 0.067, 0.097, 0.084, 0.004, 2.1), (0.15, 0.075, 0.101, 0.096, 0.006, 2.1),
             (0.20, 0.077, 0.097, 0.094, 0.006, 2.1), (0.25, 0.056, 0.066, 0.064, 0.004, 2), (0.29, 0.030, 0.035, 0.040, 0.0, 2)]
    rings, rows_w = [], []
    for z in np.linspace(0.27, -0.03, rows):
        side, front, back, cx, power = curve(shape, z)[0]
        x, y = ring(a, side, front, back, power)
        turned = np.angle(np.exp(1j * a))
        x = x + 0.016 * np.exp(-(turned / 0.24) ** 2) * math.exp(-((z - 0.140) / 0.028) ** 2)
        rings.append(place("Head", np.stack([x + cx, y, np.full(cols, z)], -1)))
        rows_w += [levels(z, [(-0.02, {"Neck": 0.5, "Torso": 0.5}), (0.03, {"Neck": 1}), (0.09, {"Head": 1})])] * cols
    p, q, uv = grid(rings, "head")
    m.add("head", p, q, uv, pack(rows_w))

    # Knitted hat with a turned-up edge.
    cols, rows = 32 // d, 15 // d + 1
    a = 2 * math.pi * np.arange(cols) / cols
    rings = []
    for k in range(rows):
        t = k / (rows - 1)
        low = hat_low(a)
        # First the edge goes out and up (the fold), then a step back in, then the crown.
        e = low + (math.pi / 2 - 0.02 - low) * curve([(0, 0.02), (0.07, 0), (0.30, 0.27), (0.36, 0.28), (1, 1)], t)[0, 0]
        extra = curve([(0, -0.008), (0.07, 0.007), (0.30, 0.009), (0.36, 0.001), (0.6, 0.009), (0.85, 0.006), (1, 0.0)], t)[0, 0]
        lump = 0.0035 * np.sin(3 * a + 1.0) * math.sin(math.pi * t) + 0.004 * np.sin(2 * a + 7 * t)
        rings.append(place("Head", on_hat(a, e, extra + lump * (t > 0.36))))
    p, q, uv = grid(rings, "beanie", part=(0, 1, 1, 0))
    m.add("hat", p, q, uv, one_bone("Head", len(p)))

    # Goggles: a frame around a curved lens.
    cols = 28 // d
    g = 2 * math.pi * np.arange(cols) / cols
    rings = []
    for scale, out in ((1.06, 0.000), (1.05, 0.020), (0.98, 0.028), (0.90, 0.026), (0.88, 0.0245), (0.62, 0.030), (0.32, 0.033), (0.02, 0.034)):
        c, s = np.cos(g), np.sin(g)
        wide = np.sign(c) * np.abs(c) ** 0.62 * scale * math.radians(58)
        high = np.sign(s) * np.abs(s) ** 0.70 * scale * 0.040
        high = high + 0.012 * np.exp(-(wide / 0.16) ** 2) * (s < 0) * scale   # Space for the nose.
        x, y = (0.100 + out) * np.cos(wide), (0.080 + out) * np.sin(wide)
        rings.append(place("Head", np.stack([x + 0.008, y, 0.196 + high], -1)))
    p, q, uv = grid(rings[:5], "frame", part=(0, 1, 0, 1))
    n = normals(p, q)
    if (n[2 * cols:3 * cols] @ turn(Part["Head"][1], (1, 0, 0))).mean() < 0:
        q, uv = q[:, ::-1], uv[:, ::-1]
    m.add("goggles", p, q, uv, one_bone("Head", len(p)))
    p, q, uv = grid(rings[4:], "lens")
    if (normals(p, q)[2 * cols:3 * cols] @ turn(Part["Head"][1], (1, 0, 0))).mean() < 0:
        q, uv = q[:, ::-1], uv[:, ::-1]
    m.add("goggles", p, q, uv, one_bone("Head", len(p)), slot=2)
    # Strap over the hat.
    cols = 24 // d
    a = np.linspace(math.radians(54), math.radians(306), cols + 1)
    e = np.arcsin(np.clip((0.198 - 0.004 * np.cos(a) - HEAD_AT[2]) / HAT[2], -1, 1))
    section = [(-0.017, 0.007), (-0.016, 0.0125), (0.016, 0.0125), (0.017, 0.007)]
    rings = [place("Head", on_hat(a, e + dz / HAT[2], out) if False else on_hat(a, e, out) + np.array((0, 0, dz))) for dz, out in section]
    p, q, uv = grid(rings, "strap", closed=False)
    out = p - place("Head", HEAD_AT)
    if (normals(p, q) * out).sum() < 0:
        q, uv = q[:, ::-1], uv[:, ::-1]
    m.add("goggles", p, q, uv, one_bone("Head", len(p)))


def add_boots(m, d):
    for S in "LR":
        cols, rows = 24 // d, 14 // d
        knots = [  # height, half width, front, back
            (-0.100, 0.046, 0.180, 0.088), (-0.094, 0.055, 0.194, 0.098), (-0.068, 0.056, 0.196, 0.098), (-0.064, 0.052, 0.188, 0.092), (-0.035, 0.052, 0.182, 0.092),
            (-0.010, 0.051, 0.148, 0.090), (0.018, 0.052, 0.104, 0.086), (0.05, 0.054, 0.084, 0.080), (0.11, 0.058, 0.080, 0.078), (0.165, 0.062, 0.084, 0.080), (0.175, 0.050, 0.070, 0.066)]
        rings = []
        a = 2 * math.pi * np.arange(cols) / cols
        for z in np.interp(np.linspace(0, 1, rows), np.linspace(0, 1, len(knots)), [k[0] for k in knots])[::-1]:
            half, front, back = curve(knots, z)[0]
            x, y = ring(a, half, front, back, 2.5)
            y = y * np.where(x > 0, 1 + 0.10 * np.clip(x / 0.19, 0, 1) * (1 if S == "L" else 1), 1)
            rings.append(place("Boot" + S, np.stack([x, y, np.full(cols, z)], -1)))
        rings.append(np.repeat(rings[-1].mean(0)[None], cols, 0))
        p, q, uv = grid(rings, "boot")
        m.add("boots", p, q, uv, one_bone("Boot" + S, len(p)))


def tube(path, radii, cols, flat=1.0, up=(0, 0, 1)):
    path = np.asarray(path, float)
    way = unit(np.gradient(path, axis=0))
    a = 2 * math.pi * np.arange(cols) / cols
    rings = []
    for p, w, r in zip(path, way, radii):
        u = unit(np.cross(w, up))
        v = np.cross(u, w)
        rings.append(p + (u * np.cos(a)[:, None] + v * np.sin(a)[:, None] * flat) * r)
    return rings


def finger(part, path, r, d):
    """A smooth curve through the joints, with a round end."""
    knots = [(k, *p, size) for k, (p, size) in enumerate(zip(path, r))]
    last = len(path) - 1
    line = curve(knots, np.linspace(0, last, 9 if d == 1 else 3))
    p, size = line[:, :3], line[:, 3]
    way = unit(p[-1] - p[-2])
    turns = np.radians([35, 65, 88] if d == 1 else [80])
    p = np.concatenate([p, p[-1] + way * (np.sin(turns) * size[-1])[:, None]])
    return place(part, p), np.concatenate([size, np.cos(turns) * size[-1]])


def add_gloves(m, d):
    """Half closed around the board edge: the edge is 0.105 m from the wrist, between the fingers and the thumb."""
    for S in "LR":
        palm = -1 if S == "R" else 1   # The palm looks to this side of Y.
        part = "Hand" + S
        cols, a = 14 // d, 2 * math.pi * np.arange(14 // d) / (14 // d)
        rings = []
        for z, wide, thick, shift in ((0.045, 0.036, 0.034, 0), (0.030, 0.043, 0.040, 0), (0.0, 0.038, 0.032, 0), (-0.025, 0.043, 0.029, 0), (-0.055, 0.050, 0.028, 0.002), (-0.085, 0.050, 0.026, 0.004), (-0.100, 0.044, 0.018, 0.006))[::d if d == 1 else 2]:
            x, y = np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.75 * wide * 1.12, np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.85 * thick * 1.12
            rings.append(place(part, np.stack([x, y - palm * 0.006 + palm * shift, np.full(cols, z)], -1)))
        rings.append(np.repeat(rings[-1].mean(0)[None], cols, 0))
        p, q, uv = grid(rings, "glove")
        m.add("gloves", p, q, uv, one_bone(part, len(p)))
        n = 8 // d
        for k, x in enumerate((0.0345, 0.012, -0.0115, -0.0335)):
            long = (0.92, 1.0, 0.96, 0.80)[k]
            path = [(x, -palm * 0.004, -0.080), (x, -palm * 0.006, -0.108), (x * 0.96, palm * 0.004, -0.108 - 0.028 * long), (x * 0.94, palm * 0.026, -0.108 - 0.034 * long),
                    (x * 0.93, palm * 0.044, -0.108 - 0.020 * long), (x * 0.93, palm * 0.048, -0.108 - 0.008 * long)]
            r = [0.0155, 0.0172, 0.0172, 0.0165, 0.0150, 0.0135]
            p, q, uv = grid(tube(*finger(part, path, r, d), n + 1 if d == 1 else 4, up=turn(Part[part][1], (1, 0, 0.01))), "finger")
            m.add("gloves", p, q, uv, one_bone(part, len(p)))
        path = [(0.026, palm * 0.004, -0.022), (0.046, palm * 0.016, -0.045), (0.054, palm * 0.032, -0.070), (0.050, palm * 0.042, -0.092), (0.047, palm * 0.044, -0.099)]
        p, q, uv = grid(tube(*finger(part, path, [0.022, 0.0215, 0.0190, 0.0165, 0.013], d), n + 1 if d == 1 else 4, up=turn(Part[part][1], (1, 0, 0.3))), "finger")
        m.add("gloves", p, q, uv, one_bone(part, len(p)))


def chain(name):
    """Bind places of the nodes of a chain."""
    found = [b for b in Bones if b[0].startswith(name + "_")]
    return np.array([b[1] for b in found] + [found[-1][2]])


def along_chain(name, t, joints):
    """Weights at the part t of a chain (0 to 1)."""
    f = np.clip(t * joints - 0.5, 0, joints - 1)
    k = min(int(f), joints - 2)
    w = float(smooth(f - k))
    return {f"{name}_{k}": 1 - w, f"{name}_{k + 1}": w}


def add_scarf(m, d):
    # Two turns around the neck, over the collar.
    for turns, (radius, z0, thick, tilt) in enumerate(((0.108, 0.488, 0.030, 0.020), (0.103, 0.532, 0.027, -0.012))):
        cols, n = 28 // d, 10 // d
        a = 2 * math.pi * np.arange(cols + 1) / cols
        g = 2 * math.pi * np.arange(n) / n
        rings = []
        for x in a:
            fold = 1 + 0.12 * math.sin(5 * x + turns) + 0.08 * math.sin(9 * x + 2)
            r = radius + 0.006 * math.sin(3 * x + 2 * turns)
            section = []
            for h in g:
                pleat = 1 + 0.10 * math.cos(4 * h + 1.5 * x)
                section.append(((r + thick * 0.78 * math.cos(h) * fold * pleat) * math.cos(x) + 0.004, (r + thick * 0.78 * math.cos(h) * fold * pleat) * math.sin(x) * 0.96, z0 + tilt * math.cos(x) + thick * 1.05 * math.sin(h) * pleat))
            rings.append(place("Torso", section))
        p, q, uv = grid(rings, "wrap")
        m.add("scarf", p, q, uv, pack([{"Torso": 0.75 - 0.35 * turns, "Neck": 0.25 + 0.35 * turns}] * len(p)))
    # Knot.
    a = 2 * math.pi * np.arange(10 // d) / (10 // d)
    rings = [place("Torso", np.stack([-0.100 + 0.026 * r * np.cos(a), -0.085 + 0.036 * r * np.sin(a), np.full(len(a), 0.498 + z)], -1)) for z, r in ((0.040, 0.3), (0.028, 0.85), (0.0, 1.1), (-0.026, 0.9), (-0.040, 0.45))]
    p, q, uv = grid(rings, "wrap", part=(0, 0.4, 0, 1))
    m.add("scarf", p, q, uv, one_bone("Torso", len(p)))
    for end in (0, 1):
        nodes = chain(f"Scarf_{end}")
        long = np.linalg.norm(nodes[-1] - nodes[0])
        rows = 26 if d == 1 else 9
        side = unit(np.cross(unit(nodes[-1] - nodes[0]), turn(Part["Torso"][1], (1, 0, 0.6))))
        up = unit(np.cross(side, unit(nodes[-1] - nodes[0])))
        across = np.array([-1, -0.7, -0.35, 0, 0.35, 0.7, 1, 1, 0.7, 0.35, 0, -0.35, -0.7, -1]) if d == 1 else np.array([-1, 0, 1, 1, 0, -1])
        face = np.array([1] * (len(across) // 2) + [-1] * (len(across) // 2))
        rings, weights, marks = [], [], []
        for r in range(rows + 1):
            t = r / rows
            centre = np.array([np.interp(t, np.linspace(0, 1, len(nodes)), nodes[:, k]) for k in range(3)])
            half = (0.022 + 0.040 * smooth(t / 0.28) + 0.004 * math.sin(9 * t)) * (1 - 0.22 * smooth((t - 0.90) / 0.10))
            pleat = 0.013 * (1 - 0.6 * t) * np.cos(across * 4.2 + end) + 0.004 * math.sin(14 * t)
            thick = 0.0055 if r < rows else 0.001
            rings.append(centre + side * (across * half)[:, None] + up * (pleat + face * thick)[:, None])
            for x, f in zip(across, face):
                weights.append(along_chain(f"Scarf_{end}", t, 6))
                marks.append((f * 1.0 * smooth(t / 0.3), t * long, x * half, 0))
        p, q, uv = grid(rings, f"scarf{end}")
        # Rows go along the first axis, so the front must look along "up".
        n = normals(p, q)
        if (n.reshape(rows + 1, len(across), 3)[2:-1, face > 0] @ up).mean() < 0:
            q, uv = q[:, ::-1], uv[:, ::-1]
        m.add("scarf", p, q, uv, pack(weights), marks)


# Hair texture: 4 kinds of cards side by side. Kind 3 is closed, for the core.
CARDS = 4
CORE = 0.66    # The closed locks end here, inside of the cards. Only single strands go to the end.


def add_hair(m, d):
    chains = [chain(f"Hair_{k}") for k in range(7)]
    head = place("Head", HEAD_AT)

    def at(k, t):
        """Point between the chains: k from 0 to 6."""
        k = float(np.clip(k, 0, 6))
        a, b = int(min(k, 5)), int(min(k, 5)) + 1
        one = [np.interp(min(t, 1.0), np.linspace(0, 1, 6), chains[a][:, i]) for i in range(3)]
        two = [np.interp(min(t, 1.0), np.linspace(0, 1, 6), chains[b][:, i]) for i in range(3)]
        p = np.array(one) * (1 - (k - a)) + np.array(two) * (k - a)
        over = max(0.0, t - 1.0)
        return p + (chains[a][-1] - chains[a][-2]) * 5 * over

    def weight(k, t, root):
        k = float(np.clip(k, 0, 6))
        a = int(min(k, 5))
        w = k - a
        if t < 0.04:
            return {"Head": 1}
        mix = {}
        for name, part in ((f"Hair_{a}", 1 - w), (f"Hair_{a + 1}", w)):
            for b, v in along_chain(name, t, 5).items():
                mix[b] = mix.get(b, 0) + v * part
        if t < 0.12:
            s = float(smooth((t - 0.04) / 0.08))
            mix = {b: v * s for b, v in mix.items()}
            mix["Head"] = 1 - s
        return mix

    down = turn(Part["Head"][1], (0, 0, -1))

    def outward(k, t):
        """Away from the head at the root, away from the middle of the hair lower down."""
        p, middle = at(k, t), at(3, t)
        root = p - head
        root = unit(root - down * (root @ down))
        back = turn(Part["Head"][1], (-0.6, 0, 0.8))
        return unit(root * (1 - 0.55 * t) + back * 0.75 * t + unit(p - middle + 1e-6) * 0.25 * t)

    # Core: closed locks that touch each other, so that no light comes through.
    rows, n = 9 // d + 1, 8 // d
    a = 2 * math.pi * np.arange(n) / n
    for k in range(7):
        rings, weights, ns = [], [], []
        for r in range(rows):
            t = r / (rows - 1) * CORE
            c, out = at(k, t), outward(k, t)
            way = unit(at(k, t + 0.05) - at(k, max(0, t - 0.05)))
            side = unit(np.cross(way, out))
            out = np.cross(side, way)
            wide, thick = 0.031 * (1 - 0.80 * (t / CORE) ** 1.8), 0.015 * (1 - 0.55 * t) * (0.7 + 0.6 * math.sin(math.pi * min(1, t * 1.4)))
            c = c - out * 0.004 + side * 0.004 * math.sin(5 * t + 2 * k)
            if r == rows - 1:
                wide, thick = 0.0015, 0.001
            rings.append(c + side * (np.cos(a) * wide)[:, None] + out * (np.sin(a) * thick)[:, None])
            ns.append(unit(side * (np.cos(a) * 0.8)[:, None] + out * (np.sin(a) * 1.0 + 0.45)[:, None]))
            weights += [weight(k, t, 0)] * n
        p, q, uv = grid(rings, None, part=(0, 1, 0, 0.82))
        uv[..., 0] = (3 + 0.04 + 0.92 * np.abs(((uv[..., 0] * 2) % 2.0001) - 1)) / CARDS
        m.add("hair", p, q, uv, pack(weights), n=np.concatenate(ns), slot=1)

    # Cards over the core: long flat locks with single strands at the edges.
    count = 62 if d == 1 else 16
    dice = np.random.default_rng(11)
    for card in range(count):
        layer = card % 4            # 0 near the core, 3 far out and thin.
        k = (card * 0.618034 % 1) * 6.4 - 0.2
        rows = 9 if d == 1 else 4
        long = dice.uniform(0.86, 1.10) - 0.06 * layer - 0.10 * abs(k / 6 - 0.5)
        half = dice.uniform(0.021, 0.030) * (1 - 0.10 * layer) * (1.0 if d == 1 else 1.7)
        lift = 0.006 + 0.0062 * layer + dice.uniform(0, 0.004)
        sway, phase, twist = dice.uniform(0.004, 0.013), dice.uniform(0, 6.28), dice.uniform(-0.55, 0.55)
        drift = dice.uniform(-0.35, 0.35)
        kind = dice.integers(0, 3)
        mirror = dice.random() < 0.5
        rings, weights, ns, marks = [], [], [], []
        for r in range(rows + 1):
            t = r / rows * long
            kk = k + drift * t
            c, out = at(kk, t), outward(kk, t)
            way = unit(at(kk, t + 0.05) - at(kk, max(0, t - 0.05)))
            side = unit(np.cross(way, out))
            out = np.cross(side, way)
            g = twist * t
            flat, high = side * math.cos(g) + out * math.sin(g), out * math.cos(g) - side * math.sin(g)
            c = c + out * lift * (0.5 + 1.2 * math.sin(math.pi * min(1, 0.15 + 0.7 * t))) + side * sway * math.sin(6.5 * t + phase) * (0.3 + t)
            w = half * (0.72 + 0.45 * math.sin(math.pi * min(1, 0.2 + 0.65 * t)))
            for x in (-1, 0, 1):
                rings.append(c + flat * x * w - high * 0.18 * w * x * x)
                ns.append(unit(high + flat * 0.55 * x))
                weights.append(weight(kk, t, 0))
                marks.append((0.35 * smooth(t), t * 0.46, 0.05 * card, 0))
        rings = np.array(rings).reshape(rows + 1, 3, 3)
        p, q, uv = grid(rings, None, closed=False)
        u = uv[..., 0]
        uv[..., 0] = (kind + 0.02 + 0.96 * ((1 - u) if mirror else u)) / CARDS
        n = np.array(ns)
        if (normals(p, q) * n).sum() < 0:
            q, uv = q[:, ::-1], uv[:, ::-1]
        m.add("hair", p, q, uv, pack(weights), marks, n=n, slot=1)


# ---------------------------------------------------------------- Ripple marks

def fold_x(around, wide):
    """Metres across the cloth, the same on both sides of the closing seam."""
    return wide * (0.5 - abs(around - 0.5))


def jacket_marks(c, base):
    out = []
    for p, (kind, z, around, along, v) in zip(base, c.info):
        if kind == 0:
            away = abs(around - 0.5) * 2                   # 0 = back, 1 = front zip.
            down = float(smooth((0.34 - z) / 0.42))
            free = 0.30 + 0.70 * down
            seam = min(np.linalg.norm(base[c.seams[n]] - p, axis=1).min() for n in "lr")
            r = free * float(smooth((0.42 - z) / 0.10)) * (1 - 0.45 * float(smooth((away - 0.35) / 0.4))) * float(smooth((1 - away) / 0.10)) * float(smooth(seam / 0.09))
            inflate = float(smooth((0.62 - away) / 0.5)) * float(smooth((0.40 - z) / 0.18)) * float(smooth((z + 0.27) / 0.16)) * float(smooth(seam / 0.12))
            out.append((r, v * c.long, fold_x(around, 1.216), inflate))
        else:
            r = 0.75 * float(smooth((along - 0.02) / 0.12)) * float(smooth((0.55 - along) / 0.10))
            out.append((r, along, fold_x(around, 0.60), 0.0))
    return np.array(out)


def trouser_marks(c):
    out = []
    for kind, t, around, along, v in c.info:
        r = 0 if kind == 0 else (0.45 + 0.45 * float(smooth((t - 0.35) / 0.2))) * float(smooth((t - 0.14) / 0.12)) * float(smooth((0.86 - t) / 0.12))
        out.append((r, along, fold_x(around, 0.66), 0.0))
    return np.array(out)


# ---------------------------------------------------------------- Textures

def hexa(text):
    return np.array([int(text[i:i + 2], 16) for i in (0, 2, 4)]) / 255.0


# sRGB colours. One strong accent: coral. The rest is muted.
PINE, INK, CORAL, BONE, SAND, SANDLOW = hexa("3d665c"), hexa("262b30"), hexa("d8472f"), hexa("d9cfbb"), hexa("a08a68"), hexa("7d6a50")
LEATHER, RUBBER, SKIN, OAT, STEEL = hexa("6e4a30"), hexa("1c1d1f"), hexa("c99a7e"), hexa("b9ab93"), hexa("9aa0a4")


def noise2(shape, cells, seed, octaves=4):
    """Smooth noise, -1 to 1. Cells = number of lumps across the picture."""
    dice, total, size = np.random.default_rng(seed), np.zeros(shape), 1.0
    for o in range(octaves):
        n = max(2, int(cells * 2 ** o))
        g = dice.uniform(-1, 1, (n + 2, n + 2))
        y, x = np.linspace(0, n, shape[0], endpoint=False), np.linspace(0, n, shape[1], endpoint=False)
        i, j = y.astype(int), x.astype(int)
        fy, fx = smooth(y - i)[:, None], smooth(x - j)[None]
        a, b, c, d = g[np.ix_(i, j)], g[np.ix_(i, j + 1)], g[np.ix_(i + 1, j)], g[np.ix_(i + 1, j + 1)]
        total += size * ((a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy)
        size *= 0.5
    return total / 1.6


class Paint:
    """Colour, roughness and height (metres) of the sheet."""

    def __init__(self, size):
        self.size = size
        self.color = np.full((size, size, 3), 0.15, np.float32)
        self.rough = np.full((size, size), 0.8, np.float32)
        self.high = np.zeros((size, size), np.float32)

    def panel(self, name):
        """Slices of a panel with its edge, and metres from its left upper corner."""
        x, y, w, h = RECT[name]
        k, edge = self.size / SHEET, 0.004
        a, b, c, d = int((x - edge) * k), int((x + w + edge) * k), int((y - edge) * k), int((y + h + edge) * k)
        a, c, b, d = max(a, 0), max(c, 0), min(b, self.size), min(d, self.size)
        u, v = np.meshgrid((np.arange(a, b) + 0.5) / k - x, (np.arange(c, d) + 0.5) / k - y)
        return (slice(c, d), slice(a, b)), u.astype(np.float32), v.astype(np.float32)

    def fill(self, at, mask, color, rough=None):
        m = np.clip(mask, 0, 1)[..., None]
        self.color[at] = self.color[at] * (1 - m) + np.asarray(color, np.float32) * m
        if rough is not None:
            self.rough[at] = self.rough[at] * (1 - m[..., 0]) + rough * m[..., 0]

    def seam(self, at, d, along, stitch=True, color=None):
        """d = distance to the seam line. A small ditch, two soft ridges and a row of stitches."""
        self.high[at] += -0.0011 * np.exp(-(d / 0.0016) ** 2) + 0.0007 * np.exp(-((np.abs(d) - 0.006) / 0.0035) ** 2)
        self.color[at] *= (1 - 0.45 * np.exp(-(d / 0.0016) ** 2))[..., None]
        if stitch:
            dash = smooth((np.abs(((along / 0.0055) % 1) - 0.5) - 0.12) / 0.1)
            line = np.exp(-((np.abs(d) - 0.0050) / 0.0008) ** 2) * dash
            tone = self.color[at] * 1.35 + 0.05 if color is None else np.asarray(color, np.float32)
            self.color[at] = self.color[at] * (1 - 0.55 * line[..., None]) + tone * 0.55 * line[..., None]


def step(x, edge, soft=0.0012):
    return np.clip((x - edge) / soft + 0.5, 0, 1)


def box(u, v, a, b, c, d, soft=0.0012):
    return step(u, a, soft) * step(-u, -b, soft) * step(v, c, soft) * step(-v, -d, soft)


def to_line(u, v, points):
    best = np.full(u.shape, 9.0, np.float32)
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        dx, dy = bx - ax, by - ay
        t = np.clip(((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy), 0, 1)
        best = np.minimum(best, np.hypot(u - ax - t * dx, v - ay - t * dy))
    return best


def zip_line(p, at, d, along, inside, color):
    """A zip: coloured tape with small teeth."""
    tape = step(-np.abs(d), -0.0075) * inside
    p.fill(at, tape, color, 0.55)
    teeth = step(-np.abs(d), -0.0022) * inside
    p.fill(at, teeth, RUBBER * (0.7 + 0.6 * ((along / 0.004) % 1 > 0.5))[..., None], 0.35)
    p.high[at] += 0.0012 * teeth - 0.0010 * np.exp(-((np.abs(d) - 0.0085) / 0.0015) ** 2) * inside


def paint_sheet(size):
    p = Paint(size)
    at, u, v = p.panel("torso")
    mid, full = 0.608, 1.216
    away = np.abs(u - mid)
    p.fill(at, np.ones_like(u), PINE, 0.80)
    # Dark shoulders: the line is low in the middle of the back.
    yoke = 0.335 - 0.10 * np.clip(away / 0.30, 0, 1) ** 1.6
    front = away > 0.304
    yoke = np.where(front, 0.235 + 0.07 * np.clip((away - 0.304) / 0.3, 0, 1), yoke)
    p.fill(at, step(-v, -yoke), INK, 0.82)
    p.seam(at, v - yoke, u)
    p.fill(at, box(u, v, 0, full, 0, 0.082), INK, 0.7)
    p.seam(at, v - 0.082, u)
    # A thin accent below the dark part of the back.
    p.fill(at, np.exp(-(((v - yoke) - 0.0135) / 0.0036) ** 4) * (away < 0.300), CORAL, 0.5)
    # Side seams, back panel, hem.
    for x in (0.304, 0.912):
        lower = step(v, 0.43)
        d = np.where(lower > 0.5, u - x, 9)
        p.seam(at, d, v)
        zip_line(p, at, np.where(front, 9, 9) * 0 + (u - x - (0.050 if x < mid else -0.050)), v, box(u, v, 0, full, 0.47, 0.64), CORAL)
    for x in (mid - 0.155, mid + 0.155):
        d = np.where(v > yoke + 0.02, u - x - 0.05 * np.sign(x - mid) * (v - 0.33), 9)
        p.seam(at, d, v)
    p.fill(at, step(v, 0.812), INK, 0.7)
    p.seam(at, v - 0.812, u)
    p.high[at] += 0.0016 * np.exp(-((v - 0.835) / 0.006) ** 2)
    # Front: zip under a flap, chest pocket, two hand pockets.
    near = np.minimum(u, full - u)
    p.fill(at, step(-near, -0.021), INK, 0.6)
    p.seam(at, near - 0.022, v)
    zip_line(p, at, near, v, np.ones_like(u), CORAL)
    for side in (1, -1):
        x = 0.155 if side > 0 else full - 0.155
        zip_line(p, at, (u - x) * 0.94 + side * (v - 0.62) * 0.34, v, box(u, v, 0, full, 0.54, 0.70), CORAL)
    x = 0.120
    flap = box(u, v, x - 0.055, x + 0.055, 0.34, 0.385)
    p.high[at] += 0.0022 * flap
    p.seam(at, np.where(np.abs(u - x) < 0.055, v - 0.388, 9), u, stitch=False)

    for name in ("sleeve_l", "sleeve_r"):
        at, u, v = p.panel(name)
        w, h = RECT[name][2:]
        p.fill(at, np.ones_like(u), PINE, 0.80)
        p.fill(at, step(-v, -0.055), INK, 0.82)
        p.seam(at, v - 0.055, u)
        cut = 0.335 + 0.03 * np.cos(2 * math.pi * u / w)
        p.fill(at, step(v, cut), INK, 0.82)
        p.seam(at, v - cut, u)
        p.fill(at, np.exp(-(((v - cut) + 0.0135) / 0.0036) ** 4), CORAL, 0.5)
        for x in (0.0, w):
            p.seam(at, u - x, v)
        p.fill(at, step(v, h - 0.055), RUBBER, 0.75)
        p.seam(at, v - (h - 0.055), u)
        p.high[at] += 0.0010 * np.sin(2 * math.pi * u / 0.010) * step(v, h - 0.050)
        tab = box(u, v, 0.30, 0.42, h - 0.040, h - 0.012)
        p.high[at] += 0.0022 * tab
        p.fill(at, box(u, v, 0.31, 0.335, h - 0.036, h - 0.016), CORAL, 0.6)

    for name in ("leg_l", "leg_r", "pelvis"):
        at, u, v = p.panel(name)
        w, h = RECT[name][2:]
        p.fill(at, np.ones_like(u), SAND, 0.82)
        if name == "pelvis":
            # Strong dark cloth on the seat and the hips, as on real snow trousers.
            p.fill(at, np.ones_like(u), INK, 0.85)
            p.seam(at, v - 0.030, u)
            continue
        # The first half of the pattern goes along the outer side, from front to back (left) or back to front (right).
        front, back = (0.0, 0.40) if name == "leg_l" else (0.40, 0.0)
        outer, inner = 0.20 * w, 0.62 * w
        x = u / w if name == "leg_l" else (0.8 - u / w) % 1.0      # 0 = front, 0.4 = outer side, 0.8 = back.
        low = 0.055 + 0.115 * smooth((x - 0.42) / 0.16)
        p.fill(at, step(-v, 0) + step(low - v, 0), INK, 0.85)
        p.seam(at, v - low, u)
        p.seam(at, u - outer, v)
        p.seam(at, u - inner, v)
        knee = box(u, v, *((0.0, 0.155) if name == "leg_l" else (0.235, 0.375)), 0.245, 0.475, 0.003)
        p.fill(at, knee * 0.85, SANDLOW, 0.78)
        for y in (0.245, 0.475):
            p.seam(at, np.where(knee > 0.02, v - y, 9), u)
        # A big pocket on the outer side.
        px = outer
        pocket = box(u, v, px - 0.075, px + 0.075, 0.105, 0.275, 0.002)
        p.high[at] += 0.0022 * pocket
        d = np.minimum(np.abs(np.abs(u - px) - 0.073), np.minimum(np.abs(v - 0.107), np.abs(v - 0.273)))
        p.seam(at, np.where((pocket > 0.5), d, 9), u + v)
        flap = box(u, v, px - 0.079, px + 0.079, 0.100, 0.150, 0.002)
        p.high[at] += 0.0020 * flap
        p.color[at] *= (1 - 0.35 * np.exp(-((v - 0.152) / 0.0025) ** 2) * (np.abs(u - px) < 0.079))[..., None]
        p.fill(at, box(u, v, px + 0.050, px + 0.071, 0.128, 0.142), CORAL, 0.6)
        p.fill(at, step(v, h - 0.075), SANDLOW * 0.75, 0.8)
        p.seam(at, v - (h - 0.075), u)
        p.seam(at, v - (h - 0.012), u)

    at, u, v = p.panel("hood")
    w, h = RECT["hood"][2:]
    p.fill(at, np.ones_like(u), INK, 0.82)
    p.fill(at, step(v, 0.60 * h), CORAL * 0.80, 0.75)       # Lining.
    p.seam(at, v - 0.60 * h, u)
    for x in (0.36 * w, 0.64 * w):
        p.seam(at, u - x, v)

    at, u, v = p.panel("beanie")
    w, h = RECT["beanie"][2:]
    p.fill(at, np.ones_like(u), OAT, 0.95)
    p.fill(at, box(u, v, -1, 9, 0.030, 0.042), CORAL, 0.95)
    p.fill(at, box(u, v, -1, 9, 0.050, 0.055), INK, 0.95)
    rib = np.abs(np.sin(math.pi * u / w * 62))
    knit = np.abs(((v / 0.0042 + 0.5 * np.abs(((u / w * 62) % 1) - 0.5) * 2) % 1) - 0.5)
    p.high[at] += 0.0022 * rib ** 0.7 + 0.0006 * knit
    p.color[at] *= (0.62 + 0.38 * rib ** 0.6)[..., None]
    p.color[at] *= (0.88 + 0.24 * knit)[..., None]

    at, u, v = p.panel("head")
    p.fill(at, np.ones_like(u), SKIN, 0.55)
    p.fill(at, step(v, 0.052, 0.002), INK * 1.15, 0.85)
    p.high[at] += 0.0012 * np.sin(v * 260 + 2.5 * np.sin(u * 40)) * step(v, 0.10, 0.03)

    def plaid(name, scale):
        at, u, v = p.panel(name)
        w = RECT[name][2]
        p.fill(at, np.ones_like(u), CORAL, 0.92)
        s = v * scale
        for y0, y1, c, k in ((0.0, 0.034, INK, 0.92), (0.046, 0.053, BONE, 0.85), (0.150, 0.157, BONE, 0.85)):
            y = s % 0.205
            p.fill(at, box(u, y, -1, 9, y0, y1, 0.0015) * k, c)
        for x0, x1, c, k in ((0.12, 0.16, BONE, 0.40), (0.40, 0.60, INK, 0.38), (0.84, 0.88, BONE, 0.40)):
            p.fill(at, box((u / w * (1 if scale > 1 or name != "wrap" else 1)) % 1.0, v, x0, x1, -1, 9, 0.01) * k, c)
        yarn = np.sin(2 * math.pi * u / 0.0045) * np.sin(2 * math.pi * v / 0.0045)
        p.high[at] += 0.0005 * yarn
        p.color[at] *= (0.93 + 0.07 * yarn)[..., None]
        return at, u, v
    for name in ("scarf0", "scarf1"):
        at, u, v = plaid(name, 0.66 / 0.39)
        # Fringe: dark gaps at the end.
        gap = step(v, RECT[name][3] - 0.020) * (np.abs(((u / 0.0075) % 1) - 0.5) < 0.22)
        p.fill(at, gap * 0.8, RUBBER)
    plaid("wrap", 1.3)

    at, u, v = p.panel("boot")
    w, h = RECT["boot"][2:]
    p.fill(at, np.ones_like(u), hexa("3a3431"), 0.6)
    p.fill(at, step(v, 0.80 * h), BONE * 0.85, 0.7)
    p.fill(at, step(v, 0.90 * h), RUBBER, 0.8)
    p.seam(at, v - 0.80 * h, u)
    p.seam(at, v - 0.45 * h, u)
    face = np.minimum(u, w - u)
    p.fill(at, step(-face, -0.020) * step(-v, -0.62 * h), RUBBER, 0.7)
    lace = np.exp(-(((v + face * 0.35) % 0.017 - 0.0085) / 0.0016) ** 2) * step(-face, -0.026) * step(-v, -0.62 * h)
    p.fill(at, lace, CORAL, 0.6)
    p.high[at] += 0.0016 * lace

    for name in ("glove", "finger"):
        at, u, v = p.panel(name)
        w, h = RECT[name][2:]
        p.fill(at, np.ones_like(u), INK if name == "glove" else INK * 1.1, 0.7)
        if name == "glove":
            p.fill(at, step(v, 0.62 * h) * step(np.abs(u - w / 2), 0.022), LEATHER, 0.6)
            p.seam(at, v - 0.42 * h, u)
            p.fill(at, box(u, v, 0, 9, 0.22 * h, 0.30 * h), CORAL, 0.6)
        p.seam(at, u - w / 2, v)

    at, u, v = p.panel("strap")
    p.fill(at, np.ones_like(u), INK, 0.7)
    p.fill(at, box(u, v, -1, 9, 0.013, 0.022), CORAL, 0.6)
    at, u, v = p.panel("frame")
    p.fill(at, np.ones_like(u), BONE * 0.92, 0.35)
    p.fill(at, step(-v, -0.022), RUBBER, 0.8)
    at, u, v = p.panel("lens")
    warm = np.clip(v / 0.08, 0, 1)[..., None]
    p.color[at] = hexa("3b1a10") * (1 - warm) + hexa("c4641e") * warm
    p.rough[at] = 0.06
    return p


def finish_sheet(p, bend, hollow, light):
    """Adds the baked folds, wear and small colour changes. Returns colour, normal (DirectX) and roughness pictures."""
    n = p.size
    p.color *= (1 + 0.055 * noise2((n, n), 28, 3))[..., None]
    p.color *= (1 + 0.035 * noise2((n, n), 300, 4, 2))[..., None]
    # Folds: dark in the depth, faded on the ridge.
    p.color *= (1 - 0.55 * np.clip(hollow, 0, 1))[..., None]
    p.color += (np.clip(-hollow, 0, 1) * 0.055)[..., None] * (1 - p.color)
    p.color *= light[..., None]
    p.rough = np.clip(p.rough + 0.05 * noise2((n, n), 60, 5, 3) - 0.05 * np.clip(-hollow, 0, 1), 0.04, 1)
    pixel = SHEET / n
    gy, gx = np.gradient(p.high, pixel)
    slope = 1.25 * bend + np.stack([-gx, -gy], -1)
    normal = unit(np.concatenate([slope, np.ones((n, n, 1))], -1).astype(np.float32))
    return np.clip(p.color, 0, 1), normal * 0.5 + 0.5, p.rough


def paint_hair(size=1024):
    """Strands drawn one by one. Returns colour and mask."""
    dice = np.random.default_rng(5)
    shade, mask = np.full((size, size), 0.40, np.float32), np.zeros((size, size), np.float32)
    lane = size // CARDS
    y = np.arange(size)
    t = y / size
    for kind in range(CARDS):
        closed = kind == CARDS - 1
        clumps = [(dice.uniform(0.12, 0.88), dice.uniform(0.78, 1.0), dice.uniform(0, 6.28), dice.uniform(0.006, 0.03)) for _ in range(7)]
        for strand in range(330 if closed else 215):
            c0, end, phase, wave = clumps[strand % len(clumps)]
            root = dice.uniform(0.02, 0.98) if closed else np.clip(dice.normal(0.5, 0.24), 0.05, 0.95)
            pull = 0.0 if closed else dice.uniform(0.05, 0.60)
            x = root + (c0 - root) * pull * t ** 1.3 + wave * np.sin(5.5 * t + phase) * t + dice.uniform(-0.05, 0.05) * t ** 2
            stop = 1.2 if closed else end * dice.uniform(0.60, 1.0) if strand % 3 else dice.uniform(0.80, 1.0)
            wide = dice.uniform(0.9, 1.9) * (1 if closed else 1) * np.clip((stop - t) * 2.6, 0.06, 1)
            tone = np.clip(dice.normal(0.55, 0.17), 0.12, 1.0)
            for dx in range(-3, 4):
                xi = np.round(x * lane).astype(int) + dx
                cover = np.clip(wide + 0.5 - np.abs(xi - x * lane), 0, 1) * (t < stop)
                good = (xi >= 1) & (xi < lane - 1) & (cover > 0)
                yy, xx = y[good], xi[good] + kind * lane
                round1 = 1 - 0.35 * (np.abs(dx) / 2.5)
                shade[yy, xx] = shade[yy, xx] * (1 - cover[good]) + tone * round1 * cover[good]
                mask[yy, xx] = np.maximum(mask[yy, xx], cover[good])
        if closed:
            mask[:, kind * lane:] = 1
    # Where no strand is, the colour of the strands continues, so that small copies of the picture have no dark edge.
    dark, mid, high = hexa("4a2612"), hexa("ad6530"), hexa("eab06c")
    tone = np.clip(shade + 0.10 * (t[:, None] - 0.35), 0, 1)[..., None]
    color = np.where(tone < 0.5, dark + (mid - dark) * tone * 2, mid + (high - mid) * (tone * 2 - 1))
    color *= (0.55 + 0.45 * smooth(t / 0.16))[:, None, None]   # Shadow below the hat.
    return color, mask


def paint_weave(size=512):
    """Small repeating cloth: 4 cm with a twill weave. Normal picture (DirectX)."""
    y, x = np.meshgrid(np.arange(size) / size, np.arange(size) / size, indexing="ij")
    n = 32
    twill = np.sin(2 * math.pi * n * (x + y)) * 0.6 + np.sin(2 * math.pi * n * 2 * x) * 0.25 + np.sin(2 * math.pi * n * 2 * y) * 0.25
    rip = -0.8 * (np.abs(((x * 8) % 1) - 0.5) > 0.46) - 0.8 * (np.abs(((y * 8) % 1) - 0.5) > 0.46)
    h = twill + rip * 0.6
    gx, gy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)), (np.roll(h, -1, 0) - np.roll(h, 1, 0))
    return unit(np.stack([-gx * 0.35, -gy * 0.35, np.ones_like(h)], -1)) * 0.5 + 0.5


def save(name, picture, quality=90):
    from PIL import Image
    v = (np.clip(picture, 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(v).save(os.path.join(OUT, name), quality=quality, subsampling=0 if "normal" in name else 2)


# ---------------------------------------------------------------- Baking

def tangents(p, q, uv):
    """Direction of +U and +V on the surface for each point, from all quads around it."""
    tu, tv = np.zeros_like(p), np.zeros_like(p)
    e1, e2 = p[q[:, 1]] - p[q[:, 0]], p[q[:, 3]] - p[q[:, 0]]
    d1, d2 = uv[:, 1] - uv[:, 0], uv[:, 3] - uv[:, 0]
    det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
    det = np.where(np.abs(det) < 1e-12, 1e-12, det)[:, None]
    du, dv = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / det, (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / det
    for k in range(4):
        np.add.at(tu, q[:, k], du)
        np.add.at(tv, q[:, k], dv)
    return tu, tv


def average(p, q, rounds, values=None):
    """Mean of the neighbours, some rounds."""
    b = np.roll(q, -1, axis=1)
    a, b = q.reshape(-1), b.reshape(-1)
    count = np.zeros(len(p))
    np.add.at(count, a, 1)
    np.add.at(count, b, 1)
    v = p.copy()
    for _ in range(rounds):
        s = np.stack([np.bincount(a, v[b, k], len(p)) + np.bincount(b, v[a, k], len(p)) for k in range(v.shape[1])], 1)
        v = 0.5 * v + 0.5 * s / np.maximum(count, 1)[:, None]
    return v


def bake(tool, work, garments, size):
    """Garments: (fine cloth, game cloth). The fine cloth has the normal and tangents of the game cloth as data."""
    corners = []
    for fine in garments:
        n = normals(fine.p, fine.q)
        N, T, B = (unit(fine.data[k]) for k in ("n", "t", "b"))
        T = unit(T - N * (T * N).sum(1, keepdims=True))
        B = unit(B - N * (B * N).sum(1, keepdims=True))
        z = np.maximum((n * N).sum(1), 0.25)
        slope = np.stack([(n * T).sum(1) / z, (n * B).sum(1) / z], 1)
        spacing = 0.0048
        near, far = average(fine.p, fine.q, 14), average(fine.p, fine.q, 90)
        depth = ((near - fine.p) * n).sum(1) / 0.0030 * 0.6 + ((far - fine.p) * n).sum(1) / 0.0100 * 0.7
        depth = average(depth[:, None], fine.q, 2)[:, 0]
        light = np.clip(0.90 + 0.10 * n[:, 2], 0.75, 1)
        values = np.concatenate([np.clip(slope, -2.5, 2.5), np.clip(depth, -1, 1)[:, None], light[:, None]], 1)
        for tri in ((0, 1, 2), (0, 2, 3)):
            q, uv = fine.q[:, tri], fine.uv[:, tri] / SHEET
            corners.append(np.concatenate([uv, values[q]], -1))
    data = np.concatenate(corners).reshape(-1, 6).astype("<f4")
    source, target = os.path.join(work, "bake.in"), os.path.join(work, "bake.out")
    with open(source, "wb") as f:
        np.array([size, 4, len(data)], "<i4").tofile(f)
        data.tofile(f)
    subprocess.run([tool, "bake", source, target], check=True)
    raw = np.fromfile(target, "<f4", size * size * 4).reshape(size, size, 4)
    full = np.fromfile(target, "u1", offset=size * size * 16).reshape(size, size) > 0
    raw[~full] = (0, 0, 0, 1)
    return raw[..., :2], raw[..., 2], raw[..., 3]


# ---------------------------------------------------------------- Export

def export(m, path):
    """Blender uses Y = left, so the sides change here. The importer changes them back."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    flip = np.array((1, -1, 1))
    arm = bpy.data.armatures.new("Rider")
    rig = bpy.data.objects.new("Rider", arm)
    scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for name, head, tail in Bones:
        b = arm.edit_bones.new(name)
        b.head, b.tail = head * flip, tail * flip
        if name != "Root":
            b.parent = arm.edit_bones["Root"]
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh = bpy.data.meshes.new("Rider")
    p, n = np.concatenate(m.p), np.concatenate(m.n)
    mesh.from_pydata((p * flip).tolist(), [], [f[::-1] for f in m.faces])
    for name in ("Rider", "RiderHair", "RiderLens"):
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        mat.use_backface_culling = False
        mesh.materials.append(mat)
    mesh.polygons.foreach_set("material_index", m.slot)
    mesh.polygons.foreach_set("use_smooth", [True] * len(m.faces))
    marks = np.concatenate(m.marks)
    corner = np.concatenate([f[::-1] for f in m.faces])
    uv = np.concatenate([(c / SHEET if s != 1 else c)[::-1] for c, s in zip(m.uv, m.slot)])
    # The glTF export changes v to 1 - v, so v is upside down here and right in the file and in Unreal.
    # Vertex colours can change in the import (sRGB), so the exact values are in UV maps:
    # Ripple = (ripple amount, metres along the cloth), Air = (metres across, inflate amount).
    for name, a, b in (("UVMap", uv[:, 0], uv[:, 1]), ("Ripple", marks[corner, 0], marks[corner, 1]), ("Air", marks[corner, 2], marks[corner, 3])):
        layer = mesh.uv_layers.new(name=name)
        layer.data.foreach_set("uv", np.stack([a, 1 - b], 1).ravel())
    mesh.validate()
    mesh.normals_split_custom_set_from_vertices((n * flip).tolist())
    obj = bpy.data.objects.new("RiderMesh", mesh)
    scene.collection.objects.link(obj)
    j, w = np.concatenate(m.j), np.concatenate(m.w)
    for index, (name, _, _) in enumerate(Bones):
        group = obj.vertex_groups.new(name=name)
        use = np.argwhere((j == index) & (w > 0.002))
        for v, k in use:
            group.add([int(v)], float(w[v, k]), "ADD")
    obj.parent = rig
    obj.modifiers.new("Rider", "ARMATURE").object = rig
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_skins=True, export_animations=False, export_morph=False,
                              export_influence_nb=4, export_all_influences=False, export_texcoords=True, export_normals=True, export_tangents=False,
                              export_materials="EXPORT", export_def_bones=False, export_rest_position_armature=True, export_yup=True)
    return sum(len(f) - 2 for f in m.faces), p


# ---------------------------------------------------------------- Everything

def settle(tool, work, cloth, field, bend, plan, gravity):
    """Lets the cloth hang: first the 2 cm grid, then finer. Plan: steps for each size."""
    level = []
    for k, steps in enumerate(plan):
        cloth = cloth.finer()
        spacing = STEP / 2 ** (k + 1)
        if k and "free" in cloth.data:
            cloth.data["hold"] = np.where(cloth.data["free"] > 0.01, 0, cloth.data["hold"])
        cloth.p += rng.normal(0, 0.0012 / 2 ** k, cloth.p.shape) * (cloth.data["hold"][:, None] < 0.5)
        drape(tool, work, cloth, field, steps, bend * 2 ** k, cloth.data["room"], cloth.data["hold"] > 0.99, gravity=gravity, thick=min(0.011, spacing * 0.9) if k else 0.012)
        level.append(cloth)
    return level


def cloth_step(tool, work, quick):
    """The three sewn garments: far, near and fine meshes."""
    plan = [900, 240, 60] if quick else [1500, 700, 420]
    made = {}
    trousers = trousers_pattern()
    trousers.data["hold"] = np.zeros(len(trousers.p))
    trousers.data["hold"][trousers.waist] = 1
    for end in trousers.ends:
        trousers.data["hold"][end] = 1    # The elastic holds the leg on the boot, so the cloth stacks above it.
    trousers.data["room"] = np.full(len(trousers.p), 0.006)
    made["trousers"] = (trousers, settle(tool, work, trousers, body_field(BODY + BOOTS), 9, plan, 3.5))
    print("trousers hang", flush=True)
    jacket = jacket_pattern()
    jacket.data["hold"] = np.zeros(len(jacket.p))
    for part in (jacket.collar, jacket.hem, jacket.seams["cuff_l"], jacket.seams["cuff_r"]):
        jacket.data["hold"][part] = 1
    jacket.data["room"] = np.full(len(jacket.p), 0.009)
    # The trousers are below the jacket: a wider body at the hips.
    wide = [(part, a, b, ra + 0.012, rb + 0.022) if part in ("Pelvis", "UpperLegL", "UpperLegR") else (part, a, b, ra, rb) for part, a, b, ra, rb in BODY]
    # One smooth shape over both thighs, so that the jacket hangs from the hips and does not follow the body.
    field = body_field(wide + [("Pelvis", (-0.022, -0.085, -0.035), (-0.022, 0.085, -0.035), 0.126, 0.126)])
    # The first soft lumps: without them the smooth back stays smooth.
    seed = noise2((64, 64), 6, 21, 2)
    n = normals(jacket.p, jacket.q)
    lump = seed[(jacket.info[:, 4] * 63).astype(int), (jacket.info[:, 2] * 63 + 20 * jacket.info[:, 0]).astype(int) % 64]
    jacket.p += n * (0.022 * (0.6 + lump) * (1 - jacket.data["hold"]))[:, None]
    jacket.p[jacket.hem] = push_out(jacket.p[jacket.hem], field, 0.030)
    # The cord in the hem holds it at the hips while the folds come. After that the hem is free.
    jacket.data["free"] = np.zeros(len(jacket.p))
    jacket.data["free"][jacket.hem] = 1
    made["jacket"] = (jacket, settle(tool, work, jacket, field, 9, plan, 2.0))
    print("jacket hangs", flush=True)
    hood = hood_pattern()
    hood.data["hold"] = np.zeros(len(hood.p))
    hood.data["hold"][hood.neck + hood.ends] = 1
    hood.data["room"] = np.full(len(hood.p), 0.004)
    over = [(part, a, b, ra + 0.030, rb + 0.030) if part == "Torso" else (part, a, b, ra + 0.03, rb + 0.03) for part, a, b, ra, rb in BODY[:5]]
    made["hood"] = (hood, settle(tool, work, hood, body_field(over), 30, [max(120, s // 5) for s in plan], 2.0))
    print("hood hangs", flush=True)
    return made


def build(made, d):
    """d = 1: near model. d = 2: far model, with half of the points on each side."""
    m = Mesh()
    fine = []
    for name, (pattern, level) in made.items():
        if name in os.environ.get("RIDER_HIDE", ""):   # To look below the jacket.
            continue
        count = len(pattern.p)
        coarse_p = level[0].p[:count]   # The first points of the finer grid are the points of the pattern.
        if name == "jacket":
            w, marks = jacket_weights(pattern, coarse_p), jacket_marks(pattern, coarse_p)
        elif name == "trousers":
            w, marks = trouser_weights(pattern, coarse_p), trouser_marks(pattern)
        else:
            w = hood_weights(pattern)
            back = pattern.info[:, 3]
            marks = np.stack([0.5 * back * pattern.info[:, 0], pattern.info[:, 0] * 0.2, pattern.info[:, 1] * 0.3, 0 * back], 1)
        if d == 2:
            m.add(name, level[-1].p[:count], pattern.q, pattern.uv, w, marks)
            continue
        # Weights of the near grid: the mean of the points of the pattern, then the four strongest.
        full = np.zeros((count, len(Bones)))
        for k in range(4):
            full[np.arange(count), w[0][:, k]] += w[1][:, k]
        c = pattern.finer()
        helper = Cloth()
        helper.p, helper.q, helper.rest, helper.uv, helper.panel, helper.data = pattern.p, pattern.q, pattern.rest, pattern.uv, pattern.panel, {"w": full, "m": marks}
        helper = helper.finer()
        mixed = helper.data["w"]
        order = np.argsort(-mixed, axis=1)[:, :4]
        best = np.take_along_axis(mixed, order, 1)
        w = (order, best / best.sum(1, keepdims=True))
        p = level[-1].p[:len(c.p)]
        m.add(name, p, c.q, c.uv, w, helper.data["m"])
        # Normal and tangents of the near grid on all points of the fine grid.
        n = normals(p, c.q)
        tu, tv = tangents(p, c.q, c.uv)
        carry = Cloth()
        carry.p, carry.q, carry.rest, carry.uv, carry.panel, carry.data = p, c.q, c.rest, c.uv, c.panel, {"n": n, "t": unit(tu), "b": unit(tv)}
        for _ in range(len(level) - 1):
            carry = carry.finer()
        carry.p = level[-1].p
        fine.append(carry)
    add_head(m, d)
    add_boots(m, d)
    add_gloves(m, d)
    add_scarf(m, d)
    add_hair(m, d)
    return m, fine


def main():
    words = [w for w in sys.argv[1:] if not w.startswith("-")]
    quick, again = "--quick" in sys.argv, "--same-cloth" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory() as temporary:
        work = words[0] if words else temporary
        os.makedirs(work, exist_ok=True)
        tool = os.path.join(work, "rider_tool")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O3", "-Wall", "-Wextra", "-Wshadow", os.path.join(HERE, "rider_tool.cpp"), "-o", tool], check=True)
        read_bones(tool)
        INDEX.update({name: k for k, (name, _, _) in enumerate(Bones)})
        store = os.path.join(work, "cloth.pickle")
        if again and os.path.exists(store):
            import pickle
            with open(store, "rb") as f:
                made = pickle.load(f)   # Our own file from the run before.
        else:
            made = cloth_step(tool, work, quick)
            import pickle
            with open(store, "wb") as f:
                pickle.dump(made, f)
        near, fine = build(made, 1)
        far, _ = build(made, 2)
        bend, hollow, light = bake(tool, work, fine, PIXELS)
        color, normal, rough = finish_sheet(paint_sheet(PIXELS), bend, hollow, light)
        save("rider_color.jpg", color)
        save("rider_normal.jpg", normal, 92)
        save("rider_rough.jpg", rough, 85)
        hair, mask = paint_hair()
        save("hair_color.jpg", hair)
        save("hair_mask.jpg", mask, 92)
        save("weave_normal.jpg", paint_weave(), 92)
        tris, p = export(near, os.path.join(OUT, "rider.glb"))
        low, _ = export(far, os.path.join(OUT, "rider_lod1.glb"))
        info = {"triangles": tris, "lod1_triangles": low, "bones": len(Bones), "parts": near.report, "lod1_parts": far.report,
                "min": [round(v * 100, 2) for v in p.min(0).tolist()], "max": [round(v * 100, 2) for v in p.max(0).tolist()], "slots": ["Rider", "RiderHair", "RiderLens"]}
        with open(os.path.join(OUT, "rider.json"), "w", encoding="utf-8") as f:
            json.dump(info, f, indent=1)
        print(json.dumps(info))


if __name__ == "__main__":
    main()
