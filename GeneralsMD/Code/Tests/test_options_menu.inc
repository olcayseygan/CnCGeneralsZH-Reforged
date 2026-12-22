// The options screen (docs/plans/MENU-REDESIGN.md, package 8): the two merged lists read off and
// written back to the rows Options.ini keeps, the cost mark, and a page laid down its column with
// its fold open, closed and scrolled, at the design's numbers
// (experiments/proofs/2026-11-24/screens/settings/README-settings.md in the wrapper).  Included into
// test_gameengine.cpp, after test_room_layout.inc.  The rects themselves are held by
// Tools/optionsmenu_layout.py's selfcheck.

TEST( options_menu_texture_filtering_list_is_the_two_rows )
{
	CHECK_EQ( textureFilteringEntry( 0, 8 ), 0 );
	CHECK_EQ( textureFilteringEntry( 1, 8 ), 1 );
	CHECK_EQ( textureFilteringEntry( 2, 4 ), 2 );
	CHECK_EQ( textureFilteringEntry( 2, 8 ), 3 );
	CHECK_EQ( textureFilteringEntry( 2, 16 ), 4 );
	// the card's own choice reads as 16x
	CHECK_EQ( textureFilteringEntry( 2, 0 ), 4 );

	Int filter = -1, anisotropy = 6;
	textureFilteringRows( 1, &filter, &anisotropy );
	CHECK_EQ( filter, 1 );
	CHECK_EQ( anisotropy, 6 );	// a look at Trilinear keeps the picked level
	textureFilteringRows( 3, &filter, &anisotropy );
	CHECK_EQ( filter, TEXTURE_FILTER_ANISOTROPIC );
	CHECK_EQ( anisotropy, 8 );
	textureFilteringRows( 99, &filter, &anisotropy );
	CHECK_EQ( anisotropy, 16 );
	// every entry survives the round trip
	for( Int entry = 0; entry < TEXTURE_FILTERING_ENTRY_COUNT; ++entry )
	{
		textureFilteringRows( entry, &filter, &anisotropy );
		CHECK_EQ( textureFilteringEntry( filter, anisotropy ), entry );
	}
}

TEST( options_menu_reflections_list_is_the_two_rows )
{
	CHECK_EQ( waterReflectionsEntry( 0, 2 ), 0 );
	CHECK_EQ( waterReflectionsEntry( 1, 0 ), 1 );
	CHECK_EQ( waterReflectionsEntry( 1, 2 ), 3 );
	Int enabled = -1, mode = 2;
	waterReflectionsRows( 0, &enabled, &mode );
	CHECK_EQ( enabled, 0 );
	CHECK_EQ( mode, 2 );	// Off leaves the mode
	waterReflectionsRows( 2, &enabled, &mode );
	CHECK_EQ( enabled, 1 );
	CHECK_EQ( mode, 1 );
}

static OptionsFlowMetrics optionsTestMetrics( void )
{
	OptionsFlowMetrics m;
	m.top = 132;
	m.bottom = 954;
	m.groupGap = 4;
	m.faderMin = 330;
	return m;
}

static void optionsTestItem( OptionsFlowItem &item, Int kind, Bool shown )
{
	item.kind = kind;
	item.height = 34;
	item.shown = shown;
	item.beside = FALSE;
	item.top = -2;
	item.drawnHeight = 0;
}

TEST( options_menu_page_stands_down_its_column )
{
	// two groups: a head and two rows, a head and one row
	OptionsFlowItem items[ 5 ];
	optionsTestItem( items[ 0 ], OPTIONS_FLOW_HEAD, FALSE );
	optionsTestItem( items[ 1 ], OPTIONS_FLOW_ROW, TRUE );
	optionsTestItem( items[ 2 ], OPTIONS_FLOW_ROW, TRUE );
	optionsTestItem( items[ 3 ], OPTIONS_FLOW_HEAD, FALSE );
	optionsTestItem( items[ 4 ], OPTIONS_FLOW_ROW, TRUE );
	OptionsFlowResult all = optionsFlow( items, 5, optionsTestMetrics(), 0 );
	CHECK_EQ( items[ 0 ].top, 132 );
	CHECK_EQ( items[ 1 ].top, 166 );
	CHECK_EQ( items[ 2 ].top, 200 );
	CHECK_EQ( items[ 3 ].top, 238 );		// the group gap
	CHECK_EQ( items[ 4 ].top, 272 );
	CHECK_EQ( all.end, 306 );
	CHECK_EQ( all.maxScroll, 0 );

	// rows this machine lacks: the second group's only row goes and its head with it
	items[ 2 ].shown = FALSE;
	items[ 4 ].shown = FALSE;
	OptionsFlowResult fewer = optionsFlow( items, 5, optionsTestMetrics(), 0 );
	CHECK_EQ( items[ 1 ].top, 166 );
	CHECK_EQ( items[ 2 ].top, -1 );
	CHECK_EQ( items[ 3 ].top, -1 );
	CHECK_EQ( fewer.end, 200 );
}

