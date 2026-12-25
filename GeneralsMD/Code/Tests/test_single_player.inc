// The single player's screens (docs/plans/MENU-REDESIGN.md, package 12): Generals' Challenge, the
// replay list, Load Game and their two boxes, against the rects of
// experiments/proofs/2026-11-24/screens/single-player/rects.txt in the wrapper, at 1920x1080.
// Included into test_gameengine.cpp.

#include "Common/MissionRecord.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/ModMissions.h"
#include "GameClient/SinglePlayerLayout.h"

static void singlePlayerCheckRect( const IRegion2D &r, Int left, Int top, Int right, Int bottom )
{
	CHECK_EQ( r.lo.x, left );
	CHECK_EQ( r.lo.y, top );
	CHECK_EQ( r.hi.x, right );
	CHECK_EQ( r.hi.y, bottom );
}

TEST( single_player_challenge_cards_stand_in_three_sides )
{
	using namespace SinglePlayerLayout;
	singlePlayerCheckRect( card( 0, 0 ), 66, 160, 250, 400 );
	// three sides of three, 10 apart inside a side and 36 between sides, all inside the content
	CHECK_EQ( card( 0, 1 ).lo.x - card( 0, 0 ).hi.x, CARD_GAP );
	CHECK_EQ( card( 1, 0 ).lo.x - card( 0, 2 ).hi.x, SIDE_GAP );
	CHECK( card( 2, 2 ).hi.x <= RIGHT );
	CHECK_EQ( sideHead( 1 ).lo.x, card( 1, 0 ).lo.x );
	CHECK_EQ( sideHead( 1 ).hi.x, card( 1, 2 ).hi.x );
	// every persona but Leang has a card, none twice
	Int seen = 0;
	for( Int side = 0; side < SIDES; side++ )
		for( Int slot = 0; slot < CARDS_PER_SIDE; slot++ )
			seen |= 1 << sidePersona( side, slot );
	CHECK_EQ( seen, 0x1ff );
}

TEST( single_player_places_map_is_the_designs_band )
{
	using namespace SinglePlayerLayout;
	singlePlayerCheckRect( PLACES, 644, 428, 1860, 768 );
	CHECK_EQ( placesHeightFor( PLACES.hi.x - PLACES.lo.x ), PLACES.hi.y - PLACES.lo.y );
	singlePlayerCheckRect( unknownBox( 1 ), 660, 686, 920, 752 );
	singlePlayerCheckRect( PLACES_LEGEND, 1460, 716, 1844, 752 );
	// every station the strings name falls inside the map; Thrax and Juhziz have none
	Real lon, lat;
	CHECK( !station( 1, lon, lat ) );
	CHECK( !station( 8, lon, lat ) );
	CHECK( !station( 10, lon, lat ) );
	for( Int persona = 0; persona < CHALLENGE_PERSONAS; persona++ )
	{
		if( !station( persona, lon, lat ) )
			continue;
		Real x, y;
		placesPoint( lon, lat, x, y );
		CHECK( x > PLACES.lo.x && x < PLACES.hi.x );
		CHECK( y > PLACES.lo.y && y < PLACES.hi.y );
	}
}

TEST( single_player_rings_spread_apart_inside_the_map )
{
	using namespace SinglePlayerLayout;
	// Fai (Beijing) and Kwai (Jinan) sit 18 px apart at this scale
	std::vector< Real > x, y;
	Real lon, lat, px, py;
	station( 7, lon, lat );
	placesPoint( lon, lat, px, py );
	x.push_back( px );
	y.push_back( py );
	station( 4, lon, lat );
	placesPoint( lon, lat, px, py );
	x.push_back( px );
	y.push_back( py );
	CHECK( sqrt( ( x[ 1 ] - x[ 0 ] ) * ( x[ 1 ] - x[ 0 ] ) + ( y[ 1 ] - y[ 0 ] ) * ( y[ 1 ] - y[ 0 ] ) ) < RING_GAP );
	spreadRings( x, y, PLACES );
	const Real apart = (Real)sqrt( ( x[ 1 ] - x[ 0 ] ) * ( x[ 1 ] - x[ 0 ] ) + ( y[ 1 ] - y[ 0 ] ) * ( y[ 1 ] - y[ 0 ] ) );
	CHECK( apart >= RING_GAP - 0.01f );
	// a ring pushed against the edge stays 16 in
	std::vector< Real > ex( 1, (Real)PLACES.lo.x ), ey( 1, (Real)PLACES.hi.y );
	spreadRings( ex, ey, PLACES );
	CHECK_NEAR( ex[ 0 ], (Real)( PLACES.lo.x + 16 ), 0.01f );
	CHECK_NEAR( ey[ 0 ], (Real)( PLACES.hi.y - 16 ), 0.01f );
}

