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

// FILE: GameInfo.cpp //////////////////////////////////////////////////////
// game setup state info
// Author: Matthew D. Campbell, December 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include "Lib/WideCharFns.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/CRCDebug.h"
#include "Common/EarlyCommandLine.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/RandomMapGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/TankSkin.h"
#include "GameLogic/AI.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/KothDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/Xfer.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameSpy/StagingRoomGameInfo.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/LANAPI.h"						// for testing packet size
#include "GameNetwork/LANAPICallbacks.h"	// for testing packet size
#include "strtok_r.h"
#include "Platform/StrdupAsWindows.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


GameInfo *TheGameInfo = NULL;

// Random pools ------------------------------------

static const RandomPool NUMBERED_POOL( ( 1u << RANDOM_POOL_NUMBER_BITS ) - 1 );
static const char POOL_SLOT_FIELD_PREFIX = 'P';
static const char HEX_DIGITS[] = "0123456789ABCDEF";
static const Int HEX_DIGIT_BITS = 4;

static AsciiString poolText( const RandomPool &pool )
{
	AsciiString text;
	text.concat( POOL_SLOT_FIELD_PREFIX );
	const RandomPool lowDigit( ( 1u << HEX_DIGIT_BITS ) - 1 );
	for( Int shift = RANDOM_POOL_BITS - HEX_DIGIT_BITS; shift >= 0; shift -= HEX_DIGIT_BITS )
	{
		const UnsignedInt digit = (UnsignedInt)( pool >> shift & lowDigit ).to_ulong();
		if( digit != 0 || text.getLength() > 1 )
			text.concat( HEX_DIGITS[ digit ] );
	}
	return text;
}

/// FALSE for text that is no pool's
static Bool poolFromText( const AsciiString &text, RandomPool *pool )
{
	if( text.getCharAt( 0 ) != POOL_SLOT_FIELD_PREFIX || text.getLength() - 1 > RANDOM_POOL_BITS / HEX_DIGIT_BITS )
		return FALSE;
	pool->reset();
	for( const char *at = text.str() + 1; *at; ++at )
	{
		const char *digit = strchr( HEX_DIGITS, *at );
		if( digit == NULL )
			return FALSE;
		*pool = *pool << HEX_DIGIT_BITS | RandomPool( digit - HEX_DIGITS );
	}
	return pool->any();
}

static Int poolPick( const RandomPool &pool )
{
	if( ( pool & ~NUMBERED_POOL ).none() )
		return PLAYERTEMPLATE_RANDOM_POOL - (Int)pool.to_ulong();
	return PLAYERTEMPLATE_KEYED_POOL - (Int)NAMEKEY( poolText( pool ) );
}

/// FALSE for a pick that is no pool's, another process's key among them
static Bool poolOfPick( Int pick, RandomPool *pool )
{
	if( pick >= PLAYERTEMPLATE_RANDOM_POOL )
		return FALSE;
	if( pick > PLAYERTEMPLATE_KEYED_POOL )
	{
		*pool = RandomPool( PLAYERTEMPLATE_RANDOM_POOL - pick );
		return TRUE;
	}
	// any name of the game's may stand behind a stray key, so the pool has to lead back to it
	return poolFromText( KEYNAME( (NameKeyType)( PLAYERTEMPLATE_KEYED_POOL - pick ) ), pool ) && poolPick( *pool ) == pick;
}

Bool IsValidPlayerTemplatePick( Int pick )
{
	if( pick < PLAYERTEMPLATE_RANDOM_POOL )
	{
		RandomPool pool;
		return poolOfPick( pick, &pool );
	}
	if( pick < PLAYERTEMPLATE_MIN || pick >= ThePlayerTemplateStore->getPlayerTemplateCount() )
		return FALSE;
	// a seat's army has a command center to start from: the civilians (number 0) and the observer's own
	// template have none, and a Civilian computer seat crashed the match start in 4.0.0
	return pick < 0 || !ThePlayerTemplateStore->getNthPlayerTemplate( pick )->getStartingBuilding().isEmpty();
}

Bool IsLockedArmy( const PlayerTemplate *army, Bool offlineSkirmish )
{
	const GeneralPersona *general = TheChallengeGenerals->getGeneralByTemplateName( army->getName() );
	if( general == NULL || general->isStartingEnabled() )
		return FALSE;
	return !offlineSkirmish || army->getSide().compareNoCase( "Boss" ) != 0;
}

Int EncodeRandomPool( const RandomPool &pool )
{
	if( pool.none() || pool == GetDefaultRandomPool() )
		return PLAYERTEMPLATE_RANDOM;
	return poolPick( pool );
}

RandomPool DecodeRandomPool( Int pick )
{
	RandomPool pool;
	return poolOfPick( pick, &pool ) ? pool : GetDefaultRandomPool();
}

void GetRandomPoolCandidates( std::vector<Int> &candidates )
{
	candidates.clear();
	for( Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i )
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if( pt->getStartingBuilding().isEmpty() )
			continue;
		// the generals the shell keeps locked; PopulatePlayerTemplateComboBox leaves them out too
		if( IsLockedArmy( pt, FALSE ) )
			continue;
		candidates.push_back( i );
	}
}

Int RandomPoolBit( Int playerTemplate )
{
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	const size_t bit = std::find( candidates.begin(), candidates.end(), playerTemplate ) - candidates.begin();
	return bit < candidates.size() && bit < RANDOM_POOL_BITS ? (Int)bit : -1;
}

RandomPool GetDefaultRandomPool( void )
{
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	RandomPool pool;
	for( size_t n = 0; n < candidates.size() && n < RANDOM_POOL_BITS; ++n )
		pool.set( n );
	return pool;
}

Int RetailRandomPick( void )
{
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	RandomPool pool;
	for( size_t n = 0; n < candidates.size() && n < RANDOM_POOL_BITS; ++n )
		pool[ n ] = ThePlayerTemplateStore->getNthPlayerTemplate( candidates[ n ] )->getModIndex() < 0;
	return EncodeRandomPool( pool );
}

void GetRandomDraw( Int pick, Bool oldFactionsOnly, std::vector<Int> &draw )
{
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	const RandomPool pool = pick < PLAYERTEMPLATE_RANDOM_POOL ? DecodeRandomPool( pick ) : RandomPool();
	draw.clear();
	for( Int pass = pool.any() ? 0 : 1; pass < 2 && draw.empty(); ++pass )
	{
		for( size_t n = 0; n < candidates.size(); ++n )
		{
			const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( candidates[ n ] );
			if( oldFactionsOnly && !pt->isOldFaction() )
				continue;
			// pass 0 is the player's pool, pass 1 plain Random: every candidate
			const Bool inPool = pass == 1 || ( n < RANDOM_POOL_BITS && pool[ n ] );
			if( inPool )
				draw.push_back( candidates[ n ] );
		}
	}
}

static const char *const POOL_PREFERENCE_PREFIX = "Random:";

AsciiString PlayerTemplatePreference( Int pick )
{
	AsciiString text;
	if( pick >= PLAYERTEMPLATE_RANDOM_POOL )
	{
		text.format( "%d", pick );
		return text;
	}
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	const RandomPool pool = DecodeRandomPool( pick );
	text = POOL_PREFERENCE_PREFIX;
	for( size_t n = 0; n < candidates.size() && n < RANDOM_POOL_BITS; ++n )
	{
		if( !pool[ n ] )
			continue;
		if( text.getLength() > (Int)strlen( POOL_PREFERENCE_PREFIX ) )
			text.concat( ',' );
		text.concat( ThePlayerTemplateStore->getNthPlayerTemplate( candidates[ n ] )->getName() );
	}
	return text;
}

Int PlayerTemplateFromPreference( const AsciiString &text )
{
	if( !text.startsWith( POOL_PREFERENCE_PREFIX ) )
	{
		// a pool written by number came from a build before the names, and its bits may be other armies now
		const Int pick = atoi( text.str() );
		return pick < PLAYERTEMPLATE_RANDOM_POOL ? (Int)PLAYERTEMPLATE_RANDOM : pick;
	}
	std::vector<Int> candidates;
	GetRandomPoolCandidates( candidates );
	AsciiString names( text.str() + strlen( POOL_PREFERENCE_PREFIX ) );
	AsciiString name;
	RandomPool pool;
	while( names.nextToken( &name, "," ) )
	{
		for( size_t n = 0; n < candidates.size() && n < RANDOM_POOL_BITS; ++n )
		{
			if( ThePlayerTemplateStore->getNthPlayerTemplate( candidates[ n ] )->getName() == name )
				pool.set( n );
		}
	}
	return EncodeRandomPool( pool );
}

AsciiString PlayerTemplateSlotField( Int pick )
{
	if( pick < PLAYERTEMPLATE_RANDOM_POOL )
		return poolText( DecodeRandomPool( pick ) );
	AsciiString field;
	field.format( "%d", pick );
	return field;
}

Int PlayerTemplateFromSlotField( const AsciiString &field )
{
	if( field.getCharAt( 0 ) != POOL_SLOT_FIELD_PREFIX )
		return atoi( field.str() );
	RandomPool pool;
	// text that is no pool's reads as a pick IsValidPlayerTemplatePick refuses
	return poolFromText( field, &pool ) ? poolPick( pool ) : PLAYERTEMPLATE_MIN - 1;
}

/// a slot's army in a save, where a keyed pool's number would mean nothing to the process that loads it
static void xferPlayerTemplate( Xfer *xfer, XferVersion version, Int *pick )
{
	const XferVersion FIRST_WITH_TEXT = 27;
	if( version < FIRST_WITH_TEXT )
	{
		xfer->xferInt( pick );
		return;
	}
	AsciiString field = PlayerTemplateSlotField( *pick );
	xfer->xferAsciiString( &field );
	*pick = PlayerTemplateFromSlotField( field );
}

// GameSlot ----------------------------------------

GameSlot::GameSlot()
{
	reset();
}

void GameSlot::reset()
{
	m_state = SLOT_CLOSED; // decent default
	m_isAccepted = false;
	m_hasMap = true;
	m_color = -1;
	m_startPos = -1;
	m_playerTemplate = -1;
	m_teamNumber = -1;
	m_aiPersonality = AIPERSONA_NORMAL;
	m_handicap = HANDICAP_FULL;
	m_aiRating = AI_RATING_NONE;
	m_skins = 0;
	m_unit = 0;
	m_NATBehavior = FirewallHelperClass::FIREWALL_TYPE_SIMPLE;
	m_lastFrameInGame = 0;
	m_disconnected = FALSE;
	m_IP = 0;
	m_port = 0;
	m_isMuted = FALSE;
	m_hasSavedOriginalSetup = FALSE;
	m_origPlayerTemplate = -1;
	m_origStartPos = -1;
	m_origColor = -1;
}

void GameSlot::saveOriginalSetup( void )
{
	DEBUG_LOG(("GameSlot::saveOriginalSetup() - orig was color=%d, pos=%d, house=%d\n",
		m_origColor, m_origStartPos, m_origPlayerTemplate));
	m_origPlayerTemplate = m_playerTemplate;
	m_origStartPos = m_startPos;
	m_origColor = m_color;
	DEBUG_LOG(("GameSlot::saveOriginalSetup() - color=%d, pos=%d, house=%d\n",
		m_color, m_startPos, m_playerTemplate));

	m_hasSavedOriginalSetup = TRUE;
}

static Int getSlotIndex(const GameSlot *slot)
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (TheGameInfo->getConstSlot(i) == slot)
			return i;
	}
	return -1;
}

