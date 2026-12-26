"""Draws the natural scenery and the venue of one course from above.

    Tests/nature.sh dump 1 > nature.json && python Tools/preview/top.py nature.json map.png

The course goes from left to right, in rows. Cliffs show the direction of their front.
"""
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw

SCALE, ROW, REACH = 2.0, 850, 200
COLORS = [(150, 40, 30), (70, 60, 60), (90, 80, 80), (120, 110, 110), (150, 90, 20), (20, 120, 50)]
data = json.load(open(sys.argv[1]))
ground = np.array(data["ground"])
center, height = ground[:, 0], ground[:, 1:]
wide = height[:, 10:-10]                                     # -200 to 200 m from the centre line.
dx, dy = np.gradient(wide, 4)
light = np.clip(0.8 - 0.35 * dy + 0.1 * dx, 0.25, 1)
high = int(2 * REACH * SCALE)
rows = math.ceil(len(center) * 4 / ROW)
picture = Image.new("RGB", (int(ROW * SCALE), rows * (high + 8)))
for row in range(rows):
    part = light[row * ROW // 4:(row + 1) * ROW // 4]
    snow = Image.fromarray((part.T[..., None] * [225, 238, 255]).astype(np.uint8)).resize((int(len(part) * 4 * SCALE), high), Image.BICUBIC)
    picture.paste(snow, (0, row * (high + 8)))
draw = ImageDraw.Draw(picture)


def place(x, y):
    row = int(x // ROW)
    return (x - row * ROW) * SCALE, row * (high + 8) + (y - np.interp(x, np.arange(len(center)) * 4, center) + REACH) * SCALE


for x in range(0, int(data["finish"]), 10):
    for side in (-75, 75):
        px, py = place(x, np.interp(x, np.arange(len(center)) * 4, center) + side)
        draw.line((px, py, px + 10, py), fill=(230, 60, 60))
    if x % 100 == 0:
        draw.text(place(x, np.interp(x, np.arange(len(center)) * 4, center)), str(x), fill=(200, 0, 0))
for name, x, y in data["venue"]:
    px, py = place(x, y)
    draw.rectangle((px - 3, py - 3, px + 3, py + 3), outline=(30, 60, 220))
for name, x, y, z, pitch, yaw, roll, scale, radius, kind in data["items"]:
    px, py = place(x, y)
    r = max(1.5, radius * scale * SCALE)
    if kind == 0:
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        deep = r * 0.3
        draw.polygon([(px + c * a * r - s * b * deep, py + s * a * r + c * b * deep) for a, b in ((-1, -1), (1, -1), (1, 1), (0, 2), (-1, 1))], fill=COLORS[0])
    else:
        draw.ellipse((px - r, py - r, px + r, py + r), fill=COLORS[kind])
picture.save(sys.argv[2])
