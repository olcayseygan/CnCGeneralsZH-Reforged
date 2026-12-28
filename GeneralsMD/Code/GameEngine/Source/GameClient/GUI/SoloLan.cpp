/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: SoloLan.cpp //////////////////////////////////////////////////////////////////////////////
//
// The offline game's LAN page (SoloShell.h): who is on this network, the games they opened, the chat, and the way to a
// machine beyond it by its address.  The room he hosts or joins is the online one's bar (RoomPanel.h) over the page,
// worked through LanRoom.h.
//
// TheLAN lives as long as the page and through a match begun from it; the page follows TheLAN->GetMyGame() on every
// pass, so a room opens and closes the same way whoever asked for it.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <vector>

#include "Common/GlobalData.h"
#include "Common/QuotedPrintable.h"
#include "Common/RandomMapGenerator.h"
#include "Common/UserPreferences.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MessageBox.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/NameBox.h"
#include "GameClient/OnlineChat.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/RoomPanel.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/SoloLan.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LanRoom.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/RoomPicks.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

enum { LEFT = 60, LEFT_END = 420, MIDDLE = 440, MIDDLE_END = 1410, TOP = 130, FOOT = 1028, PAD = 16, HEAD = 22, COUNT_AFTER = 10 };
enum { ROW_LEFT = LEFT + 8, ROW_RIGHT = LEFT_END - 8, PEOPLE_TOP = 238, PEOPLE_ROWS = 282, PEOPLE_PITCH = 48, PEOPLE_SHOWN = 12, PEOPLE_FOOT = 868 };
enum { ADDRESS_TOP = 880, FIELD_TOP = 922, FIELD_FOOT = 964, FIELD_END = 368 };
enum { GAMES_TOP = 176, GAME_PITCH = 100, GAMES_SHOWN = 5 };
enum { CHAT_TOP = 760, CHAT_FOOT = 972, LINE_TOP = 980 };

static const Color ROW_GROUND = GameMakeColor( 0, 0, 0, 120 );

static UnicodeString s_name;							///< his on the network
static const Image *s_face = NULL;				///< his last army's
static UnsignedInt s_picked = 0;					///< the picked game, by its host's address
static Int s_firstPerson = 0, s_firstGame = 0;
static GameWindow *s_address = NULL;
static std::vector<UnicodeString> s_addresses;		///< the machines he has joined before, "1.2.3.4(Name)"
static Bool s_addressesOpen = FALSE;
static Bool s_isUp = FALSE;
static Bool s_isInRoom = FALSE, s_isOver = FALSE;		///< the room is drawn; LANAPI has said it is over
static Bool s_hostsMission = FALSE;				///< the Missions page sent him to open a room
static Bool s_useFpsLimit = TRUE;					///< as it was before a LAN match switched it off
static LobbyChangeLog s_changes;

//-------------------------------------------------------------------------------------------------
// The network.
//-------------------------------------------------------------------------------------------------

/// seen by the others on the network, and asking what they play
static void enterLobby( void )
{
	UnsignedInt ip = TheGlobalData->m_defaultIP;
	IPEnumeration machine;
	EnumeratedIP *const first = machine.getAddresses();
	if (ip == 0 && first)
		ip = first->getIP();
	TheLAN->init();
	if (!TheLAN->SetLocalIP( ip ))
		LANSocketErrorDetected = TRUE;
	TheLAN->RequestSetName( s_name );
	TheLAN->RequestLocations();
}

/* LANAPI::OnGameStart makes the network before it sends a map to whoever has none, and the shell is hidden, or shown again
	 after a transfer that failed, in the middle of that: the room is still its own then. */
static Bool isMatchStartingOrOn( void )
{
	return TheNetwork != NULL;
}

static void openLan( void )
{
	if (isMatchStartingOrOn())
		return;
	if (TheLAN == NULL)
	{
		TheLAN = NEW LANAPI();
		s_useFpsLimit = TheGlobalData->m_useFpsLimit;
	}
	else		// back from a match
	{
		TheWritableGlobalData->m_useFpsLimit = s_useFpsLimit;
		TheLAN->reset();
	}
	// two copies on one machine share the preferences, and a host turns a second player of the same name away
	UnicodeString name;
	if (TheGlobalData->m_lanPlayerName.isEmpty())
		name = LANPreferences().getUserName();
	else
		name.translate( TheGlobalData->m_lanPlayerName );
	s_name = LanNameTyped( name );
	enterLobby();
	TheLAN->checkMOTD();
}

static void closeLan( void )
{
	if (isMatchStartingOrOn())		// it goes on without the page
		return;
	if (TheLAN->GetMyGame())
		TheLAN->RequestGameLeave();
	TheLAN->RequestLobbyLeave( TRUE );
	TheWritableGlobalData->m_useFpsLimit = s_useFpsLimit;
	delete TheLAN;
	TheLAN = NULL;
}

static LANGameInfo *gameOf( UnsignedInt host )
{
	for (LANGameInfo *game = TheLAN->LookupGameByListOffset( 0 ); game; game = game->getNext())
		if (game->getIP( 0 ) == host)
			return game;
	return NULL;
}

