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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////
// FILE: WOLLobbyMenu.cpp
// Author: Chris Huybregts, November 2001
// Description: the Custom games page: the kinds of game on the left, today's game and the
//              open rooms on the right.  Tools/online_layout.py has where they stand, and
//              LobbyUtils.cpp the rooms the server listed.
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include <algorithm>
#include <list>
#include <map>
#include <set>
#include <vector>

#include "Common/CommandLine.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameDataMatch.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/LadderDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/RankPointValue.h"
#include "Lib/WideCharFns.h"

// Which half of the room's pair differs from ours: a build the player updates, or data files he can put back
static const char *joinRefusalLabel( const GameSpyStagingRoom *room )
{
	if (!room)
		return "GUI:JoinFailedCRCMismatch";
	switch (compareGameData(room->getExeCRC(), room->getIniCRC(), TheGlobalData->m_exeCRC, TheGlobalData->m_iniCRC))
	{
	case GAMEDATA_EXE_DIFFERS:	return "GUI:JoinFailedDifferentBuild";
	case GAMEDATA_INI_DIFFERS:	return "GUI:JoinFailedDifferentData";
	default:					return "GUI:JoinFailedCRCMismatch";
	}
}

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static Bool isShuttingDown = false;
static Bool buttonPushed = false;
static const char *nextScreen = NULL;
static Bool raiseMessageBoxes = false;
Bool DontShowMainMenu = FALSE;

static NameKeyType buttonHostID = NAMEKEY_INVALID;
static GameWindow *parent = NULL;
static GameWindow *buttonHost = NULL;
static GameWindow *s_paneKinds = NULL;		///< the kinds of game, on the left
static GameWindow *s_paneCard = NULL;			///< today's game, or the picked room over it
static GameWindow *s_paneRooms = NULL;		///< the open rooms

static Int groupRoomToJoin = 0;
static Int	initialGadgetDelay = 2;
static Bool justEntered = FALSE;

static std::list<PeerResponse> s_queuedUTMs;		///< a room's words that came before the answer to its join

static UnicodeString s_agentRefusal;		///< the server's words to the last room asked for, for WOLLobbyMenuRefusal

static Bool s_tryingToHostOrJoin = FALSE;
void SetLobbyAttemptHostJoin(Bool start)
{
	s_tryingToHostOrJoin = start;
	if (!start)
		LobbySetJoiningGame( 0 );		// the join came back, or the password box was cancelled
}

static Bool hostingOrJoining( void )
{
	return buttonPushed || s_tryingToHostOrJoin;
}

/// a key that starts or joins a game answers
static Bool keysLive( void )
{
	return !hostingOrJoining() && !onlinePlayWaiting();
}

/** Into the server's chat room.  The server takes a player out of a staging room as he joins it, so while he sits in
	* one the page stays out of it. */
static void joinChatRoom( void )
{
	if (TheGameSpyInfo->getCurrentStagingRoom())
		return;
	if (groupRoomToJoin)
		TheGameSpyInfo->joinGroupRoom( groupRoomToJoin );
	else
		TheGameSpyInfo->joinBestGroupRoom();
	groupRoomToJoin = 0;
}

//-------------------------------------------------------------------------------------------------
// Hosting and joining.
//-------------------------------------------------------------------------------------------------

/* The host popup for the mode CREATE ROOM's question answered (AskGameMode): a Classic room, or a Direct Strike or
	 Apocalypse one, which stands on that mode's generated map from the start (TheHostGameMode). */
static void hostRoom( Int mode )
{
	if (!TheGameSpyInfo || s_tryingToHostOrJoin)
		return;	// the lobby went, or a join started, while the question was up
	TheHostGameMode = mode;
	SetLobbyAttemptHostJoin( TRUE );
	s_queuedUTMs.clear();
	groupRoomToJoin = TheGameSpyInfo->getCurrentGroupRoom();
	GameSpyOpenOverlay(GSOVERLAY_GAMEOPTIONS);
}

/// which of the modes the room is for; the answer opens the host popup (hostRoom)
static void askRoomMode( Int )
{
	AskGameMode( hostRoom, FALSE, FALSE, TRUE );
}

static Int s_hostOnEntry = -1;		///< WOLLobbyMenuHostOnEntry's mode, until the lobby stands in its room

void WOLLobbyMenuHostOnEntry( Int mode )
{
	s_hostOnEntry = mode;
}

static void hostOnEntry( void )
{
	if (s_hostOnEntry < 0 || !TheGameSpyInfo->getCurrentGroupRoom())
		return;
	const Int mode = s_hostOnEntry;
	s_hostOnEntry = -1;
	hostRoom( mode );
}

/// asks the server for the room, or the player for its password first
static void requestJoin( GameSpyStagingRoom *room )
{
	s_queuedUTMs.clear();
	groupRoomToJoin = TheGameSpyInfo->getCurrentGroupRoom();
	TheGameSpyInfo->markAsStagingRoomJoiner( room->getID() );
	TheGameSpyGame->setGameName( room->getGameName() );
	TheGameSpyGame->setLadderIP( room->getLadderIP() );
	TheGameSpyGame->setLadderPort( room->getLadderPort() );
	SetLobbyAttemptHostJoin( TRUE );
	LobbySetJoiningGame( room->getID() );
	if (room->getHasPassword())
	{
		GameSpyOpenOverlay( GSOVERLAY_GAMEPASSWORD );
		return;
	}
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_JOINSTAGINGROOM;
	req.text = room->getGameName().str();
	req.stagingRoom.id = room->getID();
	req.password = "";
	TheGameSpyPeerMessageQueue->addRequest( req );
}

/// why this player cannot join a listed game that has not started, empty when he can
static UnicodeString listedRefusal( GameSpyStagingRoom *roomToJoin )
{
	// another set of mods says which, where the CRCs below could only say "other build"
	const UnicodeString modsRefusal = LobbyRoomModsRefusal( roomToJoin );
	if (!modsRefusal.isEmpty())
	{
		DEBUG_LOG(("ONLINE JOIN refused, mods: room '%s', ours '%s'\n", roomToJoin->getModSet().str(), CommandLine_modSet().str()));
		return modsRefusal;
	}
	if (roomToJoin->getExeCRC() != TheGlobalData->m_exeCRC || roomToJoin->getIniCRC() != TheGlobalData->m_iniCRC)
	{
		// bad crc.  don't go.
		DEBUG_LOG(("WOLLobbyMenuSystem - CRC mismatch with the game I'm trying to join. My CRC's - EXE:0x%08X INI:0x%08X  Their CRC's - EXE:0x%08x INI:0x%08x\n", TheGlobalData->m_exeCRC, TheGlobalData->m_iniCRC, roomToJoin->getExeCRC(), roomToJoin->getIniCRC()));
#if defined(_DEBUG) || defined(_INTERNAL)
		if (TheGlobalData->m_netMinPlayers)
			return TheGameText->fetch("GUI:JoinFailedCRCMismatch");
#else
		return TheGameText->fetch(joinRefusalLabel(roomToJoin));
#endif
	}
	Bool unknownLadder = (roomToJoin->getLadderPort() && TheLadderList->findLadder(roomToJoin->getLadderIP(), roomToJoin->getLadderPort()) == NULL);
	if (unknownLadder)
		return TheGameText->fetch("GUI:JoinFailedUnknownLadder");
	if (LobbyGameFull(roomToJoin))		// the row's own Full, by the listing's numbers
		return TheGameText->fetch("GUI:JoinFailedRoomFull");
	return UnicodeString::TheEmptyString;
}

/// Join on a listed game: refused with the reason in a box, asked for its password, or joined
static void joinListedGame( GameSpyStagingRoom *roomToJoin )
{
	if (roomToJoin->isGameInProgress())
		return;	// it started while the row was pressed
	const UnicodeString refusal = listedRefusal( roomToJoin );
	if (!refusal.isEmpty())
	{
		GSMessageBoxOk( TheGameText->fetch( "GUI:JoinFailedDefault" ), refusal );
		return;
	}
	requestJoin( roomToJoin );
}

static void joinGameByID( Int game )
{
	GameSpyStagingRoom *room = TheGameSpyInfo->findStagingRoomByID( game );
	if (room && !s_tryingToHostOrJoin)
		joinListedGame( room );
}

/// Play on a kind: into its fullest open room, or one of my own; the missions have a page of their own
static void playKind( Int mode )
{
	if (mode == HOST_MODE_COOP)
	{
		onlineHeadPress( UIStyle::ONLINE_TAB_MISSIONS );
		return;
	}
	const std::vector<GameModeCard> hosted = GameModesHosted();
	Int room = 0;
	for (size_t i = 0; i < hosted.size(); ++i)
	{
		if (hosted[ i ].mode != mode)
			continue;
		std::vector<LobbyRoom> rooms;
		LobbyListRooms( rooms );
		room = LobbyRoomToJoin( rooms, hosted[ i ].kind );
	}
	DEBUG_LOG(("ONLINE LOBBY play mode=%d room=%d\n", mode, room));
	if (room)
		joinGameByID( room );
	else
		hostRoom( mode );
}

static Int s_joinOnEntry = 0;							///< WOLLobbyMenuJoinOnEntry's game, until it is listed and joined
static UnsignedInt s_joinOnEntryAt = 0;		///< when the lobby stood in its room and began to wait for it

void WOLLobbyMenuJoinOnEntry( Int game )
{
	s_joinOnEntry = game;
	s_joinOnEntryAt = 0;
}

static void joinOnEntry( void )
{
	enum { LIST_WAIT_MS = 8000 };		// the list fills a moment after the lobby opens
	if (s_joinOnEntry == 0 || !TheGameSpyInfo->getCurrentGroupRoom() || s_tryingToHostOrJoin)
		return;
	if (s_joinOnEntryAt == 0)
		s_joinOnEntryAt = Clock_Milliseconds();
	GameSpyStagingRoom *room = TheGameSpyInfo->findStagingRoomByID( s_joinOnEntry );
	if (room == NULL && Clock_Milliseconds() - s_joinOnEntryAt < LIST_WAIT_MS)
		return;
	DEBUG_LOG(("ONLINE JOIN on entry game=%d listed=%d\n", s_joinOnEntry, (Int)( room != NULL )));
	s_joinOnEntry = 0;
	if (room == NULL)
	{
		GSMessageBoxOk( TheGameText->fetch( "GUI:JoinFailedDefault" ), TheGameText->fetch( "GUI:FriendError_nogame" ) );
		return;
	}
	joinListedGame( room );
}

