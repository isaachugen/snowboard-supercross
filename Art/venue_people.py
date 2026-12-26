"""Eight spectators for Art/make_venue.py. Original designs.

Each person is a solid shape made of distance functions: clothes, hands, head with a face, hat and a thing in the hand.
The shape becomes a fine mesh, then a mesh with about 2400 triangles. The fine shape gives the colour picture and the
normal picture, so folds, seams, knitting and the face stay visible. People look to -X, Y is left, units are metres.
"""
import hashlib
import math
import os

import bpy
import numpy as np
from PIL import Image

V = lambda *p: np.array(p, np.float32)
SIZE = 1024
VERSION = hashlib.sha1(open(os.path.abspath(__file__), "rb").read()).hexdigest()[:12]  # A change here makes all people again.
NEAR, MIDDLE, SMALL = 2400, 560, 230  # Triangles: close to the course, farther away, and on the stand.


# ---------------------------------------------------------------- Distance functions

def smooth(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def cut(a, b, k=0.004):
    """a without b."""
    return -smooth(-a, b, k)


def both(a, b, k=0.004):
    return -smooth(-a, -b, k)


def along(p, a, b):
    way = b - a
    return np.clip((p - a) @ way / max(float(way @ way), 1e-9), 0, 1)


def cone(p, a, b, ra, rb=None):
    t = along(p, a, b)
    return np.linalg.norm(p - (a + t[:, None] * (b - a)), axis=1) - (ra + ((ra if rb is None else rb) - ra) * t)


def ball(p, c, r):
    """An ellipsoid, or a sphere if r is one number."""
    if np.isscalar(r):
        return np.linalg.norm(p - c, axis=1) - r
    r = np.asarray(r, np.float32)
    k0, k1 = np.linalg.norm((p - c) / r, axis=1), np.linalg.norm((p - c) / (r * r), axis=1)
    return np.where(k0 < 1e-4, -r.min(), k0 * (k0 - 1) / np.maximum(k1, 1e-6))


def block(p, c, half, frame=None, edge=0.004):
    q = p - c
    if frame is not None:
        q = q @ frame.T
    q = np.abs(q) - (np.asarray(half, np.float32) - edge)
    return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0) - edge


def lathe(p, table):
    """A body with an oval section. table = (z, half depth, half width, x of the middle)."""
    t = np.array(table, np.float32)
    z = np.clip(p[:, 2], t[0, 0], t[-1, 0])
    a, b, x = (np.interp(z, t[:, 0], t[:, k]).astype(np.float32) for k in (1, 2, 3))
    k = np.linalg.norm(np.stack([(p[:, 0] - x) / a, p[:, 1] / b], 1), axis=1)
    side = (k - 1) * np.minimum(a, b) * 0.95
    return np.maximum(side, np.maximum(t[0, 0] - p[:, 2], p[:, 2] - t[-1, 0]))


def waves(p, seed, size):
    """Smooth noise from -1 to 1."""
    r = np.random.RandomState(seed)
    out = np.zeros(len(p), np.float32)
    q = p / size
    for k in range(5):
        way = r.normal(size=3)
        way = (way / np.linalg.norm(way) * (1 + 0.45 * k)).astype(np.float32)
        q = q + 0.35 * np.sin(q[:, [1, 2, 0]] * 1.3 + r.uniform(0, 6))
        out += np.sin(q @ way * 2.2 + r.uniform(0, 6)) / (1 + 0.5 * k)
    return out / 2.6


# ---------------------------------------------------------------- One person

SKIN = {"fair": (226, 172, 146), "warm": (206, 148, 112), "olive": (176, 130, 100), "brown": (122, 76, 52), "dark": (82, 52, 38)}
HEAD = V(-0.015, 0, 1.635)