/// the one he picked, or the first once that is gone
static LANGameInfo *pickedGame( void )
{
	LANGameInfo *picked = gameOf( s_picked );
	return picked ? picked : TheLAN->LookupGameByListOffset( 0 );
}

/// an announcement carries no build: the host refuses another build's join, and says so
static LobbyGameState stateOf( LANGameInfo &game )
{
	return LobbyGameStateOf( FALSE, game.isGameInProgress(), FALSE, RoomSeatForJoiner( &game ) < 0 );
}

static const char *joinKeyOf( const LANGameInfo &game )
{
	return LobbyJoinKey( RoomSeatCount( &game ) - game.getNumNonObserverPlayers() );
}

//-------------------------------------------------------------------------------------------------
// The addresses he has joined.
//-------------------------------------------------------------------------------------------------

static AsciiString addressKey( size_t index )
{
	AsciiString key;
	key.format( "RemoteIP%d", (Int)index );
	return key;
}

static void readAddresses( void )
{
	enum { MOST = 8 };
	LANPreferences prefs;
	s_addresses.clear();
	for (Int i = 0; i < min( prefs.getNumRemoteIPs(), (Int)MOST ); ++i)
		if (!prefs.getRemoteIPEntry( i ).isEmpty())
			s_addresses.push_back( prefs.getRemoteIPEntry( i ) );
}

/// the address goes before the others, with the host's name it had there
static void rememberAddress( UnsignedInt ip )
{
	LANPreferences prefs;
	AsciiString plain;
	plain.translate( LanAddressWords( ip ) );
	std::vector<AsciiString> kept( 1, plain );
	for (Int i = 0; i < prefs.getNumRemoteIPs(); ++i)
	{
		const AsciiString entry = prefs[ addressKey( i ) ];
		UnicodeString typed;
		typed.translate( entry );
		UnsignedInt known;
		if (!LanAddressTyped( typed, known ))
			continue;
		if (known == ip)
			kept[ 0 ] = entry;
		else
			kept.push_back( entry );
	}
	for (size_t i = 0; i < kept.size(); ++i)
		prefs[ addressKey( i ) ] = kept[ i ];
	prefs.setInt( "NumRemoteIPs", (Int)kept.size() );
	prefs.write();
	readAddresses();
}

//-------------------------------------------------------------------------------------------------
// The room.
//-------------------------------------------------------------------------------------------------

static void changed( Bool isAnew )
{
	LanRoomSend( isAnew );
}

static void kick( Int )
{
	// the options go out without him, and his copy leaves the room by that
}

static void pressGo( void )
{
	if (TheLAN->AmIHost())
		LanRoomStart();
	else
		TheLAN->RequestAccept();
}

static RoomPanelActions roomActions( void )
{
	RoomPanelActions actions = {};		// nobody has an account, and the bar does not fold: LANAPI hears of no game while he sits in one
	actions.changed = changed;
	actions.ask = LanRoomAsk;
	actions.kick = kick;
	actions.go = pressGo;
	actions.leave = soloLanLeaveRoom;
	return actions;
}

static Int seatPing( LANGameInfo &game, Int seat )
{
	if (!game.getSlot( seat )->isHuman())
		return -1;
	const UnsignedInt ip = game.getIP( seat );
	return ip == TheLAN->GetLocalIP() ? 0 : TheLAN->getPeerPing( ip );
}

static UnicodeString missionOf( const LANGameInfo &game )
{
	return CoopMissionLabel( game.getCoopKind(), game.getCoopCampaign(), game.getCoopMission(), game.getCoopDifficulty(), game.getCoopGeneral() );
}

/// the mode whose painting stands for the game's: a mission has none
static Int paintedMode( const LANGameInfo &game )
{
	const Int mode = RoomModeOf( &game );
	return mode == HOST_MODE_COOP ? (Int)HOST_MODE_CLASSIC : mode;
}

static RoomPanelFacts roomFacts( LANGameInfo &game )
{
	const GameSlot &mine = *game.getConstSlot( game.getLocalSlotNum() );
	RoomPanelFacts facts;
	facts.game = &game;
	facts.name = game.getPlayerName( 0 );
	facts.mode = LobbyModeName( RoomModeOf( &game ) );
	facts.hostMode = paintedMode( game );
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		facts.seatPing[ seat ] = seatPing( game, seat );
	facts.hosting = TheLAN->AmIHost();
	facts.mayWatch = RoomMayBeWatched( &game );
	const Int fetched = facts.seatFetch[ game.getLocalSlotNum() ] = RoomMapPercent( &game );		// the others do not say
	facts.seatOpen = facts.hosting || ( !mine.isAccepted() && fetched < 0 && ( mine.hasMap() || RoomMapTravels( &game ) ) );
	facts.keyLive = facts.seatOpen && !TheLAN->isStarting();
	return facts;
}

/// the room's map from the site: a guest's own, and its next version for a host who has it
static void fetchMap( LANGameInfo &game )
{
	static Bool s_wasComing = FALSE;
	const Bool hasChanged = RoomFetchMap( &game ), isComing = RoomMapPercent( &game ) >= 0;
	if (hasChanged && TheLAN->AmIHost())
		LanRoomSend( TRUE );
	else if (hasChanged || ( s_wasComing && !isComing ))		// here, or it did not arrive and the host has to send it
		TheLAN->RequestHasMap();
	s_wasComing = isComing;
}

