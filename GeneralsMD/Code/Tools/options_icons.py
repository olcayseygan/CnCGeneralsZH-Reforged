"""The menus' marks: one for each page of the options screen's rail, the magnifier of its search, then the
online pages' keys and ranks (OnlineHome.cpp, homeIcon).

64x64 cells in one 1024x128 texture, drawn 15 to 26 pixels tall at 1080: outlines of our own in white
on nothing, so the code tints them to the line's ink (green on the open page).  Every shape is
written on a 24 unit grid, painted at 4x and box filtered down.

    python Tools/options_icons.py [--sheet PNG]
        writes Data/Art/Textures/ReforgedOptionsIcons.tga and the ReforgedOptionsIcons.ini that maps the
        cells; --sheet also writes them at 20 to 40 px on the menu's black, for looking at."""
import argparse
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURE = "ReforgedOptionsIcons.tga"
OUT_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", TEXTURE)
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", "ReforgedOptionsIcons.ini")

CELL = 64
SHEET = (1024, 128)
COLUMNS = SHEET[0] // CELL
OVERSAMPLE = 4
GRID = 24
MARGIN = 2                                      # texels clear round a cell, so a filtered edge never meets its neighbour
STROKE = 2.2                                    # on the grid
CORNER = 6


def gear_teeth():
    """Eight teeth round the gear, each narrower at its end."""
    diagonal = 0.707
    outward = ((0, 1), (diagonal, diagonal), (1, 0), (diagonal, -diagonal), (0, -1), (-diagonal, -diagonal), (-1, 0), (-diagonal, diagonal))
    corners = ((7.4, 2.7), (11.4, 1.7), (11.4, -1.7), (7.4, -2.7))      # from the gear's middle, out and to the side
    return [("shape", *(GRID / 2 + part for out, side in corners for part in (x * out - y * side, y * out + x * side))) for x, y in outward]


# name -> its strokes: line x0 y0 x1 y1, box and round the same, dot and ring x y radius,
# arc x y radius from to (degrees), shape a filled outline's points
ICONS = {
    "New": [("shape", 12, 1, 14.5, 9.5, 23, 12, 14.5, 14.5, 12, 23, 9.5, 14.5, 1, 12, 9.5, 9.5)],
    "System": [("line", 3, 7, 21, 7), ("line", 3, 17, 21, 17), ("dot", 9, 7, 3), ("dot", 15, 17, 3)],
    "Graphics": [("box", 2, 4, 22, 17), ("line", 12, 17, 12, 21), ("line", 7, 21, 17, 21)],
    "Audio": [("shape", 2, 9, 7, 9, 12, 4, 12, 20, 7, 15, 2, 15), ("arc", 12, 12, 4.5, -50, 50),
              ("arc", 12, 12, 9, -50, 50)],
    "Controls": [("round", 6, 2, 18, 22), ("line", 12, 6, 12, 10)],
    "Interface": [("box", 2, 3, 22, 21), ("shape", 2, 16, 22, 16, 22, 21, 2, 21), ("line", 15, 6.5, 19, 6.5)],
    "Hotkeys": [("box", 1, 5, 23, 19), ("line", 5, 9.5, 7, 9.5), ("line", 11, 9.5, 13, 9.5),
                ("line", 17, 9.5, 19, 9.5), ("line", 7, 14.5, 17, 14.5)],
    "Search": [("ring", 10, 10, 7), ("line", 15, 15, 22, 22)],
    "Gear": [("ring", 12, 12, 8.6), ("ring", 12, 12, 3.6)] + gear_teeth(),
    "Power": [("arc", 12, 13, 9, -58, 238), ("line", 12, 2, 12, 12)],
    "Pencil": [("shape", 2, 22, 3.6, 15.6, 8.4, 20.4), ("shape", 5, 14.2, 15, 4.2, 19.8, 9, 9.8, 19),
               ("shape", 16.4, 2.8, 18.6, 0.8, 23.2, 5.4, 21.2, 7.6)],
    "Replay": [("ring", 12, 12, 10), ("shape", 9, 7, 17, 12, 9, 17)],
    "Leave": [("line", 13, 3, 3, 3), ("line", 3, 3, 3, 21), ("line", 3, 21, 13, 21), ("line", 9, 12, 21, 12),
              ("line", 16, 7, 21, 12), ("line", 16, 17, 21, 12)],
    "Leader": [("shape", 12, 1.5, 14.9, 8.6, 22.5, 9.1, 16.7, 14, 18.6, 21.5, 12, 17.4, 5.4, 21.5, 7.3, 14, 1.5, 9.1, 9.1, 8.6)],
    "Officer": [("line", 4, 11, 12, 4), ("line", 12, 4, 20, 11), ("line", 4, 20, 12, 13), ("line", 12, 13, 20, 20)],
    "Map": [("line", 3, 6, 9, 3), ("line", 9, 3, 15, 6), ("line", 15, 6, 21, 3), ("line", 21, 3, 21, 18), ("line", 21, 18, 15, 21),
            ("line", 15, 21, 9, 18), ("line", 9, 18, 3, 21), ("line", 3, 21, 3, 6), ("line", 9, 3, 9, 18), ("line", 15, 6, 15, 21)],
    "Back": [("shape", 17, 3, 17, 21, 6, 12)],
    "Forward": [("shape", 7, 3, 7, 21, 18, 12)],
    "Infantry": [("ring", 12, 6, 4), ("shape", 4, 22, 6, 13, 18, 13, 20, 22)],
    "Vehicle": [("shape", 2, 19, 4, 14, 20, 14, 22, 19), ("shape", 8, 14, 9, 9, 15, 9, 16, 14), ("line", 9, 11, 1, 9)],
    "Aircraft": [("shape", 12, 1, 14, 9, 23, 15, 23, 17, 14, 15, 13, 20, 16, 23, 8, 23, 11, 20, 10, 15, 1, 17, 1, 15, 10, 9)],
    "Building": [("shape", 2, 22, 2, 10, 9, 14, 9, 10, 16, 14, 16, 2, 21, 2, 22, 22)],
}


