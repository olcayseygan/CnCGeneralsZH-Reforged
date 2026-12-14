"""The first-run controls question's two pictures (MainMenu.cpp, drawLayoutPick): the same match shot in
the PC layout and in the Android layout, both 2400x1080, scaled whole into one 1024 square texture, PC on
top and Android below, each 1024 wide at the shot's own aspect (no crop, no stretch).

    python Tools/layout_cards.py <pc.png> <android.png>
        writes Data/Art/Textures/ReforgedLayoutCards.tga and the ReforgedLayoutCards.ini that maps them.

The shots come from a -touch pc and a -touch android launch of one scene (the proof folder's cards.py:
Tournament Desert, seed 1, a GLA base with units spawned over -control, shot at logic frame 240)."""
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", "ReforgedLayoutCards.tga")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", "ReforgedLayoutCards.ini")

SIDE = 1024
SHOT_SIZE = (2400, 1080)
ROW_HEIGHT = SIDE // 2
NAMES = ["ReforgedLayoutCardPc", "ReforgedLayoutCardAndroid"]


def picture_height():
    return round(SIDE * SHOT_SIZE[1] / SHOT_SIZE[0])


def ini_text():
    height = picture_height()
    blocks = ["""; The first-run controls question's pictures (MainMenu.cpp, drawLayoutPick), written by
; Tools/layout_cards.py: one match shot in each touch layout, each scaled whole to %dx%d.  Mapped
; images are not in the multiplayer INI checksum, and the texture is kept out of it in CMakeLists.txt.
""" % (SIDE, height)]
    for row, name in enumerate(NAMES):
        top = row * ROW_HEIGHT
        blocks.append("""MappedImage %s
  Texture = ReforgedLayoutCards.tga
  TextureWidth = %d
  TextureHeight = %d
  Coords = Left:0 Top:%d Right:%d Bottom:%d
  Status = NONE
End
""" % (name, SIDE, SIDE, top, SIDE, top + height))
    return "\n".join(blocks)


def main(shots):
    if len(shots) != len(NAMES):
        sys.exit("usage: layout_cards.py <pc.png> <android.png>")
    tex = Image.new("RGB", (SIDE, SIDE), (0, 0, 0))
    for row, path in enumerate(shots):
        shot = Image.open(path).convert("RGB")
        if shot.size != SHOT_SIZE:
            sys.exit("%s is %dx%d, expected %dx%d" % ((path,) + shot.size + SHOT_SIZE))
        tex.paste(shot.resize((SIDE, picture_height()), Image.LANCZOS), (0, row * ROW_HEIGHT))
    tex.save(OUT_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text())
    print(OUT_PATH)
    print(INI_PATH)


if __name__ == "__main__":
    main(sys.argv[1:])
