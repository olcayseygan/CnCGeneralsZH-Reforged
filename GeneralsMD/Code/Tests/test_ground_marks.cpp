// test_ground_marks.cpp: the cap and the fade of the Battle Marks option's ring.

#include "test_harness.h"

#include "W3DDevice/GameClient/GroundMarks.h"
#include "W3DDevice/GameClient/StructureCollapse.h"

using namespace GroundMarks;

TEST(a_collapsing_building_waits_a_beat_then_gets_faster_and_is_under_by_its_time)
{
	using namespace StructureCollapse;
	CHECK_EQ(sunk(0.1f, 1.5f), 0.0f);
	CHECK(sunk(0.6f, 1.5f) < 0.5f * sunk(1.2f, 1.5f));
	CHECK_EQ(sunk(1.5f, 1.5f), 1.0f);
	CHECK(sinkSeconds(20.0f) < sinkSeconds(60.0f));
	CHECK_EQ(sinkSeconds(1000.0f), 2.5f);
}

TEST(a_mark_holds_then_fades_to_nothing)
{
	CHECK_EQ(strength(0), 1.0f);
	CHECK_EQ(strength(HOLD_FRAMES), 1.0f);
	CHECK_NEAR(strength(HOLD_FRAMES + FADE_FRAMES / 2), 0.5f, 0.001f);
	CHECK_EQ(strength(HOLD_FRAMES + FADE_FRAMES), 0.0f);
	CHECK_EQ(strength(HOLD_FRAMES + FADE_FRAMES + 1), 0.0f);
}

TEST(the_ring_never_holds_more_than_its_cap_and_the_oldest_goes_first)
{
	Ring ring;
	CHECK(ring.empty());
	const int extra = 10;
	for (int i = 0; i < CAPACITY + extra; ++i)
		ring.add((float)i * 1000.0f, 0.0f, 10.0f, 0, (unsigned int)i);
	CHECK_EQ(ring.newest(0).born, (unsigned int)(CAPACITY + extra - 1));
	CHECK_EQ(ring.newest(CAPACITY - 1).born, (unsigned int)extra);
}

TEST(a_mark_on_a_like_one_renews_it_and_takes_no_slot)
{
	Ring ring;
	ring.add(100.0f, 100.0f, 10.0f, 0, 1);
	ring.add(102.0f, 99.0f, 11.0f, 3, 50);	// another burn on the same spot
	CHECK_EQ(ring.newest(0).born, 50u);
	CHECK_EQ(ring.newest(1).radius, 0.0f);
	ring.add(100.0f, 100.0f, 10.0f, CRACKS, 60);	// not a burn: both stay
	CHECK_EQ(ring.newest(0).type, (int)CRACKS);
	CHECK_EQ(ring.newest(1).born, 50u);
}

TEST(a_spot_gets_one_crater_however_often_it_is_hit)
{
	Craters craters;
	CHECK(craters.add(100.0f, 100.0f, 10.0f));
	for (int i = 0; i < 50; ++i)
		CHECK(!craters.add(100.0f + (float)(i % 7), 100.0f - (float)(i % 5), 10.0f + (float)(i % 3)));
	CHECK_EQ(craters.held(), 1);
	CHECK_EQ(craters.newest(0).radius, 10.0f);	// never deepened or widened
	CHECK(!craters.add(112.0f, 100.0f, 8.0f));	// inside 1.25 of the larger radius
	CHECK(craters.add(113.0f, 100.0f, 8.0f));	// just past it
	CHECK_EQ(craters.held(), 2);
}

TEST(craters_stop_at_their_cap_and_the_oldest_is_reused)
{
	Craters craters;
	for (int i = 0; i < CRATER_CAPACITY + 5; ++i)
		CHECK(craters.add((float)i * 100.0f, 0.0f, 10.0f));
	CHECK_EQ(craters.held(), (int)CRATER_CAPACITY);
	CHECK_EQ(craters.newest(0).x, (float)(CRATER_CAPACITY + 4) * 100.0f);
	CHECK_EQ(craters.newest(CRATER_CAPACITY - 1).x, 500.0f);	// the first five gave way
	CHECK(craters.add(0.0f, 0.0f, 10.0f));	// the first one's spot is free again
	craters.clear();
	CHECK(craters.empty());
}

