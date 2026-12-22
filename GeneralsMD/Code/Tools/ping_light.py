"""An ally's ping, drawn from nothing: the light on the ground and in the air, and the eight kinds' icons.
The owner's pick of 2026-12-22; it replaced the ground ring of signal_marks.py and the steel badge pins.
The wheel's steel is Tools/hud_command_bar.py's (--ping-wheel).

    ReforgedPingPool.tga, ReforgedPingRing.tga, ReforgedPingCircle.tga
                                ground decals: the pool of light at the foot, the ring that runs out once (its
                                line at 0.93 of the square's half) and scout's circle (0.94)
    ReforgedPingLight.tga       ReforgedPingShaft, Rays and Flare, uncompressed: DXT5 steps and tints a dim grey
    ReforgedPingIcons.dds       a row a set: ReforgedPingIcon<Kind> in colour, ReforgedPingEdge<Kind> the line
                                round it in white on the same box, ReforgedPingWheel<Kind> for every side's wheel,
                                ReforgedPingRadar<Kind> white for the sender's colour, ReforgedPingSmall<Kind>
                                for a chat line

    python Tools/ping_light.py [out]        # writes them into Data/Art/Textures

The light is grey with the same grey as its alpha, so one picture is added (ONE, ONE) or laid as an alpha body.
MappedImages/HandCreated/ReforgedPingLight.ini and ReforgedPingIcons.ini map boxes(); main() holds them to it.

One unit of an icon's 64 box is one pixel at 1080 when the icon is drawn 64 across.  Icons are drawn 8 times
over their texture and box filtered."""
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from hud_command_bar import put, save_dxt5  # noqa: E402

KINDS = ("Attention", "Attack", "Help", "Defend", "Scout", "Enemy", "Danger", "OnMyWay")   # clockwise from twelve
INK = (12, 14, 20)
BOX = 84                                        # an icon's square, its 64 box centred in it: room for the edge's glow
BIG = 8

# texels, two to a pixel at 1080, so one to a pixel at 4K
ICON, WHEEL, RADAR, SMALL = 158, 118, 48, 40    # squares: 79, 59, 24 and 20 pixels at 1080
LIGHT_SHEET, ICON_SHEET = (512, 256), (2048, 512)


def boxes():
    """Sheet -> {MappedImage: its box}.  The icons' boxes start on DXT5's four texel blocks and share none."""
    light = {"Shaft": (2, 2, 66, 254), "Rays": (70, 2, 198, 254), "Flare": (202, 2, 330, 130)}
    icons = {}
    for name, size, pitch, x0, y in (("Icon", ICON, 164, 4, 4), ("Edge", ICON, 164, 4, 168), ("Wheel", WHEEL, 124, 4, 332),
                                     ("Radar", RADAR, 52, 4, 456), ("Small", SMALL, 44, 424, 456)):
        for j, kind in enumerate(KINDS):
            icons[name + kind] = (x0 + pitch * j, y, x0 + pitch * j + size, y + size)
    return {sheet: {"ReforgedPing" + n: b for n, b in m.items()} for sheet, m in
            (("ReforgedPingLight", light), ("ReforgedPingIcons", icons))}


def arc(cx, cy, r, a0, a1, n=24):
    """Degrees clockwise from twelve o'clock."""
    return [(cx + r * np.sin(a), cy - r * np.cos(a)) for a in np.radians(np.linspace(a0, a1, n))]


def bez(p0, p1, p2, n=12):
    t = np.linspace(0, 1, n)[:, None]
    p0, p1, p2 = (np.array(p, float) for p in (p0, p1, p2))
    return [tuple(q) for q in (1 - t) ** 2 * p0 + 2 * t * (1 - t) * p1 + t ** 2 * p2]


def turn(poly, deg, cx=32, cy=32):
    a = np.radians(deg)
    c, s = np.cos(a), np.sin(a)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in poly]


def cutbox(x0, y0, x1, y1, c=0.0):
    if c == 0:
        return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    return [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c), (x0, y0 + c)]


def lens(cx, cy, w, up, down_, n=20):
    """An eye's opening: half width w, its lids up and down from the middle line."""
    top = bez((cx - w, cy), (cx, cy - 2 * up), (cx + w, cy), n)
    low = bez((cx + w, cy), (cx, cy + 2 * down_), (cx - w, cy), n)
    return top + low[1:-1]


