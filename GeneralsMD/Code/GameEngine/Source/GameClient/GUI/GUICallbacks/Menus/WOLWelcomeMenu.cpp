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
// FILE: WOLWelcomeMenu.cpp
// Author: Chris Huybregts, November 2001
// Description: Lan Lobby Menu
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "gamespy/peer/peer.h"

#include <map>
#include <set>
#include <vector>

#include "Lib/Clock.h"
#include "Common/CommandLine.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GameSpyMiscPreferences.h"
#include "Common/CustomMatchPreferences.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/RandomValue.h"
#include "Common/UserPreferences.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"

#include "Common/FileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/GameClient.h"
#include "GameClient/Mouse.h"
#include "GameLogic/ScriptEngine.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/TankSkin.h"
#include "GameClient/Display.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameText.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MapUtil.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/ScoreScreenLayout.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"

#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/GameSpyOverlay.h"

#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/Online/OnlineUnits.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/DisplayStringManager.h"
#include "Common/QuickmatchPreferences.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GeneralsOnline/OnlineBridge.h"
#include "GameNetwork/WOLBrowser/WebBrowser.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static Bool isShuttingDown = FALSE;
static Bool buttonPushed = FALSE;
static const char *nextScreen = NULL;		///< a screen pushed once the hub has popped: the login, after Sign out

// window ids ------------------------------------------------------------------------------
static NameKeyType parentWOLWelcomeID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonQuickMatchID = NAMEKEY_INVALID;
static NameKeyType buttonMyInfoID = NAMEKEY_INVALID;
static NameKeyType buttonPlayAIID = NAMEKEY_INVALID;
// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentWOLWelcome = NULL;
static GameWindow *s_coopHold = NULL;		///< NEXT MISSION's still over the hub (holdForCoop)
static GameWindow *buttonBack = NULL;
static GameWindow *buttonQuickMatch = NULL;		///< PLAY, the lit key: Quick Match alone, Team vs AI in a party (updatePlay)
static GameWindow *buttonPlayAI = NULL;
static GameWindow *comboBoxTeamSize = NULL;		///< Team vs AI's size, 1V1 to 4V4, the same kind of combo as the speed
static GameWindow *comboBoxAISpeed = NULL;		///< the speed ai.start asks for

/// the speed Play vs AI asks for, kept as Quick Match keeps its own
static Int aiGameSpeed( void )
{
	QuickMatchPreferences pref;
	return OnlineMatchSpeed( pref.getInt( "AIGameSpeed", RETAIL_GAME_SPEED_PERCENT ) );
}

/// the hub's own window by its name in the master, and its id
static GameWindow *hubWindow( const char *name, NameKeyType *id = NULL )
{
	AsciiString full;
	full.format( "WOLWelcomeMenu.wnd:%s", name );
	const NameKeyType key = TheNameKeyGenerator->nameToKey( full );
	if (id)
		*id = key;
	return TheWindowManager->winGetWindowFromId( NULL, key );
}


static Bool s_controlsLive = FALSE;		///< PLAY and Custom games as the room list and joins allow
static Bool s_joiningRoom = FALSE;		///< a chat room join is out (Custom games): the hub waits for its answer
static Bool s_roomAsked = FALSE;			///< this visit's join of the chat room for the chat line went out
static Bool s_quietJoin = FALSE;			///< ... and its answer is not in yet
static Bool s_toLobby = FALSE;				///< the lobby goes on top, and takes over the hub's seat in the chat room
static Bool s_cutOff = FALSE;					///< the server went while the hub stood: its key signs in again
static Bool s_showing = FALSE;				///< the hub is the screen on top, as its last update saw it
static Bool s_signOutAsked = FALSE;		///< SIGN OUT on the player's card, for the next update

/// a Team vs AI party of two or more: Quick Match is one player's, so its tab waits until it ends
static Bool inParty( void )
{
	if (!OnlineTeamAIAvailable())
		return FALSE;
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	return party.size() >= 2;
}

/// a run with mods loaded plays custom rooms only: Quick Match and Play vs AI are stock (docs/plans/MOD-DISTRIBUTION.md)
static Bool modsLoaded( void )
{
	return CommandLine_modSet().isNotEmpty();
}


//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	isShuttingDown = FALSE;

	// made again by the next init: a push hides this layout and the pop that follows runs init again
	UIStyle::onlinePageShutdown( parentWOLWelcome );
	homeShutdown();
	TheDisplay->closeUnitStage();
	TheShell->hideBackground( FALSE );

	// hide the layout
	layout->hide( TRUE );
	if (s_coopHold)		// gone with the hub out of sight, the next screen up
	{
		TheWindowManager->winDestroy( s_coopHold );
		s_coopHold = NULL;
	}

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (nextScreen != NULL) );

	if (nextScreen != NULL)
	{
		TheShell->push( AsciiString( nextScreen ) );
	}

	nextScreen = NULL;

}  // end if

static UnicodeString fromServer( const AsciiString &text )
{
	return UnicodeString( MultiByteToWideCharSingleLine( text.str() ).c_str() );
}

/// the server's message of the day into a chat log, without the colour a line may name ("\aarrggbbText")
static void logMotd( GameWindow *log )
{
	enum { LINE_COLOUR = 9 };		// the backslash and its eight digits
	AsciiString motd = TheGameSpyInfo->getMOTD(), line;
	while (motd.nextToken( &line, "\n" ))
	{
		line.trim();
		if (line.startsWith( "\\\\" ))
			line = line.str() + 1;
		else if (line.startsWith( "\\" ) && line.getLength() > LINE_COLOUR)
			line = line.str() + LINE_COLOUR;
		if (!line.isEmpty())
			TheGameSpyInfo->addText( fromServer( line ), GameSpyColor[ GSCOLOR_MOTD ], log );
	}
}

/// GameSpy's player count headed the message of the day; the home's head has the server's own
void HandleNumPlayersOnline( Int numPlayersOnline )
{
}

/// GameSpy's daily army win percentages fed a panel the hub no longer has
void HandleOverallStats( const char* szHTTPStats, unsigned len )
{
}

/// GameSpy's own stats filled a player panel on the hub and on Quick Match; neither has one now (my card
/// and Quick Match's header read OnlineGetPlayerInfo each frame)
void UpdateLocalPlayerStats(void)
{
}

//-------------------------------------------------------------------------------------------------
// -online: Play vs AI.  The button asks the server (WOLPlayVsAI) and the screen's update hands its answer
// on (WOLPlayVsAIUpdate): a 1v1 skirmish against one computer player as strong as the player's AI rating,
// on the map and seed the server picked, or the server's reason not to.  OnlineQueues.h has the lines.
//-------------------------------------------------------------------------------------------------
static Bool s_aiAsked = FALSE;							///< ai.start is out
static Int s_aiArmy = PLAYERTEMPLATE_RANDOM;	///< the army it named, which the player then plays
static UnicodeString s_aiRefusal;					///< why the last Play did not start, shown over the keys
static UnicodeString s_aiWaitLine;				///< while ai.start is out: "Starting the match...", later "still waiting"
static UnsignedInt s_aiAskedAt = 0;				///< when it went out
static Bool s_playOnEntry = FALSE;					///< WOLWelcomeMenuStartPlayVsAIOnEntry: the next init presses Play

/// the army picked on the Quick Match page, which Play vs AI plays too: a player template, or
/// PLAYERTEMPLATE_RANDOM for -1 and for any army the page does not offer (it offers USA, China and GLA
/// and their generals: no Boss).  Kept from the hub's init on: the preferences are a file
static Int s_army = PLAYERTEMPLATE_RANDOM;

static Int readQuickMatchArmy( void )
{
	if (TheGameSpyInfo == NULL)
		return PLAYERTEMPLATE_RANDOM;
	QuickMatchPreferences pref;
	const Int pick = pref.getSide();
	const PlayerTemplate *army = pick >= 0 && pick < ThePlayerTemplateStore->getPlayerTemplateCount()
		? ThePlayerTemplateStore->getNthPlayerTemplate( pick ) : NULL;
	if (army == NULL || !army->isPlayableSide() || army->getSide() == "Boss")
		return PLAYERTEMPLATE_RANDOM;
	const AsciiString base = army->getBaseSide();
	return base == "USA" || base == "China" || base == "GLA" ? pick : PLAYERTEMPLATE_RANDOM;
}

/// still signed in: a disconnect on a page over the hub resets TheGameSpyInfo (no profile) and pops back here
static Bool signedIn( void )
{
	return TheGameSpyInfo && TheGameSpyInfo->getLocalProfileID() != 0 && !TheGameSpyInfo->isDisconnectedAfterGameStart( NULL );
}

static Bool s_stageOpen = FALSE;		///< the unit stands live behind the home
static AsciiString s_stageUnit;			///< the one asked for there last
static AsciiString s_unit;					///< the account's own: the one it picked, or OnlineUnits' choice; empty in a mod without it
static Bool s_unitPicked = FALSE;
static UnicodeString s_unitName;		///< the name he gave it, empty without one
static OnlineUnitRecord s_unitRecord;

static void readUnit( void )
{
	const OnlineUnits store;
	s_unit = store.getUnitToShow( s_army == PLAYERTEMPLATE_RANDOM ? AsciiString::TheEmptyString
		: ThePlayerTemplateStore->getNthPlayerTemplate( s_army )->getBaseSide() );
	s_unitPicked = s_unit == store.getPicked();
	s_unitName = s_unitPicked ? store.getPickedName() : UnicodeString::TheEmptyString;
	s_unitRecord = store.getRecord( s_unit );
	if (TheThingFactory->findTemplate( s_unit, FALSE ) == NULL)
		s_unit.clear();
}

/// a unit live behind the hub.  FALSE where it has no art: the backdrop stays as it was
static Bool showOnStage( const AsciiString &unit )
{
	s_stageUnit = unit;
	s_stageOpen = TheDisplay->openUnitStage( unit );
	TheShell->hideBackground( s_stageOpen );
	return s_stageOpen;
}

/* The match: slot 0 the player in that army, slot 1 the computer at the bot's Elo (OnlineGetAIMatch), on the rung
	 nearest it as -airating seats it, its army, both colours and both start spots drawn from the seed.  The
	 speed ai.ready echoed (the player's pick, retail's pace from an older server), and the native tick rate.  Built here rather than through -autoskirmish's door so no
	 switch of that door reaches a match the server rates.  FALSE, with nothing started, when the map is not
	 in this game. */
static Bool startAIMatch( const OnlineAIMatch &ai )
{
	if (ai.humans > 1)
		return OnlineStartTeamAIMatch( ai );		// Team vs AI: the party's network match on the relay
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap( ai.map ) : NULL;
	if (md == NULL || !md->m_isMultiplayer || md->m_numPlayers < 2)
		return FALSE;

	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData( FALSE );		// the shell map

	if (TheSkirmishGameInfo == NULL)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->enterGame();

	// the seat carries the signed-in nick: the skirmish name defaults to the PC's, which the score
	// screen would then show
	GameSlot player;
	player.setState( SLOT_PLAYER, UnicodeString( MultiByteToWideCharSingleLine( TheGameSpyInfo->getLocalName().str() ).c_str() ) );
	player.setPlayerTemplate( s_aiArmy );
	player.setColor( -1 );
	player.setStartPos( -1 );
	// what the account wears, as the server last said: drawing only, the logic and its CRC never read it,
	// and the server strips it from the replay it keeps of the match
	player.setSkins( TankSkin_localLoadout() );

	static const SlotState RUNG_STATES[ AISKILL_COUNT ] = { SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI };
	const AISkillLevel rung = aiSkillOfRating( ai.aiRating );
	Int rating = aiRatingToHundredths( ai.aiRating );
	if (rating == aiRatingToHundredths( aiRatingOfSkill( rung ) ))
		rating = AI_RATING_NONE;		// a rung's own anchor is written as the rung alone
	GameSlot computer;
	computer.setState( RUNG_STATES[ rung ] );
	computer.setAIRating( rating );		// after setState, which drops a rating on a change of state
	computer.setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
	computer.setColor( -1 );
	computer.setStartPos( -1 );

	TheSkirmishGameInfo->setSlot( 0, player );
	TheSkirmishGameInfo->setSlot( 1, computer );
	TheSkirmishGameInfo->setLocalIP( TheSkirmishGameInfo->getSlot( 0 )->getIP() );
	TheSkirmishGameInfo->setMap( md->m_fileName );
	TheSkirmishGameInfo->setGameSpeedPercent( ai.speed );
	TheSkirmishGameInfo->setSeed( ai.seed );
	TheWritableGlobalData->m_mapName = TheSkirmishGameInfo->getMap();
	TheSkirmishGameInfo->startGame( 0 );

	InitRandom( ai.seed );
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_SKIRMISH );
	msg->appendIntegerArgument( DIFFICULTY_NORMAL );
	msg->appendIntegerArgument( 0 );
	msg->appendIntegerArgument( LOGICFRAMES_PER_SECOND );			// the native tick, whatever -fps says
	msg->appendIntegerArgument( ai.speed );
	DEBUG_LOG(("ONLINE AI START match=%s map=%s seed=%d aiRating=%.2f rung=%d army=%d speed=%d\n", ai.match.str(),
		md->m_fileName.str(), ai.seed, ai.aiRating, (Int)rung, s_aiArmy, ai.speed));
	return TRUE;
}

void WOLPlayVsAI( void )
{
	if (s_aiAsked)
		return;
	s_aiArmy = s_army;
	const PlayerTemplate *army = s_aiArmy >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_aiArmy ) : NULL;
	OnlineRequestAIMatch( army ? army->getName() : AsciiString( "Random" ), aiGameSpeed() );
	s_aiAsked = TRUE;
	// a line says the ask is out until the server answers it
	s_aiAskedAt = Clock_Milliseconds();
	s_aiWaitLine = TheGameText->fetch( "GUI:OnlineAIAsking" );
}

/// the answer to Play: the match starts, or the reason it did not stands over the keys
Bool WOLPlayVsAIUpdate( void )
{
	// Team vs AI: a party member pressed Play, and this hub answers with the army it would play; the match's
	// ai.ready then comes here unasked
	AsciiString teamAsk, teamFrom;
	if (OnlineTakeTeamAsk( teamAsk, teamFrom ))
	{
		const PlayerTemplate *mine = s_army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_army ) : NULL;
		OnlineAnswerTeamAsk( teamAsk, mine ? mine->getName() : AsciiString( "Random" ) );
	}
	if (!s_aiAsked && !OnlineIsTeamAIMatchReady())
		return FALSE;
	OnlineAIMatch ai;
	const OnlineAIMatchState state = OnlineGetAIMatch( ai );
	if (state == ONLINE_AI_WAITING)
	{
		// a team start waits up to 15 s on the party's hubs; past AI_ASK_SLOW_MS the line says the server is slow.
		// ponytail: no give-up, a late ai.ready still starts the match (giving up would leave it open, a loss)
		static const UnsignedInt AI_ASK_SLOW_MS = 30000;
		if (s_aiAsked && Clock_Milliseconds() - s_aiAskedAt > AI_ASK_SLOW_MS && s_aiWaitLine.compare( TheGameText->fetch( "GUI:OnlineAIStillWaiting" ) ) != 0)
		{
			s_aiWaitLine = TheGameText->fetch( "GUI:OnlineAIStillWaiting" );
			DEBUG_LOG(("ONLINE AI WAITING over %u ms\n", AI_ASK_SLOW_MS));
		}
		return TRUE;
	}
	s_aiAsked = FALSE;
	s_aiWaitLine.clear();
	UnicodeString what;
	if (state == ONLINE_AI_READY)
	{
		if (startAIMatch( ai ))
		{
			// the match is loading: no hub key (FIND TEAM, Back, Esc) answers until the next init clears
			// buttonPushed; PLAY and Team greyed meanwhile, the next update after it wakes them
			buttonPushed = TRUE;
			if (buttonPlayAI)
				buttonPlayAI->winEnable( FALSE );
			if (comboBoxTeamSize)
				comboBoxTeamSize->winEnable( FALSE );
			return FALSE;
		}
		OnlineDropAIMatch();
		DEBUG_LOG(("ONLINE AI START map=%s missing\n", ai.map.str()));
		UnicodeString map;
		map.translate( ai.map );
		what.format( TheGameText->fetch( "GUI:OnlineAIMapMissing" ), map.str() );
	}
	else if (state == ONLINE_AI_REFUSED)
	{
		// a reason the strings name has its own sentence; any other is quoted in the general one
		AsciiString label, until;
		label.format( "GUI:OnlineAIRefused_%s", ai.reason.str() );
		if (ai.reason == "maintenance")
		{
			OnlineTakeMaintenanceRefusal( until );		// the error names no time, the notice in force does
			what = OnlineMaintenanceText( until );
		}
		else if (UIStyle::hasText( label.str() ))
			what = TheGameText->fetch( label );
		else
		{
			UnicodeString reason;
			reason.translate( ai.reason );
			what.format( TheGameText->fetch( "GUI:OnlineAIRefused" ), reason.str() );
		}
	}
	if (!what.isEmpty())
	{
		DEBUG_LOG(("ONLINE AI REFUSED %s\n", WideCharAsUtf8( what.str() ).str()));
		s_aiRefusal = what;
	}
	return FALSE;
}

/// the score screen's Play again: the hub's next init presses Play as the player would
void WOLWelcomeMenuStartPlayVsAIOnEntry( void )
{
	s_playOnEntry = TRUE;
}

//-------------------------------------------------------------------------------------------------
// Team vs AI (docs/plans/TEAM-VS-AI.md), on a server that takes it: a combo of 1V1, 2V2, 3V3, 4V4 (never
// under the party's size) beside PLAY VS AI, and a key that plays the party, queues for a team the party
// cannot fill (FIND TEAM) or leaves the queue (CANCEL): PLAY itself in a party, PLAY VS AI alone.
//-------------------------------------------------------------------------------------------------
static Int s_teamSize = 1;								///< humans a side; 1 is the 1v1
static UnicodeString s_teamLine;					///< the search and its clock, empty out of the queue
static UnsignedInt s_teamQueuedAt = 0;		///< when the queue took us, for the wait's clock
static Int s_teamShownSize = -1;
static Int s_teamListSmallest = -1;				///< the smallest size the Team combo lists (the party's, or 1)

/// an answer the hub waits for, or the way out of it: its panes answer no click
static Bool hubBusy( void )
{
	return buttonPushed || s_aiAsked || s_joiningRoom;
}

static Int partySize( void )
{
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	return (Int)party.size();
}

/// the Team combo's rows: smallest (the party's size, or 1) to 4V4, each row's data its size
static void fillTeamSizes( Int smallest )
{
	if (comboBoxTeamSize == NULL || smallest == s_teamListSmallest)
		return;
	s_teamListSmallest = smallest;
	s_teamShownSize = -1;		// the selection is put back below
	GadgetComboBoxReset( comboBoxTeamSize );
	const Color color = comboBoxTeamSize->winGetEnabledTextColor();
	for (Int size = smallest; size <= (Int)ONLINE_TEAM_SEATS; ++size)
	{
		UnicodeString words;
		words.format( u"%dV%d", size, size );
		const Int row = GadgetComboBoxAddEntry( comboBoxTeamSize, words, color );
		GadgetComboBoxSetItemData( comboBoxTeamSize, row, (void *)(intptr_t)size );
	}
}

static UnicodeString teamSizeText( Int size )
{
	UnicodeString text;
	text.format( u"%dV%d", size, size );
	return text;
}

/// each update: the size held at the party's, the combo's rows and state, the search's clock
static void updateTeam( void )
{
	enum { MILLISECONDS = 1000, SECONDS_PER_MINUTE = 60 };
	const Bool on = OnlineTeamAIAvailable() && !s_cutOff;
	const Int members = on ? partySize() : 0;
	if (!on)
		s_teamSize = 1;
	else if (members > s_teamSize)
		s_teamSize = min( members, (Int)ONLINE_TEAM_SEATS );
	const Int queued = on ? OnlineGetTeamAIQueue() : 0;
	if (queued > 0 && s_teamQueuedAt == 0)
		s_teamQueuedAt = Clock_Milliseconds();
	else if (queued == 0)
		s_teamQueuedAt = 0;

	if (comboBoxTeamSize)
	{
		fillTeamSizes( members >= 2 ? members : 1 );
		comboBoxTeamSize->winHide( !on );
		comboBoxTeamSize->winEnable( queued == 0 );
		if (s_teamSize != s_teamShownSize)
			GadgetComboBoxSetSelectedPos( comboBoxTeamSize, s_teamSize - s_teamListSmallest );
		s_teamShownSize = s_teamSize;
	}
	s_teamLine.clear();
	if (queued > 0)
	{
		const Int second = (Int)( ( Clock_Milliseconds() - s_teamQueuedAt ) / MILLISECONDS );
		s_teamLine.format( TheGameText->fetch( "GUI:OnlineHubFindingTeam" ), teamSizeText( queued ).str(), second / SECONDS_PER_MINUTE,
			second % SECONDS_PER_MINUTE );
	}
}

/// what the team's key says: CANCEL in the queue, FIND TEAM for a team bigger than the party, else its own words
static UnicodeString teamKeyWords( const char *otherwise )
{
	const char *key = otherwise;
	if (OnlineTeamAIAvailable() && OnlineGetTeamAIQueue() > 0)
		key = "GUI:OnlineHubCancelSearch";
	else if (s_teamSize > max( 1, partySize() ))
		key = "GUI:OnlineHubFindTeam";
	return UIStyle::capitals( TheGameText->fetch( key ) );
}

static void pressPlay( void )
{
	s_aiRefusal.clear();
	// Team vs AI: CANCEL leaves the queue; a team bigger than the party (or than a lone player) is found by it
	if (OnlineTeamAIAvailable())
	{
		if (OnlineGetTeamAIQueue() > 0)
		{
			OnlineLeaveTeamAIQueue();
			return;
		}
		if (s_teamSize > max( 1, partySize() ))
		{
			s_aiArmy = s_army;
			const PlayerTemplate *army = s_aiArmy >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_aiArmy ) : NULL;
			OnlineQueueTeamAI( s_teamSize, army ? army->getName() : AsciiString( "Random" ), aiGameSpeed() );
			return;
		}
	}
	WOLPlayVsAI();
}

