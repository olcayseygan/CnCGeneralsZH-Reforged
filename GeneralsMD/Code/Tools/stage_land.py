"""Draws the land the online screens' unit travels over (W3DModelPreview.cpp, LAND_SHEETS and RIDGE_STRIPS):
LSGroundDesert.dds, LSGroundGrass.dds and LSGroundSnow.dds, one seamless ground sheet a climate mixed
from the game's own upscaled terrain tiles, LSGroundDetail.dds, the loading screen's hill close up, out of the same,
and LSSkyRidges.dds, the far land on the horizon, four strips seamless side to side and lit neutral, so that an
hour's look tints them.

	python stage_land.py [out folder]

The tiles come out of Run/ReforgedTerrain.big, which build.bat leaves there.
"""
import io
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bigfile  # noqa: E402
import sprite_flipbook as book  # noqa: E402

CODE = Path(__file__).resolve().parent.parent
TILES = CODE.parent / "Run" / "ReforgedTerrain.big"
TEXTURES = CODE / "Data" / "Art" / "Textures"

SHEET = 2048							# pixels across; it covers 124 world units, two tiles of 62
SHEET_SUN = np.array((0.55, 0.45, 0.62))			# where the ground's relief is lit from, on the sheet

HILL_SHEET = 1024						# pixels across the loading hill's detail
HILL_GREY = 0.6							# how much of its tiles' own colour it loses
HILL_CONTRAST = 0.7						# and how much of their light and dark it keeps

RIDGE_WIDE, RIDGE_TALL, RIDGE_DEEP = 2048, 256, 420
RIDGE_ROWS = 2							# drawn for each one kept
RIDGE_SUN = np.array((-0.52, 0.62, -0.58))			# across, up, toward the eye


def smooth(values, low, high):
	share = np.clip((values - low) / (high - low), 0, 1)
	return share * share * (3 - 2 * share)


# The ground ---------------------------------------------------------------------------------------

def tile(stem, across):
	"""A terrain tile laid that many times across the sheet."""
	with open(TILES, "rb") as source:
		for path, offset, size in list(bigfile._read_index(source)):
			if path.lower() == f"art\\terrainhd\\{stem.lower()}.tga":
				source.seek(offset)
				image = Image.open(io.BytesIO(source.read(size))).convert("RGB")
				break
		else:
			raise FileNotFoundError(f"{stem}.tga in {TILES}")
	side = SHEET // across
	padded = np.tile(np.asarray(image), (3, 3, 1))		# resized with its neighbours round it, so it still tiles
	big = Image.fromarray(padded).resize((3 * side, 3 * side), Image.LANCZOS)
	return np.tile(np.asarray(big, np.float32)[side:2 * side, side:2 * side] / 255.0, (across, across, 1))


def ground_noise(cells, octaves, seed):
	"""Seamless value noise over the sheet, 0..1."""
	rng = np.random.default_rng(seed)
	total, weight, amount = np.zeros((SHEET, SHEET), np.float32), 0.0, 1.0
	for _ in range(octaves):
		grid = rng.random((cells, cells), np.float32)
		at = np.arange(SHEET, dtype=np.float32) * cells / SHEET
		low = at.astype(int)
		part = at - low
		part = part * part * (3 - 2 * part)
		high = (low + 1) % cells
		rows = grid[low][:, low] * (1 - part) + grid[low][:, high] * part
		rows_next = grid[high][:, low] * (1 - part) + grid[high][:, high] * part
		total += amount * (rows * (1 - part[:, None]) + rows_next * part[:, None])
		weight += amount
		amount *= 0.55
		cells *= 2
	return total / weight


def blurred(values, pixels):
	"""A Gaussian blur that wraps round the sheet's edges."""
	at, across = np.fft.fftfreq(SHEET), np.fft.rfftfreq(SHEET)
	keep = np.exp(-2 * (math.pi * pixels) ** 2 * (at[:, None] ** 2 + across[None, :] ** 2))
	return np.fft.irfft2(np.fft.rfft2(values) * keep, (SHEET, SHEET)).astype(np.float32)


def evened(sheet, spread):
	"""A tile without its own large blotches, which would show the repeat."""
	broad = np.stack([blurred(sheet[..., band], spread) for band in range(3)], axis=2)
	return sheet * (sheet.mean(axis=(0, 1)) / np.maximum(broad, 0.02)) ** 0.8


def lay(under, over, cover):
	return under * (1 - cover[..., None]) + over * cover[..., None]