def barrel(side):
    """A gun leaning to one side, as (tube, collars, dark): the tube thickens toward a solid breech, a collar at the
    muzzle with its open bore, a sleeve in the middle; dark are the bore and two bands."""
    X = 32
    lean = lambda qs: [turn(q, side * 42, 32, 35) for q in qs]  # noqa: E731
    bore = [(X + 5.0 * np.sin(a), -4.4 - 2.5 * np.cos(a)) for a in np.linspace(0, 2 * np.pi, 28)]
    mouth = [(X + 7.6 * np.sin(a), -4.4 - 4.6 * np.cos(a)) for a in np.linspace(-np.pi / 2, np.pi / 2, 18)]
    return (lean([[(X - 4.6, 0), (X + 4.6, 0), (X + 6.4, 54), (X - 6.4, 54)]]),
            lean([mouth + [(X + 7.6, 5), (X - 7.6, 5)], cutbox(X - 8.6, 51, X + 8.6, 65, 3)]),
            lean([bore, cutbox(X - 6, 14, X + 6, 16.2), cutbox(X - 6.4, 19, X + 6.4, 21.2)]))


# ------------------------------------------------------------------------------------------------ the icons
# A layer is (polygons, what): a colour raises them as enamelled metal with a lit edge, "ink" sinks them dark,
# ("lit", colour) lays them flat and bright in the dark, "gap" cuts them out of what lies under with a keyline.
WHITE, BRASS, OLIVE, STEEL = (238, 241, 246), (244, 184, 44), (182, 214, 66), (178, 192, 210)
GREEN, RED, ORANGE, SKY = (74, 206, 84), (206, 34, 28), (255, 126, 22), (132, 184, 246)


def icon_layers(kind, small=False):
    if kind == "Attention":                     # the plain "!", heavy, cut like the bar's plates
        bar = [(23, 1), (41, 1), (44, 4), (39.5, 39), (37.5, 41), (26.5, 41), (24.5, 39), (20, 4)]
        return [([bar], WHITE), ([cutbox(23.5, 47, 40.5, 63, 4)], WHITE)]
    if kind == "Attack":                        # two guns crossed; their bores and bands are mud in a chat line
        back, front = barrel(-1), barrel(1)
        guns = [(back[0], BRASS), (back[1], BRASS), (back[2], "ink"), (front[0] + front[1], "gap"),
                (front[0], BRASS), (front[1], BRASS), (front[2], "ink")]
        return [layer for layer in guns if not (small and layer[1] == "ink")]
    if kind == "Help":                          # an open palm out of a cuff, a plus over it
        hand = [(17, 41)] + bez((17, 41), (24, 36), (31, 38), 8)[1:] + bez((31, 38), (39, 39), (40, 43), 6)[1:] \
            + bez((40, 43), (39, 46.5), (33, 46.5), 6)[1:] + [(42, 47)] + bez((42, 47), (49, 44), (57, 37.5), 8)[1:] \
            + bez((57, 37.5), (62, 35.5), (62.5, 40), 6)[1:] + bez((62.5, 40), (55, 52), (45, 57.5), 10)[1:] + [(38, 60), (17, 60)]
        plus = [(29.5, 0), (40.5, 0), (40.5, 9.5), (50, 9.5), (50, 20.5), (40.5, 20.5), (40.5, 30), (29.5, 30), (29.5, 20.5),
                (20, 20.5), (20, 9.5), (29.5, 9.5)]
        return [([hand], OLIVE), ([cutbox(2, 38, 14, 63, 2)], OLIVE), ([plus], OLIVE)]
    if kind == "Defend":                        # a plate shield: a raised rim, a ridge down a second plate
        def shield(d):
            half = [(32, 7 + d * 1.05), (57 - d, 2 + d * 1.35)] + bez((57 - d, 2 + d * 1.35), (59 - d, 42 - d * 0.2), (32, 63 - d * 1.35), 18)[1:]
            return half + [(64 - x, y) for x, y in reversed(half[1:-1])]
        left = [p for p in shield(8.0) if p[0] <= 32.01]
        return [([shield(0)], STEEL), ([shield(6.4)], "ink"), ([left], (222, 231, 243)),
                ([[(64 - x, y) for x, y in left]], (120, 136, 158))]
    diamond = [(32, -1), (65, 32), (32, 65), (-1, 32)]
    if kind == "Scout":                         # look: a wide open eye on a bright plate
        return [([diamond], GREEN), ([lens(32, 33, 22.5, 12.5, 11.5)], "ink"),
                ([arc(32, 32.5, 8.6, 0, 360, 40)], ("lit", (196, 255, 180))), ([arc(32, 32.5, 3.8, 0, 360, 28)], "ink")]
    if kind == "Enemy":                         # seen: scout's eye scowling, its lid a hard V with the brow over it
        eye = [(8, 25), (32, 30), (56, 25)] + bez((56, 25), (51, 48), (32, 49.5), 14)[1:] + bez((32, 49.5), (13, 48), (8, 25), 14)[1:-1]
        iris = [q for q in arc(32, 36.5, 8.2, 0, 360, 48) if q[1] >= 30 - abs(q[0] - 32) * 0.21 + 2.0]
        brow = [(13.5, 13.2), (32, 18.6), (50.5, 13.2), (55, 18), (32, 24.6), (9, 18)]
        return [([diamond], RED), ([eye], "ink"), ([brow], "ink"), ([iris], ("lit", (255, 170, 140))), ([arc(32, 36.5, 3.6, 0, 360, 28)], "ink")]
    if kind == "Danger":                        # the road sign's triangle, its corners cut
        tri = [(28, 1), (36, 1), (65, 53), (61.5, 59.5), (2.5, 59.5), (-1, 53)]
        return [([tri], ORANGE), ([[(29, 17), (35, 17), (37.8, 20), (35.6, 39), (28.4, 39), (26.2, 20)]], "ink"),
                ([cutbox(27.6, 42.5, 36.4, 51, 2.2)], "ink")]
    drop = arc(32, 22, 21.5, -118, 118, 40)     # on my way: a map pin, its point on the spot
    return [([drop + [(32, 65)]], SKY), ([arc(32, 22, 9, 0, 360, 40)], "ink")]


