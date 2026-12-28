// The end-of-match screens' rects in the menu language (EndScreenLayout.h): the Summary's cut for 2 to
// 32 players against README-end3.md's table, every team split fitting over the foot, the standings'
// columns, the key row and the foot's middle, the build order's folded axis and its lanes, and the
// Direct Strike rows.  Included into test_gameengine.cpp after test_score_screen.inc, whose
// scoreSplits it walks.

#include "GameClient/EndScreenLayout.h"

/// the Summary of these team sizes, a free for all when every team is one player and there are three or more
static EndScreen::SummaryPlan endPlan( const std::vector< Int > &sizes )
{
	Int players = 0, biggest = 0;
	for( size_t t = 0; t < sizes.size(); t++ )
	{
		players += sizes[ t ];
		biggest = max( biggest, sizes[ t ] );
	}
	return EndScreen::summaryPlan( sizes, players >= 3 && biggest == 1 );
}

/// how much of the content area one wing of the plan takes
static Int endWingHeight( const EndScreen::SummaryPlan &plan, const std::vector< Int > &sizes, Int wing )
{
	Int used = plan.head;
	for( size_t t = 0; t < sizes.size(); t++ )
	{
		if( plan.wing[ t ] != wing )
			continue;
		used += sizes[ t ] * plan.rowHeight;
		if( plan.kind == EndScreen::ROWS_BANDED && EndScreen::bandedHasBand( sizes[ t ] ) )
			used += plan.bandHeight;
		if( plan.totals )
			used += EndScreen::TOTALS;
	}
	return used;
}

TEST(end_screen_summary_rows_match_the_design_table)
{
	// README-end3.md, "Summary": rows and feet for one to sixteen a team, 8 x 4, 16 x 2 and 32 alone
	struct Case { Int teams, size; EndScreen::RowKind kind; Int foot, rowHeight, bandHeight; };
	const Case cases[] =
	{
		{ 2, 1, EndScreen::ROWS_CARD, EndScreen::FOOT_WIDE, 540, 0 },
		{ 2, 2, EndScreen::ROWS_CARD, EndScreen::FOOT_WIDE, 252, 0 },
		{ 2, 3, EndScreen::ROWS_CARD, EndScreen::FOOT_LINE, 210, 0 },
		{ 2, 4, EndScreen::ROWS_CARD, EndScreen::FOOT_LINE, 158, 0 },
		{ 2, 16, EndScreen::ROWS_LINE, EndScreen::FOOT_LINE, 39, 0 },
		{ 8, 4, EndScreen::ROWS_BANDED, EndScreen::FOOT_LINE, 36, EndScreen::BAND },
		{ 16, 2, EndScreen::ROWS_BANDED, EndScreen::FOOT_LINE, 31, EndScreen::BAND_TIGHT },
		{ 32, 1, EndScreen::ROWS_PLACES, EndScreen::FOOT_LINE, 45, 0 },
	};
	for( Int each = 0; each < ARRAY_SIZE( cases ); each++ )
	{
		const std::vector< Int > sizes( cases[ each ].teams, cases[ each ].size );
		const EndScreen::SummaryPlan plan = endPlan( sizes );
		CHECK_EQ( (Int)plan.kind, (Int)cases[ each ].kind );
		CHECK_EQ( plan.foot, cases[ each ].foot );
		CHECK_EQ( plan.rowHeight, cases[ each ].rowHeight );
		if( plan.kind == EndScreen::ROWS_BANDED )
			CHECK_EQ( plan.bandHeight, cases[ each ].bandHeight );
		// two teams stand one a wing; several and a free for all split their rows evenly
		CHECK_EQ( plan.rows[ 0 ], plan.rows[ 1 ] );
	}
	// a free for all's first half of the places on the left
	const EndScreen::SummaryPlan ffa = endPlan( std::vector< Int >( 9, 1 ) );
	CHECK_EQ( ffa.rows[ 0 ], 5 );
	CHECK_EQ( ffa.rows[ 1 ], 4 );
	CHECK_EQ( ffa.wing[ 4 ], 0 );
	CHECK_EQ( ffa.wing[ 5 ], 1 );
	// up to eight players, alone or in three teams and more, stand in one wing across the page
	for( Int size = 1; size <= 2; size++ )
	{
		const EndScreen::SummaryPlan few = endPlan( std::vector< Int >( 4, size ) );
		CHECK( few.single );
		CHECK_EQ( few.rows[ 0 ], 4 * size );
		CHECK_EQ( few.rows[ 1 ], 0 );
		CHECK_EQ( few.rowHeight, EndScreen::ONE_WING_ROW_MAX );
	}
	// one team alone (an Apocalypse run) takes the whole width as cards
	const EndScreen::SummaryPlan alone = endPlan( std::vector< Int >( 1, 4 ) );
	CHECK( alone.single );
	CHECK_EQ( (Int)alone.kind, (Int)EndScreen::ROWS_CARD );
	CHECK_EQ( alone.rows[ 1 ], 0 );
	// a player alone in a match of teams is his own team's line, with no band over him
	std::vector< Int > lone;
	lone.push_back( 2 );
	for( Int each = 0; each < 30; each++ )
		lone.push_back( 1 );
	const EndScreen::SummaryPlan loners = endPlan( lone );
	CHECK_EQ( (Int)loners.kind, (Int)EndScreen::ROWS_BANDED );
	CHECK_EQ( loners.bands[ 0 ] + loners.bands[ 1 ], 1 );
	// a small first team does not push everyone else into the right wing
	std::vector< Int > lopsided;
	lopsided.push_back( 1 );
	lopsided.push_back( 16 );
	lopsided.push_back( 15 );
	const EndScreen::SummaryPlan cut = endPlan( lopsided );
	CHECK_EQ( cut.wing[ 1 ], 0 );
	CHECK_EQ( cut.wing[ 2 ], 1 );
}

