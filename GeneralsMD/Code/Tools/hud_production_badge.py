"""The production badge's pieces: a framed cameo floating over a production building while its queue is not empty,
a thin progress bar under the cameo and the count in the cameo's bottom right corner (the owner's ask of 2026-12-21
and his pick of round 3 the same day, experiments/proofs/2026-12-21/production-badge/round3 in the wrapper).  One
frame a side, built the way that side's bar is (hud_command_bar's painter, BAR_LOOKS, round 18's three tiers):
America's 45 degree cuts, an arrow point under the bar, a blue hairline and octagon studs; China's eaves flicking up
over a stepped foot, red lacquer under the eaves, down the rails and along the foot, gold studs and rivets; the GLA's
ragged sheet, a bent tongue off to the left, a welded patch and odd bolts.

ReforgedProductionBadge.tga (256x128), three pieces of IMG (78x70), at their 1920x1080 size:
    Frame<Side>    the plate, the cameo's window and the bar's track sunk in it
The code draws, at one rect: Frame, the cameo stretched into CAMEO, the fill over the left share of TRACK, and when
the count is over 1 a dark corner (black at alpha 170) and the count over it, white with a one pixel shadow, its ink
2 in from the cameo's right and bottom edges; the corner reaches from 3 left of and 2 above the ink to the cameo's
own corner (corner()).  PLATE is the plate (centre it over the building); a side's point or foot hangs below it to
FOOT.  ReforgedProductionBadge.ini maps every piece.

    python Tools/hud_production_badge.py [--png DIR]     # writes Data/Art/Textures/ReforgedProductionBadge.tga and the INI

HUD_SS=3 (the default) ships."""
import argparse
import os

import numpy as np
from PIL import Image, ImageFont

import hud_command_bar as H
from hud_command_bar import Painter, Offset, plate, shape, regular, jitter, curve, STEEL, ACCENT, GOLDM

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.join(HERE, "..", "Data", "Art", "Textures")
MAPPED = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated")

SIDES = ("America", "China", "Gla")
SHEET_W, SHEET_H = 256, 128
IMG = (78, 70)
ORIGIN = (9, 6)                      # the plate's top left in the image; China's eaves reach 4.5 left of it and up

# in plate coordinates (the plate is W x HT from 0,0)
W, HT = 60, 56
_CAMEO = (5, 5, 55, 45)              # 50x40
_TRACK = (8, 48, 52, 52)             # 44x4


def _image(r):
    return (r[0] + ORIGIN[0], r[1] + ORIGIN[1], r[2] + ORIGIN[0], r[3] + ORIGIN[1])


# in image texels (x0, y0, x1, y1), what the code reads
PLATE = _image((0, 0, W, HT))
CAMEO = _image(_CAMEO)
TRACK = _image(_TRACK)
AT = {"Frame" + side: (81 * i, 0, IMG[0], IMG[1]) for i, side in enumerate(SIDES)}
# Arial Bold 15 stands its digits 11 tall, as the game's queue strip draws its counts at 1080
COUNT_FONT = ImageFont.truetype(os.path.join(os.environ.get("WINDIR", "C:/Windows"), "Fonts", "arialbd.ttf"), 15)


def corner(ink_w, ink_h):
    """The dark corner under a count whose ink is ink_w x ink_h: the ink stands 2 in from the cameo's right and
    bottom edges, the corner reaches 3 left of it and 2 above it, to the cameo's own corner."""
    x1, y1 = CAMEO[2], CAMEO[3]
    return (x1 - 2 - ink_w - 3, y1 - 2 - ink_h - 2, x1, y1)


