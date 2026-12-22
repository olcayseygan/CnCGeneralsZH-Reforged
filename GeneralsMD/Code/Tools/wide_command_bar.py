"""The Classic bar's middle plate two columns wider, for a mod whose CommandSets fill all eighteen slots.

The bar painting holds seven columns of two command cells, 92 pixels apart at 1920x1080.  A mod drawn
for ControlBar Pro's eighteen (Contra's edit, Hojjat after EA, FAS and xezon, MIT) holds nine: the same
plate one column longer at each end.  This makes that plate out of our own art, so each side keeps its
own steel: everything left of LEFT_CUT moves 92 to the left, everything from RIGHT_CUT on moves 92 to
the right, and the 92 pixels before each cut are painted twice.  Both cuts sit where the art repeats
every 92 pixels (the cells and the rail), so the joins do not show.  Every offset is a multiple of four,
so the DXT5 blocks are copied whole and nothing is recompressed.  Only BAND changes, the middle piece
drawPainting cuts out; the radar and the selection pieces are the narrow painting's own pixels.

A run with mods plays the Classic layout alone, which draws the painting's NoTabs copy, so that is the
one widened.  ControlBar::initWindows widens the grid to match (ControlBar_needsWideCommandGrid), and
ControlBarScheme draws <image>Wide, mapped in ReforgedHud<Side>CommandBar.ini, while it does.

    python Tools/wide_command_bar.py [out folder]
        writes ReforgedHud<Side>CommandBarNoTabsWide.dds from ReforgedHud<Side>CommandBarNoTabs.dds,
        into Data/Art/Textures unless a folder is named
"""
import os
import struct
import sys

TEXTURES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Art", "Textures")
SIDES = ("America", "China", "Gla")
STEP = 92                   # one command column at 1920x1080
LEFT_CUT, RIGHT_CUT = 708, 1252   # right of every side's money shoulder: at 1208 China's horn showed twice
BAND = (440, 1476)          # the middle piece: drawPainting's seams at design 182 and 616, to a block
HEADER = 128
BLOCK = 16                  # bytes in a DXT5 block of 4x4 texels


def source_x(x):
    if x < LEFT_CUT:
        return x + STEP
    if x >= RIGHT_CUT:
        return x - STEP
    return x


def widen(data):
    if data[:4] != b"DDS " or data[84:88] != b"DXT5":
        raise SystemExit("expected a DXT5 dds, got %r" % data[84:88])
    height, width = struct.unpack("<II", data[12:20])
    blocks_x = width // 4
    out = bytearray(data)
    for block_y in range(height // 4):
        row = HEADER + block_y * blocks_x * BLOCK
        for block_x in range(BAND[0] // 4, BAND[1] // 4):
            source = row + (source_x(block_x * 4) // 4) * BLOCK
            target = row + block_x * BLOCK
            out[target:target + BLOCK] = data[source:source + BLOCK]
    return bytes(out)


def main():
    out_folder = sys.argv[1] if len(sys.argv) > 1 else TEXTURES
    for side in SIDES:
        with open(os.path.join(TEXTURES, "ReforgedHud%sCommandBarNoTabs.dds" % side), "rb") as source:
            data = source.read()
        path = os.path.join(out_folder, "ReforgedHud%sCommandBarNoTabsWide.dds" % side)
        with open(path, "wb") as target:
            target.write(widen(data))
        print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    main()
