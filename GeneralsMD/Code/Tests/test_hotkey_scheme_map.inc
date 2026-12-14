// MetaMap::applyScheme and the commands the schemes name (MetaEvent.cpp, CommandXlat.cpp).

static MetaMapRec *schemeBind( MetaRecProbe &map, GameMessage::Type meta, MappableKeyType key, MappableKeyModState mods,
	MappableKeyTransition transition = DOWN )
{
	MetaMapRec *rec = map.getMetaMapRec( meta );
	rec->m_key = key;
	rec->m_modState = mods;
	rec->m_transition = transition;
	rec->m_usableIn = COMMANDUSABLE_GAME;
	return rec;
}

static void schemeClassicKeys( MetaRecProbe &map )
{
	schemeBind( map, GameMessage::MSG_META_SELECT_ALL, MK_Q, NONE );
	schemeBind( map, GameMessage::MSG_META_SELECT_MATCHING_UNITS, MK_E, NONE );
	schemeBind( map, GameMessage::MSG_META_SELECT_ALL_AIRCRAFT, MK_W, NONE );
	schemeBind( map, GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS, MK_Q, CTRL );
	schemeBind( map, GameMessage::MSG_META_SIGNAL_ATTACK, MK_Z, ALT );
	schemeBind( map, GameMessage::MSG_META_VIEW_VIEW5, MK_F5, NONE );
	schemeBind( map, GameMessage::MSG_META_SCATTER, MK_X, NONE );
	schemeBind( map, GameMessage::MSG_META_BEGIN_FORCEATTACK, MK_NONE, CTRL );
	schemeBind( map, GameMessage::MSG_META_BEGIN_WAYPOINTS, MK_NONE, ALT );
	schemeBind( map, GameMessage::MSG_META_END_WAYPOINTS, MK_NONE, ALT, UP );
}

TEST(hotkey_scheme_grid_moves_and_frees_classic_chords)
{
	MetaRecProbe map;
	schemeClassicKeys( map );
	// a language file's command on L, Key Grid's follow; and one on L's release, which the press leaves
	MetaMapRec *onL = schemeBind( map, GameMessage::MSG_META_TOGGLE_LOWER_DETAILS, MK_L, NONE );
	MetaMapRec *onLUp = schemeBind( map, GameMessage::MSG_META_TOGGLE_CONTROL_BAR, MK_L, NONE, UP );
	map.applyScheme( HOTKEY_SCHEME_GRID );

	// moved off the places: select all to J, same type to U, all aircraft to Ctrl+U, scatter to Ctrl+J
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_SELECT_ALL )->m_key, (Int)MK_J );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_SELECT_MATCHING_UNITS )->m_key, (Int)MK_U );
	const MetaMapRec *aircraft = map.getMetaMapRec( GameMessage::MSG_META_SELECT_ALL_AIRCRAFT );
	CHECK_EQ( (Int)aircraft->m_key, (Int)MK_U );
	CHECK_EQ( (Int)aircraft->m_modState, (Int)CTRL );
	const MetaMapRec *scatter = map.getMetaMapRec( GameMessage::MSG_META_SCATTER );
	CHECK_EQ( (Int)scatter->m_key, (Int)MK_J );
	CHECK_EQ( (Int)scatter->m_modState, (Int)CTRL );
	CHECK_EQ( (Int)scatter->m_usableIn, (Int)COMMANDUSABLE_GAME );

	// the places on their letters bare, deploy on K
	const MetaMapRec *slot1 = map.getMetaMapRec( GameMessage::MSG_META_COMMAND_SLOT01 );
	CHECK_EQ( (Int)slot1->m_key, (Int)MK_Q );
	CHECK_EQ( (Int)slot1->m_modState, (Int)NONE );
	CHECK_EQ( (Int)slot1->m_usableIn, (Int)COMMANDUSABLE_GAME );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_DEPLOY )->m_key, (Int)MK_K );

	// freed: whatever else sat on a table chord
	CHECK_EQ( (Int)onL->m_key, (Int)MK_NONE );
	CHECK_EQ( (Int)onL->m_usableIn, (Int)COMMANDUSABLE_NONE );

	// kept: another transition, another chord, and the bare modifier holds
	CHECK_EQ( (Int)onLUp->m_key, (Int)MK_L );
	CHECK_EQ( (Int)onLUp->m_usableIn, (Int)COMMANDUSABLE_GAME );
	const MetaMapRec *tab = map.getMetaMapRec( GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS );
	CHECK_EQ( (Int)tab->m_key, (Int)MK_Q );
	CHECK_EQ( (Int)tab->m_modState, (Int)CTRL );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_SIGNAL_ATTACK )->m_modState, (Int)ALT );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_VIEW_VIEW5 )->m_usableIn, (Int)COMMANDUSABLE_GAME );
	const MetaMapRec *force = map.getMetaMapRec( GameMessage::MSG_META_BEGIN_FORCEATTACK );
	CHECK_EQ( (Int)force->m_modState, (Int)CTRL );
	CHECK_EQ( (Int)force->m_usableIn, (Int)COMMANDUSABLE_GAME );

	// a second pass changes nothing (reloadKeys over records already moved)
	map.applyScheme( HOTKEY_SCHEME_GRID );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_SELECT_ALL )->m_key, (Int)MK_J );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_COMMAND_SLOT01 )->m_usableIn, (Int)COMMANDUSABLE_GAME );
}