# ---------------------------------------------------------------------------------------------- the frame
def outline(build):
    cx = W / 2
    if build == "machined":             # 45 degree cuts, an arrow point under the bar toward the building
        return [(0, 6), (6, 0), (W - 6, 0), (W, 6), (W, HT - 5), (W - 5, HT), (cx + 5, HT), (cx, HT + 4.5),
                (cx - 5, HT), (5, HT), (0, HT - 5)]
    if build == "terraced":             # eaves flicking up at both top corners, a two-step foot
        left = curve((-4.5, -4.5), (0.5, 1.8), (6, 2), 6)
        right = [(W - x, y) for x, y in reversed(left)]
        return left + right + [(W, HT - 3), (W - 3, HT - 3), (W - 3, HT), (cx + 7, HT), (cx + 7, HT + 2), (cx + 4, HT + 2),
                               (cx + 4, HT + 4), (cx - 4, HT + 4), (cx - 4, HT + 2), (cx - 7, HT + 2), (cx - 7, HT),
                               (3, HT), (3, HT - 3), (0, HT - 3), (0, 3.5)]
    sx, sy = W / 44, HT / 42            # ragged scrap, lopsided, a bent tongue hanging off to the left
    poly = [(0.5, 4), (6, 0.5), (24, 1.5), (31, 0), (44, 2.5), (43.5, 29), (44.5, 40), (37, 42.5), (20, 41.5)]
    poly = [(x * sx, y * sy) for x, y in poly] + [(25, HT + 4), (14, HT + 3), (12.5, HT + 0.5), (1, 54.5), (-0.5, 30)]
    return jitter(poly, 31, 0.7, 6)


CORNER = {"machined": 3, "terraced": 2.5, "scavenged": 3}
# On a plate this small nearly every lip texel is a crest, and China's red glint on them turned the whole plate
# pale pink at 1080 (round 2 in the game); the badge takes a quarter of the bar's glint, so the lacquer reads red.
CREST = {"China": dict(crest_k=0.12)}


def frame_draw(p, build):
    p.tiers([outline(build)], (False,) * 4, 3.0, 5.0, 1.4, 1.2, 1.6)
    p.sink([shape(build, *H.grow(_CAMEO, 1), CORNER[build])], 4.0, 1.3)
    p.sink([plate(*H.grow(_TRACK, 1))], 3.0, 0.9)
    ty = (_TRACK[1] + _TRACK[3]) / 2
    if build == "machined":             # a blue hairline across the top lip, octagon studs at the bar's ends
        p.inlay([plate(16, 2.1, W - 16, 2.9)], ACCENT, 0.4)
        for x in (4.5, W - 4.5):
            p.stud(x, ty, 1.8, 1.4)
    elif build == "terraced":           # red lacquer under the eaves, down the rails and along the foot
        cx = W / 2
        p.inlay([plate(5, 1.9, W - 5, 3.9)], ACCENT, 0.3)
        p.inlay([plate(7, HT - 2.4, W - 7, HT - 0.4), plate(cx - 6, HT - 0.4, cx + 6, HT + 1.6),
                 plate(cx - 3, HT + 1.6, cx + 3, HT + 3.2)], ACCENT, 0.3)
        p.inlay([plate(1.4, 7, 3.4, HT - 10), plate(W - 3.4, 7, W - 1.4, HT - 10)], ACCENT, 0.3)
        p.bump([regular(x, ty, 1.7, 12) for x in (4.5, W - 4.5)], 1.8, 1.0, GOLDM)
        for y in (14, 26, 38):
            p.rivet(2.4, y, 1.0)
            p.rivet(W - 2.4, y, 1.0)
    else:                               # a patch welded on crooked over the bottom left, odd bolts
        sh = H.sheet(1.5, HT - 10, 9, HT - 1, -7)
        p.bump([sh], 1.2, 0.6, STEEL)
        for a, b in zip(sh, sh[1:] + sh[:1]):
            p.weld(a, b, seed=40 + int(a[1]), r=0.6)
        p.bolt(4.8, ty, 1.4, 3)
        p.bolt(W - 4.2, ty - 0.6, 1.8, 7)
        p.bolt(2.6, 13, 1.1, 5)
        p.bolt(W - 2.5, 22, 1.0, 11)


def piece(side, pad=16):
    """drawn on a canvas pad wider each way (shade's mottle needs the room) and cropped back to IMG"""
    look = dict(H.BAR_LOOKS[side], **CREST.get(side, {}))
    w, h = IMG
    p = Painter(w + 2 * pad, h + 2 * pad)
    frame_draw(Offset(p, pad + ORIGIN[0], pad + ORIGIN[1]), look["build"])
    img = H.bar_finish(H.shade(p, look), p, look, gloss=False)
    return img.crop((pad, pad, pad + w, pad + h))


def pieces():
    return {"Frame" + side: piece(side) for side in SIDES}


