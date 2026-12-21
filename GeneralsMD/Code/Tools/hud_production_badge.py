"""The production badge's pieces: a small framed cameo floating over a production building while its queue is not
empty, a thin progress bar under the cameo and a count tag on the top right corner (the owner's ask and pick of
2026-12-21, experiments/proofs/2026-12-21/production-badge in the wrapper).  One frame and two tags a side, each built
the way that side's bar is (hud_command_bar's painter, BAR_LOOKS, round 18's three tiers): America's 45 degree cuts,
an arrow point under the bar, a blue hairline and octagon studs; China's eaves flicking up over a stepped foot, red
lacquer under the eaves and along the foot, gold studs and rivets; the GLA's ragged sheet, a bent tongue off to the
left, a welded patch and odd bolts.

ReforgedProductionBadge.tga (512x256), nine pieces of IMG (64x70) each, at their 1920x1080 size, a row a kind:
    Frame<Side>    the plate, the cameo's window and the bar's track sunk in it
    Tag<Side>      the count tag for x2..x9, on the same canvas as the frame, so they draw at one rect
    TagWide<Side>  the count tag for x10..x100, standing out over the plate's left
The code draws, at one rect: Frame, the cameo stretched into CAMEO, the fill over the left share of TRACK, then
a tag and the count's text centred in its TEXT when the count is over 1.  PLATE is the plate (centre it over the
building); a side's point or foot hangs below it to FOOT.  ReforgedProductionBadge.ini maps every piece.

    python Tools/hud_production_badge.py [--png DIR]     # writes Data/Art/Textures/ReforgedProductionBadge.tga and the INI

HUD_SS=3 (the default) ships."""
import argparse
import os

import numpy as np
from PIL import Image, ImageFont

import hud_command_bar as H
from hud_command_bar import Painter, Offset, plate, shape, regular, rotated, jitter, curve, STEEL, DARK, ACCENT, GOLDM

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.join(HERE, "..", "Data", "Art", "Textures")
MAPPED = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated")

SIDES = ("America", "China", "Gla")
SHEET_W, SHEET_H = 512, 256
IMG = (64, 70)
ORIGIN = (13, 19)                    # the plate's top left in the image: room for the wide tag and every shadow

# in plate coordinates (the plate is 44x42 from 0,0).  The count is drawn in UIStyle::readableFont(8, bold), whose
# digits stand 14 texels tall at 1080 and "x8" 20 wide, "x100" about 42 (measured in the game's stills of
# 2026-12-21); each text box leaves it two texels each side and one above its shadow.
_CAMEO = (5, 5, 39, 32)              # 34x27
_TRACK = (8, 35, 36, 38)             # 28x3
TAGS = {"Tag": ((14, -15, 47, 6), (19, -12, 44, 4)),          # the tag's plate and its text box, 25x16: x2..x9
        "TagWide": ((-9, -15, 47, 6), (-4, -12, 44, 4))}      # 48x16, x10..x100, out over the plate's left


def _image(r):
    return (r[0] + ORIGIN[0], r[1] + ORIGIN[1], r[2] + ORIGIN[0], r[3] + ORIGIN[1])


# in image texels (x0, y0, x1, y1), what the code reads
PLATE = _image((0, 0, 44, 42))
CAMEO = _image(_CAMEO)
TRACK = _image(_TRACK)
TEXT = {kind: _image(text) for kind, (tag, text) in TAGS.items()}
KINDS = ("Frame", "Tag", "TagWide")
GAME_FONT = ImageFont.truetype(os.path.join(os.environ.get("WINDIR", "C:/Windows"), "Fonts", "arialbd.ttf"), 19)
AT = {"%s%s" % (kind, side): (67 * i, 73 * k, IMG[0], IMG[1]) for i, side in enumerate(SIDES) for k, kind in enumerate(KINDS)}


# ---------------------------------------------------------------------------------------------- the frame
def outline(build):
    if build == "machined":             # 45 degree cuts, an arrow point under the bar toward the building
        return [(0, 5), (5, 0), (39, 0), (44, 5), (44, 38), (40, 42), (26, 42), (22, 45.5), (18, 42), (4, 42), (0, 38)]
    if build == "terraced":             # eaves flicking up at both top corners, a two-step foot
        left = curve((-4.5, -4.5), (0.5, 1.8), (6, 2), 6)
        right = [(44 - x, y) for x, y in reversed(left)]
        return left + right + [(44, 39), (41, 39), (41, 42), (28, 42), (28, 44), (25, 44), (25, 46), (19, 46), (19, 44),
                               (16, 44), (16, 42), (3, 42), (3, 39), (0, 39), (0, 3.5)]
    poly = [(0.5, 4), (6, 0.5), (24, 1.5), (31, 0), (44, 2.5), (43.5, 29), (44.5, 40), (37, 42.5), (20, 41.5),
            (18.5, 45.5), (10, 44.5), (9, 42), (1, 41), (-0.5, 22)]
    return jitter(poly, 31, 0.7, 6)     # ragged scrap, lopsided, a bent tongue hanging off to the left


