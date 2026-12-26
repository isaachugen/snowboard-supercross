"""Closes the open back of the scanned cliffs with a rounded shoulder of snow.

    python shoulder.py             # changes Art/scans/cliff_*.glb. The far versions get one too. Safe to run again.

A scan of a cliff is one open sheet. The shoulder starts at its edge, goes back over the top and down behind it.
So the cliff can stand on normal slopes, and nobody sees a thin edge or a hole. The new points are at the end of the
file and use one snow-white texel of the texture, so the scan and its pictures stay the same.
"""
import glob
import io
import json
import os
import struct

import numpy as np
from PIL import Image

FOLDER = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "Art", "scans")


def load(path):
    data = open(path, "rb").read()
    size = struct.unpack("<I", data[12:16])[0]
    return json.loads(data[20:20 + size]), data[28 + size:]


def snow_texel(gltf, blob, uv):
    """The texture coordinate of a vertex in a bright and even place."""
    material = gltf["materials"][0]["pbrMetallicRoughness"]
    view = gltf["bufferViews"][gltf["images"][gltf["textures"][material["baseColorTexture"]["index"]]["source"]]["bufferView"]]
    image = np.asarray(Image.open(io.BytesIO(blob[view.get("byteOffset", 0):][:view["byteLength"]])).convert("RGB")).astype(float)
    high, wide = image.shape[:2]
    best, chosen = -1e9, uv[0]
    r = max(1, wide // 340)
    for u in uv if len(uv) < 2000 else uv[::7]:
        x, y = int(u[0] * wide), int(u[1] * high)
        part = image[max(0, y - r):y + r + 1, max(0, x - r):x + r + 1]
        if part.shape[:2] == (2 * r + 1, 2 * r + 1):
            score = part.mean() - 3 * part.std() - 2 * abs(part[..., 0].mean() - part[..., 2].mean())
            if score > best:
                best, chosen = score, u
    return chosen, best


def edge_loop(points, faces):
    """The longest open edge as a list of points, in the direction of its triangles."""
    index = {}
    weld = np.array([index.setdefault(tuple(p), len(index)) for p in np.round(points, 4)])
    first = np.zeros(len(index), int)
    first[weld[::-1]] = np.arange(len(points))[::-1]
    tri = weld[faces]
    half = {(int(t[k]), int(t[(k + 1) % 3])) for t in tri for k in range(3)}
    after = {}
    for a, b in half:
        if (b, a) not in half:
            after.setdefault(a, []).append(b)
    loops = []
    while after:
        start = next(iter(after))
        loop, at = [], start
        while at in after:
            loop.append(at)
            follow = after[at].pop()
            if not after[at]:
                del after[at]
            at = follow
        loops.append(loop)
    return first[max(loops, key=len)]


def smooth(ring, times):
    for _ in range(times):
        ring = (np.roll(ring, 1, 0) + 2 * ring + np.roll(ring, -1, 0)) / 4
    return ring


def shoulder(points, faces, far):
    """New points (glTF axes: Y up, the front of the cliff looks to +Z) and triangles."""
    loop = edge_loop(points, faces)
    edge = points[loop]
    high, low = points[:, 1].max(), points[:, 1].min()
    tall, wide = high - low, np.ptp(points[:, 0])
    soft = smooth(edge, 2 if far else 10)
    softer = smooth(edge, 6 if far else 60)
    up = np.clip((soft[:, 1] - low) / (0.3 * tall), 0, 1)
    up = (up * up * (3 - 2 * up))[:, None]
    # The ends also go sideways, so that they look like a bank of snow and not like a cut.
    side = np.clip((soft[:, 0] - points[:, 0].mean()) / (0.5 * wide), -1, 1) ** 3
    rings = [edge]
    for back, fall, base in ((0.07, -0.025, soft), (0.24, 0.01, softer), (0.5, 0.2, softer), (0.85, 0.62, softer), (1.15, 1.2, softer)):
        move = np.stack([side * 0.55 * back * tall, np.full(len(edge), -fall * tall), np.full(len(edge), -back * tall)], 1)
        down = np.array([0, -back * 0.5 * tall, -back * 0.1 * tall])
        rings.append(base + up * move + (1 - up) * down)
    # The outer rings need fewer points.
    step = 1 if far else 4
    keep = np.arange(0, len(edge), step)
    new = [rings[0], rings[1]] + [r[keep] for r in rings[2:]]
    start = np.cumsum([0] + [len(r) for r in new])
    count, tris = len(edge), []
    for i in range(count):
        j = (i + 1) % count
        a, b, c, d = i, j, start[1] + i, start[1] + j
        tris += [(b, a, c), (b, c, d)]
        p, q = start[2] + i // step, start[2] + j // step
        tris.append((d, c, p))
        if p != q:
            tris.append((d, p, q))
    for ring in range(2, len(new) - 1):
        for i in range(len(keep)):
            j = (i + 1) % len(keep)
            a, b, c, d = start[ring] + i, start[ring] + j, start[ring + 1] + i, start[ring + 1] + j
            tris += [(b, a, c), (b, c, d)]
    new, tris = np.concatenate(new), np.array(tris)
    normal = np.zeros_like(new)
    face = np.cross(new[tris[:, 1]] - new[tris[:, 0]], new[tris[:, 2]] - new[tris[:, 0]])
    for k in range(3):
        np.add.at(normal, tris[:, k], face)
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)
    return new, normal, tris