class Person:
    def __init__(self, seed, jacket, trousers, hat, gloves, skin="fair", hair=(70, 48, 34), arms=None, style="shell", woman=False, beard=0, long_hair=False,
                 hood="down", scarf=None, glasses=None, mouth="smile", hat_kind="beanie", pom=False, pockets=(), thing=None, second=None, turn=0.0, tilt=0.0, wide=1.0, lean=0.0, boots=(46, 40, 36)):
        self.__dict__.update({k: v for k, v in locals().items() if k != "self"})
        self.skin = SKIN[skin]
        self.arms = arms or {}
        self.w = (0.92 if woman else 1.0) * wide
        self.shoulders = {s: V(0.005, s * 0.166 * self.w, 1.392) for s in (-1, 1)}
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        ct, st = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
        self.face_frame = (np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]]) .astype(np.float32).T @ np.array([[ct, 0, st], [0, 1, 0], [-st, 0, ct]]).astype(np.float32)).T
        self.parts = [("trousers", self.d_trousers), ("boots", self.d_boots), ("jacket", self.d_jacket), ("gloves", self.d_gloves), ("skin", self.d_skin), ("hair", self.d_hair), ("hat", self.d_hat)]
        if scarf:
            self.parts.append(("scarf", self.d_scarf))
        if glasses:
            self.parts.append(("glasses", self.d_glasses))
        if thing:
            self.parts.append(("thing", self.d_thing))

    def head(self, p):
        """Points in the frame of the head: x to the back, y left, z up."""
        return (p - HEAD) @ self.face_frame.T

    # ---- Clothes

    def d_trousers(self, p, fine):
        d = ball(p, V(0.01, 0, 0.90), (0.125, 0.165 * self.w, 0.13))
        for s in (-1, 1):
            hip, knee, foot = self.leg(s)
            leg = smooth(cone(p, hip, knee, 0.092 * self.w, 0.070), cone(p, knee, foot, 0.068, 0.076), 0.03)
            d = smooth(d, leg, 0.035)
        z = p[:, 2]
        near = np.exp(-((z - 0.47) / 0.10) ** 2) + 1.3 * np.exp(-((z - 0.17) / 0.07) ** 2) + 0.25
        fold = np.sin(z * 95 + 3.0 * np.sin(p[:, 1] * 22 + self.seed) + 4.5 * p[:, 0] * 9)
        d = d + (0.0034 if fine else 0.0020) * near * fold + 0.003 * waves(p, self.seed + 3, 0.11)
        d = d + 0.6 * np.clip(z - (0.73 if self.style == "parka" else 0.83), 0, 0.05)  # Thinner below the jacket.
        return np.maximum(d, 0.085 - z)

    def leg(self, s):
        step = 0.05 * ((self.seed * 7 + (s > 0) * 5) % 5 - 2) / 2
        return V(0.01, s * 0.082 * self.w, 0.88), V(-0.022 + step * 0.6, s * 0.105, 0.48), V(0.02 + step, s * 0.118, 0.13)

    def d_boots(self, p, fine):
        d = None
        for s in (-1, 1):
            foot = self.leg(s)[2]
            x, y = foot[0], foot[1]
            shape = smooth(cone(p, V(x + 0.03, y, 0.055), V(x - 0.135, y + s * 0.03, 0.050), 0.052, 0.050), cone(p, V(x + 0.01, y, 0.07), V(x + 0.01, y, 0.16), 0.058, 0.060), 0.03)
            shape = np.maximum(shape, 0.0 - p[:, 2])
            sole = both(cone(p, V(x + 0.035, y, 0.012), V(x - 0.14, y + s * 0.03, 0.012), 0.060, 0.057), p[:, 2] - 0.026)
            shape = np.minimum(shape, np.maximum(sole, -p[:, 2]))
            d = shape if d is None else np.minimum(d, shape)
        return d

    def d_jacket(self, p, fine):
        rough = 1.0 if fine else 0.55  # The small folds are mostly in the picture.
        w, puff = self.w, self.style == "down"
        g = 0.012 if puff else 0.0
        chest = 0.012 if self.woman else 0.0
        hem = 0.70 if self.style == "parka" else 0.80
        body = lathe(p, ((hem, 0.137 + g, 0.186 * w + g, 0.012), (0.90, 0.137 + g, 0.182 * w + g, 0.012), (1.04, 0.122 + g, (0.150 if self.woman else 0.166) * w + g, 0.008),
                         (1.20, 0.128 + g + chest, 0.176 * w + g, 0.004 - chest), (1.33, 0.118 + g, 0.178 * w + g, 0.008), (1.42, 0.092 + g, 0.130 * w + g, 0.012), (1.475, 0.070 + g, 0.092 + g, 0.014), (1.50, 0.060, 0.070, 0.012)))
        body = smooth(body, cone(p, V(0.012, 0, 1.43), V(-0.004, 0, 1.535), 0.074, 0.070), 0.02)  # The collar.
        body = cut(body, ball(p, V(-0.012, 0, 1.565), 0.058), 0.006)
        if hem < 0.75:
            body = smooth(body, lathe(p, ((0.70, 0.148, 0.195 * w, 0.012), (0.80, 0.142, 0.188 * w, 0.012))), 0.02)
        d, z = body, p[:, 2]
        turn, seams = np.arctan2(p[:, 1], -p[:, 0] + 0.01), z / 0.078
        sleeve = np.full(len(p), 1e3, np.float32)
        for s in (-1, 1):
            shoulder, (elbow, wrist) = self.shoulders[s], self.arms[s]
            upper = cone(p, shoulder, elbow, 0.063 + g * 0.8, 0.054 + g)
            lower = cone(p, elbow, wrist, 0.055 + g, 0.045 + g * 0.8)
            t1, t2 = along(p, shoulder, elbow), along(p, elbow, wrist)
            long1, long2 = np.linalg.norm(elbow - shoulder), np.linalg.norm(wrist - elbow)
            length = np.where(upper < lower, t1 * long1, long1 + t2 * long2)
            arm = smooth(upper, lower, 0.025)
            crease = np.exp(-((length - long1) / 0.07) ** 2) + 0.5 * np.exp(-((length - long1 - long2 + 0.05) / 0.05) ** 2) + 0.22
            if not puff:
                arm = arm + 0.0050 * rough * crease * np.sin(length * 120 + 2.5 * np.sin(p[:, 0] * 25 + p[:, 1] * 19 + s))
            # The end of the sleeve is a cuff that stands on the glove.
            end = (p - wrist) @ ((wrist - elbow) / long2)
            arm = np.maximum(arm, end - 0.004)
            arm = np.minimum(arm, both(cone(p, wrist - (wrist - elbow) / long2 * 0.03, wrist, 0.050 + g * 0.8), np.maximum(end - 0.006, -end - 0.03), 0.003))
            seams = np.where(arm < np.minimum(body, sleeve), length / 0.078, seams)
            sleeve = np.minimum(sleeve, arm)
            d = smooth(d, arm, 0.055)
        if puff:
            d = d - 0.011 * np.sqrt(np.abs(np.sin(seams * math.pi))) + 0.007 + 0.003 * waves(p, self.seed, 0.035)
        else:
            waist = np.exp(-((z - 1.02) / 0.07) ** 2) + np.exp(-((z - 0.86) / 0.05) ** 2) * 0.4
            d = d + rough * (0.0045 * waist * np.sin(z * 110 + 3 * np.sin(turn * 3 + self.seed)) + 0.0055 * waves(p, self.seed, 0.10)) * np.clip(sleeve / 0.03, 0, 1)
        if self.hood == "down":  # The hood lies on the back.
            fold = smooth(ball(p, V(0.088, 0, 1.455), (0.055, 0.105, 0.062)), cone(p, V(0.055, 0.075, 1.49), V(-0.030, 0.085, 1.475), 0.030, 0.018), 0.03)
            fold = smooth(fold, cone(p, V(0.055, -0.075, 1.49), V(-0.030, -0.085, 1.475), 0.030, 0.018), 0.03)
            d = smooth(d, fold + 0.004 * np.sin(z * 90 + p[:, 1] * 30), 0.012)
        elif self.hood == "up":
            q = self.head(p)
            shell = smooth(ball(q, V(0.036, 0, 0.048), (0.136, 0.120, 0.146)), ball(q, V(0.045, 0, -0.095), (0.095, 0.105, 0.085)), 0.05)
            shell = cut(shell, ball(q, V(-0.035, 0, -0.005), (0.118, 0.084, 0.118)), 0.012)
            shell = np.maximum(shell, -q[:, 0] - 0.078 + 0.22 * np.abs(q[:, 2] - 0.02))
            d = smooth(d, shell + 0.0035 * np.sin(q[:, 0] * 95 + 2 * np.sin(q[:, 2] * 20)), 0.02)
        if fine:  # The zip and pockets.
            front = p[:, 0] < 0
            flat = np.where(front, np.abs(p[:, 1]), 1)
            d = d + 0.0030 * np.exp(-((flat - 0.010) / 0.0028) ** 2) * (sleeve > 0.012)
            pocket = np.abs(np.abs(p[:, 1]) - 0.105 - 0.18 * (z - 0.95)) + 10 * np.maximum(np.abs(z - 0.95) - 0.07, 0)
            d = d + 0.0030 * np.exp(-(pocket / 0.0035) ** 2) * front * (sleeve > 0.012)
        return d

    def d_scarf(self, p, fine):
        q = p - V(0.0, 0, 1.488)
        ring = np.linalg.norm(q[:, :2] * V(0.92, 1.0), axis=1) - 0.078
        d = np.linalg.norm(np.stack([ring, (q[:, 2] - 0.20 * q[:, 0]) * 0.62], 1), axis=1) - 0.030
        d = smooth(d, cone(p, V(-0.095, 0.035, 1.47), V(-0.155, 0.060, 1.20), 0.032, 0.036) , 0.02)
        d = np.maximum(d, -(p[:, 0] + 0.30))
        return d + 0.0045 * np.sin(q[:, 2] * 130 + 3 * np.sin(np.arctan2(p[:, 1], p[:, 0]) * 3)) + (0.0012 * np.sin(p[:, 2] * 700) if fine else 0)

    def hand_frame(self, s):
        elbow, wrist = self.arms[s]
        way = (wrist - elbow) / np.linalg.norm(wrist - elbow)
        side = np.cross(way, V(-1, 0, 0.35)) * s
        side = side / max(np.linalg.norm(side), 1e-4)  # To the thumb.
        return wrist, way.astype(np.float32), side.astype(np.float32), np.cross(way, side).astype(np.float32)

    def d_gloves(self, p, fine):
        d = np.full(len(p), 1e3, np.float32)
        for s in (-1, 1):
            if s in self.pockets:
                continue
            wrist, way, side, flat = self.hand_frame(s)
            grip = (self.thing and s == 1) or self.second == "fist"
            at = lambda a, b, c: wrist + way * a + side * b + flat * c
            q = np.stack([(p - wrist) @ way, (p - wrist) @ side, (p - wrist) @ flat], 1)
            hand = smooth(cone(p, at(-0.03, 0, 0), at(0.02, 0, 0), 0.034, 0.036), ball(q, V(0.052, 0, 0), (0.048, 0.043, 0.024)), 0.018)
            for k in range(4):
                b = 0.033 - 0.022 * k
                long = (0.050, 0.060, 0.056, 0.042)[k]
                if grip:
                    finger = smooth(cone(p, at(0.080, b, 0.004), at(0.100, b, 0.026), 0.0125), cone(p, at(0.100, b, 0.026), at(0.070, b, 0.046), 0.0125, 0.011), 0.006)
                else:
                    finger = smooth(cone(p, at(0.080, b, 0), at(0.080 + long * 0.55, b * 1.15, 0.006), 0.0128), cone(p, at(0.080 + long * 0.55, b * 1.15, 0.006), at(0.080 + long, b * 1.18, 0.018), 0.0125, 0.0105), 0.006)
                hand = smooth(hand, finger, 0.008)
            thumb = smooth(cone(p, at(0.025, 0.030, 0.006), at(0.058, 0.060, 0.016), 0.016, 0.0145), cone(p, at(0.058, 0.060, 0.016), at(0.088, 0.055 if grip else 0.066, 0.034 if grip else 0.020), 0.0145, 0.012), 0.008)
            d = np.minimum(d, smooth(hand, thumb, 0.014))
        return d

    # ---- Head

    def d_skin(self, p, fine):
        q = self.head(p)
        x = q * V(1, 1, 1)
        x[:, 1] = np.abs(x[:, 1])
        slim = 0.94 if self.woman else 1.0
        d = ball(x, V(0.012, 0, 0.045), (0.098, 0.077, 0.098))
        d = smooth(d, ball(x, V(-0.020, 0, -0.040), (0.066, 0.058 * slim, 0.070)), 0.045)
        d = smooth(d, ball(x, V(-0.066, 0, -0.092), 0.019 if self.woman else 0.024), 0.030)
        d = smooth(d, ball(x, V(-0.052, 0.038, -0.018), 0.027), 0.028)
        d = smooth(d, cone(x, V(-0.081, 0.012, 0.030), V(-0.066, 0.050, 0.030), 0.010 if self.woman else 0.013), 0.018)
        d = cut(d, ball(x, V(-0.100, 0.033, 0.010), (0.020, 0.019, 0.013)), 0.014)
        d = smooth(d, ball(x, V(-0.0705, 0.032, 0.010), 0.0142), 0.003)  # Eyes.
        d = smooth(d, cone(x, V(-0.082, 0, 0.022), V(-0.106, 0, -0.024), 0.0075, 0.0115), 0.010)
        d = smooth(d, ball(x, V(-0.093, 0.0105, -0.027), 0.0078), 0.007)
        d = smooth(d, ball(x, V(0.012, 0.080, 0.000), (0.018, 0.009, 0.030)), 0.006)
        open_mouth = 0.013 if self.mouth == "open" else 0.0
        bend = (0.35 if self.mouth != "calm" else 0.05) * np.minimum(x[:, 1], 0.03) * x[:, 1] * 30
        lips = x.copy()
        lips[:, 2] = lips[:, 2] - bend * 0.35
        d = smooth(d, ball(lips, V(-0.084, 0, -0.050 + open_mouth * 0.2), (0.010, 0.025, 0.0055)), 0.005)
        d = smooth(d, ball(lips, V(-0.083, 0, -0.061 - open_mouth * 1.2), (0.010, 0.021, 0.0062)), 0.005)
        if open_mouth:
            d = cut(d, ball(lips, V(-0.094, 0, -0.0555 - open_mouth * 0.5), (0.020, 0.023, 0.0016 + open_mouth * 0.62)), 0.003)
        return smooth(d, cone(p, V(0.012, 0, 1.44), HEAD + V(0.018, 0, -0.05), 0.056, 0.053), 0.025)

    def cap(self, q, more):
        """The skull with a layer on it."""
        return ball(q, V(0.014, 0, 0.045), (0.098 + more, 0.077 + more, 0.098 + more))

    def d_hair(self, p, fine):
        q = self.head(p)
        line = q[:, 2] - 0.052 + 0.95 * np.clip(q[:, 0] + 0.060, 0, 0.10)  # The edge goes down behind the ear.
        d = np.maximum(self.cap(q, 0.0085), -line)
        lock = 0.0025 * np.sin(np.arctan2(q[:, 1], q[:, 0]) * 34 + 14 * q[:, 2] + 2 * np.sin(q[:, 2] * 40))
        if self.long_hair:
            for s in (-1, 1):
                fall = smooth(cone(p, HEAD + V(0.035, s * 0.070, 0.02), HEAD + V(0.020, s * 0.086, -0.13), 0.030, 0.034), cone(p, HEAD + V(0.020, s * 0.086, -0.13), HEAD + V(-0.010, s * 0.100, -0.185), 0.034, 0.024), 0.03)
                d = smooth(d, fall, 0.02)
            d = smooth(d, ball(p, HEAD + V(0.062, 0, -0.06), (0.052, 0.085, 0.13)), 0.03)
        d = d + lock * np.where(q[:, 2] > 0.02, 0.4, 1.3 if self.long_hair else 1.0)
        if self.beard:
            x = q.copy()
            x[:, 1] = np.abs(x[:, 1])
            thick = 0.006 + 0.007 * self.beard
            jaw = smooth(ball(x, V(-0.020, 0, -0.040), (0.066 + thick, 0.058 + thick, 0.070 + thick)), ball(x, V(-0.066, 0, -0.092), 0.024 + thick), 0.03)
            top = q[:, 2] + 0.040 - 0.65 * np.clip(q[:, 0] + 0.055, 0, 0.09)
            jaw = np.maximum(np.maximum(jaw, top), q[:, 0] - 0.030)
            jaw = cut(jaw, ball(x, V(-0.10, 0, -0.056), (0.034, 0.024, 0.0095 + (0.007 if self.mouth == "open" else 0))), 0.004)
            tash = smooth(cone(x, V(-0.0935, 0.002, -0.0385), V(-0.080, 0.030, -0.050), 0.0062, 0.004), jaw, 0.006)
            d = np.minimum(d, tash + 0.0016 * np.sin(q[:, 1] * 420 + 40 * q[:, 2]) * np.sin(q[:, 2] * 160 + 30 * q[:, 1]))
        return d

    def d_hat(self, p, fine):
        q = self.head(p)
        turn = np.arctan2(q[:, 1], q[:, 0] - 0.014)
        rim = q[:, 2] - 0.046 + 0.24 * (q[:, 0] - 0.014)
        rib = np.sin(turn * 40)
        if self.hood == "up":  # The hood presses the hat flat.
            return both(self.cap(q, 0.014), -rim, 0.006) + (0.0013 * rib if fine else 0)
        if self.hat_kind == "band":
            band = np.maximum(self.cap(q, 0.0165), np.abs(rim - 0.026) - 0.032)
            hair = np.maximum(self.cap(q, 0.0100), 0.03 - rim)
            return np.minimum(band, hair + 0.0015 * np.sin(turn * 30)) + (0.0009 * rib if fine else 0)
        if self.hat_kind == "helmet":
            shell = np.maximum(ball(q, V(0.016, 0, 0.050), (0.124, 0.104, 0.122)), -(q[:, 2] - 0.048 + 0.85 * np.clip(q[:, 0] + 0.045, 0, 0.11)))
            vents = np.abs(np.abs(q[:, 1]) - 0.035) + 6 * np.maximum(np.abs(q[:, 0] - 0.02) - 0.055, 0)
            return shell + 0.010 * np.exp(-(vents / 0.007) ** 2) * (q[:, 2] > 0.1)
        # A soft hat: a loose top with folds, and a turned edge.
        top = ball(q, V(0.026, 0, 0.066), (0.108, 0.090, 0.108))
        top = np.maximum(top, -rim) + 0.0042 * np.sin(turn * 7 + 9 * np.sin(q[:, 2] * 26 + self.seed)) * np.clip((rim - 0.05) / 0.04, 0, 1)
        edge = both(self.cap(q, 0.0195), np.abs(rim - 0.020) - 0.028, 0.012)
        d = smooth(top, edge, 0.005) + (0.0013 * rib if fine else 0)
        if self.hat_kind == "trapper":
            for s in (-1, 1):
                d = smooth(d, ball(q, V(0.010, s * 0.088, -0.022), (0.042, 0.017, 0.066)), 0.02)
            d = d + 0.0030 * waves(q, 9, 0.010) * (rim < 0.05)
        if self.pom:
            d = np.minimum(d, ball(q, V(0.045, 0, 0.192), 0.033) + 0.004 * waves(q, 5, 0.010))
        return d

    def d_glasses(self, p, fine):
        q = self.head(p)
        x = q.copy()
        x[:, 1] = np.abs(x[:, 1])
        if self.glasses == "goggles":
            lens = both(ball(x, V(-0.030, 0, 0.012), (0.082, 0.074, 0.060)), ball(x, V(-0.075, 0, 0.012), (0.060, 0.066, 0.035)), 0.012)
            lens = cut(lens, ball(x, V(-0.095, 0, -0.030), (0.040, 0.017, 0.026)), 0.006)
            strap = np.maximum(self.cap(q, 0.0225), np.abs(q[:, 2] - 0.024 - 0.1 * q[:, 0]) - 0.017)
            return np.minimum(lens, np.maximum(strap, -q[:, 0] - 0.05))
        if self.glasses == "up":  # Goggles on the hat.
            rim = q[:, 2] - 0.046 + 0.24 * (q[:, 0] - 0.014)
            lens = both(ball(x, V(-0.045, 0, 0.098), (0.080, 0.078, 0.060)), np.abs(rim - 0.030) - 0.029, 0.012)
            lens = np.maximum(lens, q[:, 0] + 0.045)
            return np.minimum(lens, np.maximum(self.cap(q, 0.0245), np.abs(rim - 0.028) - 0.015))
        lens = both(ball(x, V(-0.078, 0.034, 0.010), (0.024, 0.029, 0.021)), -x[:, 0] - 0.0965, 0.003)
        lens = np.minimum(lens, cone(x, V(-0.092, 0, 0.016), V(-0.090, 0.012, 0.016), 0.0035))
        return np.minimum(lens, cone(x, V(-0.080, 0.062, 0.014), V(0.000, 0.081, 0.012), 0.0035))

    def thing_frame(self):
        wrist, way, side, flat = self.hand_frame(1)
        return wrist + way * 0.085 + flat * 0.020, way, side, flat

    def d_thing(self, p, fine):
        c, way, side, flat = self.thing_frame()
        up = V(0, 0, 1)
        if self.thing == "phone":  # In front of the face.
            c = c + V(-0.012, 0, 0.055)
            return block(p, c, (0.0045, 0.078, 0.038), None, 0.004)
        if self.thing == "bell":
            top = c + V(-0.045, 0, 0.0)
            t = np.clip((top[2] - p[:, 2]) / 0.13, 0, 1)
            q = p - top
            r = np.maximum(np.abs(q[:, 0]) / 0.72, np.abs(q[:, 1])) * 0.55 + np.hypot(q[:, 0] / 0.72, q[:, 1]) * 0.45
            bell = both((r - (0.026 + 0.032 * t)) * 0.75, np.abs(q[:, 2] + 0.080) - 0.055, 0.006)
            return np.minimum(np.minimum(bell, cone(p, top + V(0, 0, -0.03), top + V(0, 0, 0.035), 0.012)), ball(p, top + V(0, 0, -0.128), 0.012))
        if self.thing == "flag":
            low, high = c - up * 0.10, c + V(0.02, 0.05, 0.52)
            stick = cone(p, low, high, 0.0065)
            q = p - (high - up * 0.115)
            wave = 0.018 * np.sin((q[:, 1]) * 17) * np.clip(q[:, 1] / 0.1, 0, 1)
            cloth = block(np.stack([q[:, 0] - wave, q[:, 1] - 0.165, q[:, 2] - 0.10 * q[:, 1]], 1), V(0, 0, 0), (0.0045, 0.165, 0.105), None, 0.004) * 0.8
            return np.minimum(stick, cloth)
        mug = both(np.linalg.norm((p - c)[:, :2], axis=1) - (0.036 + 0.10 * (p[:, 2] - c[2])), np.abs(p[:, 2] - c[2] - 0.012) - 0.058, 0.004)
        return mug

    # ---- All parts together

    def evaluate(self, p, fine=False):
        best, which = np.full(len(p), 1e3, np.float32), np.zeros(len(p), np.int8)
        for k, (_, function) in enumerate(self.parts):
            d = function(p, fine).astype(np.float32)
            if self.parts[k][0] in ("hair", "skin") and self.hat_kind == "beanie":
                pass
            closer = d < best
            which[closer] = k
            best = np.minimum(best, d)
        return best, which

    def paint(self, p, which, n):
        """The colour of each point, 0 to 255."""
        r = np.random.RandomState(self.seed)
        color = np.zeros((len(p), 3), np.float32)
        names = [name for name, _ in self.parts]
        grain = 1 + 0.035 * waves(p, 77, 0.006)[:, None] + 0.05 * waves(p, 78, 0.12)[:, None]
        z = p[:, 2]
        q = self.head(p)
        y = np.abs(q[:, 1])
        for k, name in enumerate(names):
            on = which == k
            if not on.any():
                continue
            c = np.zeros((on.sum(), 3), np.float32)
            pz, py, px, qq, yy = z[on], p[on, 1], p[on, 0], q[on], y[on]
            if name == "jacket":
                main, second = np.array(self.jacket[0], float), np.array(self.jacket[1], float)
                c[:] = main
                if self.style == "shell":  # A second colour on the shoulders.
                    c[pz + 0.10 * np.abs(py) > 1.315] = second
                elif self.style == "down":
                    c[np.abs(pz - 0.82) < 0.022] = main * 0.6
                else:
                    c[(np.abs(pz - 0.715) < 0.014)] = main * 0.6
                arm = np.minimum(*[np.linalg.norm(p[on] - self.arms[s][1], axis=1) for s in (-1, 1)])
                c[arm < 0.062] = c[arm < 0.062] * 0.62
                front = (px < 0) & (np.abs(py) < 0.0075) & (pz < 1.53) & (arm > 0.1)
                c[front] = second * 0.55 if self.style != "shell" else np.array((40, 42, 46))
                badge = (px < 0) & (((py - 0.092) / 0.030) ** 2 + ((pz - 1.27) / 0.009) ** 2 < 1)
                c[badge] = main * 0.45 + 95
                if self.hood == "up":  # Fur on the edge of the hood.
                    edge = (np.abs(qq[:, 0] + 0.078 - 0.22 * np.abs(qq[:, 2] - 0.02)) < 0.018) & (pz > 1.52)
                    c[edge] = (168, 148, 122)
            elif name == "trousers":
                c[:] = self.trousers
                c[pz < 0.20] = c[pz < 0.20] * 0.82
            elif name == "boots":
                c[:] = self.boots
                c[pz < 0.028] = (26, 25, 25)
                c[(np.abs(py - np.sign(py) * 0.118) < 0.022) & (px < -0.03) & (np.sin(px * 260) > 0.3)] = (150, 138, 118)
            elif name == "gloves":
                c[:] = self.gloves
            elif name == "scarf":
                c[:] = self.scarf[0]
                c[np.sin(pz * 95 + 2 * px) > 0.55] = self.scarf[1]
            elif name == "hair":
                c[:] = self.hair
                c *= (0.86 + 0.22 * np.sin(np.arctan2(qq[:, 1], qq[:, 0]) * 60 + 25 * qq[:, 2]))[:, None]
            elif name == "hat":
                c[:] = self.hat[0]
                rim = qq[:, 2] - 0.046 + 0.24 * (qq[:, 0] - 0.014)
                if self.hat_kind == "beanie":
                    c[(rim > 0.075) & (rim < 0.092)] = self.hat[1]
                    c[qq[:, 2] > 0.168] = self.hat[1]
                elif self.hat_kind == "band":
                    c[rim > 0.057] = self.hair
                    c[np.abs(rim - 0.026) < 0.006] = self.hat[1]
                elif self.hat_kind == "trapper":
                    c[(rim < 0.047) | (qq[:, 2] < 0.045)] = self.hat[1]
                elif self.hat_kind == "helmet":
                    c[np.abs(qq[:, 1]) < 0.012] = self.hat[1]
            elif name == "glasses":
                c[:] = (30, 31, 34)
                shine = np.clip((qq[:, 2] + 0.02) / 0.06, 0, 1)[:, None]
                if self.glasses == "sun":
                    lens = qq[:, 0] < -0.084
                    c[lens] = (np.array((24, 26, 32)) * (1 - shine) + np.array((66, 74, 90)) * shine)[lens]
                else:
                    middle = 0.012 if self.glasses == "goggles" else 0.092
                    lens = (np.abs(qq[:, 2] - middle) < 0.023) & (yy < 0.056) & (qq[:, 0] < -0.06)
                    shine = np.clip((qq[:, 2] - middle + 0.023) / 0.046, 0, 1)[:, None]
                    c[lens] = (np.array((150, 74, 34)) * (1 - shine) + np.array((70, 96, 124)) * shine)[lens]
            elif name == "thing":
                if self.thing == "phone":
                    c[:] = (32, 33, 36)
                    c[n[on][:, 0] > 0.7] = (120, 150, 186)
                    middle = self.thing_frame()[0]
                    c[(n[on][:, 0] < -0.7) & (np.hypot(py - middle[1] - 0.058, pz - middle[2] - 0.075) < 0.010)] = (90, 96, 104)
                elif self.thing == "bell":
                    c[:] = (176, 128, 52)
                    c[pz > self.thing_frame()[0][2] - 0.045] = (92, 58, 36)
                elif self.thing == "flag":
                    c[:] = (214, 92, 26)
                    middle = self.thing_frame()[0]
                    v = (pz - middle[2] - 0.405 - 0.10 * (py - middle[1] - 0.05)) / 0.105
                    u = (py - middle[1] - 0.05) / 0.33
                    c[((u * 3.3 + 0.9 * np.abs(v)) % 1.0 > 0.52) & (u > 0.10) & (u < 0.93) & (np.abs(v) < 0.8)] = (232, 226, 214)
                    c[u < 0.03] = (120, 108, 92)
                else:
                    c[:] = (196, 190, 178)
                    c[np.abs(pz - self.thing_frame()[0][2] - 0.045) < 0.010] = (54, 60, 68)
            else:
                skin = np.array(self.skin, float)
                c[:] = skin
                blend = lambda mask, tone, power=1.0: np.copyto(c, c + (np.array(tone, float) - c) * (np.clip(mask, 0, 1) * power)[:, None])
                soft = lambda d, w: np.clip(0.5 - d / w, 0, 1)
                front = qq[:, 0] < -0.03
                red = np.array((min(255, skin[0] * 1.03), skin[1] * 0.74, skin[2] * 0.74))
                blend(np.exp(-(((yy - 0.042) / 0.018) ** 2 + ((qq[:, 2] + 0.020) / 0.016) ** 2)) * front, red, 0.75)
                blend(np.exp(-((yy / 0.012) ** 2 + ((qq[:, 2] + 0.024) / 0.012) ** 2)) * front, red, 0.70)
                blend(np.exp(-(((yy - 0.032) / 0.020) ** 2 + ((qq[:, 2] - 0.012) / 0.013) ** 2)) * front, skin * 0.70, 0.55)
                if not self.woman and not self.beard:
                    blend(soft(qq[:, 2] + 0.045 - 0.4 * np.clip(qq[:, 0] + 0.05, 0, 1), 0.02) * (qq[:, 2] > -0.13), skin * 0.80, 0.35)
                # Eyes: white, iris, pupil, and a dark line at the top.
                ex, ez = yy - 0.032, qq[:, 2] - 0.0095
                opening = np.sqrt((ex / 0.0125) ** 2 + (ez / (0.0046 if self.mouth != "open" else 0.0042)) ** 2) - 1
                blend(soft(opening, 0.12) * front, (222, 214, 206))
                iris = np.hypot(qq[:, 1] - np.sign(qq[:, 1]) * 0.032, ez)
                blend(soft(iris - 0.0054, 0.0012) * (opening < 0) * front, (74, 60, 44) if sum(self.skin) < 500 else (72, 92, 100))
                blend(soft(iris - 0.0022, 0.0010) * (opening < 0) * front, (16, 14, 14))
                blend(soft(np.abs(opening) - 0.10, 0.18) * (ez > -0.001) * front, (38, 26, 22), 0.95)
                blend(soft(np.abs(opening) - 0.05, 0.18) * (ez <= -0.001) * front, skin * 0.55, 0.6)
                brow = np.hypot((yy - 0.034) / 0.0185, (qq[:, 2] - 0.0305 - 0.10 * (0.034 - yy) * -1.0 + 6.0 * (yy - 0.036) ** 2) / (0.0030 if self.woman else 0.0042)) - 1
                blend(soft(brow, 0.5) * front, np.array(self.hair) * 0.75, 0.88)
                blend(soft(np.hypot(yy - 0.0055, qq[:, 2] + 0.0335) - 0.0022, 0.002) * front, skin * 0.5, 0.6)
                gape = 0.013 if self.mouth == "open" else 0.0
                bend = (0.35 if self.mouth != "calm" else 0.05) * np.minimum(yy, 0.03) * yy * 30 * 0.35
                lz = qq[:, 2] - bend
                lip = np.sqrt((yy / 0.027) ** 2 + ((lz + 0.0555 + gape * 0.45) / (0.0105 + gape * 0.9)) ** 2) - 1
                blend(soft(lip, 0.22) * front, (skin * V(0.86, 0.60, 0.60)) if not self.woman else (skin * V(0.86, 0.58, 0.58)), 0.75)
                gap = np.sqrt((yy / 0.0235) ** 2 + ((lz + 0.0555 + gape * 0.5) / (0.0020 + gape * 0.62)) ** 2) - 1
                blend(soft(gap, 0.2) * front, (96, 40, 38) if gape else skin * 0.58)
                if gape:
                    blend(soft(gap, 0.2) * (lz > -0.0555) * front, (226, 218, 206))
            color[on] = c
        return color * grain

    # ---- Movement

    def weight(self, p):
        """How far a point moves: 0 at the feet, about 0.4 at the head, up to 1 at raised hands."""
        w = 0.42 * np.clip(p[:, 2] / 1.6, 0, 1) ** 1.5
        for s in (-1, 1):
            elbow, wrist = self.arms[s]
            lift = np.clip((wrist[2] - 1.35) / 0.5, 0, 1)
            near = np.clip(1 - np.maximum(np.minimum(cone(p, elbow, wrist, 0.06), np.linalg.norm(p - wrist, axis=1) - (0.7 if self.thing == "flag" and s == 1 else 0.17)), 0) / 0.06, 0, 1)
            w = w + 0.58 * lift * near * np.clip((p[:, 2] - 1.45) / 0.45, 0, 1)
        return np.clip(w, 0, 1)


