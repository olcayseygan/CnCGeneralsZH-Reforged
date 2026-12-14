"""The phone's PC layout's art (-touch pc), each side its own: the drawer look the owner picked on 2026-12-13
(direction C), with A's always-on minimap frame, power gauge lamps, full unit card and build sheet header, and B's
16:9 size set, power sweep and segmented health.

Every piece is painted for its own place and size, K texels a dp, by the prototype's height-field painter (a near-black
shell, a bevelled lip, a recessed floor or a sunk glass, lit from the top left, drawn at SS times and box filtered).
The sides differ in silhouette and fittings, never in colour alone: America machined (45 degree cuts, octagon studs,
panel seams), China terraced (stepped corners, eave lines, red lacquer with gold edges, gold rivets), the GLA
scavenged (scrap cut and welded in a few steps, odd hex bolts, rust running down from bolts and lower edges).

Pieces are TouchP<Piece><Side> (Side America, China or Gla), packed on ReforgedHudTouchPc<Side><n> (2048 wide DXT5,
the last sheet cut to the power of two it needs; Pillow 11.2 or later writes DXT5) and mapped by
MappedImages/HandCreated/ReforgedHudTouchPc<Side>.ini.  Each block there is preceded by a comment giving the texel of
the piece's body origin ("; origin x y"): the body is the rect the layout names, its top left at the origin; a closed
side has PAD dp of room for the shadow and any halo, an open side (one standing on a screen edge) runs OVER dp past the
anchor on the left, right and foot and stops at the body on the top, so no screen inset shows a gap.  Every number
below is dp.

    Ribbon (top, at rest):
    PodLeft       body 202 x 66 from the left safe line, open left and top: menu 2..58, scope 62..134, alert 138..194,
                  keys y 4..60, sunk in one floor.
    PodRight      body 186 x 66 ending at the right safe line, open right and top: CAM 8..64, powers 68..124,
                  general 128..184.
    PodLeftWide, PodRightWide  the same a key wider (262, 246) for a match with other players: chat 198..254 after
                  the alert, the beacon 8..64 before CAM (then 68..124), the powers (128..184) and the general
                  (188..244).
    KeyCam{,L}    56 x 56: CAM, the camera's spring key, a field camera with the zoom's arrow and the turn's arc.
    CamDial       96 x 96 hanging flush from the pod's foot under CAM while it is held (square on top): a cross track,
                  the zoom's plus and minus beside its top and foot ends, a turn arrow each side.  CamPuck{,L} 28 x 28,
                  the knob the code runs along the push's arm.
    ClockCell{,G}, ClockCellRim{,G}  52 x 48: a superweapon's clock under its side's keel (HudPhoneClockLayout), cameo
                  glass 4 in from the sides and top down to y 29, a dark figure well under it (CLOCK_BAND) the code writes
                  the m:ss in; G once it is charged, a gold rim and a gold lamp in the well.  Rim is the frame alone.
    MatchClock, MatchClockCompact  Apocalypse's day and wave clock, open top: 128 x 60 in the ribbon between the
                  keel and the right pod (the phase's well and the wave's side by side, the cycle's channel and a lamp
                  well under them), 80 x 60 with the two wells stacked where the ribbon has 80 to 127 (16:9), or
                  hung from the left pod's foot beside the squads (16:9 with chat).  The night's gold badge at the
                  phase well's top right.  MATCH_CLOCK has the rects the code writes in.  Clock{Sun,Moon,Blood,Skull,
                  Wave}, ClockArrow0..7  CLOCK_GLYPH marks in their state's own colour (the arrow 0 north, clockwise in
                  eighths); ClockRide{Sun,Moon,Blood} CLOCK_RIDE, the phase's mark in a dark disc riding the channel at
                  the hour; ClockSeat 9 round (ClockSeatSmall 6, two rows past four seats), a white lamp in a dark rim
                  the code tints.
    KeyChat{,L}, KeyBeacon{,L}  56 x 56: a field radio, a flare on its stake.
    Keel          the money glass hanging from the top's middle, open top: America and China 160 x 52 with the
                  power gauge's track (KEEL_GAUGE) and two lamp sockets at its right end (KEEL_LAMPS); the GLA 136 x 40
                  with no power.  The code writes the money left in the glass and fills the track.
    Key<K>{,L,I,R,G}  56 x 56 pod keys, glyph struck in: Menu, Alert (R a live alert's red rim, I nothing new),
                  Powers (L the tray open, I none bought), General (G a point waiting).  L is pressed or open.
    Scope{,I}     72 x 56, the radar's round scope (I: no radar, the sweep dark).  The code draws the blips.
    Notch         4 x 6, the made-power mark the code stands inside the gauge's track at what the plants make.
    Lamp{Amber,Red}  12 x 12 (LAMP), a lit lamp over a keel or money plate socket, centre on the socket's centre: amber
                  (255,160,0) when power is short, red overloaded; both sockets (the side's bezel, America an octagon,
                  China stepped, round tinted glass) stay dark while the power is fine.  LampGold the same lamp lit
                  gold, a ready power in its cell's band.
    RankStar      7 x 7 (RANK_STAR), a gold star, one a rank laid edge to edge along the general key's ribbon.
    Medallion     24 round, the general's waiting points (the code strikes the figure); Pip 20 round, a count in
                  the side's fastener (idle units, ready powers).  The general key wears the rank ribbon across its
                  glass's head (plain cloth the code lays a RankStar on for each rank), the glyph under it, so the
                  powers row hanging under the pod never covers it and the medallion keeps the foot's corner.
    PowerTray{L,Cell,R}  the powers row under PodRight: L its battlefield end (22 wide), Cell 74 a power, tiled,
                  R 8 to the right safe line, open right; 90 tall from the pod's foot.
    PowerCell{,L}, PowerCellRim{,L}  70 x 70 power key, cameo window POWER_WELL; Rim is the frame alone, drawn over
                  the code's cameo so the picture takes the window's shape.  PowerSweep and PowerEdge, the ring of the
                  share charged and its near white lead along the lip just outside the window, each cut to a box
                  centred on the window (POWER_CENTRE) because the code cuts them by angle (clockwise from twelve)
                  round the box's centre; the code draws them centred on the window.
    Left edge:
    SquadRail{T,C,B}  the hinge rail standing on the left safe line (x -3..5): T 12 tall, C 64 a tab (tiled), B 8.
    Squad{,L,E}   67 x 58 tab, number glass 44 wide and a count plate 13 wide (code's figures); L current, E empty.
    SquadPlus     67 x 58, the make-a-squad tab: an empty slot, dashes round the inside of its glass, the code's
                  dim number of the squad it would make in it (no plus, which ADD's glyph carries).
    Bottom left:
    MapFrame, MapFrameCompact  the always-on minimap's housing round its glass, 120 square at 20:9, 108 at 16:9;
                  body = the glass, open left and foot.
    Bottom right:
    Tower         the select step over the BUILD socket, open right and foot: body 363 x 156 ending at the right
                  safe line and the foot line; six step keys at y 7..63 from x 7, 60 apart; BUILD 76 square at
                  287..363, 80..156.
    Type<K>{,L,I}  56 x 56: Add (the latched Shift, L armed: thin lit rim and head notch; K locked: crisp lit, the
                  glyph in gold and a solid gold bar across the glass's foot), Worker (the side's
                  own builder), Infantry, Vehicle, Aircraft, Army (no I).  Infantry, Vehicle and Aircraft wear a solid
                  triangle in the side's accent at the glass's foot right (HOLD_MARK legs): held, they take every one
                  of the kind.
    Build{,L}     76 x 76 with an 18 tall word band the code writes BUILD in.
    The strip (a selection, sized to it; each name again with Compact for the 16:9 set, STRIP and STRIP_COMPACT):
    Strip{L,Chip,Key,Sep,R}  the plate in slices one key tall plus 6 each way: L the left end (PADX), Chip and Key
                  a slot each (key width plus its 4 gap, tiled), Sep the gap between groups (SEC), R the right end.
                  Lay each slice from the rounded end of the one before (x_i = round(sum of dp widths * px a dp)),
                  never from rounded widths, or a pixel of ground shows between slices.
    Chip{,L}, ChipRim{,L}  a selected type: portrait window 4..chip-4 x 4..h-4-band, a band under it for the health
                  segments (from STRIP's seg) and the count; Rim is the frame alone over the code's cameo.
                  ChipSweep the side's dashed ring round the window's lip (SWEEP_DASHES a turn) a cameo being made
                  wears, cut to a box centred on the window so the code's wedge sweeps it clockwise as it builds.
                  ChipSeg{,Off} one health segment.
    Stamp         the count's plate at STRIP's stamp rect in the chip's band, clear of the rim's cut corner.
    Cmd<G>{,L,I}  a command key, glyph struck in, its own word band (STRIP's keyband) the code writes in: Attack,
                  Guard, Stop, Capture, Evac, Release, Rally, Place, Cancel, Page, Flash, Trap, Detector, Force, Route;
                  Cmd{,L,I} blank.
    Queue{L,Cell,R}  a factory's queue tray, a step standing on the strip's room: L its left end (PADX), Cell a
                  chip's slot (tiled), R; one chip row plus 6 over and 6 under, down to the strip's top.
    The build drawer (full height from the right, open right, top and foot):
    DrawerEdge    the sheet's left edge, 22 wide, 120 tall, tiled down; DrawerFloor 128 square, its floor, tiled.
    DrawerClose{,L}  60 x 58 slide-back key.  BuilderPlate 210 x 56: portrait window BUILDER_WELL, the name and a
                  health trough the code fills.  MoneyPlate 258 x 50: money glass, the gauge track and two lamp
                  sockets (the GLA 140 x 50, the money alone).  BuildingWell 120 x 50: a glass with a progress
                  trough, the code writes "40%".
    Bed{L,C,R}    a category's row bed, BED_H tall: L 90 with the category plaque's seat, C 64 tiled, R 10.
    BedRule       4 x 100, the rule between a row's last tile and the order standing after it.
    Plaque<C>{,L}  80 x 114, the category tab: Economy, Army, Defense, glyph struck in, a count socket (code's figure).
    Tile{,S,I}, TileRim{,S,I}  206 x 112 build tile: cameo window TILE_WELL, name, power and price wells (TILE_*),
                  S short of money (hazard foot), I locked (dim, TILE_NEED a red rimmed well for the needed
                  building's cameo); the GLA's tiles have no power well, a taller price (TILE_PRICE_GLA).
                  Lock 52 x 52, the padlock on its hasp over a locked tile's picture; Link 20 x 20, the arrow from
                  the needed building to the lock, laid across the gap between the two wells.  OrderDetector{,L} 170 x 108,
                  an order standing in a row's last place (clear mines), 18 word band.  TitleBuild 30, the crane
                  beside the code's BUILD title.  The floors start 9 in from a plate's edge (FLOOR_IN): the code
                  tiles DrawerFloor from DrawerEdge's right end and CardFloor from 9 inside the card.
    The unit card (a sheet filling the safe area):
    Card{TL,T,TR,L,C,R,BL,B,BR}  9-slice, corners CARD_NINE, edges plain along their stretch; CardFloor 128 tiled.
    Well{TL,T,TR,L,C,R,BL,B,BR}  the card's sunk glass panels, corners WELL_NINE.
    CardClose{,L} 56 x 56.  Stat{Dmg,Rng,Spd,Arm} 24 glyphs; Lamp{On,Off} 9 x 14 a stat segment; HpSeg{,Off}
                  8 x 14 a health segment; Armor{Infantry,Vehicle,Aircraft,Structure} 28; Upgrade{,On},
                  UpgradeRim{,On} 80 x 66 (On has its tick); Chevron{,Off} 20 x 10; Weapon{Cannon,Gun,Missile}
                  56, the weapon well's silhouette; SelectAll{,L}, Follow{,L} 136 x 156 with a word band.
                  The card's layout (pc-a-bar's): the head well with name and rank; column A the unit seen live
                  (the world at 1:1, never a stretched cameo) over the health and rank wells; column B a well a
                  row for damage, range, speed (glyph, word, ten lamps, figure) and armour (class glyph and
                  word), then the weapon well; column C six upgrade cells over the two actions.

    python Tools/hud_touch_pc.py --png DIR [--side America|China|Gla]   every sheet, piece and a contact sheet
    python Tools/hud_touch_pc.py --ship                                 the dds and INIs into Code/Data and Run

The sheets are kept out of the fork texture list in CMakeLists.txt, so the INI CRC stays the desktop's.
"""
import argparse
import filecmp
import math
import os
import shutil

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage as ndi

import hud_touch_android as A                    # the sheet packing, DXT5 writing and contact sheet

DATA, RUN, TEXTURES, MAPPED = A.DATA, A.RUN, A.TEXTURES, A.MAPPED
K = A.K                         # texels a dp, as the Android sheets
SS = int(os.environ.get("HUD_SS", "3"))      # 2 for drafts; ships at 3
Z = K / 1.5625                  # the prototype painted 1.5625 px a dp; its few raw pixel sizes scale by this
PAD, OVER = 10, 64              # dp: room round a closed side; reach past an open side's anchor
SIDE_NAMES = ("America", "China", "Gla")
CODE = {"America": "usa", "China": "china", "Gla": "gla"}


def u(v):
    return v * K


# ------------------------------------------------------------------------------------------------ the sides
SIDES = {
    "usa": dict(steel=(104, 116, 132), flange=(48, 55, 66), lip=(132, 144, 160), accent=(68, 89, 182),
                accent_hi=(96, 132, 230), stud=(150, 158, 170), glass=(12, 18, 27), glass_lit=(18, 40, 70),
                lit=(110, 186, 255), floor=(70, 79, 92), glyph=(212, 224, 240)),
    "china": dict(steel=(104, 100, 86), flange=(52, 48, 40), lip=(128, 122, 104), accent=(178, 34, 28),
                  accent_hi=(222, 70, 52), stud=(214, 168, 64), glass=(22, 13, 11), glass_lit=(58, 22, 14),
                  lit=(255, 136, 80), floor=(74, 70, 60), glyph=(240, 226, 198)),
    "gla": dict(steel=(150, 128, 94), flange=(80, 64, 46), lip=(172, 150, 112), accent=(150, 72, 32),
                accent_hi=(206, 150, 56), stud=(118, 110, 98), glass=(21, 18, 13), glass_lit=(56, 38, 14),
                lit=(250, 182, 72), floor=(102, 86, 64), glyph=(236, 220, 188)),
}
GREEN, RED, GOLD, AMBER = (96, 220, 92), (238, 76, 60), (242, 194, 48), (255, 160, 0)
LABEL_WELL = (12, 13, 15)       # a clock's dark figure well
WHITE = (250, 250, 246)
RUST = np.array([128, 62, 26], np.float32)

# the places the pieces are painted for, dp
POD_KEY, POD_FOOT = 56, 66
KEEL = {"usa": (160, 52), "china": (160, 52), "gla": (136, 40)}
KEEL_GAUGE = (27, 34, 116, 40)          # the gauge track in the keel's body (America and China)
KEEL_LAMPS = ((126, 37), (142, 37))     # amber and red sockets' centres, LAMP (12) across, 4 apart
TAB_W, TAB_H = 67, 58
TAB_GLASS_W = 44                        # the number's glass; the count plate takes the rest, two figures wide
BUILD, STEP_KEY = 76, 56
# stamp: the count plate's rect in a chip's body, inside the band (h-4-band .. h-4) and clear of the rim's cut corner;
# seg: the first health segment's top left, the segments running right at seg width + 1 up to the stamp.  The stamp
# is wide enough for two figures at the 13 dp floor: China's "21" ran out of a 15 dp one
# keyband: a command key's own word band under its glass, Display.cpp's keyBand: the code writes the word in exactly it
STRIP = dict(chip=70, key=58, h=74, sec=12, padx=8, band=18, keyband=18, stamp=(43, 55, 63, 67), seg=(6, 58.5))
STRIP_COMPACT = dict(chip=56, key=48, h=64, sec=10, padx=6, band=14, keyband=17, stamp=(30, 48, 49, 58), seg=(5, 50.5))
POWER = 70
TILE = (206, 112)
BED_H = 118
CARD_NINE, WELL_NINE = 24, 8
CARD_ACTION = (136, 156)        # SELECT ALL and FOLLOW, side by side under the upgrades, to the card's foot
WEAPON_GLYPH = 56               # the weapon's silhouette in the card's weapon well


