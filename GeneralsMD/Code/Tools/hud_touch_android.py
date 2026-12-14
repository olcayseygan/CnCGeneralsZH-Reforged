"""The Android twin-thumb HUD's art (-touch), each side its own: the radial corner console the owner picked on
2026-12-13 (direction C), with the single-weight glyph set, the state language and the name plate of direction B.

Every piece is painted for its own place and size, K texels a dp (TouchControls' ART_PIXELS_PER_DP), as a height
field per piece (a near-black shell, a bevelled lip, a sunk well or glass, the side's fittings) lit from the top
left, drawn at SS times and box filtered.  The sides differ in silhouette and fittings, never in colour alone:
America machined (45 degree cuts, octagon studs, blue enamel trim, brushed satin), China terraced (stepped
corners, red lacquer, gold studs and rivet rows, cast metal), the GLA scavenged (ragged scrap, welded patches, odd
hex bolts, rust, hand-sprayed glyphs and hazard paint).

Pieces are TouchA<Piece><Side> (Side America, China or Gla, the suffix TouchControls' imageNamed adds), packed on
ReforgedHudTouchAndroid<Side><n> (2048 square DXT5, the last cut to the power of two it needs, n from 1; Pillow 11.2
or later writes DXT5) and mapped by
MappedImages/HandCreated/ReforgedHudTouchAndroid<Side>.ini.  Where each piece stands (dp):

    ActBody, ActFace<F>   centred on the act key's centre; the body is the corner housing (radius 60, grown square
                          into the screen's corner), a face is the lens and its trim ring cut from the same housing
                          painted for F, ending where its trim ring's shape ends (glow and feather follow the ring,
                          never a disc), laid over the body: Ground (attack-move), Own (the army), Enemy, Capture,
                          Enter, Repair, Rally, Place, Fire (an aimed power), Cancel (under an open wheel).
                          The glyph (ACT_GLYPH dp) stands ACT_GLYPH_DP over the lens's middle; the code writes
                          the face's one short word under it.
    Key<K>{,P,I}          centred on the key: Select, Move, Stop, Cancel 48 dp; Context (a bare body: the code lays
                          the side's Glyph<G> of its job on it), Build, Units, Powers 54 dp with the lip on the side
                          their wheel opens (OUTER's angles), Team 54 dp on the left row, its lip up and right
                          (TEAM_FACE); Alert{,P,I,L,R} and
                          Idle{,P,I} 48 dp (L a fresh alert's amber ring, R an alarm's red rim, beaten by the code).
                          P is pressed (the well sunk deeper, the glyph lit), I passive (dim glyph, the well shut
                          by a cover of slanting steel bars round a clear porthole, the glyph PASSIVE_GLYPH of its
                          size).  KeyPowers{Shade,Sweep,Edge,Ready} are flat layers on the POWERS key's own canvas the
                          code cuts by angle round its centre: the grey of a power still charging, a ring of constant
                          width inscribed in the well for the share charged, the same ring near white for the sweep's
                          leading edge, the ring in READY's colour with an outward bloom once one is ready; the
                          rings stop short of the glyph.  Rally{,P,I} (over POWERS), Menu{,P} (the top right gear),
                          Chat{,P} and Players{,P} (the top left's keys), Force{,P} and Route{,P} (the PC bar's FIRE
                          and PATH) 48 dp.  The game draws every key at its own size round its centre, glyph only,
                          no plate.
    FanWedge              the open fan's lit sector, a disc FAN_WEDGE_DP across at half density the code cuts a
                          wedge of from the key's centre (drawImageWedge): the slot darkened, the side's light
                          rising to a rim at the reach, clear inside the cancel ring.
    PipBase               centred on a 48 dp key's rim at 45 degrees (ALERT's lower right): home, its hold.
    Rails, RailsNarrow    the two curved tracks the keys stand on; anchored like the wheel pieces below.  Narrow is
                          the 16:9 and 4:3 one, its outer rail cut round the slot the focus area reaches (NARROW_GAP).
    Stick, Knob{,P}       centred on the stick: the base for a 60 dp radius stick with its direction notches cut
                          in the rim and a see-through floor, the knob 52 dp.
    Cross<S>              centred on the crosshair: Ground, Own, Enemy, Capture, Enter.  Each differs in shape as
                          well as colour: Ground the open ticks, Enemy the ring, Capture the flag and Enter the arrow
                          in the middle where the others have the pip.
    WheelBed, WheelInner<n>, Rails
                          act-anchored: the act key's centre is at (w - M, h - M) of the piece, M = ANCHOR_DP.
                          The bed carries the outer ring's six slots (OUTER_RING, 15 degrees each from 180 to
                          270, the window, the price lane at the rim) and the cancel zone round the housing;
                          WheelInner<n> the inner ring of n (2, 3 or 4) category slots (INNER_RING).
    WheelLitOuter<i>, WheelLitInner<n>_<i>
                          a lit slot's raised trim, centred on the slot's middle (radius (r0 + r1) / 2, the
                          slot's middle angle): the bright rim, its glow round it, a band of light fading in over
                          the cameo, a shadow under it for the lift; see-through inside so the cameo shows.
    Lock                  the lock chain and padlock, centred on a locked slot's window.
    Tag{L,C,R}            the lit item's name plate, a 3-slice 26 dp tall; R ends in the pointer.
    Ribbon{Wide,Compact}  the top left plate, its top left corner on the screen's: minimap glass at
                          (SAFE_SIDE + 6, 8) 96 dp, the money well, the power well, the rank socket (RIBBON).
    Rank{,L}              centred on the rank socket's key: the side's rank glyph and its promotion tab, L lit
                          while a point waits (the count is the code's).
    TrayCap, TrayCell, TrayEnd
                          the selection tray from the top right corner, 64 dp tall, its top on the screen's: the
                          cap (its shadow's PAD on the left, TRAY_CAP texels of plate after it) with the group card,
                          a cell per selected type (TRAY_STEP texels each, tiled, never stretched), the end with
                          the menu key's gear socket to the screen's right edge.
    TrayCount, TraySlot   the selection tray as the code lays it today, TRAY_SOCKET dp each, top left at their
                          place: the count socket (army glyph, the code's figure, a health trough TRAY_BAR) and a
                          type's cell (portrait window TRAY_WINDOW, foot plate TRAY_FOOT for its "x3").
    Rail, RailThumb       the slim zoom rail (ZOOM_W x ZOOM_H dp, centred in ZOOM's track) and its thumb; Compass
                          the N strip (120 x 24 dp, centred in TURN's track) and CompassThumb, TURN's frame over it.
    Badge{L,C,R}, Chip{L,C,R}
                          the gold count badge (IDLE's count seated on its rim; the code writes the figure in dark
                          ink) and the tray's +N chip, 3-slices 18 dp tall, no shadow.
    Sheet{TL,T,TR,L,C,R,BL,B,BR}, Well{...}, SheetKey{,L,Prime}{L,C,R}
                          the map and menu sheets filling the safe area (9-slice, flush with the top), the big
                          map's bezel, and the sheets' row keys (3-slice, 56 dp tall: plain, lit, the one primary).
    Glyph<G>              the glyph set at 32 dp in the side's finish, for fan items, sheet rows and the code.

    python Tools/hud_touch_android.py --png DIR [--side America|China|Gla]   every sheet, piece and a contact sheet
    python Tools/hud_touch_android.py --ship                                 the dds and INIs into Code/Data and Run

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

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.normpath(os.path.join(HERE, "..", "Data"))
RUN = os.path.normpath(os.path.join(HERE, "..", "..", "Run"))
TEXTURES, MAPPED = os.path.join("Art", "Textures"), os.path.join("INI", "MappedImages", "HandCreated")

K = 3.125                       # texels a dp: TouchControls' ART_PIXELS_PER_DP
SHEET, GAP, EDGE = 2048, 5, 2
SIDE_NAMES = ("America", "China", "Gla")
CODE = {"America": "usa", "China": "china", "Gla": "gla"}

# the layout the pieces are painted for, dp (TouchControls.cpp's SAFE_SIDE, SAFE_FOOT, STICK_RADIUS)
SAFE_SIDE, SAFE_FOOT = 36, 18
RH = 60                         # the act housing's radius round the act key's centre
LENS = 0.70                     # the lens's radius, a share of RH
ACT_GLYPH = 40                  # the face's glyph, dp square, over the lens's middle
ACT_GLYPH_DP = 6                # the glyph this far over the centre: the code writes the face's one word under it, at
                                # TouchControls' ACT_WORD_DP, inside the lens
CMD, WHL, PAD = 48, 54, 8       # a command key, a wheel key, the shadow's room round a piece
R1, R2, RAIL_W = 94, 142, 14    # the rails' radii from the act centre and their width
INNER = {"Select": 191, "Move": 225, "Stop": 259}
# the outer ring's wheel keys (A2's layout): CONTEXT on the foot where TEAM stood in the mockup, which went to the
# left thumb's row with ALERT and IDLE; on a screen whose focus area reaches the 208 degree slot (16:9, 4:3) BUILD
# stands at 174 and CONTEXT on the foot left of it, so the outer rail is cut round that slot (RailsNarrow)
OUTER = {"Context": 174, "Build": 208, "Units": 242, "Powers": 276}
OUTER_SEED = {"Team": 60, "Build": 61, "Units": 62, "Powers": 63, "Context": 64}
TEAM_FACE = 315                 # TEAM's lip on the left row: up and right, the way its fan opens toward the crosshair
NARROW_GAP = (189, 234)         # RailsNarrow's outer rail is cut between these angles: the first run ends past BUILD
                                # (at 174), the second starts under UNITS (231 to 253), so no bare stub shows in the slot
STICK_R, KNOB = 60, 52
ANCHOR_DP = 48                  # act-anchored pieces: the act centre this far in from their right and foot
INNER_RING = (66, 140, 180, 270)
OUTER_RING = (146, 250, 180, 270, 6)
SLOT_GAP = 1.6                  # degrees between slots
BED_EXT = 262
TRAY_H, TRAY_STEP, TRAY_CAP = 64, 175, 220      # dp; a cell's and the cap's width in texels (56 dp, 70.4 dp)

L = np.array([-0.50, -0.62, 0.60]); L /= np.linalg.norm(L)
HALF = L + np.array([0, 0, 1.0]); HALF /= np.linalg.norm(HALF)

SIDES = {
    "usa": dict(
        metric="edt",
        shell=((30, 36, 46), "brushed", 0.25, 18), face=((124, 136, 152), "brushed", 0.55, 26),
        face2=((92, 104, 122), "brushed", 0.45, 22), trim=((52, 82, 190), "enamel", 0.7, 40),
        trim_lit=((96, 146, 255), "enamel", 0.8, 40), stud=((176, 184, 196), "brushed", 0.8, 30),
        glass=((14, 20, 30), "glass", 0.9, 70), floor=((20, 28, 40), "brushed", 0.3, 20),
        glyph=((200, 214, 234), "brushed", 0.8, 34), glyph_dim=((136, 146, 160), "brushed", 0.4, 20), glyph_kind="stamp",
        accent=(110, 186, 255), ink=(236, 242, 250), paint="enamel"),
    "china": dict(
        metric="cheb",
        shell=((34, 22, 20), "cast", 0.2, 14), face=((118, 106, 92), "cast", 0.4, 20),
        face2=((90, 80, 70), "cast", 0.35, 18), trim=((164, 30, 22), "lacquer", 1.0, 70),
        trim_lit=((226, 56, 36), "lacquer", 1.0, 70), stud=((222, 172, 66), "gold", 1.0, 34),
        glass=((30, 12, 10), "glass", 0.9, 70), floor=((40, 16, 14), "lacquer", 0.6, 40),
        glyph=((226, 178, 70), "gold", 1.0, 34), glyph_dim=((156, 126, 74), "cast", 0.4, 20), glyph_kind="cast",
        accent=(255, 196, 82), ink=(250, 236, 206), paint="lacquer"),
    "gla": dict(
        metric="edt",
        shell=((44, 33, 24), "scrap", 0.12, 10), face=((150, 126, 88), "scrap", 0.3, 14),
        face2=((116, 96, 66), "scrap", 0.25, 12), trim=((204, 158, 40), "paint", 0.3, 14),
        trim_lit=((246, 196, 70), "paint", 0.4, 16), stud=((150, 140, 124), "scrap", 0.5, 20),
        # the well behind a glyph an even dark tone, about 20% luminance: the dented, mottled glass ate the white
        # glyphs on it (review 19-2)
        glass=((54, 51, 40), "flat", 0.2, 10), floor=((50, 46, 32), "dent", 0.3, 12),
        glyph=((246, 234, 196), "paint", 0.2, 10), glyph_dim=((170, 160, 130), "paint", 0.1, 8), glyph_kind="spray",
        accent=(255, 162, 52), ink=(242, 232, 208), paint="paint"),
}
RED, AMBER, GREEN, GOLD = (255, 66, 50), (255, 176, 48), (96, 236, 104), (242, 194, 48)
FRIEND = (124, 226, 150)        # the crosshair on something of yours
READY = {"usa": (84, 222, 255), "china": (255, 200, 58), "gla": (255, 168, 40)}    # a charged power's ring: cyan, gold, amber
PASSIVE_GLYPH = 0.65            # a passive key's glyph, a share of its rest size, so the cover's bars ring it clear


# ---------------------------------------------------------------------------------------------- the painter
class Art:
    """One piece: a height field, an albedo and a coverage at ss times its texel size, lit and box filtered.
    Coordinates are texels of the piece (dp * K), (0, 0) its own corner inside the pad."""

    def __init__(self, w, h, pad=PAD * K, seed=0, side="usa", ss=3):
        self.S = S = ss
        self.dp, self.seed, self.side, self.sname = K, seed, SIDES[side], side
        self.pad = pad
        self.w, self.h = w, h
        self.cw, self.ch = int(math.ceil(w + 2 * pad)), int(math.ceil(h + 2 * pad))
        sh = (self.ch * S, self.cw * S)
        self.hgt = np.zeros(sh, np.float32)
        self.alb = np.zeros(sh + (3,), np.float32)
        self.spec = np.zeros(sh, np.float32)
        self.gloss = np.full(sh, 20.0, np.float32)
        self.cov = np.zeros(sh, bool)
        self.alpha = np.ones(sh, np.float32)
        self.glassm = np.zeros(sh, bool)
        self.emit = np.zeros(sh + (3,), np.float32)
        self._tex = {}
        yy, xx = np.mgrid[0:sh[0], 0:sh[1]]
        self.X = (xx / S - pad).astype(np.float32)
        self.Y = (yy / S - pad).astype(np.float32)

    def P(self, pts):
        return [((x + self.pad) * self.S, (y + self.pad) * self.S) for x, y in pts]

    def canvas(self):
        return Image.new("L", (self.cw * self.S, self.ch * self.S), 0)

    def mask(self, polys):
        im = self.canvas()
        d = ImageDraw.Draw(im)
        for p in polys:
            d.polygon(self.P(p), fill=255)
        return np.array(im) > 127

    def lines(self, pts, w, closed=False):
        im = self.canvas()
        q = self.P(pts + ([pts[0]] if closed else []))
        ImageDraw.Draw(im).line(q, fill=255, width=max(1, int(w * self.S)), joint="curve")
        return np.array(im) > 127

    def disc(self, x, y, r):
        return np.hypot(self.X - x, self.Y - y) < r

    def ang(self, cx, cy):
        return np.degrees(np.arctan2(self.Y - cy, self.X - cx)) % 360

    def dist(self, m, metric=None, open_=()):
        S = self.S
        metric = metric or self.side["metric"]
        k = int(self.pad * S) + 2
        pads = ((k if "top" in open_ else 0, k if "bottom" in open_ else 0), (k if "left" in open_ else 0, k if "right" in open_ else 0))
        mm = np.pad(m, pads, mode="edge") if open_ else m
        if metric == "cheb":
            d = ndi.distance_transform_cdt(mm, metric="chessboard").astype(np.float32)
        else:
            d = ndi.distance_transform_edt(mm).astype(np.float32)
        if open_:
            d = d[pads[0][0]: pads[0][0] + m.shape[0], pads[1][0]: pads[1][0] + m.shape[1]]
        return d / S

    def tex(self, kind):
        S = self.S
        if kind not in self._tex:
            rng = np.random.default_rng(self.seed * 7 + sum(map(ord, kind)))
            g = rng.standard_normal(self.hgt.shape).astype(np.float32)
            if kind == "brushed":
                n = ndi.gaussian_filter(g, (0.6 * S, 16 * S)); n /= n.std() + 1e-6
                t = 1 + 0.05 * n + 0.025 * ndi.gaussian_filter(g, 0.5)
            elif kind == "cast":
                n = ndi.gaussian_filter(g, 2.5 * S); n /= n.std() + 1e-6
                t = 1 + 0.06 * n + 0.03 * ndi.gaussian_filter(g, 0.6)
            elif kind in ("scrap", "dent"):
                n = ndi.gaussian_filter(g, 3.0 * S); n /= n.std() + 1e-6
                t = 1 + 0.08 * n + 0.05 * ndi.gaussian_filter(g, 0.6)
            elif kind == "lacquer":
                n = ndi.gaussian_filter(g, 6 * S); n /= n.std() + 1e-6
                t = 1 + 0.03 * n
            elif kind == "gold":
                n = ndi.gaussian_filter(g, 1.5 * S); n /= n.std() + 1e-6
                t = 1 + 0.05 * n
            elif kind == "paint":
                n = ndi.gaussian_filter(g, 1.2 * S); n /= n.std() + 1e-6
                t = 1 + 0.10 * n
            else:
                t = 1 + 0.012 * ndi.gaussian_filter(g, 1.0)
            self._tex[kind] = t.astype(np.float32)
        return self._tex[kind]

    def material(self, m, mat):
        rgb, kind, spec, gloss = mat
        t = self.tex(kind)[m]
        self.alb[m] = np.array(rgb, np.float32)[None, :] * t[:, None]
        self.spec[m] = spec
        self.gloss[m] = gloss
        self.glassm[m] = kind == "glass"
        if kind == "scrap":
            self._rust(m)
        if kind == "dent":
            self._dents(m)

    def _rust(self, m):
        S = self.S
        rng = np.random.default_rng(self.seed + 991)
        g = ndi.gaussian_filter(rng.standard_normal(self.hgt.shape).astype(np.float32), (7 * S, 1.6 * S))
        g /= g.std() + 1e-6
        speck = ndi.gaussian_filter(rng.standard_normal(self.hgt.shape).astype(np.float32), 0.7)
        r = np.clip((g - 1.3) * 1.9 + speck * 0.15, 0, 0.95) * m
        self.alb = self.alb * (1 - r[..., None] * 0.92) + np.array((96, 46, 22), np.float32) * r[..., None] * 0.92
        self.spec = self.spec * (1 - r * 0.85)

    def _dents(self, m):
        rng = np.random.default_rng(self.seed + 517)
        g = ndi.gaussian_filter(rng.standard_normal(self.hgt.shape).astype(np.float32), 7 * self.S)
        g /= g.std() + 1e-6
        self.hgt[m] += (g[m] * 0.32 * self.dp).astype(np.float32)

    def layer(self, m, height_dp, bevel_dp, mat, open_=(), metric=None, profile="lin"):
        d = self.dist(m, metric, open_)
        p = np.clip(d / (bevel_dp * self.dp), 0, 1)
        if profile == "round":
            p = np.sqrt(1 - (1 - p) ** 2)
        self.hgt += (height_dp * self.dp * p).astype(np.float32)
        self.material(m, mat)
        self.cov |= m
        return d

    def sink(self, m, depth_dp, bevel_dp, mat, metric=None, open_=()):
        d = self.dist(m, metric, open_)
        p = np.clip(d / (bevel_dp * self.dp), 0, 1)
        self.hgt -= (depth_dp * self.dp * p).astype(np.float32)
        self.material(m, mat)
        return d

    def paint(self, m, mat, depth_dp=0.0):
        self.material(m, mat)
        if depth_dp:
            self.hgt[m] -= depth_dp * self.dp

    def dome(self, x, y, r, h_dp, mat):
        d = np.hypot(self.X - x, self.Y - y)
        m = d < r
        z = np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1)) * h_dp * self.dp
        self.hgt = np.where(m, self.hgt + z, self.hgt).astype(np.float32)
        self.material(m, mat)
        self.cov |= m

    def stud(self, x, y, r, mat, sides=8, rot=22.5, h_dp=1.6):
        pts = [(x + r * math.cos(math.radians(rot + i * 360 / sides)), y + r * math.sin(math.radians(rot + i * 360 / sides)))
               for i in range(sides)]
        m = self.mask([pts])
        p = np.clip(self.dist(m, "edt") / (0.45 * r), 0, 1)
        self.hgt += (h_dp * self.dp * p).astype(np.float32)
        self.material(m, mat)
        self.cov |= m

    def bolt(self, x, y, r, rot=0.0):
        """GLA hex bolt: a hex head with a dark ring of shadow round it."""
        self.hgt[self.disc(x, y, r * 1.4)] -= 0.5 * self.dp
        self.stud(x, y, r, ((150, 140, 124), "scrap", 0.5, 20), 6, rot, 1.8)

    def weld(self, a, b, r):
        n = max(2, int(math.hypot(b[0] - a[0], b[1] - a[1]) / (r * 0.9)))
        rng = np.random.default_rng(int(a[0] * 31 + a[1] * 17) % 9999)
        for i in range(n + 1):
            t = i / n
            self.dome(a[0] + (b[0] - a[0]) * t + rng.normal(0, r * 0.15), a[1] + (b[1] - a[1]) * t + rng.normal(0, r * 0.15),
                      r * rng.uniform(0.8, 1.1), 0.9, ((92, 78, 60), "scrap", 0.4, 16))

    def scratches(self, m, n, seed):
        rng = np.random.default_rng(seed)
        im = self.canvas()
        d = ImageDraw.Draw(im)
        for _ in range(n):
            x, y = rng.uniform(0, self.w), rng.uniform(0, self.h)
            a, ln = rng.uniform(0, math.pi), rng.uniform(4, 14) * self.dp
            d.line(self.P([(x, y), (x + ln * math.cos(a), y + ln * math.sin(a))]), fill=255, width=max(1, self.S // 2))
        s = (np.array(im) > 0) & m
        self.alb[s] = np.minimum(self.alb[s] * 1.4 + 22, 255)

    def hazard(self, region, seed, step_dp=5.0, chip=0.35):
        """GLA: hand-painted hazard slashes clipped to region, the paint chipped."""
        u = (self.X + self.Y) / (step_dp * self.dp)
        stripe = (np.floor(u) % 2 == 0)
        rng = np.random.default_rng(seed)
        n = ndi.gaussian_filter(rng.standard_normal(self.hgt.shape).astype(np.float32), 1.1 * self.S)
        keep = n / (n.std() + 1e-6) > (chip * 2 - 1.2)
        self.paint(region & stripe & keep, ((222, 172, 44), "paint", 0.3, 12), 0.08)
        self.paint(region & ~stripe & keep, ((30, 26, 20), "paint", 0.2, 10), 0.08)

    def glow(self, m, rgb, k=1.0, blur_dp=0.0):
        a = m.astype(np.float32)
        if blur_dp:
            a = ndi.gaussian_filter(a, blur_dp * self.dp * self.S) * 1.6
        self.emit += a[..., None] * np.array(rgb, np.float32) * k

    def glyph(self, kind, cx, cy, size):
        """The glyph set's mask, size texels square centred on (cx, cy)."""
        N = max(4, int(round(size * self.S)))
        im = self.canvas()
        im.paste(icon(kind, N), (int(round((cx + self.pad) * self.S - N / 2)), int(round((cy + self.pad) * self.S - N / 2))))
        return np.array(im) > 127

    def emboss(self, kind, cx, cy, size, lit=None, dim=False, k=1.0, fade=1.0):
        """A glyph pressed out of the surface in the side's finish (sprayed stencil paint on the GLA).  fade below 1
        mixes its colour toward the glass and lowers it, as a glyph seen faintly."""
        m = self.glyph(kind, cx, cy, size)
        mat = self.side["glyph_dim"] if dim else self.side["glyph"]
        if fade < 1.0:
            mat = (tuple(int(v * fade + g * (1 - fade)) for v, g in zip(mat[0], self.side["glass"][0])),) + mat[1:]
            k *= fade
        if lit and not dim:
            mat = (tuple(min(255, int(v * 0.55 + c * 0.55)) for v, c in zip(mat[0], lit)),) + mat[1:]
        if self.side["glyph_kind"] == "spray":
            S = self.S
            halo = ndi.gaussian_filter(m.astype(np.float32), 0.8 * self.dp * S)
            rng = np.random.default_rng(self.seed + 313)
            sp = (rng.random(m.shape) < halo * 0.45) & ~m & self.cov
            self.alb[sp] = self.alb[sp] * 0.45 + np.array(mat[0], np.float32) * 0.55
            n = ndi.gaussian_filter(rng.standard_normal(m.shape).astype(np.float32), 0.8 * S)
            # a 1 dp dark keyline round the stencil, so a pale glyph holds its edge on the scrap (review 19-2)
            self.paint((self.dist(~m, "edt") < 1.0 * self.dp) & ~m & self.cov, ((20, 16, 12), "flat", 0.05, 6))
            self.paint(m & ~(n / (n.std() + 1e-6) > 2.1), mat, -0.12)
        else:
            p = np.clip(self.dist(m, "edt") / (0.6 * self.dp), 0, 1)
            self.hgt += (1.0 * self.dp * p * k).astype(np.float32)
            self.material(m, mat)
        if lit and not dim:
            self.glow(m, lit, 0.45, 1.8)
            self.emit[m] += np.array(lit, np.float32) * 0.25
        return m

    def ring_glow(self, cx, cy, r, w, rgb, k=1.0):
        im = self.canvas()
        ImageDraw.Draw(im).ellipse(self.P([(cx - r, cy - r)])[0] + self.P([(cx + r, cy + r)])[0], outline=255,
                                   width=max(1, int(w * self.S)))
        m = np.array(im) > 0
        self.emit += ndi.gaussian_filter(m.astype(np.float32), 1.2 * self.dp * self.S)[..., None] * np.array(rgb, np.float32) * 0.9 * k
        self.emit += m[..., None] * np.array(rgb, np.float32) * 0.8 * k
        return m

    def hatch(self, m, step_dp=5.0):
        """B's passive key: a slot cover over the well, raised bars of the face's steel slanting across the glass, so
        a key with nothing to do reads as shut on dark ground, not by its grey glyph alone (dark slashes on dark glass
        did not show at the key's size)."""
        u = (self.X - self.Y) / (step_dp * self.dp)
        s = m & ((u - np.floor(u)) < 0.40)
        rgb, kind, spec, gloss = self.side["face2"]
        self.hgt[s] += 0.6 * self.dp
        # the GLA's bars painted flat: rusted scrap bars over its well read as mud at a key's size (review 19-2)
        self.material(s, (tuple(v * (0.85 if kind == "scrap" else 0.62) for v in rgb), "flat" if kind == "scrap" else kind,
                          spec * 0.5, gloss))

    def render(self, shadow=True, sh_off=(1.6, 2.6), sh_blur=2.2, sh_k=0.62):
        S = self.S
        gy, gx = np.gradient(self.hgt)
        gx, gy = gx * S, gy * S
        nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1)
        nx, ny = -gx * nz, -gy * nz
        diff = np.clip(nx * L[0] + ny * L[1] + nz * L[2], 0, 1)
        sp = np.clip(nx * HALF[0] + ny * HALF[1] + nz * HALF[2], 0, 1) ** self.gloss * self.spec
        blur = ndi.gaussian_filter(self.hgt, 2.2 * self.dp * S)
        ao = np.clip(1 - np.maximum(blur - self.hgt, 0) / (self.dp * 4.0), 0.45, 1)
        rgb = self.alb * ((0.20 + 1.30 * diff) * ao)[..., None] + (sp * 235)[..., None]
        rows = ((np.arange(self.hgt.shape[0]) // S) % 3 == 0)[:, None]
        g = self.glassm
        rgb[g & rows] *= 0.76
        sheen = np.clip(1 - (self.X + self.Y * 1.4) / (self.w + self.h * 1.4) * 1.6, 0, 1) * 10
        rgb[g] += sheen[g][:, None]
        rgb = np.clip(rgb + self.emit, 0, 255)
        img = Image.fromarray(rgb.astype(np.uint8), "RGB").convert("RGBA")
        cover = (self.cov * np.clip(self.alpha, 0, 1) * 255).astype(np.uint8)
        img.putalpha(Image.fromarray(cover, "L"))
        out = img.resize((self.cw, self.ch), Image.BOX)
        if shadow:
            al = Image.fromarray(cover, "L").resize((self.cw, self.ch), Image.BOX)
            sh = Image.new("RGBA", out.size, (0, 0, 0, 0))
            sa = al.filter(ImageFilter.GaussianBlur(sh_blur * self.dp)).point(lambda v: int(v * sh_k))
            sh.paste(Image.new("RGBA", out.size, (0, 0, 0, 255)), (int(sh_off[0] * self.dp), int(sh_off[1] * self.dp)), sa)
            sh.alpha_composite(out)
            out = sh
        return out


# ---------------------------------------------------------------------------------------------- the glyph set
def icon(kind, N):
    """Direction B's one glyph set: filled silhouettes at one weight (strokes 0.15 of the box), drawn at 3x and
    reduced.  Returns an 'L' image N square."""
    M = N * 3
    im = Image.new("L", (M, M), 0)
    d = ImageDraw.Draw(im)
    S = lambda *v: [c * M for c in v]  # noqa: E731
    P = lambda pts: [(x * M, y * M) for x, y in pts]  # noqa: E731
    WT = 0.15

    def ring(cx, cy, r, wt=WT):
        d.ellipse(S(cx - r, cy - r, cx + r, cy + r), fill=255)
        d.ellipse(S(cx - r + wt, cy - r + wt, cx + r - wt, cy + r - wt), fill=0)

    def star(cx, cy, R, r, rot=-90, pts=5, fill=255):
        d.polygon(P([(cx + (R if i % 2 == 0 else r) * math.cos(math.radians(rot + 180 / pts * i)),
                      cy + (R if i % 2 == 0 else r) * math.sin(math.radians(rot + 180 / pts * i))) for i in range(2 * pts)]), fill=fill)

    def bar(x0, y0, x1, y1, wt=WT, fill=255):
        n = math.hypot(x1 - x0, y1 - y0)
        nx, ny = -(y1 - y0) / n * wt / 2, (x1 - x0) / n * wt / 2
        d.polygon(P([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)]), fill=fill)

    def rrect(x0, y0, x1, y1, r, fill=255):
        d.rounded_rectangle(S(x0, y0, x1, y1), radius=int(r * M), fill=fill)

    def chev(cy, w=0.30, h=0.20, t=WT):
        d.polygon(P([(0.5 - w, cy + h), (0.5, cy), (0.5 + w, cy + h), (0.5 + w, cy + h + t), (0.5, cy + t), (0.5 - w, cy + h + t)]), fill=255)

    if kind == "attack":                                   # a gun sight: ring, four posts, a pip
        ring(0.5, 0.5, 0.31)
        for a in range(4):
            c, s = math.cos(a * math.pi / 2), math.sin(a * math.pi / 2)
            bar(0.5 + c * 0.5, 0.5 + s * 0.5, 0.5 + c * 0.25, 0.5 + s * 0.25)
        d.ellipse(S(0.42, 0.42, 0.58, 0.58), fill=255)
    elif kind == "amove":                                  # attack-move: two chevrons climbing inside the sight's ring
        ring(0.5, 0.5, 0.46)
        chev(0.30)
        chev(0.50)
    elif kind == "select":                                 # the game's selection box: four corner ticks round a unit
        a, lo, hi = 0.3, 0.08, 0.92
        for sx, sy in ((lo, lo), (hi, lo), (lo, hi), (hi, hi)):
            dx, dy = (1 if sx == lo else -1), (1 if sy == lo else -1)
            d.polygon(P([(sx, sy), (sx + dx * a, sy), (sx + dx * a, sy + dy * WT), (sx + dx * WT, sy + dy * WT),
                         (sx + dx * WT, sy + dy * a), (sx, sy + dy * a)]), fill=255)
        d.polygon(P([(0.5, 0.33), (0.64, 0.5), (0.5, 0.67), (0.36, 0.5)]), fill=255)
    elif kind == "context":                                # CONTEXT at rest: four arrowheads closing on what is in the sight
        d.ellipse(S(0.41, 0.41, 0.59, 0.59), fill=255)
        for a in range(4):
            c, s = math.cos(a * math.pi / 2), math.sin(a * math.pi / 2)
            tip, back, half = 0.24, 0.46, 0.13
            d.polygon(P([(0.5 + c * tip, 0.5 + s * tip), (0.5 + c * back - s * half, 0.5 + s * back + c * half),
                         (0.5 + c * back + s * half, 0.5 + s * back - c * half)]), fill=255)
    elif kind == "move":
        d.polygon(P([(0.06, 0.4), (0.48, 0.4), (0.48, 0.16), (0.94, 0.5), (0.48, 0.84), (0.48, 0.6), (0.06, 0.6)]), fill=255)
    elif kind == "stop":                                   # a raised palm
        rrect(0.24, 0.44, 0.76, 0.94, 0.16)
        for x, top in ((0.25, 0.2), (0.375, 0.08), (0.5, 0.06), (0.625, 0.14)):
            rrect(x, top, x + 0.115, 0.6, 0.06)
        d.polygon(P([(0.7, 0.66), (0.86, 0.44), (0.96, 0.5), (0.8, 0.8)]), fill=255)
        d.ellipse(S(0.84, 0.4, 0.98, 0.54), fill=255)
        for x in (0.365, 0.49, 0.615):
            d.rectangle(S(x, 0.24, x + 0.01, 0.5), fill=0)
    elif kind == "units":                                  # a tank side on
        d.polygon(P([(0.04, 0.6), (0.96, 0.6), (0.88, 0.86), (0.12, 0.86)]), fill=255)
        rrect(0.26, 0.36, 0.66, 0.62, 0.08)
        d.rectangle(S(0.62, 0.43, 0.98, 0.53), fill=255)
        for x in (0.24, 0.42, 0.6, 0.78):
            d.ellipse(S(x - 0.06, 0.67, x + 0.06, 0.79), fill=0)
    elif kind == "build":                                  # a tower crane, solid
        d.rectangle(S(0.16, 0.18, 0.34, 0.88), fill=255)
        d.polygon(P([(0.06, 0.13), (0.94, 0.13), (0.94, 0.29), (0.06, 0.29)]), fill=255)
        d.polygon(P([(0.16, 0.13), (0.25, 0.0), (0.34, 0.13)]), fill=255)
        d.rectangle(S(0.72, 0.29, 0.8, 0.48), fill=255)
        d.polygon(P([(0.62, 0.48), (0.9, 0.48), (0.9, 0.62), (0.82, 0.72), (0.7, 0.72), (0.62, 0.62)]), fill=255)
        d.rectangle(S(0.04, 0.85, 0.5, 0.97), fill=255)
        for y in (0.36, 0.58):
            d.polygon(P([(0.2, y), (0.3, y + 0.08), (0.2, y + 0.16)]), fill=0)
    elif kind == "powers":                                 # a bomb diving onto its burst (the mockup's)
        def rot(pts, cx, cy, deg):
            ca, sa = math.cos(math.radians(deg)), math.sin(math.radians(deg))
            return [(cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca) for x, y in pts]
        bx, by = 0.60, 0.40
        body = [(bx + 0.17 * math.cos(t), by + 0.31 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 40)]
        d.polygon(P(rot(body, bx, by, -40)), fill=255)
        for sx in (-1, 1):
            fin = [(bx + sx * 0.05, by - 0.24), (bx + sx * 0.21, by - 0.48), (bx + sx * 0.02, by - 0.41)]
            d.polygon(P(rot(fin, bx, by, -40)), fill=255)
        band = rot([(bx - 0.18, by - 0.05), (bx + 0.18, by - 0.05)], bx, by, -40)
        bar(band[0][0], band[0][1], band[1][0], band[1][1], 0.05, 0)
        ox, oy = 0.24, 0.78
        for a_ in (140, 180, 220, 260, 300):
            d.polygon(P([(ox + 0.11 * math.cos(math.radians(a_ - 15)), oy + 0.11 * math.sin(math.radians(a_ - 15))),
                         (ox + 0.24 * math.cos(math.radians(a_)), oy + 0.24 * math.sin(math.radians(a_))),
                         (ox + 0.11 * math.cos(math.radians(a_ + 15)), oy + 0.11 * math.sin(math.radians(a_ + 15)))]), fill=255)
        d.ellipse(S(ox - 0.10, oy - 0.10, ox + 0.10, oy + 0.10), fill=255)
    elif kind == "rally":                                  # the rally flag, solid
        d.rectangle(S(0.16, 0.05, 0.31, 0.9), fill=255)
        d.polygon(P([(0.31, 0.06), (0.94, 0.27), (0.31, 0.52)]), fill=255)
        d.rectangle(S(0.06, 0.84, 0.52, 0.97), fill=255)
    elif kind == "repair":                                 # a wrench
        w = Image.new("L", (M, M), 0)
        wd = ImageDraw.Draw(w)
        wd.ellipse(S(0.3, 0.02, 0.7, 0.42), fill=255)
        wd.rectangle(S(0.42, 0.25, 0.58, 0.92), fill=255)
        wd.ellipse(S(0.4, 0.82, 0.6, 1.0), fill=255)
        wd.rectangle(S(0.43, 0.0, 0.57, 0.2), fill=0)
        im.paste(255, (0, 0), w.rotate(-45, resample=Image.BICUBIC, center=(M / 2, M / 2)))
    elif kind == "enter":                                  # a building and an arrow going through its door
        d.rectangle(S(0.38, 0.18, 0.96, 0.94), fill=255)
        d.polygon(P([(0.34, 0.2), (0.67, 0.04), (1.0, 0.2)]), fill=255)
        d.rectangle(S(0.58, 0.58, 0.8, 0.94), fill=0)
        d.polygon(P([(0.02, 0.68), (0.36, 0.68), (0.36, 0.56), (0.62, 0.76), (0.36, 0.96), (0.36, 0.84), (0.02, 0.84)]), fill=0)
        d.polygon(P([(0.0, 0.7), (0.34, 0.7), (0.34, 0.6), (0.56, 0.76), (0.34, 0.92), (0.34, 0.82), (0.0, 0.82)]), fill=255)
    elif kind == "capture":                                # your flag planted on a battlement (the mockup's)
        d.rectangle(S(0.10, 0.66, 0.90, 0.96), fill=255)
        for x in (0.26, 0.5, 0.74):
            d.rectangle(S(x - 0.06, 0.66, x + 0.06, 0.76), fill=0)
        d.rectangle(S(0.26, 0.02, 0.38, 0.66), fill=255)
        d.polygon(P([(0.38, 0.03), (0.90, 0.16), (0.38, 0.33)]), fill=255)
    elif kind == "team":                                   # a dog tag on its chain (the squad's number is the code's)
        rrect(0.04, 0.3, 0.96, 0.9, 0.22)
        d.ellipse(S(0.12, 0.52, 0.24, 0.64), fill=0)
        for i in range(4):
            x, y = 0.18 + i * 0.075, 0.24 - i * 0.065
            d.ellipse(S(x - 0.035, y - 0.035, x + 0.035, y + 0.035), fill=255)
        rrect(0.36, 0.46, 0.84, 0.74, 0.08, fill=0)
    elif kind == "army":                                   # three soldiers' busts, the middle one in front: the whole army
        for cx, cy, r, front in ((0.24, 0.40, 0.11, False), (0.76, 0.40, 0.11, False), (0.5, 0.34, 0.14, True)):
            if front:
                d.ellipse(S(cx - r - 0.05, cy - r - 0.05, cx + r + 0.05, cy + r + 0.05), fill=0)
                d.pieslice(S(cx - 0.30, cy + r + 0.02, cx + 0.30, cy + r + 0.62), 180, 360, fill=0)
            d.ellipse(S(cx - r, cy - r, cx + r, cy + r), fill=255)
            sw = 0.22 if front else 0.17
            d.pieslice(S(cx - sw, cy + r + 0.06, cx + sw, cy + r + 0.06 + 2 * sw), 180, 360, fill=255)
    elif kind == "players":                                # two commanders' busts, one behind the other: the match's players
        for cx, cy, r, front in ((0.34, 0.30, 0.13, False), (0.62, 0.42, 0.15, True)):
            if front:
                d.ellipse(S(cx - r - 0.06, cy - r - 0.06, cx + r + 0.06, cy + r + 0.06), fill=0)
                d.pieslice(S(cx - 0.34, cy + r - 0.02, cx + 0.34, cy + r + 0.66), 180, 360, fill=0)
            d.ellipse(S(cx - r, cy - r, cx + r, cy + r), fill=255)
            sw = 0.26 if front else 0.21
            d.pieslice(S(cx - sw, cy + r + 0.05, cx + sw, cy + r + 0.05 + 2 * sw), 180, 360, fill=255)
    elif kind == "alert":                                  # a siren and its rays
        d.pieslice(S(0.24, 0.32, 0.76, 0.84), 180, 360, fill=255)
        d.rectangle(S(0.24, 0.58, 0.76, 0.72), fill=255)
        d.rectangle(S(0.12, 0.74, 0.88, 0.9), fill=255)
        for a in (205, 240, 270, 300, 335):
            ra = math.radians(a)
            bar(0.5 + math.cos(ra) * 0.36, 0.58 + math.sin(ra) * 0.36, 0.5 + math.cos(ra) * 0.5, 0.58 + math.sin(ra) * 0.5, 0.11)
    elif kind == "idle":                                   # a worker's bust in a hard hat, a moon over it
        d.pieslice(S(0.06, 0.2, 0.7, 0.84), 180, 360, fill=255)
        d.rectangle(S(0.0, 0.5, 0.78, 0.6), fill=255)
        d.ellipse(S(0.2, 0.5, 0.56, 0.82), fill=255)
        d.rectangle(S(0.2, 0.58, 0.56, 0.62), fill=0)
        d.pieslice(S(0.04, 0.8, 0.72, 1.3), 180, 360, fill=255)
        d.ellipse(S(0.66, 0.02, 0.98, 0.34), fill=255)
        d.ellipse(S(0.58, -0.04, 0.88, 0.26), fill=0)
    elif kind == "cancel":
        bar(0.16, 0.16, 0.84, 0.84, 0.19)
        bar(0.84, 0.16, 0.16, 0.84, 0.19)
    elif kind == "place":                                  # a building dropping onto its footprint
        d.rectangle(S(0.3, 0.14, 0.7, 0.42), fill=255)
        d.polygon(P([(0.26, 0.16), (0.5, 0.02), (0.74, 0.16)]), fill=255)
        d.polygon(P([(0.32, 0.47), (0.5, 0.6), (0.68, 0.47), (0.68, 0.53), (0.5, 0.66), (0.32, 0.53)]), fill=255)
        d.polygon(P([(0.5, 0.68), (0.96, 0.82), (0.5, 0.96), (0.04, 0.82)]), fill=255)
        bar(0.27, 0.75, 0.73, 0.89, 0.035, 0)
        bar(0.73, 0.75, 0.27, 0.89, 0.035, 0)
    elif kind == "chat":                                   # a field radio with its handset hooked on
        rrect(0.08, 0.36, 0.66, 0.94, 0.06)
        bar(0.56, 0.38, 0.74, 0.04, 0.08)
        for y in (0.5, 0.6, 0.7):
            d.rectangle(S(0.16, y, 0.44, y + 0.045), fill=0)
        d.ellipse(S(0.48, 0.76, 0.6, 0.88), fill=0)
        rrect(0.72, 0.36, 0.92, 0.94, 0.08)
        d.rectangle(S(0.66, 0.5, 0.72, 0.6), fill=255)
    elif kind == "beacon":                                 # a flare on its stake
        star(0.5, 0.3, 0.3, 0.1, pts=8)
        d.ellipse(S(0.38, 0.18, 0.62, 0.42), fill=255)
        d.polygon(P([(0.42, 0.5), (0.58, 0.5), (0.56, 0.86), (0.44, 0.86)]), fill=255)
        d.rectangle(S(0.26, 0.86, 0.74, 0.97), fill=255)
    elif kind == "settings":                               # a gear stencil
        for i in range(8):
            a = math.radians(i * 45)
            bar(0.5 + math.cos(a) * 0.26, 0.5 + math.sin(a) * 0.26, 0.5 + math.cos(a) * 0.47, 0.5 + math.sin(a) * 0.47, 0.17)
        d.ellipse(S(0.16, 0.16, 0.84, 0.84), fill=255)
        d.ellipse(S(0.36, 0.36, 0.64, 0.64), fill=0)
    elif kind == "points":                                 # a general's star and a plus: points to spend
        star(0.42, 0.56, 0.42, 0.17)
        d.rectangle(S(0.72, 0.06, 0.82, 0.38), fill=255)
        d.rectangle(S(0.61, 0.17, 0.93, 0.27), fill=255)
    elif kind in ("zoomin", "zoomout"):                    # a magnifier
        ring(0.42, 0.42, 0.34, 0.12)
        bar(0.64, 0.64, 0.94, 0.94, 0.17)
        d.rectangle(S(0.25, 0.37, 0.59, 0.47), fill=255)
        if kind == "zoomin":
            d.rectangle(S(0.37, 0.25, 0.47, 0.59), fill=255)
    elif kind == "home":                                   # home, the base at a glance: a gabled house and its door
        d.polygon(P([(0.5, 0.04), (0.98, 0.48), (0.84, 0.48), (0.84, 0.96), (0.16, 0.96), (0.16, 0.48), (0.02, 0.48)]), fill=255)
        d.rectangle(S(0.40, 0.62, 0.60, 0.96), fill=0)
    elif kind == "base":                                   # a command centre: low block, tower, mast and dish
        d.rectangle(S(0.06, 0.56, 0.94, 0.92), fill=255)
        d.rectangle(S(0.3, 0.34, 0.66, 0.56), fill=255)
        d.rectangle(S(0.45, 0.1, 0.51, 0.34), fill=255)
        d.pieslice(S(0.58, 0.04, 0.94, 0.4), 90, 270, fill=255)
        d.rectangle(S(0.42, 0.72, 0.58, 0.92), fill=0)
        d.rectangle(S(0.14, 0.64, 0.32, 0.7), fill=0)
        d.rectangle(S(0.68, 0.64, 0.86, 0.7), fill=0)
    elif kind == "defense":                                # a gun turret
        d.polygon(P([(0.12, 0.94), (0.88, 0.94), (0.76, 0.68), (0.24, 0.68)]), fill=255)
        d.pieslice(S(0.22, 0.34, 0.78, 0.9), 180, 360, fill=255)
        d.rectangle(S(0.6, 0.44, 0.98, 0.54), fill=255)
    elif kind == "support":                                # a radar dish on its mast
        bowl = Image.new("L", im.size, 0)
        bd = ImageDraw.Draw(bowl)
        bd.pieslice(S(0.08, -0.1, 0.92, 0.74), 0, 180, fill=255)
        bd.ellipse(S(0.12, 0.16, 0.88, 0.48), fill=0)
        im.paste(255, (0, 0), bowl.rotate(35, resample=Image.BICUBIC, center=(0.5 * M, 0.32 * M)))
        bar(0.46, 0.4, 0.74, 0.16, 0.1)
        d.ellipse(S(0.66, 0.06, 0.84, 0.24), fill=255)
        d.rectangle(S(0.43, 0.48, 0.57, 0.8), fill=255)
        d.polygon(P([(0.22, 0.96), (0.5, 0.74), (0.78, 0.96)]), fill=255)
    elif kind == "factory":                                # a saw-roof factory and its stack
        d.polygon(P([(0.06, 0.92), (0.06, 0.46), (0.28, 0.6), (0.28, 0.46), (0.5, 0.6), (0.5, 0.46), (0.7, 0.6),
                     (0.7, 0.1), (0.9, 0.1), (0.9, 0.92)]), fill=255)
        d.rectangle(S(0.16, 0.72, 0.28, 0.92), fill=0)
        d.rectangle(S(0.4, 0.72, 0.52, 0.92), fill=0)
    elif kind == "infantry":                               # a soldier from the chest up, helmet and rifle
        d.pieslice(S(0.24, 0.06, 0.76, 0.56), 180, 360, fill=255)
        d.rectangle(S(0.18, 0.28, 0.82, 0.36), fill=255)
        d.ellipse(S(0.34, 0.3, 0.66, 0.6), fill=255)
        d.pieslice(S(0.06, 0.6, 0.94, 1.36), 180, 360, fill=255)
        bar(0.66, 0.98, 0.98, 0.5, 0.09, 0)
        bar(0.7, 0.96, 0.96, 0.56, 0.07)
    elif kind == "jet":                                    # a jet from above
        d.polygon(P([(0.5, 0.02), (0.57, 0.2), (0.57, 0.86), (0.43, 0.86), (0.43, 0.2)]), fill=255)
        d.polygon(P([(0.57, 0.36), (0.98, 0.66), (0.98, 0.74), (0.57, 0.62)]), fill=255)
        d.polygon(P([(0.43, 0.36), (0.02, 0.66), (0.02, 0.74), (0.43, 0.62)]), fill=255)
        d.polygon(P([(0.57, 0.74), (0.74, 0.96), (0.57, 0.92)]), fill=255)
        d.polygon(P([(0.43, 0.74), (0.26, 0.96), (0.43, 0.92)]), fill=255)
    elif kind == "bolt":
        d.polygon(P([(0.6, 0.0), (0.16, 0.58), (0.46, 0.58), (0.36, 1.0), (0.84, 0.38), (0.54, 0.38)]), fill=255)
    elif kind == "lock":                                   # a padlock
        ring(0.5, 0.34, 0.25, 0.12)
        d.rectangle(S(0.25, 0.34, 0.75, 0.42), fill=0)
        rrect(0.16, 0.4, 0.84, 0.96, 0.06)
        d.ellipse(S(0.43, 0.54, 0.57, 0.68), fill=0)
        d.rectangle(S(0.47, 0.62, 0.53, 0.82), fill=0)
    elif kind == "back":
        d.polygon(P([(0.04, 0.5), (0.46, 0.12), (0.46, 0.36), (0.94, 0.36), (0.94, 0.64), (0.46, 0.64), (0.46, 0.88)]), fill=255)
    elif kind == "play":
        d.polygon(P([(0.2, 0.06), (0.92, 0.5), (0.2, 0.94)]), fill=255)
    elif kind in ("expand", "collapse"):
        for sx in (-1, 1):
            for sy in (-1, 1):
                if kind == "expand":
                    X, Y = 0.5 + sx * 0.46, 0.5 + sy * 0.46
                    d.polygon(P([(X, Y), (X - sx * 0.30, Y), (X, Y - sy * 0.30)]), fill=255)
                    bar(X - sx * 0.12, Y - sy * 0.12, X - sx * 0.32, Y - sy * 0.32, 0.11)
                else:
                    X, Y = 0.5 + sx * 0.08, 0.5 + sy * 0.08
                    d.polygon(P([(X, Y), (X + sx * 0.30, Y), (X, Y + sy * 0.30)]), fill=255)
                    bar(X + sx * 0.12, Y + sy * 0.12, X + sx * 0.40, Y + sy * 0.40, 0.11)
    elif kind == "rotate":                                 # the turn: two arrows chasing round
        d.pieslice(S(0.06, 0.06, 0.94, 0.94), 200, 320, fill=255)
        d.pieslice(S(0.06, 0.06, 0.94, 0.94), 20, 140, fill=255)
        d.ellipse(S(0.21, 0.21, 0.79, 0.79), fill=0)
        for end in (320, 140):
            t = math.radians(end)
            px_, py_ = 0.5 + 0.36 * math.cos(t), 0.5 + 0.36 * math.sin(t)
            d.polygon(P([(px_ + math.cos(t) * 0.17, py_ + math.sin(t) * 0.17), (px_ - math.sin(t) * 0.2, py_ + math.cos(t) * 0.2),
                         (px_ - math.cos(t) * 0.17, py_ - math.sin(t) * 0.17)]), fill=255)
    else:
        raise KeyError(kind)
    return im.resize((N, N), Image.LANCZOS)


GLYPHS = ("attack", "amove", "select", "move", "stop", "units", "build", "powers", "rally", "repair", "enter", "capture",
          "team", "alert", "idle", "cancel", "place", "chat", "beacon", "settings", "points", "zoomin", "zoomout", "base",
          "defense", "support", "factory", "infantry", "jet", "bolt", "lock", "back", "play", "expand", "collapse", "rotate",
          "home", "context", "players")


# ---------------------------------------------------------------------------------------------- outlines
def polar(c, r, deg):
    return (c[0] + r * math.cos(math.radians(deg)), c[1] + r * math.sin(math.radians(deg)))


def octagon(cx, cy, r, cut=None):
    c = cut if cut is not None else r * (2 - math.sqrt(2))
    return [(cx - r + c, cy - r), (cx + r - c, cy - r), (cx + r, cy - r + c), (cx + r, cy + r - c),
            (cx + r - c, cy + r), (cx - r + c, cy + r), (cx - r, cy + r - c), (cx - r, cy - r + c)]


def stepped(cx, cy, r, s1, s2=None, rx=None, square=()):
    """China: a rectangle (half sizes rx, r) whose corners step in twice; corners named in square stay square."""
    rx = rx or r
    s2 = s2 if s2 is not None else s1
    x0, y0, x1, y1 = cx - rx, cy - r, cx + rx, cy + r

    def corner(name, X, Y, hx, hy):
        if name in square:
            return [(X, Y)]
        return [(X, Y + hy * (s1 + s2)), (X + hx * s1, Y + hy * (s1 + s2)), (X + hx * s1, Y + hy * s1),
                (X + hx * (s1 + s2), Y + hy * s1), (X + hx * (s1 + s2), Y)]
    return corner("tl", x0, y0, 1, 1) + corner("tr", x1, y0, -1, 1)[::-1] + corner("br", x1, y1, -1, -1) + corner("bl", x0, y1, 1, -1)[::-1]


def ragged(cx, cy, r, seed, n=9, lo=1.0, hi=1.2):
    rng = np.random.default_rng(seed)
    a0 = rng.uniform(0, 2 * math.pi)
    angs = sorted(a0 + 2 * math.pi * (i + rng.uniform(-0.25, 0.25)) / n for i in range(n))
    return [(cx + r * rng.uniform(lo, hi) * math.cos(a), cy + r * rng.uniform(lo, hi) * math.sin(a)) for a in angs]


def sector(c, r0, r1, a0, a1, side, seed=0, cut=5.0):
    """An annular sector in the side's cut: America chamfered corners, China stepped corners, the GLA jagged edges."""
    n = max(10, int(abs(a1 - a0) / 1.5))
    if side == "usa":
        k = cut
        ka0, ka1 = math.degrees(k / r1), math.degrees(k / max(r0, 1))
        outer = [polar(c, r1, a0 + ka0 + (a1 - a0 - 2 * ka0) * i / n) for i in range(n + 1)]
        inner = [polar(c, r0, a1 - ka1 - (a1 - a0 - 2 * ka1) * i / n) for i in range(n + 1)]
        return [polar(c, r1 - k, a0)] + outer + [polar(c, r1 - k, a1), polar(c, r0 + k, a1)] + inner + [polar(c, r0 + k, a0)]
    if side == "china":
        k = cut
        ka1, ka0 = math.degrees(k / r1), math.degrees(k / max(r0, 1))
        outer = [polar(c, r1, a0 + ka1 + (a1 - a0 - 2 * ka1) * i / n) for i in range(n + 1)]
        inner = [polar(c, r0, a1 - ka0 - (a1 - a0 - 2 * ka0) * i / n) for i in range(n + 1)]
        return ([polar(c, r1 - k, a0), polar(c, r1 - k, a0 + ka1)] + outer +
                [polar(c, r1 - k, a1 - ka1), polar(c, r1 - k, a1), polar(c, r0 + k, a1), polar(c, r0 + k, a1 - ka0)] + inner +
                [polar(c, r0 + k, a0 + ka0), polar(c, r0 + k, a0)])
    rng = np.random.default_rng(seed)
    outer = [polar(c, r1 - rng.uniform(0, cut * 0.6), a0 + (a1 - a0) * i / n) for i in range(n + 1)]
    inner = [polar(c, r0 + rng.uniform(0, cut * 0.5), a1 - (a1 - a0) * i / n) for i in range(n + 1)]
    outer[0] = polar(c, r1 - cut * 1.3, a0 + 0.6)
    inner[0] = polar(c, r0 + cut, a1 - 1.0)
    return outer + inner


def key_outline(side, r, seed, kind, c=None):
    c = c or (r, r)
    if side == "usa":
        return octagon(c[0], c[1], r * (0.94 if kind == "wheel" else 1.0))
    if side == "china":
        rr = r * (0.90 if kind == "wheel" else 0.97)
        st = max(4.0, r * 0.15)
        return stepped(c[0], c[1], rr, st, st * 0.85)
    return ragged(c[0], c[1], r * (0.86 if kind == "wheel" else 0.92), seed, n=7, lo=0.93, hi=1.16)


def well_poly(side, x0, y0, x1, y1, cut, seed=0):
    if side == "usa":
        return [(x0 + cut, y0), (x1 - cut, y0), (x1, y0 + cut), (x1, y1 - cut), (x1 - cut, y1), (x0 + cut, y1), (x0, y1 - cut), (x0, y0 + cut)]
    if side == "china":
        s = cut * 0.5
        return [(x0 + s, y0), (x1 - s, y0), (x1 - s, y0 + s), (x1, y0 + s), (x1, y1 - s), (x1 - s, y1 - s), (x1 - s, y1),
                (x0 + s, y1), (x0 + s, y1 - s), (x0, y1 - s), (x0, y0 + s), (x0 + s, y0 + s)]
    rng = np.random.default_rng(seed)
    j = lambda: rng.uniform(-cut * 0.22, cut * 0.22)  # noqa: E731
    return [(x0 + cut * 0.4 + j(), y0 + j() * 0.5), ((x0 + x1) / 2 + j(), y0 + abs(j()) * 0.4), (x1 - cut * 0.2, y0 + cut * 0.3 + j()),
            (x1 + j() * 0.4, (y0 + y1) / 2), (x1 - cut * 0.5 + j(), y1 + j() * 0.3), ((x0 + x1) / 2 + j(), y1 - abs(j()) * 0.5),
            (x0 + j() * 0.3, y1 - cut * 0.6), (x0 + abs(j()) * 0.4, (y0 + y1) / 2)]


def top_outline(side, pts_usa, cut, seed):
    """A top plate's foot given as an America outline (45 degree cuts); China steps every cut, the GLA roughs it."""
    if side == "usa":
        return pts_usa
    out = []
    if side == "china":
        for i, p in enumerate(pts_usa):
            q = pts_usa[(i + 1) % len(pts_usa)]
            out.append(p)
            dx, dy = q[0] - p[0], q[1] - p[1]
            if abs(dx) > 1e-3 and abs(dy) > 1e-3 and abs(abs(dx) - abs(dy)) < 1.0:
                out += [(p[0] + dx * 0.5, p[1]), (p[0] + dx * 0.5, p[1] + dy * 0.5), (p[0] + dx, p[1] + dy * 0.5)]
        return out
    rng = np.random.default_rng(seed)
    for i, p in enumerate(pts_usa):
        q = pts_usa[(i + 1) % len(pts_usa)]
        out.append((p[0] + rng.uniform(-cut * 0.15, cut * 0.15) if p[1] > 0 else p[0], p[1] + (rng.uniform(-cut * 0.2, 0) if p[1] > 0 else 0)))
        dx, dy = q[0] - p[0], q[1] - p[1]
        n = int(abs(dx) / (cut * 3.2))
        if p[1] > 0 and q[1] > 0 and n > 1:
            for j in range(1, n):
                out.append((p[0] + dx * j / n, p[1] + dy * j / n - rng.uniform(0, cut * 0.35)))
    return out


def d(v):
    return v * K


def mat_paint(side, rgb, spec=0.6, gloss=30):
    return (rgb, SIDES[side]["paint"], spec, gloss)


# ---------------------------------------------------------------------------------------------- keys
def key_art(side, size_dp, kind, glyph, face=225, seed=0, state="", lit=None, overlay=None):
    """A key drawn for its place.  kind: 'cmd' (a plain plate) or 'wheel' (a lip standing proud on the side its
    wheel opens, face degrees, with three fan notches).  state: '' rest, 'P' pressed, 'I' passive, 'L' a fresh
    alert's amber ring, 'R' an alarm's red rim, 'X' the placing abort plate's red rim.  overlay: instead of the key,
    one of key_overlay's flat layers over this key's well, on the same canvas."""
    P = SIDES[side]
    size = d(size_dp)
    r = size / 2
    a = Art(size, size, seed=seed, side=side)
    c = (r, r)
    sil = key_outline(side, r, seed, kind)
    m = a.mask([sil])
    lip = None
    if kind == "wheel":
        lip = a.mask([sector(c, r * 0.70, r * 1.13, face - 40, face + 40, side, seed, cut=max(3.0, r * 0.12))])
        m |= lip
    D = a.layer(m, 3.0, 2.2, P["shell"])
    lip_in = 2.6 * K
    a.layer(D > lip_in, 2.4, 2.0, P["face"])
    rad = np.hypot(a.X - r, a.Y - r)
    if kind == "wheel":
        lipm = lip & (rad > r * 0.86) & (D > 1.2 * K)
        a.paint(lipm, P["trim_lit"] if state == "P" else P["trim"], -0.6)
        for k in (-1, 0, 1):
            a.sink(a.lines([polar(c, r * 0.90, face + k * 18), polar(c, r * 1.10, face + k * 18)], 1.3 * K) & lipm, 1.4, 0.5, P["shell"])
        if side == "china":
            for s_ in (-1, 1):
                p = polar(c, r * 1.02, face + s_ * 36)
                a.dome(p[0], p[1], 2.4 * K, 2.0, P["stud"])
    if side == "gla":                 # a bent corner, a welded patch breaking the outline, odd bolts, scratches
        rng = np.random.default_rng(seed + 5)
        vi = int(np.argmax([x + y * 0.6 for x, y in sil]))
        v = np.array(sil[vi]); p1 = np.array(sil[vi - 1]); p2 = np.array(sil[(vi + 1) % len(sil)])
        tri = [tuple(v), tuple(v + 0.42 * (p1 - v)), tuple(v + 0.42 * (p2 - v))]
        tm = a.mask([tri]) & m
        dd = np.hypot(a.X - v[0], a.Y - v[1])
        a.hgt[tm] += (np.clip(1 - dd[tm] / (0.42 * np.linalg.norm(p1 - v) + 1e-3), 0, 1) * 3.0 * K).astype(np.float32)
        a.paint(a.lines([tri[1], tri[2]], 0.8 * K) & m, ((40, 30, 22), "scrap", 0.1, 8))
        ang = (face + 180 + rng.uniform(-50, 50)) if kind == "wheel" else rng.uniform(0, 360)
        pc = polar(c, r * 0.86, ang)
        w2, h2 = r * 0.30, r * 0.20
        rot = math.radians(ang + 90 + rng.uniform(-18, 18))
        quad = [(pc[0] + x * math.cos(rot) - y * math.sin(rot), pc[1] + x * math.sin(rot) + y * math.cos(rot))
                for x, y in ((-w2, -h2), (w2, -h2 * 0.7), (w2 * 0.85, h2 * 1.2), (-w2 * 1.1, h2))]
        a.layer(a.mask([quad]), 1.6, 0.7, P["face2"], metric="edt")
        a.weld(quad[0], quad[1], 0.9 * K)
        for k in range(int(rng.integers(1, 3))):
            p = polar(c, r * rng.uniform(0.72, 0.80), ang + 120 + k * rng.uniform(70, 110))
            a.bolt(p[0], p[1], rng.uniform(1.5, 2.1) * K, rng.uniform(0, 60))
        a.scratches(D > 0, 10, seed)
    elif side == "usa" and kind == "cmd":
        for k in (45, 135, 225, 315):
            p = polar(c, r * 0.80, k)
            a.stud(p[0], p[1], 1.5 * K, P["stud"])
    elif side == "usa":
        for s_ in (-1, 1):
            p = polar(c, r * 0.78, face + 180 + s_ * 50)
            a.stud(p[0], p[1], 1.6 * K, P["stud"])
    else:
        for sx in (-1, 1):
            a.stud(r + sx * r * 0.62, r - r * 0.62, 2.2 * K, P["stud"], 4, 45, 1.8)
        for i in range(4):
            a.dome(r - r * 0.36 + i * r * 0.24, r + r * 0.74, 1.0 * K, 0.9, P["stud"])
    ring = (D > 1.0 * K) & (D < lip_in + 0.8 * K)
    if state == "X":
        a.paint(ring, mat_paint(side, (170, 30, 24)))
        a.glow(ring, RED, 0.25)
    if side == "china":
        well = a.dist(m & (rad < r), "cheb") > r * 0.40 * 0.95
    else:
        well = (D > r * 0.40) & (rad < r * 0.98)
    if overlay:
        return key_overlay(a, well, overlay, a.glyph(glyph, r, r, r * (1.0 if kind == "cmd" else 0.92)))
    a.sink(well, 4.4 if state == "P" else 3.4, 1.6, P["glass"])
    gsize = r * (1.0 if kind == "cmd" else 0.92)
    if state == "I":
        # the cover's bars ring a clear porthole, never cross the symbol: the glyph smaller and faded, a disc of its
        # reach plus 3 dp kept clear of bars (review 19-2: the bars ran through STOP's hand and CONTEXT's marks).
        # CONTEXT is a bare body here; the code lays its glyph at PASSIVE_GLYPH of 24 dp, so its porthole is sized
        # for the widest of CONTEXT's glyphs
        gsize *= PASSIVE_GLYPH
        gm = a.glyph(glyph or "context", r, r, gsize if glyph else d(24) * PASSIVE_GLYPH)
        reach = float(np.hypot(a.X[gm] - r, a.Y[gm] - r).max()) if gm.any() else 0.0
        a.hatch(well & ~a.disc(r, r, reach + d(3)))
    if state == "L":
        a.ring_glow(r, r, r * 0.66, 1.4 * K, AMBER, k=0.9)
    if state == "R":
        a.paint(ring, mat_paint(side, (170, 30, 24)))
        a.glow(ring, RED, 0.9, 1.6)
    glit = {"P": P["accent"], "L": AMBER, "R": RED}.get(state, lit)
    if glyph:           # None: a bare body, the code lays the side's Glyph<G> on it (CONTEXT, whose job changes)
        a.emboss(glyph, r, r, gsize, lit=glit, dim=(state == "I"), fade=0.55 if state == "I" else 1.0)
    return a.render()


OVERLAYS = ("Shade", "Sweep", "Edge", "Ready")
SWEEP_W = 3.0           # dp: the charge ring's width, on a circle inscribed in the well
SWEEP_IN = 1.2          # dp: its outer edge this far inside the inscribed circle


def key_overlay(a, well, kind, glyph):
    """B's state language for a key that charges (POWERS), flat layers on the key's own canvas that the code cuts by
    angle round the key's centre (drawImageWedge).  Shade greys the whole well (the code draws it over the share still
    to charge): a neutral dark at 58% that takes the glyph's colour down without losing its silhouette.  Sweep is a
    ring SWEEP_W dp wide of constant width on a circle inscribed in the well, centred on the key, in the side's light;
    Edge the same ring near white, which the code draws over a sliver at the sweep's end as its 1 dp leading edge.
    Ready is that ring in the side's ready colour (READY) with a bloom outward to the well's edge and the centre left
    clear, so the glyph keeps its own colour.  The lit rings stop 0.8 dp short of the key's glyph, so they read as
    lying under it.  Painted, not lit: they are light and shadow over the key, no metal
    (review 19-2: a band that followed the well's edge ran 4 to 10 px wide, and the ready wash flattened the glyph)."""
    S, P = a.S, a.side
    r = a.w / 2
    under = (a.dist(~glyph, "edt") >= 0.8 * K).astype(np.float32)     # 0 on the glyph and its margin
    wf = well.astype(np.float32)
    inscribed = float(a.dist(well, "edt")[int((r + a.pad) * S), int((r + a.pad) * S)])    # texels, centre to well edge
    rad = np.hypot(a.X - r, a.Y - r)
    r1 = inscribed - d(SWEEP_IN)
    r0 = r1 - d(SWEEP_W)
    # the ring antialiased by its distance to either edge at the supersampled size
    ring = (np.clip((rad - r0) * S + 0.5, 0, 1) * np.clip((r1 - rad) * S + 0.5, 0, 1)).astype(np.float32)
    ring_under = ring * under
    layers = []
    if kind == "Shade":
        layers.append((wf * 0.58, (30, 30, 32)))
    elif kind == "Sweep":
        layers.append((ring_under * 0.95, P["accent"]))
    elif kind == "Edge":
        layers.append((ring_under, tuple(min(255, int(v * 0.3 + 255 * 0.7)) for v in P["accent"])))
    else:
        col = READY[a.sname]
        outside = np.clip((rad - r1) / max(1.0, inscribed - r1 + d(4)), 0, 1)
        bloom = np.clip(ndi.gaussian_filter(ring, 1.4 * K * S) * 2.0, 0, 1) * wf * (rad > r1) * (1 - outside * 0.5) * under
        layers.append((bloom * 0.75, col))
        layers.append((ring_under, tuple(min(255, int(v * 0.8 + 255 * 0.2)) for v in col)))
    prem = np.zeros(well.shape + (3,), np.float32)
    alpha = np.zeros(well.shape, np.float32)
    for al, col in layers:
        al = np.clip(al, 0, 1)
        prem = np.array(col, np.float32) * al[..., None] + prem * (1 - al[..., None])
        alpha = al + alpha * (1 - al)
    h, w = a.ch, a.cw
    prem = prem.reshape(h, S, w, S, 3).mean((1, 3))
    alpha = alpha.reshape(h, S, w, S).mean((1, 3))
    rgb = prem / np.maximum(alpha, 1e-4)[..., None]
    return Image.fromarray(np.dstack([rgb, alpha * 255]).clip(0, 255).astype(np.uint8), "RGBA")


# ---------------------------------------------------------------------------------------------- the act housing
FACES = {   # face: (glyph, colour, lit)
    # Ground is attack-move, the chevrons in the sight's ring, so it differs from Enemy's reticle by shape as well as
    # by colour; Cancel is the mockup's red ring with a pale red X on every side (review 19-1)
    "Ground": ("amove", "accent", False), "Own": ("army", "accent", True), "Enemy": ("attack", "red", True),
    "Capture": ("capture", "amber", True), "Enter": ("enter", "accent", True), "Repair": ("repair", "amber", True),
    "Rally": ("rally", "accent", True), "Place": ("place", "green", True), "Fire": ("powers", "red", True),
    "Cancel": ("cancel", "red", True),
}
STEEL = (176, 182, 190)


def face_colour(side, key):
    return {"red": RED, "amber": AMBER, "green": GREEN, "steel": STEEL, "accent": SIDES[side]["accent"]}[key]


def housing_outline(side, c, rh, seed):
    """A disc round the act key's centre grown square into the screen's corner."""
    cx, cy = c
    if side == "usa":
        k = rh * 0.414
        return [(cx + rh, cy + rh), (cx - k, cy + rh), (cx - rh, cy + k), (cx - rh, cy - k), (cx - k, cy - rh), (cx + k, cy - rh), (cx + rh, cy - k)]
    if side == "china":
        s1 = rh * 0.20
        return stepped(cx, cy, rh, s1, s1 * 0.8, square=("br",))
    rng = np.random.default_rng(seed)
    pts = [(cx + rh, cy + rh)]
    for a in np.linspace(90, 360, 10):
        pts.append(polar(c, rh * rng.uniform(0.93, 1.0), a))
    pts[1] = (cx + rng.uniform(-4, 4), cy + rh)
    pts[-1] = (cx + rh, cy + rng.uniform(-4, 4))
    return pts


def housing(side, face, seed=70):
    """The act key's corner housing painted for one face; returns the picture and the lens's region (texels)."""
    P = SIDES[side]
    rh = d(RH)
    a = Art(2 * rh, 2 * rh, seed=seed, side=side)
    c = (rh, rh)
    m = a.mask([housing_outline(side, c, rh, seed)])
    D = a.layer(m, 3.6, 2.6, P["shell"])
    a.layer(D > 3.0 * K, 2.8, 2.4, P["face"])
    gname, ckey, hot = FACES[face]
    col = face_colour(side, ckey)
    lr = rh * LENS
    rad = np.hypot(a.X - c[0], a.Y - c[1])
    if side == "usa":
        lens = a.mask([octagon(c[0], c[1], lr)])
        rim = a.mask([octagon(c[0], c[1], lr + 5.5 * K)]) & ~lens
    elif side == "china":
        lens = a.mask([stepped(c[0], c[1], lr * 0.94, lr * 0.16, lr * 0.13)])
        rim = a.mask([stepped(c[0], c[1], lr * 0.94 + 5.5 * K, lr * 0.16, lr * 0.13)]) & ~lens
    else:
        lens = a.mask([ragged(c[0], c[1], lr * 0.98, seed + 3, n=11, lo=0.96, hi=1.04)])
        rim = (a.dist(~lens, "edt") < 5.5 * K) & ~lens & m
    trim_mat = (tuple(int(v * 0.72) for v in col), P["paint"], 0.8, 40)
    a.layer(rim, 1.0, 1.0, trim_mat if (hot or ckey not in ("accent", "steel")) else P["trim"])
    if hot:
        a.glow(rim, col, 0.55, 2.0)
    if side == "usa":
        for ang in (200, 250):
            p = polar(c, rh * 0.86, ang)
            a.stud(p[0], p[1], 2.3 * K, P["stud"])
        for p in ((2 * rh - 6 * K, 2 * rh - 6 * K), (2 * rh - 6 * K, rh * 0.6), (rh * 0.6, 2 * rh - 6 * K)):
            a.stud(p[0], p[1], 2.3 * K, P["stud"])
        for k in range(3):
            o = 2 * rh - 15 * K - k * 4.2 * K
            a.sink(a.lines([(o, 2 * rh - 4 * K), (o + 6 * K, 2 * rh - 10 * K)], 1.6 * K) & m & ~rim, 1.2, 0.4, P["shell"])
    elif side == "china":
        eave = (D > 1.6 * K) & (D < 5.2 * K) & (a.Y < c[1] - rh * 0.1) & (a.X < 2 * rh - 1)
        a.paint(eave & ~rim, P["trim"], 0.2)
        for p in ((c[0] - rh * 0.74, c[1] - rh * 0.74), (c[0] + rh * 0.74, c[1] - rh * 0.74), (c[0] - rh * 0.74, c[1] + rh * 0.74)):
            a.stud(p[0], p[1], 3.3 * K, P["stud"], 4, 45, 2.0)
        for i in range(6):
            a.dome(c[0] - rh * 0.2 + i * rh * 0.22, 2 * rh - 3.4 * K, 1.2 * K, 1.0, P["stud"])
            a.dome(2 * rh - 3.4 * K, c[1] - rh * 0.2 + i * rh * 0.22, 1.2 * K, 1.0, P["stud"])
    else:
        quad = [(2 * rh - 30 * K, 2 * rh - 10 * K), (2 * rh + 1 * K, 2 * rh - 22 * K), (2 * rh + 2 * K, 2 * rh + 1 * K), (2 * rh - 26 * K, 2 * rh + 2 * K)]
        a.layer(a.mask([quad]) & m, 1.5, 0.7, P["face2"], metric="edt")
        a.weld(quad[0], quad[1], 1.0 * K)
        a.bolt(c[0] - rh * 0.70, c[1] - rh * 0.42, 2.2 * K, 10)
        a.bolt(c[0] + rh * 0.30, c[1] - rh * 0.83, 1.7 * K, 35)
        a.bolt(2 * rh - 7 * K, c[1] + rh * 0.10, 2.0 * K, 50)
        A = a.ang(*c)
        a.hazard((A > 285) & (A < 335) & (D > 1.2 * K) & ~rim & ~lens & (rad > lr + 6.5 * K), seed)
        a.scratches(D > 0, 18, seed)
    Dw = a.sink(lens, 4.8 if hot else 3.8, 2.0, P["glass"])
    if hot:
        edge = lens & (Dw < 6 * K)
        a.emit += (ndi.gaussian_filter(edge.astype(np.float32), 3 * K * a.S) * 0.9)[..., None] * np.array(col, np.float32) * 0.6
    # the glyph over the lens's middle (the mockup's 10-act-key-faces), room under it for B's one word, which the code
    # writes in the side's ink
    a.emboss(gname, c[0], c[1] - d(ACT_GLYPH_DP), d(ACT_GLYPH), lit=col if hot else None)
    img = a.render(sh_off=(2.0, 3.2), sh_blur=3.0, sh_k=0.7)
    # where the face's own paint ends: the lens and its trim ring, at the picture's size
    ring = Image.fromarray(((lens | rim) * 255).astype(np.uint8), "L").resize(img.size, Image.BOX)
    return img, np.asarray(ring) > 127


FACE_GLOW, FACE_FEATHER = 2.0, 3.0     # dp: a face keeps its rim's glow this far out, then fades over this much


def act_pieces(side):
    """ActBody (the Ground face's housing) and every face as the lens and trim cut from its own housing.  A face
    ends where its trim ring's shape ends (the octagon, the steps, the ragged ring), its glow kept FACE_GLOW dp
    past the rim and feathered over FACE_FEATHER, so it lies on the body without a seam and no round halo."""
    out = {}
    lr = d(RH) * LENS
    cut = lr + d(10)
    for face in FACES:
        img, ring = housing(side, face)
        if face == "Ground":
            out["ActBody"] = img
        cx, cy = img.width / 2, img.height / 2
        x0, y0 = int(round(cx - cut)), int(round(cy - cut))
        x1, y1 = img.width - x0, img.height - y0
        crop = img.crop((x0, y0, x1, y1))
        out_d = ndi.distance_transform_edt(~ring[y0:y1, x0:x1])
        fe = np.clip((d(FACE_GLOW + FACE_FEATHER) - out_d) / d(FACE_FEATHER), 0, 1)
        arr = np.asarray(crop).copy()
        arr[..., 3] = (arr[..., 3] * fe).astype(np.uint8)
        out["ActFace" + face] = Image.fromarray(arr, "RGBA")
    return out


# ---------------------------------------------------------------------------------------------- rails and the wheel
def anchored_art(side, reach_dp, seed, ss=2):
    """A painter whose act centre is ANCHOR_DP in from its right and foot, reach_dp to its left and top."""
    w = d(reach_dp + ANCHOR_DP)
    a = Art(w, w, pad=0, seed=seed, side=side, ss=ss)
    return a, (d(reach_dp), d(reach_dp))


def rails(side, seed=80, narrow=False):
    """The curved tracks the key rings stand on: three tiers, the side's inlay and end fittings.  narrow: the outer
    rail in two runs either side of NARROW_GAP, its 208 degree slot left to the focus area of a 16:9 screen."""
    P = SIDES[side]
    a, C = anchored_art(side, R2 + 22, seed)
    runs = [(d(R1), 176, 274)]
    runs += [(d(R2), 163, NARROW_GAP[0]), (d(R2), NARROW_GAP[1], 287)] if narrow else [(d(R2), 163, 287)]
    for i, (R, a0, a1) in enumerate(runs):
        w = d(RAIL_W)
        m = a.mask([sector(C, R - w / 2, R + w / 2, a0, a1, side, seed + i, cut=w * 0.32)])
        D = a.layer(m, 2.4, 1.6, P["shell"])
        a.layer(D > 2.0 * K, 1.6, 1.2, P["face2"])
        ch = a.mask([sector(C, R - w * 0.16, R + w * 0.16, a0 + 3, a1 - 3, side, seed + 7 + i, cut=1.0)])
        if side == "usa":
            a.sink(ch & m, 1.0, 0.5, P["floor"])
            a.paint(a.mask([sector(C, R - 0.5 * K, R + 0.5 * K, a0 + 4, a1 - 4, side, 1, cut=0.5)]) & m, P["trim_lit"], 0.2)
            for ang in (a0 + 2.2, a1 - 2.2):
                p = polar(C, R, ang)
                a.stud(p[0], p[1], 2.2 * K, P["stud"])
        elif side == "china":
            a.sink(ch & m, 1.0, 0.5, P["trim"])
            for ang in (a0 + 2.4, a1 - 2.4):
                p = polar(C, R, ang)
                a.stud(p[0], p[1], 2.6 * K, P["stud"], 4, 45, 1.8)
        else:
            a.sink(ch & m, 0.8, 0.5, P["floor"])
            rng = np.random.default_rng(seed + i)
            for ang in (a0 + 2, a1 - 3):
                p = polar(C, R + rng.uniform(-1, 1) * K, ang)
                a.bolt(p[0], p[1], 1.9 * K, rng.uniform(0, 60))
            mid = (a0 + a1) / 2 + rng.uniform(-10, 10)
            a.weld(polar(C, R - w / 2, mid), polar(C, R + w / 2, mid + 1), 0.9 * K)
            a.scratches(m, 10, seed + i)
    return a.render(sh_off=(1.2, 2.0), sh_blur=2.0, sh_k=0.55)


def slots(ring):
    r0, r1, a0, a1, n = ring
    pitch = (a1 - a0) / n
    return [(a0 + pitch * i + SLOT_GAP / 2, a0 + pitch * (i + 1) - SLOT_GAP / 2) for i in range(n)]


def ring_slots(a, side, C, ring, seed, cameo):
    """A ring's slots raised on the bed: shell, face, and a cameo window with the price lane at the rim, or a
    plain face for a category glyph the code lays on."""
    P = SIDES[side]
    r0, r1 = d(ring[0]), d(ring[1])
    allm = np.zeros(a.hgt.shape, bool)
    parts = []
    for i, (s0, s1) in enumerate(slots(ring)):
        sm = a.mask([sector(C, r0, r1, s0, s1, side, seed + i, cut=d(4))])
        allm |= sm
        parts.append((sm, s0, s1))
    SD = a.layer(allm, 3.0, 1.8, P["shell"])
    a.layer(SD > 2.0 * K, 2.0, 1.4, P["face"])
    rad = np.hypot(a.X - C[0], a.Y - C[1])
    for i, (sm, s0, s1) in enumerate(parts):
        if cameo:
            band_in = r1 - d(13)
            win = a.mask([sector(C, r0 + d(5), band_in - d(2), s0 + 1.6, s1 - 1.6, side, seed + 30 + i, cut=d(2.5))])
            a.sink(win, 2.4, 1.0, P["glass"])
            a.sink(sm & (rad > band_in) & (SD > 2.2 * K), 0.8, 0.5, P["floor"])
        else:
            a.sink(sm & (SD > 5.0 * K), 1.0, 1.0, P["face2"])
    return SD


def wheel_bed(side, seed=77):
    """The wheel's bed in the corner quarter with the outer ring's six slots and the cancel zone round the
    housing: let go there and nothing happens."""
    P = SIDES[side]
    a, cl = anchored_art(side, BED_EXT + 10, seed)
    ext = d(BED_EXT)
    a0, a1 = OUTER_RING[2] - 3, OUTER_RING[3] + 3
    bm = a.mask([sector(cl, d(RH - 4), ext, a0, a1, side, seed, cut=d(12))])
    BD = a.layer(bm, 2.6, 2.0, P["shell"])
    a.layer(BD > 2.4 * K, 1.8, 1.4, P["face2"])
    rad = np.hypot(a.X - cl[0], a.Y - cl[1])
    A = a.ang(*cl)
    a.sink((BD > 7.5 * K) & (rad < ext - d(9)), 1.8, 1.2, P["floor"])
    if side == "usa":
        a.paint(bm & (rad > ext - d(6.2)) & (rad < ext - d(4.6)) & (BD > 1.5 * K), P["trim_lit"], 0.2)
        for t in np.arange(a0 + 5, a1 - 2, 9.5):
            p = polar(cl, ext - d(9.5), t)
            a.stud(p[0], p[1], 1.6 * K, P["stud"])
    elif side == "china":
        a.paint(bm & (rad > ext - d(7.5)) & (rad < ext - d(3.0)), P["trim"], 0.2)
        for t in np.arange(a0 + 5, a1 - 2, 11):
            p = polar(cl, ext - d(5.2), t)
            a.stud(p[0], p[1], 2.2 * K, P["stud"], 4, 45, 1.6)
    else:
        rng = np.random.default_rng(78)
        for t in np.arange(a0 + 10, a1 - 4, 24):
            a.weld(polar(cl, ext - d(1), t), polar(cl, ext - d(12), t + rng.uniform(-3, 3)), 1.0 * K)
        for t in (a0 + 4, (a0 + a1) / 2 + 7, a1 - 5):
            p = polar(cl, ext - d(8), t)
            a.bolt(p[0], p[1], rng.uniform(1.6, 2.2) * K, rng.uniform(0, 60))
        a.hazard(bm & (A > a1 - 14) & (rad > ext - d(10)) & (BD > 1.2 * K), 79, 4.0)
        a.scratches(bm, 24, 77)
    a.paint(bm & (rad > d(RH + 1)) & (rad < d(RH + 3.2)) & ((A * 2).astype(int) % 6 < 3), ((150, 34, 26), "paint", 0.3, 12), 0.2)
    ring_slots(a, side, cl, OUTER_RING, 90, True)
    return a.render(sh_off=(1.8, 3.0), sh_blur=3.0, sh_k=0.65)


def wheel_inner(side, n, seed=110):
    a, cl = anchored_art(side, INNER_RING[1] + 8, seed + n)
    ring_slots(a, side, cl, INNER_RING[:4] + (n,), seed + n * 10, False)
    return a.render(sh_off=(1.2, 2.0), sh_blur=2.0, sh_k=0.5)


def slot_lit(side, ring, i, seed=130):
    """A lit slot's trim alone, centred on the slot's middle: a raised edge in the side's lit trim with its glow."""
    P = SIDES[side]
    r0, r1 = d(ring[0]), d(ring[1])
    s0, s1 = slots(ring)[i]
    mid = (s0 + s1) / 2
    rm = (r0 + r1) / 2
    outline = sector((0, 0), r0, r1, s0, s1, side, seed + i, cut=d(4))
    ox, oy = rm * math.cos(math.radians(mid)), rm * math.sin(math.radians(mid))
    hx = max(abs(x - ox) for x, _ in outline) + d(5)
    hy = max(abs(y - oy) for _, y in outline) + d(5)
    a = Art(2 * hx, 2 * hy, pad=d(4), seed=seed + i, side=side, ss=3)
    C = (hx - ox, hy - oy)
    sm = a.mask([sector(C, r0, r1, s0, s1, side, seed + i, cut=d(4))])
    SD = a.dist(sm)
    edge = sm & (SD < 3.0 * K)
    a.layer(edge, 2.6, 1.0, P["trim_lit"])
    a.glow(edge, P["accent"], 0.75, 1.6)
    a.emit[edge] += np.array(P["accent"], np.float32) * 0.35
    img = a.render(shadow=False)

    def low(v):            # a float field at the piece's size, 0..1
        return np.asarray(Image.fromarray((np.clip(v, 0, 1) * 255).astype(np.uint8), "L").resize(img.size, Image.BOX)) / 255.0
    # the slot stands lifted: a soft shadow under it down and right, outside the slot only
    S = a.S
    lift = ndi.shift(ndi.gaussian_filter(sm.astype(np.float32), 1.6 * K * S), (2.4 * K * S, 1.4 * K * S), order=1)
    shadow = low(lift * 0.5 * ~sm)
    # the bright rim's soft glow out round it, and an inner band of light fading in from the rim over the cameo
    halo = low(np.clip(ndi.gaussian_filter(edge.astype(np.float32), 2.2 * K * S) * 2.0, 0, 1) * 0.85)
    band = low(np.clip(1 - (SD - 3.0 * K) / (9.0 * K), 0, 1) ** 1.5 * (sm & ~edge) * 0.6)
    acc = np.array(P["accent"], np.float32)

    def layer(rgb, alpha):
        lay = np.zeros(img.size[::-1] + (4,), np.uint8)
        lay[..., :3] = rgb
        lay[..., 3] = (alpha * 255).astype(np.uint8)
        return Image.fromarray(lay)
    out = layer((0, 0, 0), shadow)
    out.alpha_composite(layer(acc, halo))
    out.alpha_composite(layer(np.minimum(acc * 0.6 + 110, 255), band))
    out.alpha_composite(img)
    return out


def lock_badge(side, seed=400):
    """A locked item: two chains across its window and a hasp plate with the padlock stamped in."""
    P = SIDES[side]
    s = d(54)
    a = Art(s, s, pad=d(4), seed=seed, side=side)
    c = (s / 2, s / 2)
    im = a.canvas()
    dr = ImageDraw.Draw(im)
    for sx in (-1, 1):
        for k in range(-5, 6):
            t = k / 5.5
            x, y = c[0] + t * s * 0.46, c[1] + sx * t * s * 0.30
            rx, ry = (d(3.4), d(2.0)) if k % 2 == 0 else (d(2.0), d(3.4))
            q = a.P([(x - rx, y - ry), (x + rx, y + ry)])
            dr.ellipse(q[0] + q[1], outline=255, width=int(1.3 * K * a.S))
    a.layer(np.array(im) > 0, 1.4, 0.5, P["stud"] if side != "china" else ((150, 140, 124), "cast", 0.6, 30))
    if side == "usa":
        poly = octagon(c[0], c[1], d(12))
    elif side == "china":
        poly = stepped(c[0], c[1], d(12), d(3), d(2.5))
    else:
        poly = ragged(c[0], c[1], d(11.5), seed, n=7, lo=0.95, hi=1.12)
    pm = a.mask([poly])
    D = a.layer(pm, 2.6, 1.0, P["shell"])
    a.layer(D > 1.6 * K, 1.2, 0.8, P["face2"])
    a.emboss("lock", c[0], c[1], d(15), k=1.2)
    return a.render()


# ---------------------------------------------------------------------------------------------- the left thumb
def stick(side, seed=3):
    """The stick's base: a solid rim with direction notches cut in it and a see-through floor."""
    P = SIDES[side]
    r = d(STICK_R)
    a = Art(2 * r, 2 * r, seed=seed, side=side)
    c = (r, r)
    if side == "usa":
        sil = octagon(c[0], c[1], r)
    elif side == "china":
        sil = stepped(c[0], c[1], r * 0.95, r * 0.15, r * 0.12)
    else:
        sil = ragged(c[0], c[1], r * 0.96, seed, n=12, lo=0.98, hi=1.06)
    bm = a.mask([sil])
    D = a.layer(bm, 3.0, 2.2, P["shell"])
    a.layer(D > 2.6 * K, 2.2, 1.8, P["face"])
    floor = bm & (a.dist(bm, "cheb" if side == "china" else "edt") > 11 * K)
    Df = a.sink(floor, 3.6, 2.2, P["floor"])
    a.alpha[floor] = 0.36
    a.alpha[floor & (Df < 2.2 * K)] = 0.85
    for k in range(4):
        ang = k * 90
        tip = polar(c, r - 11.5 * K, ang)
        a.sink(a.mask([[polar(c, r - 4 * K, ang - 5), polar(c, r - 4 * K, ang + 5), tip]]) & ~floor, 1.6, 0.6, P["shell"])
    if side == "usa":
        for k in range(3):
            p = polar(c, r - 6.2 * K, 45 + 90 * k)
            a.stud(p[0], p[1], 2.2 * K, P["stud"])
    elif side == "china":
        for sx, sy in ((-1, -1), (-1, 1), (1, 1)):
            a.stud(c[0] + sx * r * 0.70, c[1] + sy * r * 0.70, 2.8 * K, P["stud"], 4, 45, 1.8)
        a.paint((D > 1.6 * K) & (D < 5.0 * K) & (a.Y < c[1] - r * 0.2) & bm, P["trim"], 0.2)
    else:
        a.weld(polar(c, r * 0.88, 150), polar(c, r * 0.88, 196), 1.0 * K)
        a.bolt(*polar(c, r * 0.86, 95), 2.0 * K, 10)
        a.bolt(*polar(c, r * 0.87, 228), 1.7 * K, 40)
        A = a.ang(*c)
        a.hazard(bm & (A > 110) & (A < 140) & (D > 1.5 * K) & ~floor, seed + 2, 4.0)
        a.scratches(D > 0, 16, seed)
    return a.render()


def knob(side, pressed, seed=4):
    """A domed cap with a thumb dish and a knurled or welded grip ring; pressed, the dish lights."""
    P = SIDES[side]
    kr = d(KNOB) / 2
    k = Art(2 * kr, 2 * kr, seed=seed, side=side)
    if side == "usa":
        ksil = octagon(kr, kr, kr)
    elif side == "china":
        ksil = stepped(kr, kr, kr * 0.90, kr * 0.09, kr * 0.07)
    else:
        ksil = ragged(kr, kr, kr * 0.94, seed + 9, n=9, lo=0.97, hi=1.07)
    km = k.mask([ksil])
    KD = k.layer(km, 3.0, 2.0, P["shell"])
    cap = KD > 2.0 * K
    k.layer(cap, 4.0, kr * 0.5 / K, P["face"], profile="round")
    krad = np.hypot(k.X - kr, k.Y - kr)
    dish = krad < kr * 0.46
    k.hgt[dish] -= ((1 - (krad[dish] / (kr * 0.46)) ** 2) * 2.4 * K).astype(np.float32)
    ring = cap & (krad > kr * 0.60)
    if side == "usa":
        KA = k.ang(kr, kr)
        k.hgt[ring] += (np.cos(np.radians(KA[ring] * 18)) * 0.45 * K).astype(np.float32)
        k.paint(k.disc(kr, kr, kr * 0.16), P["trim_lit"] if pressed else P["trim"], 0.0)
    elif side == "china":
        k.paint(dish, P["trim_lit"] if pressed else P["trim"], 0.0)
        k.paint((krad > kr * 0.40) & (krad < kr * 0.47), P["stud"], -0.3)
    else:
        rng = np.random.default_rng(seed + 11)
        for t in np.linspace(0, 360, 9)[:-1]:
            p = polar((kr, kr), kr * 0.70, t + rng.uniform(-8, 8))
            k.dome(p[0], p[1], 2.0 * K, 1.4, ((92, 78, 60), "scrap", 0.4, 16))
        k.scratches(cap, 8, seed)
    if pressed:
        k.glow(dish, P["accent"], 0.18, 0.8)
    return k.render(sh_off=(3.0, 5.0), sh_blur=4.0, sh_k=0.8)


def crosshair(side, state):
    """The centre reticle in the side's cut: America's 45 degree corner ticks, China's stepped corners, the GLA's
    bent spikes; the colour says what the act key will do there."""
    # one colour a state on every side: China's gold and the GLA's orange accents read as Capture's amber
    col = {"Ground": (236, 240, 244), "Own": FRIEND, "Enemy": RED, "Capture": AMBER, "Enter": (120, 214, 255)}[state]
    size = d(72)
    S = 4
    lay = Image.new("RGBA", (int(size * S), int(size * S)), (0, 0, 0, 0))
    dr = ImageDraw.Draw(lay)
    q = K * S
    X = Y = size * S / 2
    half = (20 if state == "Ground" else 17) * q
    a = 9 * q
    segs = []
    for sx, x in ((1, X - half), (-1, X + half)):
        for sy, y in ((1, Y - half), (-1, Y + half)):
            if side == "usa":
                segs.append([(x, y + sy * a), (x, y + sy * 3 * q), (x + sx * 3 * q, y), (x + sx * a, y)])
            elif side == "china":
                segs.append([(x, y + sy * a), (x, y + sy * 4 * q), (x + sx * 4 * q, y + sy * 4 * q), (x + sx * 4 * q, y), (x + sx * a, y)])
            else:
                j = 1.5 * q * (1 if sx * sy > 0 else -1)
                segs.append([(x + j, y + sy * a * 1.1), (x, y), (x + sx * a * 0.9, y + j)])
    if state == "Ground":
        segs += [[(X - 30 * q, Y), (X - 24 * q, Y)], [(X + 24 * q, Y), (X + 30 * q, Y)]]
    w = int(2.2 * q)
    for s_ in segs:
        dr.line(s_, fill=(0, 0, 0, 190), width=w + int(2.4 * q), joint="curve")
    if state == "Enemy":
        rr = 9 * q
        dr.ellipse((X - rr, Y - rr, X + rr, Y + rr), outline=(0, 0, 0, 190), width=w + int(2.4 * q))
    for s_ in segs:
        dr.line(s_, fill=col + (255,), width=w, joint="curve")
    if state == "Enemy":
        dr.ellipse((X - rr, Y - rr, X + rr, Y + rr), outline=col + (255,), width=w)
    if state in CROSS_GLYPH:
        # the act key's own glyph in the middle instead of the pip, so capture and enter differ by shape and not by
        # colour alone: the flag on its battlement, the arrow going in at the door
        # 19 dp, its ink's own bounds centred on the crosshair (the box's middle sat it up and left), a 1 dp dark
        # keyline round it (review 19-2)
        N = int(CROSS_GLYPH_DP * q)
        g = icon(CROSS_GLYPH[state], N)
        x0, y0, x1, y1 = g.getbbox()
        keyline = g.filter(ImageFilter.MaxFilter(2 * int(1.0 * q) + 1)).point(lambda v: min(255, int(v * 1.2)))
        at = (int(round(X - (x0 + x1) / 2)), int(round(Y - (y0 + y1) / 2)))
        for mask, rgb in ((keyline, (0, 0, 0)), (g, col)):
            ink = Image.new("RGBA", g.size, rgb + (0,))
            ink.putalpha(mask)
            lay.alpha_composite(ink, at)
    else:
        r = 2.4 * q
        dr.ellipse((X - r - q, Y - r - q, X + r + q, Y + r + q), fill=(0, 0, 0, 190))
        dr.ellipse((X - r, Y - r, X + r, Y + r), fill=col + (255,))
    return lay.resize((int(size), int(size)), Image.BOX)


CROSS_GLYPH = {"Capture": "capture", "Enter": "enter"}
CROSS_GLYPH_DP = 19     # 9.5 dp each way, inside the brackets, which start 8 dp out on the far axis only


# ---------------------------------------------------------------------------------------------- the top edge
RIBBON = dict(map=(SAFE_SIDE + 6, 8, 96), money=112, power={"Wide": 84, "Compact": 72}, rank=70)


def ribbon_geometry(kind):
    gx0, gy0, gs = RIBBON["map"]
    gx1, gy1 = gx0 + gs, gy0 + gs
    mxr, myb = gx1 + 12, gy1 + 12
    m0 = mxr + 8
    m1 = m0 + RIBBON["money"]
    p0 = m1 + 8
    p1 = p0 + RIBBON["power"][kind]
    k0 = p1 + 8
    k1 = k0 + RIBBON["rank"]
    return dict(map=(gx0, gy0, gx1, gy1), mxr=mxr, myb=myb, money=(m0, 8, m1, 48), power=(p0, 8, p1, 48), rank=(k0, 3, k1, 53), xr=k1 + 10)


def ribbon(side, kind):
    """The top left plate from the screen's corner: the radar's glass with its bezel ticks and north mark and the
    grip tab (the map sheet's handle), then the money and power wells and the rank socket."""
    P = SIDES[side]
    g = ribbon_geometry(kind)
    xr, mxr, myb = d(g["xr"]), d(g["mxr"]), d(g["myb"])
    rib_h, cut, tab, tabw, k6 = d(56), d(12), d(20), d(50), d(7)
    usa = [(-d(40), -d(40)), (xr, -d(40)), (xr, rib_h - cut), (xr - cut, rib_h), (mxr + cut, rib_h), (mxr, rib_h + cut),
           (mxr, myb + tab - k6), (mxr - k6, myb + tab), (mxr - tabw, myb + tab), (mxr - tabw - tab, myb), (-d(40), myb)]
    a = Art(xr, myb + tab, seed=21, side=side, ss=2)
    m = a.mask([top_outline(side, usa, cut, 21)])
    D = a.layer(m, 3.4, 2.4, P["shell"], open_=("top", "left"))
    a.layer(D > 3.0 * K, 2.4, 2.0, P["face"], open_=("top", "left"))
    gx0, gy0, gx1, gy1 = (d(v) for v in g["map"])
    gm = a.mask([well_poly(side, gx0, gy0, gx1, gy1, d(6), 5)])
    bez = a.mask([well_poly(side, gx0 - d(5), gy0 - d(5), gx1 + d(5), gy1 + d(5), d(9), 5)]) & ~gm
    a.layer(bez, 0.8, 0.8, P["face2"])
    a.sink(gm, 3.6, 1.6, P["glass"])
    gcx, gcy = (gx0 + gx1) / 2, (gy0 + gy1) / 2
    for t in range(0, 360, 30):
        a.sink(a.lines([polar((gcx, gcy), d(49.5), t), polar((gcx, gcy), d(52.5), t)], 0.9 * K) & bez, 0.8, 0.3, P["shell"])
    nm = a.mask([[(gcx, gy0 - d(1.0)), (gcx - d(3.4), gy0 - d(5.2)), (gcx + d(3.4), gy0 - d(5.2))]])
    a.layer(nm, 1.0, 0.5, P["trim_lit"])
    a.glow(nm, P["accent"], 0.5)
    tg = a.mask([well_poly(side, mxr - tabw + d(2), myb - d(4), mxr - d(4), myb + tab - d(3), d(5), 17)]) & m
    a.layer(tg, 1.6, 0.8, P["face2"])
    for i in range(3):
        x = mxr - tabw + d(9) + i * d(4)
        a.sink(a.lines([(x, myb + d(1)), (x, myb + tab - d(7))], 1.2 * K) & tg, 1.0, 0.4, P["shell"])
    a.emboss("expand", mxr - d(17), myb + tab / 2 - d(3.5), d(12), k=0.8)
    if side == "china":
        a.paint(tg & (a.dist(tg, "cheb") < 1.6 * K), P["trim"], 0.0)
    elif side == "usa":
        a.paint(tg & (a.dist(tg) < 1.4 * K) & (a.Y > myb + tab - d(6)), P["trim_lit"], 0.0)
    for key, sd in (("money", 6), ("power", 7)):
        x0, y0, x1, y1 = (d(v) for v in g[key])
        a.sink(a.mask([well_poly(side, x0, y0, x1, y1, d(6), sd)]), 3.0, 1.4, P["glass"])
    k0, ky0, k1, ky1 = (d(v) for v in g["rank"])
    a.sink(a.mask([well_poly(side, k0, ky0, k1, ky1, d(8), 8)]), 2.0, 1.0, P["floor"])
    if side == "usa":
        for p in ((d(14), myb - d(8)), (xr - d(18), rib_h - d(7)), (mxr + d(6), rib_h - d(7))):
            a.stud(p[0], p[1], 2.1 * K, P["stud"])
    elif side == "china":
        a.paint((D > 2.4 * K) & (D < 5.4 * K) & (a.Y > rib_h - d(9)) & (a.X > mxr + d(4)) & (a.X < xr - d(10)), P["trim"], 0.1)
        for i in range(5):
            a.dome(d(14), d(24) + i * d(18), 1.4 * K, 1.1, P["stud"])
    else:
        a.bolt(d(13), myb - d(16), 2.0 * K, 15)
        a.bolt(mxr + d(8), rib_h - d(9), 1.7 * K, 40)
        a.bolt(xr - d(14), d(9), 1.9 * K, 5)
        quad = [(d(2), d(30)), (d(22), d(26)), (d(24), d(70)), (d(4), d(74))]
        a.layer(a.mask([quad]) & m, 1.3, 0.7, P["face2"], metric="edt")
        a.weld(quad[1], quad[2], 1.0 * K)
        a.scratches(D > 0, 22, 31)
    img = a.render()
    return img.crop((int(a.pad), int(a.pad), img.width, img.height))       # the corner on the screen's: no pad there


def rank_glyph_mask(a, side, cx, cy, s):
    """The general's rank in the side's own sign: three stars on a chevron, three gold ingots, three crooked bars."""
    im = a.canvas()
    dr = ImageDraw.Draw(im)
    S = a.S
    X, Y, s = (cx + a.pad) * S, (cy + a.pad) * S, s * S

    def star(x, y, R):
        dr.polygon([(x + (R if i % 2 == 0 else R * 0.42) * math.cos(math.radians(-90 + 36 * i)),
                     y + (R if i % 2 == 0 else R * 0.42) * math.sin(math.radians(-90 + 36 * i))) for i in range(10)], fill=255)
    if side == "usa":
        for x, y, R in ((-0.33, 0.06, 0.19), (0.0, -0.16, 0.26), (0.33, 0.06, 0.19)):
            star(X + x * s, Y + y * s, R * s)
        dr.polygon([(X - 0.48 * s, Y + 0.44 * s), (X, Y + 0.28 * s), (X + 0.48 * s, Y + 0.44 * s), (X + 0.48 * s, Y + 0.56 * s),
                    (X, Y + 0.40 * s), (X - 0.48 * s, Y + 0.56 * s)], fill=255)
    elif side == "china":
        def ingot(x, y, w):
            dr.polygon([(x - w, y), (x - w * 0.72, y - 0.18 * s), (x + w * 0.72, y - 0.18 * s), (x + w, y)], fill=255)
            dr.ellipse((x - w * 0.42, y - 0.27 * s, x + w * 0.42, y - 0.10 * s), fill=255)
        ingot(X - 0.24 * s, Y + 0.40 * s, 0.22 * s)
        ingot(X + 0.24 * s, Y + 0.40 * s, 0.22 * s)
        ingot(X, Y + 0.06 * s, 0.24 * s)
        dr.rectangle((X - 0.48 * s, Y - 0.40 * s, X + 0.48 * s, Y - 0.31 * s), fill=255)
    else:
        for y, sk in ((-0.30, 0.05), (0.0, -0.04), (0.30, 0.07)):
            dr.polygon([(X - 0.44 * s, Y + (y + sk) * s), (X + 0.40 * s, Y + (y - sk) * s - 0.02 * s), (X + 0.46 * s, Y + (y - sk + 0.13) * s),
                        (X - 0.40 * s, Y + (y + sk + 0.15) * s)], fill=255)
    return np.array(im) > 127


def rank_key(side, lit):
    """The rank key standing in its socket: the side's rank sign and the promotion tab, lit while a point waits."""
    P = SIDES[side]
    w, h = d(RIBBON["rank"] - 6), d(44)
    a = Art(w, h, seed=9, side=side)
    key = a.mask([well_poly(side, 0, 0, w, h, d(7), 9)])
    a.layer(key, 3.0, 1.4, P["face2"])
    a.sink(a.dist(key, "cheb" if side == "china" else "edt") > 3.4 * K, 2.0, 1.0, P["glass"])
    m = rank_glyph_mask(a, side, d(22), h / 2, d(28))
    p = np.clip(a.dist(m, "edt") / (0.6 * K), 0, 1)
    a.hgt += (1.0 * K * p).astype(np.float32)
    # lit while a point waits: the rank sign turns gold and the key's rim glows in the side's light, as a power's
    # ready glow does, so the plate itself says there is something to spend (review 19-1)
    a.material(m, (GOLD, "gold", 1.0, 34) if lit else P["glyph_dim"])
    tab = [(w - d(23), d(4)), (w - d(5), d(4)), (w - d(5), d(38)), (w - d(14), d(33)), (w - d(23), d(38))]
    tm = a.mask([tab])
    a.layer(tm, 1.8, 0.8, P["trim_lit"] if lit else P["trim"])
    if lit:
        a.glow(tm, P["accent"], 0.35, 1.2)
        a.glow(m, GOLD, 0.45, 1.4)
        a.emit[m] += np.array(GOLD, np.float32) * 0.2
        rim = key & (a.dist(key, "edt") < 2.2 * K)
        a.paint(rim, P["trim_lit"], 0.0)
        a.glow(rim, P["accent"], 0.8, 1.8)
    return a.render()


def tray_reference(side, n=3, seed=41):
    """The selection tray from the top right corner with n cells; cut into TrayCap, TrayCell and TrayEnd."""
    P = SIDES[side]
    cap, step = TRAY_CAP / K, TRAY_STEP / K
    end_w = 5.5 + 8 + 50 + 8 + SAFE_SIDE + 40
    w = cap + n * step + end_w
    h = TRAY_H
    W, H = d(w), d(h)
    cut = d(14)
    usa = [(0, -d(40)), (W + d(40), -d(40)), (W + d(40), H), (cut, H), (0, H - cut)]
    a = Art(W, H, seed=seed, side=side, ss=2)
    m = a.mask([top_outline(side, usa, cut, seed)])
    D = a.layer(m, 3.4, 2.4, P["shell"], open_=("top", "right"))
    a.layer(D > 3.0 * K, 2.4, 2.0, P["face"], open_=("top", "right"))
    sx0, sx1 = d(10), d(cap + n * step + 5.5)
    a.sink(a.mask([well_poly(side, sx0, d(4), sx1, d(60), d(7), 3)]), 2.6, 1.4, P["floor"])
    card = (d(18), d(8), d(68), d(56))
    cm = a.mask([well_poly(side, *card, d(5), 11)])
    a.layer(cm, 2.6, 1.0, P["face2"])
    a.sink(a.dist(cm, "cheb" if side == "china" else "edt") > 2.8 * K, 2.4, 1.0, P["glass"])
    a.emboss("team", (card[0] + card[2]) / 2, card[1] + d(14), d(17), dim=True)
    for i in range(n):
        x = d(cap) + i * TRAY_STEP + d(2.5)
        b = (x, d(8), x + d(50), d(56))
        a.layer(a.mask([well_poly(side, *b, d(5), 12)]), 2.2, 0.9, P["face2"])
        a.sink(a.mask([well_poly(side, b[0] + d(3), b[1] + d(3), b[2] - d(3), b[3] - d(13), d(3), 20)]), 2.0, 0.8, P["glass"])
        a.sink(a.mask([well_poly(side, b[0] + d(14), b[3] - d(12), b[2] - d(3), b[3] - d(2.5), d(2), 30)]), 1.0, 0.5, P["glass"])
    kx0 = sx1 + d(8)
    km = a.mask([well_poly(side, kx0, d(7), kx0 + d(50), d(57), d(8), 13)])
    a.layer(km, 2.2, 1.4, P["face2"])
    a.sink(a.dist(km, "cheb" if side == "china" else "edt") > 3.6 * K, 2.0, 1.0, P["glass"])
    a.emboss("settings", kx0 + d(25), d(32), d(26))
    if side == "usa":
        a.stud(d(6), H - d(18), 2.0 * K, P["stud"])
        a.stud(W - d(SAFE_SIDE + 40) - d(2), H - d(7), 2.0 * K, P["stud"])
    elif side == "china":
        a.paint((D > 2.4 * K) & (D < 5.4 * K) & (a.Y > H - d(9)) & (a.X > d(16)), P["trim"], 0.1)
    else:
        a.bolt(d(5), d(12), 1.8 * K, 20)
        a.bolt(W - d(SAFE_SIDE + 40) + d(4), H - d(10), 2.0 * K, 50)
        a.hazard((D > 1.2 * K) & (a.X > W - d(SAFE_SIDE + 40) + d(8)) & (a.Y > H - d(14)), 41, 4.0)
        a.scratches((D > 0) & ((a.X < d(cap)) | (a.X > d(cap + n * step))), 18, 41)
    img = a.render()
    pad = int(a.pad)
    img = img.crop((0, pad, img.width - pad, img.height))           # flush with the top and the right
    x0 = pad + TRAY_CAP
    return dict(TrayCap=img.crop((0, 0, x0, img.height)),
                TrayCell=img.crop((x0 + TRAY_STEP, 0, x0 + 2 * TRAY_STEP, img.height)),
                TrayEnd=img.crop((x0 + n * TRAY_STEP, 0, img.width, img.height)))


TRAY_SOCKET = (40, 44)            # dp: the selection tray's count socket and each type cell (TouchControls' TRAY_CELL_DP)
TRAY_WINDOW = (3, 3, 37, 29)      # a cell's portrait window inside it
TRAY_FOOT = (3, 31, 37, 41)       # a cell's foot plate under it, where the code writes "x3"
TRAY_BAR = (6, 37, 34, 40)        # the count socket's health trough, 3 dp tall along its foot


def tray_socket(side, kind, seed=43):
    """B's selection tray on the top right, one bezelled socket a piece in the side's cut: Count, the army glyph struck
    over the glass where the code writes the total and lays the group's health in the trough along the foot; Slot, a
    type's cell, a glass window for its portrait over a dark foot plate for its count (review 19-2: one portrait and
    a loose figure stood in for the mockup's count key and cells)."""
    P = SIDES[side]
    w, h = d(TRAY_SOCKET[0]), d(TRAY_SOCKET[1])
    a = Art(w, h, seed=seed + (kind == "Slot"), side=side)
    m = a.mask([well_poly(side, 0, 0, w, h, d(7), seed)])
    D = a.layer(m, 3.0, 2.0, P["shell"])
    a.layer(D > 2.2 * K, 2.2, 1.4, P["face2"])
    met = "cheb" if side == "china" else "edt"
    if kind == "Count":
        g = a.dist(m, met) > 3.6 * K
        a.sink(g, 2.4, 1.0, P["glass"])
        a.emboss("army", w / 2, d(11), d(15), dim=True)
        bx0, by0, bx1, by1 = (d(v) for v in TRAY_BAR)
        a.sink(a.mask([[(bx0, by0), (bx1, by0), (bx1, by1), (bx0, by1)]]), 0.8, 0.3, ((8, 10, 8), "flat", 0.1, 8))
    else:
        x0, y0, x1, y1 = (d(v) for v in TRAY_WINDOW)
        a.sink(a.mask([well_poly(side, x0, y0, x1, y1, d(3), seed + 5)]), 2.2, 0.8, ((6, 8, 10), "flat", 0.1, 8))
        x0, y0, x1, y1 = (d(v) for v in TRAY_FOOT)
        a.sink(a.mask([well_poly(side, x0, y0, x1, y1, d(2), seed + 9)]), 1.0, 0.5, ((12, 12, 14), "flat", 0.1, 8))
    if side == "usa":
        for p in ((d(4), d(4)), (w - d(4), d(4))):
            a.stud(p[0], p[1], 1.2 * K, P["stud"])
    elif side == "china":
        a.paint((D > 1.0 * K) & (D < 2.2 * K) & (a.Y < d(5)), P["trim"], 0.0)
    else:
        a.bolt(w - d(4.5), d(4.5), 1.3 * K, 25)
        a.scratches(D > 0, 6, seed)
    return a.render()


# ---------------------------------------------------------------------------------------------- small pieces
ZOOM_W, ZOOM_H = 26, 120          # dp: as tall as the stick's ring (TouchControls' zoomTrack, 2 x STICK_RADIUS)
ZOOM_TRAVEL = 36                  # the thumb's centre this far each way from the middle: (120 - 48) / 2
ZOOM_TROUGH = 16                  # the trough down its middle, about 60% of the rail's width
THUMB_W, THUMB_H = 32, 10         # a thin bar lying across the trough


def zoom_rail(side, seed=6):
    """The slim zoom rail standing in ZOOM's track at its length: a plate with a slot down its middle as long as the
    thumb travels and the magnifiers stamped at its ends, clear of the thumb at either stop."""
    P = SIDES[side]
    w, h = d(ZOOM_W), d(ZOOM_H)
    a = Art(w, h, seed=seed, side=side)
    if side == "usa":
        poly = well_poly(side, 0, 0, w, h, d(6))
    elif side == "china":
        poly = well_poly(side, 0, 0, w, h, d(8))
    else:
        poly = well_poly(side, 0, 0, w, h, d(6), seed)
    m = a.mask([poly])
    D = a.layer(m, 2.8, 1.8, P["shell"])
    a.layer(D > 2.2 * K, 2.0, 1.4, P["face"])
    mid = h / 2
    s0, s1 = mid - d(ZOOM_TRAVEL + 5), mid + d(ZOOM_TRAVEL + 5)       # the trough: the thumb's whole travel
    half = d(ZOOM_TROUGH) / 2
    a.sink(a.mask([well_poly(side, w / 2 - half, s0, w / 2 + half, s1, d(3), seed + 1)]), 2.6, 1.0, P["glass"])
    for i in range(1, 6):
        y = s0 + (s1 - s0) * i / 6
        a.sink(a.lines([(w / 2 - half + d(2), y), (w / 2 + half - d(2), y)], 0.6 * K), 0.4, 0.2, P["shell"])
    a.emboss("zoomin", w / 2, d(8), d(12))
    a.emboss("zoomout", w / 2, h - d(8), d(12))
    if side == "china":
        a.paint((D > 1.4 * K) & (D < 3.2 * K) & (a.Y < d(16)), P["trim"], 0.1)
        for y in (s0 + d(3), s1 - d(3)):
            a.dome(w - d(5), y, 1.1 * K, 0.9, P["stud"])
    elif side == "usa":
        for y in (s0 + d(4), s1 - d(4)):
            a.stud(w - d(5.5), y, 1.3 * K, P["stud"])
    else:
        a.bolt(w - d(6), mid + d(20), 1.6 * K, 20)
        a.weld((d(3), mid - d(30)), (d(3), mid - d(12)), 0.8 * K)
        a.scratches(D > 0, 8, seed)
    return a.render()


def rail_thumb(side, seed=7, across=True):
    """ZOOM's thumb lying across its rail (THUMB_W x THUMB_H), or across=False TURN's standing frame over the
    compass strip: a window the bearing's tape shows through, its pointer notch lit at the top."""
    P = SIDES[side]
    w, h = (d(THUMB_W), d(THUMB_H)) if across else (d(26), d(34))
    a = Art(w, h, seed=seed, side=side)
    m = a.mask([well_poly(side, 0, 0, w, h, d(4), seed)])
    if not across:
        m &= ~a.mask([well_poly(side, d(5), d(6), w - d(5), h - d(6), d(2), seed + 1)])
    D = a.layer(m, 3.2, 1.4, P["shell"])
    a.layer(D > 1.6 * K, 2.0, 1.0, P["face"])
    if across:
        for i in (-1, 0, 1):
            x = w / 2 + i * d(4)
            a.sink(a.lines([(x, d(4)), (x, h - d(4))], 1.0 * K), 0.8, 0.3, P["shell"])
        a.paint(a.lines([(d(3), h / 2), (w - d(3), h / 2)], 0.8 * K) & (D > 1.6 * K), P["trim_lit"], 0.0)
    else:
        ptr = a.mask([[(w / 2 - d(3.5), d(1.5)), (w / 2 + d(3.5), d(1.5)), (w / 2, d(5.5))]])
        a.layer(ptr, 0.8, 0.4, P["trim_lit"])
        a.glow(ptr, P["accent"], 0.6)
        for y in (h / 2 - d(4), h / 2, h / 2 + d(4)):
            for x in (d(2.5), w - d(2.5)):
                a.sink(a.lines([(x - d(1.2), y), (x + d(1.2), y)], 0.8 * K) & m, 0.6, 0.3, P["shell"])
    return a.render()


def compass(side, seed=8):
    """The thin N strip lying in TURN's track (its 120 dp): a plate round a glass the code writes the bearing's
    ticks and N into; the heading is read under TURN's thumb, the frame CompassThumb."""
    P = SIDES[side]
    w, h = d(120), d(24)
    a = Art(w, h, seed=seed, side=side)
    m = a.mask([well_poly(side, 0, 0, w, h, d(7), seed)])
    D = a.layer(m, 2.8, 1.6, P["shell"])
    a.layer(D > 2.0 * K, 1.8, 1.2, P["face"])
    a.sink(a.mask([well_poly(side, d(10), d(4), w - d(10), h - d(4), d(3), seed + 2)]), 2.6, 1.0, P["glass"])
    for x in (d(5), w - d(5)):
        if side == "usa":
            a.stud(x, h / 2, 1.5 * K, P["stud"])
        elif side == "china":
            a.stud(x, h / 2, 1.8 * K, P["stud"], 4, 45, 1.4)
        else:
            a.bolt(x, h / 2 + (d(2) if x > w / 2 else -d(1)), 1.5 * K, 15)
    return a.render()


FAN_WEDGE_DP, FAN_WEDGE_K = 340, K / 2     # the lit fan sector's disc: the wheel's reach, a soft piece at half density
FAN_WEDGE_HOLE = 48 / 170                   # TouchControls' WEDGE_INNER: the cancel ring's share of the reach
FAN_GLOW = {"usa": (128, 200, 255), "china": (255, 196, 82), "gla": (250, 214, 70)}   # ice blue, gold, hazard yellow


def fan_wedge(side):
    """The open fan's lit sector, a disc the code draws a wedge of (drawImageWedge) from the key's centre: the slot
    darkened, a band of the side's light rising to a bright rim at the reach and its halo just inside, clear in the
    cancel ring.  A glow and no metal, so it is painted flat rather than lit."""
    s = int(round(FAN_WEDGE_DP * FAN_WEDGE_K))
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) + 0.5
    r = np.hypot(x - s / 2, y - s / 2) / (s / 2)                      # 0 at the centre, 1 at the reach
    hole = FAN_WEDGE_HOLE
    glow = np.array(FAN_GLOW[side], np.float32)
    inside = np.clip((r - hole) / 0.02, 0, 1) * np.clip((1.0 - r) / 0.01, 0, 1)
    band = np.clip((r - 0.62) / 0.33, 0, 1) ** 2.2                    # light rising toward the rim
    rim = np.exp(-((r - 0.965) / 0.012) ** 2)                         # the bright edge
    halo = np.exp(-((r - 0.94) / 0.045) ** 2) * 0.55
    inner = np.exp(-((r - hole - 0.02) / 0.015) ** 2) * 0.5            # a thin lit lip on the cancel ring's side
    light = np.clip(band * 0.45 + rim + halo + inner, 0, 1)
    dark = np.array((4, 6, 8), np.float32)
    k = light[..., None]
    rgb = dark * (1 - k) + np.minimum(255, glow * (0.7 + 0.5 * k)) * k
    alpha = inside * np.clip(0.42 + light * 0.58, 0, 1) * 255
    out = np.dstack([rgb, alpha]).clip(0, 255).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def three(img, cap):
    """L, C and R of a horizontal piece: the ends cap texels wide, the middle one column made 8 wide."""
    w, h = img.size
    mid = img.crop((w // 2, 0, w // 2 + 1, h)).resize((8, h), Image.NEAREST)
    return img.crop((0, 0, cap, h)), mid, img.crop((w - cap, 0, w, h))


def pill(side, kind):
    """The count badge (gold) and the tray's +N chip (dark glass in the side's lit trim), 18 dp tall, no shadow."""
    P = SIDES[side]
    w, h = d(64), d(18)
    a = Art(w, h, pad=0, seed=12, side=side)
    if side == "usa":
        poly = well_poly(side, 0, 0, w, h, d(5))
    elif side == "china":
        poly = well_poly(side, 0, 0, w, h, d(6))
    else:
        poly = [(d(2), d(1)), (w - d(1), 0), (w, h - d(3)), (w - d(3), h), (d(1), h - d(1)), (0, d(4))]
    m = a.mask([poly])
    if kind == "Badge":
        D = a.layer(m, 2.0, 1.0, P["trim_lit"] if side == "usa" else ((150, 110, 30), "gold", 0.8, 30))
        a.paint(D > 1.4 * K, (GOLD, "gold", 0.9, 34))
        a.sink(D > 3.0 * K, 0.6, 0.6, ((214, 164, 34), "gold", 0.6, 24))
    else:
        # the +N chip a filled plate of the side's lit trim, its face a shade deeper so the white figure reads: a
        # hollow ring read as a bracket on the USA's tray (review 19-1)
        D = a.layer(m, 2.0, 1.0, P["trim_lit"])
        deep = tuple(int(v * 0.45) for v in P["trim_lit"][0])
        a.sink(D > 1.6 * K, 0.6, 0.6, (deep,) + P["trim_lit"][1:])
    img = a.render(shadow=False)
    return dict(zip((kind + "L", kind + "C", kind + "R"), three(img, int(d(9)))))


def name_tag(side, seed=99):
    """The lit item's name plate, 26 dp tall: a dark glass in the side's frame, its right end a pointer."""
    P = SIDES[side]
    w, h = d(160), d(26)
    a = Art(w, h, pad=0, seed=seed, side=side)
    k = d(6)
    if side == "usa":
        body = [(k, 0), (w - d(12), 0), (w, h / 2), (w - d(12), h), (k, h), (0, h - k), (0, k)]
    elif side == "china":
        s = d(3.5)
        body = [(s, 0), (w - d(12), 0), (w, h / 2), (w - d(12), h), (s, h), (s, h - s), (0, h - s), (0, s), (s, s)]
    else:
        body = [(d(2), d(2)), (w - d(13), 0), (w, h / 2 + d(1)), (w - d(11), h), (d(1), h - d(1)), (0, d(5))]
    m = a.mask([body])
    # the frame in the side's own material, a dark glass inside for the words (review 19-2: one navy slab with a grey
    # border on all three): America brushed steel with a cyan keyline, China red lacquer with a gold bead, the GLA bone
    # with a rusted rim
    frame = {"usa": P["face"], "china": P["trim"], "gla": ((198, 184, 150), "paint", 0.2, 10)}[side]
    D = a.layer(m, 2.8, 1.6, P["shell"])
    a.layer(D > 1.6 * K, 1.6, 1.0, frame)
    if side == "gla":
        a.paint((D > 1.6 * K) & (D < 2.8 * K), ((112, 54, 26), "scrap", 0.15, 8))
        a.scratches(D > 1.6 * K, 8, seed)
    a.sink(D > 4.6 * K, 1.6, 1.0, ((14, 16, 20), "glass", 0.9, 70) if side != "gla" else P["glass"])
    line = (D > 3.8 * K) & (D < 4.6 * K)
    if side == "usa":
        a.paint(line, mat_paint(side, (84, 222, 255), 0.8, 40))
        a.glow(line, (84, 222, 255), 0.35)
    elif side == "china":
        a.paint(line, P["stud"])
    tip = m & (a.X > w - d(14)) & (D > 0.8 * K) & (D < 2.4 * K)
    a.glow(tip, P["accent"], 0.5)
    img = a.render(shadow=False)
    return dict(zip(("TagL", "TagC", "TagR"), three(img, int(d(14)))))


MODE_CHIP_H, MODE_CHIP_CAP = 48, 22    # dp: TouchControls' TOP_KEY, the mode chip's height; each end slice's width


def mode_chip(side, seed=101):
    """The mode's chip right of the money (Apocalypse's clocks, Art of Defense's lives and wave), TOP_KEY tall and as
    wide as the top row leaves it: the side's frame round a dark glass (America brushed steel with a cyan keyline and
    an octagon stud each end, China red lacquer with a gold bead and gold studs, the GLA bone over rust with a hex bolt
    each end), cut as a 3-slice whose middle is the frame and glass alone.  The code lays the clock's marks (the PC
    layout's sun, moon, chevrons, gate arrows and skull) and the figures in the glass.  Review 23-2: the Direct Strike
    key it borrowed was a flat black box beside a money plate in the side's metal."""
    P = SIDES[side]
    w, h = d(MODE_CHIP_CAP * 2 + 40), d(MODE_CHIP_H)
    a = Art(w, h, pad=0, seed=seed, side=side)
    if side == "usa":
        k = d(9)
        body = [(k, 0), (w - k, 0), (w, k), (w, h - k), (w - k, h), (k, h), (0, h - k), (0, k)]
    elif side == "china":
        s = d(5)
        body = [(s, 0), (w - s, 0), (w - s, s), (w, s), (w, h - s), (w - s, h - s), (w - s, h), (s, h), (s, h - s), (0, h - s),
                (0, s), (s, s)]
    else:
        body = [(d(2), d(2)), (w - d(4), 0), (w, d(7)), (w - d(1), h - d(3)), (w - d(7), h), (d(2), h - d(1)), (0, h - d(9)), (d(1), d(10))]
    # a texel clear of the canvas's edge all round, so the frame's distance runs from every side (pad 0: the slices are the
    # key's full height)
    m = a.mask([[(1.5 + x * (w - 3) / w, 1.5 + y * (h - 3) / h) for x, y in body]])
    # the GLA's bone a smooth coat here: its mottle, cut off at the end slices, showed a seam where the middle stretches
    frame = {"usa": P["face"], "china": P["trim"], "gla": ((198, 184, 150), "lacquer", 0.2, 10)}[side]
    D = a.layer(m, 2.8, 1.6, P["shell"])
    a.layer(D > 1.6 * K, 1.6, 1.0, frame)
    if side == "gla":
        a.paint((D > 1.6 * K) & (D < 3.2 * K), ((112, 54, 26), "lacquer", 0.15, 8))
        a.scratches((D > 1.6 * K) & ((a.X < d(MODE_CHIP_CAP - 2)) | (a.X > w - d(MODE_CHIP_CAP - 2))), 8, seed)
    a.sink(D > 6.0 * K, 1.8, 1.0, ((14, 16, 20), "glass", 0.9, 70) if side != "gla" else P["glass"])
    line = (D > 5.2 * K) & (D < 6.0 * K)
    if side == "usa":
        a.paint(line, mat_paint(side, (84, 222, 255), 0.8, 40))
        a.glow(line, (84, 222, 255), 0.3)
    elif side == "china":
        a.paint(line, P["stud"])
    for x in (d(3.2), w - d(3.2)):
        if side == "gla":
            a.bolt(x, h / 2, 1.3 * K, 15)
        else:
            a.stud(x, h / 2, 1.5 * K, P["stud"], 8 if side == "usa" else 4, 22.5 if side == "usa" else 45, 1.2)
    img = a.render(shadow=False)
    return dict(zip(("ModeChipL", "ModeChipC", "ModeChipR"), three(img, int(d(MODE_CHIP_CAP)))))


PIP = 20    # dp: a pip seated on a 48 dp key's rim at 45 degrees (ALERT's home)


def pip(side, glyph, seed=60):
    """A small plate seated on a key's rim: the side's cut round dark glass, one glyph of the set in it."""
    P = SIDES[side]
    s = d(PIP)
    r = s / 2
    a = Art(s, s, pad=d(3), seed=seed, side=side)
    if side == "usa":
        poly = octagon(r, r, r)
    elif side == "china":
        poly = stepped(r, r, r * 0.97, r * 0.16, r * 0.13)
    else:
        poly = ragged(r, r, r * 0.93, seed, n=7, lo=0.95, hi=1.08)
    m = a.mask([poly])
    D = a.layer(m, 2.4, 1.0, P["shell"])
    a.layer(D > 1.4 * K, 1.0, 0.8, P["face2"])
    a.sink(a.dist(m, "cheb" if side == "china" else "edt") > 3.0 * K, 1.6, 0.8, P["glass"])
    a.emboss(glyph, r, r - d(0.5), d(12), k=0.7)
    return a.render(sh_off=(0.8, 1.4), sh_blur=1.2, sh_k=0.7)


def glyph_piece(side, kind):
    """One glyph of the set at 32 dp, raised in the side's finish (the GLA's sprayed), on nothing."""
    P = SIDES[side]
    s = d(32)
    a = Art(s, s, pad=d(3), seed=sum(map(ord, kind)), side=side)
    m = a.glyph(kind, s / 2, s / 2, s)
    a.layer(m, 1.4, 0.6, P["glyph"], metric="edt")
    return a.render(sh_off=(0.8, 1.2), sh_blur=0.9, sh_k=0.8)


def nine(img, corner):
    """TL..BR of a 9-slice: the corners corner texels square, the edges and the centre one texel made 8."""
    w, h = img.size
    c = corner
    mx, my = w // 2, h // 2
    col = lambda y0, y1: img.crop((mx, y0, mx + 1, y1)).resize((8, y1 - y0), Image.NEAREST)  # noqa: E731
    row = lambda x0, x1: img.crop((x0, my, x1, my + 1)).resize((x1 - x0, 8), Image.NEAREST)  # noqa: E731
    return dict(TL=img.crop((0, 0, c, c)), T=col(0, c), TR=img.crop((w - c, 0, w, c)),
                L=row(0, c), C=img.crop((mx, my, mx + 1, my + 1)).resize((8, 8), Image.NEAREST), R=row(w - c, w),
                BL=img.crop((0, h - c, c, h)), B=col(h - c, h), BR=img.crop((w - c, h - c, w, h)))


def sheet_master(side, seed=200):
    """The plate a map or menu sheet stands on, flush with the top: shell, lip, the recessed floor, the side's
    fittings in the foot corners only, so the edges stretch clean."""
    P = SIDES[side]
    w = h = d(240)
    a = Art(w, h, pad=d(6), seed=seed, side=side, ss=2)
    cut = d(22)
    usa = [(0, -d(40)), (w, -d(40)), (w, h - cut), (w - cut, h), (cut, h), (0, h - cut)]
    m = a.mask([top_outline(side, usa, cut, seed) if side != "gla" else usa])
    D = a.layer(m, 3.6, 2.6, P["shell"], open_=("top",))
    a.layer(D > 3.2 * K, 2.6, 2.2, P["face"], open_=("top",))
    a.sink(a.dist(m, open_=("top",)) > 11 * K, 2.4, 1.8, P["floor"], open_=("top",))
    if side == "china":
        a.paint((D > 2.4 * K) & (D < 6.0 * K) & (a.Y > h - d(14)), P["trim"], 0.1)
        for x, y in ((d(5.5), h - d(30)), (w - d(5.5), h - d(30)), (d(30), h - d(5.5)), (w - d(30), h - d(5.5))):
            a.stud(x, y, 2.6 * K, P["stud"], 4, 45, 1.6)
    elif side == "usa":
        for x, y in ((d(9), h - d(30)), (w - d(9), h - d(30)), (d(30), h - d(9)), (w - d(30), h - d(9))):
            a.stud(x, y, 2.4 * K, P["stud"])
    else:
        a.bolt(d(8), h - d(28), 2.0 * K, 10)
        a.bolt(w - d(26), h - d(8), 1.8 * K, 40)
        a.hazard((D > 1.2 * K) & (D < 3.0 * K) & (a.X > w - d(36)) & (a.Y > h - d(36)), seed, 4.0)
    a.tex("brushed")
    img = a.render()
    pad = int(a.pad)
    img = img.crop((0, pad, img.width, img.height))
    return {"Sheet" + k: v for k, v in nine(img, int(d(40)) + pad).items()}


def map_well(side, seed=210):
    """The big map's bezel: a raised ring round a sunk glass, its north mark at the top middle (an edge piece, so
    the code draws it once at the bezel's middle as part of T)."""
    P = SIDES[side]
    w = h = d(120)
    a = Art(w, h, pad=d(4), seed=seed, side=side)
    m = a.mask([well_poly(side, 0, 0, w, h, d(14), seed)])
    a.layer(m, 1.0, 1.0, P["face2"])
    g = a.mask([well_poly(side, d(7), d(7), w - d(7), h - d(7), d(10), seed)])
    a.sink(g, 4.0, 2.0, P["glass"])
    img = a.render()
    return {"Well" + k: v for k, v in nine(img, int(d(20) + a.pad)).items()}


def sheet_key(side, state, seed=40):
    """A sheet's row key, 56 dp tall: the face2 plate round a glass well; L lit (an accent edge), Prime the one
    primary key (the side's trim with its glow).  The glyph and the word are the code's."""
    P = SIDES[side]
    w, h = d(240), d(56)
    a = Art(w, h, pad=d(5), seed=seed, side=side)
    km = a.mask([well_poly(side, 0, 0, w, h, d(10), seed)])
    a.layer(km, 2.6, 1.6, P["trim"] if state == "Prime" else P["face2"])
    if state in ("L", "Prime"):
        a.glow(km & (a.dist(km) < 2.4 * K), P["accent"], 0.6, 1.4)
    a.sink(a.dist(km, "cheb" if side == "china" else "edt") > 4.0 * K, 2.0, 1.0, P["glass"])
    img = a.render(shadow=False)
    pad = int(a.pad)
    img = img.crop((pad, pad, img.width - pad, img.height - pad))
    return dict(zip(("SheetKey%sL" % state, "SheetKey%sC" % state, "SheetKey%sR" % state), three(img, int(d(28)))))


# ---------------------------------------------------------------------------------------------- the side's pieces
def pieces(side_name):
    side = CODE[side_name]
    out = {}
    out.update(act_pieces(side))
    for i, (name, deg) in enumerate(INNER.items()):
        glyph = name.lower()
        for st in ("", "P", "I"):
            out["Key" + name + st] = key_art(side, CMD, "cmd", glyph, (deg + 180) % 360, 50 + i, st)
    out["KeyCancel"] = key_art(side, CMD, "cmd", "cancel", 11, 50, "X")
    out["KeyCancelP"] = key_art(side, CMD, "cmd", "cancel", 11, 50, "P")
    # the arc's other command key, RALLY over POWERS, with its glyph struck in; the menu key at the top right; the PC
    # bar's FIRE and PATH keys
    # and the top left's CHAT and PLAYERS keys in the same small-key bezel (review 19-2: plain dark squares before)
    for name, glyph, seed, states in (("Rally", "rally", 53, ("", "P", "I")),
                                      ("Menu", "settings", 55, ("", "P")), ("Force", "attack", 56, ("", "P")),
                                      ("Route", "rally", 59, ("", "P")), ("Chat", "chat", 65, ("", "P")),
                                      ("Players", "players", 66, ("", "P"))):
        for st in states:
            out["Key" + name + st] = key_art(side, CMD, "cmd", glyph, 45, seed, st)
    out["FanWedge"] = fan_wedge(side)
    out["CompassThumb"] = rail_thumb(side, 9, across=False)
    for name, deg in list(OUTER.items()) + [("Team", TEAM_FACE)]:
        glyph = None if name == "Context" else name.lower()        # CONTEXT a bare body for the side's Glyph<G>
        for st in ("", "P", "I"):
            out["Key" + name + st] = key_art(side, WHL, "wheel", glyph, deg, OUTER_SEED[name], st)
    for ov in OVERLAYS:
        out["KeyPowers" + ov] = key_art(side, WHL, "wheel", "powers", OUTER["Powers"], OUTER_SEED["Powers"], overlay=ov)
    for st in ("", "P", "I", "L", "R"):
        out["KeyAlert" + st] = key_art(side, CMD, "cmd", "alert", 45, 57, st)
    for st in ("", "P", "I"):
        out["KeyIdle" + st] = key_art(side, CMD, "cmd", "idle", 45, 58, st)
    out["PipBase"] = pip(side, "home")
    out["Rails"] = rails(side)
    out["RailsNarrow"] = rails(side, narrow=True)
    out["Stick"] = stick(side)
    out["Knob"] = knob(side, False)
    out["KnobP"] = knob(side, True)
    for st in ("Ground", "Own", "Enemy", "Capture", "Enter"):
        out["Cross" + st] = crosshair(side, st)
    out["WheelBed"] = wheel_bed(side)
    for n in (2, 3, 4):
        out["WheelInner%d" % n] = wheel_inner(side, n)
        for i in range(n):
            out["WheelLitInner%d_%d" % (n, i)] = slot_lit(side, INNER_RING[:4] + (n,), i)
    for i in range(OUTER_RING[4]):
        out["WheelLitOuter%d" % i] = slot_lit(side, OUTER_RING, i)
    out["Lock"] = lock_badge(side)
    out.update(name_tag(side))
    out.update(mode_chip(side))
    for kind in ("Wide", "Compact"):
        out["Ribbon" + kind] = ribbon(side, kind)
    out["Rank"] = rank_key(side, False)
    out["RankL"] = rank_key(side, True)
    out.update(tray_reference(side))
    for kind in ("Count", "Slot"):
        out["Tray" + kind] = tray_socket(side, kind)
    out["Rail"] = zoom_rail(side)
    out["RailThumb"] = rail_thumb(side)
    out["Compass"] = compass(side)
    out.update(pill(side, "Badge"))
    out.update(pill(side, "Chip"))
    out.update(sheet_master(side))
    out.update(map_well(side))
    for st in ("", "L", "Prime"):
        out.update(sheet_key(side, st))
    for g in GLYPHS:
        out["Glyph" + g[0].upper() + g[1:]] = glyph_piece(side, g)
    return out


# ---------------------------------------------------------------------------------------------- packing and shipping
def packing(sizes):
    """Bottom left on a skyline, tallest first, names breaking ties, onto as many SHEET square sheets as it
    takes; every piece GAP clear of its neighbours.  Returns {name: (sheet, (x0, y0, x1, y1))} and the count."""
    at, sheets, skyline = {}, 0, None
    left = sorted(sizes.items(), key=lambda item: (-item[1][1], -item[1][0], item[0]))
    while left:
        skyline = [EDGE] * SHEET
        sheets += 1
        rest = []
        for name, (w, h) in left:
            assert w <= SHEET - 2 * EDGE and h <= SHEET - 2 * EDGE, "%s is %dx%d, bigger than a sheet" % (name, w, h)
            y, x = min((max(skyline[x:x + w]), x) for x in range(EDGE, SHEET - EDGE - w + 1, 2))
            if y + h > SHEET - EDGE:
                rest.append((name, (w, h)))
                continue
            at[name] = (sheets, (x, y, x + w, y + h))
            for c in range(max(0, x - GAP + 1), min(SHEET, x + w + GAP - 1)):
                skyline[c] = max(skyline[c], y + h + GAP)
        assert len(rest) < len(left), "nothing fits a fresh sheet"
        left = rest
    for i, (n, (s, a)) in enumerate(sorted(at.items())):
        for m, (t, b) in sorted(at.items())[i + 1:]:
            assert s != t or a[2] + 3 <= b[0] or b[2] + 3 <= a[0] or a[3] + 3 <= b[1] or b[3] + 3 <= a[1], "%s meets %s" % (n, m)
    return at, sheets


def put(sheet, img, box):
    """img into its box with a one texel gutter of its own edge round it."""
    x0, y0, x1, y1 = box
    assert img.size == (x1 - x0, y1 - y0)
    g = np.pad(np.asarray(img.convert("RGBA")), ((1, 1), (1, 1), (0, 0)), mode="edge")
    sheet.paste(Image.fromarray(g), (x0 - 1, y0 - 1))


def texture_name(side, n):
    return "ReforgedHudTouchAndroid%s%d" % (side, n)


def sheet_heights(at, count):
    """Each sheet SHEET high but the last, cut to the power of two its pieces (gutter included) need."""
    used = max(box[3] for n, box in at.values() if n == count) + 1
    return [SHEET] * (count - 1) + [1 << (used - 1).bit_length()]


def ini_text(side, at, heights):
    blocks = []
    for name in sorted(at):
        n, (x0, y0, x1, y1) = at[name]
        blocks.append("MappedImage TouchA%s%s\n  Texture = %s.tga\n  TextureWidth = %d\n  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n"
                      % (name, side, texture_name(side, n), SHEET, heights[n - 1], x0, y0, x1, y1))
    return "\n".join(blocks)


def check(side, named):
    """What the code and A2 lean on: every piece the C++ draws is there, centred pieces are square round their
    centre, the act faces match the body's size, the 3-slices share a height, glyph sizes agree."""
    for n in ("ActBody", "Stick", "Knob", "KnobP", "KeyAlert", "KeyAlertI", "KeyAlertL", "KeyAlertR", "KeyIdle", "KeyIdleI",
              "CrossGround", "CrossOwn", "CrossEnemy", "CrossCapture", "CrossEnter", "PipBase"):
        assert n in named, "%s lacks %s" % (side, n)
        assert named[n].width == named[n].height, "%s%s is not square round its centre" % (n, side)
    for f in FACES:
        assert named["ActFace" + f].size == named["ActFaceGround"].size, f
    for ov in OVERLAYS:         # cut by angle round the key's centre: on the key's own canvas
        assert named["KeyPowers" + ov].size == named["KeyPowers"].size, ov
    for pre in ("Badge", "Chip", "Tag", "ModeChip", "SheetKey", "SheetKeyL", "SheetKeyPrime"):
        hs = {named[pre + s].height for s in "LCR"}
        assert len(hs) == 1, "%s's slices differ in height" % pre
    assert named["TrayCell"].width == TRAY_STEP and named["TrayCap"].width == TRAY_CAP + int(PAD * K), \
        (named["TrayCell"].width, named["TrayCap"].width)
    assert len({named["Glyph" + g[0].upper() + g[1:]].size for g in GLYPHS}) == 1
    a = np.asarray(named["ActFaceEnemy"])[..., 3]
    assert a[a.shape[0] // 2, a.shape[1] // 2] == 255 and a[0, 0] == 0, "an act face is not a feathered lens"


def write_dds(sheet, path):
    sheet.save(path, pixel_format="DXT5")
    with open(path, "rb") as f:
        assert f.read(88)[84:88] == b"DXT5", "%s is not DXT5: Pillow %s cannot write it, use 11.2 or later" % (
            path, Image.__version__)


def ship(side, sheets, at):
    """The textures and the mapped INI into Code/Data, the same files into Run, each compared after the copy.
    A Run texture is a hard link to its master where the volume allows (nine 4 MB sheets twice over filled a
    small drive), a plain copy otherwise."""
    import hud_command_bar as H                  # its DXT5 block repair
    files = []
    for n, img in enumerate(sheets, 1):
        dds = os.path.join(DATA, TEXTURES, texture_name(side, n) + ".dds")
        write_dds(img, dds)
        H.dxt5_touch_up(dds, img)
        files.append((dds, TEXTURES))
    ini = os.path.join(DATA, MAPPED, "ReforgedHudTouchAndroid%s.ini" % side)
    with open(ini, "w", encoding="ascii", newline="\r\n") as f:
        f.write(ini_text(side, at, [img.height for img in sheets]))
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


def contact(named, side, path):
    """Every piece on a dark ground at its own size, for looking at."""
    order = sorted(named, key=lambda n: (-named[n].height, n))
    W, x, y, row, out = 3000, 8, 8, 0, []
    for n in order:
        w, h = named[n].size
        if x + w > W - 8:
            x, y, row = 8, y + row + 8, 0
        out.append((n, x, y))
        x += w + 8
        row = max(row, h)
    img = Image.new("RGBA", (W, y + row + 8), (58, 44, 34, 255))
    for n, x, y in out:
        img.alpha_composite(named[n], (x, y))
    img.convert("RGB").save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--png", help="write the sheets, every piece and a contact sheet as PNG here")
    ap.add_argument("--ship", action="store_true", help="write the textures and mapped INIs into Code/Data and Run")
    ap.add_argument("--side", choices=SIDE_NAMES)
    args = ap.parse_args()
    assert args.png or args.ship, "nothing to write: give --png DIR, --ship or both"
    for side in [args.side] if args.side else SIDE_NAMES:
        named = pieces(side)
        check(side, named)
        at, count = packing({n: img.size for n, img in named.items()})
        sheets = [Image.new("RGBA", (SHEET, h), (0, 0, 0, 0)) for h in sheet_heights(at, count)]
        for name, (n, box) in at.items():
            put(sheets[n - 1], named[name], box)
        print("%s: %d pieces on %d sheets" % (side, len(named), count), flush=True)
        if args.png:
            os.makedirs(os.path.join(args.png, side), exist_ok=True)
            for n, img in enumerate(sheets, 1):
                img.save(os.path.join(args.png, texture_name(side, n) + ".png"))
            for name, img in named.items():
                img.save(os.path.join(args.png, side, "TouchA" + name + ".png"))
            contact(named, side, os.path.join(args.png, "contact-%s.png" % side))
        if args.ship:
            ship(side, sheets, at)
        print(side, "done", flush=True)


if __name__ == "__main__":
    main()