def reach(s, elbow, wrist):
    """Arms are given for the left side (+Y) and mirrored for the right side."""
    return s, (V(elbow[0], s * elbow[1], elbow[2]), V(wrist[0], s * wrist[1], wrist[2]))


def arms(left, right):
    return dict((reach(1, *left), reach(-1, *right)))


UP, UP2 = ((-0.05, 0.335, 1.605), (-0.09, 0.285, 1.850)), ((-0.09, 0.350, 1.560), (-0.17, 0.330, 1.800))
DOWN, POCKET = ((0.035, 0.255, 1.150), (-0.035, 0.262, 0.915)), ((0.080, 0.290, 1.160), (-0.070, 0.165, 0.985))
CLAP, HOLD = ((-0.055, 0.235, 1.165), (-0.260, 0.062, 1.265)), ((-0.050, 0.225, 1.155), (-0.225, 0.085, 1.210))
PHONE, HIP = ((-0.150, 0.240, 1.290), (-0.310, 0.075, 1.470)), ((0.090, 0.345, 1.200), (-0.010, 0.200, 1.030))
BELL, WAVE = ((-0.120, 0.300, 1.310), (-0.250, 0.300, 1.530)), ((-0.050, 0.350, 1.500), (-0.100, 0.380, 1.755))

PEOPLE = {
    "person_a": lambda: Person(1, ((58, 66, 58), (86, 92, 78)), (44, 45, 50), ((96, 34, 34), (196, 186, 168)), (34, 33, 34), "fair", (92, 58, 36), arms(UP, POCKET), beard=1.0, mouth="open", wide=1.05, pockets=(-1,), turn=6, tilt=6),
    "person_b": lambda: Person(2, ((176, 58, 40), (176, 58, 40)), (38, 42, 54), ((222, 214, 200), (150, 60, 48)), (60, 58, 60), "warm", (62, 40, 28), arms(UP2, UP), style="down", woman=True, long_hair=True, pom=True, mouth="open", scarf=None, turn=-8, tilt=8),
    "person_c": lambda: Person(3, ((62, 78, 98), (42, 50, 64)), (78, 72, 62), ((46, 48, 54), (120, 120, 118)), (40, 38, 38), "olive", (30, 26, 24), arms(PHONE, PHONE), thing="phone", glasses="up", mouth="smile"),
    "person_d": lambda: Person(4, ((128, 98, 52), (96, 74, 42)), (52, 50, 46), ((82, 60, 42), (176, 156, 128)), (74, 50, 34), "fair", (168, 164, 158), arms(BELL, DOWN), style="parka", hat_kind="trapper", beard=0.6, thing="bell", wide=1.10, turn=-10),
    "person_e": lambda: Person(5, ((48, 50, 56), (48, 50, 56)), (92, 84, 72), ((44, 62, 74), (190, 184, 170)), (52, 46, 42), "dark", (24, 20, 18), arms(POCKET, POCKET), style="down", glasses="sun", mouth="calm", turn=14, pockets=(-1, 1)),
    "person_f": lambda: Person(6, ((92, 50, 58), (92, 50, 58)), (44, 46, 52), ((170, 160, 146), (92, 50, 58)), (150, 140, 126), "fair", (150, 104, 60), arms(HOLD, HOLD), style="parka", woman=True, hood="up", thing="mug", long_hair=False, mouth="smile", turn=-12),
    "person_g": lambda: Person(7, ((40, 96, 136), (214, 206, 190)), (56, 54, 56), ((40, 44, 52), (206, 110, 40)), (44, 42, 44), "brown", (28, 22, 20), arms(WAVE, HIP), thing="flag", hat_kind="helmet", glasses="goggles", mouth="open", wide=0.94, turn=5, tilt=5),
    "person_h": lambda: Person(8, ((116, 122, 118), (70, 84, 82)), (62, 44, 44), ((62, 88, 92), (208, 200, 184)), (110, 48, 44), "warm", (44, 30, 24), arms(CLAP, CLAP), woman=True, long_hair=True, hat_kind="band", scarf=((150, 70, 48), (204, 192, 172)), mouth="smile", turn=10),
}