/** The host popup for that mode, its name filled in and Create Game pressed, as a player clicks them, so the room is
	* made under the popup's own rules.  Building the request here once hid that the popup made every online room a stats
	* room, with every option locked for its host. */
static Bool hostThroughPopup( Int mode, const UnicodeString &name )
{
	hostRoom( mode );
	GameWindow *popup = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "PopupHostGame.wnd:ParentHostPopUp" ) );
	GameWindow *popupName = popup ? TheWindowManager->winGetWindowFromId( popup, NAMEKEY( "PopupHostGame.wnd:TextEntryGameName" ) ) : NULL;
	GameWindow *popupCreate = popup ? TheWindowManager->winGetWindowFromId( popup, NAMEKEY( "PopupHostGame.wnd:ButtonCreateGame" ) ) : NULL;
	if (!popupName || !popupCreate)
	{
		DEBUG_LOG(("ONLINE HOST fail popup=%d\n", popup != NULL));
		return FALSE;
	}
	GadgetTextEntrySetText( popupName, name );
	TheWindowManager->winSendSystemMsg( popupCreate->winGetOwner(), GBM_SELECTED, (WindowMsgData)popupCreate, popupCreate->winGetWindowId() );
	return TRUE;
}

Bool WOLLobbyMenuShowing( void )
{
	return parent != NULL && !isShuttingDown && !buttonPushed;
}

/// why the agent may not host or join from here now, NULL when it may
static const WideChar *agentKept( void )
{
	OnlineRejoinable seat;
	if (!WOLLobbyMenuShowing() || !TheGameSpyInfo->getCurrentGroupRoom())
		return u"not in the custom games lobby (online lobby opens it), or still entering it";
	if (hostingOrJoining())
		return u"a room is being made or joined already";
	if (onlineRoomLive())
		return u"already in a room (online leave first)";
	if (OnlineGetRejoinable( seat ))
		return u"the server holds a seat in a match the player dropped out of";
	return onlinePlayWaiting() || !onlinePlaySearch().isEmpty() ? u"the player is looking for a match" : NULL;
}

Bool WOLLobbyMenuHost( const UnicodeString &name, UnicodeString *why )
{
	if (const WideChar *kept = agentKept())
	{
		*why = kept;
		return FALSE;
	}
	s_agentRefusal.clear();
	if (hostThroughPopup( HOST_MODE_CLASSIC, name ))
		return TRUE;
	*why = u"Create Game did not open";
	return FALSE;
}

Bool WOLLobbyMenuJoin( Int game, UnicodeString *why )
{
	GameSpyStagingRoom *room = TheGameSpyInfo->findStagingRoomByID( game );
	const WideChar *kept = agentKept();
	if (kept == NULL && ( room == NULL || room->isGameInProgress() ))
		kept = u"no such open game in the list";
	if (kept == NULL && room->getHasPassword())
		kept = u"that room has a password: the player joins it on the screen";
	*why = kept ? UnicodeString( kept ) : listedRefusal( room );
	if (!why->isEmpty())
		return FALSE;
	s_agentRefusal.clear();
	requestJoin( room );
	return TRUE;
}

const UnicodeString &WOLLobbyMenuRefusal( void )
{
	return s_agentRefusal;
}

/* -online scripting in the lobby, once per process each: -onlinesay says its line once somebody else is in
	 the room to read it, -onlinehost asks for a staging room the way the host popup's createGame does (no
	 password, no observers, unrated, no ladder) three seconds after that line so the answer still reaches
	 the lobby, -onlinejoin joins the first listed game of that name the way its Join key does. */
static void onlineLobbyScript( void )
{
	static Bool s_said = FALSE, s_hosted = FALSE, s_joined = FALSE;
	static UnsignedInt s_saidAt = 0;
	if (!OnlineIsEnabled() || !TheGameSpyInfo->getCurrentGroupRoom() || s_tryingToHostOrJoin)
		return;

	const Bool saying = TheGlobalData->m_onlineSay.isNotEmpty();
	if (saying && !s_said && TheGameSpyInfo->getPlayerInfoMap()->size() >= 2)
	{
		s_said = TRUE;
		s_saidAt = Clock_Milliseconds();
		// straight to the queue: sendChat would drop the staging room's copy as a repeat of this one
		UnicodeString line( MultiByteToWideCharSingleLine( TheGlobalData->m_onlineSay.str() ).c_str() );
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_MESSAGEROOM;
		req.text = line.str();
		req.message.isAction = FALSE;
		TheGameSpyPeerMessageQueue->addRequest( req );
		DEBUG_LOG(("ONLINE SAY where=lobby text=%s\n", TheGlobalData->m_onlineSay.str()));
	}

	// a "mission:" -onlinemap is the hub's to pick, and the hub hosts its room
	if (!s_hosted && TheGlobalData->m_onlineHostGame.isNotEmpty() && !TheGlobalData->m_onlineMap.startsWithNoCase( "mission:" )
		&& (!saying || (s_said && Clock_Milliseconds() - s_saidAt >= 3000)))
	{
		s_hosted = TRUE;
		// "ask" presses CREATE ROOM and leaves its mode question up, for a picture of it
		if (buttonHost && TheGlobalData->m_onlineMap.compareNoCase( "ask" ) == 0)
		{
			TheWindowManager->winSendSystemMsg( parent, GBM_SELECTED, (WindowMsgData)buttonHost, buttonHostID );
			DEBUG_LOG(("ONLINE HOST asked\n"));
			return;
		}
		// Host for a classic room, the Mods question's answer as -onlinemap asks: "directstrike" and "apocalypse" are those modes
		static const struct { const char *map; Int mode; } MODES[] =
		{
			{ "directstrike", HOST_MODE_DIRECT_STRIKE }, { "apocalypse", HOST_MODE_APOCALYPSE }, { "aod", HOST_MODE_AOD },
			{ "koth", HOST_MODE_KOTH }, { "deathmatch", HOST_MODE_DEATHMATCH },
		};
		Int mode = HOST_MODE_CLASSIC;
		for (size_t i = 0; i < ARRAY_SIZE( MODES ); ++i)
			if (TheGlobalData->m_onlineMap.compareNoCase( MODES[ i ].map ) == 0)
				mode = MODES[ i ].mode;
		UnicodeString gameName;
		gameName.translate( TheGlobalData->m_onlineHostGame );
		if (hostThroughPopup( mode, gameName ))
			DEBUG_LOG(("ONLINE HOST name=%s stats=%d\n", TheGlobalData->m_onlineHostGame.str(), (Int)TheGameSpyGame->getUseStats()));
		return;
	}

	if (!s_joined && TheGlobalData->m_onlineJoinGame.isNotEmpty())
	{
		UnicodeString wanted;
		wanted.translate( TheGlobalData->m_onlineJoinGame );
		StagingRoomMap *srm = TheGameSpyInfo->getStagingRoomList();
		for (StagingRoomMap::iterator it = srm->begin(); it != srm->end(); ++it)
		{
			GameSpyStagingRoom *room = it->second;
			if (!room || room->getGameName().compare( wanted ) != 0)
				continue;
			s_joined = TRUE;
			requestJoin( room );
			DEBUG_LOG(("ONLINE JOIN name=%s id=%d\n", TheGlobalData->m_onlineJoinGame.str(), it->first));
			break;
		}
	}
}

static const char *rankNames[] = {
	"Private",
	"Corporal",
	"Sergeant",
	"Lieutenant",
	"Captain",
	"Major",
	"Colonel",
	"General",
	"Brigadier",
	"Commander",
};

const Image* LookupSmallRankImage(Int side, Int rankPoints)
{
	if (rankPoints == 0)
		return NULL;

	Int rank = rankForPoints( TheRankPointValues->m_ranks, rankPoints );

	if (rank < 0 || rank >= 10)
		return NULL;

	AsciiString sideStr = "N";
	switch(side)
	{
		case 2:  //USA
		case 5:  //Super Weapon
		case 6:  //Laser
		case 7:  //Air Force
			sideStr = "USA";
			break;

		case 3:  //China
		case 8:  //Tank
		case 9:  //Infantry
		case 10: //Nuke
			sideStr = "CHA";
			break;

		case 4:  //GLA
		case 11: //Toxin
		case 12: //Demolition
		case 13: //Stealth
			sideStr = "GLA";
			break;
	}

	AsciiString fullImageName;
	fullImageName.format("%s-%s", rankNames[rank], sideStr.str());
	const Image *img = TheMappedImageCollection->findImageByName(fullImageName);
	DEBUG_ASSERTLOG(img, ("*** Could not load small rank image '%s' from TheMappedImageCollection!\n", fullImageName.str()));
	return img;
}

//-------------------------------------------------------------------------------------------------
// What the page lists, made anew when a room changed and once a second for the round trips.
//-------------------------------------------------------------------------------------------------

/// a kind of game on the left: the mode picker's cards, and the missions
struct KindRow
{
	GameModeCard card;		///< the missions' has no lineKey
	LobbyKindCount count;
};
enum KindSort { KINDS_BY_PLAYERS, KINDS_BY_ROOMS, KIND_SORTS };
static const char *const KIND_SORT_KEYS[ KIND_SORTS ] = { "GUI:LobbyPlayersNow", "GUI:LobbyRooms" };
static KindSort s_kindSort = KINDS_BY_PLAYERS;
static Bool s_kindSortOpen = FALSE;
static std::vector<KindRow> s_kinds;
static Int s_kindsFirst = 0;					///< the row at the pane's top
static AsciiString s_kindPicked;			///< the rooms are of this kind alone, empty for all

