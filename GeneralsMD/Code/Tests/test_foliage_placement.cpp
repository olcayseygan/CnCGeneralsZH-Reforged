// test_foliage_placement.cpp: where the GroundFoliage option's grass stands
// (W3DDevice/GameClient/FoliagePlacement.h).  Blends average, blocked cells grow nothing, a tuft is a
// function of its cell alone, the rank's prefix is an even subset, a turned footprint clears exactly
// the cells whose centres it covers, and every sway type is one Trees.vso has a constant for.

#include "test_harness.h"

#include "W3DDevice/GameClient/FoliagePlacement.h"
#include "W3DDevice/GameClient/GrassDetail.h"
#include "W3DDevice/GameClient/GrassArt.h"
#include "W3DDevice/GameClient/ShrubArt.h"
#include "W3DDevice/GameClient/TextRing.h"

#include <math.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace FoliagePlacement;

TEST(a_grown_tree_stands_for_eas_model_and_is_the_same_one_every_match)
{
	const FractalKind *bare = fractalKind("ptoakfall1");	// the map files spell it in any case
	CHECK(bare != 0);
	if (bare != 0)
		CHECK_STR(bare->shape, "Late");
	CHECK(fractalKind("PTPine01_hi") != 0 && fractalKind("PTPine01") != fractalKind("PTPine01_hi"));
	// the leafless ones too, PTPine03_S being a dead pine and no snowy one
	CHECK(fractalKind("PTPine03_S") != 0 && fractalKind("PTXBirch05") != 0 && fractalKind("PTXOak04") != 0);
	// the snowy ones, the bushes and whatever a mod adds keep their own model
	CHECK(fractalKind("PTPine01_s") == 0 && fractalKind("PTBush01") == 0 && fractalKind("PTOak0") == 0);
	CHECK(fractalKind("") == 0 && fractalKind(0) == 0);

	int drawn[FRACTAL_VARIANTS] = { 0 };
	for (int y = -20; y < 20; ++y)
		for (int x = -20; x < 20; ++x)
		{
			const int variant = fractalVariant(x*25.5f, y*25.5f);
			CHECK(variant >= 0 && variant < FRACTAL_VARIANTS);
			CHECK_EQ(variant, fractalVariant(x*25.5f, y*25.5f));
			drawn[variant]++;
		}
	for (int i = 0; i < FRACTAL_VARIANTS; ++i)
		CHECK(drawn[i] > 1600/FRACTAL_VARIANTS/2);
}

// A grown tree wears its own picture, named after the stock one it stands for.  A model or a picture that
// is missing from the masters costs the player that kind of tree without a word: the stock one is drawn.
TEST(every_grown_tree_ships_its_models_and_a_picture_the_atlas_takes)
{
	const std::filesystem::path art = std::filesystem::path(ZH_CODE_DIR) / "Data" / "Art";
	const std::string PREFIX = "Fractal";
	const int STOCK_TEXTURES = 32, PICTURE_PIXELS = 256, RUN_LENGTH_TARGA = 10, BITS = 32;
	int pictures = 0;
	for (const auto &file : std::filesystem::directory_iterator(art / "Textures"))
	{
		const std::string stem = file.path().stem().string();
		if (stem.rfind(PREFIX, 0) != 0)
			continue;
		++pictures;
		// EA named each texture after a model that wears it
		const FractalKind *kind = fractalKind(stem.c_str() + PREFIX.size());
		CHECK(kind != 0);
		for (int variant = 0; kind != 0 && variant < FRACTAL_VARIANTS; ++variant)
			CHECK(std::filesystem::exists(art / "W3D" / (PREFIX + kind->shape + std::to_string(variant) + ".w3d")));
		unsigned char header[18] = { 0 };
		std::ifstream(file.path(), std::ios::binary).read((char *)header, sizeof(header));
		CHECK_EQ((int)header[2], RUN_LENGTH_TARGA);
		CHECK_EQ(header[12] | header[13] << 8, PICTURE_PIXELS);
		CHECK_EQ(header[14] | header[15] << 8, PICTURE_PIXELS);
		CHECK_EQ((int)header[16], BITS);
	}
	CHECK_EQ(pictures, STOCK_TEXTURES);
}

TEST(a_tree_sways_under_a_passing_aircraft_and_stands_still_again)
{
	float x, y;
	airPush(200, 0, 100, 20, x, y);
	CHECK(x == 0 && y == 0);
	airPush(0, 0, 0, 20, x, y);
	CHECK(x == 0 && y == 0);
	airPush(85, 0, 100, 20, x, y);
	CHECK(x < 0 && y == 0);	// away from an aircraft to its east
	CHECK_NEAR(-x, MOST_AIR_LEAN, 0.1f*MOST_AIR_LEAN);
	float droneX;
	airPush(85, 0, 100, 5, droneX, y);
	CHECK_NEAR(droneX, x/3, 0.0001f);

	const float TICK = 1.0f/30;
	AirSway sway;
	CHECK(!sway.step(TICK) && sway.x == 0);
	float most = 0, least = 0;
	// a jet at 175 a second from one edge of its reach to the other
	for (float east = -150; east < 150; east += 175*TICK)
	{
		airPush(east, 0, 100, 20, x, y);
		sway.push(x, y);
		sway.step(TICK);
		most = std::max(most, sway.x);
		least = std::min(least, sway.x);
	}
	CHECK(most > 0.3f*MOST_AIR_LEAN && least < -0.3f*MOST_AIR_LEAN);
	int ticks = 0;
	while (sway.step(TICK) && ticks < 300)
	{
		CHECK(fabsf(sway.x) < 1.5f*MOST_AIR_LEAN);
		++ticks;
	}
	CHECK(ticks > 30 && ticks < 180);
	CHECK(sway.x == 0 && sway.speedX == 0);

	// a hover holds it leaning, and then nothing of it has to be drawn again
	bool moving = true;
	for (int tick = 0; tick < 300; ++tick)
	{
		airPush(-85, 0, 100, 20, x, y);
		sway.push(x, y);
		moving = sway.step(TICK);
	}
	CHECK(!moving);
	CHECK_NEAR(sway.x, x, 0.001f);

	// a blast's wind leans it further than any aircraft, and it comes to rest there too
	AirSway blown;
	const float BLAST = 2*MOST_AIR_LEAN;
	for (int tick = 0; tick < 300; ++tick)
	{
		blown.blow(BLAST, 0);
		moving = blown.step(TICK);
	}
	CHECK(!moving);
	CHECK_NEAR(blown.x, BLAST, 0.001f);
}

/// A name bent into a ring begins at the top and goes clockwise, its letters' tops outwards, and leaves the middle empty.
TEST(a_ring_of_text_reads_clockwise_from_the_top)
{
	const int WIDE = 400, TALL = 60, SIDE = 256, HALF = SIDE/2;
	std::vector<unsigned char> strip(WIDE*TALL, 0), ring(SIDE*SIDE);
	for (int row = 0; row < TALL/2; ++row)		// only the upper half of the first half of the words
		for (int column = 0; column < WIDE/2; ++column)
			strip[row*WIDE + column] = 255;
	TextRing::bend(strip.data(), WIDE, TALL, SIDE, ring.data());
	const int nearTop = (int)(HALF*(1 - (TextRing::OUTER*3 + TextRing::INNER)/4)), nearFeet = (int)(HALF*(1 - (TextRing::OUTER + TextRing::INNER*3)/4));
	const int ASIDE = 6;
	CHECK_EQ((int)ring[nearTop*SIDE + HALF + ASIDE], 255);
	CHECK_EQ((int)ring[nearTop*SIDE + HALF - ASIDE], 0);
	CHECK_EQ((int)ring[nearFeet*SIDE + HALF + ASIDE], 0);
	CHECK_EQ((int)ring[HALF*SIDE + HALF], 0);
	CHECK(TextRing::timesRound(WIDE, TALL, SIDE) > TextRing::timesRound(2*WIDE, TALL, SIDE));
	CHECK_EQ(TextRing::timesRound(100*WIDE, TALL, SIDE), 1);
}

TEST(foliage_class_density_follows_the_name_only_for_region_sets)
{
	CHECK_EQ((int)kindDensity(KIND_FULL, false), 255);
	CHECK_EQ((int)kindDensity(KIND_REGION, true), 255);
	CHECK_EQ((int)kindDensity(KIND_REGION, false), 128);
	CHECK((int)kindDensity(KIND_SPARSE, false) > 0);
	CHECK((int)kindDensity(KIND_SPARSE, false) < 128);
	CHECK_EQ((int)kindDensity(KIND_NONE, true), 0);
	CHECK(nameHasGrass("TSwissGrassLight"));
	CHECK(nameHasGrass("GRASS"));
	CHECK(!nameHasGrass("SwissRock"));
	CHECK(!nameHasGrass("gras"));
	CHECK(!nameHasGrass(0));
}

TEST(terrain_grass_shape_tracks_the_painting_not_the_map_or_tile_number)
{
	// GrassMediumType5 and 21 are in the residential set. They still grow grass.
	CHECK_EQ(bladeStyle("GrassMediumType5", .584f, .553f, .412f), DRY_GRASS);
	CHECK_EQ(bladeStyle("GrassMediumType21", .494f, .486f, .271f), TALL_FIELD);
	CHECK_EQ(bladeStyle("GrassMediumType22", .494f, .522f, .310f), TURF);
	CHECK_EQ(bladeStyle("GrassMediumType26", .482f, .549f, .322f), FLOWERS);
	CHECK_EQ(bladeStyle("ForestFloor", .31f, .42f, .24f), NO_BLADES);
	CHECK_EQ(bladeStyle("CustomGRASS", .31f, .42f, .24f), WOODLAND);
	CHECK_EQ(bladeStyle("SnowGrass", .55f, .63f, .45f), NO_BLADES);
	CHECK_EQ(bladeStyle("CobblestoneGrass", .55f, .63f, .45f), NO_BLADES);
	CHECK_EQ(bladeStyle("Concrete", .494f, .522f, .31f), NO_BLADES);
}

TEST(grass_uses_one_zoom_level_for_the_whole_view_and_retains_paired_blades)
{
	using namespace GrassDetail;
	CHECK_EQ(Level(170).blades,1.f);
	CHECK_EQ(Level(170).rounds,(float)ROUNDS);
	CHECK_EQ(Level(1200).blades,0.f);
	CHECK_EQ(Level(1200).rounds,4.f);
	Level last(0);
	for (int span=1; span<=1600; ++span) {
		Level lod((float)span);
		CHECK(lod.blades>=0 && lod.blades<=last.blades);
		CHECK(lod.rounds<=last.rounds && lod.rounds>=4);
		CHECK(lod.rootSpread>=last.rootSpread && lod.rootSpread<=1.41f);
		CHECK(last.blades-lod.blades<.011f && last.rounds-lod.rounds<.03f);
		last=lod;
	}
}