static Bool isSlotLocalAlly(const GameSlot *slot)
{
	Int slotIndex = getSlotIndex(slot);
	Int localIndex = TheGameInfo->getLocalSlotNum();
	const GameSlot *localSlot = TheGameInfo->getConstSlot(localIndex);

	// if either doesn't exist, not an ally
	if (slotIndex < 0 || localIndex < 0)
		return FALSE;

	// if slot is us, ally
	if (slotIndex == localIndex)
		return TRUE;

	// if slot is same team as us, ally
	if (slot->getTeamNumber() == localSlot->getTeamNumber() && slot->getTeamNumber() >= 0)
		return TRUE;

	// if we're an observer, we see all
	if (localSlot->getOriginalPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
		return TRUE;

	// nope
	return FALSE;
}

Bool GameSlot::isArmyHidden( void ) const
{
	return TheMultiplayerSettings && TheMultiplayerSettings->showRandomPlayerTemplate() &&
		IsRandomPlayerTemplate(m_origPlayerTemplate) && !isSlotLocalAlly(this);
}

UnicodeString GameSlot::getApparentPlayerTemplateDisplayName( void ) const
{
	if (isArmyHidden())
	{
		return TheGameText->fetch("GUI:Random");
	}
	else if (m_origPlayerTemplate == PLAYERTEMPLATE_OBSERVER)
	{
		return TheGameText->fetch("GUI:Observer");
	}
	DEBUG_LOG(("Fetching player template display name for player template %d (orig is %d)\n",
		m_playerTemplate, m_origPlayerTemplate));
	if (m_playerTemplate < 0)
	{
		return TheGameText->fetch("GUI:Random");
	}
	return ThePlayerTemplateStore->getNthPlayerTemplate(m_playerTemplate)->getDisplayName();
}

Int GameSlot::getApparentPlayerTemplate( void ) const
{
	if (TheMultiplayerSettings && TheMultiplayerSettings->showRandomPlayerTemplate() &&
		!isSlotLocalAlly(this))
	{
		return m_origPlayerTemplate;
	}
	return m_playerTemplate;
}

Int GameSlot::getApparentColor( void ) const
{
	if (TheMultiplayerSettings && m_origPlayerTemplate == PLAYERTEMPLATE_OBSERVER)
		return TheMultiplayerSettings->getColor(PLAYERTEMPLATE_OBSERVER)->getColor();

	if (TheMultiplayerSettings && TheMultiplayerSettings->showRandomColor() &&
		!isSlotLocalAlly(this))
	{
		return m_origColor;
	}
	return m_color;
}

Int GameSlot::getApparentStartPos( void ) const
{
	if (TheMultiplayerSettings && TheMultiplayerSettings->showRandomStartPos() &&
		!isSlotLocalAlly(this))
	{
		return m_origStartPos;
	}
	return m_startPos;
}


void GameSlot::unAccept( void )
{
	if (isHuman())
	{
		m_isAccepted = false;
	}
}

void GameSlot::setMapAvailability( Bool hasMap )
{
	if (isHuman())
	{
		m_hasMap = hasMap;
	}
}

/** Which slot states are an opponent seat.
	*
	* This used to be written out as a list in three places and no two of them agreed, which cost a
	* seat its name (it came back "Closed") and its start position (wiped on every menu refresh,
	* because the guard below did not recognise it as still being the same kind of seat).  One
	* function, three callers.
	*
	* SLOT_TAKEOVER counts here on purpose: to the lobby it is an ordinary opponent seat that the
	* host owns and that no network peer is expected to check in from.  It differs in one place only
	* - the player it creates is human (GameLogic::startNewGame), so no AI is ever attached. */
Bool IsAISlotState( SlotState state )
{
	switch( state )
	{
		case SLOT_EASY_AI:
		case SLOT_MED_AI:
		case SLOT_BRUTAL_AI:
		case SLOT_TAKEOVER:
			return TRUE;
		default:
			return FALSE;
	}
}

/** GameSpy's profile IDs were nine digits and never met a SlotState.  Our site's account IDs count from
	* 1, so the player with ID 2 hosted a room that every joiner's lobby read as an Easy AI in seat 0: no
	* host name, the join's host check failed, and the joiner left the moment the host seated him. */
SlotState ListedSeatState( const char *name, Int profileID )
{
	const Bool hasName = name != NULL && name[0] != 0;
	const Bool aiCode = hasName && name[0] == 'C' && name[1] != 0 && strchr( "EMH", name[1] ) != NULL && name[2] == 0;
	if( hasName && !aiCode )
		return SLOT_PLAYER;
	if( IsAISlotState( (SlotState)profileID ) )
		return (SlotState)profileID;
	return hasName ? SLOT_PLAYER : SLOT_OPEN;
}

/** The one letter an AI seat is written as in the options string the host sends round.
	*
	* 'E', 'M' and 'H' are EA's own and keep their meaning - 'H' is Brutal, from when the menu called
	* that rung Hard.  The takeover seat took a free letter.  This is the whole table: a seat the
	* host cannot write a letter for used to go out as 'H', which handed everybody at the table a
	* Brutal opponent regardless of what the host had picked. */
static const struct { SlotState state; char code; } theAISlotCodes[] =
{
	{ SLOT_EASY_AI,      'E' },
	{ SLOT_MED_AI,       'M' },
	{ SLOT_BRUTAL_AI,    'H' },
	{ SLOT_TAKEOVER,     'P' },
};

char SlotStateToOptionsChar( SlotState state )
{
	for (Int i = 0; i < (Int)(sizeof(theAISlotCodes)/sizeof(theAISlotCodes[0])); ++i)
	{
		if (theAISlotCodes[i].state == state)
			return theAISlotCodes[i].code;
	}
	DEBUG_ASSERTCRASH(FALSE, ("No options string code for slot state %d", state));
	return 'H';
}

Bool OptionsCharToSlotState( char c, SlotState *state )
{
	for (Int i = 0; i < (Int)(sizeof(theAISlotCodes)/sizeof(theAISlotCodes[0])); ++i)
	{
		if (theAISlotCodes[i].code == c)
		{
			if (state)
				*state = theAISlotCodes[i].state;
			return TRUE;
		}
	}
	return FALSE;
}

/** What a seat is called wherever one is listed: the lobby's drop-down, the seat itself, the game
	* info panel, the online browser's tooltip.  Four switch statements used to answer this and no
	* two of them agreed, so the same rung read "Easy Army" in one list and "Easy AI" in the next,
	* and "GUI:HardAI" sat on the Brutal rung in one file and somewhere else in another.
	*
	* So the rungs are named here, in one style, from the fork's own GUI:Slot* labels rather than
	* EA's "Easy Army" ones.  The name is only ever what this machine shows: a slot goes over the
	* wire and into a replay as its state letter and rating, never its name, so two players reading
	* the lobby in two languages still see the same seat.  The English stands in where there is no
	* TheGameText (the tests) or the label is missing.  Open, Closed and the takeover seat are not
	* rungs and keep EA's localised strings. */
static UnicodeString aiRungName( const Char *label, const char16_t *english )
{
	Bool exists = FALSE;
	if (TheGameText)
	{
		UnicodeString name = TheGameText->fetch( label, &exists );
		if (exists)
			return name;
	}
	return UnicodeString( english );
}

UnicodeString SlotStateName( SlotState state )
{
	switch( state )
	{
		case SLOT_OPEN:					return TheGameText->fetch("GUI:Open");
		case SLOT_TAKEOVER:			return TheGameText->fetch("GUI:HumanSlot");
		case SLOT_EASY_AI:			return aiRungName( "GUI:SlotEasyAI", u"Easy AI" );
		case SLOT_MED_AI:				return aiRungName( "GUI:SlotMediumAI", u"Medium AI" );
		case SLOT_BRUTAL_AI:		return aiRungName( "GUI:SlotHardAI", u"Hard AI" );
		case SLOT_CLOSED:
		default:								return TheGameText->fetch("GUI:Closed");
	}
}

// Elo in hundredths: Brutal 2200, Vicious 2600, Savage 3400, Insane 4200
const Int AILevelAboveHardRating[ AI_LEVELS_ABOVE_HARD ] =
{
	(Int)( AI_RATING_BRUTAL * 100 ), (Int)( AI_RATING_VICIOUS * 100 ), (Int)( AI_RATING_SAVAGE * 100 ), (Int)( AI_RATING_INSANE * 100 )
};

UnicodeString SlotStateName( SlotState state, Int aiRating )
{
	static const Char *const labels[ AI_LEVELS_ABOVE_HARD ] =
	{
		"GUI:SlotBrutalAI", "GUI:SlotViciousAI", "GUI:SlotSavageAI", "GUI:SlotInsaneAI"
	};
	static const char16_t *const names[ AI_LEVELS_ABOVE_HARD ] =
	{
		u"Brutal AI", u"Vicious AI", u"Savage AI", u"Insane AI"
	};
	if (state == SLOT_BRUTAL_AI)
	{
		for (Int i = 0; i < AI_LEVELS_ABOVE_HARD; ++i)
		{
			if (aiRating == AILevelAboveHardRating[i])
				return aiRungName( labels[i], names[i] );
		}
	}
	return SlotStateName( state );
}

Int SlotPickOf( const GameSlot *slot )
{
	if (slot->getState() == SLOT_BRUTAL_AI)
	{
		for (Int i = 0; i < AI_LEVELS_ABOVE_HARD; ++i)
		{
			if (slot->getAIRating() == AILevelAboveHardRating[i])
				return AILevelAboveHardRating[i];
		}
	}
	return slot->getState();
}

void SlotApplyPick( GameSlot *slot, Int pick )
{
	if (pick > SLOT_TAKEOVER)
	{
		slot->setState( SLOT_BRUTAL_AI );
		slot->setAIRating( pick );
	}
	else
	{
		slot->setState( (SlotState)pick );
		slot->setAIRating( AI_RATING_NONE );
	}
}

void GameSlot::setAIRating( Int rating )
{
	if (m_state == SLOT_BRUTAL_AI && m_name.compare( SlotStateName( m_state, m_aiRating ) ) == 0)
		m_name = SlotStateName( m_state, rating );
	m_aiRating = rating;
}

void GameSlot::setState( SlotState state, UnicodeString name, UnsignedInt IP )
{
	// An opponent seat keeps its colour, faction, team and start spot while it stays an opponent
	// seat - SLOT_TAKEOVER included, or the menu's own refresh (which re-sends the state to the
	// slot) would wipe the faction and team the moment you picked them.
	// a rating belongs to the rung it was set beside; any other state, another rung included, drops it
	if (state != m_state)
		m_aiRating = AI_RATING_NONE;
	if (!(isAI() && IsAISlotState( state )))
	{
		m_color = -1;
		m_startPos = -1;
		m_playerTemplate = -1;
		m_teamNumber = -1;
		m_aiPersonality = AIPERSONA_NORMAL;
		m_handicap = HANDICAP_FULL;
		m_skins = 0;
		m_unit = 0;

		if (state == SLOT_OPEN && TheGameSpyGame && TheGameSpyGame->getConstSlot(0) == this)
		{
			DEBUG_CRASH(("Game Is Hosed!\n"));
		}
	}
	if (state == SLOT_PLAYER)
	{
		reset();
		m_state = state;
		m_name = name;
	}// state == SLOT_PLAYER
	else
	{
		m_state = state;
		m_isAccepted = true;
		m_hasMap = true;
		m_name = SlotStateName( state, m_aiRating );
	}

	m_IP = IP;
}

// Various tests
Bool GameSlot::isHuman( void ) const
{
	return m_state == SLOT_PLAYER;
}

Bool GameSlot::isOccupied( void ) const
{
	return m_state == SLOT_PLAYER || isAI();
}

Bool GameSlot::isAI( void ) const
{
	return IsAISlotState( m_state );
}

Bool GameSlot::isPlayer( AsciiString userName ) const
{
	// a nick of the service: his tag still names him when his name or his clan changed since he sat down
	return m_state == SLOT_PLAYER && OnlineIsSameNick( OnlineNickBytes( m_name ), userName );
}

Bool GameSlot::isPlayer( UnicodeString userName ) const
{
	return (m_state == SLOT_PLAYER && !m_name.compareNoCase(userName));
}

Bool GameSlot::isPlayer( UnsignedInt ip ) const
{
	return (m_state == SLOT_PLAYER && m_IP == ip);
}

Bool GameSlot::isOpen( void ) const
{
	return m_state == SLOT_OPEN;
}

Bool GameSlot::isWatching( void ) const
{
	return m_playerTemplate == PLAYERTEMPLATE_OBSERVER && (isHuman() || isOpen());
}

// GameInfo ----------------------------------------

GameInfo::GameInfo()
{
	for (int i=0; i<MAX_SLOTS; ++i)
	{
		m_slot[i] = NULL;
	}
	reset();
}

GameInfo::~GameInfo()
{
	ForgetLobbyRoomGame(this);
}

void GameInfo::init( void )
{
	reset();
}

void GameInfo::setCoop( Int kind, AsciiString campaign, Int mission, Int difficulty, Int general )
{
	if (kind != COOP_KIND_CAMPAIGN && kind != COOP_KIND_CHALLENGE)
	{
		m_coopKind = COOP_KIND_NONE;
		m_coopCampaign.clear();
		m_coopMission = m_coopDifficulty = m_coopGeneral = 0;
		return;
	}
	m_coopKind = kind;
	// the name rides the options string as CC=<name>;, so it may hold none of the separators
	m_coopCampaign.clear();
	for (const char *c = campaign.str(); *c; ++c)
		if (*c != ';' && *c != '=' && *c != ':' && *c != ',')
			m_coopCampaign.concat( *c );
	m_coopMission = max( 0, mission );
	m_coopDifficulty = min( max( 0, difficulty ), 2 );
	m_coopGeneral = max( 0, general );
}

/// a seat that plays a side: occupied, and not watching
static Bool captainPlays( const GameSlot *slot )
{
	return slot != NULL && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
}

Int GameInfo::captainOwnerSlot( Int slot ) const
{
	if (!m_captain || slot < 0 || slot >= MAX_SLOTS)
		return slot;
	const GameSlot *own = getConstSlot( slot );
	// Each AI controls its own country; only human teammates on the same team share one flag.
	if (!captainPlays( own ) || own->isAI() || own->getTeamNumber() < 0)
		return slot;
	for (Int i = 0; i < slot; ++i)
	{
		const GameSlot *other = getConstSlot( i );
		if (captainPlays( other ) && !other->isAI() && other->getTeamNumber() == own->getTeamNumber())
			return i;
	}
	return slot;
}

const char *GameInfo::captainStartRefusal() const
{
	Int humanTeamSize[ MAX_SLOTS ];
	Int aiTeamSize[ MAX_SLOTS ];
	for (Int t = 0; t < MAX_SLOTS; ++t)
	{
		humanTeamSize[ t ] = 0;
		aiTeamSize[ t ] = 0;
	}
	Int unteamedAI = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot( i );
		if (!captainPlays( slot ))
			continue;
		const Int team = slot->getTeamNumber();
		if (slot->isAI())
		{
			if (team >= 0 && team < MAX_SLOTS)
				++aiTeamSize[ team ];
			else
				++unteamedAI;
			continue;
		}
		if (team < 0 || team >= MAX_SLOTS)
			return "GUI:CaptainNeedsTeams";
		++humanTeamSize[ team ];
	}
	Int sides = unteamedAI;
	Int coopHumanTeams = 0;
	for (Int t = 0; t < MAX_SLOTS; ++t)
	{
		if (humanTeamSize[ t ] == 1)
			return "GUI:CaptainTeamOfOne";
		if (humanTeamSize[ t ] > 1)
			++coopHumanTeams;
		if (humanTeamSize[ t ] > 0 || aiTeamSize[ t ] > 0)
			++sides;
	}
	if (coopHumanTeams < 1)
		return "GUI:CaptainTeamOfOne";
	return sides < 2 ? "GUI:CaptainTwoTeams" : NULL;
}

