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

// TerrainRelief.h: the Ground Relief option's relief, made from the terrain atlas itself as a map
// loads.  Header only, so test_terrain_relief runs it without a device.
//
// No tile has authored relief and nothing derived from the retail art may ship, so the relief is
// made on the player's machine from the atlas TerrainTextureClass::update has just filled.  Each
// texture class is one square of the atlas whose four texel border repeats its far side, so the
// class tiles itself; the relief is worked over each square with its indices wrapped and written
// over the border the same way, which keeps it seamless where the class repeats on the ground.
//
// The height is the luminance with its slow part taken out: a two pass box blur 2 * BLUR_RADIUS + 1
// texels wide is subtracted, so a stain, a painted patch or a lit side of a dune wider than that is no
// dent (the reason the colour-guessed normal maps of 2026-10-06 were taken out).  What is left is
// smoothed over three texels, scaled by GAIN and squashed by a soft clamp, so flat sand stays nearly
// flat and only rock and grit stand up.  Out: RGBA8 per texel, each of red, green and blue a value
// from -1 to 1 stored as 128 plus 127 times it (signedByte): red and green the slope of the 0 to 1
// height per texel along the row and down the column over SLOPE_RANGE, blue the height from -1 to
// 1; alpha the roughness, 255 where no scan is laid.  Everything outside a class is flat
// (128, 128, 128).  SLOPE_RANGE is
// TERRAIN_RELIEF_SLOPE in ffshader.h.
//
// A guess from colours cannot be turned up: at three times its strength sand crawls with worms.  So a
// class whose name says sand, dirt, grass, rock or snow (groundOf) takes most of its slope from a real
// surface instead, a scan in ReforgedGroundNormals.tga (Tools/ground_normals.py, CC0), laid whole times
// over the class's square so it tiles with it; the guess stays under it at GUESS_UNDER_SCAN, which keeps
// the painted stones standing where they are painted.  The height, which the parallax and the blends
// read, mixes the two the same way, and alpha is the scan's roughness.  Paving, and every class when the
// sheet is missing, keeps the guess as it was, fully rough.

#pragma once

#include <math.h>
#include <string.h>
#include <vector>

#include "W3DDevice/GameClient/FoliagePlacement.h"

