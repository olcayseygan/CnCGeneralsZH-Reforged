"""The ground's scanned relief (the Ground Relief option): five ambientCG surfaces packed into one sheet.

    python Tools/ground_normals.py <folder>              # writes Data/Art/Textures/ReforgedGroundNormals.tga
    python Tools/ground_normals.py <folder> out.tga      # elsewhere

<folder> holds each material's 1K-JPG download unpacked, any depth down: <asset>_1K-JPG_NormalGL.jpg and
its Displacement and Roughness beside it.  The assets and their licence (all CC0 1.0 Universal,
https://docs.ambientcg.com/license/) are below; none of their colour is used.

The sheet is 32 bit, top row first, one CELL square per ground, in the order of TerrainRelief::Ground:
red the surface's rise along the row and green its rise down the column, each 128 plus 127 times the rise
over SLOPE_LIMIT; blue its height, 128 the middle, with everything much wider than HEIGHT_SPREAD texels
taken out; alpha its roughness, 255 fully rough.  A cell tiles into itself, as the scans do, and its mean
rise is taken out so no ground leans.
"""
import sys
from pathlib import Path

import numpy
from PIL import Image

CELL = 512
SLOPE_LIMIT = 1.0  # TerrainRelief::NORMALS_SLOPE_LIMIT
SMALLEST_UP = 0.2  # a scan's rare overhanging texel, held to a finite rise
HEIGHT_SPREAD = 24
HEIGHT_DEVIATIONS = 2.5  # how many standard deviations of height a full byte stands for
GROUNDS = (
    ("sand", "Ground054"),   # https://ambientcg.com/a/Ground054
    ("dirt", "Ground109"),   # https://ambientcg.com/a/Ground109
    ("grass", "Ground037"),  # https://ambientcg.com/a/Ground037
    ("rock", "Rock063"),     # https://ambientcg.com/a/Rock063
    ("snow", "Snow014"),     # https://ambientcg.com/a/Snow014
)
ROUGHER = {"grass": 0.10}  # the scanned lawn is as glossy as the rock, which reads as wet from the match's height
SHEET = Path(__file__).resolve().parent.parent / "Data/Art/Textures/ReforgedGroundNormals.tga"


def load_map(folder: Path, asset: str, kind: str, mode: str) -> numpy.ndarray:
    """One of an asset's maps at CELL x CELL, 0 to 1."""
    found = sorted(folder.rglob(f"{asset}_1K-JPG_{kind}.jpg"))
    if not found:
        raise SystemExit(f"{asset}_1K-JPG_{kind}.jpg is not under {folder}")
    picture = Image.open(found[0]).convert(mode).resize((CELL, CELL), Image.BOX)
    return numpy.asarray(picture, dtype=numpy.float64) / 255.0


def load_rise(folder: Path, asset: str) -> numpy.ndarray:
    """The normal map as rises along the row and down the column."""
    normal = load_map(folder, asset, "NormalGL", "RGB") * 2.0 - 1.0
    up = numpy.maximum(normal[..., 2], SMALLEST_UP)
    # an OpenGL normal map's green points up the picture, a row's index down it
    rise = numpy.stack((-normal[..., 0] / up, normal[..., 1] / up), axis=-1)
    return rise - rise.mean(axis=(0, 1))


def load_height(folder: Path, asset: str) -> numpy.ndarray:
    """The displacement's fine part, -1 to 1 about its middle."""
    height = load_map(folder, asset, "Displacement", "L")
    wide = height
    for axis in (0, 1):
        reach = range(-HEIGHT_SPREAD, HEIGHT_SPREAD + 1)
        wide = numpy.mean([numpy.roll(wide, step, axis) for step in reach], axis=0)
    fine = height - wide
    return numpy.clip((fine - fine.mean()) / (HEIGHT_DEVIATIONS * fine.std()), -1.0, 1.0)


def main() -> None:
    folder = Path(sys.argv[1])
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else SHEET
    sheet = numpy.zeros((CELL * len(GROUNDS), CELL, 4), dtype=numpy.uint8)
    for index, (ground, asset) in enumerate(GROUNDS):
        rise = load_rise(folder, asset)
        rough = numpy.minimum(load_map(folder, asset, "Roughness", "L") + ROUGHER.get(ground, 0.0), 1.0)
        print(f"{ground:6} {asset:10} typical rise {numpy.sqrt((rise ** 2).mean()):.3f} roughness {rough.mean():.2f}")
        cell = sheet[index * CELL:(index + 1) * CELL]
        cell[..., :2] = numpy.round(128.0 + 127.0 * numpy.clip(rise / SLOPE_LIMIT, -1.0, 1.0))
        cell[..., 2] = numpy.round(128.0 + 127.0 * load_height(folder, asset))
        cell[..., 3] = numpy.round(255.0 * rough)
    Image.fromarray(sheet).save(out, orientation=1)


if __name__ == "__main__":
    main()