/// a room on the right
struct RoomRow
{
	LobbyRoom room;
	UnicodeString name;
	Bool friendly;		///< a friend sits in it
	Int place;				///< where it stood while the list holds still, all the same otherwise
};
enum RoomSort { ROOMS_BY_NAME, ROOMS_BY_PING };
static RoomSort s_roomSort = ROOMS_BY_NAME;
static Bool s_roomSortTurned = FALSE;
enum ModsFilter { MODS_ALL, MODS_STOCK, MODS_MODDED, MODS_FILTERS };
static const char *const MODS_FILTER_KEYS[ MODS_FILTERS ] = { "GUI:LobbyFilterAll", "GUI:LobbyFilterStock", "GUI:LobbyFilterModded" };
static Int s_modsFilter = MODS_ALL;
static std::vector<LobbyRoom> s_listed;		///< every room the server listed, for the counts
static std::vector<RoomRow> s_rooms;			///< those the pane shows, in its order
static Int s_roomsFirst = 0, s_roomsFit = 1;
static Int s_roomPicked = 0;							///< the room whose players the page shows, 0 for none
static Bool s_listSeen = FALSE;						///< the server answered: an empty list is an empty town
static UnsignedInt s_listedAt = 0;

struct KindOrder
{
	bool operator()( const KindRow &a, const KindRow &b ) const
	{
		return s_kindSort == KINDS_BY_ROOMS ? a.count.open > b.count.open : a.count.players > b.count.players;
	}
};

struct RoomOrder
{
	bool operator()( const RoomRow &a, const RoomRow &b ) const
	{
		if (a.place != b.place)
			return a.place < b.place;
		if (a.room.ours != b.room.ours)
			return a.room.ours;
		const Bool aTakes = a.room.waiting && !a.room.full, bTakes = b.room.waiting && !b.room.full;
		if (aTakes != bTakes)
			return aTakes;
		if (a.friendly != b.friendly)
			return a.friendly;
		const Bool byPing = s_roomSort == ROOMS_BY_PING;
		if (byPing && ( a.room.ping < 0 ) != ( b.room.ping < 0 ))
			return b.room.ping < 0;
		const Int order = byPing ? a.room.ping - b.room.ping : WideCharICmp( a.name.str(), b.name.str() );
		return s_roomSortTurned ? order > 0 : order < 0;
	}
};

static Bool modsFilterOffered( void )
{
	if (CommandLine_modSet().isNotEmpty())
		return TRUE;
	const StagingRoomMap &listed = *TheGameSpyInfo->getStagingRoomList();
	for (StagingRoomMap::const_iterator it = listed.begin(); it != listed.end(); ++it)
		if (it->second->getModSet().isNotEmpty())
			return TRUE;
	return FALSE;
}

/// the player card's two boxes about names in Asian scripts
static Bool nameShown( const UnicodeString &name )
{
	enum { FIRST_ASIAN = 256 };
	Bool asian = FALSE;
	for (const WideChar *letter = name.str(); *letter; ++letter)
		asian = asian || *letter >= FIRST_ASIAN;
	return asian ? !TheGameSpyInfo->getDisallowAsianText() : !TheGameSpyInfo->getDisallowNonAsianText();
}

static Bool roomShown( const GameSpyStagingRoom &room )
{
	const Bool modded = room.getModSet().isNotEmpty();
	return ( s_kindPicked.isEmpty() || room.getKind() == s_kindPicked ) && ( s_modsFilter == MODS_ALL || modded == ( s_modsFilter == MODS_MODDED ) )
		&& nameShown( room.getGameName() );
}

/// the kinds with their counts; hold leaves every row where it is
static void listKinds( Bool hold )
{
	std::vector<KindRow> rows;
	const std::vector<GameModeCard> hosted = GameModesHosted();
	for (size_t i = 0; i < hosted.size(); ++i)
	{
		const KindRow row = { hosted[ i ], LobbyCountKind( s_listed, hosted[ i ].kind ) };
		rows.push_back( row );
	}
	if (OnlineCoopAvailable())
	{
		KindRow missions = { { HOST_MODE_COOP, "coop", "GUI:OnlineHubMissions", NULL, "GUI:LobbyMissionSeats" }, { 0, 0, -1 } };
		OnlineGetMissionCounts( missions.count.open, missions.count.players );
		rows.push_back( missions );
	}
	if (hold && rows.size() == s_kinds.size())
	{
		for (size_t i = 0; i < s_kinds.size(); ++i)
			for (size_t j = 0; j < rows.size(); ++j)
				if (rows[ j ].card.mode == s_kinds[ i ].card.mode)
					s_kinds[ i ].count = rows[ j ].count;
		return;
	}
	std::stable_sort( rows.begin(), rows.end(), KindOrder() );
	s_kinds = rows;
}

/// the rooms the pane shows; hold leaves every row where it is and puts a new one under them
static void listRooms( Bool hold )
{
	std::map<Int, Int> places;
	for (size_t i = 0; hold && i < s_rooms.size(); ++i)
		places[ s_rooms[ i ].room.id ] = (Int)i;
	const Int foot = (Int)places.size();
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	std::set<Int> friendly;
	for (size_t i = 0; i < friends.size(); ++i)
		if (friends[ i ].presence == ONLINE_PRESENCE_ROOM)
			friendly.insert( friends[ i ].game );

	s_rooms.clear();
	for (size_t i = 0; i < s_listed.size(); ++i)
	{
		const GameSpyStagingRoom &room = *TheGameSpyInfo->findStagingRoomByID( s_listed[ i ].id );
		if (!roomShown( room ))
			continue;
		const std::map<Int, Int>::const_iterator place = places.find( room.getID() );
		RoomRow row;
		row.room = s_listed[ i ];
		row.name = room.getGameName();
		row.friendly = friendly.count( room.getID() ) > 0;
		row.place = place == places.end() ? foot : place->second;
		s_rooms.push_back( row );
	}
	std::stable_sort( s_rooms.begin(), s_rooms.end(), RoomOrder() );
}

/// the pointer rests on the pane: nothing may move from under it
static Bool pointedAt( GameWindow *pane )
{
	return homeHovered( pane, homeWindowBox( pane ) );
}

static void listGames( void )
{
	s_listedAt = Clock_Milliseconds();
	LobbyListRooms( s_listed );
	if (!modsFilterOffered())
		s_modsFilter = MODS_ALL;
	listKinds( pointedAt( s_paneKinds ) );
	listRooms( pointedAt( s_paneRooms ) );
}

/// the picked room, NULL for none or one that went
static GameSpyStagingRoom *pickedRoom( void )
{
	return s_roomPicked ? TheGameSpyInfo->findStagingRoomByID( s_roomPicked ) : NULL;
}

//-------------------------------------------------------------------------------------------------
// The presses.
//-------------------------------------------------------------------------------------------------

static void pressPlay( Int mode )
{
	if (keysLive())
		onlinePlayStart( playKind, mode );
}

/// a kind's row leaves its rooms alone in the list, and again gives them all back
static void pressKind( Int mode )
{
	for (size_t i = 0; i < s_kinds.size(); ++i)
		if (s_kinds[ i ].card.mode == mode)
			s_kindPicked = s_kindPicked == s_kinds[ i ].card.kind ? AsciiString::TheEmptyString : AsciiString( s_kinds[ i ].card.kind );
	s_roomsFirst = 0;
	listRooms( FALSE );
}

static void pressKindSortBox( Int )
{
	s_kindSortOpen = !s_kindSortOpen;
}

static void pressKindSort( Int sort )
{
	s_kindSort = (KindSort)sort;
	s_kindSortOpen = FALSE;
	listKinds( FALSE );
}

static void pressRefresh( Int )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STARTGAMELIST;
	req.gameList.restrictGameList = TheGameSpyConfig->restrictGamesToLobby();
	TheGameSpyPeerMessageQueue->addRequest( req );
}

/// the listed room is the one he sits in
static Bool isMyRoom( Int game )
{
	const GameSpyStagingRoom *listed = onlineRoomLive() ? TheGameSpyInfo->findStagingRoomByID( game ) : NULL;
	return listed && listed->getConstSlot( 0 )->getName().compare( TheGameSpyInfo->getCurrentStagingRoom()->getConstSlot( 0 )->getName() ) == 0;
}

static void pressJoin( Int room )
{
	if (isMyRoom( room ))
		onlineRoomShow();
	else if (keysLive())
		onlinePlayStart( joinGameByID, room );
}

static void pressUnpick( Int )
{
	s_roomPicked = 0;
}

/// a room's row shows its players, and again puts them away; the second click of a double one joins it
static void pressRoom( Int room )
{
	enum { DOUBLE_CLICK_MS = 400 };
	static Int s_pressed = 0;
	static UnsignedInt s_pressedAt = 0;
	const UnsignedInt now = Clock_Milliseconds();
	const Bool twice = room == s_pressed && now - s_pressedAt < DOUBLE_CLICK_MS;
	s_pressed = twice ? 0 : room;
	s_pressedAt = now;
	if (twice)
	{
		s_roomPicked = room;
		pressJoin( room );
	}
	else
		s_roomPicked = s_roomPicked == room ? 0 : room;
}

static void pressRoomSort( Int sort )
{
	s_roomSortTurned = sort == s_roomSort && !s_roomSortTurned;
	s_roomSort = (RoomSort)sort;
	listRooms( FALSE );
}

static void pressMods( Int filter )
{
	s_modsFilter = filter;
	s_roomsFirst = 0;
	listRooms( FALSE );
}

// the draw knows the last row a list may start at

static void scrollKinds( Int lines )
{
	s_kindsFirst = max( 0, s_kindsFirst + lines );
}

static void scrollRooms( Int lines )
{
	s_roomsFirst = max( 0, s_roomsFirst + lines );
}

static void scrollKindsTo( Int line )
{
	s_kindsFirst = line;
}

static void scrollRoomsTo( Int line )
{
	s_roomsFirst = line;
}

