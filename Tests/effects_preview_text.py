"""Adds the texts to the pictures of EffectsPreview.cpp. Usage: effects_preview_text.py FOLDER ROBOTO_FOLDER"""
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

folder, fonts = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
NAMES = ["Roboto-Regular.ttf", "Roboto-Bold.ttf", "Roboto-Black.ttf"]
for source in sorted(folder.glob("*.ppm")):
    picture = Image.open(source).convert("RGB")
    words = pathlib.Path(str(source)[:-4] + ".txt")
    for line in words.read_text().splitlines() if words.exists() else []:
        part = line.split(" ", 10)
        x, y, size, scale = map(float, part[:4])
        font = ImageFont.truetype(str(fonts / NAMES[int(part[5])]), max(1, size * scale))
        up, down = font.getmetrics()
        x -= font.getlength(part[10]) * int(part[4]) / 2
        layer = Image.new("RGBA", picture.size)
        draw = ImageDraw.Draw(layer)
        color = [int(255 * float(v)) for v in part[6:10]]
        shift = max(1.0, size / 24)
        draw.text((x + shift, y - (up + down) / 2 + shift), part[10], font=font, fill=(6, 14, 26, color[3] // 2))
        picture.paste(layer, (0, 0), layer)
        layer = Image.new("RGBA", picture.size, (*color[:3], 0))
        ImageDraw.Draw(layer).text((x, y - (up + down) / 2), part[10], font=font, fill=tuple(color))
        picture.paste(layer, (0, 0), layer)
    picture.save(source.with_suffix(".png"))