const char *GameInfo::smallMapStartRefusal() const
{
	// the stock AI wants its Command Center at the start and a supply economy (SMALL-MAP-MODE.md)
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot( i );
		if (slot != NULL && slot->isAI())
			return "GUI:SmallMapNoComputers";
	}
	return NULL;
}

void GameInfo::reset( void )
{
	setCRCInterval(NET_CRC_INTERVAL);
	m_inGame = false;
	m_inProgress = false;
	m_gameID = 0;
	m_mapName = AsciiString("NOMAP");
	m_mapMask = 0;
	m_seed = Clock_Milliseconds_Coarse(); //GameClientRandomValue(0, INT_MAX - 1);
	m_useStats = TRUE;
	m_surrendered = FALSE;
  m_oldFactionsOnly = FALSE;
	// Added By Sadullah Nader
	// Initializations missing and needed
//	m_localIP = 0; // BGC - actually we don't want this to be reset since the m_localIP is 
										// set properly in the constructor of LANGameInfo which uses this as a base class.
	m_mapCRC = 0;
	m_mapSize = 0;
  m_superweaponRestriction = 0;
  m_startingCash = TheGlobalData->m_defaultStartingCash;
  m_peaceTime = 0;
  m_unitLimit = 0;
  m_proRules = TRUE;
  m_incomeSharing = INCOME_SHARING_OFF;
  m_techRespawn = 0;
  m_supplyPileLimit = 0;
  m_startShrouded = FALSE;
  m_dayNight = FALSE;
  m_extremeAI = FALSE;
  m_aiSurrender = TRUE;
  m_fearlessAI = FALSE;
  m_autoTunneling = TRUE;
  m_unitRepeat = TRUE;
  m_lateIncomeCap = FALSE;
  m_cheats = FALSE;
  m_supplyRegrow = TRUE;
  m_directStrikeMixed = FALSE;
  m_aodLevel = AOD_LEVEL_EASY;	// a room sets its own pick (AOD_LEVEL_ROOM) as it opens
  m_kothTarget = KOTH_TARGET_ROOM;
  m_kothMinutes = KOTH_MINUTES_ROOM;
  m_deathmatchTarget = 0;
  m_deathmatchMinutes = DEATHMATCH_MINUTES_ROOM;
  m_gameSpeedPercent = getDefaultGameSpeedPercent();	// the base's from the constructor, the room kind's after
  setCoop( COOP_KIND_NONE, AsciiString::TheEmptyString, 0, 0, 0 );
  m_captain = FALSE;
  m_smallMap = FALSE;

	//

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (m_slot[i])
			m_slot[i]->reset();
	}

	m_preorderMask = 0;
}

Bool GameInfo::isPlayerPreorder(Int index)
{
	if (index >= 0 && index < MAX_SLOTS)
		return ((m_preorderMask & slotBit(index)) != 0);
	return FALSE;
}

void GameInfo::markPlayerAsPreorder(Int index)
{
	if (index >= 0 && index < MAX_SLOTS)
		m_preorderMask |= slotBit(index);
}


void GameInfo::clearSlotList( void )
{
	for (int i=0; i<MAX_SLOTS; ++i)
	{
		if (m_slot[i])
			m_slot[i]->setState(SLOT_CLOSED);
	}
}

Int GameInfo::getNumPlayers( void ) const
{
	Int numPlayers = 0;
	for (int i=0; i<MAX_SLOTS; ++i)
	{
		if (m_slot[i] && m_slot[i]->isOccupied())
			numPlayers++;
	}
	return numPlayers;
}

Int GameInfo::getNumNonObserverPlayers( void ) const
{
	Int numPlayers = 0;
	for (int i=0; i<MAX_SLOTS; ++i)
	{
		if (m_slot[i] && m_slot[i]->isOccupied() && m_slot[i]->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
			numPlayers++;
	}
	return numPlayers;
}

Int GameInfo::getMaxPlayers( void ) const
{
	if (!TheMapCache)
		return -1;

	AsciiString lowerMap = m_mapName;
	lowerMap.toLower();
	MapCache::iterator it = TheMapCache->find(lowerMap);
	if (it == TheMapCache->end())
		return -1;
	MapMetaData data = it->second;
	// a generated map is made again for however many sit down, so the room is never full of it
	return isGeneratedMapPath(m_mapName) ? MAX_SLOTS : data.m_numPlayers;
}

void GameInfo::enterGame( void )
{
	DEBUG_ASSERTCRASH(!m_inGame && !m_inProgress, ("Entering game at a bad time!"));
	reset();
	m_inGame = true;
	m_inProgress = false;
}

void GameInfo::leaveGame( void )
{
	DEBUG_ASSERTCRASH(m_inGame && !m_inProgress, ("Leaving game at a bad time!"));
	reset();
}

void GameInfo::startGame( Int gameID )
{
	DEBUG_ASSERTCRASH(m_inGame && !m_inProgress, ("Starting game at a bad time!"));
	m_gameID = gameID;
	closeOpenSlots();
	m_inProgress = true;
}

void GameInfo::endGame( void )
{
	DEBUG_ASSERTCRASH(m_inGame && m_inProgress, ("Ending game without playing one!"));
	m_inGame = false;
	m_inProgress = false;
}

void GameInfo::setSlot( Int slotNum, GameSlot slotInfo )
{
	DEBUG_ASSERTCRASH( slotNum >= 0 && slotNum < MAX_SLOTS, ("GameInfo::setSlot - Invalid slot number"));
	if (slotNum < 0 || slotNum >= MAX_SLOTS)
		return;

	DEBUG_ASSERTCRASH( m_slot[slotNum], ("NULL slot pointer"));
	if (!m_slot[slotNum])
		return;

//	Bool isHuman = slotInfo.isHuman();
//	Bool wasHuman = m_slot[slotNum]->isHuman();

	if (slotNum == 0)
	{
		slotInfo.setAccept();
		slotInfo.setMapAvailability(true);
	}
	*m_slot[slotNum] = slotInfo;

#ifdef DEBUG_LOGGING
	UnsignedInt ip = slotInfo.getIP();
#endif

	DEBUG_LOG(("GameInfo::setSlot - setting slot %d to be player %s with IP %d.%d.%d.%d\n", slotNum, WideCharAsUtf8( slotInfo.getName().str() ).str(),
							ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff));
}

GameSlot* GameInfo::getSlot( Int slotNum )
{
	DEBUG_ASSERTCRASH( slotNum >= 0 && slotNum < MAX_SLOTS, ("GameInfo::getSlot - Invalid slot number"));
	if (slotNum < 0 || slotNum >= MAX_SLOTS)
		return NULL;

	return m_slot[slotNum];
}

const GameSlot* GameInfo::getConstSlot( Int slotNum ) const
{
	DEBUG_ASSERTCRASH( slotNum >= 0 && slotNum < MAX_SLOTS, ("GameInfo::getSlot - Invalid slot number"));
	if (slotNum < 0 || slotNum >= MAX_SLOTS)
		return NULL;

	return m_slot[slotNum];
}

Int GameInfo::getLocalSlotNum( void ) const
{
	DEBUG_ASSERTCRASH(m_inGame, ("Looking for local game slot while not in game"));
	if (!m_inGame)
		return -1;

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot(i);
		if (slot == NULL) {
			continue;
		}
		if (slot->isPlayer(m_localIP))
			return i;
	}
	return -1;
}

Int GameInfo::getSlotNum( AsciiString userName ) const
{
	DEBUG_ASSERTCRASH(m_inGame, ("Looking for game slot while not in game"));
	if (!m_inGame)
		return -1;

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot(i);
		if (slot->isPlayer( userName ))
			return i;
	}
	return -1;
}

Bool GameInfo::amIHost( void ) const
{
	DEBUG_ASSERTCRASH(m_inGame, ("Looking for game slot while not in game"));
	if (!m_inGame)
		return false;

	return getConstSlot(0)->isPlayer(m_localIP);
}

void GameInfo::setMap( AsciiString mapName )
{
	m_mapName = mapName;
	if (m_inGame && amIHost())
	{
		const MapMetaData *mapData = TheMapCache->findMap( mapName );
		if (mapData)
		{
			DEBUG_LOG(("GameInfo::setMap() - '%s' from '%s'\n", mapName.str(), TheArchiveFileSystem->getArchiveFilenameForFile(mapName).str()));
			m_mapMask = 1;
			AsciiString path = mapName;
			path.removeLastChar();
			path.removeLastChar();
			path.removeLastChar();
			path.concat("tga");
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", path.str()));
			File *fp = TheFileSystem->openFile(path.str());
			if (fp)
			{
				m_mapMask |= 2;
				fp->close();
				fp = NULL;
			}

			AsciiString newMapName;
			if (mapName.getLength() > 0)
			{
				AsciiString token;
				mapName.nextToken(&token, "\\/");
				// add all the tokens except the last one.
				// that way we don't add the filename, just the
				// directory name, we can do this since the filename
				// is just the directory name with the file extention
				// added onto it.
				while (mapName.find('\\') != NULL)
				{
					if (newMapName.getLength() > 0)
					{
						newMapName.concat('/');
					}
					newMapName.concat(token);
					mapName.nextToken(&token, "\\/");
				}
			}
			newMapName.concat("/map.ini");
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", newMapName.str()));
			fp = TheFileSystem->openFile(newMapName.str());
			if (fp)
			{
				m_mapMask |= 4;
				fp->close();
				fp = NULL;
			}

			path = GetStrFileFromMap(m_mapName);
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", path.str()));
			fp = TheFileSystem->openFile(path.str());
			if (fp)
			{
				m_mapMask |= 8;
				fp->close();
				fp = NULL;
			}

			path = GetSoloINIFromMap(m_mapName);
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", path.str()));
			fp = TheFileSystem->openFile(path.str());
			if (fp)
			{
				m_mapMask |= 16;
				fp->close();
				fp = NULL;
			}

			path = GetAssetUsageFromMap(m_mapName);
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", path.str()));
			fp = TheFileSystem->openFile(path.str());
			if (fp)
			{
				m_mapMask |= 32;
				fp->close();
				fp = NULL;
			}

			path = GetReadmeFromMap(m_mapName);
			DEBUG_LOG(("GameInfo::setMap() - Looking for '%s'\n", path.str()));
			fp = TheFileSystem->openFile(path.str());
			if (fp)
			{
				m_mapMask |= 64;
				fp->close();
				fp = NULL;
			}
		}
		else
		{
			m_mapMask = 0;
		}
	}
}

