"""The ground marks an ally signal leaves (the owner's V3, "Chevrons", 2026-11-29): crossed swords,
a shield or an eye on a dark disc, and round it what moves: four chevrons driving in for attack,
chevrons standing outward round a segmented wall for defend, camera brackets closing in for look.

Every shape comes as two textures the game lays as two decals over the same spot:
    <name>.tga       white where the sender's colour goes (the decal is tinted), clear elsewhere
    <name>Edge.tga   a light keyline round the shape and a dark halo round that, drawn untinted, so
                     a dark player colour still reads; clear wherever <name> is solid, so the two
                     can be drawn in either order (the decal manager groups by texture)
The moving shapes are drawn at the size InGameUI's SIGNAL_LAYERS calls 1; the code scales the decal
and sets its opacity every frame.  Sizes are in R, the glyph's own radius unit (40 world units: the
owner found 80 far too big, 2026-11-29).

    python Tools/signal_marks.py [out]      # writes Data/Art/Textures/ReforgedSignal*.tga

Drawn four times too big and brought down, which is the antialiasing."""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
from scipy import ndimage

# ---------------------------------------------------------------- the three glyphs, on a 512 canvas
GLYPH = 512
CENTRE = GLYPH // 2
GAP = 13	# the black kept between two swords where they cross


def blank():
    return Image.new("L", (GLYPH, GLYPH), 0)


def disc(mask, radius, fill):
    ImageDraw.Draw(mask).ellipse((CENTRE - radius, CENTRE - radius, CENTRE + radius, CENTRE + radius), fill=fill)


def polygon(mask, points, fill, turn=0.0):
    cosine, sine = math.cos(turn), math.sin(turn)
    placed = [(CENTRE + x * cosine - y * sine, CENTRE + x * sine + y * cosine) for x, y in points]
    ImageDraw.Draw(mask).polygon(placed, fill=fill)


def sword(turn):
    mask = blank()
    polygon(mask, [(-19, -125), (0, -172), (19, -125), (19, 62), (-19, 62)], 255, turn)
    polygon(mask, [(-64, 62), (64, 62), (64, 86), (-64, 86)], 255, turn)
    polygon(mask, [(-12, 86), (12, 86), (12, 136), (-12, 136)], 255, turn)
    cosine, sine = math.cos(turn), math.sin(turn)
    x, y = CENTRE - 152 * sine, CENTRE + 152 * cosine
    ImageDraw.Draw(mask).ellipse((x - 21, y - 21, x + 21, y + 21), fill=255)
    return mask


def swords():
    under, over = sword(math.radians(-45)), sword(math.radians(45))
    return ImageChops.lighter(ImageChops.subtract(under, over.filter(ImageFilter.MaxFilter(GAP))), over)


def shield_outline(scale, lift):
    points = [(-120, -140), (120, -140), (120, 10)]
    points += [(120 * math.cos(step / 20 * math.pi / 2), 10 + 160 * math.sin(step / 20 * math.pi / 2)) for step in range(1, 20)]
    points += [(0, 170)]
    points += [(-x, y) for x, y in reversed(points[2:-1])]
    return [(x * scale, y * scale + lift) for x, y in points]


def shield():
    mask = blank()
    polygon(mask, shield_outline(1.0, 0), 255)
    polygon(mask, shield_outline(0.78, -4), 0)
    polygon(mask, shield_outline(0.6, -8), 255)
    return mask


def lens(mask, half_width, half_height, fill):
    # two circles through the lens's corners, the one below giving its top edge and the one above its bottom
    radius = (half_width ** 2 + half_height ** 2) / (2 * half_height)
    top, bottom = blank(), blank()
    ImageDraw.Draw(top).ellipse((CENTRE - radius, CENTRE - half_height, CENTRE + radius, CENTRE - half_height + 2 * radius), fill=255)
    ImageDraw.Draw(bottom).ellipse((CENTRE - radius, CENTRE + half_height - 2 * radius, CENTRE + radius, CENTRE + half_height), fill=255)
    shape = ImageChops.darker(top, bottom)
    return ImageChops.lighter(mask, shape) if fill else ImageChops.subtract(mask, shape)


def eye():
    mask = lens(blank(), 168, 88, True)
    mask = lens(mask, 138, 62, False)
    disc(mask, 58, 255)
    disc(mask, 24, 0)
    return mask


# ---------------------------------------------------------------- the V3 layers, in R units
SHIPPED = 128	# about a texel a screen pixel at the default camera, the decals having no mips
SS = 4
DRAWN = SHIPPED * SS
GLYPH_SPAN = 1.85	# the 512 glyph canvas spans this many R (the prototype's glyph_mask size)
DISC = 0.78			# the dark disc under the glyph, inside the attack chevrons' closest tip (0.80) so it never darkens a moving layer
DISC_ALPHA = 70
KEYLINE = 3.0 / 70	# the light line round every shape, in R (a texel and a half)
HALO = 3.0 / 70		# the dark band outside it
LIGHT = 228			# the keyline's grey
HALO_ALPHA = 0.8

# name: half extent in R.  InGameUI.cpp's SIGNAL_LAYERS sizes each decal 2 * extent * 40.  Every shape and
# its halo stays a few texels inside: the decal clamps its texture, so a border texel that is not clear is
# smeared out past the square (checked in main).
EXTENT = {"Attack": 1.45, "Defend": 1.45, "Look": 1.45,
          "AttackChevrons": 1.35, "DefendChevrons": 1.8, "LookBrackets": 1.35}