def foot(img):
    """the last row the plate is solid on (alpha at least half), its point or foot included, plus one"""
    rows = np.nonzero((np.asarray(img)[..., 3] >= 128).any(axis=1))[0]
    return int(rows[-1]) + 1


# ---------------------------------------------------------------------------------------------- the sheet
def check(made):
    """Every piece at IMG, its box on the sheet and 3 texels clear of the next; the cameo and the track on opaque
    plate; nothing solid on the canvas's edge; the corner under "x10" inside the cameo and at most a quarter of it."""
    boxes = sorted(AT.items())
    for name, (x, y, w, h) in boxes:
        assert made[name].size == (w, h), (name, made[name].size)
        assert x >= 0 and y >= 0 and x + w <= SHEET_W and y + h <= SHEET_H, name
    for i, (a, (ax, ay, aw, ah)) in enumerate(boxes):
        for b, (bx, by, bw, bh) in boxes[i + 1:]:
            assert bx >= ax + aw + 3 or ax >= bx + bw + 3 or by >= ay + ah + 3 or ay >= by + bh + 3, (a, b)
    for side in SIDES:
        a = np.asarray(made["Frame" + side])[..., 3]
        for name, (x0, y0, x1, y1) in (("cameo", CAMEO), ("track", TRACK)):
            assert a[y0:y1, x0:x1].min() == 255, (side, name)
        assert max(a[0].max(), a[-1].max(), a[:, 0].max(), a[:, -1].max()) < 128, (side, "runs off the canvas")
    bb = COUNT_FONT.getbbox("x10")
    c = corner(bb[2] - bb[0], bb[3] - bb[1])
    area = (CAMEO[2] - CAMEO[0]) * (CAMEO[3] - CAMEO[1])
    assert c[0] >= CAMEO[0] and c[1] >= CAMEO[1], ("the x10 corner leaves the cameo", c)
    assert (c[2] - c[0]) * (c[3] - c[1]) <= area / 4, ("the x10 corner hides over a quarter of the cameo", c)


def sheet(made):
    img = Image.new("RGBA", (SHEET_W, SHEET_H), (0, 0, 0, 0))
    for name, (x, y, w, h) in AT.items():
        img.paste(made[name], (x, y))
    return img


def mapped(name, box):
    x, y, w, h = box
    return ("MappedImage ReforgedProductionBadge%s\n  Texture = ReforgedProductionBadge.tga\n  TextureWidth = %d\n"
            "  TextureHeight = %d\n  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n"
            % (name, SHEET_W, SHEET_H, x, y, x + w, y + h))


def ini(made):
    head = ("; The production badge's frames, Frame<Side>, %dx%d each.  Written by Tools/hud_production_badge.py with\n"
            "; Art/Textures/ReforgedProductionBadge.tga; do not edit by hand.  Mapped images are not in the multiplayer\n"
            "; INI checksum.  In each piece: plate %d,%d to %d,%d, cameo %d,%d to %d,%d, track %d,%d to %d,%d; foot\n"
            "; America %d, China %d, Gla %d.\n\n"
            % (IMG + PLATE + CAMEO + TRACK + tuple(foot(made["Frame" + s]) for s in SIDES)))
    return head + "\n".join(mapped(name, box) for name, box in AT.items())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png", help="also write every piece and the sheet as PNGs here")
    args = ap.parse_args()
    made = pieces()
    check(made)
    img = sheet(made)
    path = os.path.join(TEXTURES, "ReforgedProductionBadge.tga")
    img.save(path)
    print(path)
    path = os.path.join(MAPPED, "ReforgedProductionBadge.ini")
    with open(path, "w", newline="\r\n") as f:
        f.write(ini(made))
    print(path)
    bb = COUNT_FONT.getbbox("x10")
    print("plate", PLATE, "cameo", CAMEO, "track", TRACK, "foot", {s: foot(made["Frame" + s]) for s in SIDES},
          "x10 corner", corner(bb[2] - bb[0], bb[3] - bb[1]))
    if args.png:
        os.makedirs(args.png, exist_ok=True)
        img.save(os.path.join(args.png, "ReforgedProductionBadge.png"))
        for name, piece_img in made.items():
            piece_img.save(os.path.join(args.png, name + ".png"))


if __name__ == "__main__":
    main()