void GameInfo::setMapContentsMask( Int mask )
{
	m_mapMask = mask;
}

void GameInfo::setMapCRC( UnsignedInt mapCRC )
{
	m_mapCRC = mapCRC;
	if (!TheMapCache)
		return;

	// check the map cache
	if (m_inGame && getLocalSlotNum() >= 0)
	{
		//TheMapCache->updateCache();
		AsciiString lowerMap = m_mapName;
		lowerMap.toLower();
		//DEBUG_LOG(("GameInfo::setMapCRC - looking for map file \"%s\" in the map cache\n", lowerMap.str()));
		// a generated map the host picked is in no cache here until findMap builds it from its name
		TheMapCache->findMap(lowerMap);
		std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
		if (it == TheMapCache->end())
		{
			/*
			DEBUG_LOG(("GameInfo::setMapCRC - could not find map file.\n"));
			it = TheMapCache->begin();
			while (it != TheMapCache->end())
			{
				DEBUG_LOG(("\t\"%s\"\n", it->first.str()));
				++it;
			}
			*/
			getSlot(getLocalSlotNum())->setMapAvailability(false);
		}
		else if (m_mapCRC != it->second.m_CRC)
		{
			DEBUG_LOG(("GameInfo::setMapCRC - map CRC's do not match (%X/%X).\n", m_mapCRC, it->second.m_CRC));
			getSlot(getLocalSlotNum())->setMapAvailability(false);
		}
		else
		{
			//DEBUG_LOG(("GameInfo::setMapCRC - map CRC's match.\n"));
			getSlot(getLocalSlotNum())->setMapAvailability(true);
		}
	}
}

void GameInfo::setMapSize( UnsignedInt mapSize )
{
	m_mapSize = mapSize;
	if (!TheMapCache)
		return;

	// check the map cache
	if (m_inGame && getLocalSlotNum() >= 0)
	{
		//TheMapCache->updateCache();
		AsciiString lowerMap = m_mapName;
		lowerMap.toLower();
		TheMapCache->findMap(lowerMap);	// builds a generated map from its name, as setMapCRC does
		std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
		if (it == TheMapCache->end())
		{
			DEBUG_LOG(("GameInfo::setMapSize - could not find map file.\n"));
			getSlot(getLocalSlotNum())->setMapAvailability(false);
		}
		else if (m_mapCRC != it->second.m_CRC)
		{
			DEBUG_LOG(("GameInfo::setMapSize - map CRC's do not match.\n"));
			getSlot(getLocalSlotNum())->setMapAvailability(false);
		}
		else
		{
			//DEBUG_LOG(("GameInfo::setMapSize - map CRC's match.\n"));
			getSlot(getLocalSlotNum())->setMapAvailability(true);
		}
	}
}

void GameInfo::setSeed( Int seed )
{
	m_seed = seed;
}

void GameInfo::setSlotPointer( Int index, GameSlot *slot )
{
	if (index < 0 || index >= MAX_SLOTS)
		return;

	m_slot[index] = slot;
}

void GameInfo::setSuperweaponRestriction( UnsignedShort restriction )
{
  m_superweaponRestriction = restriction;
}

void GameInfo::setStartingCash( const Money & startingCash )
{
  m_startingCash = startingCash;
}

Bool GameInfo::hasAIPlayers( void ) const
{
  for (Int i = 0; i < MAX_SLOTS; ++i)
  {
    const GameSlot *slot = getConstSlot(i);
    if (slot && slot->isAI())
      return TRUE;
  }
  return FALSE;
}

void GameInfo::setPeaceTime( Int minutes )
{
  // the options string carries this across the wire, so a client sending nonsense must not be able
  // to freeze the match: an hour is more than any lobby offers and still finite
  if (minutes < 0)
    minutes = 0;
  if (minutes > 60)
    minutes = 60;
  m_peaceTime = minutes;
}

void GameInfo::setUnitLimit( Int unitLimit )
{
  m_unitLimit = unitLimit > 0 ? unitLimit : 0;
}

void GameInfo::setProRules( Bool proRules )
{
  m_proRules = proRules;
}

// a value from a newer build or a hand-made options string reads as off
void GameInfo::setIncomeSharing( Int incomeSharing )
{
  m_incomeSharing = ( incomeSharing > INCOME_SHARING_OFF && incomeSharing < INCOME_SHARING_COUNT )
                    ? incomeSharing : INCOME_SHARING_OFF;
}

// clamped like peace time: the value arrives over the wire
void GameInfo::setTechRespawn( Int minutes )
{
  if (minutes < 0)
    minutes = 0;
  if (minutes > 60)
    minutes = 60;
  m_techRespawn = minutes;
}

// clamped the same way; a lobby has MAX_SLOTS players, so nothing above that says anything more
void GameInfo::setSupplyPileLimit( Int players )
{
  if (players < 0)
    players = 0;
  if (players > MAX_SLOTS)
    players = MAX_SLOTS;
  m_supplyPileLimit = players;
}

Bool GameInfo::isColorTaken(Int colorIdx, Int slotToIgnore ) const
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot(i);
		if (slot && slot->getColor() == colorIdx && i != slotToIgnore)
			return true;
	}
	return false;
}

Bool GameInfo::isStartPositionTaken(Int positionIdx, Int slotToIgnore ) const
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot(i);
		if (slot && slot->getStartPos() == positionIdx && i != slotToIgnore)
			return true;
	}
	return false;
}

void GameInfo::resetAccepted( void )
{
	GameSlot *slot = getSlot(0);
	if (slot)
		slot->setAccept();
	for(int i = 1; i< MAX_SLOTS; i++)
	{
		slot = getSlot(i);
		if (slot)
			slot->unAccept();
	}
}

void GameInfo::resetStartSpots()
{
	GameSlot *slot = NULL;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		slot = getSlot(i);
		if (slot != NULL)
		{
			slot->setStartPos(-1);
		}
	}
}

// adjust the slots in the game to open or closed
// depending on the players in there now and the number of
// players the map can hold.
void GameInfo::adjustSlotsForMap()
{
	const MapMetaData *md = TheMapCache->findMap(m_mapName);
	if (md != NULL)
	{
		// get the number of players allowed from the map; a generated one follows the room
		Int numPlayers = isGeneratedMapPath(m_mapName) ? MAX_SLOTS : md->m_numPlayers;
		Int numPlayerSlots = 0;

		// first get the number of occupied slots.
		// i is used after the loop; VC6 for-scope let it escape.
		Int i;
		for (i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot *tempSlot = getSlot(i);
			if (tempSlot->isOccupied() && tempSlot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
			{
				++numPlayerSlots;
			}
		}

		// now go through and close the appropriate number of slots.
		// note that no players are kicked in this process, we leave
		// that up to the user.
		for (i = 0; i < MAX_SLOTS; ++i)
		{
			// we have room for more players, if this slot is unoccupied, set it to open.
			GameSlot *slot = getSlot(i);
			if (numPlayers > numPlayerSlots)
			{
				if (!(slot->isOccupied()))
				{
					GameSlot newSlot;
					newSlot.setState(SLOT_OPEN);
					setSlot(i, newSlot);
					++numPlayerSlots;
				}
			}
			else
			{
				if (!(slot->isOccupied()))
				{
					// we don't have any more room, set this slot to closed.
					GameSlot newSlot;
					newSlot.setState(SLOT_CLOSED);
					setSlot(i, newSlot);
				}
			}
		}
	}
}

void GameInfo::closeOpenSlots()
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = getSlot(i);
		if (!(slot->isOccupied()))
		{
			GameSlot newSlot;
			newSlot.setState(SLOT_CLOSED);
			setSlot(i, newSlot);
		}
	}
}

static Bool isSlotLocalAlly(GameInfo *game, const GameSlot *slot)
{
	const GameSlot *localSlot = game->getConstSlot(game->getLocalSlotNum());
	if (!localSlot)
		return TRUE;

	if (slot == localSlot)
		return TRUE;

	if (slot->getTeamNumber() < 0)
		return FALSE;

	return slot->getTeamNumber() == localSlot->getTeamNumber();
}

Bool GameInfo::isSkirmish(void)
{
	Bool sawAI = FALSE;

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (i == getLocalSlotNum())
			continue;

		if (getConstSlot(i)->isHuman())
			return FALSE;

		if (getConstSlot(i)->isAI())
		{
			if (isSlotLocalAlly(getConstSlot(i)))
				return FALSE;
			sawAI = TRUE;
		}
	}
	return sawAI;
}

Bool GameInfo::isMultiPlayer(void)
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (i == getLocalSlotNum())
			continue;

		if (getConstSlot(i)->isHuman())
			return TRUE;
	}

	return FALSE;
}

Bool GameInfo::isSandbox(void)
{
	Int localSlotNum = getLocalSlotNum();
	// -observer with -takeover watches the match from no seat at all: nobody here plays, so there is
	// no team to be against and no result to record.  The score screen asked this on Alt-F4 out of
	// such a match and read slot -1.
	if (localSlotNum < 0)
		return TRUE;
	Int localTeam = getConstSlot(localSlotNum)->getTeamNumber();
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (i == localSlotNum)
			continue;

		const GameSlot *slot = getConstSlot(i);
		if (slot->isOccupied() && (slot->getTeamNumber() < 0 || slot->getTeamNumber() != localTeam))
			return FALSE;
	}
	return TRUE;
}


// Convenience Functions ----------------------------------------

static const char slotListID		= 'S';

// The longest prefix of a UTF-8 name, at most maxBytes long, that does not cut a character in half:
// a continuation byte (10xxxxxx) at the cut belongs to the character before it.
static Int utf8PrefixLength( const AsciiString& name, Int maxBytes )
{
	const Int len = name.getLength();
	if (len <= maxBytes)
		return len;

	Int cut = maxBytes;
	while (cut > 0 && (((unsigned char)name.str()[cut]) & 0xC0) == 0x80)
		--cut;
	return cut;
}

static void truncatePlayerName( AsciiString& name, Int maxBytes )
{
	const Int cut = utf8PrefixLength(name, maxBytes);
	while (name.getLength() > cut)
		name.removeLastChar();
}

// Bytes of the first whole character of the name, 0 when there is none.
static Int getMinPlayerNameLength( const AsciiString& name )
{
	for (Int maxBytes = 1; maxBytes <= name.getLength(); ++maxBytes)
	{
		const Int cut = utf8PrefixLength(name, maxBytes);
		if (cut > 0)
			return cut;
	}
	return 0;
}

// Share maxPlayerNamesLength bytes between the human players' names, every one keeping at least its
// first character, and a name shorter than its share handing what it does not use to the ones after.
static Bool truncatePlayerNames( const GameInfo *game, AsciiString playerNames[MAX_SLOTS], Int maxPlayerNamesLength )
{
	Int minLengths[MAX_SLOTS] = { 0 };
	Int minTotalLength = 0;
	Int playerCount = 0;
	Int i;

	for (i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot && slot->isHuman())
		{
			minLengths[i] = getMinPlayerNameLength(playerNames[i]);
			if (minLengths[i] == 0)
				return FALSE;
			minTotalLength += minLengths[i];
			++playerCount;
		}
	}

	if (playerCount == 0 || maxPlayerNamesLength < minTotalLength)
		return FALSE;

	Int remainingLength = maxPlayerNamesLength;
	for (i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot && slot->isHuman())
		{
			const Int extraLength = (remainingLength - minTotalLength) / playerCount;
			truncatePlayerName(playerNames[i], minLengths[i] + extraLength);
			remainingLength -= playerNames[i].getLength();
			minTotalLength -= minLengths[i];
			--playerCount;
		}
	}

	return TRUE;
}

static AsciiString buildGameInfoAsciiString( const GameInfo *game, const AsciiString& mapField, const AsciiString playerNames[MAX_SLOTS], Bool hasUnits = FALSE );

// What a user map's folder is prefixed with in the portable path, as the map field writes it.
static const char *const USER_MAPS_FIELD_PREFIX = "userdata/maps/";
static const char *const MAP_EXTENSION = ".map";