TEST( options_menu_long_page_scrolls_to_the_body_foot )
{
	// Controls: 21 rows and 4 heads, 862 high, run past the body's 822
	OptionsFlowItem items[ 26 ];
	Int n = 0;
	for( Int group = 0; group < 4; ++group )
	{
		optionsTestItem( items[ n++ ], OPTIONS_FLOW_HEAD, FALSE );
		const Int rows = group == 0 ? 11 : group == 1 ? 4 : group == 2 ? 5 : 1;
		for( Int r = 0; r < rows; ++r )
			optionsTestItem( items[ n++ ], OPTIONS_FLOW_ROW, TRUE );
	}
	OptionsFlowResult top = optionsFlow( items, n, optionsTestMetrics(), 0 );
	CHECK_EQ( top.maxScroll, 862 - 822 );
	CHECK_EQ( top.end, 954 );
	for( Int i = 0; i < n; ++i )
		CHECK( items[ i ].top == -1 || items[ i ].top + items[ i ].drawnHeight <= 954 );
	CHECK_EQ( items[ 0 ].top, 132 );
	CHECK_EQ( items[ n - 1 ].top, -1 );

	// scrolled to its foot, the first head is gone and the last row stands on the body's foot
	optionsFlow( items, n, optionsTestMetrics(), 100000 );
	CHECK_EQ( items[ 0 ].top, -1 );
	CHECK_EQ( items[ n - 1 ].top, 954 - 34 );
}

TEST( options_menu_faders_take_what_the_rows_leave )
{
	// Audio: Volume's five faders, Output's three rows, Mix's two rows
	OptionsFlowItem items[ 13 ];
	Int n = 0;
	optionsTestItem( items[ n++ ], OPTIONS_FLOW_HEAD, FALSE );
	for( Int f = 0; f < 5; ++f )
		optionsTestItem( items[ n++ ], OPTIONS_FLOW_FADER, TRUE );
	optionsTestItem( items[ n++ ], OPTIONS_FLOW_HEAD, FALSE );
	for( Int r = 0; r < 3; ++r )
		optionsTestItem( items[ n++ ], OPTIONS_FLOW_ROW, TRUE );
	optionsTestItem( items[ n++ ], OPTIONS_FLOW_HEAD, FALSE );
	for( Int r = 0; r < 2; ++r )
		optionsTestItem( items[ n++ ], OPTIONS_FLOW_ROW, TRUE );
	OptionsFlowResult page = optionsFlow( items, n, optionsTestMetrics(), 0 );
	// the last row lands on the foot: 822 less 3 heads, 5 rows and 2 gaps
	CHECK_EQ( items[ 1 ].drawnHeight, 822 - 8 * 34 - 2 * 4 );
	CHECK_EQ( items[ 1 ].top, items[ 5 ].top );
	CHECK_EQ( page.end, 954 );
	CHECK_EQ( page.maxScroll, 0 );
}