TEST(grass_budgets_preserve_coverage_before_extra_detail)
{
	using namespace GrassDetail;
	for (int cells=1; cells<=FIELD_SLOTS*PATCH_CELLS*PATCH_CELLS; cells+=137) {
		Level lod(140.f);
		lod.limitField(cells);
		CHECK(lod.rounds>=1 && lod.rounds*cells<=FIELD_TARGET+1);
	}
	Level last(140.f);
	for (int n=1; n<=DETAIL_SLOTS+1; ++n) {
		const int cells=n*BladeShade::CELLS*BladeShade::CELLS;
		Level lod(140.f);
		lod.limitDetail(cells,n);
		CHECK(lod.blades<=last.blades && lod.blades*DETAIL_ROUNDS*cells<=DETAIL_TARGET+1);
		if (n>=DETAIL_SLOTS) CHECK_EQ(lod.blades,0.f);
		CHECK_EQ(lod.rounds,(float)ROUNDS);
		last=lod;
	}
}

TEST(grass_layer_prefixes_share_one_stable_grid_without_duplicate_roots)
{
	using namespace GrassDetail;
	for (int x=-3; x<19; ++x) {
		bool seen[SITES]={};
		for (int pass=0; pass<SITES; ++pass) {
			const Site site(x,38,pass);
			CHECK(site.u>=0 && site.u<=1 && site.v>=0 && site.v<=1);
			CHECK_EQ(site.u,Site(x,38,pass).u);
			const int i=(site.y-38*SIDE)*SIDE + site.x-x*SIDE;
			CHECK(i>=0 && i<SITES);
			CHECK(!seen[i]);
			seen[i]=true;
		}
	}
}

TEST(dense_grass_simplifies_across_the_whole_view_before_reducing_coverage)
{
	using namespace GrassDetail;
	DenseLevel last(0);
	CHECK_EQ(last.blades,1.f);
	CHECK_EQ(last.tufts(),0.f);
	for (int span=1; span<=1200; ++span) {
		DenseLevel lod((float)span);
		CHECK(lod.blades<=last.blades && lod.blades>=0);
		CHECK(lod.tufts()>=last.tufts() && lod.tufts()<=1.f);
		CHECK(lod.tufts()+lod.blades>.5f);
		CHECK_EQ(lod.rounds,(float)ROUNDS);
		last=lod;
	}
	CHECK_EQ(last.blades,0.f);
	CHECK_EQ(last.tufts(),1.f);
	float width = 0;
	for (int cells=1; cells<=FIELD_SLOTS*PATCH_CELLS*PATCH_CELLS; cells+=137) {
		DenseLevel lod(850.f);
		lod.limitField(cells);
		CHECK(lod.rounds>=1 && lod.rounds*cells<=FIELD_TARGET+1);
		if (cells*ROUNDS<=FIELD_TARGET) CHECK_EQ(lod.rounds,(float)ROUNDS);
		CHECK(lod.spread()>=width && lod.spread()<=.85f);
		width = lod.spread();
	}
	CHECK(width>0);
	for (int n=1; n<=DENSE_DETAIL_SLOTS+1; ++n) {
		const int cells=n*BladeShade::CELLS*BladeShade::CELLS;
		DenseLevel lod(90.f);
		lod.limitDetail(cells,n);
		CHECK(lod.blades*DENSE_ROUNDS*cells<=DENSE_TARGET+1);
		if (n>=DENSE_DETAIL_SLOTS) CHECK_EQ(lod.tufts(),1.f);
	}
	// the game's opening camera over a green map: about 135 patches still keep curved blades below Ultra
	DenseLevel opening(90.f);
	opening.limitDetail(135*BladeShade::CELLS*BladeShade::CELLS,135);
	CHECK(opening.blades>0);
}

TEST(a_pan_does_not_switch_blades_on_and_off_over_the_whole_view)
{
	using namespace GrassDetail;
	const int cells = BladeShade::CELLS*BladeShade::CELLS;
	const auto asked = [&](int patches) {
		DenseLevel lod(300.f,true);
		lod.limitDetail(patches*cells,patches);
		return lod.blades;
	};
	// Ultra at the game's own height: the edge of the view goes back and forth between 140 and 146 patches
	float shown = asked(143), jitter = 0, step = 0;
	for (int picture=0; picture<120; ++picture) {
		const int patches = picture%2 ? 140 : 146;
		const float next = followed(shown,asked(patches),1.f);
		step = std::max(step,fabsf(next-shown)/shown);
		jitter = std::max(jitter,fabsf(asked(patches)-asked(286-patches))/asked(143));
		shown = next;
	}
	CHECK(jitter > .1f);
	CHECK(step < .01f);
	for (int picture=0; picture<20*DENSITY_PICTURES; ++picture) shown = followed(shown,asked(140),1.f);
	CHECK(fabsf(shown-asked(140)) < .0001f); // a camera at rest draws what it always drew
	// a zoom out never draws a close-up's density
	CHECK(followed(1.f,.1f,1.f) <= MOST_OVER_ASKED*.1f);
	CHECK(followed(1.f,.1f,.1f) <= MOST_OVER_BUDGET*.1f);
	CHECK_EQ(followed(.3f,0.f,1.f),0.f);
}

TEST(a_patch_uploads_more_blades_than_it_draws)
{
	using namespace GrassDetail;
	for (float drawn=0; drawn<=1; drawn+=.01f)
		CHECK(uploaded(drawn)>=drawn && uploaded(drawn)>=LEAST_UPLOADED && uploaded(drawn)<=1);
	int trips = 0;
	for (float has=uploaded(.19f), drawn=.19f; drawn<=1; drawn+=.01f) {
		if (drawn<=has) continue;
		has = uploaded(drawn);
		++trips;
	}
	CHECK(trips<=2); // from the game's own height all the way in
}

TEST(after_a_jump_the_blades_wait_for_the_whole_view_and_then_fade_in_together)
{
	using namespace GrassDetail;
	CHECK_EQ(bladesShown(0.f,true,0),1.f); // every patch made it into the jump's own picture
	CHECK_EQ(bladesShown(1.f,true,164),0.f);
	CHECK_EQ(bladesShown(0.f,false,1),0.f);
	float shown = bladesShown(0.f,false,0);
	CHECK(shown>0 && shown<.1f);
	shown = bladesShown(shown,false,3); // a pan during the fade does not take them out again
	CHECK(shown>.05f);
	for (int picture=0; picture<BLADE_FADE_PICTURES; ++picture) shown = bladesShown(shown,false,0);
	CHECK_EQ(shown,1.f);
	CHECK_EQ(bladesShown(1.f,false,12),1.f);
}

TEST(a_jump_is_a_view_that_has_little_of_the_last_picture_left)
{
	using namespace GrassDetail;
	CHECK(newView(0,0)); // the first picture
	CHECK(newView(14,120)); // a minimap click
	CHECK(newView(34,100)); // a cut from a wide shot to a close one of the same spot
	CHECK(!newView(164,0) && !jumped(0,164,164,0)); // a camera at rest
	CHECK(!newView(152,12) && !jumped(12,164,152,12)); // the strip a pan uncovers
	CHECK(!newView(33,0) && jumped(102,135,33,0)); // the camera reset from close up: a cut outwards
	CHECK(!newView(90,57) && jumped(57,147,90,57)); // a minimap click nearby
}

TEST(dense_grass_roots_and_clump_indices_are_stable_and_bounded)
{
	using namespace GrassDetail;
	using namespace GrassArt;
	bool flower = false;
	for (int kind=WOODLAND; kind<=DRY_GRASS; ++kind) {
		bool seen[100]={};
		const Shape &shape = styles[kind];
		Mesh mesh;
		for (int pass=0; pass<DENSE_ROUNDS; ++pass) {
			const Site site(-3,kind,pass,true);
			CHECK(site.u>=0 && site.u<=1 && site.v>=0 && site.v<=1);
			CHECK_EQ(site.u,Site(-3,kind,pass,true).u);
			const int plot=(site.y-kind*10)*10+site.x+30;
			CHECK(plot>=0 && plot<100 && !seen[plot]);
			seen[plot]=true;
			mesh.vertices.clear();
			mesh.indices.clear();
			growClump(mesh,kind,site.x,site.y,{site.u,site.v,3},shape.height,shape.root,shape.tip,true,1);
			CHECK(mesh.indices.size()>=15 && mesh.indices.size()<=66 && mesh.indices.size()%3==0);
			CHECK(*std::max_element(mesh.indices.begin(),mesh.indices.end())<mesh.vertices.size());
			CHECK_EQ(mesh.vertices[0].p.z,3.f);
			if (kind==FLOWERS && mesh.indices.size()==66) flower = true;
		}
	}
	CHECK(flower);
}

TEST(distant_grass_has_blade_gaps_and_premultiplied_colours_for_mips)
{
	using namespace GrassArt::Tufts;
	for (int layer=WOODLAND*variants; layer<layers; ++layer) {
		const auto pixels=bake(layer);
		int covered=0, bad=0;
		for (int i=0; i<size*size; ++i) {
			const unsigned p=pixels[i], a=p>>24;
			if (a) ++covered;
			if ((p&255)>a || ((p>>8)&255)>a || ((p>>16)&255)>a) ++bad;
			if (a && (i<size || i>=size*(size-1) || i%size==0 || i%size==size-1)) ++bad;
		}
		CHECK(covered>size && covered<size*size*3/4);
		CHECK_EQ(bad,0);
	}
	CHECK(bake(TURF*variants)==bake(TURF*variants));
	CHECK(bake(TURF*variants)!=bake(TURF*variants+1));
	// The shader recovers the width vector from the unused colour factor.
	for (float x : {-2.4f,0.f,1.8f}) for (float y : {-2.4f,0.f,1.8f}) {
		const float value=packOffset(x,y);
		CHECK(fabsf(floorf(value)/64.f-x)<.008f);
		CHECK(fabsf((value-floorf(value)-.5f)*8.f-y)<.001f);
	}
}

TEST(leaf_cards_require_cutouts_and_exclude_trunks)
{
	const Leaves::Corner a{0,0,.4f}, b{1,0,.9f}, c{0,1,.9f};
	const auto gaps = [](float u, float v) { return u+v < .6f; };
	CHECK(Leaves::cutout(a,b,c,gaps));
	CHECK(!Leaves::cutout({0,0,0},b,c,gaps));
	CHECK(!Leaves::cutout(a,b,c,[](float,float){return false;}));
	CHECK(!Leaves::cutout(a,b,c,[](float,float){return true;}));
}

