// test_fire_lights.cpp: the grouping and the cap of the Firelight option.

#include "test_harness.h"

#include "W3DDevice/GameClient/FireLights.h"

using namespace FireLights;

static Flames flamesAt(float weight, float x, float y, float z)
{
	Flames flames;
	flames.add(weight, x, y, z);
	return flames;
}

static const float VIEW_CENTER[3] = { 0.0f, 0.0f, 0.0f };
static const float VIEW_EXTENT[3] = { 1000.0f, 1000.0f, 1000.0f };

TEST(flames_near_each_other_are_one_light_and_far_ones_are_two)
{
	Gather gather;
	gather.add(flamesAt(FULL_WEIGHT, 0.0f, 0.0f, 0.0f));
	gather.add(flamesAt(FULL_WEIGHT, 20.0f, 0.0f, 0.0f));
	CHECK_EQ(gather.count(), 1);
	gather.add(flamesAt(FULL_WEIGHT, 500.0f, 0.0f, 0.0f));
	CHECK_EQ(gather.count(), 2);

	Light lights[MAX_LIGHTS];
	CHECK_EQ(gather.pick(VIEW_CENTER, VIEW_EXTENT, 0, lights), 2);
	CHECK_NEAR(lights[0].x, 10.0f, 0.01f);
	CHECK_NEAR(lights[0].z, LIFT, 0.01f);
	// two systems ten units either side of the middle widen the reach past a lone one's
	CHECK(lights[0].reach > lights[1].reach);
}

TEST(a_muzzle_flare_lights_nothing_and_a_fire_comes_on_from_nothing)
{
	CHECK_EQ(strength(MIN_WEIGHT), 0.0f);
	CHECK(strength(MIN_WEIGHT + 1.0f) < 0.01f);
	CHECK_EQ(strength(FULL_WEIGHT), 1.0f);
	CHECK_EQ(strength(FULL_WEIGHT * 10.0f), 1.0f);

	Gather gather;
	gather.add(flamesAt(MIN_WEIGHT - 1.0f, 0.0f, 0.0f, 0.0f));
	Light lights[MAX_LIGHTS];
	CHECK_EQ(gather.pick(VIEW_CENTER, VIEW_EXTENT, 0, lights), 0);
}

TEST(the_strongest_fires_take_the_capped_lights)
{
	Gather gather;
	for (int i = 0; i < MAX_LIGHTS * 2; ++i)
		gather.add(flamesAt(MIN_WEIGHT + 10.0f * (float)(i + 1), (float)i * 200.0f - 2000.0f, 0.0f, 0.0f));
	const float wide[3] = { 10000.0f, 10000.0f, 10000.0f };
	Light lights[MAX_LIGHTS];
	CHECK_EQ(gather.pick(VIEW_CENTER, wide, 0, lights), (int)MAX_LIGHTS);
	const float weakestKept = strength(MIN_WEIGHT + 10.0f * (float)(MAX_LIGHTS + 1));
	for (int i = 0; i < MAX_LIGHTS; ++i)
		CHECK(lights[i].strength >= weakestKept - 0.001f);
}

static bool litAt(const Light *lights, int lit, float x, float y)
{
	for (int i = 0; i < lit; ++i)
		if (fabsf(lights[i].x - x) < 1.0f && fabsf(lights[i].y - y) < 1.0f)
			return true;
	return false;
}

TEST(equal_fires_past_the_cap_go_to_the_ones_nearer_the_view_middle)
{
	// the far one first: ranked by list order it kept its slot against a tie
	Gather gather;
	gather.add(flamesAt(FULL_WEIGHT, 900.0f, 0.0f, 0.0f));
	for (int k = 0; k < MAX_LIGHTS; ++k)
		gather.add(flamesAt(FULL_WEIGHT, (float)k * 70.0f - 385.0f, 0.0f, 0.0f));
	Light lights[MAX_LIGHTS];
	const int lit = gather.pick(VIEW_CENTER, VIEW_EXTENT, 0, lights);
	CHECK_EQ(lit, (int)MAX_LIGHTS);
	CHECK(!litAt(lights, lit, 900.0f, 0.0f));
}

