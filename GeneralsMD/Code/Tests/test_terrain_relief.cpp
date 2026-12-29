// test_terrain_relief.cpp: the Ground Relief option's relief (W3DDevice/GameClient/TerrainRelief.h).
// Flat ground stays flat, a bright ridge stands up with its slopes facing away from it, a slow stain
// is no dent, and the border repeats the far side so a class tiles without a seam.

#include "test_harness.h"

#include "W3DDevice/GameClient/TerrainClose.h"
#include "W3DDevice/GameClient/TerrainRelief.h"

#include <vector>

using namespace TerrainRelief;

namespace {

const int W = 144;
const int H = 136;
const int N = 128;			// one HD tile
const int X0 = 8;
const int Y0 = 4;

// A B, G, R, A atlas of one grey, with one class square at X0, Y0.
std::vector<unsigned char> greyAtlas(unsigned char grey)
{
	std::vector<unsigned char> atlas((size_t)W * H * 4, grey);
	return atlas;
}

void setTexel(std::vector<unsigned char> &atlas, int x, int y, unsigned char grey)
{
	unsigned char *texel = &atlas[((size_t)y * W + x) * 4];
	texel[0] = texel[1] = texel[2] = grey;
}

const unsigned char *at(const std::vector<unsigned char> &relief, int x, int y)
{
	return &relief[((size_t)y * W + x) * 4];
}

std::vector<unsigned char> run(const std::vector<unsigned char> &atlas)
{
	std::vector<Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	std::vector<unsigned char> relief;
	build(atlas.data(), W, H, W * 4, true, regions, Scans(), relief);
	return relief;
}

}	// namespace

TEST(terrain_relief_names_say_which_scan)
{
	CHECK_EQ(groundOf("SandLargeType2Grassy"), GROUND_SAND);
	CHECK_EQ(groundOf("GrassRockTransitionType1"), GROUND_GRASS);
	CHECK_EQ(groundOf("CliffMediumType15snow"), GROUND_ROCK);
	CHECK_EQ(groundOf("DirtMediumType15Snow"), GROUND_SNOW);
	CHECK_EQ(groundOf("GrassLargeType1Snow"), GROUND_GRASS);
	CHECK_EQ(groundOf("DirtType3"), GROUND_DIRT);
	CHECK_EQ(groundOf("ConcreteMediumType1Snow"), GROUND_NONE);
	CHECK_EQ(groundOf("CobblestoneType1"), GROUND_NONE);
	CHECK_EQ(groundOf(nullptr), GROUND_NONE);
}

TEST(terrain_close_names_say_which_drawn_ground)
{
	CHECK_EQ(TerrainClose::groundOf("SandLargeType2Grassy"), TerrainClose::CLOSE_SAND);
	CHECK_EQ(TerrainClose::groundOf("CliffMediumType15snow"), TerrainClose::CLOSE_ROCK);
	CHECK_EQ(TerrainClose::groundOf("DirtMediumType7"), TerrainClose::CLOSE_CRACKED);
	CHECK_EQ(TerrainClose::groundOf("AsphaltType1"), TerrainClose::CLOSE_ASPHALT);
	CHECK_EQ(TerrainClose::groundOf("ConcreteType4"), TerrainClose::CLOSE_ASPHALT);
	CHECK_EQ(TerrainClose::groundOf("ConcreteMediumType1Snow"), TerrainClose::CLOSE_CONCRETE);
	CHECK_EQ(TerrainClose::groundOf("CobblestoneType1"), TerrainClose::CLOSE_NONE);
	CHECK_EQ(TerrainClose::roadGroundOf("TRSidewalk3.tga"), TerrainClose::CLOSE_CONCRETE);
	CHECK_EQ(TerrainClose::roadGroundOf("TRTwoLane5.tga"), TerrainClose::CLOSE_ASPHALT);
	CHECK_EQ(TerrainClose::roadGroundOf("TRDirtPath2.tga"), TerrainClose::CLOSE_DIRT);
	CHECK_EQ(TerrainClose::roadGroundOf("TRDirtRoad5.tga"), TerrainClose::CLOSE_SNOW);
	CHECK_EQ(TerrainClose::roadGroundOf("TRGrassStripS.tga"), TerrainClose::CLOSE_GRASS);
}

