"""The light of the game without Unreal: reads CourseSky.cpp and copies the sky, the fog and the filmic curve.

All colours are linear sRGB. Directions use Unreal axes (X forward, Y right, Z up). Distances are metres.
The formulas follow the public descriptions of the Unreal sky, fog and film curve. They were not compared with the engine.
"""
import re

import numpy as np

# Unreal's standard Earth. Values for 1 km.
RAYLEIGH = np.array([0.175287, 0.409607, 1.0]) * 0.0331
MIE_S, MIE_A, MIE_G, MIE_H = 0.003996, 0.000444, 0.8, 1.2
OZONE = np.array([0.000650, 0.001881, 0.000085])
GROUND, TOP = 6360.0, 6460.0


# ---------------------------------------------------------------- CourseSky.cpp

def numbers(text):
    return [float(v) for v in re.findall(r"(?<![\w.])-?\d+\.?\d*(?:e-?\d+)?", text)]


def read_sky(path, index):
    """Values of one course from CourseSky.cpp. It stops when the file no longer has the expected form."""
    code = re.sub(r"//[^\n]*", "", open(path, encoding="utf-8").read())
    fields = re.search(r"struct FSkyLook\s*\{(.*?)\};", code, re.S).group(1)
    names = [(kind, name) for kind, name in re.findall(r"(double|float|FLinearColor)\s+(\w+)\s*(?:=[^;]*)?;", fields)]
    table = re.search(r"SkyLooks\[\]\s*=\s*\{(.*?)\n\t\};", code, re.S).group(1)
    rows = [numbers(row) for row in re.findall(r"^\s*\{(.*)\},?\s*$", table, re.M)]
    row = rows[index if index < len(rows) else 0]
    look, at = {}, 0
    for kind, name in names:
        size = 3 if kind == "FLinearColor" else 1
        look[name] = np.array(row[at:at + 3]) if size == 3 else row[at]
        at += size
    if at != len(row):
        raise SystemExit(f"{path}: a row has {len(row)} numbers, expected {at}")

    def call(pattern, default):
        """A setting that is a plain number, or a field of the table."""
        found = re.search(pattern + r"\s*\(?\s*(?:FVector4\()?([^;,)]+)", code)
        if not found:
            return default
        text = found.group(1).strip()
        if text.startswith("Look."):
            return look[text[5:]]
        return float(text.rstrip("f"))

    look["Falloff"] = call(r"SetFogHeightFalloff", 0.2)
    look["Start"] = call(r"Fog->SetStartDistance", 0.0) / 100
    look["MaxOpacity"] = call(r"SetFogMaxOpacity", 1.0)
    glow = re.search(r"SetDirectionalInscatteringColor\(FLinearColor\(([^)]*)\)", code)
    look["Glow"] = np.array(numbers(glow.group(1))[:3] if glow else [0.0, 0.0, 0.0])
    look["GlowPower"] = call(r"SetDirectionalInscatteringExponent", 4.0)
    look["GlowStart"] = call(r"SetDirectionalInscatteringStartDistance", 10000.0) / 100
    look["ShadowFar"] = call(r"DynamicShadowDistanceMovableLight\s*=", 20000.0) / 100
    look["Contrast"] = call(r"\.ColorContrast\s*=", 1.0)
    look["Saturation"] = call(r"\.ColorSaturation\s*=", 1.0)
    look["Bloom"] = call(r"\.BloomIntensity\s*=", 0.675)
    look["Vignette"] = call(r"\.VignetteIntensity\s*=", 0.4)
    look["Occlusion"] = call(r"\.AmbientOcclusionIntensity\s*=", 0.5)
    look["OcclusionRadius"] = call(r"\.AmbientOcclusionRadius\s*=", 200.0) / 100
    tint = re.search(r"SkyGlow->SetLightColor\(FLinearColor\(([^)]*)\)", code)
    look["SkyTint"] = np.array(numbers(tint.group(1))) if tint else np.ones(3)
    look["PlanetTop"] = 3000.0
    look["Dust"] = (call(r"Sky->MieScatteringScale\s*=", 0.003996), call(r"Sky->MieExponentialDistribution\s*=", 1.2), call(r"Sky->MieAnisotropy\s*=", 0.8))
    low = "SecondFogData.FogDensity" in code  # The sea of cloud in the valley.
    look["LowDensity"] = call(r"SecondFogData\.FogDensity\s*=", 0.0) if low else 0.0
    look["LowFalloff"] = call(r"SecondFogData\.FogHeightFalloff\s*=", 0.2)
    look["LowOffset"] = call(r"SecondFogData\.FogHeightOffset\s*=", 0.0) / 100
    for name in ("CloudSeaLit", "CloudSeaShade"):
        found = re.search(name + r"\(([^)]*)\);", code)
        look[name] = np.array(numbers(found.group(1))[:3]) if found else np.full(3, 0.4)
    # Without a manual exposure, Unreal keeps its standard bias of 1 stop although auto exposure is off.
    look["Pinned"] = "AEM_Manual" in code
    look["Exposure"] = call(r"\.AutoExposureBias\s*=", 1.0) if look["Pinned"] else 1.0
    return look


