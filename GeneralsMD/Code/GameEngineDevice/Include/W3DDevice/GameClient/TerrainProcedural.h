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

#pragma once

#include <ctype.h>
#include <math.h>
#include <string.h>
#include <vector>

namespace TerrainProcedural
{

enum MaterialKind
{
	MATERIAL_NONE = 0,
	MATERIAL_GRASS = 1,
	MATERIAL_DIRT = 2,
	MATERIAL_SAND = 3,
	MATERIAL_SNOW = 4,
	MATERIAL_ROCK = 5,
	MATERIAL_CONCRETE = 6,
	MATERIAL_COBBLE = 7,
	MATERIAL_WOOD = 8
};

const int ATLAS_BORDER = 4;
const int MAP_DOWNSCALE = 4;
const int MAX_MATERIAL_SLOTS = 256;
const int PALETTE_COLS = 4;
const int PALETTE_FLOATS_PER_SLOT = PALETTE_COLS * 4;
const int HISTOGRAM_BINS = 64;
const float LUMA_RED = 0.299f;
const float LUMA_GREEN = 0.587f;
const float LUMA_BLUE = 0.114f;
const float DARK_BAND_LO = 0.10f;
const float DARK_BAND_HI = 0.28f;
const float MID_BAND_LO = 0.42f;
const float MID_BAND_HI = 0.62f;
const float LIGHT_BAND_LO = 0.74f;
const float LIGHT_BAND_HI = 0.92f;
const float DRY_RED_RATIO = 0.92f;
const float DRY_MIN = 0.10f;
const float DRY_MAX = 0.45f;
const float CONTRAST_MIN = 0.06f;
const float CONTRAST_MAX = 0.35f;
const float SOIL_FALLBACK_R = 0.86f;
const float SOIL_FALLBACK_G = 0.76f;
const float SOIL_FALLBACK_B = 0.56f;
const float SOIL_BLEND_REAL = 0.55f;

struct Region
{
	int x;
	int y;
	int size;
	MaterialKind kind;
};

inline bool nameContainsInsensitive(const char *haystack, const char *needle)
{
	if (haystack == NULL || needle == NULL || needle[0] == '\0') {
		return false;
	}
	for (const char *h = haystack; *h != '\0'; ++h) {
		const char *a = h;
		const char *b = needle;
		while (*a != '\0' && *b != '\0'
				&& tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
			++a;
			++b;
		}
		if (*b == '\0') {
			return true;
		}
	}
	return false;
}

inline bool isGrassKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "grass")
		|| nameContainsInsensitive(name, "meadow")
		|| nameContainsInsensitive(name, "turf")
		|| nameContainsInsensitive(name, "lawn")
		|| nameContainsInsensitive(name, "clover")
		|| nameContainsInsensitive(name, "moss")
		|| nameContainsInsensitive(name, "pasture");
}

inline bool isDirtKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "dirt")
		|| nameContainsInsensitive(name, "mud")
		|| nameContainsInsensitive(name, "earth")
		|| nameContainsInsensitive(name, "soil")
		|| nameContainsInsensitive(name, "clay")
		|| nameContainsInsensitive(name, "gravel");
}

inline bool isSandKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "sand")
		|| nameContainsInsensitive(name, "desert")
		|| nameContainsInsensitive(name, "dune")
		|| nameContainsInsensitive(name, "beach");
}

inline bool isSnowKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "snow")
		|| nameContainsInsensitive(name, "ice")
		|| nameContainsInsensitive(name, "frost")
		|| nameContainsInsensitive(name, "glacier");
}

inline bool isRockKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "rock")
		|| nameContainsInsensitive(name, "cliff")
		|| nameContainsInsensitive(name, "stone")
		|| nameContainsInsensitive(name, "slate")
		|| nameContainsInsensitive(name, "granite")
		|| nameContainsInsensitive(name, "mountain");
}