# ---------------------------------------------------------------- From the shape to a mesh

LOW, STEP = V(-0.52, -0.62, -0.012), 0.0065


def fine_mesh(person, step=STEP, grow=0.0):
    """Surface nets. Blocks far from the surface are left out. grow makes the shape thicker and closes small holes."""
    shape = (np.array([0.92, 1.30, 2.44]) / step / 16).astype(int) + 1
    count = shape * 16
    field = np.full(count + 1, 1.0, np.float32)
    middles = np.stack(np.meshgrid(*[np.arange(n) * 16 + 8 for n in shape], indexing="ij"), -1).reshape(-1, 3)
    d, _ = person.evaluate(((LOW - grow) + middles * step).astype(np.float32))
    offsets = np.stack(np.meshgrid(*[np.arange(17)] * 3, indexing="ij"), -1).reshape(-1, 3)
    for group in np.array_split(middles[d < step * 8 * 1.8 + 0.03 + grow], 40):
        if not len(group):
            continue
        at = (group[:, None] - 8 + offsets[None]).reshape(-1, 3)
        field[at[:, 0], at[:, 1], at[:, 2]] = person.evaluate(((LOW - grow) + at * step).astype(np.float32))[0] - grow
    inside = field < 0
    corner = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    part = lambda a, o: a[o[0]:a.shape[0] - 1 + o[0], o[1]:a.shape[1] - 1 + o[1], o[2]:a.shape[2] - 1 + o[2]]
    total = sum(part(inside, o).astype(np.int8) for o in corner)
    active = (total > 0) & (total < 8)
    cells = np.argwhere(active)
    number = np.full(active.shape, -1, np.int32)
    number[active] = np.arange(len(cells))
    point, hits = np.zeros((len(cells), 3)), np.zeros(len(cells))
    for a in corner:
        for axis in range(3):
            if a[axis]:
                continue
            b = tuple(1 if k == axis else a[k] for k in range(3))
            va, vb = (field[tuple((cells + o).T)] for o in (a, b))
            on = (va < 0) != (vb < 0)
            t = va[on] / (va[on] - vb[on])
            point[on] += np.array(a) + t[:, None] * (np.array(b) - np.array(a))
            hits[on] += 1
    points = (LOW - grow) + (cells + point / hits[:, None]) * step
    faces = []
    for axis in range(3):
        u, v = [k for k in range(3) if k != axis]
        one = np.eye(3, dtype=int)
        a = np.argwhere(np.diff(inside.astype(np.int8), axis=axis) != 0)
        a = a[(a[:, u] > 0) & (a[:, v] > 0) & (a[:, u] < number.shape[u]) & (a[:, v] < number.shape[v])]
        quad = np.stack([number[tuple((a - o).T)] for o in (0 * one[0], one[u], one[u] + one[v], one[v])], 1)
        flip = inside[tuple(a.T)] == (axis != 1)
        quad[~flip] = quad[~flip][:, ::-1]
        faces.append(quad)
    return only_outside(points, np.concatenate(faces))