AsciiString GameInfoMapField( const AsciiString& portableMapPath )
{
	Int mod;
	AsciiString retailPath;
	if (FileSystem::splitModName(portableMapPath, &mod, &retailPath))
	{
		std::string field(portableMapPath.str(), portableMapPath.getLength() - strlen(MAP_EXTENSION));
		std::replace(field.begin(), field.end(), '\\', '/');
		return field.c_str();
	}

	AsciiString mapName = portableMapPath;
	AsciiString newMapName;
	if (mapName.getLength() > 0)
	{
		AsciiString token;
		mapName.nextToken(&token, "\\/");
		// add all the tokens except the last one.
		// that way we don't add the filename, just the
		// directory name, we can do this since the filename
		// is just the directory name with the file extention
		// added onto it.
		while (mapName.find('\\') != NULL)
		{
			if (newMapName.getLength() > 0)
			{
				newMapName.concat('/');
			}
			newMapName.concat(token);
			mapName.nextToken(&token, "\\/");
		}
	}

	return newMapName;
}

AsciiString GameInfoLobbyMapField( const AsciiString& portableMapPath )
{
	const AsciiString field = GameInfoMapField(portableMapPath);
	if (!field.startsWithNoCase(USER_MAPS_FIELD_PREFIX))
		return field;
	const AsciiString folder(field.str() + strlen(USER_MAPS_FIELD_PREFIX));
	AsciiString wire;
	return generatedMapWireName(folder, wire) ? wire : folder;
}

AsciiString GameInfoMapPathFromField( const AsciiString& field )
{
	AsciiString mapName;
	AsciiString tempstr = field;
	if (strpbrk(field.str(), "\\/") == NULL)
	{
		mapName = "userdata\\maps\\";
		generatedMapFromWireName(field, tempstr);
	}
	AsciiString token;
	tempstr.nextToken(&token, "\\/");
	while (tempstr.getLength() > 0)
	{
		mapName.concat(token);
		mapName.concat('\\');
		tempstr.nextToken(&token, "\\/");
	}
	Int mod;
	AsciiString retailName;
	if (!FileSystem::splitModName(token, &mod, &retailName))		// a mod's map comes with its folder before it
	{
		mapName.concat(token);
		mapName.concat('\\');
	}
	mapName.concat(token);
	mapName.concat(MAP_EXTENSION);
	return mapName;
}

AsciiString GameInfoToAsciiString( const GameInfo *game )
{
	if (!game)
		return AsciiString::TheEmptyString;

	return GameInfoOptionsString(game, TheGameState->realMapPathToPortableMapPath(game->getMap()),
		TheLAN == NULL ? 0 : m_lanMaxOptionsLength);
}

AsciiString GameInfoToReplayString( const GameInfo *game )
{
	return GameInfoOptionsString(game, TheGameState->realMapPathToPortableMapPath(game->getMap()), 0);
}

AsciiString GameInfoToLANString( const GameInfo *game )
{
	return GameInfoOptionsString(game, TheGameState->realMapPathToPortableMapPath(game->getMap()), m_lanMaxOptionsLength, TRUE);
}

//
// The LAN packet has room for m_lanMaxOptionsLength bytes of this.  EA shortened each name while it
// appended the slots, sharing what was left between the slots still to come; once the fixed fields
// had used it all the share went negative, the name emptied, and removeLastChar on an empty string
// looped forever - the host of a room with long names hung.  The string is built with whole names
// first and only rebuilt with shortened ones when it does not fit.
//
AsciiString GameInfoOptionsString( const GameInfo *game, const AsciiString& portableMapPath, Int maxLength, Bool hasUnits )
{
	// the lobby's short field only where the string has a length to fit; a replay, a log or an
	// online room names the map in full, which is what the launcher reads back
	const AsciiString mapField = maxLength == 0 ? GameInfoMapField(portableMapPath) : GameInfoLobbyMapField(portableMapPath);
	AsciiString playerNames[MAX_SLOTS];
	Int playerNamesLength = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot && slot->isHuman())
		{
			playerNames[i] = WideCharStringToMultiByte(slot->getName().str()).c_str();
			playerNamesLength += playerNames[i].getLength();
		}
	}

	if (hasUnits)
	{
		const AsciiString withUnits = buildGameInfoAsciiString(game, mapField, playerNames, TRUE);
		if (maxLength == 0 || withUnits.getLength() <= maxLength)
			return withUnits;
	}

	AsciiString optionsString = buildGameInfoAsciiString(game, mapField, playerNames);
	Bool optionsFit = maxLength == 0 || optionsString.getLength() <= maxLength;
	if (!optionsFit)
	{
		const Int fixedLength = optionsString.getLength() - playerNamesLength;
		if (truncatePlayerNames(game, playerNames, maxLength - fixedLength))
		{
			optionsString = buildGameInfoAsciiString(game, mapField, playerNames);
			optionsFit = optionsString.getLength() <= maxLength;
		}
	}

	if (!optionsFit)
	{
		DEBUG_CRASH(("WARNING: options string cannot fit within the expected length!  Length is %d, but max is %d!\n",
			optionsString.getLength(), maxLength));
		return AsciiString::TheEmptyString;
	}

	return optionsString;
}

// "PT=30;" when the value is not 0; the parser reads an absent field as 0, so an option left off
// costs the eight player names nothing.
static void concatOptionUnlessZero( AsciiString& optionsString, const char *key, Int value )
{
	if (value == 0)
		return;
	AsciiString field;
	field.format("%s=%d;", key, value);
	optionsString.concat(field);
}

static AsciiString buildGameInfoAsciiString( const GameInfo *game, const AsciiString& mapField, const AsciiString playerNames[MAX_SLOTS], Bool hasUnits )
{
	AsciiString optionsString;
	optionsString.format("US=%d;M=%2.2x%s;MC=%X;MS=%d;SD=%d;C=%d;SR=%u;SC=%u;O=%c;", game->getUseStats(), game->getMapContentsMask(), mapField.str(),
		game->getMapCRC(), game->getMapSize(), game->getSeed(), game->getCRCInterval(), game->getSuperweaponRestriction(),
		game->getStartingCash().countMoney(), game->oldFactionsOnly() ? 'Y' : 'N' );
	concatOptionUnlessZero(optionsString, "PT", game->getPeaceTime());
	concatOptionUnlessZero(optionsString, "UL", game->getUnitLimit());
	concatOptionUnlessZero(optionsString, "PR", game->getProRules() ? 1 : 0);
	concatOptionUnlessZero(optionsString, "CP", game->getCaptain() ? 1 : 0);	// CAPTAIN-MODE.md; an old build refuses it
	concatOptionUnlessZero(optionsString, "SM", game->getSmallMap() ? 1 : 0);	// SMALL-MAP-MODE.md, the same
	concatOptionUnlessZero(optionsString, "IS", game->getIncomeSharing());
	concatOptionUnlessZero(optionsString, "TR", game->getTechRespawn());
	concatOptionUnlessZero(optionsString, "PL", game->getSupplyPileLimit());
	concatOptionUnlessZero(optionsString, "SH", game->getStartShrouded() ? 1 : 0);
	concatOptionUnlessZero(optionsString, "DN", game->getDayNight() ? 1 : 0);
	// on writes nothing, so a string without EX is the game before the box, whose computers had the bonus
	if (!game->getExtremeAI())
		optionsString.concat("EX=0;");
	// on is the default and writes nothing, so a string without AS keeps AI surrender enabled
	if (!game->getAISurrender())
		optionsString.concat("AS=0;");
	concatOptionUnlessZero(optionsString, "FA", game->getFearlessAI() ? 1 : 0);	// an old build refuses it, as CP
	// the same two ways: on writes nothing, and an old build refuses a room with either off
	if (!game->getAutoTunneling())
		optionsString.concat("AT=0;");
	if (!game->getUnitRepeat())
		optionsString.concat("UR=0;");
	concatOptionUnlessZero(optionsString, "LI", game->getLateIncomeCap() ? 1 : 0);	// an old build refuses it, as FA
	concatOptionUnlessZero(optionsString, "CH", game->getCheats() ? 1 : 0);	// the same; the online server reads it
	// on is the default and writes nothing, so a string without RG is the regrowing game it always was
	if (!game->getSupplyRegrow())
		optionsString.concat("RG=0;");
	concatOptionUnlessZero(optionsString, "MX", game->getDirectStrikeMixed() ? 1 : 0);
	// Easy writes nothing, so an Art of Defense room on Easy sends the string it sent before the setting; off an
	// AOD map the level reads Easy, the same call the director takes it through
	concatOptionUnlessZero(optionsString, "AL", Aod_levelOfGame(game));
	// King of the Hill's room rules, off a King of the Hill map always their defaults, so nothing (KothDirector.h)
	if (Koth_targetOfGame(game) != KOTH_TARGET_ROOM)
	{
		AsciiString target;
		target.format("KS=%d;", Koth_targetOfGame(game));
		optionsString.concat(target);
	}
	concatOptionUnlessZero(optionsString, "KM", Koth_minutesOfGame(game));
	// Deathmatch's: the target is what makes the room one, so every other game sends neither (DeathmatchDirector.h)
	concatOptionUnlessZero(optionsString, "DM", Deathmatch_targetOfGame(game));
	concatOptionUnlessZero(optionsString, "DL", Deathmatch_minutesOfGame(game));
	// the game speed only when the host moved it off his room kind's own (LAN 1.0x, a custom room 1.5x),
	// so a room left alone sends the string it always sent.  Not "GS": a replay's header appends that
	// key after the slot list and takes the last one off again.  Turbo's "TB" key is no longer written
	const Int gameSpeedPercent = game->getGameSpeedPercent();
	concatOptionUnlessZero(optionsString, "SP", gameSpeedPercent == game->getDefaultGameSpeedPercent() ? 0 : gameSpeedPercent);
	// a co-op mission (COOP-MISSIONS.md): nothing at all in any other game; an old build refuses CO
	if (game->getCoopKind() != GameInfo::COOP_KIND_NONE)
	{
		AsciiString coop;
		coop.format("CO=%d;", game->getCoopKind());
		optionsString.concat(coop);
		if (game->getCoopCampaign().isNotEmpty())
		{
			coop.format("CC=%s;", game->getCoopCampaign().str());
			optionsString.concat(coop);
		}
		coop.format("CM=%d;CD=%d;CG=%d;", game->getCoopMission(), game->getCoopDifficulty(), game->getCoopGeneral());
		optionsString.concat(coop);
	}

	//add player info for each slot
	optionsString.concat(slotListID);
	optionsString.concat('=');
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);

		AsciiString str;
		if (slot && slot->isHuman())
		{
			// skins and the player's own unit need the handicap before them, at full health too
			const Bool hasUnit = hasUnits && slot->getUnit() != 0;
			AsciiString tail = HandicapSlotField(slot->getHandicap());
			if (slot->getSkins() != 0 || hasUnit)
			{
				tail.format(",%d", slot->getHandicap());
				tail.concat(TankSkin_slotField(slot->getSkins()));
			}
			if (hasUnit)
			{
				AsciiString unit;
				unit.format(",U%d", slot->getUnit());
				tail.concat(unit);
			}

			AsciiString tmp;  //all this data goes after name
			tmp.format( ",%X,%d,%c%c,%d,%s,%d,%d,%d%s:",
				slot->getIP(), slot->getPort(),
				(slot->isAccepted()?'T':'F'),
				(slot->hasMap()?'T':'F'),
				slot->getColor(), PlayerTemplateSlotField(slot->getPlayerTemplate()).str(),
				slot->getStartPos(), slot->getTeamNumber(),
				slot->getNATBehavior(),
				tail.str() );

			str.format( "H%s%s", playerNames[i].str(), tmp.str() );
		}
		else if (slot && slot->isAI())
		{
			// an older parser stops at the team and never sees the personality after it
			const Int handicap = slot->getHandicap();
			const Bool personaHolds = handicap != HANDICAP_FULL && slot->getAIPersonality() == AIPERSONA_NORMAL;
			AsciiString tail;
			if (slot->getAIRating() != AI_RATING_NONE)
				tail.format(",%d,%d,%d", slot->getAIPersonality(), handicap, slot->getAIRating());
			else
			{
				tail = personaHolds ? AsciiString(",0") : AIPersonaSlotField(slot->getAIPersonality());
				tail.concat(HandicapSlotField(handicap));
			}
			str.format("C%c,%d,%s,%d,%d%s:", SlotStateToOptionsChar(slot->getState()),
				slot->getColor(), PlayerTemplateSlotField(slot->getPlayerTemplate()).str(),
				slot->getStartPos(), slot->getTeamNumber(), tail.str());
		}
		else if (slot && slot->getState() == SLOT_OPEN)
		{
			// the observer or the team its host keeps it for; an older parser reads the letter alone
			if (slot->isWatching())
				str = "OW:";
			else if (slot->getTeamNumber() >= 0)
				str.format("O%d:", slot->getTeamNumber());
			else
				str = "O:";
		}
		else if (slot && slot->getState() == SLOT_CLOSED)
		{
			str = "X:";
		}
		else
		{
			DEBUG_ASSERTCRASH(false, ("Bad slot type"));
			str = "X:";
		}
		optionsString.concat(str);
	}
	optionsString.concat(';');

	return optionsString;
}