# ------------------------------------------------------------------------------------------------ the painter
class Plate:
    """A height field over a rectangle in texels, lit from the top left (the prototype's painter at K texels a dp)."""

    def __init__(self, x0, y0, x1, y1, seed=0):
        self.ox, self.oy = int(math.floor(x0)), int(math.floor(y0))
        self.w = int(math.ceil(x1)) - self.ox
        self.h = int(math.ceil(y1)) - self.oy
        W, H = self.w * SS, self.h * SS
        self.hg = np.zeros((H, W), np.float32)
        self.alb = np.zeros((H, W, 3), np.float32)
        self.spec = np.zeros((H, W), np.float32)
        self.brush = np.zeros((H, W), np.float32)
        self.glass = np.zeros((H, W), bool)
        self.rust = np.zeros((H, W), np.float32)
        self.a = np.zeros((H, W), np.float32)
        self.emit = np.zeros((H, W, 3), np.float32)
        self.rng = np.random.default_rng(seed)
        self.seed = seed
        self.halos = []

    def X(self, x):
        return (x - self.ox) * SS

    def Y(self, y):
        return (y - self.oy) * SS

    def mask(self, polys):
        im = Image.new("L", (self.w * SS, self.h * SS), 0)
        d = ImageDraw.Draw(im)
        for p in polys:
            d.polygon([(self.X(x), self.Y(y)) for x, y in p], fill=255)
        return np.asarray(im) > 127

    def tier(self, polys, dh, bevel, col, spec=0.35, brush=1.0, glass=False, round_=False):
        m = polys if isinstance(polys, np.ndarray) else self.mask(polys)
        d = ndi.distance_transform_edt(m) / (SS * K)
        p = np.clip(d / bevel, 0, 1) if bevel > 0 else m.astype(np.float32)
        if round_:
            p = np.sin(p * np.pi / 2)
        self.hg += (p * dh).astype(np.float32)
        self.alb[m] = col
        self.spec[m] = spec
        self.brush[m] = brush
        self.glass[m] = glass
        self.a[m] = 1
        return m

    def panel(self, polys, S, side, lip_at=3.0, floor_at=8.0, shell=3.0, lip=1.8, sink=1.6):
        """Retail's three tiers on a plate: a near-black shell, a bright bevelled lip, a recessed brushed floor."""
        m = self.tier(polys, shell, 2.0, S["flange"], spec=0.25)
        d = ndi.distance_transform_edt(m)
        self.tier(d > u(lip_at) * SS, lip, 1.2, S["steel"], spec=0.65 if side == "usa" else 0.45)
        self.tier(d > u(floor_at) * SS, -sink, 1.0, S["floor"], spec=0.3 if side == "usa" else 0.2)
        if side == "gla":
            self.edge_rust(m, 7.0, 0.55)
        return m

    def paint(self, polys, col, spec=None):
        m = polys if isinstance(polys, np.ndarray) else self.mask(polys)
        m = m & (self.a > 0)
        self.alb[m] = col
        if spec is not None:
            self.spec[m] = spec
        return m

    def dome(self, cx, cy, r, h, col, spec=0.7):
        H, W = self.hg.shape
        X0, X1 = max(int(self.X(cx - r)) - 1, 0), min(int(self.X(cx + r)) + 2, W)
        Y0, Y1 = max(int(self.Y(cy - r)) - 1, 0), min(int(self.Y(cy + r)) + 2, H)
        if X1 <= X0 or Y1 <= Y0:
            return
        yy, xx = np.mgrid[Y0:Y1, X0:X1]
        rr = np.hypot((xx + 0.5) / SS + self.ox - cx, (yy + 0.5) / SS + self.oy - cy) / r
        m = rr < 1
        z = np.sqrt(np.clip(1 - rr ** 2, 0, 1)) * h
        sl = (slice(Y0, Y1), slice(X0, X1))
        self.hg[sl][m] += z[m]
        self.alb[sl][m] = col
        self.spec[sl][m] = spec
        self.brush[sl][m] = 0.2
        self.glass[sl][m] = False
        self.a[sl][m] = 1

    def nut(self, cx, cy, r, n_sides, h, col, rot=0.0, spec=0.6):
        pts = [(cx + r * math.cos(rot + 2 * math.pi * i / n_sides), cy + r * math.sin(rot + 2 * math.pi * i / n_sides))
               for i in range(n_sides)]
        self.tier([pts], h, max(r / K * 0.45, 0.4), col, spec=spec, brush=0.3)
        self.dome(cx, cy, r * 0.38, h * 0.35, tuple(c * 0.8 for c in col), spec=spec)

    def weld(self, p, q, r=None, col=(96, 86, 74)):
        r = r or u(0.75)
        ln = math.hypot(q[0] - p[0], q[1] - p[1])
        n = max(2, int(ln / (r * 0.7)))
        rng = np.random.default_rng(int(p[0] * 7 + p[1] * 13) % 9999)
        tint = Image.new("L", (self.w * SS, self.h * SS), 0)
        ImageDraw.Draw(tint).line([(self.X(p[0]), self.Y(p[1])), (self.X(q[0]), self.Y(q[1]))], fill=255, width=int(r * SS * 4.2))
        tm = (np.asarray(tint) > 0) & (self.a > 0) & ~self.glass
        self.alb[tm] = self.alb[tm] * np.array([0.78, 0.74, 0.80], np.float32)
        for i in range(n + 1):
            t = i / n
            rr = r * rng.uniform(0.85, 1.15)
            self.dome(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, rr, 0.45, col, spec=0.35)

    def streak(self, x, y, length, width, k=0.85):
        H, W = self.rust.shape
        X0, X1 = max(int(self.X(x - width * 1.6)), 0), min(int(self.X(x + width * 1.6)) + 1, W)
        Y0, Y1 = max(int(self.Y(y)), 0), min(int(self.Y(y + length)) + 1, H)
        if X1 <= X0 or Y1 <= Y0:
            return
        yy, xx = np.mgrid[Y0:Y1, X0:X1]
        t = ((yy + 0.5) / SS + self.oy - y) / length
        wid = width * (0.7 + 0.6 * t)
        dx = ((xx + 0.5) / SS + self.ox - x) / wid
        v = k * np.exp(-dx ** 2 * 2.2) * np.clip(1 - t, 0, 1) ** 1.2
        sl = (slice(Y0, Y1), slice(X0, X1))
        self.rust[sl] = np.maximum(self.rust[sl], v)

    def edge_rust(self, m, depth, k):
        H, W = m.shape
        run = np.zeros((H, W), np.float32)
        acc = np.zeros(W, np.float32)
        for i in range(H - 1, -1, -1):
            acc = np.where(m[i], acc + 1, 0)
            run[i] = acc
        v = np.exp(-run / (depth * SS * K)) * m * k
        self.rust = np.maximum(self.rust, v.astype(np.float32))

    def scratches(self, n, region, col_k=1.3, length=(6, 20)):
        x0, y0, x1, y1 = region
        d = Image.new("L", (self.w * SS, self.h * SS), 0)
        dr = ImageDraw.Draw(d)
        for _ in range(n):
            x = self.rng.uniform(x0, x1)
            y = self.rng.uniform(y0, y1)
            a = self.rng.uniform(-0.5, 0.5) + (0 if self.rng.random() < 0.7 else math.pi / 2)
            ln = u(self.rng.uniform(*length))
            dr.line([(self.X(x), self.Y(y)), (self.X(x + ln * math.cos(a)), self.Y(y + ln * math.sin(a)))], fill=255, width=int(Z))
        m = (np.asarray(d) > 0) & (self.a > 0) & ~self.glass
        self.alb[m] = np.clip(self.alb[m] * col_k, 0, 255)

    def glow(self, m, col, k=1.0, reach=5.0, base=0.35):
        d = ndi.distance_transform_edt(m) / (SS * K)
        g = np.exp(-d / reach) * 0.8 + base
        self.emit[m] += (np.array(col, np.float32)[None, :] * (g[m] * k)[:, None])

    def rim(self, m, col, k=1.0, width=1.3):
        d = ndi.distance_transform_edt(~m) / (SS * K)
        r = (d > 0) & (d < width)
        self.emit[r] += np.array(col, np.float32) * k

    def emboss(self, kind, cx, cy, size, S, state="n", dh=1.25, colours=None, groove=True):
        """A glyph raised out of the plate: a dark groove round it, each layer a bevelled tier, lit like the steel."""
        n = int(size * SS)
        Wd, Hd = self.w * SS, self.h * SS
        ox, oy = int(self.X(cx) - n / 2), int(self.Y(cy) - n / 2)
        full = []
        for lm, role in glyph_layers(kind, n):
            im = Image.new("L", (Wd, Hd), 0)
            im.paste(lm, (ox, oy))
            full.append((np.asarray(im) > 127, role))
        union = np.zeros((Hd, Wd), bool)
        for m, _ in full:
            union |= m
        if groove:
            gr = int(max(1, u(0.9) * SS))
            gm = ndi.binary_dilation(union, iterations=gr) & ~union & (self.a > 0)
            self.hg[gm] -= 0.45
            self.alb[gm] = self.alb[gm] * 0.35
        was_glass = self.glass.copy()
        dim = state == "dim"
        for m, role in full:
            self.tier(m, dh * (0.6 if dim else 1.0), 0.45, role_colour(role, S, dim, colours), spec=0.55 if not dim else 0.2,
                      brush=0.0, round_=True)
        if state in ("lit", "armed"):
            soft = ndi.gaussian_filter(union.astype(np.float32), u(2.2) * SS)
            g = (soft * 1.6).clip(0, 1) * was_glass * ~union
            self.emit += g[..., None] * np.array(S["lit"], np.float32) * 0.55
            self.emit[union] += np.array(S["lit"], np.float32) * 0.12
        return union

    def halo(self, r, col, reach=6, k=0.75):
        """A soft light behind the piece (armed, alerted, holding points), laid under it at render."""
        self.halos.append((r, col, reach, k))

    def render(self, falloff=0.0, wrap=False, scan=True):
        H, W = self.hg.shape
        k = SS * K
        mode = "wrap" if wrap else "reflect"
        gy, gx = np.gradient(self.hg)
        nx, ny = -gx * k, -gy * k
        inv = 1 / np.sqrt(nx * nx + ny * ny + 1)
        nx, ny, nz = nx * inv, ny * inv, inv
        L = np.array([-0.5, -0.7, 0.78])
        L /= np.linalg.norm(L)
        diff = np.clip(nx * L[0] + ny * L[1] + nz * L[2], 0, None)
        shade = 0.32 + 0.68 * diff / L[2]
        Hh = L + np.array([0, 0, 1.0])
        Hh /= np.linalg.norm(Hh)
        sp = np.clip(nx * Hh[0] + ny * Hh[1] + nz * Hh[2], 0, 1) ** 36 * self.spec
        blur = ndi.gaussian_filter(self.hg, 2.2 * k, mode=mode)
        ao = np.clip(1 - 0.30 * np.maximum(blur - self.hg, 0), 0.45, 1.0)
        rng = np.random.default_rng(self.seed + 7)
        grain = ndi.gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), (0.5 * SS * Z, 14 * SS * Z), mode=mode)
        grain /= grain.std() + 1e-6
        mott = ndi.gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), 6 * k, mode=mode)
        mott /= mott.std() + 1e-6
        alb = self.alb * (1 + 0.055 * grain * self.brush + 0.04 * mott)[..., None]
        if self.rust.any():
            vn = ndi.gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), (7 * k, 0.7 * k), mode=mode)
            vn /= vn.std() + 1e-6
            r = np.clip(self.rust * (0.62 + 0.45 * vn), 0, 0.95) * (~self.glass) * (self.a > 0)
            alb = alb * (1 - r[..., None]) + RUST * (0.8 + 0.2 * mott[..., None]) * r[..., None]
        if self.glass.any():
            rows = (np.arange(H) // SS) % 3 == 0 if scan else np.zeros(H, bool)
            scan_k = np.where(rows[:, None], 0.72, 1.0)
            alb = np.where(self.glass[..., None], alb * scan_k[..., None], alb)
            shade = np.where(self.glass, 0.85 + 0.25 * diff / L[2], shade)
        rgb = alb * (shade * ao)[..., None] + (sp * 255 * 0.85)[..., None] + self.emit
        if falloff:
            rgb *= (1 - falloff * np.linspace(0, 1, H))[:, None, None]
        a = self.a
        pre = np.concatenate([np.clip(rgb, 0, 255) * a[..., None], a[..., None] * 255], axis=2)
        pre = pre.reshape(self.h, SS, self.w, SS, 4).mean(axis=(1, 3))
        al = pre[..., 3:4]
        col = np.where(al > 0, pre[..., :3] * 255 / np.maximum(al, 1e-3), 0)
        return Image.fromarray(np.clip(np.concatenate([col, al], axis=2), 0, 255).astype(np.uint8), "RGBA")

    def out(self, shadow=True, **kw):
        """The rendered piece on its own canvas, its drop shadow and halos under it inside the canvas."""
        img = self.render(**kw)
        base = Image.new("RGBA", img.size, (0, 0, 0, 0))
        for (x0, y0, x1, y1), col, reach, k in self.halos:
            g = Image.new("L", img.size, 0)
            e = u(reach * 0.3)
            ImageDraw.Draw(g).rectangle((x0 - e - self.ox, y0 - e - self.oy, x1 + e - self.ox, y1 + e - self.oy), fill=int(255 * k))
            g = g.filter(ImageFilter.GaussianBlur(u(reach * 0.6)))
            lay = Image.new("RGBA", img.size, col + (255,))
            lay.putalpha(g)
            base.alpha_composite(lay)
        if shadow:
            a = img.getchannel("A").filter(ImageFilter.GaussianBlur(u(2.2))).point(lambda v: int(v * 0.62))
            sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
            sh.paste(Image.new("RGBA", img.size, (0, 0, 0, 255)), (int(u(1.4)), int(u(2.2))), a)
            base.alpha_composite(sh)
        base.alpha_composite(img)
        return base


def canvas(x0, y0, x1, y1, seed, open_=""):
    """A Plate over x0..x1, y0..y1 dp (the body, grown where a piece reaches past it): PAD round a closed side, OVER
    past an open L, R or B, nothing over an open T.  Returns the plate and the texel of the body's origin, dp (0, 0)."""
    l = OVER if "L" in open_ else PAD
    t = 0 if "T" in open_ else PAD
    r = OVER if "R" in open_ else PAD
    b = OVER if "B" in open_ else PAD
    P = Plate(u(x0 - l), u(y0 - t), u(x1 + r), u(y1 + b), seed)
    return P, (int(round(-P.ox)), int(round(-P.oy)))      # the body's origin is always dp (0, 0)


def role_colour(role, S, dim=False, colours=None):
    if colours and role in colours:
        c = colours[role]
    else:
        c = {"ink": S["glyph"], "accent": S["accent_hi"], "red": (198, 36, 28), "white": (238, 238, 232), "gold": GOLD,
             "green": (84, 200, 84), "dark": (40, 42, 46), "steel": S["lip"]}[role]
    if dim:
        g = sum(c) / 3
        c = tuple(int(g * 0.38 + 22) for _ in range(3))
    return c


# ------------------------------------------------------------------------------------------------ outlines
CORNERS = {"TL": ((0, 1), (1, 0)), "TR": ((-1, 0), (0, 1)), "BR": ((0, -1), (-1, 0)), "BL": ((1, 0), (0, -1))}


def step_pts(kind, c, s):
    (cx, cy), (ix, iy), (ox, oy) = c, CORNERS[kind][0], CORNERS[kind][1]
    if s <= 0:
        return [(cx, cy)]
    h = s / 2
    return [(cx + s * ix, cy + s * iy), (cx + s * ix + h * ox, cy + s * iy + h * oy),
            (cx + h * ix + h * ox, cy + h * iy + h * oy), (cx + h * ix + s * ox, cy + h * iy + s * oy),
            (cx + s * ox, cy + s * oy)]


def gla_corner(kind, xy, s, how):
    """The GLA cuts every corner its own way: a long diagonal, a bite, a square nick, a short cut and a nick."""
    (cx, cy), (ix, iy), (ox, oy) = xy, CORNERS[kind][0], CORNERS[kind][1]
    if how == 0:
        return [(cx + s * 1.25 * ix, cy + s * 1.25 * iy), (cx + s * 0.7 * ox, cy + s * 0.7 * oy)]
    if how == 1:
        q = s * 0.5
        return [(cx + s * ix, cy + s * iy), (cx + s * ix + q * ox, cy + s * iy + q * oy),
                (cx + q * ix + s * 0.75 * ox, cy + q * iy + s * 0.75 * oy), (cx + s * 0.75 * ox, cy + s * 0.75 * oy)]
    if how == 2:
        q = s * 0.45
        return [(cx + q * ix, cy + q * iy), (cx + q * ix + q * ox, cy + q * iy + q * oy), (cx + q * ox, cy + q * oy)]
    return [(cx + s * 0.5 * ix, cy + s * 0.5 * iy), (cx + s * 0.22 * ix + s * 0.3 * ox, cy + s * 0.22 * iy + s * 0.3 * oy),
            (cx + s * 0.8 * ox, cy + s * 0.8 * oy)]


def outline(side, x0, y0, x1, y1, c, open_="", seed=0, cuts=None, square=""):
    """A box's silhouette in its side's language (texels).  open_ lists the screen edges it stands on (T, B, L, R): the
    corners there stay square.  c is the corner size; cuts overrides one corner; square lists corners left square."""
    pts = []
    hows = list(np.random.default_rng(seed).permutation(4))
    for i, (kind, xy) in enumerate((("TL", (x0, y0)), ("TR", (x1, y0)), ("BR", (x1, y1)), ("BL", (x0, y1)))):
        flush = any(e in open_ for e in kind) or kind in square
        s = 0 if flush else (cuts[kind] if cuts and kind in cuts else c)
        if s <= 0:
            pts.append(xy)
        elif side == "usa":
            (cx, cy), (ix, iy), (ox, oy) = xy, CORNERS[kind][0], CORNERS[kind][1]
            pts += [(cx + s * ix, cy + s * iy), (cx + s * ox, cy + s * oy)]
        elif side == "china":
            pts += step_pts(kind, xy, s)
        else:
            pts += gla_corner(kind, xy, s, hows[i])
    return pts


def well_outline(side, x0, y0, x1, y1, seed=0):
    """A key's glass well, cut in the side's own silhouette so a single key tells the side apart."""
    m = min(x1 - x0, y1 - y0)
    if side == "usa":
        return outline("usa", x0, y0, x1, y1, m * 0.2, cuts={"TR": m * 0.08, "BL": m * 0.08})
    if side == "china":
        return outline("china", x0, y0, x1, y1, m * 0.2)
    return outline("gla", x0, y0, x1, y1, m * 0.27, seed=seed + 3)


def eave_end_top(xc, y, e, rise, out):
    return [(xc - out * e, y), (xc - out * e * 0.35, y - rise * 0.16), (xc + out * e * 0.1, y - rise * 0.52),
            (xc + out * e * 0.5, y - rise), (xc + out * e * 0.26, y - rise * 0.42), (xc + out * e * 0.04, y + e * 0.1),
            (xc, y + e * 0.4)]


def eave_end_bottom(xc, y, e, rise, out):
    return [(xc, y - rise - e * 0.45), (xc + out * e * 0.5, y - rise), (xc + out * e * 0.1, y - rise * 0.5),
            (xc - out * e * 0.35, y - rise * 0.14), (xc - out * e, y)]


EAVE_E, EAVE_R = 24, 13     # dp: China's eave, how far it reaches out and how high its tip flicks


def eave_tip(P, S, x, y):
    P.dome(x, y, u(1.9), 1.1, GOLD, spec=0.95)


def lacquer(P, S, x0, x1, y, h):
    """China's red lacquer: a band with depth, a gloss line along its top and a gold edge each side."""
    P.paint([[(x0, y), (x1, y), (x1, y + h), (x0, y + h)]], S["accent"], spec=0.95)
    P.paint([[(x0, y + h * 0.18), (x1, y + h * 0.18), (x1, y + h * 0.38), (x0, y + h * 0.38)]], (226, 92, 72), spec=0.95)
    P.paint([[(x0, y - u(0.6)), (x1, y - u(0.6)), (x1, y), (x0, y)]], GOLD, spec=0.9)
    P.paint([[(x0, y + h), (x1, y + h), (x1, y + h + u(0.6)), (x0, y + h + u(0.6))]], GOLD, spec=0.9)
    P.hg[P.mask([[(x0, y), (x1, y), (x1, y + h), (x0, y + h)]])] += 0.25


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


# ------------------------------------------------------------------------------------------------ glyphs
def star_pts(cx, cy, r, ri=0.40, rot=-math.pi / 2):
    return [(cx + (r if i % 2 == 0 else r * ri) * math.cos(rot + i * math.pi / 5),
             cy + (r if i % 2 == 0 else r * ri) * math.sin(rot + i * math.pi / 5)) for i in range(10)]


def glyph_layers(kind, n):
    """Each glyph as layers (mask, colour role) in a unit square.  Later layers stand on earlier ones."""
    ims, order = {}, []

    def D(role="ink"):
        if role not in ims:
            ims[role] = Image.new("L", (n, n), 0)
            order.append(role)
        return ImageDraw.Draw(ims[role])

    T = 0.09

    def P(p):
        return (p[0] * n, p[1] * n)

    def line(pts, w=T, role="ink", fill=255):
        d = D(role)
        d.line([P(p) for p in pts], fill=fill, width=max(1, int(w * n)), joint="curve")
        for p in pts:
            r = w * n / 2
            d.ellipse((p[0] * n - r, p[1] * n - r, p[0] * n + r, p[1] * n + r), fill=fill)

    def poly(pts, role="ink", fill=255):
        D(role).polygon([P(p) for p in pts], fill=fill)

    def disc(cx, cy, r, role="ink", fill=255):
        D(role).ellipse(((cx - r) * n, (cy - r) * n, (cx + r) * n, (cy + r) * n), fill=fill)

    def ring(cx, cy, r, w=T, role="ink"):
        disc(cx, cy, r + w / 2, role)
        disc(cx, cy, r - w / 2, role, fill=0)

    def rect(x0, y0, x1, y1, role="ink", fill=255):
        D(role).rectangle((x0 * n, y0 * n, x1 * n, y1 * n), fill=fill)

    def brackets(m=0.06, L=0.22, w=T):
        for cx, cy, sx, sy in ((m, m, 1, 1), (1 - m, m, -1, 1), (1 - m, 1 - m, -1, -1), (m, 1 - m, 1, -1)):
            line([(cx, cy + sy * L), (cx, cy), (cx + sx * L, cy)], w)

    if kind == "menu":            # a louvred plate: three slots, a rivet at each slot's end
        for y in (0.26, 0.5, 0.74):
            line([(0.3, y), (0.84, y)], T * 1.25)
            disc(0.14, y, 0.07)
    elif kind == "alert":
        poly([(0.5, 0.06), (0.95, 0.88), (0.05, 0.88)], "red")
        poly([(0.45, 0.32), (0.55, 0.32), (0.53, 0.62), (0.47, 0.62)], "white")
        disc(0.5, 0.74, 0.055, "white")
    elif kind == "dozer_usa":      # an American dozer side on: blade at the front, cab, stack, the track
        D().rounded_rectangle((0.2 * n, 0.64 * n, 0.92 * n, 0.88 * n), radius=0.12 * n, fill=255)
        for x in (0.32, 0.47, 0.62, 0.77):
            disc(x, 0.76, 0.045, fill=0)
        rect(0.34, 0.44, 0.86, 0.64)
        rect(0.5, 0.2, 0.8, 0.46)
        rect(0.56, 0.26, 0.74, 0.38, fill=0)
        rect(0.38, 0.24, 0.43, 0.44)
        poly([(0.04, 0.42), (0.14, 0.4), (0.18, 0.9), (0.06, 0.92)], "accent")
        line([(0.16, 0.7), (0.36, 0.56)], T * 0.8)
    elif kind == "dozer_china":    # China's dozer: a tall curved blade, a stepped cab, a roof flare
        D().rounded_rectangle((0.24 * n, 0.66 * n, 0.94 * n, 0.9 * n), radius=0.11 * n, fill=255)
        for x in (0.36, 0.5, 0.64, 0.8):
            disc(x, 0.78, 0.045, fill=0)
        rect(0.34, 0.5, 0.9, 0.66)
        rect(0.5, 0.3, 0.86, 0.5)
        poly([(0.44, 0.3), (0.92, 0.3), (0.96, 0.22), (0.4, 0.22)])
        rect(0.58, 0.34, 0.78, 0.44, fill=0)
        D("accent").pieslice((-0.12 * n, 0.32 * n, 0.3 * n, 0.98 * n), 300, 60, fill=255)
        D("accent").pieslice((-0.06 * n, 0.4 * n, 0.22 * n, 0.9 * n), 300, 60, fill=0)
        line([(0.2, 0.72), (0.4, 0.58)], T * 0.8)
    elif kind == "worker_gla":     # a GLA worker with a shovel over the shoulder
        disc(0.42, 0.2, 0.12)
        poly([(0.26, 0.36), (0.58, 0.36), (0.66, 0.62), (0.58, 0.64), (0.56, 0.94), (0.46, 0.94), (0.43, 0.7),
              (0.38, 0.94), (0.28, 0.94), (0.3, 0.62), (0.2, 0.6)])
        line([(0.62, 0.06), (0.9, 0.86)], T * 0.7, "accent")
        poly([(0.82, 0.74), (0.98, 0.7), (0.96, 0.98), (0.86, 0.98)], "accent")
        poly([(0.22, 0.12), (0.62, 0.12), (0.56, 0.06), (0.3, 0.05)])
    elif kind == "infantry":
        disc(0.5, 0.36, 0.15)
        D().pieslice((0.3 * n, 0.14 * n, 0.7 * n, 0.5 * n), 180, 360, fill=255)
        poly([(0.26, 0.24), (0.74, 0.24), (0.76, 0.32), (0.24, 0.32)])
        poly([(0.16, 0.92), (0.24, 0.62), (0.76, 0.62), (0.84, 0.92)])
        line([(0.3, 0.88), (0.86, 0.5)], T * 0.6, fill=0)
        line([(0.32, 0.86), (0.88, 0.47)], T * 0.4, "accent")
    elif kind == "vehicle":
        D().rounded_rectangle((0.08 * n, 0.6 * n, 0.92 * n, 0.84 * n), radius=0.12 * n, fill=255)
        for x in (0.22, 0.4, 0.58, 0.76):
            disc(x, 0.72, 0.055, fill=0)
        poly([(0.16, 0.6), (0.24, 0.46), (0.8, 0.46), (0.86, 0.6)])
        D().rounded_rectangle((0.34 * n, 0.3 * n, 0.62 * n, 0.48 * n), radius=0.05 * n, fill=255)
        line([(0.6, 0.38), (0.95, 0.33)], T * 0.65)
    elif kind == "aircraft":
        half = [(0.5, 0.06), (0.56, 0.16), (0.57, 0.38), (0.94, 0.6), (0.94, 0.68), (0.57, 0.6), (0.56, 0.78), (0.7, 0.88),
                (0.7, 0.94), (0.5, 0.88)]
        poly(half + [(1 - x, y) for x, y in reversed(half[1:-1])])
    elif kind == "army":          # every unit at once: brackets round a squad of three
        brackets()
        for cx, cy in ((0.5, 0.36), (0.34, 0.64), (0.66, 0.64)):
            poly([(cx, cy - 0.12), (cx + 0.11, cy), (cx, cy + 0.12), (cx - 0.11, cy)], "accent")
    elif kind == "general":
        line([(0.08, 0.84), (0.5, 0.66), (0.92, 0.84)], T * 1.1)
        poly(star_pts(0.2, 0.54, 0.15))
        poly(star_pts(0.8, 0.54, 0.15))
        poly(star_pts(0.5, 0.36, 0.21))
    elif kind == "powers":        # a finned bomb falling onto a target ring on the ground
        D().ellipse((0.06 * n, 0.68 * n, 0.94 * n, 0.98 * n), fill=255)
        D().ellipse((0.06 * n + T * n, 0.68 * n + T * n, 0.94 * n - T * n, 0.98 * n - T * n), fill=0)
        D().ellipse((0.36 * n, 0.77 * n, 0.64 * n, 0.89 * n), fill=255)
        D("accent").ellipse((0.36 * n, 0.14 * n, 0.64 * n, 0.62 * n), fill=255)
        poly([(0.36, 0.22), (0.24, 0.02), (0.4, 0.1)], "accent")
        poly([(0.64, 0.22), (0.76, 0.02), (0.6, 0.1)], "accent")
        rect(0.46, 0.0, 0.54, 0.18, "accent")
    elif kind == "attack":        # attack-move: a sight with an arrow driving into it
        ring(0.6, 0.4, 0.24)
        for a in range(4):
            ang = a * math.pi / 2
            line([(0.6 + 0.3 * math.cos(ang), 0.4 + 0.3 * math.sin(ang)), (0.6 + 0.42 * math.cos(ang), 0.4 + 0.42 * math.sin(ang))], T * 0.8)
        disc(0.6, 0.4, 0.06, "red")
        line([(0.08, 0.92), (0.36, 0.64)], T * 1.15, "accent")
        poly([(0.47, 0.53), (0.24, 0.58), (0.42, 0.76)], "accent")
    elif kind == "guard":
        sh = [(0.5, 0.06), (0.88, 0.2), (0.84, 0.56), (0.5, 0.94), (0.16, 0.56), (0.12, 0.2)]
        poly(sh)
        poly([(0.5, 0.18), (0.76, 0.27), (0.73, 0.54), (0.5, 0.8), (0.27, 0.54), (0.24, 0.27)], fill=0)
        line([(0.32, 0.56), (0.5, 0.42), (0.68, 0.56)], T, "accent")
        line([(0.32, 0.4), (0.5, 0.26), (0.68, 0.4)], T, "accent")
    elif kind == "stop":          # a red octagon sign with a white bar
        oc = [(0.5 + 0.46 * math.cos(math.pi / 8 + i * math.pi / 4), 0.5 + 0.46 * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
        poly(oc, "white")
        oc2 = [(0.5 + 0.39 * math.cos(math.pi / 8 + i * math.pi / 4), 0.5 + 0.39 * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
        poly(oc2, "red")
        rect(0.27, 0.43, 0.73, 0.57, "white2")
    elif kind == "flash":         # a flashbang: the grenade and its burst
        D().rounded_rectangle((0.34 * n, 0.4 * n, 0.66 * n, 0.92 * n), radius=0.08 * n, fill=255)
        rect(0.38, 0.32, 0.62, 0.42)
        line([(0.62, 0.36), (0.74, 0.28)], T * 0.6)
        for i in range(7):
            a = -math.pi * 0.95 + i * math.pi * 0.15
            line([(0.5 + 0.26 * math.cos(a), 0.3 + 0.26 * math.sin(a)), (0.5 + 0.44 * math.cos(a), 0.3 + 0.44 * math.sin(a))], T * 0.6, "gold")
    elif kind == "capture":       # a building, a hooked arrow going in at its door
        poly([(0.34, 0.3), (0.94, 0.3), (0.94, 0.94), (0.34, 0.94)])
        poly([(0.28, 0.3), (0.64, 0.08), (1.0, 0.3)])
        rect(0.56, 0.6, 0.74, 0.94, fill=0)
        line([(0.04, 0.5), (0.2, 0.76), (0.5, 0.76)], T * 0.9, "accent")
        poly([(0.62, 0.76), (0.46, 0.62), (0.46, 0.9)], "accent")
    elif kind == "trap":          # a booby trap: a charge, a wire, a spark
        D().rounded_rectangle((0.3 * n, 0.44 * n, 0.82 * n, 0.9 * n), radius=0.1 * n, fill=255)
        rect(0.36, 0.56, 0.76, 0.62, fill=0)
        rect(0.36, 0.72, 0.76, 0.78, fill=0)
        line([(0.56, 0.44), (0.5, 0.24), (0.26, 0.2), (0.12, 0.34)], T * 0.55)
        for i in range(5):
            a = i * 2 * math.pi / 5
            line([(0.12, 0.34), (0.12 + 0.12 * math.cos(a), 0.34 + 0.12 * math.sin(a))], T * 0.5, "gold")
    elif kind == "evac":          # everyone out: a hull, a soldier stepping down, the way out
        poly([(0.04, 0.4), (0.6, 0.4), (0.66, 0.5), (0.66, 0.82), (0.04, 0.82)])
        rect(0.4, 0.48, 0.6, 0.82, fill=0)
        disc(0.8, 0.36, 0.08, "accent")
        poly([(0.72, 0.48), (0.88, 0.48), (0.92, 0.7), (0.86, 0.94), (0.78, 0.94), (0.8, 0.72), (0.72, 0.7)], "accent")
        disc(0.16, 0.88, 0.06)
        disc(0.5, 0.88, 0.06)
    elif kind == "release":       # let the selection go: open brackets, a slash through the middle
        brackets(L=0.2)
        line([(0.3, 0.7), (0.7, 0.3)], T * 1.2, "red")
    elif kind == "rally":         # a rally point: a pin and its dotted way
        disc(0.66, 0.3, 0.2)
        poly([(0.5, 0.4), (0.82, 0.4), (0.66, 0.76)])
        disc(0.66, 0.3, 0.08, fill=0)
        for x, y in ((0.12, 0.88), (0.26, 0.82), (0.4, 0.8), (0.54, 0.84)):
            disc(x, y, 0.05, "accent")
    elif kind == "place":         # set it down: a footprint and a check
        poly([(0.5, 0.42), (0.94, 0.66), (0.5, 0.9), (0.06, 0.66)])
        poly([(0.5, 0.52), (0.76, 0.66), (0.5, 0.8), (0.24, 0.66)], fill=0)
        line([(0.22, 0.24), (0.4, 0.4), (0.78, 0.04)], T * 1.3, "green")
    elif kind == "force":         # force fire: a sight on the spot itself, a burst at its middle
        ring(0.5, 0.5, 0.3)
        for a in range(4):
            ang = a * math.pi / 2 + math.pi / 4
            line([(0.5 + 0.36 * math.cos(ang), 0.5 + 0.36 * math.sin(ang)), (0.5 + 0.47 * math.cos(ang), 0.5 + 0.47 * math.sin(ang))], T * 0.8)
        poly(star_pts(0.5, 0.5, 0.17), "red")
    elif kind == "route":         # waypoints: three markers on the units' way, the line between them
        line([(0.14, 0.82), (0.44, 0.52), (0.62, 0.7), (0.86, 0.22)], T * 0.7, "accent")
        for x, y in ((0.14, 0.82), (0.44, 0.52), (0.62, 0.7)):
            disc(x, y, 0.08)
        poly([(0.86, 0.06), (0.86, 0.36), (0.8, 0.36), (0.8, 0.06)])
        poly([(0.86, 0.06), (0.98, 0.12), (0.86, 0.18)], "red")
    elif kind == "cancel":
        line([(0.2, 0.2), (0.8, 0.8)], T * 1.4)
        line([(0.8, 0.2), (0.2, 0.8)], T * 1.4)
        disc(0.5, 0.5, 0.08, "steel")
    elif kind == "slide":         # the drawer goes back to the right
        for x in (0.2, 0.5):
            line([(x, 0.2), (x + 0.28, 0.5), (x, 0.8)], T * 1.3)
    elif kind == "page":
        line([(0.32, 0.14), (0.68, 0.5), (0.32, 0.86)], T * 1.5)
    elif kind == "chat":          # a field radio, its whip aerial up and the handset hooked on its side
        D().rounded_rectangle((0.1 * n, 0.36 * n, 0.66 * n, 0.92 * n), radius=0.07 * n, fill=255)
        line([(0.56, 0.38), (0.72, 0.06)], T * 0.8)
        for y in (0.5, 0.6, 0.7):
            rect(0.18, y, 0.44, y + 0.045, fill=0)
        disc(0.54, 0.8, 0.06, fill=0)
        D("accent").rounded_rectangle((0.72 * n, 0.4 * n, 0.9 * n, 0.9 * n), radius=0.07 * n, fill=255)
        rect(0.66, 0.54, 0.72, 0.62)
    elif kind == "beacon":        # a flare burning on its stake
        star = star_pts(0.5, 0.3, 0.28, 0.42, rot=-math.pi / 2)
        poly(star, "red")
        disc(0.5, 0.3, 0.1, "white")
        poly([(0.43, 0.5), (0.57, 0.5), (0.55, 0.86), (0.45, 0.86)])
        rect(0.26, 0.86, 0.74, 0.95)
    elif kind == "link":          # an arrow from the needed building to the lock
        poly([(0.04, 0.5), (0.42, 0.14), (0.42, 0.36), (0.96, 0.36), (0.96, 0.64), (0.42, 0.64), (0.42, 0.86)], "red")
    elif kind == "drum":          # economy: an oil drum with a coin
        D().rounded_rectangle((0.14 * n, 0.12 * n, 0.62 * n, 0.92 * n), radius=0.06 * n, fill=255)
        for y in (0.34, 0.66):
            rect(0.14, y, 0.62, y + 0.05, fill=0)
        disc(0.74, 0.7, 0.2, "gold")
        disc(0.74, 0.7, 0.12, "gold", fill=0)
        disc(0.74, 0.7, 0.07, "gold")
    elif kind == "barracks":      # army: a barracks hut, its door and a rifle on the wall
        poly([(0.04, 0.44), (0.5, 0.12), (0.96, 0.44)])
        rect(0.12, 0.44, 0.88, 0.92)
        rect(0.42, 0.6, 0.58, 0.92, fill=0)
        line([(0.18, 0.84), (0.36, 0.52)], T * 0.55, "accent")
        line([(0.64, 0.52), (0.82, 0.84)], T * 0.55, "accent")
    elif kind == "turret":        # defence: a dome turret on a base, its gun out
        rect(0.1, 0.72, 0.9, 0.92)
        D().pieslice((0.18 * n, 0.36 * n, 0.82 * n, 1.0 * n), 180, 360, fill=255)
        rect(0.18, 0.66, 0.82, 0.72)
        line([(0.58, 0.48), (0.96, 0.24)], T * 1.1, "accent")
    elif kind == "lock":
        ring(0.5, 0.38, 0.19, T * 1.2)
        rect(0.18, 0.4, 0.82, 0.92)
        disc(0.5, 0.6, 0.07, fill=0)
        rect(0.47, 0.6, 0.53, 0.78, fill=0)
    elif kind == "detector":      # clear mines: a detector ring on its pole over a mine
        ring(0.38, 0.62, 0.2, T * 0.9)
        line([(0.5, 0.48), (0.92, 0.08)], T * 0.8)
        D("red").pieslice((0.5 * n, 0.62 * n, 0.98 * n, 1.06 * n), 180, 360, fill=255)
    elif kind == "shield":        # armour
        poly([(0.5, 0.06), (0.88, 0.2), (0.84, 0.56), (0.5, 0.94), (0.16, 0.56), (0.12, 0.2)])
        poly([(0.5, 0.2), (0.74, 0.29), (0.71, 0.54), (0.5, 0.78)], fill=0)
    elif kind == "speed":
        for x in (0.18, 0.48):
            line([(x, 0.18), (x + 0.3, 0.5), (x, 0.82)], T * 1.2)
    elif kind == "range":         # range: rings spreading from a point
        disc(0.12, 0.88, 0.08)
        for r in (0.36, 0.58, 0.8):
            D().arc(((0.12 - r) * n, (0.88 - r) * n, (0.12 + r) * n, (0.88 + r) * n), 270, 360, fill=255, width=int(T * n))
    elif kind == "shell":         # damage: a shell standing on its base
        poly([(0.38, 0.3), (0.5, 0.06), (0.62, 0.3), (0.62, 0.84), (0.38, 0.84)])
        rect(0.34, 0.84, 0.66, 0.94, "accent")
    elif kind == "bolt":
        poly([(0.62, 0.02), (0.18, 0.56), (0.46, 0.56), (0.34, 0.98), (0.84, 0.4), (0.56, 0.4), (0.7, 0.02)], "gold")
    elif kind == "plus":
        line([(0.5, 0.16), (0.5, 0.84)], T * 1.5)
        line([(0.16, 0.5), (0.84, 0.5)], T * 1.5)
    elif kind == "add":           # Shift: one more onto the two already taken, the plus over them
        for cx in (0.2, 0.44):
            disc(cx, 0.6, 0.08)
            poly([(cx - 0.11, 0.9), (cx - 0.08, 0.72), (cx + 0.08, 0.72), (cx + 0.11, 0.9)])
        line([(0.74, 0.12), (0.74, 0.56)], T * 1.4, "accent")
        line([(0.52, 0.34), (0.96, 0.34)], T * 1.4, "accent")
    elif kind == "camera":        # the camera's spring: a field camera on its head, up for in, the turn round it
        D().rounded_rectangle((0.2 * n, 0.36 * n, 0.68 * n, 0.68 * n), radius=0.05 * n, fill=255)
        poly([(0.68, 0.44), (0.82, 0.38), (0.82, 0.66), (0.68, 0.6)])
        ring(0.42, 0.52, 0.09, T * 0.7)
        rect(0.4, 0.68, 0.48, 0.78)
        poly([(0.44, 0.02), (0.58, 0.2), (0.3, 0.2)], "accent")
        D("accent").arc((0.06 * n, 0.66 * n, 0.82 * n, 1.06 * n), 200, 340, fill=255, width=int(T * 0.8 * n))
        poly([(0.04, 0.84), (0.16, 0.74), (0.18, 0.92)], "accent")
        poly([(0.84, 0.84), (0.72, 0.74), (0.7, 0.92)], "accent")
    elif kind == "structure":     # a structure's armour: a blockhouse
        rect(0.1, 0.4, 0.9, 0.92)
        poly([(0.06, 0.42), (0.2, 0.2), (0.8, 0.2), (0.94, 0.42)])
        rect(0.4, 0.62, 0.6, 0.92, fill=0)
        rect(0.18, 0.5, 0.32, 0.6, fill=0)
        rect(0.68, 0.5, 0.82, 0.6, fill=0)
    elif kind == "follow":        # follow: a camera with its two reels
        ring(0.3, 0.26, 0.12, T * 0.9)
        ring(0.6, 0.26, 0.12, T * 0.9)
        D().rounded_rectangle((0.08 * n, 0.42 * n, 0.7 * n, 0.82 * n), radius=0.06 * n, fill=255)
        poly([(0.7, 0.56), (0.94, 0.42), (0.94, 0.82), (0.7, 0.68)], "accent")
    elif kind == "selectall":     # every one of this kind: brackets round three of the same
        brackets(L=0.2)
        for cx in (0.3, 0.5, 0.7):
            disc(cx, 0.44, 0.08, "accent")
            poly([(cx - 0.1, 0.72), (cx - 0.07, 0.56), (cx + 0.07, 0.56), (cx + 0.1, 0.72)], "accent")
    elif kind == "cannon":        # a tank gun side on: breech, long barrel, muzzle brake, the mount
        rect(0.04, 0.32, 0.32, 0.68)
        rect(0.32, 0.44, 0.86, 0.56)
        rect(0.84, 0.38, 0.96, 0.62, "accent")
        rect(0.12, 0.68, 0.26, 0.84)
        rect(0.08, 0.4, 0.28, 0.46, fill=0)
    elif kind == "gun":           # a machine gun: stock, receiver, ammunition box, barrel with its jacket
        poly([(0.02, 0.4), (0.22, 0.42), (0.22, 0.56), (0.06, 0.64)])
        rect(0.22, 0.38, 0.6, 0.56)
        rect(0.6, 0.43, 0.94, 0.5)
        for x in (0.64, 0.72, 0.8):
            rect(x, 0.41, x + 0.04, 0.52, fill=0)
        rect(0.34, 0.56, 0.5, 0.74, "accent")
        poly([(0.22, 0.56), (0.3, 0.56), (0.26, 0.76), (0.18, 0.76)])
    elif kind == "missile":       # a missile in flight: body, nose, fins, its flame
        rect(0.2, 0.43, 0.76, 0.57)
        poly([(0.76, 0.43), (0.96, 0.5), (0.76, 0.57)])
        poly([(0.2, 0.43), (0.1, 0.28), (0.3, 0.28), (0.4, 0.43)], "accent")
        poly([(0.2, 0.57), (0.1, 0.72), (0.3, 0.72), (0.4, 0.57)], "accent")
        poly([(0.2, 0.46), (0.02, 0.5), (0.2, 0.54)], "red")
    elif kind == "tick":
        line([(0.16, 0.52), (0.42, 0.76), (0.86, 0.22)], T * 1.7, "white")
    elif kind == "build":         # a tower crane: lattice mast, lattice jib, counterweight, hook on its cable
        for x in (0.24, 0.36):
            line([(x, 0.18), (x, 0.94)], T * 0.55)
        for i in range(5):
            y = 0.24 + i * 0.14
            line([(0.24, y), (0.36, y + 0.14)], T * 0.4)
        line([(0.06, 0.18), (0.96, 0.18)], T * 0.6)
        line([(0.36, 0.28), (0.96, 0.28)], T * 0.45)
        for i in range(6):
            x = 0.36 + i * 0.1
            line([(x, 0.28), (x + 0.1, 0.18)], T * 0.35)
        line([(0.3, 0.04), (0.3, 0.18)], T * 0.55)
        line([(0.3, 0.04), (0.92, 0.18)], T * 0.3)
        line([(0.3, 0.04), (0.08, 0.18)], T * 0.3)
        rect(0.04, 0.2, 0.18, 0.32, "accent")
        line([(0.8, 0.28), (0.8, 0.64)], T * 0.3)
        D("accent").arc((0.72 * n, 0.6 * n, 0.9 * n, 0.8 * n), 330, 220, fill=255, width=int(T * 0.75 * n))
        rect(0.12, 0.9, 0.48, 0.96)
    elif kind == "sun":           # the match clock's day: a disc and eight short rays
        disc(0.5, 0.5, 0.24, "gold")
        for k in range(8):
            a = k * math.pi / 4
            line([(0.5 + 0.34 * math.cos(a), 0.5 + 0.34 * math.sin(a)), (0.5 + 0.46 * math.cos(a), 0.5 + 0.46 * math.sin(a))], T * 1.1,
                 "gold")
    elif kind == "moon":          # night: a crescent
        disc(0.5, 0.5, 0.44)
        D().ellipse((0.30 * n, -0.08 * n, 1.12 * n, 0.74 * n), fill=0)
    elif kind == "bloodmoon":     # a Blood Moon: the full disc with its craters cut, so it reads apart from the crescent
        disc(0.5, 0.5, 0.46, "red")
        for x, y, r in ((0.36, 0.38, 0.10), (0.66, 0.56, 0.08), (0.46, 0.74, 0.06), (0.64, 0.26, 0.05)):
            disc(x, y, r, "red", fill=0)
    elif kind == "skull":         # a boss on the way
        disc(0.5, 0.36, 0.36, "red")
        rect(0.28, 0.5, 0.72, 0.92, "red")
        for x in (0.36, 0.64):
            disc(x, 0.4, 0.1, "red", fill=0)
        poly([(0.5, 0.56), (0.44, 0.68), (0.56, 0.68)], "red", fill=0)
        for x in (0.41, 0.59):
            rect(x - 0.025, 0.78, x + 0.025, 0.92, "red", fill=0)
    elif kind == "wave":          # the next wave with no gate named: three chevrons coming on
        for y in (0.22, 0.48, 0.74):
            line([(0.16, y + 0.16), (0.5, y - 0.08), (0.84, y + 0.16)], T * 1.3, "gold")
    elif kind.startswith("gatearrow"):    # the gate the wave gathers at: 0 north (the radar's up), clockwise in eighths
        a = int(kind[9:]) * math.pi / 4
        pts = [(0.0, -0.46), (0.26, -0.1), (0.09, -0.1), (0.09, 0.42), (-0.09, 0.42), (-0.09, -0.1), (-0.26, -0.1)]
        poly([(0.5 + x * math.cos(a) - y * math.sin(a), 0.5 + x * math.sin(a) + y * math.cos(a)) for x, y in pts], "gold")
    else:
        raise KeyError(kind)
    return [(ims[r], r.rstrip("2")) for r in order]


def worker_glyph(side):
    return {"usa": "dozer_usa", "china": "dozer_china", "gla": "worker_gla"}[side]


# ------------------------------------------------------------------------------------------------ keys
def frame(P, side, r, seed, state="n", cuts=None, square=""):
    """A key's frame in its side's build, without the glass."""
    S = SIDES[side]
    x0, y0, x1, y1 = r
    c = min(x1 - x0, y1 - y0) * 0.2
    k = 0.66 if state == "dim" else 1.0
    shell = outline(side, x0, y0, x1, y1, c, seed=seed, cuts=cuts, square=square)
    if side == "china":   # three square terraces
        P.tier([shell], 1.4, 0.7, tuple(v * k for v in S["flange"]), spec=0.2)
        P.tier([outline(side, x0 + u(1.6), y0 + u(1.6), x1 - u(1.6), y1 - u(1.6), c * 0.8, seed=seed, cuts=cuts, square=square)], 1.2, 0.6,
               tuple(v * k for v in S["steel"]), spec=0.35)
        P.tier([outline(side, x0 + u(3), y0 + u(3), x1 - u(3), y1 - u(3), c * 0.6, seed=seed, cuts=cuts, square=square)], 0.9, 0.5,
               tuple(v * k for v in S["lip"]), spec=0.45)
    elif side == "usa":
        P.tier([shell], 2.0, 1.3, tuple(v * k for v in S["flange"]), spec=0.25)
        P.tier([outline(side, x0 + u(1.8), y0 + u(1.8), x1 - u(1.8), y1 - u(1.8), c * 0.8, cuts=cuts, square=square)], 1.6, 1.0,
               tuple(v * k for v in S["steel"]), spec=0.6)
    else:
        P.tier([shell], 2.0, 1.2, tuple(v * k for v in S["flange"]), spec=0.2)
        P.tier([outline(side, x0 + u(1.9), y0 + u(1.9), x1 - u(1.9), y1 - u(1.9), c * 0.8, seed=seed, cuts=cuts, square=square)], 1.4, 0.8,
               tuple(v * k for v in S["steel"]), spec=0.3)
    return shell


def fittings(P, side, r, face, seed, band=0):
    """The small things fixed to a key's frame, kept off the glass and out of the word band's middle."""
    S = SIDES[side]
    x0, y0, x1, y1 = r
    rng = np.random.default_rng(seed + 5)
    if side == "usa":
        yb = y1 - u(4) if not band else y1 - band / 2 - u(2)
        P.nut(x0 + u(4), yb, u(1.6), 8, 0.9, S["stud"], rot=math.pi / 8)
        P.nut(x1 - u(4), yb, u(1.6), 8, 0.9, S["stud"], rot=math.pi / 8)
        P.paint([box(face[0] + u(6), y0 + u(1.9), face[2] - u(6), y0 + u(2.5))], (36, 40, 48))   # a panel seam over the glass
    elif side == "china":
        n = max(2, int((x1 - x0) / u(11)))
        for i in range(n):
            P.dome(x0 + u(7) + (x1 - x0 - u(14)) * i / (n - 1), y0 + u(1.9), u(0.95), 0.7, S["stud"], spec=0.9)
        for x in (x0 + u(1.0), x1 - u(2.6)):     # red lacquer down both side bezels, gold edged
            ya, yb = face[1] + u(4), face[3] - u(4)
            P.paint([box(x, ya, x + u(1.6), yb)], S["accent"], spec=0.95)
            P.paint([box(x + u(1.6), ya, x + u(2.0), yb)], GOLD, spec=0.9)
    else:
        # a crooked patch welded over one lower corner, an odd bolt up the other side, rust running from it
        left = rng.random() < 0.5
        cx = x0 + u(6) if left else x1 - u(6)
        cy = y1 - u(5)
        a = rng.uniform(-0.3, 0.3)
        pw, ph = u(rng.uniform(7, 9)), u(rng.uniform(4.5, 6))
        pts = [(cx + dx * math.cos(a) - dy * math.sin(a), cy + dx * math.sin(a) + dy * math.cos(a))
               for dx, dy in ((-pw / 2, -ph / 2), (pw / 2, -ph / 2), (pw / 2, ph / 2), (-pw / 2, ph / 2))]
        P.tier([pts], 0.7, 0.35, tuple(c * 0.84 for c in S["steel"]), spec=0.25)
        for i in (0, 1):
            P.weld(pts[i], pts[i + 1], r=u(0.55))
        bx = x1 - u(4.2) if left else x0 + u(4.2)
        by = y0 + u(4.2)
        P.nut(bx, by, u(1.5), 6, 0.9, S["stud"], rot=rng.uniform(0, 1))
        P.streak(bx, by + u(1.5), u(14), u(1.2), 0.8)
        P.streak(cx, cy + ph / 2, u(6), u(2.5), 0.6)


STATE = {"": "n", "L": "lit", "I": "dim", "R": "alert", "G": "gold", "S": "n", "K": "lit"}
HOLD_MARK = 6       # dp: the legs of the solid corner a type key wears where a held finger takes every one of its kind


def key(side, w, h, glyph=None, state="", seed=0, band=0, cuts=None, square="", gsize=0.7, hazard=False, ribbon=False,
        crisp=False, held=False, label=False):
    """One key at its own size: frame, the glass well cut in the side's silhouette, a glyph struck in, a band under
    the glass for the code's word.  Returns the piece, its body origin and the well's polygon in body dp.  A crisp
    lit key keeps its light inside the frame: no halo behind it, a harder ring round the glass instead.  K is a key
    latched down: crisp lit, a lit bar along its head.  Held: a lit corner in the glass's foot right, the mark of a
    key a held finger does more with."""
    side_s = side
    S = SIDES[side]
    st = STATE[state]
    crisp = crisp or state == "K"
    P, at = canvas(0, 0, w, h, seed)
    r = (0, 0, u(w), u(h))
    fi = u(4)
    face = (fi, fi, u(w) - fi, u(h) - fi - u(band))
    if st == "lit" and not crisp:
        P.halo(r, S["lit"], 5, 0.55)
    elif st == "alert":
        P.halo(r, (255, 60, 40), 6, 0.8)
    elif st == "gold":
        P.halo(r, GOLD, 6, 0.7)
    frame(P, side_s, r, seed, st, cuts=cuts, square=square)
    poly = well_outline(side_s, *face, seed=seed)
    glass = S["glass_lit"] if st == "lit" else tuple(int(v * 0.7) for v in S["glass"]) if st == "dim" else S["glass"]
    wm = P.tier([poly], -2.2, 0.8, glass, spec=0.5, brush=0.0, glass=True)
    if st == "lit" and crisp:
        P.rim(wm, S["lit"], 1.2, 2.0)
    elif st == "lit":
        P.rim(wm, S["lit"], 0.95, 1.2)
        P.glow(wm, S["lit"], 0.22, reach=3.0, base=0.0)
        cxm = (face[0] + face[2]) / 2     # an engraved notch over the glass, lit
        notch = [(cxm - u(3), u(0.6)), (cxm + u(3), u(0.6)), (cxm, u(3.4))]
        P.paint([notch], S["lit"], spec=0.2)
        P.emit[P.mask([notch])] += np.array(S["lit"], np.float32) * 0.8
    elif st == "alert":
        P.rim(wm, (255, 70, 50), 0.95, 1.4)
    elif st == "gold":
        P.rim(wm, GOLD, 0.9, 1.4)
    if st != "dim" and not label:
        fittings(P, side_s, r, face, seed, u(band))
    if label and band:      # a dark sunk well across the band for the code's figure; charged, a gold lamp in it
        lx0, ly0, lx1, ly1 = face[0] + u(1), face[3] + u(1.5), face[2] - u(1), u(h) - fi
        P.tier([box(lx0, ly0, lx1, ly1)], -1.4, 0.4, LABEL_WELL, spec=0.2, brush=0.0)
        if st == "gold":
            cx, cy, rr = (lx0 + lx1) / 2, (ly0 + ly1) / 2, (ly1 - ly0) * 0.34
            P.dome(cx, cy, rr, 0.8, GOLD, spec=1.0)
            P.emit[P.mask([[(cx - rr, cy - rr), (cx + rr, cy - rr), (cx + rr, cy + rr), (cx - rr, cy + rr)]])] += \
                np.array(GOLD, np.float32) * 0.5
    if state == "K":         # latched: a solid bar across the glass's foot, far from armed's thin rim and head notch
        bar = P.mask([box(face[0] + u(6), face[3] - u(5.5), face[2] - u(6), face[3] - u(2.5))])
        P.glass[bar] = False
        P.alb[bar] = GOLD
        P.emit[bar] += np.array(GOLD, np.float32) * 0.9
    if held and st != "dim":
        # a whole solid triangle, moved in from the corner until the side's cut well holds all of it, flat (no scan)
        inner = ndi.binary_erosion(wm, iterations=max(1, int(SS * K)))
        for inset in range(2, 14):
            x1, y1 = face[2] - u(inset), face[3] - u(inset)
            corner = P.mask([[(x1 - u(HOLD_MARK), y1), (x1, y1), (x1, y1 - u(HOLD_MARK))]])
            if not (corner & ~inner).any():
                break
        P.glass[corner] = False
        col = S["accent_hi"]
        P.alb[corner] = col
        P.emit[corner] += np.array(col, np.float32) * (0.85 if st == "lit" else 0.5)
    if hazard or state == "S":       # GLA: slashes along the top edge of a key that commits
        for i in range(5):
            x = u(8) + i * u(5.5)
            if x + u(7) > u(w) - u(6):
                break
            P.paint([[(x, u(0.8)), (x + u(2.6), u(0.8)), (x + u(5.2), u(3.4)), (x + u(2.6), u(3.4))]], (214, 172, 52), spec=0.3)
    gy = (face[1] + face[3]) / 2
    if ribbon:      # the rank ribbon across the glass's head (the foot is the medallion's): swallowtail ends, plain
        # cloth the code lays the rank's stars on (RankStar), so the medallion's figure is the key's one number
        rx0, rx1, ry0, ry1 = face[0] + u(3), face[2] - u(3), face[1] + u(3), face[1] + u(15)
        n = u(3)
        rib = [(rx0, ry0), (rx1, ry0), (rx1 - n, (ry0 + ry1) / 2), (rx1, ry1), (rx0, ry1), (rx0 + n, (ry0 + ry1) / 2)]
        P.tier([rib], 1.2, 0.5, S["accent"] if st != "dim" else S["flange"], spec=0.5, brush=0.2)
        gy = (ry1 + face[3]) / 2
    if glyph:
        # under a ribbon the glyph takes about 62% of the glass's width (its drawing fills 0.9 of its square), centred
        # in the glass left under the ribbon
        gs = (face[2] - face[0]) * 0.69 if ribbon else min(face[2] - face[0], face[3] - face[1]) * gsize
        gold = {"ink": GOLD, "accent": GOLD} if state == "K" else None       # latched: the glyph struck in gold
        P.emboss(glyph, (face[0] + face[2]) / 2, gy - (u(2.5) if state == "K" else 0), gs * (0.9 if state == "K" else 1.0), S,
                 state="armed" if st == "lit" else st, colours=gold)
    return P.out(), at, poly


def rim_of(img, at, poly, inset=1.2):
    """The frame alone: the piece with its glass window cut out (inset dp inside the well), for over a cameo."""
    m = Image.new("L", img.size, 0)
    cx = sum(p[0] for p in poly) / len(poly)
    cy = sum(p[1] for p in poly) / len(poly)
    pts = []
    for x, y in poly:      # pull every corner toward the centre by inset
        dx, dy = x - cx, y - cy
        ln = math.hypot(dx, dy) or 1
        pts.append((at[0] + x - dx / ln * u(inset), at[1] + y - dy / ln * u(inset)))
    ImageDraw.Draw(m).polygon(pts, fill=255)
    out = img.copy()
    a = np.asarray(out.getchannel("A")).copy()
    a[np.asarray(m) > 0] = 0
    out.putalpha(Image.fromarray(a))
    return out


def well_box(poly):
    xs, ys = [p[0] / K for p in poly], [p[1] / K for p in poly]
    return (round(min(xs), 1), round(min(ys), 1), round(max(xs), 1), round(max(ys), 1))


# ------------------------------------------------------------------------------------------------ the ribbon
POD_LEFT_W, POD_RIGHT_W = 202, 186
POD_KEY_PITCH = 60             # the wide pods' key more: chat after alert (198..254), the beacon before CAM


def pod(side, right, wide=False):
    """A corner pod hanging from the top: square on the screen's top and side, its battlefield corner cut the side's
    way, one recessed floor under its keys.  Wide: a match with other players, a key more each (chat, beacon)."""
    S, s = SIDES[side], CODE_OF[side]
    w = (POD_RIGHT_W if right else POD_LEFT_W) + (POD_KEY_PITCH if wide else 0)
    P, at = canvas(0, 0, w, POD_FOOT, 21 + right + 2 * wide, "TR" if right else "TL")
    y1 = u(POD_FOOT)
    xa, xb = (u(-OVER), u(w)) if not right else (0, u(w + OVER))      # the plate's extent, the screen side open
    if s == "usa":
        c = u(18)
        shape = [(xa, 0), (xb, 0), (xb, y1 - c), (xb - c, y1), (xa, y1)] if not right else \
            [(xa, 0), (xb, 0), (xb, y1), (xa + c, y1), (xa, y1 - c)]
    elif s == "china":
        e, rise = u(EAVE_E), u(EAVE_R)
        shape = ([(xa, 0), (xb, 0)] + eave_end_bottom(xb, y1, e, rise, 1) + [(xa, y1)]) if not right else \
            ([(xa, 0), (xb, 0), (xb, y1)] + list(reversed(eave_end_bottom(xa, y1, e, rise, -1))))
    else:       # one sheet cut short and a second welded under it, stepping down
        shape = [(xa, 0), (xb + u(4), 0), (xb + u(2), y1 - u(22)), (xb - u(10), y1 - u(14)), (xb - u(12), y1 + u(2)),
                 (u(88), y1 + u(2)), (u(80), y1 - u(4)), (xa, y1 - u(4))] if not right else \
            [(xa - u(6), 0), (xb, 0), (xb, y1 + u(3)), (xa + u(70), y1 + u(3)), (xa + u(62), y1 - u(3)), (xa + u(8), y1 - u(3)),
             (xa - u(2), y1 - u(16))]
    P.panel([shape], S, s, 2.6, 6.5)
    kx0, kx1 = (u(-1), u(w - 5)) if not right else (u(5), u(w + 1))
    P.tier([outline(s, kx0, u(2), kx1, u(POD_KEY + 6), u(6), seed=21)], -1.4, 1.0, S["floor"], spec=0.2, brush=0.6)
    if s == "usa":
        P.nut(kx1 + u(4) if not right else kx0 - u(3), y1 - u(8), u(2.0), 8, 1.0, S["stud"], rot=math.pi / 8)
        P.paint([box(kx0, y1 - u(2.2), kx1, y1 - u(1.6))], (30, 34, 40))
    elif s == "china":
        for x in np.arange(kx0 + u(4), kx1, u(9)):
            P.dome(x, y1 - u(3.5), u(1.0), 0.7, S["stud"], spec=0.9)
        eave_tip(P, S, xb + u(EAVE_E) * 0.5 if not right else xa - u(EAVE_E) * 0.5, y1 - u(EAVE_R))
    else:
        if not right:
            P.weld((xb - u(10), y1 - u(14)), (xb - u(12), y1 + u(1)))
            P.weld((u(80), y1 - u(4)), (u(88), y1 + u(1)))
            P.nut(xb - u(2), u(10), u(2.2), 6, 1.0, S["stud"], rot=0.3)
            P.streak(xb - u(2), u(12), u(26), u(1.4))
        else:
            P.weld((xa + u(62), y1 - u(3)), (xa + u(70), y1 + u(2)))
            P.nut(xa + u(2), u(12), u(2.2), 6, 1.0, S["stud"], rot=0.9)
            P.streak(xa + u(2), u(14), u(22), u(1.4))
        P.scratches(30, (xa, 0, xb, y1))
    return P.out(), at


def keel(side):
    """Money hangs from the top's middle; America and China carry the power gauge's track and its two lamps."""
    S, s = SIDES[side], CODE_OF[side]
    kw, kh = KEEL[s]
    P, at = canvas(-30, 0, kw + 30, kh, 31, "T")
    x0, x1, y1 = 0, u(kw), u(kh)
    if s == "usa":     # an arrow point hanging down, swept chevrons on the shoulders toward the money
        c = u(16)
        shape = [(x0 - u(26), 0), (x1 + u(26), 0), (x1 + u(10), u(14)), (x1, u(18)), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1),
                 (x0, y1 - c), (x0, u(18)), (x0 - u(10), u(14))]
    elif s == "china":
        e, rise = u(EAVE_E), u(EAVE_R)
        shape = [(x0 - u(10), 0), (x1 + u(10), 0)] + eave_end_bottom(x1, y1, e, rise, 1) + list(reversed(eave_end_bottom(x0, y1, e, rise, -1)))
    else:
        shape = [(x0 - u(8), 0), (x1 + u(4), 0), (x1 + u(2), y1 - u(12)), (x1 - u(10), y1 - u(8)), (x1 - u(14), y1 + u(2)),
                 (x0 + u(34), y1 + u(2)), (x0 + u(30), y1 - u(4)), (x0 + u(4), y1 - u(4)), (x0 - u(4), y1 - u(18))]
    P.panel([shape], S, s, 2.6, 6.5)
    gx0, gy0, gx1, gy1 = x0 + u(9), u(5), x1 - u(9), y1 - u(7)
    P.tier([outline(s, gx0, gy0, gx1, gy1, u(5), seed=33)], -2.2, 0.9, S["glass"], glass=True, brush=0, spec=0.5)
    if s != "gla":
        P.emboss("bolt", gx0 + u(9), gy1 - u(8), u(12), S)
        t = KEEL_GAUGE      # the gauge's track, sunk a step deeper in the glass, a rule along its foot
        P.tier([box(u(t[0]), u(t[1]), u(t[2]), u(t[3]))], -0.8, 0.3, (4, 6, 8), spec=0.2, brush=0, glass=True)
        P.paint([box(u(t[0]), u(t[3]), u(t[2]), u(t[3] + 0.5))], (60, 66, 74))
        for (lx, ly), col in zip(KEEL_LAMPS, (AMBER, RED)):
            lamp_socket(P, s, u(lx), u(ly), col)
    if s == "usa":
        for xx, pt in ((x0 - u(4), 1), (x1 + u(4), -1)):
            for i in range(2):
                ch = xx - pt * (u(6) + i * u(7))
                P.paint([[(ch - pt * u(5), u(3)), (ch - pt * u(2.6), u(3)), (ch, u(8)), (ch - pt * u(2.6), u(13)), (ch - pt * u(5), u(13)),
                          (ch - pt * u(2.4), u(8))]], S["accent_hi"], spec=0.6)
        for xx in (x0 + u(4), x1 - u(4)):
            P.nut(xx, y1 - u(20), u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
    elif s == "china":
        lacquer(P, S, x0 + u(4), x1 - u(4), u(1.2), u(2.6))
        eave_tip(P, S, x1 + u(EAVE_E) * 0.5, y1 - u(EAVE_R))
        eave_tip(P, S, x0 - u(EAVE_E) * 0.5, y1 - u(EAVE_R))
    else:
        P.weld((x1 - u(10), y1 - u(8)), (x1 - u(14), y1 + u(1)))
        P.weld((x0 + u(30), y1 - u(4)), (x0 + u(34), y1 + u(1)))
        P.nut(x1 - u(3), u(9), u(2.0), 6, 1.0, S["stud"], rot=0.5)
        P.streak(x1 - u(3), u(11), u(20), u(1.3))
        P.scratches(16, (x0, 0, x1, y1))
    return P.out(), at


def match_clock(side, compact):
    """Apocalypse's day and wave clock on the PC layout (modes/apocalypse's NIGHT plate cut to the ribbon's room), hung
    open top from the screen's top like the keel, MATCH_CLOCK wide: two wells, the phase's (the code lays the sun, moon
    or Blood Moon on DISC with the night's number in the BADGE socket, the time left in the phase in TIME) and the
    wave's (the gate's arrow or the wave's chevrons on ARROW, the countdown in WHEN); the wide plate adds the cycle's
    channel and a lamp well for the seats under them.  No word on the plate.  Both hang from shoulders that flare at
    the top the way the keel's wings do; the compact plate's body is 72 of its 80, its shoulders the full 80, so at
    16:9 it keeps 5 dp of air to the keel's wing and to the right pod (review 23-2)."""
    S, s = SIDES[side], CODE_OF[side]
    L = MATCH_CLOCK_COMPACT if compact else MATCH_CLOCK
    w, h = L["size"]
    P, at = canvas(-30, 0, w + 30, h, 36 + compact, "T")
    b0, b1 = L.get("body", (0, w))
    x0, x1, y1 = u(b0), u(b1), u(h)
    f = u(b0) if compact else u(12)         # how far the shoulders reach past the body at the top
    if s == "usa" and compact:
        # the keel's wing sweeps 26 dp past its body at the top and 10 at 14 down; 16:9's ribbon puts this plate 13.5 dp
        # past the body, so its head is cut in at the wing's own slant, 4 dp clear of it, and the right cut matches
        c, k = u(8), u(USA_COMPACT_CUT)
        shape = [(x0 + k, 0), (x1 - k, 0), (x1, k), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c), (x0, k)]
    elif s == "usa":   # machined: the keel's swept shoulders, 45 degree cuts at the foot
        c = u(8)
        shape = [(x0 - f, 0), (x1 + f, 0), (x1 + f / 3, u(8)), (x1, u(10)), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1),
                 (x0, y1 - c), (x0, u(10)), (x0 - f / 3, u(8))]
    elif s == "china":     # the compact plate's eaves flick out no further than its shoulders
        e, rise = (u(3), u(5)) if compact else (u(EAVE_E * 0.6), u(EAVE_R * 0.7))
        top = u(3.5) if compact else u(8)      # the keel's top reaches 10 past its body: 4 dp clear of it at 16:9
        shape = ([(x0 - top, 0), (x1 + top, 0), (x1 + top * 0.3, u(7)), (x1, u(9))] + eave_end_bottom(x1, y1, e, rise, 1)
                 + list(reversed(eave_end_bottom(x0, y1, e, rise, -1))) + [(x0, u(9)), (x0 - top * 0.3, u(7))])
    else:              # scrap cut in a few steps, the foot ragged
        g = u(8) if compact else f
        shape = [(x0 - g / 2, 0), (x1 + g / 4, 0), (x1 + g / 12, y1 - u(14)), (x1 - u(8), y1 - u(9)), (x1 - u(11), y1 + u(1)),
                 (x0 + u(w * 0.45), y1 + u(1)), (x0 + u(w * 0.42), y1 - u(3)), (x0 + u(3), y1 - u(3)), (x0 - g / 4, y1 - u(15))]
    P.panel([shape], S, s, 2.4, 6.0)
    for i, name_ in enumerate(("phase", "wave", "channel", "seats")):
        if name_ not in L:
            continue
        r = [u(v) for v in L[name_]]
        if name_ == "channel":      # the cycle's channel, sunk a step deeper, a rule along its foot
            P.tier([box(*r)], -1.6, 0.5, (4, 6, 8), spec=0.2, brush=0, glass=True)
            P.paint([box(r[0], r[3], r[2], r[3] + u(0.5))], (60, 66, 74))
        else:
            c = u(4 if name_ != "seats" else 3)
            # America's compact phase well follows the head's cut at its top corners, 4 dp of frame inside it
            cuts = {"TL": u(USA_COMPACT_CUT - 1), "TR": u(USA_COMPACT_CUT - 1)} if s == "usa" and compact and name_ == "phase" else None
            P.tier([outline(s, *r, c, seed=37 + i, cuts=cuts)], -2.2, 0.9, S["glass"], glass=True, brush=0, spec=0.5)
    # the night's number: the side's gold badge (the pip's bezel cut, the medallion's gold) at the phase well's top right
    # corner, well clear of the sun (review 23-2: pinned to the disc, the sun's rays ran over it)
    bx, by, br = L["badge"]
    P.tier([lamp_bezel(s, u(bx), u(by), u(br))], 1.4, 0.7, (214, 164, 44), spec=0.85, brush=0.1)
    P.tier([lamp_bezel(s, u(bx), u(by), u(br * BADGE_FACE))], -0.9, 0.4, (24, 24, 26), spec=0.2, brush=0)
    if s == "usa":
        for xx in (x0 + u(2.6), x1 - u(2.6)):
            P.nut(xx, y1 - u(14), u(1.5), 8, 0.8, S["stud"], rot=math.pi / 8)
        for xx, pt in (() if compact else ((x0 - u(2), 1), (x1 + u(2), -1))):     # the wide shoulders' chevrons
            ch = xx - pt * u(5)
            P.paint([[(ch - pt * u(4), u(2)), (ch - pt * u(2), u(2)), (ch, u(6)), (ch - pt * u(2), u(10)), (ch - pt * u(4), u(10)),
                      (ch - pt * u(2), u(6))]], S["accent_hi"], spec=0.6)
    elif s == "china":
        lacquer(P, S, x0 + u(4), x1 - u(4), u(1.2), u(2.2))
        if not compact:            # the compact plate's flick is too small to carry a gold tip
            eave_tip(P, S, x1 + e * 0.5, y1 - rise)
            eave_tip(P, S, x0 - e * 0.5, y1 - rise)
    else:
        P.weld((x1 - u(8), y1 - u(9)), (x1 - u(11), y1 + u(1)))
        P.weld((x0 + u(w * 0.42), y1 - u(3)), (x0 + u(w * 0.45), y1 + u(1)))
        P.nut(x1 - u(2.6), u(8), u(1.8), 6, 1.0, S["stud"], rot=0.5)
        P.streak(x1 - u(2.6), u(10), u(16), u(1.2))
        P.scratches(12, (x0, 0, x1, y1))
    return P.out(), at


def clock_glyph(side, kind):
    """A mark the match clock's code lays in its wells, CLOCK_GLYPH across, in its state's own colour on every side."""
    return glyph_piece(side, kind, CLOCK_GLYPH, seed=620, colours={"ink": (226, 230, 240), "gold": (255, 196, 64),
                                                                    "red": (226, 44, 32)})


def clock_seat(side, size):
    """A seat's lamp in the clock's lamp well, lit white for the code to tint with the player's colour, in a dark rim
    so a pale colour still has an edge (review 23-2): CLOCK_SEAT for four seats or fewer, CLOCK_SEAT_SMALL two rows of
    four for more."""
    P, at = canvas(0, 0, size, size, 96)
    c = u(size / 2)
    P.tier([[(c + u(size / 2 - 0.2) * math.cos(a), c + u(size / 2 - 0.2) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 40)]],
           0.4, 0.3, (18, 18, 20), spec=0.3, brush=0)
    r = u(size / 2 - 1.3)
    P.dome(c, c, r, 1.0, (236, 236, 236), spec=0.9)
    P.dome(c - r * 0.36, c - r * 0.38, r * 0.28, 0.3, (255, 255, 255), spec=1.0)
    return P.out(shadow=False), at


def clock_ride(side, kind):
    """The phase's mark riding the cycle's channel at the hour (the mockup's moon on the bar): the glyph in a dark disc
    under the side's bezel, so it reads on any phase's colour; CLOCK_RIDE across, a step taller than the channel."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, CLOCK_RIDE, CLOCK_RIDE, 97)
    c = u(CLOCK_RIDE / 2)
    P.tier([lamp_bezel(s, c, c, u(CLOCK_RIDE / 2 - 0.2))], 1.0, 0.5, S["lip"], spec=0.6, brush=0)
    P.tier([[(c + u(CLOCK_RIDE * 0.38) * math.cos(a), c + u(CLOCK_RIDE * 0.38) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 40)]],
           -0.6, 0.3, (14, 14, 16), spec=0.3, brush=0)
    P.emboss(kind, c, c, u(CLOCK_RIDE * 0.66), S, dh=1.2, groove=False,
             colours={"ink": (226, 230, 240), "gold": (255, 196, 64), "red": (226, 44, 32)})
    return P.out(shadow=False), at


def scope(side, dim):
    """The radar key: a round scope in its bezel with range rings and a still sweep; the code draws the blips."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, 72, POD_KEY, 55)
    r = (0, 0, u(72), u(POD_KEY))
    frame(P, s, r, 55, "dim" if dim else "n")
    fi = u(4)
    cx, cy = u(36), u(POD_KEY / 2)
    rr = u(POD_KEY / 2) - fi + u(1)
    P.tier([[(cx + (rr + u(2.5)) * math.cos(a) * 1.28, cy + (rr + u(0.5)) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 64)]],
           0.8, 0.6, S["lip"], spec=0.6, brush=0.3)
    sc = [(cx + rr * 1.22 * math.cos(a), cy + (rr - u(1.2)) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 64)]
    m = P.tier([sc], -2.4, 0.9, (5, 12, 9) if dim else (8, 20, 14), spec=0.5, brush=0, glass=True)
    for k in range(12):
        a = k * math.pi / 6
        P.dome(cx + (rr + u(1.4)) * 1.27 * math.cos(a), cy + (rr + u(0.2)) * math.sin(a), u(0.7), 0.5, S["stud"], spec=0.6)
    if not dim:
        fittings(P, s, r, (fi, fi, u(72) - fi, u(POD_KEY) - fi), 55)
    # the scope's face, painted into the glass: two range rings, the cross, the sweep fading behind its line
    k = 0.45 if dim else 1.0
    yy, xx = np.mgrid[0:P.h * SS, 0:P.w * SS]
    X = (xx + 0.5) / SS + P.ox - cx
    Y = (yy + 0.5) / SS + P.oy - cy
    ex, ey = X / (rr * 1.22), Y / (rr - u(1.2))
    q = np.hypot(ex, ey)
    lines = (np.abs(q - 0.35) < 0.012) | (np.abs(q - 0.7) < 0.012) | ((np.abs(X) < u(0.3)) | (np.abs(Y) < u(0.3))) & (q < 1)
    P.emit[lines & m] += np.array((60, 150, 90), np.float32) * 0.45 * k
    if not dim:
        ang = (np.degrees(np.arctan2(ey, ex)) + 360) % 360
        sweep = np.clip(1 - ((340 - ang) % 360) / 60, 0, 1) * (q < 1)
        P.emit += (sweep * m)[..., None] * np.array((90, 230, 130), np.float32) * 0.35
        edge = (np.abs(((ang - 340 + 180) % 360) - 180) < 1.2) & (q < 0.98) & m
        P.emit[edge] += np.array((170, 255, 190), np.float32) * 0.8
    return P.out(), at


def medallion(side):
    P, at = canvas(0, 0, 24, 24, 91)
    cx = cy = u(12)
    r = u(12)
    pts = [(cx + (r if i % 2 == 0 else r * 0.84) * math.cos(-math.pi / 2 + i * math.pi / 12),
            cy + (r if i % 2 == 0 else r * 0.84) * math.sin(-math.pi / 2 + i * math.pi / 12)) for i in range(24)]
    P.tier([pts], 1.6, 0.8, (214, 164, 44), spec=0.9, brush=0.1)
    P.tier([[(cx + r * 0.66 * math.cos(a), cy + r * 0.66 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 40)]], -0.7, 0.5,
           (150, 104, 22), spec=0.6, brush=0)
    return P.out(), at


def pip(side):
    """A count in the side's own fastener: an octagon stud, a round gold boss, a hex bolt head."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, 20, 20, 92)
    cx = cy = r = u(10)
    if s == "usa":
        pts = [(cx + r * math.cos(math.pi / 8 + i * math.pi / 4), cy + r * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
    elif s == "china":
        pts = [(cx + r * math.cos(i * math.pi / 18), cy + r * math.sin(i * math.pi / 18)) for i in range(36)]
    else:
        pts = [(cx + r * math.cos(0.4 + i * math.pi / 3), cy + r * math.sin(0.4 + i * math.pi / 3)) for i in range(6)]
    P.tier([pts], 1.6, 0.9, S["stud"] if s != "china" else (176, 136, 52), spec=0.7, brush=0.2)
    P.tier([[(cx + (x - cx) * 0.74, cy + (y - cy) * 0.74) for x, y in pts]], -0.9, 0.4, (24, 24, 26), spec=0.2, brush=0)
    return P.out(), at


LAMP, LAMP_LENS = 12, 4.4      # dp: a power lamp's bezel across, its lens's radius


def lamp_bezel(s, cx, cy, r):
    """A lamp's bezel ring cut the side's way: America an octagon, China a stepped square, the GLA a hex nut."""
    if s == "usa":
        return [(cx + r * math.cos(math.pi / 8 + i * math.pi / 4), cy + r * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
    if s == "china":
        return outline("china", cx - r, cy - r, cx + r, cy + r, r * 0.55)
    return [(cx + r * math.cos(0.3 + i * math.pi / 3), cy + r * math.sin(0.3 + i * math.pi / 3)) for i in range(6)]


def lamp_lens(P, cx, cy, col, lit):
    """The round lens in a lamp's bezel: dark tinted glass with a crescent of its colour low and a glint high when
    off, so it reads as a lamp that is out and not as a screw head; full colour and alight when on."""
    r = u(LAMP_LENS)
    disc = [[(cx + r * math.cos(a), cy + r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 32)]]
    tint = tuple(int(c * (0.62 if lit else 0.30)) + 10 for c in col)
    m = P.tier(disc, -0.5, 0.25, tint, spec=0.6, brush=0, glass=True)
    P.dome(cx, cy + u(0.3), r * 0.86, 0.6, tint, spec=0.8)
    H, W = P.hg.shape
    yy, xx = np.mgrid[0:H, 0:W]
    dy = ((yy + 0.5) / SS + P.oy - cy) / r
    low = np.clip(dy, 0, 1) * m                    # the colour caught in the lens's lower half
    P.emit += low[..., None] * np.array(col, np.float32) * (0.45 if lit else 0.22)
    if lit:
        P.emit[m] += np.array(col, np.float32) * 0.45
    P.dome(cx - r * 0.36, cy - r * 0.38, r * 0.28, 0.3, (236, 232, 222), spec=1.0)


def lamp_socket(P, s, cx, cy, col):
    """An unlit lamp: the side's bezel round a recessed lens of tinted glass."""
    S = SIDES[s]
    P.tier([lamp_bezel(s, cx, cy, u(LAMP / 2))], 0.7, 0.45, S["lip"], spec=0.55, brush=0)
    P.tier([lamp_bezel(s, cx, cy, u(LAMP / 2 - 1.1))], -0.3, 0.3, S["flange"], spec=0.3, brush=0)
    lamp_lens(P, cx, cy, col, False)


def lamp(side, col):
    """A lit lamp over a socket: the lens in the warning's own colour (amber 255,160,0; red), not the side's; the
    bezel's centre is the piece's centre, LAMP across."""
    P, at = canvas(0, 0, LAMP, LAMP, 94)
    lamp_lens(P, u(LAMP / 2), u(LAMP / 2), col, True)
    e = LAMP / 2 - LAMP_LENS
    P.halo((u(e), u(e), u(LAMP - e), u(LAMP - e)), col, 3, 0.7)
    return P.out(shadow=False), at


def notch(side):
    """The output's mark on the power gauge: the track's own height, so it stands inside the bar and never reaches
    the money's figure over it."""
    P, at = canvas(0, 0, 4, 6, 95)
    P.tier([[(0, 0), (u(4), 0), (u(4), u(4)), (u(2), u(6)), (0, u(4))]], 1.0, 0.5, WHITE, spec=0.8, brush=0)
    return P.out(shadow=False), at


# ------------------------------------------------------------------------------------------------ powers
POWER_BAND = 14
POWER_CENTRE = (35, 28)     # body dp: the window's centre, round which the code cuts the shade and the rings by angle


def power_cell(side, lit):
    img, at, poly = key(side, POWER, POWER, state="L" if lit else "", seed=440, band=POWER_BAND)
    return img, at, poly


def power_overlays(side, size_like, at, poly):
    """B's state language on the power key's own canvas, cut by angle round POWER_CENTRE by the code: the grey of a power still charging fills the whole window (its polygon, so the cameo's corners grey too);
    the ring of the share charged, its near white leading edge and the green ring once ready run along the key's lip
    just outside the window, so the window never clips them.  Flat layers, no shadow."""
    W, H = size_like
    m = Image.new("L", (W * SS, H * SS), 0)
    ImageDraw.Draw(m).polygon([((at[0] + x) * SS, (at[1] + y) * SS) for x, y in poly], fill=255)
    m = np.asarray(m) > 127
    d = ndi.distance_transform_edt(~m) / (SS * K)       # dp outside the window, 0 inside

    def img(a, rgb):
        a = a.reshape(H, SS, W, SS).mean(axis=(1, 3))
        out = np.zeros((H, W, 4), np.float32)
        out[..., :3] = rgb
        out[..., 3] = np.clip(a, 0, 1) * 255
        return Image.fromarray(out.astype(np.uint8), "RGBA")

    ring = np.clip(1 - np.abs(d - 1.5) / 1.0, 0, 1) * ~m        # 2 dp wide, 0.5 to 2.5 dp off the glass
    S = SIDES[CODE_OF[side]]
    layers = {"PowerSweep": img(ring * 0.95, S["lit"]), "PowerEdge": img(ring, (236, 246, 255))}
    return {n: centred(v, at, poly) for n, v in layers.items()}


SWEEP_DASHES = {"usa": 8, "china": 12, "gla": 7}     # the build ring's dashes a turn, the mockups' hold ring's


def build_ring(side, size_like, at, poly):
    """The ring a cameo being made wears, in the side's light: dashes round the window's lip just outside the glass,
    as many a turn as the side's hold ring has segments; the code cuts it by angle as the build runs."""
    W, H = size_like
    m = Image.new("L", (W * SS, H * SS), 0)
    ImageDraw.Draw(m).polygon([((at[0] + x) * SS, (at[1] + y) * SS) for x, y in poly], fill=255)
    m = np.asarray(m) > 127
    d = ndi.distance_transform_edt(~m) / (SS * K)
    xs, ys = [x for x, _ in poly], [y for _, y in poly]
    cx, cy = (at[0] + (min(xs) + max(xs)) / 2) * SS, (at[1] + (min(ys) + max(ys)) / 2) * SS
    yy, xx = np.mgrid[0:H * SS, 0:W * SS]
    turn = (np.arctan2(xx + 0.5 - cx, -(yy + 0.5 - cy)) / (2 * math.pi)) % 1.0     # 0 at twelve, clockwise
    dash = ((turn * SWEEP_DASHES[CODE_OF[side]]) % 1.0) < 0.64
    ring = np.clip(1 - np.abs(d - 1.6) / 1.1, 0, 1) * ~m * dash
    a = ring.reshape(H, SS, W, SS).mean(axis=(1, 3))
    out = np.zeros((H, W, 4), np.float32)
    out[..., :3] = SIDES[CODE_OF[side]]["lit"]
    out[..., 3] = np.clip(a, 0, 1) * 255
    return centred(Image.fromarray(out.astype(np.uint8), "RGBA"), at, poly)


def centred(img, at, poly):
    """A layer cut to a box centred on its window's middle, since the code's wedge turns round the box's centre:
    the layer and its body origin in the cut."""
    xs, ys = [x for x, _ in poly], [y for _, y in poly]
    cx, cy = int(round(at[0] + (min(xs) + max(xs)) / 2)), int(round(at[1] + (min(ys) + max(ys)) / 2))
    hw, hh = min(cx, img.width - cx), min(cy, img.height - cy)
    return img.crop((cx - hw, cy - hh, cx + hw, cy + hh)), (at[0] - (cx - hw), at[1] - (cy - hh))


RANK_STAR = 7      # dp: a rank star on the general key's ribbon, one a rank, laid edge to edge by the code


def rank_star(side):
    """A gold star struck proud, the general key's rank: five fill the ribbon between its tails."""
    P, at = canvas(0, 0, RANK_STAR, RANK_STAR, 97)
    c = u(RANK_STAR / 2)
    P.tier([star_pts(c, c + u(0.3), u(RANK_STAR / 2 - 0.2), ri=0.44)], 1.0, 0.5, GOLD, spec=0.9, brush=0)
    return P.out(shadow=True), at


def power_tray(side):
    """The powers row hanging under the right pod, drawn whole for three cells and cut: its battlefield end, a cell,
    the end at the safe line.  Lit without falloff so a cell tiles."""
    S, s = SIDES[side], CODE_OF[side]
    n, cw = 3, POWER + 4
    lw = 22
    w = lw + n * cw + 8
    h = 90
    P, at = canvas(0, 0, w, h, 430, "R")
    top, y1 = u(0), u(h - 6)
    x0, xb = u(lw - 8), u(w + OVER)
    if s == "usa":
        c = u(14)
        shape = [(x0, top), (xb, top), (xb, y1), (x0 + c, y1), (x0, y1 - c)]
    elif s == "china":
        shape = [(x0, top), (xb, top), (xb, y1)] + list(reversed(eave_end_bottom(x0, y1, u(EAVE_E), u(EAVE_R), -1)))
    else:
        shape = [(x0 + u(4), top), (xb, top), (xb, y1 + u(4)), (x0 + u(90), y1 + u(4)), (x0 + u(84), y1 - u(2)),
                 (x0 + u(8), y1 - u(1)), (x0 - u(6), y1 - u(22)), (x0 - u(2), top + u(10))]
    P.panel([shape], S, s, 2.6, 6.0)
    cells_y = (u(8), u(8 + POWER))
    for i in range(n):
        a = u(lw + i * cw)
        P.tier([box(a - u(2), cells_y[0] - u(2), a + u(cw - 2), cells_y[1] + u(2))], -0.8, 0.6, S["floor"], spec=0.2, brush=0.6)
    if s == "usa":
        P.nut(x0 + u(5), top + u(10), u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
        for i in range(n):
            P.paint([box(u(lw + i * cw + cw - 2.4), u(10), u(lw + i * cw + cw - 1.6), u(h - 14))], (30, 34, 40))
    elif s == "china":
        eave_tip(P, S, x0 - u(EAVE_E) * 0.5, y1 - u(EAVE_R))
        for i in range(n):
            for k in range(7):
                P.dome(u(lw + i * cw) + k * u(cw / 7) + u(4), y1 - u(3), u(0.9), 0.6, (176, 136, 52), spec=0.8)
    else:
        P.weld((x0 + u(84), y1 - u(2)), (x0 + u(90), y1 + u(3)))
        P.weld((x0 + u(8), y1 - u(1)), (x0 - u(6), y1 - u(22)))
        P.nut(x0 + u(2), top + u(14), u(2.0), 6, 1.0, S["stud"], rot=0.7)
        P.streak(x0 + u(2), top + u(16), u(40), u(1.5))
    img = P.out(falloff=0.0)
    ox = at[0]
    cut = lambda a, b: img.crop((int(round(ox + u(a))), 0, int(round(ox + u(b))), img.height))
    left = img.crop((0, 0, int(round(ox + u(lw))), img.height))
    cell = cut(lw + cw, lw + 2 * cw)
    right = img.crop((int(round(ox + u(lw + 3 * cw))), 0, img.width, img.height))
    return {"PowerTrayL": (left, at), "PowerTrayCell": (cell, (0, at[1])), "PowerTrayR": (right, (0, at[1]))}


# ------------------------------------------------------------------------------------------------ squads
def squad_rail(side):
    """The hinge rail the squad tabs hang on, drawn for three tabs and cut into its top, one tab's run and its foot."""
    S, s = SIDES[side], CODE_OF[side]
    n = 3
    h = 12 + n * (TAB_H + 6) + 8
    P, at = canvas(-4, 0, 7, h, 120)
    rail = box(u(-3), 0, u(5), u(h))
    P.tier([rail], 2.2, 1.0, S["flange"], spec=0.4)
    for k in range(n):
        ky = u(12 + k * (TAB_H + 6))
        for kk in (ky + u(8), ky + u(TAB_H) - u(14)):
            P.tier([box(u(-3.5), kk, u(6), kk + u(6))], 1.2, 0.8, S["steel"], spec=0.6, brush=0.2)
    if s == "usa":
        for yy in (u(3), u(h - 3)):
            P.nut(u(1), yy, u(2.0), 8, 1.0, S["stud"], rot=math.pi / 8)
    elif s == "china":
        P.paint([box(u(-1.5), u(8), u(3.5), u(h - 8))], S["accent"], spec=0.95)
        for yy in (u(3), u(h - 3)):
            P.dome(u(1), yy, u(1.8), 1.0, S["stud"], spec=0.9)
    else:
        P.weld((u(5), u(30)), (u(5), u(48)))
        P.nut(u(1), u(3), u(2.0), 6, 1.0, S["stud"], rot=0.3)
        P.streak(u(1), u(5), u(30), u(1.4))
    img = P.out()
    y = lambda v: int(round(at[1] + u(v)))
    run = 12 + TAB_H + 6
    return {"SquadRailT": (img.crop((0, 0, img.width, y(12))), at),
            "SquadRailC": (img.crop((0, y(run), img.width, y(run + TAB_H + 6))), (at[0], 0)),
            "SquadRailB": (img.crop((0, y(h - 8), img.width, img.height)), (at[0], 0))}


def dashes(path, dash, gap):
    """The pieces of a polyline `dash` long with `gap` between, walked from its first point."""
    out, on, left = [], True, dash
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        length, done = math.hypot(x1 - x0, y1 - y0), 0.0
        while done < length:
            step = min(left, length - done)
            a = (x0 + (x1 - x0) * done / length, y0 + (y1 - y0) * done / length)
            done += step
            b = (x0 + (x1 - x0) * done / length, y0 + (y1 - y0) * done / length)
            if on:
                out.append((a, b))
            left -= step
            if left <= 1e-6:
                on = not on
                left = dash if on else gap
    return out


def thick_segment(a, b, width):
    """A segment as a quad `width` across."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy) or 1.0
    nx, ny = -dy / n * width / 2, dx / n * width / 2
    return [(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)]


def squad_tab(side, state, plus=False):
    """A squad's tab: the number glass and a count plate set into the frame to its right (the code's figures); L the
    current squad, E an empty socket; plus the make-a-squad tab."""
    S, s = SIDES[side], CODE_OF[side]
    st = {"": "n", "L": "lit", "E": "dim"}[state]
    seed = 130 + len(state) + 3 * plus
    P, at = canvas(0, 0, TAB_W, TAB_H, seed)
    r = (0, 0, u(TAB_W), u(TAB_H))
    if st == "lit":
        P.halo(r, S["lit"], 5, 0.55)
    frame(P, s, r, seed, st, square="TL BL")
    fi = u(4)
    face = (fi, fi, fi + u(TAB_GLASS_W), u(TAB_H) - fi - u(2))
    glass = S["glass_lit"] if st == "lit" else S["glass"] if st == "n" else tuple(int(v * 0.7) for v in S["glass"])
    wm = P.tier([well_outline(s, *face, seed=seed + 1)], -2.2, 0.8, glass, spec=0.5, brush=0, glass=True)
    if st == "lit":
        P.rim(wm, S["lit"], 0.95, 1.2)
        bar = box(face[0] - u(2.6), face[1] + u(8), face[0] - u(1.2), face[3] - u(8))
        P.paint([bar], S["lit"])
        P.emit[P.mask([bar])] += np.array(S["lit"], np.float32)
    cp = (face[2] + u(2.5), u(14), u(TAB_W) - u(3.5), u(TAB_H) - u(14))
    if st == "dim":         # an empty squad keeps its number's plate, dark, so the rail's figures all stand in tabs
        P.tier([box(*cp)], -0.8, 0.5, (14, 14, 15), spec=0.1, brush=0)
    elif not plus:
        P.tier([box(*cp)], -1.0, 0.5, (20, 20, 22), spec=0.2, brush=0)
        if s == "china":
            for yy in (u(6), u(TAB_H - 6)):
                P.dome((cp[0] + cp[2]) / 2, yy, u(1.0), 0.7, S["stud"], spec=0.9)
        elif s == "usa":
            P.nut((cp[0] + cp[2]) / 2, u(TAB_H) - u(6.5), u(1.5), 8, 0.8, S["stud"], rot=math.pi / 8)
        else:
            P.nut((cp[0] + cp[2]) / 2 + u(1), u(7), u(1.6), 6, 0.8, S["stud"], rot=1)
    if plus:        # an empty slot, dashes round the inside of its glass: the code sets the next squad's number in it, dim
        ring = well_outline(s, face[0] + u(4), face[1] + u(4), face[2] - u(4), face[3] - u(4), seed=seed + 2)
        for a, b in dashes(ring + ring[:1], u(4), u(3)):
            P.paint([thick_segment(a, b, u(1.4))], S["lip"], spec=0.4)
    elif st == "dim":
        P.emboss("army", (face[0] + face[2]) / 2, (face[1] + face[3]) / 2, u(24), S, state="dim")
    return P.out(), at


# ------------------------------------------------------------------------------------------------ the minimap frame
def map_frame(side, mm):
    """The always-on minimap's housing round its glass, square on the screen's left and foot: America a machined
    bezel with cut corners, screws and range ticks; China two stepped frames with red lacquer between and gold studs,
    a stepped corner and a riveted lacquer band from the screen's edge into the step; the GLA scrap strips welded round
    it, crooked, an odd bolt on each.  The slab left of the glass carries a seam and two fasteners (the GLA a crooked
    sheet welded on), so it never reads as a bare plate."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, mm, mm, 61, "LB")
    g = (0, 0, u(mm), u(mm))
    rim = 9
    x0, y0, x1, y1 = -u(OVER), -u(rim), u(mm + rim), u(mm + OVER)
    if s == "usa":
        c = u(14)
        shape = [(x0, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1), (x0, y1)]
    elif s == "china":
        step = u(12)
        shape = [(x0, y0)] + step_pts("TR", (x1, y0), step) + [(x1, y1), (x0, y1)]
    else:
        shape = [(x0, y0 + u(2)), (u(mm * 0.55), y0 - u(1)), (u(mm * 0.6), y0 + u(3)), (x1 - u(4), y0 + u(2)), (x1 + u(2), y0 + u(12)),
                 (x1 - u(1), u(mm * 0.5)), (x1 + u(1), y1), (x0, y1)]
    P.panel([shape], S, s, 2.4, 6.0)
    m = mm
    # the slab left of the glass (screen edge to the frame) is broken by a seam and two of the side's fasteners
    sx = -u(20)
    if s == "gla":      # a scrap sheet welded over it out of square instead of a clean seam
        t = math.radians(2.5)
        a, b, c_, d = -u(30), u(m * 0.18), -u(10), u(m * 0.86)
        pc = ((a + c_) / 2, (b + d) / 2)
        patch = [(pc[0] + (x - pc[0]) * math.cos(t) - (y - pc[1]) * math.sin(t), pc[1] + (x - pc[0]) * math.sin(t) + (y - pc[1]) * math.cos(t))
                 for x, y in box(a, b, c_, d)]
        P.tier([patch], 0.9, 0.45, tuple(v * 0.86 for v in S["steel"]), spec=0.25)
        P.weld(patch[0], patch[3], r=u(0.6))
        P.weld(patch[2], patch[3], r=u(0.6))
        for i, (x, y) in enumerate(((patch[1][0] - u(4), patch[1][1] + u(5)), (patch[2][0] - u(5), patch[2][1] - u(8)))):
            P.nut(x, y, u(1.7 + 0.3 * i), 6, 1.0, S["stud"], rot=0.4 + i)
            P.streak(x, y + u(2), u(16), u(1.2))
    else:
        P.paint([box(sx - u(0.5), y0 + u(3), sx + u(0.5), y1)], (26, 24, 22) if s == "china" else (28, 32, 38))
        P.paint([box(sx + u(0.5), y0 + u(3), sx + u(0.9), y1)], tuple(min(255, c + 30) for c in S["steel"]))
        for y in (u(m * 0.22), u(m * 0.78)):
            if s == "usa":
                P.nut(sx + u(7), y, u(1.9), 8, 1.0, S["stud"], rot=math.pi / 8)
            else:
                P.dome(sx + u(7), y, u(1.4), 1.0, S["stud"], spec=0.9)
    if s == "usa":
        ring = (-u(6), -u(6), u(m + 6), u(m + 6))
        P.tier([outline("usa", *ring, u(10), open_="LB")], 1.2, 0.8, S["lip"], spec=0.6)
        for x, y in ((ring[2] - u(4.5), ring[1] + u(4.5)), (ring[2] - u(4.5), u(m - 6))):
            P.nut(x, y, u(1.7), 8, 0.9, S["stud"], rot=math.pi / 8)
        for i in range(1, 7):
            t = u(m) * i / 7
            P.paint([box(t - u(0.4), ring[1] + u(1.5), t + u(0.4), ring[1] + u(4.2))], (30, 34, 40))
            P.paint([box(ring[2] - u(4.2), t - u(0.4), ring[2] - u(1.5), t + u(0.4))], (30, 34, 40))
    elif s == "china":
        P.tier([outline("china", -u(7), -u(7), u(m + 7), u(m + 7), u(6), open_="LB")], 1.0, 0.6, S["steel"], spec=0.4)
        P.paint([outline("china", -u(4.5), -u(4.5), u(m + 4.5), u(m + 4.5), u(4), open_="LB")], S["accent"], spec=0.95)
        P.tier([outline("china", -u(3), -u(3), u(m + 3), u(m + 3), u(3), open_="LB")], 0.8, 0.5, GOLD, spec=0.9, brush=0)
        for y in (u(m * 0.25), u(m * 0.5), u(m * 0.75)):
            P.dome(u(m + 5.6), y, u(1.3), 0.9, S["stud"], spec=0.9)
        ly, lh = y0 + u(0.4), u(1.6)        # the top band runs on the shell from the screen's edge into the corner's step
        lacquer(P, S, x0, x1 - step - u(0.8), ly, lh)
        for x in np.arange(u(-28), x1 - step - u(3), u(10)):
            P.dome(x, ly + lh / 2, u(0.8), 0.6, S["stud"], spec=0.9)
    else:
        strips = [(-u(8), -u(7), u(m + 5), -u(1), -0.8), (u(m + 1), -u(4), u(m + 8), u(m + 6), 0.6)]
        for i, (a, b, c, d, deg) in enumerate(strips):
            cx, cy = (a + c) / 2, (b + d) / 2
            t = math.radians(deg)
            pts = [(cx + (x - cx) * math.cos(t) - (y - cy) * math.sin(t), cy + (x - cx) * math.sin(t) + (y - cy) * math.cos(t))
                   for x, y in box(a, b, c, d)]
            P.tier([pts], 1.0, 0.5, tuple(v * 0.9 for v in S["steel"]), spec=0.25)
            P.weld(pts[0], pts[1], r=u(0.6))
        for i, (x, y) in enumerate(((u(10), -u(4)), (u(m + 4.5), u(30)), (u(m + 4.5), u(m - 20)))):
            P.nut(x, y, u(1.6 + 0.3 * (i % 2)), 6, 1.0, S["stud"], rot=i)
            P.streak(x, y + u(2), u(18), u(1.3))
        P.scratches(24, (0, -u(9), u(m + 9), u(m)))
    P.tier([box(-u(1.2), -u(1.2), u(m + 1.2), u(m + 1.2))], -2.4, 0.9, (8, 10, 12), spec=0.4, brush=0, glass=True)
    return P.out(scan=False), at


# ------------------------------------------------------------------------------------------------ the tower and the type row
STEP = [("Add", "add"), ("Worker", None),("Infantry", "infantry"), ("Vehicle", "vehicle"), ("Aircraft", "aircraft"), ("Army", "army")]
HELD_TYPES = ("Infantry", "Vehicle", "Aircraft")      # held, every one of the kind (the desktop's right click)


# ------------------------------------------------------------------------------------------------ CAM's dial, the clocks
CAM_DIAL, CAM_PUCK = 96, 28     # TouchControls' CAM_DIAL_DP and CAM_PUCK_DP
CAM_ARM = 22                    # the cross track's width
CLOCK_CELL = (52, 48)           # Display.cpp's HudPhoneClockLayout: a superweapon's clock under the keel, window 4 in
CLOCK_BAND = 15                 # its figure's well under the picture (the glass 4..29, the well 30.5..44)
# Apocalypse's day and wave clock in the ribbon (Display.cpp's HudPhoneRibbonSlot, MatchClock.cpp's PHONE_* rects): body
# dp rects the code writes and lays marks in.  disc and arrow are a CLOCK_GLYPH mark's centre, badge the night socket's
# centre and radius (its face BADGE_FACE of it, where the figure goes); time, when the figures' boxes, each right after
# its mark.  The compact plate stacks the two wells for 16:9's 91 dp of ribbon, its body 4..76 under 80 dp shoulders
MATCH_CLOCK = dict(size=(128, 60), phase=(5, 4, 70, 40), wave=(74, 4, 123, 40), channel=(7, 43, 77, 56), seats=(81, 42, 121, 57),
                   disc=(15, 22), badge=(61, 13, 7), time=(25, 6, 52, 38), arrow=(84, 22), when=(94, 6, 122, 38))
MATCH_CLOCK_COMPACT = dict(size=(80, 60), body=(4, 76), phase=(8, 4, 72, 28), wave=(8, 31, 72, 55), disc=(20, 17),
                           badge=(63, 18, 7), time=(30, 5, 56, 27), arrow=(20, 43), when=(30, 32, 56, 54))
USA_COMPACT_CUT = 13            # America's compact head cut in this far each side, 45 degrees, clear of the keel's wing
CLOCK_GLYPH, CLOCK_SEAT, CLOCK_SEAT_SMALL, CLOCK_RIDE = 18, 9, 6, 15
BADGE_FACE = 0.74


def cam_dial(side):
    """CAM's dial, hanging under the right pod while a finger holds the key: a plate cut the side's way with a cross
    track sunk in it, the zoom's plus at the top end and minus at the foot, a turn arrow at each side's end.  The code
    runs the puck along the arm the push took."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, CAM_DIAL, CAM_DIAL, 480, "T")      # square on top: it hangs flush from the pod's foot
    d = u(CAM_DIAL)
    P.panel([outline(s, 0, 0, d, d, u(18), open_="T", seed=480)], S, s, 2.6, 6.0)
    c, a = d / 2, u(CAM_ARM) / 2
    track = [(c - a, u(8)), (c + a, u(8)), (c + a, c - a), (d - u(8), c - a), (d - u(8), c + a), (c + a, c + a),
             (c + a, d - u(8)), (c - a, d - u(8)), (c - a, c + a), (u(8), c + a), (u(8), c - a), (c - a, c - a)]
    P.tier([track], -2.0, 0.8, S["glass"], spec=0.4, brush=0, glass=True)
    # the zoom's plus and minus beside the track's ends, where the puck never covers them
    side_x = c + a + u(9)
    P.emboss("plus", side_x, u(15), u(12), S)
    P.paint([box(side_x - u(5), d - u(16), side_x + u(5), d - u(14))], S["glyph"])
    for sx in (-1, 1):
        tip = c + sx * (c - u(11))
        P.paint([[(tip, c), (tip - sx * u(6), c - u(5)), (tip - sx * u(6), c + u(5))]], S["accent_hi"], spec=0.4)
    if s == "usa":
        for x, y in ((u(9), u(9)), (d - u(9), u(9)), (u(9), d - u(9)), (d - u(9), d - u(9))):
            P.nut(x, y, u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
    elif s == "china":
        lacquer(P, S, u(20), d - u(20), u(1.2), u(2.6))
        for x in (u(12), d - u(12)):
            P.dome(x, d - u(12), u(1.0), 0.7, S["stud"], spec=0.9)
    else:
        P.weld((u(4), d - u(30)), (u(20), d - u(4)))
        P.nut(d - u(10), u(10), u(2.0), 6, 1.0, S["stud"], rot=0.6)
        P.streak(d - u(10), u(12), u(20), u(1.3))
        P.scratches(14, (0, 0, d, d))
    return P.out(), at


def cam_puck(side, lit):
    """The dial's puck under the finger: the side's fastener grown to a thumb's knob, lit once the push takes an arm."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, CAM_PUCK, CAM_PUCK, 482 + lit)
    cx = cy = r = u(CAM_PUCK / 2)
    if s == "usa":
        pts = [(cx + r * math.cos(math.pi / 8 + i * math.pi / 4), cy + r * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
    elif s == "china":
        pts = outline("china", cx - r, cy - r, cx + r, cy + r, r * 0.45)
    else:
        pts = [(cx + r * math.cos(0.4 + i * math.pi / 3), cy + r * math.sin(0.4 + i * math.pi / 3)) for i in range(6)]
    if lit:
        P.halo((0, 0, u(CAM_PUCK), u(CAM_PUCK)), S["lit"], 4, 0.6)
    m = P.tier([pts], 2.2, 1.2, S["lip"], spec=0.7, brush=0.3)
    P.dome(cx, cy, r * 0.55, 1.2, S["lit"] if lit else S["steel"], spec=0.8)
    if lit:
        P.rim(m, S["lit"], 0.9, 1.2)
    return P.out(), at


def tower(side):
    """The right thumb's tower: the select step on top of the BUILD socket, square on the screen's right and foot."""
    S, s = SIDES[side], CODE_OF[side]
    w, h = 6 * STEP_KEY + 5 * 4 + 7, 7 + STEP_KEY + 7 + 10 + BUILD     # 363 x 156: ADD, worker, three types, army
    P, at = canvas(0, 0, w, h, 77, "RB")
    sx0, sy0 = 0, 0
    sy1 = u(7 + STEP_KEY + 6)
    tx0 = u(w - BUILD - 9)
    W, H = u(w + OVER), u(h + OVER)
    if s == "usa":
        c = u(14)
        shape = [(sx0 + c, sy0), (W, sy0), (W, H), (tx0, H), (tx0, sy1 + u(10)), (tx0 - u(10), sy1), (sx0 + c, sy1), (sx0, sy1 - c),
                 (sx0, sy0 + c)]
    elif s == "china":
        e, rise = u(EAVE_E), u(EAVE_R)
        shape = list(reversed(eave_end_top(sx0, sy0, e, rise, -1))) + [(W, sy0), (W, H), (tx0, H)] + \
            [(tx0, sy1 + u(8)), (tx0 - u(4), sy1 + u(8)), (tx0 - u(4), sy1 + u(4)), (tx0 - u(8), sy1 + u(4)), (tx0 - u(8), sy1)] + \
            step_pts("BL", (sx0, sy1), u(10))
    else:
        shape = [(sx0 + u(10), sy0 - u(2)), (sx0 + u(120), sy0 - u(2)), (sx0 + u(124), sy0 - u(8)), (W, sy0 - u(8)), (W, H), (tx0 + u(2), H),
                 (tx0 - u(4), sy1 + u(20)), (tx0 + u(1), sy1 + u(4)), (tx0 - u(30), sy1 + u(2)), (sx0 + u(16), sy1 + u(3)),
                 (sx0 - u(2), sy1 - u(14)), (sx0, sy0 + u(14))]
    P.panel([shape], S, s, 3.0, 7.5)
    P.tier([outline(s, u(4), u(4), u(w + 3), u(7 + STEP_KEY + 3), u(6), seed=78)], -1.4, 1.0, S["floor"], spec=0.2, brush=0.6)
    bx0, by0 = u(w - BUILD), u(h - BUILD)
    P.tier([outline(s, bx0 - u(3), by0 - u(3), bx0 + u(BUILD + 3), by0 + u(BUILD + 3), u(10), seed=79)], -1.4, 1.0, S["floor"],
           spec=0.2, brush=0.6)
    if s == "usa":
        P.paint([box(tx0 + u(4), sy1 + u(4), W - u(4), sy1 + u(4.6))], (30, 34, 40))
        for xx, yy in ((sx0 + u(6), sy1 - u(5)), (tx0 + u(5), u(h - 4)), (tx0 + u(5), sy1 + u(14))):
            P.nut(xx, yy, u(1.9), 8, 1.0, S["stud"], rot=math.pi / 8)
    elif s == "china":
        lacquer(P, S, sx0 + u(14), W - u(4), sy0 + u(1.2), u(2.4))
        eave_tip(P, S, sx0 - u(EAVE_E) * 0.5, sy0 - u(EAVE_R))
        for yy in np.arange(sy1 + u(16), u(h + 4), u(9)):
            P.dome(tx0 + u(3.5), yy, u(1.0), 0.7, S["stud"], spec=0.9)
    else:
        P.weld((sx0 + u(120), sy0 - u(2)), (sx0 + u(124), sy0 - u(8)))
        P.weld((tx0 + u(1), sy1 + u(4)), (tx0 - u(30), sy1 + u(2)))
        for xx, yy in ((sx0 + u(4), sy0 + u(20)), (tx0 + u(4), u(h - 40))):
            P.nut(xx, yy, u(2.2), 6, 1.0, S["stud"], rot=xx)
            P.streak(xx, yy + u(2), u(24), u(1.4))
        P.scratches(40, (sx0, sy0, u(w), u(h)))
    return P.out(), at


# ------------------------------------------------------------------------------------------------ the strip
def strip(side, L):
    """The selection's command strip, drawn whole with two chip slots, a separator and two key slots, then cut:
    left end, a chip's slot, a key's slot, the separator, the right end.  Each slot carries the recessed floor right
    through, so slots tile; no falloff, so they meet at one shade."""
    S, s = SIDES[side], CODE_OF[side]
    ch, kw, kh, sec, px = L["chip"], L["key"], L["h"], L["sec"], L["padx"]
    xs = [0, px]                 # the cut lines: L | chip | chip | sep | key | key | R
    for wdt in (ch + 4, ch + 4, sec, kw + 4, kw + 4):
        xs.append(xs[-1] + wdt)
    w = xs[-1] + px
    top, kt, kb, y1 = 0, 6, 6 + kh, 12 + kh
    eave = u(EAVE_R) if s == "china" else 0
    P, at = canvas(0, -eave / K, w, y1, 200)
    x0, x1 = 0, u(w)
    # the right end is cut out of the last px dp alone (StripR), so its corners stand inside it: one reaching further
    # in would be left a stub behind the last key's slice
    if s == "usa":
        c = u(12)
        shape = [(x0 + c, 0), (x1 - u(px - 1), 0), (x1, u(px - 1)), (x1, u(y1 - 6)), (x1 - u(6), u(y1)), (x0 + u(6), u(y1)),
                 (x0, u(y1 - 6)), (x0, c)]
    elif s == "china":
        e, rise = u(EAVE_E), u(EAVE_R)
        shape = list(reversed(eave_end_top(x0, 0, e, rise, -1))) + eave_end_top(x1, 0, e, rise, 1) + \
            step_pts("BR", (x1, u(y1)), u(8)) + step_pts("BL", (x0, u(y1)), u(8))
    else:   # two sheets: the left one a step taller, welded where they meet at the separator
        seam = u(xs[3])
        shape = [(x0 + u(8), -u(4)), (seam, -u(4)), (seam + u(6), u(1)), (x1 - u(px - 1), u(1)), (x1 + u(1), u(13)),
                 (x1 + u(2), u(y1 - 9)), (x1 - u(px - 2), u(y1 + 1)), (x0 + u(20), u(y1)), (x0 - u(2), u(y1 - 10)), (x0 - u(1), u(14))]
    P.panel([shape], S, s, 2.8, 6.5)
    groups = [(xs[1], xs[3] - 4), (xs[4], xs[6] - 4)]
    for i, (a, b) in enumerate(groups):
        P.tier([outline(s, u(a - 3), u(kt - 3), u(b + 3), u(kb + 3), u(6), seed=211 + i)], -1.4, 1.0, S["floor"], spec=0.2, brush=0.6)
    sx = u(xs[3] + sec / 2 - 2)
    if s == "usa":
        P.paint([box(sx - u(0.4), u(kt + 8), sx + u(0.4), u(kb - 8))], (28, 32, 38))
        P.nut(sx, u(kt + 2), u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
        P.nut(sx, u(kb - 2), u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
    elif s == "china":
        for t in range(4):
            P.dome(sx, u(kt + 8) + t * (u(kh) - u(16)) / 3, u(1.0), 0.8, S["stud"], spec=0.9)
        lacquer(P, S, x0 + u(14), x1 - u(14), u(1.2), u(2.2))
        eave_tip(P, S, x0 - u(EAVE_E) * 0.5, -u(EAVE_R))
        eave_tip(P, S, x1 + u(EAVE_E) * 0.5, -u(EAVE_R))
        for a, b in ((xs[1], xs[2]), (xs[2], xs[3]), (xs[4], xs[5]), (xs[5], xs[6])):     # foot rivets, the same in every slot
            for xx in np.arange(u(a) + u(5), u(b), u((b - a) / max(1, round((b - a) / 10)))):
                P.dome(xx, u(y1 - 2.6), u(0.9), 0.6, (176, 136, 52), spec=0.8)
    else:
        P.weld((u(xs[3]), -u(4)), (u(xs[3]) + u(6), u(1)))
        P.weld((u(xs[3]) + u(6), u(1)), (u(xs[3]) + u(6), u(y1 - 2)))
        by = u(kt + 12)
        P.nut(sx + u(1), by, u(2.0), 6, 1.0, S["stud"], rot=0.3)
        P.streak(sx + u(1), by + u(2), u(24), u(1.3))
        P.scratches(50, (x0, 0, x1, u(y1)))
    img = P.out()
    X = lambda v: int(round(at[0] + u(v)))
    return {"StripL": (img.crop((0, 0, X(xs[1]), img.height)), at),
            "StripChip": (img.crop((X(xs[1]), 0, X(xs[2]), img.height)), (0, at[1])),
            "StripSep": (img.crop((X(xs[3]), 0, X(xs[4]), img.height)), (0, at[1])),
            "StripKey": (img.crop((X(xs[4]), 0, X(xs[5]), img.height)), (0, at[1])),
            "StripR": (img.crop((X(xs[6]), 0, img.width, img.height)), (0, at[1]))}


def queue_plate(side, L):
    """A factory's queue tray, a step standing on the strip's room (mockup 6): a plate one chip row tall plus 6 over
    it and 6 under it down to the strip's top, square at its foot where it stands, cut the side's way above.  Drawn
    with two cell slots and cut: QueueL the left end (padx), QueueCell a chip's slot (chip + 4, tiled), QueueR."""
    S, s = SIDES[side], CODE_OF[side]
    ch, kh, px = L["chip"], L["h"], L["padx"]
    xs = [0, px, px + ch + 4, px + 2 * (ch + 4)]
    w, y1 = xs[-1] + px, kh + 12
    P, at = canvas(0, 0, w, y1, 230)
    x0, x1, yb = 0, u(w), u(y1)
    if s == "usa":
        c = u(10)
        shape = [(x0 + c, 0), (x1 - u(px - 1), 0), (x1, u(px - 1)), (x1, yb), (x0, yb), (x0, c)]
    elif s == "china":
        shape = step_pts("TL", (x0, 0), u(8)) + step_pts("TR", (x1, 0), u(min(8, px - 1))) + [(x1, yb), (x0, yb)]
    else:
        shape = [(x0 + u(6), -u(2)), (x1 - u(px - 1), u(1)), (x1 + u(1), u(12)), (x1, yb), (x0, yb), (x0 - u(1), u(10))]
    P.panel([shape], S, s, 2.6, 6.0)
    P.tier([outline(s, u(xs[1] - 3), u(3), u(xs[3] - 1), u(6 + kh + 3), u(6), seed=231)], -1.4, 1.0, S["floor"],
           spec=0.2, brush=0.6)
    if s == "usa":
        P.nut(u(px / 2), u(y1 - 8), u(1.6), 8, 0.9, S["stud"], rot=math.pi / 8)
    elif s == "china":
        lacquer(P, S, x0 + u(10), x1 - u(4), u(1.2), u(2.0))
    else:
        P.weld((u(2), u(y1 - 14)), (u(px - 1), u(y1 - 2)))
        P.scratches(20, (x0, 0, x1, yb))
    img = P.out()
    X = lambda v: int(round(at[0] + u(v)))
    return {"QueueL": (img.crop((0, 0, X(xs[1]), img.height)), at),
            "QueueCell": (img.crop((X(xs[1]), 0, X(xs[2]), img.height)), (0, at[1])),
            "QueueR": (img.crop((X(xs[3]), 0, img.width, img.height)), (0, at[1]))}


def chip_seg(side, L, on):
    """One health segment under a selected type's portrait, in the side's light; Off an empty socket you can see."""
    S = SIDES[CODE_OF[side]]
    w = 4 if L is STRIP_COMPACT else 5
    P, at = canvas(0, 0, w, 5, 97)
    if on:
        m = P.tier([box(0, 0, u(w), u(5))], 0.6, 0.3, S["lit"], spec=0.6, brush=0)
        P.emit[m] += np.array(S["lit"], np.float32) * 0.35
        P.paint([box(0, 0, u(w), u(0.8))], tuple(min(255, c + 60) for c in S["lit"]))
    else:
        P.tier([box(0, 0, u(w), u(5))], -0.6, 0.3, (14, 16, 18), spec=0.2, brush=0)
        P.paint([box(0, 0, u(w), u(0.6))], (84, 90, 98))
    return P.out(shadow=False), at


def stamp(side, L):
    """The count's plate on a chip's band: a stamped plate, two rivets."""
    S, s = SIDES[side], CODE_OF[side]
    x0, y0, x1, y1 = L["stamp"]
    w, h = x1 - x0, y1 - y0
    P, at = canvas(0, 0, w, h, 310)
    P.tier([outline(s, 0, 0, u(w), u(h), u(2.5), seed=310)], 1.0, 0.5, S["lip"], spec=0.5, brush=0.5)
    P.tier([box(u(1.4), u(1.4), u(w - 1.4), u(h - 1.4))], -0.8, 0.4, (18, 20, 22), spec=0.2, brush=0)
    return P.out(shadow=False), at


# ------------------------------------------------------------------------------------------------ the build drawer
def drawer_edge(side):
    """The drawer's left edge, a 120 tall run tiled down the screen: shell, lip and the start of the floor, the
    side's fittings in it; the floor runs off its right end into DrawerFloor."""
    S, s = SIDES[side], CODE_OF[side]
    h = 120
    P = Plate(-u(PAD), 0, u(22), u(h), 500)
    at = (int(round(u(PAD))), 0)
    x = u(6)
    if s == "gla":
        shape = [(x + u(4), 0), (u(40), 0), (u(40), u(h)), (x - u(2), u(h)), (x - u(4), u(h - 30)), (x + u(3), u(h - 36)), (x + u(2), u(50)),
                 (x - u(5), u(42)), (x - u(4), u(10))]
    else:
        shape = box(x, 0, u(40), u(h))
    m = P.tier([shape], 3.0, 2.0, S["flange"], spec=0.25)
    d = ndi.distance_transform_edt(np.pad(m, ((SS * 40, SS * 40), (0, 0)), mode="wrap"))[SS * 40:-SS * 40]
    P.tier(d > u(3.5) * SS, 1.8, 1.2, S["steel"], spec=0.65 if s == "usa" else 0.45)
    P.tier(d > u(9.0) * SS, -1.6, 1.0, S["floor"], spec=0.3 if s == "usa" else 0.2)
    if s == "usa":
        P.nut(x + u(6), u(60), u(2.1), 8, 1.0, S["stud"], rot=math.pi / 8)
        P.paint([box(x + u(5.6), u(20), x + u(6.4), u(48))], (30, 34, 40))
        P.paint([box(x + u(5.6), u(72), x + u(6.4), u(100))], (30, 34, 40))
    elif s == "china":
        for yy in np.arange(u(6), u(h), u(12)):
            P.dome(x + u(5), yy, u(1.1), 0.8, S["stud"], spec=0.9)
        P.paint([box(x + u(8.5), 0, x + u(10.5), u(h))], S["accent"], spec=0.95)
        P.paint([box(x + u(10.5), 0, x + u(11), u(h))], GOLD, spec=0.9)
    else:
        P.nut(x + u(4), u(80), u(2.3), 6, 1.0, S["stud"], rot=0.6)
        P.streak(x + u(4), u(82), u(36), u(1.5))
        P.edge_rust(m, 7.0, 0.4)
        P.scratches(14, (x, 0, u(22), u(h)))
    img = P.out(wrap=True)
    return img.crop((0, 0, int(round(at[0] + u(22))), img.height)), at


def floor_tile(side, seed, col_k=1.0, sink=0.0):
    """A floor tiled across a sheet: the side's brushed or cast floor, its grain wrapping at the tile's edges."""
    S, s = SIDES[side], CODE_OF[side]
    P = Plate(0, 0, u(128), u(128), seed)
    m = np.ones(P.hg.shape, bool)
    P.tier(m, -sink, 0, tuple(v * col_k for v in S["floor"]), spec=0.3 if s == "usa" else 0.2, brush=0.6)
    if s == "gla":
        P.scratches(30, (0, 0, u(128), u(128)))
    return P.render(wrap=True), (0, 0)


def bed(side):
    """A category's row: a sunk bed with the plaque's seat at its left, drawn for a run and cut into its ends and a
    64 wide run that tiles."""
    S, s = SIDES[side], CODE_OF[side]
    w = 90 + 2 * 64 + 10
    P, at = canvas(0, 0, w, BED_H, 520)
    P.tier([box(-u(PAD), -u(PAD), u(w + PAD), u(BED_H + PAD))], 0.0, 0, S["floor"], spec=0.2, brush=0.6)
    P.tier([outline(s, -u(2), -u(2), u(w + 2), u(BED_H + 2), u(10), seed=520)], -2.0, 1.2, tuple(v * 0.6 for v in S["floor"]),
           spec=0.15, brush=0.4)
    img = P.out(shadow=False, wrap=True)
    X = lambda v: int(round(at[0] + u(v)))
    return {"BedL": (img.crop((0, 0, X(90), img.height)), at), "BedC": (img.crop((X(90), 0, X(154), img.height)), (0, at[1])),
            "BedR": (img.crop((X(w - 10), 0, img.width, img.height)), (0, at[1]))}


BED_RULE = (4, 100)     # dp: the rule standing between a row's buildings and the order in its last place


def bed_rule(side):
    """A rule set into the bed between the tiles and an order: a sunk groove with its lit lip, the side's fitting at
    each end (an octagon stud, a gold rivet, a weld bead)."""
    S, s = SIDES[side], CODE_OF[side]
    w, h = BED_RULE
    P, at = canvas(0, 0, w, h, 535)
    P.tier([box(0, 0, u(w), u(h))], -1.4, 0.4, (12, 13, 15), spec=0.2, brush=0)
    edge = GOLD if s == "china" else S["lip"]
    P.paint([box(u(w - 1.2), u(3), u(w), u(h - 3))], edge, spec=0.7)
    if s == "usa":
        for yy in (u(2), u(h - 2)):
            P.nut(u(w / 2), yy, u(1.6), 8, 0.8, S["stud"], rot=math.pi / 8)
    elif s == "china":
        for yy in (u(2), u(h / 2), u(h - 2)):
            P.dome(u(w / 2), yy, u(1.2), 0.8, S["stud"], spec=0.9)
    else:
        P.weld((u(w / 2), u(h * 0.62)), (u(w / 2), u(h * 0.8)), r=u(0.7))
        P.nut(u(w / 2), u(3), u(1.7), 6, 0.9, S["stud"], rot=0.8)
        P.streak(u(w / 2), u(5), u(18), u(1.1))
    return P.out(shadow=False), at


def plaque(side, glyph, lit):
    """The category's tab: raised steel at the bed's left, its glyph struck in, a count socket under it."""
    S, s = SIDES[side], CODE_OF[side]
    w, h = 80, 114
    P, at = canvas(0, 0, w, h, 530)
    if lit:
        P.halo((0, 0, u(w), u(h)), S["lit"], 5, 0.5)
    m = P.tier([outline(s, 0, 0, u(w), u(h), u(8), seed=530, square="TR BR")], 2.6, 1.0, S["steel"], spec=0.5, brush=0.8)
    if lit:
        P.rim(m, S["lit"], 0.9, 1.4)
    P.emboss(glyph, u(w / 2), u(30), u(40), S, state="armed" if lit else "n")
    cp = (u(w / 2 - 12), u(h - 26), u(w / 2 + 12), u(h - 8))
    P.tier([box(*cp)], -1.0, 0.5, (20, 20, 22), spec=0.2, brush=0)
    if s == "usa":
        for yy in (u(5), u(h - 5)):
            P.nut(u(w - 5), yy, u(1.7), 8, 0.9, S["stud"], rot=math.pi / 8)
    elif s == "china":
        for yy in np.arange(u(8), u(h - 4), u(10)):
            P.dome(u(w - 3.5), yy, u(1.0), 0.7, S["stud"], spec=0.9)
        P.paint([box(u(3), u(3), u(5), u(h - 3))], S["accent"], spec=0.95)
    else:
        P.weld((u(w - 2), u(6)), (u(w - 2), u(h - 6)))
        P.nut(u(6), u(6), u(1.8), 6, 0.9, S["stud"], rot=1)
        P.streak(u(6), u(8), u(30), u(1.3))
    return P.out(), at


TILE_WELL = (5, 12, 115, 100)        # the cameo window in a tile's body (110 x 88: 120 x 96 at about 1.4x)
TILE_NAME = (121, 5, 201, 40)
TILE_POWER = (121, 45, 201, 72)
TILE_PRICE = (121, 83, 201, 107)
TILE_PRICE_GLA = (121, 52, 201, 104)  # the GLA has no power: its price takes the power's row too, a taller glass
TILE_NEED = (121, 45, 201, 107)       # a locked tile's prerequisite: the needed building's cameo, red rimmed


def tile(side, state):
    """A build tile: the cameo window at the left, the name, power and price wells to its right (the GLA: name and a
    taller price, no power).  S short of money (a hazard foot on the price), I locked (dim, no price: a red rimmed
    well where the code lays the needed building's cameo, Lock over the picture and Link between them)."""
    S, s = SIDES[side], CODE_OF[side]
    w, h = TILE
    seed = 610
    P, at = canvas(0, 0, w, h, seed)
    frame(P, s, (0, 0, u(w), u(h)), seed, "dim" if state == "I" else "n")
    f = [u(v) for v in TILE_WELL]
    P.tier([well_outline(s, f[0] - u(1.5), f[1] - u(1.5), f[2] + u(1.5), f[3] + u(1.5), seed=seed)], 0.8, 0.5, S["lip"], spec=0.5)
    poly = well_outline(s, *f, seed=seed)
    P.tier([poly], -2.2, 0.8, S["glass"], glass=True, brush=0)
    n = [u(v) for v in TILE_NAME]
    P.tier([box(*n)], -0.9, 0.5, (26, 28, 32), spec=0.2, brush=0)
    if state == "I":
        nd = [u(v) for v in TILE_NEED]
        P.tier([box(nd[0] - u(1.2), nd[1] - u(1.2), nd[2] + u(1.2), nd[3] + u(1.2))], 0.6, 0.4, (150, 40, 30), spec=0.5, brush=0)
        nm = P.tier([box(*nd)], -1.8, 0.6, S["glass"], glass=True, brush=0)
        P.rim(nm, (226, 64, 46), 0.85, 1.0)
    else:
        if s != "gla":
            pw = [u(v) for v in TILE_POWER]
            P.tier([outline(s, *pw, u(4), seed=seed + 2)], 0.9, 0.5, S["lip"], spec=0.5, brush=0.6)
            P.tier([box(pw[0] + u(2), pw[1] + u(2), pw[2] - u(2), pw[3] - u(2))], -1.6, 0.5, (16, 18, 20), spec=0.2, brush=0)
            P.emboss("bolt", pw[0] + u(14), (pw[1] + pw[3]) / 2, u(18), S)
        pr = [u(v) for v in (TILE_PRICE if s != "gla" else TILE_PRICE_GLA)]
        P.tier([outline(s, *pr, u(4), seed=seed + 1)], -1.6, 0.6, S["glass"], glass=True, brush=0)
        if state == "S":
            for k in range(14):
                xx = pr[0] + u(2) + k * u(6)
                if xx + u(5) > pr[2] - u(2):
                    break
                P.paint([[(xx, pr[3] - u(4.5)), (xx + u(3), pr[3] - u(4.5)), (xx + u(5), pr[3] - u(1)), (xx + u(2), pr[3] - u(1))]],
                        (200, 50, 36), spec=0.3)
    if s == "usa":
        P.nut(u(w - 5), u(4.5), u(1.5), 8, 0.8, S["stud"], rot=math.pi / 8)
    elif s == "china":
        P.dome(u(w - 4), u(4), u(1.0), 0.7, S["stud"], spec=0.9)
        P.dome(u(w - 4), u(h - 4), u(1.0), 0.7, S["stud"], spec=0.9)
    else:
        P.nut(u(w - 4.5), u(h / 2), u(1.6), 6, 0.9, S["stud"], rot=seed)
        P.streak(u(w - 4.5), u(h / 2 + 2), u(20), u(1.2))
    return P.out(), at, poly


def lock(side):
    S = SIDES[CODE_OF[side]]
    P, at = canvas(0, 0, 52, 52, 613)
    hx, hy = u(26), u(26)
    P.tier([box(hx - u(24), hy - u(5), hx + u(24), hy + u(5))], 3.2, 0.8, S["steel"], spec=0.6, brush=0.4)
    for xx in (hx - u(19), hx + u(19)):
        P.dome(xx, hy, u(1.8), 1.0, S["stud"], spec=0.8)
    P.tier([box(hx - u(14), hy - u(14), hx + u(14), hy + u(18))], 0.0, 0, (0, 0, 0), spec=0)
    P.a[P.mask([box(hx - u(14), hy - u(14), hx + u(14), hy + u(18))])] = 0
    P.tier([box(hx - u(24), hy - u(5), hx + u(24), hy + u(5))], 3.2, 0.8, S["steel"], spec=0.6, brush=0.4)
    for xx in (hx - u(19), hx + u(19)):
        P.dome(xx, hy, u(1.8), 1.0, S["stud"], spec=0.8)
    P.emboss("lock", hx, hy + u(1), u(34), S, dh=2.4, colours={"ink": (214, 214, 214)}, groove=False)
    return P.out(), at


def glyph_piece(side, kind, size, seed=615, colours=None):
    """A glyph standing on nothing, raised in the side's finish, for the code to lay where it names."""
    S = SIDES[CODE_OF[side]]
    P, at = canvas(0, 0, size, size, seed)
    P.emboss(kind, u(size / 2), u(size / 2), u(size), S, dh=1.8, colours=colours, groove=False)
    return P.out(), at


def plate_with_well(side, w, h, seed, wells, glyph=None):
    """A raised plate in the side's frame with sunk glass wells (body dp rects) for the code's portrait and words."""
    S, s = SIDES[side], CODE_OF[side]
    P, at = canvas(0, 0, w, h, seed)
    P.tier([outline(s, 0, 0, u(w), u(h), u(7), seed=seed)], 1.4, 0.8, S["flange"], spec=0.3)
    P.tier([outline(s, u(1.6), u(1.6), u(w - 1.6), u(h - 1.6), u(6), seed=seed)], 0.6, 0.6, S["steel"], spec=0.4)
    polys = []
    for i, (x0, y0, x1, y1, kind) in enumerate(wells):
        r = [u(v) for v in (x0, y0, x1, y1)]
        if kind == "well":
            poly = well_outline(s, *r, seed=seed + i)
            P.tier([poly], -2.0, 0.8, S["glass"], glass=True, brush=0)
            polys.append(poly)
        elif kind == "glass":
            P.tier([outline(s, *r, u(4), seed=seed + i)], -2.0, 0.8, S["glass"], glass=True, brush=0)
        elif kind == "track":
            P.tier([box(*r)], -1.2, 0.4, (4, 6, 8), spec=0.2, brush=0, glass=True)
            P.paint([box(r[0], r[3], r[2], r[3] + u(0.5))], (60, 66, 74))
        elif kind in ("amber", "red"):
            lamp_socket(P, s, (r[0] + r[2]) / 2, (r[1] + r[3]) / 2, AMBER if kind == "amber" else RED)
        elif kind == "bolt":
            P.emboss("bolt", (r[0] + r[2]) / 2, (r[1] + r[3]) / 2, r[3] - r[1], S)
        elif kind == "build":
            P.emboss("build", (r[0] + r[2]) / 2, (r[1] + r[3]) / 2, r[3] - r[1], S)
    if s == "usa":
        P.nut(u(w - 4.5), u(h / 2), u(1.5), 8, 0.8, S["stud"], rot=math.pi / 8)
    elif s == "china":
        for yy in (u(4), u(h - 4)):
            P.dome(u(w - 4), yy, u(0.95), 0.7, S["stud"], spec=0.9)
    else:
        P.nut(u(4.5), u(4.5), u(1.5), 6, 0.9, S["stud"], rot=seed)
        P.streak(u(4.5), u(6), u(12), u(1.1))
    return P.out(), at, polys


BUILDER_WELL = (4, 4, 64, 52)
MONEY_PLATE = [(3, 3, 255, 47, "glass"), (111, 18, 113, 32, "bolt"), (128, 21, 219, 29, "track"), (225, 19, 237, 31, "amber"),
               (241, 19, 253, 31, "red")]
MONEY_PLATE_GLA = (140, [(3, 3, 137, 47, "glass")])     # no power: the plate holds the money alone
BUILDING_WELL = [(3, 3, 117, 47, "glass"), (12, 34, 108, 40, "track"), (6, 8, 28, 30, "build")]


# ------------------------------------------------------------------------------------------------ the unit card
def nine_master(side, kind, seed=700):
    """A closed plate drawn at a size the slices are cut from: Card the sheet (shell, lip, floor, the side's
    fittings at its corners), Well a sunk glass panel.  Corners stay as drawn, edges are made plain along their
    stretch (the mean down that axis) so the code can stretch them; the centre is the floor's plain colour."""
    S, s = SIDES[side], CODE_OF[side]
    c = CARD_NINE if kind == "Card" else WELL_NINE
    n = 4 * c
    P, at = canvas(0, 0, n, n, seed)
    if kind == "Card":
        P.panel([outline(s, 0, 0, u(n), u(n), u(16), seed=seed)], S, s, 2.6, 7.0)
        if s == "usa":
            for x, y in ((u(6), u(6)), (u(n - 6), u(6)), (u(6), u(n - 6)), (u(n - 6), u(n - 6))):
                P.nut(x, y, u(1.8), 8, 0.9, S["stud"], rot=math.pi / 8)
        elif s == "china":
            lacquer(P, S, u(c), u(n - c), u(3), u(2.2))
            for x in (u(4.5), u(n - 4.5)):
                for k in range(3):
                    P.dome(x, u(c + 4 + k * 6), u(1.0), 0.7, S["stud"], spec=0.9)
                    P.dome(x, u(n - c - 4 - k * 6), u(1.0), 0.7, S["stud"], spec=0.9)
        else:
            P.nut(u(n - 7), u(8), u(2.0), 6, 1.0, S["stud"], rot=0.4)
            P.streak(u(n - 7), u(10), u(14), u(1.4))
            P.nut(u(7), u(n - 9), u(1.8), 6, 1.0, S["stud"], rot=1.1)
    else:
        P.tier([outline(s, 0, 0, u(n), u(n), u(5), seed=seed)], -2.0, 0.8, S["glass"], glass=True, brush=0)
    img = P.out(shadow=(kind == "Card"), scan=False)
    a = np.asarray(img).astype(np.float32)
    o = at[0]
    cc = o + int(round(u(c)))
    e = a.shape[0] - cc
    out = {}
    cols = (("L", 0, cc), ("", cc, e), ("R", e, a.shape[1]))
    for vy, y0, y1 in (("T", 0, cc), ("", cc, e), ("B", e, a.shape[0])):
        for hx, x0, x1 in cols:
            part = a[y0:y1, x0:x1]
            if not vy:              # runs down: plain along y, 8 texels of it
                part = np.repeat(part.mean(axis=0, keepdims=True), 8, axis=0)
            if not hx:              # runs across: plain along x
                part = np.repeat(part.mean(axis=1, keepdims=True), 8, axis=1)
            out[kind + (vy + hx or "C")] = (Image.fromarray(np.clip(part, 0, 255).astype(np.uint8), "RGBA"),
                                            (o if hx == "L" else 0, o if vy == "T" else 0))
    return out


def seg(side, w, h, on, col=None):
    S = SIDES[CODE_OF[side]]
    col = col or S["lit"]
    P, at = canvas(0, 0, w, h, 98)
    if on:
        m = P.tier([box(0, 0, u(w), u(h))], 0.6, 0.3, col, spec=0.6, brush=0)
        P.emit[m] += np.array(col, np.float32) * 0.3
        P.paint([box(0, 0, u(w), u(1.0))], tuple(min(255, c + 60) for c in col))
    else:
        P.tier([box(0, 0, u(w), u(h))], -0.6, 0.3, (14, 16, 18), spec=0.2, brush=0)
        P.paint([box(0, 0, u(w), u(0.8))], (84, 90, 98))
    return P.out(shadow=False), at


def chevron(side, on):
    P, at = canvas(0, 0, 20, 10, 707)
    pts = [(0, 0), (u(10), u(5)), (u(20), 0), (u(20), u(4)), (u(10), u(9.5)), (0, u(4))]
    col = GOLD if on else (70, 66, 58)
    P.tier([pts], 1.4, 0.5, col, spec=0.9 if on else 0.3, brush=0)
    return P.out(shadow=on), at


def upgrade(side, on):
    """An upgrade's cameo frame on the card: a well for the code's cameo; On wears the tick plate at its corner."""
    S, s = SIDES[side], CODE_OF[side]
    img, at, poly = key(side, 80, 66, state="L" if on else "", seed=720)
    if not on:
        return img, at, poly
    P, tat = canvas(0, 0, 80, 66, 721)
    cx, cy = u(68), u(54)
    P.tier([outline(s, cx - u(10), cy - u(10), cx + u(10), cy + u(10), u(3), seed=721)], 1.4, 0.6, S["accent"], spec=0.6, brush=0)
    P.emboss("tick", cx, cy, u(15), S, groove=False)
    t = P.out()
    img = img.copy()
    img.alpha_composite(t)
    return img, at, poly, t      # t, the tick plate, goes back over the rim after its window is cut


# ------------------------------------------------------------------------------------------------ every piece
CODE_OF = {s: s for s in SIDES}
CODE_OF.update({n: c for n, c in CODE.items()})
CMD_GLYPHS = ("attack", "guard", "stop", "capture", "evac", "release", "rally", "place", "cancel", "page", "flash", "trap", "detector",
              "force", "route")


def name(kind):
    return kind[0].upper() + kind[1:]


def pieces(side_name):
    """{name: (image, body origin texel)} for one side."""
    s = CODE[side_name]
    out = {}

    def add(n, v):
        out[n] = (v[0], v[1])

    def add_rim(n, v):
        img, at, poly = v[:3]
        out[n] = (img, at)
        rim = rim_of(img, at, poly)
        if len(v) > 3:              # a layer standing over the window (the upgrade's tick) survives the cut
            rim.alpha_composite(v[3])
        out[n.replace("Cell", "CellRim").replace("Chip", "ChipRim").replace("Tile", "TileRim").replace("Upgrade", "UpgradeRim")
            if n[:4] in ("Powe", "Chip", "Tile", "Upgr", "Cloc") else n + "Rim"] = (rim, at)

    add("PodLeft", pod(s, False))
    add("PodRight", pod(s, True))
    add("PodLeftWide", pod(s, False, True))
    add("PodRightWide", pod(s, True, True))
    for st in ("", "L"):
        add("KeyChat" + st, key(s, POD_KEY, POD_KEY, "chat", st, seed=46))
        add("KeyBeacon" + st, key(s, POD_KEY, POD_KEY, "beacon", st, seed=47))
    add("Keel", keel(s))
    for st in ("", "L"):
        add("KeyMenu" + st, key(s, POD_KEY, POD_KEY, "menu", st, seed=41))
    for st in ("", "L", "I", "R"):
        add("KeyAlert" + st, key(s, POD_KEY, POD_KEY, "alert", st, seed=43))
    for st in ("", "L", "I"):
        add("KeyPowers" + st, key(s, POD_KEY, POD_KEY, "powers", st, seed=44))
    for st in ("", "L"):
        add("KeyCam" + st, key(s, POD_KEY, POD_KEY, "camera", st, seed=48))
    add("CamDial", cam_dial(s))
    for st in ("", "L"):
        add("CamPuck" + st, cam_puck(s, st == "L"))
    add("MatchClock", match_clock(s, False))
    add("MatchClockCompact", match_clock(s, True))
    for n, g in (("Sun", "sun"), ("Moon", "moon"), ("Blood", "bloodmoon"), ("Skull", "skull"), ("Wave", "wave")):
        add("Clock" + n, clock_glyph(s, g))
    for step in range(8):
        add("ClockArrow%d" % step, clock_glyph(s, "gatearrow%d" % step))
    add("ClockSeat", clock_seat(s, CLOCK_SEAT))
    add("ClockSeatSmall", clock_seat(s, CLOCK_SEAT_SMALL))
    for n, g in (("Sun", "sun"), ("Moon", "moon"), ("Blood", "bloodmoon")):
        add("ClockRide" + n, clock_ride(s, g))
    for st in ("", "G"):
        add_rim("ClockCell" + st, key(s, CLOCK_CELL[0], CLOCK_CELL[1], None, st, seed=470, band=CLOCK_BAND, label=True))
    for st in ("", "L", "G"):
        add("KeyGeneral" + st, key(s, POD_KEY, POD_KEY, "general", st, seed=45, ribbon=True))
    add("Scope", scope(s, False))
    add("ScopeI", scope(s, True))
    add("Notch", notch(s))
    add("LampAmber", lamp(s, AMBER))
    add("LampRed", lamp(s, RED))
    add("Medallion", medallion(s))
    add("Pip", pip(s))
    for n, v in power_tray(s).items():
        add(n, v)
    for lit in (False, True):
        cell = power_cell(s, lit)
        add_rim("PowerCell" + ("L" if lit else ""), cell)
    for n, v in power_overlays(s, out["PowerCell"][0].size, cell[1], cell[2]).items():
        out[n] = v
    add("LampGold", lamp(s, GOLD))
    add("RankStar", rank_star(s))
    for n, v in squad_rail(s).items():
        add(n, v)
    for st in ("", "L", "E"):
        add("Squad" + st, squad_tab(s, st))
    add("SquadPlus", squad_tab(s, "", plus=True))
    add("MapFrame", map_frame(s, 120))
    add("MapFrameCompact", map_frame(s, 108))
    add("Tower", tower(s))
    for i, (n, g) in enumerate(STEP):
        for st in ("", "L") + (("I",) if n != "Army" else ()) + (("K",) if n == "Add" else ()):
            add("Type" + n + st, key(s, STEP_KEY, STEP_KEY, g or worker_glyph(s), st, seed=60 + i, held=n in HELD_TYPES))
    for st in ("", "L"):
        add("Build" + st, key(s, BUILD, BUILD, "build", st, seed=12, band=18, gsize=0.8))
    for L, suffix in ((STRIP, ""), (STRIP_COMPACT, "Compact")):
        for n, v in strip(s, L).items():
            add(n + suffix, v)
        for n, v in queue_plate(s, L).items():
            add(n + suffix, v)
        for st in ("", "L"):
            # China's lit chip: a ring inside its frame, its halo bled past the chip onto its neighbours
            chip = key(s, L["chip"], L["h"], None, st, seed=300, band=L["band"], crisp=(s == "china"))
            add_rim("Chip" + st + suffix, chip)
        out["ChipSweep" + suffix] = build_ring(s, chip[0].size, chip[1], chip[2])
        add("ChipSeg" + suffix, chip_seg(s, L, True))
        add("ChipSegOff" + suffix, chip_seg(s, L, False))
        add("Stamp" + suffix, stamp(s, L))
        for st in ("", "L", "I"):
            add("Cmd" + st + suffix, key(s, L["key"], L["h"], None, st, seed=340, band=L["keyband"]))
            for g in CMD_GLYPHS:
                hz = s == "gla" and g in ("place", "attack")
                add("Cmd" + name(g) + st + suffix, key(s, L["key"], L["h"], g, st, seed=340 + len(g), band=L["keyband"], hazard=hz))
    out["DrawerEdge"] = drawer_edge(s)
    out["DrawerFloor"] = floor_tile(s, 501)
    for st in ("", "L"):
        add("DrawerClose" + st, key(s, 60, 58, "slide", st, seed=540, cuts={"TL": u(14), "BL": u(14)} if s == "usa" else None, gsize=0.62))
    img, at, polys = plate_with_well(s, 210, 56, 541, [BUILDER_WELL + ("well",), (72, 38, 202, 44, "track")])
    out["BuilderPlate"] = (img, at)
    mw, mwells = (258, MONEY_PLATE) if s != "gla" else MONEY_PLATE_GLA
    out["MoneyPlate"] = plate_with_well(s, mw, 50, 546, mwells)[:2]
    add("BedRule", bed_rule(s))
    out["BuildingWell"] = plate_with_well(s, 120, 50, 548, BUILDING_WELL)[:2]
    for n, v in bed(s).items():
        add(n, v)
    for cat, g in (("Economy", "drum"), ("Army", "barracks"), ("Defense", "turret")):
        for lit in (False, True):
            add("Plaque" + cat + ("L" if lit else ""), plaque(s, g, lit))
    for st in ("", "S", "I"):
        add_rim("Tile" + st, tile(s, st))
    for st in ("", "L"):
        add("OrderDetector" + st, key(s, 170, 108, "detector", st, seed=600, band=18, gsize=0.62))
    add("TitleBuild", glyph_piece(s, "build", 30))
    add("Lock", lock(s))
    add("Link", glyph_piece(s, "link", 20, colours={"red": (226, 70, 52)}))
    for kind in ("Card", "Well"):
        for n, v in nine_master(s, kind).items():
            out[n] = v
    out["CardFloor"] = floor_tile(s, 701, 0.92)
    for st in ("", "L"):
        add("CardClose" + st, key(s, 56, 56, "cancel", st, seed=710))
    for n, g in (("Dmg", "shell"), ("Rng", "range"), ("Spd", "speed"), ("Arm", "shield")):
        add("Stat" + n, glyph_piece(s, g, 24))
    add("LampOn", seg(s, 9, 14, True))
    add("LampOff", seg(s, 9, 14, False))
    add("HpSeg", seg(s, 8, 14, True, GREEN))
    add("HpSegOff", seg(s, 8, 14, False))
    for n, g in (("Infantry", "infantry"), ("Vehicle", "vehicle"), ("Aircraft", "aircraft"), ("Structure", "structure")):
        add("Armor" + n, glyph_piece(s, g, 28))
    for n in ("Cannon", "Gun", "Missile"):
        add("Weapon" + n, glyph_piece(s, n.lower(), WEAPON_GLYPH))
    for on in (False, True):
        add_rim("Upgrade" + ("On" if on else ""), upgrade(s, on))
    add("Chevron", chevron(s, True))
    add("ChevronOff", chevron(s, False))
    for n, g in (("SelectAll", "selectall"), ("Follow", "follow")):
        for st in ("", "L"):
            add(n + st, key(s, CARD_ACTION[0], CARD_ACTION[1], g, st, seed=730, band=22, gsize=0.55))
    return out


# ------------------------------------------------------------------------------------------------ packing and shipping
def texture_name(side, n):
    return "ReforgedHudTouchPc%s%d" % (side, n)


def ini_text(side, at, heights, origin):
    blocks = []
    for nm in sorted(at):
        n, (x0, y0, x1, y1) = at[nm]
        blocks.append("; origin %d %d\nMappedImage TouchP%s%s\n  Texture = %s.tga\n  TextureWidth = %d\n  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n"
                      % (origin[nm][0], origin[nm][1], nm, side, texture_name(side, n), A.SHEET, heights[n - 1], x0, y0, x1, y1))
    return "\n".join(blocks)


def check(side, named, origin):
    """What a layout leans on: pieces of one place share a size, tiles meet, slices share a height, and every key
    stays at least 48 dp."""
    for sfx in ("", "Compact"):
        hs = {named["Strip" + p + sfx].height for p in ("L", "Chip", "Key", "Sep", "R")}
        assert len(hs) == 1, "%s strip%s slices differ in height %s" % (side, sfx, hs)
        L = STRIP if not sfx else STRIP_COMPACT
        # a tiled slot is its pitch in dp to a texel (K is not whole); the code lays slots at their dp pitch
        assert abs(named["StripChip" + sfx].width - u(L["chip"] + 4)) <= 1, side
        assert abs(named["StripKey" + sfx].width - u(L["key"] + 4)) <= 1, side
        assert abs(named["QueueCell" + sfx].width - u(L["chip"] + 4)) <= 1, side
        assert len({named["Queue" + p + sfx].height for p in ("L", "Cell", "R")}) == 1, side
        assert L["key"] >= 48 and L["h"] >= 48, sfx
        x0, y0, x1, y1 = L["stamp"]     # the count plate inside the band and the rim's inner lip (its cut corner)
        c = min(L["chip"], L["h"]) * 0.2
        assert y0 >= L["h"] - 4 - L["band"] and y1 <= L["h"] - 4 and x1 + y1 - 2.5 < L["chip"] + L["h"] - 3.6 - 0.8 * c, sfx
        for g in CMD_GLYPHS:
            assert named["Cmd" + name(g) + sfx].size == named["Cmd" + sfx].size, g
    assert min(CLOCK_CELL) >= 48 and CAM_PUCK < CAM_DIAL - 2 * CAM_ARM
    # Display.h's HUD_PHONE_CLOCK_*: the compact clock fits 16:9's 91 dp of ribbon, both stand above the powers row (66)
    assert MATCH_CLOCK["size"] == (128, 60) and MATCH_CLOCK_COMPACT["size"] == (80, 60) and POD_FOOT > 60
    # the night's badge stands clear of the phase's mark, its time and its well's edge (review 23-2: it sat on the sun)
    for L in (MATCH_CLOCK, MATCH_CLOCK_COMPACT):
        (bx, by, br), (dx, dy), t, ph = L["badge"], L["disc"], L["time"], L["phase"]
        assert bx - br >= dx + CLOCK_GLYPH / 2 + 2 * br and bx - br >= t[2] and ph[0] <= bx - br and bx + br <= ph[2] \
            and ph[1] <= by - br and by + br <= ph[3], L
    for a, b in (("ClockCell", "ClockCellRim"), ("ClockCell", "ClockCellRimG"),("KeyCam", "KeyPowers"), ("CamPuck", "CamPuckL"),
                 ("PowerCell", "PowerCellRim"), ("Tile", "TileRim"),
                 ("Tile", "TileS"), ("Tile", "TileI"), ("Squad", "SquadPlus"), ("Upgrade", "UpgradeOn")):
        assert named[a].size == named[b].size, (a, b)
    assert len({named["SquadRail" + p].width for p in "TCB"}) == 1
    assert abs(named["SquadRailC"].height - u(TAB_H + 6)) <= 1, named["SquadRailC"].height
    assert len({named["PowerTray" + p].height for p in ("L", "Cell", "R")}) == 1
    assert abs(named["PowerTrayCell"].width - u(POWER + 4)) <= 1
    assert len({named["Bed" + p].height for p in "LCR"}) == 1
    a = np.asarray(named["TileRim"])[..., 3]
    o = origin["TileRim"]
    assert a[o[1] + int(u(56)), o[0] + int(u(60))] == 0 and a[o[1] + int(u(56)), o[0] + int(u(1))] == 255, "the tile's rim is not cut"
    for n in named:
        assert named[n].width <= A.SHEET - 2 * A.EDGE, n


def ship(side, sheets, at, origin):
    """The textures and the mapped INI into Code/Data, the same files into Run (a hard link where the volume allows)."""
    import hud_command_bar as H                  # its DXT5 block repair
    files = []
    for n, img in enumerate(sheets, 1):
        dds = os.path.join(DATA, TEXTURES, texture_name(side, n) + ".dds")
        A.write_dds(img, dds)
        H.dxt5_touch_up(dds, img)
        files.append((dds, TEXTURES))
    ini = os.path.join(DATA, MAPPED, "ReforgedHudTouchPc%s.ini" % side)
    with open(ini, "w", encoding="ascii", newline="\r\n") as f:
        f.write(ini_text(side, at, [img.height for img in sheets], origin))
    files.append((ini, MAPPED))
    for src, sub in files:
        dst = os.path.join(RUN, "Data" if sub == MAPPED else "", sub, os.path.basename(src))
        if os.path.exists(dst):
            os.remove(dst)
        try:
            os.link(src, dst)
        except OSError:
            shutil.copyfile(src, dst)
        assert filecmp.cmp(src, dst, shallow=False), "%s differs from %s after the copy" % (dst, src)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--png", help="write the sheets, every piece and a contact sheet as PNG here")
    ap.add_argument("--ship", action="store_true", help="write the textures and mapped INIs into Code/Data and Run")
    ap.add_argument("--side", choices=SIDE_NAMES)
    args = ap.parse_args()
    assert args.png or args.ship, "nothing to write: give --png DIR, --ship or both"
    for side in [args.side] if args.side else SIDE_NAMES:
        got = pieces(side)
        named = {n: v[0] for n, v in got.items()}
        origin = {n: v[1] for n, v in got.items()}
        check(side, named, origin)
        at, count = A.packing({n: img.size for n, img in named.items()})
        sheets = [Image.new("RGBA", (A.SHEET, h), (0, 0, 0, 0)) for h in A.sheet_heights(at, count)]
        for nm, (n, bx) in at.items():
            A.put(sheets[n - 1], named[nm], bx)
        print("%s: %d pieces on %d sheets" % (side, len(named), count), flush=True)
        if args.png:
            os.makedirs(os.path.join(args.png, side), exist_ok=True)
            for n, img in enumerate(sheets, 1):
                img.save(os.path.join(args.png, texture_name(side, n) + ".png"))
            for nm, img in named.items():
                img.save(os.path.join(args.png, side, "TouchP" + nm + ".png"))
            with open(os.path.join(args.png, "origins-%s.txt" % side), "w") as f:
                f.write("".join("%s %d %d\n" % (n, *origin[n]) for n in sorted(origin)))
            A.contact(named, side, os.path.join(args.png, "contact-%s.png" % side))
        if args.ship:
            ship(side, sheets, at, origin)
        print(side, "done", flush=True)


if __name__ == "__main__":
    main()
