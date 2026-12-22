"""The match's chat box, the event feed's plates and the refusal bar, in the command bar's own metal, and the crops
of the armies' pictures that stand for a player in a line.

    ReforgedHud<Side>MatchChat.dds   <Side>Pro<Piece> for America, China, Gla and the Observer, each in its bar's build:
        ChatBox                      the open box, its wells and its keys' seats; no keys, no words
        ChatKey, H, P, Lit           an audience key: up, under the pointer, pushed, the audience in force
        ChatWatchersKey              the Observer's alone: one lit audience key over both seats
        ChatClear, H, P
        ChatUp, ChatDown, ChatNewest, H, P, D    the scroll keys; ChatNewestLit when newer lines stand below
        ChatBadge                    the plate of the count on the newest key
        FeedL, FeedRun, FeedEnd      a feed plate from the screen's left edge
        RefusalL, RefusalRun, RefusalR
    ReforgedMatchChat.tga            ReforgedChatFade, Star, Clock and Arrow, white for the code to tint
    ReforgedFaces.ini                ReforgedFace_<image>, crops of pictures the game has; no texture

    python Tools/hud_match_chat.py [--side SIDE] [--png DIR]      # writes Data/ and copies it into Run/

Lengths are pixels at 1080, drawn K texels a pixel.  A plate of any length is L, then Run over and over, its last
copy cut where End (or R) begins.  Whatever is coarse in a run's grain is even along it, so a cut copy meets the end
piece without a step."""
import argparse
import filecmp
import os
import re
import shutil

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import hud_command_bar as H

K = 2                                           # texels a pixel at 1080
H.SS = 6                                        # the bar's painter in pixels, sampled finely enough to keep K of them
# the watcher's grey in America's build, as on his pieces, without the wear: it would not meet itself along a run
H.BAR_LOOKS["Observer"] = dict(H.sheet_look("Observer"), worn=False)
H.COMMAND_TAB_OPEN["Observer"] = H.TAB_RADIO_OBS_OPEN
SIDES = (*H.SIDES, "Observer")
PAD = 24                                        # canvas round a piece: the shading's blurs reach 16
MARGIN = 8                                      # round a box or a plate in its picture, for the shadow
SHEET, SHARED = (2048, 1024), (256, 64)
DATA = os.path.join(H.HERE, "..", "Data")
RUN = os.path.join(H.HERE, "..", "..", "Run")
TEXTURES, MAPPED = os.path.join("Art", "Textures"), os.path.join("INI", "MappedImages", "HandCreated")

BOX = (566, 566, 1384, 812)                     # where the box stands on a 1920x1080 screen, over the money tab
WELLS = {"History": (14, 14, 756, 180), "Entry": (300, 192, 658, 232)}      # and what stands in it, from its corner
KEYS = {"Everyone": (14, 192, 150, 232), "Allies": (156, 192, 292, 232), "Clear": (666, 192, 804, 232),
        "Up": (764, 14, 804, 64), "Down": (764, 72, 804, 122), "Newest": (764, 130, 804, 180)}

RUN_W = 96                                      # both runs' period
FEED_H, FEED_L, FEED_TAIL, FEED_POINT = 34, 48, 24, 16      # End starts TAIL before the plate's body ends; POINT past it
REFUSAL_H, REFUSAL_IN, REFUSAL_OUT = 38, 28, 12             # an end piece's plate in from the body's side, and out of it
REFUSAL_GLASS = dict(glass=(74, 14, 12), glass_lo=(46, 8, 7))
LINK = (150, 156, 166)