TEST(end_screen_every_split_fits_over_the_foot)
{
	// every split of 2 to 8 players and of 16, 24 and 32 into teams of at most sixteen: each team in a
	// wing, both wings inside the content area over the foot, line rows never under 24 px, cards never
	// under 150
	const Int counts[] = { 2, 3, 4, 5, 6, 7, 8, 16, 24, 32 };
	Int splitsSeen = 0;
	for( Int c = 0; c < ARRAY_SIZE( counts ); c++ )
	{
		std::vector< std::vector< Int > > splits;
		std::vector< Int > sizes;
		scoreSplits( counts[ c ], min( counts[ c ], 16 ), sizes, splits );
		for( size_t s = 0; s < splits.size(); s++ )
		{
			splitsSeen++;
			const EndScreen::SummaryPlan plan = endPlan( splits[ s ] );
			const Int room = EndScreen::footTop( plan.foot ) - EndScreen::CONTENT_TOP;
			CHECK_EQ( (Int)plan.wing.size(), (Int)splits[ s ].size() );
			Int listed = 0;
			for( Int w = 0; w < 2; w++ )
			{
				CHECK( endWingHeight( plan, splits[ s ], w ) <= room );
				listed += plan.rows[ w ];
			}
			CHECK_EQ( listed, counts[ c ] );
			if( plan.kind == EndScreen::ROWS_CARD )
				CHECK( plan.rowHeight >= 150 );
			else
				CHECK( plan.rowHeight >= 24 && plan.rowHeight <= ( plan.single ? EndScreen::ONE_WING_ROW_MAX : EndScreen::LINE_ROW_MAX ) );
			// the wings stay in standings order: once a team goes right, no later one comes back left
			for( size_t t = 1; t < plan.wing.size(); t++ )
				CHECK( plan.wing[ t ] >= plan.wing[ t - 1 ] );
		}
	}
	CHECK( splitsSeen > 5000 );
}