TEST( single_player_ladder_tiles_share_the_maps_width )
{
	using namespace SinglePlayerLayout;
	singlePlayerCheckRect( ladderTile( 7, 0 ), 644, 784, 809, 948 );
	CHECK_EQ( ladderTile( 7, 6 ).hi.x, PLACES.hi.x );
	CHECK_EQ( ladderTile( 8, 7 ).hi.x, PLACES.hi.x );
	CHECK_EQ( ladderTile( 8, 0 ).hi.x - ladderTile( 8, 0 ).lo.x, 143 );
	// seven battles keep full names, eight go to surnames
	CHECK( ladderTileWidth( 7 ) >= LADDER_SURNAMES_UNDER );
	CHECK( ladderTileWidth( 8 ) < LADDER_SURNAMES_UNDER );
	singlePlayerCheckRect( DOSSIER_PORTRAIT, 60, 516, 348, 948 );
	CHECK( DOSSIER_PORTRAIT.hi.y < FOOT_RULE && LADDER_BOTTOM < FOOT_RULE );
}

TEST( single_player_lists_hold_whole_rows_and_their_columns )
{
	using namespace SinglePlayerLayout;
	singlePlayerCheckRect( REPLAY_HEADS, 60, 128, 1236, 162 );
	CHECK_EQ( REPLAY_LIST.hi.y - REPLAY_LIST.lo.y, REPLAY_ROWS * REPLAY_ROW_HEIGHT );
	CHECK( REPLAY_LIST.hi.y <= REPLAY_LEGEND.lo.y );
	CHECK_EQ( SAVE_LIST.hi.y - SAVE_LIST.lo.y, SAVE_ROWS * SAVE_ROW_HEIGHT );
	CHECK( SAVE_LIST.hi.y <= SAVE_LEGEND_TOP );
	// the columns stand in order, never over one another, inside the rows
	for( Int c = 1; c < REPLAY_COLUMNS; c++ )
		CHECK( replayColumn( c ).left > replayColumn( c - 1 ).right );
	CHECK_EQ( replayColumn( REPLAY_NAME ).left, 76 );
	CHECK( replayColumn( REPLAY_VERSION ).right <= REPLAY_ROW_RIGHT );
	for( Int c = 1; c < SAVE_COLUMNS; c++ )
	{
		CHECK( saveColumn( c ).left > saveColumn( c - 1 ).right );
		CHECK( saveColumn( c, SAVE_BOX_LIST.lo.x, SAVE_BOX_LIST.hi.x ).left > saveColumn( c - 1, SAVE_BOX_LIST.lo.x, SAVE_BOX_LIST.hi.x ).right );
	}
	CHECK( saveColumn( SAVE_SAVED ).right <= SAVE_ROW_RIGHT );
	CHECK( saveColumn( SAVE_NAME, SAVE_BOX_LIST.lo.x, SAVE_BOX_LIST.hi.x ).left > SAVE_BOX_LIST.lo.x );
	CHECK( saveColumn( SAVE_SAVED, SAVE_BOX_LIST.lo.x, SAVE_BOX_LIST.hi.x ).right < SAVE_BOX_LIST.hi.x );
	CHECK( replayBoxColumn( RBOX_LENGTH ).right < REPLAY_BOX_LIST.hi.x );
	// the details: preview under the name, facts under the preview, players under the facts
	CHECK( REPLAY_DETAILS_NAME.hi.y < REPLAY_PREVIEW.lo.y );
	CHECK( REPLAY_PREVIEW.hi.y < REPLAY_FACTS_TOP );
	CHECK( replayFact( 5 ).hi.y < REPLAY_PLAYERS_TOP );
	CHECK( replayFact( 2 ).hi.x <= RIGHT );
	// 32 seats in two columns still end over the foot rule, rows never under the body's 18
	CHECK_EQ( replayPlayerColumns( 32 ), 2 );
	CHECK( REPLAY_PLAYERS_TOP + 34 + 16 * replayPlayerRow( 32 ) <= FOOT_RULE - 10 );
	CHECK( replayPlayerRow( 32 ) >= 18 );
	CHECK_EQ( replayPlayerRow( 8 ), REPLAY_PLAYER_ROW );
	CHECK_EQ( replayPlayerColumns( 8 ), 1 );
	CHECK( missionTile( 7, 6 ).hi.x <= RIGHT );
	CHECK( MISSION_TILES_TOP + MISSION_TILE_HEIGHT < SAVE_PREVIEW.lo.y );
}

