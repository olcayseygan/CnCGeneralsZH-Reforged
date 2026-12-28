// The game lists' columns and row states (docs/plans/MENU-REDESIGN.md, package 10; the design is
// experiments/proofs/2026-11-24/screens/game-lists/README-game-lists.md in the wrapper), which the LAN lobby
// draws every row at, and what the online pages count and join of the listed rooms.  LobbyUtils.cpp.
// Included into test_gameengine.cpp.

#include "GameNetwork/GameSpy/LobbyUtils.h"

TEST( game_lists_columns_are_the_designs )
{
	// README "Columns", 16:9: GAME 94 to 440, MODE 452 to 620, MAP 632 to 850, PLAYERS 862 to 1012, STATE 1160 to 1286
	static const Int want[ LOBBY_COL_COUNT ][ 2 ] = { { 94, 440 }, { 452, 620 }, { 632, 850 }, { 862, 1012 }, { 1160, 1286 } };
	for( Int column = 0; column < LOBBY_COL_COUNT; ++column )
	{
		Int left, right;
		LobbyGameColumnSpan( (LobbyGameColumn)column, left, right );
		CHECK_EQ( left, want[ column ][ 0 ] );
		CHECK_EQ( right, want[ column ][ 1 ] );
	}
}

TEST( game_lists_columns_never_overlap_and_stay_left_of_the_scroll_bar )
{
	// in order, each starting at least 8 past the one before, the last ending before the track at 1296
	Int lastRight = 0;
	for( Int column = 0; column < LOBBY_COL_COUNT; ++column )
	{
		Int left, right;
		LobbyGameColumnSpan( (LobbyGameColumn)column, left, right );
		CHECK( left < right );
		CHECK( left >= lastRight + 8 );
		lastRight = right;
	}
	CHECK( lastRight <= 1296 );
}

static LobbyRoom listedRoom( Int id, const char *kind, Int seated, Int ping )
{
	LobbyRoom room;
	room.id = id;
	room.kind = kind;
	room.seated = seated;
	room.ping = ping;
	room.waiting = room.ours = TRUE;
	room.locked = FALSE;
	room.freeSeats = 2;
	room.watchSeats = 0;
	return room;
}

TEST( listed_rooms_count_by_their_kind )
{
	std::vector<LobbyRoom> rooms;
	rooms.push_back( listedRoom( 1, "koth", 3, 90 ) );
	rooms.push_back( listedRoom( 2, "koth", 1, 40 ) );
	rooms.back().locked = TRUE;					// open to who has the password
	rooms.push_back( listedRoom( 3, "koth", 4, 10 ) );
	rooms.back().freeSeats = 0;
	rooms.push_back( listedRoom( 4, "koth", 6, 20 ) );
	rooms.back().waiting = FALSE;				// playing: its players count, its seats do not
	rooms.push_back( listedRoom( 5, "koth", 2, 5 ) );
	rooms.back().ours = FALSE;
	rooms.push_back( listedRoom( 6, "classic", 5, -1 ) );
	const LobbyKindCount hill = LobbyCountKind( rooms, "koth" );
	CHECK_EQ( hill.open, 2 );
	CHECK_EQ( hill.players, 16 );
	CHECK_EQ( hill.ping, 40 );
	CHECK_EQ( LobbyCountKind( rooms, "classic" ).ping, -1 );		// a host nobody heard of yet
	const LobbyKindCount none = LobbyCountKind( rooms, "aod" );
	CHECK( none.open == 0 && none.players == 0 && none.ping == -1 );
}

TEST( play_on_a_kind_joins_the_fullest_room_it_can )
{
	std::vector<LobbyRoom> rooms;
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 1 ), 0 );
	rooms.push_back( listedRoom( 1, "koth", 2, 90 ) );
	rooms.push_back( listedRoom( 2, "koth", 2, 40 ) );
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 1 ), 2 );		// as many players: the nearer host
	rooms.push_back( listedRoom( 3, "koth", 3, LOBBY_PING_SLOW_MS - 1 ) );
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 1 ), 3 );
	rooms.push_back( listedRoom( 4, "koth", 5, LOBBY_PING_SLOW_MS ) );
	rooms.push_back( listedRoom( 5, "koth", 5, 20 ) );
	rooms.back().locked = TRUE;
	rooms.push_back( listedRoom( 6, "koth", 5, 20 ) );
	rooms.back().freeSeats = 0;
	rooms.back().watchSeats = 26;		// Play is no way in to watch
	rooms.push_back( listedRoom( 7, "koth", 5, 20 ) );
	rooms.back().waiting = FALSE;
	rooms.push_back( listedRoom( 8, "koth", 5, 20 ) );
	rooms.back().ours = FALSE;
	rooms.push_back( listedRoom( 9, "classic", 5, 20 ) );
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 1 ), 3 );
	CHECK_EQ( LobbyRoomToJoin( rooms, "aod", 1 ), 0 );
	rooms[ 1 ].freeSeats = 3;
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 2 ), 3 );
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 3 ), 2 );		// a party of three passes the fuller room with two seats
	CHECK_EQ( LobbyRoomToJoin( rooms, "koth", 4 ), 0 );
}

TEST( game_lists_row_state_reads_join_then_playing_then_build_then_full )
{
	CHECK_EQ( (Int)LobbyGameStateOf( FALSE, FALSE, FALSE, FALSE ), (Int)LOBBY_STATE_OPEN );
	CHECK_EQ( (Int)LobbyGameStateOf( FALSE, FALSE, FALSE, TRUE ), (Int)LOBBY_STATE_FULL );
	CHECK_EQ( (Int)LobbyGameStateOf( FALSE, FALSE, TRUE, TRUE ), (Int)LOBBY_STATE_OTHER_BUILD );
	CHECK_EQ( (Int)LobbyGameStateOf( FALSE, TRUE, TRUE, TRUE ), (Int)LOBBY_STATE_PLAYING );
	CHECK_EQ( (Int)LobbyGameStateOf( TRUE, TRUE, TRUE, TRUE ), (Int)LOBBY_STATE_JOINING );
}
