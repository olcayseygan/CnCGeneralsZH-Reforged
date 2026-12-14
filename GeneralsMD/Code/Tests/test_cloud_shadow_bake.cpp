// test_cloud_shadow_bake.cpp: the cloud shadow's texture (W3DDevice/GameClient/CloudShadowBake.h).
// The bodies are far larger than a retail tile, leave clear ground between them, take their core's
// shade and tint from the retail tile, come out the same bytes every time, and the DXT1 decode
// reads a block the way the format says.

#include "test_harness.h"

#include "W3DDevice/GameClient/CloudShadowBake.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace CloudShadowBake;

namespace {

const int SOURCE = 128;
// One retail tile's ground in the baked texture's texels.
const int RETAIL_TILE = SIDE / TILES;

// A cloud-like retail stand-in: smooth blobs over a tile that wraps, pale with grey patches.
std::vector<unsigned char> cloudTile()
{
	std::vector<unsigned char> tile((size_t)SOURCE * SOURCE * 4);
	const double turn = 6.283185307179586 / SOURCE;
	for (int y = 0; y < SOURCE; ++y)
		for (int x = 0; x < SOURCE; ++x)
		{
			const double v = sin(x * turn * 2 + 1.3) * cos(y * turn * 3) + 0.6 * sin((x + 2 * y) * turn * 5 + 0.4)
				+ 0.3 * cos((3 * x - y) * turn * 7);
			const int grey = (int)(215 + 22 * v);
			unsigned char *p = &tile[((size_t)y * SOURCE + x) * 4];
			p[0] = (unsigned char)(grey + 4 > 255 ? 255 : grey + 4);
			p[1] = (unsigned char)(grey > 255 ? 255 : grey);
			p[2] = (unsigned char)(grey - 5);
			p[3] = 255;
		}
	return tile;
}

std::vector<unsigned char> bake(const std::vector<unsigned char> &source)
{
	std::vector<unsigned char> baked((size_t)SIDE * SIDE * 4);
	bodies(&source[0], SOURCE, SOURCE, &baked[0], SIDE, SIDE * 4);
	return baked;
}

// The correlation of a texture's green with itself moved by (sx, sy) texels.
double correlation(const std::vector<unsigned char> &pixels, int side, int sx, int sy)
{
	double sum = 0, squares = 0;
	const size_t count = (size_t)side * side;
	for (size_t i = 0; i < count; ++i)
	{
		sum += pixels[i * 4 + 1];
		squares += (double)pixels[i * 4 + 1] * pixels[i * 4 + 1];
	}
	const double mean = sum / count, variance = squares / count - mean * mean;
	double product = 0;
	for (int y = 0; y < side; ++y)
		for (int x = 0; x < side; ++x)
		{
			const double a = pixels[((size_t)y * side + x) * 4 + 1] - mean;
			const double b = pixels[((size_t)((y + sy) % side) * side + (x + sx) % side) * 4 + 1] - mean;
			product += a * b;
		}
	return product / (count * variance);
}

}	// namespace

TEST(cloud_bodies_are_far_larger_than_a_retail_tile)
{
	// EA's tile has lost nearly all its likeness a quarter tile over.
	const std::vector<unsigned char> source = cloudTile();
	CHECK(correlation(source, SOURCE, SOURCE / 4, 0) < 0.6);

	// A body still covers the same ground a whole retail tile (315 units) over, and the pattern is
	// its own a quarter of the texture away.
	const std::vector<unsigned char> baked = bake(source);
	CHECK(correlation(baked, SIDE, RETAIL_TILE, 0) > 0.5);
	CHECK(correlation(baked, SIDE, 0, RETAIL_TILE) > 0.5);
	CHECK(fabs(correlation(baked, SIDE, SIDE / 4, SIDE / 4)) < 0.35);
}

TEST(cloud_bodies_leave_clear_ground_and_take_the_retail_shade)
{
	const std::vector<unsigned char> source = cloudTile();
	// The stand-in's 99th percentile shade, channel by channel.
	int peak[3];
	for (int ch = 0; ch < 3; ++ch)
	{
		std::vector<unsigned> histogram(256, 0);
		for (int i = 0; i < SOURCE * SOURCE; ++i)
			++histogram[255 - source[i * 4 + ch]];
		peak[ch] = percentile(histogram, SOURCE * SOURCE, PEAK);
	}
	CHECK(peak[1] > 20);

	const std::vector<unsigned char> baked = bake(source);
	size_t clear = 0, core = 0;
	int darkest[3] = { 0, 0, 0 };
	for (size_t i = 0; i < (size_t)SIDE * SIDE; ++i)
	{
		const unsigned char *p = &baked[i * 4];
		clear += p[0] == 255 && p[1] == 255 && p[2] == 255;
		core += 255 - p[1] == peak[1];
		for (int ch = 0; ch < 3; ++ch)
			darkest[ch] = 255 - p[ch] > darkest[ch] ? 255 - p[ch] : darkest[ch];
		CHECK_EQ(p[3], 255);
	}
	// At least COVER_FROM of the ground is clear and 100 - COVER_FULL at a body's full shade, each
	// with the end of the ramp that rounds to it.
	const double share = (double)clear / ((double)SIDE * SIDE);
	const double full = (double)core / ((double)SIDE * SIDE);
	CHECK(share > COVER_FROM / 100.0 - 0.01);
	CHECK(share < COVER_FROM / 100.0 + 0.06);
	CHECK(full > (100 - COVER_FULL) / 100.0 - 0.01);
	CHECK(full < (100 - COVER_FULL) / 100.0 + 0.1);
	for (int ch = 0; ch < 3; ++ch)
		CHECK_EQ(darkest[ch], peak[ch]);
}