AsciiString AIPersonaSlotField( Int persona )
{
	AsciiString field;
	if (persona != AIPERSONA_NORMAL)
		field.format(",%d", persona);
	return field;
}

Int AIPersonaFromSlotField( const char *field )
{
	if (field == NULL || *field == 0)
		return AIPERSONA_NORMAL;
	const Int persona = atoi(field);
	return (persona > AIPERSONA_NORMAL && persona < AIPERSONA_COUNT) ? persona : AIPERSONA_NORMAL;
}

Bool IsValidHandicap( Int handicap )
{
	return handicap >= HANDICAP_STEP && handicap <= HANDICAP_FULL && handicap % HANDICAP_STEP == 0;
}

AsciiString HandicapSlotField( Int handicap )
{
	AsciiString field;
	if (handicap != HANDICAP_FULL)
		field.format(",%d", handicap);
	return field;
}

Int HandicapFromSlotField( const char *field )
{
	if (field == NULL)
		return HANDICAP_FULL;
	const Int handicap = atoi(field);
	return IsValidHandicap(handicap) ? handicap : HANDICAP_FULL;
}

Int AIRatingFromLegacySlot( Int hundredths )
{
	if (hundredths == AI_RATING_NONE)
		return AI_RATING_NONE;
	return aiRatingToHundredths( aiRatingOfLegacySave( aiRatingFromHundredths( hundredths ) ) );
}

Int AIRatingFromSlotField( const char *field )
{
	if (field == NULL || *field == 0)
		return AI_RATING_NONE;
	// strtoll into 64 bits: atoi past an Int's range saturates on Windows and truncates elsewhere
	const Int64 hundredths = strtoll(field, NULL, 10);
	return (hundredths >= aiRatingToHundredths(-AI_RATING_LIMIT) && hundredths <= aiRatingToHundredths(AI_RATING_LIMIT))
		? (Int)hundredths : AI_RATING_NONE;
}

Bool ApplyHandicapRequest( GameInfo *game, GameSlot *slot, Int handicap )
{
	if (!IsValidHandicap(handicap) || handicap == slot->getHandicap() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
	{
		DEBUG_LOG(("Rejecting invalid handicap %d\n", handicap));
		return FALSE;
	}
	const Int was = slot->getHandicap();
	slot->setHandicap(handicap);
	// a pick that pushes the options string past the packet would empty it for everyone
	if (GameInfoToAsciiString(game).isEmpty())
		slot->setHandicap(was);
	return TRUE;
}

void GameInfoDropSkins( GameInfo *game )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (GameSlot *slot = game->getSlot(i))
			slot->setSkins(0);
}

UnsignedShort UnitFromSlotField( const char *field )
{
	const Int templateID = field && *field == 'U' ? atoi(field + 1) : 0;
	return templateID > 0 && templateID <= USHRT_MAX ? (UnsignedShort)templateID : 0;
}

void GameInfoSeatUnitsFromCommandLine( GameInfo *game )
{
	enum { MOST_CHARACTERS = 2048 };
	char names[ MOST_CHARACTERS ];
	if (!findEarlyCommandLineValue( L"-seatunits", names, sizeof( names ) ))
		return;
	AsciiString left( names ), name;
	for (Int i = 0; i < MAX_SLOTS && left.nextToken( &name, "," ); ++i)
	{
		const ThingTemplate *unit = TheThingFactory->findTemplate( name, FALSE );
		game->getSlot( i )->setUnit( unit ? unit->getTemplateID() : 0 );
	}
}

