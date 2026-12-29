/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TerrainClose.h: the ground from close up, for the Ground Relief option (terrainclose.h in WW3D2 has the
// shader's side).  Header only, so test_terrain_relief runs it without a device.
//
// Which of the eight drawn grounds (Tools/ground_close.py) a texture class or a road takes, by its name,
// and the calm atlas: a quarter of the terrain atlas's size, each class's colour without its fine marks,
// so the drawn grain can lie over it without the tile's own blurred grain showing through.  The colour is
// a median over a MEDIAN_SIDE window, which drops a painted pebble or blade and keeps a stain or a worn
// path, moved so its mean is the tile's, with KEPT of the tile's own soft picture left in: a cliff's strata
// are paint worth keeping, dry sand's specks are not.  Alpha is the ground plus one, nought where a class
// takes none.  Every class is wrapped as TerrainRelief::build wraps it, border included.

#pragma once

#include <vector>

#include "W3DDevice/GameClient/TerrainRelief.h"

namespace TerrainClose
{

// The order of the squares in the two sheets.
enum Ground
{
	CLOSE_SAND,
	CLOSE_DIRT,
	CLOSE_GRASS,
	CLOSE_ROCK,
	CLOSE_SNOW,
	CLOSE_CRACKED,
	CLOSE_ASPHALT,			// TERRAIN_CLOSE_ASPHALT in terrainclose.h
	CLOSE_CONCRETE,
	CLOSE_COUNT,
	CLOSE_NONE = CLOSE_COUNT
};

const int SHEET_SIDE = 1024;				// SIZE and MIPS in Tools/ground_close.py
const int SHEET_MIPS = 9;
const int DDS_HEADER_BYTES = 128;
const int DXT5_BLOCK_BYTES = 16;

const int CALM_STEP = 4;						// atlas texels a calm texel
const int MEDIAN_RADIUS = 4;
const int MEDIAN_SIDE = 2 * MEDIAN_RADIUS + 1;
const int CHANNELS = 3;
const float KEPT[CLOSE_COUNT] = { 0.0f, 0.3f, 0.0f, 0.85f, 0.15f, 0.0f, 0.0f, 0.0f };
const float KEPT_SNOW_PATCHES = 0.85f;
const int SNOW_BLUE = 170;					// the blue of a calm texel that is snow in a patched class

// Bytes of one level of one sheet, all its grounds.
inline size_t levelBytes(int level)
{
	const size_t blocks = (size_t)(SHEET_SIDE >> level) / 4;
	return blocks * blocks * DXT5_BLOCK_BYTES * CLOSE_COUNT;
}

inline size_t sheetBytes()
{
	size_t bytes = 0;
	for (int level = 0; level < SHEET_MIPS; ++level)
		bytes += levelBytes(level);
	return bytes;
}

// Which drawn ground a texture class takes.  Cobble, wood and a parking lot's lines have none.
inline Ground groundOf(const char *name)
{
	using FoliagePlacement::nameHas;
	if (nameHas(name, "cobble") || nameHas(name, "wood") || nameHas(name, "parking"))
		return CLOSE_NONE;
	if (nameHas(name, "asphalt") || nameHas(name, "concretetype4"))		// painted as loose gravel
		return CLOSE_ASPHALT;
	if (nameHas(name, "concrete"))
		return CLOSE_CONCRETE;
	if (nameHas(name, "dirtmediumtype7"))		// the one class painted as dry cracked earth
		return CLOSE_CRACKED;
	switch (TerrainRelief::groundOf(name)) {
		case TerrainRelief::GROUND_SAND: return CLOSE_SAND;
		case TerrainRelief::GROUND_DIRT: return CLOSE_DIRT;
		case TerrainRelief::GROUND_GRASS: return CLOSE_GRASS;
		case TerrainRelief::GROUND_ROCK: return CLOSE_ROCK;
		case TerrainRelief::GROUND_SNOW: return CLOSE_SNOW;
		default: return CLOSE_NONE;
	}
}

// What a texture class takes: its ground, the ground of its white texels, and how much of its own soft
// picture it keeps.  Snow lying in patches on another ground keeps its patches and is snow in them.
struct Look
{
	Ground ground;
	Ground white;
	float kept;
};

inline Look lookOf(const char *name)
{
	using FoliagePlacement::nameHas;
	Look look = { groundOf(name), CLOSE_NONE, 0.0f };
	look.white = look.ground;
	if (look.ground == CLOSE_NONE)
		return look;
	look.kept = KEPT[look.ground];
	if (!nameHas(name, "snow") || nameHas(name, "cliff"))
		return look;
	if (nameHas(name, "dirt"))
		look.ground = CLOSE_DIRT;
	else if (nameHas(name, "sand"))
		look.ground = CLOSE_SAND;
	else if (nameHas(name, "rock"))
		look.ground = CLOSE_ROCK;
	if (look.ground != CLOSE_SNOW) {
		look.white = CLOSE_SNOW;
		look.kept = KEPT_SNOW_PATCHES;
	}
	return look;
}

// And a road, by its texture's name: what none of the words says is a paved street.
inline Ground roadGroundOf(const char *texture)
{
	using FoliagePlacement::nameHas;
	if (nameHas(texture, "sidewalk") || nameHas(texture, "cobb"))
		return CLOSE_CONCRETE;
	if (nameHas(texture, "trdirtroad5"))		// a track pressed in snow
		return CLOSE_SNOW;
	if (nameHas(texture, "dirt") || nameHas(texture, "gravel") || nameHas(texture, "track")
			|| nameHas(texture, "crackearth"))
		return CLOSE_DIRT;
	if (nameHas(texture, "sand"))
		return CLOSE_SAND;
	return nameHas(texture, "grass") ? CLOSE_GRASS : CLOSE_ASPHALT;
}

// The middle byte of the MEDIAN_SIDE window round every texel of an n by n square, wrapped.  Huang's
// sliding histogram: a step right moves one column of the window.
inline void median(const std::vector<unsigned char> &in, int n, std::vector<unsigned char> &out)
{
	const int half = MEDIAN_SIDE * MEDIAN_SIDE / 2;
	out.resize(in.size());
	for (int y = 0; y < n; ++y) {
		int count[256] = { 0 };
		int middle = 0;
		int below = 0;			// texels under middle
		const unsigned char *rows[MEDIAN_SIDE];
		for (int k = 0; k < MEDIAN_SIDE; ++k) {
			rows[k] = &in[(size_t)TerrainRelief::wrap(y + k - MEDIAN_RADIUS, n) * n];
			for (int x = -MEDIAN_RADIUS; x <= MEDIAN_RADIUS; ++x) {
				const int value = rows[k][TerrainRelief::wrap(x, n)];
				++count[value];
				below += value < middle ? 1 : 0;
			}
		}
		for (int x = 0; x < n; ++x) {
			while (below > half)
				below -= count[--middle];
			while (below + count[middle] <= half)
				below += count[middle++];
			out[(size_t)y * n + x] = (unsigned char)middle;
			const int leaving = TerrainRelief::wrap(x - MEDIAN_RADIUS, n);
			const int entering = TerrainRelief::wrap(x + MEDIAN_RADIUS + 1, n);
			for (int k = 0; k < MEDIAN_SIDE; ++k) {
				--count[rows[k][leaving]];
				below -= rows[k][leaving] < middle ? 1 : 0;
				++count[rows[k][entering]];
				below += rows[k][entering] < middle ? 1 : 0;
			}
		}
	}
}

// The calm atlas.  atlas as TerrainRelief::build takes it; looks holds each region's lookOf; calm comes
// back (width / CALM_STEP) * (height / CALM_STEP) * 4 bytes, RGBA.
inline void build(const unsigned char *atlas, int width, int height, int pitch, bool fullColour,
	const std::vector<TerrainRelief::Region> &regions, const std::vector<Look> &looks,
	std::vector<unsigned char> &calm)
{
	const int calmWidth = width / CALM_STEP;
	const int calmHeight = height / CALM_STEP;
	const int border = TerrainRelief::BORDER / CALM_STEP;
	calm.assign((size_t)calmWidth * calmHeight * 4, 0);
	std::vector<unsigned char> shrunk, middle;
	std::vector<float> soft, quiet;
	for (size_t r = 0; r < regions.size(); ++r) {
		const TerrainRelief::Region &region = regions[r];
		const int n = region.size / CALM_STEP;
		const int left = region.x / CALM_STEP;
		const int top = region.y / CALM_STEP;
		const Look &look = looks[r];
		if (look.ground == CLOSE_NONE || n <= 0 || region.x % CALM_STEP != 0 || region.y % CALM_STEP != 0
				|| left < border || top < border || left + n + border > calmWidth || top + n + border > calmHeight)
			continue;
		for (int channel = 0; channel < CHANNELS; ++channel) {		// red, green, blue
			shrunk.resize((size_t)n * n);
			soft.resize(shrunk.size());
			for (int y = 0; y < n; ++y)
				for (int x = 0; x < n; ++x) {
					int sum = 0;
					for (int v = 0; v < CALM_STEP; ++v) {
						const unsigned char *row = atlas + (size_t)(region.y + y * CALM_STEP + v) * pitch;
						for (int u = 0; u < CALM_STEP; ++u) {
							const int at = region.x + x * CALM_STEP + u;
							if (fullColour) {
								sum += row[(size_t)at * 4 + 2 - channel];
							} else {
								const int texel = row[at * 2] | (row[at * 2 + 1] << 8);
								sum += ((texel >> (10 - 5 * channel)) & 31) * 255 / 31;
							}
						}
					}
					const float mean = (float)sum / (CALM_STEP * CALM_STEP);
					soft[(size_t)y * n + x] = mean;
					shrunk[(size_t)y * n + x] = (unsigned char)(mean + 0.5f);
				}
			median(shrunk, n, middle);
			quiet.assign(middle.begin(), middle.end());
			TerrainRelief::blur(quiet, n, 1);
			double shift = 0.0;
			for (size_t i = 0; i < soft.size(); ++i)
				shift += soft[i] - quiet[i];
			shift /= (double)soft.size();
			for (int y = -border; y < n + border; ++y)
				for (int x = -border; x < n + border; ++x) {
					const size_t from = (size_t)TerrainRelief::wrap(y, n) * n + TerrainRelief::wrap(x, n);
					const float calmed = quiet[from] + (float)shift;
					const float value = calmed + (soft[from] - calmed) * look.kept + 0.5f;
					unsigned char *out = &calm[((size_t)(top + y) * calmWidth + left + x) * 4];
					out[channel] = (unsigned char)(value < 0.0f ? 0.0f : (value > 255.0f ? 255.0f : value));
					out[3] = (unsigned char)((out[2] >= SNOW_BLUE ? look.white : look.ground) + 1);		// blue comes last
				}
		}
	}
}

}	// namespace TerrainClose
