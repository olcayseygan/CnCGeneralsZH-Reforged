// The load board's layout in the menu language (README-loading.md beside loading.py under the
// wrapper's experiments/proofs/2026-11-24/screens/loading): the wings from one player to thirty-two,
// the middle's stack for every mix of versus, map shape, rules and watchers, the nights' band, the
// clocks at the match's speed, the transfer's rows; and the team numbers the load board and the score
// screen share.  Included into test_gameengine.cpp.

#include "GameClient/LoadScreenLayout.h"
#include "GameClient/ScoreScreenLayout.h"
#include "GameClient/UIStyle.h"

TEST(load_screen_and_score_screen_call_teams_by_one_number)
{
	// lobby teams 2 and 1, a player alone, lobby team 2 again (allies broken up), another alone:
	// the first two keep their lobby numbers, the rest take the lowest free ones in seat order
	std::vector< Int > shared, first;
	const Int lobby[ 5 ] = { 1, 0, -1, 1, -1 };
	for( Int t = 0; t < 5; t++ )
	{
		shared.push_back( lobby[ t ] );
		first.push_back( t );
	}
	const std::vector< Int > number = ScoreScreen_teamNumbers( shared, first, 33 );
	CHECK_EQ( (Int)number.size(), 5 );
	CHECK_EQ( number[ 0 ], 2 );
	CHECK_EQ( number[ 1 ], 1 );
	CHECK_EQ( number[ 2 ], 3 );
	CHECK_EQ( number[ 3 ], 4 );
	CHECK_EQ( number[ 4 ], 5 );
	// a lobby number past the highest is no lobby number
	std::vector< Int > high( 1, 40 ), zero( 1, 0 );
	CHECK_EQ( ScoreScreen_teamNumbers( high, zero, 33 )[ 0 ], 1 );

	// a 2v1v1: seats 0 and 1 lobby team 1, seats 2 and 3 alone.  The load board lists the teams in
	// seat order, the score screen in standings order (seat 3 won, then the pair, then seat 2):
	// each team gets one number on both
	std::vector< Int > loadShared, loadFirst;
	loadShared.push_back( 0 );
	loadFirst.push_back( 0 );
	loadShared.push_back( -1 );
	loadFirst.push_back( 2 );
	loadShared.push_back( -1 );
	loadFirst.push_back( 3 );
	const std::vector< Int > onLoad = ScoreScreen_teamNumbers( loadShared, loadFirst, 33 );
	const Int standings[ 3 ] = { 2, 0, 1 };	// the score screen's rows as load board teams
	std::vector< Int > scoreShared, scoreFirst;
	for( Int row = 0; row < 3; row++ )
	{
		scoreShared.push_back( loadShared[ standings[ row ] ] );
		scoreFirst.push_back( loadFirst[ standings[ row ] ] );
	}
	const std::vector< Int > onScore = ScoreScreen_teamNumbers( scoreShared, scoreFirst, 33 );
	for( Int row = 0; row < 3; row++ )
		CHECK_EQ( onScore[ row ], onLoad[ standings[ row ] ] );
	CHECK_EQ( onLoad[ 0 ], 1 );
	CHECK_EQ( onLoad[ 1 ], 2 );
	CHECK_EQ( onLoad[ 2 ], 3 );
}

TEST(load_screen_wing_rows_match_the_design_table)
{
	// README-loading.md's "Row sizes by player count", row by row
	LoadWingPlan plan = LoadScreen_planWing( 1, 1, TRUE );		// 1 v 1
	CHECK_EQ( (Int)plan.row, (Int)LOAD_ROW_POSTER );
	CHECK_EQ( plan.rowPitch, 692 );
	plan = LoadScreen_planWing( 1, 2, FALSE );
	CHECK_EQ( (Int)plan.row, (Int)LOAD_ROW_CARD );
	CHECK_EQ( plan.rowPitch, 346 );
	plan = LoadScreen_planWing( 2, 2, TRUE );								// a 2 v 1 v 1's right wing
	CHECK_EQ( plan.rowPitch, 312 );
	plan = LoadScreen_planWing( 1, 3, FALSE );
	CHECK_EQ( plan.rowPitch, 230 );
	plan = LoadScreen_planWing( 1, 4, FALSE );							// a 4 v 4
	CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_CARD );
	CHECK_EQ( (Int)plan.row, (Int)LOAD_ROW_CARD );
	CHECK_EQ( plan.rowPitch, 173 );
	plan = LoadScreen_planWing( 2, 4, FALSE );
	CHECK_EQ( plan.rowPitch, 156 );
	plan = LoadScreen_planWing( 1, 5, FALSE );							// five a team: lines
	CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_LINE );
	CHECK_EQ( (Int)plan.row, (Int)LOAD_ROW_LINE );
	CHECK_EQ( plan.rowPitch, 88 );
	plan = LoadScreen_planWing( 1, 8, FALSE );
	CHECK_EQ( plan.rowPitch, 87 );
	plan = LoadScreen_planWing( 2, 8, FALSE );
	CHECK_EQ( plan.rowPitch, 80 );
	plan = LoadScreen_planWing( 2, 16, FALSE );							// 8 v 8 v 8 v 8
	CHECK_EQ( plan.rowPitch, 40 );
	plan = LoadScreen_planWing( 8, 16, FALSE );							// sixteen teams of two
	CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_RULE );
	CHECK_EQ( plan.rowPitch, 40 );
	plan = LoadScreen_planWing( 16, 16, TRUE );							// a free-for-all of 32
	CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_NONE );
	CHECK_EQ( plan.rowPitch, 46 );
}

