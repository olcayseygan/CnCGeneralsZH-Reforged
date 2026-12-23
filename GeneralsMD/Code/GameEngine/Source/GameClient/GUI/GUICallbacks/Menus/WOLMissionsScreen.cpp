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

// FILE: WOLMissionsScreen.cpp ////////////////////////////////////////////////////////////////////
//
// The missions page (MissionsPage.h) of the online game.  How far the player and his friends have come is the server's
// word.  A friend called from the list gets a room on the picked mission, which is OnlineRoom.cpp's like any other but
// stands in no list: the invite alone leads into it, and its seats and its READY are this page's.  START with the second
// seat empty starts the mission alone, as the main menu does, and its end screen comes back here.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <map>
#include <set>
#include <vector>

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/Display.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/OnlineChat.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/Shell.h"
#include "GameClient/TouchUI.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "Lib/Clock.h"

using namespace OnlineWords;

static const Real TOUCH_SCALE = 1.5f;

static const char *nextScreen = NULL;
static GameWindow *s_parent = NULL;
static GameWindow *s_page = NULL;
static Bool s_started = FALSE;				///< a mission alone is about to load
static Bool s_roomAwaited = FALSE;		///< a mission's room is asked for or being joined, its answer not in yet
static Int s_called = 0;							///< the friend the room is asked for
static std::map<Int, UnsignedInt> s_calledAt;		///< when each friend was last called
static Int s_firstFriend = 0;
static std::set<AsciiString> s_tracksAsked;			///< the campaigns the friends' progress was asked for on this visit

//-------------------------------------------------------------------------------------------------
// How far he has come, and who sits with him.
//-------------------------------------------------------------------------------------------------

static Bool isGuest( void )
{
	return onlineRoomIsCoop() && !TheGameSpyInfo->amIHost();
}

static MissionsFacts readFacts( void )
{
	enum { ROWS_FOOT = 968 };		// over the chat line, which a phone goes without
	MissionsFacts facts;
	facts.rowsFoot = TouchUI_enabled() ? (Int)PLAY_BOTTOM : (Int)ROWS_FOOT;
	if (onlineRoomIsCoop())
	{
		onlineRoomMission( facts );
		return facts;
	}
	facts.mayPick = TRUE;
	facts.serverPing = -1;
	facts.seats[ 0 ].isTaken = facts.seats[ 0 ].isMine = facts.seats[ 0 ].isReady = TRUE;
	facts.seats[ 0 ].nick = TheGameSpyInfo->getLocalName();
	facts.seats[ 0 ].id = TheGameSpyInfo->getLocalProfileID();
	return facts;
}

static Int won( const AsciiString &campaign, AsciiString &best )
{
	AsciiString track = campaign;
	track.toLower();
	Int done = 0;
	OnlineGetMissionsDone( track, done );
	best = OnlineGetMissionsBest( track );
	return done;
}

/// one past the last he has won, and no further than the one beside him has come
static Int openMissions( const AsciiString &campaign, Int count )
{
	AsciiString best, track = campaign;
	track.toLower();
	Int reached = won( campaign, best );
	const MissionsFacts facts = readFacts();
	for (Int seat = 0; seat < COOP_SEATS; ++seat)
	{
		const MissionSeat &other = facts.seats[ seat ];
		const Int his = other.isTaken && !other.isMine ? OnlineGetMissionsOfFriend( track, other.id ) : -1;
		if (his >= 0)
			reached = min( reached, his );
	}
	return min( count, reached + 1 );
}

static void lookAtSeat( Int seat )
{
	const MissionsFacts facts = readFacts();
	SetLookAtPlayer( facts.seats[ seat ].id, facts.seats[ seat ].nick );
	GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
}

//-------------------------------------------------------------------------------------------------
// The room the two meet in.
//-------------------------------------------------------------------------------------------------

