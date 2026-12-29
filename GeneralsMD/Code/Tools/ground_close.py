"""The ground from close up (the Ground Relief option): eight drawn grounds packed into two sheets.

    python Tools/ground_close.py <folder>                # writes the two sheets under Data/Art/Textures
    python Tools/ground_close.py <folder> <out folder>   # elsewhere

<folder> holds three pictures a ground, at least SIZE + FOLD pixels a side: <ground>.png its colour,
<ground>_h.png its height and <ground>_r.png its roughness, all three lined up to the pixel.  They were
drawn by an image model for this project and hold nothing of the game's own art.

ReforgedGroundClose.dds is the colour, half its byte so a grain may be brighter than the tile it lies on,
with every ground's own hue and slow light taken out (its mean is one), and the height in alpha.
ReforgedGroundCloseSurface.dds is the rise along the row in alpha and down the column in green, each 128
plus 127 times the rise over SLOPE_LIMIT, and the roughness in red.  Both are DXT5, one SIZE square a
ground from top to bottom in the order of TerrainClose::Ground, with MIPS levels, each made from its
own square, so no level mixes two grounds.
"""
import struct
import sys
from pathlib import Path

import numpy
from PIL import Image
from scipy.ndimage import gaussian_filter

SIZE = 1024          # TerrainClose::SHEET_SIDE
MIPS = 9             # TerrainClose::SHEET_MIPS, down to one block
FOLD = 160           # pixels of overhang folded over the start so a ground tiles
SLOW = 90            # light and height wider than this many texels are taken out
SLOPE_LIMIT = 2.0    # TERRAIN_CLOSE_SLOPE in terrainclose.h
LEAST_LIGHT = 0.45   # the light a texel facing away keeps, for the brightness the relief costs
SUN = numpy.array((-0.55, 0.45, 0.70)) / numpy.linalg.norm((-0.55, 0.45, 0.70))
# name, world units a repeat (TERRAIN_CLOSE_UNITS and _ASPHALT in terrainclose.h), world units the height
# stands for, how much of the drawn contrast is kept
GROUNDS = (
    ("sand", 36.0, 0.40, 1.00),
    ("dirt", 36.0, 0.40, 1.00),
    ("grass", 36.0, 0.45, 0.85),
    ("rock", 36.0, 0.45, 1.00),
    ("snow", 36.0, 0.35, 1.00),
    ("cracked", 36.0, 0.70, 1.00),
    ("asphalt", 22.0, 0.15, 1.00),
    ("concrete", 36.0, 0.20, 1.00),
)
TEXTURES = Path(__file__).resolve().parent.parent / "Data/Art/Textures"


def blur(picture: numpy.ndarray, radius: float) -> numpy.ndarray:
    """A gaussian over the two picture axes, wrapped."""
    return gaussian_filter(picture, (radius, radius, 0), mode="wrap")


def load_square(path: Path, mode: str) -> numpy.ndarray:
    """A picture's SIZE square, 0 to 1, its overhang folded over its start along a noisy line."""
    side = SIZE + FOLD
    picture = numpy.asarray(Image.open(path).convert(mode), dtype=numpy.float64) / 255.0
    if picture.shape[0] < side or picture.shape[1] < side:
        raise SystemExit(f"{path} is {picture.shape[1]}x{picture.shape[0]}, smaller than {side}x{side}")
    picture = picture[:side, :side].reshape(side, side, -1)
    noise = gaussian_filter(numpy.random.default_rng(1).standard_normal((side, side)), 5)
    noise /= noise.std()
    ramp = numpy.arange(FOLD)[:, None] / FOLD
    for axis in (0, 1):
        picture = numpy.moveaxis(picture, axis, 0)
        grain = numpy.moveaxis(noise, axis, 0)[:FOLD, :picture.shape[1]]
        keep = numpy.clip((ramp - 0.5) * 4.0 + grain * 0.45 + 0.5, 0.0, 1.0)[..., None]
        folded = picture[:SIZE].copy()
        folded[:FOLD] = folded[:FOLD] * keep + picture[SIZE:side] * (1.0 - keep)
        picture = numpy.moveaxis(folded, 0, axis)
    return picture


