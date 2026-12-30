/*
 * The Snow Cover option's lying snow and the tracks through it (TerrainSnow.h), without a device.
 */

#include "test_harness.h"

#include "W3DDevice/GameClient/TerrainSnow.h"

#include <algorithm>
#include <string.h>
#include <vector>

namespace
{

const int CELLS = 64;
const unsigned int STEP_MS = 700;
const int ALL_PATCHES = 100000;

struct Field
{
	Field() : heights((size_t)CELLS * CELLS, 40), snow((size_t)CELLS * CELLS, TerrainSnow::DEEP), width(0), height(0) {}

	bool build()
	{
		return TerrainSnow::buildDrifts(CELLS, CELLS, heights.data(), 0.0625f, snow, drifts, width, height);
	}

	unsigned char byteAt(int cellX, int cellY, int channel) const
	{
		return drifts[((size_t)cellY * TerrainSnow::DRIFT_TEXELS * width + cellX * TerrainSnow::DRIFT_TEXELS) * 4 + channel];
	}

	unsigned char leanAt(int cellX, int cellY) const { return byteAt(cellX, cellY, 0); }
	unsigned char depthAt(int cellX, int cellY) const { return byteAt(cellX, cellY, 2); }

	std::vector<unsigned char> heights;
	std::vector<unsigned char> snow;
	std::vector<unsigned char> drifts;
	int width;
	int height;
};

int offUntouched(const TerrainSnow::Tracks &tracks)
{
	int count = 0;
	for (int i = 0; i < tracks.width() * tracks.height(); ++i)
		count += tracks.texels()[i] != TerrainSnow::UNTOUCHED;
	return count;
}

}	// namespace

TEST(a_map_with_no_painted_snow_gets_no_drifts)
{
	Field field;
	field.snow.assign(field.snow.size(), 0);
	CHECK(!field.build());
	field.snow[(size_t)(CELLS / 2) * CELLS + CELLS / 2] = TerrainSnow::DEEP;
	CHECK(!field.build());	// and neither does a green map with one stray cell of it
}

TEST(snow_lies_on_painted_ground_and_not_on_a_cliff_or_at_the_maps_edge)
{
	Field field;
	for (int y = 0; y < CELLS; ++y)
		for (int x = 0; x < CELLS; ++x) {
			if (x < CELLS / 3)
				field.snow[(size_t)y * CELLS + x] = 0;
			if (x >= 50)
				field.heights[(size_t)y * CELLS + x] = (unsigned char)(40 + (x - 50) * 20);
		}
	CHECK(field.build());
	CHECK_EQ(field.depthAt(35, 0), 0);
	int shallowest = 255;
	for (int y = 10; y < CELLS - 10; ++y) {
		CHECK_EQ(field.depthAt(10, y), 0);	// bare ground
		CHECK_EQ(field.depthAt(52, y), 0);	// a cliff of 20 bytes a cell
		shallowest = field.depthAt(35, y) < shallowest ? field.depthAt(35, y) : shallowest;
	}
	CHECK(shallowest >= (int)(TerrainSnow::SHALLOWEST * 255.0f));
}

TEST(a_road_through_the_snow_is_no_trench)
{
	const int ROAD_FROM = 30, ROAD_TO = 34;
	Field open, road;
	for (int y = 0; y < CELLS; ++y)
		for (int x = ROAD_FROM; x < ROAD_TO; ++x)
			road.snow[(size_t)y * CELLS + x] = 0;
	CHECK(open.build());
	CHECK(road.build());
	int steepest = 0, steepestDrift = 0;
	for (int y = 10; y < CELLS - 10; ++y) {
		CHECK_EQ(road.depthAt(ROAD_FROM + 2, y), 0);	// the cover still ends at the road
		for (int x = ROAD_FROM - 2; x < ROAD_TO + 2; ++x) {
			steepest = std::max(steepest, abs(road.leanAt(x, y) - TerrainSnow::UNTOUCHED));
			steepestDrift = std::max(steepestDrift, abs(open.leanAt(x, y) - TerrainSnow::UNTOUCHED));
		}
	}
	CHECK(steepest > 0);
	CHECK(steepest <= steepestDrift);	// its rim leans no more than a drift does
}

TEST(thin_snow_lies_lower_than_deep_snow_and_not_everywhere)
{
	Field deep, thin;
	thin.snow.assign(thin.snow.size(), TerrainSnow::THIN);
	CHECK(deep.build());
	CHECK(thin.build());
	int bare = 0, covered = 0;
	for (int y = 10; y < CELLS - 10; ++y)
		for (int x = 10; x < CELLS - 10; ++x) {
			CHECK(thin.depthAt(x, y) <= deep.depthAt(x, y));
			bare += thin.depthAt(x, y) < 40;
			covered += thin.depthAt(x, y) > 80;
		}
	CHECK(bare > 0);
	CHECK(covered > 0);
}

