"""Turns the music of Art/music (Ogg Vorbis) into WAV files in Content/Music. It is safe to run again.

Scripts/mac.sh starts it with Scripts/in_unreal.py. The game reads the WAV files itself (MusicPlayer.cpp), because it mixes
the stems and the short sounds exact to one sample. A sound asset does not give its samples to a packaged game.

The editor reads the Ogg file as a temporary sound asset in /Game/Music and writes the WAV file. If the editor cannot do it,
ffmpeg or afconvert does. Each file must have the length from manifest.json: the loops and the beats need it.
A file that did not change is not made again. A bad file does not stop the others.
"""
import hashlib
import json
import os
import shutil
import subprocess
import wave

import unreal

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.join(PROJECT, "Art", "music")
OUT = os.path.join(PROJECT, "Content", "Music")
GAME = "/Game/Music"
VERSION = "1"  # Change it to make everything again.
RATE = 48000

Assets = unreal.EditorAssetLibrary
Tools = unreal.AssetToolsHelpers.get_asset_tools()


def with_editor(source, target):
    name = "TMP_" + os.path.basename(os.path.dirname(source)) + "_" + os.path.splitext(os.path.basename(source))[0]
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", GAME)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    Tools.import_asset_tasks([task])
    path = f"{GAME}/{name}"
    sound = Assets.load_asset(path) if Assets.does_asset_exist(path) else None
    if not isinstance(sound, unreal.SoundWave):
        raise RuntimeError("the editor made no sound asset")
    try:
        export = unreal.AssetExportTask()
        export.set_editor_property("object", sound)
        export.set_editor_property("filename", target)
        export.set_editor_property("exporter", unreal.SoundExporterWAV())
        export.set_editor_property("automated", True)
        export.set_editor_property("prompt", False)
        export.set_editor_property("replace_identical", True)
        if not unreal.Exporter.run_asset_export_task(export):
            raise RuntimeError("the editor wrote no WAV file")
    finally:
        del sound
        Assets.delete_asset(path)


def with_program(names, arguments):
    def run(source, target):
        places = [shutil.which(n) for n in names] + [os.path.join(p, n) for p in ("/opt/homebrew/bin", "/usr/local/bin", "/usr/bin") for n in names]
        program = next((p for p in places if p and os.path.exists(p)), None)
        if not program:
            raise RuntimeError(f"{names[0]} was not found")
        subprocess.run([program, *arguments(source, target)], check=True, capture_output=True, timeout=120)
    return run


WAYS = [("editor", with_editor),
        ("ffmpeg", with_program(["ffmpeg"], lambda a, b: ["-v", "error", "-y", "-i", a, "-c:a", "pcm_s16le", "-ar", str(RATE), "-ac", "2", b])),
        ("afconvert", with_program(["afconvert"], lambda a, b: ["-f", "WAVE", "-d", f"LEI16@{RATE}", "-c", "2", a, b]))]


def examine(path, samples):
    """Returns the problem of a WAV file, or None."""
    with wave.open(path, "rb") as file:
        if file.getframerate() != RATE or file.getnchannels() != 2 or file.getsampwidth() != 2:
            return f"{file.getframerate()} Hz, {file.getnchannels()} channels, {8 * file.getsampwidth()} bits"
        if file.getnframes() != samples:
            return f"{file.getnframes()} samples, not {samples}"
    return None


def make_one(entry, marks):
    """Returns True if the file is new."""
    source = os.path.join(ROOT, *entry["file"].split("/"))
    target = os.path.join(OUT, *os.path.splitext(entry["file"])[0].split("/")) + ".wav"
    with open(source, "rb") as file:
        mark = VERSION + "/" + hashlib.sha1(file.read()).hexdigest()
    if marks.get(entry["file"]) == mark and os.path.exists(target) and examine(target, entry["samples"]) is None:
        return False
    os.makedirs(os.path.dirname(target), exist_ok=True)
    problems = []
    for way, action in list(WAYS):
        part = target + ".part.wav"
        try:
            action(source, part)
            problem = examine(part, entry["samples"])
        except Exception as error:
            problem = str(error)
        if problem is None:
            os.replace(part, target)
            marks[entry["file"]] = mark
            # The way that worked is the first for the next file.
            WAYS.sort(key=lambda item: item[0] != way)
            return True
        problems.append(f"{way}: {problem}")
        if os.path.exists(part):
            os.remove(part)
    raise RuntimeError("; ".join(problems))


def main():
    with open(os.path.join(ROOT, "manifest.json"), encoding="utf-8") as file:
        tracks = json.load(file)["tracks"]
    entries = [entry for track in tracks for entry in (*track["stems"].values(), *track["shots"].values())]
    os.makedirs(OUT, exist_ok=True)
    marks_path = os.path.join(OUT, "marks.json")
    marks = {}
    if os.path.exists(marks_path):
        try:
            with open(marks_path, encoding="utf-8") as file:
                marks = json.load(file)
        except ValueError:
            pass  # A broken list: make all files again.
    done, failed = 0, []
    with unreal.ScopedSlowTask(len(entries), "Importing music") as progress:
        for entry in entries:
            progress.enter_progress_frame(1, entry["file"])
            try:
                done += make_one(entry, marks)
            except Exception as error:
                failed.append(entry["file"])
                unreal.log_error(f"Music: {entry['file']}: {error}")
    # Removes files that are no longer in the list.
    wanted = {os.path.join(OUT, *os.path.splitext(entry["file"])[0].split("/")) + ".wav" for entry in entries}
    for folder, _, names in os.walk(OUT):
        for name in names:
            path = os.path.join(folder, name)
            if name.endswith(".wav") and path not in wanted:
                os.remove(path)
    with open(marks_path, "w", encoding="utf-8") as file:
        json.dump(marks, file, indent=1)
    unreal.log(f"Music: {done} new, {len(entries) - done - len(failed)} unchanged, failed: {failed or 'none'}")
    if failed:
        raise RuntimeError(f"{len(failed)} music files failed: {' '.join(failed[:5])}")


main()