/// Up and Down: the pick moves along the rooms, and the list with it
static void movePick( Int step )
{
	if (s_rooms.empty())
		return;
	Int at = -1;
	for (size_t i = 0; i < s_rooms.size(); ++i)
		if (s_rooms[ i ].room.id == s_roomPicked)
			at = (Int)i;
	at = at < 0 ? 0 : min( max( 0, at + step ), (Int)s_rooms.size() - 1 );
	s_roomPicked = s_rooms[ at ].room.id;
	s_roomsFirst = min( max( s_roomsFirst, at - s_roomsFit + 1 ), at );
}

//-------------------------------------------------------------------------------------------------
// The panes.  Every number is at 1080 from the pane's corner; a phone's panes draw larger (homePx) and are so many
// units narrower, so they have numbers of their own.
//-------------------------------------------------------------------------------------------------
static const Color ROW_GROUND = GameMakeColor( 0, 0, 0, 110 );
static const Color BOX_GROUND = GameMakeColor( 0, 0, 0, 170 );
enum { ROOM_TEXT = UIStyle::MENU_TEXT_BODY, LINE_TEXT = UIStyle::MENU_TEXT_HINT, TRACK = 4, TEXT_GAP = 12 };

static Int middleOf( const IRegion2D &box )
{
	return ( box.lo.y + box.hi.y ) / 2;
}

/// a list's head ends in a lit line across the pane
static void drawRule( const IRegion2D &pane, Real top )
{
	UIStyle::litLine( pane.lo.x, homeIn( pane, 0, top, 0, 0 ).lo.y, pane.hi.x - pane.lo.x, 1, UIStyle::FRAME );
}

/// a round trip as bars and in figures, a dash for one nobody has heard; a phone's lists have room for the bars
static void drawPing( Int left, Int middle, Int ms, Color color, Bool figures )
{
	enum { BARS_WIDE = 33 };
	homePingBars( left, middle - homePx( 1.0f ), ms );
	if (!figures)
		return;
	UnicodeString words( u"\x2013" );
	if (ms >= 0)
		words.format( u"%d ms", ms );
	homeWords( words, homeFont( LINE_TEXT ), left + homePx( (Real)BARS_WIDE ), middle, color );
}

static UnicodeString seatsText( const LobbyRoom &room, const GameSpyStagingRoom &listed )
{
	UnicodeString seats;
	seats.format( u"%d / %d", room.seated, listed.getReportedMaxPlayers() );
	return seats;
}

static void addPart( UnicodeString &line, const UnicodeString &part )
{
	if (part.isEmpty())
		return;
	if (!line.isEmpty())
		line.concat( UIStyle::HEADER_JOINER );
	line.concat( part );
}

struct KindsForm
{
	Real headMiddle, headTall, sortLeft, sortWide;
	Real refreshRight;		///< 0 on a phone, which has no room for the key: the server sends each change by itself
	Real top, pitch, tall;
	Real pictureLeft, pictureTop, pictureRight, wordsLeft, wordsRight;
	Real rooms, players, ping;		///< the middles of the two counts, and the left end of the ping's bars
	Real keyLeft, keyRight, keyTall;
	Int nameText;
	const char *playersKey;
};
static const KindsForm KINDS_DESKTOP = { 18, 36, 156, 200, 524, 54, 87, 82, 8, 5, 136, 156, 554, 574, 684, 776, 908, 1028, 40,
	UIStyle::MENU_TEXT_KEY, "GUI:LobbyPlayersNow" };
static const KindsForm KINDS_TOUCH = { 22, 44, 96, 164, 0, 54, 70, 66, 6, 5, 92, 102, 340, 362, 444, 500, 540, 642, 44,
	ROOM_TEXT, "GUI:Players" };

static const KindsForm &kindsForm( void )
{
	return TouchUI_enabled() ? KINDS_TOUCH : KINDS_DESKTOP;
}

static IRegion2D sortBox( const IRegion2D &pane )
{
	const KindsForm &form = kindsForm();
	const IRegion2D box = homeIn( pane, form.sortLeft, form.headMiddle - form.headTall / 2, form.sortLeft + form.sortWide,
		form.headMiddle + form.headTall / 2 );
	if (TouchUI_enabled())
		return box;
	// after its word, which a phone has no room for
	IRegion2D moved = box;
	moved.lo.x += homeWidth( TheGameText->fetch( "GUI:LobbySort" ), homeFont( ROOM_TEXT ) ) + homePx( (Real)TEXT_GAP );
	moved.hi.x = moved.lo.x + box.hi.x - box.lo.x;
	return moved;
}