namespace TerrainRelief
{

const int BORDER = 4;					// TerrainTextureClass::update's border round each class
const int BLUR_RADIUS = 8;
const float GAIN = 3.0f;
const float SLOPE_RANGE = 0.25f;
const float DEPTH = 0.35f;					// TERRAIN_RELIEF_DEPTH in ffshader.h: world units the 0 to 1 height stands for

// The scans' sheet: one NORMALS_CELL square a ground, top to bottom, four bytes a texel.
enum Ground
{
	GROUND_SAND,
	GROUND_DIRT,
	GROUND_GRASS,
	GROUND_ROCK,
	GROUND_SNOW,
	GROUND_COUNT,
	GROUND_NONE = GROUND_COUNT
};
const int NORMALS_CELL = 512;
const int NORMALS_TEXEL_BYTES = 4;
const size_t NORMALS_BYTES = (size_t)NORMALS_CELL * NORMALS_CELL * GROUND_COUNT * NORMALS_TEXEL_BYTES;
const float NORMALS_SLOPE_LIMIT = 1.0f;		// SLOPE_LIMIT in Tools/ground_normals.py
// How far each scan's slope is turned up: the trampled sand is deep already and at 0.9 drowned the cracks
// painted in dry earth, the snow's crust is hardly there.
const float SCAN_STRENGTH[GROUND_COUNT] = { 0.45f, 2.2f, 1.6f, 2.5f, 3.0f };
const float GUESS_UNDER_SCAN = 0.6f;
const float SCAN_HEIGHT = 0.7f;
const float GUESS_HEIGHT_UNDER_SCAN = 0.5f;

// One texture class's square in the atlas: its top left texel inside the border and its side.
struct Region
{
	int x;
	int y;
	int size;
	Ground ground = GROUND_NONE;
};

// The scans, blue, green, red, alpha a texel as a TGA holds them, or no bytes; and how many atlas texels lie
// on a world unit, which turns a scan's true slope into the relief's own.
struct Scans
{
	const unsigned char *bytes = nullptr;
	float texelsPerUnit = 1.0f;
};

// Which scan a texture class takes, by its name.  Paving first, then the ground a mixed name leads with.
inline Ground groundOf(const char *name)
{
	using FoliagePlacement::nameHas;
	if (nameHas(name, "concrete") || nameHas(name, "asphalt") || nameHas(name, "cobble")
			|| nameHas(name, "parking") || nameHas(name, "wood"))
		return GROUND_NONE;
	if (nameHas(name, "cliff"))
		return GROUND_ROCK;
	if (nameHas(name, "snow") && !nameHas(name, "grass"))		// a meadow with patches of snow is grass
		return GROUND_SNOW;
	if (nameHas(name, "sand") || nameHas(name, "desert"))
		return GROUND_SAND;
	if (nameHas(name, "grass") || nameHas(name, "crops"))
		return GROUND_GRASS;
	if (nameHas(name, "rock"))
		return GROUND_ROCK;
	return nameHas(name, "dirt") ? GROUND_DIRT : GROUND_NONE;
}

// -1 to 1 as 1 to 255 about 128, so nought is a byte exactly and a sum's last bit cannot round it
// either way.
inline unsigned char signedByte(float value)
{
	const float scaled = (float)floor(128.0f + value * 127.0f + 0.5f);
	return (unsigned char)(scaled < 1.0f ? 1.0f : (scaled > 255.0f ? 255.0f : scaled));
}

inline int wrap(int at, int n)
{
	at %= n;
	return at < 0 ? at + n : at;
}

// One box pass of radius r along rows (step 1) or columns (step n) of an n by n square, wrapped.
inline void boxPass(const std::vector<float> &in, std::vector<float> &out, int n, int r, bool rows)
{
	const float scale = 1.0f / (float)(2 * r + 1);
	for (int line = 0; line < n; ++line) {
		float sum = 0.0f;
		for (int k = -r; k <= r; ++k)
			sum += rows ? in[line * n + wrap(k, n)] : in[wrap(k, n) * n + line];
		for (int i = 0; i < n; ++i) {
			if (rows) out[line * n + i] = sum * scale;
			else out[i * n + line] = sum * scale;
			const int leaving = wrap(i - r, n);
			const int entering = wrap(i + r + 1, n);
			sum += rows ? in[line * n + entering] - in[line * n + leaving]
				: in[entering * n + line] - in[leaving * n + line];
		}
	}
}

inline void blur(std::vector<float> &data, int n, int r)
{
	std::vector<float> scratch(data.size());
	boxPass(data, scratch, n, r, true);
	boxPass(scratch, data, n, r, false);
}

// The relief of one square: lum is its luminance, 0 to 1, row after row.  height comes back 0 to 1,
// slopeX and slopeY per texel.
inline void square(const std::vector<float> &lum, int n, std::vector<float> &height,
	std::vector<float> &slopeX, std::vector<float> &slopeY)
{
	std::vector<float> low(lum);
	blur(low, n, BLUR_RADIUS);
	blur(low, n, BLUR_RADIUS);
	std::vector<float> detail(lum.size());
	for (size_t i = 0; i < lum.size(); ++i)
		detail[i] = lum[i] - low[i];
	blur(detail, n, 1);
	height.resize(lum.size());
	for (size_t i = 0; i < lum.size(); ++i)
		height[i] = 0.5f + 0.5f * (float)tanh(GAIN * detail[i]);
	slopeX.resize(lum.size());
	slopeY.resize(lum.size());
	for (int y = 0; y < n; ++y)
		for (int x = 0; x < n; ++x) {
			slopeX[y * n + x] = 0.5f * (height[y * n + wrap(x + 1, n)] - height[y * n + wrap(x - 1, n)]);
			slopeY[y * n + x] = 0.5f * (height[wrap(y + 1, n) * n + x] - height[wrap(y - 1, n) * n + x]);
		}
}

// Puts a ground's scan over the guessed height and slopes of one n by n square, each texel the mean of
// the scan texels under it, and its roughness, 0 to 255, in rough.
inline void layScan(const Scans &scans, Ground ground, int n, std::vector<float> &height,
	std::vector<float> &slopeX, std::vector<float> &slopeY, std::vector<unsigned char> &rough)
{
	const unsigned char *cell = scans.bytes + (size_t)ground * NORMALS_CELL * NORMALS_CELL * NORMALS_TEXEL_BYTES;
	const int span = NORMALS_CELL * (n > NORMALS_CELL ? n / NORMALS_CELL : 1);		// scan texels along the square
	const float scale = SCAN_STRENGTH[ground] * NORMALS_SLOPE_LIMIT / (127.0f * scans.texelsPerUnit * DEPTH);
	for (int y = 0; y < n; ++y) {
		const int top = y * span / n;
		const int bottom = (y + 1) * span / n > top ? (y + 1) * span / n : top + 1;
		for (int x = 0; x < n; ++x) {
			const int left = x * span / n;
			const int right = (x + 1) * span / n > left ? (x + 1) * span / n : left + 1;
			int sumX = 0, sumY = 0, sumHeight = 0, sumRough = 0;
			for (int v = top; v < bottom; ++v)
				for (int u = left; u < right; ++u) {
					const unsigned char *texel = cell
						+ ((size_t)(v % NORMALS_CELL) * NORMALS_CELL + u % NORMALS_CELL) * NORMALS_TEXEL_BYTES;
					sumX += texel[2] - 128;
					sumY += texel[1] - 128;
					sumHeight += texel[0] - 128;
					sumRough += texel[3];
				}
			const int count = (bottom - top) * (right - left);
			const float raised = 0.5f + (height[y * n + x] - 0.5f) * GUESS_HEIGHT_UNDER_SCAN
				+ 0.5f * SCAN_HEIGHT * sumHeight / (127.0f * count);
			height[y * n + x] = raised < 0.0f ? 0.0f : (raised > 1.0f ? 1.0f : raised);
			rough[y * n + x] = (unsigned char)(sumRough / count);
			const float mean = scale / (float)count;
			slopeX[y * n + x] = slopeX[y * n + x] * GUESS_UNDER_SCAN + sumX * mean;
			slopeY[y * n + x] = slopeY[y * n + x] * GUESS_UNDER_SCAN + sumY * mean;
		}
	}
}

// The atlas's relief.  atlas is the atlas's top level, pitch bytes a row, four bytes a texel
// (B, G, R, A) or two (A1R5G5B5); relief comes back width * height * 4 bytes, RGBA.
inline void build(const unsigned char *atlas, int width, int height, int pitch, bool fullColour,
	const std::vector<Region> &regions, const Scans &scans, std::vector<unsigned char> &relief)
{
	relief.assign((size_t)width * height * 4, 128);
	for (size_t i = 3; i < relief.size(); i += 4)
		relief[i] = 255;
	std::vector<float> lum, h, sx, sy;
	std::vector<unsigned char> rough;
	for (size_t r = 0; r < regions.size(); ++r) {
		const Region &region = regions[r];
		const int n = region.size;
		if (n <= 0 || region.x - BORDER < 0 || region.y - BORDER < 0
				|| region.x + n + BORDER > width || region.y + n + BORDER > height)
			continue;
		lum.resize((size_t)n * n);
		for (int y = 0; y < n; ++y) {
			const unsigned char *row = atlas + (size_t)(region.y + y) * pitch;
			for (int x = 0; x < n; ++x) {
				float red, green, blue;
				if (fullColour) {
					const unsigned char *texel = row + (size_t)(region.x + x) * 4;
					blue = texel[0] / 255.0f;
					green = texel[1] / 255.0f;
					red = texel[2] / 255.0f;
				} else {
					const unsigned short texel = (unsigned short)(row[(region.x + x) * 2] | (row[(region.x + x) * 2 + 1] << 8));
					red = ((texel >> 10) & 31) / 31.0f;
					green = ((texel >> 5) & 31) / 31.0f;
					blue = (texel & 31) / 31.0f;
				}
				lum[y * n + x] = 0.3f * red + 0.59f * green + 0.11f * blue;
			}
		}
		square(lum, n, h, sx, sy);
		rough.assign((size_t)n * n, 255);
		if (scans.bytes != nullptr && region.ground != GROUND_NONE)
			layScan(scans, region.ground, n, h, sx, sy, rough);
		for (int y = -BORDER; y < n + BORDER; ++y)
			for (int x = -BORDER; x < n + BORDER; ++x) {
				const int from = wrap(y, n) * n + wrap(x, n);
				unsigned char *out = &relief[((size_t)(region.y + y) * width + region.x + x) * 4];
				out[0] = signedByte(sx[from] / SLOPE_RANGE);
				out[1] = signedByte(sy[from] / SLOPE_RANGE);
				out[2] = signedByte(2.0f * h[from] - 1.0f);
				out[3] = rough[from];
			}
	}
}

}	// namespace TerrainRelief

