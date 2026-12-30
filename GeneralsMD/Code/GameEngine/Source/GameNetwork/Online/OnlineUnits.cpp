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

// FILE: OnlineUnits.cpp //////////////////////////////////////////////////////////////////////////
// Desc:   The account's units (OnlineUnits.h): UserPreferences' "key = value" lines, one a unit, and
//         the match that adds to them.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/FileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/Online/OnlineUnits.h"

static const char *const PICKED_KEY = "Unit";
static const char *const PICKED_NAME_KEY = "UnitName";
static const char *const LAST_MATCH_KEY = "LastMatch";
static const char *const LAST_SIDE_KEY = "LastSide";
static const char *const RECORD_PREFIX = "Built_";		///< and the template: "built lost games wins lastBuilt lastLost lastAt"

static const struct { const char *side; const char *tank; } MAIN_TANKS[] =
{
	{ "China",	"ChinaTankBattleMaster" },
	{ "GLA",		"GLATankScorpion" },
};
static const char *const MAIN_TANK_ELSE = "AmericaTankCrusader";

OnlineUnitKind OnlineUnitKindOf( const AsciiString &unit )
{
	const ThingTemplate *thing = TheThingFactory->findTemplate( unit, FALSE );
	if( thing == NULL || thing->isKindOf( KINDOF_STRUCTURE ) )
		return ONLINE_UNIT_NONE;
	return thing->isKindOf( KINDOF_DOZER ) || thing->isKindOf( KINDOF_HARVESTER ) ? ONLINE_UNIT_WORKER : ONLINE_UNIT_FIGHTER;
}

/// a general's version of a unit as the unit it is a version of: Tank_ChinaTankOverlord and
/// GC_Chem_GLATankScorpion lose what stands before the name of a template that is there without it
static AsciiString baseUnit( const AsciiString &unit )
{
	for( const char *rest = strchr( unit.str(), '_' ); rest != NULL; rest = strchr( rest + 1, '_' ) )
		if( TheThingFactory->findTemplate( AsciiString( rest + 1 ), FALSE ) )
			return AsciiString( rest + 1 );
	return unit;
}

/// the button of everything the army makes, from what it starts a match with through whatever that makes
static std::vector<const CommandButton *> buttonsOfArmy( const PlayerTemplate *army )
{
	std::vector<const CommandButton *> buttons;
	std::vector<const ThingTemplate *> makers;		// what trains or builds, each once, in the order it is reached
	makers.push_back( TheThingFactory->findTemplate( army->getStartingBuilding(), FALSE ) );
	for( Int i = 0; i < MAX_MP_STARTING_UNITS; ++i )
		makers.push_back( TheThingFactory->findTemplate( army->getStartingUnit( i ), FALSE ) );
	for( size_t each = 0; each < makers.size(); ++each )
	{
		const CommandSet *set = makers[ each ] ? TheControlBar->findCommandSet( makers[ each ]->friend_getCommandSetString() ) : NULL;
		for( Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i )
		{
			const CommandButton *button = set->getCommandButton( i );
			const ThingTemplate *made = button ? (const ThingTemplate *)button->getThingTemplate() : NULL;
			if( made == NULL || (button->getCommandType() != GUI_COMMAND_UNIT_BUILD && button->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT)
					|| made->getBuildable() == BSTATUS_NO || made->getBuildable() == BSTATUS_ONLY_BY_AI )		// one mission's own
				continue;
			if( std::find( makers.begin(), makers.end(), made ) == makers.end() )
				makers.push_back( made );
			buttons.push_back( button );
		}
	}
	return buttons;
}

void OnlineUnitsOfArmy( const PlayerTemplate *army, std::vector<AsciiString> &units, Bool isBuildings )
{
	const GUICommandType wanted = isBuildings ? GUI_COMMAND_DOZER_CONSTRUCT : GUI_COMMAND_UNIT_BUILD;
	const std::vector<const CommandButton *> buttons = buttonsOfArmy( army );
	units.clear();
	for( size_t each = 0; each < buttons.size(); ++each )
	{
		const AsciiString unit = baseUnit( buttons[ each ]->getThingTemplate()->getName() );
		if( buttons[ each ]->getCommandType() == wanted && std::find( units.begin(), units.end(), unit ) == units.end() )
			units.push_back( unit );
	}
}

