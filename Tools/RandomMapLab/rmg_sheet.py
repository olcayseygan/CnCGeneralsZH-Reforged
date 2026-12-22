#!/usr/bin/env python3
"""Draw generated maps on one contact sheet and count what is wrong with their roads and money.

The maps come from rmg_dump (Tests/rmg_dump.cpp), the bytes the game itself loads:

    cmake --build build64 --config Release --target rmg_dump
    build64/Release/rmg_dump.exe <folder> 4 normal 1 2 3 4
    python rmg_sheet.py <folder> [-o sheet.png] [--columns 4] [--scale 2]

One line per map goes to stdout:

    wet       docks, derricks, piles and buildings with water under their footprint
    ends      road ends that join nothing: not another road, a bridge or the map's border
    nets      separate road networks (1 is a map whose roads all meet)
    far       starts with no road within PLAZA_REACH cells
    steep     cells of road whose ground spans more than ROAD_SPAN_MOST bytes across the roadway
    sunk      cells of road under water
    bare      bridges without a road at both ends
    kinks     places a road turns by BEND_MOST degrees or more, the right angles of the squares left out
    dry       bridges with water on one side of the deck only: the river stops beside them
    ondeck    trees and rocks standing on a bridge's deck
    through   bridges whose deck the ground under it stands up through
    road      cells of road, the PAVEMENTS beside a town's houses left out of this and the rest
"""

import argparse
import glob
import math
import os
import sys
from collections import defaultdict

import numpy as np
from PIL import Image, ImageDraw

import mapfeatures
import mapstyle
import synthmap
from mapscore import MAP_HEIGHT_SCALE, MAP_XY_FACTOR

FOOTPRINT_CELLS = {"SupplyDock": 5, "TechOilDerrick": 3, "SupplyPileSmall": 2}
BUILDING_FOOTPRINT_CELLS = 2
PLAZA_REACH = 16.0
ROAD_SPAN_MOST = 10
PAVEMENTS = ("Sidewalk", "DryCracks")
ROAD_HALF_WIDTH = 2
BRIDGE_JOIN_CELLS = 3.0
BEND_MOST = 75.0
SQUARE_CORNER_SLACK = 0.6
DECK_HALF_WIDTH = 4.0
DECK_FLOAT = 0.25  # BRIDGE_FLOAT_AMT, W3DBridgeBuffer.cpp
DECK_STEP = 0.25
BESIDE_DECK = range(9, 21)
ALONG_DECK = range(-14, 15, 2)
WATER_BESIDE_LEAST = 8
SCENERY = ("Tree", "Rock", "Shrub", "Bush")
WATER_COLOUR = np.array([40.0, 80.0, 150.0])
OFF_MAP_SHADE = 0.72


def flagged_pairs(data, first_flag, second_flag):
    """Every pair of consecutive objects carrying the two flags, as (template, (x, y), (x, y))."""
    objects = mapfeatures.objects_in_order(data)
    return [(name, (x1, y1), (x2, y2))
            for (name, x1, y1, f1), (_, x2, y2, f2) in zip(objects, objects[1:])
            if f1 & first_flag and f2 & second_flag]


def cells_along(start, end):
    steps = max(1, int(math.dist(start, end)))
    return [(start[0] + (end[0] - start[0]) * k / steps, start[1] + (end[1] - start[1]) * k / steps)
            for k in range(steps + 1)]


def components(edges):
    """How many separate pieces the undirected edges fall into."""
    parent = {}

    def root(node):
        parent.setdefault(node, node)
        while parent[node] != node:
            parent[node] = parent[parent[node]]
            node = parent[node]
        return node

    for a, b in edges:
        parent[root(a)] = root(b)
    return len({root(node) for node in list(parent)})


