"""The platform marks the lobbies draw before a player's name: Windows, Linux, macOS, Android.

Four 64x64 cells in one 256x64 texture, drawn at the name's height (16 to 40 pixels): plain shapes of
our own in white with a dark outline, so the game tints them to the line's ink (UIStyle::drawPlatform)
and they read on the menu's dark blue.  A four-pane window, a penguin, an apple with a leaf and a bite,
a robot's dome head with two antennae.  Each cell is drawn at 4x and box filtered down.

    python Tools/platform_icons.py [--sheet PNG]
        writes Data/Art/Textures/ReforgedPlatforms.tga and the ReforgedPlatforms.ini that maps the cells;
        --sheet also writes a contact sheet (4x and 16 to 40 px on dark navy) for looking at."""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_PATH = os.path.join(HERE, "..", "Data", "Art", "Textures", "ReforgedPlatforms.tga")
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", "ReforgedPlatforms.ini")

CELL = 64
SS = 4
BIG = CELL * SS
NAMES = ["ReforgedPlatformWindows", "ReforgedPlatformLinux", "ReforgedPlatformMac", "ReforgedPlatformAndroid"]
OUTLINE = (12, 18, 32, 255)
INK = (255, 255, 255, 255)


def b(v):
    return v * SS


def box(x0, y0, x1, y1):
    return [b(x0), b(y0), b(x1), b(y1)]


def circle(cx, cy, r):
    return box(cx - r, cy - r, cx + r, cy + r)


def windows(d, cut):
    for x, y in ((8, 9), (34, 9), (8, 35), (34, 35)):
        d.rectangle(box(x, y, x + 22, y + 20), fill=255)


def linux(d, cut):
    d.ellipse(box(15, 20, 49, 57), fill=255)		# body
    d.ellipse(circle(32, 17, 11), fill=255)		# head
    d.ellipse(box(11, 51, 30, 60), fill=255)		# feet
    d.ellipse(box(34, 51, 53, 60), fill=255)
    cut.ellipse(box(23, 29, 41, 54), fill=255)		# belly
    cut.ellipse(circle(28, 15, 2.6), fill=255)		# eyes
    cut.ellipse(circle(36, 15, 2.6), fill=255)


def mac(d, cut):
    d.ellipse(circle(24, 39, 16), fill=255)
    d.ellipse(circle(40, 39, 16), fill=255)
    d.ellipse(box(14, 30, 50, 58), fill=255)
    cut.ellipse(circle(32, 21, 5), fill=255)		# the notch the stem sits in
    cut.ellipse(circle(58, 35, 8), fill=255)		# the bite
    # the leaf, a lens tilted up and right over the notch
    cx, cy, rx, ry, turn = 37.0, 12.0, 8.0, 3.6, math.radians(-40)
    pts = []
    for k in range(48):
        a = 2 * math.pi * k / 48
        x, y = rx * math.cos(a), ry * math.sin(a)
        pts.append((b(cx + x * math.cos(turn) - y * math.sin(turn)), b(cy + x * math.sin(turn) + y * math.cos(turn))))
    d.polygon(pts, fill=255)


def android(d, cut):
    d.pieslice(box(6, 24, 58, 76), 180, 360, fill=255)		# the dome, its flat side down at 50
    d.line([(b(21), b(30)), (b(14), b(15))], fill=255, width=round(b(3.4)))
    d.line([(b(43), b(30)), (b(50), b(15))], fill=255, width=round(b(3.4)))
    d.ellipse(circle(14, 15, 1.7), fill=255)
    d.ellipse(circle(50, 15, 1.7), fill=255)
    cut.ellipse(circle(21, 40, 3.4), fill=255)		# eyes
    cut.ellipse(circle(43, 40, 3.4), fill=255)


def cell(draw_fn):
    shape = Image.new("L", (BIG, BIG), 0)
    holes = Image.new("L", (BIG, BIG), 0)
    draw_fn(ImageDraw.Draw(shape), ImageDraw.Draw(holes))
    shape = Image.composite(Image.new("L", (BIG, BIG), 0), shape, holes)
    edge = shape.filter(ImageFilter.MaxFilter(2 * SS + 1)).filter(ImageFilter.MaxFilter(2 * SS + 1))
    c = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    c.paste(Image.new("RGBA", (BIG, BIG), OUTLINE), (0, 0), edge)
    c.paste(Image.new("RGBA", (BIG, BIG), INK), (0, 0), shape)
    return c


def shrink(img, size):
    return img.convert("RGBa").resize((size, size), Image.BOX).convert("RGBA")


def texture():
    tex = Image.new("RGBA", (CELL * len(NAMES), CELL), (0, 0, 0, 0))
    for i, fn in enumerate((windows, linux, mac, android)):
        tex.paste(shrink(cell(fn), CELL), (i * CELL, 0))
    return tex


def ini_text(width):
    blocks = ["""; The platform marks drawn before a player's name in the lobbies: Windows, Linux, macOS, Android.
; Written by Tools/platform_icons.py with Art/Textures/ReforgedPlatforms.tga; do not edit by hand.  Mapped
; images are not in the multiplayer INI checksum, and the texture is kept out of it in CMakeLists.txt.
"""]
    for i, name in enumerate(NAMES):
        blocks.append("""MappedImage %s
  Texture = ReforgedPlatforms.tga
  TextureWidth = %d
  TextureHeight = %d
  Coords = Left:%d Top:0 Right:%d Bottom:%d
  Status = NONE
End
""" % (name, width, CELL, i * CELL, (i + 1) * CELL, CELL))
    return "\n".join(blocks)


def contact_sheet(tex, path):
    """Each cell at 2x, then at 16, 20, 28 and 40 px in white and in gold, on the menu's dark navy."""
    n = len(NAMES)
    sheet = Image.new("RGBA", (n * 230 + 20, 230), (10, 14, 34, 255))
    for i in range(n):
        c = tex.crop((i * CELL, 0, (i + 1) * CELL, CELL))
        sheet.alpha_composite(c.resize((128, 128), Image.NEAREST), (16 + i * 230, 10))
        x = 16 + i * 230
        for size in (16, 20, 28, 40):
            small = shrink(c, size)
            sheet.alpha_composite(small, (x, 150))
            gold = Image.new("RGBA", small.size, (242, 194, 48, 255))
            gold.putalpha(small.getchannel("A"))
            tinted = Image.composite(gold, small, small.convert("L").point(lambda v: 255 if v > 128 else 0))
            sheet.alpha_composite(tinted, (x, 195))
            x += size + 8
    sheet.save(path)


def check(tex):
    assert tex.size == (CELL * len(NAMES), CELL)
    for i in range(len(NAMES)):
        a = tex.crop((i * CELL, 0, (i + 1) * CELL, CELL)).getchannel("A")
        assert a.getpixel((0, 0)) == 0, NAMES[i]
        assert sum(1 for v in a.getdata() if v > 128) > CELL * CELL // 6, NAMES[i]		# a mark, not a speck
        # a cell's art stays inside its own cell, a texel clear of every edge
        for edge in ((0, 0, 1, CELL), (CELL - 1, 0, CELL, CELL), (0, 0, CELL, 1), (0, CELL - 1, CELL, CELL)):
            assert max(a.crop(edge).getdata()) == 0, NAMES[i]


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