static void drawKindsHead( GameWindow *pane, const IRegion2D &at )
{
	enum { CARET = 36, HEAD_ROOM = 100, HEAD_GAP = 8, REFRESH_TEXT = 16 };
	const KindsForm &form = kindsForm();
	const IRegion2D box = sortBox( at );
	const Int middle = middleOf( box );
	homeCapitals( TheGameText->fetch( "GUI:Games" ), at.lo.x, middle, UIStyle::ACTIVE, HOME_LEFT,
		homePx( form.sortLeft ) - homePx( (Real)TEXT_GAP ) );
	if (!TouchUI_enabled())
		homeWords( TheGameText->fetch( "GUI:LobbySort" ), homeFont( ROOM_TEXT ), box.lo.x - homePx( (Real)TEXT_GAP ), middle, UIStyle::MUTED,
			HOME_RIGHT );

	homeFill( box, BOX_GROUND );
	homeEdge( box, s_kindSortOpen || homeHovered( pane, box ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	IRegion2D caret = box;
	caret.lo.x = box.hi.x - homePx( (Real)CARET );
	homeMark( caret, HOME_MARK_OPEN, UIStyle::INK );
	const Int words = box.lo.x + homePx( (Real)TEXT_GAP );
	homeWords( TheGameText->fetch( KIND_SORT_KEYS[ s_kindSort ] ), homeFont( ROOM_TEXT ), words, middle, UIStyle::INK, HOME_LEFT,
		caret.lo.x - words );
	homeCell( pane, box, pressKindSortBox );

	Int left = box.hi.x;
	if (form.refreshRight > 0)
	{
		IRegion2D refresh = box;
		refresh.lo.x = box.hi.x + homePx( (Real)TEXT_GAP );
		refresh.hi.x = left = at.lo.x + homePx( form.refreshRight );
		homeKey( pane, refresh, TheGameText->fetch( "GUI:Refresh" ), pressRefresh, 0, TRUE, REFRESH_TEXT );
	}

	// each head centred over its figures, and kept off the one before it and the bars
	const Int gap = homePx( (Real)HEAD_GAP ), rooms = at.lo.x + homePx( form.rooms ), players = at.lo.x + homePx( form.players );
	const Int ping = at.lo.x + homePx( form.ping );
	left = rooms + homeCapitals( TheGameText->fetch( "GUI:LobbyRooms" ), rooms, middle, UIStyle::MUTED, HOME_CENTRE, 2 * ( rooms - left - gap ) ) / 2;
	homeCapitals( TheGameText->fetch( form.playersKey ), players, middle, UIStyle::MUTED, HOME_CENTRE,
		2 * ( min( players - left, ping - players ) - gap ) );
	homeCapitals( TheGameText->fetch( "GUI:DiplomacyPing" ), ping, middle, UIStyle::MUTED, HOME_LEFT, homePx( (Real)HEAD_ROOM ) );
	drawRule( at, form.top - 9 );
}

/// the sort's choices under its box, over the rows
static void drawKindSorts( GameWindow *pane, const IRegion2D &at )
{
	const IRegion2D box = sortBox( at );
	const Int tall = box.hi.y - box.lo.y;
	homeCell( pane, at, pressKindSortBox );		// a click beside them closes them
	for (Int sort = 0; sort < KIND_SORTS; ++sort)
	{
		IRegion2D line = box;
		line.lo.y = box.hi.y + tall * sort;
		line.hi.y = line.lo.y + tall;
		homeFill( line, GameMakeColor( 0, 0, 0, 245 ) );
		if (homeHovered( pane, line ))
			UIStyle::menuRow( line, UIStyle::ROW_HOVER );
		homeEdge( line, UIStyle::FRAME );
		const Int words = line.lo.x + homePx( (Real)TEXT_GAP );
		homeWords( TheGameText->fetch( KIND_SORT_KEYS[ sort ] ), homeFont( ROOM_TEXT ), words, middleOf( line ),
			sort == s_kindSort ? UIStyle::ACTIVE : UIStyle::INK, HOME_LEFT, line.hi.x - words );
		homeCell( pane, line, pressKindSort, sort );
	}
}

static void drawKind( GameWindow *pane, const IRegion2D &at, const KindRow &row )
{
	enum { FIGURE_TEXT = UIStyle::MENU_TEXT_ROW_FIGURE, KEY_TEXT = 16 };
	const KindsForm &form = kindsForm();
	const GameModeCard &card = row.card;
	const Bool missions = card.mode == HOST_MODE_COOP;
	homeFill( at, ROW_GROUND );
	if (homeHovered( pane, at ) || ( !missions && s_kindPicked == card.kind ))
		UIStyle::menuRow( at, UIStyle::ROW_HOVER );
	homeCell( pane, at, missions ? NULL : pressKind, card.mode );

	const IRegion2D picture = homeIn( at, form.pictureLeft, form.pictureTop, form.pictureRight, form.tall - form.pictureTop );
	if (missions)
		homePortrait( TheMappedImageCollection->findImageByName( "MissionLoad_China" ), picture );
	else
		DrawGameModePicture( card.mode, picture );
	homeEdge( picture, UIStyle::FRAME );

	// a name, what it is and who it is for, about the middle; a phone has no width for what it is, and the seats close up
	const Bool phone = TouchUI_enabled(), fact = card.lineKey != NULL && !phone;
	const Int words = at.lo.x + homePx( form.wordsLeft ), widest = homePx( form.wordsRight - form.wordsLeft ), middle = middleOf( at );
	const Real line = form.tall * 0.27f;
	homeWords( UIStyle::capitals( TheGameText->fetch( card.nameKey ) ), homeFont( form.nameText, TRUE ), words,
		middle - homePx( fact ? line - 3 : line * 0.6f ), UIStyle::INK, HOME_LEFT, widest );
	if (fact)
		homeWords( TheGameText->fetch( card.lineKey ), homeFont( LINE_TEXT ), words, middle + homePx( 3.0f ), UIStyle::INK, HOME_LEFT, widest );
	homeCapitals( TheGameText->fetch( card.seatsKey ), words, middle + homePx( fact ? line + 3 : line * 0.7f ), UIStyle::MUTED, HOME_LEFT, widest );

	UnicodeString figure;
	figure.format( u"%d", row.count.open );
	homeWords( figure, homeFont( ROOM_TEXT ), at.lo.x + homePx( form.rooms ), middle, row.count.open ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE );
	figure.format( u"%d", row.count.players );
	homeWords( figure, homeFont( FIGURE_TEXT, TRUE ), at.lo.x + homePx( form.players ), middle, UIStyle::INK, HOME_CENTRE );
	const Int ping = at.lo.x + homePx( form.ping );
	if (row.count.open)
		drawPing( ping, middle, row.count.ping, UIStyle::INK, !phone );
	else if (!phone)
		homeWords( TheGameText->fetch( "GUI:LobbyNoRoomOpen" ), homeFont( LINE_TEXT ), ping, middle, UIStyle::MUTED, HOME_LEFT,
			homePx( form.keyLeft - form.ping - 4 ) );
	homeKey( pane, homeIn( at, form.keyLeft, ( form.tall - form.keyTall ) / 2, form.keyRight, ( form.tall + form.keyTall ) / 2 ),
		UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubPlay" ) ), pressPlay, card.mode, keysLive(), KEY_TEXT );
}

/// how many rows of the pitch, each tall, stand from top to the pane's foot
static Int rowsThatFit( const IRegion2D &pane, Real top, Real pitch, Real tall )
{
	return max( 1, REAL_TO_INT( ( homeUnits( pane.hi.y - pane.lo.y ) - top + pitch - tall ) / pitch ) );
}

static void drawKinds( GameWindow *pane, WinInstanceData *instData )
{
	homeStandOn( TRUE );
	const IRegion2D at = homePaneBegin( pane );
	const KindsForm &form = kindsForm();
	drawKindsHead( pane, at );
	const Int all = (Int)s_kinds.size(), fit = rowsThatFit( at, form.top, form.pitch, form.tall );
	s_kindsFirst = min( s_kindsFirst, max( 0, all - fit ) );
	const Int end = min( all, s_kindsFirst + fit );
	const Real width = homeUnits( at.hi.x - at.lo.x );
	for (Int i = s_kindsFirst; i < end; ++i)
	{
		const Real top = form.top + form.pitch * ( i - s_kindsFirst );
		drawKind( pane, homeIn( at, 0, top, all > fit ? width - 2 * TRACK : width, top + form.tall ), s_kinds[ i ] );
	}
	if (all > fit)
		homeScrollBar( homeIn( at, width - TRACK, form.top, width, form.top + form.pitch * fit ), s_kindsFirst, end, all, pane, scrollKindsTo );
	if (s_kindSortOpen)
		drawKindSorts( pane, at );
	homeStandOn( FALSE );
}

/// the room's map, or its kind's painting where the map is generated or not here
static void drawRoomPicture( const IRegion2D &box, const GameSpyStagingRoom &room )
{
	const AsciiString map = room.getMap();
	const Image *preview = LobbyMapMode( map ) == HOST_MODE_CLASSIC ? homeMapPicture( map ) : NULL;
	Int mode = HOST_MODE_CLASSIC;
	for (size_t i = 0; i < s_kinds.size(); ++i)
		if (room.getKind() == s_kinds[ i ].card.kind)
			mode = s_kinds[ i ].card.mode;
	homeFill( box, UIStyle::GRID );
	if (preview)
		TheDisplay->drawImage( preview, box.lo.x, box.lo.y, box.hi.x, box.hi.y );
	else
		DrawGameModePicture( mode, box );
}

static UnicodeString hostName( const GameSpyStagingRoom &room )
{
	const GameSlot *host = room.getConstSlot( 0 );
	return host && host->isHuman() ? host->getName() : UnicodeString::TheEmptyString;
}

static LobbyGameState stateOf( const LobbyRoom &room )
{
	return LobbyGameStateOf( LobbyJoiningGame() == room.id, !room.waiting, !room.ours, room.full );
}

struct RoomsForm
{
	Real pitch, tall;
	Real thumbLeft, thumbSide, wordsLeft, nameWide, lineWide;
	Real seats, ping;		///< the seats' right end, and the left end of the ping's bars
	Real keyLeft, keyRight, keyTall, right;
};
static const RoomsForm ROOMS_DESKTOP = { 59, 55, 6, 47, 68, 330, 380, 504, 522, 624, 716, 33, 724 };
static const RoomsForm ROOMS_TOUCH = { 62, 58, 5, 48, 62, 190, 222, 330, 346, 384, 450, 44, 454 };
enum { ROOMS_TOP = 36, ROOMS_HEAD = 12, ROOMS_RULE = 29 };

static const RoomsForm &roomsForm( void )
{
	return TouchUI_enabled() ? ROOMS_TOUCH : ROOMS_DESKTOP;
}

static void drawRoom( GameWindow *pane, const IRegion2D &at, const RoomRow &row )
{
	enum { KEY_TEXT = 14, LOCK_GAP = 8, FULL_DARK = 102 };
	static const Real NAME_UP = 9.5f, LINE_DOWN = 11.5f;
	const GameSpyStagingRoom *listed = TheGameSpyInfo->findStagingRoomByID( row.room.id );
	if (listed == NULL)
		return;
	const RoomsForm &form = roomsForm();
	const LobbyGameState state = stateOf( row.room );
	const Bool open = state == LOBBY_STATE_OPEN, phone = TouchUI_enabled();		// a phone's picked room names its host
	const Color ink = open ? UIStyle::INK : UIStyle::MUTED;
	const Int middle = middleOf( at );
	homeFill( at, ROW_GROUND );
	if (row.room.id == s_roomPicked || homeHovered( pane, at ))
		UIStyle::menuRow( at, UIStyle::ROW_HOVER );
	homeCell( pane, at, pressRoom, row.room.id );

	const Real thumbTop = ( form.tall - form.thumbSide ) / 2;
	const IRegion2D thumb = homeIn( at, form.thumbLeft, thumbTop, form.thumbLeft + form.thumbSide, thumbTop + form.thumbSide );
	drawRoomPicture( thumb, *listed );
	if (!open)
		homeFill( thumb, GameMakeColor( 0, 0, 0, FULL_DARK ) );
	homeEdge( thumb, UIStyle::FRAME );

	const Int words = at.lo.x + homePx( form.wordsLeft );
	const Int nameMiddle = middle - homePx( NAME_UP );
	const Int name = homeWords( row.name, homeFont( ROOM_TEXT, TRUE ), words, nameMiddle, ink, HOME_LEFT, homePx( form.nameWide ), TRUE );
	if (row.room.locked)
		homeLock( words + name + homePx( (Real)LOCK_GAP ), nameMiddle );
	UnicodeString line = LobbyKindName( row.room.kind );
	const UnicodeString mods = LobbyRoomMods( listed );
	const AsciiString map = listed->getMap();
	if (!mods.isEmpty())
		addPart( line, mods );
	else if (LobbyMapMode( map ) == HOST_MODE_CLASSIC)
		addPart( line, LobbyMapName( map ) );
	if (!phone)
		addPart( line, hostName( *listed ) );
	homeWords( line, homeFont( LINE_TEXT ), words, middle + homePx( LINE_DOWN ), UIStyle::MUTED, HOME_LEFT, homePx( form.lineWide ), TRUE );

	homeWords( seatsText( row.room, *listed ), homeFont( ROOM_TEXT, TRUE ), at.lo.x + homePx( form.seats ), middle, ink, HOME_RIGHT );
	drawPing( at.lo.x + homePx( form.ping ), middle, row.room.ping, ink, !phone );
	const IRegion2D key = homeIn( at, form.keyLeft, ( form.tall - form.keyTall ) / 2, form.keyRight, ( form.tall + form.keyTall ) / 2 );
	if (open)
		homeKey( pane, key, TheGameText->fetch( "GUI:FriendJoin" ), pressJoin, row.room.id, keysLive(), KEY_TEXT );
	else
		homeWords( TheGameText->fetch( LobbyStateKey( state ) ), homeFont( LINE_TEXT ), ( key.lo.x + key.hi.x ) / 2, middle, UIStyle::MUTED,
			HOME_CENTRE, key.hi.x - key.lo.x );
}

/// a word of the rooms' head that is pressed, its cell a little larger than it; where it ends
static Int drawHeadWord( GameWindow *pane, const char *key, Int left, Int middle, Bool lit, Int widest, HomePress press, Int index )
{
	enum { AROUND = 10 };
	IRegion2D at;
	at.lo.x = left - homePx( (Real)AROUND );
	at.lo.y = middle - homePx( (Real)AROUND );
	at.hi.y = middle + homePx( (Real)AROUND );
	const Bool hovered = homeHovered( pane, at );
	const Int end = left + homeCapitals( TheGameText->fetch( key ), left, middle, lit ? UIStyle::ACTIVE : hovered ? UIStyle::INK : UIStyle::MUTED,
		HOME_LEFT, widest );
	at.hi.x = end + homePx( (Real)AROUND );
	homeCell( pane, at, press, index );
	return end;
}

static void drawRoomsHead( GameWindow *pane, const IRegion2D &at )
{
	enum { SEATS_ROOM = 90, PING_ROOM = 90, WORD_GAP = 20 };
	const RoomsForm &form = roomsForm();
	const Int middle = homeIn( at, 0, ROOMS_HEAD, 0, 0 ).lo.y;
	Int left = drawHeadWord( pane, "GUI:LobbyOpenRooms", at.lo.x, middle, TRUE, homePx( form.seats - SEATS_ROOM - 40 ), pressRoomSort, ROOMS_BY_NAME )
		+ homePx( 10.0f );
	Int open = 0;
	for (size_t i = 0; i < s_rooms.size(); ++i)
		open += stateOf( s_rooms[ i ].room ) == LOBBY_STATE_OPEN;
	UnicodeString count;
	count.format( u"%d", open );
	left += homeWords( count, homeFont( LINE_TEXT, TRUE ), left, middle, UIStyle::INK );

	const Int seats = at.lo.x + homePx( form.seats );
	homeCapitals( TheGameText->fetch( "GUI:LobbySeats" ), seats, middle, UIStyle::MUTED, HOME_RIGHT, homePx( (Real)SEATS_ROOM ) );
	drawHeadWord( pane, "GUI:DiplomacyPing", at.lo.x + homePx( form.ping ), middle, s_roomSort == ROOMS_BY_PING, homePx( (Real)PING_ROOM ),
		pressRoomSort, ROOMS_BY_PING );
	if (!TouchUI_enabled() && modsFilterOffered())		// a phone has no mods
	{
		const Int gap = homePx( (Real)WORD_GAP ), widest = ( seats - homePx( (Real)SEATS_ROOM ) - left ) / MODS_FILTERS - gap;
		for (Int filter = 0; filter < MODS_FILTERS; ++filter)
			left = drawHeadWord( pane, MODS_FILTER_KEYS[ filter ], left + gap, middle, filter == s_modsFilter, widest, pressMods, filter );
	}
	drawRule( at, ROOMS_RULE );
}

/// nothing to list: the town has no rooms, or none of the kind picked on the left
static void drawNoRooms( const IRegion2D &at )
{
	enum { TOP = 62, LINE = 26, LINES = 3 };
	UnicodeString words = TheGameText->fetch( "GUI:LobbyNoRoomOpen" );
	if (s_listed.empty())
	{
		AsciiString name, city;
		Int ms;
		WideChar place[ 128 ] = { 0 };
		if (OnlineGetServerInfo( name, city, ms ))
			WideCharFromUtf8( city.str(), place, ARRAY_SIZE( place ) );
		words.format( TheGameText->fetch( "GUI:LobbyEmptyOnline" ), place[ 0 ] ? place : LobbyServerLabel().str() );
	}
	GameFont *font = homeFont( ROOM_TEXT );
	const std::vector<UnicodeString> &lines = homeLines( words, font, at.hi.x - at.lo.x, LINES );
	for (size_t i = 0; i < lines.size(); ++i)
		homeWords( lines[ i ], font, at.lo.x, homeIn( at, 0, (Real)( TOP + LINE * (Int)i ), 0, 0 ).lo.y, UIStyle::MUTED );
}

static void drawRoomList( GameWindow *pane, const IRegion2D &at )
{
	const RoomsForm &form = roomsForm();
	drawRoomsHead( pane, at );
	if (s_rooms.empty())
	{
		if (s_listSeen)
			drawNoRooms( at );
		return;
	}
	const Int all = (Int)s_rooms.size();
	s_roomsFit = rowsThatFit( at, ROOMS_TOP, form.pitch, form.tall );
	s_roomsFirst = min( s_roomsFirst, max( 0, all - s_roomsFit ) );
	const Int end = min( all, s_roomsFirst + s_roomsFit );
	for (Int i = s_roomsFirst; i < end; ++i)
	{
		const Real top = ROOMS_TOP + form.pitch * ( i - s_roomsFirst );
		drawRoom( pane, homeIn( at, 0, top, form.right, top + form.tall ), s_rooms[ i ] );
	}
	const Real width = homeUnits( at.hi.x - at.lo.x );
	if (all > s_roomsFit)
		homeScrollBar( homeIn( at, width - TRACK, ROOMS_TOP, width, ROOMS_TOP + form.pitch * s_roomsFit - ( form.pitch - form.tall ) ),
			s_roomsFirst, end, all, pane, scrollRoomsTo );
}

/// the picked room's seats: each player with his wins and losses, the computers by their level
static void drawSeats( const IRegion2D &at, const GameSpyStagingRoom &room )
{
	enum { LINE = 24, FEW = 2, MANY = 3, GAP = 12, NAME_GAP = 8 };
	std::vector<const GameSpyGameSlot *> seats;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSpyGameSlot *slot = (const GameSpyGameSlot *)room.getConstSlot( i );
		if (slot && slot->isOccupied())
			seats.push_back( slot );
	}
	const Int count = (Int)seats.size(), lines = max( 1, REAL_TO_INT( homeUnits( at.hi.y - at.lo.y ) ) / LINE );
	const Int columns = count > FEW * lines ? MANY : FEW, places = columns * lines;
	const Int shown = count > places ? places - 1 : count;		// the last place counts the others
	const Int wide = ( at.hi.x - at.lo.x ) / columns, gap = homePx( (Real)NAME_GAP );
	GameFont *font = homeFont( LINE_TEXT );
	UnicodeString words;
	for (Int i = 0; i < shown; ++i)
	{
		const GameSpyGameSlot &seat = *seats[ i ];
		const Int middle = homeIn( at, 0, LINE * ( i % lines ) + LINE / 2.0f, 0, 0 ).lo.y;
		Int left = at.lo.x + wide * ( i / lines );
		const Int right = left + wide - homePx( (Real)GAP );
		if (seat.isHuman() && seat.getWins() + seat.getLosses() > 0)
			words.format( u"%d-%d", seat.getWins(), seat.getLosses() );
		else
			words.clear();
		const Int record = homeWidth( words, font );
		left += UIStyle::drawPlatform( LobbySlotPlatform( &seat ), left, middle, homePx( (Real)LINE_TEXT ), UIStyle::INK );
		const Int widest = right - left - record - gap;
		if (seat.isHuman())
			left += homeName( OnlineNickBytes( seat.getName() ), LINE_TEXT, FALSE, left, middle, UIStyle::INK, HOME_LEFT, widest ).width;
		else
			left += homeWords( SlotStateName( seat.getState(), seat.getAIRating() ), font, left, middle, UIStyle::MUTED, HOME_LEFT, widest );
		homeWords( words, font, left + gap, middle, UIStyle::MUTED );
	}
	if (shown == count)
		return;
	words.format( u"+%d", count - shown );
	homeWords( words, font, at.lo.x + wide * ( shown / lines ), homeIn( at, 0, LINE * ( shown % lines ) + LINE / 2.0f, 0, 0 ).lo.y, UIStyle::MUTED );
}

/// the picked room: its map, what it plays and who sits in it
static void drawPicked( GameWindow *pane, const IRegion2D &at, const GameSpyStagingRoom &listed )
{
	enum { SIDE = 16, HEAD = 24, RULE = 46, CLOSE = 46, UNDER = 12, NAME_TEXT = 20, KEY_WIDE = 132, KEY_TALL = 40, TOUCH_KEY_TALL = 44, KEY_TEXT = 16,
		LINE_FIRST = 10, LINE = 24, TOUCH_PICTURE = 150, LOCK_GAP = 8, LOCK_WIDE = 15, SEATS_WIDE = 70, PING_WIDE = 100 };
	const Bool touch = TouchUI_enabled();
	const Real width = homeUnits( at.hi.x - at.lo.x ), height = homeUnits( at.hi.y - at.lo.y );
	homeFill( at, BOX_GROUND );
	homeEdge( at, UIStyle::FRAME );

	LobbyRoom room = LobbyRoom();
	for (size_t i = 0; i < s_listed.size(); ++i)
		if (s_listed[ i ].id == listed.getID())
			room = s_listed[ i ];
	const IRegion2D name = homeIn( at, SIDE, HEAD, width - CLOSE - LOCK_GAP - LOCK_WIDE, HEAD );
	const Int nameWide = homeWords( listed.getGameName(), homeFont( NAME_TEXT, TRUE ), name.lo.x, name.lo.y, UIStyle::INK, HOME_LEFT,
		name.hi.x - name.lo.x, TRUE );
	if (room.locked)
		homeLock( name.lo.x + nameWide + homePx( (Real)LOCK_GAP ), name.lo.y );
	const IRegion2D close = homeIn( at, width - CLOSE, 0, width, RULE );
	homeMark( close, HOME_MARK_NO, homeHovered( pane, close ) ? UIStyle::INK : UIStyle::MUTED );
	homeCell( pane, close, pressUnpick );
	drawRule( at, RULE );

	const Real top = RULE + UNDER, side = touch ? (Real)TOUCH_PICTURE : height - top - SIDE;
	const IRegion2D picture = homeIn( at, SIDE, top, SIDE + side, top + side );
	drawRoomPicture( picture, listed );
	homeEdge( picture, UIStyle::FRAME );

	const Real words = SIDE + side + SIDE;
	const AsciiString map = listed.getMap();
	UnicodeString lines[ 3 ];
	lines[ 0 ] = LobbyMapName( map );
	lines[ 1 ] = LobbyKindName( listed.getKind() );
	if (!hostName( listed ).isEmpty())
	{
		UnicodeString host;
		host.format( TheGameText->fetch( "GUI:LobbyHostOf" ), hostName( listed ).str() );
		addPart( lines[ 1 ], host );
	}
	lines[ 2 ] = LobbyRoomMods( &listed );
	Real under = top + LINE_FIRST;
	for (Int i = 0; i < ARRAY_SIZE( lines ); ++i)
	{
		if (lines[ i ].isEmpty())
			continue;
		const IRegion2D line = homeIn( at, words, under, width - SIDE, under );
		homeWords( lines[ i ], homeFont( i == 0 ? ROOM_TEXT : LINE_TEXT ), line.lo.x, line.lo.y, i == 0 ? UIStyle::INK : UIStyle::MUTED, HOME_LEFT,
			line.hi.x - line.lo.x, TRUE );
		under += LINE;
	}

	const Real keyTop = height - SIDE - ( touch ? TOUCH_KEY_TALL : KEY_TALL );
	const Real seatsLeft = touch ? (Real)SIDE : words, seatsTop = touch ? top + side + UNDER : under - LINE_FIRST + 4;
	drawSeats( homeIn( at, seatsLeft, seatsTop, width - SIDE, keyTop - 4 ), listed );

	const IRegion2D key = homeIn( at, width - SIDE - KEY_WIDE, keyTop, width - SIDE, height - SIDE );
	const Int middle = middleOf( key );
	Int left = at.lo.x + homePx( seatsLeft );
	homeWords( seatsText( room, listed ), homeFont( ROOM_TEXT, TRUE ), left, middle, UIStyle::INK );
	left += homePx( (Real)SEATS_WIDE );
	drawPing( left, middle, room.ping, UIStyle::INK, TRUE );
	left += homePx( (Real)PING_WIDE );
	const LobbyGameState state = stateOf( room );
	if (state != LOBBY_STATE_OPEN)
		homeWords( TheGameText->fetch( LobbyStateKey( state ) ), homeFont( LINE_TEXT ), key.lo.x - homePx( (Real)TEXT_GAP ), middle, UIStyle::MUTED,
			HOME_RIGHT, key.lo.x - homePx( (Real)TEXT_GAP ) - left );
	// a room of another version keeps the key: its box says which half of ours differs
	homeKey( pane, key, UIStyle::capitals( TheGameText->fetch( "GUI:FriendJoin" ) ), pressJoin, listed.getID(),
		keysLive() && room.waiting && !room.full, KEY_TEXT );
}

/// today's game, or the picked room over it
static void drawCard( GameWindow *pane, WinInstanceData *instData )
{
	homeStandOn( TRUE );
	const IRegion2D at = homePaneBegin( pane );
	if (const GameSpyStagingRoom *room = pickedRoom())
		drawPicked( pane, at, *room );
	else
		homeTodayCard( pane, at, LobbyCountKind( s_listed, homeToday().kind ), pressPlay, keysLive() );
	homeStandOn( FALSE );
}

/// the rooms, under the server's notice while it has one; a phone, which has no room for the card, shows the picked room here
static void drawRooms( GameWindow *pane, WinInstanceData *instData )
{
	enum { UNDER_NOTICE = 16 };
	homeStandOn( TRUE );
	IRegion2D at = homePaneBegin( pane );
	const GameSpyStagingRoom *picked = TouchUI_enabled() ? pickedRoom() : NULL;
	if (picked)
		drawPicked( pane, at, *picked );
	else
	{
		if (const Int tall = homeNoticeTall( at.hi.x - at.lo.x ))
		{
			IRegion2D notice = at;
			notice.hi.y = notice.lo.y + homePx( (Real)tall );
			homeFill( notice, BOX_GROUND );
			homeEdge( notice, UIStyle::FRAME );
			homeNoticeCard( notice );
			at.lo.y = notice.hi.y + homePx( (Real)UNDER_NOTICE );
		}
		drawRoomList( pane, at );
	}
	homeStandOn( FALSE );
}

/// the page's own draw, before its panes
static void drawPage( GameWindow *window, WinInstanceData *instData )
{
	homeStandOn( TRUE );
	homeHead( FALSE );
	homeStandOn( FALSE );
}

static GameWindow *lobbyWindow( const char *name )
{
	AsciiString full;
	full.format( "WOLCustomLobby.wnd:%s", name );
	return TheWindowManager->winGetWindowFromId( parent, NAMEKEY( full ) );
}

static Int s_roomsFoot = 0;		///< where the rooms end at 1080: higher while a line stands over PLAY

static void standRooms( void )
{
	// Tools/online_layout.py has ROOMS_OPEN and T_ROOMS_OPEN
	enum { LEFT = 1124, TOP = 430, TOUCH_TOP = 130, RIGHT = 1860, FOOT = 936 };
	const Int foot = min( (Int)FOOT, onlinePlayColumnFoot() );
	if (foot == s_roomsFoot)
		return;
	s_roomsFoot = foot;
	homeStandOn( TRUE );
	LobbyPlaceOnScreen( s_paneRooms, homeRect( LEFT, TouchUI_enabled() ? TOUCH_TOP : TOP, RIGHT, foot ) );
	homeStandOn( FALSE );
}

/// CREATE ROOM gives its place to LEAVE MATCH while the server holds a seat, and waits while a room is asked for
static void standHostKey( void )
{
	if (buttonHost == NULL)
		return;
	OnlineRejoinable seat;
	buttonHost->winHide( OnlineGetRejoinable( seat ) );
	buttonHost->winEnable( !hostingOrJoining() );
}

/// Escape, or a tab: Home by popping to the hub under this page, a tab by pushing its page over the hub; refused
/// while a game is being hosted or joined, as Back always was
static void leaveLobby( UIStyle::OnlineTab to )
{
	if (s_tryingToHostOrJoin)
		return;
	SetLobbyAttemptHostJoin( TRUE ); // pretend, since we don't want to queue up another action
	buttonPushed = true;
	nextScreen = UIStyle::onlineTabScreen( to );
	TheShell->pop();
}

/// the page's windows, in the home's look on the menu board
static void initLobbyLook( void )
{
	enum { CREATE_TEXT = 24, TOUCH_CREATE_TEXT = 18 };
	UIStyle::onlinePageInit( parent, "WOLCustomLobby.wnd", UIStyle::ONLINE_TAB_CUSTOM );
	// the page's draw has the title and the head's power menu the way to the main menu
	static const char *const headHas[] = { "StaticTextTitle", "ButtonBack" };
	for (size_t i = 0; i < ARRAY_SIZE( headHas ); ++i)
		if (GameWindow *window = lobbyWindow( headHas[ i ] ))
			window->winHide( TRUE );
	GameWindow *panel = lobbyWindow( "GadgetParent" );
	panel->winSetDrawFunc( drawPage );
	homeStandOn( TRUE );
	homePlace( panel );
	homeButton( buttonHost, FALSE, TouchUI_enabled() ? TOUCH_CREATE_TEXT : CREATE_TEXT );
	homeStandOn( FALSE );
	GadgetButtonSetText( buttonHost, UIStyle::capitals( buttonHost->winGetText() ) );
	s_paneKinds = lobbyWindow( "PaneKinds" );
	homePane( s_paneKinds, drawKinds, scrollKinds );
	s_paneCard = lobbyWindow( "PaneCard" );
	homePane( s_paneCard, drawCard );
	s_paneRooms = lobbyWindow( "PaneRooms" );
	homePane( s_paneRooms, drawRooms, scrollRooms );

	s_kindSortOpen = s_listSeen = FALSE;
	s_kindPicked.clear();
	s_kindsFirst = s_roomsFirst = s_roomPicked = s_roomsFoot = 0;
}

static void attachPlay( void )
{
	OnlinePlayPage page;
	page.parent = parent;
	page.tab = UIStyle::ONLINE_TAB_CUSTOM;
	page.menuBoard = TRUE;
	page.leave = leaveLobby;
	page.busy = hostingOrJoining;
	// CREATE ROOM's place is LEAVE MATCH's (Tools/online_layout.py)
	if (TouchUI_enabled())
	{
		page.chatAt( 60, 916, 888, 1028 );
		page.leaveKeyAt( 904, 916, 1204, 1028 );
	}
	else
	{
		page.chatAt( 60, 980, 1100, 1028 );
		page.leaveKeyAt( 1124, 948, 1444, 1028 );
	}
	onlinePlayAttach( page );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the WOL Lobby Menu */
//-------------------------------------------------------------------------------------------------
void WOLLobbyMenuInit( WindowLayout *layout, void *userData )
{
	nextScreen = NULL;
	buttonPushed = false;
	isShuttingDown = false;

	SetLobbyAttemptHostJoin(FALSE); // not trying to host or join

	parent = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("WOLCustomLobby.wnd:WOLLobbyMenuParent"));
	buttonHostID = NAMEKEY("WOLCustomLobby.wnd:ButtonHost");
	buttonHost = TheWindowManager->winGetWindowFromId(parent, buttonHostID);

	initLobbyLook();
	attachPlay();

	// Show Menu
	layout->hide( FALSE );

	if (!TheGameSpyInfo->getCurrentGroupRoom())
		joinChatRoom();

	TheGameSpyInfo->clearStagingRoomList();
	listGames();
	pressRefresh( 0 );

	// animate controls
	TheShell->showShellMap(TRUE);
	if (!TheGameSpyInfo->getCurrentStagingRoom())
		TheGameSpyGame->reset();

	// Enter and Escape are the page's
	TheWindowManager->winSetFocus( parent );
	raiseMessageBoxes = true;

	s_queuedUTMs.clear();
	justEntered = TRUE;
	initialGadgetDelay = 2;
	lobbyWindow( "GadgetParent" )->winHide( TRUE );
	DontShowMainMenu = TRUE;

} // WOLLobbyMenuInit

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	isShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// the frame drew through the fade; the next page's init, from the push below, makes its own
	onlinePlayDetach();
	UIStyle::onlinePageShutdown( parent );

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (nextScreen != NULL) );

	if (nextScreen != NULL)
	{
		TheShell->push(nextScreen);
	}

	nextScreen = NULL;

}  // end if

