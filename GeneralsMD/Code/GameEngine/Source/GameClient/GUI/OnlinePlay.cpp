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

// FILE: OnlinePlay.cpp ///////////////////////////////////////////////////////////////////////////
//
// PLAY on every online page (OnlinePlay.h): the picks, the side bar, Play vs AI and Team vs AI, the Quick
// Match search and the opponent it finds.  Lengths are at 1080, inside a pane from its top left (OnlineHome.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <random>
#include <vector>

#include "Lib/Clock.h"
#include "Lib/WideCharFns.h"
#include "Common/AudioEventRTS.h"
#include "Common/CommandLine.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuickmatchPreferences.h"
#include "Common/RandomValue.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineChat.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/Shell.h"
#include "GameClient/TankSkin.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

enum { MILLISECONDS = 1000, SECONDS_PER_MINUTE = 60 };

static OnlinePlayPage s_page;					///< parent NULL while no page has the module
static GameWindow *s_foot = NULL;			///< PLAY, and the search line over it while there is one
static GameWindow *s_bar = NULL;			///< the side bar and the darkened page beside it
static GameWindow *s_over = NULL;			///< over the whole screen, on top of every window: the opponent found
static UnsignedInt s_barSince = 0;		///< when the bar opened, for its slide
static Bool s_launching = FALSE;			///< a match is loading: no key answers until the next page
static Bool s_missionsAsked = FALSE;
static Bool s_pageKeyed = FALSE;			///< the page has a key of its own in PLAY's place
static OnlinePlayKey s_pageKey;

static UnicodeString joined( const UnicodeString &first, const UnicodeString &second )
{
	UnicodeString text;
	text.format( u"%s \x00B7 %s", first.str(), second.str() );
	return text;
}

static UnicodeString fromServer( const AsciiString &text )
{
	return UnicodeString( MultiByteToWideCharSingleLine( text.str() ).c_str() );
}

/// the words with the city of the server he is on after them
static UnicodeString joinedCity( const UnicodeString &words )
{
	AsciiString name, city;
	Int ms = -1;
	return OnlineGetServerInfo( name, city, ms ) ? joined( words, fromServer( city.isNotEmpty() ? city : name ) ) : words;
}

static UnicodeString clockText( Int seconds )
{
	UnicodeString text;
	text.format( u"%d:%02d", seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE );
	return text;
}

static Bool signedIn( void )
{
	return TheGameSpyInfo && TheGameSpyInfo->getLocalProfileID() != 0 && !TheGameSpyInfo->isDisconnectedAfterGameStart( NULL );
}

//-------------------------------------------------------------------------------------------------
// The picks, kept in QuickMatch.ini.
//-------------------------------------------------------------------------------------------------

/// the armies Quick Match offers, a side and its three generals in a row
enum { ARMIES = 12, ARMIES_OF_A_SIDE = 4, NOT_OFFERED = -2 };
static const struct { const char *side, *name; } ARMY[ ARMIES ] = {
	{ "America", "GUI:USA" }, { "AmericaSuperWeaponGeneral", "GUI:OnlineCardArmyUsaSuper" },
	{ "AmericaLaserGeneral", "GUI:OnlineCardArmyUsaLaser" }, { "AmericaAirForceGeneral", "GUI:OnlineCardArmyUsaAir" },
	{ "China", "GUI:China" }, { "ChinaTankGeneral", "GUI:OnlineCardArmyChinaTank" },
	{ "ChinaInfantryGeneral", "GUI:OnlineCardArmyChinaInf" }, { "ChinaNukeGeneral", "GUI:OnlineCardArmyChinaNuke" },
	{ "GLA", "GUI:GLA" }, { "GLAToxinGeneral", "GUI:OnlineCardArmyGlaToxin" },
	{ "GLADemolitionGeneral", "GUI:OnlineCardArmyGlaDemo" }, { "GLAStealthGeneral", "GUI:OnlineCardArmyGlaStealth" } };
/// qm.join's colour is a MultiplayerColor under this; the server turns any other into Random
static const Int QM_COLORS = 13;

enum PlayChoice { CHOICE_NONE, CHOICE_ARMY, CHOICE_MAPS };		///< the picks open under their banner

struct PoolMap
{
	AsciiString name;
	const MapMetaData *data;		///< NULL for one not installed here
	Bool ticked;								///< an unticked map is a veto
	Bool pictureAsked;
	const Image *picture;
};

static Int s_template[ ARMIES ];										///< each army's player template, or NOT_OFFERED
static Int s_army = PLAYERTEMPLATE_RANDOM;
static Int s_color = -1;														///< a MultiplayerColor, -1 for Random
static Int s_rankedSpeed = RETAIL_GAME_SPEED_PERCENT, s_computerSpeed = RETAIL_GAME_SPEED_PERCENT;
static std::vector<PoolMap> s_pool;									///< the server's whole pool, in its order: qm.join's indices
static OnlinePlayMode s_mode = ONLINE_PLAY_RANKED;
static Int s_choice[ ONLINE_PLAY_MODES ] = { CHOICE_NONE, CHOICE_NONE, CHOICE_NONE, CHOICE_ARMY };
static Bool s_colorsOpen = FALSE;
static Int s_mapNamed = -1;													///< the map under the pointer, or the last one pressed on a phone

static Int armyOf( Int playerTemplate )
{
	for (Int i = 0; i < ARMIES; ++i)
		if (playerTemplate >= 0 && s_template[ i ] == playerTemplate)
			return i;
	return -1;
}

static UnicodeString armyName( Int playerTemplate )
{
	const Int army = armyOf( playerTemplate );
	return TheGameText->fetch( army >= 0 ? ARMY[ army ].name : "GUI:QMRandomArmy" );
}

static const Image *armyFace( Int playerTemplate )
{
	return playerTemplate >= 0 ? UIStyle::factionPortrait( ThePlayerTemplateStore->getNthPlayerTemplate( playerTemplate ) ) : NULL;
}

static AsciiString armyServerName( void )
{
	const PlayerTemplate *army = s_army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( s_army ) : NULL;
	return army ? army->getName() : AsciiString( "Random" );
}

static Int s_partyWas = 0;									///< the party's size as the last pass saw it
static Int s_aloneSize = 1;									///< the size and the game picked before a party took them
static OnlinePlayMode s_aloneMode = ONLINE_PLAY_RANKED;

static void loadPicks( void )
{
	std::vector<Int> offered;
	GetRandomDraw( PLAYERTEMPLATE_RANDOM, FALSE, offered );
	for (Int i = 0; i < ARMIES; ++i)
	{
		s_template[ i ] = NOT_OFFERED;
		for (size_t t = 0; t < offered.size(); ++t)
			if (ThePlayerTemplateStore->getNthPlayerTemplate( offered[ t ] )->getSide() == ARMY[ i ].side)
				s_template[ i ] = offered[ t ];
	}

	QuickMatchPreferences pref;
	s_army = armyOf( pref.getSide() ) >= 0 ? pref.getSide() : PLAYERTEMPLATE_RANDOM;
	// kept as the place in the old colour list: Random, then the colours
	const Int color = pref.getColor() - 1;
	s_color = color >= 0 && color < min( QM_COLORS, TheMultiplayerSettings->getNumColors() ) ? color : -1;
	s_rankedSpeed = OnlineMatchSpeed( pref.getInt( "GameSpeed", RETAIL_GAME_SPEED_PERCENT ) );
	s_computerSpeed = OnlineMatchSpeed( pref.getInt( "AIGameSpeed", RETAIL_GAME_SPEED_PERCENT ) );
	if (s_partyWas < 2)
		s_mode = pref.getInt( "PlayMode", ONLINE_PLAY_RANKED ) == ONLINE_PLAY_COMPUTER ? ONLINE_PLAY_COMPUTER : ONLINE_PLAY_RANKED;

	s_pool.clear();
	std::list<AsciiString> names = TheGameSpyConfig->getQMMaps();
	for (std::list<AsciiString>::const_iterator it = names.begin(); it != names.end(); ++it)
	{
		PoolMap map;
		map.name = *it;
		AsciiString lower = *it;
		lower.toLower();
		map.data = TheMapCache->findMap( lower );
		map.ticked = pref.isMapSelected( *it );
		map.pictureAsked = FALSE;
		map.picture = NULL;
		s_pool.push_back( map );
	}
}

static void savePicks( void )
{
	QuickMatchPreferences pref;
	pref.setSide( s_army );
	pref.setColor( s_color + 1 );
	pref.setInt( "GameSpeed", s_rankedSpeed );
	pref.setInt( "AIGameSpeed", s_computerSpeed );
	pref.setInt( "PlayMode", s_partyWas < 2 ? s_mode : s_aloneMode );
	for (size_t i = 0; i < s_pool.size(); ++i)
		pref.setMapSelected( s_pool[ i ].name, s_pool[ i ].ticked );
	pref.write();
}

Int onlinePlayArmy( void )
{
	return s_army;
}

static Int countMaps( Bool tickedOnly )
{
	Int count = 0;
	for (size_t i = 0; i < s_pool.size(); ++i)
		count += s_pool[ i ].data != NULL && ( s_pool[ i ].ticked || !tickedOnly );
	return count;
}

//-------------------------------------------------------------------------------------------------
// The party, which decides what may be played: Quick Match is one player's.
//-------------------------------------------------------------------------------------------------
static Int s_teamSize = 1;									///< humans a side against the computer; 1 is the 1v1
static UnsignedInt s_teamQueuedAt = 0;			///< when the team's queue took us, for its clock

static Int partySize( void )
{
	if (!OnlineTeamAIAvailable())
		return 0;
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	return (Int)party.size();
}

static Bool inParty( void )
{
	return partySize() >= 2;
}

/// the size held at the party's while there is one, and the player's own again after it
static void followParty( void )
{
	const Int members = partySize();
	if (members >= 2 && s_partyWas < 2)
	{
		s_aloneSize = s_teamSize;
		s_aloneMode = s_mode;
		s_mode = ONLINE_PLAY_COMPUTER;
	}
	else if (members < 2 && s_partyWas >= 2)
	{
		s_teamSize = s_aloneSize;
		s_mode = s_aloneMode;
	}
	s_partyWas = members;
	if (!OnlineTeamAIAvailable())
		s_teamSize = 1;
	s_teamSize = max( s_teamSize, min( members, (Int)ONLINE_TEAM_SEATS ) );

	const Bool queued = OnlineTeamAIAvailable() && OnlineGetTeamAIQueue() > 0;
	if (!queued)
		s_teamQueuedAt = 0;
	else if (s_teamQueuedAt == 0)
		s_teamQueuedAt = max( 1u, Clock_Milliseconds() );
}

static UnicodeString sizeText( Int size )
{
	UnicodeString text;
	text.format( u"%dv%d", size, size );
	return text;
}

/// why that game cannot be started now, empty when it can
static UnicodeString heldWords( OnlinePlayMode mode )
{
	// a run with mods loaded plays custom rooms only (docs/plans/MOD-DISTRIBUTION.md)
	if (CommandLine_modSet().isNotEmpty())
		return TheGameText->fetch( "GUI:OnlineWithoutMods" );
	if (mode != ONLINE_PLAY_RANKED)
		return UnicodeString::TheEmptyString;
	if (inParty())
		return TheGameText->fetch( "GUI:OnlineInParty" );
	const Int lock = OnlineGetQuickMatchLockSeconds();
	UnicodeString words;
	if (lock > 0)
		words.format( TheGameText->fetch( "GUI:QMLocked" ), lock / SECONDS_PER_MINUTE, lock % SECONDS_PER_MINUTE );
	return words;
}

//-------------------------------------------------------------------------------------------------
// Play vs AI.  Its key asks the server, and the tick hands the answer on: a 1v1 skirmish against one computer
// player as strong as the player's AI rating, on the map and seed the server picked, or the server's reason not
// to.  OnlineQueues.h has the lines.  Team vs AI (docs/plans/TEAM-VS-AI.md) is the same key for a party, and a
// queue for a team the party cannot fill.
//-------------------------------------------------------------------------------------------------
static Bool s_computerAsked = FALSE;					///< ai.start is out
static UnsignedInt s_computerAskedAt = 0;
static Int s_computerArmy = PLAYERTEMPLATE_RANDOM;	///< the army it named, which the player then plays
static UnicodeString s_note;									///< over PLAY: a wait, a refusal, an opponent who did not come
static UnsignedInt s_noteUntil = 0;						///< when it goes by itself, 0 for the next press

static void note( const UnicodeString &words, UnsignedInt forMs = 0 )
{
	s_note = words;
	s_noteUntil = forMs ? max( 1u, Clock_Milliseconds() + forMs ) : 0;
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
	player.setState( SLOT_PLAYER, fromServer( TheGameSpyInfo->getLocalName() ) );
	player.setPlayerTemplate( s_computerArmy );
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
		md->m_fileName.str(), ai.seed, ai.aiRating, (Int)rung, s_computerArmy, ai.speed));
	return TRUE;
}

void onlinePlayComputer( void )
{
	if (s_computerAsked)
		return;
	s_computerArmy = s_army;
	OnlineRequestAIMatch( armyServerName(), s_computerSpeed );
	s_computerAsked = TRUE;
	s_computerAskedAt = Clock_Milliseconds();
	note( TheGameText->fetch( "GUI:OnlineAIAsking" ) );
}

/// ai.refused's reason in words, or the map a READY names that this game does not have
static UnicodeString refusalWords( OnlineAIMatchState state, const OnlineAIMatch &ai )
{
	UnicodeString words, detail;
	if (state == ONLINE_AI_READY)
	{
		detail.translate( ai.map );
		words.format( TheGameText->fetch( "GUI:OnlineAIMapMissing" ), detail.str() );
		return words;
	}
	// a reason the strings name has its own sentence; any other is quoted in the general one
	AsciiString label, until;
	label.format( "GUI:OnlineAIRefused_%s", ai.reason.str() );
	if (ai.reason == "maintenance")
	{
		OnlineTakeMaintenanceRefusal( until );		// the error names no time, the notice in force does
		return OnlineMaintenanceText( until );
	}
	if (UIStyle::hasText( label.str() ))
		return TheGameText->fetch( label );
	detail.translate( ai.reason );
	words.format( TheGameText->fetch( "GUI:OnlineAIRefused" ), detail.str() );
	return words;
}