TEST(terrain_close_keeps_the_snow_lying_in_patches)
{
	CHECK_EQ(TerrainClose::lookOf("DirtMediumType15Snow").ground, TerrainClose::CLOSE_DIRT);
	CHECK_EQ(TerrainClose::lookOf("SnowLargeType1").kept, TerrainClose::KEPT[TerrainClose::CLOSE_SNOW]);
	CHECK_EQ(TerrainClose::lookOf("GrassMediumType8").white, TerrainClose::CLOSE_GRASS);
	CHECK_EQ(TerrainClose::lookOf("CliffMediumType15snow").white, TerrainClose::CLOSE_ROCK);
	CHECK_EQ(TerrainClose::lookOf("CobblestoneType1").white, TerrainClose::CLOSE_NONE);

	std::vector<unsigned char> atlas = greyAtlas(60);
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N / 2; ++x)
			setTexel(atlas, X0 + x, Y0 + y, 230);
	std::vector<Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	std::vector<unsigned char> calm;
	TerrainClose::build(atlas.data(), W, H, W * 4, true, regions, { TerrainClose::lookOf("GrassLargeType1Snow") }, calm);
	const int calmWidth = W / TerrainClose::CALM_STEP;
	const int row = (Y0 + N / 2) / TerrainClose::CALM_STEP;
	const unsigned char *snow = &calm[((size_t)row * calmWidth + (X0 + N / 4) / TerrainClose::CALM_STEP) * 4];
	const unsigned char *grass = &calm[((size_t)row * calmWidth + (X0 + N * 3 / 4) / TerrainClose::CALM_STEP) * 4];
	CHECK_EQ(snow[3], TerrainClose::CLOSE_SNOW + 1);
	CHECK_EQ(grass[3], TerrainClose::CLOSE_GRASS + 1);
}

// Pebbles of white on grey sand: gone from the calm atlas, the mean kept, the ground's number in alpha
// over the border too and nought outside the class.
TEST(terrain_close_calm_atlas_drops_the_marks_and_keeps_the_mean)
{
	std::vector<unsigned char> atlas = greyAtlas(100);
	const int PEBBLE = 8;
	const int SPACING = 32;
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N; ++x)
			if (x % SPACING < PEBBLE && y % SPACING < PEBBLE)
				setTexel(atlas, X0 + x, Y0 + y, 228);
	std::vector<Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	std::vector<unsigned char> calm;
	TerrainClose::build(atlas.data(), W, H, W * 4, true, regions, { TerrainClose::lookOf("SandLargeType2") }, calm);
	const int calmWidth = W / TerrainClose::CALM_STEP;
	CHECK_EQ(calm.size(), (size_t)calmWidth * (H / TerrainClose::CALM_STEP) * 4);
	for (int y = 0; y <= N / TerrainClose::CALM_STEP + 1; ++y)
		for (int x = 0; x <= N / TerrainClose::CALM_STEP + 1; ++x) {
			const unsigned char *texel = &calm[((size_t)y * calmWidth + X0 / TerrainClose::CALM_STEP - 1 + x) * 4];
			CHECK_EQ(texel[0], 108);		// a sixteenth of the ground is 128 brighter
			CHECK_EQ(texel[3], TerrainClose::CLOSE_SAND + 1);
		}
	CHECK_EQ(calm[3], 0);
}

// Flat grey sand over a sheet whose sand cell rises by a quarter along every row, stands high and is
// smooth: red is that rise in the relief's own units, blue the height, alpha the roughness, seamless over
// the border; and dirt, whose cell is flat, stays flat.
TEST(terrain_relief_lays_the_scan_of_its_ground)
{
	std::vector<unsigned char> sheet(NORMALS_BYTES, 128);
	for (size_t i = 0; i < (size_t)NORMALS_CELL * NORMALS_CELL; ++i) {
		unsigned char *texel = &sheet[i * NORMALS_TEXEL_BYTES];
		texel[0] = 255;
		texel[2] = 160;
		texel[3] = 90;
	}
	Scans scans;
	scans.bytes = sheet.data();
	scans.texelsPerUnit = 6.4f;
	std::vector<Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	regions[0].ground = GROUND_SAND;
	std::vector<unsigned char> relief;
	build(greyAtlas(120).data(), W, H, W * 4, true, regions, scans, relief);
	const unsigned char expected = signedByte(SCAN_STRENGTH[GROUND_SAND] * 32.0f / 127.0f / (6.4f * DEPTH) / SLOPE_RANGE);
	CHECK(expected > 150);
	CHECK_EQ(at(relief, X0 + 40, Y0 + 40)[0], expected);
	CHECK_EQ(at(relief, X0 - 1, Y0 + 40)[0], expected);
	CHECK_EQ(at(relief, X0 + 40, Y0 + 40)[1], 128);
	CHECK_EQ(at(relief, X0 + 40, Y0 + 40)[2], signedByte(SCAN_HEIGHT));
	CHECK_EQ(at(relief, X0 + 40, Y0 + 40)[3], 90);
	regions[0].ground = GROUND_DIRT;
	build(greyAtlas(120).data(), W, H, W * 4, true, regions, scans, relief);
	CHECK_EQ(at(relief, X0 + 40, Y0 + 40)[0], 128);
}