def pack_ground(folder: Path, name: str, units: float, depth: float, contrast: float) -> tuple[numpy.ndarray, numpy.ndarray]:
    """One ground's two squares, RGBA bytes as floats."""
    colour = load_square(folder / f"{name}.png", "RGB")
    colour = colour / blur(colour, SLOW)
    colour = 1.0 + (colour / colour.mean(axis=(0, 1)) - 1.0) * contrast
    height = load_square(folder / f"{name}_h.png", "L")
    height = height - blur(height, SLOW)
    rough = load_square(folder / f"{name}_r.png", "L")[..., 0]
    raised = blur(height, 0.8)[..., 0] * depth * SIZE / units
    rise_x = (numpy.roll(raised, -1, 1) - numpy.roll(raised, 1, 1)) / 2.0
    rise_y = (numpy.roll(raised, -1, 0) - numpy.roll(raised, 1, 0)) / 2.0
    up = 1.0 / numpy.sqrt(rise_x ** 2 + rise_y ** 2 + 1.0)
    facing = numpy.clip((-rise_x * SUN[0] - rise_y * SUN[1] + SUN[2]) * up, 0.0, 1.0) / SUN[2]
    colour /= (LEAST_LIGHT + (1.0 - LEAST_LIGHT) * facing).mean()    # a rough ground is no darker than its tile
    grain = numpy.concatenate((colour * 127.5, 127.5 + height * 127.5), axis=-1)
    rises = [128.0 + 127.0 * numpy.clip(rise / SLOPE_LIMIT, -1.0, 1.0) for rise in (rise_x, rise_y)]
    surface = numpy.stack((rough * 255.0, rises[1], numpy.zeros_like(rough), rises[0]), axis=-1)
    return numpy.clip(grain, 0.0, 255.0), numpy.clip(surface, 0.0, 255.0)


def halve(square: numpy.ndarray) -> numpy.ndarray:
    return (square[::2, ::2] + square[1::2, ::2] + square[::2, 1::2] + square[1::2, 1::2]) / 4.0