static void tickRoom( LANGameInfo &game )
{
	if (game.getLocalSlotNum() < 0)		// his host has just taken the seat away
		return;
	LanRoomFit();
	fetchMap( game );
	std::vector<UnicodeString> lines;
	s_changes.diffAndUpdate( &game, lines );
	for (size_t i = 0; i < lines.size(); ++i)
		LanRoomTell( lines[ i ] );
	roomPanelTick( roomFacts( game ) );
}

static void openRoom( LANGameInfo &game )
{
	static const RoomPanelActions ACTIONS = roomActions();
	s_isInRoom = TRUE;
	s_addressesOpen = FALSE;
	nameBoxClose();
	if (TheLAN->AmIHost())
		LanRoomHosted();
	else
		LanRoomJoined();
	std::vector<UnicodeString> asItWas;		// nothing of it is a change
	s_changes.reset();
	s_changes.diffAndUpdate( &game, asItWas );
	roomPanelOpen( soloParent(), &ACTIONS );
	tickRoom( game );
	onlineChatStand( ONLINE_CHAT_BY_ROOM );
	onlineChatShow( ONLINE_CHAT_LAN_ROOM );
}

static void closeRoom( void )
{
	s_isInRoom = s_isOver = FALSE;
	LobbyStartModalHide();
	roomPanelClose();
	onlineChatClose();
	onlineChatStand( ONLINE_CHAT_UNDER_LOG );
	TheLAN->reset();
	enterLobby();
}

//-------------------------------------------------------------------------------------------------
// The presses, and what others ask of the page.
//-------------------------------------------------------------------------------------------------

Bool soloLanListUp( void )
{
	return s_isUp && !s_isInRoom && TheLAN->GetMyGame() == NULL;
}

Bool soloLanInRoom( void )
{
	return s_isInRoom;
}

void soloLanHost( Int mode )
{
	if (!soloLanListUp())		// he left the page with the question still open
		return;
	TheHostGameMode = mode;
	TheLAN->RequestGameCreate( UnicodeString::TheEmptyString, FALSE );
}

void soloLanMission( Int )
{
	TheCoopPick = missionsPagePick();
	s_hostsMission = TRUE;
	soloGo( UIStyle::SOLO_TAB_LAN );
}

void soloLanSetName( const UnicodeString &typed )
{
	const UnicodeString name = LanNameTyped( typed );
	if (name.isEmpty())
		return;
	if (TheGlobalData->m_lanPlayerName.isEmpty())		// one from -lanname is this copy's, the file every copy's
	{
		LANPreferences prefs;
		prefs[ "UserName" ] = UnicodeStringToQuotedPrintable( name );
		prefs.write();
	}
	s_name = name;
	TheLAN->RequestSetName( name );
}

void soloLanLeaveRoom( void )
{
	TheLAN->RequestGameLeave();
	if (TheLAN->GetMyGame())		// a guest does not wait for his host's answer
		TheLAN->OnPlayerLeave( TheLAN->GetMyName() );
}

void soloLanLeft( void )
{
	s_isOver = TRUE;
}

static void saveName( const UnicodeString &name )
{
	soloLanSetName( name );
	nameBoxClose();
}

static void pressPencil( Int )
{
	NameBox box;
	box.page = soloParent();
	box.name = s_name;
	box.most = g_lanPlayerNameLength;
	box.save = saveName;
	nameBoxOpen( box );
}

static void joinPicked( void )
{
	LANGameInfo *game = soloLanListUp() ? pickedGame() : NULL;
	if (game && stateOf( *game ) == LOBBY_STATE_OPEN)
		TheLAN->RequestGameJoin( game );
}

/// a double click goes in
static void pressGame( Int host )
{
	s_picked = (UnsignedInt)host;
	roomPanelTurnListed( -MAX_SLOTS );
	if (homePressedTwice( host ))
		joinPicked();
}

static void pressJoin( Int host )
{
	s_picked = (UnsignedInt)host;
	joinPicked();
}

static void pressJoinPicked( Int )
{
	joinPicked();
}

static void pressHost( Int )
{
	AskGameMode( soloLanHost, FALSE );
}

static void pressConnect( Int )
{
	UnsignedInt ip;
	if (!LanAddressTyped( GadgetTextEntryGetText( s_address ), ip ))
	{
		MessageBoxOk( TheGameText->fetch( "LAN:JoinFailed" ), TheGameText->fetch( "GUI:DirectConnectNoAddress" ), NULL );
		return;
	}
	rememberAddress( ip );
	TheLAN->RequestGameJoinDirectConnect( ip );
}

/// a room for somebody beyond this network: nobody here is told of it, and its options go to each machine in it alone
static void pressHostDirect( Int )
{
	TheLAN->reset();		// a join still waiting for its answer would refuse it
	TheLAN->RequestSetName( s_name );
	TheHostGameMode = HOST_MODE_CLASSIC;
	TheLAN->RequestGameCreate( LanAddressWords( TheLAN->GetLocalIP() ), TRUE );
}

