"""The switched-off radar: what a side's minimap glass shows while its player has no radar, on the Reforged and Key
Grid layouts.  A dead scope sunk in the side's own steel, its arm parked, painted with hud_command_bar's painter:
America's octagon in brushed plate with a blue hairline and studs; China's stepped rings with a lacquer band and gold
studs, lacquer panels under nails past them; the GLA's hole in patched sheet metal with a cracked scope behind it and
the arm hanging where it stopped.

A glass is anything between 1:2 and 2:1.  The piece is square, SIZE a side; its middle, CORE a side, is what the
glass's short side always shows whole and the rest is wing: a wide glass uncovers it left and right, a tall one above
and below, so nothing is ever stretched.  The four corners past both are never seen.  CORE is about twice the glass's
height at 1920x1080.  W3DControlBar.cpp's drawSwitchedOffRadar lays it and counts on SIZE being twice CORE.

ReforgedHud<Side>RadarOff (1024x1024, DXT5) holds one piece at its top left corner, mapped as <Side>ProRadarOff by
MappedImages/HandCreated/ReforgedHudRadarOff.ini.

    python Tools/hud_radar_off.py --out DIR [--side all|America|China|Gla] [--dds Data/Art/Textures]

HUD_SS=3 (the default) ships.  --dds needs Pillow 11.2 or later."""
import argparse
import os

import numpy as np
from PIL import Image

import hud_command_bar as H
from hud_command_bar import (ACCENT, BRIGHT, DIM, GLASS, GOLDM, SHELL_TINT, STEEL, SS, Painter, jitter, octagon, regular,
                             sheet)

SIZE, CORE, SHEET = 928, 464, 1024
MID = SIZE / 2
HALF = CORE / 2
assert SIZE == 2 * CORE             # drawSwitchedOffRadar lays the piece at twice the glass's short side
SCOPE = 188                         # the scope's glass, its radius
UNLIT = 0.82                        # the whole piece a little darker than the bar round it: nothing in here is on
SIDES = ("America", "China", "Gla")


# ---------------------------------------------------------------------------------------------- shapes
def ground(p, height, tint=1.0, material=STEEL):
    """The whole canvas as one sheet with no edge: the piece's rim is wherever the glass cuts it."""
    p.h[:] = height
    p.alpha[:] = True
    p.limit[:] = True
    p.mat[:] = material
    p.tint[:] = tint


def offsets(p):
    y, x = np.mgrid[0:p.h.shape[0], 0:p.h.shape[1]].astype(np.float32)
    return x / SS - MID, y / SS - MID


def distance(p, octagonal=False):
    x, y = (np.abs(v) for v in offsets(p))
    return np.maximum(np.maximum(x, y), (x + y) / np.sqrt(2)) if octagonal else np.hypot(x, y)


def disc(p, d, radius, height, edge, tint=1.0, material=STEEL):
    """A boss laid over whatever is under it: everything inside the radius is levelled first."""
    inside = d < radius
    p.h = np.where(inside, height * np.clip((radius - d) / edge, 0.25, 1), p.h)
    p.mat[inside] = material
    p.tint[inside] = tint


def ring(p, d, inner, outer, height, edge, material):
    level = np.clip(np.minimum(d - inner, outer - d) / edge, 0, 1)
    p.h += level * height
    p.mat[level > 0.5] = material


def wing_boxes(near, far, reach):
    """A box in each of the four wings: near to far from the middle outward, reach to either side."""
    return [(MID + near, MID - reach, MID + far, MID + reach), (MID - far, MID - reach, MID - near, MID + reach),
            (MID - reach, MID + near, MID + reach, MID + far), (MID - reach, MID - far, MID + reach, MID - near)]


def around(count, radius, phase=0.0):
    return [(MID + radius * np.cos(phase + k * 2 * np.pi / count), MID + radius * np.sin(phase + k * 2 * np.pi / count))
            for k in range(count)]


def arm(p, degrees, length, material, width=9):
    """The sweep's arm, parked."""
    a = np.radians(degrees)
    ux, uy = np.cos(a), np.sin(a)
    blade = [[(MID - uy * width, MID + ux * width), (MID + ux * length - uy * 2, MID + uy * length + ux * 2),
              (MID + ux * length + uy * 2, MID + uy * length - ux * 2), (MID + uy * width, MID - ux * width)]]
    sl, m = p.local(blade)
    p.tint[sl][m] = 1.0
    p.bump(blade, 7.0, 3.0, material)


