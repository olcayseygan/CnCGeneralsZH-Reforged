"""The discs of a player's trophies on the online profile (OnlineProfilePage.cpp): the zerohour.gg badges, the wins, the
win streaks and the win with every army, struck in metal by script and packed into one texture.

    python Tools/medals.py [--sheet PNG]
        Writes Data/Art/Textures/ReforgedMedals.dds and the ReforgedMedals.ini that maps it; --sheet also writes the
        texture as a PNG, for looking at.  Needs numpy and Pillow 11.2 or later (hud_command_bar.save_dxt5), and the
        machine's Times New Roman Bold."""
import argparse
import os

import numpy
from PIL import Image, ImageDraw, ImageFont

from hud_command_bar import save_dxt5

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedMedals"
TEXTURE_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE + ".dds")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")
FACE = "timesbd.ttf"

SHEET, COLUMNS, CELL = 1024, 5, 204
DISC = 196                                      # leaves a few clear texels round it, so a filtered edge never meets its neighbour
OVERSAMPLE = 4
GLYPH_GRID, GLYPH_STROKE = 24, 2                # the drawn marks' own units

# a metal: its light and dark side, its rim, and the ink struck into it
IRON = ((176, 180, 186), (84, 88, 96), (206, 210, 216), (22, 24, 28))
BRONZE = ((222, 164, 98), (118, 70, 28), (250, 212, 156), (44, 24, 8))
SILVER = ((228, 231, 236), (134, 142, 152), (246, 248, 250), (28, 32, 38))
GOLD = ((250, 212, 66), (188, 140, 16), (255, 236, 150), (31, 23, 8))
EMERALD = ((104, 214, 150), (18, 96, 62), (178, 246, 208), (6, 34, 22))
REFORGED = ((74, 122, 214), (16, 30, 82), (94, 226, 255), (214, 246, 255))
BLACKENED = ((74, 78, 86), (28, 30, 35), (242, 194, 48), (242, 194, 48))

GLYPHS = {
    "bug": [("shape", 8, 8, 16, 8, 18, 14, 15, 20, 9, 20, 6, 14), ("dot", 12, 5.5, 2.6), ("line", 6, 13, 1.5, 12), ("line", 18, 13, 22.5, 12),
            ("line", 7, 9, 3, 5.5), ("line", 17, 9, 21, 5.5), ("line", 7.5, 17.5, 3.5, 21), ("line", 16.5, 17.5, 20.5, 21)],
    "bolt": [("shape", 13, 1, 5, 13.4, 11, 13.4, 8.6, 23, 19, 9.6, 12.6, 9.6, 17, 1)],
    "star": [("shape", 12, 1.5, 14.9, 8.6, 22.5, 9.1, 16.7, 14, 18.6, 21.5, 12, 17.4, 5.4, 21.5, 7.3, 14, 1.5, 9.1, 9.1, 8.6)],
}


def rising(marks):
    """A family's metals: bronze, then silver and gold for its last two."""
    return [BRONZE] * (len(marks) - 2) + [SILVER, GOLD]


WINS, STREAKS = (10, 50, 100, 250, 500, 1000), (3, 5, 10, 15)      # the site's goals (App\\Online\\Profile)
# picture -> its metal, a drawn mark or none, and the letters
MEDALS = {}
MEDALS.update(("Supporter%d" % (grade + 1), (metal, None, numeral)) for grade, (metal, numeral) in enumerate(
    zip((IRON, BRONZE, SILVER, GOLD, EMERALD, REFORGED), ("I", "II", "III", "IV", "V", "VI"))))
MEDALS.update({"Hunter": (GOLD, "bug", ""), "Thanks": (BLACKENED, "star", ""), "Armies": (BLACKENED, None, "XII")})
MEDALS.update(("Wins%d" % mark, (metal, None, str(mark))) for mark, metal in zip(WINS, rising(WINS)))
MEDALS.update(("Streak%d" % mark, (metal, "bolt", str(mark))) for mark, metal in zip(STREAKS, rising(STREAKS)))