static void pressAddresses( Int )
{
	s_addressesOpen = !s_addressesOpen;
}

static void pressAddress( Int index )
{
	UnsignedInt ip;
	if (LanAddressTyped( s_addresses[ index ], ip ))
		GadgetTextEntrySetText( s_address, LanAddressWords( ip ) );
	s_addressesOpen = FALSE;
}

static Bool isWaiting( void )
{
	return s_isInRoom;		// the tabs wait until he has left it
}

static Bool escapePage( void )
{
	const Bool wasOpen = s_addressesOpen;
	s_addressesOpen = FALSE;
	if (wasOpen || !s_isInRoom)
		return wasOpen;
	if (roomPanelEscape())
		return TRUE;
	if (onlineChatOpen())
		onlineChatClose();
	else
		soloLanLeaveRoom();
	return TRUE;
}

static WindowMsgHandledType pageSystem( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	switch (msg)
	{
		case GEM_EDIT_DONE:
			pressConnect( 0 );
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard
		default:
			return MSG_IGNORED;
	}
}

//-------------------------------------------------------------------------------------------------
// The left column.
//-------------------------------------------------------------------------------------------------

static void drawMyCard( const OnlineBoard &board )
{
	enum { CARD_FOOT = 226, FACE_LEFT = 72, FACE_TOP = 142, FACE_SIDE = 72, WORDS = 162, NAME = 162, ADDRESS = 194, NAME_ROOM = 200, ADDRESS_ROOM = 244,
		PENCIL = 17, PENCIL_IN = 20 };
	const IRegion2D card = board.at( LEFT, TOP, LEFT_END, CARD_FOOT );
	homeBox( card );
	UIStyle::menuRow( card, UIStyle::ROW_LOCAL );
	const IRegion2D face = board.at( FACE_LEFT, FACE_TOP, FACE_LEFT + FACE_SIDE, FACE_TOP + FACE_SIDE );
	homePortrait( s_face, face );
	homeEdge( face, UIStyle::FRAME );
	const Real wide = board.name( WORDS, NAME, OnlineNickBytes( TheLAN->GetMyName() ), UIStyle::MENU_TEXT_BOX_TITLE, TRUE, HOME_LEFT, NAME_ROOM );
	const IRegion2D pencil = board.at( WORDS + wide + PENCIL_IN - PENCIL, NAME - PENCIL, WORDS + wide + PENCIL_IN + PENCIL, NAME + PENCIL );
	homeIcon( "Pencil", ( pencil.lo.x + pencil.hi.x ) / 2, ( pencil.lo.y + pencil.hi.y ) / 2, PENCIL, homeHovered( board.pane, pencil ) ? UIStyle::EDGE_LIT : UIStyle::MUTED );
	homeCell( board.pane, pencil, pressPencil );
	UnicodeString address;
	address.format( u"%s  %s", TheGameText->fetch( "GUI:LocalIPDesc" ).str(), LanAddressWords( TheLAN->GetLocalIP() ).str() );
	board.words( WORDS, ADDRESS, address, UIStyle::MENU_TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, ADDRESS_ROOM );
}

struct LanPerson
{
	UnsignedInt ip;
	UnicodeString name;
	UnicodeString host;			///< whose game he is in, empty in the lobby
};

static void addPerson( std::vector<LanPerson> &people, UnsignedInt ip, const UnicodeString &name, const UnicodeString &host )
{
	for (size_t i = 0; i < people.size(); ++i)
		if (people[ i ].ip == ip)
			return;
	const LanPerson person = { ip, name, host };
	people.push_back( person );
}

/// he first, the others of the lobby, then who sits in a game
static std::vector<LanPerson> readPeople( void )
{
	std::vector<LanPerson> people;
	addPerson( people, TheLAN->GetLocalIP(), TheLAN->GetMyName(), UnicodeString::TheEmptyString );
	for (LANPlayer *player = TheLAN->getLobbyPlayers(); player; player = player->getNext())
		addPerson( people, player->getIP(), player->getName(), UnicodeString::TheEmptyString );
	for (LANGameInfo *game = TheLAN->LookupGameByListOffset( 0 ); game; game = game->getNext())
		for (Int seat = 0; seat < MAX_SLOTS; ++seat)
			if (game->getSlot( seat )->isHuman())
				addPerson( people, game->getIP( seat ), game->getPlayerName( seat ), game->getPlayerName( 0 ) );
	return people;
}

/// the machine and its user behind the name
static void showMachine( UnsignedInt ip )
{
	LANPlayer *player = TheLAN->LookupPlayer( ip );
	if (player == NULL)
		return;
	UnicodeString tip;
	tip.format( TheGameText->fetch( "TOOLTIP:LANPlayer" ), player->getName().str(), player->getLogin().str(), player->getHost().str() );
	TheMouse->setCursorTooltip( tip );
}

