#!/usr/bin/env python3
"""The effect skins' cards on the Customize page (UnitCustomize.cpp): a picture of each taken in the game, packed into one
texture.  A building's and a power's stand large on the page too.

    python Tools/skin_effect_art.py PICTURES
        PICTURES holds <skin id>.png for each, all of one shape.  Writes Data/Art/Textures/ReforgedSkinEffects.dds and the
        ReforgedSkinEffects.ini that maps them as ReforgedEffect<skin id>.  Needs Pillow 11.2 or later."""
import os
import sys

from PIL import Image

from hud_command_bar import save_dxt5

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedSkinEffects"
TEXTURE_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE + ".dds")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")
SHEET_WIDTH, SHEET_HEIGHT = 4096, 2048
PITCH = 512
PICTURE_WIDTH, PICTURE_HEIGHT = 504, 432			# a card's 174 by 150
HEADER = ("; The effect skins' pictures, by skin id.\n"
          "; Written by Tools/skin_effect_art.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE)
BLOCK = """MappedImage ReforgedEffect%d
  Texture = %s.dds
  TextureWidth = %d
  TextureHeight = %d
  Coords = Left:%d Top:%d Right:%d Bottom:%d
  Status = NONE
End
"""


def main(folder):
    skin_ids = sorted(int(os.path.splitext(name)[0]) for name in os.listdir(folder) if name.endswith(".png"))
    columns, rows = SHEET_WIDTH // PITCH, SHEET_HEIGHT // PITCH
    assert 0 < len(skin_ids) <= columns * rows, "%s holds %d pictures, the texture has room for %d" % (folder, len(skin_ids), columns * rows)
    sheet, blocks = Image.new("RGBA", (SHEET_WIDTH, SHEET_HEIGHT)), [HEADER]
    for place, skin_id in enumerate(skin_ids):
        picture = Image.open(os.path.join(folder, "%d.png" % skin_id)).convert("RGBA").resize((PICTURE_WIDTH, PICTURE_HEIGHT), Image.LANCZOS)
        left, top = place % columns * PITCH, place // columns * PITCH
        sheet.paste(picture, (left, top))
        blocks.append(BLOCK % (skin_id, TEXTURE, SHEET_WIDTH, SHEET_HEIGHT, left, top, left + PICTURE_WIDTH, top + PICTURE_HEIGHT))
    save_dxt5(sheet, TEXTURE_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write("\n".join(blocks))
    print(len(skin_ids), "pictures", TEXTURE_PATH, INI_PATH)


if __name__ == "__main__":
    main(*sys.argv[1:])