def only_outside(points, faces):
    """Leaves out closed holes inside the body and very small pieces. Nobody sees them, and they need many triangles."""
    label = np.arange(len(points))
    a, b = np.concatenate([faces[:, 0], faces[:, 1], faces[:, 2]]), np.concatenate([faces[:, 1], faces[:, 2], faces[:, 3]])
    while True:  # Points that are connected get the same number.
        low = np.minimum(label[a], label[b])
        new = label.copy()
        np.minimum.at(new, a, low)
        np.minimum.at(new, b, low)
        np.minimum.at(new, label[a], low)
        np.minimum.at(new, label[b], low)
        new = new[new]
        if (new == label).all():
            break
        label = new
    q = points[faces]
    volume = np.zeros(len(points))
    for i, j in ((1, 2), (2, 3)):
        np.add.at(volume, label[faces[:, 0]], (q[:, 0] * np.cross(q[:, i], q[:, j])).sum(1) / 6)
    good = volume[label] * np.sign(volume[np.abs(volume).argmax()]) > 2e-6
    number = np.cumsum(good) - 1
    return points[good], number[faces[good[faces[:, 0]]]]


def new_object(points, faces):
    mesh = bpy.data.meshes.new("person")
    mesh.from_pydata([tuple(p) for p in points], [], [tuple(int(i) for i in f) for f in faces])
    mesh.validate()
    mesh.update()
    thing = bpy.data.objects.new("person", mesh)
    bpy.context.scene.collection.objects.link(thing)
    for other in bpy.context.view_layer.objects:
        other.select_set(other == thing)
    bpy.context.view_layer.objects.active = thing
    return thing