TEST(leaf_weights_preserve_colour_and_backlighting_follows_the_sun)
{
	const unsigned colour = 0xff428227u;
	CHECK_EQ(Leaves::weights(colour,0,10,0,false), colour);
	const unsigned crown = Leaves::weights(colour,1,10,0,false);
	CHECK_EQ(crown & 0xffffffu, colour & 0xffffffu);
	const unsigned packed = 255-(crown>>24);
	CHECK_EQ(packed>>4, 15u);
	CHECK((packed & 15u) > ((255-(Leaves::weights(colour,1,10,1,false)>>24)) & 15u));
	CHECK((packed>>4) > ((255-(Leaves::weights(colour,1,10,0,true)>>24))>>4));
	CHECK(Leaves::sunlight(1,0,-1,0,1) > Leaves::sunlight(1,0,1,0,1));
	CHECK_EQ(Leaves::sunlight(1,0,-1,0,0), 0.f);
}

TEST(tree_canopy_uses_height_and_sun_without_changing_alpha_or_geometry)
{
	const unsigned grey = 0x7f969696u;
	const TreeShade off(101, 203, false, false), canopy(101, 203, false, true);
	CHECK_EQ(off.colour(grey, 0, 0), grey);
	const auto green = [=](float height, float sun) { return (canopy.colour(grey, height, sun) >> 8) & 255u; };
	CHECK(green(0, 1) < green(.5f, 1));
	CHECK(green(.5f, 1) < green(1, 1));
	CHECK(green(1, 1) > 150);
	CHECK(green(1, 0) < green(1, 1));
	CHECK_EQ(canopy.colour(grey, -1, -1), canopy.colour(grey, 0, 0));
	CHECK_EQ(canopy.colour(grey, 2, 2), canopy.colour(grey, 1, 1));
	CHECK_EQ(canopy.colour(0x7fffffffu, 1, 1) >> 24, 0x7fu);
}

TEST(tree_canopy_tint_is_stable_and_reuses_ground_foliage_variation)
{
	const TreeShade tree(11, 20, false, true), neighbour(12, 20, false, true);
	CHECK(tree.warm != neighbour.warm);
	CHECK_EQ(tree.warm, TreeShade(11.2f, 20.4f, false, true).warm);
	const TreeShade props(11, 20, true, false), both(11, 20, true, true);
	CHECK_EQ(props.warm, both.warm);
	CHECK_EQ(props.bright, both.bright);
	CHECK_EQ(props.colour(0xffabcdefu, 0, 0), props.colour(0xffabcdefu, 1, 1));
	CHECK_EQ(both.colour(0x7f000000u, .55f, .8f), 0x7f000000u);
}

TEST(terrain_grass_contact_follows_the_light_and_shades_dense_roots)
{
	BladeShade field(10, 1, 0);
	// Centre an isolated tuft on a texel, then overlap neighbours.
	const float x = 64.5f/field.scale, y = 32.5f/field.scale;
	CHECK_EQ(field.rootLight(x,y), 1.f);
	field.add(x, y, 3);
	const float lone = field.rootLight(x,y);
	CHECK(lone < 1 && lone > .6f);
	CHECK(field.pixels[32*BladeShade::SIZE+65] > field.pixels[32*BladeShade::SIZE+63]);
	CHECK_EQ(field.rootLight(x+5,y), 1.f);
	for (int i = 0; i < 10; ++i) field.add(x, y, 3);
	CHECK_EQ((int)field.pixels[32*BladeShade::SIZE+64], 255);
	CHECK(field.rootLight(x,y) < lone);
	CHECK(field.rootLight(x,y) >= .6f);
}

TEST(terrain_grass_contact_stays_inside_its_chunk_and_is_order_independent)
{
	BladeShade a(10, 0, 0), b(10, 0, 0);
	a.add(.01f, 40, 4);
	a.add(.45f, 40, 2);
	b.add(.45f, 40, 2);
	b.add(.01f, 40, 4);
	CHECK(std::equal(a.pixels, a.pixels+BladeShade::SIZE*BladeShade::SIZE, b.pixels));
	CHECK(a.rootLight(0,40) < 1);
	CHECK_EQ(a.rootLight(-.1f,40), 1.f);
	CHECK_EQ(a.rootLight(10.f*BladeShade::CELLS,40), 1.f);
	for (int row = 0; row < BladeShade::SIZE; ++row)
		CHECK_EQ((int)a.pixels[(row+1)*BladeShade::SIZE-1], 0);
}

TEST(terrain_grass_obeys_both_blend_passes_and_the_drawn_diagonal)
{
	const unsigned char east[] = { 0, 255, 255, 0 }, corner[] = { 0, 0, 255, 0 };
	CHECK_EQ(bladeAlpha(east, false, .25f, .5f), .25f);
	CHECK(fabsf(bladeAlpha(east, true, .75f, .5f) - .75f) < 1e-6f);
	CHECK_EQ(bladeAlpha(corner, false, .5f, .5f), .5f);
	CHECK_EQ(bladeAlpha(corner, true, .5f, .5f), 0.f);
	CHECK_EQ(bladeAlpha(corner, true, .75f, .75f), .5f);
	const BladeBlend blend(.5f, .25f);
	CHECK_EQ(blend.cover(TURF, NO_BLADES, DRY_GRASS), .625f);
	CHECK_EQ(blend.cover(NO_BLADES, NO_BLADES, NO_BLADES), 0.f);
	CHECK_EQ(blend.cover(TURF, FLOWERS, DRY_GRASS), 1.f);
	int picks[3] = {};
	for (int i = 0; i < 80; ++i) ++picks[blend.pick(i / 80.f)];
	CHECK_EQ(picks[0], 30);
	CHECK_EQ(picks[1], 30);
	CHECK_EQ(picks[2], 20);
	CHECK_EQ(BladeBlend(0, 0).pick(0), 0);
	CHECK_EQ(BladeBlend(1, 0).pick(.999f), 1);
	CHECK_EQ(BladeBlend(1, 1).pick(.999f), 2);
}

TEST(foliage_blend_is_the_mean_of_every_layer)
{
	CHECK_EQ((int)blendMean(255, false, 0, false, 0), 255);
	CHECK_EQ((int)blendMean(255, true, 0, false, 0), 128);
	CHECK_EQ((int)blendMean(0, true, 255, false, 0), 128);
	CHECK_EQ((int)blendMean(255, true, 255, true, 0), 170);
	CHECK_EQ((int)blendMean(90, false, 255, false, 255), 90);	// absent layers do not count
}

TEST(foliage_cliff_slope_and_water_grow_nothing)
{
	CHECK_EQ((int)cellDensity(255, true), 0);
	CHECK_EQ((int)cellDensity(200, false), 200);
	CHECK(!tooSteep(10.0f, 12.0f, 11.0f, 13.0f, 10.0f));
	CHECK(tooSteep(10.0f, 17.0f, 10.0f, 10.0f, 10.0f));
	CHECK(tooSteep(0.0f, 0.0f, 0.0f, -6.5f, 10.0f));
	for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
		CHECK(!tuftPresent(3, 4, k, 0));
}

TEST(foliage_placement_depends_on_the_cell_alone)
{
	int differ = 0;
	for (int y = 0; y < 20; ++y)
		for (int x = 0; x < 20; ++x)
			for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
			{
				const Tuft a = placeTuft(x, y, k), b = placeTuft(x, y, k);
				CHECK(a.fx == b.fx && a.fy == b.fy && a.yaw == b.yaw && a.rank == b.rank && a.atlasCell == b.atlasCell);
				CHECK(a.fx > 0.0f && a.fx < 1.0f && a.fy > 0.0f && a.fy < 1.0f);
				CHECK(a.atlasCell >= 0 && a.atlasCell < ATLAS_SHRUB_LEAFY);	// a tuft is one of the grass cells
				CHECK(a.scale >= 0.75f && a.scale <= 1.25f);
				const Tuft n = placeTuft(x + 1, y, k);
				if (n.fx != a.fx || n.fy != a.fy)
					++differ;
				// a tuft present at one density stays at every higher one
				for (int d = 0; d < 255; d += 17)
					if (tuftPresent(x, y, k, (unsigned char)d))
						CHECK(tuftPresent(x, y, k, (unsigned char)(d + 17)));
			}
	CHECK(differ > 20 * 20 * MAX_TUFTS_PER_CELL - 4);
	// full density fills every slot, half density about half of them
	int half = 0, all = 0;
	for (int y = 0; y < 64; ++y)
		for (int x = 0; x < 64; ++x)
			for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
			{
				all += tuftPresent(x, y, k, 255) ? 1 : 0;
				half += tuftPresent(x, y, k, 128) ? 1 : 0;
			}
	CHECK_EQ(all, 64 * 64 * MAX_TUFTS_PER_CELL);
	CHECK(half > all * 45 / 100 && half < all * 55 / 100);
}

TEST(foliage_rank_prefix_is_an_even_subset)
{
	struct Ranked { unsigned int rank; int x, y; };
	for (int chunk = 0; chunk < 4; ++chunk)
	{
		const int ox = chunk * 16, oy = chunk * 32;
		std::vector<Ranked> all;
		for (int y = oy; y < oy + 16; ++y)
			for (int x = ox; x < ox + 16; ++x)
				for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
				{
					Ranked r = { placeTuft(x, y, k).rank, x - ox, y - oy };
					all.push_back(r);
				}
		std::sort(all.begin(), all.end(), [](const Ranked &a, const Ranked &b) { return a.rank < b.rank; });
		// the first quarter, split into four quadrants of 8x8 cells: 48 each on average
		int quadrant[4] = { 0, 0, 0, 0 };
		for (size_t i = 0; i < all.size() / 4; ++i)
			++quadrant[(all[i].x >= 8 ? 1 : 0) + (all[i].y >= 8 ? 2 : 0)];
		for (int q = 0; q < 4; ++q)
			CHECK(quadrant[q] > 28 && quadrant[q] < 68);
	}
}

namespace {

// Inside the turned box, by its four edges as half planes: the corners, then a cross product per edge.
bool insideTurnedBox(float px, float py, float cx, float cy, float hx, float hy, float angle)
{
	const float c = (float)cos(angle), s = (float)sin(angle);
	float corner[4][2];
	const float lx[4] = { -hx, hx, hx, -hx }, ly[4] = { -hy, -hy, hy, hy };
	for (int i = 0; i < 4; ++i)
	{
		corner[i][0] = cx + lx[i] * c - ly[i] * s;
		corner[i][1] = cy + lx[i] * s + ly[i] * c;
	}
	for (int i = 0; i < 4; ++i)
	{
		const float *a = corner[i], *b = corner[(i + 1) % 4];
		if ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]) < -1e-3f)
			return false;
	}
	return true;
}

}

