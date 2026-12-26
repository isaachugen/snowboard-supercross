"""Makes all music of the game in Art/music: python Art/make_music.py [track ...] [--wav FOLDER]

It needs numpy, scipy, numba and soundfile. All melodies, drum patterns and sounds are original.
The instruments are in music_sound.py. There are no samples.

Each track has four stems of exactly the same length. They are loops. The game plays them together:
  base = drums and bass, melody = keys and the tune, energy = percussion, guitar and more horns, rush = full power.
Each track also has short sounds in its key and tempo. MusicMix.h decides when they play. manifest.json has their lengths.
"""
import json
import os
import sys

import numpy as np
import soundfile

import music_sound as ms
from music_sound import SR, rand

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "music")
STEMS = ("base", "melody", "energy", "rush")
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(name):
    note, rest = NAMES[name[0]], name[1:]
    while rest[0] in "b#":
        note, rest = note + (1 if rest[0] == "#" else -1), rest[1:]
    return note + 12 * (int(rest) + 1)


def line(text):
    """Reads one bar of 16 steps: "G1!" is loud, "G1," is short, "~C2" slides, "-" holds, "." is silence."""
    steps = text.split()
    assert len(steps) == 16, (len(steps), text)
    notes = []
    for i, word in enumerate(steps):
        if word == ".":
            continue
        if word == "-":
            notes[-1][1] += 1
            continue
        slide, loud, short = word[0] == "~", "!" in word, "," in word
        notes.append([i, 0.55 if short else 1, midi(word.strip("~!,")), 1.0 if loud else 0.8, slide])
    return notes


def hits(text):
    """Reads drum steps: 1 to 9 is the strength. "r" is two strokes, "t" is three, in one step. Returns (step, strength)."""
    out = []
    for i, c in enumerate(text.replace(" ", "").replace("|", "")):
        if c.isdigit():
            out.append((i, int(c) / 9))
        elif c in "rt":
            count = 2 if c == "r" else 3
            out += [(i + k / count, 0.55 + 0.12 * k) for k in range(count)]
    return out


class Bus:
    """A place in the mix. A loop wraps: a tone that passes the end goes on at the start."""

    def __init__(self, n, wrap):
        self.x, self.wrap = np.zeros((n, 2)), wrap

    def put(self, start, clip, gain=1.0, pan=0.5):
        start, n = int(start), len(self.x)
        if clip.ndim == 1:
            sides = np.cos(pan * np.pi / 2) * 1.414, np.sin(pan * np.pi / 2) * 1.414
            clip = np.stack([clip * sides[0], clip * sides[1]], 1)
        clip = clip * gain
        if self.wrap:
            start %= n
            while len(clip):
                part = min(len(clip), n - start)
                self.x[start:start + part] += clip[:part]
                clip, start = clip[part:], 0
        elif start < n:
            start = max(0, start)
            part = min(len(clip), n - start)
            self.x[start:start + part] += clip[:part]


class Song:
    def __init__(self, name, title, bpm, bars, swing, key):
        self.name, self.title, self.bpm, self.bars, self.swing, self.key = name, title, bpm, bars, swing, key
        self.beat = SR * 60 / bpm
        assert abs(self.beat / 4 - round(self.beat / 4)) < 1e-9, "a sixteenth must have a whole number of samples"
        self.beat = int(round(self.beat))
        self.step = self.beat // 4
        self.bar = self.beat * 4
        self.n = self.bar * bars

    def at(self, bar, step, loose=0.0, key=""):
        """The sample of a step. Every second sixteenth comes late: the swing. loose: seconds of a human player."""
        whole = int(np.floor(step))
        late = self.swing * (1.0 if whole % 2 else 0.0)
        part = step - whole
        # Inside a step, the time goes on to the next step.
        pos = whole + late + part * (1 - late + (0 if whole % 2 else self.swing))
        jitter = rand(self.name, key, bar, step).normal(0, loose) * SR if loose else 0.0
        return bar * self.bar + pos * self.step + jitter

    def bus(self):
        return Bus(self.n, True)


# Drums ------------------------------------------------------------------------------------------------------------

def make_kit(song, style):
    """Several takes of each drum, with the colour of an old sampler. No stroke is the same as the one before."""
    def color(x, rate=26040, bits=12):
        return ms.peak(ms.sampler(x, rate, bits))
    s = song.name
    kits = {
        "bounce": dict(kick=dict(low=51, length=0.27, punch=1.1), snare=dict(tone=196, length=0.15, wires=1.0), clap=0.42, plate=3),
        "dusty": dict(kick=dict(low=47, length=0.30, punch=1.2, click=0.6), snare=dict(tone=176, length=0.17, wires=0.85, crack=0.8), clap=0.0, plate=8),
        "stone": dict(kick=dict(low=55, length=0.21, punch=1.5, click=1.3), snare=dict(tone=214, length=0.21, wires=1.25, crack=1.3), clap=0.0, plate=5),
        "night": dict(kick=dict(low=48, length=0.36, punch=0.8, click=1.0), snare=dict(tone=204, length=0.13, wires=0.9), clap=0.8, plate=11),
    }[style]
    rate = 22050 if style == "dusty" else 26040
    kit = {}
    kit["K"] = [color(ms.kick(seed=(s, i), **kits["kick"]), rate) for i in range(3)]
    kit["S"] = []
    for i in range(4):
        x = ms.snare(seed=(s, i), **kits["snare"])
        c = ms.clap((s, i))
        x[: len(c)] += kits["clap"] * c[: len(x)]
        kit["S"].append(color(ms.peak(x), rate))
    kit["G"] = [color(ms.snare(kits["snare"]["tone"], 0.8, 0.11, ghost=True, seed=(s, "g", i)), rate) for i in range(5)]
    kit["H"] = [color(ms.hat(0.02 + 0.012 * i, (s, i), kits["plate"]), 32000) for i in range(5)]
    kit["O"] = [color(ms.hat(0.5, (s, "o", i), kits["plate"]), 32000) for i in range(2)]
    kit["P"] = [color(ms.hat(0.05, (s, "p", i), kits["plate"], True), 32000) for i in range(2)]
    kit["R"] = [ms.ride(0.3, (s, i)) for i in range(3)]
    kit["B"] = [ms.ride(1.1, (s, "b", i)) for i in range(2)]
    kit["C"] = [ms.crash((s, i)) for i in range(2)]
    for letter, note in (("1", 50), ("2", 45), ("3", 40)):
        kit["T" + letter] = [color(ms.tom(note, (s, i)), rate) for i in range(2)]
    kit["X"] = [ms.shaker((s, i)) for i in range(5)]
    kit["Y"] = [ms.tambourine((s, i)) for i in range(3)]
    kit["Q"] = [ms.conga(62, seed=(s, i)) for i in range(3)]
    kit["W"] = [ms.conga(57, seed=(s, i)) for i in range(3)]
    kit["Z"] = [ms.conga(62, slap=True, seed=(s, i)) for i in range(3)]
    kit["V"] = [ms.conga(62, muted=True, seed=(s, i)) for i in range(3)]
    kit["E"] = [ms.cowbell(76, i) for i in range(2)]
    kit["A"] = [ms.clap((s, "a", i)) for i in range(3)]
    return kit


LEVEL = {"K": 0.95, "S": 0.80, "G": 0.34, "H": 0.23, "O": 0.21, "P": 0.17, "R": 0.18, "B": 0.17, "C": 0.40, "T1": 0.72, "T2": 0.78, "T3": 0.85,
         "X": 0.17, "Y": 0.17, "Q": 0.22, "W": 0.24, "Z": 0.20, "V": 0.16, "E": 0.15, "A": 0.42}
PAN = {"H": 0.60, "O": 0.60, "P": 0.60, "R": 0.36, "B": 0.36, "C": 0.42, "T1": 0.36, "T2": 0.52, "T3": 0.66, "X": 0.27, "Y": 0.72, "Q": 0.33, "W": 0.30,
       "Z": 0.36, "V": 0.35, "E": 0.68}


def drums(song, kit, buses, bar, pattern, gain=1.0, loose=0.0022):
    """Plays one bar (or more) of a pattern: {drum: steps}. buses: {drum: Bus} with "" for the others."""
    for drum, text in pattern.items():
        takes = kit[drum]
        for step, strength in hits(text):
            r = rand(song.name, drum, bar, step)
            clip = takes[r.integers(len(takes))]
            # A soft stroke is also darker.
            if strength < 0.7 and drum not in "K":
                clip = ms.lowpass(clip, 2500 + 15000 * strength ** 1.3, 1)
            # Snares lie back a little, hats push.
            feel = {"S": 0.004, "G": 0.003, "A": 0.004, "H": -0.001}.get(drum, 0.0)
            when = song.at(bar, step, loose if drum != "K" else 0.0008, drum) + feel * SR
            level = LEVEL[drum] * gain * strength ** 1.35 * r.uniform(0.93, 1.05)
            bus = buses.get(drum, buses[""])
            start = int(when) if bus.wrap else max(0, int(when))
            bus.put(start, clip, level, PAN.get(drum, 0.5))


def drum_glue(x, wrap, dirt=1.4, squash=0.45, space=0.10, size=0.35):
    """A room, a hard second compressor next to the clean sound, and a little tape."""
    wet = ms.convolve(ms.highpass(x, 170), ms.room(size, 0.55, 0.002, 4), wrap)[: len(x)] * space
    x = x + wet
    hard = x * ms.compress_gain(x, -30, 8, 0.003, 0.09, wrap=wrap)[:, None]
    x = x + squash * ms.shelf(hard, 5000, -1.5) * 2.2
    return ms.drive(x * 0.8, dirt, 0.03) * 0.9


def loudness(x):
    """Integrated loudness by ITU-R BS.1770, in LUFS."""
    y = ms.highpass(ms.shelf(x, 1681.97, 4.0), 38, 2)
    size, hop = int(0.4 * SR), int(0.1 * SR)
    total = np.concatenate([[0.0], np.cumsum((y ** 2).sum(1))])
    power = np.array([(total[i + size] - total[i]) / size for i in range(0, max(1, len(y) - size), hop)]) + 1e-12
    power = power[-0.691 + 10 * np.log10(power) > -70]
    if not len(power):
        return -99.0
    gate = -0.691 + 10 * np.log10(power.mean()) - 10
    return -0.691 + 10 * np.log10(power[-0.691 + 10 * np.log10(power) > gate].mean())


def blend(*parts):
    """Mixes parts by their loudness: (sound, decibels). 0 dB is the leading part. Strong peaks of one part are held."""
    total = 0.0
    for x, db in parts:
        x = x * 10 ** ((-20 - loudness(x)) / 20)
        total = total + x * ms.limit_gain(x, 0.42, True)[:, None] * 10 ** (db / 20)
    return total


# Playing helpers ----------------------------------------------------------------------------------------------------

