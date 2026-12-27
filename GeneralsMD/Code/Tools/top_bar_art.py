"""The menus' top bar (OnlineHead.cpp): its steel, the plate the game's emblem hangs on, the open tab, the power key and
the seam between two cells, painted by script into one texture.

    python Tools/top_bar_art.py --emblem PNG [--sheet PNG]
        Writes Data/Art/Textures/ReforgedTopBar.tga and the ReforgedTopBar.ini that maps it.  The emblem is a square
        picture with a clear ground; --sheet also writes the pieces over a menu's dark, for looking at."""
import argparse
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedTopBar.tga"
OUT_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE)
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", "ReforgedTopBar.ini")

SHEET = (1024, 256)
SCALE = 2                                       # texels to a pixel at 1080
OVERSAMPLE = 4
GAP = 8                                         # clear texels between two pieces, so a filtered edge never meets its neighbour
BLEED = 2                                       # at 1080: how far a cell that another continues is painted past its edge

BAR_FOOT, SLANT = 62, 16                        # OnlineHead.cpp's BAR_FOOT and SLANT
CREST_WIDE, CREST_TALL, SHOULDER, PLATE_FOOT = 244, 76, 18, 72
POWER_WIDE, SEAM_WIDE, STRIP = 80, 24, 8
EMBLEM, EMBLEM_TOP = 82, -6

STEEL, STEEL_LOW = (30, 34, 48), (10, 12, 20)
SHOULDER_STEEL, SHOULDER_LOW = (20, 23, 34), (8, 9, 15)
PLATE_STEEL, PLATE_LOW = (46, 52, 74), (14, 17, 28)
OPEN_BLUE, OPEN_LOW = (30, 40, 120), (58, 84, 230)
RED, RED_LOW = (52, 12, 12), (96, 16, 12)
EDGE, FRAME = (37, 52, 255), (47, 55, 168)       # UIStyle.cpp's


class Piece:
    """A canvas in 1080 pixels, painted large and filtered down."""

    def __init__(self, wide, tall):
        self.size = (wide * SCALE, tall * SCALE)
        self.grain = SCALE * OVERSAMPLE
        self.canvas = Image.new("RGBA", (wide * self.grain, tall * self.grain), (0, 0, 0, 0))

    def steel(self, outline, top, low, foot):
        """A shape whose colour falls from top to low at foot."""
        ramp = Image.new("RGBA", (1, self.canvas.height))
        for y in range(ramp.height):
            share = min(1.0, y / (foot * self.grain))
            ramp.putpixel((0, y), tuple(round(a + (b - a) * share) for a, b in zip(top, low)) + (255,))
        mask = Image.new("L", self.canvas.size)
        ImageDraw.Draw(mask).polygon([(x * self.grain, y * self.grain) for x, y in outline], 255)
        self.canvas.paste(ramp.resize(self.canvas.size), (0, 0), mask)

    def line(self, points, wide, color, alpha=255):
        layer = Image.new("RGBA", self.canvas.size, color + (0,))
        ImageDraw.Draw(layer).line([(x * self.grain, y * self.grain) for x, y in points], color + (alpha,), round(wide * self.grain), "curve")
        self.canvas.alpha_composite(layer)

    def picture(self, image, left, top, side):
        drawn = image.convert("RGBA").resize((side * self.grain,) * 2, Image.LANCZOS)
        cut = max(0, -top) * self.grain
        self.canvas.alpha_composite(drawn.crop((0, cut, drawn.width, drawn.height)), (round(left * self.grain), max(0, top) * self.grain))

    def finish(self):
        return self.canvas.resize(self.size, Image.BOX)


def crest(emblem):
    """The plate the emblem hangs on, a darker one behind it, and light along its edge."""
    piece = Piece(CREST_WIDE, CREST_TALL)
    left, right = SHOULDER, CREST_WIDE - SHOULDER
    behind = [(0, 0), (CREST_WIDE, 0), (right + 2, BAR_FOOT + 6), (left - 2, BAR_FOOT + 6)]
    plate = [(left, 0), (left + SLANT, PLATE_FOOT), (right - SLANT, PLATE_FOOT), (right, 0)]
    piece.steel(behind, SHOULDER_STEEL, SHOULDER_LOW, PLATE_FOOT)
    piece.steel(plate, PLATE_STEEL, PLATE_LOW, PLATE_FOOT)
    piece.line(plate, 1.6, EDGE)
    piece.line(plate[1:3], 2.4, (120, 150, 255))
    piece.picture(emblem, (CREST_WIDE - EMBLEM) / 2, EMBLEM_TOP, EMBLEM)
    return piece.finish()