/// the table these heads and figures take, every column at least its figure wide and clear of the next
static void checkedColumns( Bool dense, Int scoreLeft, const EndScreen::SummaryNeeds &needs, Int left[ EndScreen::COLUMNS ], Int right[ EndScreen::COLUMNS ] )
{
	EndScreen::summaryColumns( EndScreen::WING_LEFT_X1, dense, scoreLeft, needs, left, right );
	CHECK_EQ( right[ EndScreen::COLUMNS - 1 ], EndScreen::WING_LEFT_X1 - 8 );
	CHECK( left[ 0 ] < right[ 0 ] );
	for( Int col = 1; col < EndScreen::COLUMNS; col++ )
	{
		CHECK( right[ col ] - left[ col ] >= needs.figure[ col ] );
		CHECK( left[ col ] - right[ col - 1 ] >= EndScreen::COLUMN_GAP );
	}
}

TEST(end_screen_columns_are_as_wide_as_their_heads_and_figures)
{
	// Turkish at 1080, a 4v4's totals under it: ÜRETİM KAYIP İMHA, YAPIM KAYIP İMHA, KAZANILAN HARCANAN over
	// $141,965 and $132,100, which stood as "$141,965$132,100" in columns 72 wide
	const EndScreen::SummaryNeeds turkish = { { 0, 59, 45, 37, 46, 45, 37, 80, 81 }, { 70, 30, 20, 20, 20, 10, 10, 82, 82 } };
	Int left[ EndScreen::COLUMNS ], right[ EndScreen::COLUMNS ];
	checkedColumns( FALSE, 0, turkish, left, right );
	for( Int col = 1; col < EndScreen::COLUMNS; col++ )
		CHECK( right[ col ] - left[ col ] >= turkish.head[ col ] );
	// the names keep room left of the score: 240 px past the wing's edge, 280 when dense
	CHECK( left[ 0 ] - EndScreen::WING_LEFT_X0 >= 240 );
	checkedColumns( TRUE, 0, turkish, left, right );
	CHECK( left[ 0 ] - EndScreen::WING_LEFT_X0 >= 280 );

	// a card gives its columns the room its score leaves, and the tallest card's score still stands clear of its picture
	CHECK_EQ( EndScreen::cardPicture( 540 ), 180 );
	CHECK_EQ( EndScreen::cardPicture( 158 ), 138 );
	const Int lowCard = EndScreen::WING_LEFT_X0 + 12 + EndScreen::cardPicture( 158 ) + 18;
	const Int tallCard = EndScreen::WING_LEFT_X0 + 12 + EndScreen::cardPicture( 540 ) + 18;
	checkedColumns( FALSE, lowCard, turkish, left, right );
	CHECK_EQ( left[ 0 ], lowCard );
	CHECK( right[ 0 ] - left[ 0 ] >= EndScreen::SCORE_WIDTH_CARD );
	CHECK( left[ 8 ] - right[ 7 ] >= EndScreen::COLUMN_GAP && right[ 8 ] - left[ 8 ] > 82 );
	checkedColumns( FALSE, tallCard, turkish, left, right );
	CHECK( right[ 0 ] - left[ 0 ] >= 100 );

	// long heads give way before a figure does, and figures past the span take their room from the score's left
	const EndScreen::SummaryNeeds longHeads = { { 0, 90, 80, 110, 90, 80, 110, 100, 90 }, { 70, 30, 20, 20, 20, 10, 10, 102, 102 } };
	checkedColumns( FALSE, 0, longHeads, left, right );
	CHECK( left[ 0 ] - EndScreen::WING_LEFT_X0 >= 240 );
	const EndScreen::SummaryNeeds hugeFigures = { { 0, 40, 40, 40, 40, 40, 40, 60, 60 }, { 90, 60, 60, 60, 60, 60, 60, 130, 130 } };
	checkedColumns( FALSE, 0, hugeFigures, left, right );
	CHECK( left[ 0 ] > EndScreen::WING_LEFT_X0 );
}