TEST(foliage_turned_footprint_clears_the_cells_whose_centres_it_covers)
{
	const float angles[] = { 0.0f, 0.3f, 0.785398f, 1.2f, 2.9f, -0.7f };
	for (size_t a = 0; a < sizeof(angles) / sizeof(angles[0]); ++a)
	{
		std::vector<unsigned char> cells(40 * 40, 255);
		Grid g = { &cells[0], 40, 40, 10.0f, -30.0f, -30.0f, 1 };
		const float cx = 101.0f, cy = 88.0f, hx = 47.0f, hy = 22.0f;	// no centre on an edge unturned
		Range range;
		const int cleared = clearBox(g, cx, cy, hx, hy, angles[a], &range);
		int expect = 0, wrong = 0;
		for (int j = 0; j < 40; ++j)
			for (int i = 0; i < 40; ++i)
			{
				const float px = -30.0f + (i + 0.5f) * 10.0f, py = -30.0f + (j + 0.5f) * 10.0f;
				const bool in = insideTurnedBox(px, py, cx, cy, hx, hy, angles[a]);
				expect += in ? 1 : 0;
				if (in != (cells[j * 40 + i] == 0))
					++wrong;
				if (in)
					CHECK(i >= range.loX && i <= range.hiX && j >= range.loY && j <= range.hiY);
			}
		CHECK_EQ(wrong, 0);
		CHECK_EQ(cleared, expect);
		CHECK(expect > 30);
		CHECK_EQ(clearBox(g, cx, cy, hx, hy, angles[a]), 0);	// cleared once
	}
}

TEST(foliage_road_clears_a_capsule)
{
	std::vector<unsigned char> cells(30 * 30, 200);
	Grid g = { &cells[0], 30, 30, 10.0f, 0.0f, 0.0f, 1 };
	clearCapsule(g, 50.0f, 50.0f, 250.0f, 50.0f, 15.0f);
	CHECK_EQ((int)cells[5 * 30 + 15], 0);		// on the line
	CHECK_EQ((int)cells[6 * 30 + 15], 0);		// 15 off it, on the radius
	CHECK_EQ((int)cells[7 * 30 + 15], 200);	// 25 off it
	CHECK_EQ((int)cells[5 * 30 + 27], 200);	// past the far end
	clearCapsule(g, 150.0f, 200.0f, 150.0f, 200.0f, 12.0f);	// a circle
	CHECK_EQ((int)cells[19 * 30 + 14], 0);
	CHECK_EQ((int)cells[19 * 30 + 16], 200);
}

TEST(foliage_sway_type_is_one_of_the_ten_and_walks_with_the_wind)
{
	const float dirs[][2] = { { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.6f, 0.8f }, { -0.707f, 0.707f } };
	for (int d = 0; d < 4; ++d)
	{
		int seen[SWAY_TYPES + 2] = { 0 };
		for (int i = -500; i < 500; ++i)
		{
			const float px = i * 7.3f, py = i * -3.1f + 40.0f;
			const int t = swayType(px, py, dirs[d][0], dirs[d][1], 200.0f);
			CHECK(t >= 1 && t <= SWAY_TYPES);
			if (t >= 1 && t <= SWAY_TYPES)
				++seen[t];
		}
		for (int t = 1; t <= SWAY_TYPES; ++t)
			CHECK(seen[t] > 0);
	}
	// one band, a twentieth of a wave downwind, is the next type
	CHECK_EQ(swayType(25.0f, 0.0f, 1.0f, 0.0f, 200.0f), 2);
	CHECK_EQ(swayType(45.0f, 0.0f, 1.0f, 0.0f, 200.0f), 3);
	CHECK_EQ(swayType(-5.0f, 0.0f, 1.0f, 0.0f, 200.0f), 10);
}

namespace {

int countPiece(Piece piece, const unsigned char cell[CELL_BYTES])
{
	int n = 0;
	for (int y = 0; y < 100; ++y)
		for (int x = 0; x < 100; ++x)
			n += piecePresent(x, y, piece, cell) ? 1 : 0;
	return n;
}

}

TEST(foliage_boulders_rest_at_cliff_feet_and_never_on_the_face)
{
	const unsigned char open[CELL_BYTES] = { 255, 255, 255, 0 };
	const unsigned char cliff[CELL_BYTES] = { 0, 0, 0, CF_CLIFF };
	const unsigned char ledge[CELL_BYTES] = { 0, 0, 0, CF_CLIFF | CF_LEDGE };
	const unsigned char foot[CELL_BYTES] = { 0, 0, 0, CF_CLIFF_FOOT };
	const unsigned char grassyFoot[CELL_BYTES] = { 255, 0, 90, CF_CLIFF_FOOT };
	const unsigned char bare[CELL_BYTES] = { 0, 0, 0, 0 };
	CHECK_EQ(countPiece(PIECE_BOULDER, open), 0);
	CHECK_EQ(countPiece(PIECE_BOULDER, cliff), 0);
	CHECK_EQ(countPiece(PIECE_BOULDER, ledge), 0);
	const int boulders = countPiece(PIECE_BOULDER, foot);
	CHECK(boulders > 550 && boulders < 1300);	// 9% of 10000, in clusters
	// clustered: the boulders of a 3 by 3 block all fall in the blocks that hold some
	int inQuietBlocks = 0;
	for (int y = 0; y < 100; ++y)
		for (int x = 0; x < 100; ++x)
			if (!boulderBlock(x, y) && piecePresent(x, y, PIECE_BOULDER, foot))
				++inQuietBlocks;
	CHECK_EQ(inQuietBlocks, 0);
	CHECK_EQ(countPiece(PIECE_STONE, cliff), 0);		// a steep face holds nothing
	CHECK(countPiece(PIECE_STONE, ledge) > 150);		// a gentle one the odd small stone
	CHECK_EQ(countPiece(PIECE_PEBBLES, cliff), 0);
	CHECK_EQ(countPiece(PIECE_SHRUB, cliff), 0);
	CHECK_EQ(countPiece(PIECE_SHRUB, foot), 0);			// nothing grows on bare rock
	CHECK(countPiece(PIECE_SHRUB, grassyFoot) > countPiece(PIECE_SHRUB, open));
	CHECK_EQ(countPiece(PIECE_STONE, bare), 0);
	CHECK(countPiece(PIECE_STONE, foot) > 2500);
	CHECK(countPiece(PIECE_STONE, foot) > countPiece(PIECE_STONE, open) * 5);	// few on open ground
	for (int p = 0; p < PIECE_KINDS; ++p)
		if (p != PIECE_TUFT)
			CHECK_EQ(countPiece((Piece)p, bare), 0);
}

