#!/usr/bin/env python3
"""Makes the far mountains: real ground from build.py, then erosion by water, rock layers, avalanches and wind.

Usage: python3 Scripts/terrain/mountains.py --cache FOLDER [--course 0,1,2,3,4] [--steps streams,rock,snow,write]
Needs numpy, scipy, pillow, numba and a C++ compiler. The cache folder keeps the elevation tiles and the results of each step.
Run it after build.py, and after a change of the sun in CourseSky.cpp (the pictures contain the shadows of the mountains).

Writes for each course:
- Source/SnowboardSupercross/MountainData.h: the shape, as a mesh with small triangles where a player can see them.
- Art/textures/mountain_<n>_a.jpg (direction of the surface, snow) and mountain_<n>_b.jpg (ice, open sky, sun).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import build  # noqa: E402
import erosion as E  # noqa: E402
import peaks_mesh  # noqa: E402
from courses import COURSES  # noqa: E402
from tiles import Ground  # noqa: E402

SOURCE = os.path.join(ROOT, "Source", "SnowboardSupercross")
X0, Y0, SIZE = -6400.0, -10240.0, 20480.0  # The map. Mountains.h has the same numbers.
HOLE = 160.0     # Nearer to the centre line, the ground is the one of CourseData.h.
MAP = 2048       # Points of the pictures in each direction.
smooth = E.smooth

# What makes one course different: lift = metres that the rock rises in one step, steep = slope that hard rock can have,
# wind = direction the wind blows to (degrees from downhill, to the right), tall = height of the relief,
# peaks and spurs = height of extra summits and side ridges, snow = metres of new snow.
STYLE = [
    dict(lift=26, tall=1.0, wind=70, snow=1.0, spurs=420, peaks=420, seed=11),
    dict(lift=24, tall=1.0, wind=100, snow=1.0, spurs=420, peaks=300, seed=23),
    dict(lift=28, tall=1.0, wind=-60, snow=1.0, spurs=420, peaks=380, seed=37),
    dict(lift=30, tall=1.0, wind=110, snow=1.0, spurs=420, peaks=620, seed=41),
    dict(lift=28, tall=1.0, wind=80, snow=1.0, spurs=420, peaks=480, seed=59),
]


def say(text):
    print(f"[{time.strftime('%H:%M:%S')}] {text}", flush=True)


class Near:
    """The ground beside the course from the C++ code."""

    def __init__(self, index):
        with tempfile.TemporaryDirectory() as folder:
            tool = os.path.join(folder, "far_dump")
            subprocess.run(["c++", "-std=c++20", "-O2", "-DNO_MOUNTAINS", "-I" + SOURCE, os.path.join(HERE, "far_dump.cpp"), "-o", tool], check=True)
            text = subprocess.run([tool, str(index)], check=True, capture_output=True, text=True).stdout.split()
        values = np.array(text, float)
        self.length, self.end, self.sea = values[:3]
        table = values[3:3 + 2 * 2049].reshape(-1, 2)
        self.x = X0 + 10.0 * np.arange(2049)
        self.centre, self.level = table.T
        self.side = values[3 + 2 * 2049:].reshape(-1, 161)
        self.first = int(np.searchsorted(self.x, -800))
        self.hole_end = 40 * np.ceil((self.end + 36) / 40)

    def off(self, x, y):
        """Distance from the centre line. Its bends fade in the distance, as in Slope::FarLine."""
        middle = np.interp(x, self.x, self.centre)
        off = y - middle
        for _ in range(8):
            off = y - middle * build.bend_fade(off)
        return off

    def height(self, x, y):
        """The mountains of CourseData.h, up to 800 m from the course."""
        from scipy.ndimage import map_coordinates
        i = (x - self.x[self.first]) / 10
        j = (y - np.interp(x, self.x, self.centre)) / 10 + 80
        return map_coordinates(self.side, [i, j], order=1, mode="nearest")

    def away(self, x, off):
        """Metres outside the hole for the course."""
        return np.maximum(np.maximum(np.abs(off) - HOLE, 0), np.maximum(-HOLE - x, x - self.hole_end))


def axes(cell):
    n = int(SIZE / cell)
    return X0 + cell * (np.arange(n) + 0.5), Y0 + cell * (np.arange(n) + 0.5)


def real_ground(index, near, cache):
    """The real ground on a 10 m grid, with the valley of OpenValley() in Course.h."""
    course = COURSES[index]
    b = build.Builder(course, cache)
    b.build()
    lat, lon, azimuth = course["place"]
    b.wide = Ground(cache, lat, lon, azimuth, 12, 19500 * course["shrink"])
    x, y = np.meshgrid(*axes(10.0), indexing="ij")
    off = near.off(x, y)
    # The tiles with small points reach about 5 km. No hard change to the others.
    reach = (b.end + 1000) + 900
    part = smooth((reach - np.hypot(x, y)) / 900)
    z = b.ground(x, off, 24, wide=True)
    use = part > 0
    z[use] += (b.ground(x[use], off[use], 9) - z[use]) * part[use]
    if near.sea < 0:
        end = near.length + 160
        crest = np.interp(np.minimum(x, end), near.x, near.level)
        right = y - np.interp(x, near.x, near.centre) - 170
        down = np.maximum(0, x - end) * smooth((right + 170 + 4200) / 4000)
        away = np.hypot(np.maximum(0, right), down)
        fall = crest - 0.66 * away
        wall = np.maximum(0, z - crest) * (1 - smooth(away / (320 + 2700 * down / (down + np.maximum(0, right) + 1))))
        opened = np.minimum(z, np.maximum(fall + wall, near.sea - 260))
        z = np.where(away > 0, opened + (z - opened) * smooth((away - 2600) / 3000), z)
    return z, x, y, off


def streams(index, near, cache):
    """Real mountains that become higher and are cut by streams, in cells of 10 m."""
    style = STYLE[index]
    ground, x, y, off = real_ground(index, near, cache)
    away = near.away(x, off)
    beside = near.height(x, y)
    beside += (E.blur(beside, 7) - beside) * smooth(away / 60)  # Without the edges of its large triangles.
    free = smooth(away / 220)
    say(f"real ground: {ground.min():.0f} to {ground.max():.0f} m, difference at the course {np.abs(ground - beside)[away <= 0].mean():.1f} m")
    # Higher relief, but not beside the course and not in the valleys.
    far = smooth((away - 200) / 2200)
    base = E.blur(ground, 130)
    ground = ground + (style["tall"] - 1) * far * (ground - base)
    # The elevation data is soft here, so more summits and gaps break the long crests.
    rise10 = smooth((ground - E.blur(ground, 280) + 260) / 620)
    ground = ground + style["peaks"] * far * rise10 * (E.noise(2048, 2048, 10.0, 2100, 2100, 3, style["seed"] + 70, True) - 0.42)
    # Spurs and side valleys. Streams need them on a side that is flat in the soft data.
    ground = ground + style["spurs"] * free * (0.25 + 0.75 * rise10) * (E.noise(2048, 2048, 10.0, 900, 900, 4, style["seed"] + 71, True) - 0.45)
    ground = beside * (1 - free) + ground * free
    layers = E.Layers(style["seed"], 40, 150)

    def coarse(z, cell):
        k = int(cell / 10)
        n = len(z) // k
        return z.reshape(n, k, n, k).mean((1, 3))

    wanted = coarse(ground, 40)
    high = smooth((wanted - E.blur(wanted, 70) + 260) / 620)
    z = wanted.astype(np.float32)
    for cell, steps in ((40, 60), (20, 26), (10, 9)):
        if cell != 40:
            z = E.grow(z, 2).astype(np.float32)
        n = len(z)
        px, py = np.meshgrid(*axes(cell), indexing="ij")
        target = coarse(ground, cell)
        fixed = coarse(away, cell) <= 0
        border = np.ones_like(fixed)
        border[1:-1, 1:-1] = False
        fixed |= border  # The water leaves the map here.
        open_part = coarse(free, cell).astype(np.float32)
        rise = np.clip(E.grow(high, int(40 / cell)) if cell != 40 else high, 0, 1)
        wide = 700 / cell
        z += (0.8 * cell * E.noise(n, n, cell, 9 * cell, 9 * cell, 3, style["seed"] + cell, False)) * open_part
        goal = E.blur(target, wide)
        # Some massifs are of firm rock with strong layers, others are not.
        firm = 0.95 + 0.32 * E.noise(n, n, cell, 1300, 1300, 3, style["seed"] + 60, False) + 0.22 * E.noise(n, n, cell, 260, 260, 3, style["seed"] + 63, False)
        strong = smooth(0.35 + 1.5 * E.noise(n, n, cell, 1700, 1700, 2, style["seed"] + 61, False))
        fold = 70 * E.noise(n, n, cell, 2300, 2300, 2, style["seed"] + 62, False)
        lift = style["lift"] * (0.12 + 0.88 * rise) * open_part * (cell / 40)
        # Beside the course the streams must not cut down to the far valley: the course would stand on a thin wall.
        gap = np.maximum(coarse(away, cell), 0)
        floor, hold = target - 15 - 0.4 * gap, 1 - smooth((gap - 900) / 1600)
        for step in range(steps):
            z[fixed] = target[fixed]
            order, down, area = E.rivers(z, fixed, cell, step)
            if cell == 40:
                limit = 1.25 * firm
            else:
                limit = (firm * (1.0 + 0.8 * strong * layers.read(layers.hard, E.bent_height(px, py, z) + fold))).astype(np.float32)
            E.carve(z, order, down, area, cell, style["lift"] * (cell / 40) / 60.0, lift.astype(np.float32), limit)
            z += (0.2 * (goal - E.blur(z, wide)) * open_part).astype(np.float32)
            z += E.blur(np.maximum(floor - z, 0) * hold, 110 / cell).astype(np.float32)  # Soft: the gullies stay.
            z = np.maximum(z, floor - 25 - 0.3 * gap - 3000 * (1 - hold)).astype(np.float32)
        size, far_to = {40: (1100, 170), 20: (420, 65), 10: (150, 11)}[cell]
        z = E.bend(z, cell, size, far_to, style["seed"] + 64 + cell, open_part)
        say(f"streams at {cell} m: {z.min():.0f} to {z.max():.0f} m, middle slope {np.median(np.hypot(*E.slope_of(z, cell))):.2f}")

    return dict(z=z, beside=beside, free=free, away=away, strong=strong, fold=fold, firm=firm)


def rock(index, z, beside, free, away, strong, fold, firm):
    """The last grid has cells of 5 m: ribs, cliffs along the layers, towers and small gullies."""
    style, cell = STYLE[index], 5
    layers = E.Layers(style["seed"], 40, 150)
    fine = E.Layers(style["seed"] + 1, 9, 34)
    z = E.grow(z, 2).astype(np.float32)
    n = len(z)
    px, py = np.meshgrid(*(v.astype(np.float32) for v in axes(cell)), indexing="ij")
    open_part = E.grow(free, 2).astype(np.float32)
    fixed = E.grow(away, 2) <= 0
    steep = smooth((np.hypot(*E.slope_of(E.blur(z, 5), cell)) - 0.45) / 0.45).astype(np.float32) * open_part
    z += 26 * steep * (E.noise(n, n, cell, 130, 130, 4, style["seed"] + 5, True) - 0.5)
    # Towers and teeth on the crests.
    crest = smooth((z - E.blur(z, 14) - 12) / 40) * steep
    z += 55 * crest * smooth(2.2 * E.noise(n, n, cell, 260, 260, 2, style["seed"] + 6, False) + 0.4) * (E.noise(n, n, cell, 75, 75, 3, style["seed"] + 7, True) - 0.35)
    strong, fold, firm = (E.grow(v, 2) for v in (strong, fold, firm))
    for table, part in ((layers, 0.8), (fine, 0.9)):
        z += part * steep * (0.2 + 0.8 * strong) * table.read(table.move, E.bent_height(px, py, z) + fold)
    for step in range(4):
        order, down, area = E.rivers(z, fixed, cell, 50 + step)
        q = E.bent_height(px, py, z) + fold
        hard = np.maximum(layers.read(layers.hard, q), 0.8 * fine.read(fine.hard, q)) * (0.4 + 0.6 * strong)
        limit = (firm * (1.28 + 2.6 * hard + 1.1 * crest)).astype(np.float32)
        if step == 0:
            z = E.bend(z, cell, 60, 5, style["seed"] + 65, open_part)
            continue
        E.carve(z, order, down, area, cell, 0.016, np.zeros_like(z), limit)
    rest = E.grow(beside, 2)
    z = (rest * (1 - open_part) + z * open_part).astype(np.float32)
    say(f"rock at {cell} m: {z.min():.0f} to {z.max():.0f} m, middle slope {np.median(np.hypot(*E.slope_of(z, cell))):.2f}")
    return z, area.reshape(n, n)


def sun_of(index):
    """Direction to the sun (map axes) and its height in degrees, from CourseSky.cpp."""
    with open(os.path.join(SOURCE, "CourseSky.cpp"), encoding="utf-8") as file:
        rows = re.findall(r"^\t\t\{([\d.-]+), ([\d.-]+), [\d.]+f, FLinearColor", file.read(), re.M)
    height, turn = map(float, rows[index])
    return (np.cos(np.radians(turn)), np.sin(np.radians(turn))), height


def snow(index, near, z, area):
    """Snow falls, the wind moves it, and it slides from each place that is too steep. Returns the pictures of the surface."""
    style, cell = STYLE[index], 5.0
    n = len(z)
    px, py = np.meshgrid(*(v.astype(np.float32) for v in axes(cell)), indexing="ij")
    turn = np.radians(style["wind"])
    wind = np.array([np.cos(turn), np.sin(turn)])
    low, top = np.percentile(z, 5), np.percentile(z, 99.7)
    high = smooth((z - low) / (top - low)).astype(np.float32)
    calm = E.shelter(E.blur(z, 1.5), cell, wind)
    # New snow in metres: more in the height. The wind takes it from open ridges and drops it behind them.
    fall = style["snow"] * (1.0 + 2.2 * high) * (1 + 1.5 * smooth((calm + 0.25) / 0.7) - 0.75 * smooth((-0.30 - calm) / 0.5))
    soft = E.blur(z, 1.2)
    a, b = E.slope_of(soft, cell)
    steep = np.degrees(np.arctan(np.hypot(a, b)))
    # Rough rock holds a little more in some places than in others.
    steep += 7 * E.noise(n, n, cell, 60, 60, 4, style["seed"] + 80, False)
    # High in the mountains, wet storm snow sticks to steeper faces.
    steep -= 6 * high
    hold = 9.0 * (1 - smooth((steep - 26) / 14)) + 1.6 * (1 - smooth((steep - 36) / 9)) + 0.45 * (1 - smooth((steep - 44) / 10))
    # Gullies collect snow.
    deep = E.hollow(z, cell)
    hold = (hold + 1.8 * smooth((deep - 0.10) / 0.25) * (1 - smooth((steep - 56) / 8))).astype(np.float32)
    order = np.argsort(soft, axis=None).astype(np.int32)
    lies = E.slide(soft, fall.astype(np.float32), order, hold, cell)
    # A cornice hangs on the side of a ridge that is away from the wind.
    edge = smooth((E.blur(z, 1) - E.blur(z, 6) - 3) / 8) * smooth((-(a * wind[0] + b * wind[1]) - 0.1) / 0.4)
    lies = np.maximum(lies, 2.5 * edge * (steep < 60))
    del edge, fall, hold
    cover = smooth((E.blur(lies, 0.5) - 0.12) / 0.42).astype(np.float32)
    # For the picture: a slow change with the depth. The material adds its cracks and ledges, and cuts it into a sharp border.
    depth = np.clip(E.blur(lies, 0.4) / 1.1, 0, 1) ** 0.6
    shown = z + E.blur(np.minimum(lies, 6), 1.5) * cover
    say(f"snow: {cover[near_part(px, py, near)].mean() * 100:.0f} % of the mountains near the course, {cover[high > 0.8].mean() * 100:.0f} % of the summits, "
        f"{(cover * (steep > 50))[steep > 50].mean() * 100:.0f} % on more than 50 degrees")

    # Ice: water comes out of the rock where much of it flows, and in the dark hollows below hard layers.
    wet = smooth((np.log10(E.blur(area, 1)) - 3.3) / 1.0) * smooth((steep - 47) / 9)
    seep = smooth((E.noise(n, n, cell, 26, 26, 2, style["seed"] + 90, True) - 0.62) / 0.2) * smooth((E.noise(n, n, cell, 420, 420, 2, style["seed"] + 91, False) - 0.05) / 0.2)
    ice = np.clip(wet + 0.9 * seep * smooth((steep - 54) / 8) * smooth((deep - 0.03) / 0.12), 0, 1) * (1 - 0.7 * cover)
    toward, height = sun_of(index)
    lit = E.sun_part(shown, cell, toward, height)
    return dict(z=shown, cover=cover, snow=depth.astype(np.float32), ice=ice.astype(np.float32), open=(1 - deep).astype(np.float32), lit=lit.astype(np.float32))


# ---------------------------------------------------------------- Files

def tables():
    """The points of the pictures for each 640 m, from Mountains.h."""
    with open(os.path.join(SOURCE, "Mountains.h"), encoding="utf-8") as file:
        text = file.read()
    found = [np.array(re.findall(r"\d+", re.search(name + r"\[32\] = \{(.*?)\}", text, re.S)[1]), float) for name in ("Along", "Across")]
    assert all(len(v) == 32 and v.sum() == MAP for v in found)
    return found


def picture_axis(sizes, first):
    """Place and size (metres) of each point of a picture."""
    border = np.concatenate([[0], np.cumsum(sizes)])
    middle = np.arange(MAP) + 0.5
    place = np.interp(middle, border, first + 640.0 * np.arange(33))
    return place, 640.0 / sizes[np.searchsorted(border, middle, side="right") - 1]


def shrink(field, x, y, size_x, size_y):
    """The field at the points of a picture. A large point gets the average of its area."""
    from scipy.ndimage import map_coordinates
    out = np.zeros((MAP, MAP), np.float32)
    size = np.sqrt(np.maximum(size_x[:, None], 5) * np.maximum(size_y[None], 5))
    level = np.clip(np.log2(size / 5.0), 0, 3.999)
    small = field
    for k in range(5):
        weight = np.clip(1 - np.abs(level - k), 0, 1)
        use = weight > 0
        if use.any():
            cell = 5.0 * 2**k
            i, j = np.nonzero(use)
            out[use] += weight[use] * map_coordinates(small, [((x[i] - X0) / cell - 0.5).astype(np.float32), ((y[j] - Y0) / cell - 0.5).astype(np.float32)],
                                                      order=1, mode="nearest", output=np.float32)
        n = len(small) // 2
        small = small.reshape(n, 2, n, 2).mean((1, 3))
    return out


def pictures(index, made):
    """The two pictures of the surface. Left to right is X, top to bottom is Y."""
    from PIL import Image
    along, across = tables()
    (x, size_x), (y, size_y) = picture_axis(along, X0), picture_axis(across, Y0)
    a, b = E.slope_of(made["z"], 5.0)
    long = np.sqrt(1 + a * a + b * b)
    normal = np.stack([shrink(v, x, y, size_x, size_y) for v in (-a / long, -b / long, 1 / long)])
    normal /= np.sqrt((normal**2).sum(0))
    (sx, sy), up = sun_of(index)
    up = np.radians(up)
    facing = np.clip(normal[0] * np.cos(up) * sx + normal[1] * np.cos(up) * sy + normal[2] * np.sin(up), 0, 1)
    # The sun is about 3 times as strong as the sky. The far meshes get no shadows from the engine, so the colour becomes darker.
    lit = shrink(made["lit"], x, y, size_x, size_y)
    shade = (1 + 3 * lit * facing) / (1 + 3 * facing)
    first = np.stack([normal[0] * 0.5 + 0.5, normal[1] * 0.5 + 0.5, shrink(made["snow"], x, y, size_x, size_y)], -1)
    second = np.stack([shrink(made["ice"], x, y, size_x, size_y), shrink(made["open"], x, y, size_x, size_y), shade], -1)
    for name, image, quality in (("a", first, 90), ("b", second, 82)):
        path = os.path.join(ROOT, "Art", "textures", f"mountain_{index}_{name}.jpg")
        bytes_ = (np.clip(image, 0, 1) * 255 + 0.5).astype(np.uint8).transpose(1, 0, 2)
        Image.fromarray(bytes_).save(path, quality=quality, subsampling=0, optimize=True)
        say(f"{path}: {os.path.getsize(path) / 1e6:.1f} MB")


def mesh(index, near, z, triangles):
    """The text for MountainData.h with about the wanted number of triangles."""
    from scipy.ndimage import map_coordinates
    n = 2048
    cell = 10.0
    lattice_x, off = np.meshgrid(X0 + cell * np.arange(n + 1), Y0 + cell * np.arange(n + 1), indexing="ij")
    y = off + np.interp(lattice_x, near.x, near.centre) * build.bend_fade(off)
    fine = E.blur(z, 0.8)
    height = map_coordinates(fine, [(lattice_x - X0) / 5 - 0.5, (y - Y0) / 5 - 0.5], order=1, mode="nearest")
    away = near.away(lattice_x, off)
    inside = away <= 0
    beside = near.height(lattice_x, y)
    height = beside + (height - beside) * smooth(away / 40)
    # The border goes down, so that no thin edge stands in the air.
    for edge in (height[:1], height[-1:], height[:, :1], height[:, -1:]):
        edge -= 900
    # A player sees a mountain from the course, looking downhill. Hidden places and places behind the start need less detail.
    small = z[:4096, :4096].reshape(1024, 4, 1024, 4).max((1, 3))
    view = np.zeros_like(small, dtype=np.uint8)
    for at in np.linspace(0, near.length, 13):
        c, h = np.interp(at, near.x, near.centre), np.interp(at, near.x, near.level)
        for side in (-60, 60):
            view |= peaks_mesh.seen(small, 20.0, (X0, Y0), (at, c + side, h + 16), 2400, 15.0, 900)
    from scipy.ndimage import maximum_filter
    view = maximum_filter(view, 5)
    view = np.pad(view.repeat(2, 0).repeat(2, 1), ((0, 1), (0, 1)), mode="edge")
    say(f"a player can see {view.mean() * 100:.0f} % of the map")
    distance = np.hypot(np.maximum(0, np.maximum(-lattice_x, lattice_x - near.length)), np.abs(off))
    allowed = 0.6 + 0.0022 * distance
    allowed = np.where(view > 0, allowed, 4 * allowed + 4)
    allowed *= 1 + 1.5 * smooth((-lattice_x - 200) / 900)
    scale = (1 / allowed).astype(np.float32)
    q = np.round(height / 0.25).astype(np.int64)
    # Near the hole, small triangles fit to the ground beside the course.
    out = np.maximum(np.maximum(np.abs(off) - HOLE, -HOLE - lattice_x), lattice_x - near.hole_end)
    border = np.abs(out) < 11
    need = peaks_mesh.errors(height.astype(np.float32), np.where(out < -30, 0, scale).astype(np.float32), 64, border)
    low, high = 0.05, 60.0
    for _ in range(14):
        limit = (low * high) ** 0.5
        bits, values, count = peaks_mesh.walk(q, need, limit, inside)
        low, high = (limit, high) if count > triangles else (low, limit)
    say(f"{count} triangles, {len(values)} points, {limit:.2f} of the allowed error")
    return (f"\t{{{near.hole_end:.0f},\n" + peaks_mesh.lines(peaks_mesh.bit_text(bits)) + ",\n" + peaks_mesh.lines(peaks_mesh.height_text(values)) + "}")


def near_part(px, py, near):
    return (np.abs(py) < 3000) & (px > -1500) & (px < near.end + 4000)


def write_header(cache):
    texts = []
    for index in range(len(COURSES)):
        path = os.path.join(cache, f"mountain_{index}_mesh.txt")
        if not os.path.exists(path):
            raise SystemExit(f"Course {index} has no mountains yet, so MountainData.h was not written")
        with open(path) as file:
            texts.append(f"\t// {COURSES[index]['name']}\n" + file.read())
    path = os.path.join(SOURCE, "MountainData.h")
    with open(path, "w") as file:
        file.write("#pragma once\n\n// Made by Scripts/terrain/mountains.py. Do not edit this file. Mountains.h reads it.\n"
                   "// The ground uses public elevation data: see assets/CREDITS.md.\n\n"
                   "namespace RiderSim::Slope\n{\ninline const MountainText MountainTexts[] = {\n" + ",\n".join(texts) + "};\n}\n")
    say(f"{path}: {os.path.getsize(path) / 1024:.0f} KB")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--cache", required=True)
    p.add_argument("--course", default="0,1,2,3,4")
    p.add_argument("--steps", default="streams,rock,snow,write")
    p.add_argument("--triangles", type=int, default=205000)
    o = p.parse_args()
    for index in map(int, o.course.split(",")):
        near = Near(index)
        say(COURSES[index]["name"])
        path = os.path.join(o.cache, f"mountain_{index}_%s.npz")
        if "streams" in o.steps:
            np.savez(path % "streams", **streams(index, near, o.cache))
        if "rock" in o.steps:
            z, area = rock(index, **np.load(path % "streams"))
            np.savez(path % "rock", z=z, area=area)
        if "snow" in o.steps:
            stone = np.load(path % "rock")
            np.savez(path % "snow", **snow(index, near, stone["z"], stone["area"]))
        if "write" in o.steps:
            made = dict(np.load(path % "snow"))
            pictures(index, made)
            with open((path % "mesh").replace(".npz", ".txt"), "w") as file:
                file.write(mesh(index, near, made["z"], o.triangles))
    if "write" in o.steps:
        write_header(o.cache)


if __name__ == "__main__":
    main()
