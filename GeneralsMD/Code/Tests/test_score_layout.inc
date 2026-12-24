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
	const EndScreen::SummaryPlan ffa = endPlan( std::vector< Int >( 5, 1 ) );
	CHECK_EQ( ffa.rows[ 0 ], 3 );
	CHECK_EQ( ffa.rows[ 1 ], 2 );
	CHECK_EQ( ffa.wing[ 2 ], 0 );
	CHECK_EQ( ffa.wing[ 3 ], 1 );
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
				CHECK( plan.rowHeight >= 24 && plan.rowHeight <= EndScreen::LINE_ROW_MAX );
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

// the phone's board (docs/plans/ANDROID-TOUCH-MENUS.md in the wrapper): a 2400x1080 phone with its
// 36 dp side insets, 84 px, and a 1920x1080 one
static EndScreen::TouchBoard touchPhone( Int width, Int insetBottom = 0 )
{
	return EndScreen::touchBoard( width, 1080, 84, 84, 0, insetBottom );
}

TEST(end_screen_touch_board_meets_the_spec_sizes)
{
	using namespace EndScreen;
	// a unit is 0.9 dp: the target, the key row and the primary key hold the spec's 48, 64 and 200 dp
	CHECK( TOUCH_TARGET * TOUCH_UNIT_DP >= 48.0f );
	CHECK( TOUCH_KEY_HEIGHT * TOUCH_UNIT_DP >= 64.0f );
	CHECK( TOUCH_KEY_PRIMARY * TOUCH_UNIT_DP >= 200.0f );
	CHECK( TOUCH_GAP * TOUCH_UNIT_DP >= 8.0f );
	const TouchBoard b = touchPhone( 2400 );
	CHECK_EQ( b.height, 512 );
	CHECK_EQ( b.left, 40 );
	CHECK_EQ( b.right, b.width - 40 );
	CHECK_EQ( b.top, TOUCH_EDGE );
	CHECK_EQ( b.keysBottom, b.height - TOUCH_EDGE );
	CHECK_EQ( b.keysTop, b.keysBottom - TOUCH_KEY_HEIGHT );
	CHECK( b.contentTop > b.ruleY );
	CHECK( b.contentBottom + TOUCH_GAP <= b.keysTop );
	// a foot inset lifts the key row by as much
	const TouchBoard lifted = touchPhone( 2400, 56 );
	CHECK( lifted.keysBottom < b.keysBottom );
	CHECK_EQ( lifted.keysTop, lifted.keysBottom - TOUCH_KEY_HEIGHT );

	// a 2560x1600 tablet with the device's dp cap (1.788 pixels): a unit keeps a phone's pixels and the
	// board has more of them, 1591 x 995 where every board before was 512 high, and still holds together
	DeviceInsets &insets = TheDeviceInsets();
	const Real savedCap = insets.pixelsPerDpCap;
	insets.pixelsPerDpCap = TouchUI_pixelsPerDpCapFor( 2.0f, 1600, 1600 );
	const TouchBoard t = EndScreen::touchBoard( 2560, 1600, 64, 64, 0, 0 );
	insets.pixelsPerDpCap = savedCap;
	CHECK_NEAR( t.unit, 1.788f * TOUCH_UNIT_DP, 0.01f );
	CHECK_NEAR( t.width, 1591, 2 );
	CHECK_NEAR( t.height, 995, 2 );
	CHECK_EQ( t.left, 40 );
	CHECK_EQ( t.right, t.width - 40 );
	CHECK_EQ( t.top, TOUCH_EDGE );
	CHECK_EQ( t.keysBottom, t.height - TOUCH_EDGE );
	CHECK( t.contentBottom - t.contentTop > b.contentBottom - b.contentTop );
	// the keys and tabs keep their unit sizes at the board's own edges
	Int x0, x1;
	touchKeyRect( t, 0, 3, x0, x1 );
	CHECK_EQ( x1, t.right );
	CHECK_EQ( x1 - x0, TOUCH_KEY_PRIMARY );
	touchKeyRect( t, 2, 3, x0, x1 );
	CHECK_EQ( x1 - x0, TOUCH_KEY_SECONDARY );
	touchTabRect( t, 3, 4, x0, x1 );
	CHECK_EQ( x1, t.right );
	CHECK_EQ( x1 - x0, TOUCH_TAB_WIDTH );
	touchTabRect( t, 0, 4, x0, x1 );
	CHECK( x0 - t.left >= TOUCH_TITLE_LEAST );
	// six Direct Strike seats fit its taller content with the tallest rows
	CHECK_EQ( touchDirectStrikeRow( 6, t.contentBottom - t.contentTop ), TOUCH_DS_ROW_MOST );
}

