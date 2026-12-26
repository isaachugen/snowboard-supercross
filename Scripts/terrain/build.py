#!/usr/bin/env python3
"""Makes Source/SnowboardSupercross/CourseData.h from real elevation tiles and the designs in courses.py.

Usage: python3 Scripts/terrain/build.py --cache FOLDER [--out FILE] (needs numpy, scipy, pillow)
The tiles stay in the cache folder. Do not put that folder in the repository.

Steps for each course:
1. Find the valley or ridge line in the real ground, and make a smooth centre line from it.
2. Give that line the designed steepness. The change fades to zero in the far mountains.
3. Push the real side walls apart to make room for the rideable floor.
4. Add gullies, spines, ledges and headwalls, then fine snow and rock detail.
5. Smooth the riding lines, make a flat approach at each ramp, and remove each uphill part.
6. Write a 4 m grid of the course and one coarse mesh of all the mountains around it.
"""
import argparse
import os

import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates

from courses import COURSES
from tiles import Ground

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Source", "SnowboardSupercross", "CourseData.h")

CELL = 4.0             # Course.h uses the same numbers.
NEAR_X0 = -32.0
NEAR_HALF = 112.0      # The fine grid covers this much on each side of the centre line.
RUNOUT = 640           # The valley floor after the finish, where the rider slows down.
WORK_X0, WORK_AFTER, WORK_HALF = -400.0, 800.0, 400.0
NEAR_UNIT, FAR_UNIT = 0.01, 0.25  # Metres for one step of a stored number.
FAR_INNER = [-88, -66, -44, -22, 0, 22, 44, 66, 88]


def far_side():
    """Columns of the far mesh on one side. The spacing grows with the distance."""
    out = [110.0]
    while out[-1] < 7500:
        out.append(round(out[-1] + max(9, 0.052 * (out[-1] - 20))))
    return out


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def curve(points, x):
    p = np.array(points, float)
    return PchipInterpolator(p[:, 0], p[:, 1])(np.clip(x, p[0, 0], p[-1, 0]))


class Noise:
    """Soft random hills between about -1 and 1, with a different size in each direction."""

    def __init__(self, seed):
        self.random = np.random.default_rng(seed)

    def __call__(self, x, y, size_x, size_y):
        lattice = self.random.normal(0, 0.62, (256, 256))
        return map_coordinates(lattice, [(x / size_x + 90) % 255, (y / size_y + 90) % 255], order=3, mode="grid-wrap")


def centre_line(course, ground, x):
    """Y of the centre line in the frame of `ground`. Follows the real form, with bends that a rider can take."""
    across = np.arange(-190, 191, 10.0)
    s = course["shrink"]
    z = ground(*np.meshgrid(x * s + course.get("begin", 0), across * s, indexing="ij"), blur=22)
    z = z - z.mean(1, keepdims=True)
    cost = (z if course["form"] == "valley" else -z) / 40 + (across / 190) ** 4 * 2
    # The best path over all rows. A change of one column costs a little.
    total, back = cost[0] * 0.2, []
    moves = 3.0 * (across[:, None] - across[None]) ** 2 / 400
    for row in cost[1:]:
        options = total[None] + moves
        back.append(options.argmin(1))
        total = options.min(1) + row
    index = [int(total.argmin())]
    for step in reversed(back):
        index.append(int(step[index[-1]]))
    line = across[np.array(index[::-1])]

    end = course["finish"] + RUNOUT
    line = course["follow"] * (line - np.interp(0, x, line)) + np.interp(0, x, line)
    # Least squares: near the real line, few hard bends, almost straight at ramps and landings, straight at the start.
    n, step = len(x), x[1] - x[0]
    d1 = np.diff(np.eye(n), axis=0) / step
    d2 = np.diff(np.eye(n), n=2, axis=0) / step**2
    straight = np.full(n - 1, 2.0)
    middle = (x[1:] + x[:-1]) / 2
    for rx, _, length, _, _ in course["ramps"]:
        straight += 30000 * ((middle > rx - 50) & (middle < rx + length + 90))
    straight += 4e5 * ((middle < 90) | (middle > end - 60))
    near = np.where((x > 0) & (x < end), 1.0, 0.01)
    curve2 = np.full(n - 2, 3e7)
    a = np.diag(near) + d1.T @ (straight[:, None] * d1) + d2.T @ (curve2[:, None] * d2)
    return np.linalg.solve(a, near * line)