def raster(polys, size, u, ox, oy):
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)
    for q in polys:
        d.polygon([((x * u + ox), (y * u + oy)) for x, y in q], fill=255)
    return np.asarray(m) > 127


def down(rgb, al, k=BIG):
    """Premultiplied box filter."""
    h, w = al.shape[0] // k, al.shape[1] // k
    a = al.reshape(h, k, w, k).mean(axis=(1, 3))
    c = (rgb * al[..., None]).reshape(h, k, w, k, 3).mean(axis=(1, 3)) / np.maximum(a, 1e-6)[..., None]
    return np.dstack([np.clip(c, 0, 1), np.clip(a, 0, 1)])


def draw_icon(kind, px, texels=2.0, key=2.6, edge=2.2, big=BIG, small=False):
    """An icon with its 64 box px pixels across at 1080, texels a pixel: (art RGBA, edge alpha), float 0..1.

    The art is its own colours with a dark keyline; the edge is a line round the keyline in white, which the code
    tints with the sender's colour, and a soft glow past it."""
    k = px / 64.0
    size = int(round(BOX * k * texels / 2)) * 2
    S = size * big
    u = k * texels * big                        # raster pixels a unit
    p = texels * big                            # raster pixels a pixel at 1080
    o = (S - 64 * u) / 2
    rgb = np.zeros((S, S, 3), np.float32)
    al = np.zeros((S, S), bool)
    bevel = max(1.2, 2.6 * k) * p
    for polys, what in icon_layers(kind, small):
        m = raster(polys, S, u, o, o)
        if what == "gap":                       # the front gun's keyline over the back one
            m = ndimage.distance_transform_edt(~m) <= (0.9 if small else 2.0 * max(k, 0.75)) * p
            rgb[m & al] = np.array(INK) / 255
            continue
        if what == "ink":
            d = ndimage.distance_transform_edt(m)
            yy = np.linspace(0, 1, S)[:, None]
            v = np.broadcast_to(np.array(INK, np.float32) / 255, (S, S, 3)) * (0.75 + 0.9 * yy[..., None])
            rgb[m] = v[m]
            rim = m & (d < 0.9 * p)             # the sunk floor catches light on its far lip
            gy, gx = np.gradient(ndimage.gaussian_filter(m.astype(np.float32), 0.5 * p))
            lit = np.clip((gx + gy) * -1.6 * p, 0, 1)   # the lip away from the light
            rgb[rim] = (rgb + lit[..., None] * 0.35)[rim]
            continue
        flat = isinstance(what[0], str)
        col = np.array(what[1] if flat else what, np.float32) / 255
        ys = np.nonzero(m.any(axis=1))[0]
        t = np.clip((np.arange(S) - ys[0]) / max(ys[-1] - ys[0], 1), 0, 1)[:, None]
        if flat:
            v = np.broadcast_to(col, (S, S, 3)) * (1.05 - 0.2 * t)[..., None]
            rgb[m] = np.clip(v, 0, 1)[m]
            al |= m
            continue
        d = ndimage.distance_transform_edt(m)
        h = ndimage.gaussian_filter(np.minimum(d, bevel), 0.35 * p * max(k, 0.6))
        gy, gx = np.gradient(h)
        lam = gx * 0.55 + gy * 0.83             # the HUD's light, from the top left
        face = (1.06 - 0.24 * t) * np.ones((S, S))
        v = col * face[..., None]
        v = v + np.clip(lam, 0, 1)[..., None] * (1.0 - v) * 0.75
        v = v * (1 - 0.62 * np.clip(-lam, 0, 1))[..., None]
        glint = (d > bevel) & (d < bevel + 0.8 * p) & (ndimage.gaussian_filter(lam, 0.6 * p) > 0.10)
        v = v + (glint * 0.22)[..., None] * (1 - v)
        rgb[m] = np.clip(v, 0, 1)[m]
        al |= m
    dist = ndimage.distance_transform_edt(~al)
    keyed = dist <= key * p
    rgb = np.where(al[..., None], rgb, np.array(INK, np.float32) / 255)
    art = down(rgb, np.where(keyed, 1.0, 0.0).astype(np.float32), big)
    out = np.clip((dist - (key - 0.4) * p) / p, 0, None)     # pixels past the keyline
    line = np.clip(edge - out, 0, 1) * (dist > (key - 0.4) * p)
    glow = 0.55 * np.exp(-(np.maximum(out - edge, 0) / 2.2) ** 2) * (dist > (key - 0.4) * p)
    e = np.maximum(line, glow).astype(np.float32)
    e = e.reshape(size, big, size, big).mean(axis=(1, 3))
    e[[0, -1], :] = 0                           # clear at the texture's border
    e[:, [0, -1]] = 0
    return art, e


