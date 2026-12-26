"""Erosion, rock layers and snow on a grid of heights. Used by mountains.py. Needs numpy, scipy and numba.

All grids are [x][y] with square cells. Units: metres.
"""
import numpy as np
from numba import njit, prange
from scipy.ndimage import gaussian_filter, map_coordinates, zoom

DX = np.array([-1, 1, 0, 0, -1, -1, 1, 1])
DY = np.array([0, 0, -1, 1, -1, 1, -1, 1])
AWAY = np.array([1, 1, 1, 1, 2**0.5, 2**0.5, 2**0.5, 2**0.5])


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def blur(z, size):
    """Gaussian blur. `size` in cells. A wide blur works on a smaller copy."""
    step = int(max(1, 2 ** np.floor(np.log2(max(size / 4, 1)))))
    if step == 1:
        return gaussian_filter(z, size, mode="nearest")
    n, m = (s // step for s in z.shape)
    small = z[:n * step, :m * step].reshape(n, step, m, step).mean((1, 3))
    return grow(gaussian_filter(small, size / step, mode="nearest"), step)


def grow(z, step):
    """Finer grid. Cell centres stay in place."""
    return zoom(z, step, order=1 if step > 2 else 3, mode="nearest", grid_mode=True)


# ---------------------------------------------------------------- Noise

@njit(cache=True)
def _hash(i, j, seed):
    h = np.uint32(i) * np.uint32(73856093) ^ np.uint32(j) * np.uint32(19349663) ^ np.uint32(seed) * np.uint32(83492791)
    h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
    h = (h ^ (h >> np.uint32(16))) * np.uint32(2246822519)
    return h ^ (h >> np.uint32(15))


@njit(cache=True)
def _noise(x, y, seed):
    """Gradient noise, about -0.7 to 0.7."""
    i, j = int(np.floor(x)), int(np.floor(y))
    u, v = x - i, y - j
    su, sv = u * u * u * (u * (u * 6 - 15) + 10), v * v * v * (v * (v * 6 - 15) + 10)
    total = 0.0
    for a in range(2):
        for b in range(2):
            turn = (_hash(i + a, j + b, seed) & np.uint32(0xffff)) * (2 * np.pi / 65536)
            weight = (su if a else 1 - su) * (sv if b else 1 - sv)
            total += weight * (np.cos(turn) * (u - a) + np.sin(turn) * (v - b))
    return total


@njit(parallel=True, cache=True)
def noise(n, m, cell, size_x, size_y, octaves, seed, ridged):
    """Hills of several sizes. `ridged`: sharp crests, 0 to 1."""
    out = np.empty((n, m), np.float32)
    for i in prange(n):
        for j in range(m):
            total, tall, weight = 0.0, 1.0, 0.0
            for k in range(octaves):
                v = _noise(i * cell / size_x * 2**k + 17.3 * k, j * cell / size_y * 2**k + 9.1 * k, seed + k)
                total += tall * (1 - min(1.0, 2.2 * abs(v)) if ridged else 1.6 * v)
                weight += tall
                tall *= 0.5
            out[i, j] = total / weight
    return out


def bend(z, cell, size, far, seed, free):
    """Moves the shape to the side by up to about `far` metres. Without this, crests and streams follow the lines of the grid."""
    n, m = z.shape
    i, j = np.meshgrid(np.arange(n, dtype=np.float32), np.arange(m, dtype=np.float32), indexing="ij")
    i += far / cell * noise(n, m, cell, size, size, 3, seed, False) * 1.4 * free
    j += far / cell * noise(n, m, cell, size, size, 3, seed + 9, False) * 1.4 * free
    return map_coordinates(z, [i, j], order=1, mode="nearest", output=np.float32)


# ---------------------------------------------------------------- Water

@njit(cache=True)
def _push(keys, cells, count, key, cell):
    k = count
    while k > 0:
        up = (k - 1) >> 1
        if keys[up] <= key:
            break
        keys[k], cells[k] = keys[up], cells[up]
        k = up
    keys[k], cells[k] = key, cell


@njit(cache=True)
def _pop(keys, cells, count):
    """Takes the lowest one away. `count`: the number before the call."""
    top = cells[0]
    key, cell = keys[count - 1], cells[count - 1]
    count -= 1
    k = 0
    while True:
        low = 2 * k + 1
        if low >= count:
            break
        if low + 1 < count and keys[low + 1] < keys[low]:
            low += 1
        if keys[low] >= key:
            break
        keys[k], cells[k] = keys[low], cells[low]
        k = low
    keys[k], cells[k] = key, cell
    return top


@njit(cache=True)
def rivers(z, fixed, cell, seed):
    """Fills the holes, so that all water leaves the map or goes to a `fixed` place.
    Returns the cells from low to high, the next cell of the water (or itself), and the area that drains through each cell."""
    n, m = z.shape
    keys, cells = np.empty(n * m, np.float32), np.empty(n * m, np.int32)
    order, down = np.empty(n * m, np.int32), np.empty(n * m, np.int32)
    done = np.zeros((n, m), np.uint8)
    count = 0
    for i in range(n):
        for j in range(m):
            if fixed[i, j] or i == 0 or j == 0 or i == n - 1 or j == m - 1:
                _push(keys, cells, count, z[i, j], i * m + j)
                count += 1
                done[i, j] = 1
    total = 0
    while count:
        at = _pop(keys, cells, count)
        count -= 1
        order[total] = at
        total += 1
        i, j = at // m, at % m
        for k in range(8):
            a, b = i + DX[k], j + DY[k]
            if 0 <= a < n and 0 <= b < m and not done[a, b]:
                done[a, b] = 1
                if z[a, b] <= z[i, j]:
                    z[a, b] = z[i, j] + 0.002 * cell * AWAY[k]
                _push(keys, cells, count, z[a, b], a * m + b)
                count += 1
    area = np.full(n * m, np.float32(cell * cell))
    for i in range(n):
        for j in range(m):
            at, best = i * m + j, 0.0
            down[at] = at
            if fixed[i, j] or i == 0 or j == 0 or i == n - 1 or j == m - 1:
                continue
            for k in range(8):
                a, b = i + DX[k], j + DY[k]
                # A little chance, so that the streams do not follow the 8 directions of the grid.
                fall = (z[i, j] - z[a, b]) / AWAY[k] * (0.7 + 0.6 * (_hash(at, k, seed) & np.uint32(1023)) / 1023.0)
                if fall > best:
                    best, down[at] = fall, a * m + b
    for k in range(total - 1, -1, -1):
        at = order[k]
        if down[at] != at:
            area[down[at]] += area[at]
    return order, down, area


@njit(cache=True)
def carve(z, order, down, area, cell, strength, lift, limit):
    """Stream power: streams cut in by strength * area^0.45 * slope, from the bottom to the top (exact for one large step).
    No slope stays steeper than `limit` (rise for each metre): what is steeper falls down and the streams take it away."""
    n, m = z.shape
    flat, up, most = z.ravel(), lift.ravel(), limit.ravel()
    for k in range(len(order)):
        at = order[k]
        to = down[at]
        if to == at:
            continue
        i, j = at // m, at % m
        away = cell * (2**0.5 if (at - to) % m != 0 and abs(at // m - to // m) == 1 else 1.0)
        cut = strength * area[at]**0.45 / away
        high = flat[at] + up[at]
        if high > flat[to]:
            high = (high + cut * flat[to]) / (1 + cut)
        for q in range(8):
            a, b = i + DX[q], j + DY[q]
            if 0 <= a < n and 0 <= b < m:
                high = min(high, max(flat[a * m + b] + most[at] * cell * AWAY[q], flat[to]))
        flat[at] = high


def slope_of(z, cell):
    a, b = np.gradient(z, cell)
    return a, b


# ---------------------------------------------------------------- Rock

LAYERS = 1600.0  # The layers repeat after this height.


def bent_height(x, y, z):
    """The same rock layers as in the class Walls of Scripts/make_materials.py, with the same tilt."""
    wave = lambda v: np.sin(2 * np.pi * v)
    first = wave(x / 520 + 0.3 * wave(y / 370))
    second = wave(y / 290)
    jump = wave(np.floor(x / 90 + y / 140 + 0.2 * wave(z / 200)) * 0.37)
    return z + 0.13 * x + 0.24 * y + 17 * first + 10 * second + 14 * jump


class Layers:
    """Hard and soft rock, one on the other. Hard rock makes cliffs, soft rock makes ledges."""

    def __init__(self, seed, thin, thick, hard=0.45):
        random = np.random.default_rng(seed)
        self.step = 1.0
        kind = np.zeros(int(LAYERS / self.step))
        at, now = 0, True
        while at < len(kind):
            tall = random.uniform(thin, thick) * (2 * hard if now else 2 * (1 - hard))
            kind[at:at + int(tall)] = now * random.uniform(0.6, 1.0)
            at, now = at + max(1, int(tall)), not now
        self.hard = gaussian_filter(kind, 2.5, mode="wrap")
        gain = 0.45 + 2.1 * self.hard
        gain /= gain.mean()
        self.move = np.cumsum(gain - 1) * self.step
        self.move -= self.move.mean()

    def read(self, table, q):
        at = np.mod(q / self.step, len(table)).astype(np.float32)
        low = np.minimum(at.astype(np.int32), len(table) - 1)
        part = at - low
        return (table[low] * (1 - part) + table[(low + 1) % len(table)] * part).astype(np.float32)


# ---------------------------------------------------------------- Snow

@njit(cache=True)
def slide(rock, fall, order, hold, cell):
    """The snow that a place cannot hold slides to lower places, from the summits down. Snow stops on soft slopes."""
    n, m = rock.shape
    lies = np.zeros((n, m), np.float32)
    come = fall.copy()
    for k in range(len(order) - 1, -1, -1):
        at = order[k]
        i, j = at // m, at % m
        have = come[i, j]
        keep = min(have, hold[i, j])
        lies[i, j] = keep
        have -= keep
        if have <= 0 or i == 0 or j == 0 or i == n - 1 or j == m - 1:
            continue
        total = 0.0
        for q in range(8):
            drop = (rock[i, j] - rock[i + DX[q], j + DY[q]]) / AWAY[q]
            if drop > 0:
                total += drop * drop
        if total <= 0:
            lies[i, j] += have
            continue
        for q in range(8):
            drop = (rock[i, j] - rock[i + DX[q], j + DY[q]]) / AWAY[q]
            if drop > 0:
                come[i + DX[q], j + DY[q]] += have * drop * drop / total
    return lies


def moved(z, dx, dy):
    """The grid as seen from a place (dx, dy) cells away. Straight lines between the cells."""
    i, j = int(np.floor(dx)), int(np.floor(dy))
    u, v = np.float32(dx - i), np.float32(dy - j)
    n, m = z.shape
    a = np.clip(np.arange(n) + i, 0, n - 1)
    b = np.clip(np.arange(m) + j, 0, m - 1)
    a1, b1 = np.minimum(a + 1, n - 1), np.minimum(b + 1, m - 1)
    first, second = z[a], z[a1]
    row = first + (second - first) * u if u else first
    return row[:, b] + (row[:, b1] - row[:, b]) * v if v else row[:, b]


def shelter(z, cell, wind, reach=(20, 45, 90, 160)):
    """Slope to the highest place on the side of the wind. More than 0: calm air, snow falls down. Less than 0: open to the wind."""
    best = np.full(z.shape, -9, np.float32)
    for away in reach:
        np.maximum(best, (moved(z, -wind[0] * away / cell, -wind[1] * away / cell) - z) / away, out=best)
    return best


def sun_part(z, cell, toward, height):
    """1 = the sun reaches this place, 0 = a mountain stands in the way. `height`: degrees."""
    fall = np.tan(np.radians(height))
    top = z.copy()
    away = cell
    top = moved(z, toward[0], toward[1]) - np.float32(fall * cell)
    while away < 9000:
        k = away / cell
        np.maximum(top, moved(top, toward[0] * k, toward[1] * k) - np.float32(fall * away), out=top)
        away *= 2
    return 1 - smooth((top - z + 2) / 14)


def hollow(z, cell):
    """How deep a place lies between its neighbours, 0 to 1: gullies and the foot of cliffs."""
    out = np.zeros(z.shape, np.float32)
    for size, part in ((12, 0.8), (35, 1.0), (110, 0.9)):
        out += part * np.clip((blur(z, size / cell) - z) / size, 0, 1.0)
    return np.clip(out, 0, 1)