TEST(terrain_relief_of_flat_ground_is_flat)
{
	const std::vector<unsigned char> relief = run(greyAtlas(120));
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x) {
			CHECK_EQ(at(relief, x, y)[0], 128);
			CHECK_EQ(at(relief, x, y)[1], 128);
			CHECK_EQ(at(relief, x, y)[2], 128);
			CHECK_EQ(at(relief, x, y)[3], 255);
		}
}

TEST(terrain_relief_raises_a_bright_ridge_and_slopes_away_from_it)
{
	std::vector<unsigned char> atlas = greyAtlas(100);
	for (int y = 0; y < N; ++y)
		setTexel(atlas, X0 + 16, Y0 + y, 200);
	const std::vector<unsigned char> relief = run(atlas);
	const int y = Y0 + 10;
	CHECK(at(relief, X0 + 16, y)[2] > 160);		// the ridge stands up
	CHECK(at(relief, X0 + 15, y)[0] > 140);		// rising toward it from the left
	CHECK(at(relief, X0 + 17, y)[0] < 116);		// falling away to the right
	CHECK(at(relief, X0 + 16, y)[1] == 128);	// nothing along it
	CHECK(at(relief, X0 + 4, y)[2] < 128);		// the blur's dip round it, never a rise
}

TEST(terrain_relief_takes_a_slow_stain_out)
{
	// one smooth wave across the tile, dark half and light half, a bright stain's shape: no texel's
	// height moves more than a seventh of the way the ridge above stands up
	std::vector<unsigned char> atlas = greyAtlas(100);
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N; ++x) {
			const float wave = (float)sin(6.2831853 * x / N);
			setTexel(atlas, X0 + x, Y0 + y, (unsigned char)(100 + 40 * wave));
		}
	const std::vector<unsigned char> relief = run(atlas);
	for (int x = 0; x < N; ++x) {
		const int height = at(relief, X0 + x, Y0 + 5)[2];
		CHECK(height > 110 && height < 146);
	}
}

TEST(terrain_relief_border_repeats_the_far_side)
{
	std::vector<unsigned char> atlas = greyAtlas(90);
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N; ++x)
			setTexel(atlas, X0 + x, Y0 + y, (unsigned char)(90 + ((x * 7 + y * 13) % 11) * 9));
	const std::vector<unsigned char> relief = run(atlas);
	for (int k = 1; k <= BORDER; ++k)
		for (int c = 0; c < 4; ++c) {
			CHECK_EQ(at(relief, X0 - k, Y0 + 7)[c], at(relief, X0 + N - k, Y0 + 7)[c]);
			CHECK_EQ(at(relief, X0 + N - 1 + k, Y0 + 7)[c], at(relief, X0 + k - 1, Y0 + 7)[c]);
			CHECK_EQ(at(relief, X0 + 9, Y0 - k)[c], at(relief, X0 + 9, Y0 + N - k)[c]);
		}
	// and outside the class's border nothing is touched
	CHECK_EQ(at(relief, X0 - BORDER - 1, Y0 + 7)[2], 128);
}