TEST(load_screen_wings_fit_the_body_from_one_to_thirty_two)
{
	const Int body = LOAD_BODY_BOTTOM - LOAD_BODY_TOP;
	for( Int rows = 1; rows <= 32; rows++ )
	{
		for( Int teams = 1; teams <= rows; teams++ )
		{
			// every team one player is what the board calls alone, and nothing else is
			for( Int alone = 0; alone < 2; alone++ )
			{
				if( ( alone == 1 ) != ( teams == rows ) )
					continue;
				const LoadWingPlan plan = LoadScreen_planWing( teams, rows, alone == 1 );
				// nothing leaves the body, and the plan's own sum is what it says
				CHECK( plan.used <= body );
				CHECK_EQ( plan.used, plan.headHeight * teams + plan.rowPitch * rows + plan.gap * ( teams - 1 ) );
				CHECK( plan.rowHeight > 0 && plan.rowHeight < plan.rowPitch );
				// a card holds a human's four lines; a poster its portrait over them
				if( plan.row != LOAD_ROW_LINE )
				{
					CHECK( plan.rowPitch >= LOAD_CARD_LEAST );
					CHECK( plan.rowHeight >= LoadScreen_cardText( TRUE, LOAD_PITCH_BAR ) );
				}
				else
					CHECK( plan.rowPitch <= LOAD_LINE_MOST );
				if( plan.row == LOAD_ROW_POSTER )
				{
					const Int text = LoadScreen_cardText( TRUE, LOAD_PITCH_BAR );
					const Int side = LoadScreen_posterPortrait( LOAD_WING_WIDTH, plan.rowHeight, text, FALSE );
					CHECK( side > 0 && 8 + side + 20 + text <= plan.rowHeight );
					CHECK( side <= LOAD_WING_WIDTH - 36 );
				}
				// sixteen rows to a wing still read, however their teams split: an 18 px name on a row
				// of 32 or more (40 in the design's two cases, 8 v 8 v 8 v 8 and sixteen pairs)
				if( rows <= 16 )
					CHECK( plan.rowPitch >= 32 );
				// the heads: none for a free-for-all, a rule past four teams, else a card's or a line's
				if( alone && teams > 2 )
					CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_NONE );
				else if( teams > 4 )
					CHECK_EQ( (Int)plan.head, (Int)LOAD_HEAD_RULE );
				else
					CHECK_EQ( (Int)plan.head, plan.row == LOAD_ROW_LINE ? (Int)LOAD_HEAD_LINE : (Int)LOAD_HEAD_CARD );
			}
		}
	}
	// a card's portrait stands inside its row and never past 300
	for( Int height = 1; height < 800; height += 7 )
	{
		const Int side = LoadScreen_cardPortrait( height );
		CHECK( side >= 1 && side <= LOAD_PORTRAIT_MOST );
		if( height > 17 )
			CHECK( side <= height - 16 );
	}
	// a plain side's picture is small art and stops at 360 on a poster
	CHECK_EQ( LoadScreen_posterPortrait( LOAD_WING_WIDTH, 692 - 8, LoadScreen_cardText( FALSE, 0 ), TRUE ), LOAD_PLAIN_PORTRAIT_MOST );
}

TEST(load_screen_teams_go_whole_to_the_lighter_wing)
{
	// two teams face each other, whatever their sizes
	std::vector< Int > sizes;
	sizes.push_back( 1 );
	sizes.push_back( 7 );
	std::vector< Int > wing = LoadScreen_wingOfTeams( sizes );
	CHECK_EQ( wing[ 0 ], 0 );
	CHECK_EQ( wing[ 1 ], 1 );
	// 2 v 1 v 1: the pair left, the two alone right
	sizes.clear();
	sizes.push_back( 2 );
	sizes.push_back( 1 );
	sizes.push_back( 1 );
	wing = LoadScreen_wingOfTeams( sizes );
	CHECK_EQ( wing[ 0 ], 0 );
	CHECK_EQ( wing[ 1 ], 1 );
	CHECK_EQ( wing[ 2 ], 1 );
	// 8 v 8 v 8 v 8: two teams a wing, sixteen rows each
	sizes.assign( 4, 8 );
	wing = LoadScreen_wingOfTeams( sizes );
	Int rows[ 2 ] = { 0, 0 };
	for( Int t = 0; t < 4; t++ )
		rows[ wing[ t ] ] += sizes[ t ];
	CHECK_EQ( rows[ 0 ], 16 );
	CHECK_EQ( rows[ 1 ], 16 );
	// a free-for-all of 32 splits sixteen and sixteen
	sizes.assign( 32, 1 );
	wing = LoadScreen_wingOfTeams( sizes );
	rows[ 0 ] = rows[ 1 ] = 0;
	for( Int t = 0; t < 32; t++ )
		rows[ wing[ t ] ]++;
	CHECK_EQ( rows[ 0 ], 16 );
	CHECK_EQ( rows[ 1 ], 16 );
}

