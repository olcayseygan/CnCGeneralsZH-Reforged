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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// TerrainSnow.h: the Snow Cover option's lying snow and the tracks through it.  Header only, so
// test_terrain_snow runs it without a device.
//
// Two textures over the whole height map.  The drifts are made once a map from the cells its author
// painted with snow: how deep it lies and which way its surface leans.  The tracks are one byte a
// texel, UNTOUCHED until something drives there: above it the snow is pressed down, below it thrown up
// into a ridge beside the track.  Falling snow walks every byte back to UNTOUCHED.
//
// Grass under treads (W3DGrassBuffer) keeps its tracks the same way with LEAN_CHANNELS bytes a texel:
// the way the blades lie along x and y, walked back to UNTOUCHED as they stand up again.
//
// What a frame costs goes with what moved, never with the map: the tracks are cut into patches PATCH
// texels a side, only a patch something drove through is walked, no more than a cap of them a call,
// and only a patch that changed is handed on for upload.  Drawing only: nothing here is read by the
// simulation, and the clock is the renderer's.

#pragma once

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <vector>

namespace TerrainSnow
{

const int DRIFT_TEXELS = 2;						// a cell, in the drifts
const int TRACK_TEXELS = 8;						// a cell, in the tracks, halved until the map fits LARGEST_SIDE
const int LARGEST_SIDE = 4096;
const int DEPTH_CHANNELS = 1;					// bytes a texel: snow, how deep
const int LEAN_CHANNELS = 2;					// and grass, which way it lies
const int PATCH = 64;
const int UNTOUCHED = 128;
const int DEEPEST_PRESS = 127;
const int RIDGE = 40;								// how far under UNTOUCHED a ridge stands
const float RIDGE_TEXELS = 2.0f;			// its width beside the track
const float DRIFT_SLOPE_RANGE = 0.5f;	// the lean a full red or green stands for, depths a cell
const float STEEP_FROM = 0.45f;				// a slope snow starts to slide off, and one it does not lie on
const float STEEP_BARE = 1.1f;
const float EDGE_CELLS = 6.0f;				// it thins to nothing toward the height map's edge, where the skirt begins
const int RIM_CELLS = 3;							// how far in from its rim a patch still climbs: a road through it is no trench
const float SHALLOWEST = 0.12f;			// between two drifts, of the deepest: the painted ground looks through
const unsigned char DEEP = 255;				// buildDrifts' two kinds of snow cell
const unsigned char THIN = 110;
const size_t SNOW_MAP_FROM = 200;			// one snow cell in this many: EA left a stray one on a few green maps

inline float clampUnit(float value)
{
	return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

inline float smooth(float from, float to, float value)
{
	const float t = clampUnit((value - from) / (to - from));
	return t * t * (3.0f - 2.0f * t);
}

inline float hashed(int x, int y)
{
	unsigned int h = (unsigned int)x * 0x8da6b343u ^ (unsigned int)y * 0xd8163841u;
	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return (float)(h >> 8) * (1.0f / 16777216.0f);
}

inline float valueNoise(float x, float y)
{
	const float fx = floorf(x), fy = floorf(y);
	const int cx = (int)fx, cy = (int)fy;
	const float tx = smooth(0.0f, 1.0f, x - fx), ty = smooth(0.0f, 1.0f, y - fy);
	const float low = hashed(cx, cy) + (hashed(cx + 1, cy) - hashed(cx, cy)) * tx;
	const float high = hashed(cx, cy + 1) + (hashed(cx + 1, cy + 1) - hashed(cx, cy + 1)) * tx;
	return low + (high - low) * ty;
}

// Wind-laid drifts, 0 to 1: a saw along the wind, a long climb to the crest and a short fall behind it,
// the crest line bent and the drifts let out into level snow by noise, all of it on broad banks.
inline float drift(float cellX, float cellY)
{
	const float CREST_TO_CREST = 7.0f;	// cells
	const float FALL = 0.4f;						// of that; a shorter one turns from a low evening sun and goes black
	const float along = 0.906f * cellX + 0.423f * cellY;
	const float across = -0.423f * cellX + 0.906f * cellY;
	const float phase = along / CREST_TO_CREST + 1.1f * valueNoise(along / 15.0f + 3.3f, across / 9.0f + 7.7f)
		+ 0.35f * valueNoise(along / 5.0f + 9.1f, across / 3.5f + 1.3f);
	const float way = phase - floorf(phase);
	const float saw = way < 1.0f - FALL ? smooth(0.0f, 1.0f - FALL, way) : 1.0f - smooth(1.0f - FALL, 1.0f, way);
	const float height = smooth(0.25f, 0.75f, valueNoise(along / 8.0f + 41.0f, across / 11.0f + 17.0f));
	const float bank = valueNoise(along / 13.0f + 5.1f, across / 19.0f + 23.9f);
	return 0.4f * bank + 0.6f * saw * height;
}

// One value a cell, read between the cells' middles; nought beyond the map.
template <class Value> float between(const std::vector<Value> &cells, int cellsX, int cellsY, float cellX, float cellY)
{
	const float fx = floorf(cellX - 0.5f), fy = floorf(cellY - 0.5f);
	const float tx = cellX - 0.5f - fx, ty = cellY - 0.5f - fy;
	float sum = 0.0f;
	for (int corner = 0; corner < 4; ++corner) {
		const int cx = (int)fx + (corner & 1), cy = (int)fy + (corner >> 1);
		if (cx >= 0 && cy >= 0 && cx < cellsX && cy < cellsY)
			sum += ((corner & 1) ? tx : 1.0f - tx) * ((corner >> 1) ? ty : 1.0f - ty) * cells[(size_t)cy * cellsX + cx];
	}
	return sum;
}

// The painted snow's mean over the cells RIM_CELLS round each one: 1 well inside a patch, half that on its
// rim.  The lean is taken from it, so a patch climbs in from its rim where its cover ends in one cell.
inline std::vector<float> spreadSnow(int cellsX, int cellsY, const std::vector<unsigned char> &snow)
{
	const float share = 1.0f / (2 * RIM_CELLS + 1);
	std::vector<float> rows(snow.size(), 0.0f), spread(snow.size(), 0.0f);
	for (int y = 0; y < cellsY; ++y)
		for (int x = 0; x < cellsX; ++x)
			for (int from = x - RIM_CELLS; from <= x + RIM_CELLS; ++from)
				if (from >= 0 && from < cellsX)
					rows[(size_t)y * cellsX + x] += share * snow[(size_t)y * cellsX + from] / DEEP;
	for (int y = 0; y < cellsY; ++y)
		for (int from = y - RIM_CELLS; from <= y + RIM_CELLS; ++from)
			if (from >= 0 && from < cellsY)
				for (int x = 0; x < cellsX; ++x)
					spread[(size_t)y * cellsX + x] += share * rows[(size_t)from * cellsX + x];
	return spread;
}

// The lying snow, RGBA8 a texel: red and green its lean along x and y (128 level), blue its depth.
// heights is cellsX by cellsY bytes, slopePerByte what one byte between neighbours adds to the slope,
// snow one byte a cell: DEEP where the ground is painted snow, THIN where snow is one thing among others
// in the painting, nought elsewhere.  False on a map with too little of it to pay for (SNOW_MAP_FROM).
inline bool buildDrifts(int cellsX, int cellsY, const unsigned char *heights, float slopePerByte,
	const std::vector<unsigned char> &snow, std::vector<unsigned char> &drifts, int &width, int &height)
{
	const size_t bare = std::count(snow.begin(), snow.end(), (unsigned char)0);
	if ((snow.size() - bare) * SNOW_MAP_FROM <= snow.size())
		return false;
	width = cellsX * DRIFT_TEXELS;
	height = cellsY * DRIFT_TEXELS;
	const std::vector<float> spread = spreadSnow(cellsX, cellsY, snow);
	std::vector<float> depth((size_t)width * height, 0.0f), surface((size_t)width * height, 0.0f);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x) {
			const float cellX = (x + 0.5f) / DRIFT_TEXELS, cellY = (y + 0.5f) / DRIFT_TEXELS;
			const float mound = between(spread, cellsX, cellsY, cellX, cellY);
			if (mound <= 0.0f)
				continue;
			// the painted cells' own share round the point, so a patch ends in a soft line
			const float share = between(snow, cellsX, cellsY, cellX, cellY) / DEEP;
			const int hx = (int)cellX < cellsX - 1 ? (int)cellX : cellsX - 2;
			const int hy = (int)cellY < cellsY - 1 ? (int)cellY : cellsY - 2;
			const unsigned char *at = heights + (size_t)hy * cellsX + hx;
			const float riseX = (float)(at[1] - at[0]) * slopePerByte;
			const float riseY = (float)(at[cellsX] - at[0]) * slopePerByte;
			const float lies = 1.0f - smooth(STEEP_FROM, STEEP_BARE, sqrtf(riseX * riseX + riseY * riseY));
			const float nearestX = cellX < cellsX - cellX ? cellX : cellsX - cellX;
			const float nearestY = cellY < cellsY - cellY ? cellY : cellsY - cellY;
			const float inside = smooth(1.0f, EDGE_CELLS, nearestX < nearestY ? nearestX : nearestY);
			const float blown = drift(cellX, cellY);
			// the patch's rim breaks up with the drifts: a deep one reaches out, a shallow one draws back
			const float rim = share > 0.0f ? smooth(0.25f, 0.75f, share + 0.5f * (blown - 0.5f)) : 0.0f;
			const float laid = lies * inside * (SHALLOWEST + (1.0f - SHALLOWEST) * blown);
			depth[(size_t)y * width + x] = rim * laid;
			surface[(size_t)y * width + x] = mound * laid;
		}
	drifts.assign((size_t)width * height * 4, 255);
	const float leanScale = 0.5f * DRIFT_TEXELS / DRIFT_SLOPE_RANGE * 127.0f;
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x) {
			const size_t row = (size_t)y * width;
			const float west = surface[row + (x > 0 ? x - 1 : 0)], east = surface[row + (x < width - 1 ? x + 1 : x)];
			const float south = surface[(size_t)(y > 0 ? y - 1 : 0) * width + x];
			const float north = surface[(size_t)(y < height - 1 ? y + 1 : y) * width + x];
			const float lean[2] = { (east - west) * leanScale, (north - south) * leanScale };
			unsigned char *out = &drifts[(row + x) * 4];
			for (int axis = 0; axis < 2; ++axis)
				out[axis] = (unsigned char)(128.5f + (lean[axis] < -127.0f ? -127.0f : (lean[axis] > 127.0f ? 127.0f : lean[axis])));
			out[2] = (unsigned char)(depth[row + x] * 255.0f + 0.5f);
		}
	return true;
}