//-------------------------------------------------------------------------------------------------
// The home's panes (OnlineHome.h), each drawn whole every pass.  Lengths are at 1080, from the pane's own
// top left.
//-------------------------------------------------------------------------------------------------
enum { FORM_RESULTS = 5, LADDER_ROWS = 5 };
enum { KEY_TEXT = 16, PLAY_TEXT = 26, REJOIN_TEXT = 20 };		///< the home's keys, at 1080

static GameWindow *s_paneRight = NULL;
static GameWindow *s_paneFriends = NULL;
static GameWindow *s_paneParty = NULL;
static AsciiString s_mySide;					///< the base side of the army picked for Quick Match, for my portrait

/* A match the player dropped out of that the others still play (the sign-in's match.rejoinable): the first
	 card of the right column, with REJOIN, the lit key while it is offered. */
static GameWindow *buttonRejoin = NULL;
static NameKeyType buttonRejoinID = NAMEKEY_INVALID;
static Bool s_rejoinOffered = FALSE;
static Bool s_rejoinAsked = FALSE;				///< match.rejoin is out
static UnsignedInt s_rejoinSerial = 0;
static UnicodeString s_rejoinNote;				///< a wait or a refusal, empty otherwise

static OnlinePlayerInfo s_myInfo;				///< the last answers about the local player, which stand once the server is gone
static OnlineHistory s_myHistory;

static UnicodeString joined( const UnicodeString &first, const UnicodeString &second )
{
	UnicodeString text;
	text.format( u"%s \x00B7 %s", first.str(), second.str() );
	return text;
}

/// a tier's rank portrait in that side's uniform, a recruit's before the first rank
static const Image *tierPortrait( UIStyle::RatingTier tier, const AsciiString &side )
{
	return tier == UIStyle::TIER_UNRANKED ? UIStyle::rankImage( AsciiString::TheEmptyString, 0 ) : UIStyle::tierImage( tier, side );
}

static std::set<Int> s_portraitsAsked;				///< the players this visit asked the server about
static UnsignedInt s_portraitAskedAt = 0;

/// another player's rank portrait.  NULL, a "?" well, until the server said what he is: he is asked about once a
/// visit, as he comes into sight, a few players a second
static const Image *playerPortrait( Int id, const AsciiString &nick )
{
	enum { ASK_PACE_MS = 250 };
	OnlinePlayerInfo info;
	OnlineGetPlayerInfo( nick, info );
	if (info.hasStats)
		return tierPortrait( UIStyle::playerTier( info ), AsciiString( "Random" ) );
	const UnsignedInt now = Clock_Milliseconds();
	if (now - s_portraitAskedAt >= ASK_PACE_MS && s_portraitsAsked.insert( id ).second)
	{
		s_portraitAskedAt = now;
		PSRequest req;
		req.requestType = PSRequest::PSREQUEST_READPLAYERSTATS;		// by id: an offline player is found too
		req.player.id = id;
		TheGameSpyPSMessageQueue->addRequest( req );
	}
	return NULL;
}

static void drawDot( Int left, Int middle, Color color )
{
	const Int radius = homePx( 5.0f );
	for (Int row = -radius; row <= radius; ++row)
	{
		const Int half = REAL_TO_INT( sqrtf( (Real)( radius * radius - row * row ) ) );
		TheDisplay->drawFillRect( left + radius - half, middle + row, 2 * half + 1, 1, color );
	}
}

/// the bar to the next rank and the two words under it: the tier and what the next one asks, or the ranked games
/// a player is still short of
static void drawRankTrack( const IRegion2D &pane, const OnlinePlayerInfo &info, UIStyle::RatingTier tier )
{
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const Int middle = homeIn( pane, 0, 151, 0, 0 ).lo.y;
	const IRegion2D track = homeIn( pane, 16, 130, 344, 134 );
	Real share = 0.0f;
	if (tier == UIStyle::TIER_UNRANKED)
	{
		if (info.games >= 0 && info.games < UIStyle::RANKED_GAMES)
		{
			UnicodeString games;
			games.format( TheGameText->fetch( "GUI:OnlineHubRankedGames" ), info.games, (Int)UIStyle::RANKED_GAMES );
			homeWords( games, hint, track.lo.x, middle, UIStyle::INK, HOME_LEFT, track.hi.x - track.lo.x );
			share = info.games / (Real)UIStyle::RANKED_GAMES;
		}
	}
	else
	{
		const Int width = homeWords( OnlineTierName( UIStyle::tierKey( tier ) ), hint, track.lo.x, middle, UIStyle::INK );
		share = 1.0f;
		if (info.hasElo && tier < UIStyle::TIER_GENERAL)
		{
			const UIStyle::RatingTier next = (UIStyle::RatingTier)( tier + 1 );
			const Real from = UIStyle::tierStart( tier, TRUE ), to = UIStyle::tierStart( next, TRUE );
			UnicodeString words;
			words.format( TheGameText->fetch( "GUI:OnlineHubNextRank" ), OnlineTierName( UIStyle::tierKey( next ) ).str(), REAL_TO_INT( to ),
				max( 1, REAL_TO_INT( to - info.elo + 0.5f ) ) );
			homeWords( words, hint, track.hi.x, middle, UIStyle::MUTED, HOME_RIGHT, track.hi.x - track.lo.x - width - homePx( 12.0f ) );
			share = to > from ? min( 1.0f, max( 0.0f, ( info.elo - from ) / ( to - from ) ) ) : 0.0f;
		}
	}
	const Int full = track.hi.x - track.lo.x;
	TheDisplay->drawFillRect( track.lo.x, track.lo.y, full, track.hi.y - track.lo.y, UIStyle::FRAME );
	TheDisplay->drawFillRect( track.lo.x, track.lo.y, REAL_TO_INT( full * share + 0.5f ), track.hi.y - track.lo.y, UIStyle::EDGE_LIT );
}

/// the last five ranked results, newest first, empty boxes for the ones not played yet
static void drawLastFive( const IRegion2D &pane )
{
	enum { CHIP_WIDTH = 24, CHIP_PITCH = 28, CHIPS_RIGHT = 344 };
	const Color won = GameMakeColor( 30, 92, 44, 255 ), lost = GameMakeColor( 120, 36, 30, 255 );
	OnlineHistory history;
	OnlineGetHistory( 0, ONLINE_HISTORY_QM, history );
	if (history.arrived)
		s_myHistory = history;
	const std::vector<OnlineHistoryRow> &rows = s_myHistory.rows;
	const Int results = (Int)rows.size();
	const Int first = CHIPS_RIGHT - CHIP_WIDTH - ( FORM_RESULTS - 1 ) * CHIP_PITCH;
	const Int left = homeIn( pane, 16, 0, 0, 0 ).lo.x;
	for (Int i = 0; i < FORM_RESULTS; ++i)
	{
		const Int x = first + i * CHIP_PITCH;
		const IRegion2D chip = homeIn( pane, (Real)x, 165, (Real)( x + CHIP_WIDTH ), 185 );
		if (i >= results)
		{
			homeEdge( chip, UIStyle::FRAME );
			continue;
		}
		homeFill( chip, rows[ i ].won ? won : lost );
		homeWords( UIStyle::capitals( TheGameText->fetch( rows[ i ].won ? "GUI:OnlineWinLetter" : "GUI:OnlineLossLetter" ) ),
			homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), ( chip.lo.x + chip.hi.x ) / 2, ( chip.lo.y + chip.hi.y ) / 2, UIStyle::INK, HOME_CENTRE );
	}
	const IRegion2D label = homeIn( pane, 16, 165, (Real)( first - 8 ), 185 );
	homeCapitals( TheGameText->fetch( "GUI:OnlineHubLast5" ), left, ( label.lo.y + label.hi.y ) / 2, UIStyle::MUTED, HOME_LEFT,
		label.hi.x - label.lo.x );
}

/// the local player: portrait, name, what he is at, ELO and ladder place, the way to the next rank, the last five.
/// A push button of the master, its press the player's card
static void drawMyCard( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D pane = homePaneBegin( window );
	homeBox( pane );
	UIStyle::menuRow( pane, UIStyle::ROW_LOCAL );
	if (UIStyle::keyStateOf( window, instData ) == UIStyle::KEY_HOVER)
		homeFill( pane, GameMakeColor( 255, 255, 255, 12 ) );
	if (TheGameSpyInfo == NULL)
		return;

	OnlinePlayerInfo answer;
	if (OnlineGetPlayerInfo( TheGameSpyInfo->getLocalName(), answer ))
		s_myInfo = answer;
	const OnlinePlayerInfo &info = s_myInfo;
	const UIStyle::RatingTier tier = UIStyle::playerTier( info );
	homePortrait( tierPortrait( tier, s_mySide ), homeIn( pane, 16, 16, 112, 112 ) );

	const IRegion2D text = homeIn( pane, 128, 0, 344, 0 );
	const Int room = text.hi.x - text.lo.x;
	homeWords( fromServer( TheGameSpyInfo->getLocalName() ), homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ), text.lo.x,
		homeIn( pane, 0, 30, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room, TRUE );

	UnicodeString presence = s_teamLine;
	if (s_cutOff)
		presence = TheGameText->fetch( "Buddy:Offline" );
	else if (presence.isEmpty() && inParty())
		presence.format( TheGameText->fetch( "GUI:OnlineHubPartyOf" ), partySize() );
	else if (presence.isEmpty())
		presence = TheGameText->fetch( "Buddy:Online" );
	const Int presenceMiddle = homeIn( pane, 0, 57, 0, 0 ).lo.y, dot = homePx( 18.0f );
	drawDot( text.lo.x + homePx( 1.0f ), presenceMiddle, s_cutOff ? UIStyle::MUTED : UIStyle::ACTIVE );
	homeWords( presence, homeFont( UIStyle::MENU_TEXT_HINT ), text.lo.x + dot, presenceMiddle, UIStyle::INK, HOME_LEFT, room - dot );

	const Int figureMiddle = homeIn( pane, 0, 94, 0, 0 ).lo.y;
	GameFont *figure = homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE );
	if (tier == UIStyle::TIER_UNRANKED)
		homeWords( OnlineTierName( UIStyle::tierKey( tier ) ), figure, text.lo.x, figureMiddle, UIStyle::INK, HOME_LEFT, room );
	else
	{
		const Int width = homeWords( UIStyle::ladderText( info.shown(), info.hasElo ), figure, text.lo.x, figureMiddle, UIStyle::INK );
		homeCapitals( TheGameText->fetch( "GUI:OnlineLadderShort" ), text.lo.x + width + homePx( 8.0f ), figureMiddle, UIStyle::MUTED );
		if (info.hasStats && info.rank > 0)
		{
			UnicodeString place;
			place.format( TheGameText->fetch( "GUI:OnlinePlaceValue" ), info.rank );
			homeWords( place, homeFont( UIStyle::MENU_TEXT_BODY ), text.hi.x, figureMiddle, UIStyle::INK, HOME_RIGHT );
		}
	}
	drawRankTrack( pane, info, tier );
	drawLastFive( pane );
}

static void lookAt( Int profile, const AsciiString &nick )
{
	SetLookAtPlayer( profile, nick );
	GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
}

static void pressSeat( Int seat )
{
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	if (hubBusy())
		return;
	if (seat < (Int)party.size())
		lookAt( party[ seat ].id, party[ seat ].nick );
	else
		GameSpyToggleOverlay( GSOVERLAY_BUDDY );		// a friend's INVITE there brings him in
}

static void pressLeaveParty( Int )
{
	DEBUG_LOG(("ONLINE PARTY leave pressed\n"));
	OnlineLeaveParty();
}

static void drawSeatBox( const IRegion2D &at, Bool hovered )
{
	homeFill( at, GameMakeColor( 10, 12, 20, hovered ? 230 : 160 ) );
	homeEdge( at, hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
}

/// the party of up to four Play vs AI takes, the local player gold, an empty seat a plus
static void drawParty( GameWindow *window, WinInstanceData *instData )
{
	enum { SEAT_TOP = 44, SEAT_GAP = 8, NAME_BELOW = 20 };
	const IRegion2D pane = homePaneBegin( window );
	homeBox( pane );
	if (TheGameSpyInfo == NULL)
		return;		// logOut tore it down, and the hub is still fading out
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	if (party.empty())
	{
		OnlinePartyMember alone;
		alone.id = TheGameSpyInfo->getLocalProfileID();
		alone.nick = TheGameSpyInfo->getLocalName();
		party.push_back( alone );
	}
	const Int members = (Int)party.size();
	const Bool leaveBox = TouchUI_enabled() && members >= 2;		// the head's key is too low for a finger: a box after the seats
	const Real right = homeUnits( pane.hi.x - pane.lo.x ) - 16;		// 344, less on a phone
	const Real pitch = ( right - 16 + SEAT_GAP ) / ( ONLINE_TEAM_SEATS + ( leaveBox ? 1 : 0 ) ), side = pitch - SEAT_GAP;

	const IRegion2D head = homeIn( pane, 16, 9, right, 35 );
	const Int middle = ( head.lo.y + head.hi.y ) / 2;
	const Int width = homeCapitals( TheGameText->fetch( "GUI:OnlineHubParty" ), head.lo.x, middle, UIStyle::ACTIVE );
	UnicodeString count;
	count.format( u"%d / %d", members, (Int)ONLINE_TEAM_SEATS );
	homeWords( count, homeFont( UIStyle::MENU_TEXT_HINT ), head.lo.x + width + homePx( 10.0f ), middle, UIStyle::INK );
	if (members >= 2 && !leaveBox)
		homeKey( window, homeIn( pane, right - 84, 9, right, 35 ), TheGameText->fetch( "GUI:OnlineHubLeaveParty" ), pressLeaveParty );

	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const Int nameMiddle = homeIn( pane, 0, SEAT_TOP + side + NAME_BELOW, 0, 0 ).lo.y, room = homePx( pitch - 4.0f );
	if (leaveBox)
	{
		const IRegion2D at = homeIn( pane, right - side, SEAT_TOP, right, SEAT_TOP + side );
		drawSeatBox( at, homeHovered( window, at ) );
		homeMark( at, HOME_MARK_NO, UIStyle::MUTED );
		homeWords( TheGameText->fetch( "GUI:OnlineHubLeaveParty" ), hint, ( at.lo.x + at.hi.x ) / 2, nameMiddle, UIStyle::MUTED, HOME_CENTRE, room );
		homeCell( window, at, pressLeaveParty );
	}
	for (Int seat = 0; seat < (Int)ONLINE_TEAM_SEATS; ++seat)
	{
		const Real left = 16 + seat * pitch;
		const IRegion2D at = homeIn( pane, left, SEAT_TOP, left + side, SEAT_TOP + side );
		const Int centre = ( at.lo.x + at.hi.x ) / 2;
		const Bool hovered = homeHovered( window, at );
		if (seat < members)
		{
			const OnlinePartyMember &member = party[ seat ];
			const Bool local = member.nick.compareNoCase( TheGameSpyInfo->getLocalName() ) == 0;
			homePortrait( local ? tierPortrait( UIStyle::playerTier( s_myInfo ), s_mySide ) : playerPortrait( member.id, member.nick ), at );
			homeEdge( at, hovered ? UIStyle::EDGE_LIT : local ? UIStyle::GOLD : UIStyle::FRAME );
			homeWords( fromServer( member.nick ), hint, centre, nameMiddle, local ? UIStyle::GOLD : UIStyle::INK, HOME_CENTRE, room, TRUE );
		}
		else
		{
			drawSeatBox( at, hovered );
			homeWords( UnicodeString( u"+" ), homeFont( UIStyle::MENU_TEXT_ROW_FIGURE ), centre, ( at.lo.y + at.hi.y ) / 2,
				hovered ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE );
			if (seat == members)
				homeWords( TheGameText->fetch( "GUI:FriendInvite" ), hint, centre, nameMiddle, UIStyle::MUTED, HOME_CENTRE, room );
		}
		homeCell( window, at, pressSeat, seat );
	}
}

/** The custom games games.watch sends (PEERRESPONSE_STAGINGROOM, as the lobby reads them), by the server's id: what
	* each plays and its seats, for the counts of the day's game.  Anything else is not the hub's. */
struct HubRoom
{
	AsciiString kind;
	Int players, maxPlayers;
	Bool staging;
};
static std::map<Int, HubRoom> s_rooms;

static void takeRoom( const PeerResponse &resp )
{
	if (resp.peerResponseType != PeerResponse::PEERRESPONSE_STAGINGROOM)
		return;
	const Int id = resp.stagingRoom.id;
	if (resp.stagingRoom.action == PEER_CLEAR)
		s_rooms.clear();
	else if (resp.stagingRoom.action == PEER_REMOVE)
		s_rooms.erase( id );
	else if (resp.stagingRoom.action == PEER_ADD || resp.stagingRoom.action == PEER_UPDATE)
	{
		HubRoom &room = s_rooms[ id ];
		room.kind = resp.stagingRoomKind.c_str();
		room.players = resp.stagingRoom.numPlayers;
		room.maxPlayers = resp.stagingRoom.maxPlayers;
		room.staging = resp.stagingRoom.isStaging;
	}
}

static Bool joinRoom( void );
static void hubLeave( UIStyle::OnlineTab to );

//-------------------------------------------------------------------------------------------------
// The friends, docked: what one can be answered or joined in first, the offline ones folded under their head.
// The friends box, with the messages and the ignored players, opens from the pane's head.
//-------------------------------------------------------------------------------------------------
static Int s_friendsFirst = 0;				///< the first line in sight
static Bool s_offlineOpen = FALSE;
static std::map<Int, UnsignedInt> s_partyAskedAt;		///< when each friend was last asked into the party

static void pressFriendsHead( Int )
{
	if (!hubBusy())
		GameSpyToggleOverlay( GSOVERLAY_BUDDY );
}

/// the friends box, writing to that friend, 0 for none
static void openFriendsBox( Int writeTo )
{
	if (!hubBusy())
		FriendsOpenBox( writeTo );
}

static void openFriendMenu( Int id )
{
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	if (!hubBusy())
		FriendsOpenMenu( id, mouse.x, mouse.y );
}

static void answerFriend( Int id, Bool accept )
{
	if (hubBusy())
		return;
	OnlineAnswerFriend( id, accept );
	TheGameSpyInfo->getBuddyRequestMap()->erase( id );
}

static void pressAccept( Int id )
{
	answerFriend( id, TRUE );
}

static void pressRefuse( Int id )
{
	answerFriend( id, FALSE );
}

static void pressInviteFriend( Int id )
{
	if (hubBusy())
		return;
	OnlineInviteFriend( id );
	s_partyAskedAt[ id ] = Clock_Milliseconds();
}

static void pressJoinGame( Int game )
{
	if (!hubBusy() && joinRoom())
		WOLLobbyMenuJoinOnEntry( game );
}

static void pressOffline( Int )
{
	s_offlineOpen = !s_offlineOpen;
}

static void scrollFriends( Int lines )
{
	s_friendsFirst = max( 0, s_friendsFirst + lines );		// the draw knows the last one
}

/// what a match plays, from the word the server sends with a friend in one
static UnicodeString matchWords( const AsciiString &kind )
{
	static const struct { const char *kind, *key; } NAMES[] = { { "quick", "GUI:OnlineQuickMatchLabel" }, { "ai", "GUI:OnlineHubVsAITitle" },
		{ "teamai", "GUI:OnlineHubVsAITitle" }, { "coop", "GUI:LobbyModeCoop" }, { "classic", "GUI:LobbyModeClassic" },
		{ "directstrike", "GUI:DirectStrikeLower" }, { "apocalypse", "GUI:ApocalypseLower" }, { "aod", "GUI:RandomMapAod" },
		{ "koth", "GUI:RandomMapKoth" }, { "deathmatch", "GUI:GameModeDeathmatch" }, { "oneflag", "GUI:Captain" }, { "nomad", "GUI:SmallMap" } };
	for (size_t i = 0; i < ARRAY_SIZE( NAMES ); ++i)
		if (kind == NAMES[ i ].kind)
			return TheGameText->fetch( NAMES[ i ].key );
	return UnicodeString::TheEmptyString;
}

static Bool inPartyWith( Int id )
{
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	for (size_t i = 0; i < party.size(); ++i)
		if (party[ i ].id == id)
			return TRUE;
	return FALSE;
}

/// a friend: portrait, name and room, and at the right the keys for what can be done or a word for what he is at
static void drawFriend( GameWindow *window, const IRegion2D &at, const OnlineFriend &row )
{
	enum { NAME_GAP = 10, LOCK = 14, INVITE_REST_MS = 30000 };		// the server takes one invite a friend in that long
	const Bool touch = TouchUI_enabled();
	const Real face = touch ? 44.0f : 28.0f, tall = touch ? 52.0f : 26.0f, wide = touch ? 100.0f : 84.0f, square = touch ? 52.0f : 30.0f;
	const Real width = homeUnits( at.hi.x - at.lo.x ), height = homeUnits( at.hi.y - at.lo.y ), top = ( height - tall ) / 2;
	const Int middle = ( at.lo.y + at.hi.y ) / 2, gap = homePx( 8.0f );
	if (homeHovered( window, at ))
		homeFill( at, GameMakeColor( 255, 255, 255, 16 ) );
	homeCell( window, at, openFriendsBox, row.id, openFriendMenu );
	homePortrait( playerPortrait( row.id, row.nick ), homeIn( at, 0, ( height - face ) / 2, face, ( height + face ) / 2 ) );

	const IRegion2D key = homeIn( at, width - wide, top, width, top + tall );
	Int right = at.hi.x;
	UnicodeString words;
	if (row.status == ONLINE_FRIEND_PENDING_IN)
	{
		const IRegion2D yes = homeIn( at, width - 2 * square - 4, top, width - square - 4, top + tall );
		const IRegion2D no = homeIn( at, width - square, top, width, top + tall );
		homeKey( window, yes, UnicodeString::TheEmptyString, pressAccept, row.id );
		homeMark( yes, HOME_MARK_YES, UIStyle::ACTIVE );
		homeKey( window, no, UnicodeString::TheEmptyString, pressRefuse, row.id );
		homeMark( no, HOME_MARK_NO, GameMakeColor( 240, 72, 60, 255 ) );
		right = yes.lo.x - gap;
	}
	else if (row.status == ONLINE_FRIEND_PENDING_OUT)
		words = TheGameText->fetch( "GUI:FriendRequestSent" );
	else if (row.presence == ONLINE_PRESENCE_MATCH)
		words = matchWords( row.kind );
	else if (row.presence == ONLINE_PRESENCE_ROOM)
	{
		// a room out of the list, a co-op mission's, is joined by its invite alone
		if (row.joinable && s_rooms.count( row.game ))
		{
			homeKey( window, key, TheGameText->fetch( "GUI:FriendJoin" ), pressJoinGame, row.game, s_controlsLive );
			right = key.lo.x - gap;
		}
		const Image *lock = row.locked ? TheMappedImageCollection->findImageByName( "Password" ) : NULL;
		if (lock)
		{
			const Int side = homePx( (Real)LOCK );
			TheDisplay->drawImage( lock, right - side, middle - side / 2, right, middle - side / 2 + side );
			right -= side + gap;
		}
	}
	else if (inPartyWith( row.id ))
		words = TheGameText->fetch( "GUI:OnlineHubParty" );
	else if (row.presence != ONLINE_PRESENCE_OFFLINE && FriendsPartySeatFor( row.id ))
	{
		const std::map<Int, UnsignedInt>::const_iterator asked = s_partyAskedAt.find( row.id );
		if (asked != s_partyAskedAt.end() && Clock_Milliseconds() - asked->second < INVITE_REST_MS)
			words = TheGameText->fetch( "GUI:FriendRequestSent" );
		else
		{
			homeKey( window, key, TheGameText->fetch( "GUI:FriendInvite" ), pressInviteFriend, row.id );
			right = key.lo.x - gap;
		}
	}

	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const Int left = at.lo.x + homePx( face + NAME_GAP );
	if (!words.isEmpty())
		right -= homeWords( words, hint, right, middle, UIStyle::MUTED, HOME_RIGHT, ( right - left ) / 2 ) + gap;
	const Color ink = row.presence == ONLINE_PRESENCE_OFFLINE && row.status == ONLINE_FRIEND_ACCEPTED ? UIStyle::MUTED : UIStyle::INK;
	const Int name = left + homeWords( fromServer( row.nick ), homeFont( UIStyle::MENU_TEXT_BODY ), left, middle, ink, HOME_LEFT, right - left, TRUE );
	static const Real LEAST_ROOM_NAME = 60.0f;		// under it a name is a stub and dots
	if (row.presence == ONLINE_PRESENCE_ROOM && right - name - gap > homePx( LEAST_ROOM_NAME ))
		homeWords( row.roomName, hint, name + gap, middle, UIStyle::MUTED, HOME_LEFT, right - name - gap, TRUE );
}

static void drawFriendsHead( GameWindow *window, const IRegion2D &at, const HomeFriendLine &line )
{
	static const char *const NAMES[ HOME_FRIEND_GROUPS ] = { "GUI:OnlineHubRequests", "GUI:InAMatch", "GUI:OnlineHubInRoom", "Buddy:Online",
		"Buddy:Offline" };
	const Int middle = ( at.lo.y + at.hi.y ) / 2;
	const Bool folds = line.group == HOME_OFFLINE, hovered = folds && homeHovered( window, at );
	UnicodeString count;
	count.format( u"%d", line.count );
	const Int width = homeCapitals( TheGameText->fetch( NAMES[ line.group ] ), at.lo.x, middle, hovered ? UIStyle::INK : UIStyle::MUTED );
	homeWords( count, homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), at.lo.x + width + homePx( 10.0f ), middle, UIStyle::INK );
	if (folds)
	{
		IRegion2D chevron = at;
		chevron.lo.x = at.hi.x - homePx( 18.0f );
		homeMark( chevron, s_offlineOpen ? HOME_MARK_OPEN : HOME_MARK_CLOSED, hovered ? UIStyle::INK : UIStyle::MUTED );
		homeCell( window, at, pressOffline );
	}
}