TEST(load_screen_middle_stack_stays_in_the_body)
{
	const Real aspects[ 6 ] = { 0.4f, 0.75f, 1.0f, 370.0f / 190.0f, 2.5f, 4.0f };
	for( Int versus = 0; versus < 2; versus++ )
	{
		for( Int a = 0; a < 6; a++ )
		{
			for( Int well = 0; well < 2; well++ )
			{
				for( Int rules = 0; rules <= 9; rules++ )
				{
					for( Int observers = 0; observers < 2; observers++ )
					{
						for( Int nights = 0; nights < 2; nights++ )
						{
							const LoadMiddlePlan plan = LoadScreen_planMiddle( versus == 1, aspects[ a ], well == 1, rules, observers == 1, nights == 1 );
							CHECK( plan.bottom <= LOAD_BODY_BOTTOM );
							CHECK( plan.map.lo.x >= LOAD_MIDDLE_LEFT && plan.map.hi.x <= LOAD_MIDDLE_RIGHT );
							CHECK( plan.map.hi.x - plan.map.lo.x <= LOAD_MAP_LARGEST );
							CHECK( plan.map.hi.y - plan.map.lo.y <= LOAD_MAP_LARGEST );
							CHECK( plan.map.hi.y > plan.map.lo.y );
							// VS stands over the map, never on it
							if( versus )
								CHECK( plan.vsTop >= 0 && plan.vsTop + 50 <= plan.map.lo.y );
							else
								CHECK_EQ( plan.vsTop, -1 );
							// a well is the column's width; a preview keeps its shape within a pixel
							if( well )
								CHECK_EQ( plan.map.hi.x - plan.map.lo.x, LOAD_MIDDLE_RIGHT - LOAD_MIDDLE_LEFT );
							else
							{
								const Real drawn = (Real)( plan.map.hi.x - plan.map.lo.x ) / (Real)( plan.map.hi.y - plan.map.lo.y );
								CHECK( drawn / aspects[ a ] > 0.97f && drawn / aspects[ a ] < 1.03f );
							}
							Int y = plan.map.hi.y;
							if( nights )
							{
								CHECK( plan.nightsTop >= y );
								y = plan.nightsTop + LOAD_NIGHTS_HEIGHT;
							}
							if( rules > 0 )
							{
								// nine rules and the watchers under a tall map keep a row of 30; under the
								// nights, Apocalypse's four keep one of 30 too
								CHECK( plan.rulesTop >= y );
								CHECK( plan.rulePitch <= LOAD_RULE_PITCH );
								if( !nights || rules <= 4 )
									CHECK( plan.rulePitch >= 30 );
								y = plan.rulesTop + LOAD_SECTION_HEAD + rules * plan.rulePitch;
							}
							else
								CHECK_EQ( plan.rulesTop, -1 );
							if( observers )
							{
								CHECK( plan.observersTop >= y );
								y = plan.observersTop + LOAD_SECTION_HEAD + 30;
							}
							CHECK_EQ( plan.bottom, y );
						}
					}
				}
			}
		}
	}
	// Iron Dragon's 4 v 4 with eight rules and two watchers: the map the column's width
	const LoadMiddlePlan iron = LoadScreen_planMiddle( TRUE, 370.0f / 190.0f, FALSE, 8, TRUE, FALSE );
	CHECK_EQ( iron.map.hi.x - iron.map.lo.x, LOAD_MAP_LARGEST );
	CHECK_EQ( iron.map.lo.y, 192 );
	CHECK_EQ( iron.rulePitch, LOAD_RULE_PITCH );
}