/// the answer to Play vs AI as it comes, and a party member's own ask
static void updateComputer( void )
{
	// Team vs AI: a party member pressed PLAY, and this one answers with the army it would play; the match's
	// ai.ready then comes here unasked
	AsciiString teamAsk, teamFrom;
	if (OnlineTakeTeamAsk( teamAsk, teamFrom ))
		OnlineAnswerTeamAsk( teamAsk, armyServerName() );
	if (!s_computerAsked && !OnlineIsTeamAIMatchReady())
		return;
	OnlineAIMatch ai;
	const OnlineAIMatchState state = OnlineGetAIMatch( ai );
	if (state == ONLINE_AI_WAITING)
	{
		// a team start waits up to 15 s on the party's games; past AI_ASK_SLOW_MS the line says the server is slow.
		// ponytail: no give-up, a late ai.ready still starts the match (giving up would leave it open, a loss)
		static const UnsignedInt AI_ASK_SLOW_MS = 30000;
		const UnicodeString &slow = TheGameText->fetch( "GUI:OnlineAIStillWaiting" );
		if (s_computerAsked && Clock_Milliseconds() - s_computerAskedAt > AI_ASK_SLOW_MS && s_note.compare( slow ) != 0)
		{
			note( slow );
			DEBUG_LOG(("ONLINE AI WAITING over %u ms\n", AI_ASK_SLOW_MS));
		}
		return;
	}
	s_computerAsked = FALSE;
	note( UnicodeString::TheEmptyString );
	if (state == ONLINE_AI_READY && startAIMatch( ai ))
	{
		s_launching = TRUE;
		return;
	}
	if (state != ONLINE_AI_READY && state != ONLINE_AI_REFUSED)
		return;
	if (state == ONLINE_AI_READY)
	{
		OnlineDropAIMatch();
		DEBUG_LOG(("ONLINE AI START map=%s missing\n", ai.map.str()));
	}
	note( refusalWords( state, ai ) );
	DEBUG_LOG(("ONLINE AI REFUSED %s\n", WideCharAsUtf8( s_note.str() ).str()));
}

/// a team bigger than the party, or than a lone player, is found by the server's queue
static Bool wantsTeam( void )
{
	return OnlineTeamAIAvailable() && s_teamSize > max( 1, partySize() );
}

static void startComputer( void )
{
	if (!wantsTeam())
	{
		onlinePlayComputer();
		return;
	}
	s_computerArmy = s_army;
	OnlineQueueTeamAI( s_teamSize, armyServerName(), s_computerSpeed );
}

//-------------------------------------------------------------------------------------------------
// The Quick Match search and the opponent it finds.
//-------------------------------------------------------------------------------------------------
static UnsignedInt s_searchSince = 0;		///< when the search began, 0 for none
static Bool s_stopPending = FALSE;			///< our stop went out and the server has not said so yet
static Int s_searchArmy = PLAYERTEMPLATE_RANDOM;	///< the army qm.join sent, Random already drawn
static Bool s_revealShown = FALSE;			///< an opponent was announced and game.start has not come
static UnsignedInt s_revealSerial = 0;
static UnsignedInt s_revealStarted = 0;	///< when the reveal was shown
static UnsignedInt s_revealEnds = 0;		///< when the server's game.start is due
static OnlineMatchReveal s_reveal;
static OnlineMatchReady s_ready;				///< the match both players are asked to accept, while s_readyShown
static Bool s_readyShown = FALSE;
static AsciiString s_readyMatch;				///< the match the box last opened for
static Bool s_speedTaken = FALSE;				///< its check box: the faster speed the other one picked
static const PoolMap *revealMap( void );

static void endSearch( void )
{
	s_searchSince = 0;
	s_stopPending = FALSE;
	s_revealShown = s_readyShown = FALSE;
}

static void startSearch( void )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STARTQUICKMATCH;
	for (size_t i = 0; i < s_pool.size(); ++i)
		req.qmMaps.push_back( s_pool[ i ].ticked && s_pool[ i ].data != NULL );
	req.QM.side = s_army;
	if (s_army == PLAYERTEMPLATE_RANDOM)
	{
		/* Drawn now, from this machine's own entropy and not the client stream: every shell map start seeds that
			 with InitRandom(0) on every machine, so two copies that had drawn as often since drew the same army. */
		std::vector<Int> offered;
		for (Int i = 0; i < ARMIES; ++i)
			if (s_template[ i ] != NOT_OFFERED)
				offered.push_back( s_template[ i ] );
		std::random_device entropy;
		if (!offered.empty())
			req.QM.side = offered[ std::uniform_int_distribution<Int>( 0, (Int)offered.size() - 1 )( entropy ) ];
	}
	s_searchArmy = req.QM.side;		// the reveal's own card shows the army drawn, as the opponent's shows his
	req.QM.color = s_color;
	req.QM.speed = s_rankedSpeed;
	TheGameSpyPeerMessageQueue->addRequest( req );
	s_searchSince = max( 1u, Clock_Milliseconds() );
	s_stopPending = FALSE;
	DEBUG_LOG(("ONLINE QUEUE start\n"));
}

static void stopSearch( void )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STOPQUICKMATCH;
	TheGameSpyPeerMessageQueue->addRequest( req );
	endSearch();
	s_stopPending = TRUE;
}

/* The speed ask of a server that has no accept step: the slower pick's Yes/No box over the opponent found, open
	 until an answer, the server's qm.speed or ONLINE_SPEED_ASK_MS, which closes it as a decline.  Another box
	 put up over it (the opponent left) ends it unanswered, and the server declines at its own timeout. */
static GameWindow *s_speedAskBox = NULL;
static UnsignedInt s_speedAskUntil = 0;
static Int s_speedAskSecond = -1;

static UnicodeString opponentName( void )
{
	return s_reveal.opponents.empty() || s_reveal.opponents[ 0 ].nick.isEmpty() ? TheGameText->fetch( "GUI:QMAnOpponent" )
		: fromServer( s_reveal.opponents[ 0 ].nick );
}

static UnicodeString speedAskText( Int seconds )
{
	UnicodeString text;
	text.format( TheGameText->fetch( "GUI:QMSpeedAsk" ), opponentName().str(), GameSpeedText( s_reveal.speedAsk ).str(), seconds );
	return text;
}

static void speedAskAnswered( Bool ok )
{
	s_speedAskBox = NULL;
	OnlineAnswerSpeedAsk( ok );
}
static void speedAskYes( void )	{ speedAskAnswered( TRUE ); }
static void speedAskNo( void )		{ speedAskAnswered( FALSE ); }

/// the ask box down unanswered: the server settled it, the match went or launched, or the page is leaving
static void closeSpeedAsk( void )
{
	if (s_speedAskBox && GSMessageBoxWindow() == s_speedAskBox)
		ClearGSMessageBoxes();
	s_speedAskBox = NULL;
}

static void speedAskTick( void )
{
	if (s_speedAskBox == NULL)
		return;
	if (GSMessageBoxWindow() != s_speedAskBox)
	{
		s_speedAskBox = NULL;		// another box took its place
		return;
	}
	const Int left = (Int)( s_speedAskUntil - Clock_Milliseconds() );
	if (left <= 0)
	{
		ClearGSMessageBoxes();
		speedAskAnswered( FALSE );
		return;
	}
	const Int second = ( left + MILLISECONDS - 1 ) / MILLISECONDS;
	if (second != s_speedAskSecond)
	{
		s_speedAskSecond = second;
		GSMessageBoxSetText( speedAskText( second ) );
	}
}

static void openOver( void );
static void closeBar( void );

/// the match the server asks both players to take, before either hears who the other is
static void updateReady( void )
{
	s_readyShown = OnlineGetMatchReady( s_ready );
	if (!s_readyShown)
		return;
	openOver();
	if (s_readyMatch == s_ready.match)
		return;
	s_readyMatch = s_ready.match;
	s_speedTaken = FALSE;
	if (TheGlobalData->m_quickMatchOnStart)
		OnlineAnswerMatchReady( TRUE, FALSE, FALSE );		// the script's next click
	closeBar();
	AudioEventRTS ready( "GUICommunicatorIncoming" );
	TheAudio->addAudioEvent( &ready );
}

/// the opponent as the server announces him: each reveal is shown once, one stopped or cancelled is not shown again
static void updateReveal( void )
{
	OnlineMatchReveal reveal;
	const Bool live = OnlineGetMatchReveal( reveal );
	if (live && reveal.serial != s_revealSerial)
	{
		const UnsignedInt now = Clock_Milliseconds();
		s_revealShown = TRUE;
		s_revealSerial = reveal.serial;
		s_revealStarted = now;
		s_revealEnds = now + (UnsignedInt)max( 0, reveal.revealMs );
		s_reveal = reveal;
		openOver();
		DEBUG_LOG(("ONLINE REVEAL shown opponents=%d speed=%d ask=%d wait=%d final=%d map=%d\n", (Int)reveal.opponents.size(),
			reveal.speed, reveal.speedAsk, reveal.speedWait, (Int)reveal.speedFinal, reveal.mapIdx));
		// only qm.matched and qm.speed move the serial: an unsettled ask on a new serial is a new match's
		closeSpeedAsk();
		if (!reveal.speedFinal && reveal.speedAsk)
		{
			s_speedAskUntil = now + ONLINE_SPEED_ASK_MS;
			s_speedAskSecond = ONLINE_SPEED_ASK_MS / MILLISECONDS;
			GSMessageBoxYesNo( TheGameText->fetch( "GUI:GameSpeed" ), speedAskText( s_speedAskSecond ), speedAskYes, speedAskNo );
			s_speedAskBox = GSMessageBoxWindow();
		}
	}
	// game.start in the same pass as qm.speed, or the reveal called off: no ask is left to answer
	if (!live)
		closeSpeedAsk();
	speedAskTick();
}

/// qm.matched's seats, or game.start's after a reveal: the match loads
static void launchMatched( const PeerResponse &resp )
{
	endSearch();
	closeSpeedAsk();
	s_launching = TRUE;
	TheGameSpyGame->enterGame();
	TheGameSpyGame->setSeed( resp.qmStatus.seed );
	TheGameSpyGame->markGameAsQM();
	// the speed the server settled from both picks (retail's pace from a server before the picks); every peer comes
	// through here, and enterGame's reset put the room back at the native speed a custom room keeps
	TheGameSpyGame->setGameSpeedPercent( OnlineMatchSpeed( resp.qmStatus.speed ) );
	TheGameSpyGame->setLadderIP( "localhost" );
	TheGameSpyGame->setLadderPort( 0 );
	// mapIdx counts the service's whole pool, installed here or not
	if (resp.qmStatus.mapIdx >= 0 && resp.qmStatus.mapIdx < (Int)s_pool.size())
		TheGameSpyGame->setMap( s_pool[ resp.qmStatus.mapIdx ].name );

	Int players = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		players += !resp.stagingRoomPlayerNames[ i ].empty();
	const Int teamSeats = max( 1, players / 2 );
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
		if (resp.stagingRoomPlayerNames[ i ].empty())
		{
			slot->setState( SLOT_CLOSED );
			continue;
		}
		UnicodeString name;
		name.translate( AsciiString( resp.stagingRoomPlayerNames[ i ].c_str() ) );
		slot->setState( SLOT_PLAYER, name, resp.qmStatus.IP[ i ] );
		slot->setColor( resp.qmStatus.color[ i ] );
		slot->setPlayerTemplate( resp.qmStatus.side[ i ] );
		slot->setNATBehavior( (FirewallHelperClass::FirewallBehaviorType)resp.qmStatus.nat[ i ] );
		slot->setSkins( resp.qmStatus.skins[ i ] );	// the server's word for every seat, its own included
		slot->setLocale( "" );
		slot->setTeamNumber( i / teamSeats );
		if (i == 0)
			TheGameSpyGame->setGameName( name );
	}
	DEBUG_LOG(("Starting a QM game: options=[%s]\n", GameInfoToAsciiString( TheGameSpyGame ).str()));
	DEBUG_LOG(("ONLINE MATCHED seed=%d players=%d map=%s speed=%d\n", resp.qmStatus.seed, players,
		TheGameSpyGame->getMap().str(), TheGameSpyGame->getGameSpeedPercent()));
	SendStatsToOtherPlayers( TheGameSpyGame );
	GameSpyCloseOverlay( GSOVERLAY_BUDDY );
	TheGameSpyInfo->leaveGroupRoom();
	TheGameSpyGame->startGame( 0 );
}

Bool onlinePlayTake( const PeerResponse &resp )
{
	enum { OTHER_LEFT_MS = 6000 };
	if (resp.peerResponseType != PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS)
	{
		onlineChatTake( resp );
		return FALSE;
	}
	switch (resp.qmStatus.status)
	{
		case QM_WORKING:
			if (s_revealShown)
			{
				// searching again after a reveal: the opponent left before the match started
				s_revealShown = FALSE;
				GSMessageBoxOk( TheGameText->fetch( "GUI:OnlineTabQuickMatch" ), TheGameText->fetch( "GUI:QMOpponentLeft" ) );
			}
			// a searching status still in flight when our stop went out does not bring the search back
			if (!s_searchSince && !s_stopPending)
				s_searchSince = max( 1u, Clock_Milliseconds() );
			if (OnlineTakeReadyEnd() == "declined")
				note( TheGameText->fetch( "GUI:ReadyOtherLeft" ), OTHER_LEFT_MS );
			break;
		case QM_COULDNOTFINDBOT:
			// the server would not queue us.  The abandon lock counts down on PLAY, and maintenance has its own words: the
			// service is closing, not this player's fault.  A match already holding us or a server error gets the box
			if (!OnlineShowMaintenanceRefusal() && OnlineGetQuickMatchLockSeconds() == 0)
				GSMessageBoxOk( TheGameText->fetch( "GUI:OnlineTabQuickMatch" ), TheGameText->fetch( "GUI:QMRefused" ) );
			endSearch();
			break;
		case QM_STOPPED:
			OnlineShowMaintenanceRefusal();		// maintenance took us out of the queue, unasked
			endSearch();
			if (OnlineTakeReadyEnd() == "timeout")
				GSMessageBoxOk( TheGameText->fetch( "GUI:ReadyTitle" ), TheGameText->fetch( "GUI:ReadyMissed" ) );
			break;
		case QM_MATCHED:
			launchMatched( resp );
			break;
		default:
			break;
	}
	return TRUE;
}

void onlinePlayTakeDisconnect( const PeerResponse &resp )
{
	AsciiString reason;
	reason.format( "GUI:GSDisconReason%d", resp.discon.reason );
	GameSpyCloseAllOverlays();
	GSMessageBoxOk( TheGameText->fetch( "GUI:GSErrorTitle" ), TheGameText->fetch( reason ) );
	onlinePlayCutOff();
	TheGameSpyInfo->reset();
	s_page.leave( UIStyle::ONLINE_TAB_HOME );
}

void onlinePlayPump( void )
{
	if (s_page.parent == NULL || s_launching || TheGameSpyPeerMessageQueue == NULL)
		return;
	HandleBuddyResponses();
	Int allowed = TheGameSpyInfo->getMaxMessagesPerUpdate();
	Bool important = FALSE;
	PeerResponse resp;
	while (allowed-- > 0 && !important && TheGameSpyPeerMessageQueue->getResponse( resp ))
	{
		important = onlinePlayTake( resp );
		if (resp.peerResponseType != PeerResponse::PEERRESPONSE_DISCONNECT)
			continue;
		important = TRUE;
		onlinePlayTakeDisconnect( resp );
	}
}

void onlinePlayWatchMatch( void )
{
	if (TheGameSpyGame == NULL || !TheGameSpyGame->isGameInProgress() || !TheGameSpyGame->isQMGame() || TheGameSpyInfo == NULL
		|| TheGameSpyPeerMessageQueue == NULL || TheGameSpyInfo->isDisconnectedAfterGameStart( NULL ))
		return;
	Int allowed = TheGameSpyInfo->getMaxMessagesPerUpdate();
	PeerResponse resp;
	while (allowed-- > 0 && TheGameSpyPeerMessageQueue->getResponse( resp ))
	{
		if (resp.peerResponseType != PeerResponse::PEERRESPONSE_DISCONNECT)
			continue;
		AsciiString reason;
		reason.format( "GUI:GSDisconReason%d", resp.discon.reason );
		if (GameWindow *chat = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "ScoreScreen.wnd:ListboxChatWindowScoreScreen" ) ))
			GadgetListBoxAddEntryText( chat, TheGameText->fetch( reason ), GameSpyColor[ GSCOLOR_DEFAULT ], -1 );
		else
			TheInGameUI->message( reason );
		TheGameSpyInfo->markAsDisconnectedAfterGameStart( resp.discon.reason );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