inline bool isConcreteKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "concrete")
		|| nameContainsInsensitive(name, "asphalt")
		|| nameContainsInsensitive(name, "tarmac")
		|| nameContainsInsensitive(name, "runway")
		|| nameContainsInsensitive(name, "cement")
		|| nameContainsInsensitive(name, "pave");
}

inline bool isCobbleKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "cobble")
		|| nameContainsInsensitive(name, "brick")
		|| nameContainsInsensitive(name, "tile")
		|| nameContainsInsensitive(name, "plaza")
		|| nameContainsInsensitive(name, "courtyard");
}

inline bool isWoodKeywordName(const char *name)
{
	return nameContainsInsensitive(name, "wood")
		|| nameContainsInsensitive(name, "plank")
		|| nameContainsInsensitive(name, "deck")
		|| nameContainsInsensitive(name, "dock")
		|| nameContainsInsensitive(name, "timber");
}

inline bool isDirtRoadName(const char *name)
{
	return nameContainsInsensitive(name, "dirt")
		|| nameContainsInsensitive(name, "mud")
		|| nameContainsInsensitive(name, "trail")
		|| nameContainsInsensitive(name, "track")
		|| nameContainsInsensitive(name, "sand")
		|| nameContainsInsensitive(name, "path")
		|| nameContainsInsensitive(name, "gravel")
		|| nameContainsInsensitive(name, "country");
}

inline bool isExcludedProceduralName(const char *name)
{
	return nameContainsInsensitive(name, "cobble")
		|| nameContainsInsensitive(name, "brick")
		|| nameContainsInsensitive(name, "pave")
		|| nameContainsInsensitive(name, "asphalt")
		|| nameContainsInsensitive(name, "concrete")
		|| nameContainsInsensitive(name, "road")
		|| nameContainsInsensitive(name, "tile")
		|| nameContainsInsensitive(name, "wood");
}

inline bool isExcludedGrassName(const char *name)
{
	return isExcludedProceduralName(name)
		|| nameContainsInsensitive(name, "cliff")
		|| nameContainsInsensitive(name, "rock")
		|| nameContainsInsensitive(name, "snow")
		|| nameContainsInsensitive(name, "sand")
		|| nameContainsInsensitive(name, "mud");
}

inline float clampFloat(float value, float lo, float hi)
{
	return value < lo ? lo : (value > hi ? hi : value);
}

inline void sampleBand(const float *binR, const float *binG, const float *binB,
	const int *binCount, int totalCount, float loFrac, float hiFrac,
	float &outR, float &outG, float &outB)
{
	const float loTarget = loFrac * (float)totalCount;
	const float hiTarget = hiFrac * (float)totalCount;
	float sumR = 0.0f;
	float sumG = 0.0f;
	float sumB = 0.0f;
	int count = 0;
	int accum = 0;
	for (int b = 0; b < HISTOGRAM_BINS; ++b) {
		const int next = accum + binCount[b];
		if ((float)next >= loTarget && (float)accum <= hiTarget && binCount[b] > 0) {
			sumR += binR[b];
			sumG += binG[b];
			sumB += binB[b];
			count += binCount[b];
		}
		accum = next;
	}
	if (count > 0) {
		const float inv = 1.0f / (float)count;
		outR = sumR * inv;
		outG = sumG * inv;
		outB = sumB * inv;
	}
}

inline void readTexel(const unsigned char *atlas, int pitch, bool fullColour, int x, int y,
	float &r, float &g, float &b)
{
	const unsigned char *row = atlas + (size_t)y * pitch;
	if (fullColour) {
		const unsigned char *texel = row + (size_t)x * 4;
		b = texel[0] * (1.0f / 255.0f);
		g = texel[1] * (1.0f / 255.0f);
		r = texel[2] * (1.0f / 255.0f);
	} else {
		const unsigned short texel = (unsigned short)(row[x * 2] | (row[x * 2 + 1] << 8));
		r = ((texel >> 10) & 31) * (1.0f / 31.0f);
		g = ((texel >> 5) & 31) * (1.0f / 31.0f);
		b = (texel & 31) * (1.0f / 31.0f);
	}
}