static Real friendLineHeight( const HomeFriendLine &line )
{
	const Bool touch = TouchUI_enabled();
	if (line.count == 0)
		return touch ? 62.0f : 34.0f;
	return touch && line.group == HOME_OFFLINE ? 52.0f : 26.0f;		// a head that is pressed takes a finger
}

/// the pane as tall as its lines, up to its window, then the wheel or a finger moves them
static void drawFriends( GameWindow *window, WinInstanceData *instData )
{
	enum { SIDE = 16, HEAD_TALL = 40, LIST_TOP = 43, FOOT = 12, LIST_GAP = 27, LEAST_GAP = 6, SENTENCE_TOP = 46, SENTENCE_LINE = 26,
		SENTENCE_GAP = 14, SENTENCE_LINES = 4 };
	const IRegion2D whole = homePaneBegin( window );
	const Real right = homeUnits( whole.hi.x - whole.lo.x ) - SIDE, tallest = homeUnits( whole.hi.y - whole.lo.y );
	const Real keyTall = s_cutOff ? 0.0f : TouchUI_enabled() ? 62.0f : 34.0f;

	std::vector<OnlineFriend> rows;
	std::vector<HomeFriendLine> lines;
	if (!s_cutOff)
		OnlineGetFriends( rows );
	homeFriendLines( rows, s_offlineOpen, lines );
	std::vector<UnicodeString> sentence;
	if (lines.empty())
		sentence = homeLines( TheGameText->fetch( s_cutOff ? "GUI:OnlineCannotReachServer" : "GUI:OnlineHubNoFriends" ),
			homeFont( UIStyle::MENU_TEXT_BODY ), homePx( right - SIDE ), SENTENCE_LINES );

	// the lines in sight: from the first the wheel left, as many as stand over the key
	Real bottom = lines.empty() ? (Real)( SENTENCE_TOP + SENTENCE_LINE * (Int)sentence.size() ) : (Real)LIST_TOP;
	const Real listFoot = tallest - FOOT - keyTall - LEAST_GAP;
	Real below = 0.0f;
	Int last = (Int)lines.size();		// the first line the list can start at and still end with its last one
	while (last > 0 && LIST_TOP + below + friendLineHeight( lines[ last - 1 ] ) <= listFoot)
		below += friendLineHeight( lines[ --last ] );
	s_friendsFirst = min( s_friendsFirst, last );
	size_t end = s_friendsFirst;
	while (end < lines.size() && bottom + friendLineHeight( lines[ end ] ) <= listFoot)
		bottom += friendLineHeight( lines[ end++ ] );

	const Real keyTop = min( bottom + ( lines.empty() ? SENTENCE_GAP : LIST_GAP ), tallest - FOOT - keyTall );
	const IRegion2D pane = homeIn( whole, 0, 0, right + SIDE, s_cutOff ? bottom + SENTENCE_GAP : keyTop + keyTall + FOOT );
	homeBox( pane );

	const IRegion2D head = homeIn( pane, 0, 0, right + SIDE, HEAD_TALL );
	const Int left = homeIn( pane, SIDE, 0, 0, 0 ).lo.x, middle = homeIn( pane, 0, 22, 0, 0 ).lo.y;
	const Bool hovered = !s_cutOff && homeHovered( window, head );
	const Int width = homeCapitals( TheGameText->fetch( "GUI:Friends" ), left, middle, hovered ? UIStyle::INK : UIStyle::ACTIVE );
	if (!s_cutOff)
		homeCell( window, head, pressFriendsHead );
	if (!lines.empty())
	{
		const Int edge = homeIn( pane, right, 0, 0, 0 ).lo.x;
		UnicodeString online;
		online.format( TheGameText->fetch( "GUI:FriendsOnline" ), OnlineCountFriendsOnline() );
		homeWords( online, homeFont( UIStyle::MENU_TEXT_HINT ), edge, middle, hovered ? UIStyle::INK : UIStyle::MUTED, HOME_RIGHT,
			edge - left - width - homePx( 12.0f ) );
	}

	for (size_t i = 0; i < sentence.size(); ++i)
		homeWords( sentence[ i ], homeFont( UIStyle::MENU_TEXT_BODY ), left,
			homeIn( pane, 0, SENTENCE_TOP + SENTENCE_LINE * ( i + 0.5f ), 0, 0 ).lo.y, UIStyle::MUTED );
	Real top = LIST_TOP;
	for (size_t i = s_friendsFirst; i < end; ++i)
	{
		const Real foot = top + friendLineHeight( lines[ i ] );
		const IRegion2D at = homeIn( pane, SIDE, top, right, foot );
		if (lines[ i ].count > 0)
			drawFriendsHead( window, at, lines[ i ] );
		else
			drawFriend( window, at, lines[ i ].row );
		top = foot;
	}
	if (last > 0)
		homeScrollBar( homeIn( pane, right + 6, LIST_TOP, right + 9, bottom ), s_friendsFirst, (Int)end, (Int)lines.size() );
	if (!s_cutOff)
	{
		UnicodeString add;
		add.format( u"+  %s", TheGameText->fetch( "GUI:AddFriend" ).str() );
		homeKey( window, homeIn( pane, SIDE, keyTop, right, keyTop + keyTall ), add, openFriendsBox, 0, TRUE, KEY_TEXT );
	}
}

/// a map's shown name: the map cache's, "Random" for a generated one, else its file's stem
static UnicodeString mapShownName( const AsciiString &path )
{
	AsciiString stem = path;
	const char *slash = strrchr( stem.str(), '\\' );
	stem = slash ? AsciiString( slash + 1 ) : stem;
	if (stem.isEmpty() || stem.startsWithNoCase( "rmg_" ))
		return TheGameText->fetch( "GUI:Random" );
	if (const MapMetaData *md = TheMapCache ? TheMapCache->findMap( path ) : NULL)
		return md->m_displayName;
	if (stem.endsWithNoCase( ".map" ))
		for (Int i = 0; i < 4; ++i)
			stem.removeLastChar();
	UnicodeString name;
	name.translate( stem );
	return name;
}

/// how long ago, in the coarsest unit that says it
static UnicodeString ageText( Int seconds )
{
	UnicodeString text;
	if (seconds < 3600)
		text.format( TheGameText->fetch( "GUI:OnlineHubAgoMinutes" ), max( 1, seconds / 60 ) );
	else if (seconds < 86400)
		text.format( TheGameText->fetch( "GUI:OnlineHubAgoHours" ), seconds / 3600 );
	else if (seconds < 2 * 86400)
		text = TheGameText->fetch( "GUI:OnlineHubYday" );
	else
		text.format( TheGameText->fetch( "GUI:OnlineHubAgoDays" ), seconds / 86400 );
	return text;
}

//-------------------------------------------------------------------------------------------------
// The account's own unit: its name, figures and last match over the foot of its stage, and the panel CHANGE UNIT
// opens there, the units of an army as their production cameos with a field for the name he gives his.
//-------------------------------------------------------------------------------------------------
enum { UNIT_SIDES = 3 };
static const struct { const char *units, *base, *army; } SIDES[ UNIT_SIDES ] =
{
	{ "America", "USA", "FactionAmerica" }, { "China", "China", "FactionChina" }, { "GLA", "GLA", "FactionGLA" },
};

static GameWindow *s_paneUnit = NULL;
static GameWindow *s_panelUnit = NULL;			///< over the stage while he picks
static GameWindow *s_entryUnitName = NULL;

static OnlineHistoryRow s_lastMatch;
static UnsignedInt s_lastMatchAt = 0;				///< when it ended, in time()'s seconds; 0 before the first
static UnsignedInt s_lastMatchSerial = 0;

struct PanelUnit
{
	AsciiString unit;
	const ThingTemplate *thing;
	OnlineUnitRecord record;
};
static std::vector<PanelUnit> s_panelUnits[ UNIT_SIDES ];
static Int s_panelSide = 0;
static AsciiString s_newUnit;								///< picked in the panel, his once it closes
static AsciiString s_pointedUnit;						///< under the pointer there
static UnsignedInt s_pointedAt = 0;
static ICoord2D s_openedUnder;							///< where the pointer was as the panel opened, until it moves

/// the army whose units a side's tab shows: the one picked for Quick Match on its own side, the plain one on the others
static const PlayerTemplate *armyOfSide( Int side )
{
	const PlayerTemplate *army = s_army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_army ) : NULL;
	return army && army->getBaseSide() == SIDES[ side ].base ? army
		: ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( SIDES[ side ].army ) );
}

static UnicodeString armyName( Int side )
{
	const PlayerTemplate *army = armyOfSide( side );
	if (army == NULL)		// a mod without it
		return UnicodeString::TheEmptyString;
	const char *shortKey = ScoreScreen_armyShortKey( army->getName().str() );
	return shortKey ? TheGameText->fetch( shortKey ) : army->getDisplayName();
}

static const ThingTemplate *unitTemplate( const AsciiString &unit )
{
	return TheThingFactory->findTemplate( unit, FALSE );
}

static Int unitSide( const AsciiString &unit )
{
	Int side = UNIT_SIDES - 1;
	while (side > 0 && !unitTemplate( unit )->getDefaultOwningSide().startsWith( SIDES[ side ].units ))
		--side;
	return side;
}

static Bool unitPanelOpen( void )
{
	return s_panelUnit && !s_panelUnit->winIsHidden();
}

/// the panel's parts on the screen: the armies' tabs, the field and Done over the cameos.  As tall as the units of
/// its longest army need, from the stage's foot up; a phone's fills the page
struct UnitPanel
{
	IRegion2D box, tabs[ UNIT_SIDES ], field, done, words;
	Int columns;
	Real cameosTop, cameoWidth, cameoHeight;
};
enum { PANEL_SIDE = 16, CAMEO_WIDTH = 89, CAMEO_HEIGHT = 71, CAMEO_GAP = 8 };

static UnitPanel unitPanel( void )
{
	enum { TAB_WIDTH = 160, GAP = 8, DONE_WIDTH = 140, WORDS = 32, ONE_ROW = 940, TOUCH_COLUMNS = 8 };
	const IRegion2D whole = homeWindowBox( s_panelUnit );
	const Bool touch = TouchUI_enabled();
	const Real width = homeUnits( whole.hi.x - whole.lo.x ), right = width - PANEL_SIDE, key = touch ? 70.0f : 40.0f;
	const Bool twoRows = width < ONE_ROW;
	const Real tab = twoRows ? ( right - PANEL_SIDE - ( UNIT_SIDES - 1 ) * GAP ) / UNIT_SIDES : (Real)TAB_WIDTH;

	UnitPanel panel;
	const Real run = right - PANEL_SIDE + CAMEO_GAP;
	panel.columns = touch ? (Int)TOUCH_COLUMNS : (Int)( run / ( CAMEO_WIDTH + CAMEO_GAP ) );
	panel.cameoWidth = touch ? run / TOUCH_COLUMNS - CAMEO_GAP : (Real)CAMEO_WIDTH;
	panel.cameoHeight = panel.cameoWidth * CAMEO_HEIGHT / CAMEO_WIDTH;
	size_t most = 0;
	for (Int side = 0; side < UNIT_SIDES; ++side)
		most = max( most, s_panelUnits[ side ].size() );
	const Int rows = ( (Int)most + panel.columns - 1 ) / panel.columns;
	const Real tall = 2 * PANEL_SIDE + key + ( twoRows ? key + GAP : 0.0f ) + WORDS + rows * ( panel.cameoHeight + CAMEO_GAP ) - CAMEO_GAP;
	panel.box = touch ? whole : homeIn( whole, 0, homeUnits( whole.hi.y - whole.lo.y ) - tall, width, homeUnits( whole.hi.y - whole.lo.y ) );

	for (Int side = 0; side < UNIT_SIDES; ++side)
	{
		const Real left = PANEL_SIDE + side * ( tab + GAP );
		panel.tabs[ side ] = homeIn( panel.box, left, PANEL_SIDE, left + tab, PANEL_SIDE + key );
	}
	const Real nameTop = PANEL_SIDE + ( twoRows ? key + GAP : 0.0f ), nameLeft = PANEL_SIDE + ( twoRows ? 0.0f : UNIT_SIDES * ( tab + GAP ) + GAP );
	panel.field = homeIn( panel.box, nameLeft, nameTop, right - DONE_WIDTH - GAP, nameTop + key );
	panel.done = homeIn( panel.box, right - DONE_WIDTH, nameTop, right, nameTop + key );
	panel.words = homeIn( panel.box, PANEL_SIDE, nameTop + key, right, nameTop + key + WORDS );
	panel.cameosTop = nameTop + key + WORDS;
	return panel;
}

static void closeChat( void );

static void openUnitPanel( Int )
{
	if (s_panelUnit == NULL || s_entryUnitName == NULL || hubBusy())
		return;
	closeChat();
	const OnlineUnits store;
	for (Int side = 0; side < UNIT_SIDES; ++side)
	{
		std::vector<AsciiString> units;
		if (const PlayerTemplate *army = armyOfSide( side ))
			OnlineUnitsOfArmy( army, units );
		s_panelUnits[ side ].clear();
		for (size_t i = 0; i < units.size(); ++i)
		{
			PanelUnit row;
			row.unit = units[ i ];
			row.thing = unitTemplate( row.unit );
			row.record = store.getRecord( row.unit );
			s_panelUnits[ side ].push_back( row );
		}
	}
	s_panelSide = unitSide( s_unit );
	s_newUnit = s_unit;
	s_pointedUnit.clear();
	s_openedUnder = TheMouse->getMouseStatus()->pos;
	s_panelUnit->winHide( FALSE );
	s_panelUnit->winBringToTop();
	homeEntry( s_entryUnitName, unitPanel().field, TheGameText->fetch( "GUI:SPName" ), ONLINE_UNIT_NAME_MOST );
	GadgetTextEntrySetText( s_entryUnitName, s_unitName );
	s_entryUnitName->winHide( FALSE );
	s_entryUnitName->winBringToTop();
	TheWindowManager->winSetFocus( parentWOLWelcome );		// Esc is the page's
	DEBUG_LOG(("ONLINE UNIT panel unit=%s side=%s units=%d\n", s_unit.str(), SIDES[ s_panelSide ].units, (Int)s_panelUnits[ s_panelSide ].size()));
}

/// Done keeps what stands there; any other way out keeps it once something changed
static void closeUnitPanel( Bool done )
{
	if (!unitPanelOpen())
		return;
	const UnicodeString name = GadgetTextEntryGetText( s_entryUnitName );
	if (signedIn() && ( done || s_newUnit != s_unit || name.compare( s_unitName ) != 0 ))
	{
		OnlineUnits().setPicked( s_newUnit, name );
		DEBUG_LOG(("ONLINE UNIT picked=%s\n", s_newUnit.str()));
	}
	s_panelUnit->winHide( TRUE );
	s_entryUnitName->winHide( TRUE );
	TheWindowManager->winSetFocus( parentWOLWelcome );
	readUnit();
}

static void pressUnitPanelDone( Int )
{
	closeUnitPanel( TRUE );
}

static void pressBesideUnitPanel( Int )
{
	closeUnitPanel( FALSE );
}

static void pressUnitSide( Int side )
{
	s_panelSide = side;
}

/// the name belongs to the unit he gave it: another one starts without, unless he has just typed one for it
static void pressUnit( Int index )
{
	if (index >= (Int)s_panelUnits[ s_panelSide ].size())
		return;
	const AsciiString unit = s_panelUnits[ s_panelSide ][ index ].unit;
	const UnicodeString typed = GadgetTextEntryGetText( s_entryUnitName );
	if (unit == s_unit && typed.isEmpty())
		GadgetTextEntrySetText( s_entryUnitName, s_unitName );
	else if (unit != s_unit && typed.compare( s_unitName ) == 0)
		GadgetTextEntrySetText( s_entryUnitName, UnicodeString::TheEmptyString );
	s_newUnit = unit;
}

static UnicodeString builtLost( Int built, Int lost )
{
	UnicodeString words;
	words.format( TheGameText->fetch( "GUI:OnlineHubBuiltLost" ), built, lost );
	return words;
}

/// what opens over the home stands on a darker card, for muted words over snow at noon, a phone's over the home's
/// other panes; a click on it reaches nothing under it
static void drawPanelGround( GameWindow *window, const IRegion2D &box )
{
	enum { DARKER = 90, OVER_PANES = 225 };
	homeBox( box );
	homeFill( box, GameMakeColor( 0, 0, 0, TouchUI_enabled() ? OVER_PANES : DARKER ) );
	homeCell( window, box, NULL );
}