/// on TheCoopPick's mission, as the host popup asks for one: no password, unrated, the mission for a name
static void askForRoom( void )
{
	if (s_roomAwaited || !TheGameSpyInfo->gotGroupRoomList())
		return;
	TheHostGameMode = HOST_MODE_COOP;
	const UnicodeString name = CoopMissionLabel( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general );
	TheGameSpyInfo->setCurrentGroupRoom( 0 );
	TheGameSpyGame->setGameName( name );
	TheGameSpyGame->setAllowObservers( FALSE );
	TheGameSpyGame->setOldFactionsOnly( FALSE );
	TheGameSpyGame->setUseStats( FALSE );
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_CREATESTAGINGROOM;
	req.text = name.str();
	req.stagingRoomCreation.allowObservers = FALSE;
	req.stagingRoomCreation.useStats = FALSE;
	req.stagingRoomCreation.exeCRC = TheGlobalData->m_exeCRC;
	req.stagingRoomCreation.iniCRC = TheGlobalData->m_iniCRC;
	req.stagingRoomCreation.gameVersion = TheGameSpyInfo->getInternalIP();
	req.stagingRoomCreation.restrictGameList = TheGameSpyConfig->restrictGamesToLobby();
	req.ladderIP = "localhost";
	req.stagingRoomCreation.ladPort = 0;
	TheGameSpyGame->setLadderIP( req.ladderIP.c_str() );
	TheGameSpyGame->setLadderPort( 0 );
	req.hostPingStr = TheGameSpyInfo->getPingString().str();
	TheGameSpyPeerMessageQueue->addRequest( req );
	s_roomAwaited = TRUE;
	DEBUG_LOG(("ONLINE MISSION COOP campaign=%s mission=%d difficulty=%d general=%d\n", TheCoopPick.campaign.str(), TheCoopPick.mission,
		TheCoopPick.difficulty, TheCoopPick.general));
}

void WOLMissionsScreenAwaitRoom( void )
{
	s_roomAwaited = TRUE;
}

static void call( Int id )
{
	OnlineInviteFriend( id );
	s_calledAt[ id ] = Clock_Milliseconds();
}

static void askForRoomWith( Int id )
{
	s_called = id;
	TheCoopPick = missionsPagePick();
	askForRoom();
}

static void pressCall( Int id )
{
	if (onlineRoomIsCoop())
		call( id );
	else
		onlinePlayStart( askForRoomWith, id );
}

static void pressLeave( Int )
{
	onlineRoomLeave();
}

/// the answer to a room asked for, or to one being joined
static Bool takeRoom( const PeerResponse &resp )
{
	const Bool isHost = resp.peerResponseType == PeerResponse::PEERRESPONSE_CREATESTAGINGROOM;
	if (!isHost && resp.peerResponseType != PeerResponse::PEERRESPONSE_JOINSTAGINGROOM)
		return FALSE;
	const Bool ok = isHost ? resp.createStagingRoom.result == PEERJoinSuccess : resp.joinStagingRoom.ok == PEERTrue;
	const Int called = s_called;
	s_called = 0;
	s_roomAwaited = FALSE;
	DEBUG_LOG(("ONLINE MISSION COOP room %s ok=%d\n", isHost ? "hosted" : "joined", (Int)ok));
	if (ok)
	{
		if (isHost)
		{
			TheCoopPick = missionsPagePick();		// he may have picked on since he asked
			TheGameSpyInfo->markAsStagingRoomHost();
		}
		onlineRoomEnter( TRUE );
		if (called != 0)
			call( called );
		return TRUE;
	}
	TheCoopContinue.until = 0;
	if (!isHost)
		TheGameSpyInfo->leaveStagingRoom();
	TheGameSpyInfo->setCurrentGroupRoom( 0 );		// the asking left the chat room (OnlinePeer.cpp): into it again
	if (onlineChatRoomToJoin())
		TheGameSpyInfo->joinBestGroupRoom();
	OnlineShowMaintenanceRefusal();
	return TRUE;
}