TEST(cloud_bodies_wrap_at_the_texture_edge)
{
	// The texel past the right edge is the first one again, so neighbours across it differ by no
	// more than neighbours anywhere else.
	const std::vector<unsigned char> baked = bake(cloudTile());
	int seam = 0, inside = 0;
	for (int y = 0; y < SIDE; ++y)
	{
		const int across = abs(baked[((size_t)y * SIDE + SIDE - 1) * 4 + 1] - baked[((size_t)y * SIDE) * 4 + 1]);
		const int beside = abs(baked[((size_t)y * SIDE + SIDE / 2 - 1) * 4 + 1] - baked[((size_t)y * SIDE + SIDE / 2) * 4 + 1]);
		seam = across > seam ? across : seam;
		inside = beside > inside ? beside : inside;
	}
	CHECK(seam <= inside + 2);
}

TEST(cloud_bodies_are_the_same_bytes_every_time)
{
	const std::vector<unsigned char> source = cloudTile();
	const std::vector<unsigned char> first = bake(source);
	const std::vector<unsigned char> second = bake(source);
	CHECK(first == second);
}

TEST(cloud_bodies_are_the_texel_by_texel_noise)
{
	// bodies() reads its lattice and column steps from tables; the texture has to be what valueNoise
	// gives texel by texel, mapped through the same percentiles and tint
	const int side = 256;
	const unsigned seed = 0x434C4F55u;
	const std::vector<unsigned char> source = cloudTile();
	std::vector<unsigned char> baked((size_t)side * side * 4);
	bodies(&source[0], SOURCE, SOURCE, &baked[0], side, side * 4, seed);

	int peak[3];
	for (int ch = 0; ch < 3; ++ch)
	{
		std::vector<unsigned> histogram(256, 0);
		for (int i = 0; i < SOURCE * SOURCE; ++i)
			++histogram[255 - source[i * 4 + ch]];
		peak[ch] = percentile(histogram, SOURCE * SOURCE, PEAK);
	}
	std::vector<unsigned short> noise((size_t)side * side);
	std::vector<unsigned> histogram(65536, 0);
	for (int y = 0; y < side; ++y)
		for (int x = 0; x < side; ++x)
		{
			long long sum = 0, weights = 0;
			for (int octave = 0; octave < OCTAVES; ++octave)
			{
				sum += (long long)(32 >> octave) * valueNoise(x, y, side, octaveCells(octave), seed + octave);
				weights += 32 >> octave;
			}
			noise[(size_t)y * side + x] = (unsigned short)(sum / weights);
			++histogram[noise[(size_t)y * side + x]];
		}
	const long long count = (long long)side * side;
	const long long from = percentile(histogram, count, COVER_FROM);
	long long full = percentile(histogram, count, COVER_FULL);
	if (full <= from)
		full = from + 1;
	int differing = 0;
	for (size_t i = 0; i < (size_t)count; ++i)
	{
		long long t = ((long long)noise[i] - from) * 65536 / (full - from);
		t = t < 0 ? 0 : (t > 65536 ? 65536 : t);
		const long long density = fade(t);
		for (int ch = 0; ch < 3; ++ch)
			differing += baked[i * 4 + ch] != (unsigned char)(255 - ((density * peak[ch] + 32768) >> 16));
	}
	CHECK_EQ(differing, 0);
}

TEST(cloud_bake_decodes_a_dxt1_block)
{
	// One 4x4 block: colour 0 pure red, colour 1 pure blue, so four colour mode, and the rows hold
	// indices 0, 1, 2, 3 left to right.
	unsigned char file[128 + 8];
	memset(file, 0, sizeof(file));
	memcpy(file, "DDS ", 4);
	file[12] = 4;	// height
	file[16] = 4;	// width
	memcpy(file + 84, "DXT1", 4);
	unsigned char *block = file + 128;
	block[0] = 0x00; block[1] = 0xF8;	// 0xF800 red
	block[2] = 0x1F; block[3] = 0x00;	// 0x001F blue
	for (int y = 0; y < 4; ++y)
		block[4 + y] = 0xE4;	// 3 2 1 0 from the top bits: x0 = 0, x1 = 1, x2 = 2, x3 = 3

	int width = 0, height = 0;
	std::vector<unsigned char> pixels;
	CHECK(decodeDXT1(file, sizeof(file), width, height, pixels));
	CHECK_EQ(width, 4);
	CHECK_EQ(height, 4);
	const unsigned char expected[4][4] = {
		{ 0, 0, 255, 255 }, { 255, 0, 0, 255 }, { 85, 0, 170, 255 }, { 170, 0, 85, 255 } };
	for (int x = 0; x < 4; ++x)
		CHECK_MEM(&pixels[(size_t)(2 * 4 + x) * 4], expected[x], 4);

	file[87] = '5';
	CHECK(!decodeDXT1(file, sizeof(file), width, height, pixels));
}
