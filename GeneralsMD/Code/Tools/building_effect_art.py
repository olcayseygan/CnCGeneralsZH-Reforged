#!/usr/bin/env python3
"""The building, power and superweapon skins' cards on the Customize page (UnitCustomize.cpp): each effect laid out
from the fork's own grey flipbooks (sprite_flipbook.py), the ones the game draws it with, in the skin's Tint.

    python Tools/building_effect_art.py [--sheet PNG]
        writes Data/Art/Textures/ReforgedBuildingEffects.dds and the ReforgedBuildingEffects.ini that maps its pictures
        as ReforgedEffect<name>: a skin's by its id, the effect without one by the unit as SkinsReforged.ini names it.
        --sheet also writes the texture as a PNG, for looking at.  Needs Pillow 11.2 or later and numpy."""
import argparse
import os
import tempfile

import numpy as np
from PIL import Image

import engine_effect_art as cards
from hud_command_bar import save_dxt5
from sprite_flipbook import flare_frame

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.join(HERE, "..", "Data", "Art", "Textures")
TEXTURE = "ReforgedBuildingEffects"
INI_PATH = os.path.join(HERE, "..", "Data", "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")

WIDE, TALL = 672, 576
SKY, GROUND = (9, 11, 19), (34, 30, 30)
GRAIN = 4				# breaks the bands DXT5's few dark shades would show
FLOOR = 470				# where things stand; the page's large view cuts some 50 rows off the top and the foot
# name -> what is drawn and its colour: a skin's Tint, or what the effect burns without one
PICTURES = {"Reactor": ("steam", (215, 218, 225)), "45": ("steam", (70, 255, 40)),
			"Buildings": ("fire", (255, 130, 35)), "46": ("fire", (100, 40, 255)),
			"FuelAirBomb": ("bomb", (255, 140, 45)), "47": ("bomb", (100, 40, 255)),
			"ParticleCannon": ("cannon", (60, 110, 255)), "48": ("cannon", (255, 175, 40))}


class Picture:
	def __init__(self):
		fall = np.linspace(0.0, 1.0, TALL)[:, None, None] ** 2
		self.rgb = np.ones((TALL, WIDE, 1)) * (np.array(SKY) * (1 - fall) + np.array(GROUND) * fall) / 255.0

	def draw(self, card, x, y, wide, tall, colour, strength=1.0, additive=True):
		"""The card (h, w, 4 in 0..1) centred on x, y: light added, or smoke laid over by its cover."""
		card = np.asarray(Image.fromarray((card * 255).astype(np.uint8)).resize((int(wide), int(tall)), Image.BILINEAR)) / 255.0
		left, top = int(x - wide / 2), int(y - tall / 2)
		x0, y0, x1, y1 = max(left, 0), max(top, 0), min(left + card.shape[1], WIDE), min(top + card.shape[0], TALL)
		if x0 >= x1 or y0 >= y1:
			return
		part = card[y0 - top:y1 - top, x0 - left:x1 - left]
		value, under = part[..., :3], self.rgb[y0:y1, x0:x1]
		tint = np.array(colour) / 255.0
		if additive:
			hot = value ** 3 * 0.5		# a stack's middle runs toward white, as it does in the game
			under += (value * tint + hot * (1 - tint)) * strength
		else:
			cover = part[..., 3:] * strength
			under[:] = under * (1 - cover) + value * tint * cover
		np.clip(under, 0.0, 1.0, out=under)

	def image(self):
		grain = np.random.default_rng(0).uniform(-GRAIN, GRAIN, (TALL, WIDE, 1))
		return Image.fromarray(np.clip(self.rgb * 255 + grain, 0, 255).astype(np.uint8))


def frames(name, side):
	"""The side by side frames of a sheet of ours, each (h, w, 4) in 0..1."""
	sheet = np.asarray(Image.open(os.path.join(TEXTURES, name + ".dds")).convert("RGBA")) / 255.0
	cell = sheet.shape[0] // side
	return [sheet[row * cell:(row + 1) * cell, column * cell:(column + 1) * cell] for row in range(side) for column in range(side)]


def steam(picture, colour, rng, sheets):
	puffs = sheets["smoke"]
	for rise in np.linspace(0.0, 1.0, 22):
		x = WIDE / 2 + 130 * rise ** 1.5 + rng.uniform(-60, 60) * rise
		size = 90 + 190 * rise * rng.uniform(0.7, 1.15)
		glint = rng.uniform(0.9, 1.9)		# the puffs stand apart
		lit = tuple(min(255, int(part * glint)) for part in colour)
		picture.draw(puffs[rng.integers(64)], x, FLOOR - 330 * rise, size, size, lit, 0.9 - 0.45 * rise, additive=False)


