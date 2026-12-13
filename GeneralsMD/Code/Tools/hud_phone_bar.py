"""The phone's PC bar (-touch pc on a phone, HudLayoutForPhone), each side's own steel, drawn with the command bar
generator's painter (hud_command_bar: Painter.tiers, recess, sink, the build's fittings, shade, bar_finish) in the
side's bar steel (BAR_LOOKS) and build, the same three tiers as the desktop bar: a near-black shell, a bevelled lip,
a recessed floor or a scanline glass.

Every piece is painted K texels a dp in dp coordinates round one anchor, a corner of a rect of HudLayoutForPhone,
and W3DControlBar.cpp's drawPhoneBackground draws it at the screen's own dp with that anchor on the rect's corner.
A piece reaches OVER dp past its anchor on the sides that face the world (an eave, a ledge's point, the shadow) and
as far as any phone may need on the sides that run off the screen, so the code never clips one.  Anchors, in the
piece's texels (w x h its size, o = OVER * K):

    Bar         (o, o)          on (phoneRadarTower.hi.x, phoneBody.lo.y): the low bar, the card's glass in it
    TowerLeft   (w - o, o)      on phoneRadarTower's top right: the radar's tower and glass
    TowerRight  (o, o)          on phoneGridTower's top left: the command grid's tower and the deck under the cells
    Step        (o, o)          on phoneSelectStep's top left: the step on it with the select row's five sockets
    TopLeft     (w - o, h - o)  on phoneMenuPlate's bottom right: menu, chat and beacon's plate and sockets
    TopRight    (o, h - o)      on phoneGeneralPlate's bottom left: the general's plate and socket
    Money       (w / 2, h - o)  on the money glass's centre, PAD under its foot: the glass and the power rail's channel
    Socket      stretched over each command cell grown by LIP dp: an empty cell's socket
    TrayCap, TrayCell, TrayLast  the tray over the card, x 0 (TrayCap's right edge) on a cell's left, y (o + PAD * K)
                on the cells' top: the cap before the first cell, a cell with the gap after it for each but the last,
                the last with the end

drawn in that order (compose() is the rule).  The silhouettes (BUILDS): America machined, 45 degree cuts and a ledge
ending in an arrow point over each tower, blue swept chevrons, seams and octagon studs; China terraced, a pagoda
eave flicking up over each tower and the step, notched and stepped corners, red lacquer bands, gold studs and rows
of rivets; the GLA scavenged, ragged scrap edges, crooked patches welded on, odd bolts, no power channel (the GLA
has no power).

Pieces are <Prefix>Phone<Piece>, Prefix AmericaPro, ChinaPro, GlaPro, on ReforgedHud<Side>Phone (2048x1024, DXT5),
mapped by MappedImages/HandCreated/ReforgedHud<Side>Phone.ini, which check_mapped() holds to the sheet; --ini-text
writes its text for the master to be rewritten whole from.

    python Tools/hud_phone_bar.py --out DIR [--side all|America|China|Gla] [--dds Data/Art/Textures] [--ini-text DIR]
        [--preview FRAME.png]   also the bar laid out by compose() over a 1600x720 and a 1280x720 frame, per side
"""
import argparse
import os
import re

import numpy as np
from PIL import Image, ImageDraw

import hud_command_bar as H
from hud_command_bar import plate, grow, curve, regular, sheet, ACCENT, GOLDM, INKM, DARK, GLASS, BAR_LOOKS

SIDES = ("America", "China", "Gla")
PREFIX = {"America": "AmericaPro", "China": "ChinaPro", "Gla": "GlaPro"}
K = 2                                   # texels a dp
OVER = 20                               # dp past an anchor toward the world
LIP = 1.5                               # a socket past its cell
SOCKET_TINT = 0.55                      # an empty cell's floor: lighter than a recess's 0.30, so it is no black hole
PAD = 6                                 # the money's plate past its glass, the tray's past its cells
BIG = 2000                              # a side that runs off the screen

# HudLayoutForPhone's measures (Display.cpp), in dp
KEY, KEY_GAP, CELL_GAP, ROW_GAP, TOWER_PAD, PANEL_GAP, TOP_GAP, TOP_PAD = 48, 6, 4, 6, 10, 12, 10, 8
CELL_W, CELL_LEAST, STEP_GAP = 60, 50, 4
PORTRAIT_W, LABEL_W, LABEL_GAP, NAME_H, HEALTH_GAP, HEALTH_H = 56, 146, 8, 16, 2, 4
MONEY_W, MONEY_H, GLASS_H, RAIL_INSET, RAIL_H = 150, 26, 40, 8, 6
RADAR = 2 * KEY + ROW_GAP
SIDE_INSET, FOOT = 36, 4
TRAY = 6

# How far a piece runs off the screen past its anchor, in dp: the widest safe inset the tests take is 110 px on a
# 2400x1080 phone (47 dp), on top of TOUCH_SIDE_INSET_DP's 36, and the tallest foot inset 60 px (26 dp)
REACH_LEFT = 180                        # the radar tower: 47 + 102 + 10 and room
REACH_TOP_LEFT = 240                    # the menu plate: 47 + 3 keys, 2 gaps and its pad
REACH_RIGHT = 110                       # past the grid's and the select row's right ends: 47 + 36 and room
REACH_DOWN = 150                        # a tower from its top: 118 + 26
REACH_BAR = 100                         # the bar from its top: 64 + 26
REACH_UP = 80                           # the top plates over their keys' foot: 62 and room
BAR_RUN = 700                           # the bar's length right of the radar tower