static void drawUnitPanel( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D whole = homePaneBegin( window );
	const UnitPanel panel = unitPanel();
	homeCell( window, whole, pressBesideUnitPanel );
	drawPanelGround( window, panel.box );
	for (Int side = 0; side < UNIT_SIDES; ++side)
		if (!s_panelUnits[ side ].empty())
			homeTab( window, panel.tabs[ side ], armyName( side ), side == s_panelSide, pressUnitSide, side );
	homeKey( window, panel.done, UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubUnitDone" ) ), pressUnitPanelDone, 0, TRUE, KEY_TEXT );

	// the pointer left where it pressed CHANGE UNIT points at nothing until it moves
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const Bool moved = mouse.x != s_openedUnder.x || mouse.y != s_openedUnder.y;
	if (moved)
		s_openedUnder.x = s_openedUnder.y = -1;
	const std::vector<PanelUnit> &units = s_panelUnits[ s_panelSide ];
	const PanelUnit *shown = NULL;
	AsciiString pointed;
	for (size_t i = 0; i < units.size(); ++i)
	{
		const Real left = PANEL_SIDE + (Int)i % panel.columns * ( panel.cameoWidth + CAMEO_GAP );
		const Real top = panel.cameosTop + (Int)i / panel.columns * ( panel.cameoHeight + CAMEO_GAP );
		const Real right = left + panel.cameoWidth, foot = top + panel.cameoHeight;
		const IRegion2D at = homeIn( panel.box, left, top, right, foot );
		const Bool picked = units[ i ].unit == s_newUnit, hovered = moved && homeHovered( window, at );
		homePortrait( units[ i ].thing->getButtonImage(), at );
		homeEdge( at, picked ? UIStyle::ACTIVE : hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		if (picked)
			homeEdge( homeIn( panel.box, left + 1, top + 1, right - 1, foot - 1 ), UIStyle::ACTIVE );
		homeCell( window, at, pressUnit, (Int)i );
		if (hovered)
			pointed = units[ i ].unit;
		if (hovered || ( picked && shown == NULL ))
			shown = &units[ i ];
	}
	if (pointed != s_pointedUnit)
	{
		s_pointedUnit = pointed;
		s_pointedAt = Clock_Milliseconds();
	}
	if (shown == NULL)
		return;
	const Int middle = ( panel.words.lo.y + panel.words.hi.y ) / 2;
	Int room = panel.words.hi.x - panel.words.lo.x;
	if (shown->record.games > 0)
		room -= homeWords( builtLost( shown->record.built, shown->record.lost ), homeFont( UIStyle::MENU_TEXT_HINT ), panel.words.hi.x, middle,
			UIStyle::MUTED, HOME_RIGHT ) + homePx( 12.0f );
	homeWords( shown->thing->getDisplayName(), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), panel.words.lo.x, middle, UIStyle::INK, HOME_LEFT,
		room );
}

/// what the unit is under the name he gave it: its own name and its army, the army alone without one
static UnicodeString unitLine( void )
{
	const UnicodeString army = armyName( unitSide( s_unit ) );
	return s_unitName.isEmpty() ? army : joined( unitTemplate( s_unit )->getDisplayName(), army );
}

static UnicodeString unitTitle( void )
{
	return s_unitName.isEmpty() ? unitTemplate( s_unit )->getDisplayName() : s_unitName;
}

/// a phone shows no stage: the unit is a card, and all of it opens the panel
static void drawUnitCard( GameWindow *window, const IRegion2D &pane )
{
	homeBox( pane );
	homePortrait( unitTemplate( s_unit )->getButtonImage(), homeIn( pane, 16, 18, 16 + CAMEO_WIDTH, 18 + CAMEO_HEIGHT ) );
	const IRegion2D text = homeIn( pane, 121, 31, 318, 77 );
	const Int room = text.hi.x - text.lo.x;
	homeWords( unitTitle(), homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ), text.lo.x, text.lo.y, UIStyle::INK, HOME_LEFT, room,
		!s_unitName.isEmpty() );
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	homeWords( unitLine(), hint, text.lo.x, ( text.lo.y + text.hi.y ) / 2, UIStyle::MUTED, HOME_LEFT, room );
	homeWords( s_unitRecord.games > 0 ? builtLost( s_unitRecord.built, s_unitRecord.lost ) : TheGameText->fetch( "GUI:OnlineHubPickUnit" ), hint,
		text.lo.x, text.hi.y, UIStyle::INK, HOME_LEFT, room );
	homeMark( homeIn( pane, 326, 0, 344, 107 ), HOME_MARK_CLOSED, UIStyle::MUTED );
	if (!s_cutOff)
		homeCell( window, pane, openUnitPanel );
}

/// how the last match went: the result and what it moved, against whom and where, and what the unit did in it
static void drawLastMatch( const IRegion2D &pane, Real left, Real right, Real headAt, Real resultAt )
{
	enum { SAME_MATCH_SECONDS = 300 };		// this computer's clock and the site's name the end of one match that far apart
	if (s_lastMatchAt == 0)
		return;
	const IRegion2D row = homeIn( pane, left, headAt, right, resultAt );
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT ), *result = homeFont( UIStyle::MENU_TEXT_BODY, TRUE );
	homeCapitals( TheGameText->fetch( "GUI:OnlineHubLastMatch" ), row.lo.x, row.lo.y, UIStyle::MUTED );
	homeWords( ageText( max( 0, (Int)( (UnsignedInt)time( NULL ) - s_lastMatchAt ) ) ), hint, row.hi.x, row.lo.y, UIStyle::MUTED, HOME_RIGHT );

	Int x = row.lo.x, end = row.hi.x;
	x += homeWords( TheGameText->fetch( s_lastMatch.won ? "GUI:Victory" : "GUI:Defeat" ), result, x, row.hi.y, UIStyle::INK ) + homePx( 10.0f );
	if (s_lastMatch.hasElo && s_lastMatch.change != 0.0f)		// against the computer another rating moves, on another scale
		x += homeWords( UIStyle::ladderText( s_lastMatch.change, TRUE, TRUE ), result, x, row.hi.y,
			s_lastMatch.change > 0.0f ? UIStyle::EDGE_LIT : UIStyle::MUTED ) + homePx( 16.0f );
	if (abs( (Int)( s_unitRecord.lastAt - s_lastMatchAt ) ) < SAME_MATCH_SECONDS)
		end -= homeWords( builtLost( s_unitRecord.lastBuilt, s_unitRecord.lastLost ), hint, end, row.hi.y, UIStyle::INK, HOME_RIGHT ) + homePx( 12.0f );
	const UnicodeString map = mapShownName( s_lastMatch.map );
	const UnicodeString opponent = s_lastMatch.ai ? TheGameText->fetch( "GUI:OnlineHubVsAITitle" ) : fromServer( s_lastMatch.opponent );
	homeWords( opponent.isEmpty() ? map : joined( opponent, map ), hint, x, row.hi.y, UIStyle::MUTED, HOME_LEFT, max( 1, end - x ) );
}

static void drawUnit( GameWindow *window, WinInstanceData *instData )
{
	enum { LEFT = 12, KEY_TOP = 212, KEY_RIGHT = 224, KEY_FOOT = 250, BESIDE = 340, FIGURES_WIDE = 504, FIGURE_PITCH = 132 };
	static const struct Middles { Real name, line, heads, values, rule, lastHead, last; } BESIDE_NAME = { 142, 180, 134, 162, 189, 209, 238 },
		UNDER_NAME = { 32, 67, 99, 125, 143, 160, 186 };
	static const Int NAME_SIZES[] = { UIStyle::MENU_TEXT_TITLE, 32, UIStyle::MENU_TEXT_BOX_TITLE };		// a long name steps down before it is cut
	const IRegion2D pane = homePaneBegin( window );
	if (s_unit.isEmpty())
		return;
	if (TouchUI_enabled())
	{
		drawUnitCard( window, pane );
		return;
	}
	const Bool narrow = homeNarrow();
	const Middles &at = narrow ? UNDER_NAME : BESIDE_NAME;
	const Real most = homeUnits( pane.hi.x - pane.lo.x ) - LEFT;
	const Real left = narrow ? (Real)LEFT : (Real)BESIDE, right = min( most, left + FIGURES_WIDE );
	const Int x = homeIn( pane, LEFT, 0, 0, 0 ).lo.x;
	const Int room = homeIn( pane, narrow ? most : left - 2 * LEFT, 0, 0, 0 ).lo.x - x;

	const UnicodeString title = unitTitle();
	size_t size = 0;
	while (size + 1 < ARRAY_SIZE( NAME_SIZES ) && homeWidth( title, homeFont( NAME_SIZES[ size ], TRUE ) ) > room)
		++size;
	homeWords( title, homeFont( NAME_SIZES[ size ], TRUE ), x, homeIn( pane, 0, at.name, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room,
		!s_unitName.isEmpty() );
	GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY );
	homeWords( unitLine(), body, x, homeIn( pane, 0, at.line, 0, 0 ).lo.y, UIStyle::MUTED, HOME_LEFT, room );
	const IRegion2D key = homeIn( pane, LEFT, KEY_TOP, KEY_RIGHT, KEY_FOOT );
	const Bool fresh = !s_unitPicked && s_unitRecord.games == 0;
	homeKey( window, key, UIStyle::capitals( TheGameText->fetch( fresh ? "GUI:OnlineHubPickUnit" : "GUI:OnlineHubChangeUnit" ) ), openUnitPanel, 0,
		!s_cutOff, KEY_TEXT );

	if (s_unitRecord.games == 0)
	{
		const Int beside = narrow ? x : key.hi.x + homePx( 20.0f );
		homeWords( TheGameText->fetch( "GUI:OnlineHubUnitFresh" ), body, beside, narrow ? homeIn( pane, 0, at.values, 0, 0 ).lo.y : ( key.lo.y + key.hi.y ) / 2,
			UIStyle::MUTED, HOME_LEFT, homeIn( pane, most, 0, 0, 0 ).lo.x - beside );
		return;
	}
	const char *const heads[] = { "GUI:SummaryUnitsBuilt", "GUI:SummaryLost", "GUI:OnlineGamesLabel", "GUI:OnlineWinRateLabel" };
	const Int values[] = { s_unitRecord.built, s_unitRecord.lost, s_unitRecord.games, 100 * s_unitRecord.wins / s_unitRecord.games };
	const Real pitch = FIGURE_PITCH * ( right - left ) / FIGURES_WIDE;
	for (size_t i = 0; i < ARRAY_SIZE( heads ); ++i)
	{
		const IRegion2D figure = homeIn( pane, left + i * pitch, at.heads, left + ( i + 1 ) * pitch - CAMEO_GAP, at.values );
		UnicodeString value;
		value.format( i + 1 < ARRAY_SIZE( heads ) ? u"%d" : u"%d%%", values[ i ] );
		homeCapitals( TheGameText->fetch( heads[ i ] ), figure.lo.x, figure.lo.y, UIStyle::MUTED, HOME_LEFT, figure.hi.x - figure.lo.x );
		homeWords( value, homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ), figure.lo.x, figure.hi.y, UIStyle::INK );
	}
	if (s_lastMatchAt != 0)
	{
		IRegion2D rule = homeIn( pane, left, at.rule, right, at.rule );
		rule.hi.y += homePx( 1.0f );
		homeFill( rule, UIStyle::withAlpha( UIStyle::MUTED, 90 ) );
		drawLastMatch( pane, left, right, at.lastHead, at.last );
	}
}

/// a unit the stage has no art for leaves the panel
static void dropPanelUnit( const AsciiString &unit )
{
	for (Int side = 0; side < UNIT_SIDES; ++side)
		for (size_t i = s_panelUnits[ side ].size(); i-- > 0; )
			if (s_panelUnits[ side ][ i ].unit == unit)
				s_panelUnits[ side ].erase( s_panelUnits[ side ].begin() + i );
	if (s_newUnit == unit)
		s_newUnit = s_unit;
	s_pointedUnit.clear();
}

/// the last match as its answer comes in, and on the stage the unit under the pointer once it rests there, else the
/// picked one
static void updateUnit( void )
{
	enum { REST_MS = 150 };
	const UnsignedInt serial = OnlineGetHistorySerial( 0, ONLINE_HISTORY_ALL );
	OnlineHistory history;
	if (!s_cutOff && serial != s_lastMatchSerial && OnlineGetHistory( 0, ONLINE_HISTORY_ALL, history ) == ONLINE_LADDER_READY)
	{
		s_lastMatchSerial = serial;
		if (!history.rows.empty())
		{
			s_lastMatch = history.rows[ 0 ];
			s_lastMatchAt = (UnsignedInt)time( NULL ) - s_lastMatch.age;
		}
	}
	if (TouchUI_enabled() || s_unit.isEmpty() || ( unitPanelOpen() && Clock_Milliseconds() - s_pointedAt < REST_MS ))
		return;
	const AsciiString unit = !unitPanelOpen() ? s_unit : s_pointedUnit.isNotEmpty() ? s_pointedUnit : s_newUnit;
	if (unit != s_stageUnit && !showOnStage( unit ))
		dropPanelUnit( unit );
}

//-------------------------------------------------------------------------------------------------
// The right column: two cards at most, a match to go back to before all others, then the server's notice, the
// game of the day and the ladder's first five.
//-------------------------------------------------------------------------------------------------
enum HomeCard { CARD_REJOIN, CARD_TODAY, CARD_NOTICE, CARD_LADDER, HOME_CARDS };		///< in the order they stand
enum { NOTICE_LINES = 8, NOTICE_LINE = 24, LADDER_ROW = 32, CARD_WIDTH = 400, CARD_GAP = 12 };

static GameModeCard gameOfTheDay( void )
{
	enum { SECONDS_PER_DAY = 86400 };
	return GameModeOfDay( (Int)( time( NULL ) / SECONDS_PER_DAY ) );
}

static void pressGameOfTheDay( Int mode )
{
	if (!hubBusy() && joinRoom())
		WOLLobbyMenuHostOnEntry( mode );
}

static void pressLadder( Int )
{
	if (!hubBusy())
		hubLeave( UIStyle::ONLINE_TAB_LADDER );
}

/// the server's notice, its words empty while it has none
struct HomeNotice
{
	UnicodeString words, until;
	Bool maintenance;
};

static HomeNotice homeNotice( void )
{
	HomeNotice out;
	out.maintenance = FALSE;
	OnlineNotice notice;
	if (!OnlineGetNotice( notice ))
		return out;
	out.maintenance = notice.maintenance;
	WideChar words[ 1024 ];
	WideCharFromUtf8( OnlineNoticeWords( notice, TheGlobalData->m_textLanguage ).str(), words, ARRAY_SIZE( words ) );
	out.words = words;
	if (out.words.isEmpty())
		out.words = TheGameText->fetch( "GUI:OnlineNoticeMaintenanceWords" );
	const UnicodeString when = OnlineUntilText( notice.until );
	if (!when.isEmpty())
		out.until.format( TheGameText->fetch( notice.maintenance ? "GUI:OnlineNoticeBack" : "GUI:OnlineNoticeUntil" ), when.str() );
	return out;
}

static const std::vector<UnicodeString> &noticeLines( const UnicodeString &words )
{
	return homeLines( words, homeFont( UIStyle::MENU_TEXT_BODY ), homePx( (Real)( CARD_WIDTH - 32 ) ), NOTICE_LINES );
}

static Bool ladderTop( std::vector<OnlineLadderRow> &rows )
{
	Int offset = 0;
	OnlineLadderRow me;
	Bool hasMe = FALSE;
	return OnlineGetLadder( offset, rows, me, hasMe ) == ONLINE_LADDER_READY && offset == 0 && !rows.empty();
}

/// a card's height at 1080, 0 when it has nothing to say
static Int cardHeight( HomeCard card )
{
	switch (card)
	{
		case CARD_REJOIN:
			return !s_rejoinOffered ? 0 : TouchUI_enabled() ? 240 : 214;
		case CARD_TODAY:
			return 277;
		case CARD_NOTICE:
		{
			const HomeNotice notice = homeNotice();
			return notice.words.isEmpty() ? 0 : 64 + NOTICE_LINE * (Int)noticeLines( notice.words ).size();
		}
		case CARD_LADDER:
		{
			std::vector<OnlineLadderRow> rows;
			return ladderTop( rows ) ? 44 + LADDER_ROW * min( (Int)rows.size(), (Int)LADDER_ROWS ) + 8 : 0;
		}
	}
	return 0;
}