// Painted snow: a bright, nearly grey or lilac texel.  The shader's terrain_painted_snow is the same
// test with soft edges; a grass or dirt tile holding some lets it through over the procedural ground.
inline bool isPaintedSnow(float r, float g, float b)
{
	const float hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
	const float lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
	const float sat = hi > 0.001f ? (hi - lo) / hi : 0.0f;
	const float luma = LUMA_RED * r + LUMA_GREEN * g + LUMA_BLUE * b;
	return luma > 0.57f && sat < 0.24f && b > r * 0.80f;
}

// The share of a square of atlas texels that are not painted snow, 0 to 255, every second texel each
// way: the grass and soil a snow tile lets show.  One byte a map cell, read bilinear, tells a cell's
// green patch how its neighbours' compares, so a patch that ends on a cell's edge can fray out before it.
inline unsigned char greenShare(const unsigned char *atlas, int pitch, bool fullColour, int x0, int y0, int size)
{
	int green = 0;
	int count = 0;
	for (int y = y0; y < y0 + size; y += 2) {
		for (int x = x0; x < x0 + size; x += 2) {
			float r, g, b;
			readTexel(atlas, pitch, fullColour, x, y, r, g, b);
			if (!isPaintedSnow(r, g, b)) {
				green++;
			}
			count++;
		}
	}
	return count > 0 ? (unsigned char)((green * 255 + count / 2) / count) : 0;
}

// The share of a region's texels that are painted snow, and their mean colour (left alone when none).
inline float paintedSnowCoverage(const unsigned char *atlas, int pitch, bool fullColour, const Region &region,
	float *meanOut = NULL)
{
	const int n = region.size;
	if (n <= 0) {
		return 0.0f;
	}
	int snowy = 0;
	float sumR = 0.0f, sumG = 0.0f, sumB = 0.0f;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			float r, g, b;
			readTexel(atlas, pitch, fullColour, region.x + x, region.y + y, r, g, b);
			if (isPaintedSnow(r, g, b)) {
				++snowy;
				sumR += r;
				sumG += g;
				sumB += b;
			}
		}
	}
	if (meanOut != NULL && snowy > 0) {
		meanOut[0] = sumR / (float)snowy;
		meanOut[1] = sumG / (float)snowy;
		meanOut[2] = sumB / (float)snowy;
	}
	return (float)snowy / (float)(n * n);
}

const float SNOW_COVERAGE_MIN = 0.02f;
const float SNOW_COVERAGE_PALETTE_MAX = 0.85f;