class Map:
    def __init__(self, path):
        with open(path, "rb") as handle:
            data = handle.read()
        self.name = os.path.splitext(os.path.basename(path))[0]
        self.style = mapstyle.StyleMap(data)
        shape = (self.style.height, self.style.width)
        self.heights = np.frombuffer(bytes(self.style.heights), np.uint8).reshape(shape).astype(np.float64)
        self.wet = self.water_mask()
        self.roads = [road for road in flagged_pairs(data, mapfeatures.FLAG_ROAD_POINT1, mapfeatures.FLAG_ROAD_POINT2)
                      if not road[0].startswith(PAVEMENTS)]
        self.bridges = flagged_pairs(data, mapfeatures.FLAG_BRIDGE_POINT1, mapfeatures.FLAG_BRIDGE_POINT2)

    def water_mask(self):
        """Every cell under a water area's surface, the border's too (StyleMap.water_grid stops at the map's edge)."""
        size = (self.style.width, self.style.height)
        border = self.style.border
        wet = np.zeros(self.heights.shape, bool)
        for points, surface in self.style.water_areas:
            area = Image.new("1", size)
            ImageDraw.Draw(area).polygon([(x + border, y + border) for x, y in points], fill=1)
            wet |= np.asarray(area) & (self.heights * MAP_HEIGHT_SCALE < surface)
        return wet

    def cell(self, x, y):
        column = min(max(int(math.floor(x + 0.5)) + self.style.border, 0), self.style.width - 1)
        row = min(max(int(math.floor(y + 0.5)) + self.style.border, 0), self.style.height - 1)
        return row, column

    def patch(self, grid, x, y, reach):
        row, column = self.cell(x, y)
        return grid[max(row - reach, 0):row + reach + 1, max(column - reach, 0):column + reach + 1]

    def kinks(self):
        neighbours = defaultdict(list)
        for _, start, end in self.roads:
            neighbours[start].append(end)
            neighbours[end].append(start)
        count = 0
        for (x, y), ends in neighbours.items():
            if len(ends) != 2:
                continue
            into, out = (math.atan2(end_y - y, end_x - x) for end_x, end_y in ends)
            turn = 180.0 - abs(math.degrees(math.remainder(into - out, math.tau)))
            count += turn >= BEND_MOST and abs(turn - 90.0) > SQUARE_CORNER_SLACK
        return count

    def deck_faults(self):
        """(bridges whose river stops on one side of them, scenery on a deck)."""
        dry = ondeck = 0
        for _, start, end in self.bridges:
            length = math.dist(start, end)
            along_x, along_y = (end[0] - start[0]) / length, (end[1] - start[1]) / length
            middle_x, middle_y = (start[0] + end[0]) / 2, (start[1] + end[1]) / 2
            water = [sum(bool(self.wet[self.cell(middle_x - along_y * side * out + along_x * along,
                                                 middle_y + along_x * side * out + along_y * along)])
                         for out in BESIDE_DECK for along in ALONG_DECK) for side in (-1, 1)]
            dry += min(water) < WATER_BESIDE_LEAST <= max(water)
            for template, x, y in self.style.objects:
                along = (x - start[0]) * along_x + (y - start[1]) * along_y
                across = (x - start[0]) * along_y - (y - start[1]) * along_x
                ondeck += template.startswith(SCENERY) and 0 <= along <= length and abs(across) < DECK_HALF_WIDTH
        return dry, ondeck

    def ground(self, x, y):
        """World height at a cell position, blended between the four samples round it as the game does."""
        column, row = np.asarray(x) + self.style.border, np.asarray(y) + self.style.border
        left = np.clip(np.floor(column).astype(int), 0, self.heights.shape[1] - 2)
        low = np.clip(np.floor(row).astype(int), 0, self.heights.shape[0] - 2)
        right_share, high_share = column - left, row - low
        low_edge = self.heights[low, left] * (1 - right_share) + self.heights[low, left + 1] * right_share
        high_edge = self.heights[low + 1, left] * (1 - right_share) + self.heights[low + 1, left + 1] * right_share
        return (low_edge * (1 - high_share) + high_edge * high_share) * MAP_HEIGHT_SCALE

    def decks_through(self):
        """Bridges with ground over the deck, which hangs straight between the ground at its two ends."""
        count = 0
        for _, start, end in self.bridges:
            length = math.dist(start, end)
            along_x, along_y = (end[0] - start[0]) / length, (end[1] - start[1]) / length
            along, across = np.meshgrid(np.arange(DECK_STEP, length, DECK_STEP),
                                        np.arange(-DECK_HALF_WIDTH + DECK_STEP, DECK_HALF_WIDTH, DECK_STEP))
            start_height, end_height = self.ground(*start), self.ground(*end)
            deck = start_height + (end_height - start_height) * along / length + DECK_FLOAT
            under = self.ground(start[0] + along_x * along - along_y * across,
                                start[1] + along_y * along + along_x * across)
            count += bool((under > deck).any())
        return count

    def faults(self):
        civilians = mapfeatures.civilian_buildings()
        wet = 0
        for template, x, y in self.style.objects:
            reach = FOOTPRINT_CELLS.get(template, BUILDING_FOOTPRINT_CELLS if template.lower() in civilians else 0)
            if reach and self.patch(self.wet, x, y, reach).any():
                wet += 1

        degree = defaultdict(int)
        edges = []
        for _, start, end in self.roads:
            degree[start] += 1
            degree[end] += 1
            edges.append((start, end))
        bridge_ends = [end for _, a, b in self.bridges for end in (a, b)]
        bare = 0
        for _, a, b in self.bridges:
            near = [min(degree, key=lambda node: math.dist(node, end)) for end in (a, b)] if degree else []
            if near and all(math.dist(node, end) <= BRIDGE_JOIN_CELLS for node, end in zip(near, (a, b))):
                edges.append((near[0], near[1]))
            else:
                bare += 1

        playable = self.style.playable
        ends = sum(1 for (x, y), count in degree.items()
                   if count == 1 and 0 <= x < playable and 0 <= y < playable
                   and all(math.dist((x, y), end) > BRIDGE_JOIN_CELLS for end in bridge_ends))

        steep = sunk = length = 0
        points = []
        for start, end in edges[:len(self.roads)]:
            for x, y in cells_along(start, end):
                points.append((x, y))
                length += 1
                under = self.patch(self.heights, x, y, ROAD_HALF_WIDTH)
                row, column = self.cell(x, y)
                steep += np.ptp(under) > ROAD_SPAN_MOST * 2
                sunk += bool(self.wet[row, column])
        far = sum(1 for start in self.style.starts
                  if not any(math.dist(start, point) <= PLAZA_REACH for point in points))
        dry, ondeck = self.deck_faults()
        return {"wet": wet, "ends": ends, "nets": components(edges), "far": far, "steep": int(steep),
                "sunk": sunk, "bare": bare, "kinks": self.kinks(), "dry": dry, "ondeck": ondeck, "through": self.decks_through(),
                "road": length, "bridges": len(self.bridges)}

    def picture(self, scale):
        style = self.style
        owner = np.zeros(4096, np.int32)
        for index, (_, first, count) in enumerate(style.texture_classes):
            owner[first:first + count] = index
        colours = np.array([synthmap.texture_colour(name) for name, _, _ in style.texture_classes], np.float64)
        rgb = colours[owner[np.array(style.tiles, np.int32).reshape(style.height, style.width) >> 2]]

        rise_y, rise_x = np.gradient(self.heights * MAP_HEIGHT_SCALE, MAP_XY_FACTOR)
        normal = np.stack([-rise_x, -rise_y, np.ones_like(rise_x)])
        normal /= np.linalg.norm(normal, axis=0)
        sun = np.array([0.6, 0.6, 0.53])[:, None, None]
        rgb = np.clip(rgb * (0.4 + 0.8 * np.clip((normal * sun).sum(0), 0, 1))[..., None], 0, 255)
        rgb[self.wet] = 0.3 * rgb[self.wet] + 0.7 * WATER_COLOUR
        border = style.border
        inside = np.zeros(self.heights.shape, bool)
        inside[border:border + style.playable, border:border + style.playable] = True
        rgb[~inside] *= OFF_MAP_SHADE

        image = Image.fromarray(rgb.astype(np.uint8)[::-1].copy()).resize(
            (style.width * scale, style.height * scale), Image.NEAREST)
        draw = ImageDraw.Draw(image)

        def at(x, y):
            return (x + border + 0.5) * scale, (style.height - 1 - (y + border) + 0.5) * scale

        def dot(x, y, radius, colour):
            px, py = at(x, y)
            reach = radius * scale
            draw.ellipse((px - reach, py - reach, px + reach, py + reach), fill=colour, outline=(0, 0, 0))

        for _, start, end in self.roads:
            draw.line(at(*start) + at(*end), fill=(205, 200, 190), width=max(1, int(3 * scale)))
        for _, start, end in self.bridges:
            draw.line(at(*start) + at(*end), fill=(230, 60, 40), width=max(2, int(6 * scale)))
        civilians = mapfeatures.civilian_buildings()
        for template, x, y in style.objects:
            if template.lower() in civilians:
                dot(x, y, 1.6, (60, 50, 45))
            elif template.startswith("Tree"):
                dot(x, y, 0.5, (25, 60, 25))
            elif template.startswith("Rock"):
                dot(x, y, 0.5, (90, 90, 90))
        for x, y in style.piles:
            dot(x, y, 1.6, (240, 210, 40))
        for x, y in style.supplies:
            dot(x, y, 2.6, (60, 130, 255))
        for x, y in style.derricks:
            dot(x, y, 2.2, (10, 10, 10))
        for x, y in style.starts:
            dot(x, y, 3.0, (255, 255, 255))
        return image