def finish(colour, mean, contrast, relief, stones, ripples=0.0, warm=(1.0, 0.86, 0.68), cool=(1.0, 0.94, 0.82)):
	"""The sheet brought to its mean colour, its bumps lit from the sun's side; stones is how much gravel lies on it."""
	colour = np.stack([blurred(colour[..., band], 0.8) for band in range(3)], axis=2)
	colour = (np.maximum(colour, 0.01) / colour.mean(axis=(0, 1))) ** contrast
	colour *= np.array(mean) / 255.0 / colour.mean(axis=(0, 1))
	gravel = blurred(np.random.default_rng(3).random((SHEET, SHEET), np.float32), 3.2)
	gravel = np.maximum(gravel - 0.5, 0) / gravel.std() * smooth(ground_noise(9, 4, 19), 0.35, 0.65)
	height = blurred(colour.mean(axis=2), 2.4) * 2.2 + gravel * 0.17 * stones + ground_noise(40, 3, 5) * 2.0
	if ripples:
		v, u = np.mgrid[0:SHEET, 0:SHEET].astype(np.float32) / SHEET
		bent = ground_noise(4, 4, 23) * 5.0
		height += ripples * np.sin(2 * math.pi * (9 * u + 34 * v + bent)) * smooth(ground_noise(4, 3, 29), 0.42, 0.62)
	along = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
	upward = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) * 0.5
	lit = np.clip(-(along * SHEET_SUN[0] + upward * SHEET_SUN[1]) / SHEET_SUN[2] * relief * 2.0, -0.45, 0.45)[..., None]
	colour = colour * (1 + np.where(lit > 0, lit * np.array(warm, np.float32), lit * np.array(cool, np.float32)))
	return Image.fromarray((np.clip(colour, 0, 1) * 255 + 0.5).astype(np.uint8))


def desert_ground():
	"""Packed dirt and stones with sand blown over it."""
	dirt, sand, stony = evened(tile("TMDirt10a", 2), 90), evened(tile("TLSand03a", 2), 90), evened(tile("TLSand03d", 2), 120)
	worn = evened(tile("TMDirt05b", 2), 90)
	colour = lay(dirt, worn, smooth(ground_noise(4, 5, 13), 0.42, 0.6))
	colour = lay(colour, sand, smooth(ground_noise(5, 6, 7), 0.44, 0.60) * 0.9)
	colour = lay(colour, stony, smooth(ground_noise(6, 5, 41), 0.56, 0.66))
	colour *= (0.92 + 0.16 * ground_noise(3, 5, 11))[..., None]
	return finish(colour, (188, 158, 124), 0.75, 0.40, 1.0, ripples=0.9)


def grass_ground():
	"""Meadow: two grasses, thinner on the rises, bare earth between them."""
	lush, dry = evened(tile("TMGras14a", 2), 90), evened(tile("TMGras07a", 2), 90)
	earth, tufts = evened(tile("TMDirt03a", 2), 90), evened(tile("TMGras31a", 2), 90)
	colour = lay(lush, tufts, smooth(ground_noise(5, 5, 17), 0.44, 0.60) * 0.85)
	colour = lay(colour, dry, smooth(ground_noise(4, 6, 7), 0.48, 0.62) * 0.9)
	colour = lay(colour, earth * (0.72, 0.66, 0.60), smooth(ground_noise(6, 6, 43), 0.57, 0.66) * 0.9)
	colour *= (0.88 + 0.24 * ground_noise(3, 5, 11))[..., None]
	return finish(colour, (112, 116, 74), 0.95, 0.44, 0.55)


def snow_ground():
	"""Packed snow with drifts, the frozen ground and its dead grass showing where the wind has cleared it."""
	drift, crust = tile("TMSnow05a", 2), tile("TMSnow02a", 2)
	thin, bare = evened(tile("TXSnow01a", 4), 90), evened(tile("TMDirt06a", 2), 90)
	colour = lay(drift, crust, smooth(ground_noise(5, 5, 17), 0.42, 0.60))
	colour = lay(colour, thin, smooth(ground_noise(5, 6, 7), 0.54, 0.66) * 0.75)
	cleared = ground_noise(9, 6, 43) + 0.16 * (ground_noise(160, 3, 44) - 0.5)
	colour = lay(colour, bare * (1.25, 1.12, 1.02), smooth(cleared, 0.63, 0.69) * 0.62)
	colour *= (0.95 + 0.09 * ground_noise(3, 5, 11))[..., None]
	return finish(colour, (212, 218, 228), 0.9, 0.60, 0.30, ripples=1.5, warm=(1.0, 0.94, 0.86), cool=(1.0, 0.90, 0.72))


