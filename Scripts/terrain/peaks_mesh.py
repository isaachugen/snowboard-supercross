"""Makes the mesh of the far mountains for Mountains.h: triangles that split only where the shape needs it."""
import numpy as np
from numba import njit, prange

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-"


@njit(cache=True, parallel=True)
def seen(z, cell, first, eye, turns, step, count):
    """Which places a player can see from one point. Goes out along many directions and keeps the highest view angle."""
    n, m = z.shape
    out = np.zeros((n, m), np.uint8)
    for t in prange(turns):
        dx, dy = np.cos(2 * np.pi * t / turns), np.sin(2 * np.pi * t / turns)
        top = -9.0
        for k in range(2, count):
            away = k * step
            i, j = int((eye[0] + dx * away - first[0]) / cell), int((eye[1] + dy * away - first[1]) / cell)
            if i < 0 or j < 0 or i >= n or j >= m:
                break
            up = (z[i, j] - eye[2]) / away
            if up >= top - 0.004:
                out[i, j] = 1
            top = max(top, up)
    return out


@njit(cache=True)
def errors(z, scale, least, border):
    """For each point: how much the mesh needs it, in parts of the error that is allowed there. From the smallest triangles
    to the largest, so that a point is never less important than the points that depend on it.
    All points of `border` are in the mesh, and no triangle is larger than `least` cells."""
    n = z.shape[0] - 1
    need = np.zeros(z.shape, np.float32)
    # Points in the middle of a side of a square, then in the middle of a square, for each size of square.
    size = 2
    while size <= n:
        half = size // 2
        for i in range(0, n + 1, half):
            for j in range((half if (i // half) % 2 == 0 else 0), n + 1, size):
                if (i // half) % 2 == 0:
                    a, b = (i, j - half), (i, j + half)
                else:
                    a, b = (i - half, j), (i + half, j)
                worst = abs(z[i, j] - (z[a] + z[b]) / 2) * scale[i, j]
                if size > least or border[i, j]:
                    worst = np.float32(1e9)
                if half > 1:
                    q = half // 2
                    for u in (-q, q):
                        for v in (-q, q):
                            if 0 <= i + u <= n and 0 <= j + v <= n:
                                worst = max(worst, need[i + u, j + v])
                need[i, j] = worst
        for i in range(half, n, size):
            for j in range(half, n, size):
                # The longest side can go in both directions.
                worst = max(abs(z[i, j] - (z[i - half, j - half] + z[i + half, j + half]) / 2),
                            abs(z[i, j] - (z[i - half, j + half] + z[i + half, j - half]) / 2)) * scale[i, j]
                if size > least or border[i, j]:
                    worst = np.float32(1e9)
                for u, v in ((-half, 0), (half, 0), (0, -half), (0, half)):
                    worst = max(worst, need[i + u, j + v])
                need[i, j] = worst
        size *= 2
    return need


@njit(cache=True)
def walk(q, need, limit, inside):
    """Goes through all triangles in the order of Mountains::Read. Returns the split bits, the heights to store
    and the number of triangles outside the hole for the course."""
    n = q.shape[0] - 1
    known = np.zeros(q.shape, np.uint8)
    bits, heights = [], []
    for i in (0, n):
        for j in (0, n):
            known[i, j] = 1
            heights.append(q[i, j])
    count = 0
    stack = [(n, n, 0, 0, 0, n), (0, 0, n, n, n, 0)]  # A, B, C. The last one is the first.
    while stack:
        ai, aj, bi, bj, ci, cj = stack.pop()
        smallest = (ai + bi) % 2 != 0 or (aj + bj) % 2 != 0
        mi, mj = (ai + bi) // 2, (aj + bj) // 2
        split = not smallest and need[mi, mj] > limit
        if not smallest:
            bits.append(1 if split else 0)
        if not split:
            i, j = (ai + bi + ci) // 3, (aj + bj + cj) // 3
            count += not inside[min(i, n - 1), min(j, n - 1)]
            continue
        if not known[mi, mj]:
            known[mi, mj] = 1
            heights.append(q[mi, mj] - (q[ai, aj] + q[bi, bj]) // 2)
        stack.append((bi, bj, ci, cj, mi, mj))
        stack.append((ci, cj, ai, aj, mi, mj))
    return np.array(bits, np.uint8), np.array(heights, np.int64), count


def bit_text(bits):
    bits = np.concatenate([bits, np.zeros(-len(bits) % 6, np.uint8)]).reshape(-1, 6)
    return "".join(LETTERS[v] for v in bits @ [32, 16, 8, 4, 2, 1])


def height_text(values):
    out = []
    for v in np.where(values >= 0, values * 2, -values * 2 - 1).tolist():
        while v >= 32:
            out.append(LETTERS[32 + (v & 31)])
            v >>= 5
        out.append(LETTERS[v])
    return "".join(out)


def lines(text):
    return "\n".join(f'\t\t"{text[i:i + 150]}"' for i in range(0, len(text), 150))