TEST(end_screen_keys_sit_right_to_left_without_touching)
{
	Int lastLeft = EndScreen::INSET_RIGHT + EndScreen::KEY_GAP;
	// four keys (Continue, Exit, Save Replay, Chat) stay clear of the left wing's edge
	for( Int index = 0; index < 4; index++ )
	{
		Int x0, x1;
		EndScreen::keyRect( index, x0, x1 );
		CHECK_EQ( x1 - x0, index == 0 ? EndScreen::KEY_PRIMARY : EndScreen::KEY_SECONDARY );
		CHECK_EQ( x1, lastLeft - EndScreen::KEY_GAP );
		lastLeft = x0;
	}
	CHECK( lastLeft > EndScreen::WING_RIGHT_X0 );
	CHECK_EQ( EndScreen::legendLeft( 16 ), 1440 );
	CHECK_EQ( EndScreen::legendLeft( 17 ), 1240 );
	// the key row stands inside both feet, and the foot's middle keeps room between the map and five keys
	CHECK( EndScreen::footTop( EndScreen::FOOT_LINE ) + EndScreen::FOOT_PAD <= EndScreen::KEYS_TOP );
	CHECK( EndScreen::KEYS_BOTTOM <= EndScreen::FOOT_BOTTOM );
	CHECK_EQ( EndScreen::footMap( EndScreen::FOOT_LINE ), 112 );
	CHECK_EQ( EndScreen::footMap( EndScreen::FOOT_WIDE ), 240 );
	CHECK_EQ( EndScreen::footMiddleLeft( EndScreen::FOOT_LINE ), 372 );
	CHECK_EQ( EndScreen::footMiddleLeft( EndScreen::FOOT_WIDE ), 550 );
	for( Int keys = 1; keys <= EndScreen::KEYS_MOST; keys++ )
		CHECK( EndScreen::footMiddleRight( keys ) - EndScreen::footMiddleLeft( EndScreen::FOOT_WIDE ) >= 300 );
	// a short row's secondary keys wide, a row of four's between, right to left without touching and clear of the
	// left wing's edge
	for( Int keys = 2; keys < EndScreen::KEYS_MOST; keys++ )
	{
		const Int secondary = keys <= EndScreen::KEYS_ROOMY_MOST ? EndScreen::KEY_SECONDARY_ROOMY : EndScreen::KEY_SECONDARY_FOUR;
		Int left = EndScreen::INSET_RIGHT + EndScreen::KEY_GAP;
		for( Int index = 0; index < keys; index++ )
		{
			Int x0, x1;
			EndScreen::keyRect( index, x0, x1, keys );
			CHECK_EQ( x1 - x0, index == 0 ? EndScreen::KEY_PRIMARY : secondary );
			CHECK_EQ( x1, left - EndScreen::KEY_GAP );
			left = x0;
		}
		CHECK( left > EndScreen::WING_RIGHT_X0 );
	}
	// the XP a match brought stands between the foot's rule and the keys, right of the middle whatever the keys
	const Int feet[] = { EndScreen::FOOT_WIDE, EndScreen::FOOT_LINE };
	for( Int each = 0; each < 2; each++ )
	{
		CHECK( EndScreen::xpStripTop( feet[ each ] ) > EndScreen::footTop( feet[ each ] ) );
		CHECK( EndScreen::xpStripBottom( feet[ each ] ) < EndScreen::KEYS_TOP );
	}
	CHECK_EQ( EndScreen::xpStripTop( EndScreen::FOOT_WIDE ), 796 );
	CHECK_EQ( EndScreen::xpStripBottom( EndScreen::FOOT_WIDE ), 962 );
	CHECK_EQ( EndScreen::xpStripBottom( EndScreen::FOOT_LINE ) - EndScreen::xpStripTop( EndScreen::FOOT_LINE ), 48 );
	for( Int keys = 1; keys <= EndScreen::KEYS_MOST; keys++ )
	{
		CHECK( EndScreen::footMiddleRight( keys, TRUE ) < EndScreen::XP_STRIP_LEFT );
		CHECK( EndScreen::footMiddleRight( keys, TRUE ) - EndScreen::footMiddleLeft( EndScreen::FOOT_WIDE ) >= 300 );
	}
	// the Graphs page's plot and Build order's tracks stand over the page's foot rule
	CHECK( EndScreen::PLOT_BOTTOM + 22 < EndScreen::PAGE_FOOT_RULE );
	CHECK( EndScreen::TRACKS_BOTTOM < EndScreen::PAGE_FOOT_RULE );
}