// A plateau of grass, a cliff two cells wide painted rock, grass below: the ledges the program reads.
TEST(terrain_ledges_lid_rock_zone_and_top_edge)
{
	const int w = 24, h = 12;
	std::vector<unsigned char> heights((size_t)w * h);
	std::vector<int> cls((size_t)w * h, 0);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			heights[y * w + x] = (unsigned char)(x <= 8 ? 60 : (x == 9 ? 30 : 0));
			if (x == 8 || x == 9) cls[y * w + x] = 1;
		}
	cls[5 * w + 6] = 1;		// rock painted on the flat lid beside the drop
	cls[2 * w + 9] = 0;		// grass painted on the riser
	std::vector<TerrainLedges::Class> classes(3);
	classes[0].x = 8; classes[0].y = 8; classes[0].tiles = 4;		// grass
	classes[1].x = 300; classes[1].y = 8; classes[1].tiles = 2;	// rock
	classes[2].x = 0; classes[2].y = 0; classes[2].tiles = 1;		// no room in the atlas
	std::vector<unsigned int> out;
	TerrainLedges::build(w, h, heights.data(), 1.0f, 10.0f, cls.data(), classes, 64, 1536, false, out);
	CHECK_EQ(out.size(), (size_t)w * h * 4);
	const unsigned int grass = 8u | (8u << 16), rock = 300u | (8u << 16);
	const unsigned int *far = &out[(5 * w + 0) * 4];
	CHECK_EQ(far[0], 0u);						// a grass cell's lid is its own painting
	CHECK_EQ(far[1], rock);						// and its riser, should it steepen, the cliff's rock
	CHECK_EQ(far[3] & 255u, 0u);				// and far from the cliff the painting stands
	CHECK_EQ(far[2] >> 16, 64u);
	CHECK_EQ(far[3] >> 16, 1536u);
	const unsigned int *riser = &out[(5 * w + 8) * 4];
	CHECK_EQ(riser[0], grass);					// a rock riser's lid is the grass round it
	CHECK_EQ(riser[1], rock);					// and its rock its own class, laid three ways like any rock
	CHECK_EQ(riser[2] & 255u, 4u);
	CHECK_EQ((riser[2] >> 8) & 255u, 2u);
	CHECK_EQ(riser[2] >> 24, 0u);				// a cliff's rock, not a low rock
	CHECK_EQ(riser[3] & 255u, 255u);
	const unsigned int *grassRiser = &out[(2 * w + 9) * 4];
	CHECK_EQ(grassRiser[1], rock);				// grass painted on a riser is drawn as the rock
	const unsigned int *rockLid = &out[(5 * w + 6) * 4];
	CHECK_EQ(rockLid[0], grass);				// rock painted on the flat takes the grass lid round it
	CHECK_EQ(rockLid[3] & 255u, 255u);
	// the zone fades away from the foot, and is gone past ZONE_FULL + ZONE_FADE
	CHECK_EQ(out[(5 * w + 13) * 4 + 3] & 255u, 127u);
	CHECK_EQ(out[(5 * w + 16) * 4 + 3] & 255u, 0u);
	// the top edge stands over the ground round it, the foot under it
	CHECK(((out[(5 * w + 7) * 4 + 3] >> 8) & 255u) > 160u);
	CHECK(((out[(5 * w + 10) * 4 + 3] >> 8) & 255u) < 100u);
	// a random map's ridge, eight height steps a ten unit cell, is a slope the terraces cover, and its
	// cliff class, painted over the gentle ground round it as well, is still the rock
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			heights[y * w + x] = (unsigned char)(x >= 10 && x <= 12 ? (x - 10) * 8 : (x > 12 ? 16 : 0));
			cls[y * w + x] = x >= 8 && x <= 14 ? 1 : 0;
		}
	TerrainLedges::build(w, h, heights.data(), 1.0f, 10.0f, cls.data(), classes, 64, 1536, true, out);
	CHECK_EQ(out[(5 * w + 12) * 4 + 3] & 255u, 255u);
	CHECK_EQ(out[(5 * w + 21) * 4 + 3] & 255u, 0u);
	CHECK_EQ(out[(5 * w + 10) * 4 + 1], rock);
	CHECK_EQ(out[(5 * w + 10) * 4 + 0], rock);		// its slope keeps its own rock as the lid
	CHECK_EQ(out[(5 * w + 8) * 4 + 0], grass);		// and only a flat shelf painted with it takes the grass
	CHECK_EQ(out[(5 * w + 10) * 4 + 2] >> 24, 1u);	// a low rock: the bands are cut lower
	CHECK_EQ(out[(5 * w + 2) * 4 + 2] >> 24, 1u);
	CHECK_EQ((out[(5 * w + 2) * 4 + 3] >> 8) & 255u, 128u);	// flat ground, neither
	// the same ridge on a shipped map: still rock, but never a low rock, so its lids are the grass
	TerrainLedges::build(w, h, heights.data(), 1.0f, 10.0f, cls.data(), classes, 64, 1536, false, out);
	CHECK_EQ(out[(5 * w + 10) * 4 + 1], rock);
	CHECK_EQ(out[(5 * w + 10) * 4 + 0], grass);
	CHECK_EQ(out[(5 * w + 10) * 4 + 2] >> 24, 0u);
	// a lone knoll on flat grass, two by two steep cells, is no cliff: no terraces round it
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			heights[y * w + x] = (unsigned char)(x == 6 && y == 6 ? 16 : 0);
			cls[y * w + x] = 0;
		}
	TerrainLedges::build(w, h, heights.data(), 1.0f, 10.0f, cls.data(), classes, 64, 1536, false, out);
	CHECK_EQ(out[(6 * w + 6) * 4 + 3] & 255u, 0u);
	CHECK_EQ(out[(5 * w + 5) * 4 + 3] & 255u, 0u);
}