TEST( single_player_boxes_stand_where_the_design_draws_them )
{
	using namespace SinglePlayerLayout;
	singlePlayerCheckRect( REPLAY_BOX, 440, 252, 1480, 828 );
	singlePlayerCheckRect( REPLAY_BOX_ENTRY, 572, 358, 1448, 406 );
	CHECK( REPLAY_BOX_LIST.hi.y < REPLAY_BOX.hi.y - 84 );
	// the text box and the list on the 8 px grid, the box keys 16 apart
	CHECK_EQ( ( REPLAY_BOX_LIST.lo.y - REPLAY_BOX_ENTRY.hi.y ) % 8, 0 );
	CHECK_EQ( boxKey( REPLAY_BOX, 0, 170 ).lo.x - boxKey( REPLAY_BOX, 1, 170 ).hi.x, 16 );
	singlePlayerCheckRect( SAVE_BOX, 440, 124, 1480, 680 );
	// over a match the box ends 44 over the command bar's highest plate
	CHECK( SAVE_BOX.hi.y <= 832 - 44 );
	CHECK( SAVE_BOX_LIST.hi.y < SAVE_BOX.hi.y - 84 );
	singlePlayerCheckRect( boxKey( SAVE_BOX, 0, SAVE_BOX_KEY_WIDTH ), 1258, 612, 1448, 660 );
	singlePlayerCheckRect( boxKey( SAVE_BOX, 2, SAVE_BOX_KEY_WIDTH ), 846, 612, 1036, 660 );
	// the screens' keys on the foot row: BACK, then 12 apart, the primary at the right edge
	CHECK_EQ( REPLAY_COPY.lo.x - REPLAY_BACK.hi.x, KEY_GAP );
	CHECK_EQ( REPLAY_DELETE.lo.x - REPLAY_COPY.hi.x, KEY_GAP );
	CHECK_EQ( SAVE_DELETE.lo.x - SAVE_BACK.hi.x, KEY_GAP );
	CHECK_EQ( REPLAY_WATCH.hi.x, RIGHT );
	CHECK_EQ( SAVE_LOAD.hi.x, RIGHT );
	CHECK_EQ( CHALLENGE_PLAY.hi.x, RIGHT );
}

TEST( single_player_readouts_write_lengths_and_teams )
{
	using namespace SinglePlayerLayout;
	char text[ 32 ];
	clockText( 845, text, sizeof( text ) );
	CHECK_STR( text, "14:05" );
	clockText( 4360, text, sizeof( text ) );
	CHECK_STR( text, "1:12:40" );
	clockText( -5, text, sizeof( text ) );
	CHECK_STR( text, "00:00" );
	std::vector< Int > teams;
	for( Int each = 0; each < 8; each++ )
		teams.push_back( each < 4 ? 0 : 1 );
	teamsText( teams, text, sizeof( text ) );
	CHECK_STR( text, "4 v 4" );
	teams.assign( 3, -1 );
	teamsText( teams, text, sizeof( text ) );
	CHECK_STR( text, "1 v 1 v 1" );
	CHECK_EQ( saveExtrasBudgetMs( 10 ), 200 );
	CHECK_EQ( saveExtrasBudgetMs( 100 ), 400 );
	// a square map in the wide preview: as tall as the box, centred
	singlePlayerCheckRect( fitShape( REPLAY_PREVIEW, 1.0f, 1.0f ), 1412, 192, 1716, 496 );
	singlePlayerCheckRect( fitShape( REPLAY_PREVIEW, 0.0f, 0.0f ), 1268, 192, 1860, 496 );
}