# ---------------------------------------------------------------- Sky

def media(height):
    h = np.maximum(height, 0)[..., None]
    ray, mie = np.exp(-h / 8.0), np.exp(-h / MIE_H)
    ozone = np.maximum(0, 1 - np.abs(h - 25) / 15)
    return RAYLEIGH * ray, MIE_S * mie, RAYLEIGH * ray + (MIE_S + MIE_A) * mie + OZONE * ozone


def hit(r, mu, radius):
    """Distance to a sphere, or -1."""
    d = r * r * (mu * mu - 1) + radius * radius
    root = np.sqrt(np.maximum(d, 0))
    near, far = -r * mu - root, -r * mu + root
    return np.where(d < 0, -1, np.where(near > 0, near, far))


class Sky:
    """Scattered light for a sun that gives 1 lux. Similar to Hillaire's method, which Unreal uses."""

    def __init__(self, sun, dust=None):
        global MIE_S, MIE_G, MIE_H
        if dust:
            MIE_S, MIE_H, MIE_G = dust
        self.sun = np.asarray(sun, float)
        mu = np.linspace(-1, 1, 128)
        r = GROUND + np.linspace(0, 1, 48) ** 2 * (TOP - GROUND)
        self.r, self.mu = r, mu
        rr, mm = np.meshgrid(r, mu, indexing="ij")
        far = hit(rr, mm, TOP)
        t = (np.arange(40) + 0.5) / 40
        s = far[..., None] * t
        height = np.sqrt(rr[..., None] ** 2 + s * s + 2 * rr[..., None] * s * mm[..., None]) - GROUND
        depth = (media(height)[2] * (far / 40)[..., None, None]).sum(-2)
        blocked = (hit(rr, mm, GROUND) > 0) & (mm < 0)
        self.table = np.where(blocked[..., None], 0, np.exp(-depth))
        self.multi = np.zeros((len(r), 3))
        self.multi = self._multiple()

    def through(self, r, mu):
        """Part of the sunlight that arrives at a radius."""
        a = np.sqrt(np.clip((r - GROUND) / (TOP - GROUND), 0, 1)) * (len(self.r) - 1)
        b = (np.clip(mu, -1, 1) + 1) / 2 * (len(self.mu) - 1)
        i, j = np.minimum(a.astype(int), len(self.r) - 2), np.minimum(b.astype(int), len(self.mu) - 2)
        u, v = (a - i)[..., None], (b - j)[..., None]
        T = self.table
        return (T[i, j] * (1 - v) + T[i, j + 1] * v) * (1 - u) + (T[i + 1, j] * (1 - v) + T[i + 1, j + 1] * v) * u

    def march(self, r0, dirs, steps=40, uniform=False):
        """Light from each direction, and the average part that scatters again."""
        mu = dirs[..., 2]
        ground = hit(np.full(mu.shape, r0), mu, GROUND)
        on_ground = (ground > 0) & (mu < 0)
        length = np.where(on_ground, ground, hit(np.full(mu.shape, r0), mu, TOP))
        cos = dirs @ self.sun
        p_ray = 1 / (4 * np.pi) if uniform else 3 / (16 * np.pi) * (1 + cos ** 2)[..., None]
        g = MIE_G
        p_mie = 1 / (4 * np.pi) if uniform else ((1 - g * g) / (4 * np.pi * (1 + g * g - 2 * g * cos) ** 1.5))[..., None]
        out, back, seen = np.zeros(dirs.shape), np.zeros(dirs.shape), np.ones(dirs.shape)
        edges = np.linspace(0, 1, steps + 1) ** 2
        for k in range(steps):
            s = length * (edges[k] + edges[k + 1]) / 2
            ds = (length * (edges[k + 1] - edges[k]))[..., None]
            point = dirs * s[..., None] + np.array([0, 0, r0])
            r = np.linalg.norm(point, axis=-1)
            ray, mie, lost = media(r - GROUND)
            sun = self.through(r, (point @ self.sun) / r)
            multi = np.stack([np.interp(r, self.r, self.multi[:, c]) for c in range(3)], -1)
            source = (ray * p_ray + mie * p_mie) * sun + (ray + mie) * multi
            step = np.exp(-lost * ds)
            out += seen * source * (1 - step) / lost
            back += seen * (ray + mie) * (1 - step) / lost
            seen = seen * step
        point = dirs * length[..., None] + np.array([0, 0, r0])
        r = np.linalg.norm(point, axis=-1)
        cos_sun = (point @ self.sun) / r
        lit = 0.4 / np.pi * np.maximum(cos_sun, 0)[..., None] * self.through(r, cos_sun)
        out += np.where(on_ground[..., None], seen * lit, 0)
        return out, back

    def _multiple(self):
        k = np.arange(96) + 0.5
        z, a = 1 - 2 * k / 96, np.pi * (1 + 5 ** 0.5) * k
        dirs = np.stack([np.sqrt(1 - z * z) * np.cos(a), np.sqrt(1 - z * z) * np.sin(a), z], -1)
        out = []
        for r in self.r:
            light, back = self.march(r + 0.001, dirs, 20, True)
            out.append(light.mean(0) / (1 - back.mean(0)))
        return np.array(out)

    def haze(self, height_km, dirs):
        """Air between the camera and the terrain: colour at an endless distance, and loss for 1 m."""
        ray, mie, lost = media(np.array(height_km))
        cos = dirs @ self.sun
        g = MIE_G
        phase = ray * (3 / (16 * np.pi) * (1 + cos ** 2))[..., None] + mie * ((1 - g * g) / (4 * np.pi * (1 + g * g - 2 * g * cos) ** 1.5))[..., None]
        multi = np.array([np.interp(GROUND + height_km, self.r, self.multi[:, c]) for c in range(3)])
        sun = self.through(np.array(GROUND + height_km), np.array(self.sun[2]))
        return (phase * sun + (ray + mie) * multi) / lost, lost / 1000


