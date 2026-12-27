"""The engine and ability skins' cards on the Customize page (UnitCustomize.cpp): a picture of each flame, taken in the
game, an engine's on that page's stage and an ability's in a match, packed into one texture.

    python Tools/engine_effect_art.py PICTURES [--sheet PNG]
        PICTURES holds one PNG a card, all of one shape: <skin id>.png, and <unit>.png for the flame a unit has without a
        skin, the unit as SkinsReforged.ini names it.  Writes Data/Art/Textures/ReforgedEngineEffects.dds and the
        ReforgedEngineEffects.ini that maps them as ReforgedEffect<name>; --sheet also writes the texture as a PNG, for
        looking at.  Needs Pillow 11.2 or later (hud_command_bar.save_dxt5)."""
import argparse
import os

from PIL import Image

from hud_command_bar import save_dxt5

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedEngineEffects"
TEXTURE_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE + ".dds")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")

SHEET_WIDTH, SHEET_HEIGHT = 1024, 1024
COLUMNS, ROWS = 3, 3
PICTURE_WIDTH, PICTURE_HEIGHT = 336, 288        # a card's 174 by 150, large enough for a 4K screen
PITCH_X, PITCH_Y = SHEET_WIDTH // COLUMNS, SHEET_HEIGHT // ROWS
DEEPEN = 1.6                                    # a gamma: the sky goes down and the flame keeps its colour on it


def pack(folder):
    """The texture, and a picture's name -> its rectangle there."""
    names = sorted(os.path.splitext(name)[0] for name in os.listdir(folder) if name.endswith(".png"))
    assert 0 < len(names) <= COLUMNS * ROWS, "%s holds %d pictures, the texture has room for %d" % (folder, len(names), COLUMNS * ROWS)
    sheet, places = Image.new("RGBA", (SHEET_WIDTH, SHEET_HEIGHT)), {}
    for index, name in enumerate(names):
        picture = Image.open(os.path.join(folder, name + ".png")).convert("RGB").resize((PICTURE_WIDTH, PICTURE_HEIGHT), Image.LANCZOS)
        picture = picture.point(lambda level: round(255 * (level / 255) ** DEEPEN)).convert("RGBA")
        left, top = index % COLUMNS * PITCH_X, index // COLUMNS * PITCH_Y
        sheet.paste(picture, (left, top))
        places[name] = (left, top, left + PICTURE_WIDTH, top + PICTURE_HEIGHT)
    return sheet, places


def ini_text(places):
    blocks = ["; The engine and ability skins' flames, by skin id, and the ones units have without a skin, by unit.\n"
              "; Written by Tools/engine_effect_art.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE]
    for name, (left, top, right, bottom) in places.items():
        blocks.append("MappedImage ReforgedEffect%s\n"
                      "  Texture = %s.dds\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (name, TEXTURE, SHEET_WIDTH, SHEET_HEIGHT, left, top, right, bottom))
    return "\n".join(blocks)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("pictures")
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    sheet, places = pack(chosen.pictures)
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