//-------------------------------------------------------------------------------------------------
/** WOL Lobby Menu shutdown method */
//-------------------------------------------------------------------------------------------------
void WOLLobbyMenuShutdown( WindowLayout *layout, void *userData )
{
	s_hostOnEntry = -1;
	s_joinOnEntry = 0;

	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STOPGAMELIST;
	TheGameSpyPeerMessageQueue->addRequest(req);

	isShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();
	DontShowMainMenu = FALSE;

	RaiseGSMessageBox();
	TheTransitionHandler->reverse("WOLCustomLobbyFade");

}  // WOLLobbyMenuShutdown

void fillPlayerInfo(const PeerResponse *resp, PlayerInfo *info)
{
	info->m_name			= resp->nick.c_str();
	info->m_profileID	= resp->player.profileID;
	info->m_flags			= resp->player.flags;
	info->m_wins			= resp->player.wins;
	info->m_losses		= resp->player.losses;
	info->m_locale		= resp->locale.c_str();
	info->m_rankPoints= resp->player.rankPoints;
	info->m_side			= resp->player.side;
	info->m_preorder	= resp->player.preorder;
}

//-------------------------------------------------------------------------------------------------
// The server's answers.
//-------------------------------------------------------------------------------------------------

static void enterRoom( void )
{
	s_roomPicked = 0;		// the page is still there when he leaves, and the next click picks anew
	onlineRoomEnter( FALSE );
	std::list<PeerResponse> queued;
	queued.swap( s_queuedUTMs );
	for (std::list<PeerResponse>::const_iterator it = queued.begin(); it != queued.end(); ++it)
		onlineRoomTake( *it );
}

