#!/usr/bin/env python3
"""Regenerate Tilt Cascade store assets.

    python3 tools/release_assets.py --frames cascade.png tilt.png shake.png

Writes release/assets/icon.png (64x64), release/website/cover.png (1280x720,
from three 480x480 simulator frames) and release/assets/fonts/
NotoSansSC-subset.otf covering every character in mosaico-ideas.json.
Needs Pillow and fontTools, plus the system Noto Sans CJK collection.
"""
from __future__ import annotations

import argparse
import colorsys
import json
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTCollection
from PIL import Image, ImageDraw, ImageFont

PROJECT = Path(__file__).resolve().parents[1]
CJK_COLLECTION = Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc")
CJK_SC_INDEX = 2  # Simplified Chinese face inside the collection.
BACKGROUND = (8, 10, 22)
PEG = (62, 70, 104)
ICON_SIZE = 64
COVER_SIZE = (1280, 720)


def rainbow(t: float) -> tuple[int, int, int]:
    r, g, b = colorsys.hsv_to_rgb(t * 300.0 / 360.0, 0.8, 1.0)
    return int(r * 255), int(g * 255), int(b * 255)


def make_icon(path: Path) -> None:
    scale = 4  # Draw large, then downsample for smooth edges.
    size = ICON_SIZE * scale
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, size - 1, size - 1), radius=14 * scale, fill=BACKGROUND)
    for px, py in ((22, 26), (42, 26), (32, 36)):
        draw.ellipse(((px - 3) * scale, (py - 3) * scale, (px + 3) * scale, (py + 3) * scale), fill=PEG)
    radius = 3.2 * scale
    # A falling stream through the pegs and a pile along the bottom.
    stream = [(30, 10), (35, 14), (28, 18), (33, 22), (27, 30), (37, 31), (25, 41), (39, 42)]
    for index, (x, y) in enumerate(stream):
        c = rainbow(index / len(stream))
        draw.ellipse((x * scale - radius, y * scale - radius, x * scale + radius, y * scale + radius), fill=c)
    for row in range(3):
        y = 56 - row * 5.5
        for col in range(9 - row * 2):
            x = 10 + row * 6 + col * 6.6
            c = rainbow(((col + row * 3) % 9) / 9)
            draw.ellipse((x * scale - radius, y * scale - radius, x * scale + radius, y * scale + radius), fill=c)
    image.resize((ICON_SIZE, ICON_SIZE), Image.LANCZOS).save(path)


def cjk_font(size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(CJK_COLLECTION), size, index=CJK_SC_INDEX)


def make_cover(path: Path, frames: list[Path]) -> None:
    cover = Image.new("RGB", COVER_SIZE, BACKGROUND)
    draw = ImageDraw.Draw(cover)
    panel, gap, top = 360, 40, 250
    left = (COVER_SIZE[0] - 3 * panel - 2 * gap) // 2
    mask = Image.new("L", (panel, panel), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, panel - 1, panel - 1), radius=56, fill=255)
    for index, frame in enumerate(frames):
        shot = Image.open(frame).convert("RGB").resize((panel, panel), Image.LANCZOS)
        x = left + index * (panel + gap)
        draw.rounded_rectangle((x - 3, top - 3, x + panel + 2, top + panel + 2), radius=58,
                               outline=(40, 46, 70), width=3)
        cover.paste(shot, (x, top), mask)
    title, subtitle = "Tilt Cascade", "Tilt  ·  shake  ·  rotate  ·  touch"
    title_font, sub_font = cjk_font(84), cjk_font(34)
    width = draw.textlength(title, font=title_font)
    x = (COVER_SIZE[0] - width) / 2
    for index, ch in enumerate(title):
        draw.text((x, 60), ch, font=title_font, fill=rainbow(index / (len(title) - 1)))
        x += draw.textlength(ch, font=title_font)
    width = draw.textlength(subtitle, font=sub_font)
    draw.text(((COVER_SIZE[0] - width) / 2, 170), subtitle, font=sub_font, fill=(200, 205, 225))
    cover.save(path)


def make_font_subset(path: Path, manifest: Path) -> None:
    data = json.loads(manifest.read_text(encoding="utf-8"))
    text = "".join(p["name"] + p["description"]
                   for p in data["device"]["presentations"].values())
    unicodes = sorted({ord(ch) for ch in text} | set(range(0x20, 0x7F)))
    collection = TTCollection(str(CJK_COLLECTION))
    font = collection.fonts[CJK_SC_INDEX]
    options = subset.Options()
    options.layout_features = ["*"]
    options.name_IDs = ["*"]
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=unicodes)
    subsetter.subset(font)
    font.save(str(path))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--frames", nargs=3, type=Path, required=True,
                        help="three 480x480 simulator frames for the cover")
    args = parser.parse_args()
    assets, website = PROJECT / "release/assets", PROJECT / "release/website"
    (assets / "fonts").mkdir(parents=True, exist_ok=True)
    website.mkdir(parents=True, exist_ok=True)
    make_icon(assets / "icon.png")
    make_cover(website / "cover.png", args.frames)
    make_font_subset(assets / "fonts/NotoSansSC-subset.otf", PROJECT / "mosaico-ideas.json")
    print("wrote icon, cover and font subset")


if __name__ == "__main__":
    main()
