"""Writes Source/SnowboardSupercross/NatureShapes.h: a few points of each scan, so that NatureLayout.h can fit it to the ground.

    python nature_shapes.py        # needs numpy and pillow. Run it again when a cliff, rock, log, stump or fir_young changes.
"""
import os
from collections import Counter

import numpy as np

import shoulder

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Name -> the part of the height that must be in the snow. Cliffs use the end of their shoulder.
MODELS = {"cliff_blocks": 0, "cliff_ledge": 0, "cliff_long": 0, "cliff_tower": 0, "cliff_wall": 0,
          "rock_block": 0.2, "rock_boulder_a": 0.24, "rock_cluster": 0.2, "rock_dome": 0.16, "rock_mossy_b": 0.22, "rock_shard": 0.3,
          "rock_slab": 0.3, "log_fallen": 0, "log_straight": 0, "stump_a": 0, "fir_young": 0, "fir_mid": 0, "fir_tall": 0}


def read(name):
    """Welded points and faces in Unreal axes (X, Y = the front of a cliff, Z up), and the points of the scan without its shoulder."""
    gltf, _, _, points, _, _, faces = shoulder.read(os.path.join(ROOT, "Art", "scans", name + ".glb"))
    scan = gltf["asset"].get("extras", {}).get("scan", [len(points)])[0]
    index = {}
    weld = [index.setdefault(tuple(p), len(index)) for p in np.round(points.astype(float), 4)]
    return np.array(list(index))[:, [0, 2, 1]], [[weld[k] for k in f] for f in faces], max(weld[:scan]) + 1


def spread(points, count):
    """Points far away from each other. The first ones are the extremes."""
    if len(points) <= count:
        return points
    chosen = [int(np.argmax(points[:, 2]))]
    gap = np.linalg.norm(points - points[chosen[0]], axis=1)
    while len(chosen) < count:
        chosen.append(int(np.argmax(gap)))
        gap = np.minimum(gap, np.linalg.norm(points - points[chosen[-1]], axis=1))
    return points[chosen]


def low_scan(points):
    return points[:, 2].min() + 0.07 * np.ptp(points[:, 2])


def text(points):
    return "{" + ", ".join("{%s}" % ", ".join("%.2f" % c for c in p) for p in points) + "}"


rows = []
for name, part in MODELS.items():
    points, faces, scan = read(name)
    edges = Counter()
    for face in faces:
        for a, b in zip(face, face[1:] + face[:1]):
            edges[(min(a, b), max(a, b))] += 1
    border = sorted({v for edge, count in edges.items() if count == 1 for v in edge})
    low, high = points[:, 2].min(), points[:, 2].max()
    if name.startswith("cliff"):
        # The last ring of the shoulder, and the lower front of the scan.
        outer = points[[v for v in border if v >= scan]]
        foot = points[:scan][(points[:scan, 2] < low_scan(points[:scan])) & (points[:scan, 1] > 0)]
        hidden = np.concatenate([spread(outer, 36), spread(foot, 16)])
        shown = spread(points[:scan], 64)
    elif part:
        hidden = spread(points[points[:, 2] < low + part * (high - low)], 24)
        shown = spread(points[points[:, 2] >= low + part * (high - low)], 24)
    else:
        # The stump has an open mound of snow. Logs and trees use one point.
        hidden = spread(points[border], 24) if name.startswith("stump") else np.array([[0, 0, 0]])
        shown = spread(points, 24)
    rows.append(f'\t\t{{"{name}", {np.linalg.norm(points[:scan], axis=1).max():.2f}, {len(faces)},\n\t\t\t{text(hidden)},\n\t\t\t{text(shown)}}},')

with open(os.path.join(ROOT, "Source", "SnowboardSupercross", "NatureShapes.h"), "w", encoding="utf-8") as file:
    file.write("""#pragma once

// Made by Tools/scans/nature_shapes.py from Art/scans. Do not change it by hand.
// Hidden = points that must be in the ground: the end of the shoulder behind a cliff and its foot, the lower part of a rock.
// Shown = points all over the surface. Unreal axes in metres. The front of a cliff looks to +Y.

#include <vector>

namespace NatureLayout
{
struct Spot { double X, Y, Z; };
struct Shape { const char* Model; double Radius; int Triangles; std::vector<Spot> Hidden, Shown; };

inline const std::vector<Shape>& Shapes()
{
	static const std::vector<Shape> All = {
""" + "\n".join(rows) + """
	};
	return All;
}
}
""")
