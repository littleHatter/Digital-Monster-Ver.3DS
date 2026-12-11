# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack touch-screen layers and the supplied button sound."""
from pathlib import Path
from array import array
import sys
import wave
from PIL import Image, ImageChops, ImageDraw, ImageFont

root = Path(__file__).resolve().parent / "bottom"
middle = root / "MiddleLayer"
tabs = root / "file_select_TOP_LAYER"


def load(path):
    with Image.open(path) as source:
        if source.size != (320, 240):
            raise ValueError(f"{path} must be 320×240")
        return source.convert("RGBA")


def emit(name, values, kind="unsigned char"):
    print(f"static const {kind} {name}[] = {{")
    for start in range(0, len(values), 24):
        print("    " + ",".join(map(str, values[start:start + 24])) + ",")
    print("};")


def rotated(image, mode):
    return image.transpose(Image.Transpose.ROTATE_270).tobytes("raw", mode)


def layers(name, images):
    entries = []
    packed = {}
    for index, image in enumerate(images):
        x, y, right, bottom = bounds = image.getchannel("A").getbbox()
        pixels = rotated(image.crop(bounds), "BGRA")
        data = packed.get(pixels)
        if data is None:
            data = f"{name}_{index}"
            emit(data, pixels)
            packed[pixels] = data
        entries.append(f"    {{ {x}, {y}, {right - x}, {bottom - y}, {data} }},")
    print(f"static const Layer {name}[] = {{")
    print("\n".join(entries))
    print("};")


# Matching frame and brick palettes, appended in this order to both selectors.
palettes = (
    ("Slate", (106, 143, 177)),
    ("Forest", (104, 151, 105)),
    ("Ocean", (66, 153, 165)),
    ("Sandstone", (186, 153, 101)),
    ("Plum", (163, 109, 156)),
    ("Graphite", (132, 133, 137)),
)


def recolour(variants, source=0, midpoint=128):
    """Preserve alpha and pixels shared by every supplied variant."""
    original = variants[source]
    mask = Image.new("L", original.size)
    for variant in variants:
        channels = ImageChops.difference(original, variant).split()[:3]
        for channel in channels:
            mask = ImageChops.lighter(mask, channel)
    mask = mask.point(lambda value: 255 if value else 0)
    if not mask.getbbox():
        return [original] * len(palettes)

    # Offset each channel around the palette colour at middle luminance.
    # Shadows and highlights retain the original texture and relative contrast.
    shade = original.convert("L")
    variants = []
    for _, colour in palettes:
        channels = [shade.point([max(0, min(255, value + tint - midpoint))
                                 for value in range(256)]) for tint in colour]
        coloured = Image.merge("RGBA", (*channels, original.getchannel("A")))
        variants.append(Image.composite(coloured, original, mask))
    return variants


def extend_layers(directories, names):
    images = [[load(directory / f"{name}.png") for name in names]
              for directory in directories]
    added = list(zip(*(recolour(variants, source=2, midpoint=110) for variants in zip(*images))))
    return [image for row in images + added for image in row]


def page_swap_palettes(original):
    # Match the yellow, silver and blue controls. Keep the black outlines,
    # untouched details and the supplied alpha channel.
    silver = original.copy()
    blue = original.copy()
    for y in range(original.height):
        for x in range(original.width):
            red, green, _, alpha = original.getpixel((x, y))
            if not alpha or red <= green or green == 0:
                continue
            level = round(216 * red / 255)
            silver.putpixel((x, y), (level, level, level, alpha))
            blue.putpixel((x, y), (0, round(133 * red / 255), red, alpha))
    variants = [original, silver, blue]
    return variants + recolour(variants, source=2, midpoint=110)