TEST(the_crater_picture_is_the_ground_at_its_rim_and_a_lit_bowl_inside)
{
	// sun from +x, 45 degrees up
	const float s = 0.70710678f;
	for (int look = 0; look < CRATER_LOOKS; ++look) {
		CHECK_EQ((int)craterTexel(1.0f, 0.0f, s, 0.0f, s, 0, look), 128);
		CHECK_EQ((int)craterTexel(-0.7f, 0.75f, s, 0.0f, s, 0, look), 128);
		CHECK(abs((int)craterTexel(0.95f, 0.0f, s, 0.0f, s, 0, look) - 128) <= 3);	// feathered out by the edge
		// the wall under the sun (+x) is darker than the far one facing it, but softly
		int darkest = 255, brightest = 0;
		for (float r = 0.1f; r < 0.4f; r += 0.02f) {
			const int nearWall = craterTexel(r, 0.0f, s, 0.0f, s, 0, look);
			const int farWall = craterTexel(-r, 0.0f, s, 0.0f, s, 0, look);
			darkest = nearWall < darkest ? nearWall : darkest;
			brightest = farWall > brightest ? farWall : brightest;
		}
		CHECK(brightest - darkest > 10);
		CHECK(darkest > 30);
		// and the middle is sooted darker than the ground
		CHECK(craterTexel(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0, look) < 120);
		// every shape's disc border texel is the ground's own grey, even under a low sun: past it the slot is
		// ground grey too, which the turned grid reads beyond the rim
		const int side = CRATER_DISC_SIDE;
		for (unsigned int shape = 0; shape < CRATER_VARIANTS; ++shape) {
			for (int i = 0; i < side; ++i) {
				const float t = 2.0f * (i + 0.5f) / side - 1.0f;
				const float edge = 2.0f * (side - 0.5f) / side - 1.0f;
				CHECK_EQ((int)craterTexel(t, -edge, 0.98f, 0.0f, 0.2f, shape, look), 128);
				CHECK_EQ((int)craterTexel(t, edge, 0.98f, 0.0f, 0.2f, shape, look), 128);
				CHECK_EQ((int)craterTexel(-edge, t, 0.0f, 0.98f, 0.2f, shape, look), 128);
				CHECK_EQ((int)craterTexel(edge, t, 0.0f, 0.98f, 0.2f, shape, look), 128);
			}
		}
	}
}

TEST(each_crater_shape_is_lumpy_and_its_own)
{
	// the bowl's edge sits at a different radius round the circle: walk it and see the outline wander
	for (unsigned int shape = 0; shape < CRATER_VARIANTS; ++shape) {
		float nearest = 1.0f, farthest = 0.0f;
		for (int k = 0; k < 64; ++k) {
			const float a = 6.2831853f * k / 64.0f;
			for (float r = 0.0f; r < 1.0f; r += 0.005f) {
				if (craterHeight(r * cosf(a), r * sinf(a), shape, craterLook(CRATER_LOOK)) >= 0.0f) {
					nearest = r < nearest ? r : nearest;
					farthest = r > farthest ? r : farthest;
					break;
				}
			}
		}
		CHECK(farthest - nearest > 0.05f);
	}
	// two shapes differ at the same point, and one spot always picks the same shape
	int differ = 0;
	for (int k = 0; k < 16; ++k) {
		const float a = 6.2831853f * k / 16.0f;
		differ += craterTexel(0.6f * cosf(a), 0.6f * sinf(a), 0.6f, 0.0f, 0.8f, 0)
			!= craterTexel(0.6f * cosf(a), 0.6f * sinf(a), 0.6f, 0.0f, 0.8f, 1);
	}
	CHECK(differ > 4);
	CHECK_EQ(craterSpotHash(1660.0f, 3800.0f), craterSpotHash(1660.0f, 3800.0f));
	CHECK_NE(craterSpotHash(1660.0f, 3800.0f), craterSpotHash(1660.0f, 3540.0f));
}

TEST(a_turned_crater_grid_never_reaches_the_next_slots_rim)
{
	// the smallest crater (radius 8, drawn at its smallest size) on a grid overhanging 9.99 units each way,
	// turned 45 degrees: its corner in discs from the middle, against the next slot's middle less that
	// shape's 0.97 half-disc rim
	const float drawn = 8.0f * CRATER_DRAW_SCALE * 0.85f;
	const float corner = (drawn + 9.99f) / (2.0f * drawn) * 1.41421356f;
	const float nextRim = (float)CRATER_SLOT_SIDE / CRATER_DISC_SIDE - 0.5f * 0.97f;
	CHECK(corner < nextRim);
}

TEST(a_ring_of_spent_marks_says_so)
{
	Ring ring;
	CHECK(!ring.anyLeft(0));
	ring.add(0.0f, 0.0f, 10.0f, 0, 5);
	CHECK(ring.anyLeft(5));
	CHECK(!ring.anyLeft(5 + HOLD_FRAMES + FADE_FRAMES));
	ring.clear();
	CHECK(ring.empty());
}