def chords(song, bus, bar, voicing, rhythm, player, gain, strum=0.0, key="", pan=0.5):
    """rhythm: (step, length in steps, strength)."""
    for step, length, vel in rhythm:
        start = song.at(bar, step, 0.0025, key)
        for i, note in enumerate(voicing):
            bus.put(start + i * strum * SR, player(note, length * song.step / SR, vel), gain, pan)


def tune(song, bus, bar, notes, player, gain, key="", pan=0.5, loose=0.004):
    for step, length, note, vel, slide in notes:
        bus.put(song.at(bar, step, loose, key), player(note, length * song.step / SR, vel, slide), gain, pan)


def memo(function):
    """Tones repeat often. Each one is made one time."""
    store = {}

    def call(*key):
        rounded = tuple(round(k, 3) if isinstance(k, float) else k for k in key)
        if rounded not in store:
            store[rounded] = function(*rounded)
        return store[rounded]
    return call


ep = memo(lambda note, seconds, vel: ms.epiano(note, seconds, vel))
org = memo(lambda note, seconds, vel: ms.organ(note, seconds, "full") * vel)
org_soft = memo(lambda note, seconds, vel: ms.organ(note, seconds, "soft") * vel)
org_bright = memo(lambda note, seconds, vel: ms.organ(note, seconds, "bright") * vel)
clav = memo(lambda note, seconds, vel, *_: ms.clavinet(note, seconds, vel))
vib = memo(lambda note, seconds, vel, *_: ms.vibes(note, seconds, vel))
flt = memo(lambda note, seconds, vel, *_: ms.flute(note, seconds, vel))
strs = memo(lambda note, seconds, vel: ms.strings(note, seconds, vel))
section = memo(lambda notes, seconds, vel, fall: ms.horn_section(notes, seconds, vel, fall))


def under(note, voicing):
    """The tones of the chord below a note, for the other players of the section. So the section always fits the chord."""
    tones, found = {v % 12 for v in voicing}, []
    for low in range(note - 3, note - 17, -1):
        if low % 12 in tones and (not found or found[-1] - low >= 3) and (note - low) % 12 not in (1, 11):
            found.append(low)
    return tuple(found[:3])


def brass(song, bus, bar, text, voicing, gain, fall_last=0.0, key="horns"):
    """A tune for the horn section, with the tones of a chord below it."""
    notes = line(text)
    for i, (step, length, note, vel, slide) in enumerate(notes):
        fall = fall_last if i == len(notes) - 1 else 0.0
        seconds = length * song.step / SR * (0.92 if length < 1 or length > 2 else 0.8)
        bus.put(song.at(bar, step, 0.003, key), section((note, *under(note, voicing)), seconds, vel, fall), gain)


def power(notes, seconds, mute=0.0, gain=11.0, seed=0, bend=None):
    """Electric guitar through an amplifier. Two takes, left and right."""
    sides = []
    for side in range(2):
        x = sum(ms.pluck(n, seconds, 3.2, 0.93, 0.12 + 0.03 * side, 0.8, (seed, side, k), bend, mute) * (1.0 if k == 0 else 0.8)
                for k, n in enumerate(notes))
        sides.append(ms.fade(ms.amp(x, gain * (1 - 0.35 * mute), 2400 + 500 * side), 0.0005, 0.02))
    return np.stack([sides[0] + 0.18 * sides[1], sides[1] + 0.18 * sides[0]], 1) * 0.8


riffing = memo(lambda notes, seconds, mute: power(notes, seconds, mute))


def wah_chop(song, bus, bar, text, voicing, gain, pan=0.5, key="wah"):
    """Damped sixteenths of a clean guitar through a pedal that opens and closes."""
    for step, vel in hits(text):
        ghost = vel < 0.5
        seconds = song.step / SR * (0.5 if ghost else 0.95)
        clip = _chop(tuple(voicing), seconds, ghost, step % 4 / 4)
        bus.put(song.at(bar, step, 0.0025, key), clip, gain * vel, pan)


def _chop_new(voicing, seconds, ghost, place):
    x = sum(np.roll(ms.pluck(n, seconds + 0.03, 1.2, 0.95, 0.1, 0.9, ("chop", i), None, 0.95 if ghost else 0.25), i * 90)
            for i, n in enumerate(voicing))
    u = np.linspace(0, 1, len(x))
    x = ms.sweep(x, 700 + 1700 * np.sin(np.pi * (0.25 + 0.6 * u) + place), 2.6, "band") + 0.25 * ms.highpass(x, 1500)
    return ms.fade(ms.peak(ms.drive(ms.peak(x), 2.0, 0.1)), 0.0005, 0.012)


_chop = memo(_chop_new)


def lead(notes, song, gain=14.0):
    """A solo guitar with bends and vibrato. notes: (step, length, note, bend in semitones at the start, vibrato)."""
    end = max(s + d for s, d, *_ in notes)
    out = Bus(int((end * song.step) + 0.3 * SR), False)
    for i, (step, length, note, bend, vibrato) in enumerate(notes):
        seconds = length * song.step / SR
        t = ms.times(seconds)
        curve = bend * (1 - np.clip(t / 0.11, 0, 1) ** 1.5) + vibrato * 0.45 * np.clip((t - 0.13) / 0.15, 0, 1) * np.sin(ms.TAU * 5.6 * t)
        x = ms.pluck(note, seconds, 5.0, 0.95, 0.2, 0.75, ("lead", i, note), curve)
        # The amplifier holds the tone.
        x = x * ms.compress_gain(x, -34, 5, 0.004, 0.12)
        out.put(song.at(0, step), x, 1.0 / (np.abs(x).max() + 1e-9))
    y = ms.amp(out.x[:, 0], gain, 2100)
    return ms.fade(y, 0.0005, 0.05)


# Track 1: Timber Bounce ------------------------------------------------------------------------------------------------