def side_distance(off, left, right):
    return np.where(off < 0, left, right)


class Builder:
    def __init__(self, course, cache):
        self.c = course
        self.noise = Noise(course["seed"])
        self.end = course["finish"] + RUNOUT
        lat, lon, azimuth = course["place"]
        s = course["shrink"]
        self.fine = Ground(cache, lat, lon, azimuth, 14, (self.end + 1000) * s + 1500)
        self.wide = Ground(cache, lat, lon, azimuth, 12, 13500 * s)
        self.x = np.arange(WORK_X0, self.end + WORK_AFTER + 1, CELL)
        self.off = np.arange(-WORK_HALF, WORK_HALF + 1, CELL)
        line = centre_line(course, self.fine, self.x)
        self.shift = np.interp(0, self.x, line)
        self.centre = line - self.shift
        self.profile()

    def real(self, x, y, blur, wide=False):
        s = self.c["shrink"]
        side = -s if self.c.get("mirror") else s
        return self.c["tall"] * (self.wide if wide else self.fine)(x * s + self.c.get("begin", 0), (y + self.shift) * side, blur * s)

    def profile(self):
        """The designed height along the centre line, and its difference from the real ground."""
        x, c = self.x, self.c
        grade = curve(c["grade"], x)
        for rx, _, length, height, _ in [] if "bank" in c else c["ramps"]:
            lip = rx + length  # Landings are steeper than the course, and the way to a ramp is a little flatter.
            grade += 0.07 * min(1, height / 14) * smooth((x - lip - 30) / 60) * smooth((lip + 250 - x) / 90)
            grade -= 0.03 * smooth((x - rx + 90) / 50) * smooth((rx - x) / 30)
        # After the finish the slope becomes a valley floor. It never goes up, so nothing looks like a wall.
        after = x - c["finish"]
        grade = np.where(after > 0, 0.035 + (grade - 0.035) * (1 - smooth(after / 180)), grade)
        grade = gaussian_filter1d(grade, 3)
        real = gaussian_filter1d(self.real(x, self.centre, 25), 25)
        start = np.interp(0, x, real)
        drop = np.concatenate([[0], np.cumsum((grade[1:] + grade[:-1]) / 2 * CELL)])
        inside = start - (drop - np.interp(0, x, drop))
        # Above the start and far after the end, use the real ground.
        change = inside - real
        first = np.searchsorted(x, -60)
        last = np.searchsorted(x, self.end + 40)
        change[:first] = change[first] * smooth((x[:first] + 400) / 340)
        change[last:] = change[last]
        self.real_line, self.change, self.zero = real, change, start
        self.target = real + change - start

    def across(self, off, x, wide):
        """Real Y offset for a game offset. The real walls move apart to make room for the floor."""
        far = np.abs(off)
        room = wide * smooth((1100 - far) / 1000)
        soft = 9.0
        inner = soft * np.logaddexp(0, (far - room) / soft) - soft * np.logaddexp(0, -room / soft)
        return np.sign(off) * inner

    def floor_width(self, off, x):
        f = np.array(self.c["floor"], float)
        left = np.interp(x, f[:, 0], f[:, 1]) + self.wobble[0](x)
        right = np.interp(x, f[:, 0], f[:, 2]) + self.wobble[1](x)
        fade = 0.35 + 0.65 * smooth((x + 400) / 380) * smooth((self.end + 600 - x) / 500)
        return np.where(off < 0, left, right) * fade

    def make_wobble(self):
        waves = []
        for _ in range(2):
            size = 5.0 if self.c["edge"] > 30 else 2.5
            values = gaussian_filter1d(self.noise.random.normal(0, 1, len(self.x)), 11)
            values *= size / values.std()
            waves.append(lambda q, v=values: np.interp(q, self.x, v))
        return waves

    def far_change(self, x, off):
        """The height change of the centre line, which fades away from the course."""
        side = 1 - smooth((np.abs(off) - 200) / 2200)
        return np.interp(x, self.x, self.change) * side

    def line_y(self, x, off):
        """Game Y. Far from the course, the bends of the centre line fade."""
        return np.interp(x, self.x, self.centre) * bend_fade(off) + off

    def ground(self, x, off, blur, wide=False):
        inner = self.across(off, x, self.floor_width(off, x))
        # Points outside the map of fine tiles come from the wide map.
        y = np.interp(x, self.x, self.centre) * bend_fade(off) + inner
        return self.real(x, y, blur, wide) + self.far_change(x, off) - self.zero

    def build(self):
        c, wall = self.c, self.c["wall"]
        self.wobble = self.make_wobble()
        x, off = np.meshgrid(self.x, self.off, indexing="ij")
        far = np.abs(off)
        width = self.floor_width(off, x)
        line = self.target[:, None]
        run = smooth((x + 260) / 220) * smooth((self.end + 420 - x) / 340)  # Where the design is active.

        side = (self.ground(x, off, 9) - line) * wall["gain"]
        beyond = np.maximum(0, far - width)
        # Low sides get a soft bank, and sides that are too steep for a rider become less steep.
        if c["form"] == "valley":
            bank = wall["least"] * beyond**2 / (1 + beyond / 90)
            keep = run * smooth((330 - far) / 200)
            side = side + keep * 4 * np.logaddexp(0, (bank - side) / 4)
        limit = wall["most"] * beyond * (1 + beyond / 160) + 3
        keep = smooth((260 - far) / 130)
        side = side - keep * 3 * np.logaddexp(0, (side - limit) / 3)
        side = side + keep * 3 * np.logaddexp(0, (-side - limit * 1.1) / 3)

        # The finish area is a wide shelf or valley floor, not a narrow strip above a drop.
        shelf = smooth((x - c["finish"] + 250) / 350) * smooth((700 - far) / 450) * smooth((self.end + 600 - x) / 450)
        low = -4 - 0.05 * beyond - 3 * self.noise(x, off, 130, 130) * smooth(beyond / 60)
        side = side + shelf * 5 * np.logaddexp(0, (low - side) / 5)
        # The floor keeps a little of the real shape.
        inside = 1 - smooth((far - width + 12) / 30)
        soft = gaussian_filter(side, (8, 4))
        shape = 0.0009 * far**2 if c["form"] == "valley" else -0.0006 * far**2
        mixed = side * (1 - inside * run) + inside * run * (0.35 * np.clip(soft, -14, 14) + shape)
        if c["form"] == "ridge":
            # A wind lip on both edges of the crest keeps the rider on the ridge. Behind it the ground falls away.
            mixed = mixed + run * 3.4 * np.exp(-(((far - width - 14) / 11) ** 2))
        # Bends lean inward.
        bend = gaussian_filter1d(np.gradient(np.gradient(self.centre, CELL), CELL), 6)[:, None]
        mixed = mixed - np.clip(45 * bend, -0.14, 0.14) * off * smooth((95 - far) / 40) * run

        height = line + mixed
        for feature in c["features"]:
            height = getattr(self, "add_" + feature["kind"])(height, x, off, feature)

        # Smooth along the course where people ride. Headwalls stay sharp enough to jump.
        calm = smooth((70 - far) / 25)
        height = height + calm * (gaussian_filter(height - line, (2.0, 1.0)) - (height - line))
        height = self.detail(height, x, off, beyond, run)
        height = self.pads(height, x, off)
        height = self.downhill(height, far)
        if "bank" in c:
            # Course.h uses the same formula on the course.
            plane = c["bank"] * np.maximum(0, far - c["edge"]) ** 2 - c["grade"][0][1] * x
            height = height + (plane - height) * smooth((130 - far) / 34) * smooth((x + 80) / 40) * smooth((c["finish"] + 52 - x) / 40)
        self.field = gaussian_filter(height, (0.8, 0.7)) * smooth((115 - far) / 20) + height * (1 - smooth((115 - far) / 20))
        if "bank" in c:
            on = (far < 104) & (x > -44) & (x < c["finish"] + 14)
            self.field[on] = height[on]
        return self.field

    def distance(self, x, off, f):
        path = np.array(f["path"], float)
        middle = curve(path, x)
        slope = np.gradient(middle[:, 0], CELL)[:, None]
        window = smooth((x - path[0, 0]) / 90) * smooth((path[-1, 0] - x) / 90)
        return (off - middle) / np.sqrt(1 + slope**2), window

    def add_gully(self, z, x, off, f):
        d, window = self.distance(x, off, f)
        wide = f["width"] * (1 + 0.18 * self.noise(x, off, 90, 400))
        u = d / wide
        return z + window * f["depth"] * (-np.exp(-(u**2)) + 0.32 * np.exp(-(((np.abs(u) - 1.75) / 0.6) ** 2)))

    def add_spine(self, z, x, off, f):
        d, window = self.distance(x, off, f)
        tall = f["height"] * (1 + 0.28 * self.noise(x, off * 0, 45, 100))
        wide = f["width"] * (1 + 0.20 * self.noise(x, off, 60, 200))
        return z + window * tall * np.exp(-np.abs(d / wide) ** 2.2)

    def add_ledge(self, z, x, off, f):
        path = np.array(f["path"], float)
        middle = curve(path, x)
        side = np.sign(path[-1, 1])
        # The shelf is flat, and leans a little toward the wall.
        d = (off - middle) * side
        level = self.target[:, None] + curve(f["lift"], x) + 0.06 * d
        window = smooth((x - path[0, 0]) / 110) * smooth((path[-1, 0] + 34 - x) / 30)
        near = 1 - smooth((np.abs(d) - f["width"] * 0.7) / 17)
        return z + (level - z) * window * near

    def add_step(self, z, x, off, f):
        front = f["x"] + 7 * smooth((np.abs(off) - 40) / 30) * self.noise(x * 0, off, 100, 28)
        long = f["length"] * (1 + 0.25 * smooth((np.abs(off) - 40) / 40))
        fade = 1 - smooth((np.abs(off) - 130) / 220)
        return z - f["height"] * smooth((x - front) / long) * fade

    def add_mound(self, z, x, off, f):
        u = (x - f["x"]) / f["length"]
        along = np.where(u < 1, smooth(u) , 1 - smooth((u - 1) / 0.75))
        return z + f["height"] * along * np.exp(-np.abs((off - f["off"]) / f["width"]) ** 2.5)

    def detail(self, z, x, off, beyond, run):
        """Shape that the elevation data cannot show: wind ribs on the floor, flutes and rock on the walls."""
        amount = self.c["rough"]
        far = np.abs(off)
        floor = 0.24 * self.noise(x, off, 75, 9.5) + 0.55 * self.noise(x, off, 120, 22) + 1.3 * self.noise(x, off, 190, 70)
        fall = 0.0
        for size, tall in ((46, 2.6), (24, 1.1), (13, 0.45)):
            fall = fall + tall * (0.7 - 1.6 * np.abs(self.noise(x + off * 0.5 * np.sign(off), far, size, size * 3.4)))
        high = smooth((far - 58) / 45) * smooth((beyond - 10) / 45)
        rock = 0.0
        for size, tall in ((60, 6.0), (28, 2.8), (14, 1.0)):
            rock = rock + tall * self.noise(x, off, size, size)
        steep = np.hypot(*np.gradient(gaussian_filter(z, 2), CELL))
        cliff = smooth((steep - 0.75) / 0.6) * smooth((far - 85) / 40)
        return z + amount * (floor * run * smooth((far + 20) / 30) * (1 - high) + fall * high + rock * cliff)

    def pads(self, z, x, off):
        """Each ramp stands on snow with no side bumps, so that the lip is straight."""
        for rx, y, length, _, half in self.c["ramps"]:
            lip = rx + length
            foot = (x > rx - 60) & (x < lip + 40) & (np.abs(off - y) < half * 0.7)
            rows = np.where(foot.any(1))[0]
            level = np.array([z[i][foot[i]].mean() for i in rows])
            level = gaussian_filter1d(level, 2)
            tilt = np.clip([np.polyfit(off[i][foot[i]], z[i][foot[i]], 1)[0] if foot[i].sum() > 2 else 0 for i in rows], -0.10, 0.10)
            tilt = gaussian_filter1d(tilt, 4)
            flat = level[:, None] + tilt[:, None] * (off[rows] - y)
            weight = (1 - smooth((np.abs(off[rows] - y) - half) / 9)) * smooth((x[rows] - rx + 50) / 40) * smooth((lip + 26 - x[rows]) / 18)
            z[rows] = z[rows] + (flat - z[rows]) * weight
        return z

    def downhill(self, z, far):
        """No place on the course goes uphill, so no rider can stop there."""
        inside = smooth((130 - far) / 50)
        least = np.interp(self.x, [-60, 0, self.c["finish"], self.c["finish"] + 260, self.end], [0, 0.13, 0.13, 0.015, 0.0])
        first, last = np.searchsorted(self.x, -20), np.searchsorted(self.x, self.end)
        for _ in range(3):
            low = z.copy()
            for i in range(first, last):
                low[i] = np.minimum(low[i], low[i - 1] - least[i] * CELL)
            # Behind the valley floor the real mountain rises again, and soon as steeply as it likes.
            after = self.x[last:, None] - self.x[last - 1]
            low[last:] = np.minimum(low[last:], low[last - 1] + 0.5 * after + 0.02 * after**2)
            change = gaussian_filter(low - z, (1.5, 1.0))
            z = z + np.minimum(change, 0) * inside
        return z

    def sample(self, x, off):
        i = (x - self.x[0]) / CELL
        j = (off - self.off[0]) / CELL
        return map_coordinates(self.field, [i, j], order=1, mode="nearest")

    def near(self):
        x = np.arange(NEAR_X0, self.end + 41, CELL)
        off = np.arange(-NEAR_HALF, NEAR_HALF + 1, CELL)
        return self.sample(*np.meshgrid(x, off, indexing="ij")), np.interp(x, self.x, self.centre)

    def far(self):
        """Rows and columns of the mountains around the course. The spacing grows with the distance."""
        end = self.end + 40
        before = [-40.0]
        while before[-1] > -6000:
            before.append(before[-1] - max(10, 0.06 * abs(before[-1])))
        after = [end]
        while after[-1] < end + 9000:
            after.append(after[-1] + max(10, 0.034 * (after[-1] - end)))
        rows = np.array(sorted(set(before + list(np.arange(-20, end, 10.0)) + after)))
        cols = np.array([-v for v in reversed(far_side())] + FAR_INNER + far_side(), float)
        x, off = np.meshgrid(rows, cols, indexing="ij")
        # Before the start and after the finish, the columns open like a fan. Course.h does the same.
        beyond = np.maximum(0, np.maximum(-40 - rows, rows - end))[:, None]
        t = np.linspace(-1, 1, len(cols))[None]
        fan = 7500 * t * (0.3 + 0.7 * t**2)
        off = off + (fan - off) * smooth(beyond / 1800)
        gap = np.maximum(np.gradient(rows)[:, None], np.gradient(off, axis=1))
        z = np.zeros_like(x)
        for blur in (9, 18, 36, 72, 144, 288, 600):
            level = np.clip(np.round(np.log2(np.maximum(gap * 0.35, 9) / 9)), 0, 6)
            use = level == round(np.log2(blur / 9))
            if use.any():
                z[use] = self.ground(x[use], off[use], blur, wide=blur > 60)
        # Rock and gullies that are too small for the elevation data.
        rough = np.hypot(np.gradient(z, axis=0) / np.gradient(rows)[:, None], np.gradient(z, axis=1) / np.gradient(off, axis=1))
        for size, tall in ((330, 34), (150, 20), (70, 10), (34, 4.5)):
            bumps = 0.55 - 1.5 * np.abs(self.noise(x, off, size, size * 0.8))
            z += self.c["rough"] * tall * bumps * smooth((rough - 0.35) / 0.6) * smooth((size / 2.2 - gap) / (size / 5) + 0.5)
        inside = smooth((390 - np.abs(off)) / 110) * smooth((x + 390) / 150) * smooth((self.end + 780 - x) / 200)
        use = inside > 0
        z[use] += (self.sample(x[use], off[use]) - z[use]) * inside[use]
        self.lowest = z.min() - 900
        # The border goes down, so that no thin edge stands in the air.
        z[[0, -1]] -= 900
        z[:, [0, -1]] -= 900
        return rows, cols, z