TEST(a_tread_presses_the_snow_and_throws_a_ridge_on_both_sides)
{
	TerrainSnow::Tracks tracks;
	tracks.reset(CELLS, CELLS);
	tracks.press(20.0f, 30.0f, 40.0f, 30.0f, 0.2f, 0);
	const int x = 30 * TerrainSnow::TRACK_TEXELS, y = 30 * TerrainSnow::TRACK_TEXELS;
	CHECK_EQ((int)tracks.at(x, y), TerrainSnow::UNTOUCHED + TerrainSnow::DEEPEST_PRESS);
	CHECK((int)tracks.at(x, y + 2) < TerrainSnow::UNTOUCHED);
	CHECK((int)tracks.at(x, y - 3) < TerrainSnow::UNTOUCHED);
	CHECK_EQ((int)tracks.at(x, y + 8), TerrainSnow::UNTOUCHED);

	// the other tread's ridge leaves the first track as it is, and so do a soldier's boots
	tracks.press(20.0f, 30.3f, 40.0f, 30.3f, 0.2f, 0);
	tracks.press(30.0f, 25.0f, 30.0f, 35.0f, 0.2f, 0, 0.5f);
	CHECK_EQ((int)tracks.at(x, y), TerrainSnow::UNTOUCHED + TerrainSnow::DEEPEST_PRESS);
	CHECK_EQ((int)tracks.at(x, y - 16), TerrainSnow::UNTOUCHED + TerrainSnow::DEEPEST_PRESS / 2);
}

TEST(presses_in_bands_leave_the_snow_the_presses_one_by_one_leave)
{
	// crossing treads and boots of different depths, so the order they meet a texel in shows
	std::vector<TerrainSnow::Tracks::Press> presses;
	for (int lane = 0; lane < 200; ++lane) {
		const float along = 2.0f + (lane * 7 % 60), depth = 0.3f + 0.1f * (lane % 8);
		presses.push_back({ along, 1.0f, 63.0f - along, 62.0f, 0.2f, depth });
		presses.push_back({ 1.0f, along, 62.0f, along + 1.5f, 0.1f, 1.0f - 0.5f * depth });
	}
	TerrainSnow::Tracks oneByOne, inBands;
	oneByOne.reset(CELLS, CELLS);
	inBands.reset(CELLS, CELLS);
	for (const TerrainSnow::Tracks::Press &press : presses)
		oneByOne.press(press.ax, press.ay, press.bx, press.by, press.halfWidth, 0, press.weight);
	for (int band = inBands.bands() - 1; band >= 0; --band)
		inBands.pressBand(presses.data(), presses.size(), band, 0);
	inBands.joinBands();
	CHECK(offUntouched(oneByOne) > 0);
	CHECK(memcmp(oneByOne.texels(), inBands.texels(), (size_t)oneByOne.width() * oneByOne.height()) == 0);
	CHECK_EQ((int)inBands.drivenPatches(), (int)oneByOne.drivenPatches());
}

TEST(falling_snow_closes_a_track_and_its_patches_go_quiet)
{
	TerrainSnow::Tracks tracks;
	tracks.reset(CELLS, CELLS);
	int uploads = 0;
	auto count = [&uploads](int, int, int, int) { ++uploads; };
	tracks.press(5.0f, 5.0f, 60.0f, 40.0f, 0.2f, 1000);
	tracks.send(count, ALL_PATCHES);
	CHECK(uploads > 0);
	uploads = 0;
	tracks.send(count, ALL_PATCHES);
	CHECK_EQ(uploads, 0);	// nothing moved, nothing goes to the card

	const int driven = offUntouched(tracks);
	tracks.fall(1000 + STEP_MS * 60, STEP_MS, ALL_PATCHES);
	CHECK(offUntouched(tracks) > 0);
	CHECK(offUntouched(tracks) < driven);
	tracks.fall(1000 + STEP_MS * 128, STEP_MS, ALL_PATCHES);
	CHECK_EQ(offUntouched(tracks), 0);
	CHECK_EQ((int)tracks.drivenPatches(), 0);
	uploads = 0;
	tracks.send(count, ALL_PATCHES);
	CHECK(uploads > 0);		// the last of it, snowed shut, still reaches the card
	uploads = 0;
	tracks.send(count, ALL_PATCHES);
	CHECK_EQ(uploads, 0);
}

