"""Prepares the detail textures in Art/textures from Poly Haven files (CC0, see assets/CREDITS.md).

    python Art/make_textures.py DOWNLOAD_FOLDER        (needs numpy and pillow)

DOWNLOAD_FOLDER has snow_02/ and marble_cliff_03/ with the 1K diff, nor_dx and rough JPG files.
Snow: the footprints are replaced by clean snow, and large shapes are made flat, so that tiling does not show.
Rock: most of the orange colour is removed.
"""
import os
import sys

import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")


def load(folder, name, kind):
    return np.asarray(Image.open(os.path.join(folder, name, f"{name}_{kind}_1k.jpg")).convert("RGB"), np.float32) / 255


def save(image, name, quality=88):
    data = (np.clip(image, 0, 1) * 255 + 0.5).astype(np.uint8)
    path = os.path.join(OUT, name)
    Image.fromarray(data, "RGB").save(path, quality=quality, optimize=True)
    print(name, os.path.getsize(path) // 1024, "KB")


def blur(image, size):
    """Gaussian blur that wraps at the edges."""
    h, w = image.shape[:2]
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.fftfreq(w)[None, :]
    keep = np.exp(-2 * (np.pi * size) ** 2 * (fx ** 2 + fy ** 2))
    if image.ndim == 3:
        keep = keep[..., None]
    return np.real(np.fft.ifft2(np.fft.fft2(image, axes=(0, 1)) * keep, axes=(0, 1))).astype(np.float32)


def snow(folder):
    color, normal, rough = (load(folder, "snow_02", k) for k in ("diff", "nor_dx", "rough"))
    bend = blur(normal, 5)
    marks = np.maximum(np.abs(bend[..., 0] - np.median(bend[..., 0])), np.abs(bend[..., 1] - np.median(bend[..., 1]))) / 0.045
    dirt = blur(rough[..., 0], 3)
    marks = np.maximum(marks, (dirt - np.median(dirt)) / 0.035)
    bad = blur((marks > 1).astype(np.float32), 9) > 0.04
    rng = np.random.default_rng(3)
    stack = np.concatenate([color, normal, rough], axis=2)
    source = stack.copy()
    source_bad = bad.copy()
    for _ in range(12):
        if not bad.any():
            break
        # The shift that covers most of the marks with clean snow.
        best = max((tuple(rng.integers(60, 960, 2)) for _ in range(60)),
                   key=lambda s: np.count_nonzero(bad & ~np.roll(source_bad, s, (0, 1))))
        fix = bad & ~np.roll(source_bad, best, (0, 1))
        soft = np.clip(blur(fix.astype(np.float32), 6) * 2, 0, 1)[..., None]
        stack = stack * (1 - soft) + np.roll(source, best, (0, 1)) * soft
        bad &= ~fix
    color, normal, rough = stack[..., :3], stack[..., 3:6], stack[..., 6:9]
    # Remove large shapes. Keep grain.
    grey = color.mean(axis=2)
    grain = grey - blur(grey, 7)
    save(np.repeat((0.80 + grain * 1.6)[..., None], 3, axis=2), "snow_color.jpg", 85)
    xy = normal[..., :2] * 2 - 1
    xy = xy - blur(xy, 40)
    z = np.sqrt(np.clip(1 - (xy ** 2).sum(axis=2), 0, 1))
    save(np.dstack([xy * 0.5 + 0.5, z * 0.5 + 0.5]), "snow_normal.jpg", 88)
    level = rough[..., :1]
    level = np.median(level) + (level - blur(level, 7)) * 1.5
    save(np.repeat(level, 3, axis=2), "snow_rough.jpg", 80)


def rock(folder):
    color, normal, rough = (load(folder, "marble_cliff_03", k) for k in ("diff", "nor_dx", "rough"))
    grey = color.mean(axis=2, keepdims=True)
    save((grey + (color - grey) * 0.22) * np.array([0.97, 0.99, 1.04]), "rock_color.jpg")
    save(normal, "rock_normal.jpg")
    save(rough, "rock_rough.jpg", 80)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    snow(sys.argv[1])
    rock(sys.argv[1])
