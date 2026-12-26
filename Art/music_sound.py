"""The instruments, the turntable and the effects of make_music.py. All sound comes from formulas and random numbers.

There are no samples in this file and none in the project. Every function returns float arrays at 48 kHz.
"""
import functools

import numpy as np
from numba import njit
from scipy import signal

SR = 48000
TAU = 2 * np.pi


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def times(seconds):
    return np.arange(max(1, int(round(seconds * SR)))) / SR


def rand(*key):
    """Random numbers that are the same in each run."""
    seed = 2166136261
    for letter in "|".join(str(k) for k in key):
        seed = ((seed ^ ord(letter)) * 16777619) & 0xFFFFFFFF
    return np.random.default_rng(seed)


# Filters ---------------------------------------------------------------------------------------------------------

@njit(cache=True)
def _sweep(x, cutoff, q, sr):
    """A state variable filter with a moving cutoff. Returns low, band and high."""
    low, band, high = np.zeros_like(x), np.zeros_like(x), np.zeros_like(x)
    a = b = 0.0
    for i in range(len(x)):
        g = np.tan(np.pi * min(cutoff[i], 0.45 * sr) / sr)
        k = 1.0 / q
        h = (x[i] - (g + k) * a - b) / (1.0 + g * (g + k))
        m = g * h + a
        a = g * h + m
        v = g * m + b
        b = g * m + v
        low[i], band[i], high[i] = v, m * k, h
    return low, band, high


def sweep(x, cutoff, q=0.707, kind="low"):
    cutoff = np.broadcast_to(np.asarray(cutoff, float), x.shape).copy()
    return dict(zip(("low", "band", "high"), _sweep(np.ascontiguousarray(x), cutoff, q, float(SR))))[kind]


def _sos(kind, f, order):
    return signal.butter(order, f, kind, fs=SR, output="sos")


def lowpass(x, f, order=2):
    return signal.sosfilt(_sos("low", f, order), x, axis=0)


def highpass(x, f, order=2):
    return signal.sosfilt(_sos("high", f, order), x, axis=0)


def bandpass(x, low, high, order=2):
    return signal.sosfilt(_sos("band", (low, high), order), x, axis=0)


def _biquad(b, a):
    return np.concatenate([np.array(b), np.array(a)])[None, :] / a[0]


def bell(x, f, db, q=1.0):
    """One band of an equaliser."""
    a, w = 10 ** (db / 40), TAU * f / SR
    s, c = np.sin(w) / (2 * q), np.cos(w)
    return signal.sosfilt(_biquad((1 + s * a, -2 * c, 1 - s * a), (1 + s / a, -2 * c, 1 - s / a)), x, axis=0)


def shelf(x, f, db, high=True):
    a, w = 10 ** (db / 40), TAU * f / SR
    s, c = np.sin(w) / 2 * np.sqrt(2), np.cos(w)
    r, g = 2 * np.sqrt(a) * s, (1 if high else -1)
    b = (a * ((a + 1) + g * (a - 1) * c + r), -2 * g * a * ((a - 1) + g * (a + 1) * c), a * ((a + 1) + g * (a - 1) * c - r))
    d = ((a + 1) - g * (a - 1) * c + r, 2 * g * ((a - 1) - g * (a + 1) * c), (a + 1) - g * (a - 1) * c - r)
    return signal.sosfilt(_biquad(b, d), x, axis=0)


def drive(x, gain, bias=0.0):
    """Soft saturation at four times the rate, so that the new overtones do not fold back."""
    up = signal.resample_poly(x, 4, 1, axis=0)
    up = np.tanh(gain * up + bias) - np.tanh(bias)
    return signal.resample_poly(up, 1, 4, axis=0)[: len(x)] / np.tanh(gain)


def sampler(x, rate=26040, bits=12):
    """The colour of an old drum sampler: a low rate, coarse steps, and a filter after it."""
    n = int(np.ceil(len(x) * rate / SR))
    at = np.arange(n) * SR / rate
    grid = np.arange(len(x))
    smooth = lowpass(x, 0.46 * rate, 4)
    peak = np.abs(x).max() + 1e-9
    step = 2.0 ** (1 - bits)

    def one(y):
        held = np.round(np.interp(at, grid, y) / peak / step) * step * peak
        return held[np.minimum((grid * rate / SR).astype(int), n - 1)]

    held = one(smooth) if x.ndim == 1 else np.stack([one(smooth[:, c]) for c in range(x.shape[1])], 1)
    return lowpass(held, 12500, 2)


def fade(x, attack=0.0005, release=0.004):
    x = x.copy()
    a, r = min(len(x), int(attack * SR)), min(len(x), int(release * SR))
    shape = (slice(None),) + (None,) * (x.ndim - 1)
    if a:
        x[:a] *= (0.5 - 0.5 * np.cos(np.pi * np.arange(a) / a))[shape]
    if r:
        x[-r:] *= (0.5 + 0.5 * np.cos(np.pi * np.arange(1, r + 1) / r))[shape]
    return x


def peak(x, level=1.0):
    return x * (level / (np.abs(x).max() + 1e-12))


def loud(x, level=0.1):
    """Sets the mean strength of the loudest 50 ms."""
    y = x if x.ndim == 1 else x.mean(1)
    window = min(len(y), 2400)
    power = np.convolve(y * y, np.ones(window) / window, "valid").max() if len(y) >= window else (y * y).mean()
    return x * (level / np.sqrt(power + 1e-15))


# Space ------------------------------------------------------------------------------------------------------------

