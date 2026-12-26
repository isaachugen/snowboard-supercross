"""Makes the race venue models of Cornice Rush. All designs are our own. No outside files.

    python Art/make_venue.py                     all models (Python with "bpy", "numpy" and "Pillow")
    python Art/make_venue.py chalet_a groomer    only these models
    python Art/make_venue.py --out DIR ...       writes to a different folder

Output: Art/venue/*.glb and Art/venue/venue.json (size, triangles and distances).
Scripts/import_venue.py reads both on the Mac.

Axes: X = downhill, Y = LEFT, Z = up (Blender). Unreal then has Y = right. Units: metres.
The front of each model looks uphill, to -X. The origin is on the snow, unless the table says something else.
Things that move in the wind have a second UV set: U = how far a point moves (0 to 1), V = delay. The material setting "move" says how.
<name>_far.glb is the simple version for a long distance. It has no pictures: the import uses the same materials.
"""
import json
import math
import os
import random
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import venue_people

OUT = os.path.join(HERE, "venue")
PICTURES = os.path.join(tempfile.gettempdir(), "cornice_venue_textures")

# ---------------------------------------------------------------- Pictures

NAVY, ORANGE, CREAM, TEAL, RED, DARK = (18, 34, 66), (238, 104, 24), (240, 234, 220), (20, 122, 128), (196, 38, 34), (24, 26, 32)


def cloud(size, power, seed, stretch=(1.0, 1.0), low=0.0):
    """Noise from 0 to 1 that repeats without a seam. A high power gives soft shapes."""
    rng = np.random.default_rng(seed)
    fy = np.fft.fftfreq(size)[:, None] * size * stretch[1]
    fx = np.fft.fftfreq(size)[None, :] * size * stretch[0]
    f = np.sqrt(fx * fx + fy * fy)
    f[0, 0] = 1e9
    gain = np.where(f < low, 0.0, f ** -power)
    n = np.fft.ifft2(np.fft.fft2(rng.standard_normal((size, size))) * gain).real
    a, b = np.percentile(n, (1, 99))
    return np.clip((n - a) / (b - a), 0, 1)


def mix(a, b, t):
    t = np.asarray(t)[..., None]
    return np.asarray(a, float) * (1 - t) + np.asarray(b, float) * t


def save(name, rgb, quality=80):
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(os.path.join(PICTURES, name), quality=quality, optimize=True)


def save_normal(name, height, strength):
    """glTF direction: green is up."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack([-dx, dy, np.ones_like(dx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    save(name, n * 127.5 + 127.5, 70)


def tex_wood():
    """Weathered boards. U follows the grain. 2 m of wood with 12 boards."""
    s, boards = 1024, 12
    rng = np.random.default_rng(4)
    y, x = np.mgrid[0:s, 0:s]
    row = (y * boards // s)
    inside = (y * boards / s) % 1.0
    fine = np.zeros((s, s))
    tone = np.zeros((s, s))
    grain = cloud(s, 0.9, 1, (14.0, 1.0))
    wave = cloud(s, 1.6, 2, (5.0, 1.0))
    for b in range(boards):
        pick = row == b
        shift = int(rng.integers(0, s))
        fine[pick] = np.roll(grain, shift, 1)[pick]
        joint = int(rng.integers(0, s))
        tone[pick] = rng.uniform(-0.18, 0.18)
        after = pick & (((x - joint) % s) > s * 0.55)
        tone[after] += rng.uniform(-0.12, 0.12)
        fine[pick & ((np.abs(x - joint) < 2) | (np.abs((x - joint) % s - s * 0.55) < 2))] = 0
    gap = np.clip(np.minimum(inside, 1 - inside) / 0.045, 0, 1)
    v = np.clip(0.50 * fine + 0.35 * wave + 0.15 + tone, 0, 1)
    color = mix((58, 37, 24), (158, 112, 74), v)
    color = mix(color, (142, 134, 124), np.clip(cloud(s, 1.7, 3, (2.0, 1.0)) * 1.5 - 0.75, 0, 0.55))
    for _ in range(16):  # Knots.
        cx, cy = rng.integers(0, s), (rng.integers(0, boards) + 0.5) * s / boards
        d = np.hypot(((x - cx + s / 2) % s - s / 2) / 1.7, y - cy)
        color = mix(color, (44, 26, 17), np.clip(1.2 - d / 11, 0, 0.85))
    color *= (0.30 + 0.70 * gap)[..., None]
    save("wood_color.jpg", color)
    save_normal("wood_normal.jpg", gap * 2.2 + fine * 0.8 + tone, 1.3)


def tex_timber():
    """Large beams and logs with cracks, no board gaps. 1.5 m."""
    s = 1024
    fine = cloud(s, 0.8, 11, (16.0, 1.0))
    wide = cloud(s, 1.6, 12, (6.0, 1.0))
    crack = np.clip(1 - np.abs(cloud(s, 1.3, 13, (12.0, 1.0)) - 0.5) / 0.018, 0, 1) * (cloud(s, 1.8, 14) > 0.5)
    v = 0.55 * fine + 0.45 * wide
    color = mix((62, 40, 26), (150, 104, 66), v)
    color = mix(color, (128, 118, 106), np.clip(cloud(s, 1.8, 15, (2.0, 1.0)) * 1.4 - 0.8, 0, 0.5))
    color = mix(color, (24, 15, 10), crack * 0.85)
    save("timber_color.jpg", color)
    save_normal("timber_normal.jpg", fine * 0.9 - crack * 1.6, 1.2)


def tex_paint():
    """Near-white paint. The material tint gives the colour. Streaks, dust, scratches and chips."""
    s = 1024
    rng = np.random.default_rng(21)
    base = 236 + 14 * (cloud(s, 1.5, 22) - 0.5)
    streak = np.clip(cloud(s, 1.3, 23, (1.0, 12.0)) * 1.6 - 0.95, 0, 1)
    dust = np.clip(cloud(s, 1.9, 24) * 1.4 - 0.75, 0, 1)
    color = np.repeat(base[..., None], 3, 2)
    color = mix(color, (150, 138, 122), streak * 0.40 + dust * 0.18)
    img = Image.new("L", (s, s), 0)
    pen = ImageDraw.Draw(img)
    for _ in range(90):
        x, y, a, n = rng.integers(0, s), rng.integers(0, s), rng.uniform(-0.5, 0.5), rng.uniform(15, 110)
        pen.line((x, y, x + n * math.cos(a), y + n * math.sin(a)), fill=int(rng.integers(50, 150)), width=1)
    color = mix(color, (120, 116, 112), np.asarray(img) / 255.0)
    chip = np.clip((cloud(s, 1.1, 25) - 0.955) * 40, 0, 1) * (cloud(s, 1.9, 26) > 0.5)
    color = mix(color, (72, 58, 50), chip)
    save("paint_color.jpg", color, 76)


def tex_steel():
    """Galvanized steel with rust below the joints."""
    s = 1024
    rng = np.random.default_rng(31)
    # Crystals: the nearest of random points, with wrap-around.
    points, tones = rng.uniform(0, s, (420, 2)), rng.uniform(-1, 1, 420)
    y, x = np.mgrid[0:s:2, 0:s:2]
    best, tone = np.full(x.shape, 1e9), np.zeros(x.shape)
    for (px, py), t in zip(points, tones):
        d = ((x - px + s / 2) % s - s / 2) ** 2 + ((y - py + s / 2) % s - s / 2) ** 2
        near = d < best
        best[near], tone[near] = d[near], t
    tone = np.kron(tone, np.ones((2, 2)))
    v = 158 + 13 * tone + 26 * (cloud(s, 1.4, 32) - 0.5)
    color = np.stack([v * 0.97, v, v * 1.03], -1)
    rust = np.clip(cloud(s, 1.7, 33, (2.0, 0.6)) * 2.2 - 1.55, 0, 1)
    color = mix(color, (112, 66, 38), rust * 0.65)
    save("steel_color.jpg", color, 76)


def tex_snow():
    s = 1024
    soft, fine = cloud(s, 1.9, 41), cloud(s, 0.7, 42, low=30)
    v = 226 + 18 * (soft - 0.5) + 12 * (fine - 0.5)
    save("snow_color.jpg", np.stack([v * 0.985, v * 1.0, v * 1.02], -1), 74)
    save_normal("snow_normal.jpg", soft * 9 + fine * 0.35, 1.5)


def tex_vinyl():
    """Coated cloth for pads and air tubes. Tinted by the material. Seams each 0.75 m."""
    s = 1024
    y, x = np.mgrid[0:s, 0:s]
    fold = cloud(s, 1.8, 51, (1.0, 2.5))
    weave = np.sin(x * math.pi / 2) * np.sin(y * math.pi / 2)
    seam = np.clip(1 - np.abs((x % (s // 2)) - s // 4) / 5, 0, 1)
    stitch = seam * (y % 16 < 9)
    v = 232 + 20 * (fold - 0.5) + 3 * weave - 60 * seam + 24 * stitch
    color = np.repeat(v[..., None], 3, 2)
    color = mix(color, (140, 130, 118), np.clip(cloud(s, 1.8, 52) * 1.5 - 0.95, 0, 0.4))
    save("vinyl_color.jpg", color, 76)
    save_normal("vinyl_normal.jpg", fold * 10 - seam * 1.5 + weave * 0.05, 1.2)


def tex_stone():
    """A wall of field stones with cement. 2.4 m."""
    s = 1024
    rng = np.random.default_rng(61)
    rows, points = 9, []
    for r in range(rows):
        count = int(rng.integers(6, 9))
        points += [((c + rng.uniform(0.25, 0.75)) * s / count, (r + rng.uniform(0.35, 0.65)) * s / rows) for c in range(count)]
    y, x = np.mgrid[0:s:2, 0:s:2]
    first, second, owner = np.full(x.shape, 1e9), np.full(x.shape, 1e9), np.zeros(x.shape, int)
    for i, (px, py) in enumerate(points):
        d = np.hypot(((x - px + s / 2) % s - s / 2) * 0.8, ((y - py + s / 2) % s - s / 2) * 1.15)
        near = d < first
        second = np.where(near, first, np.minimum(second, d))
        first, owner = np.where(near, d, first), np.where(near, i, owner)
    edge = np.kron(np.clip((second - first - 5) / 14, 0, 1), np.ones((2, 2)))
    owner = np.kron(owner, np.ones((2, 2), int))
    tones = rng.uniform(0.55, 1.1, len(points))[owner]
    warm = rng.uniform(0, 1, len(points))[owner]
    rough = cloud(s, 1.1, 62)
    color = mix((118, 116, 116), (134, 118, 100), warm) * (tones * (0.72 + 0.5 * rough))[..., None]
    color = mix((78, 74, 70), color, edge)
    save("stone_color.jpg", color)
    save_normal("stone_normal.jpg", np.sqrt(edge) * 5 + rough * 1.6, 1.0)


def tex_net():
    """One 0.5 m part of the safety net. The hole is transparent."""
    s = 256
    y, x = np.mgrid[0:s, 0:s]
    cell = s / 4
    a, b = ((x + y) % cell) / cell, ((x - y) % cell) / cell
    cord = np.maximum(np.abs(a - 0.5), np.abs(b - 0.5)) > 0.375
    knot = (np.abs(a - 0.5) > 0.30) & (np.abs(b - 0.5) > 0.30)
    alpha = (cord | knot) * 255
    shade = 0.80 + 0.35 * np.maximum(np.abs(a - 0.5), np.abs(b - 0.5))
    rgb = np.array([236, 84, 14])[None, None] * shade[..., None]
    Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha]).astype(np.uint8)).save(os.path.join(PICTURES, "net_color.png"), optimize=True)


def font(size, italic=True):
    for path in ("/usr/share/fonts/opentype/inter/InterDisplay-BlackItalic.otf" if italic else "/usr/share/fonts/opentype/inter/InterDisplay-Bold.otf",
                 "/System/Library/Fonts/Supplemental/Arial Black.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default(size)


def text(pen, box, words, fill, italic=True, shadow=None):
    """Writes the words as large as the box permits, in its middle."""
    x0, y0, x1, y1 = box
    size = int((y1 - y0) * 1.35)
    while True:
        f = font(size, italic)
        a, b, c, d = pen.textbbox((0, 0), words, font=f)
        if (c - a <= x1 - x0 and d - b <= y1 - y0) or size < 8:
            break
        size = int(size * 0.95)
    at = ((x0 + x1 - a - c) / 2, (y0 + y1 - b - d) / 2)
    if shadow:
        pen.text((at[0] + size * 0.05, at[1] + size * 0.05), words, font=f, fill=shadow)
    pen.text(at, words, font=f, fill=fill)


def ridge(pen, box, color, seed, high=0.7, steps=14):
    """The line of a mountain ridge."""
    rng = random.Random(seed)
    x0, y0, x1, y1 = box
    points = [(x0, y1)]
    for i in range(steps + 1):
        up = (0.35 + 0.65 * rng.random()) * high * (0.55 if i % 2 else 1.0)
        points.append((x0 + (x1 - x0) * i / steps, y1 - (y1 - y0) * up))
    pen.polygon(points + [(x1, y1)], fill=color)


def slashes(pen, box, color, width, gap, lean=0.45):
    x0, y0, x1, y1 = box
    h, x = y1 - y0, x0
    while x + width + h * lean <= x1 + 1:
        pen.polygon([(x + h * lean, y0), (x + h * lean + width, y0), (x + width, y1), (x, y1)], fill=color)
        x += width + gap


def badge(pen, cx, cy, r, back, line, peak):
    """Our emblem: a broken cornice above a track, in a circle."""
    pen.ellipse((cx - r, cy - r, cx + r, cy + r), fill=line)
    k = r * 0.88
    pen.ellipse((cx - k, cy - k, cx + k, cy + k), fill=back)
    P = lambda *p: [(cx + a * r, cy + b * r) for a, b in p]
    pen.polygon(P((-0.70, 0.30), (-0.15, -0.55), (0.42, -0.50), (0.60, -0.28), (0.30, -0.34), (0.12, -0.10), (0.30, 0.30)), fill=peak)
    pen.polygon(P((-0.62, 0.42), (0.62, 0.42), (0.52, 0.54), (-0.52, 0.54)), fill=line)
    pen.polygon(P((-0.42, 0.62), (0.42, 0.62), (0.28, 0.72), (-0.28, 0.72)), fill=line)


# Parts of the 2048 x 2048 print sheet: left, top, right, bottom.
PRINT = {
    "main": (0, 0, 2048, 384), "finish": (0, 384, 2048, 576), "start": (0, 576, 2048, 768),
    "fence_a": (0, 768, 1024, 1024), "fence_b": (1024, 768, 2048, 1024), "fence_c": (0, 1024, 1024, 1280), "fence_d": (1024, 1024, 2048, 1280),
    "flag_a": (0, 1280, 192, 2048), "flag_b": (192, 1280, 384, 2048), "flag_c": (384, 1280, 576, 2048), "flag_d": (576, 1280, 768, 2048),
    "trail_1": (768, 1280, 1408, 1472), "trail_2": (768, 1472, 1408, 1664), "trail_3": (768, 1664, 1408, 1856), "check": (768, 1856, 1408, 2048),
    "map": (1408, 1280, 2048, 1792), "badge": (1408, 1792, 1664, 2048), "arrow": (1664, 1792, 2048, 2048),
}


def tex_print():
    img = Image.new("RGB", (2048, 2048), NAVY)
    pen = ImageDraw.Draw(img)

    def area(name, fill):
        """A drawing area with its own clip."""
        x0, y0, x1, y1 = PRINT[name]
        part = Image.new("RGB", (x1 - x0, y1 - y0), fill)
        return part, ImageDraw.Draw(part), x1 - x0, y1 - y0

    def put(name, part):
        img.paste(part, PRINT[name][:2])

    part, p, w, h = area("main", NAVY)
    ridge(p, (0, 0, w, h), (34, 62, 104), 3, 0.80, 22)
    ridge(p, (0, 90, w, h), (24, 46, 82), 8, 0.70, 30)
    slashes(p, (0, 0, 360, h), ORANGE, 46, 40)
    slashes(p, (w - 360, 0, w, h), ORANGE, 46, 40)
    text(p, (400, 60, w - 400, h - 96), "CORNICE RUSH", CREAM, shadow=(8, 16, 34))
    for i in range(64):
        for j in range(2):
            p.rectangle((i * 32, h - 48 + j * 24, i * 32 + 31, h - 25 + j * 24), fill=CREAM if (i + j) % 2 else DARK)
    put("main", part)

    for name, words, back, ink in (("finish", "FINISH", ORANGE, CREAM), ("start", "START", TEAL, CREAM)):
        part, p, w, h = area(name, back)
        dark = tuple(int(c * 0.72) for c in back)
        slashes(p, (0, 0, 760, h), dark, 60, 34)
        slashes(p, (w - 760, 0, w, h), dark, 60, 34)
        text(p, (700, 24, w - 700, h - 24), words, ink, shadow=dark)
        put(name, part)

    part, p, w, h = area("fence_a", NAVY)
    slashes(p, (0, 0, 210, h), ORANGE, 30, 26)
    badge(p, 278, h / 2, 96, NAVY, CREAM, ORANGE)
    text(p, (400, 60, w - 40, h - 60), "CORNICE RUSH", CREAM)
    put("fence_a", part)

    part, p, w, h = area("fence_b", ORANGE)
    ridge(p, (0, 40, w, h), (206, 78, 12), 5, 0.9, 16)
    text(p, (60, 50, w - 60, h - 50), "HOLD YOUR LINE", CREAM, shadow=(150, 52, 8))
    put("fence_b", part)

    part, p, w, h = area("fence_c", TEAL)
    for k in range(18):  # Height lines of an invented hill.
        r = 20 + 34 * k
        ring = [(210 + (r * 1.5 + 14 * math.sin(3 * a + k)) * math.cos(a), 130 + (r + 12 * math.sin(2 * a + k * 0.6)) * math.sin(a))
                for a in [i * math.pi / 60 for i in range(121)]]
        p.line(ring, fill=(64, 166, 168), width=3)
    text(p, (330, 56, w - 50, h - 56), "DROP IN DEEP", CREAM, shadow=(8, 70, 76))
    put("fence_c", part)

    part, p, w, h = area("fence_d", CREAM)
    ridge(p, (0, 0, w, h - 34), (186, 200, 210), 11, 0.85, 18)
    ridge(p, (0, 60, w, h - 34), (120, 142, 164), 12, 0.60, 24)
    p.rectangle((0, h - 34, w, h), fill=RED)
    text(p, (120, 34, w - 120, h - 80), "SNOW  WIND  SPEED", NAVY)
    put("fence_d", part)

    for name, back, ink, second, words in (("flag_a", NAVY, CREAM, ORANGE, "CORNICE"), ("flag_b", ORANGE, CREAM, NAVY, "RUSH"),
                                           ("flag_c", TEAL, CREAM, (10, 78, 84), "RIDE"), ("flag_d", CREAM, NAVY, RED, "HIGHER")):
        part, p, w, h = area(name, back)
        for k in range(4):
            y = h - 60 - k * 46
            p.polygon([(0, y), (w / 2, y - 60), (w, y), (w, y + 22), (w / 2, y - 38), (0, y + 22)], fill=second)
        badge(p, w / 2, 90, 66, back, ink, second)
        side = Image.new("RGB", (400, 130), back)
        text(ImageDraw.Draw(side), (6, 6, 394, 124), words, ink)
        part.paste(side.rotate(90, expand=True), (31, 175))
        put(name, part)

    for name, mark, back, words in (("trail_1", "circle", (28, 116, 62), "LOWER MEADOW"), ("trail_2", "square", (26, 74, 160), "RIDGE ROUTE"), ("trail_3", "diamond", DARK, "THE CORNICE")):
        part, p, w, h = area(name, back)
        p.rectangle((8, 8, w - 9, h - 9), outline=CREAM, width=6)
        c = 92
        if mark == "circle":
            p.ellipse((c - 48, h / 2 - 48, c + 48, h / 2 + 48), fill=CREAM)
        elif mark == "square":
            p.rectangle((c - 44, h / 2 - 44, c + 44, h / 2 + 44), fill=CREAM)
        else:
            p.polygon([(c, h / 2 - 60), (c + 52, h / 2), (c, h / 2 + 60), (c - 52, h / 2)], fill=CREAM)
        text(p, (170, 50, w - 36, h - 50), words, CREAM, italic=False)
        put(name, part)

    part, p, w, h = area("check", CREAM)
    for i in range(10):
        for j in range(3):
            if (i + j) % 2:
                p.rectangle((i * 64, j * 64, i * 64 + 63, j * 64 + 63), fill=DARK)
    put("check", part)

    part, p, w, h = area("map", (206, 222, 232))
    ridge(p, (0, 0, w, h), (150, 172, 192), 21, 0.95, 10)
    ridge(p, (0, 90, w, h), (238, 243, 247), 22, 0.80, 12)
    for k, color in enumerate(((28, 116, 62), (26, 74, 160), DARK, RED)):
        p.line([(120 + k * 120 + 50 * math.sin(t * 0.55 + k * 1.7), 170 + t * 15) for t in range(21)], fill=color, width=9, joint="curve")
    p.rectangle((0, 0, w, 76), fill=NAVY)
    text(p, (30, 14, w - 30, 62), "MOUNTAIN MAP", CREAM, italic=False)
    put("map", part)

    part, p, w, h = area("badge", CREAM)
    badge(p, w / 2, h / 2, 120, NAVY, ORANGE, CREAM)
    put("badge", part)
    part, p, w, h = area("arrow", ORANGE)
    for k in range(3):
        x = 40 + k * 110
        p.polygon([(x, 30), (x + 56, 30), (x + 116, h / 2), (x + 56, h - 30), (x, h - 30), (x + 60, h / 2)], fill=CREAM)
    put("arrow", part)

    # Cloth is never perfectly clean or flat.
    rgb = np.asarray(img, float)
    s = 2048
    fold = np.kron(cloud(s // 2, 1.7, 71, (1.6, 1.0)), np.ones((2, 2)))
    save("print_color.jpg", rgb * (0.86 + 0.20 * fold)[..., None], 82)


# Parts of the 1024 x 1024 window sheet.
PANE = {"wide": (0, 0, 512, 512), "tall": (512, 0, 1024, 512), "door": (0, 512, 256, 1024), "cab": (256, 512, 512, 1024), "row": (512, 512, 1024, 1024)}


def tex_window():
    """Warm rooms behind glass. The same picture gives the light."""
    rng = np.random.default_rng(81)
    img = Image.new("RGB", (1024, 1024), (40, 24, 12))
    for name, (x0, y0, x1, y1) in PANE.items():
        w, h = x1 - x0, y1 - y0
        y, x = np.mgrid[0:h, 0:w]
        lamp = np.exp(-(((x - w * rng.uniform(0.35, 0.65)) / (w * 0.45)) ** 2 + ((y - h * 0.32) / (h * 0.40)) ** 2))
        room = Image.fromarray(np.clip(mix((112, 50, 16), (255, 208, 128), np.clip(lamp, 0, 1)), 0, 255).astype(np.uint8))
        p = ImageDraw.Draw(room)
        for _ in range(4):  # Furniture and people inside, not sharp.
            cx, tall = rng.integers(0, w), rng.integers(int(h * 0.22), int(h * 0.5))
            p.rounded_rectangle((cx, h - tall, cx + int(w * 0.16), h), 18, fill=(74, 34, 16))
        room = room.filter(ImageFilter.GaussianBlur(9))
        p = ImageDraw.Draw(room)
        if name in ("wide", "tall"):  # Curtains.
            for side in (0, 1):
                for k in range(5):
                    cx = k * 15 if side == 0 else w - 15 - k * 15
                    p.rectangle((cx, 0, cx + 14, h), fill=(150 + 14 * (k % 2), 62, 34))
        columns, rows = {"wide": (3, 2), "tall": (2, 3), "door": (2, 4), "cab": (1, 1), "row": (4, 1)}[name]
        for i in range(columns + 1):
            cx = i * w / columns
            p.rectangle((cx - 9, 0, cx + 9, h), fill=(34, 20, 12))
        for j in range(rows + 1):
            cy = j * h / rows
            p.rectangle((0, cy - 9, w, cy + 9), fill=(34, 20, 12))
        img.paste(room, (x0, y0))
    save("window_color.jpg", np.asarray(img, float), 78)


def tex_screen():
    """The scoreboard. Names, times and course marks are invented."""
    img = Image.new("RGB", (1024, 512), (6, 9, 16))
    p = ImageDraw.Draw(img)
    p.rectangle((0, 0, 1024, 92), fill=(200, 78, 10))
    text(p, (30, 18, 560, 76), "CORNICE RUSH", (255, 240, 215))
    text(p, (690, 22, 1000, 72), "FINAL RUN", (255, 240, 215))
    f, g = font(46, False), font(50, False)
    rows = (("1", "FROSTLINE", "1:24.36"), ("2", "KESTREL", "1:24.90"), ("3", "TALUS", "1:25.17"), ("4", "SPINDRIFT", "1:26.02"), ("5", "MARMOT", "1:27.48"), ("6", "RIMEFOX", "1:28.05"))
    for i, (place, who, time) in enumerate(rows):
        y = 112 + i * 65
        if i % 2 == 0:
            p.rectangle((16, y - 4, 1008, y + 56), fill=(14, 24, 42))
        ink = (255, 196, 60) if i == 0 else (225, 235, 245)
        p.text((46, y), place, font=g, fill=(255, 130, 40))
        p.text((130, y), who, font=f, fill=ink)
        p.text((750, y), time, font=f, fill=ink)
    a = np.asarray(img, float)
    y, x = np.mgrid[0:512, 0:1024]
    a *= (0.72 + 0.28 * ((x % 4 > 0) & (y % 4 > 0)))[..., None]  # Lamps of the screen.
    save("screen_color.jpg", np.kron(a, np.ones((2, 1, 1))), 80)


# The crowd sheet has 8 x 8 cloth cells: rows 0 to 3 jackets, 4 and 5 trousers, 6 hats, 7 skin.
CLOTH = [
    [(128, 40, 36), (176, 92, 44), (168, 132, 62), (58, 84, 62), (52, 88, 116), (34, 44, 72), (84, 58, 88), (206, 200, 188)],
    [(44, 92, 96), (132, 70, 84), (58, 62, 72), (104, 114, 70), (112, 138, 158), (122, 78, 50), (76, 32, 38), (32, 33, 38)],
    [(190, 74, 44), (70, 80, 62), (164, 142, 112), (58, 56, 82), (168, 132, 130), (32, 76, 88), (142, 142, 146), (152, 140, 84)],
    [(118, 34, 44), (52, 92, 146), (172, 118, 84), (40, 66, 54), (106, 98, 90), (150, 146, 104), (88, 120, 124), (74, 48, 38)],
    [(28, 30, 36), (46, 50, 62), (70, 60, 50), (30, 44, 74), (92, 94, 98), (54, 34, 34), (40, 60, 52), (110, 96, 76)],
    [(36, 36, 40), (60, 66, 80), (24, 34, 54), (84, 74, 60), (44, 44, 44), (74, 40, 30), (56, 70, 60), (100, 100, 108)],
    [(150, 52, 42), (212, 204, 188), (38, 50, 82), (178, 138, 60), (40, 40, 46), (50, 98, 96), (96, 62, 92), (112, 140, 158)],
    [(236, 190, 160), (214, 160, 126), (180, 122, 88), (140, 90, 62), (104, 66, 46), (76, 48, 36), (226, 176, 140), (196, 140, 104)],
]


def tex_crowd():
    s, c = 1024, 128
    a = np.zeros((s, s, 3))
    y, x = np.mgrid[0:c, 0:c]
    fold = cloud(s, 1.5, 91, (1.0, 1.6))
    for j, row in enumerate(CLOTH):
        for i, color in enumerate(row):
            shade = 1.06 - 0.45 * (y / c) ** 2  # Darker at the bottom.
            if j < 4:
                shade = shade - 0.14 * ((y % 26) < 3) - 0.30 * (np.abs(x - c / 2) < 2)  # Padded lines and the zip.
            a[j * c:(j + 1) * c, i * c:(i + 1) * c] = np.array(color)[None, None] * shade[..., None]
    save("crowd_color.jpg", a * (0.82 + 0.34 * fold)[..., None], 78)


# ---------------------------------------------------------------- Materials

# name: (picture, metres for one picture or None for a sheet, tint, roughness, metal, light)
MATERIALS = {
    "VenueWood": ("wood", 2.0, (1, 1, 1), 0.85, 0, 0),
    "VenueWoodDark": ("wood", 2.0, (0.46, 0.40, 0.37), 0.85, 0, 0),
    "VenueTimber": ("timber", 1.5, (1, 1, 1), 0.85, 0, 0),
    "VenueSteel": ("steel", 1.5, (1, 1, 1), 0.42, 0.6, 0),
    "VenueSteelDark": ("steel", 1.5, (0.16, 0.17, 0.19), 0.50, 0.4, 0),
    "VenueWhite": ("paint", 2.0, (0.80, 0.80, 0.78), 0.45, 0, 0),
    "VenueOrange": ("paint", 2.0, (0.86, 0.17, 0.015), 0.42, 0, 0),
    "VenueNavy": ("paint", 2.0, (0.012, 0.030, 0.085), 0.45, 0, 0),
    "VenueTeal": ("paint", 2.0, (0.012, 0.20, 0.22), 0.45, 0, 0),
    "VenueRed": ("paint", 2.0, (0.62, 0.028, 0.02), 0.42, 0, 0),
    "VenueYellow": ("paint", 2.0, (0.86, 0.46, 0.02), 0.42, 0, 0),
    "VenueRubber": ("paint", 2.0, (0.026, 0.027, 0.030), 0.85, 0, 0),
    "VenueSnow": ("snow", 3.0, (1, 1, 1), 0.80, 0, 0),
    "VenueStone": ("stone", 2.4, (1, 1, 1), 0.92, 0, 0),
    "VenuePadOrange": ("vinyl", 1.5, (0.84, 0.16, 0.015), 0.55, 0, 0),
    "VenuePadNavy": ("vinyl", 1.5, (0.014, 0.035, 0.10), 0.55, 0, 0),
    "VenuePadTeal": ("vinyl", 1.5, (0.012, 0.23, 0.25), 0.55, 0, 0),
    "VenuePadWhite": ("vinyl", 1.5, (0.80, 0.80, 0.77), 0.55, 0, 0),
    "VenueNet": ("net", 0.5, (1, 1, 1), 0.75, 0, 0),
    "VenuePrint": ("print", None, (1, 1, 1), 0.62, 0, 0),
    "VenueCrowd": ("crowd", None, (1, 1, 1), 0.88, 0, 0),
    "VenueCloth": ("print", None, (1, 1, 1), 0.70, 0, 0),
    **{f"VenuePerson{n[-1].upper()}": (n, None, (1, 1, 1), 0.86, 0, 0) for n in venue_people.PEOPLE},
    "VenueWindow": ("window", None, (1, 1, 1), 0.25, 0, 1.6),
    "VenueScreen": ("screen", None, (1, 1, 1), 0.40, 0, 2.2),
    "VenueLamp": (None, None, (1.0, 0.93, 0.80), 0.40, 0, 14.0),
    "VenueBeacon": (None, None, (1.0, 0.30, 0.02), 0.40, 0, 6.0),
    "VenueGlass": (None, None, (0.018, 0.030, 0.040), 0.08, 0, 0),
    "VenueIce": (None, None, (0.62, 0.78, 0.88), 0.12, 0, 0),
}
TWO_SIDED = {"VenueNet", "VenuePrint", "VenueCloth"}
MOVES = {"VenueCloth": "cloth", **{m: "people" for m in MATERIALS if m.startswith("VenuePerson")}}  # Scripts/import_venue.py reads this.
NORMALS = {"wood": 1.0, "timber": 1.0, "snow": 0.8, "vinyl": 0.8, "stone": 1.0, **{n: 1.0 for n in venue_people.PEOPLE}}
TEXTURES = {"wood": tex_wood, "timber": tex_timber, "paint": tex_paint, "steel": tex_steel, "snow": tex_snow, "vinyl": tex_vinyl, "stone": tex_stone,
            "net": tex_net, "print": tex_print, "window": tex_window, "screen": tex_screen, "crowd": tex_crowd}
# main() makes the pictures of the people before all others.


def picture(name):
    path = os.path.join(PICTURES, name + "_color." + ("png" if name == "net" else "jpg"))
    if not os.path.exists(path):
        os.makedirs(PICTURES, exist_ok=True)
        TEXTURES[name]()
    return path


def make_material(name, plain):
    """plain = no pictures, for the far versions."""
    tex, _, tint, rough, metal, light = MATERIALS[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    tree = mat.node_tree
    shader = next(n for n in tree.nodes if n.type == "BSDF_PRINCIPLED")
    put = lambda key, value: setattr(shader.inputs[key], "default_value", value)
    if plain and tex:  # The middle colour of the picture, so that the file also looks correct without the import.
        pixels = np.asarray(Image.open(picture(tex)).convert("RGB").resize((64, 64)), float) / 255
        tint = tuple(round(float(c), 4) for c in (pixels ** 2.2).mean((0, 1)) * np.array(tint))
    put("Roughness", rough)
    put("Metallic", metal)
    put("Base Color", (*tint, 1))
    if light:
        put("Emission Color", (*tint, 1))
        put("Emission Strength", light)
    mat.use_backface_culling = name not in TWO_SIDED
    if name in MOVES:
        mat["move"] = MOVES[name]
    if plain or not tex:
        return mat
    image = tree.nodes.new("ShaderNodeTexImage")
    image.image = bpy.data.images.load(picture(tex), check_existing=True)
    if tint == (1, 1, 1):
        tree.links.new(image.outputs["Color"], shader.inputs["Base Color"])
    else:
        blend = tree.nodes.new("ShaderNodeMix")
        blend.data_type, blend.blend_type = "RGBA", "MULTIPLY"
        blend.inputs[0].default_value = 1.0
        colors = [s for s in blend.inputs if s.type == "RGBA"]
        tree.links.new(image.outputs["Color"], colors[0])
        colors[1].default_value = (*tint, 1)
        tree.links.new(next(s for s in blend.outputs if s.type == "RGBA"), shader.inputs["Base Color"])
    if light:
        tree.links.new(image.outputs["Color"], shader.inputs["Emission Color"])
    if tex == "net":
        cut = tree.nodes.new("ShaderNodeMath")
        cut.operation = "ROUND"
        tree.links.new(image.outputs["Alpha"], cut.inputs[0])
        tree.links.new(cut.outputs[0], shader.inputs["Alpha"])
    if tex in NORMALS:
        normal = tree.nodes.new("ShaderNodeTexImage")
        normal.image = bpy.data.images.load(os.path.join(PICTURES, tex + "_normal.jpg"), check_existing=True)
        normal.image.colorspace_settings.name = "Non-Color"
        bump = tree.nodes.new("ShaderNodeNormalMap")
        bump.inputs["Strength"].default_value = NORMALS[tex]
        tree.links.new(normal.outputs["Color"], bump.inputs["Color"])
        tree.links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    return mat


# ---------------------------------------------------------------- Shapes

def at(x=0.0, y=0.0, z=0.0, rx=0.0, ry=0.0, rz=0.0):
    """Position in metres and rotation in degrees."""
    r = Matrix.Rotation(math.radians(rz), 4, "Z") @ Matrix.Rotation(math.radians(ry), 4, "Y") @ Matrix.Rotation(math.radians(rx), 4, "X")
    return Matrix.Translation((x, y, z)) @ r


def aim(a, b, up=(0, 0, 1)):
    """A frame at a, with X to b. Z is as near as possible to up."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    side = Vector(up).cross(x)
    if side.length < 1e-4:
        side = Vector((0, 1, 0)).cross(x) if abs(x.y) < 0.9 else Vector((1, 0, 0)).cross(x)
    side.normalize()
    z = x.cross(side)
    m = Matrix((x, side, z)).transposed().to_4x4()
    m.translation = a
    return m


