#!/usr/bin/env python3
"""The Android app icon: the winged shield of emblem.svg beside this file, drawn into app/src/main/res.

    python app-icon.py [preview.png]    (Pillow)

emblem.svg is the launcher's ui/emblem.svg: flat polygons in the Generals colours on a transparent
128 unit canvas. This writes, per density mdpi to xxxhdpi:

    mipmap-*/ic_launcher_foreground.png   the adaptive icon's front layer, 108 dp, the emblem scaled so
                                          its farthest point sits on the 66 dp safe circle
    mipmap-*/ic_launcher.png              48 dp, emblem on the graphite ground, rounded square
    mipmap-*/ic_launcher_round.png        48 dp, the same in a circle

The adaptive icon itself (mipmap-anydpi-v26/ic_launcher.xml) and its ground (values/zh_icon.xml) are
hand-written. The names are SDL3 android-project's own, so build-android.sh's copy of app/ over it
replaces SDL's icon. With a path it also writes the adaptive icon as a launcher masks it, at 512 px.
"""

import math
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).parent
RES = HERE / 'app' / 'src' / 'main' / 'res'
GROUND = '#111213'  # BRAND.md's graphite ground
DENSITIES = {'mdpi': 1, 'hdpi': 1.5, 'xhdpi': 2, 'xxhdpi': 3, 'xxxhdpi': 4}
SUPERSAMPLE = 8


def emblem_paths():
    text = (HERE / 'emblem.svg').read_text(encoding='utf-8')
    width = float(re.search(r'viewBox="0 0 ([\d.]+) [\d.]+"', text).group(1))
    paths = []
    for fill, d in re.findall(r'<path fill="(#[0-9a-fA-F]{6})" d="M([^"]*)Z"/>', text):
        numbers = [float(v) for v in re.findall(r'-?[\d.]+', d)]
        paths.append((fill, list(zip(numbers[0::2], numbers[1::2]))))
    return width, paths


def emblem(size, radius, width, paths):
    """The emblem on a transparent size x size square, centred, its farthest point radius px out."""
    centre = width / 2
    reach = max(math.hypot(x - centre, y - centre) for _, points in paths for x, y in points)
    big = size * SUPERSAMPLE
    scale = radius * SUPERSAMPLE / reach
    image = Image.new('RGBA', (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for fill, points in paths:
        draw.polygon([(big / 2 + (x - centre) * scale, big / 2 + (y - centre) * scale) for x, y in points], fill=fill)
    return image.resize((size, size), Image.LANCZOS)


def plate(size, shape):
    """The graphite ground, size px, as a rounded square or a circle with antialiased edges."""
    big = size * SUPERSAMPLE
    mask = Image.new('L', (big, big), 0)
    draw = ImageDraw.Draw(mask)
    if shape == 'round':
        draw.ellipse((0, 0, big - 1, big - 1), fill=255)
    else:
        draw.rounded_rectangle((0, 0, big - 1, big - 1), radius=big * 0.18, fill=255)
    image = Image.new('RGBA', (size, size), GROUND)
    image.putalpha(mask.resize((size, size), Image.LANCZOS))
    return image


def main():
    width, paths = emblem_paths()
    for name, scale in DENSITIES.items():
        folder = RES / f'mipmap-{name}'
        folder.mkdir(parents=True, exist_ok=True)
        canvas = round(108 * scale)
        emblem(canvas, 33 * scale, width, paths).save(folder / 'ic_launcher_foreground.png', optimize=True)
        legacy = round(48 * scale)
        for shape, file in (('square', 'ic_launcher.png'), ('round', 'ic_launcher_round.png')):
            icon = plate(legacy, shape)
            # a legacy icon has no mask to hide the corners, so the emblem fills 80 % of it
            icon.alpha_composite(emblem(legacy, legacy * 0.4, width, paths))
            icon.save(folder / file, optimize=True)
        print(f'{folder.relative_to(HERE)}: {canvas} px foreground, {legacy} px legacy')
    if len(sys.argv) > 1:
        # 512 px of the 108 dp canvas, cut to the 72 dp a launcher shows, in a circle
        size = 512
        full = round(size * 108 / 72)
        layer = Image.new('RGBA', (full, full), GROUND)
        layer.alpha_composite(emblem(full, 33 * full / 108, width, paths))
        crop = (full - size) // 2
        preview = plate(size, 'round')
        preview.paste(layer.crop((crop, crop, crop + size, crop + size)), (0, 0), preview)
        preview.save(sys.argv[1])
        print(f'preview: {sys.argv[1]}')


if __name__ == '__main__':
    main()
