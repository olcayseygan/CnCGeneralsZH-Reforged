// test_terrain_relief.cpp: the Ground Relief option's relief (W3DDevice/GameClient/TerrainRelief.h).
// Flat ground stays flat, a bright ridge stands up with its slopes facing away from it, a slow stain
// is no dent, and the border repeats the far side so a class tiles without a seam.

#include "test_harness.h"

#include "W3DDevice/GameClient/TerrainRelief.h"
#include "W3DDevice/GameClient/TerrainProcedural.h"
#include "W3DDevice/GameClient/TerrainSnowTrails.h"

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
	build(atlas.data(), W, H, W * 4, true, regions, relief);
	return relief;
}

}	// namespace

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

TEST(terrain_procedural_extracts_grass_palette_and_marks_atlas_region)
{
	std::vector<unsigned char> atlas((size_t)W * H * 4, 0);
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			unsigned char *px = &atlas[((size_t)(Y0 + y) * W + (X0 + x)) * 4];
			const float t = (float)y / (float)(N - 1);
			px[0] = (unsigned char)(30.0f + 40.0f * t);
			px[1] = (unsigned char)(70.0f + 100.0f * t);
			px[2] = (unsigned char)(40.0f + 60.0f * t);
			px[3] = 255;
		}
	}
	std::vector<TerrainProcedural::Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	regions[0].kind = TerrainProcedural::MATERIAL_GRASS;
	std::vector<unsigned char> map;
	std::vector<float> palette;
	int mapW = 0, mapH = 0;
	const int slots = TerrainProcedural::build(atlas.data(), W, H, W * 4, true, regions, map, mapW, mapH, palette);
	CHECK_EQ(slots, 1);
	CHECK_EQ(mapW, W / TerrainProcedural::MAP_DOWNSCALE);
	CHECK_EQ(mapH, H / TerrainProcedural::MAP_DOWNSCALE);
	CHECK_EQ(map[(Y0 / TerrainProcedural::MAP_DOWNSCALE) * mapW + (X0 / TerrainProcedural::MAP_DOWNSCALE)], 1);
	const float *slot1 = &palette[TerrainProcedural::PALETTE_FLOATS_PER_SLOT];
	CHECK(slot1[1] < slot1[5]);
	CHECK(slot1[5] < slot1[9]);
	CHECK(slot1[3] > 0.5f);
	CHECK(TerrainProcedural::isExcludedGrassName("CobblestoneGrass01"));
	CHECK(!TerrainProcedural::isExcludedGrassName("GrassSwiss02"));
	CHECK(TerrainProcedural::isDirtKeywordName("DirtEuropean01"));
	CHECK(TerrainProcedural::isSandKeywordName("DesertDunes02"));
	CHECK(TerrainProcedural::isSnowKeywordName("SnowRugged01"));
	CHECK(TerrainProcedural::isRockKeywordName("CliffGranite03"));
	CHECK(TerrainProcedural::isConcreteKeywordName("AsphaltUrban01"));
	CHECK(TerrainProcedural::isCobbleKeywordName("CobblestonePlaza02"));
	CHECK(TerrainProcedural::isWoodKeywordName("WoodDock01"));
	CHECK(TerrainProcedural::isExcludedProceduralName("AsphaltRoad01"));
}

TEST(terrain_procedural_grass_with_painted_snow_keeps_green_palette_and_marks_coverage)
{
	std::vector<unsigned char> atlas((size_t)W * H * 4, 0);
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			unsigned char *px = &atlas[((size_t)(Y0 + y) * W + (X0 + x)) * 4];
			const bool snow = x >= N / 2;
			px[0] = snow ? 226 : 40;
			px[1] = snow ? 214 : (unsigned char)(90 + (y & 31));
			px[2] = snow ? 218 : 60;
			px[3] = 255;
		}
	}
	// the map needs a snow class for a grass tile's painted snow to count; the second region is it
	std::vector<TerrainProcedural::Region> regions(2);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	regions[0].kind = TerrainProcedural::MATERIAL_GRASS;
	regions[1] = regions[0];
	regions[1].kind = TerrainProcedural::MATERIAL_SNOW;
	std::vector<unsigned char> map;
	std::vector<float> palette;
	int mapW = 0, mapH = 0;
	CHECK_EQ(TerrainProcedural::build(atlas.data(), W, H, W * 4, true, regions, map, mapW, mapH, palette), 2);
	// the snow slot's middle colour is its painted snow's mean, and slot 0 the map's snow
	const float *slot2 = &palette[2 * TerrainProcedural::PALETTE_FLOATS_PER_SLOT];
	CHECK(slot2[4] > 0.8f && slot2[6] > 0.8f);
	CHECK(palette[0] > 0.8f && palette[3] == 1.0f);
	const float *slot1 = &palette[TerrainProcedural::PALETTE_FLOATS_PER_SLOT];
	CHECK(slot1[15] > 0.45f && slot1[15] < 0.55f);
	// light band green, not the snow's grey
	CHECK(slot1[9] > slot1[8] + 0.1f);
	CHECK(slot1[9] < 0.6f);
	// a grass tile with no snow marks none
	for (int y = 0; y < N; ++y) {
		for (int x = N / 2; x < N; ++x) {
			unsigned char *px = &atlas[((size_t)(Y0 + y) * W + (X0 + x)) * 4];
			px[0] = 40;
			px[1] = 120;
			px[2] = 60;
		}
	}
	TerrainProcedural::build(atlas.data(), W, H, W * 4, true, regions, map, mapW, mapH, palette);
	CHECK_EQ(palette[TerrainProcedural::PALETTE_FLOATS_PER_SLOT + 15], 0.0f);
}