TEST(foliage_cliff_scatter_keeps_to_the_lids_and_never_a_riser)
{
	// grass, stones, twigs, flags, canopy, kind, light, scatter: olive rock under a grass apron
	const unsigned char shelf[CELL_BYTES] = { 0, 0, 0, CF_CLIFF | CF_LEDGE, 0, BARE_ROCKY, 90, 255 };
	const unsigned char steepLid[CELL_BYTES] = { 0, 0, 0, CF_STEEP | CF_LEDGE, 0, BARE_ROCKY, 90, 255 };
	const unsigned char steep[CELL_BYTES] = { 0, 0, 0, CF_STEEP, 0, BARE_ROCKY, 90, 255 };
	const unsigned char rock[CELL_BYTES] = { 0, 0, 0, CF_CLIFF, 0, BARE_ROCKY, 90, 255 };
	const unsigned char face[CELL_BYTES] = { 0, 0, 0, CF_CLIFF, 0, BARE_ROCKY | KIND_FACE, 90, 255 };
	const unsigned char rim[CELL_BYTES] = { 0, 255, 0, 0, 0, BARE_ROCKY | KIND_RIM, 90, 255 };
	const unsigned char top[CELL_BYTES] = { 0, 255, 0, 0, 0, BARE_ROCKY, 90, 255 };
	const unsigned char snowShelf[CELL_BYTES] = { 0, 0, 0, CF_CLIFF | CF_LEDGE, 0, BARE_SNOW, 225, 255 };
	const unsigned char grassSlope[CELL_BYTES] = { 0, 0, 0, CF_CLIFF | CF_LEDGE, 0, BARE_NONE, 90, 255 };
	const unsigned char foot[CELL_BYTES] = { 0, 0, 0, CF_CLIFF_FOOT };
	const unsigned char bare[CELL_BYTES] = { 0, 0, 0, 0 };
	CHECK_EQ((int)scatterTier(shelf), (int)SCATTER_SHELF);
	CHECK_EQ((int)scatterTier(steepLid), (int)SCATTER_SHELF);
	CHECK_EQ((int)scatterTier(steep), (int)SCATTER_ROCK);
	CHECK_EQ((int)scatterTier(rock), (int)SCATTER_ROCK);
	CHECK_EQ((int)scatterTier(face), (int)SCATTER_FACE);
	CHECK_EQ((int)scatterTier(rim), (int)SCATTER_RIM);
	CHECK_EQ((int)scatterTier(top), (int)SCATTER_NONE);
	// grass caps the rim and every lid alike, and a riser or a face holds nothing: bare rock
	CHECK((int)tuftDensity(rim) > 0);
	CHECK_EQ((int)tuftDensity(shelf), (int)tuftDensity(rim));
	CHECK_EQ((int)tuftDensity(steepLid), (int)tuftDensity(shelf));
	CHECK_EQ((int)tuftDensity(rock), 0);
	CHECK_EQ((int)tuftDensity(steep), 0);
	CHECK_EQ((int)tuftDensity(top), 0);			// rock away from the edge keeps its own bare look
	CHECK_EQ((int)tuftDensity(face), 0);
	CHECK_EQ((int)tuftDensity(snowShelf), 0);	// no black specks on white snow
	const unsigned char rimNoGrassRound[CELL_BYTES] = { 0, 255, 0, 0, 0, BARE_ROCKY | KIND_RIM, 90, 0 };
	CHECK_EQ((int)tuftDensity(rimNoGrassRound), 0);	// a desert cliff grows none
	// pebbles off the rock on the lids, none on a riser, a face or a grass-painted lid
	CHECK(countPiece(PIECE_PEBBLES, shelf) > 250);
	CHECK(countPiece(PIECE_PEBBLES, shelf) < 900);		// gravel, not a carpet of it
	CHECK_EQ(countPiece(PIECE_PEBBLES, rock), 0);
	CHECK_EQ(countPiece(PIECE_PEBBLES, steep), 0);
	CHECK_EQ(countPiece(PIECE_PEBBLES, grassSlope), 0);
	CHECK(countPiece(PIECE_STONE, steepLid) > 75);
	CHECK(countPiece(PIECE_STONE, steepLid) < 250);		// the odd one, not loaves all over the lid
	CHECK_EQ(countPiece(PIECE_STONE, steep), 0);
	CHECK(SCATTER_PEBBLE_SIZE < 1.0f && SCATTER_STONE_SIZE < 1.0f);
	for (int p = PIECE_SHRUB; p <= PIECE_FIR; ++p)
		CHECK_EQ(countPiece((Piece)p, face), 0);
	// debris gathers at the foot
	CHECK(countPiece(PIECE_PEBBLES, foot) > 1500);
	CHECK_EQ(countPiece(PIECE_PEBBLES, bare), 0);
	// the scatter spreads even: every two tufts of it a fifth of a cell apart along an axis at least,
	// in one cell or two; its rank is the open ground's, so it thins the same; more of it flowers
	struct At { float x, y; };
	std::vector<At> tufts;
	int flowers = 0;
	for (int y = 0; y < 30; ++y)
		for (int x = 0; x < 30; ++x)
			for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
			{
				const Tuft t = placeCellTuft(x, y, k, shelf), open = placeTuft(x, y, k);
				CHECK(t.rank == open.rank);
				CHECK(t.fx > 0.0f && t.fx < 1.0f && t.fy > 0.0f && t.fy < 1.0f);
				flowers += t.atlasCell >= 6 ? 1 : 0;
				At at = { x + t.fx, y + t.fy };
				tufts.push_back(at);
			}
	int close = 0;
	for (size_t i = 0; i < tufts.size(); ++i)
		for (size_t j = i + 1; j < tufts.size(); ++j)
		{
			const float dx = fabsf(tufts[i].x - tufts[j].x), dy = fabsf(tufts[i].y - tufts[j].y);
			if (dx < 0.199f && dy < 0.199f)
				++close;
		}
	CHECK_EQ(close, 0);
	CHECK(flowers > (int)tufts.size() * 30 / 100);
	// no dry straw on a cliff: it read as brown crossed twigs on the rock; open ground keeps it
	const unsigned char *const tiers[] = { shelf, steep, rock, rim };
	int dry = 0, dryOpen = 0;
	for (int i = 0; i < 4; ++i)
		for (int y = 0; y < 30; ++y)
			for (int x = 0; x < 30; ++x)
				for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
				{
					const int a = placeCellTuft(x, y, k, tiers[i]).atlasCell;
					dry += (a == 4 || a == 5) ? 1 : 0;
					CHECK(a >= 0 && a < ATLAS_SHRUB_LEAFY);
					if (i == 0)
						dryOpen += (placeCellTuft(x, y, k, top).atlasCell & ~1) == 4 ? 1 : 0;
				}
	CHECK_EQ(dry, 0);
	CHECK(dryOpen > 900 * MAX_TUFTS_PER_CELL / 10);
	// nor in a green or olive meadow, whatever class EA filed it under: straw only on tan ground, by its
	// painting (the tile colours of Alpine Assault, Bombardment Beach and Flash Effect), flowers kept
	const int greenGrounds[][3] = { { 103, 110, 58 }, { 81, 96, 36 }, { 132, 134, 83 }, { 139, 137, 51 }, { 111, 110, 74 } };
	const int tanGrounds[][3] = { { 185, 160, 107 }, { 234, 199, 126 }, { 117, 89, 66 } };
	int dryGreen = 0, dryTan = 0, flowersGreen = 0, flowersOpen = 0;
	for (int y = 0; y < 30; ++y)
		for (int x = 0; x < 30; ++x)
			for (int k = 0; k < MAX_TUFTS_PER_CELL; ++k)
			{
				const int a = placeTuft(x, y, k).atlasCell;
				flowersOpen += a >= 6 ? 1 : 0;
				for (int i = 0; i < 5; ++i)
				{
					const int c = groundTuftCell(a, x, y, k, greenGrounds[i][0], greenGrounds[i][1], greenGrounds[i][2]);
					dryGreen += (c & ~1) == 4 ? 1 : 0;
					flowersGreen += (i == 0 && c >= 6) ? 1 : 0;
					CHECK(c == a || (c < 4 && (a & ~1) == 4));
				}
				for (int i = 0; i < 3; ++i)
					dryTan += groundTuftCell(a, x, y, k, tanGrounds[i][0], tanGrounds[i][1], tanGrounds[i][2]) == a ? 0 : 1;
			}
	CHECK_EQ(dryGreen, 0);
	CHECK_EQ(dryTan, 0);
	CHECK_EQ(flowersGreen, flowersOpen);
	// a scatter pebble or stone is grey-olive and under its rock's brightness once it multiplies its
	// painting: on the warm ground groundTint made orange slabs of, and on olive rock
	const float grounds[][3] = { { 0.75f, 0.45f, 0.20f }, { 0.36f, 0.35f, 0.24f }, { 0.55f, 0.50f, 0.42f }, { 0.9f, 0.9f, 0.9f } };
	const float texels[] = { 0.445f, 0.531f, 0.267f };
	for (int g = 0; g < 4; ++g)
		for (int p = 0; p < 3; ++p)
		{
			float tint[3];
			scatterTint(grounds[g], texels[p], tint);
			float lo = tint[0], hi = tint[0], gLo = grounds[g][0], gHi = grounds[g][0];
			for (int i = 1; i < 3; ++i)
			{
				lo = fminf(lo, tint[i]); hi = fmaxf(hi, tint[i]);
				gLo = fminf(gLo, grounds[g][i]); gHi = fmaxf(gHi, grounds[g][i]);
			}
			CHECK(luminance(tint) * texels[p] <= luminance(grounds[g]) * 0.86f);	// never over the rock
			CHECK(hi <= 1.0f && lo > 0.0f);
			CHECK((hi - lo) / hi < 0.3f);											// near grey
			CHECK((hi - lo) / hi <= (gHi - gLo) / gHi + 0.08f);						// never warmer than its ground
		}
	const float noTile[3] = { 0.0f, 0.0f, 0.0f };
	float unknownTint[3];
	scatterTint(noTile, 0.445f, unknownTint);
	CHECK(luminance(unknownTint) > 0.3f);	// no tile under it: grey stones, not black ones
	// EA files the olive CliffLargeType3 under Desert_1: a face is rock, its stone by its painting's colour
	CHECK_EQ((int)cliffNamedBare(BARE_DESERT, "CliffLargeType3", 110, 110, 74), (int)BARE_ROCKY);
	CHECK_EQ((int)cliffNamedBare(BARE_DESERT, "CliffLargeType9", 166, 142, 100), (int)BARE_DESERT);	// tan: the desert it is
	CHECK_EQ((int)cliffNamedBare(BARE_DESERT, "CliffDarkLava", 110, 110, 110), (int)BARE_DESERT);	// basalt by name stays
	CHECK_EQ((int)cliffNamedBare(BARE_DESERT, "SandLargeType1", 110, 110, 74), (int)BARE_DESERT);
	CHECK_EQ((int)cliffNamedBare(BARE_SNOW, "CliffLargeType1snow", 160, 156, 153), (int)BARE_SNOW);
	CHECK_EQ((int)rockOf(cliffNamedBare(BARE_DESERT, "CliffLargeType3", 110, 110, 74), "CliffLargeType3"), (int)ROCK_GRANITE);
	CHECK_EQ((int)cliffRock(110, 110, 74), (int)ROCK_GRANITE);		// TLCliff03a, olive
	CHECK_EQ((int)cliffRock(146, 143, 113), (int)ROCK_GRANITE);		// TLCliff13a
	CHECK_EQ((int)cliffRock(166, 142, 100), (int)ROCK_SANDSTONE);	// TLCliff09a, the tan GLA face
	CHECK_EQ((int)cliffRock(144, 130, 98), (int)ROCK_SANDSTONE);		// TMCliff05b
	// the sparse grass round such a face keeps green bushes where it meets the rock; on sand it is scrub
	const unsigned char rockEdge[CELL_BYTES] = { 36, 128, 0, CF_EDGE, 0, BARE_NONE | KIND_ROCK_EDGE };
	const unsigned char sandEdge[CELL_BYTES] = { 36, 45, 0, CF_EDGE, 0, BARE_NONE };
	int scrubRock = 0, scrubSand = 0;
	for (int y = 0; y < 40; ++y)
		for (int x = 0; x < 40; ++x)
		{
			scrubRock += shrubCell(x, y, rockEdge) == ATLAS_SHRUB_SCRUB ? 1 : 0;
			scrubSand += shrubCell(x, y, sandEdge) == ATLAS_SHRUB_SCRUB ? 1 : 0;
		}
	CHECK(scrubRock < 1600 / 10);
	CHECK(scrubSand > 1600 / 2);
	CHECK_EQ((int)cellBare(rockEdge), (int)BARE_NONE);
	// Alpine Assault's meadow is thin cobblestone grass, which shrubCell calls dry: scrub only on tan ground
	// and bare earth with no grass keeps its scrub whatever its colour; on green the scrub is a leafy bush of
	// cards, about one in five with berries, never the dome that read as a lime ball
	const unsigned char bareEarth[CELL_BYTES] = { 0, 128, 0, CF_EDGE, 0, BARE_DIRT };
	int scrubGreen = 0, scrubTan = 0, scrubBare = 0, leafy = 0, berry = 0;
	for (int y = 0; y < 40; ++y)
		for (int x = 0; x < 40; ++x)
		{
			const int bush = shrubCell(x, y, sandEdge);
			scrubGreen += groundShrubCell(bush, x, y, sandEdge, 81, 96, 36) == ATLAS_SHRUB_SCRUB ? 1 : 0;
			scrubGreen += groundShrubCell(bush, x, y, sandEdge, 139, 137, 51) == ATLAS_SHRUB_SCRUB ? 1 : 0;	// olive, filed as desert
			scrubTan += groundShrubCell(bush, x, y, sandEdge, 185, 160, 107) == ATLAS_SHRUB_SCRUB ? 1 : 0;
			scrubBare += groundShrubCell(bush, x, y, bareEarth, 110, 110, 110) == ATLAS_SHRUB_SCRUB ? 1 : 0;
			const int green = groundShrubCell(bush, x, y, sandEdge, 81, 96, 36);
			leafy += green == ATLAS_SHRUB_LEAFY ? 1 : 0;
			berry += green == ATLAS_SHRUB_BERRY ? 1 : 0;
			CHECK(bush == ATLAS_SHRUB_SCRUB ? shrubCards(green) && green != ATLAS_SHRUB_SCRUB : green == bush);
		}
	CHECK_EQ(scrubGreen, 0);
	CHECK_EQ(scrubTan, scrubSand);
	CHECK_EQ(scrubBare, scrubSand);
	CHECK_EQ(leafy + berry, scrubSand);
	CHECK(berry > scrubSand / 10 && berry < scrubSand * 3 / 10);
	CHECK(!shrubCards(ATLAS_BUSH_GREEN));
	// a leafy card on the meadow (Alpine Assault's and Bombardment Beach's grass) takes the grass's hue and
	// stays under its brightness; litter under trees reads as the ground in shade, not a dark disc (the old
	// tint left it at a third of the ground)
	const float meadows[][3] = { { 103 / 255.0f, 110 / 255.0f, 58 / 255.0f }, { 81 / 255.0f, 96 / 255.0f, 36 / 255.0f },
		{ 139 / 255.0f, 137 / 255.0f, 51 / 255.0f } };
	const float leafPaint[3] = { 0.293f, 0.341f, 0.156f }, litterPaint[3] = { 0.275f, 0.216f, 0.133f };
	for (int g = 0; g < 3; ++g)
	{
		float tint[3], card[3], floor[3];
		paintingTint(meadows[g], leafPaint, 0.6f, 0.85f, tint);
		for (int i = 0; i < 3; ++i)
		{
			card[i] = leafPaint[i] * tint[i];
			CHECK(tint[i] > 0.0f && tint[i] <= PAINTING_TINT_MOST + 1e-5f);
		}
		CHECK(luminance(card) <= luminance(meadows[g]) * 0.851f);
		CHECK(luminance(card) >= luminance(meadows[g]) * 0.6f);
		CHECK(card[1] >= card[0] && card[1] > card[2]);			// green, not lime or olive-brown
		paintingTint(meadows[g], litterPaint, 0.65f, 0.8f, tint);
		for (int i = 0; i < 3; ++i)
			floor[i] = litterPaint[i] * tint[i];
		CHECK(luminance(floor) >= luminance(meadows[g]) * 0.45f);	// the old tint: 0.26 to 0.31
		CHECK(luminance(floor) <= luminance(meadows[g]) * 0.801f);
	}
	// open ground keeps its tufts where they were
	const Tuft plain = placeCellTuft(4, 7, 1, top), was = placeTuft(4, 7, 1);
	CHECK(plain.fx == was.fx && plain.fy == was.fy && plain.atlasCell == was.atlasCell);
}

