"""Adds the texts to the pictures of EffectsPreview.cpp. Usage: effects_preview_text.py FOLDER ROBOTO_FOLDER"""
import math
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

folder, fonts = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
marker = pathlib.Path(__file__).parent.parent / "Content/Fonts/PermanentMarker-Regular.ttf"
NAMES = [fonts / "Roboto-Regular.ttf", fonts / "Roboto-Bold.ttf", fonts / "Roboto-Black.ttf", marker]
for source in sorted(folder.glob("*.ppm")):
    picture = Image.open(source).convert("RGB")
    words = pathlib.Path(str(source)[:-4] + ".txt")
    for line in words.read_text().splitlines() if words.exists() else []:
        part = line.split(" ", 13)
        x, y, size, scale = map(float, part[:4])
        r, g, b, alpha, angle, edge, edge_alpha = map(float, part[6:13])
        font = ImageFont.truetype(str(NAMES[int(part[5])]), max(1, size * scale))
        up, down = font.getmetrics()
        left = x - font.getlength(part[13]) * int(part[4]) / 2
        # The same as SlopeHUD.cpp: dark copies around the letters, then the letters.
        for ring in (True, False):
            mask = Image.new("L", picture.size)
            draw = ImageDraw.Draw(mask)
            steps = (12 if angle else 4) if ring else 1
            for step in range(steps):
                turn = 2 * math.pi * (step + 0.5) / steps
                shift = edge * scale if ring else 0
                draw.text((left + shift * math.cos(turn), y - (up + down) / 2 + shift * math.sin(turn)), part[13], font=font, fill=255)
            if angle:
                mask = mask.rotate(-angle, Image.BICUBIC, center=(x, y))
            opacity = edge_alpha if ring else alpha
            color = (10, 22, 38) if ring else tuple(int(255 * v) for v in (r, g, b))
            picture.paste(color, (0, 0), mask.point(lambda v: int(v * opacity)))
    picture.save(source.with_suffix(".png"))