void OnlineUnitsOfEveryArmy( std::vector<AsciiString> &units, Bool isBuildings )
{
	units.clear();
	for( Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i )
	{
		const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if( !army->isPlayableSide() )
			continue;
		std::vector<AsciiString> trained;
		OnlineUnitsOfArmy( army, trained, isBuildings );
		for( size_t each = 0; each < trained.size(); ++each )
			if( std::find( units.begin(), units.end(), trained[ each ] ) == units.end() )
				units.push_back( trained[ each ] );
	}
}

void OnlineVersionsOfEveryArmy( std::vector<OnlineUnitVersion> &versions )
{
	versions.clear();
	for( Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i )
	{
		const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if( !army->isPlayableSide() )
			continue;
		const std::vector<const CommandButton *> buttons = buttonsOfArmy( army );
		for( size_t each = 0; each < buttons.size(); ++each )
		{
			const AsciiString unit = buttons[ each ]->getThingTemplate()->getName();
			const OnlineUnitVersion version = { unit, baseUnit( unit ), army->getName() };
			const Bool isListed = std::any_of( versions.begin(), versions.end(), [ &unit ]( const OnlineUnitVersion &listed ) { return listed.unit == unit; } );
			if( version.base != unit && !isListed )
				versions.push_back( version );
		}
	}
}

/// at most ONLINE_UNIT_NAME_MOST characters, no control characters, no space at either end, no half of a pair
static UnicodeString cleanName( const UnicodeString &typed )
{
	UnicodeString name;
	for( Int i = 0; i < typed.getLength(); ++i )
	{
		const WideChar c = typed.getCharAt( i );
		if( c >= 0x20 && !(c >= 0x7f && c <= 0x9f) )
			name.concat( c );
	}
	name.trim();
	while( name.getLength() > ONLINE_UNIT_NAME_MOST )
		name.removeLastChar();
	if( !name.isEmpty() &&(name.getCharAt( name.getLength() - 1 ) & 0xfc00) == 0xd800 )
		name.removeLastChar();
	name.trim();
	return name;
}

/// FALSE for a line of the file that is no record
static Bool readRecord( const AsciiString &text, OnlineUnitRecord &record )
{
	enum { FIRST_FORM = 4 };		// the numbers a line had before it kept the last match
	return sscanf( text.str(), "%d %d %d %d %d %d %u", &record.built, &record.lost, &record.games, &record.wins, &record.lastBuilt,
			&record.lastLost, &record.lastAt ) >= FIRST_FORM
		&& record.built >= 0 && record.lost >= 0 && record.games >= 0 && record.wins >= 0 && record.lastBuilt >= 0 && record.lastLost >= 0;
}

static AsciiString recordKey( const AsciiString &unit )
{
	AsciiString key( RECORD_PREFIX );
	key.concat( unit );
	return key;
}

OnlineUnits::OnlineUnits( void )
{
	AsciiString filename;
	filename.format( "GeneralsOnline\\Units%d.ini", TheGameSpyInfo->getLocalProfileID() );
	load( filename );
}

OnlineUnits::OnlineUnits( const AsciiString &filename )
{
	load( filename );
}

OnlineUnitRecord OnlineUnits::getRecord( const AsciiString &unit ) const
{
	OnlineUnitRecord record;
	return readRecord( getAsciiString( recordKey( unit ), AsciiString::TheEmptyString ), record ) ? record : OnlineUnitRecord();
}

AsciiString OnlineUnits::getPicked( void ) const
{
	return getAsciiString( PICKED_KEY, AsciiString::TheEmptyString );
}

