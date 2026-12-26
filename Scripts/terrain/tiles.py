"""Reads public elevation tiles (Terrarium format). Needs numpy, scipy and pillow."""
import concurrent.futures
import math
import os
import urllib.request

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

URL = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png"


def _tile(cache, z, x, y):
    path = os.path.join(cache, f"{z}_{x}_{y}.png")
    if not os.path.exists(path):
        with urllib.request.urlopen(URL.format(z=z, x=x, y=y), timeout=60) as reply:
            data = reply.read()
        with open(path + ".part", "wb") as out:
            out.write(data)
        os.replace(path + ".part", path)
    rgb = np.asarray(Image.open(path).convert("RGB")).astype(np.float64)
    return rgb[..., 0] * 256 + rgb[..., 1] + rgb[..., 2] / 256 - 32768


class Ground:
    """Real heights around one point. X goes along `azimuth`, Y to the right of it. Units: real metres."""

    def __init__(self, cache, lat, lon, azimuth, zoom, reach):
        os.makedirs(cache, exist_ok=True)
        size = 256 * 2**zoom
        self.metres = 40075016.7 * math.cos(math.radians(lat)) / size  # Per pixel.
        self.cx = (lon + 180) / 360 * size
        self.cy = (1 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2 * size
        pixels = reach / self.metres
        xs = range(int(self.cx - pixels) // 256, int(self.cx + pixels) // 256 + 1)
        ys = range(int(self.cy - pixels) // 256, int(self.cy + pixels) // 256 + 1)
        keys = [(x, y) for y in ys for x in xs]
        with concurrent.futures.ThreadPoolExecutor(12) as pool:
            tiles = dict(zip(keys, pool.map(lambda k: _tile(cache, zoom, *k), keys)))
        self.map = np.block([[tiles[x, y] for x in xs] for y in ys])
        self.left, self.top = xs[0] * 256, ys[0] * 256
        angle = math.radians(azimuth)
        self.dx, self.dy = math.sin(angle), -math.cos(angle)
        self.smooth = {}

    def __call__(self, x, y, blur=0.0):
        """Heights at real metres (x, y). `blur` is the smoothing radius in metres."""
        source = self.map
        if blur > self.metres * 0.5:
            key = round(blur / self.metres, 1)
            if key not in self.smooth:
                self.smooth[key] = gaussian_filter(self.map, key)
            source = self.smooth[key]
        px = self.cx - self.left - 0.5 + (x * self.dx - y * self.dy) / self.metres
        py = self.cy - self.top - 0.5 + (x * self.dy + y * self.dx) / self.metres
        return map_coordinates(source, [py, px], order=1, mode="nearest")
