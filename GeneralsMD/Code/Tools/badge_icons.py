"""The zerohour.gg player badges as small icons for the game's online screens.

Eight 32x32 cells in one 256x32 texture, drawn beside a player's nick at 16 to 22 pixels tall:
the six supporter grades share one shield, tinted by grade in the site's colours (kit.css, Iron,
Bronze, Silver, Gold, Emerald, Reforged) and marked by grade so they part without colour too (one,
two and three chevrons, a star, a star over a chevron, and Reforged's star over a chevron on a
blue and red shield with a gold rim); the Bug Hunter is a bug on the dozer's hazard yellow; Special
Thanks is a gold star on a graphite roundel with a double gold rim.  Every icon has a dark outline
so it reads on the menu's dark blue, and the background is transparent.  Each cell is drawn at 4x
and box filtered down.

    python Tools/badge_icons.py [--sheet PNG]
        writes Data/Art/Textures/ReforgedBadges.tga and the ReforgedBadges.ini that maps the cells;
        --sheet also writes a contact sheet (4x and 18 px on dark navy) for looking at."""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", "ReforgedBadges.tga")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", "ReforgedBadges.ini")

CELL = 32
SS = 4
BIG = CELL * SS
NAMES = ["ReforgedBadgeSupporter%d" % grade for grade in range(1, 7)] + ["ReforgedBadgeHunter", "ReforgedBadgeThanks", "ReforgedBadgeAdmin"]

OUTLINE = "#0c1220"
# body top, body bottom, rim, mark: kit.css .supporter--N
GRADES = {
    1: ("#5a5e65", "#3b3e44", "#8a8f96", "#eef0f2"),
    2: ("#d39a66", "#b97a45", "#7a4a22", "#1b0f05"),
    3: ("#e6e9ee", "#b3b9c1", "#7d848d", "#14171b"),
    4: ("#f8d977", "#dcaa2c", "#8a6510", "#1c1402"),
    5: ("#3fd394", "#1aa36b", "#0b6440", "#02130c"),
}
BLUE, RED, GOLD = "#4459b6", "#b8261f", "#f2c230"
HAZARD, HAZARD_INK = "#f3c623", "#16130a"
GRAPHITE_TOP, GRAPHITE_FOOT, RARE = "#3a3c41", "#232428", "#ead08a"

# the shield in cell pixels: square shoulders cut at the top, flanks, a point at the foot
SHIELD = [(6, 3), (26, 3), (29, 6), (29, 16), (16, 30), (3, 16), (3, 6)]


def rgb(colour):
    return tuple(int(colour[i:i + 2], 16) for i in (1, 3, 5))


def big(points):
    return [(x * SS, y * SS) for x, y in points]


def mask(draw_fn):
    m = Image.new("L", (BIG, BIG), 0)
    draw_fn(ImageDraw.Draw(m))
    return m


def grow(m, px):
    """Dilate (px > 0) or erode (px < 0) a mask by px big pixels."""
    size = 2 * abs(px) + 1
    return m.filter(ImageFilter.MaxFilter(size) if px > 0 else ImageFilter.MinFilter(size))


def gradient(top, foot):
    g = Image.new("RGB", (1, BIG))
    a, b = rgb(top), rgb(foot)
    for y in range(BIG):
        t = y / (BIG - 1)
        g.putpixel((0, y), tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3)))
    return g.resize((BIG, BIG))


def lay(canvas, fill, m):
    """Paint fill (a colour or an RGB image) through mask m."""
    layer = fill.convert("RGBA") if isinstance(fill, Image.Image) else Image.new("RGBA", (BIG, BIG), rgb(fill) + (255,))
    layer.putalpha(m)
    canvas.alpha_composite(layer)


def star(cx, cy, r, inner=0.42, turn=-90):
    pts = []
    for i in range(10):
        rr = r if i % 2 == 0 else r * inner
        a = math.radians(turn + i * 36)
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return pts


def chevron(cx, y, half, thick, drop):
    """A rank chevron pointing up, apex at (cx, y), in cell pixels."""
    return [(cx - half, y + drop), (cx, y), (cx + half, y + drop),
            (cx + half, y + drop + thick), (cx, y + thick), (cx - half, y + drop + thick)]


def outlined_marks(canvas, shapes, ink, edge):
    """Polygons (cell pixels) in ink with a thin edge round them, so a mark holds on any body."""
    m = mask(lambda d: [d.polygon(big(s), fill=255) for s in shapes])
    lay(canvas, edge, grow(m, 3))
    lay(canvas, ink, m)