TEST(load_screen_apocalypse_nights_and_clocks)
{
	// the band: every phase at least its floor, the four filling the column exactly
	const Int seconds[ 4 ] = { 240, 45, 120, 30 };
	Int widths[ 4 ];
	LoadScreen_nightWidths( LOAD_MIDDLE_RIGHT - LOAD_MIDDLE_LEFT, seconds, LOAD_NIGHT_LEAST, widths );
	Int sum = 0;
	for( Int each = 0; each < 4; each++ )
	{
		CHECK( widths[ each ] >= LOAD_NIGHT_LEAST );
		sum += widths[ each ];
	}
	CHECK_EQ( sum, LOAD_MIDDLE_RIGHT - LOAD_MIDDLE_LEFT );
	CHECK( widths[ 2 ] > widths[ 1 ] && widths[ 0 ] > widths[ 2 ] );

	// game seconds on the wall clock at the match's speed: the design's 1.5x figures, and retail's own
	CHECK_EQ( LoadScreen_wallSeconds( 240, 150 ), 160 );
	CHECK_EQ( LoadScreen_wallSeconds( 45, 150 ), 30 );
	CHECK_EQ( LoadScreen_wallSeconds( 120, 150 ), 80 );
	CHECK_EQ( LoadScreen_wallSeconds( 30, 150 ), 20 );
	CHECK_EQ( LoadScreen_wallSeconds( 60, 150 ), 40 );
	CHECK_EQ( LoadScreen_wallSeconds( 20, 150 ), 13 );
	CHECK_EQ( LoadScreen_wallSeconds( 240, 100 ), 240 );
	CHECK_EQ( LoadScreen_wallSeconds( 240, 200 ), 120 );
	CHECK_EQ( LoadScreen_wallSeconds( 45, 0 ), 45 );
}

TEST(load_screen_mission_count_follows_the_chain)
{
	// GEN_USA: Mission01 to Mission07 in order; GEN_GLA skips Mission03, seven missions numbered to 08
	const char *const usa[ 7 ] = { "mission01", "mission02", "mission03", "mission04", "mission05", "mission06", "mission07" };
	const char *const gla[ 7 ] = { "mission01", "mission02", "mission04", "mission05", "mission06", "mission07", "mission08" };
	CHECK_EQ( LoadScreen_missionPlace( usa, 7, "mission01" ), 1 );
	CHECK_EQ( LoadScreen_missionPlace( usa, 7, "mission07" ), 7 );
	CHECK_EQ( LoadScreen_missionPlace( gla, 7, "mission04" ), 3 );
	CHECK_EQ( LoadScreen_missionPlace( gla, 7, "mission08" ), 7 );
	// a mission off the chain has no place, so the count and its pips are not drawn
	CHECK_EQ( LoadScreen_missionPlace( gla, 7, "mission03" ), 0 );
	CHECK_EQ( LoadScreen_missionPlace( usa, 0, "mission01" ), 0 );
}

TEST(load_screen_transfer_rows_fit_the_body)
{
	// two columns of up to sixteen humans each, at most 76 a row, never past the body
	const Int top = LOAD_BODY_TOP + 4 + LOAD_SECTION_HEAD;
	for( Int rows = 1; rows <= 16; rows++ )
	{
		const Int pitch = LoadScreen_transferRow( rows );
		CHECK( pitch <= LOAD_TRANSFER_ROW_MOST );
		CHECK( top + rows * pitch <= LOAD_BODY_BOTTOM );
		CHECK( pitch >= 40 );
	}
	CHECK_EQ( LoadScreen_transferRow( 9 ), LOAD_TRANSFER_ROW_MOST );
}

TEST(load_screen_board_sits_on_frame_a)
{
	// the board's content inside frame A's panel at every shape, the wings and the middle apart
	CHECK( LOAD_LEFT > UIStyle::MENU_PANEL_LEFT && LOAD_RIGHT < UIStyle::MENU_PANEL_RIGHT );
	CHECK( LOAD_HEADER_RULE > UIStyle::MENU_PANEL_TOP && LOAD_BAR_BOTTOM < UIStyle::MENU_PANEL_BOTTOM );
	CHECK( LOAD_LEFT + LOAD_WING_WIDTH < LOAD_MIDDLE_LEFT );
	CHECK( LOAD_MIDDLE_RIGHT < LOAD_RIGHT - LOAD_WING_WIDTH );
	CHECK( LOAD_BODY_BOTTOM < LOAD_FOOT_RULE && LOAD_TIP_BOTTOM < LOAD_BAR_TOP );
	// the header and the content's edges are every converted screen's, so nothing jumps between them
	CHECK_EQ( LOAD_LEFT, UIStyle::MENU_INSET );
	CHECK_EQ( LOAD_RIGHT, UIStyle::MENU_PANEL_RIGHT - 32 );
	CHECK_EQ( LOAD_TITLE_TOP, UIStyle::MENU_TITLE_TOP );
	CHECK_EQ( LOAD_TITLE_BOTTOM, UIStyle::MENU_TITLE_BOTTOM );
	CHECK_EQ( LOAD_HEADER_RULE, UIStyle::MENU_HEADER_RULE );
	// the middle sits the same distance from either wing
	CHECK_EQ( LOAD_MIDDLE_LEFT - ( LOAD_LEFT + LOAD_WING_WIDTH ), ( LOAD_RIGHT - LOAD_WING_WIDTH ) - LOAD_MIDDLE_RIGHT );
	// the transfer's two columns stand flush with the content's edges
	CHECK( LOAD_LEFT + LOAD_TRANSFER_WIDTH < LOAD_RIGHT - LOAD_TRANSFER_WIDTH );
	const Int shapes[ 4 ][ 2 ] = { { 1920, 1080 }, { 1280, 720 }, { 2560, 1080 }, { 1024, 768 } };
	for( Int each = 0; each < 4; each++ )
	{
		const Int w = shapes[ each ][ 0 ], h = shapes[ each ][ 1 ];
		const IRegion2D bar = UIStyle::boardRectOn( LOAD_LEFT, LOAD_BAR_TOP, LOAD_RIGHT, LOAD_BAR_BOTTOM, w, h );
		CHECK( bar.lo.x >= 0 && bar.hi.x <= w && bar.lo.y >= 0 && bar.hi.y <= h );
		// the smallest words, 14 at 1080, never under the floor
		CHECK( UIStyle::menuTextPixels( 14, w, h ) >= UIStyle::MENU_TEXT_FLOOR );
	}
}