def etch(p, d, radii, reach):
    """The dead scope's lines, faint in the glass: range rings and a cross."""
    x, y = offsets(p)
    for r in radii:
        p.mat[np.abs(d - r) < 1.1] = DIM
    p.mat[((np.abs(x) < 1.1) | (np.abs(y) < 1.1)) & (d < reach)] = DIM


def scrap(p, poly, height, tint, seed):
    """One sheet laid over whatever is there: its own flat height above it, its own shade of rust and mill scale."""
    poly = jitter(poly, seed, 5, 20)
    sl, m = p.local([poly])
    p.h[sl] = np.where(m, height * np.clip(p.inside(m, "edt", p.open_sides(sl)) / 2.0, 0.35, 1), p.h[sl])
    p.mat[sl][m] = STEEL
    p.tint[sl][m] = tint


# ---------------------------------------------------------------------------------------------- the sides
def scope_america(p):
    ground(p, 8.0, 0.75)
    for near, far in ((244, 334), (350, 520)):
        p.recess([octagon(*box, 24) for box in wing_boxes(near, far, HALF - 26)], None, 5.0, 4.0)
    for x0, y0, x1, y1 in wing_boxes(341, 343, HALF - 40):
        p.stud(x0, y0, 6, 3.0)
        p.stud(x1, y1, 6, 3.0)
    d = distance(p, octagonal=True)
    disc(p, d, SCOPE + 32, 13.0, 8.0)
    ring(p, d, SCOPE + 14, SCOPE + 18, -1.5, 1.0, ACCENT)
    disc(p, d, SCOPE + 6, 16.0, 5.0)
    disc(p, d, SCOPE, 1.0, 1.0, material=GLASS)
    etch(p, d, (63, 125), SCOPE - 6)
    for x, y in around(8, SCOPE - 13):
        p.stud(x, y, 5, 3.0)
    arm(p, -90, 164, BRIGHT)
    disc(p, distance(p), 26, 12.0, 6.0)
    p.stud(MID, MID, 12, 4.0)


def scope_china(p):
    ground(p, 6.0, SHELL_TINT)
    for x0, y0, x1, y1 in wing_boxes(246, 446, HALF - 22):
        tall = y1 - y0 > x1 - x0
        halves = [(x0, y0, x1, MID - 10), (x0, MID + 10, x1, y1)] if tall else [(x0, y0, MID - 10, y1), (MID + 10, y0, x1, y1)]
        for left, top, right, foot in halves:
            p.bump([H.shape("terraced", left, top, right, foot, 10)], 3.0, 3.0, ACCENT)
            for row in range(3):
                for col in range(3):
                    nail = regular(left + (right - left) * (col + 0.5) / 3, top + (foot - top) * (row + 0.5) / 3, 8, 20)
                    p.bump([nail], 4.0, 7.0, GOLDM)
    d = distance(p)
    for radius, height in ((SCOPE + 38, 10.0), (SCOPE + 29, 14.0), (SCOPE + 8, 18.0)):
        disc(p, d, radius, height, 2.5)
    ring(p, d, SCOPE + 9, SCOPE + 26, 0.6, 1.5, ACCENT)
    disc(p, d, SCOPE, 1.0, 1.0, material=GLASS)
    etch(p, d, (60, 122), SCOPE - 5)
    p.bump([regular(x, y, 5, 14) for x, y in around(16, SCOPE + 17.5)], 3.0, 4.0, GOLDM)
    arm(p, -90, 164, GOLDM)
    disc(p, d, 30, 9.0, 2.5)
    disc(p, d, 21, 13.0, 2.5, material=ACCENT)
    p.bump([regular(MID, MID, 10, 20)], 5.0, 8.0, GOLDM)


def cracks(p, rng):
    """The glass knocked low on the right, its cracks running out."""
    hit = np.array([MID + 78, MID + 62])
    for k in range(9):
        a, at = k * 2 * np.pi / 9 + rng.uniform(-0.2, 0.2), hit
        for _ in range(int(rng.integers(3, 7))):
            following = at + rng.uniform(16, 34) * np.array([np.cos(a), np.sin(a)])
            side = np.array([-np.sin(a), np.cos(a)]) * 0.8
            sl, m = p.local([[tuple(at + side), tuple(following + side), tuple(following - side), tuple(at - side)]])
            p.mat[sl][m] = BRIGHT
            p.tint[sl][m] = 0.9
            at, a = following, a + rng.uniform(-0.5, 0.5)


