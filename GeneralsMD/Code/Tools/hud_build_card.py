"""The card over a build button, in the command bar's own metal, with the match chat's painter (hud_match_chat.py).

    ReforgedHud<Side>BuildCard.dds   <Side>Pro<Piece> for America, China, Gla and the Observer:
        CardTop        from the card's top edge into the body: the head's glass for a picture, a name and a chip
        CardTopShort   the same with a head for a name alone
        CardMiddle     BODY of the body, over and over, its last copy cut
        CardFoot       from the body through the foot's glass, for the price, the time and the key
        CardEnd        the same with no foot
        CardPoint      the point under the card, over its bottom edge

    python Tools/hud_build_card.py [--side SIDE] [--png DIR]     # writes Data/ and copies it into Run/

Lengths are pixels at 1080, drawn K texels a pixel.  The card is always WIDE, so only its body grows: a card is a
top, as much middle as it needs and a foot or an end.  BuildCard.cpp keeps the same lengths."""
import argparse
import os

import numpy as np

import hud_command_bar as H
import hud_match_chat as M

WIDE, RIM, GAP = 440, 14, 6                     # the card, the metal round its wells, the metal between two wells
HEAD, HEAD_SHORT, FOOT = 72, 36, 40             # the wells of the head and the foot
LIP = 10                                        # how much of the body's glass a top, a foot and an end carry
BODY = 192                                      # a middle, eight of the rivets' steps
POINT_WIDE, POINT_HIGH, POINT_OVER = 38, 14, 6  # the point, and how much of the card's edge its picture covers
SHEET = (1024, 1024)
POINTS = {"machined": [(-15, -4), (15, -4), (15, 0), (0, 14), (-15, 0)],
          "terraced": [(-15, -4), (15, -4), (15, 4), (9, 4), (9, 9), (4, 9), (4, 14), (-4, 14), (-4, 9), (-9, 9), (-9, 4), (-15, 4)],
          "scavenged": [(-17, -4), (13, -4), (12, 2), (2, 14), (-4, 9), (-15, 1)]}


def fittings(b, build, x1, y1):
    """What each side fixes to the card's rim, clear of its wells; the card stands on (0, 0)."""
    if build == "machined":                     # three chevrons, a stud at the top right and in each foot
        b.inlay([[(x, 4), (x + 3, 4), (x + 6, 7.5), (x + 3, 11), (x, 11), (x + 3, 7.5)] for x in (24, 34, 44)], H.ACCENT, .6)
        for x, y in ((x1 - 24, 7), (7, y1 - 22), (x1 - 7, y1 - 22)):
            b.stud(x, y, 2.2)
    elif build == "terraced":                   # a lacquer band between two gold studs, rivets down both sides
        b.inlay([H.plate(60, 5, x1 - 60, 9)], H.ACCENT, .4)
        b.bump([H.regular(x, 7, 2.8, 12) for x in (46, x1 - 46)], 2.2, 1.4, H.GOLDM)
        for x in (7, x1 - 7):
            for y in range(40, y1 - 20, 24):
                b.rivet(x, y, 1.8)
    else:                                       # a patch welded on crooked, odd bolts
        b.bump([H.sheet(x1 - 120, -3, x1 - 46, 12, 2.4)], 1.8, 1.0, H.STEEL)
        p = H.Offset(b.p, -b.ox, -b.oy)
        p.weld((x1 - 119, 10), (x1 - 48, 13), 7)
        for i, (x, y) in enumerate(((x1 - 112, 4), (x1 - 54, 6), (7, 60), (x1 - 7, y1 - 50))):
            p.bolt(x, y, 2.6 if i % 2 else 3.1, i)


def card(side, head, body, foot):
    """A whole card with its shadow's margin, and where its body starts; foot 0 for none."""
    look = H.BAR_LOOKS[side]
    build = look["build"]
    top = RIM + head + GAP
    high = top + body + (GAP + foot if foot else 0) + RIM
    b = H.ObsBox(-M.PAD, -M.PAD, WIDE + 2 * M.PAD, high + 2 * M.PAD)
    b.tiers(M.casting(build, 0, 0, WIDE, high))
    fittings(b, build, WIDE, high)
    wells = [(RIM, RIM, WIDE - RIM, RIM + head), (RIM, top, WIDE - RIM, top + body)]
    if foot:
        wells.append((RIM, high - RIM - foot, WIDE - RIM, high - RIM))
    for well in wells:
        b.well(H.plate(*well))
    o = M.PAD - M.MARGIN
    return M.cut(M.lit(b.p, look), o, o, b.p.w - o, b.p.h_ - o, "ltrb"), top