Bool ApplySkinRequest( GameInfo *game, GameSlot *slot, const SkinLoadout &skins )
{
	if (skins == slot->getSkins() || !slot->isHuman())
		return FALSE;
	const SkinLoadout was = slot->getSkins();
	slot->setSkins(skins);
	if (GameInfoToAsciiString(game).isEmpty())
		slot->setSkins(was);
	return TRUE;
}
static Int grabHexInt(const char *s)
{
	char tmp[5] = "0xff";
	tmp[2] = s[0];
	tmp[3] = s[1];
	Int b = strtol(tmp, NULL, 16);
	return b;
}
Bool ParseAsciiStringToGameInfo(GameInfo *game, AsciiString options)
{
	// Parse game options
	char *buf = strdupAsWindows(options.str());
	char *bufPtr = buf;
	char *strPos, *keyValPair;
	GameSlot newSlot[MAX_SLOTS];
	Bool optionsOk = true;
	AsciiString mapName;
	Int mapContentsMask;
	UnsignedInt mapCRC, mapSize;
	Int seed = 0;
	Int crc = 100;
	Bool sawCRC = FALSE;
  Bool oldFactionsOnly = FALSE;
	Int useStats = TRUE;
  Money startingCash = TheGlobalData->m_defaultStartingCash;
  UnsignedShort restriction = 0; // Always the default
  Int peaceTime = 0; // absent from the string = off, so an older host is still joinable
  Int unitLimit = 0; // the same
  Bool proRules = FALSE; // the same
  Bool captain = FALSE; // absent = every country one player's
  Bool smallMap = FALSE; // absent = the classic start
  Int incomeSharing = INCOME_SHARING_OFF; // the same
  Int techRespawn = 0; // the same
  Int supplyPileLimit = 0; // the same
  Bool startShrouded = FALSE; // the same
  Bool dayNight = FALSE; // the same, and an old replay plays with the cycle off
  Bool extremeAI = TRUE; // on unless EX says otherwise: every string before the box played the income bonus
  Bool aiSurrender = TRUE; // on unless AS=0 disables AI surrender
  Bool fearlessAI = FALSE; // absent = the computers wave and retreat as they always did
  Bool autoTunneling = TRUE; // on unless AT=0
  Bool unitRepeat = TRUE; // on unless UR=0
  Bool lateIncomeCap = FALSE; // absent = hackers, black markets and drop zones pay in full
  Bool cheats = FALSE; // absent = a network match refuses every cheat
  Bool supplyRegrow = TRUE; // on unless RG says otherwise, as every string before the rule played
  Bool directStrikeMixed = FALSE; // the same
  Int aodLevel = AOD_LEVEL_EASY; // the same: Easy, the game every string before the setting played
  Int kothTarget = KOTH_TARGET_ROOM; // absent = the room's defaults
  Int kothMinutes = KOTH_MINUTES_ROOM;
  Int deathmatchTarget = 0; // absent = not a Deathmatch
  Int deathmatchMinutes = DEATHMATCH_MINUTES_ROOM;
  Int gameSpeedPercent = 0; // absent = the room kind's own speed
  Int coopKind = GameInfo::COOP_KIND_NONE; // absent = no co-op mission, every other game
  AsciiString coopCampaign;
  Int coopMission = 0, coopDifficulty = 0, coopGeneral = 0;

	Bool sawMap, sawMapCRC, sawMapSize, sawSeed, sawSlotlist, sawUseStats, sawSuperweaponRestriction, sawStartingCash, sawOldFactions;
	sawMap = sawMapCRC = sawMapSize = sawSeed = sawSlotlist = sawUseStats = sawSuperweaponRestriction = sawStartingCash = sawOldFactions = FALSE;

	//DEBUG_LOG(("Saw options of %s\n", options.str()));
	DEBUG_LOG(("ParseAsciiStringToGameInfo - parsing [%s]\n", options.str()));


	while ( (keyValPair = strtok_r(bufPtr, ";", &strPos)) != NULL )
	{
		bufPtr = NULL; // strtok within the same string

		AsciiString key, val;
		char *pos = NULL;
		char *keyPtr, *valPtr;
		keyPtr = (strtok_r(keyValPair, "=", &pos));
		valPtr = (strtok_r(NULL, "\n", &pos));
		if (keyPtr)
			key = keyPtr;
		if (valPtr)
			val = valPtr;

		if (val.isEmpty())
		{
			optionsOk = false;
			DEBUG_LOG(("ParseAsciiStringToGameInfo - saw empty value, quitting\n"));
			break;
		}

		if (key.compare("US") == 0)
		{
			useStats = atoi(val.str());
			sawUseStats = true;
		}
		else
		if (key.compare("M") == 0)
		{
			if (val.getLength() < 3)
			{
				optionsOk = FALSE;
				DEBUG_LOG(("ParseAsciiStringToGameInfo - saw bogus map; quitting\n"));
				break;
			}
			mapContentsMask = grabHexInt(val.str());
			mapName = TheGameState->portableMapPathToRealMapPath(GameInfoMapPathFromField(AsciiString(val.str() + 2)));
			sawMap = true;
			DEBUG_LOG(("ParseAsciiStringToGameInfo - map name is %s\n", mapName.str()));
		}
		else if (key.compare("MC") == 0)
		{
			mapCRC = 0;
			sscanf(val.str(), "%X", &mapCRC);
			sawMapCRC = true;
		}
		else if (key.compare("MS") == 0)
		{
			mapSize = atoi(val.str());
			sawMapSize = true;
		}
		else if (key.compare("SD") == 0)
		{
			seed = atoi(val.str());
			sawSeed = true;
//			DEBUG_LOG(("ParseAsciiStringToGameInfo - random seed is %d\n", seed));
		}
		else if (key.compare("C") == 0)
		{
			crc = atoi(val.str());
			sawCRC = TRUE;
		}
    else if (key.compare("SR") == 0 )
    {
      restriction = (UnsignedShort)atoi(val.str());
      sawSuperweaponRestriction = TRUE;
    }
    else if (key.compare("SC") == 0 )
    {
      UnsignedInt startingCashAmount = strtoulAsWindows( val.str() );
      startingCash.init();
      startingCash.deposit( startingCashAmount, FALSE );
      sawStartingCash = TRUE;
    }
    else if (key.compare("O") == 0 )
    {
      oldFactionsOnly = ( val.compareNoCase( "Y" ) == 0 );
      sawOldFactions = TRUE;
    }
    else if (key.compare("PT") == 0 )
    {
      peaceTime = atoi(val.str());
    }
    else if (key.compare("UL") == 0 )
    {
      unitLimit = atoi(val.str());
      if ( unitLimit < 0 )
        unitLimit = 0;
    }
    else if (key.compare("PR") == 0 )
    {
      proRules = atoi(val.str()) != 0;
    }
    else if (key.compare("CP") == 0 )
    {
      captain = atoi(val.str()) != 0;
    }
    else if (key.compare("SM") == 0 )
    {
      smallMap = atoi(val.str()) != 0;
    }
    else if (key.compare("IS") == 0 )
    {
      incomeSharing = atoi(val.str());
    }
    else if (key.compare("TR") == 0 )
    {
      techRespawn = atoi(val.str());
    }
    else if (key.compare("PL") == 0 )
    {
      supplyPileLimit = atoi(val.str());
    }
    else if (key.compare("SH") == 0 )
    {
      startShrouded = atoi(val.str()) != 0;
    }
    else if (key.compare("DN") == 0 )
    {
      dayNight = atoi(val.str()) != 0;
    }
    else if (key.compare("EX") == 0 )
    {
      extremeAI = atoi(val.str()) != 0;
    }
    else if (key.compare("AS") == 0 )
    {
      aiSurrender = atoi(val.str()) != 0;
    }
    else if (key.compare("FA") == 0 )
    {
      fearlessAI = atoi(val.str()) != 0;
    }
    else if (key.compare("AT") == 0 )
    {
      autoTunneling = atoi(val.str()) != 0;
    }
    else if (key.compare("UR") == 0 )
    {
      unitRepeat = atoi(val.str()) != 0;
    }
    else if (key.compare("LI") == 0 )
    {
      lateIncomeCap = atoi(val.str()) != 0;
    }
    else if (key.compare("CH") == 0 )
    {
      cheats = atoi(val.str()) > 0;	// as the online server reads it, or a negative would cheat for XP
    }
    else if (key.compare("RG") == 0 )
    {
      supplyRegrow = atoi(val.str()) != 0;
    }
    else if (key.compare("MX") == 0 )
    {
      directStrikeMixed = atoi(val.str()) != 0;
    }
    else if (key.compare("AL") == 0 )
    {
      aodLevel = Aod_clampLevel(atoi(val.str()));
    }
    else if (key.compare("KS") == 0 )
    {
      kothTarget = Koth_clampTarget(atoi(val.str()));
    }
    else if (key.compare("KM") == 0 )
    {
      kothMinutes = Koth_clampMinutes(atoi(val.str()));
    }
    else if (key.compare("DM") == 0 )
    {
      deathmatchTarget = Deathmatch_clampTarget(atoi(val.str()));
    }
    else if (key.compare("DL") == 0 )
    {
      deathmatchMinutes = Deathmatch_clampMinutes(atoi(val.str()));
    }
    else if (key.compare("SP") == 0 )
    {
      // a speed that is not one of ours refuses the string: setGameSpeedPercent would round it to a
      // neighbour, and this machine would play another speed than the host's (a slow room pick, 50 or
      // 75, is one of ours: retail's game speed on fewer ticks a wall second)
      gameSpeedPercent = atoi(val.str());
      if (!GameSpeed_isRoomAllowed(gameSpeedPercent))
      {
        optionsOk = FALSE;
        DEBUG_LOG(("ParseAsciiStringToGameInfo - game speed %d is not one of ours, quitting\n", gameSpeedPercent));
        break;
      }
    }
    else if (key.compare("CO") == 0 )
    {
      coopKind = atoi(val.str());
      if (coopKind != GameInfo::COOP_KIND_CAMPAIGN && coopKind != GameInfo::COOP_KIND_CHALLENGE)
      {
        optionsOk = FALSE;
        DEBUG_LOG(("ParseAsciiStringToGameInfo - co-op kind %d is not one of ours, quitting\n", coopKind));
        break;
      }
    }
    else if (key.compare("CC") == 0 )
    {
      coopCampaign = val;
    }
    else if (key.compare("CM") == 0 )
    {
      coopMission = atoi(val.str());
    }
    else if (key.compare("CD") == 0 )
    {
      coopDifficulty = atoi(val.str());
    }
    else if (key.compare("CG") == 0 )
    {
      coopGeneral = atoi(val.str());
    }
    else if (key.compare("TB") == 0 )
    {
      // turbo mode, gone: read and dropped, so an old lobby's or replay's string is refused by the
      // game speed and version checks with their own message rather than here as an unknown key
    }
		else if (key.getLength() == 1 && *key.str() == slotListID)
		{
			sawSlotlist = true;
			/// @TODO: Need to read in all the slot info... big mess right now.
			char *rawSlotBuf = strdupAsWindows(val.str());
			char *freeMe = NULL;
			AsciiString rawSlot;
//			Bool slotsOk = true;	//flag that lets us know whether or not the slot list is good.

//			DEBUG_LOG(("ParseAsciiStringToGameInfo - Parsing slot list\n"));
			for (int i=0; i<MAX_SLOTS; ++i)
				{
					rawSlot = strtok_r(rawSlotBuf,":",&pos);
					if( rawSlotBuf )
						freeMe = rawSlotBuf;
					rawSlotBuf = NULL;
					switch (*rawSlot.str())
					{
						case 'H':
						{
//							DEBUG_LOG(("ParseAsciiStringToGameInfo - Human player\n"));
							char *slotPos = NULL;
							//Parse out the Name																
							AsciiString slotValue(strtok_r((char *)rawSlot.str(),",",&slotPos));
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue name is empty, quitting\n"));
								break;
							}
							UnicodeString name;
              				name.set(MultiByteToWideCharSingleLine(slotValue.str() +1).c_str());

							//DEBUG_LOG(("ParseAsciiStringToGameInfo - name is %s\n", slotValue.str()+1));
							
							//Parse out the IP
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue IP address is empty, quitting\n"));
								break;
							}
							UnsignedInt playerIP = 0;
							sscanf(slotValue.str(),"%x", &playerIP);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - IP address is %x\n", playerIP));
							
							//set the state of the slot
							newSlot[i].setState(SLOT_PLAYER, name, playerIP);

							// parse out the port
							slotValue = strtok_r(NULL, ",", &slotPos);
							if (slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue port is empty, quitting\n"));
								break;
							}
							UnsignedInt playerPort = 0;
							sscanf(slotValue.str(), "%d", &playerPort);
							newSlot[i].setPort(playerPort);
							DEBUG_LOG(("ParseAsciiStringToGameInfo - port is %d\n", playerPort));

							//Read if it's accepted or not
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.getLength() != 2)
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue accepted is mis-sized, quitting\n"));
								break;
							}
							const char *svs = slotValue.str();
							if(*svs == 'T') {
								newSlot[i].setAccept();
								//DEBUG_LOG(("ParseAsciiStringToGameInfo - player has accepted\n"));
							} else if (*svs == 'F') {
								newSlot[i].unAccept();
								//DEBUG_LOG(("ParseAsciiStringToGameInfo - player has not accepted\n"));
							}
							++svs;
							if(*svs == 'T') {
								newSlot[i].setMapAvailability(TRUE);
								//DEBUG_LOG(("ParseAsciiStringToGameInfo - player has map\n"));
							} else {
								newSlot[i].setMapAvailability(FALSE);
								//DEBUG_LOG(("ParseAsciiStringToGameInfo - player does not have map\n"));
							}

							//Read color index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue color is empty, quitting\n"));
								break;
							}
							Int color = atoi(slotValue.str());
							if (color < -1 || color >= TheMultiplayerSettings->getNumColors())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - player color was invalid, quitting\n"));
								break;
							}
							newSlot[i].setColor(color);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - player color set to %d\n", color));

							//Read playerTemplate index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue player template is empty, quitting\n"));
								break;
							}
							Int playerTemplate = PlayerTemplateFromSlotField(slotValue);
							if (!IsValidPlayerTemplatePick(playerTemplate))
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - player template value is invalid, quitting\n"));
								break;
							}
							newSlot[i].setPlayerTemplate(playerTemplate);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - player template is %d\n", playerTemplate));

							//Read start position index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue start position is empty, quitting\n"));
								break;
							}
							Int startPos = atoi(slotValue.str());
							if (startPos < -1 || startPos >= MAX_SLOTS)
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - player start position is invalid, quitting\n"));
								break;
							}
							newSlot[i].setStartPos(startPos);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - player start position is %d\n", startPos));

							//Read team index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue team number is empty, quitting\n"));
								break;
							}
							Int team = atoi(slotValue.str());
							if (team < -1 || team >= MAX_SLOTS/2)
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - team number is invalid, quitting\n"));
								break;
							}
							newSlot[i].setTeamNumber(team);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - team number is %d\n", team));

							// Read the NAT behavior
							slotValue = strtok_r(NULL, ",",&slotPos);
							if (slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - NAT behavior is empty, quitting\n"));
								break;
							}
							FirewallHelperClass::FirewallBehaviorType NATType = (FirewallHelperClass::FirewallBehaviorType)atoi(slotValue.str());
							if ((NATType < FirewallHelperClass::FIREWALL_MIN) ||
									(NATType > FirewallHelperClass::FIREWALL_MAX)) {
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - NAT behavior is invalid, quitting\n"));
								break;
							}
							newSlot[i].setNATBehavior(NATType);
							DEBUG_LOG(("ParseAsciiStringToGameInfo - NAT behavior is %X\n", NATType));

							//Read the optional handicap
							newSlot[i].setHandicap(HandicapFromSlotField(strtok_r(NULL,",",&slotPos)));

							//Read the optional skin loadout, and a LAN player's own unit in its place or after it;
							//drawing only, the logic never reads either
							const char *const skins = strtok_r(NULL,",",&slotPos);
							newSlot[i].setSkins(TankSkin_fromSlotField(skins));
							const char *const afterSkins = strtok_r(NULL,",",&slotPos);
							newSlot[i].setUnit(UnitFromSlotField(newSlot[i].getSkins() != 0 ? afterSkins : skins));
						}// case 'H':
						break;
						case 'C':
						{
            	DEBUG_LOG(("ParseAsciiStringToGameInfo - AI player\n"));
							char *slotPos = NULL;
							//Parse out the Name																
							AsciiString slotValue(strtok_r((char *)rawSlot.str(),",",&slotPos));
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue AI Type is empty, quitting\n"));
								break;
							}
              
							SlotState aiState;
							if (OptionsCharToSlotState(*(slotValue.str() + 1), &aiState))
							{
								newSlot[i].setState(aiState);
							}
							else
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - Unknown AI, quitting\n"));
							}
              
							//Read color index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue color is empty, quitting\n"));
								break;
							}
							Int color = atoi(slotValue.str());
							if (color < -1 || color >= TheMultiplayerSettings->getNumColors())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - player color was invalid, quitting\n"));
								break;
							}
							newSlot[i].setColor(color);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - player color set to %d\n", color));

							//Read playerTemplate index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue player template is empty, quitting\n"));
								break;
							}
							Int playerTemplate = PlayerTemplateFromSlotField(slotValue);
							if (!IsValidPlayerTemplatePick(playerTemplate))
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - player template value is invalid, quitting\n"));
								break;
							}
							newSlot[i].setPlayerTemplate(playerTemplate);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - player template is %d\n", playerTemplate));

							//Read start pos
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue start pos is empty, quitting\n"));
								break;
							}
							Int startPos = atoi(slotValue.str());
							Bool isStartPosBad = FALSE;
							if (startPos < -1 || startPos >= MAX_SLOTS)
							{
								isStartPosBad = TRUE;
							}
							for (Int j=0; j<i; ++j)
							{
								if (startPos >= 0 && startPos == newSlot[i].getStartPos())
								{
									isStartPosBad = TRUE; // can't have multiple people using the same start pos
								}
							}
							if (isStartPosBad)
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - start pos is invalid, quitting\n"));
								break;
							}
							newSlot[i].setStartPos(startPos);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - start spot is %d\n", startPos));

							//Read team index
							slotValue = strtok_r(NULL,",",&slotPos);
							if(slotValue.isEmpty())
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - slotValue team number is empty, quitting\n"));
								break;
							}
							Int team = atoi(slotValue.str());
							if (team < -1 || team >= MAX_SLOTS/2)
							{
								optionsOk = false;
								DEBUG_LOG(("ParseAsciiStringToGameInfo - team number is invalid, quitting\n"));
								break;
							}
							newSlot[i].setTeamNumber(team);
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - team number is %d\n", team));

							//Read the optional personality
							newSlot[i].setAIPersonality(AIPersonaFromSlotField(strtok_r(NULL,",",&slotPos)));

							//Read the optional handicap
							newSlot[i].setHandicap(HandicapFromSlotField(strtok_r(NULL,",",&slotPos)));

							//Read the optional rating
							newSlot[i].setAIRating(AIRatingFromSlotField(strtok_r(NULL,",",&slotPos)));

						}//case 'C':
						break;
						case 'O':
						{
							newSlot[i].setState( SLOT_OPEN );
							const char *team = rawSlot.str() + 1;
							if (*team == 'W')
								newSlot[i].setPlayerTemplate( PLAYERTEMPLATE_OBSERVER );
							else if (isdigit( (UnsignedByte)*team ) && atoi( team ) < MAX_SLOTS/2)
								newSlot[i].setTeamNumber( atoi( team ) );
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - Slot is open\n"));
						}// case 'O':
						break;
						case 'X':
						{
							newSlot[i].setState( SLOT_CLOSED );
							//DEBUG_LOG(("ParseAsciiStringToGameInfo - Slot is closed\n"));
						}// case 'X':
						break;
						default:
						{								
							optionsOk = false;
							DEBUG_LOG(("ParseAsciiStringToGameInfo - unrecognized slot entry, quitting\n"));
						}
						break;
					}
				}
		if(freeMe)
			free(freeMe);
		}
		else
		{
			optionsOk = false;
			break;
		}
	}
	if( buf )
		free(buf);

	//DEBUG_LOG(("Options were ok == %d\n", optionsOk));
	if (optionsOk && sawMap && sawMapCRC && sawMapSize && sawSeed && sawSlotlist && sawCRC && sawUseStats && sawSuperweaponRestriction && sawStartingCash && sawOldFactions )
	{
		// We were setting the Global Data directly here, but Instead, I'm now 
		// first setting the data in game.  We'll set the global data when
		// we start a game.
		if (!game)
			return true;

		//DEBUG_LOG(("ParseAsciiStringToGameInfo - game options all good, setting info\n"));

		for(Int i = 0; i<MAX_SLOTS; i++)
			game->setSlot(i,newSlot[i]);

		game->setMap(mapName);
		game->setMapCRC(mapCRC);
		game->setMapSize(mapSize);
		game->setMapContentsMask(mapContentsMask);
		game->setSeed(seed);
		game->setCRCInterval(crc);
		game->setUseStats(useStats);
    game->setSuperweaponRestriction(restriction);
    game->setStartingCash( startingCash );
    game->setOldFactionsOnly( oldFactionsOnly );
    game->setPeaceTime( peaceTime );
    game->setUnitLimit( unitLimit );
    game->setProRules( proRules );
    game->setIncomeSharing( incomeSharing );
    game->setTechRespawn( techRespawn );
    game->setSupplyPileLimit( supplyPileLimit );
    game->setStartShrouded( startShrouded );
    game->setDayNight( dayNight );
    game->setExtremeAI( extremeAI );
    game->setAISurrender( aiSurrender );
    game->setFearlessAI( fearlessAI );
    game->setAutoTunneling( autoTunneling );
    game->setUnitRepeat( unitRepeat );
    game->setLateIncomeCap( lateIncomeCap );
    game->setCheats( cheats );
    game->setSupplyRegrow( supplyRegrow );
    game->setDirectStrikeMixed( directStrikeMixed );
    game->setAodLevel( aodLevel );
    game->setKothTarget( kothTarget );
    game->setKothMinutes( kothMinutes );
    game->setDeathmatchTarget( deathmatchTarget );
    game->setDeathmatchMinutes( deathmatchMinutes );
    game->setGameSpeedPercent( gameSpeedPercent != 0 ? gameSpeedPercent : game->getDefaultGameSpeedPercent() );
    game->setCoop( coopKind, coopCampaign, coopMission, coopDifficulty, coopGeneral );
    game->setCaptain( captain );
    game->setSmallMap( smallMap );

		return true;
	}

	DEBUG_LOG(("ParseAsciiStringToGameInfo - game options messed up\n"));
	return false;
}