# Every picture UIStyle::factionPortrait can answer for an army: its texture, the texture's size, its box there, the
# face's middle and the crop's width as shares of the picture.  The generals and the three plain sides have a face.
# With the drawn faces switched off a plain side answers with its Command Center, an observer always with an icon.
CHALLENGE, SHELL = "SCGenChallengeWinLoss512_%03d.tga", "SCSmShellUserInterface512_001.tga"
FACE = (36, 22)
FACES = {
    "PAAirGen": (CHALLENGE % 21, (512, 512), (1, 1, 332, 328), (.61, .33), .46),
    "PALaserGen": (CHALLENGE % 4, (512, 512), (1, 1, 333, 328), (.50, .35), .46),
    "PASuperwpnGen": (CHALLENGE % 7, (512, 512), (1, 1, 333, 328), (.52, .28), .46),
    "PNInfantryGen": (CHALLENGE % 13, (512, 512), (1, 1, 333, 328), (.58, .35), .46),
    "PNNukeGen": (CHALLENGE % 1, (512, 512), (1, 1, 333, 328), (.46, .33), .46),
    "PNTankGen": (CHALLENGE % 3, (512, 512), (1, 1, 333, 328), (.45, .42), .46),
    "PNBossGen": (CHALLENGE % 10, (512, 512), (1, 1, 333, 328), (.50, .40), .46),
    "PUDemolGen": (CHALLENGE % 22, (512, 512), (1, 1, 332, 328), (.32, .40), .46),
    "PUStealth": (CHALLENGE % 25, (512, 512), (1, 1, 332, 328), (.40, .32), .46),
    "PUThraxGen": (CHALLENGE % 28, (512, 512), (1, 1, 332, 328), (.49, .33), .46),
    "FactionPortraitAmerica": ("ReforgedFactionPortraits.tga", (2048, 512), (4, 4, 508, 502), (.57, .37), .46),
    "FactionPortraitChina": ("ReforgedFactionPortraits.tga", (2048, 512), (516, 4, 1020, 502), (.55, .36), .46),
    "FactionPortraitGLA": ("ReforgedFactionPortraits.tga", (2048, 512), (1028, 4, 1532, 502), (.47, .28), .46),
    "SAComCentr_L": ("SAUserInterface512_002.tga", (512, 512), (367, 1, 487, 97), (.50, .46), .94),
    "SNComCentr_L": ("SNUserInterface512_003.tga", (512, 512), (1, 197, 109, 286), (.50, .44), .94),
    "SUHeadquarters_L": ("SUUserInterface512_003.tga", (512, 512), (245, 197, 365, 293), (.50, .46), .94),
    "GameinfoOBSRVR": (SHELL, (512, 512), (163, 424, 187, 446), (.50, .50), .92),
}


# ------------------------------------------------------------------------------------------------ the painter at K
def texels(premul, w, h):
    """hud_command_bar.downsample, K texels a pixel where the bar keeps one."""
    n = H.SS // K
    small = premul.reshape(h * K, n, w * K, n, 4).mean(axis=(1, 3))
    small[..., :3] /= np.maximum(small[..., 3:], 1e-6)
    return Image.fromarray((np.clip(small, 0, 1) * 255 + 0.5).astype(np.uint8))


H.downsample = texels