def encode_dxt5(square: numpy.ndarray) -> bytes:
    """DXT5 blocks of an RGBA square: the ends of each block's principal axis, refitted once."""
    side = square.shape[0] // 4
    blocks = square.reshape(side, 4, side, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    texels, alpha = blocks[..., :3], blocks[..., 3]

    middle = texels.mean(axis=1, keepdims=True)
    spread = texels - middle
    axis = numpy.linalg.eigh(numpy.einsum("bti,btj->bij", spread, spread))[1][..., -1]
    along = numpy.einsum("bti,bi->bt", spread, axis)
    ends = numpy.stack([middle[:, 0] + axis * along.max(axis=1)[:, None],
                        middle[:, 0] + axis * along.min(axis=1)[:, None]], axis=1)
    shares = numpy.array((1.0, 0.0, 2.0 / 3.0, 1.0 / 3.0))
    for refit in (True, False):
        words = pack_565(ends)
        swapped = words[:, 0] < words[:, 1]
        words[swapped] = words[swapped][:, ::-1]
        decoded = unpack_565(words)
        palette = decoded[:, :1] * shares[None, :, None] + decoded[:, 1:] * (1.0 - shares)[None, :, None]
        picks = ((texels[:, :, None] - palette[:, None]) ** 2).sum(-1).argmin(-1)
        if refit:
            weight = shares[picks]
            ends = refit_ends(texels, weight, decoded)
    picks[words[:, 0] == words[:, 1]] = 0        # equal ends are the three colour mode, whose first is the end

    high = numpy.rint(alpha.max(axis=1)).astype(numpy.int64)
    low = numpy.rint(alpha.min(axis=1)).astype(numpy.int64)
    steps = numpy.rint((alpha - low[:, None]) * 7.0 / numpy.maximum(high - low, 1)[:, None]).clip(0, 7).astype(numpy.int64)
    codes = numpy.array((1, 7, 6, 5, 4, 3, 2, 0))[steps]        # seven steps up is the first end, none the second
    codes[high == low] = 0

    packed = numpy.zeros(len(blocks), dtype=[("alpha", "<u8"), ("ends", "<u2", 2), ("picks", "<u4")])
    alpha_bits = high.astype(numpy.uint64) | (low.astype(numpy.uint64) << numpy.uint64(8))
    colour_bits = numpy.zeros(len(blocks), dtype=numpy.uint32)
    for texel in range(16):
        alpha_bits |= codes[:, texel].astype(numpy.uint64) << numpy.uint64(16 + 3 * texel)
        colour_bits |= picks[:, texel].astype(numpy.uint32) << numpy.uint32(2 * texel)
    packed["alpha"], packed["ends"], packed["picks"] = alpha_bits, words, colour_bits
    return packed.tobytes()


def pack_565(colours: numpy.ndarray) -> numpy.ndarray:
    scaled = numpy.rint(colours.clip(0.0, 255.0) * numpy.array((31.0, 63.0, 31.0)) / 255.0).astype(numpy.int64)
    return (scaled[..., 0] << 11) | (scaled[..., 1] << 5) | scaled[..., 2]


def unpack_565(words: numpy.ndarray) -> numpy.ndarray:
    fields = numpy.stack((words >> 11, (words >> 5) & 63, words & 31), axis=-1)
    return fields * 255.0 / numpy.array((31.0, 63.0, 31.0))


def refit_ends(texels: numpy.ndarray, weight: numpy.ndarray, ends: numpy.ndarray) -> numpy.ndarray:
    """The two ends that best explain the texels at their picked shares; a flat block keeps its own."""
    other = 1.0 - weight
    aa, ab, bb = (weight ** 2).sum(1), (weight * other).sum(1), (other ** 2).sum(1)
    determinant = aa * bb - ab * ab
    solvable = determinant > 1e-6
    ax = numpy.einsum("bt,bti->bi", weight, texels)
    bx = numpy.einsum("bt,bti->bi", other, texels)
    scale = 1.0 / numpy.where(solvable, determinant, 1.0)[:, None]
    fitted = numpy.stack(((bb[:, None] * ax - ab[:, None] * bx) * scale, (aa[:, None] * bx - ab[:, None] * ax) * scale), axis=1)
    return numpy.where(solvable[:, None, None], fitted, ends)


def dds_header(width: int, height: int) -> bytes:
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000    # caps, height, width, format, mips, linear size
    head = struct.pack("<4s7I44x", b"DDS ", 124, flags, height, width, width * height, 0, MIPS)
    return head + struct.pack("<2I4s5I", 32, 0x4, b"DXT5", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x401008, 0, 0, 0, 0)


def write_sheet(path: Path, squares: list[numpy.ndarray]) -> None:
    content = bytearray(dds_header(SIZE, SIZE * len(squares)))
    for _ in range(MIPS):
        for square in squares:
            content += encode_dxt5(square)
        squares = [halve(square) for square in squares]
    path.write_bytes(content)
    print(f"{path}: {len(content)} bytes")


def check_encoder() -> None:
    """A smooth square comes back within a few levels, through Pillow's own decoder."""
    ramp = numpy.linspace(40.0, 200.0, 64)
    square = numpy.stack((numpy.tile(ramp, (64, 1)), numpy.tile(ramp[:, None], (1, 64)),
                          numpy.full((64, 64), 90.0), numpy.tile(ramp[::-1], (64, 1))), axis=-1)
    decoded = Image.frombytes("RGBA", (64, 64), encode_dxt5(square), "bcn", 3)
    worst = numpy.abs(numpy.asarray(decoded, dtype=numpy.float64) - square).max()
    if worst > 14.0:
        raise SystemExit(f"the DXT5 encoder is off by {worst:.1f} levels")


def main() -> None:
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    check_encoder()
    folder = Path(sys.argv[1])
    out = Path(sys.argv[2]) if len(sys.argv) == 3 else TEXTURES
    packed = [pack_ground(folder, *ground) for ground in GROUNDS]
    write_sheet(out / "ReforgedGroundClose.dds", [colour for colour, _ in packed])
    write_sheet(out / "ReforgedGroundCloseSurface.dds", [surface for _, surface in packed])


if __name__ == "__main__":
    main()