TEST(end_screen_build_axis_folds_where_nobody_built)
{
	const UnsignedInt fps = 30;
	// the axis ends a minute boundary past the last build with 30 s of room
	CHECK_EQ( EndScreen::buildAxisEnd( 18 * 60 * fps, fps, 30 ), 19u * 60 * fps );
	CHECK_EQ( EndScreen::buildAxisEnd( 18 * 60 * fps + 40 * fps, fps, 30 ), 20u * 60 * fps );
	CHECK_EQ( EndScreen::buildAxisEnd( 0, fps, 30 ), 60u * fps );

	// builds every 30 s through six minutes, nothing until ten, then every 30 s to eighteen
	std::vector< UnsignedInt > builds;
	for( UnsignedInt s = 10; s <= 360; s += 30 )
		builds.push_back( s * fps );
	for( UnsignedInt s = 600; s <= 1080; s += 30 )
		builds.push_back( s * fps );
	const UnsignedInt end = EndScreen::buildAxisEnd( builds.back(), fps, 30 );
	const Int left = 300, width = 1500, fold = 34;
	const std::vector< EndScreen::AxisStretch > axis = EndScreen::foldAxis( builds, end, 20 * fps, 40 * fps, fold, left, width );
	CHECK_EQ( (Int)axis.size(), 2 );
	CHECK_EQ( axis[ 0 ].from, 0u );
	CHECK_EQ( axis[ 1 ].to, end );
	// the quiet stretch 6:00 to 9:40 is gone (the last early build at 5:40), folded to 34 px
	CHECK_EQ( axis[ 0 ].to, ( 340 + 20 ) * fps );
	CHECK_EQ( axis[ 1 ].from, ( 600 - 20 ) * fps );
	CHECK_NEAR( axis[ 1 ].x0 - axis[ 0 ].x1, (Real)fold, 0.01f );
	// the width is filled exactly, and every kept stretch runs at one scale
	CHECK_NEAR( axis.back().x1, (Real)( left + width ), 0.5f );
	const Real scale0 = ( axis[ 0 ].x1 - axis[ 0 ].x0 ) / (Real)( axis[ 0 ].to - axis[ 0 ].from );
	const Real scale1 = ( axis[ 1 ].x1 - axis[ 1 ].x0 ) / (Real)( axis[ 1 ].to - axis[ 1 ].from );
	CHECK_NEAR( scale0, scale1, 0.0001f );
	// frames map left to right; one inside the fold lands in the fold's middle and is not kept
	Real last = -1.0f;
	for( UnsignedInt frame = 0; frame <= end; frame += 15 * fps )
	{
		const Real x = EndScreen::axisX( axis, frame );
		CHECK( x >= last );
		CHECK( x >= (Real)left - 0.01f && x <= (Real)( left + width ) + 0.5f );
		last = x;
	}
	CHECK_NEAR( EndScreen::axisX( axis, 480 * fps ), ( axis[ 0 ].x1 + axis[ 1 ].x0 ) * 0.5f, 0.01f );
	CHECK( !EndScreen::axisKeeps( axis, 480 * fps ) );
	CHECK( EndScreen::axisKeeps( axis, 300 * fps ) );

	// builds closer than the quiet span are joined: one stretch, no fold, the plain linear axis
	std::vector< UnsignedInt > steady;
	for( UnsignedInt s = 0; s <= 600; s += 50 )
		steady.push_back( s * fps );
	const std::vector< EndScreen::AxisStretch > linear = EndScreen::foldAxis( steady, 660 * fps, 20 * fps, 40 * fps, fold, 0, 660 );
	CHECK_EQ( (Int)linear.size(), 1 );
	CHECK_NEAR( EndScreen::axisX( linear, 330 * fps ), 330.0f, 0.5f );
	// no builds at all: the start and the end alone, a minute apart, joined
	CHECK_EQ( (Int)EndScreen::foldAxis( std::vector< UnsignedInt >(), 60 * fps, 20 * fps, 40 * fps, fold, 0, 600 ).size(), 1 );
}