def bend_fade(off):
    return 1 - smooth((np.abs(off) - 150) / 1500)


LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-"


def pack(values, unit):
    """int16 numbers as text. Each number is the difference from a guess of its neighbours."""
    q = np.round(values / unit).astype(np.int64)
    if np.abs(q).max() > 32000:
        raise ValueError("A height does not fit in 16 bits")
    p = np.pad(q, ((1, 0), (1, 0)))
    delta = (p[1:, 1:] - p[:-1, 1:] - p[1:, :-1] + p[:-1, :-1]).ravel()
    out = []
    for v in np.where(delta >= 0, delta * 2, -delta * 2 - 1).tolist():
        while v >= 32:
            out.append(LETTERS[32 + (v & 31)])
            v >>= 5
        out.append(LETTERS[v])
    text = "".join(out)
    lines = [f'\t\t"{text[i:i + 150]}"' for i in range(0, len(text), 150)]
    return "\n".join(lines)


def numbers(rows):
    def one(v):
        return f"{v:g}"
    return "{" + ", ".join("{" + ", ".join(one(v) for v in row) + "}" for row in rows) + "}"


def report(b, near, centre):
    c = b.c
    slope = np.gradient(b.centre, CELL)
    ok = (b.x > 0) & (b.x < b.end)
    print(f"{c['name']}: lowest point {b.lowest:.0f} m, drop {-b.target[np.searchsorted(b.x, c['finish'])]:.0f} m, "
          f"line change {b.change[ok].min():.0f} to {b.change[ok].max():.0f} m, "
          f"centre {b.centre.min():.0f} to {b.centre.max():.0f} m, slope {np.abs(slope).max():.2f}, "
          f"tightest bend {1 / np.abs(np.gradient(slope, CELL)).max():.0f} m")
    print("  slope of the centre line at the lips:",
          " ".join(f"{np.interp(r[0] + r[2], b.x, slope):+.2f}" for r in c["ramps"]))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", required=True)
    parser.add_argument("--out", default=OUT)
    args = parser.parse_args()
    text = ["#pragma once", "",
            "// Made by Scripts/terrain/build.py from Scripts/terrain/courses.py. Do not edit this file.",
            "// The ground uses public elevation data: see assets/CREDITS.md. Course.h includes this file.", "",
            "namespace RiderSim::Slope", "{", "inline void AddMountains(std::vector<Course>& List)", "{"]
    for course in COURSES:
        b = Builder(course, args.cache)
        b.build()
        near, centre = b.near()
        rows, cols, far = b.far()
        report(b, near, centre)
        grade = -b.target[np.searchsorted(b.x, course["finish"])] / course["finish"]
        if "bank" in course:
            grade = course["grade"][0][1]
        text += ["\t{", f"\t\t// {course['idea']}", "\t\tCourse C;",
                 f"\t\tC.Name = \"{course['name']}\";",
                 f"\t\tC.Finish = {course['finish']};",
                 f"\t\tC.Runout = {RUNOUT};",
                 f"\t\tC.Grade = {grade:.3f};",
                 f"\t\tC.Edge = {course['edge']};",
                 f"\t\tC.Bank = {course.get('bank', 0)};",
                 f"\t\tC.Props = Scenery::{course['props']};",
                 f"\t\tC.Density = {course['density']};",
                 *([f"\t\tC.CloudSea = {course['cloud_sea']};"] if "cloud_sea" in course else []),
                 "\t\tC.Red = %g; C.Green = %g; C.Blue = %g;" % course["tint"],
                 f"\t\tC.Ramps = {numbers(course['ramps'])};",
                 f"\t\tC.Rails = {numbers(course['rails'])};",
                 f"\t\tC.Groves = {numbers(course['groves'])};",
                 "\t\tC.Routes = {" + ",\n\t\t\t".join(f'{{"{n}", {numbers(p)}}}' for n, p in course["routes"]) + "};",
                 f"\t\tC.Land = MakeTerrain({len(centre)}, {near.shape[1]}, {NEAR_UNIT},",
                 pack(centre[None], NEAR_UNIT) + ",", pack(near + grade * np.arange(NEAR_X0, b.end + 41, CELL)[:, None], NEAR_UNIT) + ",",
                 "\t\t\t{" + ", ".join(f"{v:.0f}" for v in rows) + "},",
                 "\t\t\t{" + ", ".join(f"{v:.0f}" for v in cols) + "},",
                 f"\t\t\t{FAR_UNIT},", pack(far, FAR_UNIT) + ", C.Grade);",
                 "\t\tList.push_back(std::move(C));", "\t}"]
    text += ["}", "}", ""]
    with open(args.out, "w") as out:
        out.write("\n".join(text))
    print(f"{args.out}: {os.path.getsize(args.out) / 1024:.0f} KB")


if __name__ == "__main__":
    main()