TEST( single_player_missions_won_are_kept_in_any_order )
{
	AsciiString best = MissionRecord::bestAfter( AsciiString::TheEmptyString, 2, DIFFICULTY_HARD );
	CHECK_STR( best.str(), "--2" );
	CHECK( !MissionRecord::isWon( best, 0 ) && MissionRecord::isWon( best, 2 ) && !MissionRecord::isWon( best, 3 ) );
	best = MissionRecord::bestAfter( best, 0, DIFFICULTY_NORMAL );
	CHECK_STR( best.str(), "1-2" );
	CHECK_STR( MissionRecord::bestAfter( best, 2, DIFFICULTY_EASY ).str(), "1-2" );		// the hardest win stays
	CHECK_STR( MissionRecord::bestAfter( best, 0, DIFFICULTY_HARD ).str(), "2-2" );
	CHECK_EQ( MissionRecord::countWon( best ), 2 );
	CHECK_EQ( MissionRecord::firstToWin( best, 5 ), 1 );
	CHECK_EQ( MissionRecord::firstToWin( "012", 3 ), 3 );
	CHECK_EQ( MissionRecord::firstToWin( "012", 5 ), 3 );
	CHECK_EQ( MissionRecord::countWon( "x9-" ), 0 );		// a file somebody wrote in
}

TEST( single_player_missions_say_their_place_title_and_goal )
{
	UnicodeString place, title;
	missionOpening( UnicodeString( u"Berbera, Somalia \n 'Operation Helping Hand'" ), place, title );
	CHECK_EQ( place.compare( u"Berbera, Somalia" ), 0 );
	CHECK_EQ( title.compare( u"Operation Helping Hand" ), 0 );
	missionOpening( UnicodeString( u"Al Habad, Syrien   'Operation: Eagle's Strike'" ), place, title );		// no line break
	CHECK_EQ( place.compare( u"Al Habad, Syrien" ), 0 );
	CHECK_EQ( title.compare( u"Operation: Eagle's Strike" ), 0 );
	missionOpening( UnicodeString( u"Amisbad, en Iran \n 'Operation : or noir'." ), place, title );
	CHECK_EQ( title.compare( u"Operation : or noir" ), 0 );
	missionOpening( UnicodeString( u"Last Call" ), place, title );
	CHECK( place.isEmpty() );
	CHECK_EQ( title.compare( u"Last Call" ), 0 );
	missionOpening( UnicodeString::TheEmptyString, place, title );
	CHECK( place.isEmpty() && title.isEmpty() );
	CHECK_EQ( missionGoal( UnicodeString( u"Objectives:\n- Hold the pass\n - Take the dam" ) ).compare( u"Hold the pass. Take the dam" ), 0 );
	CHECK_EQ( missionGoal( UnicodeString( u"- Hold the pass.\n- Take the dam." ) ).compare( u"Hold the pass. Take the dam" ), 0 );
	CHECK_EQ( missionGoal( UnicodeString( u"- Remove the threat" ) ).compare( u"Remove the threat" ), 0 );
}

/// one mod, ShockWave, whose archive holds these files; the game's own data back when it goes
class SinglePlayerModData
{
public:
	SinglePlayerModData( std::initializer_list< const char * > maps )
	{
		bootOnce();
		m_savedData = TheWritableGlobalData;
		m_savedArchives = TheArchiveFileSystem;
		TheWritableGlobalData = NEW GlobalData;
		TheWritableGlobalData->m_mods.assign( 1, AsciiString( "Mods\\X" ) );
		TheWritableGlobalData->m_modNames.assign( 1, AsciiString( "ShockWave Chaos" ) );
		TheWritableGlobalData->m_modFactions = TRUE;
		ModTestArchiveFile *files = new ModTestArchiveFile;
		for( const char *map : maps )
			files->add( "maps\\", map );
		m_archives.keepModsApart( 1 );
		m_archives.addModArchive( 0, files, AsciiString( "Mods\\X\\!x.big" ) );
		TheArchiveFileSystem = &m_archives;
	}
	~SinglePlayerModData()
	{
		TheArchiveFileSystem = m_savedArchives;
		delete TheWritableGlobalData;
		TheWritableGlobalData = m_savedData;
	}

private:
	GlobalData *m_savedData;
	ArchiveFileSystem *m_savedArchives;
	ModTestArchiveFileSystem m_archives;
};

static void singlePlayerAddMission( Campaign *campaign, const char *name, const char *map, const char *next )
{
	Mission *mission = campaign->newMission( name );
	mission->m_mapName = map;
	mission->m_nextMission = next;
}