TEST(foliage_shrubs_gather_where_grass_meets_bare_ground)
{
	const unsigned char field[CELL_BYTES] = { 255, 0, 90, 0 };
	const unsigned char edge[CELL_BYTES] = { 255, 0, 90, CF_EDGE };
	const int inField = countPiece(PIECE_SHRUB, field), atEdge = countPiece(PIECE_SHRUB, edge);
	CHECK(inField > 15 && inField < 140); // below 1.4%, with breaks between patches
	CHECK(atEdge > 900 && atEdge < 3200);
	const unsigned char ridge[CELL_BYTES] = { 255, 0, 90, 0, 0, KIND_HUG };
	CHECK(countPiece(PIECE_SHRUB, ridge) > atEdge);
	const unsigned char steep[CELL_BYTES] = { 255, 0, 90, CF_STEEP, 4 };
	CHECK_EQ(countPiece(PIECE_SHRUB, steep), 0);
	CHECK(atEdge > inField * 3);
	CHECK(countPiece(PIECE_TWIGS, edge) > countPiece(PIECE_TWIGS, field));
	CHECK(countPiece(PIECE_TWIGS, edge) < 250);	// 1.8%: a few, not a carpet
	CHECK_EQ(countPiece(PIECE_PEBBLES, field), 0);	// no gravel on the lawn
	// a green field's bushes are green, even at its edge; dirt and sand get the dry scrub
	const unsigned char dirtyGrass[CELL_BYTES] = { 180, 110, 90, CF_EDGE };
	const unsigned char desertEdge[CELL_BYTES] = { 0, 90, 0, CF_EDGE };
	const unsigned char desert[CELL_BYTES] = { 0, 90, 0, 0 };
	const unsigned char rock[CELL_BYTES] = { 0, 255, 0, CF_EDGE };
	int scrubGreen = 0, scrubDry = 0;
	for (int y = 0; y < 40; ++y)
		for (int x = 0; x < 40; ++x)
		{
			scrubGreen += ShrubSite(x,y,edge).dry(false) ? 1 : 0;
			scrubDry += ShrubSite(x,y,dirtyGrass).dry(true) ? 1 : 0;
		}
	CHECK(scrubGreen < 1600 / 4);
	CHECK(scrubDry > 1600 / 2);
	CHECK(countPiece(PIECE_SHRUB, desertEdge) > countPiece(PIECE_SHRUB, desert));
	CHECK(countPiece(PIECE_SHRUB, desert) > 0);
	CHECK_EQ(countPiece(PIECE_SHRUB, rock), 0);	// bare rock grows nothing
	for (int y = 0; y < 30; ++y)
		for (int x = 0; x < 30; ++x)
		{
			const ShrubSite site(x,y,edge);
			CHECK(piecePresent(x,y,PIECE_SHRUB,edge) == (site.pick(0) < site.chance()));
			CHECK(site.wx > x*10.f && site.wx < (x+1)*10.f);
			CHECK(site.wy > y*10.f && site.wy < (y+1)*10.f);
			CHECK(site.radius() > 2.5f && site.radius() < 8.f);
		}
	CHECK(pieceThins(PIECE_TUFT) && pieceThins(PIECE_TWIGS) && pieceThins(PIECE_PEBBLES));
	CHECK(!pieceThins(PIECE_SHRUB) && !pieceThins(PIECE_STONE) && !pieceThins(PIECE_BOULDER));
}

TEST(foliage_bare_ground_and_rock_follow_the_class)
{
	CHECK_EQ((int)bareByName("SwissRockyPath", BARE_NONE), (int)BARE_ROCKY);
	CHECK_EQ((int)bareByName("TEEuropeMud", BARE_NONE), (int)BARE_DIRT);
	CHECK_EQ((int)bareByName("AlpineSnow01", BARE_NONE), (int)BARE_SNOW);
	CHECK_EQ((int)bareByName("Whatever", BARE_DIRT), (int)BARE_DIRT);
	CHECK((int)stoneDensity(BARE_ROCKY) > (int)stoneDensity(BARE_DIRT));
	CHECK((int)stoneDensity(BARE_DIRT) > (int)stoneDensity(BARE_SNOW));
	CHECK_EQ((int)stoneDensity(BARE_PAVED), 0);
	CHECK_EQ((int)stoneDensity(BARE_NONE), 0);
	CHECK((int)twigDensity(255, BARE_NONE) > 0);
	CHECK((int)twigDensity(0, BARE_DIRT) > 0);
	CHECK_EQ((int)twigDensity(0, BARE_DESERT), 0);
	CHECK_EQ((int)rockOf(BARE_DESERT, "TDesert1"), (int)ROCK_SANDSTONE);
	CHECK_EQ((int)rockOf(BARE_ROCKY, "SwissCliff"), (int)ROCK_GRANITE);
	CHECK_EQ((int)rockOf(BARE_ROCKY, "LavaRock"), (int)ROCK_BASALT);
	CHECK_EQ(rockCell(ROCK_GRANITE), (int)ATLAS_GRANITE);
	CHECK_EQ(rockCell(ROCK_SANDSTONE), (int)ATLAS_SANDSTONE);
	CHECK_EQ(rockCell(ROCK_BASALT), (int)ATLAS_BASALT);
}

TEST(foliage_rock_mesh_is_closed_and_low)
{
	const int (*faces)[3] = rockFaces();
	// every edge of a closed mesh is shared by exactly two faces: 30 of them
	int edges[ROCK_CORNERS][ROCK_CORNERS] = { { 0 } };
	for (int f = 0; f < ROCK_FACES; ++f)
		for (int e = 0; e < 3; ++e)
		{
			const int a = faces[f][e], b = faces[f][(e + 1) % 3];
			CHECK(a >= 0 && a < ROCK_CORNERS && b >= 0 && b < ROCK_CORNERS && a != b);
			++edges[a < b ? a : b][a < b ? b : a];
		}
	int distinct = 0;
	for (int a = 0; a < ROCK_CORNERS; ++a)
		for (int b = a + 1; b < ROCK_CORNERS; ++b)
			if (edges[a][b])
			{
				CHECK_EQ(edges[a][b], 2);
				++distinct;
			}
	CHECK_EQ(distinct, 30);
	for (int v = 0; v < ROCK_VARIANTS; ++v)
	{
		float c[ROCK_CORNERS][3], d[ROCK_CORNERS][3];
		rockCorners(v, c);
		rockCorners(v, d);
		bool differs = false;
		float other[ROCK_CORNERS][3];
		rockCorners(v + 1, other);
		for (int i = 0; i < ROCK_CORNERS; ++i)
		{
			const float r = sqrtf(c[i][0] * c[i][0] + c[i][1] * c[i][1]);
			CHECK(r <= ROCK_MAX_RADIUS + 0.001f);
			CHECK(c[i][2] <= (ROCK_MAX_RADIUS + 0.001f) * ROCK_FLATTEN
				&& c[i][2] >= -(ROCK_MAX_RADIUS + 0.001f) * ROCK_FLATTEN * ROCK_BELOW);
			CHECK(c[i][0] == d[i][0] && c[i][1] == d[i][1] && c[i][2] == d[i][2]);	// a fixed hash
			differs = differs || other[i][0] != c[i][0];
		}
		CHECK(differs);
		// a detailed rock's edge splits at one point whichever face asks: no crack
		for (int f = 0; f < ROCK_FACES; ++f)
			for (int e = 0; e < 3; ++e)
			{
				const int a = faces[f][e], b = faces[f][(e + 1) % 3];
				float ab[3], ba[3];
				rockMidpoint(v, a, b, c, ab);
				rockMidpoint(v, b, a, c, ba);
				CHECK(ab[0] == ba[0] && ab[1] == ba[1] && ab[2] == ba[2]);
				const float m = sqrtf(ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2]);
				CHECK(m < ROCK_MAX_RADIUS * 1.3f);
			}
	}
}