// The versus showcase's rows and camera, against placement.py's own asserts and fit_camera's band.

TEST(load_showcase_rows_fill_in_order_to_thirty_one)
{
	Int capacity = 0;
	for( Int r = 0; r < LOAD_SHOWCASE_ROWS; r++ )
		capacity += LOAD_SHOWCASE_CAPS[ r ];
	CHECK_EQ( capacity, LOAD_SHOWCASE_MOST );
	Int rows[ LOAD_SHOWCASE_ROWS ];
	LoadShowcase_rowsFor( 1, rows );
	CHECK( rows[ 0 ] == 1 && rows[ 1 ] == 0 && rows[ 4 ] == 0 );
	LoadShowcase_rowsFor( 8, rows );
	CHECK( rows[ 0 ] == 1 && rows[ 1 ] == 4 && rows[ 2 ] == 3 && rows[ 3 ] == 0 );
	LoadShowcase_rowsFor( 31, rows );
	CHECK( rows[ 0 ] == 1 && rows[ 1 ] == 4 && rows[ 2 ] == 6 && rows[ 3 ] == 7 && rows[ 4 ] == 13 );

	// row 1 parts round the hero's hole; any other row starts in the middle, then right, left, outward
	const Real ten[ 3 ] = { 10.0f, 10.0f, 10.0f };
	Real out[ 3 ];
	LoadShowcase_rowLayout( 1, ten, 2, out );
	CHECK_NEAR( out[ 0 ], -20.0f, 1e-4f );
	CHECK_NEAR( out[ 1 ], 20.0f, 1e-4f );
	LoadShowcase_rowLayout( 2, ten, 3, out );
	CHECK_NEAR( out[ 0 ], 0.0f, 1e-4f );
	CHECK_NEAR( out[ 1 ], 12.0f, 1e-4f );
	CHECK_NEAR( out[ 2 ], -12.0f, 1e-4f );
}

TEST(load_showcase_places_every_team_on_the_stage_apart)
{
	// an Emperor's width and a Scorpion's, as the proof checked them
	const Real halves[ 2 ] = { 13.0f, 6.5f };
	const Int sizes[ 6 ] = { 1, 3, 5, 8, 16, 31 };
	for( Int w = 0; w < 2; w++ )
	{
		for( Int s = 0; s < 6; s++ )
		{
			const Int n = sizes[ s ];
			LoadShowcaseFootprint f = { -23.0f, 32.0f, -halves[ w ], halves[ w ] };
			const std::vector< LoadShowcaseSpot > p = LoadShowcase_place( std::vector< LoadShowcaseFootprint >( n, f ) );
			CHECK_EQ( (Int)p.size(), n );
			// neighbours in a row stand their width plus the gap apart, no closer
			for( Int a = 0; a < n; a++ )
			{
				for( Int b = a + 1; b < n; b++ )
				{
					if( p[ a ].row == p[ b ].row )
						CHECK( hypotf( p[ a ].x - p[ b ].x, p[ a ].y - p[ b ].y ) >= 2.0f * halves[ w ] + LOAD_SHOWCASE_GAP - 0.5f );
				}
			}
			// the hero faces the camera, every unit stands inside the stage
			CHECK( fabsf( cosf( p[ 0 ].yaw ) ) < 1e-5f );
			CHECK_NEAR( p[ 0 ].yaw, -1.5707963f, 1e-5f );
			for( Int u = 0; u < n; u++ )
				CHECK( fabsf( atan2f( p[ u ].x, p[ u ].y - LOAD_SHOWCASE_ARC_Y ) ) < LOAD_SHOWCASE_HALF_ANGLE );
		}
	}
}