class Canvas:
    """A painter over the dp box x0..x1, y0..y1 round the anchor (0, 0)."""

    def __init__(self, x0, y0, x1, y1, mirror=False):
        self.x0, self.y0, self.x1, self.y1 = x0, y0, x1, y1
        self.mirror = mirror
        self.p = H.Painter(int((x1 - x0) * K), int((y1 - y0) * K))

    def at(self, x, y):
        if self.mirror:
            x = -x
        return ((x - self.x0) * K, (y - self.y0) * K)

    def P(self, poly):
        return [self.at(x, y) for x, y in poly]

    def tiers(self, poly, shell_top=4.0, lip_top=7.0, inset=5.0, lip_bevel=2.6):
        self.p.tiers([self.P(poly)], None, shell_top, lip_top, inset, lip_bevel)

    def raised(self, poly):
        """A part standing a lip higher on the plate: a ledge, an eave."""
        self.tiers(poly, 9, 13, 4, 2.2)

    def recess(self, poly, depth=3.0, edge=2.0):
        self.p.recess([self.P(poly)], None, depth, edge)

    def sink(self, poly, depth=5.0, lip=2.0, material=GLASS):
        self.p.sink([self.P(poly)], depth, lip, material)

    def inlay(self, polys, material, depth=0.6):
        self.p.inlay([self.P(q) for q in polys], material, depth)

    def bump(self, polys, height, bevel, material=None):
        self.p.bump([self.P(q) for q in polys], height, bevel, material)

    def on(self, cx, cy):
        return 4 <= cx < self.p.w - 4 and 4 <= cy < self.p.h_ - 4

    def fit(self, b, x, y, r=2.6):
        cx, cy = self.at(x, y)
        if not self.on(cx, cy):
            return
        if b == "terraced":
            self.p.rivet(cx, cy, r * 0.9)
        elif b == "scavenged":
            self.p.bolt(cx, cy, r * 1.1, seed=int(abs(x) * 3 + abs(y)))
        else:
            self.p.stud(cx, cy, r)

    def gold(self, x, y, r=2.6):
        cx, cy = self.at(x, y)
        if not self.on(cx, cy):
            return
        self.p.bump([regular(cx, cy, r, 12)], 2.2, 1.4, GOLDM)

    def weld_round(self, sh, seed):
        for e0, e1 in zip(sh, sh[1:] + sh[:1]):
            self.p.weld(self.at(*e0), self.at(*e1), seed=seed + int(abs(e0[0]) * 7), r=1.2)

    def patch(self, x0, y0, x1, y1, deg, seed):
        """A scrap sheet laid on crooked and welded round."""
        sh = jag(sheet(x0, y0, x1, y1, deg), seed, 0.8, 7)
        self.bump([sh], 1.6, 0.8)
        self.weld_round(sh, seed * 5)

    def shade(self, side, scan=True):
        look = BAR_LOOKS[side]
        img = H.shade(self.p, look, falloff=False)
        return H.bar_finish(img, self.p, look, scan=scan, gloss=False)