def fitted(art, n):
    """An icon on an n square, centred: a border cut off is clear, one added too."""
    c = (n - art.shape[0]) // 2
    if c >= 0:
        return np.pad(art, ((c, c), (c, c), (0, 0)))
    assert art[..., 3].sum() == art[-c:c, -c:c, 3].sum(), "an icon does not fit its box"
    return art[-c:c, -c:c]


# ------------------------------------------------------------------------------------------------ the radar's marks
def radar_layers(kind):
    """Each mark drawn for 18 pixels: (white polygons, dark polygons, white polygons on those) in an 18 box."""
    if kind == "Attention":
        return [[(5.6, 0.4), (12.4, 0.4), (11.2, 11), (6.8, 11)], cutbox(6.6, 12.8, 11.4, 17.4)], [], []
    if kind == "Attack":
        def gun(s):
            return [turn(q, s * 42, 9, 10) for q in ([(7.6, -1), (10.4, -1), (12.0, 20), (6.0, 20)], cutbox(6.5, -2.2, 11.5, 1.4))]
        return gun(-1) + gun(1), [], []
    if kind == "Help":                          # the hand is gone at this size but for its palm: a plus over a cupped line
        return [cutbox(7.2, 0.4, 10.8, 11), cutbox(3.7, 3.9, 14.3, 7.5),
                [(0.6, 11.6), (4, 14), (14, 14), (17.4, 11.6), (17.4, 14.6), (13.4, 17.8), (4.6, 17.8), (0.6, 14.6)]], [], []
    if kind == "Defend":
        return [[(1.6, 1.2), (9, 2.8), (16.4, 1.2), (16.4, 9), (13.6, 14), (9, 17.6), (4.4, 14), (1.6, 9)]], \
            [[(9, 5.4), (13.8, 4.4), (13.8, 8.6), (11.8, 12.2), (9, 14.4)]], []
    if kind == "Scout":                         # an open eye, no plate
        return [lens(9, 9, 9.6, 6.0, 6.0)], [lens(9, 9, 6.8, 3.7, 3.7)], [arc(9, 9, 2.5, 0, 360, 20)]
    if kind == "Enemy":                         # the plate with the browed eye cut out of it
        return [[(9, -0.6), (18.6, 9), (9, 18.6), (-0.6, 9)]], \
            [[(2.6, 6.2), (9, 8.4), (15.4, 6.2), (14.4, 10.4), (11.6, 13), (9, 13.6), (6.4, 13), (3.6, 10.4)]], [arc(9, 10.6, 1.9, 0, 360, 16)]
    if kind == "Danger":
        return [[(9, 0.2), (18, 16.8), (0, 16.8)]], [cutbox(7.8, 6.2, 10.2, 11.4), cutbox(7.8, 12.8, 10.2, 15)], []
    drop = arc(9, 6.6, 6.4, -120, 120, 24)
    return [drop + [(9, 18.4)]], [arc(9, 6.6, 2.5, 0, 360, 20)], []