TEST(load_showcase_camera_fits_the_band_at_every_depth)
{
	// a team of n Emperor-sized boxes with heads, fitted at its deepest row's pitch: every point inside the
	// band, the horizon where the rule puts it, and a deeper team never closer than a shallow one
	Real lastDistance = 0.0f;
	const Int sizes[ 5 ] = { 1, 3, 8, 16, 31 };
	for( Int s = 0; s < 5; s++ )
	{
		const Int n = sizes[ s ];
		LoadShowcaseFootprint f = { -23.0f, 32.0f, -13.0f, 13.0f };
		const std::vector< LoadShowcaseSpot > spots = LoadShowcase_place( std::vector< LoadShowcaseFootprint >( n, f ) );
		std::vector< Real > points;
		for( Int u = 0; u < n; u++ )
		{
			for( Int c = 0; c < 8; c++ )
			{
				const Real along = ( c & 1 ) ? f.alongHi : f.alongLo;
				const Real across = ( c & 2 ) ? f.acrossHi : f.acrossLo;
				const Real co = cosf( spots[ u ].yaw ), si = sinf( spots[ u ].yaw );
				points.push_back( spots[ u ].x + co * along - si * across );
				points.push_back( spots[ u ].y + si * along + co * across );
				points.push_back( spots[ u ].z + ( ( c & 4 ) ? 20.0f : 0.0f ) );
			}
			points.push_back( spots[ u ].x );
			points.push_back( spots[ u ].y );
			points.push_back( spots[ u ].z + LOAD_SHOWCASE_HEAD );
		}
		const LoadShowcaseCamera camera = LoadShowcase_fit( points, LOAD_SHOWCASE_PITCH[ spots.back().row ] );
		Real lowY = 1.0f, highY = 0.0f;
		for( size_t i = 0; i < points.size(); i += 3 )
		{
			Real x = 0.0f, y = 0.0f;
			CHECK( LoadShowcase_project( camera, &points[ i ], &x, &y ) );
			CHECK( x >= LOAD_SHOWCASE_BAND_LEFT - 1e-3f && x <= LOAD_SHOWCASE_BAND_RIGHT + 1e-3f );
			lowY = min( lowY, y );
			highY = max( highY, y );
		}
		CHECK( lowY >= LOAD_SHOWCASE_BAND_FOOT - 0.02f && highY <= LOAD_SHOWCASE_BAND_TOP + 0.02f );
		CHECK( highY - lowY <= LOAD_SHOWCASE_BAND_TOP - LOAD_SHOWCASE_BAND_FOOT + 1e-3f );
		// a point far off on the level ground ahead lands on the horizon
		const Real distant[ 3 ] = { camera.eye[ 0 ], camera.eye[ 1 ] + 1e6f, camera.eye[ 2 ] };
		Real fx = 0.0f, fy = 0.0f;
		CHECK( LoadShowcase_project( camera, distant, &fx, &fy ) );
		CHECK_NEAR( fy, LOAD_SHOWCASE_HORIZON, 1e-3f );
		const Real distance = hypotf( camera.eye[ 1 ] - spots[ 0 ].y, camera.eye[ 2 ] - spots[ 0 ].z );
		CHECK( distance >= lastDistance );
		lastDistance = distance;
	}
}

TEST(load_showcase_turrets_scan_a_little_and_out_of_step)
{
	const Real frame = 1.0f / 30.0f;
	for( Int seed = 0; seed < 8; seed++ )
	{
		Real most = 0.0f, fastest = 0.0f, lowest = 0.0f, highest = 0.0f;
		Int still = 0, frames = 0;
		Real last = LoadShowcase_turretScan( 0.0f, seed );
		for( Real s = frame; s < 120.0f; s += frame )
		{
			const Real angle = LoadShowcase_turretScan( s, seed );
			most = max( most, fabsf( angle ) );
			lowest = min( lowest, angle );
			highest = max( highest, angle );
			fastest = max( fastest, fabsf( angle - last ) );
			still += angle == last ? 1 : 0;
			++frames;
			last = angle;
		}
		CHECK( most <= LOAD_SHOWCASE_SCAN_TURN + 1e-5f );
		CHECK( lowest < -0.1f && highest > 0.1f );		// it looks both ways
		CHECK( fastest < 0.05f );		// no snap: under three degrees between two frames
		CHECK( still > frames / 2 );		// and it holds a bearing most of the time
	}
	// two turrets never sweep as one
	Int apart = 0;
	for( Real s = 0.0f; s < 60.0f; s += 0.5f )
		apart += fabsf( LoadShowcase_turretScan( s, 0 ) - LoadShowcase_turretScan( s, 1 ) ) > 0.05f ? 1 : 0;
	CHECK( apart > 60 );
}