static void takeChatRoom( const PeerResponse &resp )
{
	if (resp.joinGroupRoom.ok)
	{
		TheGameSpyInfo->setCurrentGroupRoom(resp.joinGroupRoom.id);
		TheGameSpyInfo->getPlayerInfoMap()->clear();
		if (OnlineIsEnabled())
			DEBUG_LOG(("ONLINE LOBBY joined room=%d\n", resp.joinGroupRoom.id));
	}
	else if (!OnlineShowMaintenanceRefusal())		// maintenance keeps the lobby shut: no retry loop
		joinChatRoom();
}

static void takeHosted( const PeerResponse &resp )
{
	SetLobbyAttemptHostJoin(FALSE);
	if (OnlineIsEnabled())
		DEBUG_LOG(("ONLINE HOSTED result=%d\n", (Int)resp.createStagingRoom.result));
	if (resp.createStagingRoom.result != PEERJoinSuccess)
	{
		s_agentRefusal = u"the server made no room";
		OnlineShowMaintenanceRefusal();		// the server takes no new game while it is under maintenance
		return;
	}
	TheGameSpyInfo->markAsStagingRoomHost();
	enterRoom();
}

/// the joined room's host is among the players the server says sit in it; one that is not is told why we go
static Bool hostIsPresent( const PeerResponse &resp )
{
	GameSpyStagingRoom *room = TheGameSpyInfo->getCurrentStagingRoom();
	if (!room)
		return FALSE;
	AsciiString hostNick, names;
	hostNick = OnlineNickBytes(room->getConstSlot(0)->getName());
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (OnlineIsSameNick(hostNick, resp.stagingRoomPlayerNames[i].c_str()))
			return TRUE;
		if (resp.stagingRoomPlayerNames[i].empty())
			continue;
		if (!names.isEmpty())
			names.concat(',');
		names.concat(resp.stagingRoomPlayerNames[i].c_str());
	}
	DEBUG_LOG(("Join: host '%s' (seat 0 state %d) is not among the room's players [%s]; leaving\n",
		hostNick.str(), (Int)room->getConstSlot(0)->getState(), names.str()));
	SendStagingLeaveReason("NOHOST", hostNick);
	return FALSE;
}

