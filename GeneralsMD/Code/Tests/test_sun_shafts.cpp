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

// The shaft settings both renderers share.  The golden rows are the Direct3D 11 path's output from before
// the arithmetic moved into Platform/SunShafts.h, compiled on Linux x86-64 with glibc.  The bits are exact
// there; another C library or compiler may round the computed values' last bit differently.
#include "Platform/SunShafts.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static unsigned checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

// level, toward the sun, sun colour, night, ground, floor, dense, duskGain, mostStrength, water areas
struct ShaftCase { int level; float toward[3], r, g, b, night, ground, floor; bool dense; float duskGain, mostStrength; int water; };
static const ShaftCase SHAFT_CASES[] = {
	{ 0, { 1.38345599f, 0.503536761f, 0.850000024f }, 0.8f, 0.75f, 0.6f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 2 },
	{ 1, { 1.38345599f, 0.503536761f, 0.850000024f }, 0.8f, 0.75f, 0.6f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { 1.38345599f, 0.503536761f, 0.850000024f }, 0.8f, 0.75f, 0.6f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 3 },
	{ 2, { -1.14324749f, 1.14324749f, 0.525328934f }, 0.9f, 0.8f, 0.7f, 0.0f, 62.5f, -10.0f, true, 3.0f, 1.3f, 8 },
	{ 2, { -0.26688683f, -1.51359081f, 0.726508379f }, 1.0f, 0.62f, 0.4f, 0.5f, 31.25f, 5.0f, false, 3.0f, 1.3f, 1 },
	{ 1, { 1.17581296f, -1.17581344f, 0.353449911f }, 0.7f, 0.55f, 0.45f, 0.21f, 10.0f, 0.0f, true, 3.0f, 1.3f, 1 },
	{ 2, { 0.306612462f, 1.32808447f, 1.01596272f }, 0.55f, 0.52f, 0.5f, 0.83f, 12.0f, 1.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { 1.47224319f, 0.0f, 0.850000024f }, 0.8f, 0.75f, 0.6f, 1.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { -1.20429945f, -0.212350532f, 1.18091929f }, 1.4f, 1.2f, 0.9f, 0.0f, 100.0f, 90.0f, true, 3.0f, 1.3f, 2 },
	{ 2, { 0.208739325f, 0.208739325f, 1.67417324f }, 0.8f, 0.75f, 0.6f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { -7.43093622e-08f, -0.0f, 1.70000005f }, 0.8f, 0.75f, 0.6f, 0.3f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { 1.66780245f, 0.294078588f, -0.148164764f }, 0.3f, 0.28f, 0.2f, 0.4f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { 1.55226636f, 0.273706436f, 0.636831224f }, 0.2f, 0.2f, 0.2f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 0 },
	{ 2, { -0.572484732f, 1.49137378f, 0.58143425f }, 0.95f, 0.7f, 0.5f, 0.5f, 40.0f, 0.0f, false, 1.25f, 0.9f, 0 },
	{ 3, { 1.38345599f, 0.503536761f, 0.850000024f }, 0.8f, 0.75f, 0.6f, 0.0f, 40.0f, 0.0f, false, 3.0f, 1.3f, 2 },
};
// Settings handed to the clamp as they stand, every limit passed on both sides
static const float SHAFT_WILD[][8] = {
	{ 9.0f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f },
	{ 2.0f, 1.0f, 0.0f, 500.0f, 1.0f, 99.0f, 2000.0f, 20.0f },
	{ -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
	{ 0.4f, 0.9f, 0.1f, 33.3f, 0.07f, 7.9f, 3.5f, 2.5f },
};
static const float SHAFT_WORLD_FROM_CLIP[16] = { 1.5f, 0.25f, 0.0f, 0.0f, -0.5f, 2.0f, 0.1f, 0.0f, 0.3f, 0.0f, 400.0f, -0.002f, 120.0f, 80.0f, 35.0f, 1.0f };
static const float SHAFT_SUN_FROM_WORLD[16] = { 0.0021f, 0.0004f, 0.0001f, 0.0f, -0.0003f, 0.0019f, 0.0007f, 0.0f, 0.0009f, -0.0011f, -0.0013f, 0.0f, -0.31f, 0.27f, 0.61f, 1.0f };
static const float SHAFT_HEIGHTS[3] = { 0.1f, 30.0f, 0.625f };

static unsigned long long shaft_hash(const void *data, size_t size)
{
	unsigned long long hash = 1469598103934665603ull;
	const unsigned char *bytes = (const unsigned char *)data;
	for (size_t i = 0; i < size; ++i) { hash ^= bytes[i]; hash *= 1099511628211ull; }
	return hash;
}
static unsigned shaft_bits(float value) { unsigned bits; memcpy(&bits, &value, 4); return bits; }
struct ShaftGolden
{
	unsigned strength, colour[3], toward[2];
	unsigned long long settings, constants;
	unsigned long long portable;	// the constants without the values that may round differently
};
static const ShaftGolden SHAFT_GOLDEN[] = {
	{ 0x00000000, { 0x00000000, 0x00000000, 0x00000000 }, { 0x00000000, 0x00000000 }, 0xf42f27eae2679b65ull, 0x495c679e35bfbb6eull, 0xc018be87ef23c8bfull },
	{ 0x3ea9eecc, { 0x3f4ccccd, 0x3f400000, 0x3f19999a }, { 0x3f708fb3, 0x3eaf1d43 }, 0xfc918c5cfbb65fbeull, 0x31f0cac21dde6ae2ull, 0x5cfd0ab2bcfce89cull },
	{ 0x3f0d9c54, { 0x3f4ccccd, 0x3f400000, 0x3f19999a }, { 0x3f708fb3, 0x3eaf1d43 }, 0xae89ce14e7ca2995ull, 0x24b5c3e2ebc12518ull, 0xd2ed4b99ba595623ull },
	{ 0x3f800000, { 0x3f666666, 0x3f4ccccd, 0x3f333333 }, { 0xbf3504f3, 0x3f3504f3 }, 0xf1a90878516f2d6cull, 0x125e1e0619f842c8ull, 0x5e1cd40ba18a3b3full },
	{ 0x3fa66666, { 0x3f800000, 0x3f263100, 0x3ed4457b }, { 0xbe31d0d1, 0xbf7c1c5d }, 0xd0bbe9087244a2e7ull, 0x77f972505e7e5732ull, 0xf8569f4c3a5605e9ull },
	{ 0x3f47ae15, { 0x3f662a1b, 0x3f1f7cab, 0x3edc3504 }, { 0x3f3504f1, 0xbf3504f6 }, 0x29f00799d3580744ull, 0x373660a51d11c3a8ull, 0xa89f90b8da7bce4dull },
	{ 0x3d9f8255, { 0x3f20c98c, 0x3f0b5699, 0x3ef8e4b6 }, { 0x3e665992, 0x3f797051 }, 0x61b23ee79eb9c72eull, 0x0b04e18ed769c80full, 0x818b1ba128d70406ull },
	{ 0x00000000, { 0x3f4ccccd, 0x3f400000, 0x3f19999a }, { 0x3f800000, 0x00000000 }, 0x888614bb23f8627bull, 0x3963c8ed9344e5dbull, 0x368269e21f0bda13ull },
	{ 0x3d17b426, { 0x3f800000, 0x3f5b6db8, 0x3f249249 }, { 0xbf7c1c5c, 0xbe31d0d6 }, 0x4f980726c1bb30c1ull, 0x4e287f205931bac8ull, 0x21496a7a929cd965ull },
	{ 0x00000000, { 0x3f4ccccd, 0x3f400000, 0x3f19999a }, { 0x3f3504f3, 0x3f3504f3 }, 0x5db0ee5728259b9eull, 0xf6645772274e904aull, 0x368269e21f0bda13ull },
	{ 0x00000000, { 0x3f4ccccd, 0x3f400000, 0x3f19999a }, { 0x00000000, 0x00000000 }, 0xac5538cc32add1f2ull, 0xfda82db1db56138bull, 0xb9ddae126abb0e02ull },
	{ 0x3e000fc6, { 0x3f78d4fe, 0x3f25119e, 0x3ed288ce }, { 0x3f7c1c5c, 0x3e31d0d4 }, 0x4ddad3fefb9781f5ull, 0x3bc3ed6f092805c5ull, 0x368269e21f0bda13ull },
	{ 0x00000000, { 0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd }, { 0x3f7c1c5d, 0x3e31d0d4 }, 0x2466ff74a178cf8eull, 0x11acc046ef2fbc73ull, 0xb9ddae126abb0e02ull },
	{ 0x3f666666, { 0x3f7f0d46, 0x3f29b7f1, 0x3eda12f6 }, { 0xbeb77c00, 0x3f6eff20 }, 0x77b3d57e76b86711ull, 0xb230ea7f99f90961ull, 0x368269e21f0bda13ull },
	{ 0x00000000, { 0x00000000, 0x00000000, 0x00000000 }, { 0x00000000, 0x00000000 }, 0xf42f27eae2679b65ull, 0x495c679e35bfbb6eull, 0xc018be87ef23c8bfull },
	{ 0x3fa66666, { 0x3f800000, 0x3f800000, 0x3f800000 }, { 0x41100000, 0x41100000 }, 0xfe0208f8eddaeafaull, 0x2fd000d9c8117772ull, 0x9e68df80b07c4235ull },
	{ 0x3fa66666, { 0x3f800000, 0x3f000000, 0x00000000 }, { 0x3f800000, 0x42c60000 }, 0xd8cf06c50ed634abull, 0x2abf4152c414b86aull, 0xf532329289b2ecf9ull },
	{ 0x00000000, { 0x00000000, 0x00000000, 0x00000000 }, { 0xbf800000, 0xbf800000 }, 0xcf8f68449169b831ull, 0x57c7b93689265ddbull, 0x71287a50e77cb7feull },
	{ 0x00000000, { 0x00000000, 0x00000000, 0x00000000 }, { 0x00000000, 0x00000000 }, 0xf42f27eae2679b65ull, 0x495c679e35bfbb6eull, 0xc018be87ef23c8bfull },
	{ 0x3fa66666, { 0x3ecccccd, 0x3f666666, 0x3dcccccd }, { 0x3d8f5c29, 0x40fccccd }, 0x8a892bd57bd54819ull, 0xb85d1aa342970c41ull, 0x9ae253f453e65145ull },
	{ 0x3f9eb9d5, { 0x3f7e1a8c, 0x3f29b7f1, 0x3eda12f6 }, { 0xbf708fb2, 0xbeaf1d44 }, 0x0f2008e194b2f0b5ull, 0xbd5f78a11ff742b1ull, 0x10bf49650cdbb2e4ull },
};

#if defined(__GLIBC__) && defined(__x86_64__)
static const bool SHAFT_EXACT = true;
#else
static const bool SHAFT_EXACT = false;
#endif
static const float SHAFT_TOLERANCE = 1.0e-5f;

static bool shaft_close(float value, unsigned bits)
{
	float recorded;
	memcpy(&recorded, &bits, 4);
	return fabsf(value - recorded) <= SHAFT_TOLERANCE;
}

static void check_golden(const SunShafts::Settings &settings, unsigned index)
{
	const bool heights = (index % 2) == 1;
	const SunShafts::Frame frame = { SHAFT_WORLD_FROM_CLIP, SHAFT_SUN_FROM_WORLD, 0.0015f, 0.55f, 1.3f, 1.7f,
		heights ? SHAFT_HEIGHTS : NULL };
	SunShafts::Constants constants;
	SunShafts::Fill(settings, frame, constants);
	SunShafts::Constants portable = constants;
	memset(portable.WorldFromSun, 0, sizeof(portable.WorldFromSun));
	memset(portable.ShaftColour, 0, sizeof(portable.ShaftColour));
	portable.ShaftSun[0] = portable.ShaftSun[1] = 0.0f;
	const ShaftGolden &golden = SHAFT_GOLDEN[index];
	bool same = shaft_hash(&portable, sizeof(portable)) == golden.portable;
	if (SHAFT_EXACT) {
		same = same && shaft_bits(settings.Strength) == golden.strength && shaft_bits(settings.Colour[0]) == golden.colour[0]
			&& shaft_bits(settings.Colour[1]) == golden.colour[1] && shaft_bits(settings.Colour[2]) == golden.colour[2]
			&& shaft_bits(settings.TowardSun[0]) == golden.toward[0] && shaft_bits(settings.TowardSun[1]) == golden.toward[1]
			&& shaft_hash(&settings, sizeof(settings)) == golden.settings
			&& shaft_hash(&constants, sizeof(constants)) == golden.constants;
	} else {
		same = same && shaft_close(settings.Strength, golden.strength) && shaft_close(settings.Colour[0], golden.colour[0])
			&& shaft_close(settings.Colour[1], golden.colour[1]) && shaft_close(settings.Colour[2], golden.colour[2])
			&& shaft_close(settings.TowardSun[0], golden.toward[0]) && shaft_close(settings.TowardSun[1], golden.toward[1]);
	}
	CHECK(same);
	if (!same)
		printf("  golden row %u\n", index);
}

static SunShafts::Settings build_case(const ShaftCase &c, const SunShafts::Tuning &tuning)
{
	SunShafts::Look look = {};
	look.Level = c.level;
	memcpy(look.TowardSun, c.toward, sizeof(look.TowardSun));
	look.SunColour[0] = c.r; look.SunColour[1] = c.g; look.SunColour[2] = c.b;
	look.SunLuma = SunShafts::Luma(look.SunColour);
	look.Night = c.night;
	look.Ground = c.ground;
	look.Floor = c.floor;
	look.DenserDust = c.dense;
	SunShafts::Settings settings = SunShafts::Build(look, tuning);
	if (c.level > 0 && c.level < 3) {
		for (int i = 0; i < c.water; ++i) {
			for (int k = 0; k < 4; ++k)
				settings.WaterBoxes[i][k] = 10.0f * i + k;
			settings.WaterHeights[i] = 5.5f + i;
		}
		settings.WaterCount = (float)c.water;
	}
	SunShafts::Clamp(settings);
	return settings;
}

static void test_golden()
{
	unsigned index = 0;
	for (const ShaftCase &c : SHAFT_CASES) {
		SunShafts::Tuning tuning;
		tuning.duskGain = c.duskGain;
		tuning.mostStrength = c.mostStrength;
		check_golden(build_case(c, tuning), index++);
	}
	for (const float (&wild)[8] : SHAFT_WILD) {
		float values[sizeof(SunShafts::Settings) / sizeof(float)];
		for (size_t i = 0; i < sizeof(values) / sizeof(float); ++i)
			values[i] = wild[i % 8];
		SunShafts::Settings settings;
		memcpy(&settings, values, sizeof(settings));
		SunShafts::Clamp(settings);
		check_golden(settings, index++);
	}
	// every tuning value its own, so no two can trade places unseen
	const ShaftCase tuned = { 2, { -1.50113773f, -0.546369493f, 0.58143425f }, 0.9f, 0.7f, 0.5f, 0.5f, 40.0f, 0.0f, false, 1.75f, 1.28f, 0 };
	SunShafts::Tuning tuning;
	tuning.band = 0.07f;
	tuning.radius = 45.0f;
	tuning.side = 0.2f;
	tuning.streakWidth = 14.0f;
	tuning.streakLength = 130.0f;
	tuning.dark = 0.11f;
	tuning.darkCap = 0.27f;
	tuning.top = 210.0f;
	tuning.falloff = 80.0f;
	tuning.glare = 0.03f;
	tuning.duskGain = tuned.duskGain;
	tuning.mostStrength = tuned.mostStrength;
	check_golden(build_case(tuned, tuning), index++);
	CHECK(index == sizeof(SHAFT_GOLDEN) / sizeof(SHAFT_GOLDEN[0]));
}

static SunShafts::Look daytime(int level, float degrees)
{
	SunShafts::Look look = {};
	look.Level = level;
	look.SunLuma = 0.75f;
	look.TowardSun[0] = cosf(degrees * (3.14159265f / 180.0f));
	look.TowardSun[2] = sinf(degrees * (3.14159265f / 180.0f));
	return look;
}

static void test_build()
{
	CHECK(sizeof(SunShafts::Constants) == 864);
	CHECK(offsetof(SunShafts::Constants, WorldFromClip) == 15 * 16);
	CHECK(offsetof(SunShafts::Constants, SunFromWorld) == 22 * 16);
	CHECK(offsetof(SunShafts::Constants, WorldFromSun) == 50 * 16);
	const SunShafts::Tuning tuning;
	CHECK(SunShafts::Build(daytime(0, 30.0f), tuning).Strength == 0.0f);
	const SunShafts::Settings low = SunShafts::Build(daytime(1, 30.0f), tuning);
	const SunShafts::Settings high = SunShafts::Build(daytime(2, 30.0f), tuning);
	CHECK(low.Samples == 6.0f);
	CHECK(high.Samples == 12.0f);
	CHECK(high.Strength > 0.0f);
	CHECK(fabsf(low.Strength - 0.6f * high.Strength) < 1.0e-5f);
	CHECK(high.Scale == 1.0f / 50.0f);

	SunShafts::Look look = daytime(2, 30.0f);
	look.SunLuma = 0.25f;
	CHECK(SunShafts::Build(look, tuning).Strength == 0.0f);
	look = daytime(2, 30.0f);
	look.Night = 1.0f;
	CHECK(SunShafts::Build(look, tuning).Strength == 0.0f);
	CHECK(SunShafts::Build(daytime(2, 80.0f), tuning).Strength == 0.0f);
	look = daytime(2, 30.0f);
	look.DenserDust = true;
	CHECK(SunShafts::Build(look, tuning).Scale == 1.4f / 50.0f);
}

static void test_clamp()
{
	SunShafts::Settings s = {};
	s.Colour[0] = 2.0f; s.Colour[1] = 1.0f;
	s.Strength = 9.0f;
	s.Band = 1.0f;
	s.Radius = 500.0f;
	s.Side = 1.0f;
	s.Dark = 1.0f;
	s.DarkCap = 1.0f;
	s.Glare = 1.0f;
	s.Samples = 99.0f;
	s.WaterCount = 20.0f;
	SunShafts::Clamp(s);
	CHECK(s.Colour[0] == 1.0f && s.Colour[1] == 0.5f && s.Colour[2] == 0.0f);
	CHECK(s.Strength == 1.3f);
	CHECK(s.Band == 0.12f);
	CHECK(s.Radius == 60.0f);
	CHECK(s.Side == 0.3f);
	CHECK(s.Dark == 0.25f);
	CHECK(s.DarkCap == 0.35f);
	CHECK(s.Glare == 0.08f);
	CHECK(s.Samples == 32.0f);
	CHECK(s.WaterCount == 8.0f);
}

static void test_invert_and_fill()
{
	const float matrix[16] = { 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 3.0f, -5.0f, 7.0f, 1.0f };
	float inverse[16] = {};
	CHECK(SunShafts::Invert(matrix, inverse));
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			float sum = 0.0f;
			for (int k = 0; k < 4; ++k)
				sum += inverse[row * 4 + k] * matrix[k * 4 + column];
			CHECK(fabsf(sum - (row == column ? 1.0f : 0.0f)) < 1.0e-5f);
		}
	}
	const float singular[16] = {};
	CHECK(!SunShafts::Invert(singular, inverse));

	const SunShafts::Settings settings = {};
	SunShafts::Frame frame = { matrix, matrix, 0.0f, 1.0f, 1.0f, 1.0f, NULL };
	SunShafts::Constants constants;
	SunShafts::Fill(settings, frame, constants);
	CHECK(constants.ShaftTerrain[3] == 0.0f);
	const float heights[3] = { 0.1f, 2.0f, 0.625f };
	frame.HeightsMapping = heights;
	SunShafts::Fill(settings, frame, constants);
	CHECK(constants.ShaftTerrain[3] == 1.0f && constants.ShaftTerrain[2] == 0.625f);
}

int main()
{
	test_build();
	test_clamp();
	test_invert_and_fill();
	test_golden();
	printf("Sun shaft settings: %u checks, %u failures\n", checks, failures);
	return failures ? 1 : 0;
}