def jag(poly, seed, amp=1.6, step=9):
    """A ragged copy of a polygon in dp: every edge broken every step dp and bitten in by up to amp, except an edge
    with an end off the screen (past BIG / 2), which stays straight."""
    rng = np.random.default_rng(seed)
    area = sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]))
    out = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        out.append(a)
        if max(abs(a[0]), abs(a[1]), abs(b[0]), abs(b[1])) > BIG / 2:
            continue
        length = np.hypot(b[0] - a[0], b[1] - a[1])
        if length < step:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        nx, ny = (-dy, dx) if area > 0 else (dy, -dx)
        n = int(length // step)
        for k in range(1, n):
            t, bite = k / n, rng.uniform(0, amp)
            out.append((a[0] + (b[0] - a[0]) * t + nx * bite, a[1] + (b[1] - a[1]) * t + ny * bite))
    return out


def shaped(b, x0, y0, x1, y1, r):
    """hud_command_bar.shape in dp round an anchor: its scavenged corners seed off the coordinates, which must not be
    negative, so it is drawn BIG over and brought back."""
    return [(x - BIG, y - BIG) for x, y in H.shape(b, x0 + BIG, y0 + BIG, x1 + BIG, y1 + BIG, r)]


def swept(x, y0, y1, w, t, s):
    ym = (y0 + y1) / 2
    return [(x, y0), (x + s * t, y0), (x + s * (t + w), ym), (x + s * t, y1), (x, y1), (x + s * w, ym)]


def corner(b):
    return {"machined": "cut", "terraced": "notch", "scavenged": "cut"}[b]


def socket_ring(c, b, r, depth=5.0, lip=2.0):
    """A key's socket: its rect grown by 2.5, sunk, in the build's corners."""
    c.sink(shaped(b, *grow(r, 2.5), 3), depth, lip)


# ---------------------------------------------------------------------------------------------- the towers

def tower(c, b, deck, seed):
    """A tower in the left tower's frame: the battlefield to +x, its top at y 0, its top right corner the anchor, its
    left and foot off the screen; deck the floor's rect it holds (the radar's, or the cells')."""
    if b == "machined":
        c.tiers([(-BIG, 0), (-14, 0), (0, 14), (0, BIG), (-BIG, BIG)])
        c.raised([(-BIG, -8), (-30, -8), (16, 0), (-30, 8), (-BIG, 8)])
        c.inlay([swept(x, -6, 6, 6, 2.8, 1) for x in (-70, -60, -50)], ACCENT, 0.7)
        c.inlay([plate(-BIG, -0.3, -76, 0.3)], ACCENT, 0.5)
        c.inlay([plate(-150, 10, -149.5, BIG), plate(-260, 10, -259.5, BIG)], INKM, 0.8)
        if deck[0] > -BIG:                      # the radar tower's strip left of its glass: 45 degree vents
            c.inlay([[(deck[0] - 22, y + 4), (deck[0] - 18, y), (deck[0] - 8, y), (deck[0] - 12, y + 4)]
                     for y in range(22, 104, 9)], INKM, 1.0)
        for y in (26, 62, 100):
            c.fit(b, -2.5, y)
    elif b == "terraced":
        c.tiers([(-BIG, 0), (-9, 0), (-9, 8), (0, 8), (0, BIG), (-BIG, BIG)])
        eave = [(-BIG, -7), (-34, -7)] + curve((-34, -7), (-6, -7), (10, -18), 6)[1:] + [(4, -9), (-2, -2), (-8, 2), (-BIG, 2)]
        c.raised(eave)
        c.inlay([plate(-BIG, -4, -30, -1.6)], ACCENT, 0.3)
        c.gold(7, -15, 2.6)
        for x in range(-40, -200, -36):
            c.gold(x, -5.5, 1.9)
        for y in range(18, 120, 11):
            c.fit(b, -2.5, y, 2.2)
        if deck[0] > -BIG:                      # the radar tower's strip left of its glass: two rivet rows
            for y in range(16, 110, 11):
                c.fit(b, deck[0] - 8, y, 2.2)
                c.fit(b, deck[0] - 20, y + 5, 2.2)
    else:
        body = [(-BIG, 4), (-200, 3), (-150, -1), (-96, 2), (-60, -2), (-26, 0), (-12, -4), (3, 9), (1, 44), (2, 80), (0, BIG),
                (-BIG, BIG)]
        c.tiers(jag(body, seed, 1.8, 8))
        c.patch(-30, -2, -6, 16, 9, seed + 1)
        c.patch(-180, 4, -150, 22, -5, seed + 2)
        for i, (x, y) in enumerate(((-2.5, 30), (-2, 74), (-2.5, 104), (-130, 9), (-60, 8))):
            c.fit(b, x, y, 2.4 + (i % 3) * 0.5)
        if deck[0] > -BIG:                      # a crooked sheet over the strip left of the glass
            c.patch(deck[0] - 24, 30, deck[0] - 6, 70, 4, seed + 4)
    c.recess(shaped(b, *deck, 6) if b != "scavenged" else jag(plate(*deck), seed + 3, 1.0, 8))


def tower_left(side):
    b = BAR_LOOKS[side]["build"]
    c = Canvas(-REACH_LEFT, -OVER, OVER, REACH_DOWN)
    radar = (-TOWER_PAD - RADAR, PAD, -TOWER_PAD, PAD + RADAR)
    tower(c, b, (radar[0] - 5, radar[1] - 5, radar[2] + 5, BIG), 11)
    c.sink(plate(*grow(radar, 2)), 5, 2)
    img = c.shade(side)
    return scope(img, c, radar, side)


def scope(img, c, r, side):
    """The radar's glass at rest, no words: a range grid, two rings and a sweep's faint wedge, under the map the
    radar draws over it."""
    look = BAR_LOOKS[side]
    col = tuple(int(255 * min(1.0, 0.35 + 0.65 * v)) for v in look["crest"])
    ss = 4
    x0, y0 = c.at(r[0], r[1])
    x1, y1 = c.at(r[2], r[3])
    w, h = int((x1 - x0) * ss), int((y1 - y0) * ss)
    lay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    for i in range(1, 6):
        d.line([(w * i / 6, 0), (w * i / 6, h)], fill=col + (22,), width=ss)
        d.line([(0, h * i / 6), (w, h * i / 6)], fill=col + (22,), width=ss)
    for f in (0.22, 0.44):
        d.ellipse([w / 2 - w * f, h / 2 - h * f, w / 2 + w * f, h / 2 + h * f], outline=col + (34,), width=ss)
    d.pieslice([w / 2 - w * 0.44, h / 2 - h * 0.44, w / 2 + w * 0.44, h / 2 + h * 0.44], -70, -20, fill=col + (16,))
    d.line([(w / 2, h / 2), (w / 2 + w * 0.44 * np.cos(np.radians(-20)), h / 2 + h * 0.44 * np.sin(np.radians(-20)))],
           fill=col + (60,), width=ss)
    lay = lay.resize((int(x1 - x0), int(y1 - y0)), Image.LANCZOS)
    out = img.copy()
    out.alpha_composite(lay, (int(x0), int(y0)))
    return out


def tower_right(side):
    """The left tower's shapes laid out mirrored (Canvas mirror): the battlefield to -x, each shape lit again from the
    top left, never a flipped copy of the pixels."""
    b = BAR_LOOKS[side]["build"]
    c = Canvas(-OVER, -OVER, TOWER_PAD + 7 * CELL_W + 6 * CELL_GAP + REACH_RIGHT, REACH_DOWN, mirror=True)
    tower(c, b, (-BIG, PAD - LIP - 1, -TOWER_PAD + LIP + 1, BIG), 23)
    return c.shade(side)


# ---------------------------------------------------------------------------------------------- the step, the bar

def step(side):
    """The step on the grid tower holding the select row: its left end toward the battlefield, its foot standing on the
    tower's top, its right end off the screen."""
    b = BAR_LOOKS[side]["build"]
    hgt = PAD + KEY + STEP_GAP + STEP_GAP // 2
    run = TOWER_PAD + 5 * KEY + 4 * KEY_GAP
    c = Canvas(-OVER, -OVER, run + REACH_RIGHT, hgt + OVER, mirror=True)
    if b == "machined":
        c.tiers([(-BIG, 0), (-12, 0), (0, 12), (0, hgt - 6), (-6, hgt), (-BIG, hgt)])
        c.inlay([plate(-BIG, 2.2, -18, 2.8)], ACCENT, 0.5)
        c.inlay([swept(x, 16, 34, 3.4, 1.8, 1) for x in (-8.6,)], ACCENT, 0.7)
        c.fit(b, -5, 44, 2.4)
    elif b == "terraced":
        c.tiers([(-BIG, 0), (-8, 0), (-8, 7), (0, 7), (0, hgt - 7), (-7, hgt - 7), (-7, hgt), (-BIG, hgt)])
        eave = [(-BIG, -6), (-30, -6)] + curve((-30, -6), (-4, -6), (10, -16), 6)[1:] + [(3, -7), (-3, 0), (-8, 3), (-BIG, 3)]
        c.raised(eave)
        c.inlay([plate(-BIG, -3.4, -26, -1.4)], ACCENT, 0.3)
        c.gold(7, -13, 2.4)
        for x in range(-14, -run - 30, -14):
            c.fit(b, x, hgt - 3, 1.9)
    else:
        body = [(-BIG, 2), (-230, -1), (-150, 3), (-80, 0), (-30, 4), (-10, -2), (4, 14), (2, 40), (4, hgt - 2), (-40, hgt),
                (-BIG, hgt)]
        c.tiers(jag(body, 31, 1.6, 8))
        c.patch(-24, 30, -4, hgt - 4, -8, 33)
        c.fit(b, -6, 8, 2.6)
    for i in range(5):
        x1 = -TOWER_PAD - i * (KEY + KEY_GAP)
        socket_ring(c, b, (x1 - KEY, PAD, x1, PAD + KEY))
    return c.shade(side)


def bar(side):
    """The low bar from under the radar tower: the card's glass (portrait socket, the label's glass and the health
    groove), and the side's plate on to under the grid tower."""
    b = BAR_LOOKS[side]["build"]
    c = Canvas(-OVER, -OVER, BAR_RUN, REACH_BAR)
    if b == "scavenged":
        c.tiers(jag([(-BIG, 2), (180, 0), (300, 3), (420, -1), (560, 2), (BIG, 1), (BIG, BIG), (-BIG, BIG)], 41, 1.8, 9))
    else:
        c.tiers([(-BIG, 0), (BIG, 0), (BIG, BIG), (-BIG, BIG)])
    left = PANEL_GAP
    portrait = (left, PAD, left + PORTRAIT_W, PAD + KEY)
    label = (portrait[2] + LABEL_GAP, PAD, portrait[2] + LABEL_GAP + LABEL_W, PAD + KEY)
    health = (label[0], PAD + NAME_H + HEALTH_GAP, label[2], PAD + NAME_H + HEALTH_GAP + 4)
    card = (left - 4, 3, label[2] + 4, PAD + KEY + 3)
    run = (card[2] + 14, 10, BIG, PAD + KEY - 4)
    c.recess(shaped(b, *card, 4))
    c.recess(plate(*run) if b != "scavenged" else jag(plate(*run), 43, 1.0, 9))
    c.sink(shaped(b, *grow(portrait, 1.5), 3), 6, 2.5)
    c.sink(plate(label[0] - 1, PAD - 1, label[2] + 1, PAD + KEY + 1), 5, 2)
    c.sink(plate(*grow(health, 0.6)), 2.5, 0.7)
    if b == "machined":
        c.inlay([plate(-BIG, 1.2, BIG, 1.8)], ACCENT, 0.5)
        c.inlay([swept(card[2] + 20 + 8 * i, 18, 42, 6, 3, 1) for i in range(3)], ACCENT, 0.7)
        c.inlay([plate(x, 12, x + 0.5, PAD + KEY - 6) for x in range(card[2] + 140, BAR_RUN, 140)], INKM, 0.8)
        for x in range(card[2] + 60, BAR_RUN, 140):
            c.fit(b, x, PAD + KEY + 5, 2.4)
    elif b == "terraced":
        c.inlay([plate(-BIG, 1.6, BIG, 3.4)], ACCENT, 0.3)
        c.inlay([plate(card[2] + 24, 14, BIG, 16), plate(card[2] + 24, PAD + KEY - 12, BIG, PAD + KEY - 10)], ACCENT, 0.3)
        for x in range(card[2] + 20, BAR_RUN, 16):
            c.fit(b, x, PAD + KEY + 5, 2.0)
        for x in range(card[2] + 40, BAR_RUN, 64):
            c.gold(x, (PAD + KEY) / 2 + 3, 2.8)
    else:
        c.patch(card[2] + 30, 12, card[2] + 76, 40, -6, 45)
        c.patch(card[2] + 170, 20, card[2] + 230, 44, 4, 47)
        for i, (x, y) in enumerate(((card[2] + 20, 50), (card[2] + 120, 14), (card[2] + 260, 52), (card[2] + 330, 18), (-6, 58))):
            c.fit(b, x, y, 2.4 + (i % 3) * 0.5)
    return c.shade(side)


# ---------------------------------------------------------------------------------------------- the top

def top_plate(c, b, keys, seed):
    """A plate hanging from the screen's top in the left frame: its bottom right corner the anchor, the battlefield to
    +x and down, keys the sockets' rects."""
    if b == "machined":
        c.tiers([(-BIG, -BIG), (0, -BIG), (0, -12), (-12, 0), (-BIG, 0)])
        c.inlay([plate(-BIG, -3, -16, -2.4)], ACCENT, 0.5)
        c.inlay([swept(x, -18, -6, 3, 1.6, 1) for x in (-6.5,)], ACCENT, 0.6)
    elif b == "terraced":
        c.tiers([(-BIG, -BIG), (0, -BIG), (0, -11), (-5, -11), (-5, -6), (-11, -6), (-11, 0), (-BIG, 0)])
        c.inlay([plate(-BIG, -4.2, -14, -2.4)], ACCENT, 0.3)
    else:
        c.tiers(jag([(-BIG, -BIG), (0, -BIG), (2, -40), (-1, -16), (-15, 2), (-70, -1), (-130, 2), (-BIG, 0)], seed, 1.6, 8))
    for r in keys:
        socket_ring(c, b, r)
    for a, z in zip(keys, keys[1:]):
        gx = (a[0] + z[2]) / 2
        if b == "terraced":
            c.gold(gx, -30, 2.4)
        else:
            c.fit(b, gx, -30, 2.4)
    if b == "scavenged":
        c.fit(b, -3, -24, 2.8)


def top_left(side):
    b = BAR_LOOKS[side]["build"]
    c = Canvas(-REACH_TOP_LEFT, -REACH_UP, OVER, OVER)
    keys = [(-PAD - KEY - i * (KEY + TOP_GAP), -PAD - KEY, -PAD - i * (KEY + TOP_GAP), -PAD) for i in range(3)]
    top_plate(c, b, keys, 51)
    return c.shade(side)


def top_right(side):
    b = BAR_LOOKS[side]["build"]
    c = Canvas(-OVER, -REACH_UP, PAD + KEY + REACH_RIGHT, OVER, mirror=True)
    top_plate(c, b, [(-PAD - KEY, -PAD - KEY, -PAD, -PAD)], 53)
    return c.shade(side)


def money(side):
    """The money's glass hanging from the top: its readout over the power rail's channel (none for the GLA, which
    has no power).  No ornament on its shoulders."""
    b = BAR_LOOKS[side]["build"]
    half = MONEY_W / 2 + PAD
    c = Canvas(-half - OVER, -REACH_UP, half + OVER, OVER)
    if b == "machined":
        c.tiers([(-half, -BIG), (half, -BIG), (half, -10), (half - 10, 0), (-half + 10, 0), (-half, -10)])
    elif b == "terraced":
        c.tiers([(-half, -BIG), (half, -BIG), (half, -9), (half - 5, -9), (half - 5, -4), (half - 9, -4), (half - 9, 0),
                 (-half + 9, 0), (-half + 9, -4), (-half + 5, -4), (-half + 5, -9), (-half, -9)])
    else:
        c.tiers(jag([(-half, -BIG), (half, -BIG), (half + 1, -30), (half - 3, -8), (half - 14, 1), (-half + 30, -1),
                     (-half + 4, 2), (-half - 1, -20)], 61, 1.6, 8))
    glass = (-MONEY_W / 2, -PAD - GLASS_H, MONEY_W / 2, -PAD)
    c.sink(shaped(b, *glass, 4), 6, 2)
    if b != "scavenged":
        rail = (-MONEY_W / 2 + RAIL_INSET, -PAD - RAIL_INSET / 2 - RAIL_H, MONEY_W / 2 - RAIL_INSET, -PAD - RAIL_INSET / 2)
        c.sink(plate(*grow(rail, 1)), 3, 0.8)
    return c.shade(side)


# ---------------------------------------------------------------------------------------------- the sockets and the tray

def socket(side):
    """An empty command cell: the build's dark bezel round a recessed steel floor, no glass, so a grid of empty cells
    reads as quiet sockets in the plate and a filled one as the cameo standing in it.  Stretched over the cell grown
    by LIP; opaque inside its corners."""
    b = BAR_LOOKS[side]["build"]
    w, h = CELL_W + 2 * LIP, KEY + 2 * LIP
    pad = 16
    c = Canvas(-pad, -pad, w + pad, h + pad)
    c.tiers(shaped(b, 0, 0, w, h, 4), 3.0, 5.0, 2.0, 1.6)
    sl, m = c.p.recess([c.P(shaped(b, *grow((0, 0, w, h), -LIP - 1.5), 2))], None, 6.0, 2.0)
    c.p.tint[sl][m] = SOCKET_TINT
    look = BAR_LOOKS[side]
    img = H.bar_finish(H.shade(c.p, look, shadow=False, falloff=False), c.p, look, scan=False, gloss=False)
    return img.crop((pad * K, pad * K, (pad + w) * K, (pad + h) * K))


def tray_pieces(side):
    b = BAR_LOOKS[side]["build"]
    pitch = KEY + KEY_GAP
    end = TRAY * pitch - KEY_GAP
    c = Canvas(-PAD - OVER, -PAD - OVER, end + PAD + OVER, KEY + PAD + OVER)
    c.tiers(shaped(b, -PAD, -PAD, end + PAD, KEY + PAD, 6) if b != "scavenged" else jag(plate(-PAD, -PAD, end + PAD, KEY + PAD), 71, 1.2, 9))
    for i in range(TRAY):
        socket_ring(c, b, (i * pitch, 0, i * pitch + KEY, KEY))
    if b == "machined":
        c.fit(b, -PAD / 2, KEY / 2, 2.2)
        c.fit(b, end + PAD / 2, KEY / 2, 2.2)
    elif b == "terraced":
        c.gold(-PAD / 2, KEY / 2, 2.0)
        c.gold(end + PAD / 2, KEY / 2, 2.0)
    else:
        c.fit(b, end + PAD / 2, 8, 2.6)
    img = c.shade(side)
    x0 = lambda x: int(round((x - c.x0) * K))       # noqa: E731
    return {"TrayCap": img.crop((0, 0, x0(0), img.height)),
            "TrayCell": img.crop((x0(0), 0, x0(pitch + 1), img.height)),
            "TrayLast": img.crop((x0((TRAY - 1) * pitch), 0, img.width, img.height))}


def pieces(side):
    out = {"Bar": bar(side), "TowerLeft": tower_left(side), "TowerRight": tower_right(side), "Step": step(side),
           "TopLeft": top_left(side), "TopRight": top_right(side), "Money": money(side), "Socket": socket(side)}
    out.update(tray_pieces(side))
    return out


# ---------------------------------------------------------------------------------------------- the layout and the rule

def layout(W, Hh, inset=(0, 0, 0, 0)):
    """HudLayoutForPhone line for line, the rects compose() needs (x0, y0, x1, y1 in pixels)."""
    per = min(Hh / 460.8, W / 819.2)
    px = lambda dp: int(dp * per + 0.5)    # noqa: E731
    key, pad, cell_gap, row_gap, tower_pad, panel_gap, key_gap, top_gap = (px(v) for v in (
        KEY, PAD, CELL_GAP, ROW_GAP, TOWER_PAD, PANEL_GAP, KEY_GAP, TOP_GAP))
    il, it, ir, ib = inset
    left, right, top = max(il, px(SIDE_INSET)), W - max(ir, px(SIDE_INSET)), max(it, 0)
    foot = Hh - max(ib, px(FOOT))
    row_bottom = foot - pad
    row_top = row_bottom - key
    bar_top = row_top - pad
    grid_top = row_bottom - 2 * key - row_gap
    tower_top = grid_top - pad
    radar_right = left + (row_bottom - grid_top)
    card_w = max(4 * key + 3 * key_gap, px(PORTRAIT_W) + px(LABEL_GAP) + px(LABEL_W))
    room = right - (radar_right + tower_pad + panel_gap + card_w + panel_gap + tower_pad)
    cell_w = max(px(CELL_LEAST), min(px(CELL_W), (room - 6 * cell_gap) // 7))
    grid_left = right - (7 * cell_w + 6 * cell_gap)
    r = dict(per=per, body=(0, bar_top, W, Hh), radar_tower=(0, tower_top, radar_right + tower_pad, Hh),
             grid_tower=(grid_left - tower_pad, tower_top, W, Hh), radar=(left, grid_top, radar_right, row_bottom))
    r["cells"] = [(grid_left + (i % 7) * (cell_w + cell_gap), grid_top + (i // 7) * (key + row_gap),
                   grid_left + (i % 7) * (cell_w + cell_gap) + cell_w, grid_top + (i // 7) * (key + row_gap) + key) for i in range(14)]
    select_left = right - (5 * key + 4 * key_gap)
    select_foot = tower_top - px(STEP_GAP)
    r["select"] = [(select_left + i * (key + key_gap), select_foot - key, select_left + i * (key + key_gap) + key, select_foot)
                   for i in range(5)]
    r["step"] = (select_left - tower_pad, select_foot - key - pad, W, tower_top + px(STEP_GAP) // 2)
    centre_left = r["radar_tower"][2] + panel_gap
    centre_right = r["grid_tower"][0] - panel_gap
    r["medallion"] = (centre_left, row_top, centre_left + px(PORTRAIT_W), row_bottom)
    tray_bottom = bar_top - pad
    n = min(TRAY, (centre_right - centre_left + key_gap) // (key + key_gap))
    r["tray"] = [(centre_left + i * (key + key_gap), tray_bottom - key, centre_left + i * (key + key_gap) + key, tray_bottom)
                 for i in range(n)]
    key_top = top + px(TOP_PAD)
    key_foot = key_top + key
    r["top_keys"] = [(left + i * (key + top_gap), key_top, left + i * (key + top_gap) + key, key_foot) for i in range(3)]
    r["general"] = (right - key, key_top, right, key_foot)
    r["menu_plate"] = (0, 0, r["top_keys"][2][2] + pad, key_foot + pad)
    r["general_plate"] = (right - key - pad, 0, W, key_foot + pad)
    mid, half = W // 2, px(MONEY_W) // 2
    r["money_glass"] = (mid - half, key_top, mid + half, key_top + px(GLASS_H))
    return r


def compose(P, W, Hh, tray=0, inset=(0, 0, 0, 0)):
    """The bar laid from the pieces on a W x H screen: drawPhoneBackground, line for line."""
    r = layout(W, Hh, inset)
    k = r["per"] / K
    o = OVER * K
    out = Image.new("RGBA", (W, Hh), (0, 0, 0, 0))

    def put_(name, x, y, ax, ay):
        im = P[name]
        x0, y0 = int(np.floor(x - ax * k + 0.5)), int(np.floor(y - ay * k + 0.5))
        size = (int(np.floor(im.width * k + 0.5)), int(np.floor(im.height * k + 0.5)))
        lay = Image.new("RGBA", (W, Hh), (0, 0, 0, 0))
        lay.paste(im.resize(size, Image.BILINEAR), (x0, y0))
        out.alpha_composite(lay)

    pad, lip = int(PAD * r["per"] + 0.5), int(LIP * r["per"] + 0.5)
    put_("Bar", r["radar_tower"][2], r["body"][1], o, o)
    put_("TowerLeft", r["radar_tower"][2], r["radar_tower"][1], P["TowerLeft"].width - o, o)
    put_("TowerRight", r["grid_tower"][0], r["grid_tower"][1], o, o)
    put_("Step", r["step"][0], r["step"][1], o, o)
    for c in r["cells"]:
        x0, y0, x1, y1 = grow(c, lip)
        out.alpha_composite(P["Socket"].resize((x1 - x0, y1 - y0), Image.BILINEAR), (x0, y0))
    put_("TopLeft", r["menu_plate"][2], r["menu_plate"][3], P["TopLeft"].width - o, P["TopLeft"].height - o)
    put_("TopRight", r["general_plate"][0], r["general_plate"][3], o, P["TopRight"].height - o)
    g = r["money_glass"]
    put_("Money", (g[0] + g[2]) // 2, g[3] + pad, P["Money"].width / 2, P["Money"].height - o)
    if tray:
        cells = r["tray"][:max(1, min(-tray, len(r["tray"])))] if tray < 0 else r["tray"]
        t = o + PAD * K
        put_("TrayCap", cells[0][0], cells[0][1], P["TrayCap"].width, t)
        for c in cells[:-1]:
            put_("TrayCell", c[0], c[1], 0, t)
        put_("TrayLast", cells[-1][0], cells[-1][1], 0, t)
    return out, r


def check_compose(P, side):
    """On the phones the test covers: every key and cell stands on opaque steel, and the plates leave the world open
    between them (the bar's top and the money's foot)."""
    for W, Hh, inset in ((1600, 720, (0, 0, 0, 0)), (1280, 720, (0, 0, 0, 0)), (2400, 1080, (110, 0, 0, 60)),
                         (2340, 1080, (0, 0, 96, 48)), (1920, 1080, (0, 0, 0, 0))):
        img, r = compose(P, W, Hh, inset=inset)
        a = np.asarray(img)[..., 3]
        rects = r["cells"] + r["select"] + r["top_keys"] + [r["general"], r["radar"], r["money_glass"], r["medallion"]]
        for x0, y0, x1, y1 in rects:
            sub = a[y0:y1, x0:x1]
            assert sub.size and (sub > 250).mean() > 0.99, "%s %dx%d: %s is not on the steel (%.3f)" % (
                side, W, Hh, (x0, y0, x1, y1), (sub > 250).mean())
        mid = W // 2
        assert a[r["money_glass"][3] + int(40 * r["per"]), mid] == 0, "%s %dx%d: the money's plate runs down into the world" % (side, W, Hh)
        assert a[r["body"][1] - int(30 * r["per"]), (r["radar_tower"][2] + r["grid_tower"][0]) // 2] == 0, \
            "%s %dx%d: something stands over the bar's middle" % (side, W, Hh)


# ---------------------------------------------------------------------------------------------- the sheet

SHEET = (2048, 1024)
GAP = 5


def sheet_at(P):
    """Every piece's box on ReforgedHud<Side>Phone: shelves left to right, tallest first, 5 apart."""
    order = sorted(P, key=lambda n: (-P[n].height, -P[n].width, n))
    at, x, y, shelf = {}, 2, 2, 0
    for name in order:
        w, h = P[name].size
        if x + w + 2 > SHEET[0]:
            x, y, shelf = 2, y + shelf + GAP, 0
        at[name] = (x, y, x + w, y + h)
        x += w + GAP
        shelf = max(shelf, h)
    assert y + shelf + 2 <= SHEET[1], "the pieces overrun the sheet (%d)" % (y + shelf + 2)
    return at


def texture_name(side):
    return "ReforgedHud%sPhone" % side


def ini_path(side):
    return os.path.join(H.HERE, "..", "Data", "INI", "MappedImages", "HandCreated", texture_name(side) + ".ini")


def ini_text(side, at):
    blocks = []
    for name in sorted(at):
        x0, y0, x1, y1 = at[name]
        blocks.append("MappedImage %sPhone%s\r\n  Texture = %s.tga\r\n  TextureWidth = %d\r\n  TextureHeight = %d\r\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\r\n  Status = NONE\r\nEnd\r\n"
                      % (PREFIX[side], name, texture_name(side), SHEET[0], SHEET[1], x0, y0, x1, y1))
    return "\r\n".join(blocks)


def check_mapped(side, at):
    text = open(ini_path(side), encoding="latin-1").read()
    got = {}
    for m in re.finditer(r"MappedImage\s+(\S+)\s+Texture\s*=\s*(\S+)\s+TextureWidth\s*=\s*(\d+)\s+TextureHeight\s*=\s*(\d+)\s+"
                         r"Coords\s*=\s*Left:(\d+)\s+Top:(\d+)\s+Right:(\d+)\s+Bottom:(\d+)", text):
        got[m.group(1)] = (m.group(2), int(m.group(3)), int(m.group(4))) + tuple(int(v) for v in m.groups()[4:])
    want = {PREFIX[side] + "Phone" + n: (texture_name(side) + ".tga",) + SHEET + b for n, b in at.items()}
    assert got == want, "%s.ini: %s" % (texture_name(side), sorted(set(got.items()) ^ set(want.items()))[:6])


def paint_sheet(side, ref_at=None):
    P = pieces(side)
    assert (np.asarray(P["Socket"])[12:-12, 12:-12, 3] == 255).all(), "the socket is not opaque inside its corners"
    check_compose(P, side)
    at = sheet_at(P)
    if ref_at is not None:
        assert at == ref_at, "%s's pieces differ in size from the first side's" % side
    img = Image.new("RGBA", SHEET, (0, 0, 0, 0))
    for name, piece in P.items():
        H.put(img, piece, at[name])
    return img, at, P


def preview(P, side, frame, out_dir):
    """The bar over a frame cropped to 1600x720 and 1280x720, with something selected (the tray at three)."""
    world = Image.open(frame).convert("RGBA")
    for W in (1600, 1280):
        bg = world.resize((round(world.width * 720 / world.height), 720), Image.LANCZOS)
        x = (bg.width - W) // 2
        bg = bg.crop((x, 0, x + W, 720))
        img, _ = compose(P, W, 720, tray=-3)
        bg.alpha_composite(img)
        bg.convert("RGB").save(os.path.join(out_dir, "preview-%s-%d.png" % (side, W)))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, help="the PNGs")
    ap.add_argument("--side", default="all")
    ap.add_argument("--dds", help="Data/Art/Textures, to write the DXT5 textures too")
    ap.add_argument("--ini-text", help="write each side's mapped INI's text into this folder, for the master to be rewritten "
                                       "whole from (it is never written in place); without it the masters are checked")
    ap.add_argument("--preview", help="a world frame to lay the bar over")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    ref = None
    for side in (SIDES if args.side == "all" else (args.side,)):
        img, at, P = paint_sheet(side, ref)
        ref = at
        if args.ini_text:
            os.makedirs(args.ini_text, exist_ok=True)
            with open(os.path.join(args.ini_text, texture_name(side) + ".ini"), "w", encoding="latin-1", newline="") as f:
                f.write(ini_text(side, at))
        else:
            check_mapped(side, at)
        name = texture_name(side)
        img.save(os.path.join(args.out, name + ".png"))
        if args.preview:
            preview(P, side, args.preview, args.out)
        if args.dds:
            path = os.path.join(args.dds, name + ".dds")
            img.save(path, pixel_format="DXT5")
            with open(path, "rb") as f:
                assert f.read(88)[84:88] == b"DXT5", "%s.dds is not DXT5" % name
            H.dxt5_touch_up(path, img)
        print(side, "done", flush=True)


if __name__ == "__main__":
    main()