static void drawRejoinCard( const IRegion2D &at )
{
	enum { SECONDS_PER_MINUTE = 60, NOTE_LINES = 3, NOTE_LINE = 20 };
	OnlineRejoinable offer;
	if (!OnlineGetRejoinable( offer ))
		return;
	const IRegion2D text = homeIn( at, 128, 0, 384, 0 );
	const Int room = text.hi.x - text.lo.x;
	homeCapitals( TheGameText->fetch( "GUI:OnlineRejoinTitle" ), homeIn( at, 16, 0, 0, 0 ).lo.x, homeIn( at, 0, 22, 0, 0 ).lo.y, UIStyle::ACTIVE,
		HOME_LEFT, homePx( (Real)( CARD_WIDTH - 32 ) ) );
	static const Image *preview = NULL;
	static UnsignedInt previewOf = 0;		// the offer it was read for: a search of the files
	if (offer.serial != previewOf)
	{
		previewOf = offer.serial;
		preview = offer.map.isEmpty() ? NULL : getMapPreviewImage( offer.map );
	}
	homePortrait( preview, homeIn( at, 16, 44, 112, 140 ) );
	homeWords( mapShownName( offer.map ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), text.lo.x, homeIn( at, 0, 59, 0, 0 ).lo.y, UIStyle::INK,
		HOME_LEFT, room );
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	if (!s_rejoinNote.isEmpty())
	{
		const std::vector<UnicodeString> &lines = homeLines( s_rejoinNote, hint, room, NOTE_LINES );
		for (size_t i = 0; i < lines.size(); ++i)
			homeWords( lines[ i ], hint, text.lo.x, homeIn( at, 0, (Real)( 84 + NOTE_LINE * (Int)i ), 0, 0 ).lo.y, UIStyle::INK );
		return;
	}
	homeWords( TheGameText->fetch( offer.ranked ? "GUI:OnlineHubQuickMatchLead" : "GUI:OnlineRejoinCustom" ), hint, text.lo.x,
		homeIn( at, 0, 90, 0, 0 ).lo.y, UIStyle::MUTED, HOME_LEFT, room );
	UnicodeString elapsed;
	elapsed.format( TheGameText->fetch( "GUI:OnlineRejoinElapsed" ), offer.elapsedSeconds / SECONDS_PER_MINUTE,
		offer.elapsedSeconds % SECONDS_PER_MINUTE );
	homeWords( elapsed, hint, text.lo.x, homeIn( at, 0, 116, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );
}

static void drawTodayCard( GameWindow *pane, const IRegion2D &at )
{
	enum { PICTURE = 225, FACT_LINES = 2, FACT_LINE = 20 };
	const GameModeCard game = gameOfTheDay();
	const IRegion2D picture = homeIn( at, 0, 0, CARD_WIDTH, PICTURE );
	DrawGameModePicture( game.mode, picture );
	homeFade( homeIn( at, 0, 0, CARD_WIDTH, 48 ), 170, 0, FALSE );
	homeFade( homeIn( at, 0, 100, CARD_WIDTH, PICTURE ), 0, 220, FALSE );
	homeEdge( at, UIStyle::FRAME );

	const IRegion2D text = homeIn( at, 16, 0, CARD_WIDTH - 16, 0 );
	const Int room = text.hi.x - text.lo.x;
	homeCapitals( TheGameText->fetch( "GUI:OnlineHubToday" ), text.lo.x, homeIn( at, 0, 20, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const std::vector<UnicodeString> &fact = homeLines( TheGameText->fetch( game.lineKey ), hint, room, FACT_LINES );
	const Int first = 205 - FACT_LINE * ( (Int)fact.size() - 1 );
	for (size_t i = 0; i < fact.size(); ++i)
		homeWords( fact[ i ], hint, text.lo.x, homeIn( at, 0, (Real)( first + FACT_LINE * (Int)i ), 0, 0 ).lo.y, UIStyle::INK );
	homeWords( UIStyle::capitals( TheGameText->fetch( game.nameKey ) ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), text.lo.x,
		homeIn( at, 0, (Real)( first - 28 ), 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );

	Int players = 0, open = 0;
	for (std::map<Int, HubRoom>::const_iterator it = s_rooms.begin(); it != s_rooms.end(); ++it)
	{
		if (it->second.kind != game.kind)
			continue;
		players += it->second.players;
		if (it->second.staging && it->second.players < it->second.maxPlayers)
			++open;
	}
	UnicodeString counts;
	counts.format( TheGameText->fetch( "GUI:OnlineHubTodayCounts" ), players, open );
	const IRegion2D key = TouchUI_enabled() ? homeIn( at, 264, 229, 396, 273 ) : homeIn( at, 284, 235, 388, 267 );
	homeWords( counts, hint, text.lo.x, ( key.lo.y + key.hi.y ) / 2, UIStyle::INK, HOME_LEFT, key.lo.x - text.lo.x - homePx( 12.0f ) );
	homeKey( pane, key, UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubPlay" ) ), pressGameOfTheDay, game.mode, s_controlsLive );
}

static void drawNoticeCard( const IRegion2D &at )
{
	const HomeNotice notice = homeNotice();
	const IRegion2D text = homeIn( at, 16, 0, CARD_WIDTH - 16, 0 );
	const Int middle = homeIn( at, 0, 22, 0, 0 ).lo.y;
	const Int width = homeCapitals( TheGameText->fetch( notice.maintenance ? "GUI:OnlineNoticeMaintenance" : "GUI:OnlineNoticeInfo" ), text.lo.x,
		middle, UIStyle::ACTIVE );
	homeWords( notice.until, homeFont( UIStyle::MENU_TEXT_HINT ), text.hi.x, middle, UIStyle::MUTED, HOME_RIGHT,
		text.hi.x - text.lo.x - width - homePx( 12.0f ) );
	const std::vector<UnicodeString> &lines = noticeLines( notice.words );
	for (size_t i = 0; i < lines.size(); ++i)
		homeWords( lines[ i ], homeFont( UIStyle::MENU_TEXT_BODY ), text.lo.x, homeIn( at, 0, (Real)( 56 + NOTICE_LINE * (Int)i ), 0, 0 ).lo.y,
			UIStyle::INK );
}

/// place, rank portrait, name, ELO; the whole card is the way to the Ladder tab
static void drawLadderCard( GameWindow *pane, const IRegion2D &at )
{
	std::vector<OnlineLadderRow> rows;
	if (!ladderTop( rows ))
		return;
	if (homeHovered( pane, at ))
	{
		homeFill( at, GameMakeColor( 255, 255, 255, 12 ) );
		homeEdge( at, UIStyle::EDGE_LIT );
	}
	homeCell( pane, at, pressLadder );
	const IRegion2D text = homeIn( at, 16, 0, CARD_WIDTH - 16, 0 );
	homeCapitals( TheGameText->fetch( "GUI:OnlineHubLadderTop" ), text.lo.x, homeIn( at, 0, 22, 0, 0 ).lo.y, UIStyle::ACTIVE, HOME_LEFT,
		text.hi.x - text.lo.x );
	GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY );
	const Int count = min( (Int)rows.size(), (Int)LADDER_ROWS );
	for (Int r = 0; r < count; ++r)
	{
		const OnlineLadderRow &row = rows[ r ];
		const Real top = (Real)( 44 + LADDER_ROW * r );
		const IRegion2D portrait = homeIn( at, 46, top + 3, 72, top + 29 );
		const Int middle = ( portrait.lo.y + portrait.hi.y ) / 2;
		OnlinePlayerInfo info;
		info.hasRating = row.hasRating;
		info.hasElo = row.hasElo;
		info.elo = row.elo;
		info.exactRating = row.exactRating;
		info.tier = row.tier;
		info.games = row.wins + row.losses;
		UnicodeString place;
		place.format( u"%d", row.rank > 0 ? row.rank : r + 1 );
		homeWords( place, body, text.lo.x, middle, UIStyle::MUTED );
		homePortrait( UIStyle::tierImage( UIStyle::playerTier( info ), AsciiString( "Random" ) ), portrait );
		const Int elo = row.hasRating ? homeWords( UIStyle::ladderText( row.shown(), row.hasElo ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ),
			text.hi.x, middle, UIStyle::INK, HOME_RIGHT ) : 0;
		const Int name = portrait.hi.x + homePx( 12.0f );
		homeWords( fromServer( row.nick ), body, name, middle, UIStyle::INK, HOME_LEFT, text.hi.x - elo - homePx( 12.0f ) - name, TRUE );
	}
}

static void drawRight( GameWindow *window, WinInstanceData *instData )
{
	enum { MOST_CARDS = 2, STATUS_LINES = 3, STATUS_LINE = 20 };
	const IRegion2D pane = homePaneBegin( window );
	const Real foot = homeUnits( pane.hi.y - pane.lo.y );

	// why the last PLAY did not start, or the wait for its answer, over the keys
	const UnicodeString &status = !s_aiRefusal.isEmpty() ? s_aiRefusal : s_aiWaitLine;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const std::vector<UnicodeString> &lines = homeLines( status, hint, pane.hi.x - pane.lo.x, STATUS_LINES );
	const Real statusTop = foot - STATUS_LINE * (Real)lines.size();
	for (size_t i = 0; i < lines.size(); ++i)
		homeWords( lines[ i ], hint, pane.lo.x, homeIn( pane, 0, statusTop + STATUS_LINE * ( i + 0.5f ), 0, 0 ).lo.y, UIStyle::INK );

	static const HomeCard byWeight[ HOME_CARDS ] = { CARD_REJOIN, CARD_NOTICE, CARD_TODAY, CARD_LADDER };
	Bool shown[ HOME_CARDS ] = { FALSE };
	for (Int i = 0, count = 0; i < HOME_CARDS && count < MOST_CARDS; ++i)
	{
		shown[ byWeight[ i ] ] = cardHeight( byWeight[ i ] ) > 0;
		count += shown[ byWeight[ i ] ];
	}
	Int top = 0;
	for (Int i = 0; i < HOME_CARDS; ++i)
	{
		const HomeCard card = (HomeCard)i;
		const Int height = shown[ card ] ? cardHeight( card ) : 0;
		if (height == 0 || top + height > statusTop)
			continue;
		const IRegion2D at = homeIn( pane, 0, (Real)top, CARD_WIDTH, (Real)( top + height ) );
		homeBox( at );
		switch (card)
		{
			case CARD_REJOIN:	drawRejoinCard( at ); break;
			case CARD_TODAY:	drawTodayCard( window, at ); break;
			case CARD_NOTICE:	drawNoticeCard( at ); break;
			case CARD_LADDER:	drawLadderCard( window, at ); break;
		}
		top += height + CARD_GAP;
	}
}

/// a match.refused code in words
static UnicodeString rejoinRefusalText( const AsciiString &code )
{
	if (code == "crc")
		return TheGameText->fetch( "GUI:OnlineRejoinRefusedCrc" );
	if (code == "norelay")
		return TheGameText->fetch( "GUI:OnlineRejoinRefusedRelay" );
	return TheGameText->fetch( "GUI:OnlineRejoinRefused" );
}

static void pressRejoin( void )
{
	if (s_rejoinAsked)
		return;
	s_rejoinAsked = TRUE;
	s_rejoinNote = TheGameText->fetch( "GUI:OnlineRejoinWaiting" );
	OnlineRequestRejoin();
}

/// the match still running: its key, and Rejoin's answer as it comes (the match goes to OnlineStartRejoin, a
/// refusal onto the card or into a box when the match went with it)
static void refreshRejoin( void )
{
	OnlineRejoinable offer;
	const Bool offered = !s_cutOff && OnlineGetRejoinable( offer );
	// -onlinerejoin: Rejoin pressed for a script, once, the moment the card offers it
	if (offered && TheGlobalData->m_onlineAutoRejoin && !s_rejoinAsked)
	{
		TheWritableGlobalData->m_onlineAutoRejoin = FALSE;
		DEBUG_LOG(("ONLINE REJOIN PRESS match=%s\n", offer.match.str()));
		pressRejoin();
	}
	if (offered && offer.serial != s_rejoinSerial)
	{
		s_rejoinSerial = offer.serial;
		if (!s_rejoinAsked)
			s_rejoinNote.clear();
	}
	s_rejoinOffered = offered;
	if (buttonRejoin)
	{
		buttonRejoin->winHide( !offered );
		buttonRejoin->winEnable( offered && !s_rejoinAsked && !s_joiningRoom && !s_aiAsked );
	}

	RejoinInfo info;
	AsciiString refusal;
	const OnlineRejoinState state = OnlineGetRejoin( info, refusal );
	if (state == ONLINE_REJOIN_READY)
	{
		s_rejoinAsked = FALSE;
		DEBUG_LOG(("ONLINE WELCOME rejoin=%s\n", info.match.str()));
		OnlineStartRejoin( info );
		// the match starts from its log, which a seat in the room sends once the room stands for this one
		if (TheNetwork && TheNetwork->isRejoining())
		{
			s_rejoinAsked = TRUE;
			s_rejoinNote = TheGameText->fetch( "GUI:RejoinWaitingForLog" );
		}
	}
	else if (state == ONLINE_REJOIN_REFUSED)
	{
		s_rejoinAsked = FALSE;
		if (OnlineGetRejoinable( offer ))
			s_rejoinNote = rejoinRefusalText( refusal );
		else
			GSMessageBoxOk( TheGameText->fetch( "GUI:GSErrorTitle" ), rejoinRefusalText( refusal ) );
	}
}

/// whether joinBestGroupRoom sends a join: no room held, and a room besides Quick Match's channel to
/// pick.  Otherwise it bails or raises its own failure box, and no answer ever comes.
// ponytail: mirrors the pick in PeerDefs.cpp joinBestGroupRoom; a Bool return from it would retire this copy
static Bool joinSendsRequest( void )
{
	if (TheGameSpyInfo->getCurrentGroupRoom() != 0)
		return FALSE;
	static const Int NO_ROOM_YET = 1000;		// EA's starting count, under which any room's waiting players fall
	static const Int SETTLED = 25;					// EA stops looking once a room this quiet is picked
	Int pick = -1;
	Int fewest = NO_ROOM_YET;
	const GroupRoomMap *rooms = TheGameSpyInfo->getGroupRoomList();
	for (GroupRoomMap::const_iterator it = rooms->begin(); it != rooms->end(); ++it)
	{
		const GameSpyGroupRoom &room = it->second;
		if (TheGameSpyConfig->getQMChannel() != room.m_groupID && fewest > SETTLED && room.m_numWaiting < fewest)
		{
			pick = room.m_groupID;
			fewest = room.m_numWaiting;
		}
	}
	return pick > 0;
}

/// the lobby on top: the hub stays at the stack's foot
static void openLobby( void )
{
	s_toLobby = TRUE;
	buttonPushed = TRUE;
	TheShell->push( AsciiString( UIStyle::onlineTabScreen( UIStyle::ONLINE_TAB_CUSTOM ) ) );
}

/// Custom games needs a chat room.  The hub has joined one for its chat line as a rule, and the lobby goes up at
/// once; else it goes up when the join answers (WOLWelcomeMenuUpdate), and until then only Main Menu answers a
/// click.  Its tab waits for the room list, greyed.  FALSE when no lobby comes
static Bool joinRoom( void )
{
	if (!s_controlsLive)
		return FALSE;
	if (TheGameSpyInfo->getCurrentGroupRoom() != 0)
	{
		openLobby();
		return TRUE;
	}
	if (!s_quietJoin)
	{
		const Bool sends = joinSendsRequest();
		TheGameSpyInfo->joinBestGroupRoom();
		if (!sends)
			return FALSE;
	}
	s_joiningRoom = TRUE;
	s_controlsLive = FALSE;
	return TRUE;
}

/** A tab's way off the hub, and PLAY's: the hub stays at the stack's foot and the page goes on top of it. */
static void hubLeave( UIStyle::OnlineTab to )
{
	if (to == UIStyle::ONLINE_TAB_CUSTOM)
	{
		joinRoom();
		return;
	}
	const char *screen = UIStyle::onlineTabScreen( to );
	if (screen == NULL)
		return;
	buttonPushed = TRUE;
	TheShell->push( AsciiString( screen ) );
}

/// Main Menu's and Sign out's goodbye to the service
static void logOut( void )
{
	closeUnitPanel( FALSE );		// while there is still an account to keep the pick for
	if (TheGameSpyPeerMessageQueue)
	{
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_LOGOUT;
		TheGameSpyPeerMessageQueue->addRequest( req );
	}
	if (TheGameSpyBuddyMessageQueue)
	{
		BuddyRequest breq;
		breq.buddyRequestType = BuddyRequest::BUDDYREQUEST_LOGOUT;
		TheGameSpyBuddyMessageQueue->addRequest( breq );
	}

	DEBUG_LOG(("Tearing down GameSpy from WOLWelcomeMenuSystem(GBM_SELECTED)\n"));
	TearDownGameSpy();
}

/** Off the hub to the login screen: Sign out (forget drops the kept sign-in, so the login screen asks
	* for the password instead of signing straight back in), a login that went while the hub stood under
	* another page, and SIGN IN on a hub that was cut off (the kept sign-in stays).  The login screen needs
	* the queues it found when the main menu opened it. */
static void leaveForLogin( Bool forget )
{
	DEBUG_LOG(("ONLINE HUB to=login forget=%d\n", (Int)forget));
	if (forget && TheGameSpyInfo)
		OnlineSaveToken( TheGameSpyInfo->getLocalEmail(), AsciiString::TheEmptyString );
	logOut();
	SetUpGameSpy( OnlineGetMOTD().str(), OnlineGetConfig().str() );
	buttonPushed = TRUE;
	nextScreen = "Menus/GameSpyLoginProfile.wnd";
	TheShell->pop();
}

//-------------------------------------------------------------------------------------------------
// The chat line at the foot, to the party while in one and else to the chat room the custom games meet in, which
// the hub joins for it.  Typing, or a click on the channel, opens what was said upward from the line, beside the
// people it reaches; on a phone it fills the page, the line at its foot.
//-------------------------------------------------------------------------------------------------
enum ChatChannel { CHAT_PARTY, CHAT_GENERAL, CHAT_CHANNELS };
static const struct { const char *name, *log; } CHANNELS[ CHAT_CHANNELS ] =
	{ { "GUI:OnlineHubParty", "ListboxParty" }, { "GUI:OnlineLobbyRoomGeneral", "ListboxGeneral" } };

static GameWindow *s_paneChat = NULL;						///< the line
static GameWindow *s_panelChat = NULL;					///< what opens over it
static GameWindow *s_entryChat = NULL;
static GameWindow *s_chatLog[ CHAT_CHANNELS ];
static ChatChannel s_channel = CHAT_GENERAL;
static Bool s_partyChannel = FALSE;							///< a party stands, and its channel with it
static UnsignedInt s_partyHeard = 0;						///< the party's lines in its log (OnlineGetPartyChat)
static UnicodeString s_unread;									///< the last line said while the log was closed, shown where he types
static Int s_peopleFirst = 0;

static Bool chatOpen( void )
{
	return s_panelChat && !s_panelChat->winIsHidden();
}

/// the open panel's parts on the screen; line is a phone's only
struct ChatPanel
{
	IRegion2D box, head, log, people, line;
};

static ChatPanel chatPanel( void )
{
	enum { SIDE = 16, GAP = 8, KEY = 30, TOUCH_KEY = 70, PEOPLE = 240, PEOPLE_PERCENT = 30 };
	const Bool touch = TouchUI_enabled();
	ChatPanel panel;
	panel.box = homeWindowBox( s_panelChat );
	const Real right = homeUnits( panel.box.hi.x - panel.box.lo.x ) - SIDE, tall = homeUnits( panel.box.hi.y - panel.box.lo.y );
	const Real key = touch ? (Real)TOUCH_KEY : (Real)KEY, top = key + 2 * GAP, foot = touch ? tall - key - 2 * GAP : tall - GAP;
	const Real people = right - min( (Real)PEOPLE, ( right - SIDE ) * PEOPLE_PERCENT / 100 );
	panel.head = homeIn( panel.box, SIDE, GAP, right, GAP + key );
	panel.log = homeIn( panel.box, SIDE, top, people - SIDE, foot );
	panel.people = homeIn( panel.box, people, top, right, foot );
	panel.line = homeIn( panel.box, SIDE, tall - GAP - key, right, tall - GAP );
	return panel;
}

static IRegion2D chatLine( void )
{
	return chatOpen() && TouchUI_enabled() ? chatPanel().line : homeWindowBox( s_paneChat );
}

/// the line's left end, which names the channel and opens the log
static IRegion2D channelKey( const IRegion2D &line )
{
	static const Real ROUND_NAME = 54.0f;		// the margin, and the chevron between its gaps
	IRegion2D key = line;
	key.hi.x = line.lo.x + homePx( ROUND_NAME )
		+ homeWidth( TheGameText->fetch( CHANNELS[ s_channel ].name ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ) );
	return key;
}

static void showChannel( ChatChannel channel )
{
	enum { CHARACTERS = 200 };		// the server refuses a line over 255
	s_channel = channel;
	for (Int each = 0; each < CHAT_CHANNELS; ++each)
		s_chatLog[ each ]->winHide( !chatOpen() || each != channel );
	if (chatOpen())
		s_chatLog[ channel ]->winBringToTop();

	IRegion2D field = chatLine();
	field.lo.x = channelKey( field ).hi.x + homePx( 8.0f );
	homeEntry( s_entryChat, field, s_unread.isEmpty() ? TheGameText->fetch( "GUI:DirectStrikeTypeToChat" ) : s_unread, CHARACTERS );
	const Color none = GameMakeColor( 0, 0, 0, 0 );		// the line is its box
	GadgetTextEntrySetEnabledColor( s_entryChat, none );
	GadgetTextEntrySetEnabledBorderColor( s_entryChat, none );
	GadgetTextEntrySetHiliteColor( s_entryChat, none );
	GadgetTextEntrySetHiliteBorderColor( s_entryChat, none );
	GadgetTextEntrySetDisabledColor( s_entryChat, none );
	GadgetTextEntrySetDisabledBorderColor( s_entryChat, none );
	s_entryChat->winBringToTop();
}

static void pressChannel( Int channel )
{
	s_peopleFirst = 0;
	showChannel( (ChatChannel)channel );
}

static void openChat( void )
{
	if (hubBusy())
		return;
	// on a phone the field alone brings the keyboard up
	const Bool typing = !TouchUI_enabled() || TheWindowManager->winGetFocus() == s_entryChat;
	closeUnitPanel( FALSE );
	s_unread.clear();
	s_panelChat->winHide( FALSE );
	s_panelChat->winBringToTop();
	pressChannel( s_channel );
	TheWindowManager->winSetFocus( typing ? s_entryChat : parentWOLWelcome );
}

static void closeChat( void )
{
	if (!chatOpen())
		return;
	s_panelChat->winHide( TRUE );
	showChannel( s_partyChannel ? CHAT_PARTY : CHAT_GENERAL );
	TheWindowManager->winSetFocus( parentWOLWelcome );
}

static void pressChat( Int )
{
	if (chatOpen())
		closeChat();
	else
		openChat();
}

/// a line said, into its channel's log; the closed line shows the party's, or the room's out of a party
static void hearLine( ChatChannel channel, const PlayerInfo &who, const UnicodeString &text, Bool isPublic, Bool isAction )
{
	GameWindow *log = s_chatLog[ channel ];
	TheGameSpyInfo->addChat( who, text, isPublic, isAction, log );
	PlayerInfo speaker = who;		// isIgnored is not const
	if (chatOpen() || speaker.isIgnored() || ( s_partyChannel && channel != CHAT_PARTY ))
		return;
	s_unread = GadgetListBoxGetText( log, GadgetListBoxGetNumEntries( log ) - 1 );
	s_unread.trim();		// the room addChat leaves for badges
	showChannel( channel );
}

/// the chat room's people and what they say, as the lobby reads them; FALSE for any other answer
static Bool takeChat( const PeerResponse &resp )
{
	switch (resp.peerResponseType)
	{
		case PeerResponse::PEERRESPONSE_PLAYERJOIN:
		case PeerResponse::PEERRESPONSE_PLAYERINFO:
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDFLAGS:
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDNICK:
			if (resp.peerResponseType != PeerResponse::PEERRESPONSE_PLAYERJOIN || resp.player.roomType == GroupRoom)
			{
				PlayerInfo who;
				fillPlayerInfo( &resp, &who );
				TheGameSpyInfo->updatePlayerInfo( who );
			}
			return TRUE;
		case PeerResponse::PEERRESPONSE_PLAYERLEFT:
			TheGameSpyInfo->playerLeftGroupRoom( resp.nick.c_str() );
			return TRUE;
		case PeerResponse::PEERRESPONSE_MESSAGE:
		{
			PlayerInfo who;
			who.m_name = resp.nick.c_str();
			who.m_profileID = resp.message.profileID;
			DEBUG_LOG(("ONLINE CHAT where=home from=%s text=%s\n", resp.nick.c_str(), WideCharAsUtf8( resp.text.c_str() ).str()));
			hearLine( CHAT_GENERAL, who, UnicodeString( resp.text.c_str() ), !resp.message.isPrivate, resp.message.isAction );
			return TRUE;
		}
		default:
			return FALSE;
	}
}

static void sayLine( void )
{
	UnicodeString text = GadgetTextEntryGetText( s_entryChat );
	text.trim();
	GadgetTextEntrySetText( s_entryChat, UnicodeString::TheEmptyString );
	if (text.isEmpty())
		return;
	if (s_channel == CHAT_PARTY)
		OnlineSayToParty( text );
	else
		TheGameSpyInfo->sendChat( text, FALSE, NULL );
}

/// who hears the open channel
static void chatPeople( std::vector<OnlinePartyMember> &people )
{
	if (s_channel == CHAT_PARTY)
	{
		OnlineGetParty( people );
		return;
	}
	const PlayerInfoMap *room = TheGameSpyInfo->getPlayerInfoMap();
	for (PlayerInfoMap::const_iterator it = room->begin(); it != room->end(); ++it)
	{
		OnlinePartyMember person;
		person.id = it->second.m_profileID;
		person.nick = it->second.m_name;
		people.push_back( person );
	}
}

static void pressPerson( Int id )
{
	std::vector<OnlinePartyMember> people;
	chatPeople( people );
	for (size_t i = 0; i < people.size(); ++i)
		if (people[ i ].id == id)
			lookAt( id, people[ i ].nick );
}

static void scrollPeople( Int lines )
{
	s_peopleFirst = max( 0, s_peopleFirst + lines );		// the draw knows the last one
}

static void drawLine( GameWindow *pane, const IRegion2D &line )
{
	homeBox( line );
	if (TheWindowManager->winGetFocus() == s_entryChat)
		homeEdge( line, UIStyle::EDGE_LIT );
	const IRegion2D key = channelKey( line );
	const Int middle = ( line.lo.y + line.hi.y ) / 2;
	homeWords( TheGameText->fetch( CHANNELS[ s_channel ].name ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), line.lo.x + homePx( 16.0f ), middle,
		UIStyle::INK );
	IRegion2D chevron = key;
	chevron.lo.x = key.hi.x - homePx( 38.0f );
	homeMark( chevron, HOME_MARK_OPEN, homeHovered( pane, key ) ? UIStyle::INK : UIStyle::MUTED );
	IRegion2D rule = key;
	rule.lo.x = key.hi.x - homePx( 1.0f );
	rule.lo.y += homePx( 10.0f );
	rule.hi.y -= homePx( 10.0f );
	homeFill( rule, UIStyle::FRAME );
	homeCell( pane, key, pressChat );
}

static void drawChat( GameWindow *window, WinInstanceData *instData )
{
	drawLine( window, homePaneBegin( window ) );
}

static void drawPeople( GameWindow *window, const IRegion2D &pane )
{
	enum { ROW = 28, TOUCH_ROW = 62, FACE = 22, TOUCH_FACE = 40, FACE_GAP = 10, BAR = 9 };
	std::vector<OnlinePartyMember> people;
	chatPeople( people );
	const Real row = TouchUI_enabled() ? (Real)TOUCH_ROW : (Real)ROW, face = TouchUI_enabled() ? (Real)TOUCH_FACE : (Real)FACE;
	const Real right = homeUnits( pane.hi.x - pane.lo.x ) - BAR;
	const Int all = (Int)people.size(), fit = max( 1, (Int)( homeUnits( pane.hi.y - pane.lo.y ) / row ) );
	s_peopleFirst = min( s_peopleFirst, max( 0, all - fit ) );
	const Int end = min( all, s_peopleFirst + fit );
	for (Int i = s_peopleFirst; i < end; ++i)
	{
		const OnlinePartyMember &person = people[ i ];
		const Real top = ( i - s_peopleFirst ) * row, faceTop = top + ( row - face ) / 2;
		const IRegion2D at = homeIn( pane, 0, top, right, top + row ), name = homeIn( pane, face + FACE_GAP, top, right, top + row );
		const Bool local = person.id == TheGameSpyInfo->getLocalProfileID();
		homePortrait( local ? tierPortrait( UIStyle::playerTier( s_myInfo ), s_mySide ) : playerPortrait( person.id, person.nick ),
			homeIn( pane, 0, faceTop, face, faceTop + face ) );
		homeWords( fromServer( person.nick ), homeFont( UIStyle::MENU_TEXT_HINT ), name.lo.x, ( at.lo.y + at.hi.y ) / 2,
			local ? UIStyle::GOLD : homeHovered( window, at ) ? UIStyle::EDGE_LIT : UIStyle::INK, HOME_LEFT, name.hi.x - name.lo.x, TRUE );
		homeCell( window, at, pressPerson, person.id );
	}
	if (all > fit)
		homeScrollBar( homeIn( pane, right + 6, 0, right + BAR, fit * row ), s_peopleFirst, end, all );
}

static void drawChatPanel( GameWindow *window, WinInstanceData *instData )
{
	enum { TAB_WIDTH = 150, TAB_GAP = 8, CLOSE_WIDTH = 34, TOUCH_CLOSE_WIDTH = 70 };
	homePaneBegin( window );
	const ChatPanel panel = chatPanel();
	drawPanelGround( window, panel.box );
	const Int middle = ( panel.head.lo.y + panel.head.hi.y ) / 2;
	const Real headTall = homeUnits( panel.head.hi.y - panel.head.lo.y );
	if (s_partyChannel)
		for (Int each = 0; each < CHAT_CHANNELS; ++each)
		{
			const Real left = (Real)( each * ( TAB_WIDTH + TAB_GAP ) );
			homeTab( window, homeIn( panel.head, left, 0, left + TAB_WIDTH, headTall ), TheGameText->fetch( CHANNELS[ each ].name ),
				each == s_channel, pressChannel, each );
		}
	else
		homeCapitals( TheGameText->fetch( CHANNELS[ s_channel ].name ), panel.head.lo.x, middle, UIStyle::ACTIVE );

	std::vector<OnlinePartyMember> people;
	chatPeople( people );
	UnicodeString online;
	online.format( TheGameText->fetch( "GUI:FriendsOnline" ), (Int)people.size() );
	homeWords( online, homeFont( UIStyle::MENU_TEXT_HINT ), panel.people.lo.x, middle, UIStyle::MUTED );
	IRegion2D close = panel.head;
	close.lo.x = close.hi.x - homePx( TouchUI_enabled() ? (Real)TOUCH_CLOSE_WIDTH : (Real)CLOSE_WIDTH );
	homeMark( close, HOME_MARK_NO, homeHovered( window, close ) ? UIStyle::INK : UIStyle::MUTED );
	homeCell( window, close, pressChat );

	IRegion2D rule = panel.people;
	rule.lo.x = ( panel.log.hi.x + panel.people.lo.x ) / 2;
	rule.hi.x = rule.lo.x + homePx( 1.0f );
	homeFill( rule, UIStyle::FRAME );
	drawPeople( window, panel.people );
	if (TouchUI_enabled())
		drawLine( window, panel.line );
}

static void initChat( void )
{
	s_paneChat = hubWindow( "CardChat" );
	s_panelChat = hubWindow( "PanelChat" );
	s_entryChat = hubWindow( "EntryChat" );
	homePane( s_paneChat, drawChat );
	homePane( s_panelChat, drawChatPanel, scrollPeople );
	for (Int each = 0; each < CHAT_CHANNELS; ++each)
	{
		GameWindow *log = s_chatLog[ each ] = hubWindow( CHANNELS[ each ].log );
		LobbyMenuChat( log, UIStyle::MENU_TEXT_HINT );
		GadgetListBoxSetFont( log, homeFont( UIStyle::MENU_TEXT_HINT ) );
		GadgetListBoxSetMinRowHeight( log, 0 );		// lines of talk, not tap rows
		LobbyPlaceOnScreen( log, chatPanel().log );
		LobbyChatBadges( log );
	}
	// the hub's windows, and what was said in them, stay while a page is over it
	if (GadgetListBoxGetNumEntries( s_chatLog[ CHAT_PARTY ] ) == 0)
		s_partyHeard = 0;
	if (GadgetListBoxGetNumEntries( s_chatLog[ CHAT_GENERAL ] ) == 0)
		logMotd( s_chatLog[ CHAT_GENERAL ] );
	s_roomAsked = s_quietJoin = s_toLobby = FALSE;
	s_unread.clear();
	s_partyChannel = inParty();
	showChannel( s_partyChannel ? CHAT_PARTY : CHAT_GENERAL );
}

/// the chat room for the line, asked for once a visit and before anything else the update may join: its join leaves
/// the staging room a co-op invite has just been answered with
static void joinChatRoom( void )
{
	if (s_roomAsked || !s_controlsLive || !joinSendsRequest())
		return;
	s_roomAsked = s_quietJoin = TRUE;
	TheGameSpyInfo->joinBestGroupRoom();
}

static void updateChat( void )
{
	if (inParty() != s_partyChannel)
	{
		s_partyChannel = inParty();
		if (!s_partyChannel)
		{
			GadgetListBoxReset( s_chatLog[ CHAT_PARTY ] );
			GadgetTextEntrySetText( s_entryChat, UnicodeString::TheEmptyString );		// words meant for the party
		}
		s_unread.clear();
		pressChannel( s_partyChannel ? CHAT_PARTY : CHAT_GENERAL );
	}
	std::vector<OnlinePartyLine> lines;
	s_partyHeard = OnlineGetPartyChat( s_partyHeard, lines );
	for (size_t i = 0; i < lines.size(); ++i)
	{
		PlayerInfo who;
		who.m_name = lines[ i ].nick;
		who.m_profileID = lines[ i ].from;
		hearLine( CHAT_PARTY, who, lines[ i ].text, TRUE, FALSE );
	}
	if (TheWindowManager->winGetFocus() == s_entryChat && !chatOpen())
		openChat();
	s_entryChat->winEnable( s_channel == CHAT_PARTY || TheGameSpyInfo->getCurrentGroupRoom() != 0 );
}

//-------------------------------------------------------------------------------------------------
// Missions (COOP-MISSIONS.md), on a server whose welcome said coop:1: MISSIONS over the hub's PLAY opens a box
// drawn in code over the hub, modal while it is up, in the main menu's campaign language.  The side as tabs
// (USA, GLA, China, Generals' Challenge), Zero Hour or the original Generals campaign as the main menu's two
// tabs where that one is installed, a Challenge's generals as portraits, the missions as numbered tiles
// (won: a lit corner; the next: open; later: dimmed, no click), the difficulty as three tabs, and BACK,
// SOLO and CO-OP in the foot.  The server's counts (missions{}) say which missions are open.
//-------------------------------------------------------------------------------------------------
static GameWindow *buttonMissions = NULL;
static NameKeyType buttonMissionsID = NAMEKEY_INVALID;
static GameWindow *s_mpWindow = NULL;
static Bool s_mpSinking = FALSE;				///< closed: the window eats input, unseen, until the next frame
static UnsignedInt s_mpSinkFrame = 0;
static Bool s_mpPressed = FALSE;
static Int s_mpSide = 0;								///< 0 USA, 1 GLA, 2 China, 3 Generals' Challenge
static Bool s_mpGenerals = FALSE;				///< the original Generals campaign of the side
static Int s_mpGeneral = -1;						///< the Challenge's general
static Int s_mpMission = 0;
static Int s_mpDifficulty = DIFFICULTY_NORMAL;
static UnsignedInt s_mpSerial = 0;			///< OnlineGetMissionsDone's serial the pick was made against
/// set while the picker stands over the LAN lobby (OpenLanMissionPicker): no server, so every mission is open
/// and none is won, no SOLO, and CO-OP hosts a LAN room through it
static void (*s_mpLanHost)( void ) = NULL;

enum MissionCell { MP_SIDE, MP_CAMPAIGN, MP_GENERAL, MP_MISSION, MP_DIFFICULTY, MP_BACK, MP_SOLO, MP_COOP };
struct MpCell { IRegion2D at; Int kind, index; };		///< at is on the 1080 board
static std::vector<MpCell> s_mpCells;
enum { MP_TEXT_TITLE, MP_TEXT_LABEL1, MP_TEXT_LABEL2, MP_TEXT_SIDES, MP_TEXT_CAMPAIGNS = MP_TEXT_SIDES + 4,
	MP_TEXT_DIFFICULTY = MP_TEXT_CAMPAIGNS + 2, MP_TEXT_KEYS = MP_TEXT_DIFFICULTY + 3, MP_TEXT_MISSIONS = MP_TEXT_KEYS + 3,
	MP_TEXT_COUNT = MP_TEXT_MISSIONS + 16 };
static DisplayString *s_mpTexts[ MP_TEXT_COUNT ];

static const char *const MP_ZERO_HOUR[] = { "USA", "GLA", "China" };
static const char *const MP_GENERALS[] = { "GEN_USA", "GEN_GLA", "GEN_CHINA" };
enum { MP_CHALLENGE = 3, MP_BOX_W = UIStyle::BOX_LIST, MP_BOX_H = 600 };

static DisplayString *mpText( Int slot, const UnicodeString &words, GameFont *font )
{
	DisplayString *&s = s_mpTexts[ slot ];
	if (s == NULL)
		s = TheDisplayStringManager->newDisplayString();
	if (font && s->getFont() != font)
		s->setFont( font );
	if (s->getText().compare( words ) != 0)
		s->setText( words );
	return s;
}

/// the side's original Generals campaign, when Campaign.ini names it and its first map is installed
static Bool mpGeneralsInstalled( Int side )
{
	Campaign *c = side < MP_CHALLENGE ? TheCampaignManager->findCampaign( MP_GENERALS[ side ] ) : NULL;
	Mission *first = c ? c->getNextMission( NULL ) : NULL;
	return first && TheFileSystem->doesFileExist( first->m_mapName.str() );
}

/// a Challenge general the data can play: starting enabled, his campaign there and its first map installed
static Bool mpGeneralPlayable( Int index )
{
	const GeneralPersona *g = TheChallengeGenerals ? TheChallengeGenerals->getChallengeGenerals() : NULL;
	if (g == NULL || index < 0 || index >= NUM_GENERALS || !g[ index ].isStartingEnabled())
		return FALSE;
	Campaign *c = TheCampaignManager->findCampaign( g[ index ].getCampaign() );
	Mission *first = c ? c->getNextMission( NULL ) : NULL;
	return first && TheFileSystem->doesFileExist( first->m_mapName.str() )
		&& ThePlayerTemplateStore->getTemplateNumByName( g[ index ].getPlayerTemplateName() ) >= 0;
}

static Campaign *mpCampaign( void )
{
	if (s_mpSide == MP_CHALLENGE)
	{
		const GeneralPersona *g = TheChallengeGenerals ? TheChallengeGenerals->getChallengeGenerals() : NULL;
		return g && s_mpGeneral >= 0 ? TheCampaignManager->findCampaign( g[ s_mpGeneral ].getCampaign() ) : NULL;
	}
	return TheCampaignManager->findCampaign( s_mpGenerals ? MP_GENERALS[ s_mpSide ] : MP_ZERO_HOUR[ s_mpSide ] );
}

static Int mpMissionCount( Campaign *c )
{
	Int n = 0;
	for (Mission *m = c ? c->getNextMission( NULL ) : NULL; m && n < 16; m = c->getNextMission( m ))
		++n;
	return n;
}

static Mission *mpMissionAt( Campaign *c, Int index )
{
	Mission *m = c ? c->getNextMission( NULL ) : NULL;
	for (Int i = 0; m && i < index; ++i)
		m = c->getNextMission( m );
	return m;
}

/// the missions won in order on the campaign's track, as the server last said
static Int mpDone( Campaign *c )
{
	Int done = 0;
	if (c && s_mpLanHost == NULL)
		OnlineGetMissionsDone( c->m_name, done );
	return done;
}

/// the pick back on the next mission to play: the first not won, or the last when every one is
static void mpRepick( void )
{
	if (s_mpSide == MP_CHALLENGE && !mpGeneralPlayable( s_mpGeneral ))
	{
		s_mpGeneral = -1;
		for (Int i = 0; i < NUM_GENERALS && s_mpGeneral < 0; ++i)
			if (mpGeneralPlayable( i ))
				s_mpGeneral = i;
	}
	if (s_mpSide < MP_CHALLENGE && s_mpGenerals && !mpGeneralsInstalled( s_mpSide ))
		s_mpGenerals = FALSE;
	Campaign *c = mpCampaign();
	const Int count = mpMissionCount( c );
	s_mpMission = max( 0, min( mpDone( c ), count - 1 ) );
}

static void mpAdd( Int kind, Int index, Int left, Int top, Int right, Int bottom )
{
	MpCell cell;
	cell.kind = kind;
	cell.index = index;
	cell.at.lo.x = left;
	cell.at.lo.y = top;
	cell.at.hi.x = right;
	cell.at.hi.y = bottom;
	s_mpCells.push_back( cell );
}

static const Int MP_SIDES_TOP = 104, MP_ROW2_TOP = 152, MP_LABEL_TOP = 268, MP_TILES_TOP = 296, MP_TILE_H = 72,
	MP_DIFF_LABEL_TOP = 392, MP_DIFF_TOP = 420, MP_GAP = 8;

/// the cells on the board, laid out again for every frame's state (a side, a campaign, a general changes the rows)
static IRegion2D mpLayout( void )
{
	const IRegion2D box = UIStyle::boxRect1080( MP_BOX_W, MP_BOX_H, FALSE );
	const Int left = box.lo.x + UIStyle::BOX_PAD, right = box.hi.x - UIStyle::BOX_PAD, width = right - left;
	s_mpCells.clear();
	const Int sideW = ( width - 3 * MP_GAP ) / 4;
	for (Int i = 0; i < 4; ++i)
		mpAdd( MP_SIDE, i, left + i * ( sideW + MP_GAP ), box.lo.y + MP_SIDES_TOP, left + i * ( sideW + MP_GAP ) + sideW, box.lo.y + MP_SIDES_TOP + 36 );
	if (s_mpSide < MP_CHALLENGE && mpGeneralsInstalled( s_mpSide ))
	{
		for (Int i = 0; i < 2; ++i)
			mpAdd( MP_CAMPAIGN, i, left + i * ( 180 + MP_GAP ), box.lo.y + MP_ROW2_TOP, left + i * ( 180 + MP_GAP ) + 180, box.lo.y + MP_ROW2_TOP + 32 );
	}
	else if (s_mpSide == MP_CHALLENGE)
	{
		std::vector<Int> playable;
		for (Int i = 0; i < NUM_GENERALS; ++i)
			if (mpGeneralPlayable( i ))
				playable.push_back( i );
		const Int n = (Int)playable.size();
		const Int tile = n ? min( 96, ( width - ( n - 1 ) * MP_GAP ) / n ) : 96;
		for (Int i = 0; i < n; ++i)
			mpAdd( MP_GENERAL, playable[ i ], left + i * ( tile + MP_GAP ), box.lo.y + MP_ROW2_TOP, left + i * ( tile + MP_GAP ) + tile, box.lo.y + MP_ROW2_TOP + tile );
	}
	const Int count = mpMissionCount( mpCampaign() );
	const Int tileW = count ? min( 110, ( width - ( count - 1 ) * MP_GAP ) / count ) : 110;
	for (Int i = 0; i < count; ++i)
		mpAdd( MP_MISSION, i, left + i * ( tileW + MP_GAP ), box.lo.y + MP_TILES_TOP, left + i * ( tileW + MP_GAP ) + tileW, box.lo.y + MP_TILES_TOP + MP_TILE_H );
	for (Int i = 0; i < 3; ++i)
		mpAdd( MP_DIFFICULTY, i, left + i * ( 200 + MP_GAP ), box.lo.y + MP_DIFF_TOP, left + i * ( 200 + MP_GAP ) + 200, box.lo.y + MP_DIFF_TOP + 48 );
	static const Int onlineKeys[] = { MP_COOP, MP_SOLO, MP_BACK }, lanKeys[] = { MP_COOP, MP_BACK };
	const Int *keys = s_mpLanHost ? lanKeys : onlineKeys;
	const Int keyCount = s_mpLanHost ? (Int)ARRAY_SIZE( lanKeys ) : (Int)ARRAY_SIZE( onlineKeys );
	for (Int i = 0; i < keyCount; ++i)
	{
		const IRegion2D k = UIStyle::boxKeyRect1080( box, i );
		mpAdd( keys[ i ], 0, k.lo.x, k.lo.y, k.hi.x, k.hi.y );
	}
	return box;
}

static IRegion2D mpScreen( const IRegion2D &at )
{
	return UIStyle::boardRect( at.lo.x, at.lo.y, at.hi.x, at.hi.y );
}

static Bool mpInside( const IRegion2D &r, Int x, Int y )
{
	return x >= r.lo.x && x < r.hi.x && y >= r.lo.y && y < r.hi.y;
}

static void mpDrawWords( DisplayString *s, Int x, Int middle, Color color, Bool centre = FALSE, Int right = 0 )
{
	Int w, h;
	s->getSize( &w, &h );
	s->draw( centre ? ( x + right - w ) / 2 : x, middle - h / 2, color, UIStyle::SHADOW );
}

static void drawMissionPicker( GameWindow *window, WinInstanceData *instData )
{
	if (s_mpSinking)
	{
		if (TheGameClient == NULL || TheGameClient->getFrame() != s_mpSinkFrame)
		{
			// the window goes, and the hub has the mouse and the keys again
			GameWindow *going = s_mpWindow;
			s_mpWindow = NULL;
			s_mpSinking = FALSE;
			going->winHide( TRUE );
			TheWindowManager->winDestroy( going );
		}
		return;
	}
	// the server's answer moved: the pick goes to the mission it opens
	Int unused = 0;
	const UnsignedInt serial = OnlineGetMissionsDone( AsciiString::TheEmptyString, unused );
	if (serial != s_mpSerial)
	{
		s_mpSerial = serial;
		mpRepick();
	}
	const IRegion2D box = mpScreen( mpLayout() );
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	GameFont *label = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	UIStyle::boxShell( box, mpText( MP_TEXT_TITLE, TheGameText->fetch( "GUI:OnlineHubMissions" ), NULL ), FALSE );
	UIStyle::boxFootRule( box );

	Campaign *campaign = mpCampaign();
	const Int done = mpDone( campaign );
	const GeneralPersona *generals = TheChallengeGenerals ? TheChallengeGenerals->getChallengeGenerals() : NULL;
	static const char *const sideKeys[] = { "GUI:USA", "GUI:GLA", "GUI:CHINA_Caps", "GUI:Generals_Challenge" };
	static const char *const campaignKeys[] = { "GUI:CampaignZeroHour", "GUI:CampaignGenerals" };
	static const char *const difficultyKeys[] = { "GUI:EasyCaps", "GUI:MediumDifficultyCaps", "GUI:HardCaps" };
	static const char *const footKeys[] = { "GUI:Back", "GUI:OnlineMissionSolo", "GUI:OnlineMissionCoop" };
	for (size_t each = 0; each < s_mpCells.size(); ++each)
	{
		const MpCell &cell = s_mpCells[ each ];
		const IRegion2D r = mpScreen( cell.at );
		const Bool hovered = mpInside( r, mouse.x, mouse.y ) && !TouchUI_enabled();
		switch (cell.kind)
		{
			case MP_SIDE:
				UIStyle::menuTab( r, mpText( MP_TEXT_SIDES + cell.index, UIStyle::capitals( TheGameText->fetch( sideKeys[ cell.index ] ) ), NULL ),
					cell.index == s_mpSide, hovered );
				break;
			case MP_CAMPAIGN:
				UIStyle::menuTab( r, mpText( MP_TEXT_CAMPAIGNS + cell.index, UIStyle::capitals( TheGameText->fetch( campaignKeys[ cell.index ] ) ), NULL ),
					( cell.index == 1 ) == s_mpGenerals, hovered );
				break;
			case MP_DIFFICULTY:
				UIStyle::menuTab( r, mpText( MP_TEXT_DIFFICULTY + cell.index, UIStyle::capitals( TheGameText->fetch( difficultyKeys[ cell.index ] ) ), NULL ),
					cell.index == s_mpDifficulty, hovered );
				break;
			case MP_GENERAL:
			{
				TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor( 0, 0, 0, 150 ) );
				if (generals)
					UIStyle::coverImage( generals[ cell.index ].getBioPortraitSmall(), r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y );
				if (cell.index == s_mpGeneral)
					UIStyle::litEdge( r, UIStyle::ACTIVE );
				else
					TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, hovered ? UIStyle::EDGE : UIStyle::FRAME );
				break;
			}
			case MP_MISSION:
			{
				// the main menu's tile: its number, the picked one green with a lit foot; a won one has a lit
				// corner, a locked one is dimmed
				const Bool picked = cell.index == s_mpMission, locked = s_mpLanHost == NULL && cell.index > done, won = cell.index < done;
				TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor( 0, 0, 0, locked ? 90 : 150 ) );
				if (picked)
				{
					TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, UIStyle::withAlpha( UIStyle::ACTIVE, 14 ) );
					TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, GameMakeColor( 90, 120, 40, 255 ) );
					const Int bar = max( 2, UIStyle::px( 3.0f ) );
					UIStyle::litLine( r.lo.x, r.hi.y - bar, r.hi.x - r.lo.x, bar, UIStyle::ACTIVE );
				}
				else
					TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f,
						hovered && !locked ? UIStyle::EDGE : UIStyle::FRAME );
				if (won)
				{
					const Int corner = max( 4, UIStyle::px( 10.0f ) );
					TheDisplay->drawFillRect( r.hi.x - corner - 2, r.lo.y + 2, corner, corner, UIStyle::ACTIVE );
				}
				UnicodeString number;
				number.format( u"%d", cell.index + 1 );
				DisplayString *s = mpText( MP_TEXT_MISSIONS + min( cell.index, 15 ), number, UIStyle::menuFont( UIStyle::MENU_TEXT_TITLE ) );
				mpDrawWords( s, r.lo.x, ( r.lo.y + r.hi.y ) / 2, picked ? UIStyle::ACTIVE : locked ? UIStyle::withAlpha( UIStyle::MUTED, 110 ) : UIStyle::INK,
					TRUE, r.hi.x );
				break;
			}
			default:
			{
				const Int key = cell.kind - MP_BACK;
				const Bool enabled = cell.kind == MP_BACK || campaign != NULL;
				const Bool pressed = hovered && TheMouse->getMouseStatus()->leftState == MBS_Down;
				UIStyle::menuKey( r, mpText( MP_TEXT_KEYS + key, UIStyle::capitals( TheGameText->fetch( footKeys[ key ] ) ), NULL ),
					!enabled ? UIStyle::KEY_DISABLED : pressed ? UIStyle::KEY_PRESSED : hovered ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL,
					cell.kind == MP_COOP );
				break;
			}
		}
	}
	// the row labels: MISSION, or the Challenge's general by name; DIFFICULTY
	const IRegion2D board = UIStyle::boxRect1080( MP_BOX_W, MP_BOX_H, FALSE );
	UnicodeString missionWords = UIStyle::capitals( TheGameText->fetch( "GUI:MainMenuMission" ) );
	if (s_mpSide == MP_CHALLENGE && generals && s_mpGeneral >= 0)
		missionWords = UIStyle::capitals( TheGameText->fetch( generals[ s_mpGeneral ].getBioName() ) );
	IRegion2D at;
	at.lo.x = board.lo.x + UIStyle::BOX_PAD;
	at.lo.y = board.lo.y + MP_LABEL_TOP;
	at.hi.x = board.hi.x - UIStyle::BOX_PAD;
	at.hi.y = at.lo.y + 20;
	IRegion2D on = mpScreen( at );
	mpDrawWords( mpText( MP_TEXT_LABEL1, missionWords, label ), on.lo.x, ( on.lo.y + on.hi.y ) / 2, UIStyle::MUTED );
	at.lo.y = board.lo.y + MP_DIFF_LABEL_TOP;
	at.hi.y = at.lo.y + 20;
	on = mpScreen( at );
	mpDrawWords( mpText( MP_TEXT_LABEL2, UIStyle::capitals( TheGameText->fetch( "GUI:MainMenuDifficulty" ) ), label ), on.lo.x,
		( on.lo.y + on.hi.y ) / 2, UIStyle::MUTED );
}