inline void extractGrassPalette(const unsigned char *atlas, int pitch, bool fullColour,
	const Region &region, bool mapHasSnow, float *slotOut)
{
	// A grass or dirt tile with painted snow keeps that snow (the shader lets it through), so its
	// palette is taken from the rest of the painting: counted in, the snow paled the grass to olive.
	// Only on a map with a snow class: pale beige dirt and pale grey grass pass the same colour test.
	const bool groundKind = mapHasSnow && (region.kind == MATERIAL_GRASS || region.kind == MATERIAL_DIRT);
	const float snowCoverage = groundKind ? paintedSnowCoverage(atlas, pitch, fullColour, region) : 0.0f;
	const bool skipSnow = snowCoverage >= SNOW_COVERAGE_MIN && snowCoverage < SNOW_COVERAGE_PALETTE_MAX;
	float binR[HISTOGRAM_BINS];
	float binG[HISTOGRAM_BINS];
	float binB[HISTOGRAM_BINS];
	int binCount[HISTOGRAM_BINS];
	memset(binR, 0, sizeof(binR));
	memset(binG, 0, sizeof(binG));
	memset(binB, 0, sizeof(binB));
	memset(binCount, 0, sizeof(binCount));
	float totalR = 0.0f;
	float totalG = 0.0f;
	float totalB = 0.0f;
	float warmR = 0.0f;
	float warmG = 0.0f;
	float warmB = 0.0f;
	int warmCount = 0;
	int dryCount = 0;
	const int n = region.size;
	int totalCount = 0;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			float r, g, b;
			readTexel(atlas, pitch, fullColour, region.x + x, region.y + y, r, g, b);
			if (skipSnow && isPaintedSnow(r, g, b)) {
				continue;
			}
			++totalCount;
			const float luma = LUMA_RED * r + LUMA_GREEN * g + LUMA_BLUE * b;
			int bin = (int)(luma * (float)(HISTOGRAM_BINS - 1) + 0.5f);
			if (bin < 0) bin = 0;
			if (bin >= HISTOGRAM_BINS) bin = HISTOGRAM_BINS - 1;
			binR[bin] += r;
			binG[bin] += g;
			binB[bin] += b;
			++binCount[bin];
			totalR += r;
			totalG += g;
			totalB += b;
			if (r >= g * DRY_RED_RATIO) {
				++dryCount;
				if (luma < 0.45f) {
					warmR += r;
					warmG += g;
					warmB += b;
					++warmCount;
				}
			}
		}
	}
	const float invTotal = totalCount > 0 ? 1.0f / (float)totalCount : 1.0f;
	float meanR = totalR * invTotal;
	float meanG = totalG * invTotal;
	float meanB = totalB * invTotal;
	float darkR = meanR * 0.72f, darkG = meanG * 0.72f, darkB = meanB * 0.72f;
	float midR = meanR, midG = meanG, midB = meanB;
	float lightR = clampFloat(meanR * 1.25f, 0.0f, 1.0f);
	float lightG = clampFloat(meanG * 1.25f, 0.0f, 1.0f);
	float lightB = clampFloat(meanB * 1.25f, 0.0f, 1.0f);
	sampleBand(binR, binG, binB, binCount, totalCount, DARK_BAND_LO, DARK_BAND_HI, darkR, darkG, darkB);
	sampleBand(binR, binG, binB, binCount, totalCount, MID_BAND_LO, MID_BAND_HI, midR, midG, midB);
	sampleBand(binR, binG, binB, binCount, totalCount, LIGHT_BAND_LO, LIGHT_BAND_HI, lightR, lightG, lightB);
	const float fallbackSoilR = darkR * SOIL_FALLBACK_R;
	const float fallbackSoilG = darkG * SOIL_FALLBACK_G;
	const float fallbackSoilB = darkB * SOIL_FALLBACK_B;
	float soilR = fallbackSoilR;
	float soilG = fallbackSoilG;
	float soilB = fallbackSoilB;
	if (warmCount > totalCount / 64) {
		const float invWarm = 1.0f / (float)warmCount;
		soilR = fallbackSoilR * (1.0f - SOIL_BLEND_REAL) + (warmR * invWarm) * SOIL_BLEND_REAL;
		soilG = fallbackSoilG * (1.0f - SOIL_BLEND_REAL) + (warmG * invWarm) * SOIL_BLEND_REAL;
		soilB = fallbackSoilB * (1.0f - SOIL_BLEND_REAL) + (warmB * invWarm) * SOIL_BLEND_REAL;
	}
	const float darkLuma = LUMA_RED * darkR + LUMA_GREEN * darkG + LUMA_BLUE * darkB;
	const float lightLuma = LUMA_RED * lightR + LUMA_GREEN * lightG + LUMA_BLUE * lightB;
	const float dryAmount = clampFloat((float)dryCount * invTotal, DRY_MIN, DRY_MAX);
	const float contrast = clampFloat(lightLuma - darkLuma, CONTRAST_MIN, CONTRAST_MAX);
	slotOut[0] = darkR;
	slotOut[1] = darkG;
	slotOut[2] = darkB;
	slotOut[3] = (float)region.kind;
	slotOut[4] = midR;
	slotOut[5] = midG;
	slotOut[6] = midB;
	slotOut[7] = dryAmount;
	slotOut[8] = lightR;
	slotOut[9] = lightG;
	slotOut[10] = lightB;
	slotOut[11] = contrast;
	slotOut[12] = soilR;
	slotOut[13] = soilG;
	slotOut[14] = soilB;
	slotOut[15] = snowCoverage >= SNOW_COVERAGE_MIN ? snowCoverage : 0.0f;
}

