"""Turkiye's pictures into the game's sheets: every cameo, upgrade, power and talent card picture, from a folder of
originals (one PNG per picture key, any size at 5:4), resized into the cells the mapped INIs name.

    python Tools/tr_cameos.py PICTURES_DIR

TRCameos.tga and TRUpgrades.tga keep their layout and INIs: each cell <key> or <key>_L takes <key>.png.  TRPowers.tga
is laid out here for the pictures Turkiye used to borrow from the other sides (powers, sciences, battle plans, a few
upgrades) and the talent cards, whose mapped image carries the science's own name (ControlBar's talent window looks
it up so); its INI is written beside it.  The masters go into Code/Data and the same files into Run.
"""
import filecmp
import os
import re
import shutil
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.normpath(os.path.join(HERE, "..", "Data"))
RUN = os.path.normpath(os.path.join(HERE, "..", "..", "Run"))
TEXTURES, MAPPED = os.path.join("Art", "Textures"), os.path.join("INI", "MappedImages", "HandCreated")

# a cell whose own picture was never made takes another's: the science and the upgrade show one thing
ALIAS = {"TRCameoUpgradeLaserDesignation": "TRCameoLaserDesignation"}

CELL, PITCH, POWERS_SIZE = (120, 96), (128, 104), (1024, 1024)
POWERS = [
    "TRCameoUpgradeFuelCell", "TRCameoUpgradeSwarmSoftware", "TRCameoUpgradeGokdogan",
    "TRCameoUpgradeTargetClassification", "TRCameoUpgradeAdvancedTraining", "TRCameoUpgradeCaptureBuilding",
    "TRCameoUpgradeExtendedRange", "TRCameoUpgradeArmorPack", "TRCameoUpgradeAkkor",
    "TRCameoEarlyWarning", "TRCameoAkinciAesa", "TRCameoMobileRadar", "TRCameoUavRecon",
    "TRCameoSwarmMunition1", "TRCameoSwarmMunition2", "TRCameoSwarmMunition3",
    "TRCameoRapidDeployment1", "TRCameoRapidDeployment2", "TRCameoRapidDeployment3",
    "TRCameoElectronicBlinding", "TRCameoAllyAid", "TRCameoSatelliteGuidance", "TRCameoTayfun",
    "TRCameoCommandoRaid", "TRCameoKarguSwarm", "TRCameoBeretDesignate",
    "TRCameoBattlePlanBombardment", "TRCameoBattlePlanHoldTheLine", "TRCameoBattlePlanSearchAndDestroy",
    "TRCameoCleanupArea", "TRCameoKnifeAttack",
] + ["SCIENCE_TurkiyeTalent%d%s" % (rank, card) for rank in range(6, 11) for card in "AB"] + [
    # the unit and building abilities of 2026-11-29, after the talents so no earlier cell moves
    "TRCameoLaserMark", "TRCameoFireMission", "TRCameoDigIn", "TRCameoExportCaravan", "TRCameoHarekat",
]


def picture(folder, key):
    name = key[:-2] if key.endswith("_L") else key
    if name.startswith("SCIENCE_Turkiye"):
        name = "TRCameo" + name[len("SCIENCE_Turkiye"):]
    path = os.path.join(folder, ALIAS.get(name, name) + ".png")
    if not os.path.exists(path):
        path = os.path.join(folder, name + ".png")
    return Image.open(path).convert("RGB") if os.path.exists(path) else None


def cells(ini):
    """(name, (left, top, right, bottom)) for each mapped image of a hand-made INI."""
    text = open(ini, encoding="ascii").read()
    for m in re.finditer(r"^MappedImage\s+(\S+)(.*?)^End", text, re.M | re.S):
        c = re.search(r"Left:(\d+) Top:(\d+) Right:(\d+) Bottom:(\d+)", m.group(2))
        yield m.group(1), tuple(int(v) for v in c.groups())


def fill(sheet, folder, layout):
    missing = []
    for key, (l, t, r, b) in layout:
        im = picture(folder, key)
        if im is None:
            missing.append(key)
            continue
        sheet.paste(im.resize((r - l, b - t), Image.LANCZOS), (l, t))
    return missing


def powers_layout():
    cols = POWERS_SIZE[0] // PITCH[0]
    out = []
    for i, key in enumerate(POWERS):
        x, y = (i % cols) * PITCH[0], (i // cols) * PITCH[1]
        out.append((key, (x, y, x + CELL[0], y + CELL[1])))
    assert out[-1][1][3] <= POWERS_SIZE[1], "TRPowers.tga is full"
    return out


def powers_ini(layout):
    blocks = ["; Turkiye's own pictures for what it used to borrow: powers and their shortcuts, the rank tree's\n"
              "; sciences, the battle plans, a few upgrades, and the talent cards (named after their sciences, the\n"
              "; talent window draws the mapped image of a card's science name).  Tools/tr_cameos.py writes this.\n"]
    for key, (l, t, r, b) in layout:
        blocks.append("MappedImage %s\n  Texture = TRPowers.tga\n  TextureWidth = %d\n  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n"
                      % (key, POWERS_SIZE[0], POWERS_SIZE[1], l, t, r, b))
    return "\n".join(blocks)


def ship(path, sub):
    dst = os.path.join(RUN, "Data" if sub == MAPPED else "", sub, os.path.basename(path))
    shutil.copyfile(path, dst)
    assert filecmp.cmp(path, dst, shallow=False), "%s differs from %s after the copy" % (dst, path)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = sys.argv[1]
    missing = []
    for name in ("TRCameos", "TRUpgrades"):
        tga = os.path.join(DATA, TEXTURES, name + ".tga")
        sheet = Image.open(tga).convert("RGB")
        missing += fill(sheet, folder, cells(os.path.join(DATA, MAPPED, name + ".ini")))
        sheet.save(tga)
        ship(tga, TEXTURES)

    layout = powers_layout()
    sheet = Image.new("RGB", POWERS_SIZE, (0, 0, 0))
    missing += fill(sheet, folder, layout)
    tga, ini = os.path.join(DATA, TEXTURES, "TRPowers.tga"), os.path.join(DATA, MAPPED, "TRPowers.ini")
    sheet.save(tga)
    with open(ini, "w", encoding="ascii", newline="\r\n") as f:
        f.write(powers_ini(layout))
    ship(tga, TEXTURES)
    ship(ini, MAPPED)
    # the last word: a cell without a picture keeps its old pixels (or black on the new sheet), never silently
    if missing:
        sys.exit("no picture for: " + ", ".join(missing))
    print("TRCameos, TRUpgrades and TRPowers written, %d power cells" % len(layout))


if __name__ == "__main__":
    main()