class Model:
    def __init__(self, seed=1):
        self.points, self.faces, self.uvs, self.mats, self.moves = [], [], [], [], []
        self.frames = [Matrix.Identity(4)]
        self.rng = random.Random(seed)

    # A "with" block moves everything inside it.
    def move(self, matrix):
        self.frames.append(self.frames[-1] @ matrix)
        return self

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.frames.pop()

    def add(self, points, faces, mat, uvs=None, grain=None, moves=None):
        """moves = (distance, delay) for each point. Without uvs, each face gets a flat picture in metres. grain = the axis (0, 1, 2) that the picture follows."""
        frame, first = self.frames[-1], len(self.points)
        points = [Vector(p) for p in points]
        size = MATERIALS[mat][1] or 1.0
        shift = (self.rng.random(), self.rng.random())
        self.points += [frame @ p for p in points]
        for index, face in enumerate(faces):
            self.faces.append([first + i for i in face])
            self.mats.append(mat)
            self.moves.append([moves[i] for i in face] if moves is not None else [(0.0, 0.0)] * len(face))
            if uvs:
                self.uvs.append(uvs[index])
                continue
            n = Vector((0, 0, 0))
            for k in range(1, len(face) - 1):
                n += (points[face[k]] - points[face[0]]).cross(points[face[k + 1]] - points[face[0]])
            flat = max(range(3), key=lambda k: abs(n[k]))
            axes = [k for k in range(3) if k != flat]
            if grain in axes and axes[0] != grain:
                axes.reverse()
            elif grain is None and axes[1] != 2 and flat != 2:
                axes.reverse()
            self.uvs.append([(points[i][axes[0]] / size + shift[0], points[i][axes[1]] / size + shift[1]) for i in face])

    def box(self, x, y, z, mat, bevel=0.02, grain="long"):
        """x, y, z = (low, high). A bevel gives each edge one small face, so that it catches the light."""
        low, high = [min(v) for v in (x, y, z)], [max(v) for v in (x, y, z)]
        size = [h - l for l, h in zip(low, high)]
        if grain == "long":
            grain = max(range(3), key=lambda k: size[k])
        b = min(bevel, min(size) * 0.45)
        if b <= 0:
            points = [(x_, y_, z_) for x_ in (low[0], high[0]) for y_ in (low[1], high[1]) for z_ in (low[2], high[2])]
            self.add(points, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)], mat, None, grain)
            return
        points, index = [], {}
        for corner in range(8):
            signs = [(corner >> k) & 1 for k in range(3)]
            for axis in range(3):  # The point that touches the face of this axis.
                p = [(high[k] - (0 if k == axis else b)) if signs[k] else (low[k] + (0 if k == axis else b)) for k in range(3)]
                index[corner, axis] = len(points)
                points.append(p)
        faces = []
        middle = Vector([(l + h) / 2 for l, h in zip(low, high)])

        def face(ids):
            p = [Vector(points[i]) for i in ids]
            n = (p[1] - p[0]).cross(p[2] - p[0])
            faces.append(ids if n.dot(sum(p, Vector()) / len(p) - middle) > 0 else ids[::-1])

        for axis in range(3):
            u, v = [k for k in range(3) if k != axis]
            for side in (0, 1):
                face([index[(side << axis) | (i << u) | (j << v), axis] for i, j in ((0, 0), (1, 0), (1, 1), (0, 1))])
            for i in (0, 1):
                for j in (0, 1):
                    c0 = (i << u) | (j << v)
                    c1 = c0 | (1 << axis)
                    face([index[c0, u], index[c1, u], index[c1, v], index[c0, v]])
        for corner in range(8):
            face([index[corner, k] for k in range(3)])
        self.add(points, faces, mat, None, grain)

    def beam(self, a, b, wide, high=None, mat="VenueTimber", bevel=0.02, up=(0, 0, 1)):
        """A square bar from a to b."""
        high = high or wide
        length = (Vector(b) - Vector(a)).length
        with self.move(aim(a, b, up)):
            self.box((0, length), (-wide / 2, wide / 2), (-high / 2, high / 2), mat, bevel, 0)

    def rings(self, rings, mat, caps=(True, True), closed=False, around=None, uvs=True):
        """Joins rings of points. Each ring is counter-clockwise when you look back along the path."""
        n, size = len(rings[0]), MATERIALS[mat][1] or 1.0
        points = [Vector(p) for ring in rings for p in ring]
        faces, maps = [], []
        way = [0.0]
        for r in range(1, len(rings) + (1 if closed else 0)):
            a, b = rings[r - 1], rings[r % len(rings)]
            way.append(way[-1] + sum((Vector(p) - Vector(q)).length for p, q in zip(a, b)) / n)
        girth = around or max(sum((Vector(ring[i]) - Vector(ring[i - 1])).length for i in range(n)) for ring in rings)
        for r in range(len(way) - 1):
            r1 = (r + 1) % len(rings)
            for i in range(n):
                j = (i + 1) % n
                faces.append((r * n + i, r * n + j, r1 * n + j, r1 * n + i))
                v0, v1 = i / n * girth / size, (i + 1) / n * girth / size
                maps.append([(way[r] / size, v0), (way[r] / size, v1), (way[r + 1] / size, v1), (way[r + 1] / size, v0)])
        for k, ids in ((0, range(n)[::-1]), (1, range((len(rings) - 1) * n, len(rings) * n))):
            if caps[k] and not closed:
                faces.append(tuple(ids))
                spread = [max(points[i][a] for i in ids) - min(points[i][a] for i in ids) for a in range(3)]
                u, v = sorted(sorted(range(3), key=lambda a: spread[a])[1:])
                maps.append([(points[i][u] / size, points[i][v] / size) for i in ids])
        self.add(points, faces, mat, maps)

    def tube(self, path, radius, mat, sides=8, caps=True, closed=False, up=(0, 0, 1)):
        """A round bar along a path. radius = one number or one for each point."""
        path = [Vector(p) for p in path]
        rings = []
        for i, p in enumerate(path):
            before = path[i - 1] if i or closed else p
            after = path[(i + 1) % len(path)] if i + 1 < len(path) or closed else p
            frame = aim(p, p + (after - before), up)
            r = radius[i] if isinstance(radius, (list, tuple)) else radius
            rings.append([frame @ Vector((0, r * math.cos(t), r * math.sin(t))) for t in (2 * math.pi * k / sides + math.pi / sides for k in range(sides))])
        self.rings(rings, mat, (caps, caps), closed)

    def turned(self, profile, mat, sides=12, caps=True):
        """A round shape around Z. profile = (radius, height), from low to high."""
        self.rings([[(r * math.cos(2 * math.pi * k / sides), r * math.sin(2 * math.pi * k / sides), z) for k in range(sides)] for r, z in profile], mat, (caps, caps))

    def panel(self, part, wide, high, mat="VenuePrint", sheet=None, thick=0.0, back=True):
        """A print or window that looks to -X. Its middle is the origin. back = the other side also shows the print."""
        sheet = sheet or PRINT
        total = (2048, 2048) if sheet is PRINT else (1024, 1024)
        x0, y0, x1, y1 = sheet[part] if isinstance(part, str) else part
        u0, u1, v0, v1 = (x0 + 1) / total[0], (x1 - 1) / total[0], 1 - (y1 - 1) / total[1], 1 - (y0 + 1) / total[1]
        w, h, t = wide / 2, high / 2, thick / 2
        quad = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
        self.add([(-t, w, -h), (-t, -w, -h), (-t, -w, h), (-t, w, h)], [(0, 1, 2, 3)], mat, [quad])
        if back and t > 0:
            self.add([(t, -w, -h), (t, w, -h), (t, w, h), (t, -w, h)], [(0, 1, 2, 3)], mat, [quad])

    def cloth(self, part, wide, high, bend, columns=8, rows=4, mat="VenuePrint", outline=None, loose=None):
        """A print with waves. bend(u, v) gives the offset along X. outline(u, v) can change the place in the plane.
        loose(u, v) = how far the wind moves a point, 0 to 1."""
        x0, y0, x1, y1 = PRINT[part]
        points, uvs, moves = [], [], []
        for j in range(rows + 1):
            for i in range(columns + 1):
                u, v = i / columns, j / rows
                a, b = outline(u, v) if outline else (u, v)
                points.append((bend(u, v), (0.5 - a) * wide, (b - 0.5) * high))
                moves.append((loose(u, v) if loose else 0.0, 0.9 * u + 0.25 * v))
                uvs.append(((x0 + 1 + (x1 - x0 - 2) * u) / 2048, 1 - (y1 - 1 - (y1 - y0 - 2) * v) / 2048))
        faces = [(j * (columns + 1) + i, j * (columns + 1) + i + 1, (j + 1) * (columns + 1) + i + 1, (j + 1) * (columns + 1) + i) for j in range(rows) for i in range(columns)]
        self.add(points, faces, "VenueCloth" if loose else mat, [[uvs[i] for i in f] for f in faces], moves=moves)

    def spectator(self, name, kind, delay=0.0):
        """A person of Art/venue_people.py. kind = near, middle or small."""
        data = venue_people.load(name, PICTURES)
        self.add(data[kind + "_points"].tolist(), data[kind + "_faces"].tolist(), f"VenuePerson{name[-1].upper()}", data[kind + "_uvs"].tolist(), moves=[(float(w), delay) for w in data[kind + "_weight"]])

    def snow(self, x, y, z, thick=0.2, step=0.8, rough=0.35, hang=0.04):
        """A layer of snow on a flat top. The edge is round and not straight."""
        seed = self.rng.uniform(0, 500)

        def marks(low, high):
            soft = min(thick * 0.9, (high - low) * 0.3)
            count = max(1, round((high - low - 2 * soft) / step))
            return [low - hang, low + soft * 0.25, low + soft] + [low + soft + (high - low - 2 * soft) * k / count for k in range(1, count)] + [high - soft, high - soft * 0.25, high + hang]

        xs, ys = marks(min(x), max(x)), marks(min(y), max(y))
        profile = lambda k, n: (0.0, 0.62, 0.94)[k] if k < 3 else (0.0, 0.62, 0.94)[n - 1 - k] if n - 1 - k < 3 else 1.0
        points = []
        for i, px in enumerate(xs):
            for j, py in enumerate(ys):
                n = noise.noise(Vector((px * 0.7 + seed, py * 0.7, 3.0)))
                n2 = noise.noise(Vector((px * 2.1 + seed, py * 2.1, 9.0)))
                up = min(profile(i, len(xs)), profile(j, len(ys)))
                jag = hang * n2 * 1.4
                points.append((px + (jag if i in (0, len(xs) - 1) else 0), py + (jag if j in (0, len(ys) - 1) else 0),
                               z - 0.02 - (hang * (0.6 + n2) if up == 0 else 0) + thick * up * (1 + rough * n)))
        m = len(ys)
        self.add(points, [(i * m + j, (i + 1) * m + j, (i + 1) * m + j + 1, i * m + j + 1) for i in range(len(xs) - 1) for j in range(m - 1)], "VenueSnow")

    def snow_line(self, a, b, wide, thick=0.08, step=0.7):
        """Snow on the top of a bar or cable."""
        a, b = Vector(a), Vector(b)
        length = (b - a).length
        count = max(2, int(length / step))
        seed, rings = self.rng.uniform(0, 500), []
        frame = aim(a, b)
        for k in range(count + 1):
            t = k / count
            n = noise.noise(Vector((t * length * 1.3 + seed, 0, 0)))
            end = 0.35 if k in (0, count) else 1.0
            w, h = wide / 2 * (1 + 0.2 * n) * end, thick * (1 + 0.6 * n) * end
            rings.append([frame @ Vector((t * length, w * c, h * s - 0.01)) for c, s in ((1.0, 0.0), (0.72, 0.8), (0.0, 1.0), (-0.72, 0.8), (-1.0, 0.0))])
        self.rings(rings, "VenueSnow", (False, False))

    def drift(self, rx, ry, high=0.35, sides=14, z=0.0):
        """Snow that the wind put against the foot of something."""
        seed = self.rng.uniform(0, 500)
        rings = []
        # The outer ring goes far down. On a slope, the lower side must not show an open edge.
        for part, up in ((1.10, -0.8 * max(rx, ry) / high), (1.0, -0.25), (0.82, 0.10), (0.55, 0.65), (0.22, 1.0)):
            ring = []
            for k in range(sides):
                t = 2 * math.pi * k / sides
                n = 1 + 0.30 * noise.noise(Vector((math.cos(t) * 1.4 + seed, math.sin(t) * 1.4, 0)))
                ring.append((rx * part * n * math.cos(t), ry * part * n * math.sin(t), z + high * up * n))
            rings.append(ring)
        self.rings(rings, "VenueSnow", (False, True))

    def icicles(self, a, b, count, longest=0.5):
        a, b = Vector(a), Vector(b)
        for _ in range(count):
            p = a.lerp(b, self.rng.random())
            r, h = self.rng.uniform(0.012, 0.03), self.rng.uniform(0.15, 1.0) * longest
            self.add([p + Vector((r, 0, 0)), p + Vector((-r / 2, r, 0)), p + Vector((-r / 2, -r, 0)), p + Vector((0, 0, -h))], [(1, 0, 3), (2, 1, 3), (0, 2, 3)], "VenueIce")

    def truss(self, a, b, size=0.8, bays=10, rod=0.05, mat="VenueSteel", up=(0, 0, 1), sides=4):
        """A square lattice beam."""
        length, h = (Vector(b) - Vector(a)).length, size / 2
        with self.move(aim(a, b, up)):
            corners = [(h, h), (-h, h), (-h, -h), (h, -h)]
            for y, z in corners:
                self.tube([(0, y, z), (length, y, z)], rod, mat, sides, False)
            for k in range(bays):
                x0, x1 = length * k / bays, length * (k + 1) / bays
                for i in range(4):
                    p, q = corners[i], corners[(i + 1) % 4]
                    if k % 2:
                        p, q = q, p
                    self.tube([(x0, *p), (x1, *q)], rod * 0.55, mat, 3, False)
            for x in (0, length):
                self.box((x - 0.03, x + 0.03), (-h - rod, h + rod), (-h - rod, h + rod), mat, 0.0)

    def person(self, x, y, z, turn=0.0, tall=1.0, sit=False, arms="down", detail=True):
        """A simple spectator. Looks to -X. Without detail: no gloves, no goggles and fewer sides."""
        r = self.rng
        cell = lambda row, column: [((column + a) / 8, 1 - (row + b) / 8) for a, b in ((0.06, 0.94), (0.94, 0.94), (0.94, 0.06), (0.06, 0.06))]
        jacket, trousers = cell(r.randrange(4), r.randrange(8)), cell(4 + r.randrange(2), r.randrange(8))
        hat, skin = cell(6, r.randrange(8)), cell(7, r.randrange(8))

        def loft(rings, uv, cap=True):
            n, points, faces, maps = len(rings[0]), [p for ring in rings for p in ring], [], []
            (u0, v0), (u1, _), (_, v1) = uv[0], uv[1], uv[2]
            for k in range(len(rings) - 1):
                b0, b1 = v0 + (v1 - v0) * k / (len(rings) - 1), v0 + (v1 - v0) * (k + 1) / (len(rings) - 1)
                for i in range(n):
                    j = (i + 1) % n
                    a0, a1 = u0 + (u1 - u0) * i / n, u0 + (u1 - u0) * (i + 1) / n
                    faces.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
                    maps.append([(a0, b0), (a1, b0), (a1, b1), (a0, b1)])
            if cap:
                faces.append(tuple(range((len(rings) - 1) * n, len(rings) * n)))
                maps.append([((u0 + u1) / 2, v1)] * n)
            self.add(points, faces, "VenueCrowd", maps)

        ring = lambda cx, cy, cz, rx, ry, n=7 if detail else 5: [(cx + rx * math.cos(2 * math.pi * k / n), cy + ry * math.sin(2 * math.pi * k / n), cz) for k in range(n)]
        limb = lambda a, b, r0, r1, uv: loft([[aim(a, b) @ Vector((e, rr * math.cos(t), rr * math.sin(t))) for t in (0.8, 2.37, 3.94, 5.5)] for e, rr in ((0, r0), ((Vector(b) - Vector(a)).length, r1))], uv)
        with self.move(at(x, y, z, rz=turn) @ Matrix.Scale(tall, 4)):
            hip = 0.45 if sit else 0.86
            for side in (-0.11, 0.11):
                if sit:
                    limb((0, side, hip), (-0.42, side * 1.3, hip), 0.10, 0.09, trousers)
                    limb((-0.42, side * 1.3, hip + 0.05), (-0.44, side * 1.3, 0.0), 0.085, 0.09, trousers)
                else:
                    limb((-0.03, side * 1.3, 0.0), (0, side, hip + 0.05), 0.095, 0.105, trousers)
            # The coat covers the top of the legs. The belt is narrow and the shoulders are round.
            low, m = 0.02 if sit else 0.17, 8 if detail else 6
            loft([ring(0, 0, hip - low, 0.185, 0.245, m), ring(0, 0, hip + 0.16, 0.165, 0.205, m), ring(0, 0, hip + 0.42, 0.170, 0.245, m),
                  ring(0.01, 0, hip + 0.56, 0.120, 0.185, m), ring(0.01, 0, hip + 0.66, 0.085, 0.085, m)], jacket)
            for side in (-1, 1):
                shoulder, bend = Vector((0, 0.21 * side, hip + 0.49)), None
                if arms == "up" or (arms == "one" and side == 1):
                    bend, hand = Vector((-0.10, 0.40 * side, hip + 0.68)), Vector((-0.14, 0.33 * side + r.uniform(-0.10, 0.10), hip + 0.98))
                elif sit or arms == "front":
                    bend, hand = Vector((-0.02, 0.31 * side, hip + 0.22)), Vector((-0.30, 0.13 * side, hip + 0.20))
                else:
                    bend, hand = Vector((0.03, 0.32 * side, hip + 0.22)), Vector((-0.06, 0.31 * side, hip - 0.03))
                limb(shoulder, bend, 0.085, 0.070, jacket)
                limb(bend, hand, 0.070, 0.055, jacket)
                way = (hand - bend).normalized()
                if detail:
                    limb(hand - way * 0.03, hand + way * 0.13, 0.058, 0.040, trousers)
            head = hip + 0.78
            loft([ring(-0.01, 0, head - 0.13, 0.05, 0.05), ring(-0.02, 0, head - 0.07, 0.095, 0.078), ring(-0.015, 0, head + 0.05, 0.108, 0.092)], skin, False)
            if detail:
                loft([ring(-0.012, 0, head + 0.015, 0.119, 0.103), ring(-0.012, 0, head + 0.055, 0.119, 0.103)], cell(4, 0), False)  # Goggles.
            loft([ring(-0.005, 0, head + 0.05, 0.122, 0.106), ring(0, 0, head + 0.13, 0.105, 0.092), ring(0.01, 0, head + 0.185, 0.04, 0.04)], hat)

    # ---- Output

    def triangles(self):
        return sum(len(f) - 2 for f in self.faces)

    def build(self, name, plain=False):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.points, [], self.faces)
        used = [m for m in MATERIALS if m in self.mats]
        for m in used:
            mesh.materials.append(make_material(m, plain))
        mesh.polygons.foreach_set("material_index", [used.index(m) for m in self.mats])
        layer = mesh.uv_layers.new(name="UVMap")
        layer.data.foreach_set("uv", [c for face in self.uvs for uv in face for c in uv])
        if any(m in MOVES for m in used):
            layer = mesh.uv_layers.new(name="Move")
            layer.data.foreach_set("uv", [c for face in self.moves for a, b in face for c in (a, 1 - b)])
            mesh.uv_layers.active_index = 0
        mesh.polygons.foreach_set("use_smooth", [True] * len(self.faces))
        mesh.update()
        mesh.set_sharp_from_angle(angle=math.radians(50))
        # Snow, people and air tubes are round everywhere.
        soft = {i for i, m in enumerate(used) if m in ("VenueSnow", "VenueCrowd") or m.startswith("VenuePerson")}
        edges = mesh.attributes.get("sharp_edge")
        if edges:
            keep = [d.value for d in edges.data]
            for p in mesh.polygons:
                if p.material_index in soft:
                    for loop in p.loop_indices:
                        keep[mesh.loops[loop].edge_index] = False
            edges.data.foreach_set("value", keep)
        thing = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        bpy.context.view_layer.objects.active = thing
        even = thing.modifiers.new("Even", "WEIGHTED_NORMAL")  # Large faces stay flat, only the bevel turns.
        even.keep_sharp = True
        even.weight = 100
        bpy.ops.object.modifier_apply(modifier=even.name)
        return thing