static void closeMissionPicker( void )
{
	if (s_mpWindow == NULL || s_mpSinking)
		return;
	s_mpSinking = TRUE;
	s_mpSinkFrame = TheGameClient ? TheGameClient->getFrame() : 0;
	s_mpPressed = FALSE;
	s_mpCells.clear();
	for (Int k = 0; k < MP_TEXT_COUNT; ++k)
	{
		if (s_mpTexts[ k ])
			TheDisplayStringManager->freeDisplayString( s_mpTexts[ k ] );
		s_mpTexts[ k ] = NULL;
	}
	TheWindowManager->winSetFocus( s_mpLanHost ? NULL : parentWOLWelcome );
}

/// SOLO: the mission alone, started as the main menu starts one (a Challenge as its screen does); the hub
/// stays under it, so the score screen's way out lands here again.  Its win goes up as mission.done.
static void startSoloMission( void )
{
	Campaign *campaign = mpCampaign();
	Mission *mission = mpMissionAt( campaign, s_mpMission );
	if (mission == NULL)
		return;
	const GameDifficulty diff = (GameDifficulty)s_mpDifficulty;
	TheCampaignManager->setCampaignAndMission( campaign->m_name, mission->m_name );
	TheCampaignManager->setGameDifficulty( diff );
	TheScriptEngine->setGlobalDifficulty( diff );
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData( FALSE );		// the shell map
	TheWritableGlobalData->m_pendingFile = TheCampaignManager->getCurrentMap();
	if (campaign->isChallengeCampaign() && TheChallengeGenerals)
	{
		if (TheChallengeGameInfo == NULL)
			TheChallengeGameInfo = NEW SkirmishGameInfo;
		const GeneralPersona *generals = TheChallengeGenerals->getChallengeGenerals();
		const Int templateNum = ThePlayerTemplateStore->getTemplateNumByName( generals[ s_mpGeneral ].getPlayerTemplateName() );
		TheChallengeGenerals->setCurrentPlayerTemplateNum( templateNum );
		TheChallengeGenerals->setCurrentDifficulty( diff );
		TheChallengeGameInfo->init();
		TheChallengeGameInfo->clearSlotList();
		TheChallengeGameInfo->reset();
		TheChallengeGameInfo->enterGame();
		TheChallengeGameInfo->setMap( TheCampaignManager->getCurrentMap() );
		GameSlot slot;
		slot.setState( SLOT_PLAYER, ThePlayerTemplateStore->getNthPlayerTemplate( templateNum )->getDisplayName() );
		slot.setPlayerTemplate( templateNum );
		TheChallengeGameInfo->setSlot( 0, slot );
	}
	OnlineSetMissionLive( TRUE );
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_SINGLE_PLAYER );
	msg->appendIntegerArgument( diff );
	msg->appendIntegerArgument( TheCampaignManager->getRankPoints() );
	GameEngine_appendNewGameRates( msg, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom( 0 );
	buttonPushed = TRUE;		// the next init, after the score screen, wakes the hub
	DEBUG_LOG(("ONLINE MISSION SOLO campaign=%s mission=%d map=%s difficulty=%d\n", campaign->m_name.str(), s_mpMission,
		TheCampaignManager->getCurrentMap().str(), s_mpDifficulty));
}