TEST(end_screen_build_pictures_keep_their_true_time)
{
	// three lanes of 40 px pictures: the first three at one moment take a lane each, the fourth overlaps
	// the lane that ends soonest at its own x, never pushed right
	std::vector< Int > lanes( 3, -1000 );
	CHECK_EQ( EndScreen::buildLane( lanes, 100, 40, 3 ), 0 );
	CHECK_EQ( EndScreen::buildLane( lanes, 100, 40, 3 ), 1 );
	CHECK_EQ( EndScreen::buildLane( lanes, 110, 40, 3 ), 2 );
	CHECK_EQ( EndScreen::buildLane( lanes, 120, 40, 3 ), 0 );
	CHECK_EQ( lanes[ 0 ], 163 );
	// once clear, the first lane again
	CHECK_EQ( EndScreen::buildLane( lanes, 400, 40, 3 ), 0 );
}

/// a player's list from pairs of a second and a kind
static std::vector< EndScreen::BuildMade > madeAt( const std::vector< std::pair< Int, Int > > &secondsAndKinds )
{
	std::vector< EndScreen::BuildMade > made;
	for( size_t each = 0; each < secondsAndKinds.size(); each++ )
	{
		const EndScreen::BuildMade build = { (UnsignedInt)( secondsAndKinds[ each ].first * 30 ), secondsAndKinds[ each ].second };
		made.push_back( build );
	}
	return made;
}

TEST(end_screen_build_minutes_count_repeats_and_leave_empty_minutes_out)
{
	// the left built kind 1 three times in the first minute and once in the fourth, the right kind 9 in the fourth
	const std::vector< EndScreen::BuildMade > made[ 2 ] = { madeAt( { { 5, 1 }, { 20, 2 }, { 30, 1 }, { 59, 1 }, { 185, 1 }, { 190, 3 } } ), madeAt( { { 239, 9 } } ) };
	const std::vector< EndScreen::BuildMinute > rows = EndScreen::buildMinutes( made, 60 * 30, FALSE );
	CHECK_EQ( (Int)rows.size(), 2 );
	CHECK_EQ( rows[ 0 ].minute, 0 );
	CHECK_EQ( (Int)rows[ 0 ].side[ 0 ].size(), 2 );
	CHECK_EQ( rows[ 0 ].side[ 0 ][ 0 ].made, 0 );
	CHECK_EQ( rows[ 0 ].side[ 0 ][ 0 ].count, 3 );
	CHECK( rows[ 0 ].side[ 0 ][ 0 ].isFirst );
	CHECK( rows[ 0 ].side[ 1 ].empty() );
	CHECK_EQ( rows[ 1 ].minute, 3 );
	CHECK( !rows[ 1 ].side[ 0 ][ 0 ].isFirst );
	CHECK( rows[ 1 ].side[ 0 ][ 1 ].isFirst );
	CHECK_EQ( (Int)rows[ 1 ].side[ 1 ].size(), 1 );

	const std::vector< EndScreen::BuildMinute > firsts = EndScreen::buildMinutes( made, 60 * 30, TRUE );
	CHECK_EQ( firsts[ 0 ].side[ 0 ][ 0 ].count, 1 );
	CHECK_EQ( (Int)firsts[ 1 ].side[ 0 ].size(), 1 );
	CHECK_EQ( firsts[ 1 ].side[ 0 ][ 0 ].made, 5 );
}

