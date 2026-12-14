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

// CloudShadowBake.h: the cloud shadow's texture, large cloud bodies instead of EA's small blobs.
//
// EA's TSCloudMed is 128 texels laid over 315 world units, blobs a few dozen units across, and
// however it was laid out (a grid, then scattered copies of it) the ground read as the same small
// clouds. bodies() makes the shape itself: a soft fractal value noise on a torus, SIDE texels laid
// over TILES retail tiles (5040 world units, wider than any view), whose largest octave is five
// cells of about a thousand units. Where the noise is low the ground is clear, where it is high a
// body's full shade, and between them a smooth ramp, so a body is a few hundred to a thousand
// units across with a ragged, soft edge from the finer octaves. Only the colour comes from EA's
// file: a body's core is the retail tile's 99th percentile shade, channel by channel, so the
// shadow has the tint and the darkness the game always had, and nothing of EA's texels is laid out.
//
// Everything is integer arithmetic on a fixed seed, so every machine and every compiler bakes the
// same bytes; the DXT1 decode is here for the same reason (D3DX's and PosixImageOps' would each
// round their own way). Pixels are four bytes in the order they were given, A8R8G8B8's B, G, R, A
// in the game. Nothing here knows the engine: test_cloud_shadow_bake includes it bare.

#pragma once

#ifndef CLOUD_SHADOW_BAKE_H
#define CLOUD_SHADOW_BAKE_H

#include <stddef.h>
#include <vector>