def reduce(thing, wanted, important=None):
    mesh = thing.data
    now = sum(len(p.vertices) - 2 for p in mesh.polygons)
    if now <= wanted:
        return
    change = thing.modifiers.new("Fewer", "DECIMATE")
    change.ratio = wanted / now
    change.use_collapse_triangulate = True
    if important is not None:
        group = thing.vertex_groups.new(name="Keep")
        for level in np.unique(np.round(important, 1)):
            group.add([int(i) for i in np.where(np.round(important, 1) == level)[0]], float(level), "REPLACE")
        change.vertex_group = "Keep"
        change.invert_vertex_group = True
        change.vertex_group_factor = 1.0
    bpy.ops.object.modifier_apply(modifier=change.name)


def read_object(thing):
    mesh = thing.data
    mesh.calc_loop_triangles()
    points = np.array([v.co[:] for v in mesh.vertices], np.float32)
    normals = np.array([v.normal[:] for v in mesh.vertices], np.float32)
    faces = np.array([t.vertices[:] for t in mesh.loop_triangles])
    uvs = None
    if mesh.uv_layers:
        layer = mesh.uv_layers.active.data
        uvs = np.array([[layer[k].uv[:] for k in t.loops] for t in mesh.loop_triangles], np.float32)
    return points, normals, faces, uvs