TEST(end_screen_build_pages_show_every_line_once_and_never_run_over)
{
	const Int room = 626, ground = 824;
	for( Int minutes = 1; minutes <= 90; minutes++ )
	{
		std::vector< EndScreen::BuildMade > made[ 2 ];
		for( Int minute = 0; minute < minutes; minute++ )
		{
			// one to twenty-three kinds a minute on the left, one on the right
			for( Int kind = 0; kind <= minute * 7 % 23; kind++ )
			{
				const EndScreen::BuildMade build = { (UnsignedInt)( minute * 60 * 30 ), kind };
				made[ 0 ].push_back( build );
			}
			const EndScreen::BuildMade build = { (UnsignedInt)( minute * 60 * 30 ), 0 };
			made[ 1 ].push_back( build );
		}
		const EndScreen::BuildTileFit fit = EndScreen::fitBuildTiles( EndScreen::buildMinutes( made, 60 * 30, FALSE ), ground, room, 84 );
		CHECK( EndScreen::BUILD_TILE_INSET + fit.across * ( fit.width + EndScreen::BUILD_TILE_GAP ) - EndScreen::BUILD_TILE_GAP <= ground );
		const Int most = EndScreen::buildScrollMost( fit, room );
		CHECK( most == 0 || fit.width == 84 );
		for( Int first = 0; first <= most; first++ )
		{
			Int used = 0, lines = 0;
			const std::vector< EndScreen::BuildRowShown > page = EndScreen::buildPage( fit, first, room );
			for( size_t row = 0; row < page.size(); row++ )
			{
				used += EndScreen::buildRowHeight( fit, page[ row ].lines );
				lines += page[ row ].lines;
			}
			CHECK( used <= room );
			CHECK( lines > 0 );
			if( first == most )
				CHECK_EQ( first + lines, EndScreen::buildLineCount( fit ) );
			else
				CHECK( first + lines < EndScreen::buildLineCount( fit ) );
		}
	}
	// a time over an hour needs a wider picture, and gets it though the page then scrolls
	std::vector< EndScreen::BuildMade > crowded[ 2 ];
	for( Int kind = 0; kind < 200; kind++ )
	{
		const EndScreen::BuildMade build = { (UnsignedInt)( kind * 30 * 30 ), kind };
		crowded[ 0 ].push_back( build );
	}
	const std::vector< EndScreen::BuildMinute > rows = EndScreen::buildMinutes( crowded, 60 * 30, FALSE );
	CHECK_EQ( EndScreen::fitBuildTiles( rows, ground, room, 84 ).width, 84 );
	CHECK_EQ( EndScreen::fitBuildTiles( rows, ground, room, 92 ).width, 100 );
	CHECK_EQ( EndScreen::fitBuildTiles( rows, ground, room, 400 ).width, 112 );
}

TEST(end_screen_builder_faces_fill_a_side_and_no_more)
{
	const Int ground = EndScreen::MINUTES_X0 - EndScreen::MINUTES_GAP - EndScreen::INSET_LEFT;
	for( Int players = 2; players <= 31; players++ )
	{
		const Int across = min( players, (Int)EndScreen::BUILDERS_ACROSS );
		const Int cell = EndScreen::builderCell( players );
		CHECK( cell * across - EndScreen::BUILD_TILE_INSET <= ground );
		CHECK( cell >= 48 );
		CHECK_EQ( cell >= EndScreen::BUILDER_NAMED, players <= 5 );
	}
}

TEST(end_screen_event_pictures_keep_their_true_time)
{
	// a crowd steps a level at a time and past the last joins the picture there; the next clear one is on level 0
	const std::vector< Int > lefts = { 100, 110, 120, 125, 130, 200, 141 + 100 };
	const std::vector< EndScreen::EventPlace > places = EndScreen::placeEvents( lefts, 41, 3 );
	const Int levels[] = { 0, 1, 2, 2, 2, 0, 0 };
	const Int holders[] = { 0, 1, 2, 2, 2, 5, 6 };
	for( size_t each = 0; each < lefts.size(); each++ )
	{
		CHECK_EQ( places[ each ].level, levels[ each ] );
		CHECK_EQ( places[ each ].holder, holders[ each ] );
	}
	CHECK( EndScreen::placeEvents( std::vector< Int >(), 41, 3 ).empty() );
	// two pictures of one level never touch, however the times fall
	for( Int spread = 1; spread < 60; spread += 7 )
	{
		std::vector< Int > crowd;
		for( Int each = 0; each < 40; each++ )
			crowd.push_back( each * spread );
		const std::vector< EndScreen::EventPlace > stands = EndScreen::placeEvents( crowd, 41, 3 );
		std::vector< Int > last( 3, -1000 );
		for( Int each = 0; each < 40; each++ )
		{
			if( stands[ each ].holder != each )
				continue;
			CHECK( crowd[ each ] >= last[ stands[ each ].level ] + 41 );
			last[ stands[ each ].level ] = crowd[ each ];
		}
	}
	// both sides at their most levels leave the plot over half its height
	const Int side = EndScreen::EVENT_LEVELS * ( EndScreen::EVENT_HEIGHT + EndScreen::EVENT_GAP );
	const Int top = EndScreen::PLOT_TOP + EndScreen::EVENTS_DROP + side + EndScreen::EVENTS_OVER_PLOT;
	const Int bottom = EndScreen::PLOT_BOTTOM - EndScreen::EVENTS_RISE - side - EndScreen::EVENTS_UNDER_PLOT;
	CHECK( bottom - top > ( EndScreen::PLOT_BOTTOM - EndScreen::PLOT_TOP ) / 2 );
}