@functools.lru_cache(None)
def room(seconds, dark, pre=0.004, seed=1):
    """A stereo room: a few first echoes, then noise that loses its high tones first."""
    r = rand("room", seconds, dark, seed)
    t = times(seconds * 1.4)
    out = np.zeros((len(t), 2))
    for low, high, part in ((150, 500, 1.0), (500, 1600, 0.9), (1600, 5000, 0.62), (5000, 12000, 0.35)):
        decay = np.exp(-6.9 * t / (seconds * part * (1.0 if low < 1600 else dark)))
        for c in range(2):
            out[:, c] += bandpass(r.standard_normal(len(t)), low, high) * decay
    out *= (1 - np.exp(-t / 0.006))[:, None]
    for _ in range(9):
        i = int(r.uniform(0.004, 0.03) * SR)
        out[i, r.integers(2)] += r.uniform(-9, 9) * 0.4
    out = np.concatenate([np.zeros((int(pre * SR), 2)), out])
    return out / np.sqrt((out ** 2).sum() / 2)


def convolve(x, ir, wrap):
    """Adds a room. With wrap, the end of the sound goes on at the start: a loop has no seam."""
    x = x if x.ndim == 2 else np.stack([x, x], 1)
    if wrap:
        n = len(x)
        folded = np.zeros((n, 2))
        for i in range(0, len(ir), n):
            part = ir[i:i + n]
            folded[: len(part)] += part
        return np.fft.irfft(np.fft.rfft(x, axis=0) * np.fft.rfft(folded, axis=0), n, axis=0)
    return signal.fftconvolve(x, ir, axes=0)


def echo(x, seconds, feedback, wrap, low=300, high=3500):
    """Tape echo from side to side."""
    ir = np.zeros((int(seconds * SR * 7) + 4800, 2))
    dot = np.zeros(4800)
    dot[0] = 1.0
    for k in range(1, 7):
        dot = bandpass(dot, low, high, 1)
        i = int(k * seconds * SR)
        ir[i:i + 4800, k % 2] += dot * feedback ** (k - 1)
        ir[i:i + 4800, 1 - k % 2] += 0.35 * dot * feedback ** (k - 1)
    return convolve(x, ir, wrap)


@njit(cache=True)
def _gain(level, threshold, ratio, knee, attack, release, sr, start):
    gain = np.empty(len(level))
    a, r = np.exp(-1 / (attack * sr)), np.exp(-1 / (release * sr))
    now = start
    for i in range(len(level)):
        over = 20 * np.log10(level[i] + 1e-9) - threshold
        if over <= -knee / 2:
            want = 0.0
        elif over >= knee / 2:
            want = over * (1 - 1 / ratio)
        else:
            want = (1 - 1 / ratio) * (over + knee / 2) ** 2 / (2 * knee)
        now = want + (now - want) * (a if want > now else r)
        gain[i] = now
    return gain


def compress_gain(key, threshold, ratio=3.0, attack=0.012, release=0.16, knee=8.0, wrap=False):
    """The gain curve of a bus compressor. The key is the sound that it listens to."""
    level = np.abs(key).max(1) if key.ndim == 2 else np.abs(key)
    start = 0.0
    if wrap:
        start = _gain(level, threshold, ratio, knee, attack, release, SR, 0.0)[-1]
    return 10 ** (-_gain(level, threshold, ratio, knee, attack, release, SR, start) / 20)