def framed(canvas, outline_poly, rim, body, rim_px=6, ellipse=False):
    """Dark outline, rim band, body: the three bands every badge stands in."""
    shape = mask(lambda d: d.ellipse(big(outline_poly), fill=255) if ellipse else d.polygon(big(outline_poly), fill=255))
    lay(canvas, OUTLINE, grow(shape, 5))
    lay(canvas, rim, shape)
    inner = grow(shape, -rim_px)
    lay(canvas, body, inner)
    # a lit line under the rim's top edge: depth without a bevel
    lit = Image.new("L", (BIG, BIG), 0)
    lit.paste(inner.crop((0, 0, BIG, BIG - 3)), (0, 3))
    hi = Image.eval(Image.composite(Image.new("L", (BIG, BIG), 0), inner, lit), lambda v: v * 50 // 255)
    lay(canvas, "#ffffff", hi)
    return inner


def supporter(grade):
    c = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    if grade == 6:
        halves = Image.new("RGB", (BIG, BIG), rgb(BLUE))
        halves.paste(gradient(RED, "#8f1c16").crop((BIG // 2, 0, BIG, BIG)), (BIG // 2, 0))
        halves.paste(gradient(BLUE, "#33448f").crop((0, 0, BIG // 2, BIG)), (0, 0))
        inner = framed(c, SHIELD, GOLD, halves, rim_px=8)
        # a second, darker gold line inside the rim: the top grade's richer frame
        lay(c, "#8a6510", Image.composite(inner, Image.new("L", (BIG, BIG), 0), Image.eval(grow(inner, -3), lambda v: 255 - v)))
        ink, edge = GOLD, OUTLINE
    else:
        top, foot, rim, ink = GRADES[grade]
        framed(c, SHIELD, rim, gradient(top, foot))
        edge = rim
    if grade <= 3:
        rows = {1: [12.5], 2: [9.5, 15.5], 3: [7.5, 12.5, 17.5]}[grade]
        outlined_marks(c, [chevron(16, y, 8, 3.2, 5) for y in rows], ink, edge)
    else:
        marks = [star(16, 12.2 if grade > 4 else 14, 7.2 if grade > 4 else 8.5)]
        if grade > 4:
            marks.append(chevron(16, 19.5, 6.5, 2.6, 4))
        outlined_marks(c, marks, ink, edge)
    return c


def hunter():
    c = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    plate = [(7, 3), (25, 3), (29, 7), (29, 25), (25, 29), (7, 29), (3, 25), (3, 7)]
    inner = framed(c, plate, HAZARD_INK, HAZARD, rim_px=5)
    # hazard slashes along the foot, as the site's badge has them
    stripes = mask(lambda d: [d.polygon(big([(x, 29), (x + 3, 23.5), (x + 5.5, 23.5), (x + 2.5, 29)]), fill=255)
                              for x in range(-2, 32, 5)])
    lay(c, HAZARD_INK, Image.composite(stripes, Image.new("L", (BIG, BIG), 0), inner))
    bug = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(bug)
    w = int(1.5 * SS)
    for y0, y1, dx in ((10.5, 8.5, 5.5), (13.5, 13.5, 6), (16.5, 18.5, 5.5)):
        d.line(big([(16 - dx, y1), (16, y0)]), fill=255, width=w)
        d.line(big([(16 + dx, y1), (16, y0)]), fill=255, width=w)
    d.line(big([(14.5, 6.5), (12, 3.8)]), fill=255, width=w)
    d.line(big([(17.5, 6.5), (20, 3.8)]), fill=255, width=w)
    d.ellipse(big([(13.2, 5.2), (18.8, 9.6)]), fill=255)
    d.ellipse(big([(11.5, 8.8), (20.5, 21.5)]), fill=255)
    lay(c, HAZARD, grow(bug, 3))
    lay(c, HAZARD_INK, bug)
    # the wing seam, in the plate's yellow
    seam = mask(lambda d: d.line(big([(16, 10.5), (16, 20.5)]), fill=255, width=int(1.1 * SS)))
    lay(c, HAZARD, seam)
    return c


def thanks():
    c = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    disc = [(2.5, 2.5), (29.5, 29.5)]
    shape = mask(lambda d: d.ellipse(big(disc), fill=255))
    lay(c, OUTLINE, grow(shape, 5))
    lay(c, RARE, shape)                       # outer gold ring
    lay(c, "#141518", grow(shape, -5))        # dark gap
    lay(c, "#a8925a", grow(shape, -8))        # inner ring, gold half mixed into the dark
    body = grow(shape, -11)
    lay(c, gradient(GRAPHITE_TOP, GRAPHITE_FOOT), body)
    outlined_marks(c, [star(16, 16.6, 9.2, 0.44)], RARE, "#141518")
    return c


def admin():
    """High-command crimson-and-gold shield with crowned five-point star for site admins."""
    c = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    inner = framed(c, SHIELD, GOLD, gradient("#da2c26", "#7c1210"), rim_px=7)
    lay(c, "#8a6510", Image.composite(inner, Image.new("L", (BIG, BIG), 0), Image.eval(grow(inner, -3), lambda v: 255 - v)))
    crown = [(9.5, 8.2), (12.0, 6.2), (16.0, 7.8), (20.0, 6.2), (22.5, 8.2), (21.5, 9.8), (10.5, 9.8)]
    outlined_marks(c, [star(16, 15.8, 7.4), crown], "#ffe070", OUTLINE)
    return c


def cells():
    return [supporter(g) for g in range(1, 7)] + [hunter(), thanks(), admin()]


def shrink(img, size):
    return img.convert("RGBa").resize((size, size), Image.BOX).convert("RGBA")


def texture_width():
    need = CELL * len(NAMES)
    w = CELL
    while w < need:
        w *= 2
    return w


def texture():
    tex = Image.new("RGBA", (texture_width(), CELL), (0, 0, 0, 0))
    for i, cell in enumerate(cells()):
        tex.paste(shrink(cell, CELL), (i * CELL, 0))
    return tex


def ini_text(width):
    blocks = ["""; The zerohour.gg player badges drawn beside a nick: six supporter grades, Bug Hunter, Special Thanks, Admin.
; Written by Tools/badge_icons.py with Art/Textures/ReforgedBadges.tga; do not edit by hand.  Mapped
; images are not in the multiplayer INI checksum.
"""]
    for i, name in enumerate(NAMES):
        blocks.append("""MappedImage %s
  Texture = ReforgedBadges.tga
  TextureWidth = %d
  TextureHeight = %d
  Coords = Left:%d Top:0 Right:%d Bottom:%d
  Status = NONE
End
""" % (name, width, CELL, i * CELL, (i + 1) * CELL, CELL))
    return "\n".join(blocks)


def contact_sheet(tex, path):
    """The cells at 4x and at 18 px on the menu's dark navy, beside a lit blue line."""
    n = len(NAMES)
    sheet = Image.new("RGBA", (n * 140 + 20, 260), (10, 14, 34, 255))
    d = ImageDraw.Draw(sheet)
    d.line([(10, 150), (sheet.width - 10, 150)], fill=(47, 55, 168, 255))
    for i in range(n):
        cell = tex.crop((i * CELL, 0, (i + 1) * CELL, CELL))
        sheet.alpha_composite(cell.resize((128, 128), Image.NEAREST), (16 + i * 140, 10))
        for j, size in enumerate((16, 18, 22)):
            sheet.alpha_composite(shrink(cell, size), (30 + i * 140 + j * 30, 170))
        sheet.alpha_composite(shrink(cell, 18), (30 + i * 140, 215))
        d.text((54 + i * 140, 218), "nick", fill=(236, 238, 242, 255))
    sheet.save(path)


def check(tex):
    assert tex.size == (texture_width(), CELL)
    for i in range(len(NAMES)):
        a = tex.crop((i * CELL, 0, (i + 1) * CELL, CELL)).getchannel("A")
        assert a.getpixel((0, 0)) == 0 and a.getpixel((16, 16)) == 255, NAMES[i]
        # a cell's art stays inside its own cell, a texel clear of the next one's edge
        assert max(a.crop((0, 0, 1, CELL)).getdata()) == 0 and max(a.crop((CELL - 1, 0, CELL, CELL)).getdata()) == 0, NAMES[i]


def main():
    tex = texture()
    check(tex)
    tex.save(OUT_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text(tex.width))
    print(OUT_PATH)
    print(INI_PATH)
    if "--sheet" in sys.argv:
        path = sys.argv[sys.argv.index("--sheet") + 1]
        contact_sheet(tex, path)
        print(path)


if __name__ == "__main__":
    main()