def draw_radar(kind, texels=2, big=16, key=1.25):
    """A 24 pixel square at 1080, texels a pixel: white with a dark keyline, for the sender's colour to multiply."""
    size = 24 * texels
    S, u = size * big, texels * big
    white, dark, over = (raster(q, S, u, 3 * u, 3 * u) for q in radar_layers(kind))
    lit = (white & ~dark) | over
    solid = white | over
    keyed = ndimage.distance_transform_edt(~solid) <= key * u
    v = np.where(lit, 1.0, 0.04).astype(np.float32)
    return down(np.repeat(v[..., None], 3, axis=2), np.where(solid, 1.0, np.where(keyed, 0.9, 0.0)).astype(np.float32), big)


# ------------------------------------------------------------------------------------------------ the light
def light_textures(rows=252):
    """The light, grey on black, 0..1.  u runs across; the shaft's and the rays' v runs from the top (row 0) to the
    foot in `rows`.  The code tints and scales them; nothing here has a colour."""
    out = {}
    # the shaft's hot core, a pixel or two of white in a tight halo, 64 across for 46 pixels at the foot
    x = (np.arange(64) + 0.5) / 32 - 1
    v = ((np.arange(rows) + 0.5) / rows)[:, None]   # 0 top, 1 foot
    core = np.exp(-(x / 0.13) ** 2) + 0.34 * np.exp(-(x / 0.40) ** 2)
    core *= np.clip((1 - np.abs(x)) / 0.12, 0, 1)
    fall = 0.13 + 0.87 * v ** 2.4                   # dimmer as it climbs, never gone: it leaves the frame lit
    out["Shaft"] = np.clip(core * fall, 0, 1) * np.clip((1 - v) / 0.02, 0, 1)
    # the curtain: uneven rays standing round the core, starting off the ground, 128 across for 54 pixels
    x = (np.arange(128) + 0.5) / 64 - 1
    rng = np.random.default_rng(12)
    rays = np.zeros((rows, 128))
    for c, w, a, foot in ((-0.62, 0.030, 0.75, 0.80), (-0.44, 0.075, 0.50, 0.90), (-0.27, 0.022, 0.85, 0.84), (0.21, 0.050, 0.55, 0.93),
                          (0.36, 0.020, 0.90, 0.78), (0.52, 0.090, 0.42, 0.87), (0.70, 0.024, 0.70, 0.74)):
        ends = np.clip((foot - v) / 0.16, 0, 1)
        rays += a * np.exp(-((x - c) / w) ** 2) * ends * (0.55 + 0.45 * rng.random())
    rays += 0.16 * np.exp(-(x / 0.55) ** 2) * np.clip((0.96 - v) / 0.3, 0, 1)
    out["Rays"] = np.clip(rays * (0.09 + 0.91 * v ** 2.2), 0, 1) * np.clip((1 - np.abs(x)) / 0.1, 0, 1) * np.clip((1 - v) / 0.02, 0, 1)
    # the flare: a small hot point with a flat streak through it, faces the camera
    yy, xx = np.mgrid[0:128, 0:128] + 0.5
    dx, dy = xx / 64 - 1, yy / 64 - 1
    r = np.hypot(dx, dy)
    flare = 1.0 * np.exp(-(r / 0.16) ** 2) + 0.42 * np.exp(-(r / 0.38) ** 2)
    flare += 0.55 * np.exp(-(dy / 0.035) ** 2) * np.exp(-(dx / 0.42) ** 2)
    out["Flare"] = np.clip(flare, 0, 1) * np.clip((1 - r) / 0.15, 0, 1)
    # the pool of light the flare throws on the ground, and the ring that runs out over it
    out["Pool"] = np.clip(1 - r, 0, 1) ** 1.8
    yy, xx = np.mgrid[0:256, 0:256] + 0.5
    r = np.hypot(xx / 128 - 1, yy / 128 - 1)
    q = (0.93 - r) / 0.93                           # share of the radius behind the front
    out["Ring"] = np.clip((0.96 - r) / 0.03, 0, 1) * np.where(q < 0, 1, np.exp(-(q / 0.030) ** 2) + 0.24 * np.exp(-q / 0.16))
    # scout's circle: a thin even line, alpha blended so it holds on snow
    out["Circle"] = np.clip(1.6 - np.abs(r - 0.94) / 0.010, 0, 1)
    return out


