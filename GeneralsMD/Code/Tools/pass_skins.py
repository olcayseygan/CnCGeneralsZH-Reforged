"""The battle pass's ten skins as pictures for the online pages (OnlinePass.cpp): each unit in its paint on nothing,
cut to its own outline and packed three a row into one texture, so the code can stand it in a box of any shape.

    python Tools/pass_skins.py PICTURES [--sheet PNG]
        PICTURES holds one transparent PNG a skin, named <skin id>_<anything>.png.  Writes
        Data/Art/Textures/ReforgedPassSkins.dds and the ReforgedPassSkins.ini that maps it; --sheet also writes the
        texture as a PNG, for looking at.  Needs Pillow 11.2 or later (hud_command_bar.save_dxt5)."""
import argparse
import os
import re

from PIL import Image

from hud_command_bar import save_dxt5

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedPassSkins"
TEXTURE_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE + ".dds")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")

SHEET = 1024
COLUMNS, ROWS = 3, 4
CELL_WIDTH, CELL_HEIGHT = SHEET // COLUMNS, SHEET // ROWS
MARGIN = 4                                      # texels clear round a picture, so a filtered edge never meets its neighbour


def read_pictures(folder):
    """Skin id -> its picture, cut to what is painted."""
    found = {}
    for name in sorted(os.listdir(folder)):
        numbered = re.match(r"(\d+)_.*\.png$", name)
        if numbered:
            picture = Image.open(os.path.join(folder, name)).convert("RGBA")
            found[int(numbered.group(1))] = picture.crop(picture.getchannel("A").getbbox())
    assert 0 < len(found) <= COLUMNS * ROWS, "%s holds %d pictures, the texture has room for %d" % (folder, len(found), COLUMNS * ROWS)
    return found


def pack(pictures):
    """The texture, and skin id -> its rectangle there."""
    sheet = Image.new("RGBA", (SHEET, SHEET), (0, 0, 0, 0))
    places = {}
    for index, (skin, picture) in enumerate(pictures.items()):
        fitted = picture.copy()
        fitted.thumbnail((CELL_WIDTH - 2 * MARGIN, CELL_HEIGHT - 2 * MARGIN), Image.LANCZOS)
        left, top = index % COLUMNS * CELL_WIDTH + MARGIN, index // COLUMNS * CELL_HEIGHT + MARGIN
        sheet.paste(fitted, (left, top))
        places[skin] = (left, top, left + fitted.width, top + fitted.height)
    return sheet, places


def ini_text(places):
    blocks = ["; The battle pass's skins on their units, by skin id, each cut to its outline.\n"
              "; Written by Tools/pass_skins.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE]
    for skin, (left, top, right, bottom) in places.items():
        blocks.append("MappedImage %s%d\n"
                      "  Texture = %s.dds\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (TEXTURE[:-1], skin, TEXTURE, SHEET, SHEET, left, top, right, bottom))
    return "\n".join(blocks)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("pictures")
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    sheet, places = pack(read_pictures(chosen.pictures))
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