def cell(strokes):
    """One mark as a white picture whose alpha is the shape."""
    size = CELL * OVERSAMPLE
    margin = MARGIN * OVERSAMPLE
    unit = (size - 2 * margin) / GRID
    weight = round(STROKE * unit)
    mask = Image.new("L", (size, size))
    pen = ImageDraw.Draw(mask)
    for form, *numbers in strokes:
        if form in ("dot", "ring", "arc"):
            x, y, radius = (number * unit for number in numbers[:3])
            circle = (margin + x - radius, margin + y - radius, margin + x + radius, margin + y + radius)
            if form == "arc":
                pen.arc(circle, numbers[3], numbers[4], 255, weight)
            else:
                pen.ellipse(circle, fill=255 if form == "dot" else None, outline=255, width=weight)
            continue
        at = [margin + number * unit for number in numbers]
        if form == "line":
            pen.line(at, 255, weight)
        elif form == "box":
            pen.rectangle(at, outline=255, width=weight)
        elif form == "round":
            pen.rounded_rectangle(at, radius=CORNER * unit, outline=255, width=weight)
        else:
            pen.polygon(at, 255)
    white = Image.new("RGBA", (CELL, CELL), (255, 255, 255, 0))
    white.putalpha(mask.resize((CELL, CELL), Image.BOX))
    return white


def place(index):
    """A mark's cell on the sheet: left, top, right, bottom."""
    left, top = index % COLUMNS * CELL, index // COLUMNS * CELL
    return left, top, left + CELL, top + CELL


def texture():
    sheet = Image.new("RGBA", SHEET, (255, 255, 255, 0))
    for index, strokes in enumerate(ICONS.values()):
        sheet.paste(cell(strokes), place(index)[:2])
    return sheet


def check(sheet):
    for index, name in enumerate(ICONS):
        alpha = sheet.crop(place(index)).getchannel("A")
        left, top, right, bottom = alpha.getbbox()
        assert min(left, top, CELL - right, CELL - bottom) >= 1, "%s touches its cell's edge: %s" % (name, alpha.getbbox())
        assert sum(alpha.histogram()[128:]) > CELL * CELL // 10, "%s is a speck" % name


def ini_text():
    blocks = ["; The menus' marks, white for the code to tint: the options screen's, then the online pages'.\n"
              "; Written by Tools/options_icons.py with Art/Textures/%s; do not edit by hand.\n" % TEXTURE]
    for index, name in enumerate(ICONS):
        blocks.append("MappedImage ReforgedOptionsIcon%s\n"
                      "  Texture = %s\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (name, TEXTURE, *SHEET, *place(index)))
    return "\n".join(blocks)


def contact_sheet(sheet, path):
    sizes = (20, 22, 26, 40)
    board = Image.new("RGBA", (len(ICONS) * 60 + 20, 200), (6, 6, 8, 255))
    for index in range(len(ICONS)):
        mark = sheet.crop(place(index))
        y = 12
        for size in sizes:
            board.alpha_composite(mark.resize((size, size), Image.BOX), (16 + index * 60, y))
            y += size + 16
    board.save(path)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    sheet = texture()
    check(sheet)
    sheet.save(OUT_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text())
    print(OUT_PATH)
    print(INI_PATH)
    if chosen.sheet:
        contact_sheet(sheet, chosen.sheet)
        print(chosen.sheet)


if __name__ == "__main__":
    main()
