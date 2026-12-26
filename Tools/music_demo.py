"""Makes one audio file for each track: python Tools/music_demo.py FOLDER [track ...] [--course 1] [--strand S --style N] [--seed 7]

A simulated rider goes down a course, does tricks and falls. MusicMix.h and MusicMixer.h make the music of that ride,
as in the game. It needs numpy, soundfile, a C++20 compiler and ffmpeg (for the MP3 file and the loudness).
"""
import json
import os
import re
import subprocess
import sys
import tempfile

import soundfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MUSIC = os.path.join(ROOT, "Art", "music")
# Strand and style of the rider (MusicRide.h) for each track. Each ride shows other parts of the music.
RIDES = {"timber": ("1", "49"), "vault": ("0", "60"), "stone": ("1", "68"), "lantern": ("0", "9")}


def option(words, name, value):
    if name in words:
        i = words.index(name)
        value = words[i + 1]
        del words[i:i + 2]
    return value


def main():
    words = sys.argv[1:]
    course, strand, style, seed = (option(words, name, value) for name, value in (("--course", "1"), ("--strand", None), ("--style", None), ("--seed", "7")))
    folder, wanted = words[0], words[1:]
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(MUSIC, "manifest.json"), encoding="utf-8") as file:
        tracks = json.load(file)["tracks"]
    with tempfile.TemporaryDirectory() as temp:
        program = os.path.join(temp, "demo")
        subprocess.run(["c++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wshadow", os.path.join(ROOT, "Tools", "music_demo.cpp"), "-o", program], check=True)
        for index, track in enumerate(tracks):
            if wanted and track["name"] not in wanted:
                continue
            for name, entry in {**track["stems"], **track["shots"]}.items():
                data, rate = soundfile.read(os.path.join(MUSIC, entry["file"]), dtype="int16")
                soundfile.write(os.path.join(temp, name + ".wav"), data, rate, subtype="PCM_16")
            way, how = RIDES.get(track["name"], ("1", "49"))
            raw, target = os.path.join(temp, "ride.raw"), os.path.join(folder, f"{track['name']}.mp3")
            events = subprocess.run([program, temp, str(index), course, strand or way, style or how, seed, raw], check=True, stdout=subprocess.PIPE, text=True).stdout
            with open(os.path.join(folder, f"{track['name']}.txt"), "w", encoding="utf-8") as file:
                file.write(events)
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", raw, "-b:a", "256k", target], check=True)
            report = subprocess.run(["ffmpeg", "-hide_banner", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", raw, "-af", "ebur128=peak=true", "-f", "null", "-"],
                                    stderr=subprocess.PIPE, text=True).stderr
            found = [re.findall(mark + r":\s+(-?[\d.]+)", report)[-1] for mark in ("I", "LRA", "Peak")]
            print(f"{target}: {os.path.getsize(raw) / 192000:.0f} s, {found[0]} LUFS, range {found[1]} LU, true peak {found[2]} dBTP")


main()