class Tracks
{
public:
	Tracks() : m_width(0), m_height(0), m_patchesX(0), m_perCell(0), m_channels(DEPTH_CHANNELS), m_next(0), m_sent(0) {}

	void reset(int cellsX, int cellsY, int channels = DEPTH_CHANNELS)
	{
		m_channels = channels;
		m_perCell = TRACK_TEXELS;
		while (m_perCell > 1 && (cellsX * m_perCell > LARGEST_SIDE || cellsY * m_perCell > LARGEST_SIDE))
			m_perCell /= 2;
		m_width = cellsX * m_perCell;
		m_height = cellsY * m_perCell;
		m_patchesX = (m_width + PATCH - 1) / PATCH;
		m_texels.assign((size_t)m_width * m_height * m_channels, (unsigned char)UNTOUCHED);
		m_patches.assign((size_t)m_patchesX * bands(), Patch());
		m_opened.assign(bands(), std::vector<int>());
		m_driven.clear();
		m_closed.clear();
		m_next = 0;
		m_sent = 0;
	}

	void clear()
	{
		*this = Tracks();
	}

	bool empty() const { return m_texels.empty(); }
	int width() const { return m_width; }
	int height() const { return m_height; }
	const unsigned char *texels() const { return m_texels.data(); }
	const unsigned char *texelsAt(int x, int y) const { return &m_texels[((size_t)y * m_width + x) * m_channels]; }
	unsigned char at(int x, int y, int channel = 0) const { return texelsAt(x, y)[channel]; }
	size_t drivenPatches() const { return m_driven.size(); }
	/// every texel UNTOUCHED, and the card told so
	bool isQuiet() const { return m_driven.empty() && m_closed.empty(); }