/// NEXT MISSION after a win of two: the host opens the next one's room, which calls the other, and he takes his seat
static void continueTogether( void )
{
	// the server's gate reads the site: until the win is stored there, it refuses the room as locked
	if (!CoopContinueLive() || s_roomAwaited || onlineRoomLive() || !OnlineMissionStored( TheCoopPick.campaign, TheCoopPick.mission ))
		return;
	if (TheCoopContinue.host)
	{
		askForRoom();
		return;
	}
	std::vector<OnlineInvite> invites;
	OnlineGetInvites( invites );
	for (size_t i = 0; i < invites.size(); ++i)
	{
		if (!IsCoopContinueInvite( invites[ i ].mode, invites[ i ].nick ))
			continue;
		DEBUG_LOG(("ONLINE MISSION COOP next: into game %d\n", invites[ i ].game));
		TheCoopContinue.until = 0;
		FriendsCornerJoin( invites[ i ].from, invites[ i ].game );
		return;
	}
}

/// a guest's page shows what his host has picked
static void followHost( void )
{
	if (!isGuest())
		return;
	const GameInfo *room = TheGameSpyInfo->getCurrentStagingRoom();
	if (room->getCoopKind() <= 0)
		return;		// the host's options are still on their way
	const CoopPick pick = { room->getCoopKind(), room->getCoopCampaign(), room->getCoopMission(), room->getCoopDifficulty(), room->getCoopGeneral() };
	missionsPageFollow( pick );
}

//-------------------------------------------------------------------------------------------------
// START.
//-------------------------------------------------------------------------------------------------

/// a Challenge is played from a game of its own with the general in its first seat, as its screen sets one up
static void setUpChallenge( const CoopPick &pick )
{
	if (TheChallengeGameInfo == NULL)
		TheChallengeGameInfo = NEW SkirmishGameInfo;
	const Int army = ThePlayerTemplateStore->getTemplateNumByName( TheChallengeGenerals->getChallengeGenerals()[ pick.general ].getPlayerTemplateName() );
	TheChallengeGenerals->setCurrentPlayerTemplateNum( army );
	TheChallengeGenerals->setCurrentDifficulty( (GameDifficulty)pick.difficulty );
	TheChallengeGameInfo->init();
	TheChallengeGameInfo->clearSlotList();
	TheChallengeGameInfo->reset();
	TheChallengeGameInfo->enterGame();
	TheChallengeGameInfo->setMap( TheCampaignManager->getCurrentMap() );
	GameSlot slot;
	slot.setState( SLOT_PLAYER, ThePlayerTemplateStore->getNthPlayerTemplate( army )->getDisplayName() );
	slot.setPlayerTemplate( army );
	TheChallengeGameInfo->setSlot( 0, slot );
}

/// its win goes up as mission.done
static void startAlone( void )
{
	const CoopPick &pick = missionsPagePick();
	const GameDifficulty difficulty = (GameDifficulty)pick.difficulty;
	s_started = TRUE;
	onlinePlayEndSearch();
	TheCampaignManager->setCampaignAndMission( pick.campaign, missionAt( TheCampaignManager->findCampaign( pick.campaign ), pick.mission )->m_name );
	TheCampaignManager->setGameDifficulty( difficulty );
	TheScriptEngine->setGlobalDifficulty( difficulty );
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData( FALSE );		// the shell map
	TheWritableGlobalData->m_pendingFile = TheCampaignManager->getCurrentMap();
	if (pick.kind == GameInfo::COOP_KIND_CHALLENGE)
		setUpChallenge( pick );
	OnlineSetMissionLive( TRUE );
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_SINGLE_PLAYER );
	msg->appendIntegerArgument( difficulty );
	msg->appendIntegerArgument( TheCampaignManager->getRankPoints() );
	GameEngine_appendNewGameRates( msg, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom( 0 );
	DEBUG_LOG(("ONLINE MISSION SOLO campaign=%s mission=%d map=%s difficulty=%d\n", pick.campaign.str(), pick.mission,
		TheCampaignManager->getCurrentMap().str(), pick.difficulty));
}

static Bool isTogether( const MissionsFacts &facts )
{
	return facts.seats[ 0 ].isTaken && facts.seats[ 1 ].isTaken;
}

static void pressStart( Int )
{
	if (isTogether( readFacts() ))
	{
		onlineRoomGo();
		return;
	}
	onlineRoomLeave();		// the friend he called has not come
	startAlone();
}