def timber(song):
    kit = make_kit(song, "bounce")
    voicing = {"Gm9": (58, 62, 65, 69), "C13": (58, 62, 64, 69), "Eb9": (55, 61, 65, 70), "D7": (54, 60, 65, 69), "Cm9": (58, 62, 63, 67),
               "F13": (57, 62, 63, 67), "Bbmaj": (57, 60, 62, 65), "Ebmaj": (55, 58, 62, 65), "Dm7": (57, 60, 65, 69)}
    main = ("Gm9", "Gm9", "C13", "C13", "Gm9", "Gm9", "Eb9", "D7")
    other = ("Cm9", "F13", "Bbmaj", "Ebmaj", "Cm9", "Dm7", "Ebmaj", "D7")
    form = main + main + other + main
    # Bars 0 to 7: groove. 8 to 15: the horn tune. 16 to 23: other chords. 24 to 31: everything.
    dry, bass_notes = song.bus(), []
    kicks = ("9.....4. .87.....", "9......6 ..8..5..", "9.....4. .87....3", "9..5...6 ..8.....")
    snares = ("....9... ....9...", "....9... ....9..2", "....9... ....9...", "....9... ....9.r.")
    ghosts = (".......3 ..2.....", "..2....3 .2......", ".......3 ..2...3.", "..2....2 .3......")
    hats = ("7.5.7.53 7.5.735.", "7.5.735. 7.5.7.5.")
    low = {"G": ("G1! . . G1, . . Bb1 ~C2 . . D2, . F1 . F#1 .", "G1! . . . . G1, . F1 . . G1 - . Bb1, ~C2 ."),
           "C": ("C2! . . C2, . . Bb1 . . G1 ~Bb1 - C2, . . .", "C2! . . . E2 . ~G2 . . E2, . C2, . Bb1 . A1"),
           "Eb": ("Eb2! . . Eb2, . . Db2 . . Bb1 . Db2 ~Eb2 - . .",) * 2,
           "D": ("D2! . . D2, . . C2 . . A1 . C2, . D2 ~F#1 .",) * 2,
           "F": ("F1! . . F1, . . A1 . . C2 . . D2, . C2 .",) * 2, "Bb": ("Bb1! . . Bb1, . . A1 . . F1 . . G1 - A1 .",) * 2}
    for bar, chord in enumerate(form):
        lift = 16 <= bar < 24
        drums(song, kit, {"": dry}, bar, {
            "K": kicks[bar % 4] if bar % 8 != 7 else "9.....4. .8......", "S": snares[bar % 4] if bar % 8 != 7 else "....9... ....8.68",
            "G": ghosts[bar % 4], "H": hats[bar % 2] if not lift else "7...7... 7...7...", "O": "......5. ........" if bar % 4 == 3 else ""})
        if bar % 8 == 0 and bar:
            drums(song, kit, {"": dry}, bar, {"C": "5"})
        root = {"Gm9": "G", "C13": "C", "Eb9": "Eb", "D7": "D", "Cm9": "C", "F13": "F", "Bbmaj": "Bb", "Ebmaj": "Eb", "Dm7": "D"}[chord]
        for step, length, note, vel, slide in line(low[root][bar % 2]):
            if (chord, note) in (("Cm9", 40), ("Dm7", 30)):
                note -= 1  # The third of a minor chord.
            a = int(song.at(bar, step))
            bass_notes.append((a, int(length * song.step * 1.02), note, vel, slide))
    beat = drum_glue(dry.x, True)
    bass = ms.bass_line(bass_notes, song.n, "round")
    dust = ms.crackle(song.n, song.name, 5.0)

    keys, organs, horns, clavs = song.bus(), song.bus(), song.bus(), song.bus()
    tune_a = (". . D5 - . F5, . D5 . C5, . Bb4 ~C5 - - .", ". . . . . . G4, . Bb4, . C5 - . D5, . .",
              ". . D5 - . F5, . D5 . E5, . D5 C5 - - .", ". . . . . . A4, . C5, . D5 - - - . .")
    for bar, chord in enumerate(form):
        v = voicing[chord]
        chords(song, keys, bar, v, ((0, 2.6, 0.72), (6.0, 1.4, 0.5), (10, 3.2, 0.62)) if bar % 2 == 0 else ((2, 1.0, 0.55), (6, 3.0, 0.66), (13, 1.2, 0.5)),
               ep, 0.20, 0.004, "keys", 0.42)
        if 8 <= bar < 16 or bar >= 24:
            chords(song, organs, bar, [n + 12 for n in v[1:]], ((2, 0.8, 0.8), (7, 0.7, 0.7), (10, 0.8, 0.8)), org, 0.16, key="org")
            if bar % 8 < 4:
                brass(song, horns, bar, tune_a[bar % 4], v, 0.34, 2.5 if bar % 4 == 3 else 0.0)
            elif bar % 8 == 6:
                brass(song, horns, bar, "Db5, . . Db5, . . . . . . . . . . . .", v, 0.32)
            elif bar % 8 == 7:
                brass(song, horns, bar, ". . . . C5, . C5, . . . F5! - - - . .", v, 0.32, 4.0)
        if bar < 8 or 16 <= bar < 24:
            base = {"Gm9": "G3, . . Bb3, . C4 . G3, . . F3, . G3, . . .", "C13": "G3, . . Bb3, . C4 . G3, . . E3, . G3, . Bb3, .",
                    "Eb9": "G3, . . Bb3, . Db4 . G3, . . Eb3, . G3, . . .", "D7": "F#3, . . A3, . C4 . F#3, . . D3, . F#3, . A3, .",
                    "Cm9": "G3, . . Bb3, . C4 . G3, . . Eb3, . G3, . . .", "F13": "A3, . . C4, . D4 . A3, . . F3, . A3, . . .",
                    "Bbmaj": "F3, . . A3, . Bb3 . F3, . . D3, . F3, . . .", "Ebmaj": "G3, . . Bb3, . D4 . G3, . . Eb3, . G3, . . .",
                    "Dm7": "A3, . . C4, . D4 . A3, . . F3, . A3, . . ."}[chord]
            tune(song, clavs, bar, line(base), clav, 0.30, "clav", 0.62)
        if 16 <= bar < 24:
            chords(song, organs, bar, v, ((0, 14.5, 0.5),), org_soft, 0.15, key="orgpad")
    wah = ms.sweep(clavs.x.mean(1), 900 + 900 * np.sin(ms.TAU * (song.bars * 2) * np.arange(song.n) / song.n) ** 2, 1.6, "band")
    clavs = clavs.x * 0.5 + np.stack([wah * 0.8, wah], 1)
    turning = ms.rotor(organs.x.mean(1), round(6.3 * song.n / SR) * SR / song.n) * 0.55
    horns = horns.x + ms.convolve(horns.x, ms.room(0.7, 0.6, 0.012, 2), True) * 0.10
    trem = 1 + 0.18 * np.sin(ms.TAU * round(4.6 * song.n / SR) * np.arange(song.n) / song.n)
    keys = ms.highpass(keys.x * np.stack([trem, 2 - trem], 1), 140)
    melody = blend((keys, 0), (turning, -1.5), (horns, 1.5), (ms.highpass(clavs, 180), -1))
    melody += ms.echo(ms.highpass(melody, 400), song.beat * 0.75 / SR, 0.3, True) * 0.10

    perc, chop, stabs = song.bus(), song.bus(), song.bus()
    for bar, chord in enumerate(form):
        v = voicing[chord]
        drums(song, kit, {"": perc}, bar, {"Y": "....8... ....8...", "X": "63536353 63536353", "Q": "6..5..4. ..5.....", "W": ".......5 ....6..4",
                                          "Z": "..5..... 6.......", "R": "6...6.4. 6...6.4." if bar >= 16 else ""})
        wah_chop(song, chop, bar, ("8.2282.2 8.22.28.", "8.22.28. 2282.2.2")[bar % 2], [n + 5 for n in v[:3]] if chord == "Gm9" else v[1:], 0.27, 0.30)
        if bar % 4 == 3 or 16 <= bar < 24:
            brass(song, stabs, bar, ("D5!, . . . . . D5, . . . . . . . . ." if bar % 4 != 3 else ". . . . . . D5, . . D5, . . D5! - . .").replace(
                "D5", {"Gm9": "D5", "C13": "E5", "Eb9": "Db5", "D7": "C5", "Cm9": "Eb5", "F13": "D5", "Bbmaj": "D5", "Ebmaj": "D5", "Dm7": "F5"}[chord]), v, 0.30, 3.0 if bar % 4 == 3 else 0.0)
    energy = blend((perc.x, 0), (ms.highpass(chop.x, 300), 0.5), (stabs.x, 1))
    energy += ms.convolve(ms.highpass(energy, 300), ms.room(0.6, 0.6, 0.01, 7), True) * 0.08

    heavy, high, more = song.bus(), song.bus(), song.bus()
    roots = {"Gm9": 43, "C13": 48, "Eb9": 39, "D7": 38, "Cm9": 48, "F13": 41, "Bbmaj": 46, "Ebmaj": 39, "Dm7": 38}
    for bar, chord in enumerate(form):
        v, r0 = voicing[chord], roots[chord]
        five = (r0, r0 + 7, r0 + 12)
        for step, length, mute in ((0, 2.6, 0), (3, 0.9, 0.8), (4, 0.9, 0.8), (6, 1.6, 0), (10, 2.2, 0), (13, 0.9, 0.8), (14, 1.8, 0)) if bar % 2 == 0 else (
                (0, 3.6, 0), (4, 0.9, 0.8), (5, 0.9, 0.8), (7, 2.6, 0), (10, 0.9, 0.8), (11, 0.9, 0.8), (12, 3.6, 0)):
            heavy.put(song.at(bar, step, 0.002, "heavy"), riffing(five if not mute else five[:2], length * song.step / SR, mute), 0.25)
        drums(song, kit, {"": more}, bar, {"K": "..5....5 ...5....", "O": "..6...6. ..6...6.", "G": ".4.4..4. .4.4..4.", "T3": "" if bar % 4 != 3 else "........ ....56.7",
                                          "C": "7" if bar % 4 == 0 else ""}, 0.75)
        if bar % 4 in (0, 1):
            brass(song, high, bar, ("G5! - . F5, G5 - . D5, . F5, . D5 - - . .", ". . Bb5, . G5 - . F5, . D5, . F5 ~G5 - - .")[bar % 2] if chord in ("Gm9", "Eb9") else
                  ("G5! - . E5, G5 - . D5, . E5, . D5 - - . .", ". . A5, . G5 - . E5, . D5, . E5 ~G5 - - .")[bar % 2] if chord == "C13" else
                  "G5! - . . F5 - . . D5 - . . C5 - . .", v, 0.24, 2.0 if bar % 2 else 0.0)
    rush = blend((heavy.x, -1.5), (high.x, 1), (drum_glue(more.x, True, 1.6, 0.5, 0.14), -1))
    rush += ms.convolve(ms.highpass(rush, 400), ms.room(0.8, 0.6, 0.012, 2), True) * 0.08
    return {"base": (beat, 1.0, bass, 0.52, dust, 0.8), "melody": (melody,), "energy": (energy,), "rush": (rush,)}, kit


# Track 2: Blue Vault -----------------------------------------------------------------------------------------------------