class Grain:
    """shade's grain, its coarse blocks as large in pixels as on the bar.  run (x0, x1) lays it periodic along those
    columns, RUN_W long, and hands over to a free grain within PAD of them."""

    def __init__(self, p, run=None):
        self.shape, self.run = p.h.shape, run

    def noise(self, rng, sigma, block=1):
        block = block * H.SS // 3 if block > 1 else 1
        h, w = self.shape
        free = ndimage.gaussian_filter(rng.standard_normal((-(-h // block), -(-w // block))).astype(np.float32), sigma)
        free = np.repeat(np.repeat(free / (free.std() + 1e-6), block, 0), block, 1)[:h, :w]
        if self.run is None:
            return free
        k = self.share()
        return (free * k + self.along(H.GrownTiling.field(rng, (h, RUN_W * H.SS), sigma, block, 1)) * (1 - k)) \
            / np.sqrt(k ** 2 + (1 - k) ** 2)

    def scratches(self, rng):
        free = H.scratches(rng, self.shape)
        if self.run is None:
            return free
        k, period = self.share(), RUN_W * H.SS
        return free * k + self.along(H.scratches(rng, (self.shape[0], period), (0, period))) * (1 - k)

    def along(self, band):
        return band[:, (np.arange(self.shape[1]) - self.run[0] * H.SS) % band.shape[1]]

    def share(self):
        x = np.arange(self.shape[1]) / H.SS
        t = np.clip(np.maximum(self.run[0] - x, x - self.run[1]) / PAD, 0, 1)
        return (t * t * (3 - 2 * t))[None, :].astype(np.float32)


def lit(p, look, falloff=False, gloss=False, run=None):
    """A plate shaded and finished as the bar's are (shade, bar_finish): scanlines a pixel dark and a pixel light in
    the glass, the side's glint on the crests, the hottest highlights eased."""
    img = H.shade(p, look, falloff=falloff, tiling=Grain(p, run))
    n, w, h = H.SS // K, p.w * K, p.h_ * K
    down = lambda a: a.reshape(h, n, w, n).mean(axis=(1, 3))[..., None]      # noqa: E731
    glass = down((p.mat == H.GLASS).astype(np.float32))
    hs = ndimage.gaussian_filter(p.h, 0.7 * H.SS)
    gy, gx = np.gradient(hs)
    crest = np.clip(-ndimage.laplace(hs) * H.SS * H.SS * 1.4, 0, 1) * np.clip((gy + gx * 0.6) * H.SS * 0.9, 0, 1)
    crest = down(crest * (p.mat != H.GLASS) * p.alpha)
    a = np.asarray(img, np.float32) / 255
    rgb = a[..., :3]
    y = (np.arange(h) // K)[:, None, None]
    scan = np.where(y % 2 == 0, 0.74, 1.0) * (1 + 0.14 * np.exp(-((y - 300) % 200) / 70.0) * gloss)
    rgb = rgb * (1 - glass) + np.clip(rgb * scan + np.array([0.0, 0.012, 0.016]), 0, 1) * glass
    rgb = np.clip(rgb + crest * np.array(look["crest"]) * look["crest_k"], 0, 1)
    lum = rgb.max(2, keepdims=True)
    rgb = rgb * np.where(lum > 0.68, (0.68 + (lum - 0.68) * 0.6) / np.maximum(lum, 1e-6), 1.0)
    return Image.fromarray((np.dstack([rgb, a[..., 3:]]) * 255 + 0.5).astype(np.uint8))


def cut(img, x0, y0, x1, y1, clear="tb"):
    """A piece out of a lit canvas, in pixels.  Its shadow runs out before the sides named in clear (l, t, r, b)."""
    a = np.asarray(img.crop((x0 * K, y0 * K, x1 * K, y1 * K)), np.float32).copy()
    h, w = a.shape[:2]
    x, y = np.arange(w)[None, :], np.arange(h)[:, None]
    gone = np.full((h, w), 99.0)
    for side, d in (("l", x), ("t", y), ("r", w - 1 - x), ("b", h - 1 - y)):
        if side in clear:
            gone = np.minimum(gone, d)
    shadow = a[..., 3] < 0.46 * 255
    a[..., 3] = np.where(shadow, a[..., 3] * np.clip(gone / (3.0 * K), 0, 1), a[..., 3])
    return Image.fromarray((a + 0.5).astype(np.uint8))


# ------------------------------------------------------------------------------------------------ the open box
def casting(build, x0, y0, x1, y1):
    """The box's outline: America's 45 degree cuts, China's eaves and steps, the GLA's ragged scrap."""
    if build == "machined":
        return H.plate(x0, y0, x1, y1, *[("cut", 16)] * 4)
    if build == "terraced":
        left = [(x0 + 9, y1), (x0 + 9, y1 - 6), (x0, y1 - 6), (x0, y0 + 22)]
        left += H.curve((x0, y0 + 22), (x0 - 1, y0 + 6), (x0 - 7, y0 - 6), 8) + H.curve((x0 - 7, y0 - 6), (x0 + 7, y0), (x0 + 44, y0), 9)[1:]
        return left + [(x0 + x1 - x, y) for x, y in reversed(left)]
    ragged = [(x0 + 9, y0 + 3), (x0 + 60, y0 + 1), (x0 + 62, y0 - 4), (x0 + 196, y0 - 6), (x0 + 198, y0), (x1 - 40, y0 + 2),
              (x1 - 14, y0 + 6), (x1, y0 + 21), (x1 - 2, y1 - 24), (x1 - 10, y1 - 22), (x1 - 12, y1 - 3), (x0 + 30, y1),
              (x0 + 3, y1 - 14), (x0, y0 + 30)]
    return H.jitter(ragged, 5, 1.6, 16)


def fittings(b, build, x0, y0, x1, y1):
    """What each side fixes to the box's lip, clear of every well."""
    if build == "machined":                     # chevrons swept toward the middle, two seams, a stud in each foot
        for i in range(3):
            for x, s in ((x0 + 26 + 10 * i, 1), (x1 - 26 - 10 * i, -1)):
                b.inlay([[(x, y0 + 4), (x + 3 * s, y0 + 4), (x + 6 * s, y0 + 7.5), (x + 3 * s, y0 + 11), (x, y0 + 11),
                          (x + 3 * s, y0 + 7.5)]], H.ACCENT, 0.6)
        b.inlay([H.plate(x, y0 + 2, x + 1, y0 + 13) for x in (x0 + 230, x1 - 231)], H.INKM, 0.8)
        for x in (x0 + 9, x1 - 9):
            b.stud(x, y1 - 9, 2.4)
    elif build == "terraced":                   # two lacquer bands with a row of rivets between, a gold stud at each end
        b.inlay([H.plate(x0 + 70, y0 + 5, x0 + 250, y0 + 9), H.plate(x1 - 250, y0 + 5, x1 - 70, y0 + 9)], H.ACCENT, 0.4)
        for x in range(x0 + 268, x1 - 260, 22):
            b.rivet(x, y0 + 7, 1.9)
        b.bump([H.regular(x, y0 + 7, 2.8, 12) for x in (x0 + 56, x1 - 56)], 2.2, 1.4, H.GOLDM)
    else:                                       # a patch welded on crooked, five odd bolts
        b.bump([H.sheet(x1 - 190, y0 - 5, x1 - 96, y0 + 12, -2.2)], 1.8, 1.0, H.STEEL)
        p = H.Offset(b.p, -b.ox, -b.oy)
        p.weld((x1 - 190, y0 + 9), (x1 - 98, y0 + 12), 3)
        for i, (x, y) in enumerate(((x1 - 182, y0 + 3), (x1 - 104, y0 + 2), (x0 + 80, y0 + 3), (x0 + 8, y1 - 9), (x1 - 8, y0 + 40))):
            p.bolt(x, y, 2.6 if i % 2 else 3.2, i)


def chat_box(side):
    """Drawn where it stands on the screen: the GLA's corners are picked by their place."""
    look = H.BAR_LOOKS[side]
    build = look["build"]
    x0, y0, x1, y1 = BOX
    at = lambda r: (x0 + r[0], y0 + r[1], x0 + r[2], y0 + r[3])                  # noqa: E731
    b = H.ObsBox(x0 - PAD, y0 - PAD, x1 - x0 + 2 * PAD, y1 - y0 + 2 * PAD)
    b.tiers(casting(build, *BOX))
    fittings(b, build, *BOX)
    for r in WELLS.values():
        b.well(H.plate(*at(r)))
    for r in KEYS.values():
        b.well(H.shape(build, *H.grow(at(r), 1), 4), 3.5, 2)
    o = PAD - MARGIN
    return cut(lit(b.p, look, falloff=True, gloss=True), o, o, b.p.w - o, b.p.h_ - o, "ltrb")


# ------------------------------------------------------------------------------------------------ the keys
#           bezel, its height, the face's depth, the glyph's colour, how bright the side's open colour lights the face
STATES = {"": (H.STEEL, 3.6, 1.6, H.PAPER, 0), "H": (H.BRIGHT, 3.6, 1.6, H.GOLD, 0), "P": (H.STEEL, 2.4, 2.8, H.PAPER, 0.42),
          "Lit": (H.BRIGHT, 2.4, 2.8, (14, 16, 22), 1.0), "D": (H.DARK, 3.6, 1.6, (92, 96, 100), 0)}


def key(side, w, h, state, glyph=([], [])):
    """hud_command_bar.key_piece at K, its open tab the Lit state, and a state for the moment a key is pushed: down
    like the lit one, the light only coming up in it."""
    look = H.BAR_LOOKS[side]
    build, corner, o, rim = look["build"], 1.5, 32, H.COMMAND_TAB_RIM
    edge = H.MOUNT_GLYPH_BUILD.get(build, build)
    bezel, top, depth, ink, light = STATES[state]
    p = H.Painter(w + 2 * o, h + 2 * o)
    p.frame([H.shape(build, o, o, o + w, o + h, 4 * corner)], 2.2, edge, H.DARK, H.BEZEL_SCALE)
    p.frame([H.shape(build, o + rim, o + rim, o + w - rim, o + h - rim, 3.2 * corner)], top, edge, bezel, H.BEZEL_SCALE)
    i = rim + 3.2
    face = H.shape(build, o + i, o + i, o + w - i, o + h - i, 2 * corner)
    p.sink([face], depth, 1.0)
    img = H.shade(p, look, shadow=False, falloff=False, tiling=Grain(p)).crop((o * K, o * K, (o + w) * K, (o + h) * K))

    foot = 3 if state == "Lit" else 0           # the lit face's bright bar along its foot
    if light:                                   # the side's colour rising toward the foot
        colour = np.array(H.COMMAND_TAB_OPEN[side], np.float32)
        y = (np.arange(h * K) / K)[:, None, None]
        rgb = colour * (0.62 + 0.5 * (y - i) / (h - 2 * i)) * light * np.where(y // 1 % 2 == 0, 0.9, 1.0)
        rgb = np.where((y >= int(h - i - foot)) & (y < int(h - i)), np.minimum(colour * 1.25 + 60, 255), rgb)
        layer = Image.fromarray(np.broadcast_to(np.clip(rgb, 0, 255), (h * K, w * K, 3)).astype(np.uint8)).convert("RGBA")
        layer.putalpha(mask(w, h, [([[(x - o, y - o) for x, y in face]], 255)]))
        img.alpha_composite(layer)
    k = (h - 2 * i) / 14.5 * 0.48               # a glyph's 22 box on this face
    off = 0.8 if light else 0.0
    cx, cy = w / 2 + off, h / 2 + off - 0.4 * foot
    place = lambda polys: [[(cx + (x - 11) * k, cy + (y - 11) * k) for x, y in q] for q in polys]        # noqa: E731
    img.alpha_composite(flat(mask(w, h, [(place(glyph[0]), 255), (place(glyph[1]), 0)]), ink))
    return img


def mask(w, h, fills, big=16):
    """Polygons in pixels as a K texel mask, each list with its fill."""
    m = Image.new("L", (w * big, h * big), 0)
    d = ImageDraw.Draw(m)
    for polys, fill in fills:
        for q in polys:
            d.polygon([(x * big, y * big) for x, y in q], fill=fill)
    return m.resize((w * K, h * K), Image.BOX)


def flat(alpha, colour=(255, 255, 255)):
    img = Image.new("RGBA", alpha.size, tuple(colour) + (255,))
    img.putalpha(alpha)
    return img


def scroll_glyph(build, kind):
    """The bar's own page arrow turned up or down; on the newest key it lands on a bar."""
    turn = (lambda x, y: (y, 22 - x)) if kind == "Up" else (lambda x, y: (22 - y, x))
    raised, ink = ([[turn(x, y) for x, y in q] for q in polys] for polys in H.page_arrow_glyph(build, True))
    if kind == "Newest":
        fit = lambda polys: [[(11 + (x - 11) * .82, 8.6 + (y - 11) * .82) for x, y in q] for q in polys]     # noqa: E731
        raised, ink = fit(raised) + [H.plate(2.5, 18.2, 19.5, 21.2)], fit(ink)
    return raised, ink


def badge(side):
    """The count's plate, 24x18, near black in a grey line, its corners the side's."""
    build = H.BAR_LOOKS[side]["build"]
    shape = {"machined": lambda d: H.octagon(d, d, 24 - d, 18 - d, 4 - d * .6),
             "terraced": lambda d: H.plate(d, d, 24 - d, 18 - d, *[("notch", 1.5)] * 4),
             "scavenged": lambda d: [(d, 1 + d), (17 - d, d), (24 - d, 2.5 + d), (23.2 - d, 18 - d), (3 + d, 17.4 - d), (.6 + d, 14 - d)]}[build]
    img = flat(mask(24, 18, [([shape(0)], 255)]), LINK)
    img.paste((8, 9, 11, 255), (0, 0), mask(24, 18, [([shape(1)], 255)]))
    img.putalpha(mask(24, 18, [([shape(0)], 255)]))
    return img


# ------------------------------------------------------------------------------------------------ the feed and the refusal
def bitten(x0, x1, run0, seed):
    """A GLA edge's points, one every 12 pixels strictly between x0 and x1, each bitten in by up to 1.2: the same
    bites every RUN_W from run0 on, so a run's copies meet."""
    bites = np.random.default_rng(seed).uniform(0, 1.2, RUN_W // 12)
    return [(x, bites[(x - run0) // 12 % len(bites)]) for x in range(x0 + 1 + (run0 - x0 - 1) % 12, x1, 12)]


def feed(side):
    """A plate hard on the screen's left edge, its end toward the field each side's own: L, one Run, End."""
    look = H.BAR_LOOKS[side]
    build = look["build"]
    end = FEED_L + 2 * RUN_W                    # where End begins; two runs, so the pieces come from between whole ones
    w, h = end + FEED_TAIL, FEED_H
    b = H.ObsBox(0, -PAD, w + FEED_POINT + PAD, h + 2 * PAD)
    if build == "machined":                     # the radar ledge's arrow point
        poly = [(0, 0), (w, 0), (w + 16, h / 2), (w, h), (0, h)]
    elif build == "terraced":                   # the ledge's stepped end
        half = [(w, 0), (w, 5), (w + 7, 5), (w + 7, 11), (w + 14, 11)]
        poly = [(0, 0)] + half + [(x, h - y) for x, y in reversed(half)] + [(0, h)]
    else:                                       # torn off, no two sides alike
        poly = [(0, 1)] + bitten(0, w - 4, FEED_L, 11) + [(w + 12, 2), (w + 5, 13), (w + 15, h - 5), (w - 6, h)]
        poly += [(x, h - y) for x, y in reversed(bitten(0, w - 10, FEED_L, 12))] + [(0, h - 1)]
    b.tiers(poly, 3.4, 6, 2.2, 1.2, 1.8)
    c = ("notch", 3) if build == "terraced" else ("cut", 4)
    b.well(H.plate(0, 5, w - 2, h - 5, tr=c, br=c), 4, 1.4)
    img = lit(b.p, look, run=(FEED_L, end))
    y0, y1 = PAD - MARGIN, PAD + h + MARGIN
    assert_wraps(img, FEED_L, y0, y1, side)
    return {"FeedL": cut(img, 0, y0, FEED_L, y1), "FeedRun": cut(img, FEED_L, y0, FEED_L + RUN_W, y1),
            "FeedEnd": cut(img, end, y0, w + FEED_POINT + MARGIN, y1, "trb")}


def refusal(side):
    """A small plate whose glass has gone red, an end of the side's build either way."""
    look = dict(H.BAR_LOOKS[side], **REFUSAL_GLASS)
    build, h = look["build"], REFUSAL_H
    w = 2 * REFUSAL_IN + 2 * RUN_W              # the body, from 0
    end = w - REFUSAL_IN
    b = H.ObsBox(-REFUSAL_OUT - PAD, -PAD, w + 2 * (REFUSAL_OUT + PAD), h + 2 * PAD)
    if build == "machined":
        poly = [(-12, h / 2), (0, 0), (w, 0), (w + 12, h / 2), (w, h), (0, h)]
    elif build == "terraced":
        poly = H.plate(-6, 0, w + 6, h, *[("notch", 7)] * 4)
    else:
        poly = [(-6, 2)] + bitten(0, w - 6, REFUSAL_IN, 21) + [(w + 4, -1), (w + 8, 20), (w, h)]
        poly += [(x, h - y) for x, y in reversed(bitten(4, w - 4, REFUSAL_IN, 22))] + [(-2, h - 2), (-9, 18)]
    b.tiers(poly, 3.4, 6, 2.4, 1.3, 2)
    b.well(H.shape(build, 4, 6, w - 4, h - 6, 4), 4, 1.6)
    x = lambda v: v - b.ox                                                      # noqa: E731
    img = lit(b.p, look, falloff=True, run=(x(REFUSAL_IN), x(end)))
    y0, y1, out = PAD - MARGIN, PAD + h + MARGIN, REFUSAL_OUT + MARGIN
    assert_wraps(img, x(REFUSAL_IN), y0, y1, side)
    return {"RefusalL": cut(img, x(-out), y0, x(REFUSAL_IN), y1, "ltb"),
            "RefusalRun": cut(img, x(REFUSAL_IN), y0, x(REFUSAL_IN + RUN_W), y1),
            "RefusalR": cut(img, x(end), y0, x(w + out), y1, "trb")}


def assert_wraps(img, x0, y0, y1, side):
    """The canvas's two runs are one picture, so a copy meets the next, L and the end piece as it was painted."""
    a, b = (np.asarray(img.crop((x * K, y0 * K, (x + RUN_W) * K, y1 * K))).astype(int) for x in (x0, x0 + RUN_W))
    assert np.abs(a - b).max() <= 3, "%s: a run's two copies differ by %d" % (side, np.abs(a - b).max())


# ------------------------------------------------------------------------------------------------ the shared pieces
def shared():
    """White, for the code to tint: the soft end of a shut line's band, the promotion's star, the clock with its dark
    rim, and the arrow from one player to another."""
    fade = np.zeros((22 * K, 60 * K), np.uint8)
    fade[:] = 255 * (1 - (np.arange(60 * K) + 0.5) / (60 * K)) + 0.5
    big = 32                                    # the clock face and its two hands, as the card's build time has them
    clock = Image.new("L", (16 * big, 16 * big), 0)
    d = ImageDraw.Draw(clock)
    d.ellipse((big, big, 15 * big, 15 * big), outline=255, width=round(2.2 * big))
    d.line([(8 * big, 3.8 * big), (8 * big, 8 * big), (11.6 * big, 8 * big)], fill=255, width=2 * big, joint="curve")
    face = np.asarray(clock) > 127
    rim = ndimage.distance_transform_edt(~face) <= 1.2 * big
    down = lambda m: m.reshape(16 * K, big // K, 16 * K, big // K).mean(axis=(1, 3))[..., None]             # noqa: E731
    al, white = down(rim.astype(np.float32)), down(face.astype(np.float32))
    ink = np.array((12, 14, 20)) / 255
    rgb = ink + (1 - ink) * white / np.maximum(al, 1e-6)
    return {"ReforgedChatFade": flat(Image.fromarray(fade)),
            "ReforgedChatStar": flat(mask(18, 18, [([H.star(9, 9.4, 8)], 255)])),
            "ReforgedChatClock": Image.fromarray((np.clip(np.dstack([rgb, al]), 0, 1) * 255 + 0.5).astype(np.uint8)),
            "ReforgedChatArrow": flat(mask(10, 12, [([[(1.5, 1), (8.5, 6), (1.5, 11)]], 255)]))}


def face_box(name):
    """A face's crop on its texture: the prototype's shares, FACE's shape."""
    _, _, (x0, y0, x1, y1), (cx, cy), wide = FACES[name]
    half = wide * (x1 - x0) / 2
    tall = half * FACE[1] / FACE[0]
    return (round(x0 + cx * (x1 - x0) - half), round(y0 + cy * (y1 - y0) - tall), round(x0 + cx * (x1 - x0) + half),
            round(y0 + cy * (y1 - y0) + tall))


# ------------------------------------------------------------------------------------------------ the sheets
def pieces(side):
    made = {"ChatBox": chat_box(side)}
    build = H.BAR_LOOKS[side]["build"]
    for state in ("", "H", "P", "Lit"):
        made["ChatKey" + state] = key(side, 136, 40, state)
    for state in ("", "H", "P"):
        made["ChatClear" + state] = key(side, 138, 40, state)
    for kind in ("Up", "Down", "Newest"):
        for state in ("", "H", "P", "D") + (("Lit",) if kind == "Newest" else ()):
            made["Chat" + kind + state] = key(side, 40, 50, state, scroll_glyph(build, kind))
    if side == "Observer":
        made["ChatWatchersKey"] = key(side, KEYS["Allies"][2] - KEYS["Everyone"][0], 40, "Lit")
    made["ChatBadge"] = badge(side)
    made.update(feed(side))
    made.update(refusal(side))
    return {side + "Pro" + name: img for name, img in made.items()}


def pack(made, size):
    """Rows of pieces as they come, each box on DXT5's four texel blocks and four texels from the next."""
    sheet, boxes = Image.new("RGBA", size, (0, 0, 0, 0)), {}
    x, y, row = 4, 4, 0
    for name, img in made.items():
        if x + img.width + 4 > size[0]:
            x, y, row = 4, y + row + 4, 0
        boxes[name] = (x, y, x + img.width, y + img.height)
        assert boxes[name][3] + 4 <= size[1], "%s overflows its sheet" % name
        H.put(sheet, img, boxes[name])
        x, row = x + -(-img.width // 4) * 4 + 4, max(row, -(-img.height // 4) * 4)
    return sheet, boxes


def ini_text(note, images):
    return note + "".join("\nMappedImage %s\n  Texture = %s\n  TextureWidth = %d\n  TextureHeight = %d\n"
                          "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n  Status = NONE\nEnd\n" % ((name, texture) + size + box)
                          for name, (texture, size, box) in images.items())


def check(side, made, boxes, img):
    """What the code relies on: the box is clear at its picture's border and solid where a well or a key stands; a
    plate's shadow is gone at its top and foot and at its ends, its glass solid; no two boxes meet."""
    alpha = lambda name: np.asarray(made[side + "Pro" + name])[..., 3]              # noqa: E731
    box = alpha("ChatBox")
    assert box.shape == ((BOX[3] - BOX[1] + 2 * MARGIN) * K, (BOX[2] - BOX[0] + 2 * MARGIN) * K)
    assert max(box[[0, -1]].max(), box[:, [0, -1]].max()) == 0, "%s: the box touches its picture's border" % side
    for name, (x0, y0, x1, y1) in list(WELLS.items()) + list(KEYS.items()):
        assert (box[(MARGIN + y0) * K:(MARGIN + y1) * K, (MARGIN + x0) * K:(MARGIN + x1) * K] == 255).all(), "%s: %s has no plate" % (side, name)
    for plate, high in (("Feed", FEED_H), ("Refusal", REFUSAL_H)):
        for part in ("L", "Run", "End" if plate == "Feed" else "R"):
            a = alpha(plate + part)
            assert a.shape[0] == (high + 2 * MARGIN) * K and a[[0, -1]].max() == 0, "%s%s: its shadow is cut" % (plate, part)
            assert a[a.shape[0] // 2].max() == 255
        assert alpha(plate + ("End" if plate == "Feed" else "R"))[:, -1].max() == 0
    assert alpha("RefusalL")[:, 0].max() == 0
    taken = np.zeros((SHEET[1], SHEET[0]), bool)
    for name, (x0, y0, x1, y1) in boxes.items():
        assert not taken[y0 - 1:y1 + 1, x0 - 1:x1 + 1].any(), "%s stands on another piece" % name
        taken[y0:y1, x0:x1] = True
        assert np.array_equal(np.asarray(img)[y0:y1, x0:x1], np.asarray(made[name])), "%s is not in its box" % name


def check_faces():
    """Every crop inside its picture and FACE's shape; against the game's archive where there is one."""
    for name, (_, _, (x0, y0, x1, y1), _, _) in FACES.items():
        a, b, c, d = face_box(name)
        assert x0 <= a < c <= x1 and y0 <= b < d <= y1, "%s's face leaves its picture" % name
        assert abs((c - a) / (d - b) - FACE[0] / FACE[1]) < 0.09, "%s's face is not %dx%d's shape" % ((name,) + FACE)
    archive = os.path.join(RUN, "INIZH.big")
    if not os.path.exists(archive):
        return
    import bigfile
    text = ""
    with open(archive, "rb") as f:
        for path, offset, size in list(bigfile._read_index(f)):
            if "mappedimages" in path.lower():
                f.seek(offset)
                text += f.read(size).decode("latin-1")
    own = os.path.join(DATA, MAPPED, "ReforgedFactionPortraits.ini")
    text += open(own, encoding="latin-1").read()
    for name, (texture, size, box, _, _) in FACES.items():
        want = (texture,) + tuple(str(v) for v in size + box)
        got = re.search(r"MappedImage\s+%s\s+Texture\s*=\s*(\S+)\s+TextureWidth\s*=\s*(\d+)\s+TextureHeight\s*=\s*(\d+)\s+"
                        r"Coords\s*=\s*Left:(\d+) Top:(\d+) Right:(\d+) Bottom:(\d+)\s+Status\s*=\s*NONE" % name, text)
        assert got and got.groups() == want, "%s is mapped %s, the table has %s" % (name, got and got.groups(), want)


def ship(name, note, images, img=None, dds=True):
    """The texture and its mapped images into Data and Run, read back and compared."""
    files = []
    if img is not None:
        files.append((TEXTURES, name + (".dds" if dds else ".tga")))
        path = os.path.join(DATA, *files[0])
        H.save_dxt5(img, path) if dds else img.save(path)
        a, b = (np.asarray(Image.open(path).convert("RGBA") if i else img).astype(int) for i in (0, 1))
        seen = np.maximum(a[..., 3:], b[..., 3:]) / 255
        lost = (np.abs(a - b)[..., :3] * seen).sum() / (3 * seen.sum())     # a channel's, over what is painted
        assert lost < 3.5, "%s lost its colours, %.2f of 255" % (path, lost)
    files.append((MAPPED, name + ".ini"))
    with open(os.path.join(DATA, *files[-1]), "w", encoding="ascii", newline="\r\n") as f:
        f.write(ini_text(note, images))
    assert H.read_mapped(None, name=name) == {n: box for n, (_, _, box) in images.items()}, "%s.ini is not the layout" % name
    for where, leaf in files:
        src, dst = os.path.join(DATA, where, leaf), os.path.join(RUN, "Data" if where == MAPPED else "", where, leaf)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)
        assert filecmp.cmp(src, dst, shallow=False), "%s differs from its copy" % leaf
        print(os.path.normpath(src))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--png", help="a folder for the sheets as PNG too")
    ap.add_argument("--side", choices=SIDES, help="this side's sheet alone; a side takes most of a minute")
    args = ap.parse_args()
    check_faces()
    sheets = {"ReforgedMatchChat": pack(shared(), SHARED) + (False, """\
; The match chat's and the event feed's small pictures (Tools/hud_match_chat.py), white for the code to tint, two
; texels a pixel at 1080.
""")}
    for side in (args.side,) if args.side else SIDES:
        made = pieces(side)
        img, boxes = pack(made, SHEET)
        check(side, made, boxes, img)
        sheets["ReforgedHud%sMatchChat" % side] = (img, boxes, True, """\
; The match chat's box and keys, the event feed's plate and the refusal bar in %s's build (Tools/hud_match_chat.py),
; two texels a pixel at 1080.  A box or a plate has %d pixels round it for its shadow.
""" % (side, MARGIN))
    for name, (img, boxes, dds, note) in sheets.items():
        if args.png:
            img.save(os.path.join(args.png, name + ".png"))
        ship(name, note, {n: (name + ".tga", img.size, box) for n, box in boxes.items()}, img, dds)
    ship("ReforgedFaces", """\
; A player's face in a line of chat or of the feed (Tools/hud_match_chat.py): ReforgedFace_ and the name of the picture
; UIStyle::factionPortrait answers for his army, cropped to %d by %d's shape from the same texture.
""" % FACE, {"ReforgedFace_" + name: FACES[name][:2] + (face_box(name),) for name in FACES})


if __name__ == "__main__":
    main()
