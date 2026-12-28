// test_cliff_walls.cpp: rock walls grown from a height map (W3DDevice/GameClient/CliffWalls.h).
// The same heights grow the same wall whether the map is grown whole or in chunks, every stretch
// looks down its own hill, a rock has no hole in it, and the ground under a wall stops at its line.

#include "test_harness.h"

#include "W3DDevice/GameClient/CliffWalls.h"

#include <algorithm>
#include <map>
#include <math.h>
#include <string.h>
#include <tuple>
#include <vector>

using namespace CliffWalls;

namespace {

const int SIZE = 40;
const int PLATEAU = 72;		// 45 world units
const int RAMP_STEP = 12;	// 7.5 world units a cell, under a cliff

// A square plateau with a ramp down its south side, or none, and a lone knoll in the north east.
std::vector<unsigned char> plateauMap(bool ramp = true)
{
	std::vector<unsigned char> data((size_t)SIZE * SIZE, 0);
	for (int y = 10; y <= 24; ++y)
		for (int x = 8; x <= 26; ++x)
			data[(size_t)y * SIZE + x] = PLATEAU;
	for (int step = 1; ramp && step < 6; ++step)
		for (int x = 14; x <= 17; ++x)
			data[(size_t)(10 - step) * SIZE + x] = (unsigned char)(PLATEAU - step * RAMP_STEP);
	for (int y = 31; y <= 33; ++y)
		for (int x = 31; x <= 33; ++x)
			data[(size_t)y * SIZE + x] = PLATEAU / 2;
	return data;
}

Heights heightsOf(const std::vector<unsigned char> &data)
{
	const Heights h = { &data[0], SIZE, SIZE, true };
	return h;
}

bool sameRock(const RockVertex &a, const RockVertex &b) { return memcmp(&a, &b, sizeof(a)) == 0; }

// The pathfinder calls a cell whose corners differ by a wall a cliff, and shuts the cells round it too.
bool onOpenGround(const Heights &h, const Point &at)
{
	const int cellX = (int)floor(at.x / CELL), cellY = (int)floor(at.y / CELL);
	for (int y = (std::max)(cellY - 1, 0); y <= (std::min)(cellY + 1, SIZE - 2); ++y)
		for (int x = (std::max)(cellX - 1, 0); x <= (std::min)(cellX + 1, SIZE - 2); ++x)
		{
			const int corners[4] = { h.at(x, y), h.at(x + 1, y), h.at(x, y + 1), h.at(x + 1, y + 1) };
			if (isCut(*std::min_element(corners, corners + 4), *std::max_element(corners, corners + 4)))
				return false;
		}
	return true;
}

// Every rock vertex of the map grown in squares of cells: in one mesh there is no room for them all.
std::vector<RockVertex> rocksOf(const Heights &h, int cells, size_t &lids)
{
	std::vector<RockVertex> rocks;
	const std::vector<unsigned char> ledge = ledges(h);
	lids = 0;
	for (int y = 0; y < SIZE - 1; y += cells)
		for (int x = 0; x < SIZE - 1; x += cells)
		{
			const Mesh square = grown(h, SANDSTONE, ledge, x, y, x + cells - 1, y + cells - 1);
			CHECK(!square.full);
			lids += square.lids.size();
			rocks.insert(rocks.end(), square.rocks.begin(), square.rocks.end());
		}
	return rocks;
}

// The same, sorted so the squares' size does not show.
std::vector<std::tuple<float, float, float, float, float> > grownInSquares(const Heights &h, int cells, size_t &lids)
{
	std::vector<std::tuple<float, float, float, float, float> > places;
	for (const RockVertex &vertex : rocksOf(h, cells, lids))
		places.push_back(std::make_tuple(vertex.at.x, vertex.at.y, vertex.at.z, vertex.normal.x, vertex.tone.red));
	std::sort(places.begin(), places.end());
	return places;
}

}  // namespace