TEST(a_fire_at_the_cap_keeps_its_light_until_another_beats_it_by_a_margin)
{
	Gather gather;
	Light lights[MAX_LIGHTS];
	// eleven near the middle take eleven slots every frame; A and B, far out, want the last one
	struct Frame { float ay, by; } frames[3] = { { 600.0f, -620.0f }, { 630.0f, -600.0f }, { 630.0f, -100.0f } };
	bool aLit[3], bLit[3];
	for (int f = 0; f < 3; ++f) {
		gather.clear();
		for (int k = 0; k < MAX_LIGHTS - 1; ++k)
			gather.add(flamesAt(FULL_WEIGHT, (float)k * 70.0f - 350.0f, 0.0f, 0.0f));
		gather.add(flamesAt(FULL_WEIGHT, 0.0f, frames[f].ay, 0.0f));
		gather.add(flamesAt(FULL_WEIGHT, 0.0f, frames[f].by, 0.0f));
		const int lit = gather.pick(VIEW_CENTER, VIEW_EXTENT, (unsigned int)f, lights);
		CHECK_EQ(lit, (int)MAX_LIGHTS);
		aLit[f] = litAt(lights, lit, 0.0f, frames[f].ay);
		bLit[f] = litAt(lights, lit, 0.0f, frames[f].by);
	}
	// nearer at first, A takes it; B a little nearer than A next frame is not enough to swap
	CHECK(aLit[0] && !bLit[0]);
	CHECK(aLit[1] && !bLit[1]);
	// B well inside the view is
	CHECK(bLit[2]);
}

TEST(a_fire_out_of_reach_of_the_view_is_no_light)
{
	Gather gather;
	gather.add(flamesAt(FULL_WEIGHT, 5000.0f, 0.0f, 0.0f));
	Light lights[MAX_LIGHTS];
	CHECK_EQ(gather.pick(VIEW_CENTER, VIEW_EXTENT, 0, lights), 0);
}

TEST(the_flicker_stays_in_its_band_and_moves)
{
	float low = 2.0f, high = 0.0f;
	for (unsigned int frame = 0; frame < 2000; ++frame) {
		const float f = flicker(frame, 300.0f, 700.0f);
		low = f < low ? f : low;
		high = f > high ? f : high;
	}
	CHECK(low >= 0.78f - 0.001f);
	CHECK(high <= 1.0f + 0.001f);
	CHECK(high - low > 0.1f);
}

TEST(explosions_light_wide_and_flashes_flares_and_white_bursts_stay_as_they_were)
{
	const float tankDeath = 85.0f, nuke = 450.0f, blastFade = 0.3f, flashFade = 0.1f;
	CHECK(ExplosionLights::isExplosion(tankDeath, 1.0f, blastFade, 1.0f, 0.59f, 0.27f));
	CHECK(ExplosionLights::isExplosion(tankDeath, 1.0f, blastFade, 0.1f, 0.059f, 0.027f));	// nearly faded
	CHECK(ExplosionLights::isExplosion(tankDeath, 1.0f, blastFade, 0.27f, 0.43f, 1.0f));	// an EMP's blue
	CHECK(ExplosionLights::isExplosion(70.0f, 1.0f, 5.0f / 30.0f, 1.0f, 0.59f, 0.27f));	// a tank shell, 250 ms in the data
	CHECK(!ExplosionLights::isExplosion(20.0f, 1.0f, blastFade, 1.0f, 1.0f, 0.5f));	// a rifle
	CHECK(!ExplosionLights::isExplosion(61.0f, 1.0f, flashFade, 1.0f, 0.5f, 0.5f));	// a heroic Comanche's gun
	CHECK(!ExplosionLights::isExplosion(61.0f, 1.0f, blastFade, 0.86f, 0.78f, 1.0f));	// the Particle Cannon's foot
	CHECK(!ExplosionLights::isExplosion(95.0f, 55.0f, blastFade, 1.0f, 0.86f, 0.62f));	// a decoy flare
	CHECK(!ExplosionLights::isExplosion(nuke, 1.0f, 2.0f, 1.0f, 0.96f, 0.88f));
	CHECK(!ExplosionLights::isExplosion(0.0f, 5.0f, blastFade, 1.0f, 0.0f, 0.0f));	// a police car, no pulse

	const ExplosionLights::Light blast = ExplosionLights::fromRange(tankDeath);
	CHECK(blast.reach > 1.5f * tankDeath);
	CHECK(blast.lift > 0.0f && blast.lift < blast.reach);
	CHECK(blast.inner < blast.reach);
	CHECK_NEAR(ExplosionLights::fromRange(nuke).reach, nuke, 0.01f);
	CHECK(ExplosionLights::fromRange(300.0f).reach <= ExplosionLights::MAX_REACH);
	CHECK(ExplosionLights::fromRange(nuke).lift <= ExplosionLights::MAX_LIFT);

	const float noon[3] = { 1.38f, 1.35f, 1.08f }, night[3] = { 0.29f, 0.39f, 0.87f };
	CHECK_EQ(ExplosionLights::roomOn(noon), 0.0f);
	CHECK_NEAR(ExplosionLights::roomOn(night), ExplosionLights::DARK_ROOM, 0.001f);
}