TEST(end_screen_touch_keys_primary_right_secondaries_left)
{
	using namespace EndScreen;
	for( Int width = 1920; width <= 2400; width += 480 )
	{
		const TouchBoard b = touchPhone( width );
		for( Int count = 1; count <= 5; count++ )
		{
			Int x0, x1;
			touchKeyRect( b, 0, count, x0, x1 );
			CHECK_EQ( x1, b.right );
			CHECK_EQ( x1 - x0, TOUCH_KEY_PRIMARY );
			const Int primaryLeft = x0;
			Int previous = b.left - TOUCH_GAP;
			for( Int index = 1; index < count; index++ )
			{
				touchKeyRect( b, index, count, x0, x1 );
				CHECK( x0 >= previous + TOUCH_GAP );
				CHECK( x1 - x0 >= TOUCH_TARGET );
				CHECK( x1 - x0 <= TOUCH_KEY_SECONDARY );
				previous = x1;
			}
			CHECK( previous + TOUCH_GAP <= primaryLeft );
		}
	}
}

TEST(end_screen_touch_tabs_leave_the_title_room)
{
	using namespace EndScreen;
	const TouchBoard b = touchPhone( 1920 );
	for( Int count = 2; count <= 4; count++ )
	{
		Int x0, x1, previous = -1;
		for( Int index = 0; index < count; index++ )
		{
			touchTabRect( b, index, count, x0, x1 );
			if( index == 0 )
				CHECK( x0 - b.left >= TOUCH_TITLE_LEAST );
			else
				CHECK_EQ( x0, previous + TOUCH_GAP );
			CHECK( x1 - x0 >= TOUCH_TAB_LEAST );
			previous = x1;
		}
		CHECK_EQ( previous, b.right );
	}
	CHECK( touchTabTop( b ) >= b.top );
	CHECK( touchTabTop( b ) + TOUCH_TARGET <= b.barBottom );
}

TEST(end_screen_touch_columns_keep_the_essentials)
{
	using namespace EndScreen;
	Bool shown[ COLUMNS ];
	Int x0[ COLUMNS ], x1[ COLUMNS ];
	// units lost and destroyed, buildings built, money earned; nothing else
	const TouchBoard wide = touchPhone( 2400 );
	touchSummaryColumns( wide.right, shown, x0, x1 );
	for( Int col = 0; col < COLUMNS; col++ )
		CHECK_EQ( shown[ col ], col == 2 || col == 3 || col == 4 || col == 7 );
	CHECK_EQ( x1[ 7 ], wide.right - 8 );
	for( Int col = 1; col < COLUMNS; col++ )
		if( shown[ col ] && shown[ col - 1 ] )
			CHECK( x1[ col - 1 ] < x0[ col ] );
	// even a 4:3 board, the narrowest, leaves the name its room beside them inside the frame's edge and track
	const TouchBoard fourThree = EndScreen::touchBoard( 1440, 1080, 84, 84, 0, 0 );
	const Int first = touchSummaryColumns( fourThree.right - TOUCH_EDGE - 10, shown, x0, x1 );
	CHECK( first - ( fourThree.left + TOUCH_EDGE ) >= TOUCH_NAME_LEAST );

	// Direct Strike's seat line: a 16:9 phone drops the money spent first and keeps the damage
	Bool dsShown[ DS_COLUMNS ];
	Int dsLeft[ DS_COLUMNS ], dsRight[ DS_COLUMNS ];
	const TouchBoard narrow = touchPhone( 1920 );
	const Int figures = touchDirectStrikeColumns( narrow.left, narrow.right, TOUCH_DS_NAME_LEAST, dsShown, dsLeft, dsRight );
	CHECK( figures - narrow.left >= TOUCH_DS_NAME_LEAST );
	CHECK( !dsShown[ 3 ] );
	CHECK( dsShown[ DS_LEAD_COLUMN ] );
	CHECK_EQ( dsRight[ DS_COLUMNS - 1 ], narrow.right - 8 );
	touchDirectStrikeColumns( wide.left, wide.right, TOUCH_DS_NAME_LEAST, dsShown, dsLeft, dsRight );
	for( Int col = 0; col < DS_COLUMNS; col++ )
		CHECK( dsShown[ col ] );
}

TEST(end_screen_touch_direct_strike_six_seats_fit)
{
	using namespace EndScreen;
	// both heads and six seat lines in the content, under no foot inset and under a 24 dp one
	const Int rooms[] = { touchPhone( 2400 ).contentBottom - touchPhone( 2400 ).contentTop,
		touchPhone( 2400, 56 ).contentBottom - touchPhone( 2400, 56 ).contentTop };
	for( Int each = 0; each < 2; each++ )
	{
		const Int row = touchDirectStrikeRow( 6, rooms[ each ] );
		CHECK( row >= TOUCH_DS_ROW_LEAST );
		CHECK( 2 * TOUCH_DS_HEAD + 6 * row <= rooms[ each ] );
	}
	CHECK_EQ( touchDirectStrikeRow( 2, 400 ), TOUCH_DS_ROW_MOST );
}

TEST(end_screen_touch_list_pages)
{
	std::vector< Int > heights( 4, 44 );
	// the last page is full: two lines of 44 in 100 start at the third
	CHECK_EQ( EndScreen::touchListFirst( heights, 5, 100 ), 2 );
	CHECK_EQ( EndScreen::touchListFirst( heights, 1, 100 ), 1 );
	CHECK_EQ( EndScreen::touchListShown( heights, 2, 100 ), 2 );
	CHECK_EQ( EndScreen::touchListShown( heights, 0, 1000 ), 4 );
}