CORNER = {"machined": 2.5, "terraced": 2, "scavenged": 2.5}
# On a plate this small nearly every lip texel is a crest, and China's red glint on them turned the whole plate
# pale pink at 1080; the badge takes a quarter of the bar's glint, so the lacquer is the red that reads.
CREST = {"China": dict(crest_k=0.12)}


def frame_draw(p, build):
    p.tiers([outline(build)], (False,) * 4, 3.0, 5.0, 1.4, 1.2, 1.6)
    p.sink([shape(build, *H.grow(_CAMEO, 1), CORNER[build])], 4.0, 1.3)
    p.sink([plate(*H.grow(_TRACK, 1))], 3.0, 0.9)
    if build == "machined":             # a blue hairline across the top lip, octagon studs at the bar's ends
        p.inlay([plate(12, 2.1, 32, 2.9)], ACCENT, 0.4)
        for x in (4.5, 39.5):
            p.stud(x, 36.5, 1.7, 1.4)
    elif build == "terraced":           # red lacquer under the eaves and along the foot, gold studs, rivets
        # two texels each and the stepped foot lacquered whole: at one texel the band went to a pale pink at 1080
        p.inlay([plate(5, 1.9, 39, 3.9)], ACCENT, 0.3)
        p.inlay([plate(7, 39.6, 37, 41.6), plate(17, 41.6, 27, 43.2), plate(20, 43.2, 24, 45.2)], ACCENT, 0.3)
        p.inlay([plate(1.4, 7, 3.4, 33), plate(40.6, 7, 42.6, 33)], ACCENT, 0.3)     # down both rails, under the rivets
        p.bump([regular(x, 36.5, 1.6, 12) for x in (4.5, 39.5)], 1.8, 1.0, GOLDM)
        for y in (12, 24):
            p.rivet(2.3, y, 1.0)
            p.rivet(41.7, y, 1.0)
    else:                               # a patch welded on crooked over the bottom left, odd bolts
        sh = H.sheet(1.5, 33.5, 8, 41, -7)
        p.bump([sh], 1.2, 0.6, STEEL)
        for a, b in zip(sh, sh[1:] + sh[:1]):
            p.weld(a, b, seed=40 + int(a[1]), r=0.6)
        p.bolt(4.5, 37.5, 1.3, 3)
        p.bolt(39.8, 36.7, 1.7, 7)
        p.bolt(2.6, 11, 1.1, 5)


# ---------------------------------------------------------------------------------------------- the tag
def tag_draw(p, build, kind):
    """The count tag, its fitting in the column left of the text box; the wide tag is the same tag drawn longer."""
    (x0, y0, x1, y1), text = TAGS[kind]
    pin = ((x0 + text[0]) / 2, (y0 + y1) / 2 - 0.5)
    tilt = -3 if kind == "Tag" else -1.5    # the GLA's scrap out of square, a long one less so
    if build == "machined":             # a satin tag, 45 degree cuts, pinned by an octagon stud at its left
        p.tiers([plate(x0, y0, x1, y1, ("cut", 4), ("cut", 2), ("cut", 4), ("cut", 2))], (False,) * 4, 3.0, 5.0, 1.3, 1.1, 1.5)
        p.sink([shape(build, *H.grow(text, 1), 2)], 3.0, 1.0)
        p.stud(*pin, 1.5, 1.4)
    elif build == "terraced":           # a cast tag in two terraces with notched corners, a rivet at its left
        sl, m, d = p.raise_plate([shape(build, x0, y0, x1, y1, 2.5)], 5.0, 1.0, STEEL, "chessboard",
                                 H.terraces((0, 0.5), (1.5, 0.5)))
        p.painter.limit[sl] |= m
        p.painter.mat[sl][m & (d < 1.5)] = DARK
        p.sink([shape(build, *H.grow(text, 1), 1.5)], 3.0, 0.9)
        p.rivet(*pin, 1.2)
    else:                               # a scrap of sheet laid on out of square, bolted, welded to the frame
        c = ((x0 + x1) / 2, (y0 + y1) / 2)
        body = rotated(plate(x0, y0, x1, y1), *c, tilt)
        p.tiers([jitter(body, 57, 0.6, 5)], (False,) * 4, 2.6, 4.4, 1.2, 1.0, 1.3)
        p.sink([rotated(plate(*H.grow(text, 1)), *c, tilt)], 3.0, 0.9)
        p.bolt(pin[0], pin[1] + 0.5, 1.3, 9)
        p.weld((max(x0, 0) + 3, y1 - 0.4), (max(x0, 0) + 13, y1 - 1.0), 81, 0.7)