def strip(top, low):
    """A bar's middle, to be drawn as wide as it has to be: only its inner texels are mapped."""
    piece = Piece(STRIP, BAR_FOOT)
    piece.steel([(0, 0), (STRIP, 0), (STRIP, BAR_FOOT), (0, BAR_FOOT)], top, low, BAR_FOOT)
    return piece.finish()


def open_end(is_left):
    """The slanted end of the open tab, painted on into the middle it meets."""
    piece = Piece(SLANT + BLEED, BAR_FOOT)
    if is_left:
        piece.steel([(SLANT, 0), (SLANT + BLEED, 0), (SLANT + BLEED, BAR_FOOT), (0, BAR_FOOT)], OPEN_BLUE, OPEN_LOW, BAR_FOOT)
    else:
        piece.steel([(0, 0), (BLEED + SLANT, 0), (BLEED, BAR_FOOT), (0, BAR_FOOT)], OPEN_BLUE, OPEN_LOW, BAR_FOOT)
    return piece.finish()


def power():
    piece = Piece(POWER_WIDE, BAR_FOOT)
    piece.steel([(SLANT, 0), (POWER_WIDE, 0), (POWER_WIDE, BAR_FOOT), (0, BAR_FOOT)], RED, RED_LOW, BAR_FOOT)
    return piece.finish()


def seam():
    """The cut between two cells: a dark line with a lit one beside it, its foot at 2 from the left."""
    piece = Piece(SEAM_WIDE, BAR_FOOT)
    piece.line([(SLANT + 2, 0), (2, BAR_FOOT)], 3, (0, 0, 0), 200)
    piece.line([(SLANT + 4, 0), (4, BAR_FOOT)], 1.2, FRAME, 220)
    return piece.finish()


def pieces(emblem):
    """name -> its picture and the part of it that is mapped, in texels."""
    whole = {"Crest": crest(emblem), "Power": power(), "Seam": seam()}
    mapped = {name: (picture, (0, 0, *picture.size)) for name, picture in whole.items()}
    tall, inner, slant, bleed = BAR_FOOT * SCALE, STRIP * SCALE // 4, SLANT * SCALE, BLEED * SCALE
    mapped["Steel"] = (strip(STEEL, STEEL_LOW), (inner, 0, 3 * inner, tall))
    mapped["OpenMiddle"] = (strip(OPEN_BLUE, OPEN_LOW), (inner, 0, 3 * inner, tall))
    mapped["OpenLeft"] = (open_end(True), (0, 0, slant, tall))
    mapped["OpenRight"] = (open_end(False), (bleed, 0, bleed + slant, tall))
    return mapped


def pack(mapped):
    sheet, boxes, x = Image.new("RGBA", SHEET, (0, 0, 0, 0)), {}, 0
    for name, (picture, part) in mapped.items():
        assert x + picture.width <= SHEET[0] and picture.height <= SHEET[1], "%s does not fit the sheet" % name
        sheet.paste(picture, (x, 0))
        boxes[name] = (x + part[0], part[1], x + part[2], part[3])
        x += picture.width + GAP
    return sheet, boxes


def ini_text(boxes):
    blocks = ["; The menus' top bar.  Written by Tools/top_bar_art.py with Art/Textures/%s; do not edit by hand.\n" % TEXTURE]
    for name, (left, top, right, bottom) in boxes.items():
        blocks.append("MappedImage ReforgedTopBar%s\n"
                      "  Texture = %s\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (name, TEXTURE, *SHEET, left, top, right, bottom))
    return "\n".join(blocks)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("--emblem", metavar="PNG", required=True)
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    sheet, boxes = pack(pieces(Image.open(chosen.emblem)))
    sheet.save(OUT_PATH, compression="tga_rle")
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text(boxes))
    print(OUT_PATH)
    print(INI_PATH)
    if chosen.sheet:
        ground = Image.new("RGBA", SHEET, (24, 30, 44, 255))
        ground.alpha_composite(sheet)
        ground.save(chosen.sheet)
        print(chosen.sheet)


if __name__ == "__main__":
    main()
