"""The match clock's pieces (GameClient/MatchClock.cpp): Apocalypse's gauge plate on the command bar's rail,
right of the money tab (the owner's pick 1 of experiments/apoc-hud-designs, 2026-11-30), one for each side's
bar, and the marks the code lays in its wells.

ReforgedMatchClock.tga, every piece at its 1920x1080 size:
    Gauge<Side>    the plate, America's, China's, the GLA's and Turkiye's, each built the way its bar is
                   (hud_command_bar's painter and BAR_LOOKS): round 18's three tiers, four wells sunk in it
                   (the night and times, the cycle's channel, the seats, the boss and gate), the side's
                   outline, corners and fittings.  GAUGE is the canvas, PLATE the plate in it, WELLS the
                   wells; MatchClock.cpp holds the same numbers.
    Alarm          the foot well's glass lit blood red from below, laid over it while a boss is announced
    Sun, Moon, BloodMoon    the marks that ride the cycle's channel and stand before the night's number
    Skull          the boss's mark
    Arrow0..7      the gate's bearing, a ring round an arrowhead, 0 up (north on the radar), 45 degrees a step
    Lamp, LampGlint, LampOut    a seat's lamp (white, tinted to the player's colour by the code), its glint
                   and light keyline laid on untinted, and a fallen seat's dark struck lamp
ReforgedMatchClock.ini maps every piece.  No word anywhere: the readouts are the game's own font.

    python Tools/hud_match_clock.py [--png DIR]     # writes Data/Art/Textures/ReforgedMatchClock.tga and the INI

HUD_SS=3 (the default) ships.  The marks are drawn eight times too big and brought down, which is the
antialiasing (recon_marks.py does the same)."""
import argparse
import math
import os

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

import hud_command_bar as H

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.join(HERE, "..", "Data", "Art", "Textures")
MAPPED = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated")

UP = 8
SUN = (255, 214, 110)
MOON = (214, 224, 240)
BLOOD = (220, 40, 30)

SHEET_W, SHEET_H = 512, 512
SIDES = ("America", "China", "Gla", "Turkiye")

# the gauge at 1080: its canvas stands at 1088,774, so the plate is 1100..1312 x 786..884 on the rail
GAUGE = (236, 126)
PLATE = (12, 12, 224, 110)
WELLS = dict(top=(22, 21, 214, 45), channel=(24, 52, 148, 60), seats=(156, 49, 214, 63), foot=(22, 68, 214, 98))
CORNER = {"machined": ("cut", 4), "terraced": ("notch", 3), "scavenged": ("cut", 4), "faceted": ("slant", 4)}

MARK = 28
MARKS = ("Sun", "Moon", "BloodMoon")
SMALL = 18                                      # the skull and the arrows
LAMP = 14