TEST(a_wall_is_the_same_in_chunks_of_any_size)
{
	const std::vector<unsigned char> data = plateauMap();
	const Heights h = heightsOf(data);
	size_t lids, otherLids;
	const auto rocks = grownInSquares(h, 8, lids);
	const auto otherRocks = grownInSquares(h, 13, otherLids);
	CHECK(rocks.size() > 10000);
	CHECK(rocks == otherRocks);
	CHECK(lids > 0);
	CHECK_EQ(lids, otherLids);
}

TEST(an_edit_moves_no_rock_beyond_its_reach)
{
	std::vector<unsigned char> data = plateauMap();
	const Mesh before = grown(heightsOf(data), SANDSTONE, ledges(heightsOf(data)), 6, 12, 10, 20);
	data[(size_t)32 * SIZE + 20] = PLATEAU;		// more than REACH cells from the plateau's west side
	const Mesh after = grown(heightsOf(data), SANDSTONE, ledges(heightsOf(data)), 6, 12, 10, 20);
	CHECK(before.rocks.size() > 1000);
	CHECK_EQ(before.rocks.size(), after.rocks.size());
	for (size_t i = 0; i < before.rocks.size() && i < after.rocks.size(); ++i)
		CHECK(sameRock(before.rocks[i], after.rocks[i]));
}

TEST(every_stretch_looks_down_its_own_hill)
{
	const std::vector<unsigned char> data = plateauMap();
	const Heights h = heightsOf(data);
	const Line line = traced(h, 0, 0, SIZE - 2, SIZE - 2);
	int ends = 0;
	for (const Node &node : line.nodes)
	{
		CHECK(node.neighbours >= 1 && node.neighbours <= 3);
		CHECK(node.top >= node.foot);
		CHECK(hypot(node.at.x - node.home.x, node.at.y - node.home.y) < CELL);
		if (node.neighbours == 1) ++ends;
	}
	CHECK_EQ(ends, 2);		// one on either side of the ramp, and none round the knoll
	for (const Piece &piece : line.pieces)
	{
		const Flat &start = line.nodes[piece.start].at, &end = line.nodes[piece.end].at;
		int highest = 0;
		for (int k = 1; k < 4; ++k)
			if (h.at(piece.cellX + (k & 1), piece.cellY + (k >> 1)) > h.at(piece.cellX + (highest & 1), piece.cellY + (highest >> 1)))
				highest = k;
		const float x = (piece.cellX + (highest & 1)) * CELL - 0.5f * (start.x + end.x);
		const float y = (piece.cellY + (highest >> 1)) * CELL - 0.5f * (start.y + end.y);
		CHECK(x * piece.outward.x + y * piece.outward.y < 0.5f);
		CHECK_NEAR(piece.outward.x * piece.outward.x + piece.outward.y * piece.outward.y, 1.0f, 1e-3f);
	}
}

TEST(a_boulder_has_no_open_side_and_looks_outward)
{
	for (int seed = 1; seed <= 40; ++seed)
	{
		Rolls rolls({ seed });
		const Solid solid = boulder(rolls, 2.0f);
		std::map<std::pair<std::tuple<int, int, int>, std::tuple<int, int, int> >, int> sides;
		for (const Face &face : solid)
		{
			const Point normal = facing(face);
			CHECK(normal.x * face[0].x + normal.y * face[0].y + normal.z * face[0].z > 0.0f);
			for (size_t i = 0; i < face.size(); ++i)
			{
				const Point &a = face[i], &b = face[(i + 1) % face.size()];
				auto key = [](const Point &p) { return std::make_tuple((int)floor(p.x * 100 + 0.5f), (int)floor(p.y * 100 + 0.5f), (int)floor(p.z * 100 + 0.5f)); };
				if (key(a) != key(b))
					++sides[key(a) < key(b) ? std::make_pair(key(a), key(b)) : std::make_pair(key(b), key(a))];
			}
		}
		int open = 0;
		for (const auto &side : sides)
			if (side.second != 2) ++open;
		// two corners a hundredth apart may round to different keys now and then
		CHECK(open <= 4);
	}
}