# ---------------------------------------------------------------- Models
# Each function fills one Model. "far" = the simple version.

FAR = {}
MODELS = {}


def model(function):
    MODELS[function.__name__] = function
    return function


def far(function):
    FAR[function.__name__[4:]] = function
    return function


def window(m, y, z, wide, high, part="wide", shutters=None, sill=True, x=0.0):
    """A lit window in a wall that looks to -X at the given x."""
    with m.move(at(x, y, z)):
        with m.move(at(-0.03)):
            m.panel(part, wide, high, "VenueWindow", PANE, back=False)
        f = 0.09
        for s in (-1, 1):
            m.box((-0.09, 0.02), (s * wide / 2, s * (wide / 2 + f)), (-high / 2 - f, high / 2 + f), "VenueWhite", 0.012)
        m.box((-0.09, 0.02), (-wide / 2, wide / 2), (high / 2, high / 2 + f), "VenueWhite", 0.012)
        if sill:
            m.box((-0.17, 0.02), (-wide / 2 - 0.14, wide / 2 + 0.14), (-high / 2 - f, -high / 2), "VenueWhite", 0.015)
            m.snow((-0.17, -0.02), (-wide / 2 - 0.12, wide / 2 + 0.12), -high / 2 + 0.01, 0.09, 1.5)
        if shutters:
            for s in (-1, 1):
                edge = s * (wide / 2 + f + 0.02)
                m.box((-0.07, 0.0), (edge, edge + s * wide * 0.42), (-high / 2, high / 2), shutters, 0.012, 2)
                for dz in (-0.3, 0.3):
                    m.box((-0.10, -0.06), (edge + s * 0.03, edge + s * (wide * 0.42 - 0.03)), (dz * high - 0.05, dz * high + 0.05), "VenueWoodDark", 0.0)


def gable_roof(m, x0, x1, half, eave, top, over=0.9, snow=0.45, thick=0.22, rafters=True):
    """A roof with its ridge along X. half = half of the width, eave and top = heights of the wall and of the ridge."""
    slope = math.atan2(top - eave, half)
    length = math.hypot(top - eave, half) + over
    for s in (-1, 1):
        # The frame starts at the ridge. Its X follows the slope down.
        frame = Matrix.Translation((0, 0, top)) @ Matrix.Rotation(math.radians(90 * s), 4, "Z") @ Matrix.Rotation(slope, 4, "Y")
        with m.move(frame):
            a, b = (x0, x1) if s < 0 else (-x1, -x0)
            m.box((-0.02, length), (a, b), (0.0, thick), "VenueWoodDark", 0.03, 0)
            m.snow((-0.05, length - 0.05), (a + 0.04, b - 0.04), thick, snow, 0.9)
            m.box((length - 0.02, length + 0.05), (a, b), (-0.08, thick + 0.03), "VenueTimber", 0.02)
            for edge in (a, b):
                m.box((0, length), (edge - 0.05, edge + 0.05), (-0.20, thick + 0.04), "VenueTimber", 0.02)
            if rafters:
                count = max(2, round((b - a) / 1.3))
                for k in range(count + 1):
                    y = a + 0.25 + (b - a - 0.5) * k / count
                    m.box((0.1, length - 0.12), (y - 0.07, y + 0.07), (-0.18, 0.0), "VenueTimber", 0.0)
    m.tube([(x0 - 0.02, 0, top + thick + snow * 0.55), (x1 + 0.02, 0, top + thick + snow * 0.55)], snow * 0.62, "VenueSnow", 8)
    for s in (-1, 1):
        y, z = s * (half + over * math.cos(slope)), eave - over * math.sin(slope) + 0.02
        m.icicles((x0 + 0.2, y, z), (x1 - 0.2, y, z), 16, 0.55)


def gable_wall(m, x, half, eave, top, mat, thick=0.18):
    """The three-sided part of a wall below the roof."""
    a = [(x, -half, eave), (x, half, eave), (x, 0, top)]
    b = [(x + thick, *p[1:]) for p in a]
    m.add(a + b, [(0, 2, 1), (3, 4, 5), (0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5)], mat, None, 1)


