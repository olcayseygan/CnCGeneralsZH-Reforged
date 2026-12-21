// test_observerhud.cpp: where the watcher's HUD stands (GameClient/ObserverHudLayout.h), 2 to 32 seats.

#include "test_harness.h"

#include "GameClient/ObserverHudLayout.h"

static bool overlap( const ObsRect &a, const ObsRect &b )
{
	return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

static bool inside( const ObsRect &in, const ObsRect &out )
{
	return in.x0 >= out.x0 && in.y0 >= out.y0 && in.x1 <= out.x1 && in.y1 <= out.y1;
}

TEST(observer_hud_radar_box_holds_its_glass_and_keys)
{
	const ObsRect box = ObsHud_radarBox(), glass = ObsHud_radarGlass();
	CHECK( inside( glass, box ) );
	CHECK_EQ( glass.w(), glass.h() );		// the map's square
	for( int i = 0; i < OBSHUD_KEYS; i++ )
	{
		const ObsRect k = ObsHud_key( i );
		CHECK( inside( k, box ) );
		CHECK( !overlap( k, glass ) );
		CHECK_EQ( k.w(), 58 );
		CHECK_EQ( k.h(), 36 );
		if( i > 0 )
			CHECK( !overlap( k, ObsHud_key( i - 1 ) ) );
	}
	CHECK( ObsHud_key( OBSHUD_KEYS - 1 ).y1 <= 1080 );
}

TEST(observer_hud_panel_wells_stand_inside_the_panel_and_apart)
{
	const ObsRect block = ObsHud_panelBlock();
	CHECK( inside( block, ObsHud_panel() ) );
	CHECK( inside( ObsHud_panelMoney(), block ) );
	CHECK( inside( ObsHud_panelPortrait(), block ) );
	CHECK( !overlap( ObsHud_panelPortrait(), ObsHud_panelCells() ) );
	for( int i = 0; i < 4; i++ )
	{
		CHECK( !overlap( ObsHud_panelFact( i ), ObsHud_panelPortrait() ) );
		CHECK( !overlap( ObsHud_panelFact( i ), ObsHud_panelCells() ) );
	}
	for( int row = 0; row < 2; row++ )
		for( int i = 0; i < 7; i++ )
			CHECK( inside( ObsHud_panelCell( row, i ), ObsHud_panelCells() ) );
	for( int i = 0; i < 3; i++ )
		CHECK( !overlap( ObsHud_panelCell( 2, i ), ObsHud_panelPowersWord() ) );
	for( int i = 0; i < 2; i++ )
	{
		CHECK( inside( ObsHud_panelPower( i ), ObsHud_panelCells() ) );
		CHECK( !overlap( ObsHud_panelPower( i ), ObsHud_panelPowersWord() ) );
	}
	// the radar box and the panel never meet
	CHECK( !overlap( ObsHud_panelBlock(), ObsHud_radarBox() ) );
}

TEST(observer_hud_ledger_camera_drawer_holds_its_keys_and_clock)
{
	const ObsRect camera = ObsHud_rackCamera();
	CHECK_EQ( camera.x1, 1920 );
	CHECK_EQ( camera.y0, 0 );
	for( int i = 0; i < 3; i++ )
	{
		CHECK( inside( ObsHud_rackMode( i ), camera ) );
		CHECK( !overlap( ObsHud_rackMode( i ), ObsHud_rackClock() ) );
		if( i > 0 )
			CHECK( !overlap( ObsHud_rackMode( i ), ObsHud_rackMode( i - 1 ) ) );
	}
	// the pieces' widths: free, follow, director
	CHECK_EQ( ObsHud_rackMode( 0 ).w(), 60 );
	CHECK_EQ( ObsHud_rackMode( 1 ).w(), 72 );
	CHECK_EQ( ObsHud_rackMode( 2 ).w(), 92 );
	CHECK( inside( ObsHud_rackClock(), camera ) );
	CHECK( inside( ObsHud_rackStatus(), camera ) );
	CHECK( ObsHud_rackStatus().y0 >= ObsHud_rackClock().y1 );
	CHECK( camera.y1 <= OBSHUD_RACK_STAND_Y );
}

TEST(observer_hud_ledger_rows_hold_their_parts)
{
	for( int k = 0; k < OBSHUD_COLUMNS; k++ )
	{
		const ObsRect c = ObsHud_rackColumn( k );
		CHECK( c.x0 >= OBSHUD_RACK_X0 + 20 );
		CHECK( c.x1 <= ObsHud_rackRow( OBSHUD_RACK_ROWS_Y ).x1 - 4 );
		CHECK( c.w() >= 56 );
		CHECK( c.y1 < OBSHUD_RACK_ROWS_Y );
		if( k > 0 )
			CHECK( ObsHud_rackColumn( k - 1 ).x1 <= c.x0 - 8 );
	}
	const int y = OBSHUD_RACK_ROWS_Y;
	const ObsRect row = ObsHud_rackRow( y );
	CHECK_EQ( row.h(), 42 );
	CHECK( row.y1 <= y + OBSHUD_RACK_ROW );
	CHECK_EQ( ObsHud_rackTab( y ).x1, OBSHUD_RACK_X0 );
	CHECK( ObsHud_rackTeam( y ).y1 <= y + OBSHUD_RACK_TEAM );
	const ObsRect details = ObsHud_rackDetails( y );
	CHECK( details.y1 <= y + OBSHUD_RACK_DETAILS );
	CHECK( inside( ObsHud_rackPower( y ), details ) );
	for( int i = 0; i < 3; i++ )
	{
		CHECK( inside( ObsHud_rackQueue( y, i ), details ) );
		CHECK( !overlap( ObsHud_rackQueue( y, i ), ObsHud_rackPower( y ) ) );
		if( i > 0 )
			CHECK( !overlap( ObsHud_rackQueue( y, i ), ObsHud_rackQueue( y, i - 1 ) ) );
	}
}

TEST(observer_hud_ledger_grows_with_its_list_and_stays_clear)
{
	// the round 24 mockup's feet: a duel at 314, two teams of four at 650, 716 with the followed seat's details
	CHECK_EQ( ObsHud_rackFoot( ObsHud_rackList( 0, 2, 0 ) ), 314 );
	CHECK_EQ( ObsHud_rackFoot( ObsHud_rackList( 2, 8, 0 ) ), 650 );
	CHECK_EQ( ObsHud_rackFoot( ObsHud_rackList( 2, 8, 1 ) ), 716 );
	CHECK_EQ( ObsHud_rackFoot( ObsHud_rackListRoom() ), 1080 );
	// 16 seats in two teams fit; their followed seat's details or 32 seats scroll
	CHECK( ObsHud_rackList( 2, 16, 0 ) <= ObsHud_rackListRoom() );
	CHECK( ObsHud_rackList( 2, 16, 1 ) > ObsHud_rackListRoom() );
	CHECK( ObsHud_rackList( 2, 32, 0 ) > ObsHud_rackListRoom() );
	for( int seats = 2; seats <= 32; seats++ )
		for( int teams = 0; teams <= 4; teams++ )
		{
			int list = ObsHud_rackList( teams, seats, 1 );
			if( list > ObsHud_rackListRoom() )
				list = ObsHud_rackListRoom();
			const ObsRect block = ObsHud_rackBlock( ObsHud_rackFoot( list ) );
			CHECK( block.y1 <= 1080 );
			CHECK( !overlap( block, ObsHud_radarBox() ) );
			CHECK( !overlap( block, ObsHud_panelBlock() ) );
			CHECK( inside( ObsHud_rackLegend( ObsHud_rackFoot( list ) - OBSHUD_RACK_FOOT_PAD - OBSHUD_RACK_LEGEND ), block ) );
		}
}

TEST(observer_hud_ai_drawer_holds_its_fields_and_lines_clear_of_the_rest)
{
	const ObsRect drawer = ObsHud_think();
	CHECK_EQ( drawer.x0, 0 );		// hung off the screen's left edge
	CHECK( drawer.x1 < OBSHUD_RACK_X0 - OBSHUD_RACK_TAB_OUT );
	CHECK( !overlap( drawer, ObsHud_radarBox() ) );
	CHECK( !overlap( drawer, ObsHud_tip( 420 ) ) );
	CHECK( inside( ObsHud_thinkName(), drawer ) );
	CHECK( ObsHud_thinkName().h() >= 18 );
	const ObsRect list = ObsHud_thinkList();
	CHECK( inside( list, drawer ) );
	CHECK( list.y1 <= drawer.y1 - 8 );		// the drawer closes under the list
	for( int i = 0; i < OBSHUD_THINK_FIELDS; i++ )
	{
		const ObsRect f = ObsHud_thinkField( i );
		CHECK( inside( f, drawer ) );
		CHECK( f.h() >= 22 );
		CHECK( !overlap( f, ObsHud_thinkName() ) );
		CHECK( !overlap( f, list ) );
		if( i > 0 )
			CHECK( !overlap( f, ObsHud_thinkField( i - 1 ) ) );
	}
	for( int i = 0; i < OBSHUD_THINK_LINES; i++ )
	{
		CHECK( inside( ObsHud_thinkLine( i ), list ) );
		CHECK( ObsHud_thinkLine( i ).h() >= 20 );		// 15 px words
	}
}

TEST(observer_hud_tab_table_holds_four_columns_of_eight)
{
	const ObsRect table = ObsHud_tabTable();
	CHECK( !overlap( table, ObsHud_tabTitles() ) );
	CHECK( !overlap( table, ObsHud_tabFacts() ) );
	for( int c = 0; c < OBSHUD_TAB_COLUMNS; c++ )
	{
		const ObsRect col = ObsHud_tabColumn( c, OBSHUD_TAB_COLUMNS, table );
		CHECK( inside( col, table ) );
		if( c > 0 )
			CHECK( !overlap( col, ObsHud_tabColumn( c - 1, OBSHUD_TAB_COLUMNS, table ) ) );
		for( int j = 0; j < OBSHUD_TAB_ROWS; j++ )
		{
			const ObsRect row = ObsHud_tabRow( col, j, OBSHUD_TAB_ROWS );
			CHECK( inside( row, table ) );
			CHECK_EQ( row.h(), OBSHUD_TAB_ROW_H );
			CHECK( inside( ObsHud_tabMute( row ), row ) );
		}
	}
	// four rows or fewer take twice a row's height for bigger pictures, never half the table
	CHECK_EQ( ObsHud_tabRow( ObsHud_tabColumn( 0, 2, table ), 0, 1 ).h(), 2 * OBSHUD_TAB_ROW_H );
	CHECK_EQ( ObsHud_tabRow( ObsHud_tabColumn( 0, 2, table ), 3, 4 ).h(), 2 * OBSHUD_TAB_ROW_H );
	CHECK( inside( ObsHud_tabRow( ObsHud_tabColumn( 0, 2, table ), 3, 4 ), table ) );
	CHECK_EQ( ObsHud_tabRow( ObsHud_tabColumn( 0, 2, table ), 0, 5 ).h(), OBSHUD_TAB_ROW_H );
}