	// One tread or wheel from a to b, in cells, halfWidth cells either side of its middle line and as deep
	// as weight says, 1 to the bottom.
	struct Press
	{
		float ax, ay, bx, by;
		float halfWidth;
		float weight;
	};

	void press(float ax, float ay, float bx, float by, float halfWidth, unsigned int now, float weight = 1.0f)
	{
		const Press one = { ax, ay, bx, by, halfWidth, weight };
		for (int band = 0; band < bands(); ++band)
			pressBand(&one, 1, band, now);
		joinBands();
	}

	// Many at once: a band is one row of patches and writes nothing of another's, so the bands go to
	// jobs side by side, and every texel still meets the presses in their order.  joinBands() after them.
	int bands() const { return (m_height + PATCH - 1) / PATCH; }

	void pressBand(const Press *presses, size_t count, int band, unsigned int now)
	{
		for (size_t index = 0; index < count; ++index)
			pressRows(presses[index], band, now);
	}

	void joinBands()
	{
		for (std::vector<int> &opened : m_opened) {
			m_driven.insert(m_driven.end(), opened.begin(), opened.end());
			opened.clear();
		}
	}

	// The snow that fell since each driven patch was last walked: one step back to UNTOUCHED every
	// stepMs.  No more than cap patches a call; the ones left over catch up on their turn.
	void fall(unsigned int now, unsigned int stepMs, int cap)
	{
		int visits = (int)m_driven.size() < cap ? (int)m_driven.size() : cap;
		while (visits-- > 0 && !m_driven.empty()) {
			if (m_next >= m_driven.size())
				m_next = 0;
			Patch &patch = m_patches[m_driven[m_next]];
			const unsigned int steps = (now - patch.fallenTo) / stepMs;
			if (steps == 0) {
				++m_next;
				continue;
			}
			patch.fallenTo += steps * stepMs;
			patch.changed = true;
			if (walk(m_driven[m_next], steps < 255 ? (int)steps : 255)) {
				++m_next;
				continue;
			}
			patch.driven = false;
			m_closed.push_back(m_driven[m_next]);
			m_driven[m_next] = m_driven.back();
			m_driven.pop_back();
		}
	}