TEST( single_player_a_mods_campaign_keeps_the_missions_it_brings )
{
	SinglePlayerModData data( { "one.map", "three.map" } );
	CampaignManager manager;
	Campaign *campaign = manager.newCampaign( "M1~USA" );
	campaign->m_firstMission = "Mission1";
	singlePlayerAddMission( campaign, "Mission3", "Maps\\M1~Three.map", "Mission2" );		// the mod leads it round in a circle
	singlePlayerAddMission( campaign, "Mission1", "Maps\\M1~One.map", "Mission2" );
	singlePlayerAddMission( campaign, "Mission2", "Maps\\M1~Two.map", "Mission3" );
	campaign->keepPlayableMissions();

	Mission *first = campaign->getNextMission( NULL );
	CHECK( first != NULL && first->m_name == "mission1" );
	Mission *second = campaign->getNextMission( first );
	CHECK( second != NULL && second->m_name == "mission3" );
	CHECK( campaign->getNextMission( second ) == NULL );
	CHECK( campaign->m_missions.front() == first && *std::next( campaign->m_missions.begin() ) == second );

	Campaign *empty = manager.newCampaign( "M1~GLA" );
	empty->m_firstMission = "Mission1";
	singlePlayerAddMission( empty, "Mission1", "Maps\\M1~Lost.map", "" );
	empty->keepPlayableMissions();
	CHECK( empty->getNextMission( NULL ) == NULL );
}

TEST( single_player_a_mods_map_without_words_of_its_own_reads_retails )
{
	SinglePlayerModData data( { "map.str" } );
	CHECK_STR( mapStringFile( "Maps\\M1~MD_USA01.map" ).str(), "Maps\\M1~map.str" );
	CHECK_STR( mapStringFile( "Maps\\MD_USA01\\M1~MD_USA01.map" ).str(), "Maps\\MD_USA01\\map.str" );
	CHECK_STR( mapStringFile( "Maps\\MD_USA01\\MD_USA01.map" ).str(), "Maps\\MD_USA01\\map.str" );
}

// a guest who read the folder alone looked for retail's map of that name and could never be ready
TEST( single_player_a_rooms_map_field_says_which_mods_map_it_is )
{
	SinglePlayerModData data( {} );
	const char *const paths[] = {
		"maps\\md_usa01\\m1~md_usa01.map",
		"maps\\gc_stealth\\m1~gc_stealth3.map",		// The End of Days keeps several maps in a folder
		"maps\\md_usa01\\md_usa01.map",
	};
	CHECK_STR( GameInfoMapField( paths[0] ).str(), "maps/md_usa01/m1~md_usa01" );
	for( const char *path : paths )
	{
		CHECK_STR( GameInfoMapPathFromField( GameInfoMapField( path ) ).str(), path );
		CHECK_STR( GameInfoMapPathFromField( GameInfoLobbyMapField( path ) ).str(), path );
	}
}

TEST( single_player_a_mods_campaign_knows_its_mod_side_and_track )
{
	SinglePlayerModData data( {} );
	CampaignManager manager;
	Campaign *modded = manager.newCampaign( "M1~GEN_USA" ), *retail = manager.newCampaign( "GEN_USA" );
	CHECK_EQ( modded->getMod(), 0 );
	CHECK_EQ( retail->getMod(), -1 );
	CHECK_STR( modded->getSide().str(), "usa" );
	CHECK_STR( retail->getSide().str(), "usa" );
	CHECK_STR( CampaignManager::trackOf( modded->m_name ).str(), "shockwavechaos_gen_usa" );
	CHECK_STR( CampaignManager::trackOf( "CHALLENGE_3" ).str(), "challenge_3" );
	CHECK( manager.findTrack( "shockwavechaos_gen_usa" ) == modded );
	CHECK( manager.findTrack( "gen_usa" ) == retail );
	CHECK( manager.findTrack( "contra_usa" ) == NULL );		// a mod that is not on
	// the server's field ends at 32 characters
	CHECK_EQ( CampaignManager::trackOf( "M1~A_CAMPAIGN_OF_A_LONG_NAME" ).getLength(), 32 );
}

static void singlePlayerAppend( std::string &bytes, const void *value, size_t size )
{
	bytes.append( (const char *)value, size );
}

