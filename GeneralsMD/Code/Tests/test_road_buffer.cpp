/*
**	Copyright 2026 İlyas Akın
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

/*
 * W3DRoadBuffer's column count, the one rule of its road mesh that can be checked without a map: one
 * column a cell, at least two, and never more than the map is long corner to corner.  A road point far
 * outside the map (map data) used to ask for 2^31 columns on ARM64, whose conversion saturates, and the
 * loop that walks them had no other way out than a vertex budget four times the stack array it guarded.
 */
#include "test_harness.h"

#include "PreRTS.h"
#include "Common/MapObject.h"
#include "W3DDevice/GameClient/W3DRoadBuffer.h"

#include <limits>
#include <vector>

// The names the game's executable supplies, as test_install_textures supplies them.
static char s_noAppPrefix[] = "";
const Char *g_strFile = "data\\Generals.str";
const Char *g_csfFile = "data\\%s\\Generals.csf";
char *gAppPrefix = s_noAppPrefix;
RenderWindow ApplicationHWnd = NULL;
Bool ApplicationIsBorderless = FALSE;

TEST(road_columns_are_one_a_cell_at_least_two_and_never_longer_than_the_map)
{
	const Int x = 100, y = 100;								// a 100 x 100 cell map, 1,000 units a side
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(0.0f, x, y), 2);
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(5.0f, x, y), 2);
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(100.0f, x, y), 11);
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(896.0f, x, y), 91);	// Tournament Desert's longest, measured
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(1414.0f, x, y), 143);	// corner to corner
	// never farther apart than a cell: with only its two ends, the 14 units between a generated town's curve
	// and its tee had a cell of ground standing through them
	for (Real length = 0.5f; length < 1414.0f; length += 0.5f)
		CHECK(length/(W3DRoadBuffer::roadColumnCountFor(length, x, y) - 1) <= MAP_XY_FACTOR);

	// past the map: capped at its extents, where the count was the length's
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(1.0e9f, x, y), x + y + 2);
	// past the int range, and not a number: Windows' conversion, INT_MIN, then the floor of two
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(3.0e10f, x, y), 2);
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(std::numeric_limits<float>::infinity(), x, y), 2);
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(std::numeric_limits<float>::quiet_NaN(), x, y), 2);
	// no map at all: the floor
	CHECK_EQ(W3DRoadBuffer::roadColumnCountFor(500.0f, 0, 0), 2);
}

/*
 * The thinned road over a profile: how far its lines go under the ground and over it, and what is kept.
 */
struct ThinnedRoad { Real m_under, m_over; Int m_kept; };

static ThinnedRoad thinRoad(const std::vector<Real> &ground)
{
	const Int last = (Int)ground.size() - 1;
	std::vector<Int> kept(1, 0);
	Real steepest = W3DRoadBuffer::ANY_SLOPE;
	for (Int column = 1; column < last; column++)
		if (!W3DRoadBuffer::columnSpared((Real)(column - kept.back()), 1.0f, ground[kept.back()], ground[column], ground[column + 1], &steepest))
			kept.push_back(column);
	kept.push_back(last);
	ThinnedRoad road = { 0.0f, 0.0f, (Int)kept.size() };
	for (size_t k = 1; k < kept.size(); k++)
		for (Int column = kept[k - 1]; column <= kept[k]; column++) {
			const Real share = (Real)(column - kept[k - 1])/(Real)(kept[k] - kept[k - 1]);
			const Real over = ground[kept[k - 1]]*(1.0f - share) + ground[kept[k]]*share - ground[column];
			road.m_under = max(road.m_under, -over);
			road.m_over = max(road.m_over, over);
		}
	return road;
}

TEST(a_thinned_road_goes_neither_under_the_ground_nor_a_height_step_over_it)
{
	const Real STEP = 0.625f, ROUNDING = 0.001f;
	// a generated Apocalypse map's north road over a gentle brow: three cells of it were under the ground
	std::vector<Real> brow(21, 92.5f);
	brow.insert(brow.end(), 5, 91.875f);
	brow.insert(brow.end(), 5, 91.25f);
	// level, then a ramp: held to its last column alone, the road hung 4.2 over the foot of it
	std::vector<Real> ramp(20, 0.0f);
	for (Int column = 1; column <= 10; column++)
		ramp.push_back(column*STEP);
	const std::vector<Real> level(30, 91.25f);

	const std::vector<Real> *grounds[] = { &brow, &ramp, &level };
	for (const std::vector<Real> *ground : grounds) {
		const ThinnedRoad road = thinRoad(*ground);
		CHECK(road.m_under < ROUNDING);
		CHECK(road.m_over < 1.1f*STEP + ROUNDING);
		CHECK(road.m_kept < (Int)ground->size()/2);
	}
	CHECK_EQ(thinRoad(level).m_kept, 2);
}

/*
 * A road carried past the map's edge goes on along its own heading, and the join was mitered: the
 * edges' lines of two segments in one line meet only through rounding.  On the Laser General's
 * Challenge map a railway's continuation, (920,41) to (953,8) and on to (3002,-2060), put its corners
 * 785 million units out and drew the rails as triangles across the player's base (v4.5.2).
 */
TEST(road_segments_in_one_line_are_not_mitered)
{
	const Vector2 rail(953.0f - 920.0f, 8.0f - 41.0f);
	const Vector2 carried(3002.0f - 953.0f, -2060.0f - 8.0f);
	CHECK(!W3DRoadBuffer::miterWanted(rail, carried));
	CHECK(!W3DRoadBuffer::miterWanted(rail, rail));
	CHECK(!W3DRoadBuffer::miterWanted(Vector2(1.0f, 0.0f), Vector2(-1.0f, 0.0f)));		// back on itself
	CHECK(!W3DRoadBuffer::miterWanted(Vector2(1.0f, 0.0f), Vector2(1.0f, 0.01f)));		// half a degree
	// a real bend is mitered as before: two degrees, and the 26 degrees short of a curve's first step
	CHECK(W3DRoadBuffer::miterWanted(Vector2(1.0f, 0.0f), Vector2(1.0f, 0.035f)));
	CHECK(W3DRoadBuffer::miterWanted(Vector2(1.0f, 0.0f), Vector2(0.9f, 0.44f)));
	CHECK(W3DRoadBuffer::miterWanted(Vector2(0.0f, 1.0f), Vector2(1.0f, 0.0f)));
}