def scope_gla(p):
    ground(p, 0.0, 1.0, GLASS)
    d = distance(p)
    etch(p, d, (60, 122, 180), SIZE)
    rng = np.random.default_rng(12)
    cracks(p, rng)
    arm(p, 118, 160, STEEL, 8)
    disc(p, d, 25, 10.0, 5.0, 0.8)
    p.bolt(MID, MID, 12, 3)
    points = 34
    angles = (np.arange(points) + rng.uniform(-0.4, 0.4, points)) * 2 * np.pi / points
    hole = [(MID + r * np.cos(a), MID + r * np.sin(a)) for a, r in zip(angles, rng.uniform(SCOPE - 9, SCOPE + 7, points))]
    torn = np.ones(p.h.shape, bool)
    sl, m = p.local([hole])
    torn[sl] &= ~m
    p.h = np.where(torn, 12 * np.clip(p.inside(torn, "edt", (True,) * 4) / 3.0, 0, 1), p.h)
    p.mat[torn] = STEEL
    p.tint[torn] = 0.72
    far = SIZE + 30
    for poly, height, tint, seed in ((sheet(-30, 200, 246, 460, 4), 15, 0.5, 3), (sheet(-30, 480, 232, 730, -5), 15, 0.85, 5),
                                     (sheet(694, 190, far, 490, -4), 15, 0.85, 7), (sheet(690, 516, far, 730, 5), 15, 0.5, 9),
                                     (sheet(200, -30, 500, 244, -4), 17, 0.85, 11), (sheet(520, -30, 740, 232, 3), 15, 0.5, 13),
                                     (sheet(190, 690, 450, far, 4), 15, 0.5, 15), (sheet(470, 698, 740, far, -3), 17, 0.85, 17)):
        scrap(p, poly, height, tint, seed)
    p.weld((248, 290), (241, 420), 21, 4)
    p.weld((688, 290), (698, 440), 22, 4)
    for k, (x, y) in enumerate(around(7, SCOPE + 26, 0.45)):
        p.bolt(x, y, 6.5 + (k % 3), k)
    for x, y, seed in ((70, 290, 7), (96, 650, 9), (868, 290, 3), (850, 650, 5), (290, 70, 2), (640, 90, 4), (270, 850, 6), (680, 860, 8)):
        p.bolt(x, y, 9, seed)


DRAW = {"America": scope_america, "China": scope_china, "Gla": scope_gla}
# small steel takes less of China's red glint, as the production badge's does, and a lacquer nobody lights is darker
LOOK = {"America": {}, "China": dict(crest_k=0.12, accent=(122, 24, 18)), "Gla": {}}


def piece(side):
    look = dict(H.BAR_LOOKS[side], **LOOK[side])
    p = Painter(SIZE, SIZE)
    DRAW[side](p)
    lit = H.bar_finish(H.shade(p, look, shadow=False, falloff=False), p, look, gloss=False)
    rgba = np.asarray(lit, np.float32) * np.array([UNLIT, UNLIT, UNLIT, 1.0], np.float32)
    return Image.fromarray(rgba.astype(np.uint8))


def check(side, img):
    """The piece is opaque and SIZE a side, and the scope is the darkest thing in it: dark glass, lit steel round it."""
    a = np.asarray(img, np.float32)
    assert img.size == (SIZE, SIZE), (side, img.size)
    assert a[..., 3].min() == 255, (side, "not opaque")
    y, x = np.mgrid[0:SIZE, 0:SIZE]
    r = np.hypot(x - MID, y - MID)
    luma = a[..., :3].mean(axis=2)
    glass, steel = luma[(r > 40) & (r < SCOPE - 30)].mean(), luma[(r > SCOPE + 10) & (r < HALF)].mean()
    assert glass < 40 < steel, (side, "glass", glass, "steel", steel)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True, help="write each piece as a PNG here")
    ap.add_argument("--side", default="all", choices=("all",) + SIDES)
    ap.add_argument("--dds", help="Data/Art/Textures, to write the DXT5 textures too")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    for side in SIDES if args.side == "all" else (args.side,):
        img = piece(side)
        check(side, img)
        name = "ReforgedHud%sRadarOff" % side
        img.save(os.path.join(args.out, name + ".png"))
        if args.dds:
            canvas = Image.new("RGBA", (SHEET, SHEET), (0, 0, 0, 255))
            canvas.paste(img, (0, 0))
            H.save_dxt5(canvas, os.path.join(args.dds, name + ".dds"))
        print(name, flush=True)


if __name__ == "__main__":
    main()