/// PLAY's place is START's here, and a guest's READY's
static void setKey( void )
{
	const MissionsFacts facts = readFacts();
	const Bool isTwo = isTogether( facts );
	OnlinePlayKey key;
	key.words = UIStyle::capitals( TheGameText->fetch( isGuest() ? "GUI:RoomReady" : "GUI:DirectStrikeStart" ) );
	if (isTwo)
		key.line.format( TheGameText->fetch( "GUI:ReadyCount" ), facts.seats[ 0 ].isReady + facts.seats[ 1 ].isReady, (Int)COOP_SEATS );
	else
		key.line = TheGameText->fetch( "GUI:MissionAlone" );
	key.live = !s_roomAwaited && !s_started && ( !isTwo || onlineRoomGoLive() );
	key.press = pressStart;
	onlinePlaySetKey( &key );
}

//-------------------------------------------------------------------------------------------------
// The friends to call, under the seats.
//-------------------------------------------------------------------------------------------------

static Bool wasCalled( Int id )
{
	enum { CALL_REST_MS = 30000 };		// the server takes one invite a friend in that long
	const std::map<Int, UnsignedInt>::const_iterator called = s_calledAt.find( id );
	return onlineRoomIsCoop() && called != s_calledAt.end() && Clock_Milliseconds() - called->second < CALL_REST_MS;
}

/// one whose progress the server has not told may be called; its own gate has the last word
static Bool mayCome( const OnlineFriend &row )
{
	const Int reached = OnlineGetMissionsOfFriend( missionsPagePick().campaign, row.id );
	return reached < 0 || reached >= missionsPagePick().mission;
}