TEST(hotkey_scheme_classic_leaves_the_records_alone)
{
	MetaRecProbe map;
	schemeClassicKeys( map );
	map.applyScheme( HOTKEY_SCHEME_CLASSIC );
	const MetaMapRec *all = map.getMetaMapRec( GameMessage::MSG_META_SELECT_ALL );
	CHECK_EQ( (Int)all->m_key, (Int)MK_Q );
	CHECK_EQ( (Int)all->m_usableIn, (Int)COMMANDUSABLE_GAME );
	const MetaMapRec *tab = map.getMetaMapRec( GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS );
	CHECK_EQ( (Int)tab->m_key, (Int)MK_Q );
	CHECK_EQ( (Int)tab->m_modState, (Int)CTRL );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_SIGNAL_ATTACK )->m_modState, (Int)ALT );
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_VIEW_VIEW5 )->m_usableIn, (Int)COMMANDUSABLE_GAME );
	// nothing new appears: the deploy command stays off the keyboard
	CHECK_EQ( (Int)map.getMetaMapRec( GameMessage::MSG_META_DEPLOY )->m_usableIn, (Int)COMMANDUSABLE_NONE );
}

struct SchemeNameProbe : public MetaMap
{
	using MetaMap::findGameMessageMetaType;
};

// a Hotkeys file that names the Red Alert style sidebar's sell and repair cursors still parses
TEST(hotkey_scheme_commands_keep_their_names)
{
	SchemeNameProbe names;
	CHECK_EQ( (Int)names.findGameMessageMetaType( "SELL_MODE" ), (Int)GameMessage::MSG_META_SELL_MODE );
	CHECK_EQ( (Int)names.findGameMessageMetaType( "REPAIR_MODE" ), (Int)GameMessage::MSG_META_REPAIR_MODE );
	CHECK_EQ( (Int)names.findGameMessageMetaType( "BEGIN_WAYPOINTS_KEY" ), (Int)GameMessage::MSG_META_BEGIN_WAYPOINTS_KEY );
	CHECK_EQ( (Int)names.findGameMessageMetaType( "END_WAYPOINTS_KEY" ), (Int)GameMessage::MSG_META_END_WAYPOINTS_KEY );
	CHECK_EQ( (Int)names.findGameMessageMetaType( "DEPLOY" ), (Int)GameMessage::MSG_META_DEPLOY );
}