def limit_gain(x, ceiling=0.8, wrap=False):
    """The gain curve of a limiter that looks 3 ms ahead. It never lets a sample above the ceiling."""
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    level = np.abs(signal.resample_poly(x, 4, 1, axis=0)).reshape(len(x), -1).max(1)
    need = np.minimum(1.0, ceiling / (level + 1e-9))
    mode, w = ("wrap" if wrap else "nearest"), 289
    held = minimum_filter1d(need, w, mode=mode)
    slow = held.copy()
    # A slower return keeps the tone clean.
    back = np.exp(-1 / (0.06 * SR))
    slow = _hold(np.concatenate([held, held]) if wrap else held, back)[-len(held):]
    return np.minimum(uniform_filter1d(uniform_filter1d(slow, w // 2, mode=mode), w // 2, mode=mode), 1.0)


@njit(cache=True)
def _hold(want, back):
    out = np.empty(len(want))
    now = 1.0
    for i in range(len(want)):
        now = min(want[i], 1 - (1 - now) * back)
        out[i] = now
    return out


# Drums ------------------------------------------------------------------------------------------------------------

def modes(t, f, ratios, decays, gains, r, bend=0.0):
    """The sum of the ways in which a skin or a plate moves."""
    out = np.zeros(len(t))
    for ratio, decay, gain in zip(ratios, decays, gains):
        track = f * ratio * (1 + bend * np.exp(-t / 0.018))
        out += gain * np.exp(-t / decay) * np.sin(TAU * np.cumsum(track) / SR + r.uniform(0, 0.6))
    return out


def kick(low=50, punch=1.0, length=0.32, click=1.0, seed=0):
    r, t = rand("kick", seed), times(length + 0.12)
    track = low * (1 + 2.6 * np.exp(-t / 0.011) + 0.9 * np.exp(-t / 0.045))
    body = np.sin(TAU * np.cumsum(track) / SR) * np.exp(-(t / length) ** 1.6 * 3.2)
    knock = modes(t, 118, (1, 1.62, 2.3), (0.045, 0.03, 0.02), (0.55, 0.3, 0.2), r, 0.5) * punch
    skin = bandpass(r.standard_normal(len(t)), 900, 5200) * np.exp(-t / 0.0045) * 1.0 * click
    beater = lowpass(r.standard_normal(len(t)), 1400) * np.exp(-t / 0.012) * 0.5 * click
    out = drive(peak(body + knock + skin + beater), 1.9, 0.12)
    out = bell(bell(out, 62, 2.5, 1.0), 330, -4, 1.1)
    return fade(peak(highpass(out, 28)), 0.0002, 0.02)


def snare(tone=188, wires=1.0, length=0.17, crack=1.0, ghost=False, seed=0):
    r, t = rand("snare", seed), times(length * 3 + 0.1)
    tone = tone * r.uniform(0.985, 1.015)
    head = modes(t, tone, (1, 1.59, 2.14, 2.30, 2.65, 3.4), np.array((0.052, 0.034, 0.026, 0.024, 0.022, 0.016)) * (length / 0.17),
                 (1.0, 0.6, 0.32, 0.25, 0.2, 0.12), r, 0.22)
    # The wires jump on the skin: noise, shaped by the movement of the skin, with a longer tail.
    noise = r.standard_normal(len(t))
    buzz = bandpass(noise, 1500, 9500) + 0.8 * bell(bandpass(noise, 2500, 6500), 3900, 5, 1.5) * 0.6
    buzz *= (0.75 * np.exp(-t / (length * 0.42)) + 0.25 * np.exp(-t / (length * 1.15))) * (1 - 0.7 * np.exp(-t / 0.0016))
    buzz *= 1 + 0.35 * np.sin(TAU * tone * t) * np.exp(-t / 0.05)
    stick = highpass(r.standard_normal(len(t)), 2500) * np.exp(-t / 0.0014) * 1.6 * crack
    if ghost:
        return fade(peak(lowpass(0.7 * head + 0.55 * wires * buzz + 0.15 * stick, 6500)), 0.0008, 0.02)
    out = 0.95 * head + 0.62 * wires * buzz + 0.45 * stick
    out = drive(peak(out), 2.2, 0.08)
    out = shelf(bell(bell(highpass(out, 110), 205, 2.5, 1.2), 480, -3, 1.0), 5500, -3)
    return fade(peak(out), 0.0002, 0.03)


def clap(seed=0):
    r, t = rand("clap", seed), times(0.34)
    env = sum(np.where(t >= d, np.exp(-(t - d) / 0.006), 0) for d in (0, 0.0105, 0.0205)) * 0.8
    env = env + np.where(t >= 0.03, np.exp(-(t - 0.03) / 0.07), 0)
    n = r.standard_normal(len(t))
    return fade(peak((bandpass(n, 900, 2600) * 1.3 + bandpass(n, 2600, 8000) * 0.5) * env), 0.0005, 0.03)


@functools.lru_cache(None)
def _plate(seed, low, high, count):
    r = rand("plate", seed)
    f = np.sort(low * (high / low) ** r.uniform(0, 1, count))
    return f, r.uniform(0.4, 1.0, count) * (low / f) ** 0.15, r.uniform(0, TAU, count)


def metal(t, seed, low, high, count, decay, spread=0.5):
    """Many tones without a common pitch, as in a cymbal. High tones stop first."""
    f, g, p = _plate(seed, low, high, count)
    r = rand("metal", seed)
    out = np.zeros(len(t))
    for i in range(count):
        d = decay * (low / f[i]) ** spread * r.uniform(0.6, 1.4)
        out += g[i] * np.exp(-t / d) * np.sin(TAU * f[i] * t + p[i])
    return out / np.sqrt(count)


def hat(openness=0.0, seed=0, plate=3, foot=False):
    """A closed hat at 0, a fully open one at 1."""
    r = rand("hat", seed)
    decay = 0.022 + 0.34 * openness ** 1.3
    t = times(min(0.7, decay * 5 + 0.03))
    n = r.standard_normal(len(t))
    env = np.exp(-t / decay)
    ring = metal(t, ("hat", plate), 3300, 14500, 46, decay * 1.3, 0.3)
    noise = highpass(n, 6500) * env * 0.5 + bandpass(n, 3200, 8000) * env * 0.22
    tick = bandpass(r.standard_normal(len(t)), 2500, 12000) * np.exp(-t / 0.0011) * (0.3 if foot else 0.9)
    out = highpass(0.9 * ring + noise + tick, 2600 if foot else 4200, 3)
    return fade(peak(shelf(out, 11000, -3)), 0.0003, 0.012)


def shaker(seed=0, length=0.075):
    r, t = rand("shaker", seed), times(length + 0.03)
    env = np.sin(np.pi * np.clip(t / length, 0, 1)) ** 2 * np.exp(-t / 0.05)
    grains = r.standard_normal(len(t)) * (r.uniform(0, 1, len(t)) < 0.12)
    return fade(peak(bandpass(grains, 4200, 12500) * env), 0.002, 0.01)


def tambourine(seed=0):
    r, t = rand("tamb", seed), times(0.26)
    out = np.zeros(len(t))
    for k in range(5):
        d = int(r.uniform(0, 0.014) * SR)
        part = metal(t, ("tamb", k), 4800, 13500, 14, 0.05, 0.2)
        out[d:] += part[: len(out) - d] * r.uniform(0.5, 1)
    return fade(peak(highpass(out + 0.25 * r.standard_normal(len(t)) * np.exp(-t / 0.025), 4500)), 0.001, 0.03)


def ride(bell_part=0.35, seed=0, length=0.9):
    r, t = rand("ride", seed), times(length)
    cup = metal(t, "cup", 940, 6200, 22, 0.15, 0.4)
    wash = metal(t, "ridewash", 3000, 14000, 90, 0.26, 0.3) + 0.35 * highpass(r.standard_normal(len(t)), 5000) * np.exp(-t / 0.16)
    stick = bandpass(r.standard_normal(len(t)), 3000, 11000) * np.exp(-t / 0.002)
    return fade(peak(highpass(bell_part * cup + 0.55 * wash + 0.9 * stick, 700)), 0.0003, 0.15)


def crash(seed=0, length=2.6, dark=1.0):
    r, t = rand("crash", seed), times(length)
    wash = metal(t, ("crash", seed), 420, 14500, 130, 1.1, 0.42)
    noise = r.standard_normal(len(t))
    # The high tones come a little after the stroke.
    air = highpass(noise, 4500) * (np.exp(-t / 0.42) * (1 - 0.6 * np.exp(-t / 0.012))) * 0.5
    mid = bandpass(noise, 1200, 5000) * np.exp(-t / 0.22) * 0.35
    out = sweep(wash + air + mid, 4000 + 11000 * np.exp(-t / (0.9 * dark)), 0.6)
    return fade(peak(highpass(out, 380)), 0.0006, 0.7)


def tom(note, seed=0, length=0.36):
    r, t = rand("tom", note, seed), times(length * 1.7)
    out = modes(t, hz(note), (1, 1.59, 2.14, 2.3, 2.65), np.array((1, .55, .4, .35, .3)) * length * 0.42, (1, .5, .25, .2, .15), r, 0.38)
    out += bandpass(r.standard_normal(len(t)), 700, 5000) * np.exp(-t / 0.004) * 0.9
    out += bandpass(r.standard_normal(len(t)), 200, 1600) * np.exp(-t / 0.05) * 0.18
    return fade(peak(bell(drive(peak(out), 1.7, 0.06), 420, -4, 1.0)), 0.0003, 0.05)


def conga(note, slap=False, muted=False, seed=0):
    r, t = rand("conga", note, slap, muted, seed), times(0.34)
    d = 0.026 if muted or slap else 0.062
    out = modes(t, hz(note), (1, 1.5, 1.98, 2.44, 3.1), np.array((1, .5, .4, .3, .25)) * d, (1, .35, .3, .2, .2), r, 0.06)
    out *= 0.6 if slap else 1.0
    out += bandpass(r.standard_normal(len(t)), 1400 if slap else 500, 6500 if slap else 2600) * np.exp(-t / (0.011 if slap else 0.006)) * (1.4 if slap else 0.35)
    return fade(peak(out), 0.0006, 0.04)


def cowbell(note=80, seed=0):
    t = times(0.28)
    out = sum(g * signal.sawtooth(TAU * hz(note) * k * t, 0.5) for k, g in ((1, 1.0), (1.48, 0.8)))
    return fade(peak(bandpass(out, 500, 6500) * (0.7 * np.exp(-t / 0.018) + 0.3 * np.exp(-t / 0.075))), 0.0004, 0.03)


def boom(seconds=1.5, low=38):
    """A deep fall for a big landing."""
    r, t = rand("boom"), times(seconds)
    track = low * (1 + 2.4 * np.exp(-t / 0.05) + 0.5 * np.exp(-t / 0.3))
    body = np.sin(TAU * np.cumsum(track) / SR) * np.exp(-t / (seconds * 0.24))
    air = lowpass(r.standard_normal(len(t)), 900) * np.exp(-t / 0.11) * 0.8
    dirt = sweep(r.standard_normal(len(t)), 5000 * np.exp(-t / 0.09) + 90) * np.exp(-t / 0.16) * 0.6
    return fade(peak(drive(peak(body + air + dirt), 2.4, 0.1)), 0.0004, 0.25)


# Strings ----------------------------------------------------------------------------------------------------------

@njit(cache=True)
def _string(excite, period, damp, bright, n):
    """A plucked string. The period can change while it sounds, for bends and slides."""
    size = int(period.max()) + 8
    line = np.zeros(size)
    out = np.zeros(n)
    w = 0
    last = 0.0
    dc_x = dc_y = 0.0
    for i in range(n):
        back = period[i] - 0.5 * (1 - bright) * 1.0
        whole = int(back)
        part = back - whole
        # Four points, so that the pitch is exact and the high tones stay.
        s0 = line[(w - whole + 1) % size]
        s1 = line[(w - whole) % size]
        s2 = line[(w - whole - 1) % size]
        s3 = line[(w - whole - 2) % size]
        x = part
        y = s1 + 0.5 * x * (s2 - s0 + x * (2 * s0 - 5 * s1 + 4 * s2 - s3 + x * (3 * (s1 - s2) + s3 - s0)))
        z = bright * y + (1 - bright) * 0.5 * (y + last)
        last = y
        z *= damp[i]
        v = z + (excite[i] if i < len(excite) else 0.0)
        line[w] = v
        dc_y = v - dc_x + 0.9995 * dc_y  # Outside the loop, because it would change the pitch.
        dc_x = v
        out[i] = dc_y
        w = (w + 1) % size
    return out


def pluck(note, seconds, decay=1.6, bright=0.6, pick=0.13, hard=0.7, seed=0, bend=None, mute=0.0):
    """A string with a pick near the bridge. bend: semitones for each sample, or None."""
    r = rand("pluck", note, seed)
    n = int(seconds * SR)
    f = hz(note) * (1 if bend is None else 2 ** (np.resize(bend, n) / 12))
    period = np.broadcast_to(SR / f, (n,)).astype(float).copy()
    size = int(period[0])
    burst = r.uniform(-1, 1, size)
    burst = lowpass(np.concatenate([burst, burst]), 900 + 9500 * hard, 1)[size:]
    burst -= burst.mean()
    shift = max(1, int(pick * size))
    excite = burst - 0.9 * np.roll(burst, shift)
    seconds60 = decay * (0.12 if mute else 1.0) * (110 / hz(note)) ** 0.35
    damp = np.broadcast_to(10 ** (-3 * period / SR / seconds60), (n,)).astype(float).copy()
    out = _string(excite, period, damp, bright * (1 - 0.5 * mute), n)
    return fade(peak(out), 0.0003, 0.012)


def amp(x, gain=6.0, tone=2600, dirt=1.0):
    """A small valve amplifier and its loudspeaker."""
    y = highpass(x, 110, 1)
    y = drive(peak(y), gain, 0.18 * dirt)
    y = bell(y, 720, 2, 0.8)
    y = drive(peak(y), max(1.0, gain * 0.35), -0.1 * dirt)
    y = highpass(y, 95, 2)
    y = bell(bell(bell(y, 125, 2.5, 1.2), 430, -4, 0.9), tone, 4.5, 1.1)
    return peak(lowpass(y, 5200, 4))


def bass_line(notes, total, wave="round", wrap=True, glide=0.045, seed=0):
    """One bass voice. notes: (start, length, note, velocity, slide) in samples; slide = the pitch moves from the note before."""
    n = total
    pitch, gate, bite = np.full(n, np.nan), np.zeros(n), np.zeros(n)
    notes = sorted(notes)
    for start, length, note, vel, slide in notes:
        stop = min(n, start + length)
        pitch[start:stop] = note
        t = np.arange(stop - start) / SR
        env = (1 - np.exp(-t / 0.0025)) * (0.72 + 0.28 * np.exp(-t / 0.13)) * np.exp(-t / 1.9)
        tail = np.minimum(1, (stop - start - np.arange(stop - start)) / (0.012 * SR))
        gate[start:stop] = vel * env * tail
        bite[start:stop] = vel * np.exp(-t / 0.085) * (0.4 if slide else 1.0)
    known = np.where(~np.isnan(pitch))[0]
    pitch = pitch[known[np.maximum(0, np.searchsorted(known, np.arange(n), "right") - 1)]]
    moved = pitch.copy()
    for start, length, note, vel, slide in notes:
        if slide:
            before = pitch[start - 1]
            m = min(n - start, int(glide * SR))
            u = np.linspace(0, 1, m)
            moved[start:start + m] = before + (note - before) * (u * u * (3 - 2 * u))
    f = hz(moved)
    phase = np.cumsum(f) / SR
    if wrap:  # The wave must have whole cycles, or the seam clicks.
        phase *= max(1, round(phase[-1])) / phase[-1]
    sine = np.sin(TAU * phase)
    if wave == "round":
        raw = 0.75 * sine + 0.5 * signal.sawtooth(TAU * phase, 0.5) + 0.16 * signal.sawtooth(TAU * phase)
        out = sweep(raw, 230 + 900 * bite + 2.2 * f, 0.9)
        grit = bandpass(drive(out * gate, 6.0, 0.25), 180, 1600)
        out = drive(out * gate, 2.2, 0.12) + 0.42 * grit
    elif wave == "acid":
        raw = 0.5 * signal.sawtooth(TAU * phase) + 0.4 * signal.square(TAU * (phase * 1.003)) + 0.55 * sine
        out = sweep(raw, 150 + 1500 * bite ** 1.4 + 1.5 * f, 1.7)
        out = drive(out * gate, 2.4, 0.1) * 0.9 + 0.35 * sine * gate
    else:
        raise ValueError(wave)
    return lowpass(out, 3800)


def string_bass(note, seconds, vel=0.8, kind="finger", bend=None, seed=0):
    """A real string with a round body: "finger" is dark, "pick" is hard."""
    hard, bright = (0.10, 0.25) if kind == "finger" else (0.5, 0.75)
    n = int(seconds * SR)
    s = pluck(note, seconds, 3.2 if kind == "pick" else 2.2, bright, 0.22, hard * (0.6 + 0.5 * vel), seed, bend)
    f = hz(note) * (1 if bend is None else 2 ** (np.resize(bend, n) / 12))
    t = np.arange(n) / SR
    under = np.sin(TAU * np.cumsum(np.broadcast_to(f, (n,))) / SR) * np.exp(-t / 0.75) * (1 - np.exp(-t / 0.006))
    if kind == "finger":
        thump = lowpass(rand("thump", seed).standard_normal(n), 320) * np.exp(-t / 0.018) * 0.7
        out = drive(peak(0.6 * lowpass(s, 1700) + 0.62 * under + thump), 1.5, 0.05)
        out = bell(out, 850, 2.5, 1.2)
    else:
        grit = amp(s, 3.0, 1900) * 0.33
        out = drive(peak(0.62 * lowpass(s, 2800) + 0.6 * under), 1.9, 0.05) + grit
    return fade(out * vel, 0.0006, 0.018)


# Keys, horns, voices ------------------------------------------------------------------------------------------------

def epiano(note, seconds, vel=0.7, seed=0):
    r = rand("ep", note, seed)
    t, f = times(seconds + 0.12), hz(note)
    body = np.exp(-t / (2.2 * (220 / f) ** 0.35))
    bark = vel * (1.7 * np.exp(-t / 0.09) + 0.75 * np.exp(-t / 0.9))
    tone = np.sin(TAU * f * t + bark * np.sin(TAU * f * t + 0.3)) * body
    second = 0.35 * np.sin(TAU * f * 1.002 * t + 0.4 * bark * np.sin(TAU * 2 * f * t)) * body
    tine = 0.16 * vel * np.sin(TAU * f * 7.11 * t + 0.8 * np.sin(TAU * f * 3 * t)) * np.exp(-t / 0.055)
    knock = lowpass(r.standard_normal(len(t)), 1100) * np.exp(-t / 0.006) * 0.12
    out = (tone + second + tine + knock) * (0.35 + 0.65 * vel)
    off = np.clip((seconds + 0.09 - t) / 0.09, 0, 1)
    return fade(drive(out * 0.6, 1.4, 0.1) * off, 0.0008, 0.01)


BARS = {"full": (0.7, 0.45, 1.0, 0.75, 0.35, 0.5, 0.12, 0.15, 0.3), "soft": (0.8, 0.2, 1.0, 0.25, 0.1, 0.08, 0, 0, 0.05),
        "bright": (0.35, 0.6, 1.0, 0.8, 0.8, 0.7, 0.4, 0.35, 0.5)}


def organ(note, seconds, stops="full", seed=0):
    t, f = times(seconds + 0.02), hz(note)
    out = np.zeros(len(t))
    for ratio, gain in zip((0.5, 1.498, 1, 2, 2.997, 4, 5.04, 5.99, 8), BARS[stops]):
        if gain and f * ratio < 9000:
            out += gain * np.sin(TAU * f * ratio * t + ratio * 1.7)
    out += 0.6 * np.sin(TAU * f * 2.997 * t) * np.exp(-t / 0.11)
    click = bandpass(rand("click", note, seed).standard_normal(len(t)), 1200, 5000) * np.exp(-t / 0.003) * 1.3
    off = np.clip((seconds + 0.012 - t) / 0.012, 0, 1)
    return fade((out + click) * off * 0.25, 0.002, 0.004)


def rotor(x, speed=6.4, gain=2.2):
    """The turning loudspeaker of an organ. For a loop, the caller gives a speed with whole turns."""
    x = drive(peak(x) if gain > 1 else x, gain, 0.12)
    low, t = lowpass(x, 800, 2), np.arange(len(x)) / SR
    high = x - low
    out = np.zeros((len(x), 2))
    grid = np.arange(len(x), dtype=float)
    for c, turn in enumerate((0.0, 2.2)):
        swing = np.sin(TAU * speed * t + turn)
        slow = np.sin(TAU * round(speed * 0.8 * t[-1]) / t[-1] * t + turn * 1.4) if len(x) > SR * 8 else np.sin(TAU * speed * 0.8 * t + turn)
        out[:, c] = np.interp(grid - 12 + 11 * swing, grid, high) * (0.74 + 0.26 * swing) + low * (0.86 + 0.14 * slow)
    return out


def clavinet(note, seconds, vel=0.8, seed=0):
    s = pluck(note, seconds, 1.1, 0.92, 0.08, 0.95, seed)
    s = bell(bell(highpass(s, 170), 1100, 4, 1.0), 2700, 4, 1.4)
    return fade(drive(peak(s), 1.8, 0.1) * vel, 0.0004, 0.01)


HORNS = {"trumpet": (1180, 2300, 0.75, 1.0), "sax": (620, 1500, 1.0, 1.35), "trombone": (480, 1250, 1.1, 1.5)}


def horn(note, seconds, vel=0.8, kind="trumpet", fall=0.0, scoop=0.7, swell=False, seed=0):
    """One player. The high overtones follow the breath: they come later and stop earlier than the low ones."""
    r = rand("horn", note, kind, seed)
    t, f0 = times(seconds + 0.05), hz(note)
    first, second, slope, dark = HORNS[kind]
    rise = 0.018 * dark * r.uniform(0.8, 1.25)
    breath = (1 - np.exp(-t / rise)) * (0.70 + 0.30 * np.exp(-t / 0.09))
    if swell:
        breath *= 0.35 + 0.65 * np.clip(t / seconds, 0, 1) ** 1.8
    release = np.clip((seconds - t) / 0.045, 0, 1) if not fall else np.clip((seconds - t) / (fall * 0.09 + 0.05), 0, 1)
    breath *= np.where(t < seconds, release, 0) ** 1.2
    late = np.clip((t - 0.16) / 0.2, 0, 1)
    wobble = 0.16 * late * np.sin(TAU * r.uniform(5.0, 5.7) * t + r.uniform(0, 6)) + 0.05 * np.cumsum(r.standard_normal(len(t))) / np.sqrt(SR)
    pitch = -scoop * np.exp(-t / 0.028) + wobble + r.uniform(-0.07, 0.07)
    if fall:
        pitch -= fall * np.clip((t - seconds * 0.55) / (seconds * 0.45), 0, 1) ** 1.7
    phase = TAU * np.cumsum(f0 * 2 ** (pitch / 12)) / SR
    out = np.zeros(len(t))
    force = breath * (0.45 + 0.55 * vel)
    for k in range(1, int(min(34, 11000 / f0)) + 1):
        f = k * f0
        shape = 1 / (1 + (f / first) ** 2) ** 0.45 + 0.9 * np.exp(-((f - first) / (0.45 * first)) ** 2) + 0.5 * np.exp(-((f - second) / 700) ** 2)
        out += shape * k ** (-0.35 * slope) * force ** (1 + 0.16 * dark * k) * np.sin(k * phase + r.uniform(-0.25, 0.25))
    air = bandpass(r.standard_normal(len(t)), 1500, 7000) * breath * (0.02 + 0.10 * np.exp(-t / 0.02))
    out = drive(peak(out + air), 1.35 if kind != "sax" else 2.0, 0.05 if kind != "sax" else 0.2)
    return fade(out * vel, 0.001, 0.01)


def horn_section(notes, seconds, vel=0.8, fall=0.0, swell=False, seed=0):
    """Two or three players for each chord, left and right. Players do not start at exactly the same time."""
    r = rand("section", tuple(notes), seed)
    n = int((seconds + 0.12) * SR)
    out = np.zeros((n, 2))
    for i, note in enumerate(sorted(notes)):
        kind = "trombone" if note < 58 else ("sax" if i % 2 == 0 and note < 70 else "trumpet")
        for copy in range(2):
            x = horn(note, seconds, vel, kind, fall, swell=swell, seed=f"{seed}/{i}/{copy}")
            d = int(r.uniform(0, 0.009) * SR)
            pan = 0.5 + (0.32 if copy else -0.32) * r.uniform(0.5, 1.0)
            out[d:d + len(x), 0] += x[: n - d] * np.cos(pan * np.pi / 2)
            out[d:d + len(x), 1] += x[: n - d] * np.sin(pan * np.pi / 2)
    return peak(out) * vel


def flute(note, seconds, vel=0.6, seed=0):
    r = rand("flute", note, seed)
    t, f = times(seconds + 0.06), hz(note)
    breath = (1 - np.exp(-t / 0.035)) * np.clip((seconds - t) / 0.06, 0, 1)
    wave = np.clip((t - 0.2) / 0.3, 0, 1) * np.sin(TAU * 5.1 * t)
    phase = TAU * np.cumsum(f * 2 ** ((0.18 * wave - 0.5 * np.exp(-t / 0.02)) / 12)) / SR
    out = sum(g * np.sin(k * phase + k) for k, g in ((1, 1.0), (2, 0.42), (3, 0.2), (4, 0.07), (5, 0.03))) * (1 + 0.16 * wave)
    noise = bandpass(r.standard_normal(len(t)), f * 0.8, min(9000, f * 5)) * (0.10 + 0.5 * np.exp(-t / 0.025))
    return fade((out + noise) * breath * vel * 0.6, 0.002, 0.01)


def vibes(note, seconds, vel=0.7, seed=0):
    t, f = times(seconds + 0.5), hz(note)
    out = np.sin(TAU * f * t) * np.exp(-t / 1.5) + 0.35 * vel * np.sin(TAU * f * 3.98 * t) * np.exp(-t / 0.24)
    out += 0.16 * vel * np.sin(TAU * f * 9.6 * t) * np.exp(-t / 0.035)
    out *= 1 + 0.22 * np.sin(TAU * 5.2 * t)
    off = np.where(t < seconds, 1, np.exp(-(t - seconds) / 0.12))
    return fade(out * off * vel * 0.6, 0.0006, 0.05)


def strings(note, seconds, vel=0.6, seed=0):
    r = rand("strings", note, seed)
    t, f = times(seconds + 0.35), hz(note)
    out = np.zeros((len(t), 2))
    for k in range(6):
        wobble = 0.09 * np.sin(TAU * r.uniform(4.6, 6.0) * t + r.uniform(0, 6)) + r.uniform(-0.12, 0.12)
        phase = np.cumsum(f * 2 ** (wobble / 12)) / SR + r.uniform()
        x = signal.sawtooth(TAU * phase)
        pan = (k + 0.5) / 6
        out[:, 0] += x * np.cos(pan * np.pi / 2)
        out[:, 1] += x * np.sin(pan * np.pi / 2)
    env = (1 - np.exp(-t / 0.09)) * np.where(t < seconds, 1, np.exp(-(t - seconds) / 0.09))
    out = bell(lowpass(highpass(out, 180), 3400, 2), 1200, -2, 0.8)
    return fade(out * (env * vel * 0.16)[:, None], 0.002, 0.03)


@njit(cache=True)
def _throat(x, f, bw, gain, sr):
    """Resonances of a mouth, side by side. f and bw have one row for each resonance."""
    out = np.zeros(len(x))
    for k in range(f.shape[0]):
        y1 = y2 = 0.0
        for i in range(len(x)):
            r = np.exp(-np.pi * bw[k] / sr)
            c = 2 * r * np.cos(2 * np.pi * f[k, i] / sr)
            y = x[i] * (1 - r) + c * y1 - r * r * y2
            y2, y1 = y1, y
            out[i] += gain[k] * y
    return out


VOWELS = {"a": (760, 1180, 2550, 3500), "i": (300, 2250, 2950, 3600), "o": (480, 830, 2450, 3300), "e": (540, 1850, 2550, 3500),
          "u": (330, 900, 2250, 3200), "r": (420, 1250, 1650, 3200)}


def voice(shape, note=47, seconds=0.9, hiss=0.0, seed=0):
    """An invented voice that says vowels, such as "ia". hiss: seconds of a "ch" before it."""
    r = rand("voice", shape, seed)
    t = times(seconds)
    u = np.linspace(0, 1, len(t))
    # It moves fast from the first vowel to the next, and then holds the last.
    stops = np.linspace(0, 0.45, len(shape)) if len(shape) > 1 else np.array([0.0])
    formant = np.stack([np.interp(u, stops, [VOWELS[v][k] for v in shape]) for k in range(4)])
    f = hz(note) * (1.18 - 0.30 * u + 0.012 * np.sin(TAU * 5.4 * t)) * (1 + 0.006 * lowpass(r.standard_normal(len(t)), 40) * 20)
    cycle = np.cumsum(f) / SR % 1.0
    folds = np.where(cycle < 0.6, np.sin(np.pi * cycle / 0.6) ** 2, 0.0)
    source = np.diff(folds, prepend=0) * 30 + 0.07 * r.standard_normal(len(t)) * (0.3 + folds)
    out = _throat(source, formant, np.array([75.0, 100.0, 150.0, 220.0]), np.array([1.0, 0.75, 0.55, 0.35]), float(SR))
    out = peak(out) * np.minimum(1, t / 0.02) * np.clip((seconds - t) / 0.15, 0, 1)
    if hiss:
        s = times(hiss)
        noise = bandpass(r.standard_normal(len(s)), 2100, 7500) * np.minimum(1, s / 0.006) * np.exp(-s / (hiss * 1.2))
        out = np.concatenate([fade(peak(noise) * 0.8, 0.001, 0.02), out])
    return peak(drive(highpass(out, 140), 1.8))


# Turntable ----------------------------------------------------------------------------------------------------------

@njit(cache=True)
def _read(x, at):
    """Reads a record at any position, 8 points for each value."""
    out = np.zeros(len(at))
    for i in range(len(at)):
        base = int(np.floor(at[i]))
        part = at[i] - base
        total = 0.0
        for k in range(-3, 5):
            j = base + k
            if 0 <= j < len(x):
                d = part - k
                w = 1.0 if abs(d) < 1e-9 else np.sin(np.pi * d) / (np.pi * d) * (0.5 + 0.5 * np.cos(np.pi * d / 4.5))
                total += w * x[j]
        out[i] = total
    return out


def stroke(kind, u):
    """Position of the hand from 0 to 1. The speed is the sound, so it must look like a real push."""
    if kind == "push":     # Fast at the start, and slows down.
        return np.sin(np.pi / 2 * np.clip(u, 0, 1) ** 0.85) ** 1.15
    if kind == "drag":     # Even speed: the normal sound of the record.
        return u + 0.05 * np.sin(TAU * u)
    if kind == "whip":     # Slow, then fast.
        return u ** 1.9
    return 0.5 - 0.5 * np.cos(np.pi * u)  # "swing": the hand turns softly at both ends.


CUTS = {  # Open parts of the crossfader in one stroke, 0 to 1.
    "open": ((0, 1),),
    "chirp": ((0, 0.62),), "chirpback": ((0.38, 1),),
    "flare1": ((0, 0.46), (0.54, 1)), "flare2": ((0, 0.29), (0.37, 0.62), (0.70, 1)),
    "crab": ((0, 0.19), (0.26, 0.44), (0.51, 0.69), (0.76, 1)),
    "trans2": ((0.02, 0.32), (0.52, 0.82)), "trans3": ((0.0, 0.2), (0.34, 0.54), (0.67, 0.9)),
    "trans4": ((0, 0.15), (0.25, 0.4), (0.5, 0.65), (0.75, 0.92)),
    "trans8": tuple((k / 8, k / 8 + 0.07) for k in range(8)),
    "cut": (),
}


def scratch(source, strokes, step, tail=0.0, seed=0, start=0.0):
    """Plays a record by hand.

    strokes: (first sixteenth, length in sixteenths, distance in seconds of the record, hand, fader). A negative distance
    goes back. The record keeps its position between two strokes. step: samples in one sixteenth.
    """
    r = rand("scratch", seed)
    n = int(max((s + d) for s, d, *_ in strokes) * step + tail * SR + 0.03 * SR)
    at, gate = np.zeros(n), np.zeros(n)
    now, done = start, 0
    for first, length, distance, hand, cuts in strokes:
        a, b = int(round(first * step)), int(round((first + length) * step))
        at[done:a] = now
        u = (np.arange(a, b) - a) / (b - a)
        at[a:b] = now + distance * stroke(hand, u)
        now, done = now + distance, b
        for x0, x1 in CUTS[cuts]:
            gate[a + int(x0 * (b - a)):a + int(x1 * (b - a))] = 1.0
    at[done:] = now
    # The hand is soft and never fully even.
    at = lowpass(at - at[0], 85, 1) + at[0]
    at += 0.0005 * lowpass(r.standard_normal(n), 18, 1) * 6
    speed = np.gradient(at) * SR
    ramp = int(0.0013 * SR)
    gate = np.convolve(gate, np.hanning(ramp * 2 + 1) / np.hanning(ramp * 2 + 1).sum(), "same")
    # For a fast hand, the record is first made dull, so that tones above the limit do not fold back.
    fast = np.abs(speed)
    levels = [source] + [lowpass(np.concatenate([source, np.zeros(200)]), 20000 / 2 ** (k * 0.75), 6)[: len(source)] for k in range(1, 5)]
    which = np.clip(np.log2(np.maximum(fast, 1)) / 0.75, 0, 3.999)
    parts = [_read(level, at * SR) for level in levels]
    low = np.floor(which).astype(int)
    mix = which - low
    grid = np.arange(n)
    stack = np.stack(parts)
    out = stack[low, grid] * (1 - mix) + stack[low + 1, grid] * mix
    # A cartridge gives more signal at a higher speed, and nothing at rest.
    out *= np.minimum(1.35, fast ** 0.55)
    needle = bandpass(r.standard_normal(n), 900, 7500) * np.minimum(1.5, fast) * 0.035
    out = (out + needle) * gate
    out = drive(bell(bell(highpass(out, 170), 1500, 3, 0.8), 3000, 1.5, 1.0), 1.7, 0.06)
    out = shelf(out, 6500, -3.5)
    return fade(out, 0.001, 0.01)


def spin(source, seconds, speed):
    """Plays a sound at a changing speed. speed: function of 0 to 1. A negative speed goes back from the end."""
    n = int(seconds * SR)
    v = speed(np.linspace(0, 1, n))
    at = np.cumsum(v)
    if at.min() < 0:
        at -= at.min()
    x = source if source.ndim == 2 else np.stack([source, source], 1)
    out = np.stack([_read(np.ascontiguousarray(x[:, c]), at % (len(x) - 8)) for c in range(2)], 1)
    dull = np.clip(np.abs(v), 0.02, 1) * 15000 + 120
    return np.stack([sweep(out[:, c], dull, 0.7) for c in range(2)], 1) * (np.minimum(1, np.abs(v)) ** 0.5)[:, None]


def crackle(n, seed=0, density=9.0):
    """Dust on a record: soft noise, small ticks and some larger ones. It is even over the whole loop."""
    r = rand("crackle", seed)
    out = np.zeros((n, 2))
    for c in range(2):
        noise = r.standard_normal(n + SR)
        hiss = bandpass(noise, 700, 9000, 1) * 0.0028 + lowpass(noise, 120, 1) * 0.004
        blend = np.linspace(0, 1, SR)
        hiss[:SR] = hiss[:SR] * np.sqrt(blend) + hiss[n:] * np.sqrt(1 - blend)
        out[:, c] = hiss[:n]
    for _ in range(int(density * n / SR)):
        i, big = r.integers(n - 400), r.uniform() ** 5
        size = int(r.uniform(12, 90))
        tick = r.standard_normal(size) * np.exp(-np.arange(size) / (size * 0.2)) * (0.012 + 0.085 * big)
        pan = r.uniform(0.25, 0.75)
        out[i:i + size] += np.outer(tick, (1 - pan, pan)) * 2
    return highpass(out, 60, 1)


def riser(seconds, note, seed=0):
    r, t = rand("riser", seed), times(seconds)
    u = t / seconds
    noise = sweep(r.standard_normal(len(t)), 350 * 26 ** u, 2.2, "band") * u ** 1.6
    f = hz(note) * 2 ** (u ** 1.5 * 2)
    tone = signal.sawtooth(TAU * np.cumsum(f) / SR) + signal.sawtooth(TAU * np.cumsum(f * 1.009) / SR)
    tone = sweep(tone, 400 * 14 ** u, 1.0) * u ** 2 * 0.22
    beat = 0.75 + 0.25 * np.sin(TAU * np.cumsum(4 + 14 * u ** 2) / SR)
    left, right = noise * 1.6 + tone, np.roll(noise, 211) * 1.6 + tone
    return fade(peak(np.stack([left, right], 1) * beat[:, None]), 0.01, 0.006)