	// Hands every changed patch to upload(x, y, width, height) once, no more than cap a call; the next
	// call goes on where this one stopped, so a big battle's newest tracks do not wait behind its oldest.
	template <class Upload> void send(Upload upload, int cap)
	{
		for (size_t visits = m_driven.size(); visits > 0 && cap > 0; --visits) {
			if (m_sent >= m_driven.size())
				m_sent = 0;
			cap -= sendOne(m_driven[m_sent++], upload);
		}
		while (!m_closed.empty() && cap > 0) {
			cap -= sendOne(m_closed.back(), upload);
			m_closed.pop_back();
		}
	}

private:
	struct Patch
	{
		Patch() : fallenTo(0), driven(false), changed(false) {}
		unsigned int fallenTo;
		bool driven;
		bool changed;
	};

	static int clampTo(int at, int side)
	{
		return at < 0 ? 0 : (at >= side ? side - 1 : at);
	}

	// The rows of the press that lie in the band.
	void pressRows(const Press &press, int band, unsigned int now)
	{
		const float scale = (float)m_perCell;
		const float half = press.halfWidth * scale;
		const float reach = half + 0.5f + RIDGE_TEXELS;
		const float ay = press.ay * scale, by = press.by * scale;
		const int firstRow = band * PATCH;
		const int fromY = (std::max)(clampTo((int)floorf((ay < by ? ay : by) - reach), m_height), firstRow);
		const int toY = (std::min)(clampTo((int)ceilf((ay > by ? ay : by) + reach), m_height), firstRow + PATCH - 1);
		if (fromY > toY)
			return;
		const float ax = press.ax * scale, bx = press.bx * scale;
		const int fromX = clampTo((int)floorf((ax < bx ? ax : bx) - reach), m_width);
		const int toX = clampTo((int)ceilf((ax > bx ? ax : bx) + reach), m_width);
		const float wayX = bx - ax, wayY = by - ay;
		const float length2 = wayX * wayX + wayY * wayY;
		for (int y = fromY; y <= toY; ++y)
			for (int x = fromX; x <= toX; ++x) {
				const float px = x + 0.5f - ax, py = y + 0.5f - ay;
				const float t = length2 > 0.0f ? clampUnit((px * wayX + py * wayY) / length2) : 0.0f;
				const float dx = px - wayX * t, dy = py - wayY * t;
				const float away2 = dx * dx + dy * dy;
				if (away2 >= reach * reach)
					continue;
				const float off = sqrtf(away2) - half;
				unsigned char *texel = &m_texels[((size_t)y * m_width + x) * m_channels];
				const bool changed = m_channels == LEAN_CHANNELS ? layOver(press, off, texel) : pressDown(press, off, *texel);
				if (changed)
					touch(band * m_patchesX + x / PATCH, band, now);
			}
	}