static Bool s_coopAwaited = FALSE;		///< a co-op room asked for, its game.joined or refusal not in yet

/* TheCoopPick's room, asked for from the hub as the host popup's Create Game asks: no password, no observers,
	 unrated, no ladder, the mission's label for a name.  It goes in no list and through no lobby; the
	 answer (CREATESTAGINGROOM) puts the room over the hub. */
static void hostCoopRoom( void )
{
	if (s_coopAwaited || !s_controlsLive || TheGameSpyInfo == NULL || TheGameSpyGame == NULL)
		return;		// the room list not in yet: Browse games is greyed for the same reason
	TheHostGameMode = HOST_MODE_COOP;
	const UnicodeString name = CoopMissionLabel( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission,
		TheCoopPick.difficulty, TheCoopPick.general );
	TheGameSpyInfo->setCurrentGroupRoom( 0 );
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_CREATESTAGINGROOM;
	req.text = name.str();
	TheGameSpyGame->setGameName( name );
	TheGameSpyGame->setAllowObservers( FALSE );
	TheGameSpyGame->setOldFactionsOnly( FALSE );
	TheGameSpyGame->setUseStats( FALSE );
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
	s_coopAwaited = TRUE;
	s_controlsLive = FALSE;
	DEBUG_LOG(("ONLINE MISSION COOP campaign=%s mission=%d difficulty=%d general=%d\n", TheCoopPick.campaign.str(),
		TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general));
}

/// CO-OP: the picker's pick, hosted from here
static void hostCoopMission( void )
{
	Campaign *campaign = mpCampaign();
	if (campaign == NULL || mpMissionAt( campaign, s_mpMission ) == NULL)
		return;
	TheCoopPick.kind = campaign->isChallengeCampaign() ? 2 : 1;
	TheCoopPick.campaign = campaign->m_name;
	TheCoopPick.mission = s_mpMission;
	TheCoopPick.difficulty = s_mpDifficulty;
	TheCoopPick.general = campaign->isChallengeCampaign() ? s_mpGeneral : -1;
	TheCoopContinue.until = 0;		// a pick of its own, not the last mission's sequel
	if (s_mpLanHost)
		s_mpLanHost();
	else
		hostCoopRoom();
}

/* NEXT MISSION's hold: the shell's still over the hub, from its init until the next room's co-op screen takes
	 over, so the score screen goes to that screen without the hub between.  ponytail: a partner whose host
	 never comes sees the hub after COOP_HOLD_MS; a "waiting for host" line if that wait wants words. */
enum { COOP_HOLD_MS = 15000 };
static UnsignedInt s_coopHoldSince = 0;

static void drawCoopHold( GameWindow *window, WinInstanceData *instData )
{
	UIStyle::shell();
}

static void holdForCoop( Bool on )
{
	if (on == ( s_coopHold != NULL ))
		return;
	if (on)
	{
		// top level, raised every update (WOLWelcomeMenuUpdate): the hub's page and cards make windows after init
		s_coopHold = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_ABOVE, 0, 0,
			TheDisplay->getWidth(), TheDisplay->getHeight(), GameWinDefaultSystem );
		s_coopHold->winSetDrawFunc( drawCoopHold );
		s_coopHold->winBringToTop();
		s_coopHoldSince = Clock_Milliseconds();
	}
	else
	{
		TheWindowManager->winDestroy( s_coopHold );
		s_coopHold = NULL;
	}
	DEBUG_LOG(("ONLINE COOP hold %s\n", on ? "on" : "off"));
}

/// the host's next-mission invite the partner is asked about in the middle of the screen; from 0: none asked
static Int s_coopAskFrom = 0;
static Int s_coopAskGame = 0;

static void coopContinueYes( void )
{
	DEBUG_LOG(("ONLINE MISSION COOP next: yes to game %d\n", s_coopAskGame));
	FriendsCornerJoin( s_coopAskFrom, s_coopAskGame );
	TheCoopContinue.hostNick.clear();		// taken once; the room accepts while until lasts
	s_coopAskFrom = s_coopAskGame = 0;
}

static void coopContinueNo( void )
{
	DEBUG_LOG(("ONLINE MISSION COOP next: no to game %d\n", s_coopAskGame));
	OnlineAnswerInvite( s_coopAskFrom, s_coopAskGame, FALSE );		// the host is told (error{code:declined})
	TheCoopContinue.until = 0;
	TheCoopContinue.hostNick.clear();
	s_coopAskFrom = s_coopAskGame = 0;
}

/* NEXT MISSION after a co-op win (TheCoopContinue), once the hub can host: the host hosts the next mission,
	 its room then asking the partner; the partner is asked about that host's co-op invite in a centred box. */
static void continueCoop( void )
{
	if (!CoopContinueLive() || !s_controlsLive || s_coopAwaited || s_coopAskFrom != 0)
		return;
	// the server's gate reads the site: wait for its mission{} on our win, or the room is refused as locked
	if (!OnlineMissionStored( TheCoopPick.campaign, TheCoopPick.mission ))
		return;
	if (TheCoopContinue.host)
	{
		if (!TheCoopContinue.invited)
			hostCoopRoom();		// the room's init asks the partner (WOLGameSetupMenu)
		return;
	}
	std::vector<OnlineInvite> invites;
	OnlineGetInvites( invites );
	for (size_t each = 0; each < invites.size(); ++each)
	{
		const OnlineInvite &invite = invites[ each ];
		if (IsCoopContinueInvite( invite.mode, invite.nick ))
		{
			DEBUG_LOG(("ONLINE MISSION COOP next: asking about %s's invite to game %d\n", invite.nick.str(), invite.game));
			s_coopAskFrom = invite.from;
			s_coopAskGame = invite.game;
			holdForCoop( FALSE );		// raised every update, it would cover the box
			GSMessageBoxYesNo( UIStyle::capitals( TheGameText->fetch( "GUI:OnlineMissionCoop" ) ),
				TheGameText->fetch( "GUI:CoopContinueAsk" ), coopContinueYes, coopContinueNo );
			return;
		}
	}
}

/// the answer to a co-op room asked for from here, or the join of one: the room over the hub
static void takeCoopRoom( const PeerResponse &resp )
{
	const Bool hosted = resp.peerResponseType == PeerResponse::PEERRESPONSE_CREATESTAGINGROOM;
	const Bool ok = hosted ? resp.createStagingRoom.result == PEERJoinSuccess : resp.joinStagingRoom.ok == PEERTrue;
	s_coopAwaited = FALSE;
	s_controlsLive = TRUE;
	DEBUG_LOG(("ONLINE MISSION COOP room %s ok=%d\n", hosted ? "hosted" : "joined", (Int)ok));
	if (!ok)
	{
		if (hosted)
			TheCoopContinue.until = 0;		// a mission not reached (the corner says so) or maintenance
		else
			TheGameSpyInfo->leaveStagingRoom();
		TheGameSpyInfo->setCurrentGroupRoom( 0 );		// the asking left the chat room (OnlinePeer.cpp): into it again
		s_roomAsked = FALSE;
		OnlineShowMaintenanceRefusal();
		return;
	}
	if (hosted)
	{
		TheGameSpyInfo->markAsStagingRoomHost();
		TheGameSpyInfo->setGameOptions();
	}
	buttonPushed = TRUE;
	TheCoopRoomComing = TRUE;
	TheShell->push( "Menus/GameSpyGameOptionsMenu.wnd" );
}

static void mpRelease( Int x, Int y )
{
	mpLayout();
	for (size_t each = 0; each < s_mpCells.size(); ++each)
	{
		const MpCell cell = s_mpCells[ each ];
		if (!mpInside( mpScreen( cell.at ), x, y ))
			continue;
		switch (cell.kind)
		{
			case MP_SIDE:
				s_mpSide = cell.index;
				s_mpGenerals = FALSE;
				mpRepick();
				break;
			case MP_CAMPAIGN:
				s_mpGenerals = cell.index == 1;
				mpRepick();
				break;
			case MP_GENERAL:
				s_mpGeneral = cell.index;
				mpRepick();
				break;
			case MP_MISSION:
				if (s_mpLanHost || cell.index <= mpDone( mpCampaign() ))
					s_mpMission = cell.index;
				break;
			case MP_DIFFICULTY:
			{
				s_mpDifficulty = cell.index;
				OptionPreferences pref;
				pref.setCampaignDifficulty( s_mpDifficulty );
				pref.write();
				break;
			}
			case MP_BACK:
				closeMissionPicker();
				break;
			case MP_SOLO:
				if (mpCampaign())
				{
					closeMissionPicker();
					startSoloMission();
				}
				break;
			case MP_COOP:
				if (mpCampaign())
				{
					closeMissionPicker();
					hostCoopMission();
				}
				break;
		}
		return;
	}
}

static WindowMsgHandledType missionPickerInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (s_mpSinking)
		return MSG_HANDLED;
	const Int x = (Int)( mData1 & 0xFFFF ), y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	switch (msg)
	{
		case GWM_CHAR:
			if (BitTest( mData2, KEY_STATE_UP ))
			{
				if (mData1 == KEY_ESC)
					closeMissionPicker();
				else if (mData1 == KEY_ENTER || mData1 == KEY_KPENTER)
				{
					closeMissionPicker();
					hostCoopMission();
				}
			}
			break;
		case GWM_LEFT_DOWN:
			s_mpPressed = TRUE;
			break;
		case GWM_LEFT_UP:
			if (s_mpPressed)
				mpRelease( x, y );
			s_mpPressed = FALSE;
			break;
	}
	return MSG_HANDLED;		// nothing under the box sees the mouse or the keys while it is up
}

static WindowMsgHandledType missionPickerSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg == GWM_INPUT_FOCUS)
	{
		if (mData1 == TRUE)
			*(Bool *)mData2 = TRUE;
		return MSG_HANDLED;
	}
	return GameWinDefaultSystem( window, msg, mData1, mData2 );
}

static void openMissionPickerWindow( void )
{
	OptionPreferences pref;
	s_mpDifficulty = max( 0, min( 2, pref.getCampaignDifficulty() ) );
	Int unused = 0;
	s_mpSerial = OnlineGetMissionsDone( AsciiString::TheEmptyString, unused );
	mpRepick();
	s_mpPressed = FALSE;
	s_mpWindow = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_ABOVE, 0, 0,
		TheDisplay->getWidth(), TheDisplay->getHeight(), missionPickerSystem );
	static const char *const NAME = "WOLWelcomeMenu.wnd:MissionPicker";
	s_mpWindow->winGetInstanceData()->m_decoratedNameString = NAME;
	s_mpWindow->winSetWindowId( NAMEKEY( AsciiString( NAME ) ) );
	s_mpWindow->winSetDrawFunc( drawMissionPicker );
	s_mpWindow->winSetInputFunc( missionPickerInput );
	TheWindowManager->winSetModal( s_mpWindow );
	TheWindowManager->winSetFocus( s_mpWindow );
	DEBUG_LOG(("%s MISSIONS picker open side=%d next=%d\n", s_mpLanHost ? "LAN" : "ONLINE", s_mpSide, s_mpMission));
}

static void openMissionPicker( void )
{
	if (s_mpWindow || !OnlineCoopAvailable())
		return;
	s_mpLanHost = NULL;
	OnlineRequestMissions();
	openMissionPickerWindow();
}

void OpenLanMissionPicker( void (*host)( void ) )
{
	if (s_mpWindow || host == NULL)
		return;
	s_mpLanHost = host;
	openMissionPickerWindow();
}

/* -online scripting: -onlinemap "mission:<solo|coop>:<side>:<mission>:<difficulty>[:<general>]" makes the
	 picker's pick and presses SOLO or CO-OP, side 0 USA, 1 GLA, 2 China, 3 Challenge (then the general). */
static void scriptedMission( const AsciiString &script )
{
	char how[ 8 ] = { 0 };
	Int side = 0, mission = 0, difficulty = DIFFICULTY_NORMAL, general = 0;
	const Int read = sscanf( script.str(), "mission:%7[a-z]:%d:%d:%d:%d", how, &side, &mission, &difficulty, &general );
	if (read < 4 || !OnlineCoopAvailable())
	{
		DEBUG_LOG(("ONLINE MISSION script refused '%s' fields=%d coop=%d\n", script.str(), read, (Int)OnlineCoopAvailable()));
		return;
	}
	openMissionPicker();
	s_mpSide = max( 0, min( (Int)MP_CHALLENGE, side ) );
	s_mpGenerals = FALSE;
	s_mpGeneral = s_mpSide == MP_CHALLENGE ? max( 0, min( NUM_GENERALS - 1, general ) ) : -1;
	s_mpMission = mission;
	s_mpDifficulty = max( 0, min( 2, difficulty ) );
	if (strcmp( how, "coop" ) == 0)
		hostCoopMission();
	else
		startSoloMission();
	closeMissionPicker();
}

/// one of the master's keys: hidden or shown, live or grey, its words set only when they change
static void setKey( GameWindow *key, Bool shown, Bool live, const UnicodeString &words )
{
	if (key == NULL)
		return;
	key->winHide( !shown );
	key->winEnable( live );
	if (key->winGetText().compare( words ) != 0)
		GadgetButtonSetText( key, words );
}

/** Every key and pane as the hub stands: PLAY's words and the line under it, which names what it starts, and what
	* goes away in a party, out of the server's reach or on a server without co-op.  Quick Match waits out the
	* server's lock on a player who left a ranked match, loaded mods and a match to go back to. */