TEST(load_showcase_drift_stays_small_and_the_cycle_fades_between_teams)
{
	Real most = 0.0f, mostTurn = 0.0f, moved = 0.0f;
	LoadShowcaseDrift last = LoadShowcase_drift( 0.0f );
	for( Int ms = 0; ms <= 120000; ms += 33 )
	{
		const LoadShowcaseDrift d = LoadShowcase_drift( ms / 1000.0f );
		most = max( most, max( fabsf( d.x ), max( fabsf( d.y ), fabsf( d.z ) ) ) );
		mostTurn = max( mostTurn, max( fabsf( d.yaw ), fabsf( d.pitch ) ) );
		moved = max( moved, fabsf( d.x - last.x ) );
		last = d;
	}
	CHECK( most <= LOAD_SHOWCASE_DRIFT_UNITS + 1e-4f && most > 1.0f );
	CHECK( mostTurn <= LOAD_SHOWCASE_DRIFT_TURN + 1e-6f );
	CHECK( moved < 0.1f );		// slow: under a tenth of a unit between two frames at 30 a second

	const LoadShowcaseHalves onGround = { TRUE, FALSE };
	const std::vector< LoadShowcaseHalves > teams( 3, onGround ), alone( 1, onGround );
	Real black = 0.0f;
	UnsignedInt into = 0;
	CHECK_EQ( LoadShowcase_stage( 0, teams, &black, &into ), 0 );
	CHECK_NEAR( black, 0.0f, 1e-6f );		// the first comes in with no fade
	CHECK_EQ( LoadShowcase_stage( 2000, teams, &black, &into ), 0 );
	CHECK_NEAR( black, 0.0f, 1e-6f );
	CHECK_EQ( LoadShowcase_stage( 5399, teams, &black, &into ), 0 );
	CHECK( black > 0.95f );
	CHECK_EQ( LoadShowcase_stage( 5400, teams, &black, &into ), 1 );
	CHECK( black > 0.95f );
	CHECK_EQ( LoadShowcase_stage( 5800, teams, &black, &into ), 1 );
	CHECK_NEAR( black, 0.0f, 1e-6f );
	// a late draw lands on the right team, and the cycle wraps
	CHECK_EQ( LoadShowcase_stage( 3 * 5400 + 1000, teams, &black, &into ), 0 );
	CHECK_EQ( LoadShowcase_stage( 99999, alone, &black, &into ), 0 );
	CHECK_NEAR( black, 0.0f, 1e-6f );
}

TEST(load_showcase_goes_up_to_a_mixed_teams_aircraft)
{
	const LoadShowcaseHalves ground = { TRUE, FALSE }, air = { FALSE, TRUE }, mixed = { TRUE, TRUE };
	// a team all on one side stays there, no longer than before
	CHECK_EQ( ground.hold(), LOAD_SHOWCASE_HOLD_MS );
	CHECK_EQ( air.least(), LOAD_SHOWCASE_LEAST_MS );
	CHECK_NEAR( ground.up( 4000 ), 0.0f, 1e-6f );
	CHECK_NEAR( air.up( 0 ), 1.0f, 1e-6f );
	// a mixed one: the ground, then up without a step back, then the air, both seen before the match starts
	const UnsignedInt airFrom = LOAD_SHOWCASE_GROUND_MS + LOAD_SHOWCASE_RISE_MS;
	CHECK_NEAR( mixed.up( LOAD_SHOWCASE_GROUND_MS ), 0.0f, 1e-6f );
	CHECK_NEAR( mixed.up( airFrom ), 1.0f, 1e-6f );
	CHECK_NEAR( mixed.plates( 0 ), 1.0f, 1e-6f );
	CHECK_NEAR( mixed.plates( mixed.hold() ), 1.0f, 1e-6f );
	Real last = 0.0f;
	for( UnsignedInt into = 0; into <= mixed.hold(); into += 16 )
	{
		const Real up = mixed.up( into );
		CHECK( up >= last && up - last < 0.02f );
		if( up > 0.2f && up < 1.0f )
			CHECK_NEAR( mixed.plates( into ), 0.0f, 1e-6f );
		last = up;
	}
	CHECK( mixed.least() > airFrom && mixed.least() < mixed.hold() );

	// on the cycle: a mixed team between two others gets the time it needs, and into starts as it comes in
	std::vector< LoadShowcaseHalves > teams;
	teams.push_back( ground );
	teams.push_back( mixed );
	teams.push_back( air );
	const UnsignedInt second = ground.hold() + LOAD_SHOWCASE_FADE_MS, third = second + mixed.hold() + LOAD_SHOWCASE_FADE_MS;
	Real black = 0.0f;
	UnsignedInt into = 0;
	CHECK_EQ( LoadShowcase_stage( second + LOAD_SHOWCASE_FADE_MS / 2 + airFrom, teams, &black, &into ), 1 );
	CHECK_EQ( into, airFrom );
	CHECK_NEAR( black, 0.0f, 1e-6f );
	CHECK_EQ( LoadShowcase_stage( third + 1000, teams, &black, &into ), 2 );
	CHECK_EQ( LoadShowcase_cycle( teams ), third + air.hold() + LOAD_SHOWCASE_FADE_MS );
	CHECK_EQ( LoadShowcase_stage( LoadShowcase_cycle( teams ), teams, &black, &into ), 0 );
	CHECK( black > 0.95f );

	// alone, as a free for all is, it goes back down to the ground through black
	const std::vector< LoadShowcaseHalves > alone( 1, mixed );
	LoadShowcase_stage( mixed.hold() + LOAD_SHOWCASE_FADE_MS - 1, alone, &black, &into );
	CHECK( black > 0.95f );
	LoadShowcase_stage( mixed.hold() + LOAD_SHOWCASE_FADE_MS, alone, &black, &into );
	CHECK( black > 0.95f );
	CHECK_EQ( into, 0 );
}