def sphere(width):
    """Directions of a panorama for Blender's environment texture. Row 0 is the bottom."""
    height = width // 2
    yaw = ((np.arange(width) + 0.5) / width - 0.5) * 2 * np.pi
    up = ((np.arange(height) + 0.5) / height - 0.5) * np.pi
    up, yaw = np.meshgrid(up, yaw, indexing="ij")
    return np.stack([np.cos(up) * np.cos(yaw), np.cos(up) * np.sin(yaw), np.sin(up)], -1), np.cos(up) * 2 * np.pi ** 2 / (width * height)


def read_panorama(image, dirs):
    h, w = image.shape[:2]
    x = (np.arctan2(dirs[..., 1], dirs[..., 0]) / (2 * np.pi) + 0.5) * w - 0.5
    y = np.clip((np.arcsin(np.clip(dirs[..., 2], -1, 1)) / np.pi + 0.5) * h - 0.5, 0, h - 1.001)
    i, j = np.floor(y).astype(int), np.floor(x).astype(int)
    u, v = (y - i)[..., None], (x - j)[..., None]
    at = lambda a, b: image[a, b % w]
    return (at(i, j) * (1 - v) + at(i, j + 1) * v) * (1 - u) + (at(i + 1, j) * (1 - v) + at(i + 1, j + 1) * v) * u


def around(image, dirs_out, width=64):
    """Light that arrives on a surface with each normal, divided by pi."""
    dirs, size = sphere(width)
    light = read_panorama(image, dirs) * size[..., None]
    cos = np.maximum(np.einsum("...c,ijc->...ij", dirs_out, dirs), 0)
    return np.einsum("...ij,ijc->...c", cos, light) / np.pi


# ---------------------------------------------------------------- Fog