static void drawPerson( const OnlineBoard &board, const LanPerson &person, Real top )
{
	enum { TALL = 44, LAMP = 88, LAMP_SIZE = 5, NAME = 106, NAME_ROOM = 140, PLACE = 400, PLACE_ROOM = 150, PLATFORM = 15 };
	const Bool isPlaying = !person.host.isEmpty();
	const IRegion2D row = board.at( ROW_LEFT, top, ROW_RIGHT, top + TALL );
	const Real middle = top + TALL / 2;
	homeFill( row, ROW_GROUND );
	const ICoord2D lamp = board.at( LAMP, middle, LAMP, middle ).lo;
	homeDisc( lamp.x, lamp.y, homePx( (Real)LAMP_SIZE ), isPlaying ? UIStyle::MUTED : UIStyle::ACTIVE );
	const Int left = board.at( NAME, middle, NAME, middle ).lo.x;
	const Int platform = UIStyle::drawPlatform( TheLAN->getPlatform( person.ip ), left, lamp.y, homePx( (Real)PLATFORM ), UIStyle::INK );
	homeName( OnlineNickBytes( person.name ), UIStyle::MENU_TEXT_BODY, TRUE, left + platform, lamp.y,
		person.ip == TheLAN->GetLocalIP() ? UIStyle::GOLD : UIStyle::INK, HOME_LEFT, homePx( (Real)NAME_ROOM ) - platform, UIStyle::MENU_TEXT_HINT );
	UnicodeString place = TheGameText->fetch( "GUI:Lobby" );
	if (isPlaying)
		place.format( TheGameText->fetch( "GUI:LanInGameOf" ), person.host.str() );
	board.words( PLACE, middle, place, UIStyle::MENU_TEXT_HINT, isPlaying ? UIStyle::MUTED : UIStyle::INK, FALSE, HOME_RIGHT, PLACE_ROOM );
	if (homeHovered( board.pane, row ))
		showMachine( person.ip );
}

static void turnPeopleTo( Int first )
{
	s_firstPerson = first;
}