TEST(placing_a_rock_does_not_turn_it_inside_out)
{
	const std::vector<unsigned char> data = plateauMap();
	const Heights h = heightsOf(data);
	const Line none;
	Mesh mesh;
	Grower grower(h, SANDSTONE, none, mesh);
	Rolls rolls({ 5 });
	grower.place(boulder(rolls, 2.0f), { 0.0f, 0.0f, 0.0f }, { 0.6f, 0.8f }, -1.0f, 1.0f, 1.0f, 1.0f);
	CHECK(!mesh.rocks.empty());
	for (const RockVertex &vertex : mesh.rocks)
		CHECK(vertex.normal.x * vertex.at.x + vertex.normal.y * vertex.at.y + vertex.normal.z * vertex.at.z > 0.0f);
}

TEST(no_rock_lies_where_a_unit_can_stand)
{
	const std::vector<unsigned char> data = plateauMap();
	const Heights h = heightsOf(data);
	int spilt = 0;
	size_t lids;
	for (const RockVertex &vertex : rocksOf(h, 8, lids))
		spilt += onOpenGround(h, vertex.at);
	CHECK_EQ(spilt, 0);
}

TEST(rock_is_strewn_on_a_summit_no_ramp_leads_to)
{
	const std::vector<unsigned char> data = plateauMap(false);
	const Heights h = heightsOf(data);
	const std::vector<unsigned char> ledge = ledges(h);
	CHECK(ledge[(size_t)17 * SIZE + 17] > 0);			// the plateau's middle
	CHECK_EQ((int)ledge[(size_t)17 * SIZE + 7], 0);		// its wall
	CHECK_EQ((int)ledge[(size_t)17 * SIZE + 6], 0);		// the foot, a cell from open ground
	CHECK_EQ((int)ledge[(size_t)3 * SIZE + 3], 0);
	int strewn = 0;
	size_t lids;
	for (const RockVertex &vertex : rocksOf(h, 8, lids))
		if (onOpenGround(h, vertex.at))
		{
			++strewn;
			CHECK(vertex.at.z > PLATEAU * HEIGHT_STEP - 5.0f);
		}
	CHECK(strewn > 500);
}

TEST(units_reach_the_level_ground_round_their_entries_alone)
{
	const std::vector<unsigned char> data = plateauMap(false);
	const Heights h = heightsOf(data);
	const size_t plain = (size_t)3 * SIZE + 3, summit = (size_t)17 * SIZE + 17, farRim = (size_t)17 * SIZE + 11;

	const std::vector<unsigned char> fromPlain = ledges(h, { (int)plain });
	CHECK_EQ((int)fromPlain[plain], 0);
	CHECK(fromPlain[summit] > 0);

	const std::vector<unsigned char> fromSummit = ledges(h, { (int)farRim });
	CHECK_EQ((int)fromSummit[summit], 0);
	CHECK(fromSummit[plain] > 0);
	CHECK(fromSummit[plain] < fromPlain[summit]);		// wide ground gets fewer

	const std::vector<unsigned char> fromBoth = ledges(h, { (int)plain, (int)farRim });
	CHECK_EQ((int)fromBoth[plain], 0);
	CHECK_EQ((int)fromBoth[summit], 0);
}

TEST(a_lid_faces_the_sky_and_lies_on_the_plateau)
{
	const std::vector<unsigned char> data = plateauMap();
	const Mesh mesh = grown(heightsOf(data), SANDSTONE, ledges(heightsOf(data)), 6, 14, 10, 20);	// the straight west side
	CHECK(!mesh.lids.empty());
	const float top = PLATEAU * HEIGHT_STEP;
	for (const Lid &lid : mesh.lids)
	{
		CHECK(facing(Face(lid.corner, lid.corner + 4)).z > 0.0f);
		for (int k = 0; k < 4; ++k)
			CHECK(lid.corner[k].z > top - 1.0f && lid.corner[k].z < top + 1.0f);
	}
}