static void drawFriend( const OnlineBoard &board, const OnlineFriend &row, Real top, Real tall, Real right )
{
	enum { FACE_IN = 4, NAME_GAP = 8, KEY_WIDE = 100, KEY_IN = 6, WORDS_IN = 12, NAME_CLEAR = 8, ROW_DARK = 110, AWAY_DARK = 128 };
	static const Color CALLED = GameMakeColor( 62, 209, 46, 255 );
	const Bool isAble = mayCome( row );
	const Real middle = top + tall / 2;
	const IRegion2D at = board.at( 0, top, right, top + tall ), face = board.at( FACE_IN, top + FACE_IN, tall - FACE_IN, top + tall - FACE_IN );
	homeFill( at, UIStyle::withAlpha( BLACK, ROW_DARK ) );
	homePortrait( homePlayerPortrait( row.id, row.nick ), face );
	Real words = right - WORDS_IN;
	if (!isAble)
	{
		const Int reached = OnlineGetMissionsOfFriend( missionsPagePick().campaign, row.id );
		homeFill( face, UIStyle::withAlpha( BLACK, AWAY_DARK ) );
		words -= board.words( words, middle, sayNumber( "GUI:MissionReached", reached + 1 ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT );
	}
	else if (wasCalled( row.id ))
		words -= board.words( words, middle, TheGameText->fetch( "GUI:MissionCalled" ), TEXT_HINT, CALLED, FALSE, HOME_RIGHT );
	else
	{
		words = right - KEY_IN - KEY_WIDE;
		homeKey( board.pane, board.at( words, top + KEY_IN, right - KEY_IN, top + tall - KEY_IN ), TheGameText->fetch( "GUI:FriendInvite" ), pressCall, row.id,
			!s_roomAwaited && !s_started );
	}
	const Real name = tall + NAME_GAP;
	const ICoord2D from = board.at( name, middle, 0, 0 ).lo;
	homeName( row.nick, TEXT_BODY, FALSE, from.x, from.y, isAble ? UIStyle::INK : UIStyle::MUTED, HOME_LEFT, homePx( words - NAME_CLEAR - name ), HOME_TAB_TEXT );
}

static void drawFriends( const OnlineBoard &board, Real right, Real top, Real foot )
{
	enum { HEAD_AT = 16, ROWS_AT = 32, TALL = 40, PITCH = 44, TOUCH_TALL = 52, TOUCH_PITCH = 58 };
	const Int tall = TouchUI_enabled() ? TOUCH_TALL : TALL, pitch = TouchUI_enabled() ? TOUCH_PITCH : PITCH;
	std::vector<OnlineFriend> friends, here;
	OnlineGetFriends( friends );
	for (size_t i = 0; i < friends.size(); ++i)
		if (friends[ i ].status == ONLINE_FRIEND_ACCEPTED && friends[ i ].presence != ONLINE_PRESENCE_OFFLINE && friends[ i ].presence != ONLINE_PRESENCE_MATCH)
			here.push_back( friends[ i ] );
	std::stable_partition( here.begin(), here.end(), mayCome );
	const Int room = max( 0, REAL_TO_INT( ( foot - top - ROWS_AT + pitch - tall ) / pitch ) );
	s_firstFriend = max( 0, min( s_firstFriend, (Int)here.size() - room ) );
	if (here.empty() || room == 0)
		return;
	board.head( 0, top + HEAD_AT, "GUI:MissionCall" );
	for (Int i = 0; i < room && s_firstFriend + i < (Int)here.size(); ++i)
		drawFriend( board, here[ s_firstFriend + i ], top + ROWS_AT + i * pitch, (Real)tall, right );
}

/// LEAVE ROOM over START, and over it whoever may still be called
static void drawUnderSeats( const OnlineBoard &board, Real right, Real top, Real foot )
{
	enum { LEAVE_TALL = 36, TOUCH_LEAVE_TALL = 52, LEAVE_GAP = 12 };
	foot = min( foot, homeUnits( homeRect( 0, onlinePlayColumnFoot(), 0, 0 ).lo.y - board.zero.lo.y ) );
	if (onlineRoomIsCoop())
	{
		const Int tall = TouchUI_enabled() ? TOUCH_LEAVE_TALL : LEAVE_TALL;
		homeRedKey( board.pane, board.at( 0, foot - tall, right, foot ), UIStyle::capitals( TheGameText->fetch( "GUI:RoomLeave" ) ), UnicodeString::TheEmptyString,
			TRUE, pressLeave, 0, HOME_TAB_TEXT );
		foot -= tall + LEAVE_GAP;
	}
	if (OnlineFriendsAvailable() && !isTogether( readFacts() ))
		drawFriends( board, right, top, foot );
}

static const MissionsActions ACTIONS = { won, openMissions, onlineRoomPickMission, lookAtSeat, drawUnderSeats };

//-------------------------------------------------------------------------------------------------
// The screen.
//-------------------------------------------------------------------------------------------------

static void drawPage( GameWindow *pane, WinInstanceData *instData )
{
	homePaneBegin( pane );
	homeStandOn( TRUE, TOUCH_SCALE );
	homeHead( FALSE );
	missionsPageDraw( pane, readFacts() );
	homeStandOn( FALSE );
}

static void turnFriends( Int lines )
{
	s_firstFriend += lines;
}

static void leaveTo( UIStyle::OnlineTab to )
{
	nextScreen = UIStyle::onlineTabScreen( to );
	TheShell->pop();
}

static Bool isWaiting( void )
{
	return s_roomAwaited || s_started;
}

/** -online scripting: -onlinemap "mission:<solo|coop>:<side>:<mission>:<difficulty>[:<general>]" picks it, once a run, and
	* presses START or opens its room.  The side is 0 USA, 1 GLA, 2 China or 3 the Challenge, which the general goes with. */
static void runScript( void )
{
	enum { SCRIPT_CHALLENGE = 3, LEAST_FIELDS = 4 };
	static const char *const CAMPAIGNS[ SCRIPT_CHALLENGE ] = { "usa", "gla", "china" };
	static Bool s_ran = FALSE;
	if (s_ran || !TheGlobalData->m_onlineMap.startsWithNoCase( "mission:" ) || !TheGameSpyInfo->gotGroupRoomList())
		return;
	s_ran = TRUE;
	char how[ 8 ] = { 0 };
	Int side = 0, mission = 0, difficulty = DIFFICULTY_NORMAL, general = 0;
	const Int read = sscanf( TheGlobalData->m_onlineMap.str(), "mission:%7[a-z]:%d:%d:%d:%d", how, &side, &mission, &difficulty, &general );
	if (read < LEAST_FIELDS || side < 0 || side > SCRIPT_CHALLENGE || general < 0 || general >= NUM_GENERALS || !OnlineCoopAvailable())
	{
		DEBUG_LOG(("ONLINE MISSION script refused '%s' fields=%d coop=%d\n", TheGlobalData->m_onlineMap.str(), read, (Int)OnlineCoopAvailable()));
		return;
	}
	const Bool isChallenge = side == SCRIPT_CHALLENGE;
	const CoopPick pick = { isChallenge ? GameInfo::COOP_KIND_CHALLENGE : GameInfo::COOP_KIND_CAMPAIGN,
		isChallenge ? TheChallengeGenerals->getChallengeGenerals()[ general ].getCampaign() : AsciiString( CAMPAIGNS[ side ] ), mission,
		max( (Int)DIFFICULTY_EASY, min( (Int)DIFFICULTY_HARD, difficulty ) ), isChallenge ? general : -1 };
	missionsPageFollow( pick );
	if (strcmp( how, "coop" ) == 0)
		askForRoomWith( 0 );
	else
		startAlone();
}

void WOLMissionsScreenInit( WindowLayout *layout, void *userData )
{
	TheShell->showShellMap( TRUE );
	nextScreen = NULL;
	s_started = s_roomAwaited = FALSE;
	s_called = s_firstFriend = 0;
	s_tracksAsked.clear();
	OnlineSetMissionLive( FALSE );		// the one started alone is over once the page is back
	OnlineRequestMissions();
	s_parent = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "WOLMissionsScreen.wnd:MissionsParent" ) );
	UIStyle::onlinePageInit( s_parent, "WOLMissionsScreen.wnd", UIStyle::ONLINE_TAB_MISSIONS );
	missionsPageOpen( ACTIONS );
	if (CoopContinueLive())
		missionsPageFollow( TheCoopPick );

	s_page = homeMakePane( s_parent, "WOLMissionsScreen.wnd:Page", NULL, drawPage, turnFriends );
	s_page->winSetPosition( 0, 0 );
	s_page->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	OnlinePlayPage page;
	page.parent = s_parent;
	page.tab = UIStyle::ONLINE_TAB_MISSIONS;
	page.menuBoard = TRUE;
	page.leave = leaveTo;
	page.busy = isWaiting;
	if (!TouchUI_enabled())
		page.chatAt( 440, 980, 1410, 1028 );
	onlinePlayAttach( page );
	setKey();

	layout->hide( FALSE );
	TheWindowManager->winSetFocus( s_parent );
}