// A match the player dropped out of that the others still play (the sign-in's match.rejoinable).  While the
// server holds his seat RECONNECT stands in PLAY's place on every page, with LEAVE MATCH over it.
//-------------------------------------------------------------------------------------------------
static Bool s_held = FALSE;
static OnlineRejoinable s_seat;
static Bool s_rejoinAsked = FALSE;				///< match.rejoin is out, or the match so far is on its way
static AsciiString s_rejoinRefused;				///< match.refused's code for a seat still held
static Bool s_questionShown = FALSE;			///< onlinePlayAsk's box is up
static OnlinePlayQuestion s_question;
static HomePress s_startGo = NULL;				///< what the player pressed that would give the seat up, NULL for LEAVE MATCH
static Int s_startIndex = 0;

Int onlinePlaySeatLeft( const OnlineRejoinable &seat )
{
	return seat.ranked && seat.awaySeconds >= 0 ? max( 0, ONLINE_SEAT_HELD_SECONDS - seat.awaySeconds ) : -1;
}

static void pressReconnect( Int )
{
	if (s_rejoinAsked)
		return;
	s_rejoinAsked = TRUE;
	s_rejoinRefused.clear();
	OnlineRequestRejoin();
}

static void leaveSeat( Int )
{
	OnlineLeaveHeldMatch();
	s_held = FALSE;
	if (s_startGo)
		s_startGo( s_startIndex );
}

static void askLeaveSeat( HomePress go, Int index )
{
	s_startGo = go;
	s_startIndex = index;
	OnlinePlayQuestion question;
	question.title = TheGameText->fetch( "GUI:ReconnectAsk" );
	question.text = TheGameText->fetch( s_seat.ranked ? "GUI:ReconnectAskRanked" : "GUI:ReconnectAskCustom" );
	if (s_seat.ranked)
		question.aside = TheGameText->fetch( "GUI:ReconnectAskDay" );
	question.go = TheGameText->fetch( "GUI:ReconnectLeave" );
	question.stay = TheGameText->fetch( "GUI:Reconnect" );
	question.pressGo = leaveSeat;
	question.pressStay = pressReconnect;
	onlinePlayAsk( question );
}

static void pressLeaveMatch( Int )
{
	askLeaveSeat( NULL, 0 );
}

void onlinePlayStart( HomePress go, Int index )
{
	if (s_held)
		askLeaveSeat( go, index );
	else
		go( index );
}

/// the seat as the server offers it, and RECONNECT's answer as it comes
static void updateHeld( void )
{
	const UnsignedInt serial = s_seat.serial;
	const Bool wasHeld = s_held;
	s_held = OnlineGetRejoinable( s_seat );
	if (s_held && !wasHeld)
		closeBar();
	if (s_seat.serial != serial)
		s_rejoinRefused.clear();
	if (!s_held && s_questionShown && s_question.pressGo == leaveSeat)
		s_questionShown = FALSE;		// the match ended while he thought about it
	// -onlinerejoin: RECONNECT pressed for a script, once, the moment it stands
	if (s_held && TheGlobalData->m_onlineAutoRejoin && !s_rejoinAsked)
	{
		TheWritableGlobalData->m_onlineAutoRejoin = FALSE;
		DEBUG_LOG(("ONLINE REJOIN PRESS match=%s\n", s_seat.match.str()));
		pressReconnect( 0 );
	}

	RejoinInfo info;
	AsciiString refusal;
	const OnlineRejoinState state = OnlineGetRejoin( info, refusal );
	if (state == ONLINE_REJOIN_READY)
		OnlineStartRejoin( info );
	// the match starts from its log, which a seat in the room sends once the room stands for this one
	s_rejoinAsked = state == ONLINE_REJOIN_WAITING || ( TheNetwork && TheNetwork->isRejoining() );
	if (state != ONLINE_REJOIN_REFUSED)
		return;
	if (s_held)
		s_rejoinRefused = refusal;
	else
		GSMessageBoxOk( TheGameText->fetch( "GUI:GSErrorTitle" ), TheGameText->fetch( "GUI:OnlineRejoinRefused" ) );
}

//-------------------------------------------------------------------------------------------------
// The keys.
//-------------------------------------------------------------------------------------------------
Bool onlinePlayWaiting( void )
{
	return s_computerAsked || s_launching || s_rejoinAsked;
}

static Bool pageBusy( void )
{
	return onlinePlayWaiting() || ( s_page.busy && s_page.busy() );
}

static Bool searching( void )
{
	return s_searchSince != 0 || ( OnlineTeamAIAvailable() && OnlineGetTeamAIQueue() > 0 );
}

static Bool barOpen( void )
{
	return s_bar && !s_bar->winIsHidden();
}

static void openBar( void )
{
	if (barOpen() || s_bar == NULL)
		return;
	onlineChatClose();
	s_bar->winHide( FALSE );
	s_barSince = Clock_Milliseconds();
	s_colorsOpen = FALSE;
	s_mapNamed = -1;
	OnlineRequestStats( TheGameSpyInfo->getLocalName() );		// the ratings its rows show
}

static void closeBar( void )
{
	if (s_bar)
		s_bar->winHide( TRUE );
}

static void pressClose( Int )
{
	closeBar();
}

static void pressPlay( Int )
{
	note( UnicodeString::TheEmptyString );
	if (!barOpen())
	{
		openBar();
		return;
	}
	closeBar();
	if (s_mode == ONLINE_PLAY_RANKED)
		startSearch();
	else
		startComputer();
}

static void pressStop( Int )
{
	if (s_searchSince)
		stopSearch();
	else
		OnlineLeaveTeamAIQueue();
}

void onlinePlayEndSearch( void )
{
	if (searching())
		pressStop( 0 );
}

static void pressAccept( Int )
{
	OnlineAnswerMatchReady( TRUE, FALSE, s_speedTaken );
}

static void pressDecline( Int )
{
	OnlineAnswerMatchReady( FALSE, FALSE, FALSE );
	endSearch();
	s_stopPending = TRUE;
}

static void pressAgain( Int )
{
	OnlineAnswerMatchReady( FALSE, TRUE, FALSE );
	s_searchSince = max( 1u, Clock_Milliseconds() );
}

static void pressSpeedTaken( Int )
{
	s_speedTaken = !s_speedTaken;
}

static void pressMode( Int mode )
{
	s_colorsOpen = FALSE;
	if (mode == ONLINE_PLAY_COMPUTER || mode == ONLINE_PLAY_RANKED)
	{
		s_mode = (OnlinePlayMode)mode;
		savePicks();
		return;
	}
	closeBar();
	const UIStyle::OnlineTab to = mode == ONLINE_PLAY_CUSTOM ? UIStyle::ONLINE_TAB_CUSTOM : UIStyle::ONLINE_TAB_HOME;
	s_missionsAsked = mode == ONLINE_PLAY_MISSIONS;
	if (s_page.tab != to)
		s_page.leave( to );
}

void onlinePlayMissions( void )
{
	pressMode( ONLINE_PLAY_MISSIONS );
}

static void pressChoice( Int choice )
{
	s_colorsOpen = FALSE;
	s_mapNamed = -1;
	s_choice[ s_mode ] = s_choice[ s_mode ] == choice ? CHOICE_NONE : choice;
}

static void pressArmy( Int playerTemplate )
{
	s_army = playerTemplate;
	savePicks();
}

static void pressColors( Int )
{
	s_colorsOpen = !s_colorsOpen;
}

static void pressColor( Int color )
{
	s_color = color;
	s_colorsOpen = FALSE;
	savePicks();
}

static void pressMap( Int map )
{
	// the last ticked one stays: a player who takes no map finds no match
	if (s_pool[ map ].ticked && countMaps( TRUE ) == 1)
		return;
	s_pool[ map ].ticked = !s_pool[ map ].ticked;
	s_mapNamed = map;
	savePicks();
}

static void pressSpeed( Int percent )
{
	( s_mode == ONLINE_PLAY_RANKED ? s_rankedSpeed : s_computerSpeed ) = percent;
	savePicks();
}

static void pressSize( Int size )
{
	s_teamSize = max( size, partySize() );
}

//-------------------------------------------------------------------------------------------------
// The side bar.  A pick opens under its own banner, so the choices are laid from a running height: on a desktop
// under the row of their game, on a phone in a column of their own beside the rows, over the whole screen.
//-------------------------------------------------------------------------------------------------
enum { BAR_LEFT = 1430, BAR_TOP = 112, COLUMN_LEFT = 1460, COLUMN_RIGHT = 1860, COLUMN = 400, PLAY_TOP = 948, PLAY_BOTTOM = 1028 };
/// Tools/online_layout.py has T_PLAY_LEFT and T_PLAY_TOP; TOUCH_KEY is 48 dp
enum { TOUCH_PLAY_LEFT = 1220, TOUCH_PLAY_TOP = 880, TOUCH_CHOICES_LEFT = 540, TOUCH_COLUMN_TOP = 40, TOUCH_KEY = 112 };
static const Color BAR_GROUND = GameMakeColor( 8, 12, 18, 255 );
static const Color HELD_RED = GameMakeColor( 255, 104, 72, 255 );

static IRegion2D playBox( void )
{
	return TouchUI_enabled() ? homeRect( TOUCH_PLAY_LEFT, TOUCH_PLAY_TOP, COLUMN_RIGHT, PLAY_BOTTOM )
		: homeRect( COLUMN_LEFT, PLAY_TOP, COLUMN_RIGHT, PLAY_BOTTOM );
}

/// a column of the bar's, its parts laid downward from y
struct Column
{
	GameWindow *pane;
	IRegion2D at;		///< its top left
	Real y;
};

static IRegion2D cut( const Column &column, Real left, Real right, Real tall )
{
	return homeIn( column.at, left, column.y, right, column.y + tall );
}

static Int middleOf( const IRegion2D &r )
{
	return ( r.lo.y + r.hi.y ) / 2;
}

/// a picture's face across a banner: the band of its height the generals' portraits have the face in
static void drawFace( const Image *face, const IRegion2D &at, Bool lit )
{
	static const Real BAND_TOP = 0.27f, BAND = 0.32f;
	const Int width = at.hi.x - at.lo.x;
	const Real shape = face->getImageHeight() / (Real)max( 1, face->getImageWidth() );
	const Int tall = max( REAL_TO_INT( width * shape ), REAL_TO_INT( ( at.hi.y - at.lo.y ) / BAND ) );
	const Int wide = REAL_TO_INT( tall / shape );
	UIStyle::coverImage( face, at.hi.x - ( width + wide ) / 2, at.lo.y - REAL_TO_INT( tall * BAND_TOP ), wide, tall, &at );
	if (!lit)
		homeFill( at, GameMakeColor( 0, 0, 0, 100 ) );
}

struct Banner
{
	Color tint;
	UnicodeString words, line;
	Bool open, box, on;		///< its picks are open; it is a check box, and ticked
};

enum { ART_LEFT = 130, ART_FADE = 150 };

static void drawBannerGround( const IRegion2D &at, Color tint )
{
	homeFill( at, tint );
}

static IRegion2D bannerArt( const IRegion2D &at )
{
	IRegion2D art = at;
	art.lo.x += homePx( (Real)ART_LEFT );
	return art;
}