//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

//------------------------- SkirmishGameInfo ---------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SkirmishGameInfo::crc( Xfer *xfer )
{
}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void SkirmishGameInfo::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 29;	// 29 m_lateIncomeCap, 28 m_autoTunneling and m_unitRepeat, 27 each slot's army as its slot field, 26 m_fearlessAI, 25 m_aiSurrender, 24 m_deathmatchTarget and m_deathmatchMinutes, 23 m_kothTarget and m_kothMinutes, 22 m_extremeAI, 21 m_unitLimit as Int (0 off, 1 auto, >1 fixed cap), 20 m_aodLevel, 19 m_supplyRegrow, 18 m_directStrikeMixed; 5 adds m_peaceTime, 6 m_unitLimit, 7 m_proRules, 8 m_incomeSharing, 9 m_techRespawn, 10 m_supplyPileLimit, 11 each slot's AI personality, 12 each slot's handicap, 13 a 64-bit preorder mask, 14 each slot's AI rating, 15 that rating's "none" as AI_RATING_NONE instead of -1, 16 that rating on Elo, 17 m_dayNight
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );


	if (version >= 13)
	{
		Int64 preorder = (Int64)m_preorderMask;
		xfer->xferInt64(&preorder);
		m_preorderMask = (SlotMask)preorder;
	}
	else
	{
		Int preorder = (Int)m_preorderMask;
		xfer->xferInt(&preorder);
		m_preorderMask = (SlotMask)(UnsignedInt)preorder;
	}
	xfer->xferInt(&m_crcInterval);
	xfer->xferBool(&m_inGame);
	xfer->xferBool(&m_inProgress);
	xfer->xferBool(&m_surrendered);
	xfer->xferInt(&m_gameID);

	/* The save says how many slots it holds.  One from before the 32-slot room holds EA's 8, and the
		 seats past those load closed; more than this build has is a save it cannot read. */
	Int numSavedSlots = MAX_SLOTS;
	xfer->xferInt(&numSavedSlots);
	if (numSavedSlots < 0 || numSavedSlots > MAX_SLOTS)
	{
		DEBUG_CRASH(("SkirmishGameInfo::xfer - the save holds %d slots, this build %d", numSavedSlots, MAX_SLOTS));
		throw XFER_INVALID_VERSION;
	}
	if (xfer->getXferMode() == XFER_LOAD)
	{
		for (Int closed = numSavedSlots; closed < MAX_SLOTS; ++closed)
			m_slot[closed]->setState(SLOT_CLOSED);
	}

	Int slot;
	for (slot = 0; slot < numSavedSlots; slot++)
	{
		Int state = m_slot[slot]->getState();
		xfer->xferInt(&state);

		UnicodeString name=m_slot[slot]->getName();	
		if (version >= 2)
		{
			xfer->xferUnicodeString(&name);
		}

		Bool isAccepted=m_slot[slot]->isAccepted();
		xfer->xferBool(&isAccepted);

		Bool isMuted=m_slot[slot]->isMuted();
		xfer->xferBool(&isMuted);
		m_slot[slot]->mute(isMuted);

		Int color=m_slot[slot]->getColor();
		xfer->xferInt(&color);

		Int startPos=m_slot[slot]->getStartPos();
		xfer->xferInt(&startPos);

		Int playerTemplate=m_slot[slot]->getPlayerTemplate();
		xferPlayerTemplate(xfer, version, &playerTemplate);

		Int teamNumber=m_slot[slot]->getTeamNumber();
		xfer->xferInt(&teamNumber);

		Int origColor=m_slot[slot]->getOriginalColor();
		xfer->xferInt(&origColor);

		Int origStartPos=m_slot[slot]->getOriginalStartPos();
		xfer->xferInt(&origStartPos);

 		Int origPlayerTemplate=m_slot[slot]->getOriginalPlayerTemplate();
		xferPlayerTemplate(xfer, version, &origPlayerTemplate);

		Int persona = m_slot[slot]->getAIPersonality();
		if (version >= 11)
			xfer->xferInt(&persona);
		else
			persona = AIPERSONA_NORMAL;

		Int handicap = m_slot[slot]->getHandicap();
		if (version >= 12)
			xfer->xferInt(&handicap);
		else
			handicap = HANDICAP_FULL;

		Int rating = m_slot[slot]->getAIRating();
		if (version >= 14)
			xfer->xferInt(&rating);
		else
			rating = AI_RATING_NONE;
		// version 14 wrote -1 for "no rating", which reads as a rating of -0.01 now that negatives are legal
		if (version < 15 && rating < 0)
			rating = AI_RATING_NONE;
		// before 16 it was on the 0 to 30 scale
		if (version < 16 && xfer->getXferMode() == XFER_LOAD)
			rating = AIRatingFromLegacySlot( rating );

		if( xfer->getXferMode() == XFER_LOAD ) {
			m_slot[slot]->setState((SlotState)state, name);
			if (isAccepted) m_slot[slot]->setAccept();

			m_slot[slot]->setPlayerTemplate(origPlayerTemplate);
			m_slot[slot]->setStartPos(origStartPos);
			m_slot[slot]->setColor(origColor);
			m_slot[slot]->saveOriginalSetup();

			m_slot[slot]->setTeamNumber(teamNumber);
			m_slot[slot]->setColor(color);
			m_slot[slot]->setStartPos(startPos);
			m_slot[slot]->setPlayerTemplate(playerTemplate);
			m_slot[slot]->setAIPersonality(persona);
			m_slot[slot]->setHandicap(handicap);
			m_slot[slot]->setAIRating(rating);
		}
	}

	xfer->xferUnsignedInt(&m_localIP);

	xfer->xferMapName(&m_mapName);
	xfer->xferUnsignedInt(&m_mapCRC);
	xfer->xferUnsignedInt(&m_mapSize);
	xfer->xferInt(&m_mapMask);
	xfer->xferInt(&m_seed);

  if ( version >= 3 )
  {
    xfer->xferUnsignedShort( &m_superweaponRestriction );
    
    if ( version == 3 )
    {
      // Version 3 had a bool which is now gone
      Bool obsoleteBool;
      xfer->xferBool( &obsoleteBool );
    }

    xfer->xferSnapshot( &m_startingCash );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_superweaponRestriction = 0;
    m_startingCash = TheGlobalData->m_defaultStartingCash;
  }

  if ( version >= 5 )
  {
    xfer->xferInt( &m_peaceTime );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_peaceTime = 0;
  }

  if ( version >= 21 )
  {
    xfer->xferInt( &m_unitLimit );
  }
  else if ( version >= 6 )
  {
    Bool legacyUnitLimit = ( m_unitLimit != 0 );
    xfer->xferBool( &legacyUnitLimit );
    if ( xfer->getXferMode() == XFER_LOAD )
      m_unitLimit = legacyUnitLimit ? 1 : 0;
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_unitLimit = 0;
  }

  if ( version >= 7 )
  {
    xfer->xferBool( &m_proRules );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_proRules = FALSE;
  }

  if ( version >= 8 )
  {
    xfer->xferInt( &m_incomeSharing );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_incomeSharing = INCOME_SHARING_OFF;
  }

  if ( version >= 9 )
  {
    xfer->xferInt( &m_techRespawn );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_techRespawn = 0;
  }

  if ( version >= 10 )
  {
    xfer->xferInt( &m_supplyPileLimit );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_supplyPileLimit = 0;
  }

  if ( version >= 17 )
  {
    xfer->xferBool( &m_dayNight );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_dayNight = FALSE;
  }

  if ( version >= 18 )
  {
    xfer->xferBool( &m_directStrikeMixed );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_directStrikeMixed = FALSE;
  }

  if ( version >= 19 )
  {
    xfer->xferBool( &m_supplyRegrow );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_supplyRegrow = TRUE;
  }

  if ( version >= 20 )
  {
    xfer->xferInt( &m_aodLevel );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_aodLevel = AOD_LEVEL_EASY;
  }

  if ( version >= 22 )
  {
    xfer->xferBool( &m_extremeAI );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_extremeAI = TRUE;	// a save from before the box had its computers earning the bonus
  }

  if ( version >= 23 )
  {
    xfer->xferInt( &m_kothTarget );
    xfer->xferInt( &m_kothMinutes );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_kothTarget = KOTH_TARGET_ROOM;
    m_kothMinutes = KOTH_MINUTES_ROOM;
  }

  if ( version >= 24 )
  {
    xfer->xferInt( &m_deathmatchTarget );
    xfer->xferInt( &m_deathmatchMinutes );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_deathmatchTarget = 0;
    m_deathmatchMinutes = DEATHMATCH_MINUTES_ROOM;
  }

  if ( version >= 25 )
  {
    xfer->xferBool( &m_aiSurrender );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_aiSurrender = TRUE;
  }

  if ( version >= 26 )
  {
    xfer->xferBool( &m_fearlessAI );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_fearlessAI = FALSE;	// a save from before the box played the waves it always did
  }

  if ( version >= 28 )
  {
    xfer->xferBool( &m_autoTunneling );
    xfer->xferBool( &m_unitRepeat );
  }
  else if ( xfer->getXferMode() == XFER_LOAD )
  {
    m_autoTunneling = TRUE;
    m_unitRepeat = TRUE;
  }

  if ( version >= 29 )
    xfer->xferBool( &m_lateIncomeCap );
  else if ( xfer->getXferMode() == XFER_LOAD )
    m_lateIncomeCap = FALSE;

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SkirmishGameInfo::loadPostProcess( void )
{
}  // end loadPostProcess

//
// Random color, position and faction are drawn off the logical seed.  A restarted game puts the
// pre-draw values back so the same draws happen again.  The recorder writes the slot list before
// GameLogic::tryStartNewGame runs, so both call this: done only in tryStartNewGame, the replay of a
// restarted skirmish recorded the first game's drawn values and every playback of it mismatched.
//
void GameInfo::handleOriginalSetups( void )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = getSlot(i);
		if (slot->hasSavedOriginalSetup())
		{
			slot->setColor(slot->getOriginalColor());
			slot->setStartPos(slot->getOriginalStartPos());
			slot->setPlayerTemplate(slot->getOriginalPlayerTemplate());
		}
		else
		{
			slot->saveOriginalSetup();
		}
	}
}