def make(name, folder):
    """Returns three meshes (close, far, and for the stand) and writes <name>_color.jpg and <name>_normal.jpg."""
    person = PEOPLE[name]()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    points, faces = fine_mesh(person)
    thing = new_object(points, faces)
    reduce(thing, 30000)
    base = thing.data.copy()
    # Fingers and locks of hair have many small holes. They stop the reduction, so the far meshes start from a thicker shape.
    thing = new_object(*fine_mesh(person, 0.013, 0.011))
    thick = thing.data
    parts = {}
    # Each mesh has its own place in the picture, as (x, y, width, height).
    for key, wanted, place in (("near", NEAR, (0, 0.25, 1, 0.75)), ("middle", MIDDLE, (0, 0, 0.6, 0.25)), ("small", SMALL, (0.6, 0, 0.4, 0.25))):
        thing.data = (base if key == "near" else thick).copy()
        thing.vertex_groups.clear()
        points = np.array([v.co[:] for v in thing.data.vertices], np.float32)
        reduce(thing, wanted, importance(person, points) * {"near": 1.0, "middle": 0.2, "small": 0.12}[key])
        if key != "near":  # Back to the real surface.
            p, n, _, _ = read_object(thing)
            for _ in range(3):
                p = p - n * np.clip(person.evaluate(p.astype(np.float32))[0], -0.004, 0.006)[:, None]
            thing.data.vertices.foreach_set("co", p.ravel())
            thing.data.update()
        unwrap(thing.data, 2.0 if key == "near" else 1.5)
        p, n, f, uv = read_object(thing)
        parts[key] = p, n, f, uv * 0.992 * V(place[2], place[3]) + V(place[0], place[1]) + 0.004 * V(place[2], place[3])
    first = np.cumsum([0] + [len(p) for p, _, _, _ in parts.values()])
    bake(person, (np.concatenate([p for p, _, _, _ in parts.values()]), np.concatenate([n for _, n, _, _ in parts.values()]),
                  np.concatenate([f + k for (_, _, f, _), k in zip(parts.values(), first)]), np.concatenate([uv for _, _, _, uv in parts.values()])), os.path.join(folder, name))
    data = {}
    for key, (p, _, f, uv) in parts.items():
        data[key + "_points"], data[key + "_faces"], data[key + "_uvs"], data[key + "_weight"] = p, f, uv, person.weight(p)
    data["version"] = VERSION
    np.savez(os.path.join(folder, name + ".npz"), **data)
    return data