def read(path):
    """The file, its data, the numbers of the accessors, and points, normals, texture coordinates and triangles."""
    gltf, blob = load(path)
    part = gltf["meshes"][0]["primitives"][0]
    names = [part["attributes"]["POSITION"], part["attributes"]["NORMAL"], part["attributes"]["TEXCOORD_0"], part["indices"]]
    arrays = []
    for number in names:
        accessor = gltf["accessors"][number]
        view = gltf["bufferViews"][accessor["bufferView"]]
        width = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[accessor["type"]]
        kind = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[accessor["componentType"]]
        arrays.append(np.frombuffer(blob, kind, accessor["count"] * width, view.get("byteOffset", 0) + accessor.get("byteOffset", 0)).reshape(-1, width))
    points, normals, uv, faces = arrays[0], arrays[1], arrays[2], arrays[3].reshape(-1, 3)
    return gltf, blob, names, points, normals, uv, faces


if __name__ == "__main__":
    for path in sorted(glob.glob(os.path.join(FOLDER, "cliff_*.glb"))):
        gltf, blob, names, points, normals, uv, faces = read(path)
        old = gltf["asset"].get("extras", {}).get("scan")
        if old:
            points, normals, uv, faces = points[:old[0]], normals[:old[0]], uv[:old[0]], faces[:old[1]]
        texel, score = snow_texel(gltf, blob, uv)
        new, normal, tris = shoulder(points.astype(float), faces.astype(int), path.endswith("_far.glb"))
        gltf["asset"].setdefault("extras", {})["scan"] = [len(points), len(faces)]
        total = len(points) + len(new)
        data = [np.concatenate([points, new]).astype(np.float32), np.concatenate([normals, normal]).astype(np.float32),
                np.concatenate([uv, np.tile(texel, (len(new), 1))]).astype(np.float32),
                np.concatenate([faces, tris + len(points)]).astype(np.uint16 if total < 65536 else np.uint32).reshape(-1, 1)]
        replaced = {gltf["accessors"][n]["bufferView"]: a for n, a in zip(names, data)}
        out = bytearray()
        for number, view in enumerate(gltf["bufferViews"]):
            piece = replaced[number].tobytes() if number in replaced else blob[view.get("byteOffset", 0):][:view["byteLength"]]
            out += b"\0" * (-len(out) % 4)
            view["byteOffset"], view["byteLength"] = len(out), len(piece)
            out += piece
        out += b"\0" * (-len(out) % 4)
        for n, a in zip(names, data):
            gltf["accessors"][n]["count"] = len(a)
        box = gltf["accessors"][names[0]]
        box["min"], box["max"] = [[float(v) for v in f(data[0], axis=0)] for f in (np.min, np.max)]
        gltf["buffers"][0]["byteLength"] = len(out)
        text = json.dumps(gltf, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as file:
            file.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(out)) + struct.pack("<II", len(text), 0x4E4F534A) + text
                       + struct.pack("<II", len(out), 0x004E4942) + out)
        print(f"{os.path.basename(path)}: {len(faces)} + {len(tris)} triangles, snow {score:.0f}")
