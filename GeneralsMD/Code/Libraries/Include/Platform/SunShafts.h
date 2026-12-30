/*
**	Copyright 2026 Jozef Tokarcik
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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
// Portions adapted from GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DShaderManager.cpp and GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/dx11post.cpp by Olcay Seygan (upstream CnCGeneralsZH-Reforged), GPL-3.0-or-later.

#pragma once

#include <math.h>
#include <string.h>

namespace SunShafts
{

enum { WATER_AREAS = 8 };

struct Settings
{
	float Colour[3];				// the light the band gives back, the sun's colour (scaled so no channel passes one)
	float Strength;					// the whole effect's weight; zero is no pass
	float Ground;					// the world height the layer's floor and its density are measured from
	float Top;						// how far above Ground the layer reaches
	float Falloff;					// the height over which the density falls to a third
	float Samples;					// steps through the layer, and taps out to Radius on each side of a surface
	float Scale;					// what a world unit of dust at full density weighs (one over a full ray's)
	float Band;						// the light a sunlit gap between two shadows gives back, of the sun's colour
	float Dark;						// the light shaded dust takes off what is seen through it
	float Slack;					// world units nearer the sun a neighbour's caster must stand to count as shade
	float Side;						// the share of the band a sunlit border of one shadow only gives back
	float Radius;					// world units across the bearing a shadow still lights a surface by it
	float StreakWidth;				// world units across the bearing a streak's noise cell spans; nought, a flat half (their mean)
	float StreakLength;				// world units along the bearing it spans
	float DarkCap;					// the most the dimming takes, as a share of what the receivers' shadow takes
	float ShadedMost;				// the most shaded dust a ray counts, in full rays
	float Floor;					// the world height the layer starts at, the map's lowest ground
	float NormalOffset;				// world units off a surface along its normal its own sun is read at
	float TowardSun[2];				// the sun's bearing on the ground, of length one
	float Glare;					// the glare toward that bearing at a shallow ray
	float ShallowTop;				// how steep a ray (its share of straight down) still takes any glare
	float ShallowSpan;				// how much steeper than full glare that is
	// The water areas the layer stops at: a ray that ends under one of these surfaces inside its box
	// (min x, min y, max x, max y) ends on the surface, since water writes no depth.
	float WaterCount;
	float WaterBoxes[WATER_AREAS][4];
	float WaterHeights[WATER_AREAS];
};

struct Look
{
	int Level;
	float SunLuma;
	float TowardSun[3];		// minus lightPos, any length
	float SunColour[3];
	float Night;
	float Ground, Floor;
	bool DenserDust;
};

// The owner's most; each has a hidden Options.ini key over it (readSunShaftTuning).
struct Tuning
{
	float band = 0.12f;				// of the sun's colour a sunlit gap between two shadows takes, at most
	float radius = 60.0f;			// world units across the bearing a shadow still lights a surface by it
	float side = 0.3f;				// the share a sunlit border of one shadow only takes
	float streakWidth = 10.0f;		// world units across the bearing a streak's noise cell spans
	float streakLength = 100.0f;	// and along it
	float dark = 0.2f;				// of the scene a fully shaded ray of dust takes off
	float darkCap = 0.35f;			// the most it takes, as a share of what the sun's shadow takes
	float top = 150.0f;				// world units the dust reaches above the median ground
	float falloff = 60.0f;			// height over which its density falls to a third
	float glare = 0.05f;			// of the sun's colour toward its bearing at the shallowest rays
	float duskGain = 3.0f;			// extra strength at the middle of the dusk and the dawn
	float mostStrength = 1.3f;		// the most it reaches, dusk gain and all
};

struct Frame
{
	const float *WorldFromClip, *SunFromWorld;
	float Bias, ShadowStrength;
	float ProjectionX, ProjectionY;
	const float *HeightsMapping;	// 3 floats or null
};

// The c0..c53 block SUN_SHAFT_CONSTANTS declares.
struct Constants
{
	float TexelSize[4];
	float BlurDirection[4];
	float Shared[13][4];
	float WorldFromClip[16];
	float HazeSun[4];
	float HazeShroudRect[4];
	float WorldAoProjection[4];
	float SunFromWorld[16];
	float Shafts[4];
	float ShaftSun[4];
	float ShaftLook[4];
	float ShaftGlare[4];
	float ShaftColour[4];
	float ShaftWater[WATER_AREAS][4];
	float ShaftWaterHeight[WATER_AREAS][4];
	float ShaftLimit[4];
	float ShaftBand[4];
	float ShaftTerrain[4];
	float WorldFromSun[16];
};

inline float Luma(const float rgb[3])
{
	return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
}

// The hard bounds, whatever the game or a tuning key hands in, so no value can blow the picture out:
// the strength, the band, the one-sided share, the radius and the glare stop at the owner's most (a gap
// about +30 levels, the glare about +8), the lift as a whole under SHAFT_MOST_LIFT in the composite, the
// dimming under a share of the receivers' own shadow.  The colour is scaled so its brightest channel is
// at most one, so a map sun brighter than white does not lift the ceiling with it.  A key can make it
// weaker or reshape it, never brighter.
inline float Within(float value, float lo, float hi)
{
	return (value < lo) ? lo : (value > hi) ? hi : value;
}

inline void Clamp(Settings &shafts)
{
	const float most_samples = 32.0f;
	float brightest = 1.0f;
	for (unsigned channel = 0; channel < 3; ++channel) {
		brightest = (shafts.Colour[channel] > brightest) ? shafts.Colour[channel] : brightest;
	}
	for (unsigned channel = 0; channel < 3; ++channel) {
		shafts.Colour[channel] = Within(shafts.Colour[channel] / brightest, 0.0f, 1.0f);
	}
	shafts.Strength = Within(shafts.Strength, 0.0f, 1.3f);
	shafts.Band = Within(shafts.Band, 0.0f, 0.12f);
	shafts.Radius = Within(shafts.Radius, 1.0f, 60.0f);
	shafts.StreakWidth = Within(shafts.StreakWidth, 0.0f, 100.0f);
	shafts.StreakLength = Within(shafts.StreakLength, 1.0f, 1000.0f);
	shafts.Slack = Within(shafts.Slack, 0.0f, 100.0f);
	shafts.Side = Within(shafts.Side, 0.0f, 0.3f);
	shafts.Dark = Within(shafts.Dark, 0.0f, 0.25f);
	shafts.DarkCap = Within(shafts.DarkCap, 0.0f, 0.35f);
	shafts.ShadedMost = Within(shafts.ShadedMost, 0.0f, 4.0f);
	shafts.Top = Within(shafts.Top, 0.0f, 1000.0f);
	shafts.Glare = Within(shafts.Glare, 0.0f, 0.08f);
	shafts.Samples = (shafts.Samples < 1.0f) ? 1.0f
		: (shafts.Samples > most_samples) ? most_samples : floorf(shafts.Samples);
	shafts.Falloff = Within(shafts.Falloff, 0.0001f, 1000.0f);
	shafts.WaterCount = (shafts.WaterCount < 0.0f) ? 0.0f
		: (shafts.WaterCount > WATER_AREAS) ? (float)WATER_AREAS : floorf(shafts.WaterCount);
}

// Strength zero at level zero; the caller copies in the water areas.
inline Settings Build(const Look &look, const Tuning &tuning)
{
	const float STRENGTH = 1.0f;				// the whole effect, before the sun's own factors
	const float SHADED_MOST = 1.0f;			// the most shaded dust a ray counts, in full rays
	const float SLACK = 8.0f;					// world units nearer the sun a neighbour must be shaded from to count
	const float FULL_STRETCH = 50.0f;		// world units of dust at full density a fully lit ray holds, about
	const float HAZE_GAIN = 1.4f;				// denser dust under the Warm Light or the weather's haze
	const float NORMAL_OFFSET = 2.0f;		// world units off a surface its own sun is read at
	const float GLARE_STEEPEST = 0.6f;		// a ray steeper than this share of straight down takes no glare,
	const float GLARE_SPAN = 0.3f;			// and one this much shallower takes all of it (the top of the screen)
	const float LOW_SUN_DEGREES = 45.0f;	// a sun this high casts none,
	const float LOW_SUN_SPAN = 27.0f;		// and one this much lower (18 degrees, the shipped mornings) the whole strength
	const float DUSK_COLOUR[3] = { 1.0f, 0.66f, 0.42f };
	const float SAMPLES[3] = { 0.0f, 6.0f, 12.0f };	// steps and taps a side by level: Off, Low, High
	const float LEVEL_GAIN[3] = { 0.0f, 0.6f, 1.0f };	// strength by level

	Settings shafts;
	memset(&shafts, 0, sizeof(shafts));
	const int level = look.Level;
	if (level <= 0 || level >= 3) {
		return shafts;
	}
	const float *toward = look.TowardSun;
	const float length = sqrtf(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
	const float across = sqrtf(toward[0] * toward[0] + toward[1] * toward[1]);
	const float sine = (length > 0.0001f) ? Within(toward[2] / length, -1.0f, 1.0f) : 1.0f;
	const float elevation = asinf(sine) * (180.0f / 3.14159265f);
	const float low = Within((LOW_SUN_DEGREES - elevation) / LOW_SUN_SPAN, 0.0f, 1.0f);
	const float day = Within((look.SunLuma - 0.25f) / 0.5f, 0.0f, 1.0f);
	const float night = look.Night;
	const float dusk = 4.0f * night * (1.0f - night);
	const float strength = STRENGTH * low * day * (1.0f - night) * (1.0f + tuning.duskGain * dusk);
	shafts.Strength = ((strength < tuning.mostStrength) ? strength : tuning.mostStrength) * LEVEL_GAIN[level];
	for (unsigned channel = 0; channel < 3; ++channel) {
		shafts.Colour[channel] = look.SunColour[channel] + (DUSK_COLOUR[channel] - look.SunColour[channel]) * low * dusk;
	}
	shafts.Ground = look.Ground;
	shafts.Top = tuning.top;
	shafts.Falloff = tuning.falloff;
	shafts.Samples = SAMPLES[level];
	shafts.Scale = (look.DenserDust ? HAZE_GAIN : 1.0f) / FULL_STRETCH;
	shafts.Band = tuning.band;
	shafts.Radius = tuning.radius;
	shafts.StreakWidth = tuning.streakWidth;
	shafts.StreakLength = tuning.streakLength;
	shafts.Slack = SLACK;
	shafts.Dark = tuning.dark;
	shafts.Side = tuning.side;
	shafts.DarkCap = tuning.darkCap;
	shafts.ShadedMost = SHADED_MOST;
	// the dust reaches down to the map's lowest ground at full density, so valleys keep their air
	shafts.Floor = look.Floor;
	shafts.NormalOffset = NORMAL_OFFSET;
	if (across > 0.0001f) {
		shafts.TowardSun[0] = toward[0] / across;
		shafts.TowardSun[1] = toward[1] / across;
	}
	shafts.Glare = tuning.glare;
	shafts.ShallowTop = GLARE_STEEPEST;
	shafts.ShallowSpan = GLARE_SPAN;
	return shafts;
}

// The inverse of a row-vector matrix by Gauss-Jordan with partial pivoting; false, and the identity, when
// it has none.
inline bool Invert(const float m[16], float out[16])
{
	double work[4][8];
	for (unsigned row = 0; row < 4; ++row) {
		for (unsigned column = 0; column < 4; ++column) {
			work[row][column] = m[row * 4 + column];
			work[row][column + 4] = (row == column) ? 1.0 : 0.0;
		}
	}
	for (unsigned column = 0; column < 4; ++column) {
		unsigned pivot = column;
		for (unsigned row = column + 1; row < 4; ++row) {
			if (fabs(work[row][column]) > fabs(work[pivot][column])) {
				pivot = row;
			}
		}
		if (fabs(work[pivot][column]) < 1.0e-12) {
			for (unsigned index = 0; index < 16; ++index) {
				out[index] = (index % 5 == 0) ? 1.0f : 0.0f;
			}
			return false;
		}
		for (unsigned index = 0; index < 8; ++index) {
			const double held = work[column][index];
			work[column][index] = work[pivot][index];
			work[pivot][index] = held;
		}
		const double scale = 1.0 / work[column][column];
		for (unsigned index = 0; index < 8; ++index) {
			work[column][index] *= scale;
		}
		for (unsigned row = 0; row < 4; ++row) {
			if (row != column) {
				const double factor = work[row][column];
				for (unsigned index = 0; index < 8; ++index) {
					work[row][index] -= factor * work[column][index];
				}
			}
		}
	}
	for (unsigned row = 0; row < 4; ++row) {
		for (unsigned column = 0; column < 4; ++column) {
			out[row * 4 + column] = static_cast<float>(work[row][column + 4]);
		}
	}
	return true;
}

inline void Fill(const Settings &shafts, const Frame &frame, Constants &out)
{
	memset(&out, 0, sizeof(out));
	memcpy(out.WorldFromClip, frame.WorldFromClip, sizeof(out.WorldFromClip));
	out.WorldAoProjection[0] = frame.ProjectionX;
	out.WorldAoProjection[1] = frame.ProjectionY;
	memcpy(out.SunFromWorld, frame.SunFromWorld, sizeof(out.SunFromWorld));
	Invert(frame.SunFromWorld, out.WorldFromSun);
	out.Shafts[0] = shafts.Ground;
	out.Shafts[1] = shafts.Top;
	out.Shafts[2] = shafts.Falloff;
	out.Shafts[3] = shafts.Samples;
	out.ShaftSun[0] = shafts.TowardSun[0];
	out.ShaftSun[1] = shafts.TowardSun[1];
	out.ShaftSun[2] = shafts.Glare;
	out.ShaftSun[3] = frame.Bias;
	out.ShaftLook[0] = shafts.Scale;
	out.ShaftLook[1] = shafts.Band;
	out.ShaftLook[2] = shafts.Dark;
	out.ShaftLook[3] = shafts.Slack;
	out.ShaftGlare[0] = shafts.ShallowTop;
	out.ShaftGlare[1] = shafts.ShallowSpan;
	out.ShaftGlare[2] = shafts.WaterCount;
	out.ShaftGlare[3] = shafts.Side;
	out.ShaftLimit[0] = shafts.DarkCap * frame.ShadowStrength;
	out.ShaftLimit[1] = shafts.ShadedMost;
	out.ShaftLimit[2] = shafts.Floor;
	out.ShaftLimit[3] = shafts.NormalOffset;
	out.ShaftBand[0] = shafts.Radius;
	out.ShaftBand[1] = shafts.StreakWidth;
	out.ShaftBand[2] = shafts.StreakLength;
	if (frame.HeightsMapping != NULL) {
		out.ShaftTerrain[0] = frame.HeightsMapping[0];
		out.ShaftTerrain[1] = frame.HeightsMapping[1];
		out.ShaftTerrain[2] = frame.HeightsMapping[2];
		out.ShaftTerrain[3] = 1.0f;
	}
	for (unsigned channel = 0; channel < 3; ++channel) {
		out.ShaftColour[channel] = shafts.Colour[channel];
	}
	out.ShaftColour[3] = shafts.Strength;
	memcpy(out.ShaftWater, shafts.WaterBoxes, sizeof(out.ShaftWater));
	for (unsigned area = 0; area < WATER_AREAS; ++area) {
		out.ShaftWaterHeight[area][0] = shafts.WaterHeights[area];
	}
}

}