def railing(m, a, b, high=1.0, posts=5, mat="VenueTimber", bars=True):
    a, b = Vector(a), Vector(b)
    up = Vector((0, 0, high))
    m.beam(a + up, b + up, 0.10, 0.07, mat, 0.012)
    m.beam(a + up * 0.14, b + up * 0.14, 0.05, 0.05, mat, 0)
    for k in range(posts):
        p = a.lerp(b, k / (posts - 1))
        m.beam(p, p + up, 0.09, 0.09, mat, 0.01, (0, 1, 0))
    if bars:
        count = int((b - a).length / 0.24)
        for k in range(1, count):
            p = a.lerp(b, k / count)
            m.beam(p + up * 0.14, p + up * 0.98, 0.10, 0.022, "VenueWood", 0, (b - a))
    m.snow_line(a + up * 1.035, b + up * 1.035, 0.10, 0.07)


@model
def chalet_a(m):
    """Two floors on a stone base. 11 m wide. The base goes 8 m into the slope."""
    half, back, floor = 5.0, 10.0, 0.9
    m.box((0.0, back), (-half, half), (-8.0, floor), "VenueStone", 0.05)
    m.box((-0.08, back + 0.08), (-half - 0.08, half + 0.08), (floor, floor + 0.2), "VenueTimber", 0.03)
    m.box((0.12, back - 0.12), (-half + 0.12, half - 0.12), (floor + 0.2, 3.7), "VenueWood", 0, 1)
    m.box((0.06, back - 0.06), (-half + 0.06, half - 0.06), (3.7, 6.3), "VenueWoodDark", 0, 1)
    eave, top = 6.3, 8.9
    for x in (0.06, back - 0.24):
        gable_wall(m, x, half - 0.06, eave, top, "VenueWoodDark")
    for x in (0.0, back):
        for y in (-half + 0.02, half - 0.02):
            m.beam((x, y, floor + 0.2), (x, y, eave), 0.32, 0.32, "VenueTimber", 0.03, (0, 1, 0))
        m.beam((x, -half, 3.7), (x, half, 3.7), 0.24, 0.28, "VenueTimber", 0.03)
        m.beam((x, -half, eave), (x, half, eave), 0.22, 0.24, "VenueTimber", 0.03)
        m.beam((x, 0, eave), (x, 0, top - 0.1), 0.22, 0.22, "VenueTimber", 0.03, (0, 1, 0))
        for s in (-1, 1):
            m.beam((x, s * 1.9, eave), (x, 0, eave + 1.7), 0.16, 0.18, "VenueTimber", 0.02)
    gable_roof(m, -1.9, back + 0.9, half, eave, top, 1.1, 0.50)
    # Balcony with supports.
    m.box((-1.45, 0.0), (-half, half), (3.55, 3.72), "VenueWood", 0.02, 1)
    railing(m, (-1.38, -half + 0.05, 3.72), (-1.38, half - 0.05, 3.72), 1.0, 7)
    for y in (-half + 0.1, -1.7, 1.7, half - 0.1):
        m.beam((-1.35, y, 3.55), (-0.02, y, 2.45), 0.15, 0.17, "VenueTimber", 0.02)
    m.snow((-1.35, -0.75), (-half + 0.3, -2.0), 3.71, 0.16, 0.8)
    m.icicles((-1.45, -half, 3.56), (-1.45, half, 3.56), 14, 0.4)
    # Ground floor.
    m.box((-0.05, 0.12), (-0.62, 0.62), (floor + 0.2, 3.25), "VenueTimber", 0.02)
    with m.move(at(-0.06, 0, 2.15)):
        m.panel("door", 0.92, 2.0, "VenueWindow", PANE, back=False)
    for y in (-3.15, 3.15):
        window(m, y, 2.35, 1.5, 1.35, "wide", "VenueTeal", x=0.12)
    # First floor.
    for y in (-3.3, 3.3):
        window(m, y, 4.95, 1.15, 1.35, "tall", "VenueTeal", x=0.06)
    window(m, 0, 4.85, 1.7, 1.9, "wide", None, False, x=0.06)
    window(m, -1.0, 6.95, 0.8, 0.8, "tall", None, True, x=0.06)
    window(m, 1.0, 6.95, 0.8, 0.8, "tall", None, True, x=0.06)
    for s in (-1, 1):  # Side windows.
        with m.move(at(0, s * (half - 0.12), 0, rz=-90 * s)):
            for k, dx in enumerate((2.2, 5.0, 7.8)):
                window(m, dx * s, 2.35, 1.2, 1.3, "wide", "VenueTeal")
                window(m, dx * s, 4.95, 1.0, 1.2, "tall", None, True, x=-0.06)
    # Steps, lamp, wood store, skis.
    for k in range(6):
        m.box((-0.5 - 0.32 * k - 0.36, -0.5 - 0.32 * k), (-1.0, 1.0), (-2.4, 0.92 - 0.2 * k), "VenueStone", 0.02)
    for s in (-1, 1):
        m.box((-0.22, 0.0), (s * 0.95 - 0.08, s * 0.95 + 0.08), (2.7, 3.0), "VenueLamp", 0.02)
    for k in range(5):
        for j in range(4):
            m.tube([(-0.62, 3.0 + 0.27 * k + 0.13 * (j % 2), 0.55 + 0.24 * j), (0.0, 3.0 + 0.27 * k + 0.13 * (j % 2), 0.55 + 0.24 * j)], 0.125, "VenueTimber", 7)
    m.box((-0.75, 0.0), (2.7, 4.6), (0.22, 0.40), "VenueTimber", 0.02)
    for k, mat in enumerate(("VenueOrange", "VenueTeal", "VenueRed", "VenueYellow", "VenueWhite")):
        m.beam((-0.42, -2.2 - 0.28 * k, 0.7), (0.05, -2.2 - 0.28 * k, 2.35), 0.20, 0.02, mat, 0, (-1, 0, 0.2))
    # Chimney.
    m.box((6.2, 7.2), (1.6, 2.6), (6.8, 9.9), "VenueStone", 0.04)
    m.box((6.1, 7.3), (1.5, 2.7), (9.9, 10.05), "VenueStone", 0.03)
    m.snow((6.12, 7.28), (1.52, 2.68), 10.05, 0.28, 0.5)
    with m.move(at(back / 2, 0, 0)):
        m.drift(back / 2 + 1.1, half + 1.0, 0.5, 20)


@far
def far_chalet_a(m):
    simple_house(m, 5.0, 10.0, 0.9, 6.3, 8.9, -1.9, 10.9, ((-3.15, 2.35, 1.5, 1.35), (3.15, 2.35, 1.5, 1.35), (0, 2.15, 0.92, 2.0), (-3.3, 4.95, 1.15, 1.35), (3.3, 4.95, 1.15, 1.35), (0, 4.85, 1.7, 1.9)), "VenueWoodDark")
    m.box((-1.45, 0.0), (-5, 5), (3.55, 3.75), "VenueWood", 0, 1)
    m.box((-1.42, -1.36), (-5, 5), (3.8, 4.75), "VenueTimber", 0, 1)
    m.box((6.2, 7.2), (1.6, 2.6), (6.8, 10.2), "VenueStone", 0)


def simple_house(m, half, back, floor, eave, top, x0, x1, windows, mat):
    m.box((0, back), (-half, half), (-8.0, floor), "VenueStone", 0)
    m.box((0.06, back - 0.06), (-half, half), (floor, eave), mat, 0, 1)
    gable_wall(m, 0.06, half, eave, top, mat)
    gable_wall(m, back - 0.24, half, eave, top, mat)
    for s in (-1, 1):
        slope = math.atan2(top - eave, half)
        length = math.hypot(top - eave, half) + 1.0
        with m.move(Matrix.Translation((0, 0, top)) @ Matrix.Rotation(math.radians(90 * s), 4, "Z") @ Matrix.Rotation(slope, 4, "Y")):
            a, b = (x0, x1) if s < 0 else (-x1, -x0)
            m.box((-0.05, length), (a, b), (0.0, 0.22), "VenueWoodDark", 0, 0)
            m.box((-0.2, length - 0.1), (a + 0.05, b - 0.05), (0.22, 0.66), "VenueSnow", 0.2)
    for y, z, w, h in windows:
        with m.move(at(0.02, y, z)):
            m.panel("wide", w, h, "VenueWindow", PANE, back=False)
    for s in (-1, 1):
        with m.move(at(0, s * (half + 0.03), 0, rz=-90 * s)):
            for dx in (0.24, 0.5, 0.76):
                with m.move(at(0, dx * back * s, floor + 1.5)):
                    m.panel("wide", 1.2, 1.3, "VenueWindow", PANE, back=False)


@model
def chalet_b(m):
    """A low mountain restaurant with a deck, tables and sun shades. 14 m wide."""
    half, back, floor = 7.0, 8.0, 0.8
    m.box((0.0, back), (-half, half), (-8.0, floor), "VenueStone", 0.05)
    # Round logs, one above the other.
    count, r = 10, 0.16
    for k in range(count):
        z = floor + r + 2 * r * k * 0.98
        for x in (0.10, back - 0.10):
            m.tube([(x, -half - 0.35, z), (x, half + 0.35, z)], r, "VenueTimber", 8)
        for y in (-half + 0.10, half - 0.10):
            m.tube([(-0.35, y, z + r), (back + 0.35, y, z + r)], r, "VenueTimber", 8)
    m.box((0.12, back - 0.12), (-half + 0.12, half - 0.12), (floor, 4.0), "VenueWoodDark", 0)
    eave, top = 3.95, 6.6
    # The ridge goes along Y: turn the roof.
    with m.move(Matrix.Translation((back / 2, 0, 0)) @ Matrix.Rotation(math.radians(90), 4, "Z")):
        for x in (-half + 0.05, half - 0.23):
            gable_wall(m, x, back / 2, eave, top, "VenueWood")
        gable_roof(m, -half - 1.0, half + 1.0, back / 2, eave, top, 1.3, 0.55)
    m.beam((-0.02, -half, eave - 0.02), (-0.02, half, eave - 0.02), 0.24, 0.26, "VenueTimber", 0.03)
    for y in (-5.1, -2.9, 2.9, 5.1):
        window(m, y, 2.45, 1.55, 1.45, "wide", None, True, x=-0.08)
    m.box((-0.12, 0.1), (-1.25, 1.25), (floor, 3.35), "VenueTimber", 0.02)
    for y in (-0.55, 0.55):
        with m.move(at(-0.13, y, 2.0)):
            m.panel("door", 1.0, 2.15, "VenueWindow", PANE, back=False)
    # The deck.
    deck = -5.2
    m.box((deck, 0.0), (-half, half), (floor - 0.18, floor - 0.02), "VenueWood", 0.02, 1)
    m.box((deck, deck + 0.12), (-half, half), (floor - 0.5, floor - 0.02), "VenueTimber", 0.02)
    for x in (deck + 0.2, deck / 2):
        for k in range(6):
            y = -half + 0.2 + (2 * half - 0.4) * k / 5
            m.beam((x, y, -7.0), (x, y, floor - 0.15), 0.22, 0.22, "VenueTimber", 0.02, (0, 1, 0))
    for y in (-half + 0.06, half - 0.06):
        railing(m, (deck + 0.06, y, floor), (0, y, floor), 1.0, 4)
    railing(m, (deck + 0.06, -half + 0.06, floor), (deck + 0.06, -1.3, floor), 1.0, 5)
    railing(m, (deck + 0.06, 1.3, floor), (deck + 0.06, half - 0.06, floor), 1.0, 5)
    for k in range(5):
        m.box((deck - 0.34 * (k + 1), deck - 0.34 * k), (-1.2, 1.2), (floor - 0.24 - 0.2 * k, floor - 0.16 - 0.2 * k), "VenueWood", 0.015, 1)
    for s in (-1, 1):
        m.beam((deck, s * 1.2, floor - 0.2), (deck - 1.8, s * 1.2, floor - 1.35), 0.08, 0.3, "VenueTimber", 0)
    # A gate with the sign, above the steps.
    for y in (-1.3, 1.3):
        m.beam((deck + 0.06, y, floor - 0.3), (deck + 0.06, y, floor + 3.0), 0.20, 0.20, "VenueTimber", 0.02, (0, 1, 0))
    with m.move(at(deck - 0.06, 0, floor + 2.95)):
        m.box((0.02, 0.12), (-2.0, 2.0), (-0.40, 0.40), "VenueTimber", 0.02)
        m.panel((430, 60, 1618, 290), 3.75, 0.66, back=False)
        m.snow((-0.02, 0.18), (-2.0, 2.0), 0.40, 0.16)
        m.icicles((0.0, -1.9, -0.40), (0.0, 1.9, -0.40), 8, 0.3)
    for index, (x, y) in enumerate(((-3.2, -5.0), (-3.2, -2.6), (-3.2, 2.6), (-3.2, 5.0))):
        with m.move(at(x, y, floor, rz=index * 7 - 10)):
            m.box((-0.42, 0.42), (-0.9, 0.9), (0.70, 0.76), "VenueWood", 0.015)
            for s in (-1, 1):
                m.box((s * 0.78 - 0.15, s * 0.78 + 0.15), (-0.9, 0.9), (0.42, 0.47), "VenueWood", 0.012)
                m.beam((-0.85, s * 0.65, 0.42), (0.85, s * 0.65, 0.42), 0.06, 0.08, "VenueTimber", 0)
                m.beam((-0.55, s * 0.65, 0), (-0.2, s * 0.65, 0.7), 0.06, 0.08, "VenueTimber", 0)
                m.beam((0.55, s * 0.65, 0), (0.2, s * 0.65, 0.7), 0.06, 0.08, "VenueTimber", 0)
            if index % 3 == 0:
                m.snow((-0.4, 0.4), (-0.88, 0.88), 0.76, 0.13)
            else:
                for p in ((-0.78, 0.3, 180), (0.78, -0.3, 0), (0.78, 0.5, 0)):
                    m.person(p[0], p[1], -0.0, p[2], 1.0, True, "front")
            m.tube([(0, 0, 0), (0, 0, 2.65)], 0.03, "VenueWhite", 6)
            mat = ("VenuePadOrange", "VenuePadTeal", "VenuePadWhite", "VenuePadOrange")[index]
            m.turned([(1.55, 2.13), (1.55, 2.20), (0.05, 2.75)], mat, 8)
            m.turned([(1.34, 2.24), (1.22, 2.36), (0.70, 2.58), (0.05, 2.86)], "VenueSnow", 8, False)
    m.box((1.4, 2.6), (-4.4, -3.2), (3.8, 7.6), "VenueStone", 0.04)
    m.box((1.3, 2.7), (-4.5, -3.1), (7.6, 7.75), "VenueStone", 0.03)
    m.snow((1.32, 2.68), (-4.48, -3.12), 7.75, 0.25, 0.5)
    with m.move(at(back / 2 - 0.4, 0, 0)):
        m.drift(back / 2 + 1.0, half + 1.2, 0.45, 20)


@far
def far_chalet_b(m):
    half, back = 7.0, 8.0
    with m.move(Matrix.Translation((back / 2, 0, 0)) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Translation((-half, 0, 0))):
        simple_house(m, back / 2, 2 * half, 0.8, 3.95, 6.6, -1.0, 2 * half + 1.0, (), "VenueTimber")
    for y in (-5.1, -2.9, 2.9, 5.1):
        with m.move(at(-0.06, y, 2.45)):
            m.panel("wide", 1.55, 1.45, "VenueWindow", PANE, back=False)
    with m.move(at(-0.06, 0, 2.0)):
        m.panel("door", 2.0, 2.15, "VenueWindow", PANE, back=False)
    m.box((-5.2, 0), (-half, half), (0.3, 0.78), "VenueWood", 0, 1)
    m.box((-5.2, -5.1), (-half, half), (0.9, 1.8), "VenueTimber", 0, 1)
    for i, y in enumerate((-5.0, -2.6, 2.6, 5.0)):
        with m.move(at(-3.2, y, 0.8)):
            m.turned([(1.55, 2.13), (0.05, 2.8)], ("VenuePadOrange", "VenuePadTeal", "VenuePadWhite", "VenuePadOrange")[i], 6)
    m.box((1.4, 2.6), (-4.4, -3.2), (3.8, 7.9), "VenueStone", 0)


START_HALF = 12.0  # Half of the free width.


@model
def start_house(m):
    """Timber start hall. Riders go through the middle: 24 m wide, 5.4 m high. The origin is the middle of the opening."""
    w, high, deep = START_HALF, 5.4, 5.0
    for s in (-1, 1):
        # A cabin at each side.
        inner, outer = s * (w + 0.3), s * (w + 5.3)
        m.box((0.0, deep), (inner, outer), (-4.0, 0.5), "VenueStone", 0.04)
        m.box((0.1, deep - 0.1), (inner + s * 0.1, outer - s * 0.1), (0.5, 5.2), "VenueWood", 0, 1)
        for x in (0.0, deep):
            for y in (inner, outer):
                m.beam((x, y, 0.3), (x, y, high), 0.42, 0.42, "VenueTimber", 0.04, (0, 1, 0))
        for z in (0.55, 5.1):
            m.beam((-0.02, inner, z), (-0.02, outer, z), 0.26, 0.28, "VenueTimber", 0.03)
            m.beam((0, inner - s * 0.02, z), (deep, inner - s * 0.02, z), 0.26, 0.28, "VenueTimber", 0.03)
        middle = (inner + outer) / 2
        window(m, middle, 2.75, 3.0, 1.35, "row", None, True, x=0.08)
        with m.move(at(0, inner, 0, rz=-90 * -s)):
            window(m, 2.5 * -s, 2.7, 2.4, 1.3, "row", None, True, x=-0.06)
        with m.move(at(-0.05, middle, 4.25)):
            m.panel("fence_a" if s > 0 else "fence_b", 4.2, 1.05, thick=0.04)
        # Padding at the inner corners.
        for x in (-0.12, deep + 0.12):
            m.box((x - 0.28, x + 0.28), (inner - s * 0.36, inner + s * 0.30), (-1.2, 2.1), "VenuePadOrange", 0.09)
        m.beam((0.0, inner, 3.4), (0.0, inner - s * 1.9, high + 0.05), 0.26, 0.28, "VenueTimber", 0.03)
        m.beam((deep, inner, 3.4), (deep, inner - s * 1.9, high + 0.05), 0.26, 0.28, "VenueTimber", 0.03)
    # Roof trusses over the opening.
    long = w + 5.5
    for x in (0.0, deep / 2, deep):
        m.beam((x, -long, high + 0.2), (x, long, high + 0.2), 0.34, 0.42, "VenueTimber", 0.04)
        m.beam((x, -long + 0.6, high + 1.75), (x, long - 0.6, high + 1.75), 0.28, 0.32, "VenueTimber", 0.04)
        if x != deep / 2:
            for k in range(17):
                y0, y1 = -long + 0.8 + (2 * long - 1.6) * k / 17, -long + 0.8 + (2 * long - 1.6) * (k + 1) / 17
                a, b = (high + 0.35, high + 1.65) if k % 2 else (high + 1.65, high + 0.35)
                m.beam((x, y0, a), (x, y1, b), 0.16, 0.20, "VenueTimber", 0.02)
    with m.move(at(deep / 2, 0, high + 1.95, ry=7)):
        m.box((-deep / 2 - 1.3, deep / 2 + 1.0), (-long - 0.5, long + 0.5), (0.0, 0.20), "VenueWoodDark", 0.03, 0)
        m.snow((-deep / 2 - 1.25, deep / 2 + 0.95), (-long - 0.45, long + 0.45), 0.20, 0.55, 1.6)
        m.icicles((deep / 2 + 0.95, -long, 0.0), (deep / 2 + 0.95, long, 0.0), 45, 0.8)
        m.icicles((-deep / 2 - 1.25, -long, 0.0), (-deep / 2 - 1.25, long, 0.0), 40, 0.6)
    # Signs, both sides.
    with m.move(at(-0.30, 0, high + 0.98)):
        m.panel("main", 13.0, 13.0 * 384 / 2048 * 0.72, thick=0.06)
    with m.move(at(deep + 0.30, 0, high + 0.98, rz=180)):
        m.panel("start", 15.0, 15.0 * 192 / 2048, thick=0.06)
    # Lamps below the beam.
    for k in range(7):
        y = -9 + 3 * k
        m.beam((deep / 2, y, high), (deep / 2, y, high - 0.35), 0.03, 0.03, "VenueSteelDark", 0, (0, 1, 0))
        with m.move(at(deep / 2, y, high - 0.62)):
            m.turned([(0.30, 0.0), (0.26, 0.10), (0.06, 0.28)], "VenueNavy", 8)
            m.turned([(0.05, -0.05), (0.19, 0.0)], "VenueLamp", 8)
    # Two start posts with a time clock at one side.
    for y in (-w + 1.2, w - 1.2):
        m.box((deep / 2 - 0.12, deep / 2 + 0.12), (y - 0.12, y + 0.12), (-1.5, 1.25), "VenueRed", 0.03)
        m.snow((deep / 2 - 0.12, deep / 2 + 0.12), (y - 0.12, y + 0.12), 1.25, 0.12)
    for s in (-1, 1):
        with m.move(at(deep / 2, s * (w + 2.8), 0.1)):
            m.drift(deep / 2 + 1.4, 3.6, 0.55, 18)