AT = {"Gauge" + s: (i % 2 * 240, i // 2 * 130, GAUGE[0], GAUGE[1]) for i, s in enumerate(SIDES)}
AT["Alarm"] = (0, 262, WELLS["foot"][2] - WELLS["foot"][0], WELLS["foot"][3] - WELLS["foot"][1])
AT.update({k: (i * 32, 298, MARK, MARK) for i, k in enumerate(MARKS)})
AT["Skull"] = (0, 330, SMALL, SMALL)
AT.update({"Arrow%d" % i: (22 + 22 * i, 330, SMALL, SMALL) for i in range(8)})
AT.update({k: (200 + 18 * i, 330, LAMP, LAMP) for i, k in enumerate(("Lamp", "LampGlint", "LampOut"))})


# ---------------------------------------------------------------------------------------------- the gauge
def well_shape(build, r, grow_by):
    """A well in the side's corner: 45 degree cuts, square notches, a 30 degree parallelogram, or the GLA's
    corners each cut its own way."""
    return H.shape(build, *H.grow(r, grow_by), CORNER[build][1])


def outline(build):
    """The plate's silhouette, each side its own; the foot is square, standing on the rail."""
    x0, y0, x1, y1 = PLATE
    if build == "machined":                     # America: 45 degree shoulders, the left one the longer, toward the money
        return [(x0, y1), (x0, y0 + 14), (x0 + 14, y0), (x1 - 10, y0), (x1, y0 + 10), (x1, y1)]
    if build == "terraced":                     # China: eaves flicking up at both ends over a stepped corner
        left = [(x0, y1), (x0, y0 + 18), (x0 + 4, y0 + 18), (x0 + 4, y0 + 10)]
        left += H.curve((x0 + 4, y0 + 10), (x0 - 2, y0 + 4), (x0 - 8, y0 - 4), 5)[1:]
        left += H.curve((x0 + 2, y0 + 2), (x0 + 22, y0), (x0 + 50, y0), 5)
        right = [(2 * ((x0 + x1) / 2) - x, y) for x, y in reversed(left)]
        return left + right
    if build == "scavenged":                    # the GLA: a bent sheet, lopsided, a scrap ear up on the right
        poly = [(x0 + 1, y1), (x0, y0 + 26), (x0 + 6, y0 + 9), (x0 + 30, y0 + 2), (x1 - 70, y0 + 1),
                (x1 - 52, y0 - 4), (x1 - 14, y0 - 6), (x1 - 6, y0 + 4), (x1 + 1, y0 + 30), (x1, y1)]
        return H.jitter(poly, 61, 1.6, 14)
    # Turkiye: a wide 30 degree chamfer on the left, a short cut on the right
    return [(x0, y1), (x0, y0 + 10), (x0 + 18, y0), (x1 - 6, y0), (x1, y0 + 6), (x1, y1)]


def fittings(p, build):
    """What each side fixes to its plate, all on the lip round the wells and the band under the foot well;
    nothing crosses a well."""
    x0, y0, x1, y1 = PLATE
    if build == "machined":                     # swept blue chevrons toward the money, a seam, octagon studs
        def swept(x, ya, yb, w, t):
            ym = (ya + yb) / 2
            return [(x, ya), (x - t, ya), (x - t - w, ym), (x - t, yb), (x, yb), (x - w, ym)]
        p.inlay([swept(176 + 9 * i, 101, 108, 5, 2.6) for i in range(3)], H.ACCENT, 0.7)
        p.inlay([H.plate(32, 16.5, 196, 17.5)], H.ACCENT, 0.5)                    # the plate's blue hairline
        p.inlay([H.plate(120, 100, 121, 109), H.plate(218, 22, 219, 44)], H.INKM, 0.8)
        for x in (17, 219):
            p.stud(x, 104, 2.4)
    elif build == "terraced":                   # a red lacquer band under the eaves, gold studs, rows of rivets
        p.inlay([H.plate(30, 15.5, 206, 18.2), H.plate(30, 101, 206, 102.8)], H.ACCENT, 0.3)
        p.bump([H.regular(x, 105, 2.4, 12) for x in (18, 218)], 2.2, 1.4, H.GOLDM)
        for x in range(36, 204, 21):
            p.rivet(x, 106, 1.8)
        for y in (54, 62):
            p.rivet(218.5, y, 1.7)
    elif build == "scavenged":                  # a patch sheet welded on crooked, odd bolts, no two alike
        sh = H.sheet(160, 100, 206, 109, -3)
        p.bump([sh], 1.4, 0.8, H.STEEL)
        for a, b in zip(sh, sh[1:] + sh[:1]):
            p.weld(a, b, seed=170 + int(a[0]), r=1.0)
        ear = H.sheet(176, 9, 206, 18, 4)
        p.bump([ear], 1.2, 0.7, H.STEEL)
        for a, b in zip(ear, ear[1:] + ear[:1]):
            p.weld(a, b, seed=190 + int(a[0]), r=0.9)
        for i, (x, y, r) in enumerate(((17, 104, 2.6), (183, 104.5, 2.0), (90, 105, 2.3), (218, 56, 1.9), (198, 13, 1.8))):
            p.bolt(x, y, r, seed=60 + i)
    else:                                       # an armour panel with a gap, range ticks, recessed fasteners
        p.bump([[(150, 101), (206, 101), (212, 109), (150, 109)]], 2.0, 0.9, H.STEEL)
        p.inlay([H.plate(148, 100, 149, 110)], H.INKM, 0.9)
        p.inlay([H.plate(x, 102, x + 1, 105 if i % 5 else 108) for i, x in enumerate(range(30, 142, 6))], H.INKM, 0.6)
        for x, y in ((17, 104), (219, 104), (219, 56)):
            p.inlay([H.regular(x, y, 2.6, 12)], H.DARK, 1.0)
            p.bump([H.regular(x, y, 1.4, 6)], 0.6, 0.6, H.STEEL)


def gauge(side):
    """One side's gauge plate on a GAUGE canvas, the plate in PLATE: the shell and the lip from the side's
    outline, the wells sunk through the lip, the fittings, then the side's light and finish."""
    look = H.BAR_LOOKS[side]
    build = look["build"]
    p = H.Painter(*GAUGE)
    p.tiers([outline(build)], None, 4.0, 7.0, 4.0, 2.2)
    for key, (grow_by, depth, lip) in dict(top=(1, 6, 2), channel=(2, 5, 1.6), seats=(1, 5, 1.6), foot=(1, 6, 2)).items():
        r = WELLS[key]
        poly = H.plate(*H.grow(r, grow_by)) if key == "channel" else well_shape(build, r, grow_by)
        p.sink([poly], depth, lip)
    fittings(p, build)
    if build == "faceted":                      # the plates' faint pixel camouflage, as the bar's
        rng = np.random.default_rng(5)
        n = H.ndimage.gaussian_filter(rng.standard_normal((GAUGE[1] // 4 + 1, GAUGE[0] // 4 + 1)), 1.4)
        n /= n.std()
        tone = np.kron(np.where(n < -0.5, 0.92, np.where(n > 0.6, 1.07, 1.0)).astype(np.float32), np.ones((4 * H.SS, 4 * H.SS), np.float32))
        tone = tone[:p.h.shape[0], :p.h.shape[1]]
        sel = (p.mat == H.STEEL) & p.alpha
        p.tint[sel] *= tone[sel]
    img = H.bar_finish(H.shade(p, look), p, look)
    if build == "faceted":                      # the turquoise LED line along the top lip and a lamp by the seats
        img = H.led(img, [((44, 16), (196, 16))], [(218.5, 66, H.TURQ)])
    return img


def alarm():
    """The foot well's glass lit from behind in blood red, brightest along its foot."""
    x0, y0, x1, y1 = WELLS["foot"]
    w, h = x1 - x0, y1 - y0
    a = np.zeros((h, w, 4), np.uint8)
    t = np.linspace(0.35, 1.0, h)[:, None]
    a[..., 0], a[..., 1], a[..., 2] = 150, 16, 12
    a[..., 3] = (t * 110).astype(np.uint8)
    return Image.fromarray(a, "RGBA")


# ---------------------------------------------------------------------------------------------- the marks
def keylined(rgb, white, blur, alpha):
    """a coloured shape with a soft dark edge round it"""
    edge = white.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: min(255, v * 3) * alpha // 255)
    a = ImageChops.lighter(white, edge)
    r, g, b = (white.point(lambda v, c=c: v * c // 255) for c in rgb)
    return Image.merge("RGBA", (r, g, b, a))


def mark(kind):
    n = MARK * UP
    m = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(m)
    c = n / 2
    if kind == "Sun":
        r = n * 0.22
        d.ellipse([c - r, c - r, c + r, c + r], fill=255)
        for i in range(8):
            t = 2 * math.pi * i / 8
            d.line([(c + r * 1.35 * math.cos(t), c + r * 1.35 * math.sin(t)),
                    (c + r * 1.85 * math.cos(t), c + r * 1.85 * math.sin(t))], fill=255, width=round(2.2 * UP))
        colour = SUN
    elif kind == "Moon":
        r = n * 0.34
        d.ellipse([c - r, c - r, c + r, c + r], fill=255)
        d.ellipse([c - r + r * 0.55, c - r - r * 0.25, c + r + r * 0.55, c + r - r * 0.25], fill=0)
        colour = MOON
    else:
        r = n * 0.34
        d.ellipse([c - r, c - r, c + r, c + r], fill=255)
        colour = BLOOD
    return keylined(colour, m, 1.4 * UP, 190).resize((MARK, MARK), Image.LANCZOS)


def skull():
    n = SMALL * UP
    m = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(m)
    d.ellipse([n * 0.12, n * 0.04, n * 0.88, n * 0.70], fill=255)
    d.rectangle([n * 0.28, n * 0.55, n * 0.72, n * 0.92], fill=255)
    for ex in (0.36, 0.64):
        d.ellipse([n * (ex - 0.12), n * 0.32, n * (ex + 0.12), n * 0.56], fill=0)
    d.polygon([(n * 0.5, n * 0.58), (n * 0.44, n * 0.70), (n * 0.56, n * 0.70)], fill=0)
    for tx in (0.40, 0.50, 0.60):
        d.rectangle([n * (tx - 0.015), n * 0.78, n * (tx + 0.015), n * 0.92], fill=0)
    return keylined((236, 226, 214), m, 1.2 * UP, 200).resize((SMALL, SMALL), Image.LANCZOS)


def arrow(step):
    """A ring and an arrowhead turned step * 45 degrees clockwise from up, with its shadow."""
    n = SMALL * UP
    c, r = n / 2, n / 2 - UP * 1.2
    b = math.radians(step * 45)
    ux, uy = math.sin(b), -math.cos(b)
    px, py = -uy, ux
    tip = (c + ux * r * 0.8, c + uy * r * 0.8)
    tail = (c - ux * r * 0.5, c - uy * r * 0.5)
    pts = [tip, (tail[0] + px * r * 0.55, tail[1] + py * r * 0.55), (c - ux * r * 0.15, c - uy * r * 0.15),
           (tail[0] - px * r * 0.55, tail[1] - py * r * 0.55)]
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([c - r, c - r, c + r, c + r], outline=(0, 0, 0, 160), width=round(3.2 * UP))
    d.ellipse([c - r, c - r, c + r, c + r], outline=BLOOD + (255,), width=round(2 * UP))
    d.polygon([(x + UP, y + UP) for x, y in pts], fill=(0, 0, 0, 200))
    d.polygon(pts, fill=BLOOD + (255,))
    return img.resize((SMALL, SMALL), Image.LANCZOS)


def lamp(kind):
    """A seat's lamp at LAMP: white for the code to tint (a dark rim round it), its glint alone, or a fallen
    seat's dark lamp struck through in red."""
    n = LAMP * UP
    c, r = n / 2, n / 2 - UP * 1.0
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if kind == "LampGlint":                     # with a light keyline, so a black or a dark player's lamp still reads
        d.ellipse([c - r, c - r, c + r, c + r], outline=(200, 206, 214, 150), width=round(0.9 * UP))
        d.ellipse([c - r * 0.45, c - r * 0.6, c + r * 0.1, c - r * 0.1], fill=(255, 255, 255, 150))
        return img.resize((LAMP, LAMP), Image.LANCZOS)
    d.ellipse([c - r - UP, c - r - UP, c + r + UP, c + r + UP], fill=(10, 12, 16, 255))
    if kind == "Lamp":
        d.ellipse([c - r, c - r, c + r, c + r], fill=(255, 255, 255, 255))
    else:
        d.ellipse([c - r, c - r, c + r, c + r], fill=(40, 42, 46, 255))
        k, w = r * 0.6, round(2 * UP)
        d.line([c - k, c - k, c + k, c + k], fill=BLOOD + (255,), width=w)
        d.line([c - k, c + k, c + k, c - k], fill=BLOOD + (255,), width=w)
    return img.resize((LAMP, LAMP), Image.LANCZOS)


# ---------------------------------------------------------------------------------------------- the sheet
def pieces():
    out = {"Gauge" + s: gauge(s) for s in SIDES}
    out["Alarm"] = alarm()
    out.update({k: mark(k) for k in MARKS})
    out["Skull"] = skull()
    out.update({"Arrow%d" % i: arrow(i) for i in range(8)})
    out.update({k: lamp(k) for k in ("Lamp", "LampGlint", "LampOut")})
    return out


def check(made):
    """Every piece at its box's size, no two boxes within 3 texels of each other, all on the sheet, and every
    well of every gauge on opaque plate."""
    boxes = sorted(AT.items())
    for name, (x, y, w, h) in boxes:
        assert made[name].size == (w, h), (name, made[name].size, (w, h))
        assert x >= 0 and y >= 0 and x + w <= SHEET_W and y + h <= SHEET_H, name
    for i, (a, (ax, ay, aw, ah)) in enumerate(boxes):
        for b, (bx, by, bw, bh) in boxes[i + 1:]:
            apart = bx >= ax + aw + 3 or ax >= bx + bw + 3 or by >= ay + ah + 3 or ay >= by + bh + 3
            assert apart, (a, b)
    for s in SIDES:
        alpha = np.asarray(made["Gauge" + s])[..., 3]
        for key, (x0, y0, x1, y1) in WELLS.items():
            assert alpha[y0:y1, x0:x1].min() == 255, (s, key)


def sheet(made):
    img = Image.new("RGBA", (SHEET_W, SHEET_H), (0, 0, 0, 0))
    for name, (x, y, w, h) in AT.items():
        img.paste(made[name], (x, y))
    return img


def mapped(name, box):
    x, y, w, h = box
    return ("MappedImage ReforgedMatchClock%s\n  Texture = ReforgedMatchClock.tga\n  TextureWidth = %d\n  TextureHeight = %d\n"
            "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n"
            % (name, SHEET_W, SHEET_H, x, y, x + w, y + h))


def ini():
    head = ("; The match clock's pieces (GameClient/MatchClock.cpp).  Written by Tools/hud_match_clock.py\n"
            "; with Art/Textures/ReforgedMatchClock.tga; do not edit by hand.  Mapped images are not in the\n"
            "; multiplayer INI checksum.\n\n")
    return head + "\n".join(mapped(name, box) for name, box in AT.items())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png", help="also write every piece and the sheet as PNGs here")
    args = ap.parse_args()
    made = pieces()
    check(made)
    img = sheet(made)
    path = os.path.join(TEXTURES, "ReforgedMatchClock.tga")
    img.save(path)
    print(path)
    path = os.path.join(MAPPED, "ReforgedMatchClock.ini")
    with open(path, "w", newline="\r\n") as f:
        f.write(ini())
    print(path)
    if args.png:
        os.makedirs(args.png, exist_ok=True)
        img.save(os.path.join(args.png, "ReforgedMatchClock.png"))
        for name, piece in made.items():
            piece.save(os.path.join(args.png, name + ".png"))


if __name__ == "__main__":
    main()