TEST(a_wall_cell_is_never_cut_through_its_lone_corner)
{
	std::vector<unsigned char> data((size_t)SIZE * SIZE, 0);
	const Heights h = heightsOf(data);
	const int X = 5, Y = 5;
	for (int lone = 0; lone < 4; ++lone)
		for (int lonely : { 0, PLATEAU })
		{
			for (int k = 0; k < 4; ++k)
				data[(size_t)(Y + (k >> 1)) * SIZE + X + (k & 1)] = (unsigned char)(k == lone ? lonely : PLATEAU - lonely);
			const bool onFirstDiagonal = lone == 0 || lone == 3;	// from (X, Y), the one an unflipped cell is cut by
			for (bool asked : { false, true })
				CHECK_EQ(TerrainSubdivide::drawnFlip(h, X, Y, asked), onFirstDiagonal);
		}
	for (bool asked : { false, true })
		CHECK_EQ(TerrainSubdivide::drawnFlip(h, X + 10, Y, asked), asked);
}

TEST(the_rim_a_player_cannot_see_the_drop_of_has_more_stones)
{
	const std::vector<unsigned char> data = plateauMap(false);
	size_t lids;
	int north = 0, south = 0;
	for (const RockVertex &rock : rocksOf(heightsOf(data), 8, lids))
		if (rock.at.z > (PLATEAU + 1) * HEIGHT_STEP && rock.at.x > 9 * CELL && rock.at.x < 25 * CELL)
		{
			north += rock.at.y > 24 * CELL && rock.at.y < 26 * CELL;
			south += rock.at.y > 8 * CELL && rock.at.y < 10 * CELL;
		}
	CHECK(south > 0);
	CHECK(north > south * 3 / 2);
}

TEST(the_turf_of_a_ledge_stays_off_the_wall_behind_it)
{
	const int LEDGE = PLATEAU / 2;
	std::vector<unsigned char> data((size_t)SIZE * SIZE, 0);
	for (int y = 20; y < SIZE; ++y)
		for (int x = 0; x < SIZE; ++x)
			data[(size_t)y * SIZE + x] = (unsigned char)(y > 20 ? PLATEAU : LEDGE);		// one sample wide
	const Mesh mesh = grown(heightsOf(data), SANDSTONE, ledges(heightsOf(data)), 15, 18, 22, 22);
	int onLedge = 0;
	for (const Lid &lid : mesh.lids)
		for (int k = 0; k < 4 && lid.cellY == 19; ++k)
		{
			++onLedge;
			CHECK(lid.corner[k].z < (LEDGE + 2) * HEIGHT_STEP);
		}
	CHECK(onLedge > 0);
}

TEST(the_ground_stops_at_the_wall)
{
	const std::vector<unsigned char> data = plateauMap();
	const Heights h = heightsOf(data);
	// the plateau's west side: samples 7 and 8 of row 16 are its foot and its rim
	CHECK_EQ(TerrainSubdivide::height(h, 2 * 7 + 1, 2 * 16, false), 0.0f);
	CHECK_EQ(TerrainSubdivide::height(h, 2 * 7 + 1, 2 * 16 + 1, false), 0.0f);
	CHECK_EQ(TerrainSubdivide::height(h, 2 * 8, 2 * 16, false), (float)PLATEAU);
	// a corner cut off: the middle goes with the three samples on its side
	CHECK_EQ(TerrainSubdivide::height(h, 2 * 7 + 1, 2 * 9 + 1, false), 0.0f);
	// where a wall runs out the middle lies halfway, as the wall's own end does
	const Line line = traced(h, 0, 0, SIZE - 2, SIZE - 2);
	for (const Node &node : line.nodes)
		if (node.neighbours == 1)
			CHECK_NEAR(TerrainSubdivide::height(h, (int)(node.home.x / 5.0f), (int)(node.home.y / 5.0f), false) * HEIGHT_STEP, node.top, 1e-3f);
	// and a map without walls keeps the plane it always had
	Heights bare = h;
	bare.walled = false;
	CHECK_EQ(TerrainSubdivide::height(bare, 2 * 7 + 1, 2 * 16, false), 0.5f * PLATEAU);
}