TEST(foliage_a_grove_has_a_thicket_and_a_lone_tree_a_fern)
{
	const unsigned char field[CELL_BYTES] = { 255, 0, 90, 0, 0 };
	const unsigned char lone[CELL_BYTES] = { 255, 0, 90, 0, 1 };
	const unsigned char edgeOfGrove[CELL_BYTES] = { 255, 0, 90, 0, 2 };
	const unsigned char grove[CELL_BYTES] = { 255, 0, 90, 0, 5 };
	const unsigned char cliffUnderTrees[CELL_BYTES] = { 0, 0, 0, CF_CLIFF, 5 };
	const Piece floor[] = { PIECE_LITTER, PIECE_FERN, PIECE_SAPLING, PIECE_LOG, PIECE_STUMP };
	for (size_t i = 0; i < sizeof(floor) / sizeof(floor[0]); ++i)
	{
		CHECK_EQ(countPiece(floor[i], field), 0);					// no trees, no floor
		CHECK_EQ(countPiece(floor[i], cliffUnderTrees), 0);	// and nothing on a cliff
	}
	CHECK_EQ(countPiece(PIECE_LITTER, lone), 0);				// no rust spot round a lone trunk
	CHECK_EQ(countPiece(PIECE_LITTER, edgeOfGrove), 0);	// litter only under a real canopy
	CHECK(countPiece(PIECE_FERN, lone) > 0);
	CHECK_EQ(countPiece(PIECE_LOG, lone), 0);
	CHECK(countPiece(PIECE_LITTER, grove) > 3000);
	CHECK(countPiece(PIECE_FERN, grove) > countPiece(PIECE_FERN, lone));
	CHECK(countPiece(PIECE_SAPLING, edgeOfGrove) > countPiece(PIECE_SAPLING, grove));	// saplings at the edge
	CHECK(countPiece(PIECE_LOG, grove) > 0);
	CHECK(countPiece(PIECE_SHRUB, grove) > countPiece(PIECE_SHRUB, field));
	CHECK((int)groveGrass(grove) < (int)groveGrass(edgeOfGrove));	// the tall grass thins under the canopy
	CHECK_EQ((int)groveGrass(field), 255);
	CHECK(pieceThins(PIECE_LITTER) && pieceThins(PIECE_FERN));
	CHECK(!pieceThins(PIECE_SAPLING) && !pieceThins(PIECE_LOG) && !pieceThins(PIECE_STUMP));
	// a grove's bushes are green even on dry ground
	const unsigned char dryGrove[CELL_BYTES] = { 60, 110, 60, 0, 4 };
	int dry = 0;
	for (int y = 0; y < 30; ++y)
		for (int x = 0; x < 30; ++x)
			dry += ShrubSite(x,y,dryGrove).dry(true) ? 1 : 0;
	CHECK(dry < 900 / 3);
	CHECK(coniferName("PTPine01") && coniferName("SnowFirTree") && !coniferName("PTOak01"));
	// open white snow keeps its floor bare: nothing of a grove's floor, and no bush, even at a cliff's
	// foot (Winter Wolf); patchy snow among grass under trees, as on Alpine, keeps its undergrowth
	const unsigned char whiteSnow[CELL_BYTES] = { 120, 25, 40, CF_CLIFF_FOOT | CF_EDGE, 5, BARE_SNOW, 225 };
	const unsigned char patchySnow[CELL_BYTES] = { 120, 25, 40, CF_CLIFF_FOOT | CF_EDGE, 5, BARE_SNOW, 150 };
	const Piece undergrowth[] = { PIECE_SHRUB, PIECE_LITTER, PIECE_FERN, PIECE_SAPLING, PIECE_LOG, PIECE_STUMP };
	for (size_t i = 0; i < sizeof(undergrowth) / sizeof(undergrowth[0]); ++i)
	{
		CHECK_EQ(countPiece(undergrowth[i], whiteSnow), 0);
		CHECK(countPiece(undergrowth[i], patchySnow) > 0);
	}
	CHECK(countPiece(PIECE_STONE, whiteSnow) > 0);
	CHECK(whiteGround(whiteSnow) && !whiteGround(patchySnow));
}

TEST(foliage_shrub_detail_preserves_the_body_and_sits_on_sloped_ground)
{
	using GrassArt::Vec;
	struct Mesh {
		std::vector<Vec> vertices;
		std::vector<unsigned> indices;
		void point(Vec p, int, float u, float v, Vec, float bend, float)
		{
			CHECK(u >= 0 && u <= 1 && v >= 0 && v <= 1);
			CHECK(bend >= 0);
			vertices.push_back(p);
		}
		void quad(unsigned a,unsigned b,unsigned c,unsigned d)
		{
			indices.insert(indices.end(),{a,b,c,a,c,d});
		}
	};
	const unsigned char grove[CELL_BYTES] = { 255, 0, 90, CF_EDGE, 3 };
	for (int i=0; i<32; ++i) {
		const ShrubSite site(i-10,7,grove);
		auto ground=[](float x,float y) { return x*.16f+y*.1f; };
		Mesh body,leaves;
		std::vector<unsigned> starts;
		ShrubArt::grow(body,leaves,starts,site,Vec{site.wx,site.wy,0},i%2,ground);
		const int shoots = int(body.vertices.size())/ShrubArt::bodyVertices;
		CHECK(shoots >= 5 && shoots <= ShrubArt::maxShoots);
		CHECK_EQ(int(body.indices.size()),shoots*ShrubArt::bodyIndices);
		for (unsigned n : body.indices) CHECK(n < body.vertices.size());
		for (int n=0; n<shoots; ++n) {
			const Vec &root = body.vertices[n*ShrubArt::bodyVertices+1];
			CHECK(fabsf(root.z-ground(root.x,root.y)+.22f)<.001f);
		}
		CHECK_EQ(int(starts.size()),shoots*8);
		CHECK_EQ(leaves.vertices.size(),starts.size()*ShrubArt::leafVertices);
		std::sort(starts.begin(),starts.end());
		for (unsigned n=0; n<starts.size(); ++n) CHECK_EQ(starts[n],n*ShrubArt::leafVertices);
	}
	std::vector<unsigned> leaf(256*256);
	ShrubArt::bakeLeaf(leaf.data(),256);
	CHECK_EQ(leaf.front() >> 24,0u);
	CHECK_EQ(leaf[128*256+128] >> 24,255u);
	CHECK_EQ(leaf[128*256+255] >> 24,0u);
}

TEST(foliage_legacy_preview_bush_dome_is_open_only_underneath)
{
	const int (*faces)[3] = bushFaces();
	int edges[BUSH_CORNERS][BUSH_CORNERS] = { { 0 } };
	for (int f = 0; f < BUSH_FACES; ++f)
		for (int e = 0; e < 3; ++e)
		{
			const int a = faces[f][e], b = faces[f][(e + 1) % 3];
			CHECK(a >= 0 && a < BUSH_CORNERS && b >= 0 && b < BUSH_CORNERS && a != b);
			++edges[a < b ? a : b][a < b ? b : a];
		}
	int rim = 0;
	for (int a = 0; a < BUSH_CORNERS; ++a)
		for (int b = a + 1; b < BUSH_CORNERS; ++b)
			if (edges[a][b] == 1)
			{
				CHECK(a < BUSH_RING && b < BUSH_RING);	// only the ring on the ground is open
				++rim;
			}
			else if (edges[a][b] != 0)
				CHECK_EQ(edges[a][b], 2);
	CHECK_EQ(rim, BUSH_RING);
	for (int v = 0; v < BUSH_VARIANTS; ++v)
	{
		float c[BUSH_CORNERS][3];
		bushCorners(v, c);
		for (int i = 0; i < BUSH_RING; ++i)
		{
			CHECK(c[i][2] == 0.0f);
			CHECK(c[BUSH_RING * 2 + i][2] > c[BUSH_RING + i][2]);	// rings climb toward the crown
			CHECK(c[BUSH_TOP][2] > c[BUSH_RING * 2 + i][2]);
		}
		for (int i = 0; i < BUSH_CORNERS; ++i)
			CHECK(sqrtf(c[i][0] * c[i][0] + c[i][1] * c[i][1]) <= 1.16f);
	}
}

TEST(foliage_big_trees_stand_only_where_no_unit_goes)
{
	// grass, stones, twigs, flags, canopy, kind
	const unsigned char desertOpen[CELL_BYTES] = { 0, 90, 0, ROCK_SANDSTONE, 0, BARE_DESERT };
	const unsigned char desertBorder[CELL_BYTES] = { 0, 90, 0, ROCK_SANDSTONE, 0, BARE_DESERT | KIND_BORDER };
	const unsigned char desertCliff[CELL_BYTES] = { 0, 0, 0, ROCK_SANDSTONE | CF_CLIFF, 0, BARE_ROCKY };
	const unsigned char snowHug[CELL_BYTES] = { 0, 25, 0, ROCK_GRANITE, 0, BARE_SNOW | KIND_HUG };
	const unsigned char snowBorder[CELL_BYTES] = { 0, 25, 0, ROCK_GRANITE, 0, BARE_SNOW | KIND_BORDER };
	const unsigned char snowOpen[CELL_BYTES] = { 0, 25, 0, ROCK_GRANITE, 0, BARE_SNOW };
	const unsigned char grassBorder[CELL_BYTES] = { 255, 0, 90, 0, 0, BARE_NONE | KIND_BORDER };
	CHECK_EQ(countPiece(PIECE_DEAD_TREE, desertOpen), 0);
	CHECK_EQ(countPiece(PIECE_FIR, snowOpen), 0);
	CHECK(countPiece(PIECE_DEAD_TREE, desertBorder) > 0);
	CHECK(countPiece(PIECE_DEAD_TREE, desertCliff) > 0);	// sandstone rock counts as dry
	CHECK_EQ(countPiece(PIECE_FIR, snowHug), 0);	// the lane beside a cliff is open ground
	CHECK(countPiece(PIECE_FIR, snowBorder) > countPiece(PIECE_DEAD_TREE, desertBorder));	// clumps, not loose groups
	CHECK(pieceFar(PIECE_FIR) && pieceFar(PIECE_DEAD_TREE) && !pieceFar(PIECE_BOULDER));
	// every upright piece casts into the sun's map, no flat card does
	CHECK_EQ((int)pieceGroup(PIECE_FIR), (int)GROUP_FAR);
	CHECK_EQ((int)pieceGroup(PIECE_SHRUB), (int)GROUP_FIXED);
	CHECK_EQ((int)pieceGroup(PIECE_BOULDER), (int)GROUP_FIXED);
	CHECK_EQ((int)pieceGroup(PIECE_LOG), (int)GROUP_FIXED_FLAT);
	CHECK_EQ((int)pieceGroup(PIECE_TUFT), (int)GROUP_THIN);
	CHECK_EQ((int)pieceGroup(PIECE_FERN), (int)GROUP_THIN);
	CHECK_EQ((int)pieceGroup(PIECE_LITTER), (int)GROUP_THIN_FLAT);
	CHECK_EQ((int)pieceGroup(PIECE_PEBBLES), (int)GROUP_THIN_FLAT);
	CHECK_EQ((int)pieceGroup(PIECE_TWIGS), (int)GROUP_THIN_FLAT);
	CHECK_EQ(countPiece(PIECE_FIR, desertBorder), 0);
	CHECK_EQ(countPiece(PIECE_DEAD_TREE, snowHug), 0);
	CHECK_EQ(countPiece(PIECE_DEAD_TREE, grassBorder), 0);
	CHECK(!pieceThins(PIECE_DEAD_TREE) && !pieceThins(PIECE_FIR));
}