BORDER = 2		# shipped texels round the edge that must be clear


class Canvas:
    def __init__(self, extent):
        self.f = DRAWN / (2 * extent)	# drawn pixels per R
        self.mask = Image.new("L", (DRAWN, DRAWN), 0)
        self.draw = ImageDraw.Draw(self.mask)

    def at(self, x, y):
        return (DRAWN / 2 + x * self.f, DRAWN / 2 + y * self.f)

    def poly(self, points):
        self.draw.polygon([self.at(x, y) for x, y in points], fill=255)

    def glyph(self, icon):
        size = int(GLYPH_SPAN * self.f)
        g = icon.resize((size, size), Image.LANCZOS)
        self.mask.paste(ImageChops.lighter(self.mask.crop(self._box(size)), g), self._box(size)[:2])

    def _box(self, size):
        x0 = int(DRAWN / 2 - size / 2)
        return (x0, x0, x0 + size, x0 + size)

    def arc(self, radius, width, start, end):
        c = DRAWN / 2
        r = radius * self.f
        self.draw.arc((c - r, c - r, c + r, c + r), start, end, fill=255, width=int(width * self.f))

    def chevron(self, dist, angle, size, inward):
        tip = -1 if inward else 1
        points = [(tip * 0.55 * size, 0), (-tip * 0.45 * size, -0.7 * size), (-tip * 0.15 * size, 0), (-tip * 0.45 * size, 0.7 * size)]
        c, s = math.cos(angle), math.sin(angle)
        self.poly([((x + dist) * c - y * s, (x + dist) * s + y * c) for x, y in points])

    def brackets(self, half, arm, width):
        for sx in (-1, 1):
            for sy in (-1, 1):
                x, y = sx * half, sy * half
                # the outer edge of the corner sits at half, the stroke grows inward
                inner = half - width
                self.poly([(x, y), (x - sx * arm, y), (x - sx * arm, sy * inner), (sx * inner, sy * inner),
                           (sx * inner, y - sy * arm), (x, y - sy * arm)])


def shape(name):
    c = Canvas(EXTENT[name])
    if name in ("Attack", "Defend", "Look"):
        c.glyph({"Attack": swords, "Defend": shield, "Look": eye}[name]())
    if name == "Defend":	# the wall: eight segments, static
        for k in range(8):
            c.arc(1.25 + 3 / 70, 6 / 70, k * 45 + 6, k * 45 + 39)
    if name == "AttackChevrons":
        for k in range(4):
            c.chevron(1.0, math.pi / 4 + k * math.pi / 2, 26 / 70, True)
    if name == "DefendChevrons":
        for k in range(4):
            c.chevron(1.45, k * math.pi / 2, 24 / 70, False)
    if name == "LookBrackets":
        c.brackets(1.2, 26 / 70, 6 / 70)
    return c


def down(rgba):
    """Premultiplied box filter by SS: the edge's colour never bleeds from a clear texel."""
    a = rgba[..., 3:4]
    pre = np.concatenate([rgba[..., :3] * a, a], axis=-1)
    h, w = pre.shape[0] // SS, pre.shape[1] // SS
    pre = pre.reshape(h, SS, w, SS, 4).mean(axis=(1, 3))
    a = pre[..., 3:4]
    rgb = np.where(a > 1e-6, pre[..., :3] / np.maximum(a, 1e-6), 0)
    return Image.fromarray(np.uint8(np.clip(np.concatenate([rgb, a], axis=-1) * 255 + 0.5, 0, 255)), "RGBA")


def layers(name):
    c = shape(name)
    fill = np.asarray(c.mask, np.float32) / 255
    outside = ndimage.distance_transform_edt(fill < 0.5) / c.f	# in R, from the shape's edge
    light = (outside <= KEYLINE) & (fill < 0.5)
    halo = (outside <= KEYLINE + HALO) & ~light & (fill < 0.5)
    dark = halo * HALO_ALPHA
    if name in ("Attack", "Defend", "Look"):
        ys, xs = np.mgrid[0:DRAWN, 0:DRAWN]
        r = np.hypot(xs + 0.5 - DRAWN / 2, ys + 0.5 - DRAWN / 2) / c.f
        dark = np.maximum(dark, (r <= DISC) * (DISC_ALPHA / 255))
    alpha = np.where(light, 1.0, dark) * (1 - fill)
    grey = np.where(light, LIGHT / 255, 0.0)
    edge = np.stack([grey, grey, grey, alpha], axis=-1)
    ones = np.ones_like(fill)
    solid = np.stack([ones, ones, ones, fill], axis=-1)
    return down(solid), down(edge)


def main():
    out_folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Art", "Textures")
    for name in EXTENT:
        solid, edge = layers(name)
        # the fill and its edge never overlap where either is solid: either draw order gives the same mark
        a, b = np.asarray(solid)[..., 3].astype(int), np.asarray(edge)[..., 3].astype(int)
        assert ((a > 250) & (b > 8)).sum() == 0, name
        for suffix, image in (("", solid), ("Edge", edge)):
            alpha = np.asarray(image)[..., 3]
            ring = np.ones_like(alpha, bool)
            ring[BORDER:-BORDER, BORDER:-BORDER] = False
            assert alpha[ring].max() == 0, "%s%s: border texels not clear" % (name, suffix)
            path = os.path.join(out_folder, "ReforgedSignal%s%s.tga" % (name, suffix))
            image.save(path)
            print(path)


if __name__ == "__main__":
    main()