static void drawBannerWords( GameWindow *pane, const IRegion2D &at, const Banner &banner, HomePress press, Int index, Bool live )
{
	enum { TEXT = 20, BOX_TEXT = 52, BOX = 22, WORDS_ROOM = 330 };
	const IRegion2D art = bannerArt( at );
	IRegion2D fade = art;
	fade.hi.x = art.lo.x + homePx( (Real)ART_FADE );
	homeFade( fade, 255, 0, TRUE, banner.tint );
	const Int middle = middleOf( at );
	Int x = at.lo.x + homePx( (Real)TEXT );
	if (banner.box)
	{
		IRegion2D tick = at;
		tick.lo.x = x;
		tick.hi.x = x + homePx( (Real)BOX );
		tick.lo.y = middle - homePx( (Real)BOX ) / 2;
		tick.hi.y = tick.lo.y + homePx( (Real)BOX );
		homeFill( tick, GameMakeColor( 0, 0, 0, 170 ) );
		homeEdge( tick, banner.on ? UIStyle::ACTIVE : UIStyle::FRAME );
		if (banner.on)
			homeMark( tick, HOME_MARK_YES, UIStyle::ACTIVE );
		x = at.lo.x + homePx( (Real)BOX_TEXT );
	}
	else
	{
		IRegion2D mark = at;
		mark.lo.x = at.hi.x - homePx( 70.0f );
		homeFade( mark, 0, 230, TRUE, banner.tint );
		mark.lo.x = at.hi.x - homePx( 44.0f );
		homeMark( mark, banner.open ? HOME_MARK_OPEN : HOME_MARK_CLOSED, UIStyle::INK );
	}
	const Color color = live ? UIStyle::INK : UIStyle::MUTED;
	const Int room = at.lo.x + homePx( (Real)WORDS_ROOM ) - x;
	const Bool twoLines = !banner.line.isEmpty(), low = at.hi.y - at.lo.y < homePx( 60.0f );
	homeWords( banner.words, homeFont( UIStyle::MENU_TEXT_KEY, TRUE ), x, middle - ( twoLines ? homePx( low ? 9.0f : 12.0f ) : 0 ), color, HOME_LEFT, room );
	if (twoLines)
		homeWords( banner.line, homeFont( UIStyle::MENU_TEXT_HINT ), x, middle + homePx( low ? 13.0f : 14.0f ), color, HOME_LEFT, room );
	homeEdge( at, live && homeHovered( pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	homeCell( pane, at, live ? press : NULL, index );
}

static Color sideTint( Int playerTemplate )
{
	static const Color TINTS[ ARMIES / ARMIES_OF_A_SIDE ] = { GameMakeColor( 12, 26, 48, 255 ), GameMakeColor( 58, 12, 10, 255 ),
		GameMakeColor( 24, 34, 12, 255 ) };
	const Int army = armyOf( playerTemplate );
	return army >= 0 ? TINTS[ army / ARMIES_OF_A_SIDE ] : GameMakeColor( 24, 26, 36, 255 );
}

static UnicodeString colorName( Int color )
{
	MultiplayerColorDefinition *def = color >= 0 ? TheMultiplayerSettings->getColor( color ) : NULL;
	return TheGameText->fetch( def ? def->getTooltipName() : AsciiString( "GUI:Random" ) );
}

static Color seatColor( Int color )
{
	MultiplayerColorDefinition *def = color >= 0 ? TheMultiplayerSettings->getColor( color ) : NULL;
	return def ? def->getColor() : GameMakeColor( 128, 128, 128, 255 );
}

static void drawSwatch( const IRegion2D &at, Int color )
{
	homeFill( at, seatColor( color ) );
	homeEdge( at, UIStyle::FRAME );
	if (color < 0)
		homeWords( UnicodeString( u"?" ), homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), ( at.lo.x + at.hi.x ) / 2, middleOf( at ), UIStyle::INK, HOME_CENTRE );
}

/// the twelve faces, Random and the colour
static void drawArmies( Column &column )
{
	enum { ACROSS = 6, WIDE = 62, PITCH = 50, TALL = 46, TOUCH_PITCH = 74, TOUCH_TALL = 70, KEY = 196, KEY_RIGHT = 204, KEY_TALL = 32,
		TOUCH_KEY_TALL = 70 };
	static const Real STEP = 67.6f;
	const Bool touch = TouchUI_enabled();
	const Real pitch = touch ? TOUCH_PITCH : PITCH, tall = touch ? TOUCH_TALL : TALL;
	for (Int i = 0; i < ARMIES; ++i)
	{
		if (s_template[ i ] == NOT_OFFERED)
			continue;
		const Real left = STEP * ( i % ACROSS ), top = column.y + pitch * ( i / ACROSS );
		const IRegion2D at = homeIn( column.at, left, top, left + WIDE, top + tall );
		const Bool picked = s_template[ i ] == s_army, hovered = homeHovered( column.pane, at );
		if (const Image *face = armyFace( s_template[ i ] ))
			UIStyle::coverImage( face, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
		if (!picked && !hovered)
			homeFill( at, GameMakeColor( 0, 0, 0, 72 ) );
		homeEdge( at, picked ? UIStyle::ACTIVE : hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		if (picked)
		{
			IRegion2D inner = at;
			++inner.lo.x, ++inner.lo.y, --inner.hi.x, --inner.hi.y;
			homeEdge( inner, UIStyle::ACTIVE );
		}
		if (hovered)
			TheMouse->setCursorTooltip( armyName( s_template[ i ] ) );
		homeCell( column.pane, at, pressArmy, s_template[ i ] );
	}
	column.y += pitch * ( ARMIES / ACROSS ) + 4;

	const Real keyTall = touch ? TOUCH_KEY_TALL : KEY_TALL;
	homeTab( column.pane, cut( column, 0, KEY, keyTall ), TheGameText->fetch( "GUI:QMRandomArmy" ), s_army == PLAYERTEMPLATE_RANDOM, pressArmy,
		PLAYERTEMPLATE_RANDOM );
	const IRegion2D color = cut( column, KEY_RIGHT, COLUMN, keyTall );
	homeFill( color, GameMakeColor( 0, 0, 0, 170 ) );
	homeEdge( color, s_colorsOpen || homeHovered( column.pane, color ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	const Int swatch = homePx( 16.0f ), middle = middleOf( color );
	IRegion2D at = color;
	at.lo.x = color.lo.x + homePx( 12.0f );
	at.hi.x = at.lo.x + swatch;
	at.lo.y = middle - swatch / 2;
	at.hi.y = at.lo.y + swatch;
	drawSwatch( at, s_color );
	homeWords( colorName( s_color ), homeFont( UIStyle::MENU_TEXT_HINT ), at.hi.x + homePx( 10.0f ), middle, UIStyle::INK, HOME_LEFT, homePx( 114.0f ) );
	IRegion2D mark = color;
	mark.lo.x = color.hi.x - homePx( 36.0f );
	homeMark( mark, HOME_MARK_OPEN, UIStyle::INK );
	homeCell( column.pane, color, pressColors );
	column.y += keyTall;
}

/// the colours under their field, over whatever the bar has there: Random, then the Quick Match ones
static void drawColors( const Column &column )
{
	enum { ACROSS = 7, PAD = 10, GAP = 6 };
	const Int colors = min( QM_COLORS, TheMultiplayerSettings->getNumColors() );
	const Real size = ( COLUMN - 2 * PAD - ( ACROSS - 1 ) * GAP ) / (Real)ACROSS;
	const Int rows = ( colors + ACROSS ) / ACROSS;
	const IRegion2D box = cut( column, 0, COLUMN, rows * ( size + GAP ) + 2 * PAD - GAP );
	homeFill( box, GameMakeColor( 0, 0, 0, 255 ) );
	homeEdge( box, UIStyle::EDGE );
	homeCell( column.pane, box, NULL );
	for (Int color = -1; color < colors; ++color)
	{
		const Real left = PAD + ( ( color + 1 ) % ACROSS ) * ( size + GAP ), top = column.y + PAD + ( ( color + 1 ) / ACROSS ) * ( size + GAP );
		const IRegion2D at = homeIn( column.at, left, top, left + size, top + size );
		drawSwatch( at, color );
		if (color == s_color || homeHovered( column.pane, at ))
			homeEdge( at, color == s_color ? UIStyle::ACTIVE : UIStyle::EDGE_LIT );
		homeCell( column.pane, at, pressColor, color );
	}
}

/// the pool's maps from above, an unticked one dark
static void drawMaps( Column &column )
{
	enum { ACROSS = 8, TOUCH_ACROSS = 6, GAP = 4 };
	const Int across = TouchUI_enabled() ? TOUCH_ACROSS : ACROSS;
	const Real size = ( COLUMN - ( across - 1 ) * GAP ) / (Real)across;
	Int place = 0;
	Bool found = FALSE;		// one new picture a pass: each is read from the disk
	for (size_t i = 0; i < s_pool.size(); ++i)
	{
		PoolMap &map = s_pool[ i ];
		if (map.data == NULL)
			continue;
		if (!map.pictureAsked && !found)
		{
			found = map.pictureAsked = TRUE;
			map.picture = getMapPreviewImage( map.data->m_fileName );
		}
		const Real left = ( place % across ) * ( size + GAP ), top = column.y + ( place / across ) * ( size + GAP );
		const IRegion2D at = homeIn( column.at, left, top, left + size, top + size );
		const Bool hovered = homeHovered( column.pane, at );
		++place;
		homeFill( at, UIStyle::GRID );
		if (map.picture)
			TheDisplay->drawImage( map.picture, at.lo.x, at.lo.y, at.hi.x, at.hi.y );
		if (!map.ticked)
			homeFill( at, GameMakeColor( 0, 0, 0, 175 ) );
		homeEdge( at, hovered ? UIStyle::EDGE_LIT : map.ticked ? UIStyle::ACTIVE : UIStyle::FRAME );
		if (hovered)
			s_mapNamed = (Int)i;
		homeCell( column.pane, at, pressMap, (Int)i );
	}
	column.y += ( ( place + across - 1 ) / across ) * ( size + GAP ) - GAP;
}

static void drawArmyBanner( Column &column, Real tall )
{
	const IRegion2D at = cut( column, 0, COLUMN, tall );
	Banner banner;
	banner.tint = sideTint( s_army );
	banner.words = armyName( s_army );
	banner.line = TheGameText->fetch( "GUI:QMArmyHead" );
	banner.open = s_choice[ s_mode ] == CHOICE_ARMY;
	banner.box = banner.on = FALSE;
	drawBannerGround( at, banner.tint );
	if (const Image *face = armyFace( s_army ))
		drawFace( face, bannerArt( at ), TRUE );
	drawBannerWords( column.pane, at, banner, pressChoice, CHOICE_ARMY, TRUE );
	column.y += tall;
}

static void drawMapsBanner( Column &column )
{
	enum { TALL = 72, TILES = 4 };
	const IRegion2D at = cut( column, 0, COLUMN, TALL ), art = bannerArt( at );
	Banner banner;
	banner.tint = GameMakeColor( 12, 26, 44, 255 );
	banner.words = TheGameText->fetch( "GUI:OnlineMapsLabel" );
	banner.line.format( TheGameText->fetch( "GUI:PlayMapsTaken" ), countMaps( TRUE ), countMaps( FALSE ) );
	banner.open = s_choice[ s_mode ] == CHOICE_MAPS;
	banner.box = banner.on = FALSE;
	if (banner.open && s_mapNamed >= 0 && s_mapNamed < (Int)s_pool.size())
		banner.line = s_pool[ s_mapNamed ].data->m_displayName;
	drawBannerGround( at, banner.tint );
	// the first ticked maps side by side
	const Int width = ( art.hi.x - art.lo.x ) / TILES + 1;
	for (size_t i = 0, tile = 0; i < s_pool.size() && tile < TILES; ++i)
	{
		PoolMap &map = s_pool[ i ];
		if (map.data == NULL || !map.ticked)
			continue;
		if (!map.pictureAsked)
		{
			map.pictureAsked = TRUE;
			map.picture = getMapPreviewImage( map.data->m_fileName );
		}
		const Int left = art.lo.x + (Int)tile * width;
		if (map.picture)
			TheDisplay->drawImage( map.picture, left, at.lo.y, min( left + width, art.hi.x ), at.hi.y );
		++tile;
	}
	drawBannerWords( column.pane, at, banner, pressChoice, CHOICE_MAPS, TRUE );
	column.y += TALL;
}

static void drawSpeeds( Column &column )
{
	enum { TALL = 34, TOUCH_TALL = 70, WIDE = 94, PITCH = 102 };
	const Real tall = TouchUI_enabled() ? TOUCH_TALL : TALL;
	const Int picked = s_mode == ONLINE_PLAY_RANKED ? s_rankedSpeed : s_computerSpeed;
	for (Int i = 0; i < PLAYER_GAME_SPEED_COUNT; ++i)
	{
		const Int percent = PLAYER_GAME_SPEED_PERCENTS[ i ];
		homeTab( column.pane, cut( column, (Real)( PITCH * i ), (Real)( PITCH * i + WIDE ), tall ), GameSpeedText( percent ), percent == picked,
			pressSpeed, percent );
	}
	column.y += tall;
}

/// one of the two ways to play the computer
static void drawKind( Column &column, Bool team, Real tall )
{
	const IRegion2D at = cut( column, 0, COLUMN, tall );
	const Bool on = team == ( s_teamSize >= 2 );
	Banner banner;
	banner.tint = team ? GameMakeColor( 46, 24, 10, 255 ) : GameMakeColor( 58, 12, 10, 255 );
	banner.open = FALSE;
	banner.box = TRUE;
	banner.on = on;
	if (team)
	{
		banner.words = TheGameText->fetch( "GUI:PlayTeam" );
		banner.line = TheGameText->fetch( "GUI:PlayTeamSeats" );
	}
	else
	{
		banner.words = sizeText( 1 );
		OnlinePlayerInfo me;
		OnlineGetPlayerInfo( TheGameSpyInfo->getLocalName(), me );
		if (me.hasAIRating)
			banner.line.format( u"%s %s", TheGameText->fetch( "GUI:OnlineAIRatingLabel" ).str(), UIStyle::eloText( me.aiRating ).str() );
	}
	drawBannerGround( at, banner.tint );
	const IRegion2D art = bannerArt( at );
	DrawGameModePicture( team ? HOST_MODE_ONE_FLAG : HOST_MODE_DEATHMATCH, art );
	if (!on)
		homeFill( art, GameMakeColor( 0, 0, 0, 100 ) );
	drawBannerWords( column.pane, at, banner, pressSize, team ? max( 2, s_teamSize ) : 1, team ? OnlineTeamAIAvailable() : !inParty() );
	column.y += tall;
}

static void drawSizes( Column &column )
{
	enum { TALL = 34, TOUCH_TALL = 70, WIDE = 128, PITCH = 136 };
	const Real tall = TouchUI_enabled() ? TOUCH_TALL : TALL;
	for (Int size = 2; size <= (Int)ONLINE_TEAM_SEATS; ++size)
	{
		const Real left = (Real)( PITCH * ( size - 2 ) );
		const IRegion2D at = cut( column, left, left + WIDE, tall );
		if (size < partySize())
			homeKey( column.pane, at, sizeText( size ), pressSize, size, FALSE, UIStyle::MENU_TEXT_LABEL + 2 );
		else
			homeTab( column.pane, at, sizeText( size ), size == s_teamSize, pressSize, size );
	}
	column.y += tall;
}

static void drawRankedChoices( Column &column )
{
	drawArmyBanner( column, 84 );
	Column colors = column;
	if (s_choice[ s_mode ] == CHOICE_ARMY)
	{
		column.y += 8;
		drawArmies( column );
		colors = column;
		colors.y += 2;
	}
	column.y += 12;
	drawMapsBanner( column );
	if (s_choice[ s_mode ] == CHOICE_MAPS)
	{
		column.y += 8;
		drawMaps( column );
	}
	column.y += 12;
	drawSpeeds( column );
	if (s_colorsOpen)
		drawColors( colors );
}

static void drawComputerChoices( Column &column )
{
	// with the faces open the banners give up height, or the ranked row would run into PLAY
	const Bool army = s_choice[ s_mode ] == CHOICE_ARMY, low = army && !TouchUI_enabled();
	const Real kind = low ? 50.0f : 84.0f;
	drawKind( column, FALSE, kind );
	drawKind( column, TRUE, kind );
	if (s_teamSize >= 2)
	{
		column.y += 8;
		drawSizes( column );
	}
	column.y += 12;
	drawArmyBanner( column, low ? 64.0f : 84.0f );
	Column colors = column;
	if (army)
	{
		column.y += 8;
		drawArmies( column );
		colors = column;
		colors.y += 2;
	}
	column.y += 12;
	drawSpeeds( column );
	if (s_colorsOpen)
		drawColors( colors );
}

static void drawRow( Column &column, OnlinePlayMode mode )
{
	enum { TALL = 44, TOUCH_TALL = 70, WORDS_AT = 20, NOTE_AT = 14, WORDS_ROOM = 270 };
	static const char *const NAMES[ ONLINE_PLAY_MODES ] = { "GUI:OnlineTabCustom", "GUI:OnlineHubMissions", "GUI:OnlineHubVsAITitle",
		"GUI:OnlineHubQuickMatchLead" };
	const Real tall = TouchUI_enabled() ? TOUCH_TALL : TALL;
	const IRegion2D at = cut( column, 0, COLUMN, tall );
	const Bool leads = mode == ONLINE_PLAY_CUSTOM || mode == ONLINE_PLAY_MISSIONS;
	const Bool picked = !leads && mode == s_mode;
	const Bool live = mode == ONLINE_PLAY_MISSIONS ? (Bool)OnlineCoopAvailable() : mode != ONLINE_PLAY_RANKED || !inParty();
	const Int middle = middleOf( at );
	homeFill( at, GameMakeColor( 0, 0, 0, 170 ) );
	if (picked)
	{
		homeFill( at, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
		UIStyle::litLine( at.lo.x, at.lo.y, homePx( 4.0f ), at.hi.y - at.lo.y, UIStyle::ACTIVE );
	}
	else
		homeEdge( at, live && homeHovered( column.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	homeWords( UIStyle::capitals( TheGameText->fetch( NAMES[ mode ] ) ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ),
		at.lo.x + homePx( (Real)WORDS_AT ), middle, live ? UIStyle::INK : UIStyle::MUTED, HOME_LEFT, homePx( (Real)WORDS_ROOM ) );
	if (leads)
	{
		IRegion2D mark = at;
		mark.lo.x = at.hi.x - homePx( 44.0f );
		homeMark( mark, HOME_MARK_CLOSED, UIStyle::MUTED );
	}
	OnlinePlayerInfo me;
	OnlineGetPlayerInfo( TheGameSpyInfo->getLocalName(), me );
	if (mode == ONLINE_PLAY_RANKED && me.hasRating)
	{
		UnicodeString rating;
		rating.format( u"%s %s", UIStyle::ladderText( me.shown(), me.hasElo ).str(), TheGameText->fetch( "GUI:OnlineLadderRatingLabel" ).str() );
		homeWords( rating, homeFont( UIStyle::MENU_TEXT_LABEL + 2, TRUE ), at.hi.x - homePx( (Real)NOTE_AT ), middle, live ? UIStyle::INK
			: UIStyle::MUTED, HOME_RIGHT );
	}
	homeCell( column.pane, at, live ? pressMode : NULL, mode );
	column.y += tall;
}

/// over PLAY: why the picked game cannot be started, the queue and the server
static void drawBarFoot( const IRegion2D &bar )
{
	enum { LINE = 26, HELD_LINE = 58, HELD_FADE = 128, HELD_LINES = 2, HELD_PITCH = 22 };
	const IRegion2D play = playBox();
	const Int left = play.lo.x, right = play.hi.x;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const UnicodeString held = heldWords( s_mode );
	if (!held.isEmpty())
	{
		IRegion2D foot = bar;
		foot.lo.y = play.lo.y - homePx( (Real)HELD_FADE );
		homeFade( foot, 0, 190, FALSE, GameMakeColor( 150, 12, 10, 255 ) );
		GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY, TRUE );
		const std::vector<UnicodeString> &lines = homeLines( held, body, right - left, HELD_LINES );
		for (size_t i = 0; i < lines.size(); ++i)
			homeWords( lines[ i ], body, left, play.lo.y - homePx( (Real)( HELD_LINE + HELD_PITCH * (Int)( lines.size() - 1 - i ) ) ), HELD_RED );
	}
	const Int middle = play.lo.y - homePx( (Real)LINE );
	Int players, games, queue;
	Int used = 0;
	if (s_mode == ONLINE_PLAY_RANKED && OnlineGetCounts( players, games, queue ) && queue >= 0)
	{
		UnicodeString words;
		words.format( u"%s  %d", TheGameText->fetch( "GUI:OnlineHubInQueue" ).str(), queue );
		used = homeWords( words, hint, left, middle, UIStyle::MUTED );
	}
	AsciiString name, city;
	Int ms = -1;
	if (!OnlineGetServerInfo( name, city, ms ))
		return;
	Int x = right;
	if (ms >= 0)
	{
		UnicodeString ping;
		ping.format( u"%d ms", ms );
		x -= homeWords( ping, hint, x, middle, UIStyle::INK, HOME_RIGHT ) + homePx( 8.0f );
		if (const Image *light = UIStyle::pingImage( ms ))
		{
			const Int size = homePx( 20.0f );
			TheDisplay->drawImage( light, x - size, middle - size / 2, x, middle - size / 2 + size );
			x -= size + homePx( 10.0f );
		}
	}
	homeWords( fromServer( city.isNotEmpty() ? city : name ), hint, x, middle, UIStyle::INK, HOME_RIGHT, x - left - used - homePx( 16.0f ) );
}

static void drawBar( GameWindow *window, WinInstanceData *instData )
{
	enum { SLIDE_MS = 180, DARK = 150, EDGE_FADE = 60, PAINTING_BOTTOM = 402, PAINTING_FADE = 202, ROWS_TOP = 302, ROW_GAP = 6, TOUCH_ROW_GAP = 8,
		OPEN_GAP = 12 };
	const Bool touch = TouchUI_enabled();
	const IRegion2D pane = homePaneBegin( window );
	TheDisplay->drawBackdropBlur( pane.lo.x, pane.lo.y, pane.hi.x, pane.hi.y );
	homeFill( pane, GameMakeColor( 0, 0, 0, DARK ) );
	homeCell( window, pane, pressClose );

	IRegion2D bar = pane;
	if (!touch)
		bar.lo.x = homeRect( BAR_LEFT, 0, BAR_LEFT, 0 ).lo.x;
	const Int width = bar.hi.x - bar.lo.x;
	const Real gone = min( 1.0f, ( Clock_Milliseconds() - s_barSince ) / (Real)SLIDE_MS );
	const Int slide = REAL_TO_INT( width * ( 1.0f - gone ) * ( 1.0f - gone ) );
	bar.lo.x += slide;
	bar.hi.x += slide;
	homeFill( bar, BAR_GROUND );
	homeCell( window, bar, NULL );

	// the painting: over the rows' head, or down the side the phone has free
	IRegion2D painting = bar;
	if (touch)
		painting.hi.x = homeRect( TOUCH_CHOICES_LEFT, 0, TOUCH_CHOICES_LEFT, 0 ).lo.x;
	else
		painting.hi.y = homeRect( 0, PAINTING_BOTTOM, 0, PAINTING_BOTTOM ).lo.y;
	DrawGameModePicture( HOST_MODE_CLASSIC, painting );
	IRegion2D fade = painting;
	if (touch)
		fade.lo.x = ( painting.lo.x + painting.hi.x ) / 2;
	else
		fade.lo.y = homeRect( 0, PAINTING_FADE, 0, PAINTING_FADE ).lo.y;
	homeFade( fade, 0, 255, touch, BAR_GROUND );
	if (!touch)
	{
		IRegion2D shade = bar;
		shade.lo.x = bar.lo.x - homePx( (Real)EDGE_FADE );
		shade.hi.x = bar.lo.x;
		homeFade( shade, 0, DARK, TRUE );
		UIStyle::litLine( bar.lo.x, bar.lo.y, homePx( 2.0f ), bar.hi.y - bar.lo.y, UIStyle::EDGE );
	}

	drawBarFoot( bar );
	Column rows;
	rows.pane = window;
	rows.at = playBox();
	rows.at.lo.x += slide;
	rows.at.lo.y = touch ? homeRect( 0, TOUCH_COLUMN_TOP, 0, 0 ).lo.y : homeRect( 0, ROWS_TOP, 0, 0 ).lo.y;
	rows.y = 0;
	Column choices = rows;
	choices.at.lo.x = homeRect( TOUCH_CHOICES_LEFT, 0, TOUCH_CHOICES_LEFT, 0 ).lo.x + slide;
	for (Int mode = 0; mode < ONLINE_PLAY_MODES; ++mode)
	{
		drawRow( rows, (OnlinePlayMode)mode );
		Column &column = touch ? choices : rows;
		if (mode != s_mode)
			rows.y += touch ? TOUCH_ROW_GAP : ROW_GAP;
		else
		{
			if (mode == ONLINE_PLAY_RANKED)
				drawRankedChoices( column );
			else
				drawComputerChoices( column );
			rows.y += touch ? TOUCH_ROW_GAP : OPEN_GAP;
		}
	}

	if (touch)
	{
		const IRegion2D close = homeRect( UIStyle::ONLINE_LEFT, TOUCH_COLUMN_TOP, UIStyle::ONLINE_LEFT + TOUCH_KEY, TOUCH_COLUMN_TOP + TOUCH_KEY );
		homeKey( window, close, UnicodeString::TheEmptyString, pressClose );
		homeMark( close, HOME_MARK_NO, UIStyle::INK );
	}
	else
	{
		IRegion2D close = bar;
		close.lo.x = bar.hi.x - homePx( 44.0f );
		close.lo.y = homeRect( 0, 560, 0, 0 ).lo.y;
		close.hi.y = homeRect( 0, 0, 0, 620 ).hi.y;
		homeMark( close, HOME_MARK_CLOSED, homeHovered( window, close ) ? UIStyle::INK : UIStyle::MUTED );
		homeCell( window, close, pressClose );
	}
}

//-------------------------------------------------------------------------------------------------
// PLAY, and the search line over it.
//-------------------------------------------------------------------------------------------------
enum { FOOT_GAP = 12, LINE_TALL = 100, NOTE_LINES = 3, LEAVE_TALL = 48, LEAVE_TOUCH_TALL = 70 };

static UnicodeString pickedLine( void )
{
	const Int speed = s_mode == ONLINE_PLAY_RANKED ? s_rankedSpeed : s_computerSpeed;
	return joined( armyName( s_army ), GameSpeedText( speed ) );
}

/// the seconds the search has run, Quick Match's or the team's
static Int searchSeconds( void )
{
	return (Int)( ( Clock_Milliseconds() - ( s_searchSince ? s_searchSince : s_teamQueuedAt ) ) / MILLISECONDS );
}

UnicodeString onlinePlaySearch( void )
{
	const Int seconds = searching() ? searchSeconds() : 0;
	UnicodeString words;
	if (s_searchSince)
		return joined( TheGameText->fetch( "GUI:PlayFinding" ), clockText( seconds ) );
	if (searching())
		words.format( TheGameText->fetch( "GUI:OnlineHubFindingTeam" ), sizeText( OnlineGetTeamAIQueue() ).str(), seconds / SECONDS_PER_MINUTE,
			seconds % SECONDS_PER_MINUTE );
	return words;
}

/// the window of win chances against the whole scale, beside the line that names it: what is taken now, what the
/// next step takes, and the widest
static void drawChances( const IRegion2D &beside, Int lo, Int hi )
{
	enum { WIDE = 420, TALL = 132, PAD = 20, TRACK_AT = 66, TRACK = 24, STEP = 5, WIDEST_LO = 30, WIDEST_HI = 70, GAP = 12, NUMBERS_AT = 106 };
	IRegion2D box;
	box.hi.x = beside.lo.x - homePx( (Real)GAP );
	box.lo.x = box.hi.x - homePx( (Real)WIDE );
	box.hi.y = beside.hi.y;
	box.lo.y = box.hi.y - homePx( (Real)TALL );
	homeBox( box );
	homeFill( box, GameMakeColor( 0, 0, 0, 120 ) );
	const IRegion2D track = homeIn( box, PAD, TRACK_AT, WIDE - PAD, TRACK_AT + TRACK );
	const Int run = track.hi.x - track.lo.x;
	homeWords( TheGameText->fetch( "GUI:QMBeatLabel" ), homeFont( UIStyle::MENU_TEXT_HINT ), track.lo.x, homeIn( box, 0, 30, 0, 0 ).lo.y, UIStyle::INK,
		HOME_LEFT, run );
	homeFill( track, UIStyle::withAlpha( UIStyle::FRAME, 80 ) );
	const Int bands[][ 2 ] = { { max( (Int)WIDEST_LO, lo - STEP ), min( (Int)WIDEST_HI, hi + STEP ) }, { lo, hi } };
	const Color colors[] = { UIStyle::withAlpha( UIStyle::EDGE, 110 ), UIStyle::EDGE };
	for (size_t i = 0; i < ARRAY_SIZE( bands ); ++i)
		TheDisplay->drawFillRect( track.lo.x + run * bands[ i ][ 0 ] / 100, track.lo.y, run * ( bands[ i ][ 1 ] - bands[ i ][ 0 ] ) / 100,
			track.hi.y - track.lo.y, colors[ i ] );
	const Int numbers[] = { 0, WIDEST_LO, lo, hi, WIDEST_HI, 100 };
	for (size_t i = 0; i < ARRAY_SIZE( numbers ); ++i)
	{
		const Bool edge = i == 2 || i == 3, widest = numbers[ i ] == WIDEST_LO || numbers[ i ] == WIDEST_HI;
		if (!edge && ( numbers[ i ] == lo || numbers[ i ] == hi ))
			continue;
		const Int x = track.lo.x + run * numbers[ i ] / 100;
		if (widest)
			TheDisplay->drawFillRect( x, track.lo.y - homePx( 6.0f ), homePx( 2.0f ), track.hi.y - track.lo.y + 2 * homePx( 6.0f ), UIStyle::EDGE_LIT );
		UnicodeString number;
		number.format( u"%d", numbers[ i ] );
		homeWords( number, homeFont( UIStyle::MENU_TEXT_LABEL ), x, homeIn( box, 0, NUMBERS_AT, 0, 0 ).lo.y, edge ? UIStyle::INK : UIStyle::MUTED,
			numbers[ i ] == 0 ? HOME_LEFT : numbers[ i ] == 100 ? HOME_RIGHT : HOME_CENTRE );
	}
}

static void drawSearchLine( GameWindow *pane, const IRegion2D &at )
{
	homeBox( at );
	UIStyle::litEdge( at, UIStyle::EDGE );
	const Bool ranked = s_searchSince != 0;
	const IRegion2D text = homeIn( at, 16, 0, COLUMN - 16, 0 );
	const Int room = text.hi.x - text.lo.x, first = homeIn( at, 0, 23, 0, 0 ).lo.y, second = homeIn( at, 0, 50, 0, 0 ).lo.y,
		third = homeIn( at, 0, 78, 0, 0 ).lo.y;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const Int clock = homeWords( clockText( searchSeconds() ), homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ), text.hi.x, first, UIStyle::INK, HOME_RIGHT );
	homeWords( ranked ? TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" ) : joined( TheGameText->fetch( "GUI:OnlineHubVsAITitle" ),
		sizeText( OnlineGetTeamAIQueue() ) ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), text.lo.x, first, UIStyle::INK, HOME_LEFT,
		room - clock - homePx( 12.0f ) );
	if (!s_note.isEmpty())
	{
		const std::vector<UnicodeString> &lines = homeLines( s_note, hint, room, 2 );
		for (size_t i = 0; i < lines.size(); ++i)
			homeWords( lines[ i ], hint, text.lo.x, homeIn( at, 0, 54.0f + 22.0f * i, 0, 0 ).lo.y, UIStyle::GOLD );
		return;
	}
	const UnicodeString picks = joined( armyName( ranked ? s_searchArmy : s_army ), GameSpeedText( ranked ? s_rankedSpeed : s_computerSpeed ) );
	homeWords( joinedCity( picks ), hint, text.lo.x, second, UIStyle::INK, HOME_LEFT, room );

	Real chanceLo = 0.0f, chanceHi = 0.0f;
	Int nextMs = -1;
	if (!ranked || !OnlineGetQuickMatchChanceWindow( chanceLo, chanceHi, nextMs ))
		return;
	const Int lo = REAL_TO_INT( chanceLo + 0.5f ), hi = REAL_TO_INT( chanceHi + 0.5f );
	UnicodeString words;
	Int widens = 0;
	if (nextMs >= 0)
	{
		const Int seconds = ( nextMs + MILLISECONDS - 1 ) / MILLISECONDS;
		words.format( TheGameText->fetch( "GUI:QMWidens" ), seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE );
		widens = homeWords( words, hint, text.hi.x, third, UIStyle::MUTED, HOME_RIGHT, room / 2 ) + homePx( 12.0f );
	}
	words.format( TheGameText->fetch( "GUI:QMWindowValue" ), lo, hi );
	homeWords( words, hint, text.lo.x, third, UIStyle::MUTED, HOME_LEFT, room - widens );
	const IRegion2D line = homeIn( at, 0, 64, COLUMN, LINE_TALL );
	if (homeHovered( pane, line ))
		drawChances( at, lo, hi );
}

/// one slope of the light on the key, cut where the key ends
static void drawSlope( const IRegion2D &key, Int left, Int right, Int first, Int last )
{
	IRegion2D cut = key;
	cut.lo.x = max( key.lo.x, left );
	cut.hi.x = min( key.hi.x, right );
	if (cut.hi.x > cut.lo.x)
		homeFade( cut, first + ( last - first ) * ( cut.lo.x - left ) / ( right - left ), first + ( last - first ) * ( cut.hi.x - left ) / ( right - left ),
			TRUE, UIStyle::EDGE_LIT );
}

/// FINDING MATCH with a light going over it, and the cross that ends the search
static void drawSearchKey( GameWindow *pane, const IRegion2D &at )
{
	enum { STOP_WIDE = 80, GAP = 12, SWEEP_MS = 1800, SLOPE_WIDE = 70, SWEEP_ALPHA = 46 };
	static const Real STOP_CROSS_LARGER = 2.4f;
	IRegion2D key = at, stop = at;
	stop.lo.x = at.hi.x - homePx( (Real)STOP_WIDE );
	key.hi.x = stop.lo.x - homePx( (Real)GAP );
	UIStyle::menuKey( key, NULL, UIStyle::KEY_NORMAL, TRUE );
	const Int slope = homePx( (Real)SLOPE_WIDE ), run = key.hi.x - key.lo.x + 2 * slope;
	const Int crest = key.lo.x - slope + REAL_TO_INT( run * ( Clock_Milliseconds() % SWEEP_MS ) / (Real)SWEEP_MS );
	drawSlope( key, crest - slope, crest, 0, SWEEP_ALPHA );
	drawSlope( key, crest, crest + slope, SWEEP_ALPHA, 0 );
	homeWords( UIStyle::capitals( TheGameText->fetch( s_searchSince ? "GUI:PlayFinding" : "GUI:PlayFindingTeam" ) ), homeFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ),
		( key.lo.x + key.hi.x ) / 2, middleOf( key ), UIStyle::INK, HOME_CENTRE, key.hi.x - key.lo.x - 2 * homePx( 10.0f ) );
	homeCell( pane, key, NULL );
	const Bool hovered = homeHovered( pane, stop );
	homeFill( stop, GameMakeColor( 0, 0, 0, 190 ) );
	homeFill( stop, UIStyle::withAlpha( HELD_RED, hovered ? 90 : 34 ) );
	homeEdge( stop, HELD_RED );
	homeMark( stop, HOME_MARK_NO, HELD_RED, STOP_CROSS_LARGER );
	homeCell( pane, stop, pressStop );
}

static void drawPlayKey( GameWindow *pane, const IRegion2D &at )
{
	enum { PLAY_TEXT = 26 };
	if (s_pageKeyed)
	{
		homeMainKey( pane, at, s_pageKey.words, s_pageKey.line, s_pageKey.press, s_pageKey.live && !onlinePlayWaiting(), TRUE, PLAY_TEXT );
		return;
	}
	const UnicodeString held = heldWords( s_mode );
	const char *words = "GUI:OnlineHubPlay";
	UnicodeString line = pickedLine();
	if (barOpen())
	{
		if (s_mode == ONLINE_PLAY_RANKED)
			words = "GUI:PlayFindMatch";
		else if (wantsTeam())
			words = "GUI:OnlineHubFindTeam";
	}
	else if (!held.isEmpty())
		line = held;
	else if (s_mode == ONLINE_PLAY_RANKED)
		line = TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" );
	else
		line = joined( joined( TheGameText->fetch( "GUI:OnlineHubVsAITitle" ), sizeText( s_teamSize ) ), GameSpeedText( s_computerSpeed ) );
	// closed it opens the bar whatever holds the picked game back: the bar has the others
	const Bool live = !pageBusy() && ( !barOpen() || held.isEmpty() );
	homeMainKey( pane, at, UIStyle::capitals( TheGameText->fetch( words ) ), line, pressPlay, live, TRUE, PLAY_TEXT );
}

/// a key that gives something up: red, a cross beside its words when it has a line under them
static void drawRedKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, HomePress press, Int index )
{
	enum { TEXT = 16, WORDS_UP = 9, LINE_DOWN = 12, CROSS = 13 };
	const Bool hovered = homeHovered( pane, at );
	homeFill( at, hovered ? GameMakeColor( 92, 24, 20, 240 ) : GameMakeColor( 58, 14, 12, 240 ) );
	homeEdge( at, hovered ? HELD_RED : GameMakeColor( 150, 50, 40, 255 ) );
	homeCell( pane, at, press, index );
	const Int centre = ( at.lo.x + at.hi.x ) / 2, room = at.hi.x - at.lo.x - 2 * homePx( 24.0f );
	GameFont *bold = homeFont( TEXT, TRUE );
	if (line.isEmpty())
	{
		homeWords( words, bold, centre, middleOf( at ), UIStyle::INK, HOME_CENTRE, room );
		return;
	}
	const Int middle = middleOf( at ) - homePx( (Real)WORDS_UP ), cross = homePx( (Real)CROSS );
	const Int wide = homeWords( words, bold, centre - cross, middle, UIStyle::INK, HOME_CENTRE, room - 2 * cross );
	IRegion2D mark;
	mark.lo.x = centre + wide / 2;
	mark.lo.y = middle - cross / 2;
	mark.hi.x = mark.lo.x + cross;
	mark.hi.y = mark.lo.y + cross;
	homeMark( mark, HOME_MARK_NO, HELD_RED );
	homeWords( line, homeFont( UIStyle::MENU_TEXT_HINT ), centre, middleOf( at ) + homePx( (Real)LINE_DOWN ), UIStyle::INK, HOME_CENTRE, room );
}

static void drawReconnect( GameWindow *pane, const IRegion2D &key )
{
	enum { RECONNECT_TEXT = 26 };
	const Bool otherBuild = s_rejoinRefused == "crc";
	const Int left = onlinePlaySeatLeft( s_seat );
	UnicodeString line = s_seat.map.isEmpty() ? TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" )
		: joined( homeMapName( s_seat.map ), TheGameText->fetch( "GUI:OnlineRejoinCustom" ) );
	if (s_rejoinAsked)
		line = TheGameText->fetch( s_held ? "GUI:OnlineRejoinWaiting" : "GUI:RejoinWaitingForLog" );
	else if (otherBuild)
		line = TheGameText->fetch( "GUI:ReconnectOtherBuild" );
	else if (s_rejoinRefused.isNotEmpty())
		line = TheGameText->fetch( "GUI:OnlineRejoinRefusedRelay" );
	else if (left >= 0)
	{
		UnicodeString clock;
		clock.format( TheGameText->fetch( "GUI:ReconnectLeft" ), clockText( left ).str() );
		line = joined( line, clock );
	}
	homeMainKey( pane, key, UIStyle::capitals( TheGameText->fetch( "GUI:Reconnect" ) ), line, pressReconnect, !otherBuild && !pageBusy(), TRUE,
		RECONNECT_TEXT );
}

/// the page has a place for LEAVE MATCH beside RECONNECT, and a match is held
static Bool leaveStandsBeside( void )
{
	return s_held && s_page.leaveKey.hi.x > s_page.leaveKey.lo.x;
}

/// what stands over PLAY in a box, at 1080, 0 for nothing
static Int lineTall( void )
{
	if (leaveStandsBeside())
		return 0;
	if (s_held)
		return TouchUI_enabled() ? LEAVE_TOUCH_TALL : LEAVE_TALL;
	return searching() || !s_note.isEmpty() ? (Int)LINE_TALL : 0;
}

static IRegion2D leaveBox( void )
{
	return homeRect( s_page.leaveKey.lo.x, s_page.leaveKey.lo.y, s_page.leaveKey.hi.x, s_page.leaveKey.hi.y );
}

/// under the open bar PLAY stands where the bar does, on the home's board
static Bool footOnMenuBoard( void )
{
	return s_page.menuBoard && !barOpen();
}

static void drawFoot( GameWindow *window, WinInstanceData *instData )
{
	homeStandOn( footOnMenuBoard() );
	const IRegion2D pane = homePaneBegin( window );
	IRegion2D key = playBox();
	const IRegion2D line = homeIn( pane, 0, 0, COLUMN, LINE_TALL );
	if (s_held || s_rejoinAsked)
	{
		if (s_held)
			drawRedKey( window, leaveStandsBeside() ? leaveBox() : homeIn( pane, 0, 0, COLUMN, (Real)lineTall() ),
				UIStyle::capitals( TheGameText->fetch( "GUI:ReconnectLeave" ) ),
				TheGameText->fetch( s_seat.ranked ? "GUI:ReconnectLoss" : "GUI:ReconnectKept" ), pageBusy() ? NULL : pressLeaveMatch, 0 );
		drawReconnect( window, key );
	}
	else if (searching())
	{
		drawSearchLine( window, line );
		drawSearchKey( window, key );
	}
	else
	{
		if (!s_note.isEmpty())
		{
			enum { NOTE_PITCH = 22 };
			homeBox( line );
			GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
			const std::vector<UnicodeString> &lines = homeLines( s_note, hint, line.hi.x - line.lo.x - 2 * homePx( 16.0f ), NOTE_LINES );
			const Real first = LINE_TALL / 2.0f - NOTE_PITCH * ( (Int)lines.size() - 1 ) / 2.0f;
			for (size_t i = 0; i < lines.size(); ++i)
				homeWords( lines[ i ], hint, line.lo.x + homePx( 16.0f ), homeIn( line, 0, first + NOTE_PITCH * (Int)i, 0, 0 ).lo.y, UIStyle::INK );
		}
		drawPlayKey( window, key );
	}
	homeStandOn( FALSE );
}

Int onlinePlayColumnFoot( void )
{
	const Int top = TouchUI_enabled() ? TOUCH_PLAY_TOP : PLAY_TOP;
	const Real larger = TouchUI_enabled() ? homePx( 1000.0f ) / (Real)max( 1, homeRect( 0, 0, 1000, 0 ).hi.x - homeRect( 0, 0, 0, 0 ).lo.x ) : 1.0f;
	return top - FOOT_GAP - ( lineTall() ? REAL_TO_INT( ( lineTall() + FOOT_GAP ) * larger ) : 0 );
}

//-------------------------------------------------------------------------------------------------
// The opponent found, over everything until the match loads.
//-------------------------------------------------------------------------------------------------
enum { OVER_DARK = 168 };

/// a box in the middle of the screen, at 1080
static IRegion2D centred( const IRegion2D &pane, Int wide, Int tall )
{
	IRegion2D box;
	box.lo.x = ( pane.lo.x + pane.hi.x - homePx( (Real)wide ) ) / 2;
	box.lo.y = ( pane.lo.y + pane.hi.y - homePx( (Real)tall ) ) / 2;
	box.hi.x = box.lo.x + homePx( (Real)wide );
	box.hi.y = box.lo.y + homePx( (Real)tall );
	return box;
}

static const PoolMap *revealMap( void )
{
	if (s_reveal.mapIdx < 0 || s_reveal.mapIdx >= (Int)s_pool.size())
		return NULL;
	PoolMap &map = s_pool[ s_reveal.mapIdx ];
	if (map.data && !map.pictureAsked)
	{
		map.pictureAsked = TRUE;
		map.picture = getMapPreviewImage( map.data->m_fileName );
	}
	return map.data ? &map : NULL;
}

struct Seat
{
	const char *label;
	AsciiString nick;
	UnicodeString name;
	Int army, color;
	const OnlineLadderRow *row;		///< what qm.matched said of him, for what the server's card lacks
};

static void drawSeat( const IRegion2D &at, const Seat &seat, Bool mine )
{
	enum { PAD = 20, FACE = 150, TEXT = 190, RANK = 36, SWATCH = 18, NICK = 24, FIGURE = 30 };
	homeBox( at );
	TheDisplay->drawFillRect( mine ? at.lo.x + 1 : at.hi.x - 1 - homePx( 5.0f ), at.lo.y + 1, homePx( 5.0f ), at.hi.y - at.lo.y - 2, seatColor( seat.color ) );
	OnlinePlayerInfo info;
	if (seat.nick.isNotEmpty())
		OnlineGetPlayerInfo( seat.nick, info );
	if (seat.row && !info.hasRating && seat.row->hasRating)
	{
		info.hasRating = TRUE;
		info.exactRating = seat.row->exactRating;
		info.hasElo = seat.row->hasElo;
		info.elo = seat.row->elo;
	}
	if (seat.row && info.tier.isEmpty())
		info.tier = seat.row->tier;

	const IRegion2D face = homeIn( at, PAD, PAD, PAD + FACE, PAD + FACE );
	if (const Image *picture = armyFace( seat.army ))
	{
		UIStyle::coverImage( picture, face.lo.x, face.lo.y, face.hi.x - face.lo.x, face.hi.y - face.lo.y );
		homeEdge( face, UIStyle::FRAME );
	}
	else
		homeWell( face );
	const Color color = mine ? UIStyle::GOLD : UIStyle::INK;
	const Int x = homeIn( at, TEXT, 0, 0, 0 ).lo.x, right = at.hi.x - homePx( (Real)PAD );
	homeCapitals( TheGameText->fetch( seat.label ), x, homeIn( at, 0, 32, 0, 0 ).lo.y, UIStyle::MUTED, HOME_LEFT, right - x );
	// the platform's mark before the nick, his site badges after it, the nick cut to leave them room
	const Int nickAt = homeIn( at, 0, 62, 0, 0 ).lo.y, mark = homePx( 22.0f );
	const Int before = UIStyle::drawPlatform( OnlinePlatformOf( seat.nick ), x, nickAt, mark, color );
	const Int badges = UIStyle::badgesWidth( seat.nick, mark ), gap = homePx( 10.0f );
	const Int name = homeWords( seat.name, homeFont( NICK, TRUE ), x + before, nickAt, color, HOME_LEFT, right - x - before - ( badges ? badges + gap : 0 ), TRUE );
	if (badges)
		UIStyle::drawBadges( seat.nick, x + before + name + gap, nickAt, mark );
	homeWords( armyName( seat.army ), homeFont( UIStyle::MENU_TEXT_BODY ), x, homeIn( at, 0, 94, 0, 0 ).lo.y, UIStyle::MUTED, HOME_LEFT, right - x );
	const UIStyle::RatingTier tier = UIStyle::playerTier( info );
	const PlayerTemplate *army = seat.army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( seat.army ) : NULL;
	const IRegion2D rank = homeIn( at, TEXT, 118, TEXT + RANK, 118 + RANK );
	homePortrait( UIStyle::tierImage( tier, army && army->getBaseSide().isNotEmpty() ? army->getBaseSide() : AsciiString( "Random" ) ), rank );
	homeWords( OnlineTierName( UIStyle::tierKey( tier ) ), homeFont( UIStyle::MENU_TEXT_BODY ), rank.hi.x + gap, middleOf( rank ), UIStyle::INK, HOME_LEFT,
		right - rank.hi.x - gap );

	const IRegion2D rule = homeIn( at, PAD, 186, 0, 187 );
	UIStyle::litLine( rule.lo.x, rule.lo.y, right - rule.lo.x, 1, UIStyle::FRAME );
	const Int head = homeIn( at, 0, 204, 0, 0 ).lo.y, foot = homeIn( at, 0, 230, 0, 0 ).lo.y, half = ( right - rule.lo.x ) / 2;
	homeCapitals( TheGameText->fetch( "GUI:OnlineLadderRatingLabel" ), rule.lo.x, head, UIStyle::MUTED, HOME_LEFT, half );
	homeWords( info.hasRating ? UIStyle::ladderText( info.shown(), info.hasElo ) : UnicodeString( u"\x2013" ), homeFont( FIGURE ), rule.lo.x, foot, UIStyle::INK );
	homeCapitals( TheGameText->fetch( "GUI:Color" ), right, head, UIStyle::MUTED, HOME_RIGHT, half );
	const Int swatch = homePx( (Real)SWATCH );
	IRegion2D dye;
	dye.hi.x = right - homeWords( colorName( seat.color ), homeFont( UIStyle::MENU_TEXT_BODY ), right, foot, UIStyle::INK, HOME_RIGHT, half - swatch - gap ) - gap;
	dye.lo.x = dye.hi.x - swatch;
	dye.lo.y = foot - swatch / 2;
	dye.hi.y = dye.lo.y + swatch;
	drawSwatch( dye, seat.color );
}

/// the map the server drew from the maps neither player vetoed, and the match's facts
static void drawFoundMap( const IRegion2D &at, Int asked )
{
	enum { PAD = 16, TALL = 200, PICTURE = TALL - 2 * PAD, TEXT = PICTURE + 2 * PAD + 8, FACTS = 760, RIGHT = 1140, FACT_PITCH = 40, NAME = 24 };
	homeBox( at );
	const IRegion2D picture = homeIn( at, PAD, PAD, PAD + PICTURE, PAD + PICTURE );
	const PoolMap *map = revealMap();
	if (map && map->picture)
	{
		TheDisplay->drawImage( map->picture, picture.lo.x, picture.lo.y, picture.hi.x, picture.hi.y );
		homeEdge( picture, UIStyle::FRAME );
	}
	else
		homeWell( picture );
	const IRegion2D text = homeIn( at, TEXT, 0, FACTS - 24, 0 ), facts = homeIn( at, FACTS, 0, RIGHT, 0 );
	homeCapitals( TheGameText->fetch( "GUI:OnlineMapLabel" ), text.lo.x, homeIn( at, 0, 34, 0, 0 ).lo.y, UIStyle::ACTIVE );
	homeWords( map ? map->data->m_displayName : UnicodeString( u"\x2013" ), homeFont( NAME, TRUE ), text.lo.x, homeIn( at, 0, 70, 0, 0 ).lo.y, UIStyle::INK,
		HOME_LEFT, text.hi.x - text.lo.x );
	// the speed while the slower pick is asked, or what came of it
	const Bool asking = asked && !s_reveal.speedFinal;
	UnicodeString line;
	if (asking && s_reveal.speedWait)
		line.format( TheGameText->fetch( "GUI:QMSpeedWaiting" ), opponentName().str(), GameSpeedText( asked ).str() );
	else if (asked && !asking)
		line.format( TheGameText->fetch( s_reveal.speed == asked ? "GUI:QMSpeedAccepted" : "GUI:QMSpeedDeclined" ), GameSpeedText( s_reveal.speed ).str() );
	GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY );
	const std::vector<UnicodeString> &lines = homeLines( line, body, text.hi.x - text.lo.x, 2 );
	for (size_t i = 0; i < lines.size(); ++i)
		homeWords( lines[ i ], body, text.lo.x, homeIn( at, 0, 112.0f + 26.0f * i, 0, 0 ).lo.y, asking ? UIStyle::MUTED : UIStyle::INK );

	UnicodeString speed = GameSpeedText( s_reveal.speed );
	if (asking)
		speed.format( u"%s / %s", GameSpeedText( min( s_reveal.speed, asked ) ).str(), GameSpeedText( max( s_reveal.speed, asked ) ).str() );
	const char *const heads[] = { "GUI:OnlineModeLabel", "GUI:OnlineServerLabel", "GUI:OnlineSpeedLabel" };
	const UnicodeString values[] = { TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" ), UIStyle::onlineServerLine(), speed };
	for (size_t i = 0; i < ARRAY_SIZE( heads ); ++i)
	{
		const Int middle = homeIn( at, 0, 60.0f + FACT_PITCH * i, 0, 0 ).lo.y;
		const Int head = homeWords( TheGameText->fetch( heads[ i ] ), body, facts.lo.x, middle, UIStyle::MUTED );
		homeWords( values[ i ], body, facts.hi.x, middle, UIStyle::INK, HOME_RIGHT, facts.hi.x - facts.lo.x - head - homePx( 12.0f ) );
	}
}

/// the two seats facing, VS and the win chance between them, the map, and the countdown to game.start
static void drawFound( const IRegion2D &pane )
{
	enum { WIDE = 1160, TALL = 534, SEAT = 500, SEAT_TALL = 250, MAP_TOP = 266, MAP_BOTTOM = 466, CLOCK_TOP = 482, VS_TEXT = 40, FIGURE = 30 };
	const IRegion2D box = centred( pane, WIDE, TALL );
	const OnlineLadderRow *row = s_reveal.opponents.empty() ? NULL : &s_reveal.opponents[ 0 ];
	Seat me, he;
	me.label = "GUI:QMYou";
	me.nick = TheGameSpyInfo->getLocalName();
	me.name = fromServer( me.nick );
	me.army = s_searchArmy;
	me.color = s_color;
	me.row = NULL;
	he.label = "GUI:OnlineOpponentLabel";
	he.nick = row ? row->nick : AsciiString::TheEmptyString;
	he.name = opponentName();
	he.army = row ? row->side : PLAYERTEMPLATE_RANDOM;
	he.color = row ? row->color : -1;
	he.row = row;
	drawSeat( homeIn( box, 0, 0, SEAT, SEAT_TALL ), me, TRUE );
	drawSeat( homeIn( box, WIDE - SEAT, 0, WIDE, SEAT_TALL ), he, FALSE );

	const IRegion2D between = homeIn( box, SEAT + 10, 0, WIDE - SEAT - 10, SEAT_TALL );
	const Int centre = ( between.lo.x + between.hi.x ) / 2, room = between.hi.x - between.lo.x;
	homeWords( UIStyle::capitals( TheGameText->fetch( "GUI:QMFound" ) ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), centre,
		homeIn( box, 0, -36, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE );
	homeWords( TheGameText->fetch( "GUI:QMVs" ), homeFont( VS_TEXT, TRUE ), centre, homeIn( box, 0, 78, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE );
	if (s_reveal.hasChance)
	{
		const Int own = max( 0, min( 100, REAL_TO_INT( s_reveal.chance * 100.0f + 0.5f ) ) );
		homeCapitals( TheGameText->fetch( "GUI:QMChance" ), centre, homeIn( box, 0, 136, 0, 0 ).lo.y, UIStyle::MUTED, HOME_CENTRE, room );
		homeWords( UIStyle::percentText( own ), homeFont( FIGURE ), centre, homeIn( box, 0, 166, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE );
		IRegion2D share = homeIn( box, SEAT + 20, 196, WIDE - SEAT - 20, 201 );
		homeFill( share, seatColor( he.color ) );
		share.hi.x = share.lo.x + ( share.hi.x - share.lo.x ) * own / 100;
		homeFill( share, seatColor( me.color ) );
	}

	const Int asked = s_reveal.speedAsk ? s_reveal.speedAsk : s_reveal.speedWait;
	drawFoundMap( homeIn( box, 0, MAP_TOP, WIDE, MAP_BOTTOM ), asked );

	// one wide outline filling as the load screen's bar fills; at zero it waits on the server's game.start
	const UnsignedInt now = Clock_Milliseconds();
	Real done;
	UnicodeString label;
	if (asked && !s_reveal.speedFinal)
	{
		done = (Int)( now - s_revealStarted ) / (Real)ONLINE_SPEED_ASK_MS;
		label.format( TheGameText->fetch( "GUI:QMSpeedBanner" ), GameSpeedText( asked ).str() );
	}
	else
	{
		const Int left = (Int)( s_revealEnds - now ), length = (Int)( s_revealEnds - s_revealStarted );
		label.format( TheGameText->fetch( "GUI:QMStartsBanner" ), left > 0 ? ( left + MILLISECONDS - 1 ) / MILLISECONDS : 0 );
		done = length > 0 ? 1.0f - left / (Real)length : 1.0f;
	}
	const IRegion2D clock = homeIn( box, 0, CLOCK_TOP, WIDE, TALL );
	homeFill( clock, GameMakeColor( 0, 0, 0, 170 ) );
	homeEdge( clock, UIStyle::EDGE );
	IRegion2D fill = homeIn( box, 3, CLOCK_TOP + 3, WIDE - 3, TALL - 3 );
	fill.hi.x = fill.lo.x + REAL_TO_INT( ( fill.hi.x - fill.lo.x ) * max( 0.0f, min( 1.0f, done ) ) );
	homeFill( fill, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
	homeWords( UIStyle::capitals( label ), homeFont( UIStyle::MENU_TEXT_KEY, TRUE ), ( clock.lo.x + clock.hi.x ) / 2, middleOf( clock ), UIStyle::INK, HOME_CENTRE,
		clock.hi.x - clock.lo.x - 2 * homePx( 24.0f ) );
}

/// the word for a win chance in percent: the closer to even the better the match
static const char *matchQuality( Int chance )
{
	enum { EVEN = 50, GOOD_OFF = 5, FAIR_OFF = 10 };
	const Int off = abs( chance - EVEN );
	return off <= GOOD_OFF ? "GUI:ReadyGood" : off <= FAIR_OFF ? "GUI:ReadyFair" : "GUI:ReadyPoor";
}

static UnicodeString pingText( Int ms )
{
	UnicodeString text( u"\x2013" );
	if (ms >= 0)
		text.format( u"%d ms", ms );
	return text;
}

static UnicodeString numberText( Int number )
{
	UnicodeString text( u"\x2013" );
	if (number >= 0)
		text.format( u"%d", number );
	return text;
}

/// how good the match is, and nothing of who or where: nobody declines a person or a map
static void drawReady( GameWindow *window, const IRegion2D &pane )
{
	enum { WIDE = 720, TALL = 508, ASK_TALL = 46, PAD = 32, HEAD = 82, ACCEPT_TEXT = 40, WAIT_TEXT = 20, KEY_TEXT = 16, LAMP = 14, FIGURE = 24,
		KEY_TALL = 48, TOUCH_KEY_TALL = 70, KEY_FOOT = 18, KEY_GAP = 12, CHECK = 24 };
	const Bool touch = TouchUI_enabled();
	const Int keyTall = touch ? TOUCH_KEY_TALL : KEY_TALL, tall = TALL + ( s_ready.speedAsk ? ASK_TALL : 0 ) + keyTall - KEY_TALL;
	const IRegion2D box = centred( pane, WIDE, tall ), ground = touch ? pane : box;
	homeFill( ground, GameMakeColor( 8, 12, 18, 236 ) );
	if (!touch)
		UIStyle::litEdge( ground, UIStyle::EDGE );
	const Int centre = ( box.lo.x + box.hi.x ) / 2;
	const IRegion2D inner = homeIn( box, PAD, 0, WIDE - PAD, 0 );
	homeWords( UIStyle::capitals( TheGameText->fetch( "GUI:ReadyTitle" ) ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), centre,
		homeIn( box, 0, 41, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE, inner.hi.x - inner.lo.x );
	UIStyle::litLine( ground.lo.x, homeIn( box, 0, HEAD, 0, 0 ).lo.y, ground.hi.x - ground.lo.x, 1, UIStyle::FRAME );
	GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY ), *strong = homeFont( UIStyle::MENU_TEXT_BODY, TRUE );
	homeWords( joinedCity( TheGameText->fetch( "GUI:OnlineHubQuickMatchLead" ) ), body, centre, homeIn( box, 0, 114, 0, 0 ).lo.y,
		UIStyle::MUTED, HOME_CENTRE, inner.hi.x - inner.lo.x );

	const Bool open = !s_ready.answered;
	homeMainKey( window, homeIn( box, 140, 138, 580, 226 ), open ? UIStyle::capitals( TheGameText->fetch( "GUI:Accept" ) ) : TheGameText->fetch( "GUI:ReadyWaiting" ),
		UnicodeString::TheEmptyString, pressAccept, open, open, open ? ACCEPT_TEXT : WAIT_TEXT );
	IRegion2D time = homeIn( box, 140, 238, 580, 242 );
	homeFill( time, UIStyle::FRAME );
	time.hi.x = time.lo.x + REAL_TO_INT( ( time.hi.x - time.lo.x ) * ( s_ready.leftMs / (Real)max( 1, s_ready.lengthMs ) ) );
	homeFill( time, UIStyle::EDGE_LIT );
	const Int accepted = homeIn( box, 0, 264, 0, 0 ).lo.y;
	Int x = homeIn( box, 140, 0, 0, 0 ).lo.x;
	for (Int player = 0; player < 2; ++player)
	{
		IRegion2D lamp;
		lamp.lo.x = x;
		lamp.lo.y = accepted - homePx( (Real)LAMP ) / 2;
		lamp.hi.x = x + homePx( (Real)LAMP );
		lamp.hi.y = lamp.lo.y + homePx( (Real)LAMP );
		homeFill( lamp, player < s_ready.accepted ? UIStyle::ACTIVE : GameMakeColor( 0, 0, 0, 170 ) );
		homeEdge( lamp, player < s_ready.accepted ? UIStyle::ACTIVE : UIStyle::FRAME );
		x = lamp.hi.x + homePx( 6.0f );
	}
	UnicodeString words;
	words.format( TheGameText->fetch( "GUI:ReadyAccepted" ), s_ready.accepted );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_HINT ), x + homePx( 4.0f ), accepted, UIStyle::INK );
	homeWords( clockText( ( s_ready.leftMs + MILLISECONDS - 1 ) / MILLISECONDS ), strong, homeIn( box, 580, 0, 0, 0 ).lo.x, accepted, UIStyle::INK, HOME_RIGHT );

	const Int chance = REAL_TO_INT( s_ready.chance * 100.0f + 0.5f ), quality = homeIn( box, 0, 322, 0, 0 ).lo.y;
	UIStyle::litLine( inner.lo.x, homeIn( box, 0, 296, 0, 0 ).lo.y, inner.hi.x - inner.lo.x, 1, UIStyle::FRAME );
	x = inner.lo.x + homeCapitals( TheGameText->fetch( "GUI:ReadyQuality" ), inner.lo.x, quality, UIStyle::ACTIVE ) + homePx( 12.0f );
	homeWords( TheGameText->fetch( matchQuality( chance ) ), strong, x, quality, UIStyle::INK );
	UnicodeString speed = GameSpeedText( s_speedTaken ? s_ready.speedAsk : s_ready.speed );
	if (s_ready.speedWait)
		speed.format( u"%s / %s", GameSpeedText( s_ready.speed ).str(), GameSpeedText( s_ready.speedWait ).str() );
	const struct { Int left; const char *head; UnicodeString value; } facts[] = { { PAD, "GUI:QMChance", UIStyle::percentText( chance ) },
		{ 184, "GUI:ReadyGap", numberText( s_ready.gap ) }, { 310, "GUI:ReadyYourPing", pingText( s_ready.ping ) },
		{ 440, "GUI:ReadyTheirPing", pingText( s_ready.theirPing ) }, { 574, "GUI:OnlineSpeedLabel", speed } };
	for (size_t i = 0; i < ARRAY_SIZE( facts ); ++i)
	{
		const Int next = i + 1 < ARRAY_SIZE( facts ) ? facts[ i + 1 ].left - 10 : WIDE - 8;
		const IRegion2D cell = homeIn( box, (Real)facts[ i ].left, 360, (Real)next, 390 );
		homeCapitals( TheGameText->fetch( facts[ i ].head ), cell.lo.x, cell.lo.y, UIStyle::MUTED, HOME_LEFT, cell.hi.x - cell.lo.x );
		homeWords( facts[ i ].value, homeFont( FIGURE, TRUE ), cell.lo.x, cell.hi.y, UIStyle::INK, HOME_LEFT, cell.hi.x - cell.lo.x );
	}
	if (s_ready.speedAsk)
	{
		const IRegion2D row = homeIn( box, PAD, touch ? 402.0f : 412.0f, WIDE - PAD, touch ? 474.0f : 448.0f );
		IRegion2D tick = row;
		tick.hi.x = tick.lo.x + homePx( (Real)CHECK );
		tick.lo.y = middleOf( row ) - homePx( (Real)CHECK ) / 2;
		tick.hi.y = tick.lo.y + homePx( (Real)CHECK );
		homeFill( tick, GameMakeColor( 0, 0, 0, 170 ) );
		homeEdge( tick, s_speedTaken ? UIStyle::ACTIVE : open && homeHovered( window, row ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		if (s_speedTaken)
			homeMark( tick, HOME_MARK_YES, UIStyle::ACTIVE );
		words.format( TheGameText->fetch( "GUI:ReadySpeed" ), GameSpeedText( s_ready.speedAsk ).str() );
		homeWords( words, body, tick.hi.x + homePx( 12.0f ), middleOf( row ), UIStyle::INK, HOME_LEFT, row.hi.x - tick.hi.x - homePx( 12.0f ) );
		if (open)
			homeCell( window, row, pressSpeedTaken );
	}
	const Real foot = (Real)( tall - KEY_FOOT ), half = ( WIDE - 2 * PAD - KEY_GAP ) / 2.0f;
	UIStyle::litLine( ground.lo.x, homeIn( box, 0, foot - keyTall - KEY_FOOT, 0, 0 ).lo.y, ground.hi.x - ground.lo.x, 1, UIStyle::FRAME );
	homeKey( window, homeIn( box, PAD, foot - keyTall, PAD + half, foot ), UIStyle::capitals( TheGameText->fetch( "GUI:ReadyDecline" ) ), pressDecline, 0, open,
		KEY_TEXT );
	homeKey( window, homeIn( box, WIDE - PAD - half, foot - keyTall, WIDE - PAD, foot ), UIStyle::capitals( TheGameText->fetch( "GUI:ReadyAgain" ) ), pressAgain, 0,
		open, KEY_TEXT );
}

enum QuestionAnswer { ANSWER_NONE, ANSWER_GO, ANSWER_STAY };

static void closeOver( void );

static void answerQuestion( Int answer )
{
	s_questionShown = FALSE;
	closeOver();		// first, or a box the press puts up stands under it
	const HomePress press = answer == ANSWER_GO ? s_question.pressGo : answer == ANSWER_STAY ? s_question.pressStay : NULL;
	if (press)
		press( s_question.index );
}

void onlinePlayAsk( const OnlinePlayQuestion &question )
{
	s_question = question;
	s_questionShown = TRUE;
	openOver();
}

static void drawQuestion( GameWindow *window, const IRegion2D &pane )
{
	enum { WIDE = 600, TALL = 320, PAD = 32, TEXT_PAD = 40, HEAD = 82, TEXT_LINE = 26, TEXT_LINES = 3, ASIDE_LINE = 20, ASIDE_LINES = 2, KEY_TEXT = 16,
		KEY_TALL = 48, TOUCH_KEY_TALL = 70, KEY_FOOT = 18, KEY_GAP = 12 };
	const Bool touch = TouchUI_enabled();
	const Int keyTall = touch ? TOUCH_KEY_TALL : KEY_TALL, tall = TALL + keyTall - KEY_TALL;
	const IRegion2D box = centred( pane, WIDE, tall ), ground = touch ? pane : box;
	homeCell( window, box, NULL );
	homeFill( ground, GameMakeColor( 8, 12, 18, 236 ) );
	if (!touch)
		UIStyle::litEdge( ground, UIStyle::EDGE );
	const IRegion2D text = homeIn( box, TEXT_PAD, 0, WIDE - TEXT_PAD, 0 );
	const Int room = text.hi.x - text.lo.x;
	homeWords( UIStyle::capitals( s_question.title ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), ( box.lo.x + box.hi.x ) / 2, homeIn( box, 0, 41, 0, 0 ).lo.y,
		UIStyle::INK, HOME_CENTRE, room );
	UIStyle::litLine( ground.lo.x, homeIn( box, 0, HEAD, 0, 0 ).lo.y, ground.hi.x - ground.lo.x, 1, UIStyle::FRAME );
	const struct { const UnicodeString &words; GameFont *font; Real top; Int pitch, most; Color color; } parts[] = {
		{ s_question.text, homeFont( UIStyle::MENU_TEXT_BODY ), 104, TEXT_LINE, TEXT_LINES, UIStyle::INK },
		{ s_question.aside, homeFont( UIStyle::MENU_TEXT_HINT ), 186, ASIDE_LINE, ASIDE_LINES, UIStyle::MUTED } };
	for (size_t part = 0; part < ARRAY_SIZE( parts ); ++part)
	{
		if (parts[ part ].words.isEmpty())
			continue;
		const std::vector<UnicodeString> &lines = homeLines( parts[ part ].words, parts[ part ].font, room, parts[ part ].most );
		for (size_t i = 0; i < lines.size(); ++i)
			homeWords( lines[ i ], parts[ part ].font, text.lo.x, homeIn( box, 0, parts[ part ].top + parts[ part ].pitch * i, 0, 0 ).lo.y, parts[ part ].color );
	}
	const Real foot = (Real)( tall - KEY_FOOT ), half = ( WIDE - 2 * PAD - KEY_GAP ) / 2.0f;
	UIStyle::litLine( ground.lo.x, homeIn( box, 0, foot - keyTall - KEY_FOOT, 0, 0 ).lo.y, ground.hi.x - ground.lo.x, 1, UIStyle::FRAME );
	drawRedKey( window, homeIn( box, PAD, foot - keyTall, PAD + half, foot ), UIStyle::capitals( s_question.go ), UnicodeString::TheEmptyString,
		answerQuestion, ANSWER_GO );
	const IRegion2D stay = homeIn( box, WIDE - PAD - half, foot - keyTall, WIDE - PAD, foot );
	UIStyle::menuKey( stay, NULL, homeHovered( window, stay ) ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL, TRUE );
	homeWords( UIStyle::capitals( s_question.stay ), homeFont( KEY_TEXT, TRUE ), ( stay.lo.x + stay.hi.x ) / 2, middleOf( stay ), UIStyle::INK, HOME_CENTRE,
		stay.hi.x - stay.lo.x - 2 * homePx( 10.0f ) );
	homeCell( window, stay, answerQuestion, ANSWER_STAY );
}

static void drawOver( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D pane = homePaneBegin( window );
	TheDisplay->drawBackdropBlur( pane.lo.x, pane.lo.y, pane.hi.x, pane.hi.y );
	homeFill( pane, GameMakeColor( 0, 0, 0, OVER_DARK ) );
	homeCell( window, pane, s_questionShown ? answerQuestion : NULL, ANSWER_NONE );
	if (s_readyShown)
		drawReady( window, pane );
	else if (s_revealShown)
		drawFound( pane );
	else
		drawQuestion( window, pane );
}

//-------------------------------------------------------------------------------------------------
// The windows.
//-------------------------------------------------------------------------------------------------
static WindowMsgHandledType playSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GWM_DESTROY:
			// the page's shutdown may take its windows before the module lets go of them
			if (window == s_foot)
				s_foot = NULL;
			else if (window == s_bar)
				s_bar = NULL;
			else if (window == s_over)
				s_over = NULL;
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			// only the window over everything takes the keyboard: the page keeps it under the others
			if (mData1 == TRUE)
				*(Bool *)mData2 = window == s_over;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

static void place( GameWindow *window, const IRegion2D &at )
{
	Int x = 0, y = 0;
	if (GameWindow *above = window->winGetParent())
		above->winGetScreenPosition( &x, &y );
	window->winSetPosition( at.lo.x - x, at.lo.y - y );
	window->winSetSize( at.hi.x - at.lo.x, at.hi.y - at.lo.y );
}

static GameWinInputFunc s_overPaneInput = NULL;

/// no key reaches the page under it.  Escape puts a question away, as it is let go: the page would take that for its
/// own.  Enter accepts a match, pressed anew: one held down from a chat line does not
static WindowMsgHandledType overInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR)
		return s_overPaneInput( window, msg, mData1, mData2 );
	if (s_questionShown && mData1 == KEY_ESC && BitTest( mData2, KEY_STATE_UP ))
		answerQuestion( ANSWER_NONE );
	if (s_readyShown && mData1 == KEY_ENTER && BitTest( mData2, KEY_STATE_DOWN ) && !BitTest( mData2, KEY_STATE_AUTOREPEAT ))
		pressAccept( 0 );
	return MSG_HANDLED;
}

static void openOver( void )
{
	if (s_over)
		return;
	s_over = homeMakePane( NULL, "OnlinePlay.wnd:Over", playSystem, drawOver );
	s_overPaneInput = s_over->winGetInputFunc();
	s_over->winSetInputFunc( overInput );
	IRegion2D screen;
	screen.lo.x = screen.lo.y = 0;
	screen.hi.x = TheDisplay->getWidth();
	screen.hi.y = TheDisplay->getHeight();
	place( s_over, screen );
	TheWindowManager->winSetModal( s_over );
	TheWindowManager->winSetFocus( s_over );
}

static void closeOver( void )
{
	if (s_over == NULL)
		return;
	TheWindowManager->winDestroy( s_over );
	s_over = NULL;
	if (s_page.parent)
		TheWindowManager->winSetFocus( s_page.parent );
}

static void placePanes( void )
{
	if (s_foot == NULL || s_bar == NULL)
		return;
	homeStandOn( footOnMenuBoard() );
	IRegion2D foot = playBox();
	if (const Int tall = lineTall())
		foot.lo.y -= homePx( (Real)( tall + FOOT_GAP ) );
	if (leaveStandsBeside())
	{
		const IRegion2D leave = leaveBox();
		foot.lo.x = min( foot.lo.x, leave.lo.x );
		foot.lo.y = min( foot.lo.y, leave.lo.y );
	}
	homeStandOn( FALSE );
	place( s_foot, foot );
	IRegion2D bar;
	bar.lo.x = 0;
	bar.lo.y = TouchUI_enabled() ? 0 : homeRect( 0, BAR_TOP, 0, 0 ).lo.y;
	bar.hi.x = TheDisplay->getWidth();
	bar.hi.y = TheDisplay->getHeight();
	place( s_bar, bar );
	if (barOpen())
	{
		s_bar->winBringToTop();
		s_foot->winBringToTop();
	}
}

static Int s_openAsked = -1;						///< onlinePlayOpen's game, for the next pass
static Bool s_openStarts = FALSE;

void onlinePlayAttach( const OnlinePlayPage &page )
{
	if (!OnlineIsEnabled() || page.parent == NULL)
		return;
	onlinePlayDetach();
	s_page = page;
	s_pageKeyed = s_launching = FALSE;
	// the Quick Match that brought the player back here is over, so no card takes it for his room
	if (TheGameSpyGame && TheGameSpyGame->isGameInProgress() && TheGameSpyGame->isQMGame())
	{
		TheGameSpyGame->setGameInProgress( FALSE );
		TheGameSpyGame->reset();
	}
	loadPicks();
	s_foot = homeMakePane( page.parent, "OnlinePlay.wnd:Foot", playSystem, drawFoot );
	s_bar = homeMakePane( page.parent, "OnlinePlay.wnd:Bar", playSystem, drawBar );
	s_bar->winHide( TRUE );
	placePanes();
	onlineChatAttach( page );
}

void onlinePlayDetach( void )
{
	if (s_page.parent == NULL)
		return;
	if (TheGameEngine && !TheGameEngine->getQuitting())
		closeSpeedAsk();		// nothing ticks its clock off a page; the server declines at its own timeout
	// the chat room is kept from tab to tab, and not into a match
	if (onlinePlayWaiting() && TheGameSpyInfo && TheGameSpyInfo->getCurrentGroupRoom() != 0)
		TheGameSpyInfo->leaveGroupRoom();
	onlineChatDetach();
	s_page.parent = NULL;
	s_held = s_questionShown = FALSE;
	closeOver();
	GameWindow *const made[] = { s_foot, s_bar };
	for (size_t i = 0; i < ARRAY_SIZE( made ); ++i)
		if (made[ i ])
			TheWindowManager->winDestroy( made[ i ] );
	s_foot = s_bar = NULL;
	homeShutdown();
}

void onlinePlayTick( void )
{
	if (s_page.parent == NULL || s_launching)
		return;
	homeTick();
	if (!signedIn())
		return;
	if (s_noteUntil && (Int)( Clock_Milliseconds() - s_noteUntil ) >= 0)
		note( UnicodeString::TheEmptyString );
	followParty();
	onlineChatTick();
	if (TheShell->isAnimFinished())
	{
		updateHeld();
		updateComputer();
		updateReady();
		updateReveal();
	}
	if (s_readyShown || s_revealShown)
		s_questionShown = FALSE;
	else if (!s_questionShown)
		closeOver();
	if (s_openAsked >= 0 && !pageBusy() && TheShell->isAnimFinished())
	{
		if (s_openAsked == ONLINE_PLAY_RANKED || s_openAsked == ONLINE_PLAY_COMPUTER)
			s_mode = (OnlinePlayMode)s_openAsked;
		s_openAsked = -1;
		if (!searching() && !s_held)
		{
			openBar();
			if (s_openStarts && heldWords( s_mode ).isEmpty())
				pressPlay( 0 );
		}
	}
	placePanes();
}

Bool onlinePlayEscape( void )
{
	if (!barOpen() && !onlineChatOpen())
		return FALSE;
	closeBar();
	onlineChatClose();
	return TRUE;
}

void onlinePlayOpen( OnlinePlayMode mode, Bool start )
{
	s_openAsked = mode;
	s_openStarts = start;
}

Bool onlinePlayMissionsAsked( void )
{
	const Bool asked = s_missionsAsked;
	s_missionsAsked = FALSE;
	return asked;
}

void onlinePlaySetKey( const OnlinePlayKey *key )
{
	s_pageKeyed = key != NULL;
	if (key)
	{
		s_pageKey = *key;
		closeBar();
	}
}

void onlinePlayCutOff( void )
{
	endSearch();
	closeSpeedAsk();
	s_computerAsked = s_held = s_rejoinAsked = s_questionShown = FALSE;
	s_teamQueuedAt = 0;
	note( UnicodeString::TheEmptyString );
	closeBar();
	onlineChatCutOff();
	placePanes();		// the page may tick no more
}