TEST(foliage_tree_meshes_are_whole_and_stand_on_their_root)
{
	for (int v = 0; v < DEAD_TREE_VARIANTS + FIR_VARIANTS; ++v)
	{
		TreeMesh m;
		const bool fir = v >= DEAD_TREE_VARIANTS;
		if (fir)
			firMesh(v - DEAD_TREE_VARIANTS, m);
		else
			deadTreeMesh(v, m);
		const int faces = (int)m.indices.size() / 3;
		CHECK_EQ((int)m.indices.size() % 3, 0);
		if (fir)
			CHECK(faces >= 32 && faces <= 36);
		else
			CHECK(faces >= 120 && faces <= 320);
		for (size_t i = 0; i < m.indices.size(); ++i)
			CHECK(m.indices[i] < m.vertices.size());
		float top = -1.0f, low = 1.0f;
		for (size_t i = 0; i < m.vertices.size(); ++i)
		{
			const TreeVertex &t = m.vertices[i];
			if (t.z > top) top = t.z;
			if (t.z < low) low = t.z;
			CHECK(t.u >= 0.0f && t.u <= 1.0f && t.v >= 0.0f && t.v <= 1.0f);
			CHECK(fir ? (t.cell == ATLAS_DEAD_BARK || t.cell == ATLAS_FIR_SPIRE
				|| t.cell == ATLAS_FIR_WHORL) : t.cell == ATLAS_DEAD_BARK);
			CHECK(fabsf(t.nx * t.nx + t.ny * t.ny + t.nz * t.nz - 1.0f) < 0.01f);
		}
		CHECK(top > 0.7f && top < 1.4f);
		CHECK(low > -0.15f && low < 0.0f);	// the root just under the ground
		if (!fir)
			continue;
		// the retail scheme: tent folded whorls from the bare trunk up, drooping more and reaching
		// less toward the top, each about the trunk; the tuft on top
		int whorls = 0, spires = 0;
		float lastZ = -1.0f, lastReach = 1.0f, firstZ = 0.0f, firstReach = 0.0f;
		size_t trunk = 0;
		while (trunk < m.vertices.size() && m.vertices[trunk].cell == ATLAS_DEAD_BARK)
			++trunk;
		CHECK_EQ((m.vertices.size() - trunk) % 4, (size_t)0);
		for (size_t q = trunk; q + 4 <= m.vertices.size(); q += 4)
		{
			const TreeVertex *c = &m.vertices[q];
			if (c[0].cell == ATLAS_FIR_SPIRE)
			{
				++spires;
				CHECK(c[0].z > c[3].z);
				continue;
			}
			CHECK_EQ(c[0].cell, (int)ATLAS_FIR_WHORL);
			const float cx = (c[0].x + c[2].x) * 0.5f, cy = (c[0].y + c[2].y) * 0.5f;
			const float reach = sqrtf((c[0].x - cx) * (c[0].x - cx) + (c[0].y - cy) * (c[0].y - cy));
			const float droop = atanf((c[0].z - c[1].z) / reach) * 57.29578f;
			CHECK(c[0].z == c[2].z && c[1].z == c[3].z);
			CHECK(droop > 19.5f && droop < 34.5f);
			CHECK(sqrtf(cx * cx + cy * cy) <= FIR_TIER_OFFSET + FIR_LEAN + 1e-4f);
			CHECK(c[0].z > lastZ && reach < lastReach);
			if (whorls == 0)
			{
				firstZ = c[1].z;	// the bare trunk ends where the lowest tier's corners hang
				firstReach = reach;
			}
			lastZ = c[0].z;
			lastReach = reach;
			++whorls;
		}
		CHECK(whorls >= FIR_TIERS_MIN && whorls <= FIR_TIERS_MAX);
		CHECK(firstZ >= FIR_BARE_LOW - 1e-4f && firstZ <= FIR_BARE_LOW + FIR_BARE_SPREAD + 1e-4f);
		CHECK_NEAR(firstReach, FIR_REACH_LOW, 1e-4f);
		CHECK_NEAR(lastReach, FIR_REACH_TOP, 1e-4f);
		CHECK_EQ(spires, 2);
	}
}

TEST(foliage_screen_draws_every_piece_written_and_the_sun_every_upright_one)
{
	// group sizes with empty groups in every position, as chunks have them
	const int layouts[][PIECE_GROUPS] = {
		{ 0, 5, 2, 40, 30 }, { 3, 0, 0, 12, 0 }, { 0, 0, 0, 0, 7 }, { 2, 9, 0, 0, 4 }, { 0, 6, 1, 0, 0 },
		{ 4, 0, 3, 8, 0 }, { 0, 0, 0, 0, 0 }, { 1, 1, 1, 1, 1 }
	};
	for (size_t l = 0; l < sizeof(layouts) / sizeof(layouts[0]); ++l)
	{
		const int *groups = layouts[l];
		const int total = groupStart(groups, PIECE_GROUPS);
		// the screen at full share: every piece once
		std::vector<int> drawn(total, 0);
		PieceRange screen[2];
		screenRanges(groups, groups[GROUP_THIN], groups[GROUP_THIN_FLAT], screen);
		CHECK_EQ(screen[0].count, total);
		CHECK_EQ(screen[1].count, 0);
		for (int r = 0; r < 2; ++r)
			for (int i = screen[r].first; i < screen[r].first + screen[r].count; ++i)
			{
				CHECK(i >= 0 && i < total);
				if (i >= 0 && i < total)
					++drawn[i];
			}
		for (int i = 0; i < total; ++i)
			CHECK_EQ(drawn[i], 1);
		// the bushes and rocks (GROUP_FIXED) are drawn whatever the thinning
		screenRanges(groups, 0, 0, screen);
		CHECK(screen[0].count >= groupStart(groups, GROUP_THIN));
		// the sun: every upright piece the screen drew, no flat one
		PieceRange sun[2];
		casterRanges(groups, groups[GROUP_THIN], sun);
		if (!groups[GROUP_FIXED_FLAT])
			CHECK_EQ(sun[1].count, 0);
		std::vector<int> cast(total, 0);
		for (int r = 0; r < 2; ++r)
			for (int i = sun[r].first; i < sun[r].first + sun[r].count; ++i)
				if (i >= 0 && i < total)
					++cast[i];
		for (int g = 0; g < PIECE_GROUPS; ++g)
		{
			const bool flat = g == GROUP_FIXED_FLAT || g == GROUP_THIN_FLAT;
			for (int i = groupStart(groups, g); i < groupStart(groups, g + 1); ++i)
				CHECK_EQ(cast[i], flat ? 0 : 1);
		}
		// Even with every optional card dropped, both passes retain all shrubs.
		casterRanges(groups, 0, sun);
		CHECK_EQ(sun[0].count,groups[GROUP_FAR]+groups[GROUP_FIXED]);
		CHECK_EQ(sun[1].count,0);
	}
}

TEST(foliage_batching_skips_thinned_and_noncasting_pieces)
{
	const int groups[PIECE_GROUPS] = { 1, 6, 2, 8, 4 };
	PieceRange ranges[2];
	screenRanges(groups, 3, 2, ranges);
	CHECK_EQ(ranges[0].count, 12);
	CHECK_EQ(ranges[1].first, 17);
	CHECK_EQ(ranges[1].count, 2);
	casterRanges(groups, 3, ranges);
	CHECK_EQ(ranges[0].count, 7);
	CHECK_EQ(ranges[1].first, 9);
	CHECK_EQ(ranges[1].count, 3);
}

TEST(foliage_clear_zeroes_every_byte_of_a_cell)
{
	std::vector<unsigned char> cells(10 * 10 * CELL_BYTES, 0);
	cells[(5 * 10 + 5) * CELL_BYTES + BYTE_FLAGS] = CF_CLIFF;		// a boulder cell with no grass
	cells[(5 * 10 + 6) * CELL_BYTES + BYTE_STONES] = 90;
	Grid g = { &cells[0], 10, 10, 10.0f, 0.0f, 0.0f, CELL_BYTES };
	CHECK_EQ(clearCapsule(g, 60.0f, 55.0f, 60.0f, 55.0f, 6.0f), 2);
	for (size_t i = 0; i < cells.size(); ++i)
		CHECK_EQ((int)cells[i], 0);
}

TEST(foliage_waits_for_the_player_to_know_of_the_building)
{
	// a site is the picture its building is first seen on, negative for one that goes unseen
	std::vector<int> sites = { 2, -1, 0, 2, 5 };
	std::vector<int> cleared;
	int picture = 0;
	const auto stateOf = [&](int site) {
		return site < 0 ? SITE_GONE : site <= picture ? SITE_KNOWN : SITE_UNSEEN;
	};
	const auto clear = [&](int site) { cleared.push_back(site); };

	// in sight the moment it stands: at once.  The one that went unseen keeps its ground for good
	settleSites(sites, stateOf, clear);
	CHECK(cleared == std::vector<int>({ 0 }));
	CHECK(sites == std::vector<int>({ 2, 2, 5 }));

	// in the fog nothing moves
	picture = 1;
	settleSites(sites, stateOf, clear);
	CHECK_EQ((int)cleared.size(), 1);

	// scouted: every one there is to see, and each once
	for (picture = 2; picture < 8; ++picture)
		settleSites(sites, stateOf, clear);
	CHECK(cleared == std::vector<int>({ 0, 2, 2, 5 }));
	CHECK(sites.empty());
}

TEST(foliage_blast_bares_only_the_ground_in_sight)
{
	// ten by ten cells of grass, the fog over the left half; the blast lies across its edge, then a cell deeper in it
	std::vector<unsigned char> cells(10 * 10 * CELL_BYTES, 200), whole(cells);
	Grid g = { &cells[0], 10, 10, 10.0f, 0.0f, 0.0f, CELL_BYTES }, all = g;
	all.cells = &whole[0];
	std::vector<int> held;
	const auto seen = [](int i, int) { return i >= 5; };
	const auto hold = [&](int i, int j) { held.push_back(j * 10 + i); };
	Range range;
	const int cleared = clearBlast(g, 50.0f, 50.0f, 25.0f, seen, hold, &range);
	CHECK(cleared > 0);
	CHECK_EQ(cleared, (int)held.size());

	// nothing moved in the fog, and what was held is just what a blast in plain sight takes there
	const int inPlainSight = clearCapsule(all, 50.0f, 50.0f, 50.0f, 50.0f, 25.0f);
	CHECK_EQ(cleared + (int)held.size(), inPlainSight);
	for (int c = 0; c < 100; ++c)
	{
		const bool isHeld = std::find(held.begin(), held.end(), c) != held.end();
		const unsigned char left = c % 10 < 5 ? 200 : whole[c * CELL_BYTES];
		for (int b = 0; b < CELL_BYTES; ++b)
			CHECK_EQ((int)cells[c * CELL_BYTES + b], (int)left);
		CHECK_EQ(isHeld, c % 10 < 5 && whole[c * CELL_BYTES] == 0);
	}
	CHECK_EQ(clearBlast(g, 15.0f, 50.0f, 12.0f, seen, hold, &range), 0);
}