TEST( options_menu_phone_head_goes_with_its_first_row )
{
	// the phone's System at 1080: Screen and Brightness, Frame rate and two rows, Network and its four,
	// in a body of 152 to 838 (the cue's band under it), heads 64, rows 131, gaps 19
	OptionsFlowMetrics m;
	m.top = 152;
	m.bottom = 838;
	m.groupGap = 19;
	m.faderMin = 330;
	OptionsFlowItem items[ 11 ];
	Int n = 0;
	const Int groupRows[] = { 1, 2, 4 };
	for( Int group = 0; group < 3; ++group )
	{
		optionsTestItem( items[ n ], OPTIONS_FLOW_HEAD, FALSE );
		items[ n++ ].height = 64;
		for( Int r = 0; r < groupRows[ group ]; ++r )
		{
			optionsTestItem( items[ n ], OPTIONS_FLOW_ROW, TRUE );
			items[ n++ ].height = 131;
		}
	}
	// the desktop's rule as it always was: Network's head stands on the foot alone, LAN IP past it
	optionsFlow( items, n, m, 0 );
	CHECK_EQ( items[ 5 ].top, 711 );
	CHECK_EQ( items[ 6 ].top, -1 );
	// the phone's: the head goes with it, the groups above stay where they were
	m.headWithRow = TRUE;
	OptionsFlowResult page = optionsFlow( items, n, m, 0 );
	CHECK_EQ( items[ 5 ].top, -1 );
	CHECK_EQ( items[ 6 ].top, -1 );
	CHECK_EQ( items[ 2 ].top, 366 );
	CHECK_EQ( items[ 4 ].top, 561 );
	CHECK_EQ( page.end, 838 );
	// scrolled a row down, Network and LAN IP stand together
	optionsFlow( items, n, m, 131 );
	CHECK( items[ 5 ].top >= 0 );
	CHECK_EQ( items[ 6 ].top, items[ 5 ].top + 64 );
}

TEST( options_menu_phone_spreads_a_long_page_to_its_cue )
{
	// the phone's System as above: Network and LAN IP do not fit, which left 146 px void over the cue
	OptionsFlowMetrics m;
	m.top = 152;
	m.bottom = 838;
	m.groupGap = 19;
	m.faderMin = 330;
	m.headWithRow = TRUE;
	OptionsFlowItem items[ 11 ];
	Int n = 0;
	const Int groupRows[] = { 1, 2, 4 };
	for( Int group = 0; group < 3; ++group )
	{
		optionsTestItem( items[ n ], OPTIONS_FLOW_HEAD, FALSE );
		items[ n++ ].height = 64;
		for( Int r = 0; r < groupRows[ group ]; ++r )
		{
			optionsTestItem( items[ n ], OPTIONS_FLOW_ROW, TRUE );
			items[ n++ ].height = 131;
		}
	}
	m.spreadDrawn = TRUE;
	optionsFlow( items, n, m, 0 );
	// 165 spare (686 less 521 drawn) shared by the two gaps under rows; a head keeps to its first row
	CHECK_EQ( items[ 0 ].top, 152 );
	CHECK_EQ( items[ 1 ].top, 216 );
	CHECK_EQ( items[ 2 ].top, 429 );
	CHECK_EQ( items[ 3 ].top, items[ 2 ].top + 64 );
	CHECK_EQ( items[ 4 ].top + items[ 4 ].drawnHeight, 838 );
	CHECK_EQ( items[ 5 ].top, -1 );
	CHECK_EQ( items[ 6 ].top, -1 );
	// a page that fits is never spread
	OptionsFlowItem two[ 2 ];
	optionsTestItem( two[ 0 ], OPTIONS_FLOW_HEAD, FALSE );
	optionsTestItem( two[ 1 ], OPTIONS_FLOW_ROW, TRUE );
	optionsFlow( two, 2, m, 0 );
	CHECK_EQ( two[ 1 ].top, 152 + 34 );
}

TEST( options_menu_phone_stretches_across_a_wide_screen )
{
	// a 1920 wide screen with 36 dp insets is the board itself
	const Int edges[] = { 0, 84, 112, 400, 412, 424, 768, 1160, 1184, 1339, 1808, 1836, 1919 };
	for( Int i = 0; i < (Int)( sizeof( edges ) / sizeof( edges[ 0 ] ) ); ++i )
		CHECK_EQ( optionsTouchX( edges[ i ], 1.0f, 1920, 84, 84 ), edges[ i ] );
	// 2400x1080, the same insets: the rail keeps to the left, the pane's right to the right inset's air,
	// the rows and the pane between take the 480 more
	CHECK_EQ( optionsTouchX( 84, 1.0f, 2400, 84, 84 ), 84 );
	CHECK_EQ( optionsTouchX( 112, 1.0f, 2400, 84, 84 ), 112 );
	CHECK_EQ( optionsTouchX( 412, 1.0f, 2400, 84, 84 ), 412 );
	CHECK_EQ( optionsTouchX( 1808, 1.0f, 2400, 84, 84 ), 2288 );
	CHECK_EQ( optionsTouchX( 1836, 1.0f, 2400, 84, 84 ), 2316 );
	CHECK_EQ( optionsTouchX( 1160, 1.0f, 2400, 84, 84 ), 1417 );	// 412 + 748 * 1876 / 1396
	// never backwards, and a 3120x1440 phone with 113 px insets fills its safe area
	Int last = optionsTouchX( 0, 1.0f, 2400, 84, 84 );
	for( Int x = 1; x <= 1919; ++x )
	{
		const Int at = optionsTouchX( x, 1.0f, 2400, 84, 84 );
		CHECK( at >= last );
		last = at;
	}
	CHECK_EQ( optionsTouchX( 84, 1440.0f / 1080.0f, 3120, 113, 113 ), 113 );
	CHECK_EQ( optionsTouchX( 1836, 1440.0f / 1080.0f, 3120, 113, 113 ), 3120 - 113 );
}