namespace CloudShadowBake {

// The texture's side in texels and how many retail tiles it is laid over: a texel is about five
// world units, which a shadow this soft does not need finer, and it repeats every 5040.
enum { SIDE = 1024, TILES = 16 };

// The noise between COVER_FROM and COVER_FULL, as percentiles of its own spread, ramps from clear
// ground to a body's full shade: about a third of the ground is a body, a third clear.
enum { COVER_FROM = 36, COVER_FULL = 90 };

// The retail tile's shade (255 less the texel) at this percentile is a body's core.
enum { PEAK = 99 };

// Mip 0 of a DXT1 .dds, as B, G, R, A bytes a pixel, rows top down. False for anything else.
inline bool decodeDXT1(const unsigned char *file, size_t size, int &width, int &height,
	std::vector<unsigned char> &pixels)
{
	if (file == NULL || size < 128 || file[0] != 'D' || file[1] != 'D' || file[2] != 'S' || file[3] != ' ')
		return false;
	if (file[84] != 'D' || file[85] != 'X' || file[86] != 'T' || file[87] != '1')
		return false;
	height = (int)(file[12] | (file[13] << 8) | (file[14] << 16) | ((unsigned)file[15] << 24));
	width = (int)(file[16] | (file[17] << 8) | (file[18] << 16) | ((unsigned)file[19] << 24));
	if (width <= 0 || height <= 0 || (width & 3) || (height & 3) || width > 4096 || height > 4096)
		return false;
	const int blocksWide = width / 4, blocksHigh = height / 4;
	if (size < 128 + (size_t)blocksWide * blocksHigh * 8)
		return false;

	pixels.assign((size_t)width * height * 4, 0);
	const unsigned char *block = file + 128;
	for (int by = 0; by < blocksHigh; ++by)
		for (int bx = 0; bx < blocksWide; ++bx, block += 8)
		{
			const unsigned c[2] = { (unsigned)(block[0] | (block[1] << 8)), (unsigned)(block[2] | (block[3] << 8)) };
			unsigned char colour[4][4];
			for (int i = 0; i < 2; ++i)
			{
				const unsigned r = (c[i] >> 11) & 31, g = (c[i] >> 5) & 63, b = c[i] & 31;
				colour[i][0] = (unsigned char)((b << 3) | (b >> 2));
				colour[i][1] = (unsigned char)((g << 2) | (g >> 4));
				colour[i][2] = (unsigned char)((r << 3) | (r >> 2));
				colour[i][3] = 255;
			}
			for (int ch = 0; ch < 3; ++ch)
			{
				if (c[0] > c[1])
				{
					colour[2][ch] = (unsigned char)((2 * colour[0][ch] + colour[1][ch]) / 3);
					colour[3][ch] = (unsigned char)((colour[0][ch] + 2 * colour[1][ch]) / 3);
				}
				else
				{
					colour[2][ch] = (unsigned char)((colour[0][ch] + colour[1][ch]) / 2);
					colour[3][ch] = 0;
				}
			}
			colour[2][3] = 255;
			colour[3][3] = (unsigned char)(c[0] > c[1] ? 255 : 0);

			for (int y = 0; y < 4; ++y)
			{
				const unsigned row = block[4 + y];
				for (int x = 0; x < 4; ++x)
				{
					const unsigned char *from = colour[(row >> (2 * x)) & 3];
					unsigned char *to = &pixels[((size_t)(by * 4 + y) * width + bx * 4 + x) * 4];
					to[0] = from[0]; to[1] = from[1]; to[2] = from[2]; to[3] = from[3];
				}
			}
		}
	return true;
}

// A 32 bit hash of a few integers; the bake's only source of chance.
inline unsigned hash(unsigned a, unsigned b, unsigned c)
{
	unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
	h ^= h >> 16; h *= 0x7FEB352Du;
	h ^= h >> 15; h *= 0x846CA68Bu;
	h ^= h >> 16;
	return h;
}

// The source tiled side by side, unchanged: Classic's texture, and EA's.
inline void tile(const unsigned char *source, int sourceWidth, int sourceHeight,
	unsigned char *dest, int destSide, int destPitch)
{
	for (int y = 0; y < destSide; ++y)
		for (int x = 0; x < destSide; ++x)
		{
			const unsigned char *from = source + ((size_t)(y % sourceHeight) * sourceWidth + (x % sourceWidth)) * 4;
			unsigned char *to = dest + (size_t)y * destPitch + x * 4;
			to[0] = from[0]; to[1] = from[1]; to[2] = from[2]; to[3] = from[3];
		}
}

// Smoothstep in 16.16: f and the result in [0, 65536].
inline long long fade(long long f)
{
	return (f * f * (3 * 65536 - 2 * f)) >> 32;
}

// Smooth value noise on a torus of `side` texels with `cells` lattice cells a side, any count, in
// [0, 65535].
inline long long valueNoise(int x, int y, int side, int cells, unsigned seed)
{
	const long long px = (long long)x * cells, py = (long long)y * cells;
	const unsigned ix = (unsigned)(px / side), iy = (unsigned)(py / side);
	const unsigned jx = (ix + 1) % (unsigned)cells, jy = (iy + 1) % (unsigned)cells;
	const long long fx = fade((px % side) * 65536 / side);
	const long long fy = fade((py % side) * 65536 / side);
	const long long a = hash(ix, iy, seed) & 0xFFFF;
	const long long b = hash(jx, iy, seed) & 0xFFFF;
	const long long c = hash(ix, jy, seed) & 0xFFFF;
	const long long d = hash(jx, jy, seed) & 0xFFFF;
	const long long top = a + (((b - a) * fx) >> 16);
	const long long bottom = c + (((d - c) * fx) >> 16);
	return top + (((bottom - top) * fy) >> 16);
}

// The octaves, cells across the texture, each weighted half the one before. Odd counts sharing no
// factor, so no two octaves put a cell edge in the same place and one's grid hides under the next.
enum { OCTAVES = 6 };
inline int octaveCells(int octave)
{
	static const int cells[OCTAVES] = { 5, 11, 23, 47, 97, 199 };
	return cells[octave];
}

// The value at `percent` of a histogram of `count` entries.
inline int percentile(const std::vector<unsigned> &histogram, long long count, int percent)
{
	const long long want = count * percent / 100;
	long long seen = 0;
	for (size_t i = 0; i < histogram.size(); ++i)
	{
		seen += histogram[i];
		if (seen > want)
			return (int)i;
	}
	return (int)histogram.size() - 1;
}

// The cloud bodies, side texels a side, wrapping at their edges, tinted by the source (a decoded
// retail tile, B, G, R, A). pitch is in bytes.
inline void bodies(const unsigned char *source, int sourceWidth, int sourceHeight,
	unsigned char *dest, int side, int pitch, unsigned seed = 0x434C4F55u)
{
	int peak[3];
	const long long sourceCount = (long long)sourceWidth * sourceHeight;
	for (int ch = 0; ch < 3; ++ch)
	{
		std::vector<unsigned> histogram(256, 0);
		for (long long i = 0; i < sourceCount; ++i)
			++histogram[255 - source[i * 4 + ch]];
		peak[ch] = percentile(histogram, sourceCount, PEAK);
	}

	// valueNoise texel by texel, with what it works out per lattice point and per column taken once:
	// the same integers, a tenth of the time (the bake held a map's load still for a third of a second).
	// The texture is square, so a row's lattice step is a column's.
	std::vector<long long> lattice[OCTAVES];
	std::vector<unsigned> lower[OCTAVES], upper[OCTAVES];
	std::vector<long long> blend[OCTAVES];
	long long weights = 0;
	for (int octave = 0; octave < OCTAVES; ++octave)
	{
		const int cells = octaveCells(octave);
		lattice[octave].resize((size_t)cells * cells);
		for (int j = 0; j < cells; ++j)
			for (int i = 0; i < cells; ++i)
				lattice[octave][(size_t)j * cells + i] = hash((unsigned)i, (unsigned)j, seed + octave) & 0xFFFF;
		lower[octave].resize(side);
		upper[octave].resize(side);
		blend[octave].resize(side);
		for (int t = 0; t < side; ++t)
		{
			const long long p = (long long)t * cells;
			lower[octave][t] = (unsigned)(p / side);
			upper[octave][t] = (lower[octave][t] + 1) % (unsigned)cells;
			blend[octave][t] = fade((p % side) * 65536 / side);
		}
		weights += 32 >> octave;
	}

	std::vector<unsigned short> noise((size_t)side * side);
	std::vector<unsigned> histogram(65536, 0);
	for (int y = 0; y < side; ++y)
		for (int x = 0; x < side; ++x)
		{
			long long sum = 0;
			for (int octave = 0; octave < OCTAVES; ++octave)
			{
				const size_t cells = (size_t)octaveCells(octave);
				const long long *rowNear = &lattice[octave][lower[octave][y] * cells];
				const long long *rowFar = &lattice[octave][upper[octave][y] * cells];
				const unsigned ix = lower[octave][x], jx = upper[octave][x];
				const long long fx = blend[octave][x], fy = blend[octave][y];
				const long long top = rowNear[ix] + (((rowNear[jx] - rowNear[ix]) * fx) >> 16);
				const long long bottom = rowFar[ix] + (((rowFar[jx] - rowFar[ix]) * fx) >> 16);
				sum += (long long)(32 >> octave) * (top + (((bottom - top) * fy) >> 16));
			}
			const unsigned short v = (unsigned short)(sum / weights);
			noise[(size_t)y * side + x] = v;
			++histogram[v];
		}

	const long long count = (long long)side * side;
	const long long from = percentile(histogram, count, COVER_FROM);
	long long full = percentile(histogram, count, COVER_FULL);
	if (full <= from)
		full = from + 1;
	for (int y = 0; y < side; ++y)
		for (int x = 0; x < side; ++x)
		{
			long long t = ((long long)noise[(size_t)y * side + x] - from) * 65536 / (full - from);
			t = t < 0 ? 0 : (t > 65536 ? 65536 : t);
			const long long density = fade(t);
			unsigned char *to = dest + (size_t)y * pitch + x * 4;
			for (int ch = 0; ch < 3; ++ch)
				to[ch] = (unsigned char)(255 - ((density * peak[ch] + 32768) >> 16));
			to[3] = 255;
		}
}

}	// namespace CloudShadowBake

#endif	// CLOUD_SHADOW_BAKE_H