TEST(terrain_procedural_pale_dirt_on_a_map_without_snow_marks_no_snow)
{
	// (0.80, 0.74, 0.66) passes the painted snow colour test; with no snow class it is plain dirt
	std::vector<unsigned char> atlas((size_t)W * H * 4, 0);
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			unsigned char *px = &atlas[((size_t)(Y0 + y) * W + (X0 + x)) * 4];
			const bool pale = x >= N / 2;
			px[0] = pale ? 168 : 70;
			px[1] = pale ? 189 : 100;
			px[2] = pale ? 204 : 130;
			px[3] = 255;
		}
	}
	std::vector<TerrainProcedural::Region> regions(1);
	regions[0].x = X0;
	regions[0].y = Y0;
	regions[0].size = N;
	regions[0].kind = TerrainProcedural::MATERIAL_DIRT;
	std::vector<unsigned char> map;
	std::vector<float> palette;
	int mapW = 0, mapH = 0;
	CHECK_EQ(TerrainProcedural::build(atlas.data(), W, H, W * 4, true, regions, map, mapW, mapH, palette), 1);
	CHECK_EQ(palette[TerrainProcedural::PALETTE_FLOATS_PER_SLOT + 15], 0.0f);
	// the pale half stays in the palette: its light band is the pale dirt
	CHECK(palette[TerrainProcedural::PALETTE_FLOATS_PER_SLOT + 8] > 0.7f);
}

TEST(terrain_procedural_green_share_counts_the_texels_that_are_not_painted_snow)
{
	// left half green (BGRA 40,140,60), right half lilac painted snow (BGRA 225,205,215)
	const int side = 32;
	std::vector<unsigned char> atlas((size_t)side * side * 4, 0);
	for (int y = 0; y < side; ++y) {
		for (int x = 0; x < side; ++x) {
			unsigned char *px = &atlas[((size_t)y * side + x) * 4];
			const bool green = x < side / 2;
			px[0] = green ? 40 : 225;
			px[1] = green ? 140 : 205;
			px[2] = green ? 60 : 215;
			px[3] = 255;
		}
	}
	const int half = TerrainProcedural::greenShare(atlas.data(), side * 4, true, 0, 0, side);
	CHECK(half > 120 && half < 135);
	CHECK_EQ((int)TerrainProcedural::greenShare(atlas.data(), side * 4, true, side / 2, 0, side / 2), 0);
	CHECK_EQ((int)TerrainProcedural::greenShare(atlas.data(), side * 4, true, 0, 0, side / 2), 255);
}

TEST(terrain_snow_trails_stamps_vehicle_treads_and_fades)
{
	TerrainSnowTrails::Grid grid;
	grid.init(64, 64);
	CHECK(grid.valid());
	CHECK_EQ(grid.width(), 256);
	grid.clearDirty();
	grid.stampVehicle(32.0f, 32.0f, 1.0f, 0.0f, 0.9f, 1.2f);
	CHECK(grid.isDirty());
	int minX = 0, minY = 0, maxX = 0, maxY = 0;
	grid.dirtyRect(minX, minY, maxX, maxY);
	CHECK(maxX > minX && maxY > minY);
	const unsigned char *buf = grid.data();
	const int treadY = (int)((32.0f + 0.9f * TerrainSnowTrails::VEHICLE_TRACK_OFFSET_RATIO) * 4.0f);
	const int centerX = 32 * 4;
	const unsigned char before = buf[treadY * grid.width() + centerX];
	CHECK(before > 120);
	grid.clearDirty();
	grid.fade(TerrainSnowTrails::FADE_INTERVAL_MS * 10);
	CHECK(grid.isDirty());
	CHECK_EQ(buf[treadY * grid.width() + centerX], before - 10);
	grid.clearDirty();
	grid.stampStructureBox(16.0f, 16.0f, 1.0f, 0.0f, 2.0f, 1.5f);
	CHECK(grid.isDirty());
	CHECK_EQ(buf[(16 * 4) * grid.width() + (16 * 4)], TerrainSnowTrails::STRUCTURE_FOOTPRINT_DEPTH);
	grid.clearDirty();
	grid.stampBasePath(16.0f, 16.0f, 26.0f, 16.0f);
	CHECK(grid.isDirty());
	CHECK(buf[(16 * 4) * grid.width() + (21 * 4)] > 50);
}