def sheet(maps, columns, scale):
    pictures = [m.picture(scale) for m in maps]
    width = max(p.size[0] for p in pictures)
    height = max(p.size[1] for p in pictures) + 14
    rows = (len(pictures) + columns - 1) // columns
    out = Image.new("RGB", (columns * width, rows * height), (20, 20, 20))
    draw = ImageDraw.Draw(out)
    for index, (picture, source) in enumerate(zip(pictures, maps)):
        x, y = index % columns * width, index // columns * height
        out.paste(picture, (x, y + 14))
        draw.text((x + 4, y + 1), source.name, fill=(235, 235, 235))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder")
    parser.add_argument("-o", "--out", help="the contact sheet; none drawn when left out")
    parser.add_argument("--columns", type=int, default=4)
    parser.add_argument("--scale", type=int, default=1, help="pixels a cell")
    arguments = parser.parse_args()

    paths = sorted(glob.glob(os.path.join(arguments.folder, "*.map")),
                   key=lambda path: [int(part) if part.isdigit() else part
                                     for part in os.path.basename(path).replace("p_", "_").split("_")])
    if not paths:
        sys.exit("rmg_sheet: no .map in %s" % arguments.folder)
    maps = [Map(path) for path in paths]
    totals = defaultdict(int)
    for source in maps:
        faults = source.faults()
        for key, value in faults.items():
            totals[key] += value
        print("%-20s %s" % (source.name, "  ".join("%s %d" % item for item in faults.items())))
    print("%-20s %s" % ("all %d" % len(maps), "  ".join("%s %d" % item for item in totals.items())))
    if arguments.out:
        sheet(maps, arguments.columns, arguments.scale).save(arguments.out)


if __name__ == "__main__":
    main()