@far
def far_start_house(m):
    w, high, deep, long = START_HALF, 5.4, 5.0, START_HALF + 5.5
    for s in (-1, 1):
        m.box((0.0, deep), (s * (w + 0.3), s * (w + 5.3)), (-4.0, 0.5), "VenueStone", 0)
        m.box((0.0, deep), (s * (w + 0.3), s * (w + 5.3)), (0.5, high), "VenueWood", 0, 1)
        with m.move(at(-0.05, s * (w + 2.8), 2.75)):
            m.panel("row", 3.0, 1.35, "VenueWindow", PANE, back=False)
        with m.move(at(-0.05, s * (w + 2.8), 4.25)):
            m.panel("fence_a" if s > 0 else "fence_b", 4.2, 1.05, thick=0.04)
    for x in (0.0, deep):
        m.box((x - 0.15, x + 0.15), (-long, long), (high, high + 0.4), "VenueTimber", 0)
        m.box((x - 0.15, x + 0.15), (-long, long), (high + 1.6, high + 1.9), "VenueTimber", 0)
        for k in range(16):
            y0, y1 = -long + 2 * long * k / 16, -long + 2 * long * (k + 1) / 16
            a, b = (high + 0.35, high + 1.65) if k % 2 else (high + 1.65, high + 0.35)
            m.beam((x, y0, a), (x, y1, b), 0.16, 0.20, "VenueTimber", 0)
    with m.move(at(deep / 2, 0, high + 1.95, ry=7)):
        m.box((-deep / 2 - 1.3, deep / 2 + 1.0), (-long - 0.5, long + 0.5), (0.0, 0.20), "VenueWoodDark", 0)
        m.box((-deep / 2 - 1.2, deep / 2 + 0.9), (-long - 0.4, long + 0.4), (0.20, 0.72), "VenueSnow", 0.2)
    with m.move(at(-0.30, 0, high + 0.98)):
        m.panel("main", 13.0, 1.75, thick=0.06)
    with m.move(at(deep + 0.30, 0, high + 0.98, rz=180)):
        m.panel("start", 15.0, 1.4, thick=0.06)


@model
def finish_arch(m):
    """Steel gantry with the main print. The free width is 64 m and the free height is 11 m."""
    side, low = 33.2, 12.2
    for s in (-1, 1):
        with m.move(at(0, s * side, 0)):
            for dx in (-1.1, 1.1):  # Two lattice legs.
                m.truss((dx, 0, -2.5), (dx, 0, low + 2.3), 0.62, 14, 0.045, up=(0, 1, 0))
            for z in (4.0, 8.2, low - 0.4):
                m.beam((-1.1, 0, z), (1.1, 0, z), 0.10, 0.10, "VenueSteel", 0)
            m.box((-2.0, 2.0), (-1.0, 1.0), (-2.5, 0.25), "VenueStone", 0.05)
            # Cloth around the leg, pads at the foot.
            with m.move(at(-1.62, 0, 6.1)):
                m.panel("flag_a" if s > 0 else "flag_b", 1.55, 6.2, thick=0.06)
            with m.move(at(1.62, 0, 6.1, rz=180)):
                m.panel("flag_c" if s > 0 else "flag_d", 1.55, 6.2, thick=0.06)
            for dx in (-1.72, -0.58, 0.58, 1.72):
                for dy in (-0.95, 0.95):
                    m.box((dx - 0.55, dx + 0.55), (dy - 0.24, dy + 0.24), (0.0, 2.3), "VenuePadOrange" if abs(dx) > 1 else "VenuePadNavy", 0.09)
            for dx in (-2.35, 2.35):
                m.box((dx - 0.24, dx + 0.24), (-1.18, 1.18), (0.0, 2.3), "VenuePadNavy", 0.09)
            m.box((-1.75, 1.75), (-0.65, 0.65), (low + 2.3, low + 2.45), "VenueSteelDark", 0.02)
            m.snow((-1.75, 1.75), (-0.65, 0.65), low + 2.45, 0.35, 0.8)
            m.drift(3.6, 2.2, 0.45, 16)
            m.tube([(0, s * 0.4, low + 1.5), (0, s * 6.5, -1.5)], 0.02, "VenueSteelDark", 4, False)
            m.tube([(2.6, s * 0.4, low + 1.5), (5.5, s * 5.0, -2.5)], 0.02, "VenueSteelDark", 4, False)
            m.tube([(-2.6, s * 0.4, low + 1.5), (-5.5, s * 5.0, 0.5)], 0.02, "VenueSteelDark", 4, False)
    for dx in (-0.8, 0.8):
        m.truss((dx, -side, low + 1.2), (dx, side, low + 1.2), 1.5, 34, 0.055)
        m.snow_line((dx, -side + 1, low + 2.0), (dx, side - 1, low + 2.0), 0.55, 0.16, 1.1)
    for k in range(18):
        y = -side + 2 * side * k / 17
        m.beam((-0.8, y, low + 1.95), (0.8, y, low + 1.95), 0.07, 0.07, "VenueSteel", 0)
        m.beam((-0.8, y, low + 0.45), (0.8, y, low + 0.45), 0.07, 0.07, "VenueSteel", 0)
    # Prints. The main one hangs in front of the truss.
    for x, turn in ((-1.68, 0), (1.68, 180)):
        with m.move(at(x, 0, low + 1.35, rz=turn)):
            m.panel("main", 23.0, 4.3, thick=0.05)
            for e in (-1, 1):
                with m.move(at(0, e * 21.0, 0)):
                    m.panel("finish", 18.4, 2.2, thick=0.05)
            m.box((-0.02, 0.06), (-11.6, 11.6), (2.15, 2.24), "VenueSteelDark", 0)
            m.box((-0.02, 0.06), (-11.6, 11.6), (-2.24, -2.15), "VenueSteelDark", 0)
    # Lamps that point to the snow.
    for k in range(10):
        y = -27 + 6 * k
        with m.move(at(-1.25, y, low + 0.05, ry=-35)):
            m.box((-0.30, 0.30), (-0.42, 0.42), (-0.14, 0.12), "VenueSteelDark", 0.03)
            m.box((-0.25, 0.25), (-0.37, 0.37), (-0.17, -0.13), "VenueLamp", 0)


@far
def far_finish_arch(m):
    side, low = 33.2, 12.2
    for s in (-1, 1):
        for dx in (-1.35, 1.35):
            for dy in (-0.3, 0.3):
                m.box((dx - 0.07, dx + 0.07), (s * side + dy - 0.07, s * side + dy + 0.07), (-2.5, low + 2.4), "VenueSteel", 0)
        m.box((-2.5, 2.5), (s * side - 1.1, s * side + 1.1), (-2.5, 2.3), "VenuePadOrange", 0)
        for x, turn, part in ((-1.62, 0, "flag_a"), (1.62, 180, "flag_c")):
            with m.move(at(x, s * side, 6.1, rz=turn)):
                m.panel(part, 1.55, 6.2, thick=0.06)
    for x in (-1.5, 1.5):
        for z in (low + 0.45, low + 1.95):
            m.box((x - 0.07, x + 0.07), (-side, side), (z - 0.07, z + 0.07), "VenueSteel", 0)
        for k in range(14):
            y0, y1 = -side + 2 * side * k / 14, -side + 2 * side * (k + 1) / 14
            m.beam((x, y0, low + (0.45 if k % 2 else 1.95)), (x, y1, low + (1.95 if k % 2 else 0.45)), 0.09, 0.09, "VenueSteel", 0)
    m.box((-1.0, 1.0), (-side + 1, side - 1), (low + 2.0, low + 2.18), "VenueSnow", 0)
    for x, turn in ((-1.68, 0), (1.68, 180)):
        with m.move(at(x, 0, low + 1.35, rz=turn)):
            m.panel("main", 23.0, 4.3, thick=0.05)
            for e in (-1, 1):
                with m.move(at(0, e * 21.0, 0)):
                    m.panel("finish", 18.4, 2.2, thick=0.05)


@model
def inflatable_arch(m):
    """An air tube arch for side ways. Riders go through to +X, down a slope of about 20 degrees. The free width is 9 m and the free height is 5.4 m."""
    r, half, top = 0.62, 5.1, 6.0
    corner = 1.9
    path = [(0, -half, -2.3)] + [(0, -half, -0.9 + 0.7 * k) for k in range(8)]
    path += [(0, -half + corner * (1 - math.cos(a)), top - corner + corner * math.sin(a)) for a in [math.pi / 2 * k / 6 for k in range(7)]]
    path += [(0, -half + corner + (2 * half - 2 * corner) * k / 8, top) for k in range(1, 8)]
    path += [(p[0], -p[1], p[2]) for p in reversed(path[:16])]
    mats = lambda i: "VenuePadNavy" if i < 6 or i > len(path) - 8 else "VenuePadOrange" if i % 6 < 3 else "VenuePadWhite"
    # Each part is a little thicker in its middle, so that the seams show.
    for i in range(len(path) - 1):
        a, b = Vector(path[i]), Vector(path[i + 1])
        before, after = Vector(path[max(i - 1, 0)]), Vector(path[min(i + 2, len(path) - 1)])
        rings = []
        for t, k in ((0.0, 0.93), (0.25, 1.0), (0.75, 1.0), (1.0, 0.93)):
            way = ((b - before).normalized() * (1 - t) + (after - a).normalized() * t)
            frame = aim(a.lerp(b, t), a.lerp(b, t) + way, (1, 0, 0))
            rings.append([frame @ Vector((0, r * k * math.cos(q), r * k * math.sin(q))) for q in [2 * math.pi * j / 14 for j in range(14)]])
        m.rings(rings, mats(i), (i == 0, i == len(path) - 2))
    for x, turn in ((-r - 0.03, 0), (r + 0.03, 180)):
        with m.move(at(x, 0, top, rz=turn)):
            m.cloth("fence_a", 5.4, 1.15, lambda u, v: 0.10 * (abs(v - 0.5) * 2) ** 2, 10, 4)
    for s in (-1, 1):
        for x in (-1, 1):
            m.tube([(x * 0.4, s * (half + 0.3), 4.2), (x * 2.6, s * (half + 1.6), 0.25 - x * 0.95)], 0.018, "VenueWhite", 4, False)
            m.box((x * 2.6 - 0.25, x * 2.6 + 0.25), (s * (half + 1.6) - 0.25, s * (half + 1.6) + 0.25), (-1.0 - x * 0.95, 0.32 - x * 0.95), "VenuePadNavy", 0.08)
        with m.move(at(0, s * half, 0)):
            m.drift(1.6, 1.5, 0.32, 12)
    m.snow_line((0, -half + 1.7, top + r - 0.05), (0, half - 1.7, top + r - 0.05), 0.75, 0.14, 0.7)
    # The air pump.
    with m.move(at(1.5, half + 0.7, 0.1)):
        m.box((-0.45, 0.45), (-0.32, 0.32), (-0.8, 0.55), "VenueYellow", 0.05)
        m.tube([(-0.45, 0, 0.25), (-0.9, -0.2, 0.3), (-1.2, -0.45, 0.45)], 0.17, "VenueRubber", 8)


FENCE = ("fence_a", "fence_b", "fence_c", "fence_d")


@model
def banner_fence(m):
    """Four low prints in a row, with a rail and open places between them, so that the riders see the spectators.

    16 m along Y, 1.2 m high. The open places are at -4, 0 and 4 m and at the ends. Its posts go 1.5 m into the snow.
    """
    for k, part in enumerate(FENCE):
        y = -6.0 + 4.0 * k
        with m.move(at(0, y, 0.67)):
            m.cloth(part, 3.0, 0.78, lambda u, v: 0.04 * math.sin(u * 9 + k * 2) * math.sin(v * 3.1), 12, 3, loose=lambda u, v: 0.35 * math.sin(u * math.pi) * math.sin(v * math.pi))
        m.tube([(0.03, y - 1.5, 0.26), (0.03, y + 1.5, 0.26)], 0.02, "VenueSteel", 5, False)
        m.snow_line((0.03, y - 1.45, 1.125), (0.03, y + 1.45, 1.125), 0.06, 0.045, 0.6)
        for e in (-1.5, 1.5):
            m.tube([(0.05, y + e, -1.5), (0.05, y + e, 1.18)], 0.03, "VenueSteel", 6)
            m.tube([(0.03, y + e, 0.75), (0.65, y + e, -0.45)], 0.018, "VenueSteel", 4, False)
        with m.move(at(0.05, y - 1.5 + 3.0 * (k % 2), 0)):
            m.drift(0.55, 0.65, 0.16, 9)
    m.tube([(0.03, -8, 1.11), (0.03, 8, 1.11)], 0.024, "VenueSteel", 6)


def feather(m, part):
    """A tall curved cloth on a bent pole."""
    pole = [(0, 0.0, -0.8), (0, 0.0, 0.3), (0, 0.0, 2.2), (0, 0.02, 3.6), (0, -0.06, 4.3), (0, -0.28, 4.75), (0, -0.62, 4.95), (0, -0.92, 4.86)]
    m.tube(pole, [0.035, 0.035, 0.028, 0.022, 0.018, 0.014, 0.011, 0.009], "VenueSteelDark", 6)

    def shape(u, v):
        top = 1.0 - 0.10 * u ** 2 if v > 0.8 else 1.0
        return u + 0.02, (0.06 * (1 - u)) + v * (0.90 + 0.10 * math.sin(min(u, 1) * math.pi / 2)) * top
    with m.move(at(0, -0.50, 2.78)):
        m.cloth(part, 0.98, 4.2, lambda u, v: 0.16 * u * math.sin(u * 4.2 + v * 5.0) * (1.1 - 0.5 * v), 6, 14, outline=shape, loose=lambda u, v: u * (1.0 - 0.55 * v))
    m.box((-0.45, 0.45), (-0.06, 0.06), (0.02, 0.07), "VenueSteelDark", 0.0)
    m.box((-0.06, 0.06), (-0.45, 0.45), (0.02, 0.07), "VenueSteelDark", 0.0)
    m.drift(0.55, 0.55, 0.22, 11)


@model
def flag_a(m):
    feather(m, "flag_a")


@model
def flag_b(m):
    feather(m, "flag_b")


@model
def flag_c(m):
    feather(m, "flag_c")


@model
def marker_pole(m):
    """A course marker: a flexible pole with bands and a small flag. 2.4 m."""
    for z0, z1, mat in ((-0.7, 0.55, "VenueOrange"), (0.55, 0.95, "VenueWhite"), (0.95, 1.35, "VenueOrange"), (1.35, 1.75, "VenueWhite"), (1.75, 2.4, "VenueOrange")):
        m.tube([(0, 0, z0), (0, 0, z1)], 0.032, mat, 8, z1 > 2)
    m.turned([(0.045, 2.38), (0.05, 2.43), (0.02, 2.48)], "VenueNavy", 8)
    with m.move(at(0, -0.40, 2.02)):
        m.cloth("arrow", 0.74, 0.50, lambda u, v: 0.09 * u * math.sin(u * 5 + v), 6, 2, outline=lambda u, v: (u, 0.5 + (v - 0.5) * (1 - 0.35 * u)), loose=lambda u, v: 0.8 * u)
    m.turned([(0.085, 0.02), (0.075, 0.10), (0.035, 0.18)], "VenueRubber", 8, False)
    m.drift(0.42, 0.42, 0.13, 10)


@model
def marker_disc(m):
    """A trail edge marker: a pole with a round mark. 1.9 m."""
    m.tube([(0, 0, -0.7), (0, 0, 1.55)], 0.03, "VenueSteel", 7)
    with m.move(at(-0.055, 0, 1.62) @ Matrix.Rotation(math.radians(-90), 4, "Y")):
        m.turned([(0.30, -0.02), (0.31, 0.0), (0.30, 0.02)], "VenueWhite", 18)
        m.turned([(0.23, 0.021), (0.23, 0.026)], "VenueOrange", 18)
        m.turned([(0.23, -0.026), (0.23, -0.021)], "VenueOrange", 18)
    m.snow_line((-0.055, -0.16, 1.88), (-0.055, 0.16, 1.88), 0.07, 0.08, 0.1)
    m.drift(0.4, 0.4, 0.14, 10)


@model
def net_10m(m):
    """Orange safety net, 10 m along Y and 2 m high, on five posts. Put them end to end."""
    rows, columns = 4, 20
    points, uvs = [], []
    for j in range(rows + 1):
        for i in range(columns + 1):
            y, v = 5 - 10 * i / columns, j / rows
            in_bay = math.sin(math.pi * ((i / columns * 4) % 1.0))
            points.append((0.10 * in_bay * math.sin(v * math.pi) + 0.03, y, 0.05 + 2.0 * v - 0.10 * in_bay * v))
            uvs.append((i / columns * 20, v * 4))
    faces = [(j * (columns + 1) + i, j * (columns + 1) + i + 1, (j + 1) * (columns + 1) + i + 1, (j + 1) * (columns + 1) + i) for j in range(rows) for i in range(columns)]
    m.add(points, faces, "VenueNet", [[uvs[i] for i in f] for f in faces])
    for top in (0, 2.0):
        m.tube([(0.03, 5 - 10 * i / 16, 0.05 + top - (0.10 * math.sin(math.pi * ((i / 4) % 1.0)) if top else 0)) for i in range(17)], 0.012, "VenueOrange", 3, False)
    for k in range(5):
        y = 5 - 2.5 * k
        last = k in (0, 4)
        m.tube([(0, y, -1.0), (0, y, 2.18)], 0.034, "VenueOrange" if k % 2 == 0 else "VenueWhite", 6)
        if not last or k == 0:
            m.tube([(0, y, 1.7), (0.95, y, -0.6)], 0.016, "VenueSteel", 4, False)
        with m.move(at(0, y, 0)):
            m.drift(0.35, 0.40, 0.12, 8)


@model
def crash_pad(m):
    """Three thick pads in a row with straps. 6 m along Y, 1.5 m high."""
    for k, mat in enumerate(("VenuePadOrange", "VenuePadNavy", "VenuePadOrange")):
        y = 2.0 * (k - 1)
        with m.move(at(0, y, 0, ry=2.0 * (k - 1), rz=1.5 * (k - 1))):
            m.box((-0.32, 0.32), (-0.97, 0.97), (-0.9, 1.5), mat, 0.12)
            for z in (0.35, 1.1):
                m.box((-0.335, 0.335), (-0.98, 0.98), (z - 0.04, z + 0.04), "VenuePadWhite", 0.0)
            if k == 1:
                with m.move(at(-0.34, 0, 0.72)):
                    m.panel("badge", 0.62, 0.62, back=False)
            else:
                with m.move(at(-0.34, 0, 0.72)):
                    m.panel("arrow", 0.95, 0.60, back=False)
            m.snow((-0.30, 0.30), (-0.95, 0.95), 1.49, 0.15, 0.5)
    with m.move(at(0, 0, 0)):
        m.drift(0.95, 3.6, 0.30, 16)


