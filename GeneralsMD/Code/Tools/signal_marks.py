"""The ring an ally signal leaves on the ground under its pin (2026-12-19).  The pin itself, a badge in
the viewer's HUD steel over the spot, is Tools/hud_command_bar.py's (--ping-wheel); this ring replaced
the V3 "Chevrons" ground marks of 2026-11-29, which the owner found too big and too busy.

    ReforgedSignalBase.tga        the ring, white: a ground decal InGameUI tints with the sender's colour
    ReforgedSignalBaseEdge.tga    its light keyline, a dark halo and a faint dark disc inside, untinted;
                                  clear wherever the ring is solid, so either draws first

    python Tools/signal_marks.py [out]      # writes Data/Art/Textures/ReforgedSignalBase*.tga

Drawn four times too big and brought down, which is the antialiasing."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

SS = 4
SHIPPED = 128
KEYLINE = 2.0		# shipped texels of the light line round the ring
HALO = 3.0			# shipped texels of the dark band outside it
LIGHT = 228			# the keyline's grey
HALO_ALPHA = 0.8
DISC_ALPHA = 70 / 255
BORDER = 2			# shipped texels round the edge that must be clear: a decal clamps its texture
RING = 0.78			# the ring's middle, in shares of the square's half
RING_WIDTH = 0.14


def down(rgba):
    """Premultiplied box filter by SS: the edge's colour never bleeds from a clear texel."""
    a = rgba[..., 3:4]
    pre = np.concatenate([rgba[..., :3] * a, a], axis=-1)
    h, w = pre.shape[0] // SS, pre.shape[1] // SS
    pre = pre.reshape(h, SS, w, SS, 4).mean(axis=(1, 3))
    a = pre[..., 3:4]
    rgb = np.where(a > 1e-6, pre[..., :3] / np.maximum(a, 1e-6), 0)
    return Image.fromarray(np.uint8(np.clip(np.concatenate([rgb, a], axis=-1) * 255 + 0.5, 0, 255)), "RGBA")


def ring_pictures():
    size = SHIPPED * SS
    centre, scale = size / 2, size / 2
    outer, inner = (RING + RING_WIDTH / 2) * scale, (RING - RING_WIDTH / 2) * scale
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).ellipse((centre - outer, centre - outer, centre + outer, centre + outer), fill=255)
    ImageDraw.Draw(mask).ellipse((centre - inner, centre - inner, centre + inner, centre + inner), fill=0)
    fill = np.asarray(mask, np.float32) / 255
    ys, xs = np.mgrid[0:size, 0:size]
    wash = (np.hypot(xs + 0.5 - centre, ys + 0.5 - centre) <= RING * scale) * DISC_ALPHA
    solid = fill >= 0.5
    light = (ndimage.distance_transform_edt(~solid) <= KEYLINE * SS) & ~solid
    halo = (ndimage.distance_transform_edt(~solid) <= (KEYLINE + HALO) * SS) & ~solid & ~light
    alpha = np.where(light, 1.0, np.maximum(halo * HALO_ALPHA, wash)) * (1 - fill)
    grey = np.where(light, LIGHT / 255, 0.0)
    ones = np.ones_like(fill)
    return down(np.stack([ones, ones, ones, fill], axis=-1)), down(np.stack([grey, grey, grey, alpha], axis=-1))


def main():
    out_folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Art", "Textures")
    ring, edge = ring_pictures()
    a, b = np.asarray(ring)[..., 3].astype(int), np.asarray(edge)[..., 3].astype(int)
    assert ((a > 250) & (b > 8)).sum() == 0, "the ring and its edge overlap"
    for name, image in (("Base", ring), ("BaseEdge", edge)):
        alpha = np.asarray(image)[..., 3]
        border = np.ones_like(alpha, bool)
        border[BORDER:-BORDER, BORDER:-BORDER] = False
        assert alpha[border].max() == 0, "%s: border texels not clear" % name
        path = os.path.join(out_folder, "ReforgedSignal%s.tga" % name)
        image.save(path)
        print(path)


if __name__ == "__main__":
    main()