/// a map with one name in its table and one action a label, as WorldBuilder writes them
static std::string singlePlayerCaptionMap( std::initializer_list< const char * > labels )
{
	static const char CAPTION[] = "SHOW_MILITARY_CAPTION";
	const Int names = 1, id = 77, parameters = 1, parameterType = 0, number = 0;
	const UnsignedInt key = id << 8 | Dict::DICT_ASCIISTRING;
	std::string map = "CkMp";
	singlePlayerAppend( map, &names, sizeof( names ) );
	map += (char)( sizeof( CAPTION ) - 1 );
	map += CAPTION;
	singlePlayerAppend( map, &id, sizeof( id ) );
	for( const char *label : labels )
	{
		const Real real = 0.0f;
		const UnsignedShort length = (UnsignedShort)strlen( label );
		singlePlayerAppend( map, &key, sizeof( key ) );
		singlePlayerAppend( map, &parameters, sizeof( parameters ) );
		singlePlayerAppend( map, &parameterType, sizeof( parameterType ) );
		singlePlayerAppend( map, &number, sizeof( number ) );
		singlePlayerAppend( map, &real, sizeof( real ) );
		singlePlayerAppend( map, &length, sizeof( length ) );
		map += label;
	}
	return map;
}

TEST( single_player_a_save_needs_the_mods_it_was_made_under_in_their_places )
{
	SaveGameInfo save;
	CHECK( !save.needsOtherMods( "shockwave@1.2" ) );		// a stock save names no mod's thing
	save.modSet = "shockwave@1.2,reborn@7";
	CHECK( !save.needsOtherMods( "shockwave@1.2,reborn@7" ) );
	CHECK( !save.needsOtherMods( "shockwave@1.2,reborn@7,continue@1" ) );
	CHECK( save.needsOtherMods( "" ) );
	CHECK( save.needsOtherMods( "reborn@7,shockwave@1.2" ) );
	CHECK( save.needsOtherMods( "shockwave@1.2,reborn@71" ) );
	CHECK( !save.isLoadable() );
	save.saveFileType = SAVE_FILE_TYPE_MISSION;
	CHECK( !save.isLoadable() );
}

TEST( single_player_a_maps_captions_are_read_out_of_its_scripts )
{
	const std::string map = singlePlayerCaptionMap( { "MAP:Opening", "MAP:Goal", "MAP:Opening" } );
	const std::vector< AsciiString > labels = mapCaptionLabels( map.data(), (Int)map.size() );
	CHECK( labels.size() == 2 && labels[ 0 ] == "MAP:Opening" && labels[ 1 ] == "MAP:Goal" );
	// a file cut anywhere gives what was whole, and reads nothing past its end
	for( size_t size = 0; size < map.size(); ++size )
	{
		const std::vector< char > cut( map.begin(), map.begin() + size );
		CHECK( mapCaptionLabels( cut.data(), (Int)size ).size() <= 2 );
	}
	CHECK( mapCaptionLabels( "a file of another kind", 22 ).empty() );
}

static MapCaption singlePlayerCaption( const char *label, const WideChar *text )
{
	MapCaption caption;
	caption.label = label;
	caption.text = text;
	return caption;
}

TEST( single_player_a_mods_mission_says_its_title_and_its_first_goal )
{
	const MissionWords named = missionWordsOf( {
		singlePlayerCaption( "MAP:M3Obj2", u"- Take the dam" ),
		singlePlayerCaption( "MAP:M3Obj1Complete", u"Objective complete" ),
		singlePlayerCaption( "MAP:M3Start", u"Cairo, Egypt \n 'The Dragon's Destiny'" ),
		singlePlayerCaption( "MAP:M3Obj1", u"- Hold the pass" ) } );
	CHECK_EQ( named.title.compare( u"The Dragon's Destiny" ), 0 );
	CHECK_EQ( named.place.compare( u"Cairo, Egypt" ), 0 );
	CHECK_EQ( named.goal.compare( u"Hold the pass" ), 0 );
	CHECK( named.retail == NULL );

	const MissionWords untitled = missionWordsOf( { singlePlayerCaption( "MAP:Talk", u"Operation to free the hostages" ),
		singlePlayerCaption( "MAP:Next", u"Task 1 - destroy the port" ) } );
	CHECK( untitled.title.isEmpty() );
	CHECK_EQ( untitled.goal.compare( u"Task 1 - destroy the port" ), 0 );

	// the retail mission a mod plays again on a map of its own is known by the caption it opens on
	const MissionWords again = missionWordsOf( { singlePlayerCaption( "MAP:CHI01XOpen", u"Berlin \n Last Call" ) } );
	CHECK( again.retail != NULL && !strcmp( again.retail->map, "MD_CHI01" ) );
	CHECK_EQ( again.title.compare( u"Last Call" ), 0 );

	CHECK( missionWordsOf( {} ).title.isEmpty() );
}