def fog(look, eye_z, fog_z, dz, length, cos_sun):
    """Unreal's exponential height fog. Returns the added light and the part of the surface that stays visible."""
    layers = [(look["FogDensity"] / 10, look["Falloff"] / 10, fog_z), (look["LowDensity"] / 10, look["LowFalloff"] / 10, fog_z + look["LowOffset"])]  # Engine units for 1 m.

    def layer(start, density, falloff, fog_z):
        part = np.minimum(start / np.maximum(length, 1e-3), 1)
        rise = np.clip(falloff * dz * (1 - part), -120, 120)
        first = density * np.exp2(-np.clip(falloff * (eye_z + dz * part - fog_z), -120, 120))
        shape = np.where(np.abs(rise) > 0.01, (1 - np.exp2(-rise)) / np.where(np.abs(rise) > 0.01, rise, 1), np.log(2) * (1 - 0.35 * rise))
        return first * shape * np.maximum(length - start, 0)

    def integral(start):
        return sum(layer(start, *one) for one in layers if one[0] > 0)

    clear = np.maximum(np.exp2(-integral(look["Start"])), 1 - look["MaxOpacity"])[..., None]
    glow = np.maximum(cos_sun, 0) ** look["GlowPower"] * (1 - np.exp2(-integral(look["GlowStart"])))
    return look["FogColor"] * (1 - clear) + look["Glow"] * glow[..., None], clear


# ---------------------------------------------------------------- Clouds

def noise(x, y, seed):
    """Gradient noise, about -0.7 to 0.7."""
    ix, iy = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    u, v = x - ix, y - iy

    def corner(dx, dy):
        h = ((ix + dx) * 73856093 ^ (iy + dy) * 19349663 ^ seed * 83492791) & 0xFFFFFFFF
        h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
        a = (h >> 16 & 255) / 256 * 2 * np.pi
        return np.cos(a) * (u - dx) + np.sin(a) * (v - dy)

    fade = lambda t: t * t * t * (t * (t * 6 - 15) + 10)
    top = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * fade(u)
    low = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * fade(u)
    return top + (low - top) * fade(v)


def clouds(look, eye, dirs, sun):
    """Scripts/make_sky_materials.py: one sheet 3200 m above the start. Returns the colour and the opacity."""
    up = np.maximum(dirs[..., 2], 1e-4)
    far = (3200 - eye[2]) / up
    x, y = eye[0] + dirs[..., 0] * far, eye[1] + dirs[..., 1] * far
    step = lambda v, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))
    lines = sum(noise(x / 5200 * 2 ** k, y / 1500 * 2 ** k, k) / 2 ** k for k in range(4)) * 0.7 + 0.5
    groups = noise(x / 15000, y / 11000, 9) + 0.5
    cover = 0.55 * step(lines, 0.40, 0.80) * step(groups, 0.35, 0.65) * (1 - step(far, 12000, 27000)) * (dirs[..., 2] > 0)
    glow = 1 + 2.5 * np.clip(dirs @ sun, 0, 1) ** 12
    return look["CloudColor"] * glow[..., None], cover[..., None]


# ---------------------------------------------------------------- Picture

AP1_FROM_RGB = np.array([[0.6131324, 0.3395381, 0.0474167], [0.0701934, 0.9163540, 0.0134524], [0.0206155, 0.1095698, 0.8698148]])
RGB_FROM_AP1 = np.linalg.inv(AP1_FROM_RGB)
AP0_FROM_AP1 = np.array([[0.6954522, 0.1406787, 0.1638691], [0.0447946, 0.8596711, 0.0955343], [-0.0055259, 0.0040252, 1.0015007]])
AP1_FROM_AP0 = np.linalg.inv(AP0_FROM_AP1)
LUMA = np.array([0.2722287, 0.6740818, 0.0536895])
BLUE = np.array([[0.9404373, -0.0183069, 0.0778696], [0.0083787, 0.8286600, 0.1629613], [0.0005471, -0.0008834, 1.0003362]])