def vault(song):
    kit = make_kit(song, "dusty")
    voicing = {"Cm9": (58, 62, 63, 67), "Abmaj": (55, 58, 60, 63), "Fm9": (56, 60, 63, 67), "Dm7b5": (53, 56, 60, 62), "G7b9": (53, 56, 59, 62),
               "Bb13": (56, 60, 62, 67), "Ebmaj": (55, 58, 62, 65), "G7#5": (53, 59, 63, 69)}
    one = ("Cm9", "Cm9", "Abmaj", "Abmaj", "Fm9", "Fm9", "Dm7b5", "G7b9")
    two = ("Abmaj", "Bb13", "Cm9", "Cm9", "Abmaj", "Bb13", "Ebmaj", "G7#5")
    form = one + one + two + one
    dry, bass_bus = song.bus(), song.bus()
    kicks = ("9....6.. ..8.....", "9......5 .78.....", "9....6.. ..8..4..", "9.4....6 ..8.....")
    walk = {"Cm9": ("C2! - - . . G1, . Bb1 . . C2, . Eb2 - . .", "C2! - . C2, . . Eb2 - . . F2, . Eb2 . C2 ."),
            "Abmaj": ("Ab1! - - . . Eb2, . C2 . . Ab1, . G1 - . .", "Ab1! - . Ab1, . . C2 - . . Eb2, . D2 . C2 ."),
            "Fm9": ("F1! - - . . C2, . Eb2 . . F2, . C2 - . .", "F1! - . F1, . . Ab1 - . . C2, . Bb1 . Ab1 ."),
            "Dm7b5": ("D2! - - . . Ab1, . C2 . . D2, . F2 - . .",) * 2, "G7b9": ("G1! - - . . D2, . F2 . . G1, . B1 - . .",) * 2,
            "Bb13": ("Bb1! - - . . F2, . D2 . . Bb1, . B1 - . .",) * 2, "Ebmaj": ("Eb2! - - . . Bb1, . G1 . . Eb2, . D2 - . .",) * 2,
            "G7#5": ("G1! - - . . Eb2, . F2 . . G1, . B1 - . .",) * 2}
    walker = memo(lambda note, seconds, vel, slide: ms.string_bass(
        note, seconds, vel, "finger", None if not slide else np.linspace(-2, 0, int(0.06 * SR)).tolist() + [0.0] * int(3 * SR), note))
    for bar, chord in enumerate(form):
        drums(song, kit, {"": dry}, bar, {"K": kicks[bar % 4], "S": "....9... ....9..." if bar % 8 != 7 else "....9... .3..9.47",
                                         "G": ("..2....4 .3.....2", ".......3 ..2...4.")[bar % 2], "H": ("7.4.7.4. 7.4.7.43", "7.4.7.43 7.4.7.4.")[bar % 2],
                                         "O": "........ ......4." if bar % 4 == 1 else "", "C": "4" if bar in (8, 16, 24) else ""}, loose=0.0032)
        tune(song, bass_bus, bar, line(walk[chord][bar % 2]), walker, 0.9, "walk", loose=0.003)
    beat = drum_glue(dry.x, True, 1.6, 0.55, 0.10, 0.28)
    beat = ms.shelf(beat, 7500, -1.0)
    dust = ms.crackle(song.n, song.name, 14.0)

    keys, bells, wind = song.bus(), song.bus(), song.bus()
    calls = {0: ". . G5 - . Eb5 D5 . C5 - - - . . . .", 1: ". . . . . . . . G4, . Bb4 . C5 - - -", 2: ". . G5 - . F5 Eb5 . C5 - - - . . . .", 3: ". . . . Eb5 - . D5 . C5 . G4 - - - -",
             4: ". . Ab5 - . G5 F5 . C5 - - - . . . .", 5: ". . . . . . . . C5, . Eb5 . F5 - - -", 6: ". . F5 - . D5 C5 . Ab4 - - - . . . .", 7: ". . . . D5 - . F5 . Ab5 . G5 - - - -"}
    airs = {0: "Eb5 - - - - . D5 C5 - - . . G4 - - -", 1: "F5 - - - - . D5 Bb4 - - . . . . . .", 2: "G5 - - - - . F5 Eb5 - - . . D5 - C5 -", 3: "Eb5 - - - - - - - . . . . . . . .",
            4: "Eb5 - - - - . D5 C5 - - . . Eb5 - - -", 5: "F5 - - - - . G5 Ab5 - - . . F5 - - -", 6: "G5 - - - - - . . Bb5 - - - G5 - - -", 7: "F5 - - - Eb5 - - - B4 - - - - - . ."}
    for bar, chord in enumerate(form):
        v = voicing[chord]
        chords(song, keys, bar, v, ((0, 5.5, 0.62), (7, 2.0, 0.42), (10, 5.0, 0.52)) if bar % 2 == 0 else ((0, 3.0, 0.55), (5, 4.0, 0.5), (13, 2.6, 0.45)), ep, 0.22, 0.011, "keys")
        if bar < 16 or bar >= 24:
            if bar >= 4:
                tune(song, bells, bar, line(calls[bar % 8]), vib, 0.34, "bells", 0.64, 0.006)
        else:
            tune(song, wind, bar, line(airs[bar % 8]), flt, 0.46, "wind", 0.40, 0.008)
        if bar >= 24:
            tune(song, wind, bar, line(calls[bar % 8]), lambda n, s, vel, sl: flt(n - 12, s, vel), 0.24, "wind", 0.40, 0.012)
    wow = np.arange(song.n) + 26 * np.sin(ms.TAU * round(0.55 * song.n / SR) * np.arange(song.n) / song.n) + 7 * np.sin(ms.TAU * round(3.1 * song.n / SR) * np.arange(song.n) / song.n)
    pan = 0.24 * np.sin(ms.TAU * round(4.2 * song.n / SR) * np.arange(song.n) / song.n)
    # The chords come from an old record: a small change of the pitch and few high tones.
    warm = ms.lowpass(ms.highpass(keys.x, 130), 5200, 1)
    warm = np.stack([np.interp(wow % song.n, np.arange(song.n + 1), np.append(warm[:, c], warm[0, c])) for c in range(2)], 1)
    warm = warm * np.stack([1 + pan, 1 - pan], 1)
    tunes = blend((bells.x, 0), (wind.x, 0))
    melody = blend((warm, 0)) + tunes + ms.convolve(tunes + 0.3 * warm, ms.room(1.6, 0.6, 0.02, 5), True) * 0.20 + ms.echo(tunes, song.beat * 0.75 / SR, 0.42, True) * 0.22

    perc, silk, mute = song.bus(), song.bus(), song.bus()
    for bar, chord in enumerate(form):
        v = voicing[chord]
        drums(song, kit, {"": perc}, bar, {"R": "7..45.7. .4.57.4.", "X": "6.4.6.4. 6.4.6.4.", "P": "....6... ....6...", "V": "..5..... .5....5.",
                                          "Q": ".....5.. ....5...", "W": "........ ..6....."}, loose=0.003)
        chords(song, silk, bar, [n + 12 for n in v], ((0, 1.7, 0.8), (3, 0.8, 0.7), (6, 1.8, 0.8), (10, 5.0, 0.7)) if bar % 2 == 0 else ((2, 1.0, 0.7), (4, 1.0, 0.7), (7, 8.5, 0.75),), strs, 0.62, key="silk")
        if bar % 4 == 3 or 16 <= bar < 24:
            top = {"Cm9": "Eb5", "Abmaj": "Eb5", "Fm9": "C5", "Dm7b5": "D5", "G7b9": "D5", "Bb13": "D5", "Ebmaj": "D5", "G7#5": "Eb5"}[chord]
            brass(song, mute, bar, f". . {top}, . . {top}, . . . . {top} - - . . .", v, 0.36, 2.0)
    energy = blend((perc.x, 0.5), (silk.x, -0.5), (mute.x, 0))
    energy += 0.10 * ms.convolve(ms.highpass(energy, 300), ms.room(1.6, 0.6, 0.02, 5), True)

    break_, big, deep, roll = song.bus(), song.bus(), [], song.bus()
    roots = {"Cm9": 36, "Abmaj": 32, "Fm9": 29, "Dm7b5": 38, "G7b9": 31, "Bb13": 34, "Ebmaj": 39, "G7#5": 31}
    for bar, chord in enumerate(form):
        v = voicing[chord]
        drums(song, kit, {"": break_}, bar, {"K": "...6..6. ......6.", "S": "....6... ....6...", "G": ".4.3.44. .4.3.4.3", "B": "7...7... 7...7...", "O": "..7...7. ..7...7.",
                                            "C": "8" if bar % 4 == 0 else "", "T2": "........ ......56" if bar % 4 == 3 else "", "T3": "........ .......7" if bar % 4 == 3 else ""}, 0.8, 0.003)
        for step, length, note, vel, slide in line(walk[chord][bar % 2]):
            deep.append((int(song.at(bar, step)), int(length * song.step), note + 12, vel, slide))
        chords(song, roll, bar, [n + 12 for n in v[1:]], ((0, 3.6, 0.8), (6, 1.0, 0.8), (8, 2.6, 0.7), (14, 1.6, 0.9)), org, 0.17, key="roll")
        top = {"Cm9": "G5", "Abmaj": "G5", "Fm9": "Ab5", "Dm7b5": "F5", "G7b9": "F5", "Bb13": "F5", "Ebmaj": "G5", "G7#5": "G5"}[chord]
        brass(song, big, bar, f"{top}! - - . . {top}, . {top} - . . . {top}, . . ." if bar % 2 == 0 else f". . {top}, . {top} - - - . . {top}, . {top} - - .", v, 0.33, 1.5 if bar % 2 else 0.0)
    growl = ms.highpass(ms.bass_line(deep, song.n, "acid"), 130)
    turning = ms.rotor(roll.x.mean(1), round(6.6 * song.n / SR) * SR / song.n) * 0.5
    rush = blend((drum_glue(break_.x, True, 1.7, 0.6, 0.12), 0), (big.x, 1.5), (turning, -1.5), (np.stack([growl, growl], 1), -5))
    rush += 0.08 * ms.convolve(ms.highpass(rush, 400), ms.room(1.1, 0.6, 0.015, 6), True)
    return {"base": (beat, 1.0, bass_bus.x, 0.62, dust, 1.0), "melody": (melody,), "energy": (energy,), "rush": (rush,)}, kit


# Track 3: Stone Breaker -----------------------------------------------------------------------------------------------------

def stone(song):
    kit = make_kit(song, "stone")
    # Bars 0 to 7: riff. 8 to 15: riff with organ. 16 to 23: climb. 24 to 31: riff. 32 to 39: climb with the solo guitar.
    riff = ("E", "E", "G", "A", "E", "E", "C", "B")
    climb = ("C", "D", "E", "E", "C", "D", "G", "B")
    form = riff + riff + climb + riff + climb
    root = {"E": 28, "G": 31, "A": 33, "C": 36, "D": 38, "B": 35}
    minor = {"E": (52, 55, 59, 62), "G": (55, 59, 62, 66), "A": (52, 57, 60, 67), "C": (52, 55, 59, 64), "D": (54, 57, 60, 64), "B": (51, 57, 62, 66)}
    dry, bass_bus = song.bus(), song.bus()
    kicks = ("9..6.... ..98....", "9......7 ..9..5..", "9..6.... ..98...4", "9.7....6 ..9.....")
    snares = ("....9... ....9...", "....9..4 ....9...", "....9... ....9..5", "....9... ..4.9.6.")
    ghosts = ("..3....4 .3....3.", ".3...3.. .4....3.", "..3....4 .3...3..", ".....3.4 .3......")
    hats = ("8.6.8.6. 8.6.8.6.", "8.6.8.64 8.6.8.6.")
    pick = memo(lambda note, seconds, vel, slide: ms.string_bass(
        note, seconds, vel, "pick", None if not slide else np.linspace(-3, 0, int(0.05 * SR)).tolist() + [0.0] * int(3 * SR), note))
    for bar, chord in enumerate(form):
        r0 = root[chord]
        up = 12 if r0 < 34 else 0
        drums(song, kit, {"": dry}, bar, {"K": kicks[bar % 4], "S": snares[bar % 4] if bar % 8 != 7 else "....9..5 ..7.7677", "G": ghosts[bar % 4], "H": hats[bar % 2],
                                         "O": "........ ......7." if bar % 2 else "", "C": "6" if bar % 8 == 0 and bar else ""}, loose=0.0018)
        lines = [[0, 1.8, r0, 1.0, False], [3, 0.6, r0, 0.8, False], [5, 0.8, r0 + 10, 0.8, False], [6, 1.5, r0 + 12, 0.9, True], [10, 1.6, r0, 0.95, False],
                 [13, 0.6, r0 + 7, 0.8, False], [14, 1.4, r0 + 10, 0.85, False]] if bar % 2 == 0 else [
                 [0, 1.8, r0, 1.0, False], [3, 0.6, r0, 0.8, False], [4, 0.6, r0, 0.7, False], [7, 1.6, r0 + 7, 0.9, False], [10, 0.8, r0, 0.95, False], [11, 0.8, r0 + 3 if chord in "EAB" else r0 + 4, 0.8, False],
                 [12, 1.6, r0 + 5, 0.9, True], [14, 1.6, r0 + 7, 0.85, False]]
        if chord in "GCD":  # Major chords: no tone outside the scale of E minor.
            lines = [[s, d, {10: 9, 3: 4}.get(n - r0, n - r0) + r0, v, sl] for s, d, n, v, sl in lines]
        tune(song, bass_bus, bar, lines, pick, 0.9, "pick", loose=0.0015)
    beat = drum_glue(dry.x, True, 1.9, 0.7, 0.16, 0.45)
    dust = ms.crackle(song.n, song.name, 3.0)

    guitar, organs, slide = song.bus(), song.bus(), song.bus()
    crunch = memo(lambda notes, seconds, mute: power(notes, seconds, mute, 5.0))
    figure = (((0, 1.6, 0, 0), (2, 0.7, 0, 1), (3, 1.4, 10, 0), (5, 0.7, 0, 1), (6, 2.4, 7, 0), (10, 1.4, 3, 0), (12, 0.7, 0, 1), (13, 2.4, 5, 0)),
              ((0, 1.6, 0, 0), (2, 0.7, 0, 1), (3, 1.4, 12, 0), (5, 0.7, 0, 1), (6, 1.4, 10, 0), (8, 2.6, 7, 0), (12, 0.7, 0, 1), (13, 1.4, 3, 0), (15, 0.8, 2, 0)))
    for bar, chord in enumerate(form):
        r0 = 40 if chord == "E" else root[chord] + 12
        if chord == "E":
            for step, length, shift, mute in figure[bar % 2]:
                note = r0 + shift
                notes = (note, note + 7) if shift in (0, 5, 7) and not mute else (note,) if mute else (note, note + 12)
                guitar.put(song.at(bar, step, 0.002, "riff"), crunch(notes, length * song.step / SR, 0.9 * mute), 0.30)
        else:
            for step, length, mute in ((0, 2.4, 0), (3, 0.7, 1), (4, 0.7, 1), (6, 3.4, 0), (10, 1.6, 0), (12, 0.7, 1), (13, 2.6, 0)):
                guitar.put(song.at(bar, step, 0.002, "riff"), crunch((r0,) if mute else (r0, r0 + 7, r0 + 12), length * song.step / SR, 0.9 * mute), 0.28)
        if bar >= 8:
            chords(song, organs, bar, [n + 12 for n in minor[chord]], ((0, 1.0, 0.8), (3, 1.0, 0.7), (6, 2.6, 0.85), (11, 1.0, 0.7), (14, 1.0, 0.8)) if bar < 16 or 24 <= bar < 32
                   else ((0, 7.0, 0.7), (8, 5.5, 0.75), (14, 1.5, 0.85)), org, 0.15, key="org")
        if bar % 8 in (1, 5) and 8 <= bar < 32:
            brass(song, slide, bar, ". . . . . . . . . . G5, . ~A5 . B5, .", minor[chord], 0.27)
    turning = ms.rotor(organs.x.mean(1), round(6.8 * song.n / SR) * SR / song.n, 3.0) * 0.6
    solo = song.bus()
    # The solo guitar in the last part. A tune in the scale of E minor.
    phrases = (((0, 5, 76, -2, 1), (6, 2, 79, 0, 0), (8, 2, 76, 0, 0), (10, 5, 74, 0, 1)), ((0, 3, 78, -2, 0), (4, 3, 74, 0, 0), (8, 7, 69, 0, 1)),
               ((2, 2, 71, 0, 0), (4, 2, 74, 0, 0), (6, 9, 76, -2, 1)), ((2, 1, 83, 0, 0), (3, 1, 81, 0, 0), (4, 2, 79, 0, 0), (6, 2, 76, 0, 0), (8, 7, 74, -2, 1)),
               ((0, 5, 79, -2, 1), (6, 2, 83, 0, 0), (8, 2, 79, 0, 0), (10, 5, 76, 0, 1)), ((0, 3, 81, -2, 0), (4, 3, 78, 0, 0), (8, 7, 74, 0, 1)),
               ((0, 2, 74, 0, 0), (2, 2, 79, 0, 0), (4, 11, 83, -2, 1)), ((0, 6, 78, -1, 1), (6, 2, 81, 0, 0), (8, 7.5, 75, 0, 1)))
    for k, phrase in enumerate(phrases):
        solo.put(song.at(32 + k, 0), lead(phrase, song), 0.40, 0.56)
    sing = blend((solo.x, 2.5))
    melody = blend((guitar.x, 0), (turning, -2), (slide.x, 0)) + sing
    melody += ms.convolve(ms.highpass(melody, 300), ms.room(0.9, 0.6, 0.014, 9), True) * 0.08 + ms.echo(sing, song.beat * 0.75 / SR, 0.35, True) * 0.22

    perc, chop, horns = song.bus(), song.bus(), song.bus()
    for bar, chord in enumerate(form):
        drums(song, kit, {"": perc}, bar, {"E": "7...5... 7...5..." if bar % 16 < 8 else "", "Y": "..7...7. ..7...7.", "X": "64546454 64546454", "B": "" if bar % 16 < 8 else "7.4.7.4. 7.4.7.4.",
                                          "Q": "..5..... .6..5...", "W": "......6. ......5.", "A": "....6... ....6..."}, loose=0.002)
        wah_chop(song, chop, bar, ("82.282.2 82.28.28", ".282.28. 2.82.282")[bar % 2], [n + 7 for n in (52, 55, 59)] if chord == "E" else minor[chord][1:], 0.27, 0.72)
        top = {"E": "G5", "G": "G5", "A": "A5", "C": "G5", "D": "F#5", "B": "F#5"}[chord]
        if bar % 8 in (2, 3, 6, 7) or 16 <= bar < 24:
            brass(song, horns, bar, f"{top}!, . . {top}, . . {top} - - . . . . . . ." if bar % 2 == 0 else f". . {top}, . . {top}, . . . . {top} - - - . .", minor[chord], 0.30, 3.0 if bar % 2 else 0.0)
    energy = blend((perc.x, 0), (ms.highpass(chop.x, 300), 0), (horns.x, 1.5))
    energy += ms.convolve(ms.highpass(energy, 300), ms.room(0.8, 0.6, 0.012, 7), True) * 0.08

    wall, more, tops = song.bus(), song.bus(), song.bus()
    for bar, chord in enumerate(form):
        r0 = 40 if chord == "E" else root[chord] + (12 if root[chord] < 36 else 0)
        five = (r0, r0 + 7, r0 + 12)
        for step, length, mute in ((0, 3.5, 0), (4, 0.8, 1), (5, 0.8, 1), (6, 3.7, 0), (10, 2.7, 0), (13, 0.8, 1), (14, 1.9, 0)) if bar % 2 == 0 else (
                (0, 5.5, 0), (6, 0.8, 1), (7, 0.8, 1), (8, 1.8, 0), (10, 3.5, 0), (14, 0.8, 1), (15, 0.8, 1)):
            wall.put(song.at(bar, step, 0.0015, "wall"), power_long(five if not mute else five[:2], length * song.step / SR, 0.9 * mute), 0.27)
        drums(song, kit, {"": more}, bar, {"C": "8" if bar % 4 == 0 else "", "O": "7.7.7.7. 7.7.7.7.", "G": "44.44.4. 44.44.44", "K": "..6....6 .....6..", "T1": "........ ....7..." if bar % 4 == 3 else "",
                                          "T2": "........ .....77." if bar % 4 == 3 else "", "T3": "........ .......8" if bar % 4 == 3 else ""}, 0.75, 0.002)
        if bar % 4 in (2, 3):
            tops.put(song.at(bar, 0), section((minor[chord][0] + 24, minor[chord][1] + 24, minor[chord][2] + 24, minor[chord][0] + 12), 7 * song.step / SR, 0.9, 1.0), 0.24)
    rush = blend((wall.x, 0.5), (tops.x, -1), (drum_glue(more.x, True, 1.8, 0.6, 0.15), 0))
    rush += 0.07 * ms.convolve(ms.highpass(rush, 400), ms.room(0.9, 0.6, 0.014, 9), True)
    return {"base": (beat, 1.0, bass_bus.x, 0.60, dust, 0.7), "melody": (melody,), "energy": (energy,), "rush": (rush,)}, kit