UnicodeString OnlineUnits::getPickedName( void ) const
{
	return cleanName( QuotedPrintableToUnicodeString( getAsciiString( PICKED_NAME_KEY, AsciiString::TheEmptyString ) ) );
}

void OnlineUnits::setPicked( const AsciiString &unit, const UnicodeString &name )
{
	setAsciiString( PICKED_KEY, unit );
	setAsciiString( PICKED_NAME_KEY, UnicodeStringToQuotedPrintable( cleanName( name ) ) );
	write();
}

Bool OnlineUnits::countMatch( const AsciiString &matchId, const AsciiString &armySide, Bool won, const OnlineUnitRecords &units, UnsignedInt now )
{
	if( matchId.isEmpty() || matchId == getAsciiString( LAST_MATCH_KEY, AsciiString::TheEmptyString ) )
		return FALSE;
	for( OnlineUnitRecords::const_iterator it = units.begin(); it != units.end(); ++it )
	{
		OnlineUnitRecord record = getRecord( it->first );
		record.built += it->second.built;
		record.lost += it->second.lost;
		++record.games;
		if( won )
			++record.wins;
		AsciiString text;
		text.format( "%d %d %d %d %d %d %u", record.built, record.lost, record.games, record.wins, it->second.built, it->second.lost, now );
		setAsciiString( recordKey( it->first ), text );
	}
	setAsciiString( LAST_MATCH_KEY, matchId );
	setAsciiString( LAST_SIDE_KEY, armySide );
	write();
	return TRUE;
}

static OnlineProfileUnit rowOf( const AsciiString &unit, const OnlineUnitRecord &record )
{
	const OnlineProfileUnit row = { unit, record.built, record.lost, record.games, record.wins };
	return row;
}

static bool isBuiltMore( const OnlineProfileUnit &a, const OnlineProfileUnit &b )
{
	return a.built > b.built;
}

void OnlineUnits::getMostBuilt( size_t most, OnlineUnitKind (*kindOf)( const AsciiString & ), std::vector<OnlineProfileUnit> &units ) const
{
	units.clear();
	for( const_iterator it = begin(); it != end(); ++it )
	{
		OnlineUnitRecord record;
		if( !it->first.startsWith( RECORD_PREFIX ) || !readRecord( it->second, record ) || record.built == 0 )
			continue;
		const AsciiString unit( it->first.str() + strlen( RECORD_PREFIX ) );
		if( kindOf( unit ) == ONLINE_UNIT_FIGHTER )
			units.push_back( rowOf( unit, record ) );
	}
	std::stable_sort( units.begin(), units.end(), isBuiltMore );
	if( units.size() > most )
		units.resize( most );
}

void OnlineUnits::getUnitsToTell( const AsciiString &armySide, std::vector<OnlineProfileUnit> &units, OnlineUnitKind (*kindOf)( const AsciiString & ) ) const
{
	getMostBuilt( ONLINE_PROFILE_UNITS, kindOf, units );
	const AsciiString shown = getUnitToShow( armySide, kindOf );
	for( size_t i = 0; i < units.size(); ++i )
		if( units[ i ].unit == shown )
			return;
	if( units.size() == ONLINE_PROFILE_UNITS )
		units.pop_back();
	units.push_back( rowOf( shown, getRecord( shown ) ) );
}

AsciiString OnlineUnits::getOwnUnit( OnlineUnitKind (*kindOf)( const AsciiString & ) ) const
{
	const AsciiString picked = getPicked();
	if( picked.isNotEmpty() && kindOf( picked ) != ONLINE_UNIT_NONE )
		return picked;

	std::vector<OnlineProfileUnit> built;
	getMostBuilt( 1, kindOf, built );
	return built.empty() ? AsciiString::TheEmptyString : built[ 0 ].unit;
}