def importance(person, q):
    """Where the mesh keeps more triangles: the face, the head, the hands and the shoulders."""
    near = lambda places, size: np.minimum(*[np.linalg.norm(q - place, axis=1) for place in places]) < size
    hands, shoulders = [person.arms[s][1] for s in (-1, 1)], [person.shoulders[s] for s in (-1, 1)]
    face, head = np.linalg.norm(q - HEAD - V(-0.08, 0, -0.02), axis=1) < 0.085, np.linalg.norm(q - HEAD, axis=1) < 0.20
    return np.clip(np.maximum(np.maximum(0.45 * head, 0.88 * face), 0.42 * near(hands, 0.15)) + 0.30 * near(shoulders, 0.13), 0, 1)


def unwrap(mesh, face_size):
    """The flat picture places. The head gets a larger part."""
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(62), island_margin=0.004, area_weight=0.3)
    bpy.ops.object.mode_set(mode="OBJECT")
    layer = mesh.uv_layers.active.data
    head = np.linalg.norm(np.array([v.co[:] for v in mesh.vertices]) - HEAD - V(-0.04, 0, 0), axis=1) < 0.13
    for loops in find_islands(mesh):
        if np.mean([head[mesh.loops[k].vertex_index] for k in loops]) > 0.6:
            for k in loops:
                layer[k].uv = layer[k].uv * face_size
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(margin=0.005, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")


def find_islands(mesh):
    """Groups of loops that are together in the picture."""
    layer = mesh.uv_layers.active.data
    parent = list(range(len(mesh.polygons)))

    def root(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    seen = {}
    for face in mesh.polygons:
        for k in face.loop_indices:
            key = (mesh.loops[k].vertex_index, round(layer[k].uv[0], 5), round(layer[k].uv[1], 5))
            if key in seen:
                parent[root(face.index)] = root(seen[key])
            else:
                seen[key] = face.index
    groups = {}
    for face in mesh.polygons:
        groups.setdefault(root(face.index), []).extend(face.loop_indices)
    return list(groups.values())


def bake(person, near, path):
    points, normals, faces, uvs = near
    place, normal = np.zeros((SIZE, SIZE, 3), np.float32), np.zeros((SIZE, SIZE, 3), np.float32)
    tangent, full = np.zeros((SIZE, SIZE, 4), np.float32), np.zeros((SIZE, SIZE), bool)
    for f, uv in zip(faces, uvs):
        q = np.stack([uv[:, 0] * SIZE - 0.5, (1 - uv[:, 1]) * SIZE - 0.5], 1)
        x0, y0 = np.maximum(np.floor(q.min(0) - 1).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(q.max(0) + 2).astype(int), SIZE)
        e1, e2 = q[1] - q[0], q[2] - q[0]
        area = e1[0] * e2[1] - e1[1] * e2[0]
        if abs(area) < 1e-6 or x1 <= x0 or y1 <= y0:
            continue
        yy, xx = np.mgrid[y0:y1, x0:x1]
        dx, dy = xx - q[0, 0], yy - q[0, 1]
        b, c = (dx * e2[1] - dy * e2[0]) / area, (e1[0] * dy - e1[1] * dx) / area
        edge = 1.0 / max(math.sqrt(abs(area)), 1.0)
        on = (b > -edge) & (c > -edge) & (b + c < 1 + edge)
        inner = (b >= 0) & (c >= 0) & (b + c <= 1)
        on &= inner | ~full[y0:y1, x0:x1]
        w = np.stack([1 - b - c, b, c], -1)[on]
        p = points[f]
        place[y0:y1, x0:x1][on] = w @ p
        normal[y0:y1, x0:x1][on] = w @ normals[f]
        d1, d2, u1, u2 = p[1] - p[0], p[2] - p[0], uv[1] - uv[0], uv[2] - uv[0]
        det = u1[0] * u2[1] - u1[1] * u2[0]
        t = (d1 * u2[1] - d2 * u1[1]) / (det if abs(det) > 1e-12 else 1e-12)
        tangent[y0:y1, x0:x1][on] = (*(t / max(np.linalg.norm(t), 1e-9)), 1.0 if det > 0 else -1.0)
        full[y0:y1, x0:x1] |= on
    p, n, t = place[full], normal[full], tangent[full]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
    out_n, out_c = np.zeros_like(p), np.zeros_like(p)
    corners = np.array([(1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)], np.float32)
    for s in range(0, len(p), 60000):
        q, m = p[s:s + 60000].copy(), n[s:s + 60000]
        for _ in range(4):  # Move to the fine surface along the normal of the simple mesh.
            q -= m * np.clip(person.evaluate(q)[0], -0.012, 0.012)[:, None]
        def slope(h):
            g = sum(c * person.evaluate(q + c * h, True)[0][:, None] for c in corners)
            return g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9)
        g = slope(0.0012)
        g = np.where((g * m).sum(1, keepdims=True) < 0.05, m, g)  # The other side of a thin part.
        _, which = person.evaluate(q - g * 0.0004)
        dark = np.ones(len(q), np.float32)
        for h, power in ((0.012, 0.22), (0.035, 0.30), (0.09, 0.30)):
            dark -= power * np.clip(1 - person.evaluate(q + g * h)[0] / h, 0, 1)
        out_n[s:s + 60000] = g
        skin = which == [k for k, (part, _) in enumerate(person.parts) if part == "skin"][0]
        dark = np.where(skin, 0.62 + 0.38 * dark, dark)  # Light goes through skin.
        out_c[s:s + 60000] = np.clip(person.paint(q, which, g) * np.clip(dark, 0.25, 1)[:, None], 0, 255)
    side = t[:, :3] - n * (t[:, :3] * n).sum(1, keepdims=True)
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-6)
    up = np.cross(n, side) * t[:, 3:]
    local = np.stack([(out_n * side).sum(1), (out_n * up).sum(1), np.maximum((out_n * n).sum(1), 0.15)], 1)
    local /= np.linalg.norm(local, axis=1, keepdims=True)
    color, bump = np.zeros((SIZE, SIZE, 3), np.float32), np.zeros((SIZE, SIZE, 3), np.float32)
    color[full], bump[full] = out_c, local * 127.5 + 127.5
    for image, rest, quality, ending in ((color, out_c.mean(0), 82, "_color.jpg"), (bump, (127.5, 127.5, 255), 82, "_normal.jpg")):
        spread(image, full.copy(), rest)
        Image.fromarray(np.clip(image + 0.5, 0, 255).astype(np.uint8)).save(path + ending, quality=quality, subsampling=0)


def spread(image, full, rest):
    """Fills the empty places near the islands, so that small mip levels have no dark lines."""
    for _ in range(12):
        total, count = np.zeros_like(image), np.zeros(full.shape, np.float32)
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(full, step, axis)
            total += np.roll(image, step, axis) * near[..., None]
            count += near
        new = ~full & (count > 0)
        image[new] = total[new] / count[new][:, None]
        full |= new
    image[~full] = rest


def load(name, folder):
    path = os.path.join(folder, name + ".npz")
    if not os.path.exists(path) or str(np.load(path)["version"]) != VERSION:
        os.makedirs(folder, exist_ok=True)
        make(name, folder)
    return dict(np.load(path))