def fire(picture, colour, rng, sheets):
	for _ in range(16):
		size = rng.uniform(150, 260)
		picture.draw(sheets["smoke"][rng.integers(64)], WIDE / 2 + rng.uniform(-180, 190), rng.uniform(90, 270), size, size,
			(70, 66, 66), 0.5, additive=False)
	for x, size in ((150, 190), (245, 280), (345, 360), (450, 270), (540, 180), (300, 200), (400, 210)):
		picture.draw(sheets["ball"][0], x, FLOOR - 0.18 * size, size, 0.7 * size, colour, 0.45)
		picture.draw(sheets["flame"][rng.integers(64)], x, FLOOR - 0.42 * size, 0.8 * size, size, colour, 0.95)
	for _ in range(40):
		spark = rng.uniform(10, 26)
		picture.draw(sheets["flare"][0], rng.uniform(120, 560), rng.uniform(100, FLOOR - 60), spark, spark, colour)


def bomb(picture, colour, rng, sheets):
	dim = tuple(int(0.45 * part) for part in colour)
	for rise in np.linspace(0.0, 1.0, 12):		# the stem
		picture.draw(sheets["smoke"][rng.integers(64)], WIDE / 2 + rng.uniform(-14, 14), FLOOR - 230 * rise, 190 - 60 * rise,
			150, dim, 0.8, additive=False)
	picture.draw(sheets["ball"][0], WIDE / 2, FLOOR, 640, 150, colour, 0.8)		# the wave along the ground
	for x, y, size in ((230, 215, 260), (442, 215, 260), (336, 170, 330), (290, 240, 250), (390, 245, 250)):
		picture.draw(sheets["blast"][rng.integers(3, 8)], x, y, size, size, colour, 0.8)
	picture.draw(sheets["ball"][0], WIDE / 2, 200, 300, 250, colour, 0.5)
	picture.draw(sheets["flare"][0], WIDE / 2, FLOOR - 10, 620, 330, colour, 0.9)


def cannon(picture, colour, rng, sheets):
	jet = sheets["stream"][0]
	for wide, strength in ((250, 0.35), (120, 0.8), (46, 1.0)):
		picture.draw(jet, WIDE / 2, FLOOR / 2, wide, FLOOR, colour, strength * 0.7)		# one card, no seams
		glow = np.broadcast_to(np.exp(-np.linspace(-2.5, 2.5, 64) ** 2)[None, :, None], (64, 64, 4))
		picture.draw(glow, WIDE / 2, FLOOR / 2, wide * 0.6, FLOOR, colour, strength * 0.6)
	picture.draw(sheets["ball"][0], WIDE / 2, FLOOR, 430, 170, colour, 0.9)
	for x in (240, 300, 370, 440):
		picture.draw(sheets["flame"][rng.integers(64)], x, FLOOR - 40, 100, 130, colour, 0.8)
	for size in ((640, 360), (320, 320)):
		picture.draw(sheets["flare"][0], WIDE / 2, FLOOR - 10, *size, colour, 1.0)


DRAWN = {"steam": steam, "fire": fire, "bomb": bomb, "cannon": cannon}


def main():
	options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	options.add_argument("--sheet", metavar="PNG")
	chosen = options.parse_args()
	sheets = {name: frames("Reforged" + sheet, side) for name, sheet, side in (("smoke", "SmokeLoop", 8), ("ball", "AbilityBall", 1),
		("flame", "AbilityFlame", 8), ("stream", "AbilityStream", 1), ("blast", "AbilityBlast", 8))}
	sheets["flare"] = flare_frame() ** 2		# its glow closer in: a dark card shows where the wide one ends
	# engine_effect_art packs a folder of pictures; ours are three across, at twice its cards' size and as drawn
	cards.SHEET_WIDTH = cards.SHEET_HEIGHT = 2048
	cards.COLUMNS = cards.ROWS = 3
	cards.PICTURE_WIDTH, cards.PICTURE_HEIGHT, cards.DEEPEN = WIDE, TALL, 1.0
	cards.PITCH_X = cards.PITCH_Y = 2048 // 3
	cards.TEXTURE = TEXTURE
	with tempfile.TemporaryDirectory() as folder:
		for name, (kind, colour) in PICTURES.items():
			picture = Picture()
			DRAWN[kind](picture, colour, np.random.default_rng(list(DRAWN).index(kind)), sheets)		# a pair shares its shape
			picture.image().save(os.path.join(folder, name + ".png"))
		sheet, places = cards.pack(folder)
	save_dxt5(sheet, os.path.join(TEXTURES, TEXTURE + ".dds"))
	header = ("; The building, power and superweapon skins' effects, by skin id, and the ones without a skin, by unit.\n"
			  "; Written by Tools/building_effect_art.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE)
	with open(INI_PATH, "w", newline="\r\n") as ini:
		ini.write(header + cards.ini_text(places)[cards.ini_text(places).index("MappedImage"):])
	if chosen.sheet:
		sheet.save(chosen.sheet)


if __name__ == "__main__":
	main()