power_long = memo(lambda notes, seconds, mute: power(notes, seconds, mute, 16.0, 5))


# Track 4: Lantern Glide ------------------------------------------------------------------------------------------------------

def lantern(song):
    kit = make_kit(song, "night")
    one = ("Am", "Am", "F", "G", "Am", "Am", "Dm", "E7")
    two = ("F", "G", "Em", "Am", "F", "G", "Dm", "E7")
    form = one + one + two + one
    voicing = {"Am": (55, 60, 64, 71), "F": (57, 60, 64, 67), "G": (55, 59, 62, 69), "Dm": (57, 60, 65, 69), "E7": (56, 62, 65, 71), "Em": (55, 59, 62, 66)}
    root = {"Am": 33, "F": 29, "G": 31, "Dm": 38, "E7": 28, "Em": 28}
    dry, low = song.bus(), []
    kicks = ("9..6..7. ....7...", "9..6.... ..8..6..", "9..6..7. ....7..4", "9....6.. 7.8.....")
    for bar, chord in enumerate(form):
        r0 = root[chord]
        drums(song, kit, {"": dry}, bar, {"K": kicks[bar % 4], "S": "....9... ....9..." if bar % 8 != 7 else "....9... ....9.r7", "G": ("......2. .3....2.", ".......3 .2......")[bar % 2],
                                         "H": ("7.547.54 7.547.r4", "7.547.54 7.r47.54")[bar % 2], "O": "..5..... ........" if bar % 2 else "", "C": "5" if bar in (8, 16, 24) else ""}, loose=0.0015)
        notes = ((0, 2.6, 0, 1.0, 0), (3, 1.2, 0, 0.8, 0), (6, 1.7, 12, 0.9, 1), (8, 1.0, 10, 0.75, 0), (12, 1.6, 7, 0.85, 0), (14, 1.8, 10, 0.8, 1)) if bar % 2 == 0 else (
                 (0, 2.6, 0, 1.0, 0), (3, 1.2, 0, 0.8, 0), (7, 1.0, 0, 0.8, 0), (10, 2.0, 7, 0.9, 1), (13, 2.6, 12 if r0 < 36 else 0, 0.85, 1))
        for step, length, shift, vel, slide in notes:
            if shift == 10 and chord == "F":
                shift = 9
            low.append((int(song.at(bar, step)), int(length * song.step), r0 + shift, vel, bool(slide)))
    beat = drum_glue(dry.x, True, 1.5, 0.45, 0.10, 0.3)
    bass = ms.bass_line(low, song.n, "acid")
    dust = ms.crackle(song.n, song.name, 4.0)

    stab, lamp, silk = song.bus(), song.bus(), song.bus()
    # A high plucked tune, as small lights in the dark.
    glow = memo(lambda note, seconds, vel, *_: ms.fade(ms.sweep(ms.epiano(note, seconds, vel) + 0.35 * ms.clavinet(note, seconds + 0.12, vel), 5200.0, 0.8) * 0.9, 0.0005, 0.03))
    lights = {0: "E5, . A5, . . B5, . C6 . . B5, . A5 - . .", 1: ". . E5, . . G5, . A5 . . G5, . E5 - . .", 2: "C5, . A5, . . G5, . E5 . . G5, . A5 - . .", 3: ". . D5, . . G5, . B5 . . A5, . G5 - . .",
              4: "E5, . A5, . . B5, . C6 . . D6, . B5 - . .", 5: ". . C6, . . B5, . A5 . . E5, . G5 - . .", 6: "D5, . A5, . . F5, . D5 . . F5, . A5 - . .", 7: ". . G#5, . . B5, . D6 . . B5, . G#5 - . ."}
    other = {0: "A5 - - . G5, . . E5 - - . C5, . D5 E5 -", 1: "D5 - - . . . B4, . D5 - - . . . . .", 2: "G5 - - . F#5, . . D5 - - . B4, . D5 E5 -", 3: "C5 - - - - - . . . . E5, . G5, . A5 .",
             4: "A5 - - . G5, . . E5 - - . G5, . A5 C6 -", 5: "B5 - - . . . G5, . D5 - - . . . . .", 6: "A5 - - . F5, . . D5 - - . F5, . A5 C6 -", 7: "B5 - - - G#5 - - - E5 - - - . . . ."}
    for bar, chord in enumerate(form):
        v = voicing[chord]
        chords(song, stab, bar, v, ((2, 0.8, 0.75), (5, 0.8, 0.6), (8, 0.9, 0.8), (13, 0.8, 0.6)) if bar % 2 == 0 else ((2, 0.8, 0.75), (6, 0.8, 0.7), (11, 0.9, 0.7), (14, 0.8, 0.6)), org_bright, 0.17, key="stab")
        chords(song, silk, bar, v, ((0, 15.0, 0.55),), strs, 0.42, key="pad")
        tune(song, lamp, bar, line(other[bar % 8] if 16 <= bar < 24 else lights[bar % 8]), glow, 0.30 if bar >= 4 or bar % 2 == 0 else 0.0, "lamp", 0.58, 0.002)
    turning = ms.rotor(stab.x.mean(1), round(5.9 * song.n / SR) * SR / song.n) * 0.62
    glint = blend((lamp.x, 1.5))
    melody = blend((turning, -0.5), (ms.lowpass(silk.x, 2600, 1), -4)) + glint + 0.26 * ms.echo(glint + 0.3 * turning, song.beat * 0.75 / SR, 0.5, True) + 0.12 * ms.convolve(glint, ms.room(1.9, 0.6, 0.02, 11), True)

    perc, short, horns, chop = song.bus(), song.bus(), song.bus(), song.bus()
    for bar, chord in enumerate(form):
        v = voicing[chord]
        drums(song, kit, {"": perc}, bar, {"Y": "..6...6. ..6...6.", "X": "74647464 74647464", "Z": "...6..5. ...6....", "Q": "6....5.. ......5.", "W": "........ 6.5....5", "A": "....7... ....7..."}, loose=0.002)
        chords(song, short, bar, [n + 12 for n in v], [(s, 0.7, vel) for s, vel in hits("8..7..6. 8.7..6..")], strs, 0.95, key="short")
        wah_chop(song, chop, bar, ("2.822.82 2.82.282", "2.82.282 82.2.82.")[bar % 2], v[1:], 0.22, 0.26)
        if bar % 4 == 3 or 16 <= bar < 24:
            top = {"Am": "E5", "F": "F5", "G": "D5", "Dm": "F5", "E7": "D5", "Em": "D5"}[chord]
            brass(song, horns, bar, f". . . . . . {top}, . . {top}, . . {top}! - . .", v, 0.33, 3.0)
    energy = blend((perc.x, 0), (short.x, -0.5), (ms.highpass(chop.x, 300), -2), (horns.x, 0.5))
    energy += 0.10 * ms.convolve(ms.highpass(energy, 300), ms.room(1.2, 0.6, 0.015, 12), True)

    wall, more, tops, saw = song.bus(), song.bus(), song.bus(), []
    for bar, chord in enumerate(form):
        r0 = root[chord] + (12 if root[chord] < 38 else 0)
        drums(song, kit, {"": more}, bar, {"C": "8" if bar % 4 == 0 else "", "K": "......5. ..5....5", "O": "..8...8. ..8...8.", "H": "77777777 77777777", "G": ".4..3.4. .4..3.44", "T1": "........ ....67.." if bar % 4 == 3 else "",
                                          "T3": "........ ......78" if bar % 4 == 3 else ""}, 0.72, 0.0015)
        for step, length, mute in ((0, 2.5, 0), (3, 2.5, 0), (6, 1.7, 0), (8, 0.8, 1), (9, 0.8, 1), (10, 2.5, 0), (13, 2.7, 0)):
            wall.put(song.at(bar, step, 0.0015, "wall"), riffing((r0, r0 + 7, r0 + 12) if not mute else (r0, r0 + 7), length * song.step / SR, 0.9 * mute), 0.24)
        for step, length, note, vel, slide in line(other[bar % 8] if 16 <= bar < 24 else lights[bar % 8]):
            saw.append((int(song.at(bar, step)), int(length * song.step), note, vel, slide))
        if bar % 2 == 0:
            v = voicing[chord]
            tops.put(song.at(bar, 0), section((v[3] + 12, v[2] + 12, v[1] + 12, v[0]), 4.5 * song.step / SR, 0.9, 1.5), 0.27)
    sing = ms.bass_line(saw, song.n, "acid")
    sing = np.stack([sing, np.roll(sing, 610)], 1) * 0.12
    sing = sing + 0.3 * ms.echo(sing, song.beat * 0.75 / SR, 0.4, True)
    rush = blend((wall.x, -0.5), (tops.x, 0.5), (sing, -2.5), (drum_glue(more.x, True, 1.6, 0.5, 0.12), 0))
    rush += 0.08 * ms.convolve(ms.highpass(rush, 400), ms.room(1.2, 0.6, 0.015, 12), True)
    return {"base": (beat, 1.0, bass, 0.46, dust, 0.8), "melody": (melody,), "energy": (energy,), "rush": (rush,)}, kit