def rows(img, y0, y1):
    """The card's rows y0 to y1, measured from its top edge."""
    return img.crop((0, (M.MARGIN + y0) * M.K, img.width, (M.MARGIN + y1) * M.K))


def point(side):
    look = H.BAR_LOOKS[side]
    middle, foot = 60, 40
    b = H.ObsBox(-M.PAD, -M.PAD, 2 * (middle + M.PAD), foot + POINT_HIGH + 2 * M.PAD)
    b.p.tiers([b.P(H.plate(0, 0, 2 * middle, foot)), b.P([(middle + x, foot + y) for x, y in POINTS[look["build"]]])], None)
    b.well(H.plate(RIM, RIM, 2 * middle - RIM, foot - RIM))
    x0, y0 = M.PAD + middle - POINT_WIDE // 2, M.PAD + foot - POINT_OVER
    return M.cut(M.lit(b.p, look), x0, y0, x0 + POINT_WIDE, y0 + POINT_OVER + POINT_HIGH + M.MARGIN, "b")


def pieces(side):
    tall, body = card(side, HEAD, LIP + BODY + LIP, FOOT)
    short, short_body = card(side, HEAD_SHORT, 2 * LIP, 0)
    high, short_high = (img.height // M.K - 2 * M.MARGIN for img in (tall, short))
    made = {"CardTop": rows(tall, -M.MARGIN, body + LIP), "CardPoint": point(side),
            "CardTopShort": rows(short, -M.MARGIN, short_body + LIP),
            "CardMiddle": rows(tall, body + LIP, body + LIP + BODY),
            "CardFoot": rows(tall, body + LIP + BODY, high + M.MARGIN),
            "CardEnd": rows(short, short_body + LIP, short_high + M.MARGIN)}
    return {side + "Pro" + name: img for name, img in made.items()}


def check(side, made):
    """What the code relies on: every piece as wide as the card and as high as its lengths say, solid where the wells
    are, clear at the card's outside."""
    wide = (WIDE + 2 * M.MARGIN) * M.K
    lengths = {"CardTop": M.MARGIN + RIM + HEAD + GAP + LIP, "CardTopShort": M.MARGIN + RIM + HEAD_SHORT + GAP + LIP, "CardMiddle": BODY,
               "CardFoot": LIP + GAP + FOOT + RIM + M.MARGIN, "CardEnd": LIP + RIM + M.MARGIN}
    for name, high in lengths.items():
        alpha = np.asarray(made[side + "Pro" + name])[..., 3]
        assert alpha.shape == (high * M.K, wide), "%s is %s" % (name, alpha.shape)
        assert alpha[:, [0, -1]].max() == 0, "%s: the shadow is cut at a side" % name
        inside = alpha[:, (M.MARGIN + RIM) * M.K:-(M.MARGIN + RIM) * M.K]
        assert (inside[M.MARGIN * M.K + 6 * M.K:] if "Top" in name else inside[:LIP * M.K]).min() == 255, "%s has a hole" % name
    assert np.asarray(made[side + "ProCardPoint"])[..., 3][-1].max() == 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--png", help="a folder for the sheets as PNG too")
    ap.add_argument("--side", choices=M.SIDES, help="this side's sheet alone")
    args = ap.parse_args()
    for side in (args.side,) if args.side else M.SIDES:
        made = pieces(side)
        check(side, made)
        img, boxes = M.pack(made, SHEET)
        name = "ReforgedHud%sBuildCard" % side
        if args.png:
            img.save(os.path.join(args.png, name + ".png"))
        M.ship(name, """\
; The card over a build button in %s's build (Tools/hud_build_card.py), two texels a pixel at 1080, with %d pixels
; round it for its shadow.
""" % (side, M.MARGIN), {n: (name + ".tga", img.size, box) for n, box in boxes.items()}, img)


if __name__ == "__main__":
    main()
