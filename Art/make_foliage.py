"""Makes our own textures with Blender and numpy: spruce branches, far trees, ice, cloth.

    python Art/make_foliage.py branches    -> textures/tree_color.jpg, tree_mask.jpg
    python Art/make_foliage.py surfaces    -> textures/ice_mask.jpg, cloth_normal.jpg, snow_pack.jpg, snow_ripple.jpg, cliff.jpg, cliff_normal.jpg
    python Art/make_foliage.py snow        -> only snow_pack.jpg and snow_ripple.jpg
    python Art/make_foliage.py far         -> textures/far_color.jpg, far_mask.jpg  (run make_models.py first)

Needs bpy, numpy and pillow. The mask is a second JPG, because JPG has no alpha.
"""
import io
import json
import math
import os
import random
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "textures")
COLUMNS, ROWS = 3, 2          # Branches in the picture. make_models.py uses the same numbers.
CELL_WIDE, CELL_HIGH = 2 / 3, 1.0


def fresh(samples):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples = samples
    s.cycles.use_denoising = False
    s.render.threads_mode = "FIXED"
    s.render.threads = 2
    s.render.film_transparent = True
    s.view_settings.view_transform = "Standard"
    s.render.image_settings.file_format = "PNG"
    s.render.image_settings.color_mode = "RGBA"
    world = bpy.data.worlds.new("White")
    s.world = world
    world.use_nodes = True
    next(n for n in world.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (0.8, 0.8, 0.8, 1)
    return s


def plain(name, color):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    shader = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Roughness"].default_value = 1.0
    shader.inputs["Specular IOR Level"].default_value = 0.0
    return m


def shoot(center, wide, high, pixels, direction=(0, 0, -1), up="Y", far=50):
    s = bpy.context.scene
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    s.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = max(wide, high)
    cam.data.clip_end = far * 3
    cam.location = Vector(center) - Vector(direction) * far
    cam.rotation_euler = Vector(direction).to_track_quat("-Z", up).to_euler()
    s.camera = cam
    s.render.resolution_x, s.render.resolution_y = pixels
    with tempfile.TemporaryDirectory() as folder:
        s.render.filepath = os.path.join(folder, "a.png")
        bpy.ops.render.render(write_still=True)
        return np.asarray(Image.open(s.render.filepath).convert("RGBA"), np.float32) / 255


def spread(color, alpha, steps=40):
    """Fills the empty part with the nearest colours, so that no dark or white line shows at the edges."""
    color, known = color * (alpha > 0.35)[..., None], (alpha > 0.35).astype(np.float32)
    mean = color.sum((0, 1)) / max(1, known.sum())
    for _ in range(steps):
        total, weight = np.zeros_like(color), np.zeros_like(known)
        for dx, dy in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            total += np.roll(color * known[..., None], (dx, dy), (0, 1))
            weight += np.roll(known, (dx, dy), (0, 1))
        new = (known == 0) & (weight > 0)
        color[new] = total[new] / weight[new][:, None]
        known[new] = 1
    color[known == 0] = mean
    return color


def save(name, data, quality=88, full=False):
    data = (np.clip(data, 0, 1) * 255 + 0.5).astype(np.uint8)
    if data.ndim == 2:
        data = np.repeat(data[..., None], 3, axis=2)
    path = os.path.join(OUT, name)
    Image.fromarray(data, "RGB").save(path, quality=quality, optimize=True, subsampling=0 if full else 2)
    print(name, os.path.getsize(path) // 1024, "KB")


# ---------------------------------------------------------------- Branches

def twig(rng, start, angle, length, curl, steps=10):
    """Points of one twig in the plane. Angle 0 = along +Y."""
    points, p, a = [Vector(start)], Vector(start), angle
    for i in range(steps):
        a += curl / steps + rng.gauss(0, 0.035)
        p = p + Vector((math.sin(a), math.cos(a), 0)) * (length / steps)
        points.append(p.copy())
    return points


def along(points, t):
    x = min(max(t, 0), 0.9999) * (len(points) - 1)
    i = int(x)
    d = (points[i + 1] - points[i]).normalized()
    return points[i].lerp(points[i + 1], x - i), d


def spray(rng, snow, full=1.0):
    """One flat spruce branch: 1 long, about 0.6 wide. Returns twig lines."""
    lines = []
    main = twig(rng, (0, 0.0, 0), rng.uniform(-0.05, 0.05), 0.90, rng.uniform(-0.12, 0.12), 16)
    lines.append((main, 0.0055, 1.0))
    count = 17
    for i in range(count):
        t = 0.06 + 0.90 * i / count
        for side in (-1, 1):
            if rng.random() > 0.94 * full:
                continue
            where, d = along(main, t + rng.uniform(-0.02, 0.02))
            shape = math.sin(math.pi * min(1, (t * 0.84 + 0.20))) ** 0.8
            size = 0.27 * shape * rng.uniform(0.72, 1.12) + 0.03
            base = math.atan2(d.x, d.y)
            line = twig(rng, where, base + side * rng.uniform(0.80, 1.05), size, -side * rng.uniform(0.25, 0.6), 9)
            lines.append((line, 0.003, 0.95))
            for k in range(int(size / 0.042)):
                u = 0.22 + 0.7 * rng.random()
                p, q = along(line, u)
                other = rng.choice((-1, 1))
                lines.append((twig(rng, p, math.atan2(q.x, q.y) + other * rng.uniform(0.6, 0.95), size * rng.uniform(0.18, 0.38), -other * 0.3, 5), 0.002, 0.9))
    return lines


def needles(rng, lines, origin, greens):
    """Two rows of thin needles on each twig. One mesh."""
    points, faces, mats = [], [], []
    for line, thick, _ in lines:
        length = sum((b - a).length for a, b in zip(line, line[1:]))
        for i in range(int(length / 0.0030)):
            p, d = along(line, i * 0.0030 / length)
            side = 1 if i % 2 else -1
            a = math.atan2(d.x, d.y) + side * rng.uniform(0.45, 1.05)
            size = rng.uniform(0.015, 0.024)
            tip = p + Vector((math.sin(a), math.cos(a), rng.uniform(-0.25, 0.5))) * size
            across = Vector((math.cos(a), -math.sin(a), 0)) * 0.0014
            first = len(points)
            z = Vector((0, 0, rng.uniform(0, 0.012)))
            points += [origin + p - across + z, origin + p + across + z, origin + tip + across * 0.5 + z, origin + tip - across * 0.5 + z]
            faces.append((first, first + 1, first + 2, first + 3))
            mats.append(min(len(greens) - 1, int(rng.random() ** 1.3 * len(greens))))
        # The wood.
        for a, b in zip(line, line[1:]):
            d = (b - a).normalized()
            across = Vector((d.y, -d.x, 0)) * thick
            first = len(points)
            points += [origin + a - across, origin + a + across, origin + b + across, origin + b - across]
            faces.append((first, first + 1, first + 2, first + 3))
            mats.append(len(greens))
    mesh = bpy.data.meshes.new("Needles")
    mesh.from_pydata(points, [], faces)
    for g in greens:
        mesh.materials.append(g)
    mesh.materials.append(bpy.data.materials["Wood"])
    mesh.polygons.foreach_set("material_index", mats)
    obj = bpy.data.objects.new("Needles", mesh)
    bpy.context.scene.collection.objects.link(obj)


def snow_blobs(rng, lines, origin, amount):
    """Snow on the twigs: many balls, joined into one soft surface."""
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=1)
    ball = bpy.context.object
    form = np.array([v.co for v in ball.data.vertices])
    sides = np.array([p.vertices for p in ball.data.polygons])
    bpy.data.objects.remove(ball)
    points, faces = [], []
    for index, (line, _, _) in enumerate(lines):
        length = sum((b - a).length for a, b in zip(line, line[1:]))
        t = rng.uniform(0, 0.05)
        # Snow lies in patches, not everywhere.
        phase, gate = rng.uniform(0, 6.28), amount * (1.0 if index == 0 else rng.uniform(0.55, 1.35))
        while t < 1:
            if 0.5 + 0.5 * math.sin(phase + t * length * 26) < gate:
                p, _ = along(line, t)
                r = rng.uniform(0.0045, 0.0130) * (0.75 + 0.7 * amount) * (1.35 if index == 0 else 1.0) * (1.05 - 0.5 * t)
                middle = np.array(origin + p) + (rng.gauss(0, 0.004), rng.gauss(0, 0.004), 0.016)
                faces.append(sides + len(points) * len(form))
                points.append(form * r * (1.15, 1.15, 0.7) + middle)
            t += 0.0085 / length
    mesh = bpy.data.meshes.new("Snow")
    mesh.from_pydata(np.concatenate(points).tolist(), [], np.concatenate(faces).tolist())
    obj = bpy.data.objects.new("Snow", mesh)
    bpy.context.scene.collection.objects.link(obj)
    join = obj.modifiers.new("Join", "REMESH")
    join.mode = "VOXEL"
    join.voxel_size = 0.0028
    join.use_smooth_shade = True
    soft = obj.modifiers.new("Soft", "SMOOTH")
    soft.iterations = 3
    mesh.materials.append(bpy.data.materials["White"])


def branches():
    fresh(48)
    greens = [plain(f"Green{i}", c) for i, c in enumerate(((0.012, 0.030, 0.016), (0.018, 0.045, 0.022), (0.028, 0.062, 0.028), (0.045, 0.085, 0.036), (0.070, 0.105, 0.045)))]
    plain("Wood", (0.060, 0.036, 0.024))
    plain("White", (0.66, 0.71, 0.79))
    amounts = [0.05, 0.14, 0.30, 0.42, 0.55, 0.72]
    for cell in range(COLUMNS * ROWS):
        rng = random.Random(40 + cell)
        origin = Vector(((cell % COLUMNS + 0.5) * CELL_WIDE, (cell // COLUMNS) * CELL_HIGH + 0.02, 0))
        lines = spray(rng, amounts[cell])
        needles(rng, lines, origin, greens)
        snow_blobs(rng, lines, origin, amounts[cell])
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 1.3
    sun.data.angle = 0.5
    sun.rotation_euler = (0.9, 0.5, 0)
    bpy.context.scene.collection.objects.link(sun)
    # The picture is square: the cells are stretched a little in the file, and the UVs undo it.
    picture = shoot((1.0, 1.0, 0), 2, 2, (1024, 1024))
    alpha = picture[..., 3]
    save("tree_color.jpg", spread(picture[..., :3], alpha), 86)
    save("tree_mask.jpg", np.clip(alpha * 1.25, 0, 1), 86)


# ---------------------------------------------------------------- Tiling surfaces

def tile_noise(size, freq, seed, octaves=5, stretch=(1, 1), power=1.7):
    """Smooth noise that repeats without a seam, about -1 to 1."""
    rng = np.random.default_rng(seed)
    fy = np.fft.fftfreq(size)[:, None] * size * stretch[1]
    fx = np.fft.fftfreq(size)[None, :] * size * stretch[0]
    r = np.hypot(fx, fy)
    band = np.where((r >= freq * 0.5) & (r < freq * 2 ** octaves), 1 / np.maximum(r, 1) ** power, 0)
    wave = np.fft.ifft2(np.fft.fft2(rng.normal(size=(size, size))) * band).real
    return (wave / (2.5 * wave.std())).astype(np.float32)


def cells(size, count, seed, warp):
    """Distance between the two nearest points: 0 on the line between two cells. Repeats without a seam."""
    rng = np.random.default_rng(seed)
    points = rng.random((count, 2)) * size
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    x, y = x + warp[0], y + warp[1]
    near = np.full((size, size), 1e9, np.float32)
    second = near.copy()
    for px, py in points:
        dx = np.abs((x - px + size / 2) % size - size / 2)
        dy = np.abs((y - py + size / 2) % size - size / 2)
        d = np.hypot(dx, dy)
        second = np.where(d < near, near, np.minimum(second, d))
        near = np.minimum(near, d)
    return second - near


def to_normal(height, strength):
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.dstack([-dx, -dy, np.ones_like(dx)])  # DirectX direction: Y goes down in the picture.
    return n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5


def blur(a, wide):
    f = np.fft.fftfreq(a.shape[0])
    keep = np.exp(-2 * (np.pi * wide) ** 2 * (f[:, None] ** 2 + f[None, :] ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * keep).real.astype(np.float32)


def scan_pictures(name):
    """The pictures inside one file of Art/scans, by name."""
    with open(os.path.join(HERE, "scans", name + ".glb"), "rb") as file:
        data = file.read()
    long = int.from_bytes(data[12:16], "little")
    info, rest = json.loads(data[20:20 + long]), data[28 + long:]
    found = {}
    for image in info["images"]:
        view = info["bufferViews"][image["bufferView"]]
        start = view.get("byteOffset", 0)
        found[image["name"]] = Image.open(io.BytesIO(rest[start:start + view["byteLength"]])).convert("RGB")
    return found


def cliff(size):
    """Dark cliff: a few thick layers with torn edges, blocks and strong upright cracks. The picture repeats, and up is up.
    The material uses it at 8 m and at 140 m.
    cliff.jpg: red = brightness (middle 0.5), green = ledges where snow lies, blue = soft clouds for snow in gullies."""
    rng = np.random.default_rng(53)
    y = np.mgrid[0:size, 0:size][0].astype(np.float32)
    down = y + 45 * tile_noise(size, 2, 52, 3) + 16 * tile_noise(size, 7, 53, 5, power=1.4)
    layers = 9
    thick = rng.uniform(0.25, 1.6, layers) ** 1.5
    edges = np.concatenate([[0], np.cumsum(thick) / thick.sum() * size])
    inside = down % size
    index = np.clip(np.searchsorted(edges, inside, side="right") - 1, 0, layers - 1)
    step, tone = rng.uniform(-1, 1, layers)[index], rng.uniform(-1, 1, layers)[index]
    # The line between two layers is open in some places and closed in others.
    gap = np.minimum(inside - edges[index], edges[index + 1] - inside)
    line = np.exp(-gap / 3.0) * np.clip(0.35 + 1.1 * tile_noise(size, 4, 58, 4), 0, 1)
    # Blocks, cracks and stains are from the CC0 cliff photo of mat_rock_cliff.
    photos = scan_pictures("mat_rock_cliff")
    photo = np.asarray(photos["T_rock_cliff_color"].resize((size, size), Image.LANCZOS).convert("L"), np.float32) / 255
    photo = photo / blur(photo, 160)
    crack = np.clip((0.80 - photo) * 2.2, 0, 1)
    broad = tile_noise(size, 1, 57, 3)  # Large light and dark areas.
    bright = 0.50 + 0.55 * (photo - 1) + 0.07 * tone + 0.13 * broad - 0.22 * line - 0.15 * crack
    height = blur(1.0 * step + 0.9 * (photo - 1) - 0.7 * line - 0.8 * crack + 0.25 * tile_noise(size, 7, 55, 4), 0.9)
    slope = blur(np.roll(height, -3, 0) - np.roll(height, 3, 0), 3.0)  # More height further down: the surface looks up.
    ledge = np.clip((slope - 0.12) * 5.0, 0, 1) * np.clip(0.55 + 1.6 * tile_noise(size, 4, 56, 4), 0, 1)
    clouds = np.clip(0.5 + 0.5 * tile_noise(size, 2, 3), 0, 1)
    save("cliff.jpg", np.dstack([bright, blur(ledge, 0.8), clouds]), 84, True)
    normal = to_normal(height * 6, 0.5) * 2 - 1
    small = np.asarray(photos["T_rock_cliff_normal"].resize((size, size), Image.LANCZOS), np.float32) / 127.5 - 1
    normal[..., 0] = normal[..., 0] * 0.6 + small[..., 0] * 0.9
    normal[..., 1] = normal[..., 1] * 0.6 - small[..., 1] * 0.9  # In the scans, green is up.
    save("cliff_normal.jpg", normal / np.linalg.norm(normal, axis=2, keepdims=True) * 0.5 + 0.5, 84, True)


def snow(size=2048):
    """Two pictures of the same 4 m of snow, 2 mm for each pixel. snow_ripple: the relief from two scans and wind ripples.
    snow_pack: red = brightness with dark hollows, green = roughness, blue = free."""
    def scan(name):
        """Slopes and height of a 2 m scan, repeated 2 x 2. The large shapes go away, because they would repeat."""
        part = np.asarray(Image.open(os.path.join(OUT, name + ".jpg")).convert("RGB"), np.float32) / 127.5 - 1
        part = np.dstack([part[..., k] - blur(part[..., k], 90) for k in range(3)])
        part[..., 2] /= part[..., 2].std()
        return np.tile(part, (2, 2, 1))
    crumbs, crust = scan("snowscan_floor"), np.roll(scan("snowscan_03"), (310, 620), (0, 1))
    # Crust and crumbs change places, so that the two halves of the picture are not the same.
    where = np.clip(0.5 + 1.6 * tile_noise(size, 2, 41, 4), 0, 1)[..., None]
    fine = crumbs * (1 - 0.7 * where) + crust * (0.06 + 0.34 * where)

    # Wind ripples, heights in cm. Integer counts repeat without a seam. The windward side is long and the lee side is short.
    row = (np.arange(size)[:, None] + tile_noise(size, 2, 31, 3) * size / 51) / size
    height = np.zeros((size, size), np.float32)
    for count, size_cm, seed in ((10, 0.75, 32), (17, 0.40, 33)):
        wave = row * count + 0.45 * tile_noise(size, 3, seed, 3)
        height += size_cm * (np.sin(2 * np.pi * wave) + 0.35 * np.sin(4 * np.pi * wave + 0.9)) * np.clip(0.45 + 0.6 * tile_noise(size, 2, seed + 5, 3), 0.05, 1)
    height += tile_noise(size, 5, 34, 6) * 1.4
    normal = to_normal(height, 0.5 * size / 400) * 2 - 1
    normal[..., :2] += 1.15 * fine[..., :2]
    save("snow_ripple.jpg", normal / np.linalg.norm(normal, axis=2, keepdims=True) * 0.5 + 0.5, 88, True)

    hollow = np.clip(fine[..., 2], -2.5, 1.5)
    color = 0.5 + 0.045 * hollow + 0.03 * tile_noise(size, 260, 22, 3, power=0.5)
    rough = 0.5 - 0.10 * hollow + 0.10 * tile_noise(size, 6, 23, 6)
    save("snow_pack.jpg", np.dstack([color + 0.5 - color.mean(), rough + 0.5 - rough.mean(), np.full_like(color, 0.5)]), 88, True)


def surfaces():
    size = 1024
    # Ice. Red: cracks. Green: clouds inside. Blue: bubbles.
    warp = (tile_noise(size, 3, 1) * 30, tile_noise(size, 3, 2) * 30)
    broad = np.clip(1 - cells(size, 16, 5, warp) / 5.0, 0, 1) ** 1.5
    fine = np.clip(1 - cells(size, 70, 6, warp) / 2.6, 0, 1) * np.clip(tile_noise(size, 2, 9) * 1.4 + 0.1, 0, 1)
    cracks = np.clip(broad * np.clip(0.55 + tile_noise(size, 3, 8), 0, 1) + 0.7 * fine, 0, 1)
    clouds = np.clip(0.5 + 0.5 * tile_noise(size, 2, 3), 0, 1)
    # Trapped air: round bubbles, many small ones and a few large ones, in groups.
    rng = np.random.default_rng(14)
    bubbles = np.zeros((size, size), np.float32)
    group = tile_noise(size, 3, 15)
    for x, y in rng.integers(0, size, (2600, 2)):
        if group[y, x] < 0.15:
            continue
        r = 1.5 + 6 * rng.random() ** 4
        k = int(r) + 2
        oy, ox = np.mgrid[-k:k + 1, -k:k + 1]
        ring = np.clip(1.4 - np.abs(np.hypot(ox, oy) - r * 0.7) / 1.3, 0.25, 1) * (np.hypot(ox, oy) < r + 0.7)
        rows, cols = (y + oy) % size, (x + ox) % size
        bubbles[rows, cols] = np.maximum(bubbles[rows, cols], ring)
    save("ice_mask.jpg", np.dstack([cracks, clouds, bubbles]), 82, True)
    cliff(size)

    # Cloth: soft folds of a thick jacket, mostly across the limb, and a very fine weave.
    n = 512
    bend = tile_noise(n, 2, 11) * 0.7
    ridges = 1 - np.abs(tile_noise(n, 3, 12, 2, (1.0, 0.45), 2.6) + 0.3 * bend)
    height = np.clip(ridges, 0, 1) ** 2 * 7 + tile_noise(n, 5, 14, 2, power=2.2) * 1.0
    y, x = np.mgrid[0:n, 0:n]
    weave = 0.10 * (np.sin(x * 2 * np.pi / 8) * np.sin(y * 2 * np.pi / 8))
    save("cloth_normal.jpg", to_normal(height + weave, 0.55), 88, True)

    snow()


# ---------------------------------------------------------------- Far trees

def far(names=("tree_a", "tree_b", "tree_c", "tree_d")):
    """Pictures of the complete trees from the side. Each tree has a quarter of the picture."""
    sys.path.insert(0, HERE)
    import render_sheets
    s = fresh(48)
    render_sheets.Meshes.clear()
    color, mask = [], []
    for index, name in enumerate(names):
        obj = render_sheets.place(name, Matrix.Translation((0, index * 40, 0)))
        top = max(v.co.z for v in obj.data.vertices)
        if index == 0:
            sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
            sun.data.energy = 2.3
            sun.data.angle = 1.0
            sun.rotation_euler = (0.3, 0.2, 0)
            s.collection.objects.link(sun)
        # 256 x 512 pixels cover half the height by the full height.
        picture = shoot((0, -index * 40, top / 2), top / 2, top, (256, 512), (1, 0, 0), "Y", 30)
        alpha = picture[..., 3]
        # As bright as the branch picture (0.51). The render also has the shadow between the branches, and the game adds its own.
        bright = picture[..., :3][alpha > 0.5].mean()
        color.append(spread(np.clip(picture[..., :3] * 0.51 / bright, 0, 1), alpha))
        mask.append(np.clip(alpha * 1.15, 0, 1))
    save("far_color.jpg", np.hstack(color), 88)
    save("far_mask.jpg", np.hstack(mask), 88)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for job in sys.argv[1:] or ["branches", "surfaces"]:
        {"branches": branches, "surfaces": surfaces, "snow": snow, "far": far}[job]()