def piece(side, draw, pad=16):
    """drawn on a canvas pad wider each way (shade's mottle needs the room) and cropped back to IMG"""
    look = dict(H.BAR_LOOKS[side], **CREST.get(side, {}))
    w, h = IMG
    p = Painter(w + 2 * pad, h + 2 * pad)
    draw(Offset(p, pad + ORIGIN[0], pad + ORIGIN[1]), look["build"])
    img = H.bar_finish(H.shade(p, look), p, look, gloss=False)
    return img.crop((pad, pad, pad + w, pad + h))


def pieces():
    out = {}
    for side in SIDES:
        out["Frame" + side] = piece(side, frame_draw)
        for kind in TAGS:
            out[kind + side] = piece(side, lambda p, build, kind=kind: tag_draw(p, build, kind))
    return out


def foot(img):
    """the last row the plate is solid on (alpha at least half), its point or foot included"""
    rows = np.nonzero((np.asarray(img)[..., 3] >= 128).any(axis=1))[0]
    return int(rows[-1]) + 1


# ---------------------------------------------------------------------------------------------- the sheet
def check(made):
    """Every piece at IMG, its box on the sheet and 3 texels clear of the next; the cameo and the track on opaque
    plate; the tag's text field dark and even enough for white text, and the tag clear of the cameo but a row."""
    boxes = sorted(AT.items())
    for name, (x, y, w, h) in boxes:
        assert made[name].size == (w, h), (name, made[name].size)
        assert x >= 0 and y >= 0 and x + w <= SHEET_W and y + h <= SHEET_H, name
    for i, (a, (ax, ay, aw, ah)) in enumerate(boxes):
        for b, (bx, by, bw, bh) in boxes[i + 1:]:
            assert bx >= ax + aw + 3 or ax >= bx + bw + 3 or by >= ay + ah + 3 or ay >= by + bh + 3, (a, b)
    for side in SIDES:
        fa = np.asarray(made["Frame" + side])
        for name, (x0, y0, x1, y1) in (("cameo", CAMEO), ("track", TRACK)):
            assert fa[y0:y1, x0:x1, 3].min() == 255, (side, name)
        for kind, widest in (("Tag", "x9"), ("TagWide", "x100")):
            ta = np.asarray(made[kind + side], np.float32)
            x0, y0, x1, y1 = TEXT[kind]
            field = ta[y0 + 1:y1 - 1, x0 + 1:x1 - 1]
            assert field[..., 3].min() == 255, (side, kind, "text field")
            assert field[..., :3].mean() < 70, (side, kind, "text field mean", field[..., :3].mean())
            covered = ta[CAMEO[1]:CAMEO[3], CAMEO[0]:CAMEO[2], 3] >= 128     # its shadow may fall on the cameo
            assert not covered[2:].any(), (side, kind, "the tag covers the cameo")
            edge = np.concatenate([ta[0, :, 3], ta[-1, :, 3], ta[:, 0, 3], ta[:, -1, 3]])
            assert edge.max() < 128, (side, kind, "the tag runs off its canvas")
            # Arial Bold 19 draws the digits 14 tall, as the game's readableFont(8, bold) does at 1080, a little wider
            w = GAME_FONT.getbbox(widest)[2]
            assert w <= x1 - x0 - 2, (side, kind, widest, w, x1 - x0)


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
    head = ("; The production badge's pieces, Frame<Side>, Tag<Side> (x2..x9) and TagWide<Side> (x10..x100), %dx%d each,\n"
            "; drawn at one rect.  Written by Tools/hud_production_badge.py with Art/Textures/ReforgedProductionBadge.tga;\n"
            "; do not edit by hand.  Mapped images are not in the multiplayer INI checksum.  In each piece: plate %d,%d to\n"
            "; %d,%d, cameo %d,%d to %d,%d, track %d,%d to %d,%d, count text %d,%d to %d,%d (Tag) and %d,%d to %d,%d\n"
            "; (TagWide); foot America %d, China %d, Gla %d.\n\n"
            % (IMG + PLATE + CAMEO + TRACK + TEXT["Tag"] + TEXT["TagWide"] + tuple(foot(made["Frame" + s]) for s in SIDES)))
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
    print("plate", PLATE, "cameo", CAMEO, "track", TRACK, "text", TEXT,
          "foot", {s: foot(made["Frame" + s]) for s in SIDES})
    if args.png:
        os.makedirs(args.png, exist_ok=True)
        img.save(os.path.join(args.png, "ReforgedProductionBadge.png"))
        for name, piece_img in made.items():
            piece_img.save(os.path.join(args.png, name + ".png"))


if __name__ == "__main__":
    main()