# Master -------------------------------------------------------------------------------------------------------------------

# Strength of each stem in LUFS before the last compressor. The kick and the bass lead.
WANTED = {"base": -16.0, "melody": -20.5, "energy": -21.5, "rush": -20.0}


# The share of each band in a finished song of this style, in decibels. The bass and the drums lead, the high tones are soft.
BANDS = ((35, -11.0), (55, -5.5), (90, -4.0), (180, -7.0), (360, -10.0), (720, -12.0), (1400, -13.5), (2800, -15.0), (5600, -17.0), (11000, -21.0))


def tone_curve(x):
    """A soft equaliser curve for the whole mix: half to three quarters of the way to BANDS, at most 5 dB."""
    power = (np.abs(np.fft.rfft(x, axis=0)) ** 2).sum(1)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    now = np.array([10 * np.log10(power[(f >= c / 1.41) & (f < c * 1.41)].sum() + 1e-12) for c, _ in BANDS])
    want = np.array([db for _, db in BANDS])
    miss = (want - want.mean()) - (now - now.mean())
    miss = np.clip(0.75 * miss, -5, 5)
    return miss


def tone(x, curve, wrap=True):
    """Applies tone_curve. Without wrap, there is silence at the end, so that nothing comes back at the start."""
    n = len(x) if wrap else len(x) + SR // 4
    f = np.log(np.maximum(np.fft.rfftfreq(n, 1 / SR), 20))
    # The curve has no corners: a mean over a third of an octave to each side.
    smooth = sum(np.interp(f + d, np.log([c for c, _ in BANDS]), curve) for d in (-0.35, -0.17, 0, 0.17, 0.35)) / 5
    return np.fft.irfft(np.fft.rfft(x, n, axis=0) * 10 ** (smooth / 20)[:, None], n, axis=0)[: len(x)]


def master(parts):
    """Mixes the parts of each stem, then controls all stems with one gain curve. So the full mix has the peaks of a finished
    song, and each stem still fits with the others when it plays alone."""
    stems = {}
    for name, items in parts.items():
        if name == "base":
            beat, beat_gain, bass, bass_gain, dust, dust_gain = items
            bass = bass if bass.ndim == 2 else np.stack([bass, bass], 1)
            bass = bass / np.sqrt((bass ** 2).mean()) * np.sqrt((beat ** 2).mean())
            # The bass makes room for the kick.
            duck = ms.compress_gain(ms.lowpass(beat, 120, 2), -20, 4, 0.004, 0.10, wrap=True)
            x = beat * beat_gain + bass * bass_gain * 1.35 * duck[:, None] + dust * dust_gain * 0.5
            x = x * ms.compress_gain(x, -14, 2.0, 0.02, 0.15, wrap=True)[:, None]
        else:
            x = ms.highpass(items[0], 95 if name != "rush" else 80, 2)
            # Not in the way of kick, snare and bass.
            x = ms.bell(x, 260, -2.0, 0.8)
            x = x * ms.compress_gain(x, -22, 2.2, 0.015, 0.16, wrap=True)[:, None]
        stems[name] = x * 10 ** ((WANTED[name] - loudness(x)) / 20)
    pump = ms.compress_gain(stems["base"], -13, 1.6, 0.006, 0.12, wrap=True)
    for name in ("melody", "energy", "rush"):
        stems[name] = stems[name] * pump[:, None]
    # One equaliser for all stems. The kick, snare and bass are heard the most, so they count as in the normal game.
    curve = tone_curve(stems["base"] + 0.8 * stems["melody"] + 0.5 * (stems["energy"] + stems["rush"]))
    stems = {name: tone(x, curve) for name, x in stems.items()}
    full = sum(stems.values())
    glue = ms.compress_gain(ms.highpass(full, 90), -13, 2.0, 0.02, 0.2, wrap=True)
    # The loudness is measured with the limiter, and the gain moves until it is right.
    gain = 1.0
    for _ in range(5):
        hot = full * glue[:, None] * gain
        held = ms.limit_gain(hot, 0.84, True)
        gain *= 10 ** ((-13.5 - loudness(hot * held[:, None])) / 20)
    held = ms.limit_gain(full * glue[:, None] * gain, 0.84, True)
    return {name: x * (glue * gain * held)[:, None] for name, x in stems.items()}, curve


# Short sounds -----------------------------------------------------------------------------------------------------------------