static void drawPeople( const OnlineBoard &board )
{
	enum { TRACK = LEFT_END - 5, TRACK_END = LEFT_END - 1 };
	const std::vector<LanPerson> people = readPeople();
	const Int all = (Int)people.size();
	homeBox( board.at( LEFT, PEOPLE_TOP, LEFT_END, PEOPLE_FOOT ) );
	const Real head = board.head( LEFT + PAD, PEOPLE_TOP + HEAD, "GUI:LanOnNetwork" );
	board.words( LEFT + PAD + head + COUNT_AFTER, PEOPLE_TOP + HEAD, OnlineWords::number( all ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, TRUE );
	s_firstPerson = max( 0, min( s_firstPerson, all - PEOPLE_SHOWN ) );
	const Int end = min( all, s_firstPerson + PEOPLE_SHOWN );
	for (Int i = s_firstPerson; i < end; ++i)
		drawPerson( board, people[ i ], (Real)( PEOPLE_ROWS + ( i - s_firstPerson ) * PEOPLE_PITCH ) );
	if (all > PEOPLE_SHOWN)
		homeScrollBar( board.at( TRACK, PEOPLE_ROWS, TRACK_END, PEOPLE_ROWS + PEOPLE_SHOWN * PEOPLE_PITCH ), s_firstPerson, end, all, board.pane, turnPeopleTo );
}

static void drawByAddress( const OnlineBoard &board )
{
	enum { INNER_LEFT = LEFT + PAD, INNER_RIGHT = LEFT_END - PAD, KEY_TOP = 974, KEY_FOOT = 1016, CONNECT_END = 236, HOST_LEFT = 244 };
	homeBox( board.at( LEFT, ADDRESS_TOP, LEFT_END, FOOT ) );
	board.head( LEFT + PAD, ADDRESS_TOP + HEAD, "GUI:LanByAddress" );
	const IRegion2D open = board.at( FIELD_END, FIELD_TOP, INNER_RIGHT, FIELD_FOOT );
	const Bool hasSome = !s_addresses.empty();
	homeFill( open, ROW_GROUND );
	homeEdge( open, UIStyle::FRAME );
	homeMark( open, HOME_MARK_OPEN, hasSome && homeHovered( board.pane, open ) ? UIStyle::INK : UIStyle::MUTED );
	if (hasSome)
		homeCell( board.pane, open, pressAddresses );
	homeKey( board.pane, board.at( INNER_LEFT, KEY_TOP, CONNECT_END, KEY_FOOT ), TheGameText->fetch( "GUI:LanConnect" ), pressConnect, 0, TRUE, HOME_TAB_TEXT );
	homeKey( board.pane, board.at( HOST_LEFT, KEY_TOP, INNER_RIGHT, KEY_FOOT ), TheGameText->fetch( "GUI:LanHostByAddress" ), pressHostDirect, 0, TRUE, HOME_TAB_TEXT );
}

/// over the people, from the field up
static void drawAddresses( const OnlineBoard &board )
{
	enum { ROW = 40, AIR = 4, WORDS = 10, LIST_LEFT = LEFT + PAD, LIST_RIGHT = LEFT_END - PAD };
	homeCell( board.pane, homeWindowBox( board.pane ), pressAddresses );		// a click beside it closes it
	const Real foot = FIELD_TOP - AIR, top = foot - (Real)( s_addresses.size() * ROW );
	const IRegion2D box = board.at( LIST_LEFT, top, LIST_RIGHT, foot );
	homePanelGround( board.pane, box );
	homeEdge( box, UIStyle::EDGE );
	for (size_t i = 0; i < s_addresses.size(); ++i)
	{
		const Real rowTop = top + (Real)( i * ROW );
		const IRegion2D row = board.at( LIST_LEFT, rowTop, LIST_RIGHT, rowTop + ROW );
		if (homeHovered( board.pane, row ))
			UIStyle::menuRow( row, UIStyle::ROW_HOVER );
		board.words( LIST_LEFT + WORDS, rowTop + ROW / 2, s_addresses[ i ], UIStyle::MENU_TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, LIST_RIGHT - LIST_LEFT - 2 * WORDS );
		homeCell( board.pane, row, pressAddress, (Int)i );
	}
}

//-------------------------------------------------------------------------------------------------
// The games, and the picked one's bar.
//-------------------------------------------------------------------------------------------------

/// the mission's picture or the map's, NULL for one the mode's painting stands for
static const Image *pictureOf( const LANGameInfo &game )
{
	if (game.getCoopKind() <= 0)
		return isGeneratedMapPath( game.getMap() ) ? NULL : homeMapPicture( game.getMap() );
	Campaign *campaign = TheCampaignManager->findCampaign( game.getCoopCampaign() );
	UnicodeString title;
	const Image *art = NULL;
	if (campaign)
		missionFace( campaign, game.getCoopMission(), title, art );
	return art ? art : TheMappedImageCollection->findImageByName( "MissionLoad_China" );
}

/// what is played on: the mission, the map, or how a Direct Strike goes
static UnicodeString groundOf( const LANGameInfo &game )
{
	if (game.getCoopKind() > 0)
		return missionOf( game );
	if (RoomModeOf( &game ) == HOST_MODE_DIRECT_STRIKE && game.getDirectStrikeMixed())
		return TheGameText->fetch( "GUI:DirectStrikeMixed" );
	return LobbyMapName( game.getMap() );
}

static UnicodeString modeCapitals( const LANGameInfo &game )
{
	const Int mode = RoomModeOf( &game );
	return mode == HOST_MODE_COOP ? UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubMissions" ) ) : TheGameText->fetch( GameModeSolo( mode ).nameKey );
}

enum { HOST_AT = 1010, SEATS_AT = 1240 };

static void drawGame( const OnlineBoard &board, LANGameInfo &game, Real top, Bool isPicked )
{
	enum { TALL = 92, ART_LEFT = MIDDLE + 10, ART_RIGHT = MIDDLE + 150, ART_IN = 6, WORDS = MIDDLE + 170, WORDS_ROOM = HOST_AT - WORDS - 20, MODE_UP = 14, LINE_DOWN = 16,
		HOST_ROOM = 150, KEY_LEFT = MIDDLE_END - 118, KEY_RIGHT = MIDDLE_END - 14, KEY_HALF = 18, STRIPE = 4, PICKED = 70 };
	const IRegion2D row = board.at( MIDDLE, top, MIDDLE_END, top + TALL );
	const Real middle = top + TALL / 2;
	const Int host = (Int)game.getIP( 0 );
	const LobbyGameState state = stateOf( game );
	const Color ink = state == LOBBY_STATE_OPEN ? UIStyle::INK : UIStyle::MUTED;
	homeFill( row, ROW_GROUND );
	if (isPicked)
	{
		homeFill( row, UIStyle::withAlpha( UIStyle::EDGE, PICKED ) );
		homeEdge( row, UIStyle::ACTIVE );
		const IRegion2D stripe = board.at( MIDDLE, top, MIDDLE + STRIPE, top + TALL );
		UIStyle::litLine( stripe.lo.x, stripe.lo.y, stripe.hi.x - stripe.lo.x, stripe.hi.y - stripe.lo.y, UIStyle::ACTIVE );
	}
	else if (homeHovered( board.pane, row ))
		UIStyle::menuRow( row, UIStyle::ROW_HOVER );
	homeCell( board.pane, row, pressGame, host );

	const IRegion2D art = board.at( ART_LEFT, top + ART_IN, ART_RIGHT, top + TALL - ART_IN );
	homeFill( art, UIStyle::GRID );
	if (const Image *picture = pictureOf( game ))
		UIStyle::coverImage( picture, art.lo.x, art.lo.y, art.hi.x - art.lo.x, art.hi.y - art.lo.y );
	else
		DrawGameModePicture( paintedMode( game ), art );
	homeEdge( art, UIStyle::FRAME );

	board.words( WORDS, middle - MODE_UP, modeCapitals( game ), UIStyle::MENU_TEXT_KEY, ink, TRUE, HOME_LEFT, WORDS_ROOM );
	board.words( WORDS, middle + LINE_DOWN, groundOf( game ), UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, WORDS_ROOM );
	const ICoord2D name = board.at( HOST_AT, middle, HOST_AT, middle ).lo;
	homeName( OnlineNickBytes( game.getPlayerName( 0 ) ), UIStyle::MENU_TEXT_BODY, TRUE, name.x, name.y, ink, HOME_LEFT, homePx( (Real)HOST_ROOM ), UIStyle::MENU_TEXT_HINT );
	UnicodeString count;
	count.format( u"%d / %d", game.getNumNonObserverPlayers(), RoomSeatCount( &game ) );
	board.words( SEATS_AT, middle, count, UIStyle::MENU_TEXT_KEY, ink, TRUE, HOME_CENTRE );
	if (state == LOBBY_STATE_OPEN)
		homeKey( board.pane, board.at( KEY_LEFT, middle - KEY_HALF, KEY_RIGHT, middle + KEY_HALF ), TheGameText->fetch( joinKeyOf( game ) ), pressJoin, host );
	else
		board.words( ( KEY_LEFT + KEY_RIGHT ) / 2, middle, TheGameText->fetch( LobbyStateKey( state ) ), UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_CENTRE,
			KEY_RIGHT - KEY_LEFT );
}

static void turnGamesTo( Int first )
{
	s_firstGame = first;
}

static void drawGames( const OnlineBoard &board, const LANGameInfo *picked )
{
	enum { TITLE = 148, RULE = 167, NOBODY = 210, TRACK = MIDDLE_END + 5, TRACK_END = MIDDLE_END + 9 };
	std::vector<LANGameInfo *> games;
	for (LANGameInfo *game = TheLAN->LookupGameByListOffset( 0 ); game; game = game->getNext())
		games.push_back( game );
	const Int all = (Int)games.size();
	const Real head = board.head( MIDDLE, TITLE, "GUI:Games" );
	board.words( MIDDLE + head + COUNT_AFTER, TITLE, OnlineWords::number( all ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, TRUE );
	board.capitals( HOST_AT, TITLE, TheGameText->fetch( "GUI:RoomHost" ) );
	board.capitals( SEATS_AT, TITLE, TheGameText->fetch( "GUI:LobbySeats" ), UIStyle::MUTED, HOME_CENTRE );
	board.across( MIDDLE, RULE, MIDDLE_END );
	if (all == 0)
		board.words( MIDDLE, NOBODY, TheGameText->fetch( "GUI:LobbyEmptyLan" ), UIStyle::MENU_TEXT_BODY, UIStyle::MUTED, FALSE, HOME_LEFT, MIDDLE_END - MIDDLE );
	s_firstGame = max( 0, min( s_firstGame, all - GAMES_SHOWN ) );
	const Int end = min( all, s_firstGame + GAMES_SHOWN );
	for (Int i = s_firstGame; i < end; ++i)
		drawGame( board, *games[ i ], (Real)( GAMES_TOP + ( i - s_firstGame ) * GAME_PITCH ), games[ i ] == picked );
	if (all > GAMES_SHOWN)
		homeScrollBar( board.at( TRACK, GAMES_TOP, TRACK_END, GAMES_TOP + GAMES_SHOWN * GAME_PITCH ), s_firstGame, end, all, board.pane, turnGamesTo );
}

static void drawChat( const OnlineBoard &board )
{
	enum { LOG_TOP = 795, LOG_FOOT = 965 };
	homeBox( board.at( MIDDLE, CHAT_TOP, MIDDLE_END, CHAT_FOOT ) );
	board.head( MIDDLE + PAD, CHAT_TOP + HEAD, "GUI:RoomChat" );
	onlineChatLog( board.at( MIDDLE + PAD, LOG_TOP, MIDDLE_END - PAD, LOG_FOOT ) );
}

static RoomPanelFacts listedFacts( LANGameInfo &game )
{
	RoomPanelFacts facts;
	facts.game = &game;
	facts.isListed = TRUE;
	facts.name = groundOf( game );
	UnicodeString host;
	host.format( TheGameText->fetch( "GUI:LobbyHostOf" ), game.getPlayerName( 0 ).str() );
	facts.mode = homeJoined( LobbyModeName( RoomModeOf( &game ) ), host );
	facts.hostMode = paintedMode( game );
	return facts;
}

static void drawBar( GameWindow *pane, LANGameInfo *picked )
{
	enum { HOST_TOP = 896, HOST_FOOT = 932 };
	homeStandingBar( pane, picked ? pictureOf( *picked ) : NULL, picked ? paintedMode( *picked ) : (Int)HOST_MODE_CLASSIC );
	UnicodeString seatsTaken;
	if (picked)
	{
		roomPanelListed( pane, listedFacts( *picked ) );
		seatsTaken.format( TheGameText->fetch( "GUI:RoomSeatsTaken" ), picked->getNumNonObserverPlayers(), RoomSeatCount( picked ) );
	}
	const Bool mayJoin = picked && stateOf( *picked ) == LOBBY_STATE_OPEN;
	homeKey( pane, homeRect( PLAY_LEFT, HOST_TOP, PLAY_RIGHT, HOST_FOOT ), UIStyle::capitals( TheGameText->fetch( "GUI:Host" ) ), pressHost, 0, TRUE, HOME_TAB_TEXT );
	const char *join = mayJoin && RoomOpenSeat( picked ) < 0 ? joinKeyOf( *picked ) : "GUI:Join";
	homeMainKey( pane, homePlayBox(), UIStyle::capitals( TheGameText->fetch( join ) ), seatsTaken, pressJoinPicked, mayJoin, mayJoin, UIStyle::MENU_TEXT_BOX_TITLE );
}

static void drawPage( GameWindow *pane, WinInstanceData * )
{
	homePaneBegin( pane );
	homeStandOn( TRUE );
	homeHead( FALSE );
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = homeRect( 0, 0, MIDDLE_END, FOOT );
	LANGameInfo *const picked = pickedGame();
	drawMyCard( board );
	drawPeople( board );
	drawByAddress( board );
	drawGames( board, picked );
	drawChat( board );
	if (!s_isInRoom)		// the room's own bar stands there
		drawBar( pane, picked );
	if (s_addressesOpen)
		drawAddresses( board );
	homeStandOn( FALSE );
}

/// whatever lies under the pointer
static void turn( Int lines )
{
	const ICoord2D at = TheMouse->getMouseStatus()->pos;
	homeStandOn( TRUE );
	const Int bar = homeRect( HOME_BAR_LEFT, 0, HOME_BAR_LEFT, 0 ).lo.x;
	const ICoord2D middle = homeRect( MIDDLE, CHAT_TOP, MIDDLE, CHAT_TOP ).lo;
	homeStandOn( FALSE );
	if (at.x >= bar)
		roomPanelTurnListed( lines );
	else if (at.x < middle.x)
		s_firstPerson += lines;
	else if (at.y < middle.y)
		s_firstGame += lines;
	else
		onlineChatTurnLog( lines );
}

//-------------------------------------------------------------------------------------------------
// The page.
//-------------------------------------------------------------------------------------------------

static void makeAddressField( GameWindow *pane )
{
	enum { CHARACTERS = 15 };		// 255.255.255.255
	s_address = homeMakeEntry( pane, "LanLobbyMenu.wnd:Address", pane );
	homeStandOn( TRUE );
	const IRegion2D zero = homeRect( 0, 0, MIDDLE_END, FOOT );
	homeEntry( s_address, homeIn( zero, LEFT + PAD, FIELD_TOP, FIELD_END, FIELD_FOOT ), UnicodeString::TheEmptyString, CHARACTERS );
	homeStandOn( FALSE );
	readAddresses();
	if (!s_addresses.empty())
		pressAddress( 0 );
}

static void openChat( void )
{
	OnlinePlayPage chat;
	chat.parent = soloParent();
	chat.tab = UIStyle::SOLO_TAB_LAN;
	chat.menuBoard = TRUE;
	chat.emptyLine = joinPicked;
	chat.chatAt( MIDDLE, LINE_TOP, MIDDLE_END, FOOT );
	onlineChatAttach( chat );
	onlineChatStand( ONLINE_CHAT_UNDER_LOG );
}

void SoloLanInit( WindowLayout *layout, void * )
{
	s_isInRoom = s_isOver = s_addressesOpen = FALSE;
	s_firstPerson = s_firstGame = 0;
	s_face = homeArmyPicture( soloLastArmy() );
	openLan();

	SoloPage page = {};
	page.master = "LanLobbyMenu.wnd";
	page.parent = "LanLobbyMenuParent";
	page.tab = UIStyle::SOLO_TAB_LAN;
	page.draw = drawPage;
	page.wheel = turn;
	page.system = pageSystem;
	page.escape = escapePage;
	page.busy = isWaiting;
	makeAddressField( soloOpen( layout, page ) );
	openChat();
	SignalUIInteraction( SHELL_SCRIPT_HOOK_LAN_OPENED );
	s_isUp = TRUE;
	if (s_hostsMission)
		soloLanHost( HOST_MODE_COOP );
	s_hostsMission = FALSE;
}

void SoloLanUpdate( WindowLayout *layout, void * )
{
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
		SignalUIInteraction( SHELL_SCRIPT_HOOK_LAN_ENTERED_FROM_GAME );
	if (TheLAN)
		TheLAN->update();		// under the match too: others ask what is played here
	if (!s_isUp || !soloTick( layout ))
		return;
	if (LANSocketErrorDetected)
	{
		LanLobby_sayNoNetwork();
		if (s_isInRoom)
			closeRoom();
		soloGo( UIStyle::SOLO_TAB_HOME );
		return;
	}
	LANGameInfo *game = TheLAN->GetMyGame();
	if (s_isOver || ( s_isInRoom && game == NULL ))
		closeRoom();
	else if (game && !game->isGameInProgress())
	{
		if (s_isInRoom)
			tickRoom( *game );
		else
			openRoom( *game );
	}
	onlineChatTick();
}

void SoloLanShutdown( WindowLayout *layout, void * )
{
	SignalUIInteraction( SHELL_SCRIPT_HOOK_LAN_CLOSED );
	s_isUp = s_isInRoom = FALSE;
	roomPanelClose();
	onlineChatDetach();
	if (TheLAN)
		closeLan();
	LANSocketErrorDetected = FALSE;
	soloClose( layout );
	s_address = NULL;
}