TEST(a_capped_call_does_no_more_than_its_share_and_the_rest_catches_up)
{
	TerrainSnow::Tracks tracks;
	tracks.reset(CELLS, CELLS);
	for (int lane = 4; lane < CELLS - 4; lane += 4)
		tracks.press(2.0f, (float)lane, 62.0f, (float)lane, 0.2f, 0);
	int uploads = 0;
	auto count = [&uploads](int, int, int, int) { ++uploads; };
	tracks.send(count, ALL_PATCHES);
	const int patches = (int)tracks.drivenPatches();
	CHECK(patches > 20);
	uploads = 0;
	tracks.fall(STEP_MS * 10, STEP_MS, 8);
	tracks.send(count, ALL_PATCHES);
	CHECK_EQ(uploads, 8);

	// with every patch driven again before each call, the newest is still not left behind the oldest
	std::vector<int> sent;
	auto keep = [&sent](int x, int y, int, int) { sent.push_back(y * CELLS * TerrainSnow::TRACK_TEXELS + x); };
	for (int call = 0; call < patches / 8 + 1; ++call) {
		tracks.fall(STEP_MS * (11 + call), STEP_MS, ALL_PATCHES);
		tracks.send(keep, 8);
	}
	std::sort(sent.begin(), sent.end());
	CHECK_EQ((int)(std::unique(sent.begin(), sent.end()) - sent.begin()), patches);

	// however thin the slices, every patch is shut by the time its snow has fallen
	for (int pass = 0; pass < patches / 8 + 2; ++pass)
		tracks.fall(STEP_MS * 128, STEP_MS, 8);
	CHECK_EQ(offUntouched(tracks), 0);
}

TEST(grass_lies_the_way_the_tread_went_and_every_way_stands_up_in_the_same_time)
{
	TerrainSnow::Tracks grass;
	grass.reset(CELLS, CELLS, TerrainSnow::LEAN_CHANNELS);
	CHECK(grass.isQuiet());
	grass.press(10.0f, 10.0f, 30.0f, 10.0f, 0.2f, 0);		// along x
	grass.press(40.0f, 50.0f, 50.0f, 40.0f, 0.2f, 0);		// and across both
	CHECK(!grass.isQuiet());
	const int perCell = TerrainSnow::TRACK_TEXELS;
	const int flat = TerrainSnow::DEEPEST_PRESS, up = TerrainSnow::UNTOUCHED;
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 0), up + flat);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 1), up);
	CHECK_EQ((int)grass.at(45 * perCell, 45 * perCell, 0), up + flat);
	CHECK_EQ((int)grass.at(45 * perCell, 45 * perCell, 1), up - flat);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell + 4, 0), up);	// no ridge beside it

	// a parked vehicle presses the same again every frame, which is nothing new to the card
	int sent = 0;
	const auto count = [&sent](int, int, int, int) { ++sent; };
	grass.send(count, ALL_PATCHES);
	CHECK(sent > 0);
	sent = 0;
	grass.press(10.0f, 10.0f, 30.0f, 10.0f, 0.2f, 0);
	grass.send(count, ALL_PATCHES);
	CHECK_EQ(sent, 0);

	// a lighter vehicle across a fresh track leaves it as it lies, and turns it once it has half stood up
	const float light = 0.6f;
	grass.press(20.0f, 5.0f, 20.0f, 15.0f, 0.2f, 0, light);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 0), up + flat);
	grass.fall(STEP_MS * 60, STEP_MS, ALL_PATCHES);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 0), up + flat - 60);
	grass.press(20.0f, 5.0f, 20.0f, 15.0f, 0.2f, STEP_MS * 60, light);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 0), up);
	CHECK_EQ((int)grass.at(20 * perCell, 10 * perCell, 1), up + (int)(flat * light));

	grass.fall(STEP_MS * 126, STEP_MS, ALL_PATCHES);
	CHECK_EQ((int)grass.at(45 * perCell, 45 * perCell, 0), up + 1);
	CHECK_EQ((int)grass.at(45 * perCell, 45 * perCell, 1), up - 1);
	grass.fall(STEP_MS * 200, STEP_MS, ALL_PATCHES);
	CHECK(!grass.isQuiet());	// upright, and the card not told yet
	grass.send([](int, int, int, int) {}, ALL_PATCHES);
	CHECK(grass.isQuiet());
}

TEST(a_large_map_halves_its_track_texels_until_it_fits)
{
	TerrainSnow::Tracks tracks;
	tracks.reset(700, 300);
	CHECK_EQ(tracks.width(), 700 * TerrainSnow::TRACK_TEXELS / 2);
	CHECK_EQ(tracks.height(), 300 * TerrainSnow::TRACK_TEXELS / 2);
	tracks.press(-5.0f, -5.0f, 705.0f, 305.0f, 0.3f, 0);	// off both ends
	CHECK(tracks.drivenPatches() > 0);
}