def picture(a):
    return Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))


def paint():
    """Name -> picture: the three decals and the two sheets."""
    grey = light_textures()
    light = {name: picture(np.repeat(a[..., None], 4, axis=2)) for name, a in grey.items()}
    # the circle has no light over it, only the alpha blend, which would multiply its grey in twice
    light["Circle"] = picture(np.dstack([np.ones(grey["Circle"].shape + (3,)), grey["Circle"]]))
    made = {"ReforgedPing" + name: light[name] for name in ("Pool", "Ring", "Circle")}
    pieces = {name: light[name] for name in ("Shaft", "Rays", "Flare")}
    for kind in KINDS:
        art, edge = draw_icon(kind, 60)
        pieces["Icon" + kind] = picture(art)
        pieces["Edge" + kind] = picture(np.dstack([np.ones(edge.shape + (3,)), edge]))
        # 45 pixels, the aimed slice's; the guns are the widest at the rim's end, so they stand 4 smaller
        pieces["Wheel" + kind] = picture(fitted(draw_icon(kind, 45 - 4 * (kind == "Attack"), key=2.0)[0], WHEEL))
        pieces["Radar" + kind] = picture(draw_radar(kind))
        pieces["Small" + kind] = picture(fitted(draw_icon(kind, 16.5, key=0.9, small=True)[0], SMALL))
    for sheet, size in (("ReforgedPingLight", LIGHT_SHEET), ("ReforgedPingIcons", ICON_SHEET)):
        made[sheet] = Image.new("RGBA", size, (0, 0, 0, 0))
        for name, box in boxes()[sheet].items():
            put(made[sheet], pieces[name[len("ReforgedPing"):]], box)
    return made


def check(made):
    """A decal clamps its texture and an icon is cut at its box, so their borders are clear; the light is one grey in
    all four channels, scout's circle white with the grey in its alpha; the INIs map every piece where boxes() puts it, on the sheet's own size."""
    for name in ("ReforgedPingPool", "ReforgedPingRing", "ReforgedPingCircle", "ReforgedPingLight"):
        a = np.asarray(made[name])
        assert name == "ReforgedPingCircle" or (a == a[..., :1]).all(), "%s is not one grey" % name
        if name != "ReforgedPingLight":
            assert max(a[[0, -1], :, 3].max(), a[:, [0, -1], 3].max()) == 0, "%s: border texels not clear" % name
    for sheet, want in boxes().items():
        a = np.asarray(made[sheet])[..., 3]
        for name, (x0, y0, x1, y1) in want.items():
            cut = a[y0:y1, x0:x1]
            # the shaft leaves the frame at its top, and a radar mark's keyline may reach into the last texel
            ends = cut[:, [0, -1]].max() if sheet == "ReforgedPingLight" else max(cut[[0, -1]].max(), cut[:, [0, -1]].max())
            assert cut.max() > 60 and (ends <= 1 or "Radar" in name), "%s is empty or touches its border" % name
        path = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", sheet + ".ini")
        got = re.findall(r"MappedImage (\S+)\s+Texture = (\S+)\s+TextureWidth = (\d+)\s+TextureHeight = (\d+)\s+"
                         r"Coords = Left:(\d+) Top:(\d+) Right:(\d+) Bottom:(\d+)\s+Status = NONE\s+End", open(path).read())
        asked = {(name, sheet + ".tga") + tuple(str(v) for v in made[sheet].size + box) for name, box in want.items()}
        assert len(got) == len(asked) and set(got) == asked, "%s is not the sheet's layout: %s" % (path, sorted(set(got) ^ asked))


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "Data", "Art", "Textures")
    made = paint()
    check(made)
    for name, img in made.items():
        path = os.path.join(out, name + (".dds" if name == "ReforgedPingIcons" else ".tga"))
        save_dxt5(img, path) if path.endswith(".dds") else img.save(path)
        print(path)


if __name__ == "__main__":
    main()