def drawn_glyph(name, pixels):
    unit = pixels / GLYPH_GRID
    mask = Image.new("L", (pixels, pixels))
    pen = ImageDraw.Draw(mask)
    for form, *numbers in GLYPHS[name]:
        at = [number * unit for number in numbers]
        if form == "line":
            pen.line(at, 255, round(GLYPH_STROKE * unit))
        elif form == "shape":
            pen.polygon(at, 255)
        else:
            x, y, radius = at
            pen.ellipse((x - radius, y - radius, x + radius, y + radius), 255)
    return mask


def struck(mark, letters, across):
    """What stands on the disc, as a mask: the mark, the letters, or the mark over its letters."""
    glyph = Image.new("L", (across, across))
    middle = 0.5
    tall = {1: 0.62, 2: 0.58, 3: 0.52}.get(len(letters), 0.40)
    if mark:
        drawn = drawn_glyph(mark, round(across * (0.60 if letters else 0.72)))
        glyph.paste(drawn, ((across - drawn.width) // 2, 0 if letters else (across - drawn.height) // 2))
        middle, tall = 0.80, 0.40
    if letters:
        ImageDraw.Draw(glyph).text((across / 2, across * middle), letters, 255, anchor="mm", font=ImageFont.truetype(FACE, round(across * tall)))
    return glyph


def disc(metal, mark, letters):
    light, dark, rim, ink = (numpy.array(colour) for colour in metal)
    size = DISC * OVERSAMPLE
    across, down = numpy.meshgrid(numpy.linspace(-1, 1, size), numpy.linspace(-1, 1, size))
    far = numpy.hypot(across, down)
    fall = numpy.clip(0.5 + (across + down) * 0.36, 0, 1)[..., None]
    face = light * (1 - fall) + dark * fall
    groove = rim * (1 - 0.65 * fall)            # the rim's inner slope catches the other side
    edge = rim * (0.45 + 0.55 * (1 - fall))
    face = numpy.where(((far > 0.80) & (far < 0.86))[..., None], groove, face)
    face = numpy.where((far > 0.90)[..., None], edge, face)
    picture = Image.fromarray(numpy.clip(face, 0, 255).astype(numpy.uint8))

    glyph = struck(mark, letters, round(size * 0.68))
    left = (size - glyph.width) // 2
    lit = tuple(int(part) for part in numpy.minimum(255, light + 70))
    picture.paste(lit, (left + OVERSAMPLE, left + OVERSAMPLE), glyph.point(lambda value: value * 120 // 255))
    picture.paste(tuple(int(part) for part in ink), (left, left), glyph)

    round_mask = Image.new("L", (size, size))
    ImageDraw.Draw(round_mask).ellipse((OVERSAMPLE, OVERSAMPLE, size - OVERSAMPLE, size - OVERSAMPLE), fill=255)
    picture.putalpha(round_mask)
    return picture.resize((DISC, DISC), Image.BOX)


def pack():
    """The texture, and picture -> its rectangle there."""
    sheet = Image.new("RGBA", (SHEET, SHEET), (0, 0, 0, 0))
    places = {}
    for index, (name, struck_as) in enumerate(MEDALS.items()):
        left, top = (place * CELL + (CELL - DISC) // 2 for place in (index % COLUMNS, index // COLUMNS))
        sheet.paste(disc(*struck_as), (left, top))
        places[name] = (left, top, left + DISC, top + DISC)
    assert len(MEDALS) <= COLUMNS * (SHEET // CELL), "%d medals, the texture has room for %d" % (len(MEDALS), COLUMNS * (SHEET // CELL))
    return sheet, places


def ini_text(places):
    blocks = ["; The discs of a player's trophies: the zerohour.gg badges, wins, win streaks and the win with every army.\n"
              "; Written by Tools/medals.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE]
    for name, (left, top, right, bottom) in places.items():
        blocks.append("MappedImage %s%s\n"
                      "  Texture = %s.dds\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (TEXTURE[:-1], name, TEXTURE, SHEET, SHEET, left, top, right, bottom))
    return "\n".join(blocks)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    sheet, places = pack()
    save_dxt5(sheet, TEXTURE_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text(places))
    print(TEXTURE_PATH)
    print(INI_PATH)
    if chosen.sheet:
        sheet.save(chosen.sheet)
        print(chosen.sheet)


if __name__ == "__main__":
    main()