// The terraces the Ground Relief option cuts a cliff's slope into (TERRAIN_LEDGE_FUNCTIONS in
// ffshader.h): shelves along the contour lines, each lid capped by the grass, sand or snow the map
// lays round it, its ragged edge lapping over a rock riser whatever was painted there.  The program
// decides lid or rock per pixel from the pixel's height and the heights' own slope; what it cannot
// know is which of the atlas's texture classes the lid and the rock are, and that is this map, one
// texel a height sample, made as the atlas is.
//
// A class is rock when the map paints it on more steep cells (corners further apart than
// STEEP_SPAN cell sides) than flat ones (under FLAT_SPAN), or when at least ROCK_SHARE_FLOOR of its
// cells are steep and that share is ROCK_SHARE_RATIO times the map's own; every other class is
// ground.  The second rule is the random maps': seed 5 at 128 cells paints CliffLargeType3 over its
// ridge and the gentler ground round it alike, so more of its cells were flat than steep and the
// map had no rock at all, every word nought and the ridge's terraces the painting on the painting.
// On a generated map such a rock is a low rock, the ridge's own face, so a cell painted with it keeps
// it as its lid too unless
// the cell is a real shelf (corners within SHELF_SPAN); swapped for the grass round it the whole
// ridge turned into a grassy hill.  Every cell whose rock is a low rock says so in its word, and the
// program cuts its bands lower there.  Bombardment Beach paints its massif's rock over gentle ground
// the same way, and as a low rock its grass shelves went to rock under tight bands that read as
// wood grain; a shipped map's rock is never low.  A cell
// takes the ground class of the nearest flat ground cell as its lid and the rock class of the nearest
// steep rock cell as its rock, both within REACH cells (the map's commonest rock past that), but a
// cell painted ground keeps its painting as its lid (nought in the word) and one painted rock its
// own class as its rock: only rock painted on the flat and ground painted on a riser are swapped.
// The rock is always a class, never the painting, because the program lays rock three ways and the
// painting only flat: a painted rock cell beside a swapped one drew a straight seam down the face.
// The program blends the classes of the four samples round a pixel, so no class ends on a cell's
// edge.  The zone is where the program draws terraces at all: full within ZONE_FULL cells of a cliff
// cell, nothing past ZONE_FULL + ZONE_FADE, so the painting away from the slopes, its blends and
// paths included, stays what it was.  A cliff cell is a steep cell in a run of at least
// MIN_CLIFF_CELLS touching steep cells; a knoll of fewer stood in an Alpine meadow as a lone islet
// of rock.  STEEP_SPAN was a whole cell side until 2026-12-04, and the
// random maps' ridges, whose land falls only a few height bytes a cell, showed almost no terraces;
// the program itself leaves gentle ground plain.  Convex is how far a cell stands over the mean of
// the 5 by 5 cells round it, over CONVEX_RANGE world units: a cliff's top edge.  The terraces do not read it since 2026-12-04; it
// stays in the word for a later look at the top edge.
//
// Out, four 32 bit words a sample, row after row: the lid's class origin in the atlas (x | y << 16,
// nought for none), the rock's, the lid's width in tiles | the rock's << 8 | pixels a cell << 16 |
// the low rock bit << 24,
// and the zone (0 to 255) | the convexity << 8 (128 plus 127 times -1 to 1) | the atlas's height in
// texels << 16, its width being 32 tiles, 64 cells' pixels, at full size.  A cell is a quarter of
// a tile: WorldBuilder lays a class as tile (x / 2 % width, y / 2 % width) with the cell's quarter by
// x & 1 and y & 1, so a class repeats every 2 * width cells.
namespace TerrainLedges
{

const float STEEP_SPAN = 0.6f;
const float FLAT_SPAN = 0.4f;
const int REACH = 10;
const int ZONE_FULL = 2;
const int ZONE_FADE = 3;
const float CONVEX_RANGE = 15.0f;
const int MIN_ROCK_CELLS = 4;
const int MIN_CLIFF_CELLS = 8;
const float ROCK_SHARE_FLOOR = 0.2f;
const float ROCK_SHARE_RATIO = 3.0f;
const float SHELF_SPAN = 0.15f;

// One texture class in the atlas: its top left texel inside the border and its width in tiles; x of
// nought or less is a class the atlas has no room for.
struct Class
{
	int x;
	int y;
	int tiles;
};

// From every cell whose seed is not -1 outward over the eight neighbours, at most reach steps: each
// cell takes the seed of the nearest one (first come in scan order on a tie) and its distance, or
// -1 and -1.
inline void flood(int w, int h, const std::vector<int> &seed, int reach, std::vector<int> &nearest,
	std::vector<int> &distance)
{
	nearest.assign((size_t)w * h, -1);
	distance.assign((size_t)w * h, -1);
	std::vector<int> queue;
	queue.reserve((size_t)w * h);
	for (int i = 0; i < w * h; ++i)
		if (seed[i] >= 0) {
			nearest[i] = seed[i];
			distance[i] = 0;
			queue.push_back(i);
		}
	for (size_t head = 0; head < queue.size(); ++head) {
		const int at = queue[head];
		if (distance[at] >= reach)
			continue;
		const int x = at % w, y = at / w;
		for (int dy = -1; dy <= 1; ++dy)
			for (int dx = -1; dx <= 1; ++dx) {
				const int nx = x + dx, ny = y + dy;
				if (nx < 0 || ny < 0 || nx >= w || ny >= h)
					continue;
				const int next = ny * w + nx;
				if (distance[next] >= 0)
					continue;
				distance[next] = distance[at] + 1;
				nearest[next] = nearest[at];
				queue.push_back(next);
			}
	}
}

// heights: width by height samples, a byte each, heightScale world units a byte, cellSize world
// units a cell side; cellClass: the base tile's class of each sample's cell (the cell it is the low
// corner of), -1 for none; generated: the map is the random map generator's, the only maps whose
// rock may be a low rock.
inline void build(int width, int height, const unsigned char *heights, float heightScale, float cellSize,
	const int *cellClass, const std::vector<Class> &classes, int pixelsPerCell, int atlasHeight,
	bool generated, std::vector<unsigned int> &out)
{
	out.assign((size_t)width * height * 4, 0);
	if (width < 2 || height < 2)
		return;
	const int cw = width - 1, ch = height - 1;
	const int classCount = (int)classes.size();
	std::vector<float> span((size_t)cw * ch), mean((size_t)cw * ch);
	std::vector<int> steepVotes(classCount, 0), flatVotes(classCount, 0), cells(classCount, 0);
	int knownCells = 0, steepCells = 0;
	for (int y = 0; y < ch; ++y)
		for (int x = 0; x < cw; ++x) {
			const int c[4] = { heights[y * width + x], heights[y * width + x + 1],
				heights[(y + 1) * width + x], heights[(y + 1) * width + x + 1] };
			int lo = c[0], hi = c[0];
			for (int k = 1; k < 4; ++k) {
				lo = c[k] < lo ? c[k] : lo;
				hi = c[k] > hi ? c[k] : hi;
			}
			const int i = y * cw + x;
			span[i] = (hi - lo) * heightScale / cellSize;
			mean[i] = (c[0] + c[1] + c[2] + c[3]) * 0.25f * heightScale;
			const int k = cellClass[y * width + x];
			if (k >= 0 && k < classCount && classes[k].x > 0) {
				++cells[k];
				++knownCells;
				if (span[i] > STEEP_SPAN) {
					++steepVotes[k];
					++steepCells;
				} else if (span[i] < FLAT_SPAN) {
					++flatVotes[k];
				}
			}
		}
	// a cliff is a run of steep cells: a lone knoll of a few is left out, or it stands in a meadow as
	// an islet of rock
	std::vector<bool> cliff((size_t)cw * ch, false);
	std::vector<int> group, queue;
	group.reserve((size_t)cw * ch);
	queue.reserve((size_t)cw * ch);
	std::vector<bool> seen((size_t)cw * ch, false);
	for (int start = 0; start < cw * ch; ++start) {
		if (seen[start] || span[start] <= STEEP_SPAN)
			continue;
		group.clear();
		queue.assign(1, start);
		seen[start] = true;
		for (size_t head = 0; head < queue.size(); ++head) {
			const int at = queue[head];
			group.push_back(at);
			const int x = at % cw, y = at / cw;
			for (int dy = -1; dy <= 1; ++dy)
				for (int dx = -1; dx <= 1; ++dx) {
					const int nx = x + dx, ny = y + dy;
					if (nx < 0 || ny < 0 || nx >= cw || ny >= ch)
						continue;
					const int next = ny * cw + nx;
					if (seen[next] || span[next] <= STEEP_SPAN)
						continue;
					seen[next] = true;
					queue.push_back(next);
				}
		}
		if ((int)group.size() >= MIN_CLIFF_CELLS)
			for (int member : group)
				cliff[member] = true;
	}
	const float mapShare = knownCells > 0 ? (float)steepCells / knownCells : 0.0f;
	std::vector<bool> rock(classCount, false), lowRock(classCount, false);
	int commonRock = -1;
	for (int k = 0; k < classCount; ++k) {
		const float share = cells[k] > 0 ? (float)steepVotes[k] / cells[k] : 0.0f;
		const bool enough = steepVotes[k] >= MIN_ROCK_CELLS;
		rock[k] = enough && steepVotes[k] > flatVotes[k];
		const bool byShare = enough && !rock[k] && share >= ROCK_SHARE_FLOOR && share >= ROCK_SHARE_RATIO * mapShare;
		lowRock[k] = generated && byShare;
		rock[k] = rock[k] || byShare;
		if (rock[k] && (commonRock < 0 || steepVotes[k] > steepVotes[commonRock]))
			commonRock = k;
	}
	std::vector<int> lidSeed((size_t)cw * ch, -1), rockSeed((size_t)cw * ch, -1), steepSeed((size_t)cw * ch, -1);
	for (int y = 0; y < ch; ++y)
		for (int x = 0; x < cw; ++x) {
			const int i = y * cw + x;
			const int k = cellClass[y * width + x];
			const bool known = k >= 0 && k < classCount && classes[k].x > 0;
			if (cliff[i]) {
				steepSeed[i] = 0;
				if (known && rock[k]) rockSeed[i] = k;
			} else if (span[i] < FLAT_SPAN && known && !rock[k]) {
				lidSeed[i] = k;
			}
		}
	std::vector<int> lid, rockOf, zone, unused;
	flood(cw, ch, lidSeed, REACH, lid, unused);
	flood(cw, ch, rockSeed, REACH, rockOf, unused);
	flood(cw, ch, steepSeed, ZONE_FULL + ZONE_FADE, unused, zone);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x) {
			const int cx = x < cw ? x : cw - 1, cy = y < ch ? y : ch - 1;
			const int i = cy * cw + cx;
			unsigned int *texel = &out[((size_t)y * width + x) * 4];
			const int own = cellClass[cy * width + cx];
			const bool ownKnown = own >= 0 && own < classCount && classes[own].x > 0;
			const bool ownLowSlope = ownKnown && lowRock[own] && span[i] >= SHELF_SPAN;
			const int l = ownLowSlope ? own : (ownKnown && !rock[own] ? -1 : lid[i]);
			const int r = ownKnown && rock[own] ? own : (rockOf[i] >= 0 ? rockOf[i] : commonRock);
			if (l >= 0) texel[0] = (unsigned int)classes[l].x | ((unsigned int)classes[l].y << 16);
			if (r >= 0) texel[1] = (unsigned int)classes[r].x | ((unsigned int)classes[r].y << 16);
			texel[2] = (unsigned int)(l >= 0 ? classes[l].tiles & 255 : 0)
				| ((unsigned int)(r >= 0 ? classes[r].tiles & 255 : 0) << 8)
				| ((unsigned int)(pixelsPerCell & 255) << 16)
				| ((unsigned int)(r >= 0 && lowRock[r] ? 1 : 0) << 24);
			int z = 0;
			if (zone[i] >= 0)
				z = zone[i] <= ZONE_FULL ? 255 : 255 * (ZONE_FULL + ZONE_FADE + 1 - zone[i]) / (ZONE_FADE + 1);
			float sum = 0.0f;
			int count = 0;
			for (int ny = cy - 2; ny <= cy + 2; ++ny)
				for (int nx = cx - 2; nx <= cx + 2; ++nx)
					if (nx >= 0 && ny >= 0 && nx < cw && ny < ch) {
						sum += mean[ny * cw + nx];
						++count;
					}
			float convex = (mean[i] - sum / count) / CONVEX_RANGE;
			convex = convex < -1.0f ? -1.0f : (convex > 1.0f ? 1.0f : convex);
			texel[3] = (unsigned int)z | ((unsigned int)TerrainRelief::signedByte(convex) << 8)
				| ((unsigned int)(atlasHeight & 0xffff) << 16);
		}
}

}	// namespace TerrainLedges
