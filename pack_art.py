# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert supplied top-screen artwork to libctru's rotated BGR8 layout."""
import sys
from pathlib import Path

from PIL import Image

WIDTH, HEIGHT = 400, 240
ICONS = ("Status.png", "Food.png", "training.png", "battle.png",
         "toilet.png", "light.png", "FirstAid.png", "call.png")
assets = Path(__file__).resolve().parent / "assets"


def load(filename):
    with Image.open(assets / filename) as source:
        if source.size != (WIDTH, HEIGHT):
            raise ValueError(f"{filename} must be {WIDTH}×{HEIGHT}")
        return source.convert("RGBA")


def emit_array(out, name, image, mode="BGR"):
    print(f"static const unsigned char {name}[] = {{", file=out)
    # Rotate so stored scanlines correspond to on-screen columns, bottom first.
    data = image.convert("RGBA" if mode == "BGRA" else "RGB").transpose(Image.Transpose.ROTATE_270).tobytes("raw", mode)
    for offset in range(0, len(data), 24):
        print("    " + ",".join(map(str, data[offset:offset + 24])) + ",", file=out)
    print("};", file=out)


def pack(out):
    backgrounds = assets.parent / "custom/Normal_Gameplay_Customisation/backgrounds"
    rectangles = []
    for index, filename in enumerate(ICONS):
        overlay = load(filename)
        emit_array(out, f"stereo_icon_{index}", overlay.crop(overlay.getchannel("A").getbbox()), "BGRA")
    print("static const unsigned char *const stereo_icons[] = {", file=out)
    print(", ".join(f"stereo_icon_{i}" for i in range(len(ICONS))), "};", file=out)
    for theme in range(6):
        with Image.open(backgrounds / f"Background{theme + 1}.png") as source:
            background = source.convert("RGBA")
        if background.size != (WIDTH, HEIGHT) or background.getchannel("A").getextrema() != (255, 255):
            raise ValueError("Top-screen backgrounds must be opaque 400×240 images")
        emit_array(out, f"background_{theme}_bgr", background)
        for index, filename in enumerate(ICONS):
            overlay = load(filename)
            left, top, right, bottom = overlay.getchannel("A").getbbox()
            composite = Image.alpha_composite(background, overlay)
            emit_array(out, f"icon_{theme * len(ICONS) + index}_bgr", composite.crop((left, top, right, bottom)))
            rectangles.append((left, top, right - left, bottom - top))
    print("static const unsigned char *const backgrounds_bgr[] = {", file=out)
    print(", ".join(f"background_{i}_bgr" for i in range(6)), file=out)
    print("};", file=out)
    print("static const struct { unsigned x, y, width, height; "
          "const unsigned char *bgr; } icon_art[] = {", file=out)
    for index, rectangle in enumerate(rectangles):
        coords = ", ".join(map(str, rectangle))
        print(f"    {{ {coords}, icon_{index}_bgr }},", file=out)
    print("};", file=out)


with open(sys.argv[1], "w", encoding="ascii") as output:
    pack(output)