TEST(end_screen_lead_scales_share_one_grid)
{
	CHECK_EQ( EndScreen::niceStep( 0 ), 1 );
	CHECK_EQ( EndScreen::niceStep( 2 ), 2 );
	CHECK_EQ( EndScreen::niceStep( 3 ), 5 );
	CHECK_EQ( EndScreen::niceStep( 6 ), 10 );
	CHECK_EQ( EndScreen::niceStep( 20001 ), 50000 );
	// the drawing's match: 81,000 ahead at the end after 33,000 behind
	const EndScreen::LeadScale drawn = EndScreen::leadScale( 81000, 33000, 9600, 1100, 8 );
	CHECK_EQ( drawn.armyStep, 20000 );
	CHECK_EQ( drawn.above, 5 );
	CHECK_EQ( drawn.below, 2 );
	CHECK_EQ( drawn.incomeStep, 2000 );
	const Int leads[] = { 0, 1, 90, 1999, 40000, 1250000 };
	for( Int armyAbove : leads )
		for( Int armyBelow : leads )
			for( Int incomeAbove : leads )
				for( Int incomeBelow : leads )
				{
					const EndScreen::LeadScale scale = EndScreen::leadScale( armyAbove, armyBelow, incomeAbove, incomeBelow, 8 );
					CHECK( scale.above >= 1 && scale.below >= 1 && scale.above + scale.below <= 8 );
					CHECK( scale.armyStep * scale.above >= armyAbove && scale.armyStep * scale.below >= armyBelow );
					CHECK( scale.incomeStep * scale.above >= incomeAbove && scale.incomeStep * scale.below >= incomeBelow );
				}
}

TEST(end_screen_direct_strike_rows_fit_over_the_timeline)
{
	CHECK_EQ( EndScreen::directStrikeRowHeight( 1 ), 128 );
	CHECK_EQ( EndScreen::directStrikeRowHeight( 3 ), 104 );
	// three seats and the head leave the timeline at least 300 px over the key row, one seat 540
	CHECK( EndScreen::DS_TIMELINE_BOTTOM - EndScreen::directStrikeTimelineTop( 3 ) >= 300 );
	CHECK( EndScreen::DS_TIMELINE_BOTTOM - EndScreen::directStrikeTimelineTop( 1 ) >= 400 );
	CHECK( EndScreen::DS_TIMELINE_BOTTOM < EndScreen::PAGE_FOOT_RULE );
	// the seven figures stand inside each wing, right of the tallest row's picture
	const Int wings[ 2 ][ 2 ] = { { EndScreen::WING_LEFT_X0, EndScreen::WING_LEFT_X1 }, { EndScreen::WING_RIGHT_X0, EndScreen::WING_RIGHT_X1 } };
	for( Int w = 0; w < 2; w++ )
	{
		Int left[ EndScreen::DS_COLUMNS ], right[ EndScreen::DS_COLUMNS ];
		EndScreen::directStrikeColumns( wings[ w ][ 1 ], left, right );
		CHECK_EQ( right[ EndScreen::DS_COLUMNS - 1 ], wings[ w ][ 1 ] - 8 );
		for( Int col = 1; col < EndScreen::DS_COLUMNS; col++ )
			CHECK( right[ col - 1 ] < left[ col ] );
		CHECK( left[ 0 ] > wings[ w ][ 0 ] + 8 + EndScreen::directStrikeRowHeight( 1 ) - 16 + 16 );
	}
}
