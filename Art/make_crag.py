#!/usr/bin/env python3
"""Makes the pictures of the rock on the far mountains: crag.jpg and crag_normal.jpg. All shapes are our own, no source pictures.

Usage: python Art/make_crag.py (needs numpy, scipy, pillow)
The rock has layers of different thickness, each one broken into blocks. The wind and the frost took some blocks away.
crag.jpg: R = tone of the stone, G = how well a place holds snow (ledges, corners), B = soft change of the colour. The middle of each is 0.5.
The pictures repeat without a border. Up in the picture is up in the world.
"""
import os

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

N = 1024
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")
R = np.random.default_rng(7)


def soft(z, size):
    return gaussian_filter(z, size, mode="wrap")


def noise(across, down, octaves, ridged=False):
    """Hills that repeat. across, down: number of hills in the picture."""
    out, tall = np.zeros((N, N)), 1.0
    v, u = np.mgrid[0:N, 0:N] / N
    for k in range(octaves):
        a, b = across * 2**k, down * 2**k
        grid = R.normal(0, 1, (b, a))
        one = map_coordinates(grid, [v * b, u * a], order=3, mode="grid-wrap")
        out += tall * (1 - 2 * np.abs(np.tanh(one)) if ridged else one)
        tall *= 0.52
    return (out - out.mean()) / out.std()


def unit(z):
    return (z - z.mean()) / z.std()


def main():
    v, u = np.mgrid[0:N, 0:N] / N
    # The layers are not straight, and small faults move them.
    bent = v + 0.016 * noise(2, 2, 3) + 0.0065 * noise(11, 9, 6, True)
    side = u + 0.014 * noise(3, 5, 5) + 0.006 * noise(14, 22, 5, True)
    face, tone, crack = np.zeros((N, N)), np.zeros((N, N)), np.zeros((N, N))
    # Thick beds, beds inside them, and thin plates.
    for beds, spread, deep, line in ((9, 0.55, 26.0, 0.0022), (30, 0.7, 10.0, 0.0014), (84, 0.8, 3.4, 0.0009)):
        tall = R.lognormal(0, spread, beds)
        top = np.concatenate([[0], np.cumsum(tall / tall.sum())])
        at = np.mod(bent + R.random(), 1.0)
        k = np.clip(np.searchsorted(top, at, side="right") - 1, 0, beds - 1)
        edge = np.minimum(at - top[k], top[k + 1] - at)
        out, shade = R.normal(0, 1, beds), R.normal(0, 1, beds)
        # Joints cut each bed into blocks. They lean a little.
        count = np.maximum(3, (R.uniform(0.35, 1.1, beds) / (tall / tall.sum()) * 0.8).astype(int))
        start = R.random(beds)
        place = np.mod(side + start[k] + 0.25 * (at - top[k]) * R.normal(0, 1, beds)[k], 1.0) * count[k]
        block = np.floor(place).astype(int)
        part = place - block
        table_out, table_shade = R.normal(0, 1, (beds, count.max() + 1)), R.normal(0, 1, (beds, count.max() + 1))
        shift = R.uniform(0.0, 0.35, (beds, count.max() + 1))[k, block]
        joint = np.abs(part - shift) / count[k]
        face += deep * (0.75 * out[k] + 0.65 * table_out[k, block] + 0.35 * (part - 0.5) * table_shade[k, block])
        tone += deep**0.5 * (0.55 * shade[k] + 0.35 * table_shade[k, block])
        crack = np.maximum(crack, np.maximum(np.exp(-(edge / line) ** 2), 0.8 * np.exp(-(joint / line) ** 2)) * (0.5 + 0.02 * deep) * np.clip(0.45 + 0.6 * noise(8, 8, 5), 0, 1.3))
    face = soft(face, 0.8)
    # Broken rock: sharp splinters, more of them in some places. Deep gullies go down the face.
    face += 17 * noise(9, 6, 7, True) + 26 * noise(5, 1, 3, True) + 14 * noise(3, 3, 3)
    face -= 7 * crack
    down = np.roll(face, -5, 0) - np.roll(face, 5, 0)  # More than 0: the lower place stands out, so it is a ledge.
    hollow = soft(face, 14) - face
    hold = 0.75 * unit(soft(np.clip(down, -8, 22), 1.0)) + 0.55 * unit(np.clip(hollow, -20, 20)) + 0.75 * unit(noise(6, 7, 7)) + 0.35 * unit(soft(face, 30)) * -1
    stone = 0.6 * unit(tone) + 0.35 * noise(16, 12, 5) + 0.55 * unit(np.clip(-hollow, -14, 14)) - 2.4 * crack - 0.25 * noise(40, 3, 3)
    numbers = np.stack([0.5 + 0.17 * unit(stone), 0.5 + 0.20 * unit(hold), 0.5 + 0.18 * noise(3, 3, 5)], -1)
    save(numbers, "crag")
    a = (np.roll(face, -1, 1) - np.roll(face, 1, 1)) / 2
    b = (np.roll(face, -1, 0) - np.roll(face, 1, 0)) / 2
    steep = 0.20
    long = np.sqrt(1 + (steep * a) ** 2 + (steep * b) ** 2)
    save(np.stack([-steep * a / long, -steep * b / long, 1 / long], -1) * 0.5 + 0.5, "crag_normal")


def save(image, name):
    path = os.path.join(OUT, name + ".jpg")
    Image.fromarray((np.clip(image, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path, quality=88, subsampling=0, optimize=True)
    print(f"{path}: {os.path.getsize(path) // 1024} KB, mean {image.reshape(-1, 3).mean(0).round(3)}")


if __name__ == "__main__":
    main()