inline int build(const unsigned char *atlas, int atlasWidth, int atlasHeight, int pitch,
	bool fullColour, const std::vector<Region> &regions,
	std::vector<unsigned char> &materialMap, int &mapWidth, int &mapHeight,
	std::vector<float> &palette)
{
	mapWidth = atlasWidth / MAP_DOWNSCALE;
	mapHeight = atlasHeight / MAP_DOWNSCALE;
	if (mapWidth <= 0 || mapHeight <= 0) {
		materialMap.clear();
		palette.clear();
		return 0;
	}
	materialMap.assign((size_t)mapWidth * mapHeight, 0);
	palette.assign((size_t)MAX_MATERIAL_SLOTS * PALETTE_FLOATS_PER_SLOT, 0.0f);
	int nextSlot = 1;
	float snowR = 0.0f, snowG = 0.0f, snowB = 0.0f;
	int snowCount = 0;
	bool mapHasSnow = false;
	for (size_t r = 0; r < regions.size(); ++r) {
		mapHasSnow = mapHasSnow || regions[r].kind == MATERIAL_SNOW;
	}
	for (size_t r = 0; r < regions.size(); ++r) {
		const Region &region = regions[r];
		if (region.kind == MATERIAL_NONE || nextSlot >= MAX_MATERIAL_SLOTS) {
			continue;
		}
		const int n = region.size;
		if (n <= 0 || region.x - ATLAS_BORDER < 0 || region.y - ATLAS_BORDER < 0
				|| region.x + n + ATLAS_BORDER > atlasWidth
				|| region.y + n + ATLAS_BORDER > atlasHeight) {
			continue;
		}
		const int slot = nextSlot++;
		float *slotPtr = &palette[(size_t)slot * PALETTE_FLOATS_PER_SLOT];
		extractGrassPalette(atlas, pitch, fullColour, region, mapHasSnow, slotPtr);
		if (region.kind == MATERIAL_SNOW) {
			// A snow slot's middle colour is its painted snow's mean, so the shader can bring every
			// snow class to the map's one snow (slot 0) and the tiles stop stepping in tint.
			paintedSnowCoverage(atlas, pitch, fullColour, region, &slotPtr[4]);
			snowR += slotPtr[4];
			snowG += slotPtr[5];
			snowB += slotPtr[6];
			++snowCount;
		}
		int minX = (region.x - ATLAS_BORDER) / MAP_DOWNSCALE;
		int minY = (region.y - ATLAS_BORDER) / MAP_DOWNSCALE;
		int maxX = (region.x + n + ATLAS_BORDER + MAP_DOWNSCALE - 1) / MAP_DOWNSCALE;
		int maxY = (region.y + n + ATLAS_BORDER + MAP_DOWNSCALE - 1) / MAP_DOWNSCALE;
		if (minX < 0) minX = 0;
		if (minY < 0) minY = 0;
		if (maxX > mapWidth) maxX = mapWidth;
		if (maxY > mapHeight) maxY = mapHeight;
		for (int y = minY; y < maxY; ++y) {
			unsigned char *dstRow = &materialMap[(size_t)y * mapWidth];
			for (int x = minX; x < maxX; ++x) {
				dstRow[x] = (unsigned char)slot;
			}
		}
	}
	if (snowCount > 0) {
		const float invSnow = 1.0f / (float)snowCount;
		palette[0] = snowR * invSnow;
		palette[1] = snowG * invSnow;
		palette[2] = snowB * invSnow;
		palette[3] = 1.0f;
	}
	return nextSlot - 1;
}

}