FILLS = {
    "fill1_a": ({"S": "7.89", "K": "9..."}, 1), "fill1_b": ({"S": "9.r.", "T2": "...8", "K": ".7.."}, 1),
    "fill2_a": ({"S": "9..69..8", "K": "..8..8..", "G": ".4....5.", "T3": ".......9"}, 2),
    "fill2_b": ({"T1": "8.8.....", "T2": "...88...", "T3": "......88", "K": "9....7..", "S": "..7..9.."}, 2),
    "fill2_c": ({"S": "r.r.7878", "K": ".7.7....", "O": "8......."}, 2),
    "fill4_a": ({"K": "9..7..9. ..9.....", "S": "....9..6 9..89.r8", "G": ".34..3.. .4..34..", "O": "..7..... .7......", "T3": "........ .......9"}, 4),
    "fill4_b": ({"S": "9.689.68 9.......", "T1": "........ .88.....", "T2": "........ ...88...", "T3": "........ .....899", "K": "..7...7. 9....7..", "G": ".4...4.. ........"}, 4),
}
SOLOS = {
    "swing": {
        "solo2": {"K": "9..7..9. ...8..7. | 9.6..7.. ..9.....", "S": "....9..5 ..9.9... | ....9.69 ..9r898r", "G": ".34..3.. .3...343 | .3.4...3 .4......",
                  "H": "8.6.8.6. 8.6.8.6. | 8.6.8.6. 8.......", "O": "........ ......7. | ..7..... ........", "T1": "........ ........ | ........ .7......", "C": "8"},
        "solo4": {"K": "9..7..9. ...8..7. | 9.69..7. ..8..8.. | 9..99..7 .9..7..9 | 9.7...7. 9..7....",
                  "S": "....9..5 ..9.9... | ....9..6 9..69.5r | ..9..9.. 9..9..8. | 9.6r.... 99r9r9tt", "G": ".34..3.. .3...343 | .4...34. .34...3. | .3..3.4. ..3.4... | ...3.... ........",
                  "H": "8.6.8.6. 8.6.8.6. | 8.648.6. 8.6.8... | 8.......  8....... | 8....... ........", "O": "........ ......7. | ..7..... ......8. | ....7... ....7... | ........ ........",
                  "T1": "........ ........ | ........ ........ | ........ ........ | ....88.. ........", "T2": "........ ........ | ........ ........ | .......8 ......8. | ......88 ........",
                  "T3": "........ ........ | ........ ........ | ........ .......9 | ........ .......9", "C": "8....... ........ | ........ ........ | 7.......", "B": "........ ........ | ........ ........ | ..6...6. ..6...6."}},
    "break": {
        "solo2": {"K": "9.7...7. ..98...7 | 9..8..8. .9......", "S": "....9..7 .7..9.6. | ..9..9.. 9.99r9rt", "G": ".3.3.34. 3..4.3.4 | .4.3.... .4......", "O": "8...8... 8...8... | 8...8... ........",
                  "H": "..6...6. ..6...6. | ..6...6. ........", "T2": "........ ........ | ........ ..8.....", "C": "8"},
        "solo4": {"K": "9.7...7. ..98...7 | 9..8..7. .8.9..7. | 9.99.... 9.99.... | 9..8..8. .9..9...", "S": "....9..7 .7..9.6. | ....9..7 7..69.r6 | ....9.r8 ....9... | ..9..9.. r.r.r9tt",
                  "G": ".3.3.34. 3..4.3.4 | .4.3..4. ..4...4. | .......4 ........ | .3.3.... ........", "H": "..6...6. ..6...6. | ..6...6. ..6...6. | 8.6.8.6. 8.6.....  | ..6...6. ........",
                  "O": "8...8... 8...8... | 8...8... 8...8... | ........ ........ | 8...8... ........", "T1": "........ ........ | ........ ........ | ........ .....99. | ........ .8......",
                  "T2": "........ ........ | ........ ........ | ........ ......99 | ........ ...8....", "T3": "........ ........ | ........ ........ | ........ ........ | ........ .......9",
                  "C": "8....... ........ | ........ ........ | 7.......", "E": "........ ........ | 7..7..7. ..7..7.."}},
}
# Moves of the hand: first sixteenth, length, seconds of the record, hand, fader.
SHORT = [
    ((0, 1, .24, "push", "open"), (1, 1, -.24, "swing", "open")),
    ((0, 1, .26, "push", "chirp"), (1, 1, -.26, "push", "chirpback"), (2, 1.6, .30, "push", "open")),
    ((0, 2, .42, "drag", "trans4"), (2, 1.5, -.42, "swing", "flare1")),
    ((0, .5, .16, "push", "open"), (.5, .5, -.16, "push", "open"), (1, .5, .16, "push", "open"), (1.5, .5, -.16, "push", "open"), (2, 1.7, .34, "push", "open")),
    ((0, 1.5, .34, "swing", "crab"), (1.5, .5, -.34, "push", "cut"), (2, 1.8, .34, "push", "flare2")),
    ((0, .66, .2, "push", "open"), (.66, .66, .12, "push", "open"), (1.33, .67, .12, "push", "open"), (2, 1.6, -.44, "whip", "open")),
    ((0, 1, .28, "swing", "flare1"), (1, 1, -.28, "swing", "flare1"), (2, 1, .28, "swing", "flare1"), (3, .9, -.28, "swing", "flare1")),
    ((0, 1, .30, "whip", "open"), (1, .34, -.12, "push", "open"), (1.34, .33, .12, "push", "open"), (1.67, .33, -.12, "push", "open"), (2, 1.9, .36, "drag", "trans3")),
    ((0, .75, .22, "push", "open"), (1, .75, .0, "push", "cut"), (1.5, .5, -.22, "push", "cut"), (2, .75, .22, "push", "open"), (3, .8, -.2, "swing", "open")),
    ((0, 1, .25, "push", "crab"), (1, 1, -.25, "push", "crab"), (2, 1.5, .5, "push", "open")),
]
LONG = [
    ((0, 1, .26, "push", "chirp"), (1, 1, -.26, "push", "chirpback"), (2, 1, .26, "push", "chirp"), (3, 1, -.26, "push", "chirpback"),
     (4, 2, .44, "drag", "trans4"), (6, 2, -.44, "swing", "flare2"), (8, 1, .28, "swing", "flare1"), (9, 1, -.28, "swing", "flare1"),
     (10, .5, .14, "push", "open"), (10.5, .5, -.14, "push", "open"), (11, .5, .14, "push", "open"), (11.5, .5, -.14, "push", "open"), (12, 3.6, .75, "push", "open")),
    ((0, 3, .60, "drag", "trans8"), (3, 1, -.30, "swing", "open"), (4, 1.5, .30, "swing", "crab"), (5.5, .5, -.30, "push", "cut"), (6, 1.5, .30, "swing", "crab"),
     (7.5, .5, -.30, "push", "cut"), (8, .66, .2, "push", "open"), (8.66, .67, .1, "push", "open"), (9.33, .67, .1, "push", "open"), (10, 2, -.4, "swing", "flare2"),
     (12, 1, .28, "swing", "flare1"), (13, 1, -.28, "swing", "flare1"), (14, 1.7, -.10, "whip", "open")),
    ((0, 1.5, .40, "push", "open"), (2, 1, -.25, "swing", "flare1"), (3, 1, .25, "swing", "flare1"), (4, .33, .1, "push", "open"), (4.33, .33, -.1, "push", "open"), (4.66, .34, .1, "push", "open"),
     (5, .33, -.1, "push", "open"), (5.33, .33, .1, "push", "open"), (5.66, .34, -.1, "push", "open"), (6, 2, .36, "drag", "trans3"), (8, 1, -.36, "push", "chirpback"), (9, 1, .30, "push", "chirp"),
     (10, 1, -.30, "push", "chirpback"), (11, 1, .30, "push", "chirp"), (12, 2, -.40, "swing", "flare2"), (14, 1.8, .55, "push", "open")),
]
RAIL = [
    tuple((s, 2, (.36 if s % 4 == 0 else -.36), "drag", ("trans4", "trans3", "trans4", "trans2")[s // 2 % 4]) for s in range(0, 16, 2)),
    tuple((s, 1, (.24 if s % 2 == 0 else -.24), "swing", ("flare1", "crab", "trans2", "open")[(s // 2 + s) % 4]) for s in range(16)),
]


def shots(song, kit, base, melody, curve):
    """All short sounds of a track. Returns {name: (sound, length in beats)}. The sound can ring after its length."""
    out, step, sec = {}, song.step, song.step / SR
    minor = {"timber": 55, "vault": 60, "stone": 52, "lantern": 57}[song.name]  # The key tone.
    home = minor % 12
    hall = ms.room(0.55, 0.6, 0.008, 21)

    def beats(text):
        return len(text.replace(" ", "").replace("|", "")) / 4

    def play(pattern, count, tail):
        bus = Bus(int(count * song.beat + tail * SR), False)
        drums(song, kit, {"": bus}, 0, pattern, 1.0, 0.001)
        return tone(drum_glue(bus.x, False, 1.3, 0.35, 0.13, 0.42), curve, False)

    def wet(x, part=0.14):
        x = x if x.ndim == 2 else np.stack([x, x], 1)
        x = np.concatenate([x, np.zeros((int(0.45 * SR), 2))])
        return x + part * ms.convolve(x, hall, False)[: len(x)]

    def key(x, count, level):
        """Sets the loudness in LUFS, so that the sound fits on the stems. A limiter holds the peaks."""
        x = ms.fade(ms.highpass(x, 32), 0.0003, 0.03)
        for _ in range(3):
            x = x * 10 ** ((level - loudness(x)) / 20)
            x = x * ms.limit_gain(x, 0.88)[:, None]
        return x, count

    for name, (pattern, count) in FILLS.items():
        out[name] = key(play(pattern, count, 0.35), count, -13.0)
    feel = "break" if song.name == "stone" else "swing"
    hit = tuple(minor + k for k in (24, 19, 15, 12, 7))
    for name, count in (("solo2", 8), ("solo4", 16)):
        x = play(SOLOS[feel][name], count, 0.5)
        accents = Bus(len(x), False)
        # The horns call at the start of the bars, and the drums answer.
        for bar in range(0, count // 4, 2):
            accents.put(bar * song.bar, section(hit, 1.6 * sec, 1.0, 0.0), 0.42)
        if name == "solo4":
            accents.put(song.at(1, 10), section(hit, 1.0 * sec, 0.9, 0.0), 0.34)
            r = ms.scratch(ms.voice("ia", 45, 0.8, 0.07, song.name), SHORT[1], step, seed=song.name)
            accents.put(song.at(1, 12), ms.peak(r), 0.30)
        accents.put(0, ms.string_bass(minor - 12 if minor - 12 > 38 else minor, 5 * sec, 1.0, "pick"), 0.30)
        out[name] = key(ms.drive(x + wet(accents.x)[: len(x)], 1.1), count, -12.0)

    chord = section(tuple(minor + k for k in (22, 19, 15, 12)), 0.7, 0.9, 0.0).mean(1)
    records = [ms.voice("ia", 45 + home % 5, 1.0, 0.08, song.name), ms.voice("eo", 50 + home % 4, 1.0, 0.0, song.name),
               ms.peak(np.concatenate([chord, np.zeros(2400)])), ms.voice("oa", 41 + home % 5, 1.0, 0.11, song.name)]
    noise = rand("noise", song.name).standard_normal(int(0.8 * SR))
    records.append(ms.peak(ms.sweep(noise, 900 + 2600 * np.abs(np.sin(ms.times(0.8) * 9)), 1.6, "band") * np.exp(-ms.times(0.8) * 2) + 0.3 * np.resize(kit["S"][0], len(noise)) * np.exp(-ms.times(0.8) * 4)))
    order = {"timber": (0, 2, 1, 3, 0, 1, 2, 3, 4, 0), "vault": (1, 0, 3, 2, 1, 0, 3, 1, 4, 2), "stone": (3, 0, 4, 0, 2, 3, 1, 0, 2, 4), "lantern": (0, 1, 2, 0, 3, 1, 4, 2, 0, 3)}[song.name]

    def cut(record, moves, tail, seed):
        x = ms.scratch(np.concatenate([records[record], np.zeros(int(0.4 * SR))]), moves, step, 0.0, (song.name, seed))
        x = np.concatenate([x, np.zeros(int(tail * SR))])
        x = np.stack([x, x], 1) + 0.16 * ms.echo(x, song.step * 2 / SR, 0.3, False)[: len(x)] + 0.10 * ms.convolve(x, hall, False)[: len(x)]
        return x

    for i, moves in enumerate(SHORT):
        count = 1 if max(m[0] + m[1] for m in moves) <= 4 else 2
        out[f"scratch_{i}"] = key(cut(order[i], moves, 0.35, i), count, -14.5)
    for i, moves in enumerate(LONG):
        out[f"long_{i}"] = key(cut((order[0], order[2], order[1])[i], moves, 0.5, 20 + i), 4, -14.0)
    for i, moves in enumerate(RAIL):
        x = cut(4 if i == 0 else order[1], moves, 0.0, 40 + i)[: song.bar]
        grind = Bus(song.bar, False)
        drums(song, kit, {"": grind}, 0, {"H": ("86868686 868686rr", "8688r688 8688r68r")[i], "E" if song.name == "stone" else "Y": "..6...6. ..6...6."}, 1.6)
        x = ms.peak(x, 0.55) + ms.peak(ms.highpass(grind.x, 2500), 0.42)
        out[f"rail_{i}"] = (ms.fade(ms.peak(x, 0.5), 0.0005, 0.004), 4)

    # Answers of the horns, the organ and the guitar. All tones are in the scale of the key.
    scale = {"timber": (0, 3, 5, 7, 10), "vault": (0, 3, 5, 7, 10), "stone": (0, 3, 5, 7, 10), "lantern": (0, 3, 5, 7, 10)}[song.name]

    def degree(k):  # Not too high for the players in the higher keys.
        return minor + (12 if minor < 57 else 0) + 12 * (k // 5) + scale[k % 5]

    def answer(moves, player, tail, gain=1.0):
        bus = Bus(int(max(s + d for s, d, *_ in moves) * step + tail * SR), False)
        for s, d, k, *rest in moves:
            bus.put(song.at(0, s), player(k, d * sec, *rest), gain)
        return bus.x

    def blow(k, seconds, vel=0.9, fall=0.0):
        top = degree(k)
        return section((top, degree(k - 2), degree(k - 4), top - 12), seconds, vel, fall)
    horn_tunes = {"timber": (((0, .8, 2), (1.5, .8, 3), (3, .8, 2), (4, 3.4, 5, 1.0, 3.0)), ((0, .7, 5), (1, .7, 5), (3, .7, 4), (4, .7, 5), (6, .8, 6), (7, 4, 7, 1.0, 5.0))),
                  "vault": (((0, 1.6, 4), (2, .8, 3), (3, 4.5, 5, 0.9, 2.0)), ((0, .8, 3), (2, .8, 4), (3, .8, 5), (5, .8, 4), (6, 5, 6, 1.0, 4.0))),
                  "stone": (((0, .7, 5), (1, .7, 5), (2, .7, 5), (3, 1.6, 6), (5, 3.0, 5, 1.0, 4.0)), ((0, 1.4, 3), (2, 1.4, 4), (4, .7, 5), (5, .7, 5), (7, 4.5, 7, 1.0, 6.0))),
                  "lantern": (((0, .8, 5), (3, .8, 4), (4, .8, 5), (6, 2, 3, 0.9, 3.0)), ((0, .8, 2), (1.5, .8, 3), (3, .8, 4), (4.5, .8, 5), (6, 5, 7, 1.0, 5.0)))}[song.name]
    for letter, moves in zip("ab", horn_tunes):
        count = 2 if max(m[0] + m[1] for m in moves) <= 8 else 3
        out[f"horn_{letter}"] = key(wet(answer(moves, blow, 0.1)), count, -14.0)
    out["horn_hit"] = key(wet(section(hit, 1.5 * sec, 1.0, 1.0), 0.2), 1, -14.0)

    run = [(k * 0.5, 0.55, 9 - k) for k in range(8)] + [(4, 3.2, 2), (4, 3.2, 4), (4, 3.2, 5)]
    if song.name in ("vault", "lantern"):
        run = [(0, 1, 5), (1, 1, 7), (2, 1, 6), (3, 1, 8), (4, .5, 7), (4.5, .5, 6), (5, .5, 5), (5.5, .5, 4), (6, 1.8, 3), (6, 1.8, 5), (6, 1.8, 7)]
    keys = answer(run, lambda k, s, *_: ms.organ(degree(k), s, "bright" if song.name != "vault" else "full"), 0.3).mean(1)
    out["organ"] = key(wet(ms.rotor(keys, 6.9, 2.8)), 2, -15.0)
    licks = {"timber": ((0, 1.5, 5, -2, 0), (1.5, .5, 6, 0, 0), (2, 1, 5, 0, 0), (3, 1, 4, 0, 0), (4, 3.6, 3, -2, 1)), "vault": ((0, 2, 7, -2, 0), (2, 1, 6, 0, 0), (3, 1, 5, 0, 0), (4, 1, 4, 0, 0), (5, 2.8, 5, -2, 1)),
             "stone": ((0, 1, 5, -2, 0), (1, 1, 5, -2, 0), (2, 1, 7, 0, 0), (3, 1, 6, 0, 0), (4, .5, 5, 0, 0), (4.5, .5, 4, 0, 0), (5, 2.9, 5, -2, 1)), "lantern": ((0, 1, 7, 0, 0), (1, 1, 6, 0, 0), (2, 2, 7, -2, 0), (4, 1, 5, 0, 0), (5, 2.8, 4, -2, 1))}[song.name]
    solo = lead([(s, d, degree(k), b, v) for s, d, k, b, v in licks], song, 15)
    x = np.concatenate([solo, np.zeros(int(0.4 * SR))])
    out["guitar"] = key(np.stack([x, np.roll(x, 520)], 1) + 0.2 * ms.echo(x, song.beat * 0.75 / SR, 0.35, False)[: len(x)] + 0.1 * ms.convolve(x, hall, False)[: len(x)], 2, -14.0)

    out["riser"] = key(ms.riser(song.bar / SR, minor, song.name), 4, -20.0)
    # The record stops, or runs back: this is the music of the track itself.
    first = (base + melody)[: song.bar * 2]
    out["backspin"] = key(np.concatenate([ms.spin(first[::-1].copy(), 2 * song.beat / SR, lambda u: 5.5 * (1 - u) ** 1.4 * np.minimum(1, u / 0.06) + 0.02), np.zeros((2400, 2))]), 2, -15.0)
    stop = ms.spin(first, 1.15, lambda u: np.maximum(0.0, 1 - u ** 0.8) ** 1.25)
    thud = Bus(int(1.6 * SR), False)
    thud.put(0, stop, 0.85)
    thud.put(0, ms.boom(1.2, 36), 0.45)
    r = ms.scratch(records[0], ((0, .8, .30, "push", "open"),), step, seed="stop")
    thud.put(int(0.02 * SR), ms.peak(r), 0.35)
    out["powerdown"] = key(thud.x, 4, -15.0)
    big = Bus(int(2.6 * SR), False)
    big.put(0, ms.boom(1.6, ms.hz(home + 24) if home >= 4 else ms.hz(home + 36)), 0.95)
    big.put(0, kit["K"][0], 0.55)
    big.put(0, kit["C"][0], 0.42, 0.45)
    big.put(int(0.002 * SR), kit["S"][1], 0.30)
    out["impact"] = key(big.x + 0.1 * ms.convolve(big.x, ms.room(1.2, 0.5, 0.01, 31), False)[: len(big.x)], 4, -15.0)
    land = Bus(int(1.0 * SR), False)
    land.put(0, kit["K"][1], 0.8)
    land.put(0, ms.boom(0.7, 44), 0.5)
    out["thump"] = key(land.x, 1, -18.0)
    last = Bus(int(4.5 * SR), False)  # The finish: a last chord that rings.
    ring = section(hit, 3.6, 1.0, 0.0)
    last.put(0, ring * np.exp(-ms.times(4.5)[: len(ring)] / 1.1)[:, None], 0.55)
    last.put(0, power((minor - 12 if minor > 52 else minor, minor + 7 - (12 if minor > 52 else 0), minor), 4.0, 0, 9, 3), 0.42)
    last.put(0, kit["C"][1], 0.45)
    last.put(0, kit["K"][0], 0.9)
    last.put(0, ms.string_bass(minor - 12 if minor > 52 else minor - 12 + 12 * (minor - 12 < 40), 3.0, 1.0, "pick"), 0.5)
    x = last.x * np.minimum(1, (4.5 - ms.times(4.5)) / 2.5)[:, None]
    out["finish"] = key(ms.drive(x + 0.16 * ms.convolve(x, ms.room(1.9, 0.6, 0.02, 33), False)[: len(x)], 1.1), 8, -13.0)
    return out


# Files -------------------------------------------------------------------------------------------------------------------------

SONGS = [(Song("timber", "Timber Bounce", 115.2, 32, 0.20, "G minor"), timber), (Song("vault", "Blue Vault", 112.5, 32, 0.24, "C minor"), vault),
         (Song("stone", "Stone Breaker", 112.5, 40, 0.06, "E minor"), stone), (Song("lantern", "Lantern Glide", 120, 32, 0.12, "A minor"), lantern)]


def save(path, x, quality):
    """Writes Ogg Vorbis and reads it again. The number of samples must be the same: the loops and the beats need it.
    libsndfile (soundfile) writes the exact length in the file. The encoder of ffmpeg loses some samples at the end."""
    with soundfile.SoundFile(path, "w", SR, 2, format="OGG", subtype="VORBIS", compression_level=1 - quality / 10) as file:
        for i in range(0, len(x), 4096):
            file.write(np.clip(x[i:i + 4096], -1, 1))
    back = soundfile.read(path)[0]
    if len(back) != len(x):
        raise RuntimeError(f"{path}: {len(back)} samples after decoding, not {len(x)}")
    return back


def make(song, compose, wav=None):
    folder = os.path.join(OUT, song.name)
    os.makedirs(folder, exist_ok=True)
    parts, kit = compose(song)
    stems, curve = master(parts)
    entry = {"name": song.name, "title": song.title, "bpm": song.bpm, "key": song.key, "bars": song.bars, "samples": song.n, "stems": {}, "shots": {}}
    keep = set()
    for name in STEMS:
        x = stems[name]
        # The encoder does not know that this is a loop, so examine the seam.
        for better in (0, 2, 4):
            back = save(os.path.join(folder, f"{name}.ogg"), x, (4.5 if name == "base" else 3.5) + better)
            jump = np.abs(back[0] - back[-1]).max()
            usual = np.abs(np.diff(back, axis=0)).max()
            if jump <= usual:
                break
            print(f"{song.name}/{name}: the seam is {jump:.3f}, usual {usual:.3f}, in the source {np.abs(x[0] - x[-1]).max():.3f}", flush=True)
        if jump > usual:
            raise RuntimeError(f"{song.name}/{name}: a click at the seam ({jump:.3f}, usual {usual:.3f})")
        entry["stems"][name] = {"file": f"{song.name}/{name}.ogg", "samples": song.n, "lufs": round(float(loudness(back)), 1)}
        keep.add(f"{name}.ogg")
    for name, (x, beats) in shots(song, kit, stems["base"], stems["melody"], curve).items():
        save(os.path.join(folder, f"{name}.ogg"), x, 4)
        entry["shots"][name] = {"file": f"{song.name}/{name}.ogg", "samples": len(x), "beats": beats}
        keep.add(f"{name}.ogg")
    for old in os.listdir(folder):
        if old not in keep:
            os.remove(os.path.join(folder, old))
    if wav:
        os.makedirs(wav, exist_ok=True)
        np.save(os.path.join(wav, song.name + ".npy"), np.stack([stems[s] for s in STEMS]).astype(np.float32))
    size = sum(os.path.getsize(os.path.join(folder, f)) for f in os.listdir(folder))
    print(f"{song.title}: {song.bpm} BPM, {song.key}, {song.n / SR:.2f} s, full mix {loudness(sum(stems.values())):.1f} LUFS, {size / 1e6:.1f} MB", flush=True)
    return entry


def main():
    words = sys.argv[1:]
    wav = words[words.index("--wav") + 1] if "--wav" in words else None
    wanted = [w for w in words if w in [s.name for s, _ in SONGS]]
    path = os.path.join(OUT, "manifest.json")
    new = {song.name: make(song, compose, wav) for song, compose in SONGS if not wanted or song.name in wanted}
    old = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as file:
            old = {track["name"]: track for track in json.load(file)["tracks"]}
    tracks = [{**old, **new}[song.name] for song, _ in SONGS if song.name in {**old, **new}]
    with open(path, "w", encoding="utf-8") as file:
        json.dump({"rate": SR, "stems": list(STEMS), "tracks": tracks}, file, indent=1)
        file.write("\n")


if __name__ == "__main__":
    main()
