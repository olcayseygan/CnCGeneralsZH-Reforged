"""The ability skins' button pictures: a ring of fire in the skin's Tint, sprite_flipbook's flames stood round it.

    python Tools/ability_icons.py [--sheet PNG]
        Draws one for every Ability skin of SkinsReforged.ini.  Writes Data/Art/Textures/ReforgedAbilityIcons.dds and the
        ReforgedAbilityIcons.ini that maps them as ReforgedAbilityIcon<skin id>, which ControlBar_abilityImage asks for;
        --sheet also writes the texture as a PNG, for looking at.  Needs Pillow 11.2 or later (hud_command_bar.save_dxt5)."""
import argparse
import os
import re

import numpy as np
from PIL import Image

from hud_command_bar import save_dxt5
from sprite_flipbook import RAMP_GREY, blur, fire_frames, periodic_noise, ramp

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "Data")
TEXTURE = "ReforgedAbilityIcons"
TEXTURE_PATH = os.path.join(DATA, "Art", "Textures", TEXTURE + ".dds")
INI_PATH = os.path.join(DATA, "INI", "MappedImages", "HandCreated", TEXTURE + ".ini")
SKINS_PATH = os.path.join(DATA, "INI", "SkinsReforged.ini")

SHEET = 512
WIDTH, HEIGHT = 240, 192                        # an EA button's 60 by 48, four times over
COLUMNS, PITCH = 2, 256
FLAMES = 60                                     # round the ring
RING_X, RING_Y = 0.43, 0.26                     # its half axes, of the picture's width and height
MIDDLE_X, MIDDLE_Y = 0.5, 0.60
NEAR, FAR = 118, 50                             # a flame's height at the front and the back of it, in pixels
EMBERS = 70                                     # thrown up off it
BEVEL = 3                                       # the lit edge EA's buttons are painted with


def tints(text):
    """Skin id -> its Tint, for the Ability skins."""
    found = {}
    for skin, body in re.findall(r"^Skin (\d+)\n(.*?)^End", text, re.S | re.M):
        tint = re.search(r"Tint\s*=\s*R:(\d+) G:(\d+) B:(\d+)", body)
        if tint:
            found[int(skin)] = tuple(int(level) for level in tint.groups())
    return found


def ring():
    """How brightly each pixel of the picture burns, 0 to 1 and over: the ring's flames and their light on the ground."""
    dice = np.random.default_rng(12)
    flames = fire_frames(5, cell=64, frames=32, stops=RAMP_GREY)[..., 0]
    burning = np.zeros((HEIGHT, WIDTH))
    ground = np.zeros((HEIGHT, WIDTH))
    apart = 2 * np.pi / FLAMES
    for turn in np.arange(FLAMES) * apart + dice.uniform(-0.4, 0.4, FLAMES) * apart:
        nearness = 0.5 + 0.5 * np.sin(turn)
        tall = int((FAR + (NEAR - FAR) * nearness) * dice.uniform(0.6, 1.2))
        wide = int(0.55 * tall)
        frame = Image.fromarray((255 * flames[dice.integers(len(flames))]).astype(np.uint8)).resize((wide, tall), Image.LANCZOS)
        foot_x = WIDTH * (MIDDLE_X + RING_X * np.cos(turn))
        foot_y = HEIGHT * (MIDDLE_Y + RING_Y * np.sin(turn))
        left, top = int(foot_x - wide / 2), int(foot_y - 0.8 * tall)
        rows, columns = slice(max(top, 0), min(top + tall, HEIGHT)), slice(max(left, 0), min(left + wide, WIDTH))
        burning[rows, columns] += np.asarray(frame)[rows.start - top:rows.stop - top, columns.start - left:columns.stop - left] / 255.0
        ground[min(int(foot_y), HEIGHT - 1), min(max(int(foot_x), 0), WIDTH - 1)] += 1.0
    embers = np.zeros((HEIGHT, WIDTH))
    embers[(HEIGHT * dice.beta(1.2, 2.0, EMBERS)).astype(int), dice.integers(0, WIDTH, EMBERS)] = dice.uniform(3, 14, EMBERS)
    light = blur(ground, 9) * 70 + blur(ground, 30) * 330
    grit = periodic_noise(256, dice, 1.1, low=4)[:HEIGHT, :WIDTH]
    return 0.55 * burning + blur(embers, 1), np.clip(light, 0, 1) * (0.6 + 0.6 * grit)


def icon(tint, burning, light):
    """One button: the ground lit in the tint, the flames over it, and the bevel."""
    colour = np.array(tint, float)
    pale = tuple(colour + 0.55 * (255 - colour))
    flames = ramp(1 - np.exp(-1.5 * burning), ((0.0, (0, 0, 0)), (0.3, tuple(0.3 * colour)), (0.62, tuple(0.8 * colour)), (0.8, tuple(colour)), (1.0, pale)))
    ground = 0.03 + 0.75 * light[..., None] * colour / 255
    picture = 1 - (1 - np.clip(ground, 0, 1)) * (1 - flames)
    edge = np.zeros((HEIGHT, WIDTH, 1))
    edge[:BEVEL], edge[:, :BEVEL] = 0.35, 0.35
    edge[-BEVEL:], edge[:, -BEVEL:] = -0.5, -0.5
    picture = np.where(edge > 0, picture + edge * (1 - picture), picture * (1 + edge))
    return Image.fromarray((255 * np.clip(picture, 0, 1)).round().astype(np.uint8)).convert("RGBA")


def ini_text(places):
    blocks = ["; The ability skins' button pictures, by skin id.\n"
              "; Written by Tools/ability_icons.py with Art/Textures/%s.dds; do not edit by hand.\n" % TEXTURE]
    for skin, (left, top) in places.items():
        blocks.append("MappedImage ReforgedAbilityIcon%d\n"
                      "  Texture = %s.dds\n"
                      "  TextureWidth = %d\n"
                      "  TextureHeight = %d\n"
                      "  Coords = Left:%d Top:%d Right:%d Bottom:%d\n"
                      "  Status = NONE\n"
                      "End\n" % (skin, TEXTURE, SHEET, SHEET, left, top, left + WIDTH, top + HEIGHT))
    return "\n".join(blocks)


def main():
    options = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    options.add_argument("--sheet", metavar="PNG")
    chosen = options.parse_args()
    with open(SKINS_PATH, encoding="utf-8") as skins:
        wanted = tints(skins.read())
    room = COLUMNS * (SHEET // PITCH)
    assert 0 < len(wanted) <= room, "%s has %d Ability skins, the texture room for %d" % (SKINS_PATH, len(wanted), room)
    burning, light = ring()
    sheet, places = Image.new("RGBA", (SHEET, SHEET)), {}
    for index, (skin, tint) in enumerate(wanted.items()):
        places[skin] = (index % COLUMNS * PITCH, index // COLUMNS * PITCH)
        sheet.paste(icon(tint, burning, light), places[skin])
    save_dxt5(sheet, TEXTURE_PATH)
    with open(INI_PATH, "w", newline="\r\n") as ini:
        ini.write(ini_text(places))
    print(TEXTURE_PATH)
    print(INI_PATH)
    if chosen.sheet:
        sheet.save(chosen.sheet)
        print(chosen.sheet)


if __name__ == "__main__":
    main()