static UnicodeString joinRefusal( Int result )
{
	AsciiString until, modSet, modNames;
	if (OnlineIsEnabled() && OnlineTakeMaintenanceRefusal(until))
		return OnlineMaintenanceText(until);
	if (OnlineIsEnabled() && OnlineTakeModsRefusal(modSet, modNames))
	{
		const UnicodeString mods = LobbyModsRefusal(modSet, modNames);
		if (!mods.isEmpty())
			return mods;
	}
	switch (result)
	{
	case PEERFullRoom:        // The room is full.
		return TheGameText->fetch("GUI:JoinFailedRoomFull");
	case PEERInviteOnlyRoom:  // The room is invite only.
		return TheGameText->fetch("GUI:JoinFailedInviteOnly");
	case PEERBannedFromRoom:  // The local user is banned from the room.
		return TheGameText->fetch("GUI:JoinFailedBannedFromRoom");
	case PEERBadPassword:     // An incorrect password (or none) was given for a passworded room.
		return TheGameText->fetch("GUI:JoinFailedBadPassword");
	case PEERAlreadyInRoom:   // The local user is already in or entering a room of the same type.
		return TheGameText->fetch("GUI:JoinFailedAlreadyInRoom");
	case PEERNoConnection:    // Can't join a room if there's no chat connection.
		return TheGameText->fetch("GUI:JoinFailedNoConnection");
	}
	return TheGameText->fetch("GUI:JoinFailedDefault");
}

static void takeJoined( const PeerResponse &resp )
{
	SetLobbyAttemptHostJoin(FALSE);
	if (OnlineIsEnabled())
		DEBUG_LOG(("ONLINE JOINED ok=%d\n", (Int)resp.joinStagingRoom.ok));
	if (resp.joinStagingRoom.ok == PEERTrue && hostIsPresent( resp ))
	{
		enterRoom();
		return;
	}
	s_agentRefusal = joinRefusal( resp.joinStagingRoom.result );
	GSMessageBoxOk(TheGameText->fetch("GUI:JoinFailedDefault"), s_agentRefusal);
	TheGameSpyInfo->leaveStagingRoom();		// asked for, and marked as ours, before the server refused it
	joinChatRoom();
}

/// TRUE when nothing after it may be read this pass
static Bool takeResponse( const PeerResponse &resp )
{
	switch (resp.peerResponseType)
	{
	case PeerResponse::PEERRESPONSE_JOINGROUPROOM:
		takeChatRoom( resp );
		return TRUE;
	case PeerResponse::PEERRESPONSE_PLAYERUTM:
	case PeerResponse::PEERRESPONSE_ROOMUTM:
		DEBUG_LOG(("Putting off a UTM in the lobby\n"));
		s_queuedUTMs.push_back(resp);
		return FALSE;
	case PeerResponse::PEERRESPONSE_DISCONNECT:
		SetLobbyAttemptHostJoin( FALSE );		// no answer comes any more
		onlinePlayTakeDisconnect( resp );
		return TRUE;
	case PeerResponse::PEERRESPONSE_CREATESTAGINGROOM:
		takeHosted( resp );
		return TRUE;
	case PeerResponse::PEERRESPONSE_JOINSTAGINGROOM:
		takeJoined( resp );
		return TRUE;
	case PeerResponse::PEERRESPONSE_STAGINGROOMLISTCOMPLETE:
		TheGameSpyInfo->sawFullGameList();
		return FALSE;
	case PeerResponse::PEERRESPONSE_STAGINGROOM:
		LobbyTakeRoom( resp );
		s_listSeen = TRUE;
		return FALSE;
	}
	return onlinePlayTake( resp );
}

//-------------------------------------------------------------------------------------------------
/** WOL Lobby Menu update method */
//-------------------------------------------------------------------------------------------------
void WOLLobbyMenuUpdate( WindowLayout * layout, void *userData)
{
	enum { LIST_PACE_MS = 1000 };
	if(justEntered)
	{
		if(initialGadgetDelay == 1)
		{
			TheTransitionHandler->remove("MainMenuDefaultMenuLogoFade");
			TheTransitionHandler->setGroup("WOLCustomLobbyFade");
			initialGadgetDelay = 2;
			justEntered = FALSE;
		}
		else
			initialGadgetDelay--;
	}
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_GENERALS_ONLINE_ENTERED_FROM_GAME);
	}

	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = false;
	}

	// the shell updates the page during a match that began on it too, and those lines are the match's
	const Bool showing = TheShell->top() == layout && !layout->isHidden();
	if (!showing || buttonPushed)
		return;
	onlinePlayTick();
	standRooms();
	standHostKey();
	if (!TheShell->isAnimFinished() || !TheTransitionHandler->isFinished() || !TheGameSpyPeerMessageQueue)
		return;

	HandleBuddyResponses();
	HandlePersistentStorageResponses();

	Int allowedMessages = TheGameSpyInfo->getMaxMessagesPerUpdate();
	PeerResponse resp;
	while (allowedMessages-- && onlinePlayNext( resp ))
		if (takeResponse( resp ))
			break;

	if (buttonPushed)
		return;
	if (TheGameSpyInfo->hasStagingRoomListChanged() || Clock_Milliseconds() - s_listedAt >= LIST_PACE_MS)
		listGames();
	onlineLobbyScript();
	hostOnEntry();
	joinOnEntry();
}// WOLLobbyMenuUpdate

//-------------------------------------------------------------------------------------------------
/** WOL Lobby Menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLLobbyMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR || buttonPushed || onlinePlayWaiting())
		return MSG_IGNORED;

	const UnsignedByte key = mData1, state = mData2;
	const Bool down = BitTest( state, KEY_STATE_DOWN );
	if (key != KEY_ESC && onlineRoomOpen())
		return MSG_HANDLED;		// the page is under the room's bar
	switch( key )
	{
		// what stands open closes first, and then the page
		case KEY_ESC:
			if (!BitTest( state, KEY_STATE_UP ) || onlinePlayEscape())
				return MSG_HANDLED;
			if (s_kindSortOpen)
				s_kindSortOpen = FALSE;
			else if (pickedRoom())
				s_roomPicked = 0;
			else
				leaveLobby( UIStyle::ONLINE_TAB_HOME );
			return MSG_HANDLED;

		case KEY_ENTER:
		case KEY_KPENTER:
			if (down && !BitTest( state, KEY_STATE_AUTOREPEAT ) && pickedRoom())
				pressJoin( s_roomPicked );
			return MSG_HANDLED;

		case KEY_UP:
		case KEY_DOWN:
			if (down)
				movePick( key == KEY_UP ? -1 : 1 );
			return MSG_HANDLED;
	}
	return MSG_IGNORED;
}// WOLLobbyMenuInput

//-------------------------------------------------------------------------------------------------
/** WOL Lobby Menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLLobbyMenuSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{
		case GWM_CREATE:
		case GWM_DESTROY:
			break;

		case GWM_INPUT_FOCUS:
			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;
			break;

		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			if (buttonPushed || onlinePlayWaiting() || UIStyle::onlineTabClicked( control, leaveLobby ) || s_tryingToHostOrJoin)
				break;
			if (control == buttonHost)
				onlinePlayStart( askRoomMode, 0 );
			break;
		}

		default:
			return MSG_IGNORED;
	}
	return MSG_HANDLED;
}// WOLLobbyMenuSystem