def hill_detail():
	"""What the loading screen's hill has close up (LSScene's ground, 40 units to the sheet): clods and trodden dry
	grass round a mid grey, by which the hill's own painted sheets are doubled."""
	def about_grey(stem):
		texels = evened(tile(stem, 1), 60)
		return (texels / texels.mean(axis=(0, 1))) ** HILL_CONTRAST
	soil = lay(about_grey("TMDirt10a"), about_grey("TMDirt03a"), smooth(ground_noise(4, 5, 13), 0.42, 0.60))
	soil = lay(soil, about_grey("TMGras07a"), smooth(ground_noise(5, 6, 7), 0.50, 0.62) * 0.8)
	soil = lay(soil, np.repeat(soil.mean(axis=2, keepdims=True), 3, axis=2), np.full((SHEET, SHEET), HILL_GREY, np.float32))
	soil = 0.5 * soil / soil.mean(axis=(0, 1))
	return Image.fromarray((np.clip(soil, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((HILL_SHEET, HILL_SHEET), Image.LANCZOS)


# The far land -------------------------------------------------------------------------------------

def ridge_noise(cells_x, cells_z, octaves, seed, ridged=False, fall=0.5):
	"""Periodic value noise over a strip's land, 0..1; ridged folds it into crests."""
	rng = np.random.default_rng(seed)
	out, weight, amount = np.zeros((RIDGE_DEEP, RIDGE_WIDE), np.float32), 0.0, 1.0
	for _ in range(octaves):
		grid = rng.random((cells_z, cells_x), np.float32)
		ax, az = np.arange(RIDGE_WIDE) * cells_x / RIDGE_WIDE, np.arange(RIDGE_DEEP) * cells_z / RIDGE_DEEP
		x0, z0 = ax.astype(int), az.astype(int)
		fx, fz = ax - x0, (az - z0)[:, None]
		fx, fz = fx ** 3 * (fx * (fx * 6 - 15) + 10), fz ** 3 * (fz * (fz * 6 - 15) + 10)
		x1, z1 = (x0 + 1) % cells_x, (z0 + 1) % cells_z
		near = grid[z0][:, x0] * (1 - fx) + grid[z0][:, x1] * fx
		far = grid[z1][:, x0] * (1 - fx) + grid[z1][:, x1] * fx
		layer = near * (1 - fz) + far * fz
		out += amount * (1 - np.abs(2 * layer - 1) if ridged else layer)
		weight += amount
		amount *= fall
		cells_x, cells_z = min(cells_x * 2, RIDGE_WIDE), min(cells_z * 2, RIDGE_DEEP)
	return out / weight


def drawn(height, colour, relief):
	"""The height field seen from in front and a little above, the near over the far."""
	rows, cols = RIDGE_TALL * RIDGE_ROWS, RIDGE_WIDE
	height = height * smooth(np.arange(RIDGE_DEEP) / RIDGE_DEEP, 0, 0.3)[:, None]		# level where it meets the plain
	picture, cover = np.zeros((rows, cols, 3), np.float32), np.zeros((rows, cols), bool)
	dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5 * relief
	dz = np.gradient(height, axis=0) * relief
	normal = np.stack([-dx, np.ones_like(dx), dz], axis=2)
	normal /= np.linalg.norm(normal, axis=2, keepdims=True)
	light = np.clip(normal @ (RIDGE_SUN / np.linalg.norm(RIDGE_SUN)), 0, 1)
	level = np.arange(rows)[:, None]
	top = np.zeros(cols)
	for z in range(RIDGE_DEEP):
		away = z / RIDGE_DEEP
		up = (0.02 + 0.16 * away + height[z]) * rows
		fresh = (level < up) & (level >= top)
		shade = (0.46 + 0.62 * light[z])[:, None] * colour[z]
		# the air between: the far crests pale toward white, which the look's tint makes its haze
		shade = shade * (1 - 0.55 * away) + 0.80 * 0.55 * away
		picture = np.where(fresh[..., None], shade[None], picture)
		cover |= fresh
		top = np.maximum(top, up)
	picture, cover = picture[::-1], cover[::-1].astype(np.float32)
	# the colour carried up past the crest, so the edge filters to no dark line
	for band in range(3):
		column = picture[..., band]
		first = np.argmax(cover > 0, axis=0)
		picture[..., band] = np.where(cover > 0, column, column[np.minimum(first + 1, rows - 1), np.arange(cols)][None])
	packed = np.concatenate([picture, cover[..., None]], axis=2).reshape(RIDGE_TALL, RIDGE_ROWS, RIDGE_WIDE, 4).mean(axis=1)
	return Image.fromarray((np.clip(packed, 0, 1) * 255 + 0.5).astype(np.uint8))


def desert_ridge():
	"""Mesas and buttes over a stony plain, their cliffs banded."""
	broad = ridge_noise(9, 3, 5, 11)
	steps = smooth(broad, 0.50, 0.545) * 0.30 + smooth(broad, 0.60, 0.63) * 0.20
	height = steps * (0.75 + 0.5 * ridge_noise(5, 2, 2, 5)) + 0.07 * ridge_noise(24, 8, 4, 3)
	bands = 0.90 + 0.14 * np.sin(height * 190 + 3 * ridge_noise(20, 6, 3, 8))
	colour = np.stack([1.0 * bands, 0.88 * bands, 0.76 * bands], axis=2)
	return drawn(height, colour, 60)


def dune_ridge():
	"""Sand sea: long crests, a sharp lee."""
	along = np.arange(RIDGE_WIDE)[None] / RIDGE_WIDE
	away = np.arange(RIDGE_DEEP)[:, None] / RIDGE_DEEP
	wave = (along * 11 + 2.2 * ridge_noise(5, 2, 3, 41) + away * 5) % 1.0
	crest = np.where(wave < 0.72, wave / 0.72, (1 - wave) / 0.28)
	height = 0.20 * crest ** 1.25 * (0.4 + ridge_noise(6, 3, 2, 42)) + 0.10 * ridge_noise(4, 2, 2, 43)
	sand = np.broadcast_to(np.array((1.0, 0.90, 0.76), np.float32), (RIDGE_DEEP, RIDGE_WIDE, 3))
	return drawn(height, sand * (0.96 + 0.08 * ridge_noise(60, 20, 3, 44))[..., None], 70)


def grass_ridge():
	"""Rolling hills, woods lying on them."""
	height = 0.34 * ridge_noise(6, 3, 3, 21) ** 1.5 + 0.13 * ridge_noise(15, 6, 3, 22)
	woods = smooth(ridge_noise(26, 10, 4, 23), 0.47, 0.56)
	height = height + woods * (0.012 + 0.020 * ridge_noise(420, 120, 2, 24))
	colour = np.stack([0.80 - 0.36 * woods, 0.92 - 0.34 * woods, 0.68 - 0.30 * woods], axis=2)
	return drawn(height, colour, 75)


def snow_ridge():
	"""Mountains, their rock showing where they are steep."""
	height = 0.74 * ridge_noise(7, 2, 7, 31, True, 0.42) ** 2.0 * (0.35 + ridge_noise(4, 2, 2, 32)) + 0.05 * ridge_noise(30, 8, 4, 33)
	steep = np.hypot(np.roll(height, -1, 1) - np.roll(height, 1, 1), np.gradient(height, axis=0)) * 70
	rock = smooth(steep + 0.5 * ridge_noise(90, 30, 3, 34), 0.72, 1.05)
	colour = np.stack([1.08 - 0.50 * rock, 1.10 - 0.47 * rock, 1.16 - 0.42 * rock], axis=2)
	return drawn(height, colour, 62)


# The files ----------------------------------------------------------------------------------------

def halved(level):
	"""Half the size, each colour weighed by its alpha so that a clear texel's does not bleed into the rim."""
	four = level.reshape(level.shape[0] // 2, 2, level.shape[1] // 2, 2, level.shape[2])
	if level.shape[2] == 3:
		return four.mean(axis=(1, 3))
	alpha = four[..., 3:].mean(axis=(1, 3))
	colour = (four[..., :3] * four[..., 3:]).mean(axis=(1, 3)) / np.maximum(alpha, 1e-4)
	return np.concatenate((np.where(alpha > 1e-4, colour, four[..., :3].mean(axis=(1, 3))), alpha), axis=2)


def write_dds(image, path):
	"""DXT1 without alpha and DXT5 with it, every mip down to a block."""
	level, payload = np.asarray(image, np.float64), []
	clear = level.shape[2] == 4
	while min(level.shape[:2]) >= 4:
		texels = book.blocks(np.clip(np.round(level), 0.0, 255.0))
		colour = book.colour_blocks(texels[:, :, :3])
		payload.append((np.concatenate((book.alpha_blocks(texels[:, :, 3]), colour), axis=1) if clear else colour).tobytes())
		level = halved(level)
	header = b"DDS " + struct.pack("<7I", 124, 0xA1007, image.height, image.width, len(payload[0]), 0, len(payload)) + bytes(44)
	header += struct.pack("<2I4s5I", 32, 0x4, b"DXT5" if clear else b"DXT1", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x401008, 0, 0, 0, 0)
	path.write_bytes(header + b"".join(payload))
	print(path.name, path.stat().st_size)


def main():
	out = Path(sys.argv[1]) if len(sys.argv) > 1 else TEXTURES
	write_dds(desert_ground(), out / "LSGroundDesert.dds")
	write_dds(grass_ground(), out / "LSGroundGrass.dds")
	write_dds(snow_ground(), out / "LSGroundSnow.dds")
	write_dds(hill_detail(), out / "LSGroundDetail.dds")
	ridges = Image.new("RGBA", (RIDGE_WIDE, 4 * RIDGE_TALL))
	for row, strip in enumerate((desert_ridge, dune_ridge, grass_ridge, snow_ridge)):
		ridges.paste(strip(), (0, row * RIDGE_TALL))
	write_dds(ridges, out / "LSSkyRidges.dds")


if __name__ == "__main__":
	main()