TEST(load_showcase_aircraft_fly_clear_of_each_other_behind_the_first)
{
	for( Int count = 1; count <= LOAD_SHOWCASE_MOST; count++ )
	{
		std::vector< Real > widths;
		for( Int each = 0; each < count; each++ )
			widths.push_back( each % 3 == 0 ? 110.0f : 45.0f );
		const std::vector< LoadShowcaseSpot > spots = LoadShowcase_fly( widths );
		CHECK_EQ( (Int)spots.size(), count );
		CHECK_EQ( spots[ 0 ].row, 0 );
		CHECK_NEAR( spots[ 0 ].y, 0.0f, 1e-6f );
		for( Int each = 1; each < count; each++ )
		{
			CHECK( spots[ each ].row >= spots[ each - 1 ].row );
			CHECK( spots[ each ].y > spots[ 0 ].y && spots[ each ].z > spots[ 0 ].z );
			for( Int other = 1; other < each; other++ )
				if( spots[ other ].row == spots[ each ].row )
					CHECK( fabsf( spots[ other ].x - spots[ each ].x ) >= 0.5f * ( widths[ other ] + widths[ each ] ) );
		}
	}
}

TEST(load_bar_fills_toward_the_reported_percent_at_its_pace)
{
	// a jump from 0 to 96 is shown over 2.4 s, never at once
	CHECK_NEAR( LoadBar_fill( 0.0f, 96, 33 ), 1.32f, 1e-4f );
	CHECK_NEAR( LoadBar_fill( 0.0f, 96, 1000 ), 40.0f, 1e-4f );
	CHECK_NEAR( LoadBar_fill( 90.0f, 96, 1000 ), 96.0f, 1e-4f );
	// the network's "done, waiting" 101 fills to 100, and the bar never goes back
	CHECK_NEAR( LoadBar_fill( 99.0f, 101, 1000 ), 100.0f, 1e-4f );
	CHECK_NEAR( LoadBar_fill( 50.0f, 20, 1000 ), 50.0f, 1e-4f );
}

TEST(load_board_nobody_draws_holds_no_match_up)
{
	// a minimised window stops the drawing; the ordinary gap between two pictures does not count
	CHECK( !LoadBoard_unseen( 5000, 5033 ) );
	CHECK( !LoadBoard_unseen( 5000, 5000 + LOAD_UNSEEN_MS ) );
	CHECK( LoadBoard_unseen( 5000, 5001 + LOAD_UNSEEN_MS ) );
	// the clock wraps after 49 days up
	CHECK( !LoadBoard_unseen( 0xFFFFFFF0u, 16 ) );
}

TEST(load_showcase_plates_clear_the_units_and_each_other)
{
	// two units side by side; the second plate slides off the first, and none lands on a hull
	std::vector< LoadShowcaseBox > units;
	const LoadShowcaseBox a = { 800.0f, 500.0f, 900.0f, 600.0f };
	const LoadShowcaseBox b = { 1000.0f, 520.0f, 1100.0f, 620.0f };
	units.push_back( a );
	units.push_back( b );
	std::vector< LoadShowcaseBox > taken;
	LoadShowcaseBox first, second;
	CHECK( LoadShowcase_plate( 850.0f, 600.0f, 0, units, FALSE, 220.0f, 60.0f, taken, &first ) );
	CHECK( !LoadShowcase_overlaps( first, b ) );
	CHECK( first.top >= 600.0f );
	taken.push_back( first );
	CHECK( LoadShowcase_plate( 1050.0f, 620.0f, 1, units, FALSE, 220.0f, 60.0f, taken, &second ) );
	CHECK( !LoadShowcase_overlaps( second, first ) && !LoadShowcase_overlaps( second, a ) );
	// no room under the foot glass and not on the back row: no plate
	LoadShowcaseBox none;
	CHECK( !LoadShowcase_plate( 960.0f, 860.0f, 0, units, FALSE, 220.0f, 60.0f, taken, &none ) );

	// every general has his own vehicle; a plain side its main tank; anything else the fallback
	CHECK_STR( LoadShowcase_signatureUnit( "FactionChinaNukeGeneral" ), "Nuke_ChinaTankOverlord" );
	CHECK_STR( LoadShowcase_signatureUnit( "FactionGLA" ), "GLATankScorpion" );
	CHECK_STR( LoadShowcase_signatureUnit( "FactionNobody" ), "AmericaTankCrusader" );
	CHECK_STR( LoadShowcase_signatureUnit( NULL ), "AmericaTankCrusader" );
}