@model
def jump_frame_wood(m):
    """Timber frame in front of the ice below a jump lip. 4 x 4 m. The origin is the top middle. It looks downhill, to +X."""
    for y in (-1.85, 0, 1.85):
        m.tube([(0.16, y, 0.10), (0.16, y, -4.15)], [0.15, 0.17], "VenueTimber", 9)
        m.snow_line((0.02, y, 0.10), (0.30, y, 0.10), 0.26, 0.10, 0.1)
    for z in (-0.35, -2.0, -3.65):
        m.beam((0.36, -2.0, z), (0.36, 2.0, z), 0.13, 0.24, "VenueTimber", 0.025)
        m.snow_line((0.36, -1.95, z + 0.12), (0.36, 1.95, z + 0.12), 0.14, 0.07, 0.4)
        for y in (-1.85, 0, 1.85):
            with m.move(at(0.42, y, z) @ Matrix.Rotation(math.radians(90), 4, "Y")):
                m.turned([(0.045, 0), (0.04, 0.035)], "VenueSteelDark", 6)
    m.beam((0.30, -1.85, -3.6), (0.30, 0, -0.45), 0.10, 0.20, "VenueWood", 0.02)
    m.beam((0.30, 1.85, -3.6), (0.30, 0, -0.45), 0.10, 0.20, "VenueWood", 0.02)
    m.icicles((0.40, -2.0, -0.47), (0.40, 2.0, -0.47), 8, 0.7)
    m.icicles((0.40, -2.0, -2.12), (0.40, 2.0, -2.12), 6, 0.5)


@model
def jump_frame_steel(m):
    """Steel scaffold in front of the ice below a jump lip. 4 x 4 m. The origin is the top middle. It looks downhill, to +X."""
    for x in (0.10, 0.75):
        for y in (-2.0, 0, 2.0):
            m.tube([(x, y, 0.05), (x, y, -4.0)], 0.035, "VenueSteel", 7)
            for z in (-0.12, -2.0, -3.85):
                m.tube([(x, y, z - 0.05), (x, y, z + 0.05)], 0.055, "VenueSteelDark", 7)
        for z in (-0.12, -2.0, -3.85):
            m.tube([(x, -2.0, z), (x, 2.0, z)], 0.030, "VenueSteel", 6)
    for y in (-2.0, 0, 2.0):
        for z in (-0.12, -2.0, -3.85):
            m.tube([(0.10, y, z), (0.75, y, z)], 0.030, "VenueSteel", 5)
        m.tube([(0.10, y, -3.85), (0.75, y, -2.0)], 0.022, "VenueSteel", 5)
    m.tube([(0.79, -2.0, -3.85), (0.79, 0, -2.0)], 0.024, "VenueOrange", 6)
    m.tube([(0.79, 2.0, -3.85), (0.79, 0, -2.0)], 0.024, "VenueOrange", 6)
    m.tube([(0.79, 0, -2.0), (0.79, 2.0, -0.12)], 0.024, "VenueOrange", 6)
    m.tube([(0.79, 0, -2.0), (0.79, -2.0, -0.12)], 0.024, "VenueOrange", 6)
    m.box((0.16, 0.70), (-2.0, 2.0), (-1.98, -1.93), "VenueWood", 0.012)
    m.snow((0.18, 0.68), (-1.95, 1.95), -1.93, 0.13, 0.8)
    m.icicles((0.75, -2.0, -0.15), (0.75, 2.0, -0.15), 9, 0.6)
    m.icicles((0.75, -2.0, -2.03), (0.75, 2.0, -2.03), 7, 0.4)


@model
def rail_metal(m):
    """10 m of steel rail along X, from 0 to 10. The top is the origin height. Legs go down 7 m. Repeat it every 10 m."""
    m.tube([(0, 0.0, -0.06), (10, 0.0, -0.06)], 0.06, "VenueSteel", 12, True)
    m.tube([(0, 0.0, -0.34), (10, 0.0, -0.34)], 0.032, "VenueOrange", 8, True)
    for k in range(5):
        x = 1.0 + 2.0 * k
        m.box((x - 0.05, x + 0.05), (-0.012, 0.012), (-0.36, -0.10), "VenueSteelDark", 0)
        for s in (-1, 1):
            m.tube([(x, 0, -0.34), (x, s * 0.42, -1.2), (x, s * 0.55, -3.0), (x, s * 0.55, -7.0)], 0.032, "VenueOrange", 7, False)
        m.tube([(x, -0.40, -1.15), (x, 0.40, -1.15)], 0.022, "VenueOrange", 6, False)
        m.snow_line((x, -0.36, -1.13), (x, 0.36, -1.13), 0.05, 0.05, 0.2)
        if k < 4:
            m.tube([(x, 0, -0.34), (x + 1.0, 0, -0.12)], 0.016, "VenueSteelDark", 5, False)
            m.tube([(x + 1.0, 0, -0.12), (x + 2.0, 0, -0.34)], 0.016, "VenueSteelDark", 5, False)
    m.snow_line((0.1, 0.0, -0.31), (9.9, 0.0, -0.31), 0.06, 0.035, 0.5)


@model
def box_wood(m):
    """10 m of wooden slide box along X, from 0 to 10. 0.8 m wide. The top is the origin height. Legs go down 7 m."""
    m.box((0, 10), (-0.36, 0.36), (-0.05, 0.0), "VenuePadTeal", 0.0)
    for s in (-1, 1):
        m.box((0, 10), (s * 0.345, s * 0.41), (-0.075, 0.012), "VenueSteel", 0.012)
        m.box((0, 10), (s * 0.35, s * 0.39), (-0.42, -0.075), "VenueWood", 0.0)
        for k in range(3):
            with m.move(at(1.7 + 3.3 * k, s * 0.395, -0.245, rz=90 * -s)):
                m.panel("fence_a" if k != 1 else "fence_b", 1.3, 0.30, back=False)
    for x in (0.02, 9.98):
        m.box((x - 0.02, x + 0.02), (-0.36, 0.36), (-0.42, -0.02), "VenueWood", 0)
    for k in range(5):
        x = 1.0 + 2.0 * k
        for s in (-1, 1):
            m.beam((x, s * 0.30, -0.30), (x, s * 0.46, -3.0), 0.12, 0.12, "VenueTimber", 0.015, (1, 0, 0))
            m.beam((x, s * 0.46, -2.95), (x, s * 0.46, -7.0), 0.12, 0.12, "VenueTimber", 0, (1, 0, 0))
        m.beam((x, -0.40, -0.85), (x, 0.40, -0.85), 0.07, 0.14, "VenueTimber", 0.015)
        m.snow_line((x, -0.36, -0.78), (x, 0.36, -0.78), 0.08, 0.06, 0.2)
        if k < 4:
            m.beam((x + 0.06, 0.40, -1.5), (x + 1.94, 0.38, -0.45), 0.04, 0.10, "VenueWood", 0)
            m.beam((x + 0.06, -0.40, -1.5), (x + 1.94, -0.38, -0.45), 0.04, 0.10, "VenueWood", 0)


@model
def log_rail(m):
    """10 m of tree trunk along X, from 0 to 10. The top is the origin height. Cross legs go down 7 m."""
    rings, count, n = [], 22, 14
    for k in range(count + 1):
        x = 10 * k / count
        ring = []
        for i in range(n):
            t = 2 * math.pi * i / n
            bump = 1 + 0.07 * noise.noise(Vector((math.sin(math.pi * k / count) * 2.0, math.cos(t) * 1.3, math.sin(t) * 1.3 + 5)))
            y, z = 0.21 * bump * math.cos(t), 0.21 * bump * math.sin(t)
            ring.append((x, y, min(z, 0.17) - 0.17))  # The top is worn flat.
        rings.append(ring)
    m.rings(rings, "VenueTimber")
    for x, y, turn in ((2.3, 0.18, 60), (5.9, -0.18, -50), (8.4, 0.17, 80)):  # Cut branches.
        with m.move(at(x, y, -0.17, rx=-turn)):
            m.turned([(0.055, 0), (0.045, 0.13)], "VenueTimber", 7)
    for k in range(4):
        x = 1.25 + 2.5 * k
        for s in (-1, 1):
            m.tube([(x + 0.09 * s, -s * 0.34, 0.12 - 0.02 * k), (x + 0.09 * s, s * 0.85, -3.0), (x + 0.09 * s, s * 1.0, -7.0)], [0.075, 0.10, 0.10], "VenueTimber", 7)
        with m.move(at(x, 0, -0.17)):
            m.tube([(0, 0.24 * math.cos(a), 0.24 * math.sin(a) - 0.01) for a in [2 * math.pi * j / 12 for j in range(12)]], 0.022, "VenueWoodDark", 4, False, True)
    for s in (-1, 1):
        m.snow_line((0.3, s * 0.16, -0.10), (3.4, s * 0.16, -0.10), 0.10, 0.05, 0.5)
        m.snow_line((5.2, s * 0.16, -0.10), (9.6, s * 0.16, -0.10), 0.10, 0.05, 0.5)


LIFT_HIGH, LIFT_SIDE = 11.4, 2.7  # The cables: height above the foot, and distance from the middle.


@model
def lift_tower(m):
    """Chairlift tower. The line goes along X. The cables pass at 11.4 m, 2.7 m left and right. The foot goes 4 m down."""
    m.box((-1.1, 1.1), (-1.1, 1.1), (-4.0, 0.35), "VenueStone", 0.06)
    m.turned([(0.62, 0.35), (0.62, 0.43)], "VenueSteelDark", 16)
    for k in range(8):
        t = 2 * math.pi * k / 8
        with m.move(at(0.53 * math.cos(t), 0.53 * math.sin(t), 0.43)):
            m.turned([(0.045, 0), (0.045, 0.07)], "VenueSteel", 6)
    m.turned([(0.44, 0.43), (0.42, 4.0), (0.35, 8.0), (0.30, 11.0)], "VenueSteel", 18)
    for z in (4.0, 8.0):
        m.turned([(0.47, z - 0.05), (0.47, z + 0.05)], "VenueSteel", 18)
    for z in (1.2, 1.55):
        m.turned([(0.445, z), (0.443, z + 0.18)], "VenueOrange", 18, False)
    # Pads around the foot.
    for k in range(6):
        with m.move(at(rz=60 * k)):
            m.box((-0.68, -0.44), (-0.33, 0.33), (0.45, 2.6), "VenuePadOrange" if k % 2 else "VenuePadNavy", 0.07)
    # Ladder.
    for y in (-0.2, 0.2):
        m.beam((0.62, y, 2.6), (0.50, y, 12.2), 0.045, 0.045, "VenueYellow", 0, (0, 1, 0))
    for k in range(28):
        z = 2.8 + 0.33 * k
        x = 0.62 - 0.12 * (z - 2.6) / 9.6
        m.tube([(x, -0.2, z), (x, 0.2, z)], 0.015, "VenueYellow", 4, False)
    for z in (4.5, 7.5, 10.0):
        m.beam((0.3, 0, z), (0.62, 0, z), 0.05, 0.05, "VenueSteel", 0)
    # Cross arm.
    m.box((-0.22, 0.22), (-3.1, 3.1), (10.85, 11.18), "VenueSteel", 0.04)
    for s in (-1, 1):
        m.beam((0, s * 0.25, 9.6), (0, s * 1.7, 10.9), 0.14, 0.16, "VenueSteel", 0.02, (1, 0, 0))
        y = s * LIFT_SIDE
        m.box((-0.10, 0.10), (y - s * 0.30 - 0.05, y - s * 0.30 + 0.05), (10.2, 11.5), "VenueSteelDark", 0.02)
        m.beam((-1.45, y - s * 0.16, 11.10), (1.45, y - s * 0.16, 11.10), 0.05, 0.16, "VenueNavy", 0.01)
        for k in range(6):  # Wheels below the cable.
            x = -1.35 + 0.54 * k
            with m.move(at(x, y, 11.18, rx=90)):
                m.turned([(0.10, -0.06), (0.20, -0.055), (0.17, 0.0), (0.20, 0.055), (0.10, 0.06)], "VenueRubber", 12)
                m.turned([(0.05, -0.12), (0.05, 0.10)], "VenueSteel", 6)
        # Work platform.
        m.box((-1.5, 1.5), (y + s * 0.35, y + s * 0.85), (10.70, 10.74), "VenueSteelDark", 0)
        for x in (-1.5, 0, 1.5):
            m.beam((x, y + s * 0.85, 10.7), (x, y + s * 0.85, 11.75), 0.035, 0.035, "VenueYellow", 0, (0, 1, 0))
        for z in (11.2, 11.75):
            m.beam((-1.5, y + s * 0.85, z), (1.5, y + s * 0.85, z), 0.035, 0.035, "VenueYellow", 0)
        m.box((-0.05, 0.05), (y - s * 0.3, y + s * 0.85), (10.62, 10.70), "VenueSteel", 0)
    # Lifting frame at the top.
    for s in (-1, 1):
        m.beam((0, s * 2.2, 11.15), (0, s * 1.1, 12.7), 0.09, 0.09, "VenueSteel", 0, (1, 0, 0))
    m.beam((0, -1.15, 12.7), (0, 1.15, 12.7), 0.12, 0.12, "VenueSteel", 0.01)
    m.snow((-0.20, 0.20), (-3.05, 3.05), 11.18, 0.22, 0.5)
    m.snow_line((0, -1.1, 12.76), (0, 1.1, 12.76), 0.16, 0.12)
    m.box((-0.52, -0.47), (-0.45, 0.45), (5.0, 5.7), "VenueNavy", 0.01)
    with m.move(at(-0.53, 0, 5.35)):
        m.panel("badge", 0.6, 0.6, back=False)
    m.drift(2.2, 2.0, 0.55, 16, 0.05)


@far
def far_lift_tower(m):
    m.box((-1.1, 1.1), (-1.1, 1.1), (-4.0, 0.35), "VenueStone", 0)
    m.turned([(0.44, 0.35), (0.30, 11.0)], "VenueSteel", 8)
    m.turned([(0.68, 0.45), (0.66, 2.6)], "VenuePadOrange", 8)
    m.box((-0.22, 0.22), (-3.1, 3.1), (10.85, 11.18), "VenueSteel", 0)
    m.box((-0.2, 0.2), (-3.0, 3.0), (11.18, 11.36), "VenueSnow", 0)
    for s in (-1, 1):
        m.box((-1.45, 1.45), (s * LIFT_SIDE - 0.08, s * LIFT_SIDE + 0.08), (11.0, 11.36), "VenueRubber", 0)
        m.beam((0, s * 2.2, 11.15), (0, s * 1.1, 12.7), 0.1, 0.1, "VenueSteel", 0, (1, 0, 0))
        m.box((-1.5, 1.5), (s * 3.5, s * 3.56), (10.7, 11.75), "VenueYellow", 0)
    m.box((-0.06, 0.06), (-1.15, 1.15), (12.64, 12.76), "VenueSteel", 0)


@model
def lift_chair(m):
    """Chair for four. The origin is the cable. The seats look uphill, to -X. The skis would be 3.6 m below the cable."""
    m.box((-0.28, 0.28), (-0.06, 0.06), (-0.10, 0.09), "VenueSteelDark", 0.02)
    m.tube([(0, 0, 0.0), (0, 0.10, -0.25), (0, 0.16, -0.7), (0.12, 0.10, -1.35), (0.20, 0, -1.65)], 0.045, "VenueSteel", 8)
    m.tube([(0.20, -1.05, -1.65), (0.20, 1.05, -1.65)], 0.045, "VenueSteel", 8)
    for s in (-1, 1):
        m.tube([(0.20, s * 1.05, -1.65), (0.34, s * 1.08, -2.2), (0.30, s * 1.08, -2.75), (0.05, s * 1.08, -2.95), (-0.42, s * 1.08, -2.92)], 0.035, "VenueSteel", 7)
        m.tube([(0.24, s * 1.08, -1.95), (-0.40, s * 1.10, -2.55), (-0.52, s * 0.98, -2.62), (-0.52, 0, -2.62)], 0.022, "VenueYellow", 6)
        m.tube([(-0.50, s * 0.5, -2.62), (-0.62, s * 0.5, -3.28), (-0.62, s * 0.18, -3.32)], 0.018, "VenueYellow", 5)
    for k in range(4):
        y = -0.81 + 0.54 * k
        m.box((-0.42, 0.10), (y - 0.25, y + 0.25), (-2.88, -2.76), "VenuePadNavy", 0.05)
        with m.move(at(0.22, y, -2.42, ry=9)):
            m.box((-0.05, 0.05), (-0.25, 0.25), (-0.36, 0.36), "VenuePadNavy", 0.045)
    m.tube([(0.30, -1.08, -2.32), (0.30, 1.08, -2.32)], 0.025, "VenueSteel", 6)
    m.tube([(0.28, -1.08, -2.80), (0.28, 1.08, -2.80)], 0.025, "VenueSteel", 6)
    m.snow((-0.40, 0.02), (-1.04, 0.5), -2.77, 0.09, 0.4)
    m.snow_line((0.20, -1.0, -1.61), (0.20, 1.0, -1.61), 0.09, 0.06, 0.3)


@model
def lift_cable(m):
    """10 m of cable along X, from 0 to 10. Change its X scale to fit."""
    m.tube([(0, 0, 0), (5, 0, 0), (10, 0, 0)], 0.035, "VenueSteelDark", 5, False)


@model
def lift_station(m):
    """End station of the chairlift. The line goes to -X and +X. The cables are 4.2 m above the origin."""
    m.box((-4.2, 4.2), (-1.0, 1.0), (-5.0, 0.4), "VenueStone", 0.05)
    m.snow((-4.15, 4.15), (-0.95, 0.95), 0.4, 0.16, 0.8)
    for x in (-2.8, 2.8):
        m.box((x - 0.35, x + 0.35), (-0.45, 0.45), (0.4, 3.9), "VenueSteel", 0.05)
        m.box((x - 0.55, x + 0.55), (-0.7, 0.7), (0.4, 0.55), "VenueSteelDark", 0.02)
    # Long shell with a rounded top.
    n, shape = 9, []
    for x, k in ((-6.4, 0.55), (-6.0, 0.86), (-5.0, 1.0), (0, 1.03), (5.0, 1.0), (6.0, 0.86), (6.4, 0.55)):
        ring = [(x, 3.35 * k * math.cos(math.pi * i / (n - 1)), 3.95 + 1.75 * k * math.sin(math.pi * i / (n - 1)) ** 0.8) for i in range(n)]
        shape.append(ring + [(x, -3.1 * k, 3.70), (x, 3.1 * k, 3.70)])
    m.rings(shape, "VenueWhite")
    for s in (-1, 1):
        m.box((-5.0, 5.0), (s * 3.33, s * 3.40), (4.05, 4.30), "VenueOrange", 0.02)
        with m.move(at(0, s * 3.42, 4.72, rz=-90 * s) @ Matrix.Rotation(math.radians(14), 4, "Y")):
            m.panel((430, 60, 1618, 290), 4.6, 0.85, back=False)
        for k in range(4):
            x = -4.2 + 2.8 * k
            m.box((x - 0.55, x + 0.55), (s * 3.18, s * 3.24), (4.42, 4.95), "VenueGlass", 0.02)
        for k in range(12):  # Wheels that move the chairs.
            with m.move(at(-5.0 + 0.9 * k, s * LIFT_SIDE, 3.80, rx=90)):
                m.turned([(0.20, -0.06), (0.24, 0), (0.20, 0.06)], "VenueRubber", 9)
    with m.move(at(3.2, 0, 3.55)):
        m.turned([(2.3, -0.10), (2.7, -0.10), (2.62, 0.0), (2.7, 0.10), (2.3, 0.10)], "VenueYellow", 24)
    m.box((3.0, 3.4), (-2.4, 2.4), (3.45, 3.62), "VenueSteelDark", 0.02)
    m.snow((-5.2, 5.2), (-1.9, 1.9), 5.42, 0.55, 1.0)
    m.icicles((-5, 3.3, 3.75), (5, 3.3, 3.75), 14, 0.5)
    m.icicles((-5, -3.3, 3.75), (5, -3.3, 3.75), 14, 0.5)
    # Control hut and the lines for waiting people.
    with m.move(at(-1.5, 6.4, 0)):
        m.box((-1.4, 1.4), (-1.3, 1.3), (-4.0, 0.3), "VenueStone", 0.03)
        m.box((-1.3, 1.3), (-1.2, 1.2), (0.3, 2.7), "VenueWood", 0.02, 0)
        window(m, 0, 1.75, 1.7, 0.95, "row", None, True, x=-1.30)
        with m.move(at(0, 0, 0, rz=90)):
            window(m, 0, 1.75, 1.8, 0.95, "row", None, True, x=-1.20)
        m.box((-1.7, 1.7), (-1.6, 1.6), (2.7, 2.85), "VenueWoodDark", 0.02)
        m.snow((-1.66, 1.66), (-1.56, 1.56), 2.85, 0.42)
    for y in (-1.5, 1.5, -4.0, 4.0):
        for k in range(4):
            x = -9.5 + 1.6 * k
            m.tube([(x, y, -1.5), (x, y, 1.05)], 0.035, "VenueOrange", 6)
        m.tube([(-9.5, y, 0.95), (-4.7, y, 0.95)], 0.02, "VenueNavy", 5, False)
    for x in (-3, 3):
        with m.move(at(x, 0, 0.1)):
            m.drift(2.6, 2.2, 0.45, 14)