AsciiString OnlineUnits::getUnitToShow( const AsciiString &armySide, OnlineUnitKind (*kindOf)( const AsciiString & ) ) const
{
	const AsciiString own = getOwnUnit( kindOf );
	if( own.isNotEmpty() )
		return own;

	const AsciiString side = armySide.isNotEmpty() ? armySide : getAsciiString( LAST_SIDE_KEY, AsciiString::TheEmptyString );
	for( size_t i = 0; i < sizeof(MAIN_TANKS) / sizeof(MAIN_TANKS[0]); ++i )
		if( side == MAIN_TANKS[i].side )
			return MAIN_TANKS[i].tank;
	return MAIN_TANK_ELSE;
}

AsciiString OnlineLocalUnit( void )
{
	if( TheGameSpyInfo && TheGameSpyInfo->getLocalProfileID() != 0 )
		return OnlineUnits().getOwnUnit();

	const AsciiString userData = TheGlobalData->getPath_UserData();
	AsciiString folder = userData;
	folder.concat( "GeneralsOnline\\" );
	FilenameList files;
	TheFileSystem->getFileListInDirectory( folder, AsciiString( "Units*.ini" ), files, FALSE );
	AsciiString newest;
	UnsignedInt64 newestAt = 0;
	for( FilenameList::const_iterator it = files.begin(); it != files.end(); ++it )
	{
		FileInfo info;
		if( !TheFileSystem->getFileInfo( *it, &info ) )
			continue;
		const UnsignedInt64 changedAt = (UnsignedInt64)(UnsignedInt)info.timestampHigh << 32 | (UnsignedInt)info.timestampLow;
		if( newest.isEmpty() || changedAt > newestAt )
		{
			newest = *it;
			newestAt = changedAt;
		}
	}
	if( newest.isEmpty() )
		return AsciiString::TheEmptyString;
	return OnlineUnits( AsciiString( newest.str() + userData.getLength() ) ).getOwnUnit();
}

void OnlineCountMatchUnits( void )
{
	if( !OnlineIsEnabled() || TheGameSpyInfo == NULL || TheGameSpyInfo->getLocalProfileID() == 0
			|| TheGameLogic->isInReplayGame() || TheGameLogic->isCoopMission() )
		return;
	Player *me = ThePlayerList->getLocalPlayer();
	if( me == NULL || me->isPlayerObserver() )
		return;
	const AsciiString matchId = TheGameLogic->isInInternetGame() ? OnlineCurrentMatchId()
		: TheGameLogic->isInSkirmishGame() ? OnlineLiveAIMatchId() : AsciiString::TheEmptyString;
	if( matchId.isEmpty() )
		return;

	OnlineUnitRecords units;
	const ScoreKeeper::ObjectCountMap &built = me->getScoreKeeper()->getObjectsBuilt();
	for( ScoreKeeper::ObjectCountMap::const_iterator it = built.begin(); it != built.end(); ++it )
		if( !it->first->isKindOf( KINDOF_STRUCTURE ) )
			units[ baseUnit( it->first->getName() ) ].built += it->second;
	const ScoreKeeper::ObjectCountMap &lost = me->getScoreKeeper()->getObjectsLost();
	for( ScoreKeeper::ObjectCountMap::const_iterator it = lost.begin(); it != lost.end(); ++it )
	{
		OnlineUnitRecords::iterator unit = units.find( baseUnit( it->first->getName() ) );
		if( unit != units.end() )		// one it captured and lost is no unit of its own
			unit->second.lost += it->second;
	}

	const Bool won = TheVictoryConditions->getEndFrame() > 0 && TheVictoryConditions->isLocalAlliedVictory();
	OnlineUnits store;
	if( !store.countMatch( matchId, me->getBaseSide(), won, units, (UnsignedInt)time( NULL ) ) )
		return;
	DEBUG_LOG(("ONLINE UNITS match=%s won=%d units=%d army=%s\n", matchId.str(), won, (Int)units.size(), me->getBaseSide().str()));
	std::vector<OnlineProfileUnit> told;
	store.getUnitsToTell( me->getBaseSide(), told );
	OnlineTellUnits( told, store.getUnitToShow( me->getBaseSide() ) );
}