TEST( options_menu_phone_quality_words_spread_under_their_notches )
{
	// 1920x1080: the slider 872..1307, LOW MEDIUM HIGH ULTRA centred on notches 928, 1057, 1154, 1251;
	// MEDIUM and HIGH, HIGH and ULTRA overlap there, so they part only as far as 8 px of air needs
	Int lefts[] = { 892, 994, 1115, 1198 };
	Int rights[] = { 965, 1121, 1194, 1305 };
	CHECK( optionsSpreadSpans( lefts, rights, 4, 872, 1307, 8 ) );
	CHECK_EQ( lefts[ 0 ], 892 );
	CHECK_EQ( rights[ 0 ], 965 );
	CHECK_EQ( lefts[ 1 ], 978 );
	CHECK_EQ( rights[ 1 ], 1105 );
	CHECK_EQ( lefts[ 2 ], 1113 );
	CHECK_EQ( rights[ 2 ], 1192 );
	CHECK_EQ( lefts[ 3 ], 1200 );
	CHECK_EQ( rights[ 3 ], 1307 );
	for( Int i = 1; i < 4; ++i )
		CHECK( lefts[ i ] >= rights[ i - 1 ] + 8 );
	// words already clear stay on their notches
	Int clearL[] = { 900, 1000, 1100 };
	Int clearR[] = { 950, 1050, 1150 };
	CHECK( optionsSpreadSpans( clearL, clearR, 3, 872, 1307, 8 ) );
	CHECK_EQ( clearL[ 0 ], 900 );
	CHECK_EQ( clearL[ 1 ], 1000 );
	CHECK_EQ( clearL[ 2 ], 1100 );
	// a word past either end comes inside
	Int edgeL[] = { 860, 1280 };
	Int edgeR[] = { 900, 1320 };
	CHECK( optionsSpreadSpans( edgeL, edgeR, 2, 872, 1307, 8 ) );
	CHECK_EQ( edgeL[ 0 ], 872 );
	CHECK_EQ( edgeR[ 1 ], 1307 );
	// too wide to stand side by side: FALSE and nothing moved
	Int wideL[] = { 892, 994, 1115, 1198 };
	Int wideR[] = { 965, 1121, 1194, 1305 };
	CHECK( !optionsSpreadSpans( wideL, wideR, 4, 872, 1250, 8 ) );
	CHECK_EQ( wideL[ 1 ], 994 );
	CHECK_EQ( wideR[ 3 ], 1305 );
}

TEST( options_menu_phone_fader_names_keep_off_the_lit_bar )
{
	// 1920x1080 Audio: MASTER MUSIC SFX VOICE AMBIENT centred on faders from 428, MASTER 1 px off the lit
	// bar at its fader's left.  Spread from 12 px inside that fader to the column's right less its track:
	// MASTER moves right only as far as the 12 px needs, the rest stay centred, 12 px between each
	Int lefts[] = { 429, 585, 748, 872, 991 };
	Int rights[] = { 561, 685, 810, 968, 1134 };
	CHECK( optionsSpreadSpans( lefts, rights, 5, 428 + 12, 1144, 12 ) );
	CHECK_EQ( lefts[ 0 ], 440 );
	CHECK_EQ( rights[ 0 ], 572 );
	CHECK_EQ( lefts[ 1 ], 585 );
	CHECK_EQ( lefts[ 2 ], 748 );
	CHECK_EQ( lefts[ 4 ], 991 );
	for( Int i = 1; i < 5; ++i )
		CHECK( lefts[ i ] >= rights[ i - 1 ] + 12 );
}