static void updateKeys( void )
{
	enum { SECONDS_PER_MINUTE = 60 };
	const Bool party = inParty(), mods = modsLoaded(), awaited = hubBusy();
	const Int lock = OnlineGetQuickMatchLockSeconds();
	UnicodeString words = UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubPlay" ) ), line;
	Bool live;
	if (s_cutOff)
	{
		words = TheGameText->fetch( "GUI:OnlineSignIn" );
		live = TRUE;
	}
	else if (party)
	{
		words = teamKeyWords( "GUI:OnlineHubPlay" );
		line = s_teamLine.isEmpty() ? joined( TheGameText->fetch( "GUI:OnlineHubVsAITitle" ), teamSizeText( s_teamSize ) ) : s_teamLine;
		live = !awaited;
	}
	else
	{
		line = TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" );
		if (lock > 0)
			line.format( TheGameText->fetch( "GUI:OnlineHubQuickMatchLocked" ), lock / SECONDS_PER_MINUTE, lock % SECONDS_PER_MINUTE );
		live = s_controlsLive && lock == 0;
	}
	if (mods && !s_cutOff)
	{
		line = TheGameText->fetch( "GUI:OnlineWithoutMods" );
		live = FALSE;
	}
	setKey( buttonQuickMatch, TRUE, live && !s_rejoinOffered, words );
	homeButton( buttonQuickMatch, !s_rejoinOffered, PLAY_TEXT, line );

	const Bool online = OnlineIsEnabled() && !s_cutOff;
	setKey( buttonPlayAI, online && !party, !awaited && !mods, teamKeyWords( "GUI:OnlineHubVsAITitle" ) );
	setKey( buttonMissions, online && OnlineCoopAvailable() && signedIn(), TRUE,
		UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubMissions" ) ) );
	if (comboBoxAISpeed)
		comboBoxAISpeed->winHide( !online );
	if (s_paneRight)
		s_paneRight->winHide( s_cutOff );
	if (s_paneFriends)
		s_paneFriends->winHide( !s_cutOff && !OnlineFriendsAvailable() );
	if (s_paneParty)
		s_paneParty->winHide( !online || !OnlineTeamAIAvailable() );
	if (s_paneUnit)
		s_paneUnit->winHide( !OnlineIsEnabled() || s_unit.isEmpty() || unitPanelOpen() || chatOpen() );
	s_paneChat->winHide( !online );
	s_entryChat->winHide( !online );

	struct { const char *name; Bool live; } const tabs[] = { { "TabQuickMatch", !party && !s_cutOff }, { "TabCustom", s_controlsLive && !s_cutOff },
		{ "TabLadder", !s_cutOff }, { "TabSkins", !s_cutOff }, { "ButtonMyInfo", !s_cutOff } };
	for (size_t i = 0; i < ARRAY_SIZE( tabs ); ++i)
		if (GameWindow *tab = hubWindow( tabs[ i ].name ))
			tab->winEnable( tabs[ i ].live );
}

static void pressPlayKey( void )
{
	if (s_cutOff)
		leaveForLogin( FALSE );
	else if (inParty())
		pressPlay();
	else
		hubLeave( UIStyle::ONLINE_TAB_QUICK_MATCH );
}

/// the page's own draw, before its panes: the head, and in a party, whose PLAY is the lit key, what the two combos
/// are for in PLAY VS AI's place
static void drawHome( GameWindow *window, WinInstanceData *instData )
{
	homeHead( s_stageOpen );
	if (buttonPlayAI == NULL || !buttonPlayAI->winIsHidden() || comboBoxTeamSize == NULL || comboBoxTeamSize->winIsHidden())
		return;
	Int x, y, w, h;
	buttonPlayAI->winGetScreenPosition( &x, &y );
	buttonPlayAI->winGetSize( &w, &h );
	homeWords( TheGameText->fetch( "GUI:OnlineHubVsAITitle" ), homeFont( UIStyle::MENU_TEXT_BODY ), x, y + h / 2, UIStyle::MUTED, HOME_LEFT, w );
}

Bool WOLWelcomeMenuShowing( void )
{
	return s_showing;
}

void WOLWelcomeMenuSignOut( void )
{
	s_signOutAsked = TRUE;
}

static Bool raiseMessageBoxes = FALSE;
//-------------------------------------------------------------------------------------------------
/** Initialize the WOL Welcome Menu */
//-------------------------------------------------------------------------------------------------
void WOLWelcomeMenuInit( WindowLayout *layout, void *userData )
{
	nextScreen = NULL;
	buttonPushed = FALSE;
	isShuttingDown = FALSE;
	s_joiningRoom = FALSE;
	s_cutOff = FALSE;
	s_signOutAsked = FALSE;
	s_coopAwaited = FALSE;
	WOLLobbyMenuHostOnEntry( -1 );		// a room asked for on the last visit whose lobby never came
	WOLLobbyMenuJoinOnEntry( 0 );
	DEBUG_LOG(("ONLINE HUB open coopNext=%d host=%d\n", (Int)CoopContinueLive(), (Int)TheCoopContinue.host));

	parentWOLWelcome = hubWindow( "WOLWelcomeMenuParent", &parentWOLWelcomeID );
	if (parentWOLWelcome)
		parentWOLWelcome->winClearStatus( WIN_STATUS_NO_FOCUS );		// EA's flag: with it no winSetFocus lands, and Esc is lost
	buttonBack = hubWindow( "ButtonBack", &buttonBackID );
	buttonQuickMatch = hubWindow( "ButtonQuickMatch", &buttonQuickMatchID );
	buttonPlayAI = hubWindow( "ButtonPlayVsAI", &buttonPlayAIID );
	buttonMissions = hubWindow( "ButtonMissions", &buttonMissionsID );
	// shown while the server offers a match still running (refreshRejoin)
	buttonRejoin = hubWindow( "ButtonRejoin", &buttonRejoinID );
	s_rejoinAsked = FALSE;
	s_rejoinNote.clear();

	// the master's frame: the tabs with Home open, the head on the panel before the panes, every key and combo in
	// the language
	GameWindow *myCard = hubWindow( "ButtonMyInfo", &buttonMyInfoID ), *panel = hubWindow( "GadgetParent" );
	UIStyle::onlinePageInit( parentWOLWelcome, "WOLWelcomeMenu.wnd", UIStyle::ONLINE_TAB_HOME );
	if (panel)
		panel->winSetDrawFunc( drawHome );
	homePlace( panel );
	if (myCard)
		myCard->winSetDrawFunc( drawMyCard );
	s_paneRight = hubWindow( "CardRight" );
	homePane( s_paneRight, drawRight );
	s_paneFriends = hubWindow( "CardFriends" );
	homePane( s_paneFriends, drawFriends, scrollFriends );
	s_paneParty = hubWindow( "CardParty" );
	homePane( s_paneParty, drawParty );
	s_paneUnit = hubWindow( "CardUnit" );
	homePane( s_paneUnit, drawUnit );
	s_panelUnit = hubWindow( "PanelUnit" );
	homePane( s_panelUnit, drawUnitPanel );
	s_entryUnitName = hubWindow( "EntryUnitName" );
	initChat();
	s_lastMatchAt = s_lastMatchSerial = 0;
	s_unit.clear();
	s_stageUnit.clear();
	s_stageOpen = FALSE;
	s_friendsFirst = 0;
	s_offlineOpen = FALSE;
	s_portraitsAsked.clear();
	struct { GameWindow *key; Bool primary; Int text; } const keys[] = { { buttonBack, FALSE, KEY_TEXT }, { buttonPlayAI, FALSE, KEY_TEXT },
		{ buttonMissions, FALSE, KEY_TEXT }, { buttonRejoin, TRUE, REJOIN_TEXT } };
	for (size_t i = 0; i < ARRAY_SIZE( keys ); ++i)
	{
		if (keys[ i ].key == NULL)
			continue;
		homeButton( keys[ i ].key, keys[ i ].primary, keys[ i ].text );
		GadgetButtonSetText( keys[ i ].key, UIStyle::capitals( keys[ i ].key->winGetText() ) );
	}
	// Team vs AI's size, on a server with it (updateTeam), and the speed it and Play vs AI ask for
	comboBoxTeamSize = hubWindow( "ComboBoxTeamSize" );
	UIStyle::setMenuComboBox( comboBoxTeamSize );
	UIStyle::setMenuComboField( comboBoxTeamSize );
	if (comboBoxTeamSize)
		GadgetComboBoxSetFont( comboBoxTeamSize, homeFont( UIStyle::MENU_TEXT_BODY ) );
	s_teamShownSize = s_teamListSmallest = -1;
	comboBoxAISpeed = hubWindow( "ComboBoxGameSpeed" );
	if (comboBoxAISpeed)
	{
		PopulatePlayerGameSpeedComboBox( comboBoxAISpeed, aiGameSpeed() );
		UIStyle::setMenuComboBox( comboBoxAISpeed );
		UIStyle::setMenuComboField( comboBoxAISpeed );
		GadgetComboBoxSetFont( comboBoxAISpeed, homeFont( UIStyle::MENU_TEXT_BODY ) );
	}
	s_army = readQuickMatchArmy();
	s_mySide = s_army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_army )->getBaseSide() : AsciiString( "Random" );
	OnlineSetMissionLive( FALSE );		// a mission the hub started alone is over once it is back
	s_aiRefusal.clear();
	s_myInfo = OnlinePlayerInfo();		// another account may have signed in
	s_myHistory = OnlineHistory();

	Bool serviceOnline = FALSE;
#ifdef ZH_ONLINE
	serviceOnline = OnlineBridge_IsConfigured();
#endif
	if (serviceOnline)
	{
		// lobbies and custom games only, and the service's connections need no firewall detection
		static const char *const theirs[] = { "ButtonQuickMatch", "TabQuickMatch", "TabLadder", "TabSkins" };
		for (size_t i = 0; i < sizeof(theirs) / sizeof(theirs[0]); ++i)
			if (GameWindow *win = hubWindow( theirs[i] ))
				win->winHide(TRUE);
	}
	// -online: every packet goes through our relay, so EA's firewall probe (against its dead mangler
	// servers) has nothing to find, signed in or not.  My card's numbers and the right column's arrive
	// after the screen drew; signed out, the first update leaves for the login.
	else if (OnlineIsEnabled())
	{
		if (signedIn())
		{
			OnlineRequestStats(TheGameSpyInfo->getLocalName());
			OnlineRequestHistory( 0, ONLINE_HISTORY_QM, FORM_RESULTS );
			OnlineRequestHistory( 0, ONLINE_HISTORY_ALL, 1 );
			readUnit();
			OnlineRequestLadder( 0 );
			OnlineRequestMissions();		// nothing on a server without co-op
			// the custom games for the day's game's counts: games.watch, answered as the lobby's list (PEER_CLEAR
			// first, then a game a line, then each change); the lobby asks again over it
			s_rooms.clear();
			if (TheGameSpyPeerMessageQueue)
			{
				PeerRequest req;
				req.peerRequestType = PeerRequest::PEERREQUEST_STARTGAMELIST;
				req.gameList.restrictGameList = FALSE;
				TheGameSpyPeerMessageQueue->addRequest( req );
			}
		}
	}
	else
	{
		if (TheFirewallHelper == NULL) {
			TheFirewallHelper = createFirewallHelper();
		}
		if (TheFirewallHelper->detectFirewall() == TRUE) {
			// don't need to detect firewall, already been done.
			delete TheFirewallHelper;
			TheFirewallHelper = NULL;
		}
	}

	// Show Menu
	layout->hide( FALSE );
	s_coopAskFrom = s_coopAskGame = 0;		// a box the last hub left unanswered went with it
	holdForCoop( CoopContinueLive() );

	// Set Keyboard to Main Parent
	TheWindowManager->winSetFocus( parentWOLWelcome );

	s_controlsLive = TheGameSpyInfo->gotGroupRoomList();
	TheShell->showShellMap(TRUE);
	updateUnit();
	updateKeys();

	// -online keeps no locale and shows none, so it does not ask for one
	GameSpyMiscPreferences cPref;
	if ((cPref.getLocale() < LOC_MIN || cPref.getLocale() > LOC_MAX) && !OnlineIsEnabled())
	{
		GameSpyOpenOverlay(GSOVERLAY_LOCALESELECT);
	}

	raiseMessageBoxes = TRUE;
	if (s_coopHold == NULL)		// the fade draws the hub over every window, the hold's too
		TheTransitionHandler->setGroup("WOLWelcomeMenuFade");

	// the score screen's Play again lands here
	if (s_playOnEntry)
	{
		s_playOnEntry = FALSE;
		if (OnlineIsEnabled() && buttonPlayAI && signedIn())
			pressPlay();
	}

} // WOLWelcomeMenuInit

//-------------------------------------------------------------------------------------------------
/** WOL Welcome Menu shutdown method */
//-------------------------------------------------------------------------------------------------
void WOLWelcomeMenuShutdown( WindowLayout *layout, void *userData )
{
	s_showing = FALSE;
	closeMissionPicker();
	closeUnitPanel( FALSE );
	closeChat();
	if (OnlineIsEnabled() && !s_toLobby && TheGameSpyInfo && TheGameSpyPeerMessageQueue)
		TheGameSpyInfo->leaveGroupRoom();

	if (TheFirewallHelper != NULL) {
		delete TheFirewallHelper;
		TheFirewallHelper = NULL;
	}

	isShuttingDown = TRUE;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();
	if (s_coopHold == NULL)		// under the hold the hub never faded in, and it leaves unseen
		TheTransitionHandler->reverse("WOLWelcomeMenuFade");


	RaiseGSMessageBox();
}  // WOLWelcomeMenuShutdown


//-------------------------------------------------------------------------------------------------
/** WOL Welcome Menu update method */
//-------------------------------------------------------------------------------------------------
void WOLWelcomeMenuUpdate( WindowLayout * layout, void *userData)
{
	// We'll only be successful if we've requested to 
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);

	if (s_coopHold)
		s_coopHold->winBringToTop();

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = FALSE;
	}

	if (TheFirewallHelper != NULL)
	{
		if (TheFirewallHelper->behaviorDetectionUpdate())
		{
			TheWritableGlobalData->m_firewallBehavior = TheFirewallHelper->getFirewallBehavior();

			TheFirewallHelper->writeFirewallBehavior();

			TheFirewallHelper->flagNeedToRefresh(FALSE); // 2/19/03 BGC, we're done, so we don't need to refresh the NAT anymore.
			
			// we are now done with the firewall helper
			delete TheFirewallHelper;
			TheFirewallHelper = NULL;
		}
	}

	// The shell updates every layout on its stack, hidden ones too.  Only the hub on top and showing reads
	// the queues: covered (a page pushed over it, Quick Match pushed by a score screen over a hub that
	// hideShell hid for a match and whose init never ran since) it would eat that page's messages.
	const Bool showing = TheShell->top() == layout && !layout->isHidden();
	s_showing = showing && !buttonPushed;
	if (s_showing)
		homeTick();
	if (s_showing && TheShell->isAnimFinished() && TheGameSpyPeerMessageQueue)
	{
		// -online: the login went under a page over the hub (that page reset the info and popped back
		// here), or after a game: the login screen, not a hub of dead numbers.  Here and not from init,
		// whose pop the shell's own pop in progress would swallow.
		const Bool signOut = s_signOutAsked && !s_aiAsked;		// leaving while ai.start is out would open a match nobody plays
		if (OnlineIsEnabled() && !s_cutOff && (signOut || !signedIn()))
		{
			s_signOutAsked = FALSE;
			leaveForLogin( signOut );
			return;
		}

		if (OnlineIsEnabled() && !buttonPushed && !s_cutOff)
			joinChatRoom();
		HandleBuddyResponses();
		HandlePersistentStorageResponses();

		Int allowedMessages = TheGameSpyInfo->getMaxMessagesPerUpdate();
		Bool sawImportantMessage = FALSE;
		PeerResponse resp;
		while (allowedMessages-- && !sawImportantMessage && TheGameSpyPeerMessageQueue->getResponse( resp ))
		{
			switch (resp.peerResponseType)
			{
			case PeerResponse::PEERRESPONSE_GROUPROOM:
				{
					GameSpyGroupRoom room;
					room.m_groupID = resp.groupRoom.id;
					room.m_maxWaiting = resp.groupRoom.maxWaiting;
					room.m_name = resp.groupRoomName.c_str();
					room.m_translatedName = UnicodeString(u"TEST");
					room.m_numGames = resp.groupRoom.numGames;
					room.m_numPlaying = resp.groupRoom.numPlaying;
					room.m_numWaiting = resp.groupRoom.numWaiting;
					TheGameSpyInfo->addGroupRoom( room );
					if (room.m_groupID == 0 && !s_joiningRoom)
					{
						s_controlsLive = TRUE;
					}
				}
				break;
			case PeerResponse::PEERRESPONSE_JOINGROUPROOM:
				{
					sawImportantMessage = TRUE;
					const Bool forLobby = s_joiningRoom;		// not the chat line's alone
					s_joiningRoom = s_quietJoin = FALSE;
					if (forLobby)
						s_controlsLive = TRUE;
					if (resp.joinGroupRoom.ok)
					{
						TheGameSpyInfo->setCurrentGroupRoom(resp.joinGroupRoom.id);
						if (OnlineIsEnabled())
							DEBUG_LOG(("ONLINE LOBBY joined room=%d\n", resp.joinGroupRoom.id));
						if (forLobby)
							openLobby();
					}
					else if (forLobby)
					{
						WOLLobbyMenuHostOnEntry( -1 );
						WOLLobbyMenuJoinOnEntry( 0 );
						GSMessageBoxOk( TheGameText->fetch("GUI:GSErrorTitle"), TheGameText->fetch("GUI:GSGroupRoomJoinFail") );
					}
				}
				break;
			case PeerResponse::PEERRESPONSE_DISCONNECT:
				{
					sawImportantMessage = TRUE;
					GameSpyCloseAllOverlays();
					if (OnlineIsEnabled())
					{
						// the home stays and says so; its key signs in again (updateKeys)
						s_cutOff = TRUE;
						s_controlsLive = s_joiningRoom = s_aiAsked = FALSE;
						s_aiWaitLine.clear();
						closeMissionPicker();
						closeUnitPanel( FALSE );
						closeChat();
						break;
					}
					UnicodeString title, body;
					AsciiString disconMunkee;
					disconMunkee.format("GUI:GSDisconReason%d", resp.discon.reason);
					title = TheGameText->fetch( "GUI:GSErrorTitle" );
					body = TheGameText->fetch( disconMunkee );
					GSMessageBoxOk( title, body );
					TheShell->pop();
				}
				break;
			case PeerResponse::PEERRESPONSE_CREATESTAGINGROOM:
			case PeerResponse::PEERRESPONSE_JOINSTAGINGROOM:
				sawImportantMessage = TRUE;
				takeCoopRoom( resp );		// only a co-op room is hosted or joined from the hub
				break;
			default:
				if (!takeChat( resp ))
					takeRoom( resp );		// games.watch's list, for the day's game
				break;
			}
		}

		// -online: Play vs AI's answer, then the match to go back to, the team's search and the keys as they stand
		if (OnlineIsEnabled() && !buttonPushed)
		{
			if (!s_cutOff)
			{
				WOLPlayVsAIUpdate();
				updateChat();
			}
			refreshRejoin();
			updateTeam();
			updateUnit();
			if (s_coopHold && ( !CoopContinueLive() || Clock_Milliseconds() - s_coopHoldSince > COOP_HOLD_MS ))
				holdForCoop( FALSE );
			continueCoop();
		}
		updateKeys();

		// -online scripting: once per process, the click a player would make next.  -quickmatch opens Quick
		// Match; -onlinehost, -onlinejoin and -onlinesay go to the lobby, which carries them on.
		static Bool s_onlineAutoDone = FALSE;
		const Bool missionScript = TheGlobalData->m_onlineMap.startsWithNoCase( "mission:" );
		if (OnlineIsEnabled() && !s_onlineAutoDone && !buttonPushed && TheGameSpyInfo->gotGroupRoomList()
			&& (s_controlsLive || !missionScript))
		{
			s_onlineAutoDone = TRUE;
			if (TheGlobalData->m_quickMatchOnStart)
			{
				DEBUG_LOG(("ONLINE WELCOME to=quickmatch\n"));
				hubLeave( UIStyle::ONLINE_TAB_QUICK_MATCH );
			}
			else if (missionScript)
				scriptedMission( TheGlobalData->m_onlineMap );
			else if (TheGlobalData->m_onlineHostGame.isNotEmpty() || TheGlobalData->m_onlineJoinGame.isNotEmpty()
				|| TheGlobalData->m_onlineSay.isNotEmpty())
			{
				DEBUG_LOG(("ONLINE WELCOME to=lobby\n"));
				joinRoom();
			}
		}
	}

}// WOLWelcomeMenuUpdate

//-------------------------------------------------------------------------------------------------
/** WOL Welcome Menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLWelcomeMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (buttonPushed || s_aiAsked)		// leaving while ai.start is out would open a match nobody plays
				break;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					if( unitPanelOpen() || chatOpen() )
					{
						if( BitTest( state, KEY_STATE_UP ) )
						{
							closeUnitPanel( FALSE );
							closeChat();
						}
						return MSG_HANDLED;
					}

					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																							(WindowMsgData)buttonBack, buttonBackID );

					}  // end if

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}  // end escape

			}  // end switch( key )

		}  // end char

	}  // end switch( msg )

	return MSG_IGNORED;
}// WOLWelcomeMenuInput

//-------------------------------------------------------------------------------------------------
/** WOL Welcome Menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLWelcomeMenuSystem( GameWindow *window, UnsignedInt msg, 
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;

	switch( msg )
	{
		
		
		case GWM_CREATE:
			{
				
				break;
			} // case GWM_DESTROY:

		case GWM_DESTROY:
			{
				break;
			} // case GWM_DESTROY:

		case GWM_INPUT_FOCUS:
			{	
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}//case GWM_INPUT_FOCUS:

		case GCM_SELECTED:
			{
				// Play vs AI's speed, kept for the next Play and the score screen's Play again
				if ((GameWindow *)mData1 == comboBoxAISpeed)
				{
					QuickMatchPreferences pref;
					pref.setInt( "AIGameSpeed", PlayerGameSpeedFromComboBox( comboBoxAISpeed, RETAIL_GAME_SPEED_PERCENT ) );
					pref.write();
				}
				// Team vs AI's size: the row's data, never under the party's (the rows start there)
				else if (comboBoxTeamSize != NULL && (GameWindow *)mData1 == comboBoxTeamSize)
				{
					Int row = -1;
					GadgetComboBoxGetSelectedPos( comboBoxTeamSize, &row );
					if (row >= 0)
						s_teamSize = (Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxTeamSize, row );
				}
				break;
			}

		case GBM_SELECTED:
			{
				if (buttonPushed || s_aiAsked)		// the server's answer to Play vs AI comes first
					break;

				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				// a room join is out: the lobby is about to go up, and only the way off the service still answers
				if (s_joiningRoom && controlID != buttonBackID)
					break;
				if (UIStyle::onlineTabClicked( control, hubLeave ))
					break;

				if ( controlID == buttonBackID )
				{
					logOut();
					buttonPushed = TRUE;
					TheShell->pop();
				}
				else if (controlID == buttonQuickMatchID)
				{
					pressPlayKey();
				}
				else if (controlID == buttonMyInfoID )
				{
					lookAt( TheGameSpyInfo->getLocalProfileID(), TheGameSpyInfo->getLocalName() );
				}
				else if (controlID == buttonPlayAIID)
				{
					pressPlay();
				}
				else if (controlID == buttonMissionsID)
				{
					openMissionPicker();
				}
				else if (controlID == buttonRejoinID)
				{
					pressRejoin();
				}
				break;
			}// case GBM_SELECTED:
	
		case GEM_EDIT_DONE:
			{
				if ((GameWindow *)mData1 == s_entryUnitName)
					closeUnitPanel( TRUE );
				else if ((GameWindow *)mData1 == s_entryChat)
					sayLine();
				break;
			}
		default:
			return MSG_IGNORED;

	}//Switch

	return MSG_HANDLED;
}// WOLWelcomeMenuSystem