	// off is how far past the track's edge the texel lies, in texels.
	static bool pressDown(const Press &press, float off, unsigned char &texel)
	{
		if (off < 0.5f) {
			const int pressed = UNTOUCHED + (int)(DEEPEST_PRESS * press.weight * clampUnit(0.5f - off));
			if (pressed <= texel)
				return false;
			texel = (unsigned char)pressed;
			return true;
		}
		// a ridge never fills a track that is already there
		const int thrown = UNTOUCHED - (int)(RIDGE * press.weight * (1.0f - (off - 0.5f) / RIDGE_TEXELS));
		if (texel > UNTOUCHED || thrown >= texel)
			return false;
		texel = (unsigned char)thrown;
		return true;
	}

	// Grass lies the way the tread went.  The longer of its two channels says how flat, so whichever way
	// it lies it is up again after as many steps; what lies flatter already keeps its way.
	static bool layOver(const Press &press, float off, unsigned char *texel)
	{
		const float wayX = press.bx - press.ax, wayY = press.by - press.ay;
		const float longer = (std::max)(fabsf(wayX), fabsf(wayY));
		const int flat = (int)(DEEPEST_PRESS * press.weight * clampUnit(0.5f - off));
		const int lying = (std::max)(abs(texel[0] - UNTOUCHED), abs(texel[1] - UNTOUCHED));
		if (longer <= 0.0f || flat <= 0 || flat < lying)
			return false;
		const unsigned char alongX = (unsigned char)(UNTOUCHED + (int)(flat * wayX / longer));
		const unsigned char alongY = (unsigned char)(UNTOUCHED + (int)(flat * wayY / longer));
		if (texel[0] == alongX && texel[1] == alongY)
			return false;
		texel[0] = alongX;
		texel[1] = alongY;
		return true;
	}

	void touch(int index, int band, unsigned int now)
	{
		Patch &patch = m_patches[index];
		patch.changed = true;
		if (patch.driven)
			return;
		patch.driven = true;
		patch.fallenTo = now;
		m_opened[band].push_back(index);
	}

	// true while a texel of the patch is still off UNTOUCHED
	bool walk(int index, int steps)
	{
		const int fromX = (index % m_patchesX) * PATCH, fromY = (index / m_patchesX) * PATCH;
		const int toX = fromX + PATCH < m_width ? fromX + PATCH : m_width;
		const int toY = fromY + PATCH < m_height ? fromY + PATCH : m_height;
		int off = 0;
		for (int y = fromY; y < toY; ++y) {
			unsigned char *row = &m_texels[(size_t)y * m_width * m_channels];
			for (int x = fromX * m_channels; x < toX * m_channels; ++x) {
				const int from = row[x] - UNTOUCHED;
				const int left = from > steps ? from - steps : (from < -steps ? from + steps : 0);
				row[x] = (unsigned char)(UNTOUCHED + left);
				off |= left;
			}
		}
		return off != 0;
	}

	template <class Upload> int sendOne(int index, Upload &upload)
	{
		Patch &patch = m_patches[index];
		if (!patch.changed)
			return 0;
		patch.changed = false;
		const int x = (index % m_patchesX) * PATCH, y = (index / m_patchesX) * PATCH;
		upload(x, y, x + PATCH < m_width ? PATCH : m_width - x, y + PATCH < m_height ? PATCH : m_height - y);
		return 1;
	}

	int m_width;
	int m_height;
	int m_patchesX;
	int m_perCell;
	int m_channels;
	size_t m_next;		// where fall and send go on, both in m_driven
	size_t m_sent;
	std::vector<unsigned char> m_texels;
	std::vector<Patch> m_patches;
	std::vector<int> m_driven;	// patches with a track in them
	std::vector<std::vector<int>> m_opened;	// a band each: patches its presses drove into first, until joinBands
	std::vector<int> m_closed;	// patches just snowed shut, still owed their last upload
};

}	// namespace TerrainSnow