@far
def far_lift_station(m):
    m.box((-4.2, 4.2), (-1.0, 1.0), (-5.0, 0.4), "VenueStone", 0)
    for x in (-2.8, 2.8):
        m.box((x - 0.35, x + 0.35), (-0.45, 0.45), (0.4, 3.9), "VenueSteel", 0)
    n, shape = 7, []
    for x, k in ((-6.4, 0.6), (-5.0, 1.0), (5.0, 1.0), (6.4, 0.6)):
        shape.append([(x, 3.35 * k * math.cos(math.pi * i / (n - 1)), 3.75 + 1.95 * k * math.sin(math.pi * i / (n - 1)) ** 0.8) for i in range(n)])
    m.rings(shape, "VenueWhite")
    m.box((-5.0, 5.0), (-1.9, 1.9), (5.3, 5.95), "VenueSnow", 0.3)
    for s in (-1, 1):
        m.box((-5.0, 5.0), (s * 3.33, s * 3.42), (4.05, 4.30), "VenueOrange", 0)
    m.box((-2.8, -0.2), (5.2, 7.6), (-4.0, 2.7), "VenueWood", 0, 0)
    m.box((-3.2, 0.2), (4.8, 8.0), (2.7, 3.25), "VenueSnow", 0.15)
    with m.move(at(-2.83, 6.4, 1.75)):
        m.panel("row", 1.7, 0.95, "VenueWindow", PANE, back=False)


@model
def groomer(m):
    """Snow groomer. It looks uphill, to -X. 9 m long."""
    # Tracks: plates on a loop.
    path = []
    for k in range(9):
        a = math.pi / 2 + math.pi * k / 8
        path.append((-2.35 + 0.46 * math.cos(a), 0.56 + 0.46 * math.sin(a)))
    for k in range(9):
        a = -math.pi / 2 + math.pi * k / 8
        path.append((2.35 + 0.46 * math.cos(a), 0.56 + 0.46 * math.sin(a)))
    loop = [Vector((x, 0, z)) for x, z in path]
    for s in (-1, 1):
        y0, y1 = s * 0.95, s * 2.15
        m.add([(p.x, y, p.z) for p in loop for y in (y0, y1)],
              [((2 * i, 2 * i + 1, 2 * ((i + 1) % 18) + 1, 2 * ((i + 1) % 18)) if s > 0 else (2 * ((i + 1) % 18), 2 * ((i + 1) % 18) + 1, 2 * i + 1, 2 * i)) for i in range(18)], "VenueRubber")
        total = [0.0]
        for i in range(18):
            total.append(total[-1] + (loop[(i + 1) % 18] - loop[i]).length)
        for k in range(40):
            d = total[-1] * k / 40
            i = max(j for j in range(18) if total[j] <= d)
            t = (d - total[i]) / (total[i + 1] - total[i])
            p, q = loop[i], loop[(i + 1) % 18]
            c = p.lerp(q, t)
            with m.move(Matrix.Translation((0, (y0 + y1) / 2, 0)) @ aim(c, c + (q - p), (0, 1, 0))):
                m.box((-0.035, 0.035), (0.0, 0.085), (-0.62, 0.62), "VenueSteel", 0)
        for k in range(6):
            with m.move(at(-2.35 + 0.94 * k, s * 1.55, 0.56, rx=90)):
                m.turned([(0.12, -0.52), (0.36, -0.50), (0.36, 0.50), (0.12, 0.52)], "VenueRubber", 12)
                m.turned([(0.17, -0.55), (0.17, 0.55)], "VenueOrange", 10)
    # Body.
    m.box((-2.5, 2.6), (-0.95, 0.95), (0.55, 1.15), "VenueSteelDark", 0.06)
    m.box((-0.2, 2.75), (-1.15, 1.15), (1.15, 1.75), "VenueOrange", 0.10)
    m.box((0.75, 2.6), (-1.05, 1.05), (1.75, 2.15), "VenueOrange", 0.10)
    for k in range(5):
        for s in (-1, 1):
            m.box((1.0 + 0.3 * k, 1.18 + 0.3 * k), (s * 1.04, s * 1.07), (1.82, 2.05), "VenueRubber", 0)
    m.snow((0.85, 2.5), (-0.95, 0.95), 2.15, 0.16, 0.5)
    for s in (-1, 1):
        m.box((-2.7, 2.75), (s * 0.95, s * 2.18), (1.18, 1.25), "VenueOrange", 0.02)
        m.snow((0.2, 2.7), sorted((s * 1.25, s * 2.12)), 1.25, 0.10, 0.6)
    # Cab: frame points at three heights.
    levels = [(1.25, -2.55, 0.55, 1.05), (1.75, -2.75, 0.62, 1.12), (2.75, -2.0, 0.55, 1.0)]
    rings = [[(x1, -w, z), (x1, w, z), (x0, w, z), (x0, -w, z)] for z, x0, x1, w in levels]
    points = [p for r in rings for p in r]
    wall = lambda k: [(k * 4 + i, k * 4 + (i + 1) % 4, k * 4 + 4 + (i + 1) % 4, k * 4 + 4 + i) for i in range(4)]
    m.add(points, wall(0), "VenueOrange")
    m.add(points, wall(1), "VenueGlass")
    for i in range(4):  # Corner bars.
        m.beam(rings[1][i], rings[2][i], 0.10, 0.10, "VenueNavy", 0.015)
        m.beam(rings[1][i], rings[1][(i + 1) % 4], 0.08, 0.08, "VenueNavy", 0.01)
    for s in (-1, 1):
        m.beam((-0.95, s * 1.12, 1.75), (-0.85, s * 1.0, 2.75), 0.08, 0.08, "VenueNavy", 0.01)
        m.box((-0.75, -0.55), (s * 1.12, s * 1.17), (1.60, 1.64), "VenueSteel", 0)
        m.beam((-2.45, s * 1.05, 2.1), (-2.75, s * 1.55, 2.15), 0.03, 0.03, "VenueSteelDark", 0)
        m.box((-2.82, -2.74), (s * 1.45, s * 1.68), (1.90, 2.35), "VenueSteelDark", 0.02)
    m.box((-2.15, 0.65), (-1.05, 1.05), (2.74, 2.86), "VenueNavy", 0.04)
    m.snow((-1.7, 0.6), (-1.0, 1.0), 2.86, 0.15, 0.6)
    m.beam((-2.05, -0.95, 2.98), (-2.05, 0.95, 2.98), 0.06, 0.06, "VenueSteelDark", 0)
    for k in range(6):
        y = -0.85 + 0.34 * k
        m.box((-2.15, -2.02), (y - 0.12, y + 0.12), (2.90, 3.08), "VenueSteelDark", 0.02)
        m.box((-2.17, -2.14), (y - 0.09, y + 0.09), (2.92, 3.06), "VenueLamp", 0)
    with m.move(at(0.3, 0.75, 2.86)):
        m.turned([(0.09, 0), (0.09, 0.10), (0.05, 0.20)], "VenueBeacon", 10)
    m.tube([(0.5, -0.75, 2.8), (0.55, -0.78, 4.0)], 0.008, "VenueRubber", 4)
    for s in (-1, 1):
        with m.move(at(1.3, s * 1.165, 1.45, rz=-90 * s)):
            m.panel((430, 60, 1618, 290), 1.9, 0.40, back=False)
        m.tube([(0.65, s * 0.85, 2.0), (0.65, s * 0.85, 2.95)], 0.06, "VenueSteel", 8)
    # The blade at the front, with side wings.
    profile = [(-3.55, 0.02), (-3.72, 0.25), (-3.76, 0.60), (-3.62, 1.00), (-3.45, 1.22)]
    for y0, y1, turn in ((-1.75, 1.75, 0), (1.75, 2.75, 20), (-2.75, -1.75, -20)):
        pivot = (y0 if turn > 0 else y1) if turn else 0
        with m.move(at(-3.6, pivot, 0, rz=turn) @ at(3.6, -pivot, 0)):
            pts = [(x + e, y, z) for e in (0, 0.07) for x, z in profile for y in (y0, y1)]
            f = [(2 * k, 2 * k + 2, 2 * k + 3, 2 * k + 1) for k in range(4)] + [(10 + 2 * k, 11 + 2 * k, 13 + 2 * k, 12 + 2 * k) for k in range(4)]
            f += [(8, 18, 19, 9), (0, 1, 11, 10)] + [(2 * k, 10 + 2 * k, 12 + 2 * k, 2 * k + 2) for k in range(4)] + [(2 * k + 1, 2 * k + 3, 13 + 2 * k, 11 + 2 * k) for k in range(4)]
            m.add(pts, f, "VenueYellow")
            m.box((-3.60, -3.50), (y0, y1), (-0.02, 0.10), "VenueSteel", 0.01)
    for s in (-1, 1):
        m.beam((-2.4, s * 0.7, 0.75), (-3.55, s * 0.9, 0.55), 0.16, 0.18, "VenueSteelDark", 0.02)
        m.tube([(-2.4, s * 0.35, 1.05), (-3.5, s * 0.5, 0.95)], 0.05, "VenueSteel", 8)
    # The tiller at the back.
    for s in (-1, 1):
        m.beam((2.5, s * 0.6, 0.8), (3.5, s * 0.8, 0.55), 0.14, 0.16, "VenueSteelDark", 0.02)
    m.box((3.35, 3.95), (-2.6, 2.6), (0.18, 0.62), "VenueOrange", 0.10)
    m.box((3.95, 4.75), (-2.6, 2.6), (0.03, 0.10), "VenueRubber", 0.0)
    m.snow((3.4, 3.9), (-2.5, 2.5), 0.61, 0.12, 0.6)
    with m.move(at(-4.1, 0, 0)):
        m.drift(0.75, 2.6, 0.45, 14)


@far
def far_groomer(m):
    for s in (-1, 1):
        m.box((-2.8, 2.8), (s * 0.95, s * 2.15), (0.08, 1.02), "VenueRubber", 0.25)
        m.box((-2.7, 2.75), (s * 0.95, s * 2.18), (1.18, 1.25), "VenueOrange", 0)
    m.box((-2.5, 2.75), (-1.1, 1.1), (0.55, 1.75), "VenueOrange", 0)
    m.box((0.75, 2.6), (-1.05, 1.05), (1.75, 2.2), "VenueOrange", 0)
    m.box((-2.4, 0.6), (-1.05, 1.05), (1.75, 2.75), "VenueGlass", 0)
    m.box((-2.2, 0.65), (-1.05, 1.05), (2.74, 2.95), "VenueSnow", 0)
    m.box((-3.75, -3.5), (-2.75, 2.75), (0.0, 1.2), "VenueYellow", 0)
    m.box((3.35, 3.95), (-2.6, 2.6), (0.1, 0.62), "VenueOrange", 0)
    m.box((-2.17, -2.1), (-1.0, 1.0), (2.92, 3.06), "VenueLamp", 0)


@model
def grandstand(m):
    """Scaffold stand with five rows and spectators. 12 m along Y. It looks to -X. The legs go 8 m down."""
    rows, half, step, rise = 5, 6.0, 0.95, 0.52
    height = lambda r: 0.95 + rise * r
    for r in range(rows):
        x, z = step * r, height(r)
        m.box((x, x + step), (-half, half), (z - 0.06, z), "VenueWood", 0.01, 1)
        m.box((x + step - 0.03, x + step), (-half, half), (z, z + rise - 0.06), "VenueWoodDark", 0, 1)
        m.box((x + 0.50, x + 0.82), (-half + 0.1, half - 0.1), (z + 0.40, z + 0.45), "VenueWood", 0.012, 1)
        for k in range(5):
            y = -half + 0.5 + (2 * half - 1) * k / 4
            m.box((x + 0.62, x + 0.70), (y - 0.03, y + 0.03), (z, z + 0.40), "VenueSteel", 0)
    deep, top = step * rows, height(rows - 1)
    for k in range(5):
        y = -half + 2 * half * k / 4
        for j, x in enumerate((0.05, deep * 0.5, deep)):
            m.tube([(x, y, -8.0), (x, y, (0.9, height(2), top + 1.15)[j])], 0.035, "VenueSteel", 6)
        m.tube([(0.05, y, -0.6), (deep, y, top - 0.1)], 0.026, "VenueSteel", 5, False)
        for z in (-6.6, -4.8, -3.0, -1.2):
            m.tube([(0.05, y, z), (deep, y, z)], 0.026, "VenueSteel", 5, False)
        if k < 4:
            y1 = -half + 2 * half * (k + 1) / 4
            for z0, z1 in ((-6.6, -4.8), (-4.8, -3.0), (-3.0, -1.2), (-1.2, 0.8)):
                m.tube([(0.05, y, z0), (0.05, y1, z1)], 0.022, "VenueSteel", 4, False)
                m.tube([(deep, y1, z0), (deep, y, z1)], 0.022, "VenueSteel", 4, False)
    # Rails at the back and the sides, prints at the front.
    for z in (0.55, 1.1):
        m.tube([(deep, -half, top + z), (deep, half, top + z)], 0.028, "VenueSteel", 6, False)
        for y in (-half, half):
            m.tube([(0.05, y, 0.95 + z), (deep, y, top + z)], 0.028, "VenueSteel", 6, False)
    for y in (-half, half):
        m.tube([(0.05, y, 0.9), (0.05, y, 2.05)], 0.030, "VenueSteel", 6)
    for k, part in enumerate(("fence_c", "fence_a", "fence_b")):
        with m.move(at(-0.08, -4.0 + 4.0 * k, 0.42)):
            m.panel(part, 3.94, 0.985, thick=0.03)
    with m.move(at(deep + 0.06, 0, top + 0.62, rz=180)):
        m.panel("main", 5.4, 1.0, thick=0.03)
    # Spectators stand in front of the benches, with some free places.
    for r in range(rows):
        last = ""
        for k in range(13):
            if m.rng.random() < 0.16:
                last = ""
                continue
            last = m.rng.choice([n for n in ("person_a", "person_b", "person_c", "person_e", "person_f") if n != last])
            y = -half + 0.7 + 0.88 * k + m.rng.uniform(-0.13, 0.13)
            with m.move(at(step * r + 0.33, y, height(r) + 0.01, rz=m.rng.uniform(-24, 24)) @ Matrix.Scale(m.rng.uniform(0.93, 1.05), 4)):
                m.spectator(last, "small", m.rng.random())
    m.snow_line((deep, -half, top + 1.13), (deep, half, top + 1.13), 0.09, 0.06)
    for y in (-half - 0.3, half + 0.3):
        with m.move(at(deep / 2, y, 0)):
            m.drift(deep / 2, 0.7, 0.30, 12)


@far
def far_grandstand(m):
    rows, half, step, rise = 5, 6.0, 0.95, 0.52
    deep, top = step * rows, 0.95 + rise * (rows - 1)
    m.box((0.05, deep), (-half, half), (0.85, 0.95), "VenueWood", 0, 1)
    for r in range(1, rows):
        m.box((step * r, step * r + step), (-half, half), (0.95 + rise * r - 0.5, 0.95 + rise * r), "VenueWood", 0, 1)
    for y in (-half, 0, half):
        for x in (0.05, deep):
            m.box((x - 0.04, x + 0.04), (y - 0.04, y + 0.04), (-8.0, 0.9 if x < 1 else top + 1.1), "VenueSteel", 0)
    with m.move(at(-0.08, 0, 0.42)):
        m.panel("fence_a", 11.9, 0.985, thick=0.03)
    for r in range(rows):  # Two small boxes for each person.
        for k in range(8):
            cell = m.rng.randrange(8), m.rng.randrange(4), m.rng.randrange(8)
            y, z = -half + 0.9 + 1.45 * k + m.rng.uniform(-0.3, 0.3), 0.95 + rise * r
            uv = [((cell[0] + a) / 8, 1 - (cell[1] + b) / 8) for a, b in ((0.1, 0.9), (0.9, 0.9), (0.9, 0.1), (0.1, 0.1))]
            x = step * r + 0.45
            m.add([(x, y + 0.45, z), (x, y - 0.45, z), (x, y - 0.40, z + 1.1), (x, y + 0.40, z + 1.1)], [(0, 1, 2, 3)], "VenueCrowd", [uv])


def add_people():
    for name in venue_people.PEOPLE:
        MODELS[name] = lambda m, who=name: m.spectator(who, "near")
        FAR[name] = lambda m, who=name: m.spectator(who, "middle")


add_people()


@model
def light_tower(m):
    """Lattice mast with eight lamps. 13 m high. The lamps look to -X. The foot goes 2.5 m down."""
    m.box((-1.0, 1.0), (-1.0, 1.0), (-2.5, 0.3), "VenueStone", 0.05)
    m.truss((0, 0, 0.3), (0, 0, 11.6), 0.72, 15, 0.045, up=(0, 1, 0), sides=5)
    m.box((-0.55, 0.55), (-1.9, 1.9), (11.6, 11.68), "VenueSteelDark", 0.01)
    for z in (12.1, 13.1):
        m.box((-0.62, -0.50), (-1.95, 1.95), (z - 0.05, z + 0.05), "VenueSteel", 0.01)
        for k in range(4):
            y = -1.45 + 0.97 * k
            with m.move(at(-0.66, y, z, ry=-24)):
                m.box((-0.24, 0.10), (-0.40, 0.40), (-0.34, 0.34), "VenueSteelDark", 0.05)
                m.box((-0.262, -0.235), (-0.35, 0.35), (-0.29, 0.29), "VenueLamp", 0)
                m.box((-0.44, -0.20), (-0.42, 0.42), (0.33, 0.36), "VenueSteelDark", 0)
                m.snow((-0.36, 0.08), (-0.38, 0.38), 0.355, 0.10, 0.4)
    for y in (-1.9, 1.9):
        m.beam((-0.56, y, 11.6), (-0.56, y, 13.4), 0.07, 0.07, "VenueSteel", 0, (0, 1, 0))
        m.beam((0.50, y, 11.6), (0.50, y, 12.6), 0.04, 0.04, "VenueYellow", 0, (0, 1, 0))
        m.beam((0.50, y, 12.6), (-0.5, y, 12.6), 0.04, 0.04, "VenueYellow", 0)
    m.beam((0.50, -1.9, 12.6), (0.50, 1.9, 12.6), 0.04, 0.04, "VenueYellow", 0)
    for k in range(26):
        m.tube([(0.42, -0.2, 0.9 + 0.4 * k), (0.42, 0.2, 0.9 + 0.4 * k)], 0.014, "VenueYellow", 4, False)
    for y in (-0.2, 0.2):
        m.beam((0.42, y, 0.5), (0.42, y, 11.6), 0.035, 0.035, "VenueYellow", 0, (0, 1, 0))
    m.box((-0.95, -0.48), (-0.4, 0.4), (0.45, 1.65), "VenueNavy", 0.03)
    m.snow((-0.95, -0.48), (-0.4, 0.4), 1.65, 0.14, 0.4)
    for turn in (45, 165, 285):
        with m.move(at(rz=turn)):
            m.tube([(0.3, 0, 9.5), (5.0, 0, -1.6)], 0.016, "VenueSteelDark", 4, False)
    m.drift(2.0, 2.0, 0.5, 16)