def film(c):
    """Unreal's filmic curve with the standard values. Input and output are AP1."""
    slope, toe, shoulder, white = 0.88, 0.55, 0.26, 0.04
    a = c @ AP0_FROM_AP1.T
    high, low = a.max(-1), a.min(-1)
    sat = (np.maximum(high, 1e-10) - np.maximum(low, 1e-10)) / np.maximum(high, 1e-2)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    chroma = np.sqrt(np.maximum(b * (b - g) + g * (g - r) + r * (r - b), 0))
    luma = (r + g + b + 1.75 * chroma) / 3
    x = (sat - 0.4) / 0.2
    s = (1 + np.sign(x) * (1 - np.maximum(0, 1 - np.abs(x / 2)) ** 2)) / 2
    gain = 0.05 * s
    a = a * (1 + np.where(luma <= 2 / 3 * 0.08, gain, np.where(luma >= 0.16, 0, gain * (0.08 / np.maximum(luma, 1e-6) - 0.5))))[..., None]
    hue = np.degrees(np.arctan2(np.sqrt(3) * (a[..., 1] - a[..., 2]), 2 * a[..., 0] - a[..., 1] - a[..., 2]))
    t = np.clip(1 - np.abs(2 * hue / 135), 0, 1)
    weight = (t * t * (3 - 2 * t)) ** 2
    a[..., 0] += weight * sat * (0.03 - a[..., 0]) * (1 - 0.82)
    w = np.maximum(a @ AP1_FROM_AP0.T, 0)
    y = (w @ LUMA)[..., None]
    w = y + (w - y) * 0.96
    toe_scale, shoulder_scale = 1 - toe, 1 + white - shoulder
    bt = 0.18 / toe_scale - 1
    toe_match = np.log10(0.18) - 0.5 * np.log((1 + bt) / (1 - bt)) * toe_scale / slope
    straight_match = (1 - toe) / slope - toe_match
    shoulder_match = shoulder / slope - straight_match
    e = np.log10(np.maximum(w, 1e-10))
    line = slope * (e + straight_match)
    low = 2 * toe_scale / (1 + np.exp(-2 * slope / toe_scale * (e - toe_match)))
    top = 1 + white - 2 * shoulder_scale / (1 + np.exp(2 * slope / shoulder_scale * (e - shoulder_match)))
    low, top = np.where(e < toe_match, low, line), np.where(e > shoulder_match, top, line)
    t = np.clip((e - toe_match) / (shoulder_match - toe_match), 0, 1)
    if shoulder_match < toe_match:
        t = 1 - t
    t = t * t * (3 - 2 * t)
    out = low + (top - low) * t
    y = (out @ LUMA)[..., None]
    return np.maximum(y + (out - y) * 0.93, 0)


def blur(image, sigma):
    h, w = image.shape[:2]
    fy, fx = np.fft.fftfreq(2 * h)[:, None], np.fft.rfftfreq(2 * w)[None]
    keep = np.exp(-2 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))[..., None]
    padded = np.pad(image, ((0, h), (0, w), (0, 0)), "symmetric")
    return np.fft.irfft2(np.fft.rfft2(padded, axes=(0, 1)) * keep, (2 * h, 2 * w), axes=(0, 1))[:h, :w]


def develop(light, look):
    """Scene light to screen colours, 0 to 1. Row 0 is the top."""
    h, w = light.shape[:2]
    light = np.minimum(light * 2.0 ** look["Exposure"], 500.0)
    bloom = sum(tint * blur(light, size / 100 * w) for size, tint in ((0.3, 0.3465), (1, 0.138), (2, 0.1176), (10, 0.066), (30, 0.066), (64, 0.061)))
    light = light + bloom * look["Bloom"] / 6
    x, y = np.meshgrid(np.linspace(-1, 1, w), np.linspace(-1, 1, h))
    light = light * ((1 / (1 + (x * x + y * y) * look["Vignette"] ** 2)) ** 2)[..., None]
    c = light @ AP1_FROM_RGB.T
    y = (c @ LUMA)[..., None]
    c = np.maximum(y + (c - y) * look["Saturation"], 0)
    c = (c / 0.18) ** look["Contrast"] * 0.18
    blue = AP1_FROM_AP0 @ BLUE @ AP0_FROM_AP1
    fixed = c + (c @ blue.T - c) * 0.6
    c = film(fixed)
    c = np.maximum(c + (c @ np.linalg.inv(blue).T - c) * 0.6, 0)
    c = np.clip(c @ RGB_FROM_AP1.T, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


if __name__ == "__main__":
    grey = np.array([0.02, 0.09, 0.18, 0.4, 0.6, 0.8, 1, 1.5, 2, 4])[:, None, None] * np.ones(3)
    flat = dict(Exposure=0, Bloom=0, Vignette=0, Saturation=1, Contrast=1)
    print("Scene grey to screen (0 to 255):", [(round(float(g[0, 0]), 2), int(round(float(d[0, 0]) * 255))) for g, d in zip(grey, develop(grey, flat))])