TEST(night_lights_take_lit_window_models_and_lamps_by_their_names)
{
	// EA's night models, pristine, damaged, snowy and the animated ones, light
	CHECK(NightLights::isLitNightModel("CBTownHs01_N"));
	CHECK(NightLights::isLitNightModel("CBAirport_DN"));
	CHECK(NightLights::isLitNightModel("ABBtCmdHQ_NS"));
	CHECK(NightLights::isLitNightModel("NBPowerPlant_A4N"));
	// the day's, the rubble's, the wreck's and no model at all do not
	CHECK(!NightLights::isLitNightModel("CBTownHs01"));
	CHECK(!NightLights::isLitNightModel("CBTownHs01_D"));
	CHECK(!NightLights::isLitNightModel("CBTownHs01_RN"));
	CHECK(!NightLights::isLitNightModel("CBTownHs01_EN"));
	CHECK(!NightLights::isLitNightModel("None"));
	CHECK(!NightLights::isLitNightModel("UBSNATK_Sanm"));
	CHECK(!NightLights::isLitNightModel("UBSNKATK_1ANM"));

	CHECK_EQ(NightLights::kindOfModel("pmstrtlamp"), NightLights::LAMP);
	CHECK_EQ(NightLights::kindOfModel("CBStadLight"), NightLights::LAMP);
	CHECK_EQ(NightLights::kindOfModel("PEStrtLamp_D"), NightLights::NONE);
	CHECK_EQ(NightLights::kindOfModel("Searchlight"), NightLights::SPOT);
	CHECK_EQ(NightLights::kindOfModel("CBTownHs01_N"), NightLights::NONE);
}

TEST(a_building_lights_past_its_walls_and_never_glows_and_a_lamp_does)
{
	const NightLights::Light house = NightLights::building(0.0f, 0.0f, 0.0f, 40.0f, 30.0f, 50.0f);
	CHECK(house.reach > 50.0f + 40.0f);	// past the walls, half diagonal 50
	CHECK(house.inner < 50.0f);
	CHECK(house.z > 0.0f && house.z < 50.0f);
	CHECK_EQ(house.glowSize, 0.0f);
	// a traced ray ends past the corners, half diagonal 50, and short of the light's own reach
	CHECK(house.hull >= 50.0f - 0.01f && house.hull < house.reach);
	const NightLights::Light lamp = NightLights::lamp(0.0f, 0.0f, 30.0f, 30.0f);
	CHECK_EQ(lamp.hull, 0.0f);
	CHECK(lamp.glowSize > 0.0f);
	CHECK(lamp.z < 30.0f);
	CHECK(lamp.reach >= 70.0f);
}

TEST(a_reactor_lights_green_an_airfield_cold_and_any_other_building_warm)
{
	const NightLights::Light warm = NightLights::building(0.0f, 0.0f, 0.0f, 40.0f, 30.0f, 50.0f);
	NightLights::Light reactor = warm, airfield = warm, barracks = warm;
	NightLights::colourByModel("ABPWRPLANT_DNS", reactor);
	NightLights::colourByModel("ABArFrcCmd_N", airfield);
	NightLights::colourByModel("ABBarracks_N", barracks);
	CHECK(reactor.green > reactor.red && reactor.green > reactor.blue);
	CHECK(airfield.blue > airfield.red);
	CHECK_EQ(barracks.red, warm.red);
	CHECK_EQ(barracks.green, warm.green);
	CHECK_EQ(barracks.blue, warm.blue);
	NightLights::colourByModel("AB", barracks);	// shorter than any name in the table
	CHECK_EQ(barracks.green, warm.green);
}

TEST(lamp_props_come_on_one_by_one_through_the_dusk)
{
	int lit[3] = { 0, 0, 0 };
	const float amounts[3] = { 0.3f, 0.5f, 0.7f };
	for (int a = 0; a < 3; ++a)
		for (int i = 0; i < 200; ++i)
			lit[a] += NightLights::propLit(amounts[a], 37.0f * i, 91.0f * i) ? 1 : 0;
	CHECK_EQ(lit[0], 0);
	CHECK(lit[1] > 20 && lit[1] < 180);
	CHECK_EQ(lit[2], 200);
	CHECK(!NightLights::propLit(0.0f, 0.0f, 0.0f));
}