@far
def far_light_tower(m):
    m.box((-1.0, 1.0), (-1.0, 1.0), (-2.5, 0.3), "VenueStone", 0)
    for x in (-0.36, 0.36):
        for y in (-0.36, 0.36):
            m.box((x - 0.05, x + 0.05), (y - 0.05, y + 0.05), (0.3, 11.6), "VenueSteel", 0)
    for k in range(8):
        for y in (-0.36, 0.36):
            m.beam((-0.36 if k % 2 else 0.36, y, 0.3 + 1.41 * k), (0.36 if k % 2 else -0.36, y, 0.3 + 1.41 * (k + 1)), 0.06, 0.06, "VenueSteel", 0, (0, 1, 0))
    m.box((-0.55, 0.55), (-1.9, 1.9), (11.6, 11.68), "VenueSteelDark", 0)
    for z in (12.1, 13.1):
        with m.move(at(-0.66, 0, z, ry=-24)):
            m.box((-0.24, 0.10), (-1.85, 1.85), (-0.34, 0.34), "VenueSteelDark", 0)
            m.box((-0.262, -0.235), (-1.8, 1.8), (-0.29, 0.29), "VenueLamp", 0)


@model
def scoreboard(m):
    """Large screen on a steel frame. 10 m wide, 9 m high. The legs go 4 m down."""
    wide, high, z = 9.0, 4.5, 6.0
    m.box((0.0, 0.75), (-wide / 2 - 0.3, wide / 2 + 0.3), (z - high / 2 - 0.3, z + high / 2 + 0.3), "VenueSteelDark", 0.05)
    with m.move(at(-0.03, 0, z)):
        m.panel((0, 0, 1024, 1024), wide, high, "VenueScreen", PANE, back=False)
    for s in (-1, 1):
        m.box((-0.10, 0.0), (s * wide / 2, s * (wide / 2 + 0.3)), (z - high / 2 - 0.3, z + high / 2 + 0.3), "VenueNavy", 0.03)
        m.box((-0.10, 0.0), (-wide / 2, wide / 2), (z + s * high / 2, z + s * (high / 2 + 0.3)), "VenueNavy", 0.03)
    # Print and small roof above.
    with m.move(at(-0.06, 0, z + high / 2 + 0.85)):
        m.panel("main", 5.6, 1.05, thick=0.05)
        m.box((0.02, 0.10), (-2.85, 2.85), (-0.56, 0.56), "VenueSteelDark", 0.02)
        m.snow((-0.03, 0.14), (-2.85, 2.85), 0.55, 0.15, 0.6)
    m.snow((-0.05, 0.80), (-4.8, 4.8), z + high / 2 + 0.29, 0.30, 0.8)
    for y in (-3.6, 3.6):
        m.truss((0.45, y, -4.0), (0.45, y, z + high / 2 + 0.2), 0.55, 14, 0.045, up=(0, 1, 0))
        m.truss((0.7, y, 5.6), (3.6, y, -2.5), 0.38, 11, 0.032, up=(0, 1, 0))
        m.box((-0.35, 1.25), (y - 0.8, y + 0.8), (-7.0, 0.3), "VenueStone", 0.05)
        m.box((2.9, 4.3), (y - 0.6, y + 0.6), (-7.0, 0.2), "VenueStone", 0.05)
        with m.move(at(0.45, y, 0)):
            m.drift(1.7, 1.6, 0.5, 14)
        m.box((-0.61, -0.29), (y - 0.75, y + 0.75), (0.1, 1.9), "VenuePadOrange", 0.08)
    for k in range(6):  # The back of the screen.
        for j in range(3):
            m.box((0.75, 0.80), (-4.2 + 1.45 * k, -3.05 + 1.45 * k), (4.0 + 1.4 * j, 5.2 + 1.4 * j), "VenueSteel", 0.02)
    m.beam((0.45, -3.6, 2.6), (0.45, 3.6, 2.6), 0.14, 0.14, "VenueSteel", 0.01)
    m.beam((0.45, -3.4, 0.4), (0.45, 3.4, 2.5), 0.05, 0.05, "VenueSteel", 0)
    m.beam((0.45, 3.4, 0.4), (0.45, -3.4, 2.5), 0.05, 0.05, "VenueSteel", 0)
    for s in (-1, 1):  # Loudspeakers.
        for k in range(4):
            with m.move(at(-0.15, s * 5.25, 7.6 - 0.62 * k, ry=-4 * k)):
                m.box((-0.3, 0.3), (-0.42, 0.42), (-0.28, 0.28), "VenueRubber", 0.03)
        m.beam((0.2, s * 5.25, 8.1), (0.2, s * 4.5, 8.1), 0.08, 0.08, "VenueSteel", 0)


@far
def far_scoreboard(m):
    wide, high, z = 9.0, 4.5, 6.0
    m.box((0.0, 0.75), (-4.8, 4.8), (z - 2.55, z + 2.55), "VenueNavy", 0)
    with m.move(at(-0.03, 0, z)):
        m.panel((0, 0, 1024, 1024), wide, high, "VenueScreen", PANE, back=False)
    with m.move(at(-0.06, 0, z + 3.1)):
        m.panel("main", 5.6, 1.05, thick=0.05)
    m.box((0, 0.75), (-4.8, 4.8), (z + 2.55, z + 2.82), "VenueSnow", 0)
    for y in (-3.6, 3.6):
        m.box((0.2, 0.7), (y - 0.25, y + 0.25), (-4.0, 3.6), "VenueSteel", 0)
        m.beam((0.7, y, 5.6), (3.6, y, -2.5), 0.3, 0.3, "VenueSteel", 0, (0, 1, 0))
        m.box((-0.61, -0.29), (y - 0.75, y + 0.75), (0.1, 1.9), "VenuePadOrange", 0)
        m.box((-0.45, 0.15), (y * 1.458 - 0.42, y * 1.458 + 0.42), (5.5, 7.9), "VenueRubber", 0)


@model
def trail_sign(m):
    """Map board and three way signs. 3.4 m high."""
    for y in (-1.25, 1.25):
        m.tube([(0, y, -1.2), (0, y, 3.05)], [0.12, 0.10], "VenueTimber", 10)
    m.box((-0.06, 0.06), (-1.15, 1.15), (0.95, 2.65), "VenueWoodDark", 0.02, 1)
    with m.move(at(-0.075, 0, 1.80)):
        m.panel("map", 1.95, 1.56, back=False)
    for y in (-1.06, 1.06):
        m.beam((-0.08, y, 0.93), (-0.08, y, 2.67), 0.10, 0.06, "VenueTimber", 0.012, (0, 1, 0))
    for z in (0.95, 2.65):
        m.beam((-0.08, -1.1, z), (-0.08, 1.1, z), 0.06, 0.10, "VenueTimber", 0.012)
    for s in (-1, 1):
        with m.move(at(0, 0, 3.28, ry=24 * s)):
            m.box(sorted((0, s * 0.62)), (-1.65, 1.65), (-0.05, 0.0), "VenueWood", 0.012, 1)
            m.snow(sorted((s * -0.04, s * 0.60)), (-1.62, 1.62), 0.0, 0.17, 0.5)
    m.icicles((-0.56, -1.6, 2.98), (-0.56, 1.6, 2.98), 10, 0.25)
    m.tube([(0, 2.35, -1.2), (0, 2.35, 3.2)], [0.10, 0.085], "VenueTimber", 9)
    for k, part in enumerate(("trail_3", "trail_2", "trail_1")):
        s = 1 if k % 2 == 0 else -1
        with m.move(at(-0.13, 2.35 + 0.25 * s, 2.80 - 0.50 * k, rz=6 * s)):
            m.box((0.01, 0.05), (-0.74, 0.74), (-0.215, 0.215), "VenueWoodDark", 0.012)
            m.panel(part, 1.42, 0.40, back=False)
            m.snow((-0.01, 0.07), (-0.74, 0.74), 0.21, 0.07, 0.4)
    m.snow((-0.1, 0.1), (2.25, 2.45), 3.19, 0.14, 0.2)
    for y, r in ((-1.25, 0.5), (1.25, 0.5), (2.35, 0.55)):
        with m.move(at(0, y, 0)):
            m.drift(r, r, 0.25, 11)


def landing_place(m, sides):
    """Flat snow below the skids. On a slope its edge goes far down, so that the helicopter never hangs in the air."""
    rings = []
    for wide, z in ((1.75, -1.9), (1.30, -0.55), (1.10, -0.05), (0.98, 0.03)):
        rings.append([(-0.2 + 2.9 * wide * math.cos(2 * math.pi * k / sides), 2.1 * wide * math.sin(2 * math.pi * k / sides) * (1 + 0.06 * math.sin(k * 2.3)), z) for k in range(sides)])
    m.rings(rings, "VenueSnow", (False, True))


@model
def helicopter(m):
    """Rescue helicopter on its skids. It looks uphill, to -X. The rotors are own models, so that they can turn."""
    landing_place(m, 26)
    # Sections of the body: x, half width, low, high.
    parts = [(-2.95, 0.10, 0.92, 1.10), (-2.75, 0.42, 0.72, 1.35), (-2.30, 0.70, 0.60, 1.70), (-1.60, 0.88, 0.54, 2.12), (-0.80, 0.93, 0.52, 2.30), (0.30, 0.93, 0.55, 2.32), (1.20, 0.80, 0.74, 2.24), (2.00, 0.48, 1.12, 2.08), (2.60, 0.28, 1.42, 1.95)]
    n, rings = 16, []
    for x, w, low, high in parts:
        c, h = (low + high) / 2, (high - low) / 2
        ring = []
        for i in range(n):
            t = 2 * math.pi * i / n
            y, z = math.cos(t), math.sin(t)
            ring.append((x, w * math.copysign(abs(y) ** 0.75, y), c + h * math.copysign(abs(z) ** 0.80, z)))
        rings.append(ring)
    points = [Vector(p) for r in rings for p in r]
    for r in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            middle = (points[r * n + i] + points[r * n + j] + points[(r + 1) * n + i]) / 3
            glass = (r < 3 and middle.z > 0.95 + 0.12 * r) or (r == 3 and 1.3 < middle.z < 2.05) or (r == 4 and 1.35 < middle.z < 2.05)
            band = 0.95 < middle.z < 1.35 and r >= 3
            m.add(points, [(r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i)], "VenueGlass" if glass else "VenueNavy" if band else "VenueRed" if r < 7 else "VenueWhite")
    m.add(points, [tuple(range(n))[::-1]], "VenueRed")
    # Window frames.
    for x0, x1, r0, r1 in ((-2.30, -1.60, 2, 3), (-1.60, -1.60, 3, 3), (-0.80, -0.80, 4, 4)):
        for i in range(0, 8):
            if r0 == r1:
                m.beam(points[r0 * n + i], points[r0 * n + i + 1], 0.07, 0.05, "VenueRed", 0)
    for i in (4,):
        for r in range(1, 3):
            m.beam(points[r * n + i], points[(r + 1) * n + i], 0.06, 0.05, "VenueRed", 0, (0, 1, 0))
    for s in (-1, 1):
        for x in (-0.78, 0.55):
            m.beam((x, s * 0.945, 0.85), (x, s * 0.90, 2.05), 0.025, 0.02, "VenueRubber", 0, (1, 0, 0))
        m.box((-0.55, -0.32), (s * 0.94, s * 0.985), (1.18, 1.23), "VenueSteel", 0.01)
        with m.move(at(0.10, s * 0.965, 1.56, rz=-90 * s)):
            m.panel("badge", 0.56, 0.56, back=False)
    # Tail.
    m.tube([(2.4, 0, 1.70), (4.4, 0, 1.86), (6.5, 0, 2.02)], [0.27, 0.18, 0.12], "VenueWhite", 12)
    m.tube([(5.2, 0, 1.92), (5.7, 0, 1.96)], [0.158, 0.145], "VenueRed", 12, False)

    def fin(low, high, thick, mat):
        """low, high = (x0, x1, z)."""
        p = [(low[0], low[2]), (low[1], low[2]), (high[1], high[2]), (high[0], high[2])]
        pts = [(x, y, z) for y in (-thick / 2, thick / 2) for x, z in p]
        m.add(pts, [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], mat)
    fin((6.0, 6.75, 2.0), (6.75, 7.25, 3.35), 0.09, "VenueRed")
    fin((6.75, 7.10, 1.15), (6.0, 6.7, 1.95), 0.07, "VenueNavy")
    m.box((5.35, 5.80), (-1.05, 1.05), (1.93, 1.98), "VenueWhite", 0.015)
    for s in (-1, 1):
        m.box((5.25, 5.95), (s * 1.03, s * 1.08), (1.70, 2.35), "VenueRed", 0.015)
    # Engine cover, mast and rotor.
    cover = []
    for x, w, h in ((-0.9, 0.25, 0.10), (-0.6, 0.48, 0.36), (0.3, 0.55, 0.48), (1.3, 0.46, 0.40), (2.0, 0.25, 0.12)):
        cover.append([(x, w * math.cos(math.pi * i / 8), 2.18 + h * math.sin(math.pi * i / 8)) for i in range(9)])
    m.rings(cover, "VenueWhite")
    for s in (-1, 1):
        m.tube([(1.0, s * 0.35, 2.42), (1.55, s * 0.55, 2.50)], 0.10, "VenueSteelDark", 8)
        m.box((-0.45, 0.0), (s * 0.46, s * 0.545), (2.30, 2.50), "VenueRubber", 0.01)
    with m.move(at(0.15, 0, 2.6)):
        m.turned([(0.14, 0), (0.09, 0.12), (0.07, 0.55)], "VenueSteel", 12, False)
    # Skids.
    for s in (-1, 1):
        m.tube([(-2.35, s * 1.08, 0.24), (-2.15, s * 1.08, 0.09), (-1.8, s * 1.08, 0.04), (1.6, s * 1.08, 0.04)], 0.045, "VenueSteelDark", 8)
        for x in (-1.1, 0.75):
            m.tube([(x, s * 1.08, 0.04), (x, s * 0.92, 0.38), (x, s * 0.4, 0.60)], 0.04, "VenueSteelDark", 7, False)
        m.box((-0.7, 0.45), (s * 0.98, s * 1.16), (0.27, 0.30), "VenueSteel", 0.01)
    with m.move(at(-2.35, 0, 0.62)):
        m.turned([(0.05, -0.08), (0.13, -0.03), (0.13, 0.02)], "VenueLamp", 10)
    with m.move(at(3.4, 0, 1.94)):
        m.turned([(0.06, 0), (0.05, 0.08), (0.02, 0.11)], "VenueBeacon", 8)


@far
def far_helicopter(m):
    landing_place(m, 10)
    m.rings([[(x, w * math.cos(2 * math.pi * i / 8), (a + b) / 2 + (b - a) / 2 * math.sin(2 * math.pi * i / 8)) for i in range(8)]
             for x, w, a, b in ((-2.95, 0.15, 0.85, 1.15), (-1.9, 0.85, 0.55, 1.95))], "VenueGlass", (True, False))
    m.rings([[(x, w * math.cos(2 * math.pi * i / 8), (a + b) / 2 + (b - a) / 2 * math.sin(2 * math.pi * i / 8)) for i in range(8)]
             for x, w, a, b in ((-1.9, 0.85, 0.55, 1.95), (-0.6, 0.98, 0.5, 2.4), (1.0, 0.88, 0.7, 2.6), (2.4, 0.3, 1.4, 1.98))], "VenueRed", (False, False))
    m.tube([(2.3, 0, 1.70), (6.5, 0, 2.02)], [0.28, 0.12], "VenueWhite", 6)
    m.box((6.2, 7.0), (-0.05, 0.05), (1.3, 3.3), "VenueRed", 0)
    m.box((5.35, 5.80), (-1.05, 1.05), (1.93, 1.98), "VenueWhite", 0)
    m.tube([(0.15, 0, 2.5), (0.15, 0, 3.3)], 0.09, "VenueSteel", 5)
    for s in (-1, 1):
        m.box((-2.2, 1.6), (s * 1.04, s * 1.12), (0.0, 0.09), "VenueSteelDark", 0)
        for x in (-1.1, 0.75):
            m.beam((x, s * 1.08, 0.04), (x, s * 0.5, 0.6), 0.08, 0.08, "VenueSteelDark", 0)


@model
def helicopter_rotor(m):
    """The main rotor. The game turns it. The origin is at (0.15, 0, 3.15) of the helicopter."""
    with m.move(at(0, 0, -0.55)):
        m.turned([(0.07, 0.50), (0.16, 0.57), (0.16, 0.68), (0.06, 0.76)], "VenueSteel", 12)
        for k in range(4):
            with m.move(at(rz=22 + 90 * k)):
                m.box((0.1, 0.62), (-0.05, 0.05), (0.59, 0.67), "VenueSteelDark", 0.01)
                pts, count = [], 6
                for i in range(count + 1):
                    x, z = 0.55 + 4.45 * i / count, 0.64 - 0.30 * (i / count) ** 2
                    pts += [(x, -0.14, z), (x, 0.13, z + 0.015), (x, 0.13, z + 0.035), (x, -0.14, z + 0.02)]
                quads = [(4 * i + a, 4 * i + 4 + a, 4 * i + 4 + (a + 1) % 4, 4 * i + (a + 1) % 4) for i in range(count) for a in range(4)]
                m.add(pts, [q for q in quads[:-4]] + [(0, 1, 2, 3)], "VenueRubber")
                m.add(pts, quads[-4:] + [(4 * count + 3, 4 * count + 2, 4 * count + 1, 4 * count)], "VenueYellow")


@model
def helicopter_tail(m):
    """The small rotor. It turns around Z. The origin is at (6.75, -0.16, 2.55) of the helicopter, with Z to the outside."""
    m.turned([(0.07, -0.02), (0.07, 0.12)], "VenueSteel", 8)
    for k in range(2):
        with m.move(at(rz=35 + 180 * k)):
            m.box((0.05, 0.85), (-0.06, 0.06), (0.08, 0.10), "VenueSteelDark", 0)


# ---------------------------------------------------------------- Main program

# Models with random parts get their own number.
SEEDS = {"start_house": 100, "finish_arch": 101, "grandstand": 102, "chalet_a": 106, "chalet_b": 107}


def write(name, function, plain, folder):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    m = Model(SEEDS.get(name.replace("_far", ""), 7))
    function(m)
    thing = m.build(name, plain)
    path = os.path.join(folder, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True, export_image_format="AUTO",
                              export_tangents=False, export_animations=False, export_extras=True, export_cameras=False, export_lights=False)
    low = [min(p[k] for p in m.points) for k in range(3)]
    high = [max(p[k] for p in m.points) for k in range(3)]
    size = lambda v: [round(100 * a, 1) for a in v]
    # Unreal: centimetres, and Y is right.
    info = {"triangles": m.triangles(), "min": size((low[0], -high[1], low[2])), "max": size((high[0], -low[1], high[2])),
            "slots": [s.name for s in thing.data.materials]}
    print(f"VENUE {name}: {info['triangles']} triangles, {len(info['slots'])} materials, {os.path.getsize(path) // 1024} KB", flush=True)
    return info


def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    folder = OUT
    if "--out" in arguments:
        k = arguments.index("--out")
        folder = arguments[k + 1]
        del arguments[k:k + 2]
    os.makedirs(folder, exist_ok=True)
    wrong = [a for a in arguments if a not in MODELS]
    if wrong:
        sys.exit(f"Unknown model: {wrong}. Known: {' '.join(MODELS)}")
    table = os.path.join(folder, "venue.json")
    info = json.load(open(table, encoding="utf-8")) if arguments and os.path.exists(table) else {}
    # The pictures of the people need an own scene, so make them first.
    if any(n in ("grandstand", *venue_people.PEOPLE) for n in arguments or MODELS):
        for name in venue_people.PEOPLE:
            venue_people.load(name, PICTURES)
    for name in arguments or MODELS:
        info[name] = write(name, MODELS[name], False, folder)
        if name in FAR:
            info[name]["far"] = write(name + "_far", FAR[name], True, folder)
    with open(table, "w", encoding="utf-8") as file:
        json.dump({name: info[name] for name in MODELS if name in info}, file, indent=1)
        file.write("\n")


if __name__ == "__main__":
    main()