void WOLMissionsScreenShutdown( WindowLayout *layout, void *userData )
{
	onlinePlayDetach();
	UIStyle::onlinePageShutdown( s_parent );
	TheShell->hideBackground( FALSE );
	s_parent = s_page = NULL;
	layout->hide( TRUE );

	// a tab's screen goes over the hub this uncovers
	TheShell->shutdownComplete( layout, nextScreen != NULL );
	if (nextScreen != NULL)
		TheShell->push( AsciiString( nextScreen ) );
	nextScreen = NULL;
}

void WOLMissionsScreenUpdate( WindowLayout *layout, void *userData )
{
	OnlineUpdate();		// the lines this screen waits on, whatever lies under it on the shell stack
	if (TheShell->top() != layout || layout->isHidden() || s_started)
		return;		// a match that began here
	onlinePlayTick();
	if (!TheShell->isAnimFinished())
		return;
	onlinePlayPump( takeRoom );
	if (TheShell->top() != layout || s_parent == NULL)
		return;
	followHost();
	if (s_tracksAsked.insert( missionsPagePick().campaign ).second)
		OnlineRequestMissionsOfFriends( missionsPagePick().campaign );
	continueTogether();
	runScript();
	setKey();
}

WindowMsgHandledType WOLMissionsScreenInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR || mData1 != KEY_ESC)
		return MSG_IGNORED;
	if (BitTest( mData2, KEY_STATE_UP ) && !onlinePlayEscape())
		onlineHeadPress( UIStyle::ONLINE_TAB_HOME );
	return MSG_HANDLED;
}

WindowMsgHandledType WOLMissionsScreenSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GWM_CREATE:
		case GWM_DESTROY:
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			if (mData1 == TRUE)
				*(Bool *)mData2 = TRUE;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}