def sound():
    with wave.open(str(middle / "Button.wav")) as source:
        assert (source.getnchannels(), source.getsampwidth()) == (1, 2)
        rate = source.getframerate()
        samples = array("h", source.readframes(source.getnframes()))
    if sys.byteorder != "little":
        samples.byteswap()
    pcm = []
    for frame in range(len(samples) * 32000 // rate):
        index, frac = divmod(frame * rate, 32000)
        following = min(index + 1, len(samples) - 1)
        level = (samples[index] * (32000 - frac) + samples[following] * frac) // 64000
        pcm.extend((level, level))
    emit("button_pcm", pcm, "short")


if len(sys.argv) > 1 and sys.argv[1] == "sound":
    sound()
else:
    custom = root.parent / "custom"
    normal = custom / "Normal_Gameplay_Customisation"
    game_bases = [load(normal / "bottomlayer" / f"bottomlayer{suffix}.png")
                  for suffix in ("", 2, 3, 4, 5, 6)]
    custom_bases = [load(custom / "Bottom Layer" / f"customisation_bottomscreen_{i}.png")
                    for i in range(1, 7)]
    middle_overlay = load(custom / "Middle Layer.png")
    for prefix, bases in (("game", game_bases), ("custom", custom_bases)):
        bases += recolour(bases)
        for index, base in enumerate(bases):
            if prefix == "custom":
                base.alpha_composite(middle_overlay)
            emit(f"{prefix}_bg_{index}", rotated(base.convert("RGB"), "BGR"))
        print(f"static const unsigned char *const {prefix}_backgrounds[] = {{")
        print(", ".join(f"{prefix}_bg_{i}" for i in range(len(bases))), "};")
    game_dirs = [normal / "middle layers" / f"MiddleLayer{i}" for i in range(1, 4)]
    custom_dirs = [custom / name for name in ("Top Layer", "Top Layer 2", "Top Layer 3")]
    game_names = ("A", "B", "C", "SAVEbutton", "customize", "Reduce_Timescale", "Increase_Timescale")
    custom_names = ("A", "B", "C", "customize", "Decrement_Background", "Increment_Background",
                    "Decrement_Frame", "Increment_Frame", "Decrement_Bricks", "Increment_Bricks",
                    "Reset_Button", "Nomusic", "Filecity", "Gearsavanna", "BeetleLand")
    layers("game_decorations", extend_layers(game_dirs, ("decoration",)))
    layers("custom_decorations", extend_layers(custom_dirs, ("decoration",)))
    layers("game_buttons", extend_layers(game_dirs, game_names))
    layers("custom_buttons", extend_layers(custom_dirs, custom_names))
    layers("countdown_art", [load(custom / f"Countdown_{i}.png") for i in range(1, 6)])
    layers("speed_labels", [load(middle / f"Timescale_{rate}.png")
                            for rate in (1, 2, 5, 10, 25, "MAX")])
    versions = root / "versions"
    layers("version_panel", [load(versions / name) for name in ("overlay.png", "NONE.png")])
    layers("version_tiles", [load(versions / f"Digimon{version}.png")
                             for version in ("V1", "V2", "V3", "V4", "V5", "V6", "EX1", "EX2", "EX3")])
    second_page = root.parent / "file_page" / "6-10"
    layers("file_tabs", [load((tabs if number <= 5 else second_page) / f"{number}_{state}.png")
                         for number in range(1, 11) for state in ("deselected", "selected")])
    layers("page_swap", page_swap_palettes(load(second_page / "pageswap.png")))
    notices = root.parent / "notice_art"
    notice_names = (
        "save_failed", "file_could_not_be_loaded", "backup_restored",
        "legacy_startup_rom_error", "coming_later", "audio_unavailable",
        "emulator_stopped", "rom_changed_or_missing", "rom_could_not_be_loaded",
        "music_unavailable"
    )
    layers("notices", [load(middle / "saved.png")] +
           [load(notices / "normal" / f"{name}.png") for name in notice_names])
    layers("picker_notices", [load(notices / "version_picker" / f"{name}.png")
                             for name in ("save_failed", "rom_changed_or_missing", "rom_could_not_be_loaded")])
    wireless = root.parent / "wireless_art"
    layers("wireless_controls", [load(wireless / name) for name in (
        "host.png", "join.png", "back.png", "wirelessUIbottomlayer.png"
    )])
    layers("wireless_prompts", [load(wireless / name) for name in (
        "WaitingForOpponent.png", "Connecting.png", "ConnectionFailed.png"
    )])
    online = root.parent / "online_art"
    layers("online_controls", [load(online / name) for name in (
        "Createcode.png", "EnterCode.png", "Back.png", "bottomlayer.png",
        "CodeDisplayArea.png", "invalidcode.png", "onlinebutton.png"
    )])
    header = (root.parent / "challenge.h").read_text()
    alphabet = header.split('#define CHALLENGE_ALPHABET "')[1].split('"')[0]
    glyphs = []
    code_font = ImageFont.load_default(size=21)
    for symbol in alphabet:
        glyph = Image.new("RGBA", (320, 240))
        draw = ImageDraw.Draw(glyph)
        draw.text((2, 2), symbol, font=code_font, fill="white")
        left, top, right, bottom = glyph.getchannel("A").getbbox()
        if right - left > 22 or bottom - top > 23:
            raise ValueError(f"Online code glyph {symbol} exceeds its display cell")
        glyphs.append(glyph)
    layers("online_glyphs", glyphs)
    roster = root.parent / "roster"
    pages = {entry.name.lower(): entry for entry in roster.iterdir() if entry.is_dir()}
    names = ["child1", "child2", *(f"adult{i}" for i in range(1, 8)),
             "perfect1", "perfect2", "perfect3", "bonus"]
    layers("roster_controls", [load(roster / f"{name}.png")
                              for name in ("Bottom_Layer", "Previous", "Next", "Crown", "Exit", "Wireless")])
    opponents = []
    for version in range(1, 7):
        files = {p.stem.lower(): p for p in pages[f"ver{version}"].glob("*.png")}
        opponents.extend(load(files[name]) for name in names)
    layers("roster_opponents", opponents)
    layers("roster_captions", [load(roster / f"ver{version}.png")
                               for version in range(1, 7)])
