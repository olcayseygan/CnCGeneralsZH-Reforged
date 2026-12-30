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

// FILE: ScenarioDrill.cpp ///////////////////////////////////////////////////////////////////////
//
// -scenario <name>: play a match out of Run/Scenarios/<name>.txt.  See ScenarioDrill.h for why the
// orders go out through an AIGroup inside the logic frame rather than through the message stream.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/CommandStore.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"	// MAP_HEIGHT_SCALE
#include "Common/Player.h"
#include "Common/TerrainTypes.h"
#include "Common/MessageStream.h"
#include "Common/PlayerList.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScenarioDrill.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/ControlBar.h"	// COMMAND_FIRED_BY_SCRIPT, the flag every script-fired power carries
#include "GameClient/InGameUI.h"	// SignalKind
#include "GameClient/ParticleSys.h"
#include "GameClient/TerrainVisual.h"	// removeAllBibs, after the build check lights them
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RankInfo.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Weapon.h"
#include "GameClient/ReachOverlay.h"
#include "Common/Energy.h"
#include "Common/ProductionPrerequisite.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/VictoryConditions.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

// ------------------------------------------------------------------------------------------------
// the shape of a scenario line
// ------------------------------------------------------------------------------------------------

static const Int SCENARIO_MAX_TOKENS = 10;
static const char SCENARIO_COMMENT_CHAR = '#';
static const char *SCENARIO_SELECTOR_ALL = "*";

/// a target seat written "civilian": the map's own buildings, which no -side seat owns. The match
/// nearest the ordered group is taken, since a map has many of each (Fallen Empire's wall towers).
static const char *SCENARIO_CIVILIAN_TOKEN = "civilian";
static const Int SCENARIO_CIVILIAN_SLOT = -1;

/// every object a civilian-seat lookup has seen owned by the map (the neutral or the civilian
/// player): a garrisoned building changes hands to its occupants, so "owned by the map now" would
/// lose a wall tower the moment it fills
static std::set<ObjectID> theCivilianObjects;

/// how far apart spawned units stand, when the line does not say
static const Real SCENARIO_DEFAULT_SPACING = 30.0f;

/// "keep shooting until told otherwise" - the same count the mob's own self-tasking passes
static const Int SCENARIO_ATTACK_SHOTS = 999;

/// clickenter's last word when the click is the transport's, and with shift held
static const char *SCENARIO_FETCH = "fetch";
static const char *SCENARIO_SHIFTFETCH = "shiftfetch";

/// how close to its target a unit has to get before arrive counts it, when the line does not say
static const Real SCENARIO_DEFAULT_ARRIVE_RADIUS = 200.0f;

/// the one-token position, and what separates its offset
static const char *SCENARIO_START_PREFIX = "start";
static const char SCENARIO_START_OFFSET_SEPARATOR = ':';

// the fewest tokens each action can be written in, including the frame and the action name, with a
// position written as its one-token start<N> form
static const Int SCENARIO_TOKENS_STOP = 4;
static const Int SCENARIO_TOKENS_MOVE = 5;
static const Int SCENARIO_TOKENS_ATTACK = 6;
static const Int SCENARIO_TOKENS_SPAWN = 6;
static const Int SCENARIO_TOKENS_ARRIVE = 5;
static const Int SCENARIO_TOKENS_SHIFTPOWER = 7;
static const Int SCENARIO_TOKENS_SHIFTUPGRADE = 5;
static const Int SCENARIO_TOKENS_STANCE = 5;

// where the name sits in the lines that carry one
static const Int SCENARIO_SHIFTPOWER_NAME_TOKEN = 6;
static const Int SCENARIO_SHIFTUPGRADE_NAME_TOKEN = 4;
static const Int SCENARIO_STANCE_NAME_TOKEN = 4;

// where the position starts in each line that has one
static const Int SCENARIO_SPAWN_POSITION_TOKEN = 5;
static const Int SCENARIO_ORDER_POSITION_TOKEN = 4;

static const char *SCENARIO_DIRECTORY = "Scenarios\\";
static const char *SCENARIO_EXTENSION = ".txt";

static const Int SCENARIO_REPORT_LENGTH = 192;

// ------------------------------------------------------------------------------------------------
// parsing
// ------------------------------------------------------------------------------------------------

static Bool isScenarioSpace( char c )
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/** Split a line into whitespace-separated tokens, stopping at a comment.  Returns how many it
	  found, which may be more than maxTokens - the caller checks the count it wanted.  A '#' that
	  starts a token and is followed by a digit is an id selector ("#12,40,77"), not a comment. */
static Int tokenizeScenarioLine( const char *line, AsciiString *tokens, Int maxTokens )
{
	Int found = 0;
	const char *at = line;

	while (*at != 0)
	{
		while (*at != 0 && isScenarioSpace( *at ))
			++at;

		const Bool idList = *at == SCENARIO_COMMENT_CHAR && at[ 1 ] >= '0' && at[ 1 ] <= '9';
		if (*at == 0 || (*at == SCENARIO_COMMENT_CHAR && !idList))
			break;

		const char *start = at;
		if (idList)
			++at;
		while (*at != 0 && !isScenarioSpace( *at ) && *at != SCENARIO_COMMENT_CHAR)
			++at;

		if (found < maxTokens)
		{
			const Int length = (Int)(at - start);
			char word[ 2048 ];	// an id selector can list a whole army
			const Int copied = (length < (Int)sizeof( word ) - 1) ? length : (Int)sizeof( word ) - 1;
			memcpy( word, start, copied );
			word[ copied ] = 0;
			tokens[ found ].set( word );
		}
		++found;
	}

	return found;
}

/** atoi cannot tell "0" from "banana", and a scenario that quietly reads a typo as frame 0 fires
	  its whole file on the first frame.  So spell the digits out. */
static Bool parseWholeNumber( const AsciiString &token, Int *value )
{
	const char *at = token.str();
	if (at == NULL || *at == 0)
		return FALSE;

	Int accumulated = 0;
	while (*at != 0)
	{
		if (*at < '0' || *at > '9')
			return FALSE;
		accumulated = accumulated * 10 + (*at - '0');
		++at;
	}

	*value = accumulated;
	return TRUE;
}

static Bool parseActionType( const AsciiString &token, ScenarioActionType *action )
{
	if (token == "spawn")
		*action = SCENARIO_ACTION_SPAWN;
	else if (token == "move")
		*action = SCENARIO_ACTION_MOVE;
	else if (token == "playermove")
		*action = SCENARIO_ACTION_PLAYERMOVE;
	else if (token == "playerattackmove")
		*action = SCENARIO_ACTION_PLAYERATTACKMOVE;
	else if (token == "attackmove")
		*action = SCENARIO_ACTION_ATTACKMOVE;
	else if (token == "attack")
		*action = SCENARIO_ACTION_ATTACK;
	else if (token == "enter")
		*action = SCENARIO_ACTION_ENTER;
	else if (token == "dock")
		*action = SCENARIO_ACTION_DOCK;
	else if (token == "stop")
		*action = SCENARIO_ACTION_STOP;
	else if (token == "clickstop")
		*action = SCENARIO_ACTION_CLICKSTOP;
	else if (token == "autogarrison")
		*action = SCENARIO_ACTION_AUTOGARRISON;
	else if (token == "autorepair")
		*action = SCENARIO_ACTION_AUTOREPAIR;
	else if (token == "arrive")
		*action = SCENARIO_ACTION_ARRIVE;
	else if (token == "particles")
		*action = SCENARIO_ACTION_PARTICLES;
	else if (token == "power")
		*action = SCENARIO_ACTION_POWER;
	else if (token == "produce")
		*action = SCENARIO_ACTION_PRODUCE;
	else if (token == "tally")
		*action = SCENARIO_ACTION_TALLY;
	else if (token == "purchase")
		*action = SCENARIO_ACTION_PURCHASE;
	else if (token == "resume")
		*action = SCENARIO_ACTION_RESUME;
	else if (token == "shiftmove")
		*action = SCENARIO_ACTION_SHIFTMOVE;
	else if (token == "shiftattackmove")
		*action = SCENARIO_ACTION_SHIFTATTACKMOVE;
	else if (token == "shiftattack")
		*action = SCENARIO_ACTION_SHIFTATTACK;
	else if (token == "shiftguard")
		*action = SCENARIO_ACTION_SHIFTGUARD;
	else if (token == "shiftpower")
		*action = SCENARIO_ACTION_SHIFTPOWER;
	else if (token == "shiftupgrade")
		*action = SCENARIO_ACTION_SHIFTUPGRADE;
	else if (token == "construct")
		*action = SCENARIO_ACTION_CONSTRUCT;
	else if (token == "shiftconstruct")
		*action = SCENARIO_ACTION_SHIFTCONSTRUCT;
	else if (token == "stance")
		*action = SCENARIO_ACTION_STANCE;
	else if (token == "forceattack")
		*action = SCENARIO_ACTION_FORCEATTACK;
	else if (token == "clickenter")
		*action = SCENARIO_ACTION_CLICKENTER;
	else if (token == "clickrally")
		*action = SCENARIO_ACTION_CLICKRALLY;
	else if (token == "tallyinside")
		*action = SCENARIO_ACTION_TALLY;	// told apart from tally by its name, below
	else if (token == "weaponat")
		*action = SCENARIO_ACTION_WEAPONAT;
	else if (token == "switchweapon")
		*action = SCENARIO_ACTION_SWITCHWEAPON;
	else if (token == "forceground")
		*action = SCENARIO_ACTION_FORCEGROUND;
	else if (token == "reaim")
		*action = SCENARIO_ACTION_REAIM;
	else if (token == "respond")
		*action = SCENARIO_ACTION_RESPOND;
	else if (token == "guard")
		*action = SCENARIO_ACTION_GUARD;
	else if (token == "repeat")
		*action = SCENARIO_ACTION_REPEAT;
	else if (token == "givemoney")
		*action = SCENARIO_ACTION_GIVEMONEY;
	else if (token == "reachproof")
		*action = SCENARIO_ACTION_REACHPROOF;
	else if (token == "topup")
		*action = SCENARIO_ACTION_TOPUP;
	else if (token == "handover")
		*action = SCENARIO_ACTION_HANDOVER;
	else if (token == "health")
		*action = SCENARIO_ACTION_HEALTH;
	else if (token == "lanemarch")
		*action = SCENARIO_ACTION_LANEMARCH;
	else if (token == "laneplace")
		*action = SCENARIO_ACTION_LANEPLACE;
	else if (token == "lanetier")
		*action = SCENARIO_ACTION_LANETIER;
	else if (token == "lanesell")
		*action = SCENARIO_ACTION_LANESELL;
	else if (token == "lanemove")
		*action = SCENARIO_ACTION_LANEMOVE;
	else if (token == "laneupgrade")
		*action = SCENARIO_ACTION_LANEUPGRADE;
	else if (token == "laneability")
		*action = SCENARIO_ACTION_LANEABILITY;
	else if (token == "lanevet")
		*action = SCENARIO_ACTION_LANEVET;
	else if (token == "lanegarrison")
		*action = SCENARIO_ACTION_LANEGARRISON;
	else if (token == "laneunitupgrade")
		*action = SCENARIO_ACTION_LANEUNITUPGRADE;
	else if (token == "lanecash")
		*action = SCENARIO_ACTION_LANECASH;
	else if (token == "lanereveal")
		*action = SCENARIO_ACTION_LANEREVEAL;
	else if (token == "groupqueue")
		*action = SCENARIO_ACTION_GROUPQUEUE;
	else if (token == "sell")
		*action = SCENARIO_ACTION_SELL;
	else if (token == "science")
		*action = SCENARIO_ACTION_SCIENCE;
	else if (token == "statues")
		*action = SCENARIO_ACTION_STATUES;
	else if (token == "signal")
		*action = SCENARIO_ACTION_SIGNAL;
	else
		return FALSE;

	return TRUE;
}

/** A position at tokens[*index]: two numbers, or start<N>, or start<N>:<dx>:<dy>.  Moves *index past
	  whatever it used.  The start number is spelt out digit by digit for parseWholeNumber's reason, and
	  an offset that is not two numbers is refused rather than read as zero. */
static ScenarioParseResult parseScenarioPosition( const AsciiString *tokens, Int count, Int *index,
																									ScenarioAction *action )
{
	if (*index >= count)
		return SCENARIO_PARSE_MISSING_ARGS;

	const char *word = tokens[ *index ].str();
	const Int prefixLength = (Int)strlen( SCENARIO_START_PREFIX );
	if (strncmp( word, SCENARIO_START_PREFIX, prefixLength ) != 0)
	{
		if (*index + 1 >= count)
			return SCENARIO_PARSE_MISSING_ARGS;

		action->atStart = SCENARIO_NO_START;
		action->at.x = (Real)atof( word );
		action->at.y = (Real)atof( tokens[ *index + 1 ].str() );
		*index += 2;
		return SCENARIO_PARSE_OK;
	}

	const char *at = word + prefixLength;
	Int start = 0;
	Int digits = 0;
	while (*at >= '0' && *at <= '9')
	{
		start = start * 10 + (*at - '0');
		++at;
		++digits;
	}
	if (digits == 0)
		return SCENARIO_PARSE_BAD_POSITION;

	action->atStart = start;
	action->at.x = 0.0f;
	action->at.y = 0.0f;

	if (*at == SCENARIO_START_OFFSET_SEPARATOR)
	{
		const char *xText = at + 1;
		char *end = NULL;
		action->at.x = (Real)strtod( xText, &end );
		if (end == xText || *end != SCENARIO_START_OFFSET_SEPARATOR)
			return SCENARIO_PARSE_BAD_POSITION;

		const char *yText = end + 1;
		action->at.y = (Real)strtod( yText, &end );
		if (end == yText || *end != 0)
			return SCENARIO_PARSE_BAD_POSITION;
	}
	else if (*at != 0)
	{
		return SCENARIO_PARSE_BAD_POSITION;
	}

	*index += 1;
	return SCENARIO_PARSE_OK;
}

static Int tokensNeededFor( ScenarioActionType action )
{
	switch (action)
	{
		case SCENARIO_ACTION_SPAWN:				return SCENARIO_TOKENS_SPAWN;
		case SCENARIO_ACTION_PARTICLES:		return SCENARIO_TOKENS_SPAWN;
		case SCENARIO_ACTION_MOVE:				return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_PLAYERMOVE:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_POWER:				return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_PLAYERATTACKMOVE:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_ATTACKMOVE:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_SHIFTMOVE:		return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_SHIFTATTACKMOVE:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_SHIFTGUARD:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_CONSTRUCT:		return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_SHIFTCONSTRUCT:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_WEAPONAT:		return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_FORCEGROUND:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_REAIM:				return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_RESPOND:			return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_STANCE:			return SCENARIO_TOKENS_STANCE;
		case SCENARIO_ACTION_SWITCHWEAPON:	return SCENARIO_TOKENS_STANCE;
		case SCENARIO_ACTION_SHIFTATTACK:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_FORCEATTACK:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_CLICKENTER:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_CLICKRALLY:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_SHIFTPOWER:	return SCENARIO_TOKENS_SHIFTPOWER;
		case SCENARIO_ACTION_SHIFTUPGRADE:	return SCENARIO_TOKENS_SHIFTUPGRADE;
		case SCENARIO_ACTION_ATTACK:			return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_ENTER:				return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_RESUME:			return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_DOCK:				return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_GUARD:				return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_PRODUCE:			return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_REPEAT:			return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_GIVEMONEY:		return SCENARIO_TOKENS_STANCE;
		case SCENARIO_ACTION_REACHPROOF:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_STOP:				return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_CLICKSTOP:		return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_AUTOGARRISON:	return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_AUTOREPAIR:	return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_TALLY:				return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_PURCHASE:		return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_ARRIVE:			return SCENARIO_TOKENS_ARRIVE;
		case SCENARIO_ACTION_TOPUP:				return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_HANDOVER:		return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_HEALTH:			return SCENARIO_TOKENS_STANCE;
		case SCENARIO_ACTION_LANEMARCH:		return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_LANEPLACE:		return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_LANETIER:		return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_LANESELL:		return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_LANEMOVE:		return SCENARIO_TOKENS_ATTACK + 2;
		case SCENARIO_ACTION_LANEUPGRADE:	return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_LANEABILITY:	return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_LANEVET:			return SCENARIO_TOKENS_ATTACK;
		case SCENARIO_ACTION_LANEGARRISON:	return SCENARIO_TOKENS_ATTACK + 1;
		case SCENARIO_ACTION_LANEUNITUPGRADE:	return SCENARIO_TOKENS_ATTACK + 1;
		case SCENARIO_ACTION_LANECASH:		return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_LANEREVEAL:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_GROUPQUEUE:	return SCENARIO_TOKENS_MOVE;
		case SCENARIO_ACTION_SELL:				return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_SCIENCE:			return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_STATUES:			return SCENARIO_TOKENS_STOP;
		case SCENARIO_ACTION_SIGNAL:			return SCENARIO_TOKENS_MOVE;
	}
	return SCENARIO_TOKENS_STOP;
}

/// SIGNAL_KIND_COUNT for a word that names no signal
static Int signalKindNamed( const AsciiString &word )
{
	static const char *const SIGNAL_WORDS[ SIGNAL_KIND_COUNT ] =
		{ "attack", "defend", "look", "danger", "help", "onmyway", "scout", "enemy" };
	Int kind = 0;
	while (kind < SIGNAL_KIND_COUNT && word != SIGNAL_WORDS[ kind ])
		++kind;
	return kind;
}

ScenarioParseResult ScenarioDrill_parseLine( const char *line, ScenarioAction *action )
{
	AsciiString tokens[ SCENARIO_MAX_TOKENS ];
	const Int count = tokenizeScenarioLine( line, tokens, SCENARIO_MAX_TOKENS );
	if (count == 0)
		return SCENARIO_PARSE_BLANK;

	// a bare frame number with nothing after it is a line somebody started and did not finish
	if (count < SCENARIO_TOKENS_STOP)
		return SCENARIO_PARSE_MISSING_ARGS;

	Int frame = 0;
	if (!parseWholeNumber( tokens[ 0 ], &frame ))
		return SCENARIO_PARSE_BAD_FRAME;

	ScenarioActionType actionType;
	if (!parseActionType( tokens[ 1 ], &actionType ))
		return SCENARIO_PARSE_BAD_ACTION;

	// "civilian" acts for PlyrCivilian, the Apocalypse map's dead among them
	Int slot = 0;
	if (tokens[ 2 ] == SCENARIO_CIVILIAN_TOKEN)
		slot = SCENARIO_CIVILIAN_SLOT;
	else if (!parseWholeNumber( tokens[ 2 ], &slot ))
		return SCENARIO_PARSE_BAD_SLOT;

	if (count < tokensNeededFor( actionType ))
		return SCENARIO_PARSE_MISSING_ARGS;

	action->frame = (UnsignedInt)frame;
	action->action = actionType;
	action->slot = slot;
	action->selector = tokens[ 3 ];
	action->at.x = 0.0f;
	action->at.y = 0.0f;
	action->atStart = SCENARIO_NO_START;
	action->count = 1;
	action->spacing = SCENARIO_DEFAULT_SPACING;
	action->radius = SCENARIO_DEFAULT_ARRIVE_RADIUS;
	action->targetSlot = 0;
	action->targetSelector.clear();
	action->name.clear();

	switch (actionType)
	{
		case SCENARIO_ACTION_TOPUP:
		case SCENARIO_ACTION_GROUPQUEUE:
			if (!parseWholeNumber( tokens[ 4 ], &action->count ) || action->count < 1)
				return SCENARIO_PARSE_BAD_COUNT;
			break;

		case SCENARIO_ACTION_SPAWN:
		case SCENARIO_ACTION_PARTICLES:
		{
			if (!parseWholeNumber( tokens[ 4 ], &action->count ) || action->count < 1)
				return SCENARIO_PARSE_BAD_COUNT;
			Int next = SCENARIO_SPAWN_POSITION_TOKEN;
			const ScenarioParseResult position = parseScenarioPosition( tokens, count, &next, action );
			if (position != SCENARIO_PARSE_OK)
				return position;
			if (count > next)
				action->spacing = (Real)atof( tokens[ next ].str() );
			break;
		}

		case SCENARIO_ACTION_MOVE:
		case SCENARIO_ACTION_PLAYERMOVE:
		case SCENARIO_ACTION_PLAYERATTACKMOVE:
		case SCENARIO_ACTION_ATTACKMOVE:
		case SCENARIO_ACTION_ARRIVE:
		case SCENARIO_ACTION_POWER:
		case SCENARIO_ACTION_SHIFTMOVE:
		case SCENARIO_ACTION_SHIFTATTACKMOVE:
		case SCENARIO_ACTION_SHIFTGUARD:
		case SCENARIO_ACTION_CONSTRUCT:
		case SCENARIO_ACTION_SHIFTCONSTRUCT:
		case SCENARIO_ACTION_WEAPONAT:
		case SCENARIO_ACTION_FORCEGROUND:
		case SCENARIO_ACTION_REAIM:
		case SCENARIO_ACTION_RESPOND:
		{
			Int next = SCENARIO_ORDER_POSITION_TOKEN;
			const ScenarioParseResult position = parseScenarioPosition( tokens, count, &next, action );
			if (position != SCENARIO_PARSE_OK)
				return position;
			if (actionType == SCENARIO_ACTION_WEAPONAT)
			{
				action->name = (count > next) ? tokens[ next ] : AsciiString( "tertiary" );
				if (action->name != "primary" && action->name != "secondary" && action->name != "tertiary")
					return SCENARIO_PARSE_BAD_ACTION;
			}
			if (actionType == SCENARIO_ACTION_ARRIVE && count > next)
				action->radius = (Real)atof( tokens[ next ].str() );
			if (actionType == SCENARIO_ACTION_SHIFTGUARD)
				action->radius = (count > next) ? (Real)atof( tokens[ next ].str() ) : 0.0f;	// the wheeled radius, none by default
			if (actionType == SCENARIO_ACTION_POWER && count > next)
				action->targetSelector = tokens[ next ];	// fire only the power of this name
			break;
		}

		case SCENARIO_ACTION_ATTACK:
		case SCENARIO_ACTION_ENTER:
		case SCENARIO_ACTION_RESUME:
		case SCENARIO_ACTION_DOCK:
		case SCENARIO_ACTION_GUARD:
		case SCENARIO_ACTION_SHIFTATTACK:
		case SCENARIO_ACTION_FORCEATTACK:
		case SCENARIO_ACTION_CLICKENTER:
		case SCENARIO_ACTION_CLICKRALLY:
		case SCENARIO_ACTION_SHIFTPOWER:
		{
			if (tokens[ 4 ] == SCENARIO_CIVILIAN_TOKEN)
				action->targetSlot = SCENARIO_CIVILIAN_SLOT;
			else if (!parseWholeNumber( tokens[ 4 ], &action->targetSlot ))
				return SCENARIO_PARSE_BAD_SLOT;
			action->targetSelector = tokens[ 5 ];
			if (actionType == SCENARIO_ACTION_SHIFTPOWER)
				action->name = tokens[ SCENARIO_SHIFTPOWER_NAME_TOKEN ];
			if (actionType == SCENARIO_ACTION_FORCEATTACK && count > 6)
			{
				// a FIRE_WEAPON button clicked on that unit instead (Jarmen Kell's snipe is his secondary)
				action->name = tokens[ 6 ];
				if (action->name != "primary" && action->name != "secondary" && action->name != "tertiary")
					return SCENARIO_PARSE_BAD_ACTION;
			}
			if (actionType == SCENARIO_ACTION_CLICKENTER && count > 6)
			{
				action->name = tokens[ 6 ];
				if (action->name != SCENARIO_FETCH && action->name != SCENARIO_SHIFTFETCH)
					return SCENARIO_PARSE_BAD_ACTION;
			}
			break;
		}

		case SCENARIO_ACTION_HANDOVER:
		{
			Int next = SCENARIO_ORDER_POSITION_TOKEN;
			const ScenarioParseResult position = parseScenarioPosition( tokens, count, &next, action );
			if (position != SCENARIO_PARSE_OK)
				return position;
			if (next >= count)
				return SCENARIO_PARSE_MISSING_ARGS;
			if (!parseWholeNumber( tokens[ next ], &action->targetSlot ))
				return SCENARIO_PARSE_BAD_SLOT;
			break;
		}

		case SCENARIO_ACTION_REACHPROOF:
		{
			if (!parseWholeNumber( tokens[ 4 ], &action->targetSlot ))
				return SCENARIO_PARSE_BAD_SLOT;
			action->targetSelector = tokens[ 5 ];
			action->count = 400;		// sample points of each kind
			if (count > 6 && (!parseWholeNumber( tokens[ 6 ], &action->count ) || action->count < 1))
				return SCENARIO_PARSE_BAD_COUNT;
			break;
		}

		case SCENARIO_ACTION_SHIFTUPGRADE:
			action->name = tokens[ SCENARIO_SHIFTUPGRADE_NAME_TOKEN ];
			break;

		case SCENARIO_ACTION_STANCE:
			action->name = tokens[ SCENARIO_STANCE_NAME_TOKEN ];
			if (action->name != "aggressive" && action->name != "defensive")
				return SCENARIO_PARSE_BAD_ACTION;
			break;

		case SCENARIO_ACTION_SWITCHWEAPON:
			action->name = tokens[ SCENARIO_STANCE_NAME_TOKEN ];
			if (action->name != "primary" && action->name != "secondary" && action->name != "tertiary")
				return SCENARIO_PARSE_BAD_ACTION;
			break;

		case SCENARIO_ACTION_PRODUCE:
		{
			action->targetSelector = tokens[ 4 ];	// what to make
			if (!parseWholeNumber( tokens[ 5 ], &action->count ) || action->count < 1)
				return SCENARIO_PARSE_BAD_COUNT;
			break;
		}

		case SCENARIO_ACTION_REPEAT:
			action->targetSelector = tokens[ 4 ];	// the unit
			action->name = tokens[ 5 ];
			if (action->name != "on" && action->name != "off")
				return SCENARIO_PARSE_BAD_ACTION;
			break;

		case SCENARIO_ACTION_HEALTH:
			if (!parseWholeNumber( tokens[ 4 ], &action->count ) || action->count < 1 || action->count > 100)
				return SCENARIO_PARSE_BAD_COUNT;
			action->targetSlot = -1;		// no rank given: the units keep theirs
			if (count > 5 && (!parseWholeNumber( tokens[ 5 ], &action->targetSlot ) || action->targetSlot > LEVEL_HEROIC))
				return SCENARIO_PARSE_BAD_COUNT;
			break;

		case SCENARIO_ACTION_LANEMARCH:
		{
			// how far along x each unit goes from where it stands, negative for west
			const char *text = tokens[ 4 ].str();
			char *end = NULL;
			action->at.x = (Real)strtod( text, &end );
			if (end == text || *end != 0)
				return SCENARIO_PARSE_BAD_POSITION;
			break;
		}

		case SCENARIO_ACTION_LANETIER:
		case SCENARIO_ACTION_LANESELL:
		case SCENARIO_ACTION_LANEMOVE:
		case SCENARIO_ACTION_LANEVET:
		case SCENARIO_ACTION_LANEREVEAL:
		{
			// the order's integers, kept as written and read again when it runs; a sale and a rank take
			// a passenger's index after the slot
			const Bool passenger = actionType == SCENARIO_ACTION_LANESELL || actionType == SCENARIO_ACTION_LANEVET;
			const Int last = passenger && count > tokensNeededFor( actionType ) ? tokensNeededFor( actionType ) + 1 : tokensNeededFor( actionType );
			for (Int t = 3; t < last; ++t)
			{
				Int value;
				if (!parseWholeNumber( tokens[ t ], &value ))
					return SCENARIO_PARSE_BAD_POSITION;
				if (t > 3)
					action->name.concat( ' ' );
				action->name.concat( tokens[ t ] );
			}
			break;
		}

		case SCENARIO_ACTION_LANEGARRISON:
		case SCENARIO_ACTION_LANEUNITUPGRADE:
		{
			// the name in selector, then the plot unit's grid, column and row
			for (Int t = 4; t < SCENARIO_TOKENS_ATTACK + 1; ++t)
			{
				Int value;
				if (!parseWholeNumber( tokens[ t ], &value ))
					return SCENARIO_PARSE_BAD_POSITION;
				if (t > 4)
					action->name.concat( ' ' );
				action->name.concat( tokens[ t ] );
			}
			break;
		}

		case SCENARIO_ACTION_LANECASH:
			if (!parseWholeNumber( tokens[ 3 ], &action->count ) || action->count < 1)
				return SCENARIO_PARSE_BAD_COUNT;
			break;

		case SCENARIO_ACTION_LANEPLACE:
		{
			// the slot on the seat's own plot grid, whole numbers from its low corner
			Int slotX, slotY;
			if (!parseWholeNumber( tokens[ 4 ], &slotX ) || !parseWholeNumber( tokens[ 5 ], &slotY ))
				return SCENARIO_PARSE_BAD_POSITION;
			action->at.x = (Real)slotX;
			action->at.y = (Real)slotY;
			break;
		}

		case SCENARIO_ACTION_LANEABILITY:
		{
			// the button's command set slot and the switch, 0 off or 1 on
			Int slot, on;
			if (!parseWholeNumber( tokens[ 4 ], &slot ) || !parseWholeNumber( tokens[ 5 ], &on ) || on > 1)
				return SCENARIO_PARSE_BAD_POSITION;
			action->at.x = (Real)slot;
			action->at.y = (Real)on;
			break;
		}

		case SCENARIO_ACTION_GIVEMONEY:
			if (!parseWholeNumber( tokens[ 3 ], &action->targetSlot ))
				return SCENARIO_PARSE_BAD_SLOT;
			if (!parseWholeNumber( tokens[ 4 ], &action->count ) || action->count < 1)
				return SCENARIO_PARSE_BAD_COUNT;
			break;

		case SCENARIO_ACTION_TALLY:
			action->count = -1;		// nothing wanted, unless the file names a count
			if (count > SCENARIO_TOKENS_STOP && !parseWholeNumber( tokens[ SCENARIO_TOKENS_STOP ], &action->count ))
				return SCENARIO_PARSE_BAD_COUNT;
			// and how far from their middle the furthest of them may stand, 0 for no opinion
			action->radius = (count > SCENARIO_TOKENS_STOP + 1) ? (Real)atof( tokens[ SCENARIO_TOKENS_STOP + 1 ].str() ) : 0.0f;
			// tallyinside: the count is of those inside a building or transport, not of those alive
			if (tokens[ 1 ] == "tallyinside")
				action->name = "inside";
			break;

		case SCENARIO_ACTION_STOP:
		case SCENARIO_ACTION_CLICKSTOP:
		case SCENARIO_ACTION_AUTOGARRISON:
		case SCENARIO_ACTION_AUTOREPAIR:
		case SCENARIO_ACTION_PURCHASE:
		case SCENARIO_ACTION_SELL:
		case SCENARIO_ACTION_SCIENCE:
		case SCENARIO_ACTION_STATUES:
			break;

		case SCENARIO_ACTION_SIGNAL:
		{
			if (signalKindNamed( action->selector ) == SIGNAL_KIND_COUNT)
				return SCENARIO_PARSE_BAD_ACTION;
			Int next = SCENARIO_ORDER_POSITION_TOKEN;
			const ScenarioParseResult position = parseScenarioPosition( tokens, count, &next, action );
			if (position != SCENARIO_PARSE_OK)
				return position;
			if (count > next)
				action->targetSelector = tokens[ next ];
			break;
		}
	}

	return SCENARIO_PARSE_OK;
}

const char *ScenarioDrill_parseResultName( ScenarioParseResult result )
{
	switch (result)
	{
		case SCENARIO_PARSE_OK:						return "ok";
		case SCENARIO_PARSE_BLANK:				return "blank";
		case SCENARIO_PARSE_BAD_FRAME:		return "frame is not a whole number";
		case SCENARIO_PARSE_BAD_ACTION:		return "no such action";
		case SCENARIO_PARSE_BAD_SLOT:		return "slot is not a whole number";
		case SCENARIO_PARSE_BAD_COUNT:		return "count is not a whole number above zero";
		case SCENARIO_PARSE_MISSING_ARGS:	return "not enough arguments for this action";
		case SCENARIO_PARSE_BAD_POSITION:	return "position is not x y, start<N> or start<N>:<dx>:<dy>";
	}
	return "unknown";
}

// ------------------------------------------------------------------------------------------------
// the loaded file, and what happened to it
// ------------------------------------------------------------------------------------------------

static std::vector<ScenarioAction> theScenarioActions;
static std::vector<ScenarioAction> theScenarioTopups;
static Bool theStatuesWanted = FALSE;		///< a statues line ran: updateStatues counts from then on
static Int theScenarioCursor = 0;
static Bool theScenarioLoaded = FALSE;
static Int theScenarioActionsRun = 0;
static Int theScenarioActionsFailed = 0;
static Int theScenarioUnitsSpawned = 0;
static UnsignedInt theScenarioLastFrame = 0;
static char theScenarioReport[ SCENARIO_REPORT_LENGTH ];

static const UnsignedInt SCENARIO_NOT_ARRIVED = 0xffffffff;

/** One arrive line: the units that matched when it fired, and the frame each first stood within the
	  radius of the target.  The units are fixed when the line fires, so one that is built afterwards
	  cannot finish the run for a unit still stuck in the choke. */
struct ScenarioArrival
{
	Int slot;
	AsciiString selector;
	Coord3D goal;
	Real radius;
	UnsignedInt fromFrame;
	std::vector<ObjectID> ids;
	std::vector<UnsignedInt> arrivedOn;
	std::vector<Coord3D> startedAt;			///< where each stood when the line fired
	std::vector<UnsignedInt> departedOn;	///< the frame each first stood SCENARIO_DEPARTED_DISTANCE from there
	std::vector<Coord3D> lastSeenAt;		///< where each stood on the frame before
	std::vector<Int> stillFor;					///< frames each has stood still since it last moved
	// Stops on the way: a unit that has left and not arrived standing still for SCENARIO_STALL_FRAMES,
	// counted once per stop by what it was doing at that moment.
	Int stallsIdle;						///< gave the order up
	Int stallsHeldBack;				///< its path request held back a second for coming too soon after the last
	Int stallsWaitingForPath;	///< still waiting in the queue for its route
	Int stallsBlocked;				///< blocked by something in front
	Int stallsOther;					///< has a route, is not blocked, and is not moving
	Int longestStall;
	ObjectID longestStallID;
	Real driven;				///< distance driven between leaving and arriving, all of them
	Real drivenOnRoad;	///< the part of it on a road cell (Pathfinder::isOnRoad)
	// Weaving on the way: a swing is a turn of SCENARIO_SWING_ANGLE or more one way followed by a turn
	// the other way, so a unit snaking left and right down a straight road counts one a leg.
	std::vector<Real> lastFacing;
	std::vector<Real> turnRun;		///< signed turn since the heading last changed direction
	Int swings;
	Int drivingFrames;				///< frames each spent moving, all of them
};

/// a turn one way at least this big, then the other way, is one swing of a weave
static const Real SCENARIO_SWING_ANGLE = 5.0f * PI / 180.0f;

/// how long a unit on its way has to stand still before it counts as having stopped
#define SCENARIO_STALL_FRAMES ((Int)(LOGICFRAMES_PER_GAME_SECOND))
/// less than this from one frame to the next is standing still
#define SCENARIO_STILL_DISTANCE ((Real)(ConvertRetailPerFrameRate( 0.05f )))

/// how far a unit has to have gone from where it stood before it counts as having obeyed the order
static const Real SCENARIO_DEPARTED_DISTANCE = 20.0f;

static std::vector<ScenarioArrival> theScenarioArrivals;

/** One respond line: how quickly each unit it matched took up the order given on that frame.  Aim is the
	  first frame its gun (the turret the current weapon is on, or the hull) points within
	  SCENARIO_RESPOND_AIM of the position; shot the first frame it fires with the gun pointed there; closer
	  the first frame it stands SCENARIO_DEPARTED_DISTANCE nearer the position than it started.  Read-only. */
struct ScenarioResponse
{
	Int slot;
	AsciiString selector;
	Coord3D goal;
	UnsignedInt fromFrame;
	std::vector<ObjectID> ids;
	std::vector<Real> startDist;
	std::vector<UnsignedInt> aimOn;
	std::vector<UnsignedInt> shotOn;
	std::vector<UnsignedInt> closerOn;
};
static const Real SCENARIO_RESPOND_AIM = 0.26f;	// 15 degrees
static std::vector<ScenarioResponse> theScenarioResponses;

/// per seat, what its spawn lines made since its last lanemarch took them: the wave that lanemarch
/// sends, so a survivor of an older wave of the same template is not ordered again
static std::map<Int, std::vector<ObjectID> > theScenarioFreshSpawns;

/** One lanemarch line: the units it sent and the y each was told to hold, read every
	  SCENARIO_LANEMARCH_REPORT_FRAMES for the HEADLESS LANEMARCH line.  Read-only. */
struct ScenarioLaneMarch
{
	Int slot;
	AsciiString selector;
	UnsignedInt fromFrame;
	Int reports;
	std::vector<ObjectID> ids;
	std::vector<Real> laneY;
};
#define SCENARIO_LANEMARCH_REPORT_FRAMES ((UnsignedInt)(5 * LOGICFRAMES_PER_GAME_SECOND))
static const Int SCENARIO_LANEMARCH_MAX_REPORTS = 30;
static std::vector<ScenarioLaneMarch> theScenarioLaneMarches;

static void resetScenario( void )
{
	theScenarioArrivals.clear();
	theScenarioResponses.clear();
	theScenarioFreshSpawns.clear();
	theScenarioLaneMarches.clear();
	theScenarioActions.clear();
	theScenarioTopups.clear();
	theStatuesWanted = FALSE;
	theScenarioCursor = 0;
	theScenarioLoaded = FALSE;
	theScenarioActionsRun = 0;
	theScenarioActionsFailed = 0;
	theScenarioUnitsSpawned = 0;
	theCivilianObjects.clear();
}

/** Sorted by frame, and stable so two actions on the same frame keep the order the file wrote
	  them in.  An unstable sort would make the run depend on the standard library's mood, which is
	  the one thing a repeatable measurement cannot have. */
static Bool scenarioActionIsEarlier( const ScenarioAction &left, const ScenarioAction &right )
{
	return left.frame < right.frame;
}

static void loadScenario( void )
{
	theScenarioLoaded = TRUE;

	AsciiString path;
	path.set( SCENARIO_DIRECTORY );
	path.concat( TheGlobalData->m_scenarioFile );
	path.concat( SCENARIO_EXTENSION );

	/* Read it as bytes, not as text.  readEntireAndClose sizes its buffer from size() and then reads
		 that many bytes; in text mode the CRLF translation hands back fewer than it asked for and the
		 tail of the buffer is whatever was in the heap.  So take the file as it lies and let the
		 tokenizer treat a carriage return as the whitespace it is. */
	File *file = TheFileSystem->openFile( path.str(), File::READ );
	if (file == NULL)
	{
		DEBUG_LOG(("SCENARIO: cannot open '%s'\n", path.str()));
		return;
	}

	const Int fileSize = file->size();
	char *contents = file->readEntireAndClose();		// this also closes and frees the File
	if (contents == NULL)
	{
		DEBUG_LOG(("SCENARIO: '%s' read as nothing\n", path.str()));
		return;
	}

	Int lineNumber = 0;
	Int at = 0;
	while (at < fileSize)
	{
		Int end = at;
		while (end < fileSize && contents[ end ] != '\n')
			++end;

		const Int length = end - at;
		char line[ 512 ];
		const Int copied = (length < (Int)sizeof( line ) - 1) ? length : (Int)sizeof( line ) - 1;
		memcpy( line, contents + at, copied );
		line[ copied ] = 0;
		++lineNumber;

		ScenarioAction action;
		const ScenarioParseResult result = ScenarioDrill_parseLine( line, &action );
		if (result == SCENARIO_PARSE_OK)
		{
			theScenarioActions.push_back( action );
		}
		else if (result != SCENARIO_PARSE_BLANK)
		{
			DEBUG_LOG(("SCENARIO: %s line %d: %s\n",
								 path.str(), lineNumber, ScenarioDrill_parseResultName( result )));
			++theScenarioActionsFailed;
		}

		at = end + 1;
	}

	delete [] contents;

	std::stable_sort( theScenarioActions.begin(), theScenarioActions.end(), scenarioActionIsEarlier );

	DEBUG_LOG(("SCENARIO: loaded '%s', %d actions, %d lines refused\n",
						 path.str(), (Int)theScenarioActions.size(), theScenarioActionsFailed));
}

// ------------------------------------------------------------------------------------------------
// doing what the file asked for
// ------------------------------------------------------------------------------------------------

/** The file names a seat, the same number -side takes.  ThePlayerList is not that list: it opens
	  with a neutral player and a civilian one, so slot 0 was player 2 in the first two-player run and
	  would be something else in another shape of game.  assignSlotIndices recorded the real mapping
	  when the game started, so ask it rather than carrying an offset around. */
static Player *findPlayerForSlot( Int slot )
{
	if (slot == SCENARIO_CIVILIAN_SLOT)
		return ThePlayerList->findPlayerWithNameKey( NAMEKEY( "PlyrCivilian" ) );

	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		if (ThePlayerList->getSlotIndex( i ) == slot)
			return ThePlayerList->getNthPlayer( i );
	}
	// a shared Player's later seat (co-op, Captain) has no Player of its own: it drives its team's
	return ThePlayerList->getSlotPlayer( slot );
}

static Bool selectorMatches( const AsciiString &selector, const Object *obj )
{
	if (selector == SCENARIO_SELECTOR_ALL)
		return TRUE;

	// "#12,40,77": those object ids (the ids objects reports); a missing or dead one simply matches nothing
	// ponytail: the list is re-read per object, O(objects x ids); parse once into the action if it ever shows in a frame
	if (selector.str()[ 0 ] == SCENARIO_COMMENT_CHAR)
	{
		// digits only and at most nine of them, so every platform reads the same ids (no strtoul: its long differs)
		const char *at = selector.str() + 1;
		for (;;)
		{
			Int id = 0, digits = 0;
			for (; *at >= '0' && *at <= '9'; ++at)
			{
				if (++digits > 9)
					return FALSE;
				id = id * 10 + (*at - '0');
			}
			if (digits == 0)
				return FALSE;
			if ((ObjectID)id == obj->getID())
				return TRUE;
			if (*at != ',')
				return FALSE;
			++at;
		}
	}

	const ThingTemplate *tmpl = obj->getTemplate();
	if (tmpl == NULL)
		return FALSE;

	// "GLAVehicleTechnical*": a Technical spawns as one of its chassis templates, never under its own name
	const Int length = selector.getLength();
	if (length > 1 && selector.getCharAt( length - 1 ) == '*')
		return strncmp( tmpl->getName().str(), selector.str(), length - 1 ) == 0;

	return tmpl->getName() == selector;
}

/** Whether this player owns the object, it matches the selector and it can be given an order at all.
	  An order to "*" is an order to the seat's army: the dozer or worker every side starts with would
	  otherwise walk along into the fight, so a builder only takes an order that names it.  A tally of
	  "*" still counts it. */
static Bool isOrderableMatch( const Player *player, const AsciiString &selector, Object *obj )
{
	if (selector == SCENARIO_SELECTOR_ALL && obj->isKindOf( KINDOF_DOZER ))
		return FALSE;
	return obj->getControllingPlayer() == player && !obj->isEffectivelyDead()
			&& obj->getAIUpdateInterface() != NULL && selectorMatches( selector, obj );
}

/** Everything this player owns that matches the selector and can be given an order at all. */
static Int gatherIntoGroup( Player *player, const AsciiString &selector, AIGroup *group )
{
	Int taken = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (!isOrderableMatch( player, selector, obj ))
			continue;

		group->add( obj );
		++taken;
	}
	return taken;
}

/** Where the action's position is on this map: its own numbers, or a start position plus the offset
	  it gave.  -scenario pins seat i to start i, and start waypoints are numbered from 1. */
static Bool resolveScenarioPosition( const ScenarioAction &action, Coord3D *pos )
{
	pos->x = action.at.x;
	pos->y = action.at.y;

	if (action.atStart != SCENARIO_NO_START)
	{
		AsciiString waypointName;
		waypointName.format( "Player_%d_Start", action.atStart + 1 );
		const Waypoint *start = TheTerrainLogic->getWaypointByName( waypointName );
		if (start == NULL)
		{
			DEBUG_LOG(("SCENARIO: frame %d: this map has no %s\n", action.frame, waypointName.str()));
			return FALSE;
		}
		pos->x += start->getLocation()->x;
		pos->y += start->getLocation()->y;
	}

	pos->z = TheTerrainLogic->getGroundHeight( pos->x, pos->y );
	return TRUE;
}

static Object *findFirstMatching( Player *player, const AsciiString &selector )
{
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead())
			continue;
		if (selectorMatches( selector, obj ))
			return obj;
	}
	return NULL;
}

/** Of the objects the map owns now or owned at an earlier lookup, the living match nearest the
	  point, whoever holds it now.  A skirmish has no PlyrCivilian seat everywhere, and the map's
	  buildings can sit with the neutral player instead, so both count. */
static Object *findNearestCivilian( const AsciiString &selector, const Coord3D *point )
{
	const Player *neutral = ThePlayerList->getNeutralPlayer();
	const Player *civilian = findPlayerForSlot( SCENARIO_CIVILIAN_SLOT );
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		const Player *owner = obj->getControllingPlayer();
		if (owner != NULL && (owner == neutral || owner == civilian))
			theCivilianObjects.insert( obj->getID() );
	}

	Object *nearest = NULL;
	Real best = 0.0f;
	for( std::set<ObjectID>::const_iterator it = theCivilianObjects.begin(); it != theCivilianObjects.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if (obj == NULL || obj->isEffectivelyDead() || !selectorMatches( selector, obj ))
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared( obj, point, FROM_CENTER_2D );
		if (nearest == NULL || distance < best)
		{
			nearest = obj;
			best = distance;
		}
	}
	return nearest;
}

/** The recipe the debug spawn path uses (GameLogic.cpp's unitTimings): a template's onCreate ran in
	  the constructor, but a unit that was never built still has to be told it is finished, or half
	  its modules never start.  The team has to be activated too, or it counts as an empty team.
	  A unit that moves goes down only on a cell its own locomotors could enter, the test the
	  pathfinder puts every destination to: a tank set on a cliff or in the sea is taken away again
	  rather than left to drive out.  Aircraft are not asked: anything on a JetAIUpdate, the Comanche
	  included, is made on its ground-only taxiing set, which would refuse it on every cliff. */
static Object *spawnOne( const ScenarioAction &action, const ThingTemplate *tmpl, Team *team, const Coord3D *pos )
{
	Object *obj = TheThingFactory->newObject( tmpl, team );
	if (obj == NULL)
		return NULL;

	obj->setOrientation( 0 );
	obj->setPosition( pos );

	AIUpdateInterface *ai = obj->getAI();
	if (ai != NULL && ai->getLocomotorSet().getValidSurfaces() != 0 && !obj->isKindOf( KINDOF_AIRCRAFT )
			&& !TheAI->pathfinder()->validMovementPosition( obj->getCrusherLevel() > 0, obj->getLayer(), ai->getLocomotorSet(), pos ))
	{
		static const char *const cellNames[] = { "CLEAR", "WATER", "CLIFF", "RUBBLE", "OBSTACLE",
			"BRIDGE_IMPASSABLE", "IMPASSABLE" };
		// a point off the map has no cell at all
		const PathfindCell *cell = TheAI->pathfinder()->getCell( obj->getLayer(), pos );
		const Int type = cell != NULL ? cell->getType() : -1;
		DEBUG_LOG(("SCENARIO: frame %d spawn slot %d '%s' refused at (%.0f,%.0f): cell type %d (%s), no unit of it could stand there\n",
							 action.frame, action.slot, action.selector.str(), pos->x, pos->y, type,
							 cell != NULL ? cellNames[type] : "OFF_MAP"));
		TheGameLogic->destroyObject( obj );
		return NULL;
	}

	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		CreateModuleInterface *create = (*m)->getCreate();
		if (create == NULL)
			continue;
		create->onBuildComplete();
	}

	// a capture refreshes the bar the same way; without it a spawned superweapon waits for a click
	TheControlBar->markUIDirty();

	team->setActive();
	TheAI->pathfinder()->addObjectToPathfindMap( obj );
	return obj;
}

static Coord3D mapCentre( void )
{
	Region3D extent;
	TheTerrainLogic->getExtent( &extent );
	Coord3D centre;
	centre.x = ( extent.lo.x + extent.hi.x ) * 0.5f;
	centre.y = ( extent.lo.y + extent.hi.y ) * 0.5f;
	centre.z = TheTerrainLogic->getGroundHeight( centre.x, centre.y );
	return centre;
}

/** The frame-time gate's crowd.  Money, the team count and a bigger map all stop near 1500 objects,
	  because population caps and the AI's spending stop there, so this is what gets a match to its
	  target: one unit a frame at most, so the top-up is no burst of its own in the tail it measures,
	  the file's lines taking turns on the frame number so every seat gets its share.  The count and
	  the frame are logic state, so the same seed draws the same crowd.  It starts on the road from the
	  seat's start towards the centre, on the first clear ground from 40% of the way out so it clears
	  the base, and the small offset keeps a jam of them from standing on one point. */
static void runTopups( UnsignedInt now )
{
	if (theScenarioTopups.empty())
		return;
	const ScenarioAction &line = theScenarioTopups[ now % theScenarioTopups.size() ];
	if (TheGameLogic->getObjectCount() >= (UnsignedInt)line.count)
		return;

	AsciiString waypointName;
	waypointName.format( "Player_%d_Start", line.slot + 1 );
	const Waypoint *start = TheTerrainLogic->getWaypointByName( waypointName );
	if (start == NULL)
		return;

	const Coord3D centre = mapCentre();
	Coord3D pos;
	for( Real along = 0.4f; along < 1.0f; along += 0.1f )
	{
		pos.x = start->getLocation()->x + ( centre.x - start->getLocation()->x ) * along + (Real)( now % 7 ) * 30.0f - 90.0f;
		pos.y = start->getLocation()->y + ( centre.y - start->getLocation()->y ) * along + (Real)( now % 11 ) * 30.0f - 150.0f;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
		const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, &pos );
		if (cell != NULL && cell->getType() == PathfindCell::CELL_CLEAR)
			break;
	}

	Object *obj = spawnOne( line, TheThingFactory->findTemplate( line.selector, FALSE ), findPlayerForSlot( line.slot )->getDefaultTeam(), &pos );
	if (obj == NULL)
		return;
	++theScenarioUnitsSpawned;
	obj->getAI()->aiAttackMoveToPosition( &centre, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
}

static Bool executeSpawn( const ScenarioAction &action, Player *player, const Coord3D &centre )
{
	const ThingTemplate *tmpl = TheThingFactory->findTemplate( action.selector, FALSE );
	if (tmpl == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d spawn: no template named '%s'\n",
							 action.frame, action.selector.str()));
		return FALSE;
	}

	Team *team = player->getDefaultTeam();

	// a square-ish block centred on the point the file named, so the author names where the army is
	// rather than where its top left corner is
	Int columns = 1;
	while (columns * columns < action.count)
		++columns;
	const Int rows = (action.count + columns - 1) / columns;
	const Real halfWidth = (columns - 1) * action.spacing * 0.5f;
	const Real halfHeight = (rows - 1) * action.spacing * 0.5f;

	Int made = 0;
	ObjectID firstID = INVALID_ID;	///< the log names it, so -tracemove can follow a spawned unit
	for( Int i = 0; i < action.count; ++i )
	{
		Coord3D pos;
		pos.x = centre.x + (i % columns) * action.spacing - halfWidth;
		pos.y = centre.y + (i / columns) * action.spacing - halfHeight;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );

		// a structure goes only where a player could put it: on flat buildable ground, clear of other
		// buildings.  The check is logic state only; the bibs it lights are client feedback, so off again.
		// A new object reaches the partition cells only on the partition's next update, so that runs
		// first, the way the starting units are placed, or a block of structures stacks on itself
		if (tmpl->isKindOf( KINDOF_STRUCTURE ))
		{
			ThePartitionManager->update();
			const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild( &pos, tmpl, 0.0f,
																					BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
																					NULL, player );
			TheTerrainVisual->removeAllBibs();
			if (code != LBC_OK)
			{
				static const char *const codeNames[] = { "OK", "RESTRICTED_TERRAIN", "NOT_FLAT_ENOUGH",
					"OBJECTS_IN_THE_WAY", "NO_CLEAR_PATH", "SHROUD", "TOO_CLOSE_TO_SUPPLIES", "GENERIC_FAILURE",
					"TOO_CLOSE_TO_ENEMY", "TOO_MANY_DERRICK_DEFENSES" };
				DEBUG_LOG(("SCENARIO: frame %d spawn slot %d '%s' refused at (%.0f,%.0f): LBC_%s, no structure may be built there\n",
									 action.frame, action.slot, action.selector.str(), pos.x, pos.y, codeNames[code]));
				continue;
			}
		}

		Object *obj = spawnOne( action, tmpl, team, &pos );
		if (obj != NULL)
		{
			theScenarioFreshSpawns[ action.slot ].push_back( obj->getID() );
			if (made == 0)
				firstID = obj->getID();
			++made;
		}
	}

	theScenarioUnitsSpawned += made;
	DEBUG_LOG(("SCENARIO: frame %d spawn slot %d '%s' %d of %d at (%.0f,%.0f), first id %d\n",
						 action.frame, action.slot, action.selector.str(),
						 made, action.count, centre.x, centre.y, (Int)firstID));

	return made > 0;
}

/** Particle systems standing on their own, in the same square block spawn lays units out in.  No
	  unit carries an effect that holds more than a few hundred particles, so a scene with a hundred
	  thousand of them cannot be got out of an army; it is asked for here instead.  The systems are
	  client state and draw only on the client's random stream, so they change nothing a CRC sees. */
static Bool executeParticles( const ScenarioAction &action, const Coord3D &centre )
{
	const ParticleSystemTemplate *tmpl = TheParticleSystemManager->findTemplate( action.selector );
	if (tmpl == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d particles: no particle system named '%s'\n",
							 action.frame, action.selector.str()));
		return FALSE;
	}

	Int columns = 1;
	while (columns * columns < action.count)
		++columns;
	const Int rows = (action.count + columns - 1) / columns;
	const Real halfWidth = (columns - 1) * action.spacing * 0.5f;
	const Real halfHeight = (rows - 1) * action.spacing * 0.5f;

	Int made = 0;
	for( Int i = 0; i < action.count; ++i )
	{
		ParticleSystem *system = TheParticleSystemManager->createParticleSystem( tmpl );
		if (system == NULL)
			continue;

		Coord3D pos;
		pos.x = centre.x + (i % columns) * action.spacing - halfWidth;
		pos.y = centre.y + (i / columns) * action.spacing - halfHeight;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
		system->setPosition( &pos );
		++made;
	}

	DEBUG_LOG(("SCENARIO: frame %d particles '%s' %d of %d at (%.0f,%.0f)\n",
						 action.frame, action.selector.str(), made, action.count, centre.x, centre.y));
	return made > 0;
}

/** Watch every unit of this seat that matches the selector as they stand now, and note the frame
	  each one first comes within the radius of the target.  The watch starts on the line's own frame,
	  so a file puts it on the frame of the order it is timing. */
static Bool executeArrive( const ScenarioAction &action, Player *player, const Coord3D &goal )
{
	ScenarioArrival arrival;
	arrival.slot = action.slot;
	arrival.selector = action.selector;
	arrival.goal = goal;
	arrival.radius = action.radius;
	arrival.fromFrame = TheGameLogic->getFrame();

	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (!isOrderableMatch( player, action.selector, obj ))
			continue;

		arrival.ids.push_back( obj->getID() );
		arrival.arrivedOn.push_back( SCENARIO_NOT_ARRIVED );
		arrival.startedAt.push_back( *obj->getPosition() );
		arrival.departedOn.push_back( SCENARIO_NOT_ARRIVED );
		arrival.lastSeenAt.push_back( *obj->getPosition() );
		arrival.stillFor.push_back( 0 );
		arrival.lastFacing.push_back( obj->getOrientation() );
		arrival.turnRun.push_back( 0.0f );
	}
	arrival.swings = 0;
	arrival.drivingFrames = 0;
	arrival.stallsIdle = 0;
	arrival.stallsHeldBack = 0;
	arrival.stallsWaitingForPath = 0;
	arrival.stallsBlocked = 0;
	arrival.stallsOther = 0;
	arrival.longestStall = 0;
	arrival.longestStallID = INVALID_ID;
	arrival.driven = 0.0f;
	arrival.drivenOnRoad = 0.0f;

	DEBUG_LOG(("SCENARIO: frame %d arrive slot %d '%s' x%d within %.0f of (%.0f,%.0f)\n",
						 action.frame, action.slot, action.selector.str(), (Int)arrival.ids.size(),
						 action.radius, goal.x, goal.y));

	if (arrival.ids.empty())
		return FALSE;

	theScenarioArrivals.push_back( arrival );
	return TRUE;
}

static void updateArrivals( UnsignedInt now )
{
	for( std::vector<ScenarioArrival>::iterator it = theScenarioArrivals.begin();
			 it != theScenarioArrivals.end(); ++it )
	{
		const Real radiusSquared = it->radius * it->radius;
		for( size_t i = 0; i < it->ids.size(); ++i )
		{
			if (it->arrivedOn[ i ] != SCENARIO_NOT_ARRIVED)
				continue;

			Object *obj = TheGameLogic->findObjectByID( it->ids[ i ] );
			if (obj == NULL || obj->isEffectivelyDead())
				continue;

			if (it->departedOn[ i ] == SCENARIO_NOT_ARRIVED)
			{
				const Real mx = obj->getPosition()->x - it->startedAt[ i ].x;
				const Real my = obj->getPosition()->y - it->startedAt[ i ].y;
				if (mx * mx + my * my >= SCENARIO_DEPARTED_DISTANCE * SCENARIO_DEPARTED_DISTANCE)
					it->departedOn[ i ] = now;
			}
			else
			{
				const Real sx = obj->getPosition()->x - it->lastSeenAt[ i ].x;
				const Real sy = obj->getPosition()->y - it->lastSeenAt[ i ].y;
				if (sx * sx + sy * sy >= SCENARIO_STILL_DISTANCE * SCENARIO_STILL_DISTANCE)
				{
					it->stillFor[ i ] = 0;
					const Real step = (Real)sqrt( sx * sx + sy * sy );
					it->driven += step;
					if (TheAI->pathfinder()->isOnRoad( obj->getPosition() ))
						it->drivenOnRoad += step;
					++it->drivingFrames;
					const Real turn = normalizeAngle( obj->getOrientation() - it->lastFacing[ i ] );
					Real &run = it->turnRun[ i ];
					if (turn * run < 0.0f)
					{
						if (fabs( run ) >= SCENARIO_SWING_ANGLE)
							++it->swings;
						run = turn;
					}
					else
						run += turn;
				}
				else if (++it->stillFor[ i ] == SCENARIO_STALL_FRAMES)
				{
					const AIUpdateInterface *ai = obj->getAIUpdateInterface();
					if (ai->isIdle())
						++it->stallsIdle;
					else if (ai->isWaitingForPath() && ai->getQueueForPathFrame() != 0)
						++it->stallsHeldBack;
					else if (ai->isWaitingForPath())
						++it->stallsWaitingForPath;
					else if (ai->getNumFramesBlocked() > 0 || ai->isBlockedAndStuck())
						++it->stallsBlocked;
					else
						++it->stallsOther;
				}
				if (it->stillFor[ i ] > it->longestStall)
				{
					it->longestStall = it->stillFor[ i ];
					it->longestStallID = obj->getID();
				}
			}
			it->lastSeenAt[ i ] = *obj->getPosition();
			it->lastFacing[ i ] = obj->getOrientation();

			const Real dx = obj->getPosition()->x - it->goal.x;
			const Real dy = obj->getPosition()->y - it->goal.y;
			if (dx * dx + dy * dy <= radiusSquared)
				it->arrivedOn[ i ] = now;
		}
	}
}

static Real distanceTo2D( const Object *obj, const Coord3D &goal )
{
	const Real dx = obj->getPosition()->x - goal.x;
	const Real dy = obj->getPosition()->y - goal.y;
	return (Real)sqrt( dx * dx + dy * dy );
}

static Bool executeRespond( const ScenarioAction &action, Player *player, const Coord3D &goal )
{
	ScenarioResponse response;
	response.slot = action.slot;
	response.selector = action.selector;
	response.goal = goal;
	response.fromFrame = TheGameLogic->getFrame();
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (!isOrderableMatch( player, action.selector, obj ))
			continue;
		response.ids.push_back( obj->getID() );
		response.startDist.push_back( distanceTo2D( obj, goal ) );
		response.aimOn.push_back( SCENARIO_NOT_ARRIVED );
		response.shotOn.push_back( SCENARIO_NOT_ARRIVED );
		response.closerOn.push_back( SCENARIO_NOT_ARRIVED );
	}
	DEBUG_LOG(("SCENARIO: frame %d respond slot %d '%s' x%d at (%.0f,%.0f)\n",
						 action.frame, action.slot, action.selector.str(), (Int)response.ids.size(), goal.x, goal.y));
	if (response.ids.empty())
		return FALSE;
	theScenarioResponses.push_back( response );
	return TRUE;
}

static void updateResponses( UnsignedInt now )
{
	for( std::vector<ScenarioResponse>::iterator it = theScenarioResponses.begin(); it != theScenarioResponses.end(); ++it )
	{
		for( size_t i = 0; i < it->ids.size(); ++i )
		{
			Object *obj = TheGameLogic->findObjectByID( it->ids[ i ] );
			if (obj == NULL || obj->isEffectivelyDead() || now <= it->fromFrame)
				continue;

			const AIUpdateInterface *ai = obj->getAIUpdateInterface();
			Real gunAngle = 0.0f;
			Real pitch = 0.0f;
			const WhichTurretType tur = ai ? ai->getWhichTurretForCurWeapon() : TURRET_INVALID;
			if (tur != TURRET_INVALID)
				ai->getTurretRotAndPitch( tur, &gunAngle, &pitch );
			const Bool aimed = fabs( normalizeAngle( ThePartitionManager->getRelativeAngle2D( obj, &it->goal ) - gunAngle ) ) <= SCENARIO_RESPOND_AIM;
			if (aimed && it->aimOn[ i ] == SCENARIO_NOT_ARRIVED)
				it->aimOn[ i ] = now;

			const Weapon *weapon = obj->getCurrentWeapon();
			// the tick runs before the objects do, so last frame's shot is the newest one there is to see
			if (aimed && weapon && weapon->getLastShotFrame() + 1 >= now && weapon->getLastShotFrame() > it->fromFrame
					&& it->shotOn[ i ] == SCENARIO_NOT_ARRIVED)
				it->shotOn[ i ] = weapon->getLastShotFrame();

			if (it->closerOn[ i ] == SCENARIO_NOT_ARRIVED && distanceTo2D( obj, it->goal ) <= it->startDist[ i ] - SCENARIO_DEPARTED_DISTANCE)
				it->closerOn[ i ] = now;
		}
	}
}

/** Mean and worst frames from the line to each of the three marks, over the units that reached it. */
static void logResponses( void )
{
	for( std::vector<ScenarioResponse>::const_iterator it = theScenarioResponses.begin(); it != theScenarioResponses.end(); ++it )
	{
		const std::vector<UnsignedInt> *marks[ 3 ] = { &it->aimOn, &it->shotOn, &it->closerOn };
		Int count[ 3 ] = { 0, 0, 0 };
		Real sum[ 3 ] = { 0.0f, 0.0f, 0.0f };
		Int worst[ 3 ] = { 0, 0, 0 };
		for( Int m = 0; m < 3; ++m )
		{
			for( size_t i = 0; i < it->ids.size(); ++i )
			{
				const UnsignedInt on = (*marks[ m ])[ i ];
				if (on == SCENARIO_NOT_ARRIVED)
					continue;
				const Int frames = (Int)(on - it->fromFrame);
				++count[ m ];
				sum[ m ] += (Real)frames;
				worst[ m ] = (frames > worst[ m ]) ? frames : worst[ m ];
			}
		}
		DEBUG_LOG(("HEADLESS RESPOND: slot %d '%s' from frame %d at (%.0f,%.0f), %d units: aimed %d mean %.1f worst %d, fired %d mean %.1f worst %d, closer %d mean %.1f worst %d\n",
							 it->slot, it->selector.str(), it->fromFrame, it->goal.x, it->goal.y, (Int)it->ids.size(),
							 count[ 0 ], count[ 0 ] ? sum[ 0 ] / count[ 0 ] : 0.0f, worst[ 0 ],
							 count[ 1 ], count[ 1 ] ? sum[ 1 ] / count[ 1 ] : 0.0f, worst[ 1 ],
							 count[ 2 ], count[ 2 ] ? sum[ 2 ] / count[ 2 ] : 0.0f, worst[ 2 ]));
	}
}

/** Jitter, for HEADLESS JITTER beside every tally: a hull that turns one way and then back inside
	  JITTER_WINDOW frames, or steps one way and then back, has wiggled once.  A tank driving a bend turns
	  the same way frame after frame and counts nothing; one swinging on the spot or shuffling against a
	  neighbour counts every swing.  Kept for ground vehicles and soldiers, read-only, and only when the
	  file has a tally line. */
struct JitterTrack
{
	Coord3D lastPos;
	Real lastAngle;
	Real lastStepX, lastStepY;
	Real lastTurn;
	UnsignedInt lastStepFrame;
	UnsignedInt lastTurnFrame;
	Int turnFlips;
	Int stepFlips;
	Int turnReported;
	Int stepReported;
	Bool seen;
};
static const UnsignedInt JITTER_WINDOW = 3;				///< frames between two moves for the second to undo the first
static const Real JITTER_TURN = 0.01f;						///< about half a degree: less than this a frame is not a turn
#define JITTER_STEP ((Real)(ConvertRetailPerFrameRate( 0.05f )))	///< and less than this is not a step
static const Int JITTER_UNIT_FLIPS = 10;					///< a unit with this many in one tally window is a jittering one
static std::map<ObjectID, JitterTrack> theJitterTracks;
static Bool theJitterWanted = FALSE;
// and every frame, not only on the tally's: vehicle pairs closer than their two bounding radii, and closer
// than half of that, counted once a frame each, and the closest any two came, since the last tally
static Int theOverlapFrames = 0;
static Int theDeepOverlapFrames = 0;
static Real theClosestPair = 1.0e9f;
// and the degrees turned by vehicles held up by another while they still had somewhere to go: a hull
// rocking on the spot in front of a parked one turns thousands of degrees and goes nowhere
static Real thePivotDegrees = 0.0f;

static void updateJitter( UnsignedInt now )
{
	std::vector<const Object *> hulls;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (!(obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )) || obj->isKindOf( KINDOF_AIRCRAFT ))
			continue;
		if (obj->isEffectivelyDead() || obj->getAIUpdateInterface() == NULL)
			continue;
		if (obj->isKindOf( KINDOF_VEHICLE ) && !obj->isAboveTerrain() && obj->getContainedBy() == NULL)
			hulls.push_back( obj );

		JitterTrack &t = theJitterTracks[ obj->getID() ];
		const Coord3D *pos = obj->getPosition();
		const Real angle = obj->getOrientation();
		if (!t.seen)
		{
			t.seen = TRUE;
			t.lastPos = *pos;
			t.lastAngle = angle;
			t.lastStepX = t.lastStepY = t.lastTurn = 0.0f;
			t.lastStepFrame = t.lastTurnFrame = 0;
			t.turnFlips = t.stepFlips = t.turnReported = t.stepReported = 0;
			continue;
		}

		const Real turn = normalizeAngle( angle - t.lastAngle );
		if (fabs( turn ) > JITTER_TURN)
		{
			if (t.lastTurnFrame != 0 && now - t.lastTurnFrame <= JITTER_WINDOW && turn * t.lastTurn < 0.0f)
				++t.turnFlips;
			t.lastTurn = turn;
			t.lastTurnFrame = now;
		}

		const Real sx = pos->x - t.lastPos.x;
		const Real sy = pos->y - t.lastPos.y;
		if (obj->isKindOf( KINDOF_VEHICLE ) && !obj->getAIUpdateInterface()->isIdle() && obj->getAIUpdateInterface()->getNumFramesBlocked() > 0)
			thePivotDegrees += fabs( turn ) * 180.0f / PI;
		if (sx * sx + sy * sy > JITTER_STEP * JITTER_STEP)
		{
			if (t.lastStepFrame != 0 && now - t.lastStepFrame <= JITTER_WINDOW && sx * t.lastStepX + sy * t.lastStepY < 0.0f)
				++t.stepFlips;
			t.lastStepX = sx;
			t.lastStepY = sy;
			t.lastStepFrame = now;
		}
		t.lastPos = *pos;
		t.lastAngle = angle;
	}

	for (size_t i = 0; i < hulls.size(); ++i)
	{
		for (size_t j = i + 1; j < hulls.size(); ++j)
		{
			const Real dx = hulls[ i ]->getPosition()->x - hulls[ j ]->getPosition()->x;
			const Real dy = hulls[ i ]->getPosition()->y - hulls[ j ]->getPosition()->y;
			const Real d = sqrtf( dx * dx + dy * dy );
			const Real reach = hulls[ i ]->getGeometryInfo().getBoundingCircleRadius() + hulls[ j ]->getGeometryInfo().getBoundingCircleRadius();
			theClosestPair = MIN( theClosestPair, d );
			if (d < reach)
				++theOverlapFrames;
			if (d < 0.5f * reach)
				++theDeepOverlapFrames;
		}
	}
}

/** Statues: a unit with an enemy it could shoot inside its own reach that has neither moved nor fired
	  for STATUE_FRAMES.  Counted once per stop, by what the unit was doing when it reached the mark,
	  and per second for as long as it keeps standing there.  Read-only, and only when the scenario file
	  has a statues line. */
struct StatueTrack
{
	Coord3D lastSeenAt;
	UnsignedInt lastShot;
	Int stillFor;
	Bool counted;
	Bool seen;
};
#define STATUE_FRAMES ((Int)(3 * LOGICFRAMES_PER_GAME_SECOND))
static const Int STATUE_DETAIL_LINES = 40;
static std::map<ObjectID, StatueTrack> theStatueTracks;
static Int theStatueStops = 0;
static Int theStatueInfantryStops = 0;
static Int theStatueSeconds = 0;
static Int theStatueWaiting = 0;
static Int theStatueBlocked = 0;
static Int theStatueNoVictim = 0;
static Int theStatueVictimInRange = 0;
static Int theStatueVictimOutOfRange = 0;
static Int theStatueByState[ NUM_AI_STATES ];

static void updateStatues( UnsignedInt now )
{
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (!(obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )) || obj->isKindOf( KINDOF_AIRCRAFT ))
			continue;
		if (obj->isEffectivelyDead() || obj->getContainedBy() != NULL || obj->isDisabled())
			continue;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const Weapon *weapon = obj->getCurrentWeapon();
		if (ai == NULL || weapon == NULL)
			continue;

		StatueTrack &track = theStatueTracks[ obj->getID() ];
		const Coord3D *pos = obj->getPosition();
		const Real sx = pos->x - track.lastSeenAt.x;
		const Real sy = pos->y - track.lastSeenAt.y;
		const Bool moved = sx * sx + sy * sy >= SCENARIO_STILL_DISTANCE * SCENARIO_STILL_DISTANCE;
		const Bool fired = obj->getLastShotFiredFrame() != track.lastShot;
		track.lastSeenAt = *pos;
		track.lastShot = obj->getLastShotFiredFrame();
		if (!track.seen || moved || fired)
		{
			track.seen = TRUE;
			track.stillFor = 0;
			track.counted = FALSE;
			continue;
		}
		++track.stillFor;
		if (track.stillFor < STATUE_FRAMES || (track.stillFor % LOGICFRAMES_PER_GAME_SECOND) != 0)
			continue;

		PartitionFilterRelationship enemies( obj, PartitionFilterRelationship::ALLOW_ENEMIES );
		PartitionFilterAlive alive;
		PartitionFilterPossibleToAttack attackable( ATTACK_NEW_TARGET, obj, CMD_FROM_AI );
		PartitionFilter *filters[] = { &enemies, &alive, &attackable, NULL };
		Real enemyDist = 0.0f;
		Object *enemy = ThePartitionManager->getClosestObject( obj, weapon->getAttackRange( obj ), FROM_BOUNDINGSPHERE_2D, filters, &enemyDist );
		if (enemy == NULL)
			continue;

		++theStatueSeconds;
		if (track.counted)
			continue;
		track.counted = TRUE;

		++theStatueStops;
		if (obj->isKindOf( KINDOF_INFANTRY ))
			++theStatueInfantryStops;
		const StateID state = ai->getCurrentStateID();
		if (state >= 0 && state < NUM_AI_STATES)
			++theStatueByState[ state ];
		Object *victim = ai->getCurrentVictim();
		if (ai->isWaitingForPath())
			++theStatueWaiting;
		else if (ai->getNumFramesBlocked() > 0 || ai->isBlockedAndStuck())
			++theStatueBlocked;
		else if (victim == NULL)
			++theStatueNoVictim;
		else if (weapon->isWithinAttackRange( obj, victim ))
			++theStatueVictimInRange;
		else
			++theStatueVictimOutOfRange;

		if (theStatueStops <= STATUE_DETAIL_LINES)
		{
			DEBUG_LOG(("STATUE: frame %d id %d '%s' state %d idle %d waiting %d blocked %d victim %d '%s' at %.0f health %.0f, enemy %d '%s' at %.0f, range %.0f, weapon '%s' status %d\n",
								 now, obj->getID(), obj->getTemplate()->getName().str(), (Int)state, ai->isIdle(),
								 ai->isWaitingForPath(), ai->getNumFramesBlocked(),
								 victim ? victim->getID() : 0, victim ? victim->getTemplate()->getName().str() : "",
								 victim ? sqrt( ThePartitionManager->getDistanceSquared( obj, victim, FROM_BOUNDINGSPHERE_2D ) ) : 0.0f,
								 victim ? victim->getBodyModule()->getHealth() : 0.0f,
								 enemy->getID(), enemy->getTemplate()->getName().str(), enemyDist,
								 weapon->getAttackRange( obj ), weapon->getName().str(), (Int)weapon->getStatus()));
		}
	}
}

static void logStatues( void )
{
	DEBUG_LOG(("HEADLESS STATUE: %d stops of %.0f s or more with an enemy in reach and no shot (%d infantry), %d unit-seconds - %d waiting for a path, %d blocked, %d no target, %d target in range, %d target out of range\n",
						 theStatueStops, (Real)STATUE_FRAMES / (Real)LOGICFRAMES_PER_GAME_SECOND, theStatueInfantryStops, theStatueSeconds,
						 theStatueWaiting, theStatueBlocked, theStatueNoVictim, theStatueVictimInRange, theStatueVictimOutOfRange));
	for( Int s = 0; s < NUM_AI_STATES; ++s )
		if (theStatueByState[ s ] > 0)
			DEBUG_LOG(("HEADLESS STATUE STATE: state %d, %d stops\n", s, theStatueByState[ s ]));
}

void ScenarioDrill_logArrivals( void )
{
	logStatues();
	logResponses();
	for( std::vector<ScenarioArrival>::const_iterator it = theScenarioArrivals.begin();
			 it != theScenarioArrivals.end(); ++it )
	{
		Int arrived = 0;
		Int lost = 0;
		UnsignedInt first = SCENARIO_NOT_ARRIVED;
		UnsignedInt last = 0;
		Real arrivalSum = 0.0f;
		for( size_t i = 0; i < it->ids.size(); ++i )
		{
			const UnsignedInt on = it->arrivedOn[ i ];
			if (on != SCENARIO_NOT_ARRIVED)
			{
				++arrived;
				arrivalSum += (Real)(on - it->fromFrame);
				first = (on < first) ? on : first;
				last = (on > last) ? on : last;
				continue;
			}

			Object *obj = TheGameLogic->findObjectByID( it->ids[ i ] );
			if (obj == NULL || obj->isEffectivelyDead())
			{
				++lost;
				continue;
			}
			const AIUpdateInterface *ai = obj->getAIUpdateInterface();
			DEBUG_LOG(("HEADLESS STRAGGLER: '%s' id %d at (%.0f,%.0f), state %d idle %d moving %d waiting %d path %d\n",
								 it->selector.str(), obj->getID(), obj->getPosition()->x, obj->getPosition()->y,
								 ai->getCurrentStateID(), ai->isIdle(), ai->isMoving(), ai->isWaitingForPath(), ai->getPath() != NULL));
		}

		const Int total = (Int)it->ids.size();
		const Int stillOut = total - arrived - lost;

		// how long the last of them stood before it obeyed; the order is only as quick as that
		Int departed = 0;
		UnsignedInt lastDeparture = 0;
		for( size_t i = 0; i < it->ids.size(); ++i )
		{
			if (it->departedOn[ i ] == SCENARIO_NOT_ARRIVED)
				continue;
			++departed;
			lastDeparture = (it->departedOn[ i ] > lastDeparture) ? it->departedOn[ i ] : lastDeparture;
		}
		DEBUG_LOG(("HEADLESS DEPART: slot %d '%s' from frame %d: %d of %d moved %.0f, the last after %d frames (%.1f s)\n",
							 it->slot, it->selector.str(), it->fromFrame, departed, total, SCENARIO_DEPARTED_DISTANCE,
							 departed ? (Int)(lastDeparture - it->fromFrame) : 0,
							 departed ? (Real)(lastDeparture - it->fromFrame) / (Real)LOGICFRAMES_PER_GAME_SECOND : 0.0f));

		DEBUG_LOG(("HEADLESS STALL: slot %d '%s': %d stops of %.0f s or more on the way - %d idle, %d held back, %d waiting for a path, %d blocked, %d with a path and no reason; longest %d frames (%.1f s), unit %d\n",
							 it->slot, it->selector.str(),
							 it->stallsIdle + it->stallsHeldBack + it->stallsWaitingForPath + it->stallsBlocked + it->stallsOther,
							 (Real)SCENARIO_STALL_FRAMES / (Real)LOGICFRAMES_PER_GAME_SECOND,
							 it->stallsIdle, it->stallsHeldBack, it->stallsWaitingForPath, it->stallsBlocked, it->stallsOther,
							 it->longestStall, (Real)it->longestStall / (Real)LOGICFRAMES_PER_GAME_SECOND,
							 (Int)it->longestStallID));

		DEBUG_LOG(("HEADLESS ROAD: slot %d '%s': %.0f driven, %.0f of it on a road (%.1f%%)\n",
							 it->slot, it->selector.str(), it->driven, it->drivenOnRoad,
							 it->driven > 0.0f ? 100.0f * it->drivenOnRoad / it->driven : 0.0f));

		const Real drivingSeconds = (Real)it->drivingFrames / (Real)LOGICFRAMES_PER_GAME_SECOND;
		DEBUG_LOG(("HEADLESS WEAVE: slot %d '%s': %d swings of %.0f degrees or more over %.1f s of driving, %.2f per 10 s\n",
							 it->slot, it->selector.str(), it->swings, SCENARIO_SWING_ANGLE * 180.0f / PI, drivingSeconds,
							 drivingSeconds > 0.0f ? 10.0f * (Real)it->swings / drivingSeconds : 0.0f));

		if (arrived == 0)
		{
			DEBUG_LOG(("HEADLESS ARRIVE: slot %d '%s' from frame %d: none of %d within %.0f of (%.0f,%.0f), %d lost, %d still out\n",
								 it->slot, it->selector.str(), it->fromFrame, total, it->radius, it->goal.x, it->goal.y,
								 lost, stillOut));
			continue;
		}

		DEBUG_LOG(("HEADLESS ARRIVE: slot %d '%s' from frame %d: %d of %d within %.0f of (%.0f,%.0f), first after %d frames, mean %.0f, last after %d frames (%.1f s), %d lost, %d still out\n",
							 it->slot, it->selector.str(), it->fromFrame, arrived, total, it->radius, it->goal.x, it->goal.y,
							 first - it->fromFrame, arrivalSum / (Real)arrived, last - it->fromFrame,
							 (Real)(last - it->fromFrame) / (Real)LOGICFRAMES_PER_GAME_SECOND, lost, stillOut));
	}
}

/** Fire every special power the first matching building of this seat carries, at the position, the
	  way a map script's "fire special power at waypoint" does.  A script fire does not wait for the
	  countdown, so a superweapon spawned a second ago goes off; it still needs power and must not be
	  disabled, which is what the refusal line reports. */
static Bool executePower( const ScenarioAction &action, Player *player, const Coord3D &target )
{
	Object *obj = findFirstMatching( player, action.selector );
	if (obj == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d power: slot %d owns nothing matching '%s'\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	if (obj->isDisabled())
	{
		// the seat's whole grid, since one building that draws more than its plants make is the usual cause
		DEBUG_LOG(("SCENARIO: frame %d power: '%s' is disabled (underpowered %d: seat makes %d, draws %d)\n",
							 action.frame, action.selector.str(), (Int)obj->isDisabledByType( DISABLED_UNDERPOWERED ),
							 player->getEnergy()->getProduction(), player->getEnergy()->getConsumption()));
		return FALSE;
	}

	Int fired = 0;
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		SpecialPowerModuleInterface *power = (*m)->getSpecialPower();
		if (power == NULL)
			continue;
		if (!action.targetSelector.isEmpty() && power->getPowerName() != action.targetSelector)
			continue;
		power->doSpecialPowerAtLocation( &target, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT );
		++fired;
		DEBUG_LOG(("SCENARIO: frame %d power slot %d '%s' %s: logic frame %u, ready on %u\n", action.frame, action.slot,
							 action.selector.str(), power->getPowerName().str(), TheGameLogic->getFrame(), power->getReadyFrame()));
	}

	DEBUG_LOG(("SCENARIO: frame %d power slot %d '%s' fired %d at (%.0f,%.0f)\n",
						 action.frame, action.slot, action.selector.str(), fired, target.x, target.y));
	return fired > 0;
}

/** Queue `count` of the template in the first matching building of this seat, the way a click on
	  its build button would, money and prerequisites checked by the building's own queue.  What a
	  queue refuses is counted and reported, not forced. */
static Bool executeProduce( const ScenarioAction &action, Player *player )
{
	Object *building = findFirstMatching( player, action.selector );
	ProductionUpdateInterface *queue = building ? building->getProductionUpdateInterface() : NULL;
	const ThingTemplate *made = TheThingFactory->findTemplate( action.targetSelector );
	if (queue == NULL || made == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d produce: slot %d has no producing '%s', or '%s' is no template\n",
							 action.frame, action.slot, action.selector.str(), action.targetSelector.str()));
		return FALSE;
	}

	Int queued = 0;
	for (Int each = 0; each < action.count; ++each)
	{
		if (queue->canQueueCreateUnit( made ) == CANMAKE_OK && queue->queueCreateUnit( made, queue->requestUniqueUnitID() ))
			++queued;
	}

	DEBUG_LOG(("SCENARIO: frame %d produce slot %d '%s' queued %d of %d '%s'\n",
						 action.frame, action.slot, action.selector.str(), queued, action.count, action.targetSelector.str()));
	return queued > 0;
}

/** How much of this seat's matching stock is still standing: the count, the health left against the
	  health they started with, and what the living ones cost.  Structures count too, so a fight between
	  an army and a defence reads as money lost on each side. */
static Bool executeTally( const ScenarioAction &action, Player *player )
{
	Int alive = 0;
	Int inside = 0;
	Int selectable = 0;		// what a player could click, box or group (Object::isSelectable): Direct Strike's wave units none
	Real health = 0.0f;
	Real maxHealth = 0.0f;
	Int worth = 0;
	// where a small group stands, for HEADLESS SPREAD: how far apart a mob's members walk and stand
	const Int SPREAD_MAX = 32;
	Coord3D spot[ SPREAD_MAX ];
	Real reach[ SPREAD_MAX ];		// and each one's body, for the pairs standing inside each other
	// and how fast the slowest and the fastest of them are moving: an Angry Mob's men keep one pace
	Real slowest = 1.0e9f;
	Real fastest = 0.0f;
	// and their ranks and the experience behind them: the engine logs no promotion, so a rule that
	// stops veterancy (Direct Strike's) is read here
	Int ranks[ LEVEL_COUNT ] = { 0 };
	Int experience = 0;
	// and how much they have swung and shuffled since the last tally (HEADLESS JITTER)
	Int turnFlips = 0, stepFlips = 0, jitterers = 0, worstFlips = 0;
	ObjectID worstID = INVALID_ID;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead() || !selectorMatches( action.selector, obj ))
			continue;

		++ranks[ obj->getVeterancyLevel() ];
		if (obj->getExperienceTracker())
			experience += obj->getExperienceTracker()->getCurrentExperience();

		if (alive < SPREAD_MAX)
		{
			spot[ alive ] = *obj->getPosition();
			reach[ alive ] = obj->getGeometryInfo().getBoundingCircleRadius();
		}
		const PhysicsBehavior *physics = obj->getPhysics();
		const Real speed = physics ? physics->getVelocityMagnitude() * LOGICFRAMES_PER_GAME_SECOND : 0.0f;
		slowest = MIN( slowest, speed );
		fastest = MAX( fastest, speed );
		++alive;
		if (obj->getContainedBy() != NULL)
			++inside;
		if (obj->isSelectable())
			++selectable;
		health += obj->getBodyModule()->getHealth();
		maxHealth += obj->getBodyModule()->getMaxHealth();
		worth += obj->getTemplate()->friend_getBuildCost();

		// the swings and shuffles since this unit was last tallied
		std::map<ObjectID, JitterTrack>::iterator jt = theJitterTracks.find( obj->getID() );
		if (jt != theJitterTracks.end())
		{
			const Int turns = jt->second.turnFlips - jt->second.turnReported;
			const Int steps = jt->second.stepFlips - jt->second.stepReported;
			jt->second.turnReported = jt->second.turnFlips;
			jt->second.stepReported = jt->second.stepFlips;
			turnFlips += turns;
			stepFlips += steps;
			if (turns + steps >= JITTER_UNIT_FLIPS)
				++jitterers;
			if (turns + steps > worstFlips)
			{
				worstFlips = turns + steps;
				worstID = obj->getID();
			}
		}
	}

	if (theJitterWanted)
	{
		DEBUG_LOG(("HEADLESS JITTER: frame %d slot %d '%s': %d turn reversals, %d step reversals since the last tally, %d units with %d or more, worst %d (unit %d); every vehicle on the map, every frame: %d pair-frames overlapping (%d deep), closest %.1f\n",
							 action.frame, action.slot, action.selector.str(), turnFlips, stepFlips, jitterers, JITTER_UNIT_FLIPS,
							 worstFlips, (Int)worstID, theOverlapFrames, theDeepOverlapFrames, theClosestPair));
		theOverlapFrames = 0;
		theDeepOverlapFrames = 0;
		theClosestPair = 1.0e9f;
		DEBUG_LOG(("HEADLESS PIVOT: frame %d: every vehicle on the map held up by another and not idle turned %.0f degrees since the last tally\n",
							 action.frame, thePivotDegrees));
		thePivotDegrees = 0.0f;
	}
	DEBUG_LOG(("HEADLESS TALLY: frame %d slot %d '%s': %d alive, health %.0f of %.0f, worth %d, %d inside, money %d, %d selectable\n",
						 action.frame, action.slot, action.selector.str(), alive, health, maxHealth, worth, inside,
						 player->getMoney()->countMoney(), selectable));
	DEBUG_LOG(("HEADLESS RANKS: frame %d slot %d '%s': regular %d veteran %d elite %d heroic %d, experience %d\n",
						 action.frame, action.slot, action.selector.str(), ranks[ LEVEL_REGULAR ], ranks[ LEVEL_VETERAN ],
						 ranks[ LEVEL_ELITE ], ranks[ LEVEL_HEROIC ], experience));
	if (alive >= 2 && alive <= SPREAD_MAX)
	{
		// each unit's distance to its nearest neighbour on the ground: the closest pair and the mean
		Real closest = 1.0e9f;
		Real sum = 0.0f;
		Real cx = 0.0f, cy = 0.0f;
		Int overlaps = 0;			// pairs closer than their two bounding radii
		Int deepOverlaps = 0;	// and closer than half of that: one parked inside the other
		for (Int i = 0; i < alive; ++i)
		{
			Real nearest = 1.0e9f;
			for (Int j = 0; j < alive; ++j)
			{
				if (i == j)
					continue;
				const Real dx = spot[ i ].x - spot[ j ].x;
				const Real dy = spot[ i ].y - spot[ j ].y;
				const Real d = sqrtf( dx * dx + dy * dy );
				nearest = MIN( nearest, d );
				if (j > i && d < reach[ i ] + reach[ j ])
				{
					++overlaps;
					if (d < 0.5f * (reach[ i ] + reach[ j ]))
						++deepOverlaps;
				}
			}
			closest = MIN( closest, nearest );
			sum += nearest;
			cx += spot[ i ].x;
			cy += spot[ i ].y;
		}
		// and how far the furthest one has strayed from the middle: a group strung out along a road has
		// close neighbours all the way down the line, so only this number sees it come apart
		cx /= alive;
		cy /= alive;
		Real widest = 0.0f;
		for (Int i = 0; i < alive; ++i)
		{
			const Real dx = spot[ i ].x - cx;
			const Real dy = spot[ i ].y - cy;
			widest = MAX( widest, sqrtf( dx * dx + dy * dy ) );
		}
		DEBUG_LOG(("HEADLESS SPREAD: frame %d slot %d '%s': %d units around (%.0f,%.0f), nearest neighbour closest %.1f mean %.1f, widest %.1f, speed %.1f to %.1f a second, %d pairs overlapping (%d deep)\n",
							 action.frame, action.slot, action.selector.str(), alive, cx, cy, closest, sum / alive, widest, slowest, fastest,
							 overlaps, deepOverlaps));
		if (action.radius > 0.0f)
			DEBUG_LOG(("HEADLESS EXPECT: %s: frame %d slot %d '%s': widest %.1f, wanted at most %.0f\n",
								 widest <= action.radius ? "PASS" : "FAIL",
								 action.frame, action.slot, action.selector.str(), widest, action.radius));
	}
	if (action.count >= 0 && action.name == "inside")
		DEBUG_LOG(("HEADLESS EXPECT: %s: frame %d slot %d '%s': %d inside, wanted %d\n",
							 inside == action.count ? "PASS" : "FAIL",
							 action.frame, action.slot, action.selector.str(), inside, action.count));
	else if (action.count >= 0)
		DEBUG_LOG(("HEADLESS EXPECT: %s: frame %d slot %d '%s': %d alive, wanted %d\n",
							 alive == action.count ? "PASS" : "FAIL",
							 action.frame, action.slot, action.selector.str(), alive, action.count));
	return TRUE;
}

/** A shift click: the order goes onto the seat's order queue the way it would arrive over the network
	  with MSG_QUEUE_NEXT_ORDER in front of it, carrying the arguments the command translator gives it.
	  The group is destroyed here on every path, by the queue when it takes the order. */
static Bool executeShiftOrder( const ScenarioAction &action, Player *player, const Coord3D &dest,
															 AIGroup *group, Int taken )
{
	GameMessage::Type type = GameMessage::MSG_DO_GUARD_POSITION;
	const char *verb = "shiftguard";
	if (action.action == SCENARIO_ACTION_SHIFTMOVE)
	{
		type = GameMessage::MSG_DO_MOVETO;
		verb = "shiftmove";
	}
	else if (action.action == SCENARIO_ACTION_SHIFTATTACKMOVE)
	{
		type = GameMessage::MSG_DO_ATTACKMOVETO;
		verb = "shiftattackmove";
	}
	else if (action.action == SCENARIO_ACTION_SHIFTATTACK)
	{
		type = GameMessage::MSG_DO_ATTACK_OBJECT;
		verb = "shiftattack";
	}
	else if (action.action == SCENARIO_ACTION_SHIFTPOWER)
	{
		type = GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT;
		verb = "shiftpower";
	}

	GameMessage *msg = newInstance( GameMessage )( type );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );

	if (action.action == SCENARIO_ACTION_SHIFTATTACK || action.action == SCENARIO_ACTION_SHIFTPOWER)
	{
		Player *targetPlayer = findPlayerForSlot( action.targetSlot );
		Object *target = (targetPlayer != NULL) ? findFirstMatching( targetPlayer, action.targetSelector ) : NULL;
		const SpecialPowerTemplate *power = (action.action == SCENARIO_ACTION_SHIFTPOWER)
																				? TheSpecialPowerStore->findSpecialPowerTemplate( action.name ) : NULL;
		if (target == NULL || (action.action == SCENARIO_ACTION_SHIFTPOWER && power == NULL))
		{
			DEBUG_LOG(("SCENARIO: frame %d %s: slot %d owns nothing matching '%s', or there is no power '%s'\n",
								 action.frame, verb, action.targetSlot, action.targetSelector.str(), action.name.str()));
			msg->deleteInstance();
			TheAI->destroyGroup( group );
			return FALSE;
		}

		if (power != NULL)
			msg->appendIntegerArgument( power->getID() );
		msg->appendObjectIDArgument( target->getID() );
		if (power != NULL)
		{
			msg->appendIntegerArgument( 0 );						// the button's options, which a capture never reads
			msg->appendObjectIDArgument( INVALID_ID );	// fired by the selection, as off the command bar
		}
	}
	else
	{
		msg->appendLocationArgument( dest );
		if (type == GameMessage::MSG_DO_ATTACKMOVETO)
			msg->appendBooleanArgument( FALSE );
		if (type == GameMessage::MSG_DO_GUARD_POSITION)
		{
			msg->appendIntegerArgument( GUARDMODE_GUARD_WITHOUT_PURSUIT );
			if (action.radius > 0.0f)
				msg->appendRealArgument( action.radius );
		}
	}

	player->getOrderQueue()->setNextOrderMode( ORDER_QUEUE_APPEND, player->getActiveSeat() );
	player->getOrderQueue()->takeMessage( msg, group, player );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d %s slot %d '%s' x%d\n",
						 action.frame, verb, action.slot, action.selector.str(), taken));
	return TRUE;
}

/** Shift on an object upgrade button, once for every unit that matches: the two messages the command
	  bar sends, handed to the dispatcher the way they arrive.  An upgrade names the unit that buys it, so
	  unlike the other shift verbs this one needs nothing selected - and the buyer can be a building,
	  which takes no orders: a barracks researching Capture Building is a shift-click on its button too. */
static Bool executeShiftUpgrade( const ScenarioAction &action, Player *player )
{
	std::vector<ObjectID> buyers;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() == player && !obj->isEffectivelyDead() && selectorMatches( action.selector, obj ))
			buyers.push_back( obj->getID() );
	}
	const Int taken = (Int)buyers.size();
	if (taken == 0)
	{
		DEBUG_LOG(("SCENARIO: frame %d: slot %d owns nothing matching '%s'\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade( action.name );
	if (upgrade == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d shiftupgrade: there is no upgrade '%s'\n", action.frame, action.name.str()));
		return FALSE;
	}

	for (std::vector<ObjectID>::const_iterator it = buyers.begin(); it != buyers.end(); ++it)
	{
		GameMessage *prefix = newInstance( GameMessage )( GameMessage::MSG_QUEUE_NEXT_ORDER );
		prefix->friend_setPlayerIndex( player->getPlayerIndex() );
		prefix->appendIntegerArgument( ORDER_QUEUE_APPEND );
		TheGameLogic->logicMessageDispatcher( prefix, NULL );
		prefix->deleteInstance();

		GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_QUEUE_UPGRADE );
		msg->friend_setPlayerIndex( player->getPlayerIndex() );
		msg->appendObjectIDArgument( *it );
		msg->appendIntegerArgument( upgrade->getUpgradeNameKey() );
		TheGameLogic->logicMessageDispatcher( msg, NULL );
		msg->deleteInstance();
	}

	DEBUG_LOG(("SCENARIO: frame %d shiftupgrade slot %d '%s' x%d '%s'\n",
						 action.frame, action.slot, action.selector.str(), taken, action.name.str()));
	return TRUE;
}

/** The stance key: MSG_SET_STANCE handed to the dispatcher with the matching units as the selection,
	  which is how it arrives from a player.  The dispatcher destroys the group. */
static Bool executeStance( const ScenarioAction &action, Player *player, AIGroup *group, Int taken )
{
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_SET_STANCE );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendIntegerArgument( action.name == "aggressive" ? 1 : 0 );
	TheGameLogic->logicMessageDispatcher( msg, group );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d stance slot %d '%s' x%d %s\n",
						 action.frame, action.slot, action.selector.str(), taken, action.name.str()));
	return TRUE;
}

/** The attack key armed and a left click on one enemy: MSG_DO_FORCE_ATTACK_OBJECT handed to the
	  dispatcher with the matching units as the selection.  The client only sends it when one of them can
	  shoot the target, so a seat that could not is refused here the same way rather than ordered. */
static Bool executeForceAttack( const ScenarioAction &action, Player *player, AIGroup *group, Int taken )
{
	Player *targetPlayer = findPlayerForSlot( action.targetSlot );
	Object *target = (targetPlayer != NULL) ? findFirstMatching( targetPlayer, action.targetSelector ) : NULL;

	/* With a weapon slot, a FIRE_WEAPON button with NEED_TARGET_ENEMY_OBJECT clicked on the target, as
		 GUICommandTranslator sends it: MSG_DO_WEAPON_AT_OBJECT, which locks that slot until the attack is
		 done.  Jarmen Kell's vehicle snipe is one; the attack key alone fires his rifle. */
	if (action.name.isNotEmpty())
	{
		if (target == NULL)
		{
			DEBUG_LOG(("SCENARIO: frame %d forceattack %s: slot %d has no '%s'\n",
								 action.frame, action.name.str(), action.targetSlot, action.targetSelector.str()));
			TheAI->destroyGroup( group );
			return FALSE;
		}
		const WeaponSlotType weaponSlot = (action.name == "primary") ? PRIMARY_WEAPON
																		: (action.name == "secondary") ? SECONDARY_WEAPON : TERTIARY_WEAPON;
		GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DO_WEAPON_AT_OBJECT );
		msg->friend_setPlayerIndex( player->getPlayerIndex() );
		msg->appendIntegerArgument( weaponSlot );
		msg->appendObjectIDArgument( target->getID() );
		msg->appendIntegerArgument( 0x7fffffff );		// CommandButton's MaxShotsToFire when the INI says none
		TheGameLogic->logicMessageDispatcher( msg, group );
		msg->deleteInstance();
		DEBUG_LOG(("SCENARIO: frame %d forceattack slot %d '%s' x%d %s -> slot %d '%s' %d\n",
							 action.frame, action.slot, action.selector.str(), taken, action.name.str(), action.targetSlot,
							 action.targetSelector.str(), target->getID()));
		return TRUE;
	}

	Bool canShoot = FALSE;
	const VecObjectID ids = group->getAllIDs();
	for( VecObjectID::const_iterator it = ids.begin(); target != NULL && it != ids.end(); ++it )
	{
		const Object *obj = TheGameLogic->findObjectByID( *it );
		const CanAttackResult result = obj->isAbleToAttack()
																	 ? obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET_FORCED, target, CMD_FROM_PLAYER )
																	 : ATTACKRESULT_NOT_POSSIBLE;
		canShoot = canShoot || result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
	}
	if (!canShoot)
	{
		DEBUG_LOG(("SCENARIO: frame %d forceattack: none of slot %d '%s' x%d can shoot slot %d '%s'; the click sends nothing\n",
							 action.frame, action.slot, action.selector.str(), taken, action.targetSlot, action.targetSelector.str()));
		TheAI->destroyGroup( group );
		return FALSE;
	}

	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DO_FORCE_ATTACK_OBJECT );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendObjectIDArgument( target->getID() );
	TheGameLogic->logicMessageDispatcher( msg, group );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d forceattack slot %d '%s' x%d -> slot %d '%s'\n",
						 action.frame, action.slot, action.selector.str(), taken, action.targetSlot, action.targetSelector.str()));
	return TRUE;
}

/** A player's click on a building or transport with the matching units selected: MSG_ENTER handed to
	  the dispatcher, so the order carries CMD_FROM_PLAYER and meets the checks a human's does, where
	  enter is a script's order. */
static Bool executeClickEnter( const ScenarioAction &action, Player *player, AIGroup *group, Int taken )
{
	Object *target = NULL;
	if (action.targetSlot == SCENARIO_CIVILIAN_SLOT)
	{
		Coord3D center;
		group->getCenter( &center );
		target = findNearestCivilian( action.targetSelector, &center );
	}
	else
	{
		Player *targetPlayer = findPlayerForSlot( action.targetSlot );
		target = (targetPlayer != NULL) ? findFirstMatching( targetPlayer, action.targetSelector ) : NULL;
	}
	if (target == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d clickenter: slot %d owns nothing matching '%s'\n",
							 action.frame, action.targetSlot, action.targetSelector.str()));
		TheAI->destroyGroup( group );
		return FALSE;
	}

	// fetch: the transport is the group and the unit it goes for the target (CommandXlat's boardIntoContainer)
	const Bool isFetch = action.name.isNotEmpty();
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_ENTER );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendObjectIDArgument( isFetch ? target->getID() : INVALID_ID );		// the selection, as the click sends it
	msg->appendObjectIDArgument( isFetch ? group->getAllIDs().front() : target->getID() );
	if (isFetch)
		msg->appendBooleanArgument( TRUE );
	if (action.name == SCENARIO_SHIFTFETCH)
		player->getOrderQueue()->setNextOrderMode( ORDER_QUEUE_APPEND, player->getActiveSeat() );
	// a named group skips the dispatcher's own look at the shift queue, which a click gets
	if (!player->getOrderQueue()->takeMessage( msg, group, player ))
		TheGameLogic->logicMessageDispatcher( msg, group );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d clickenter %s slot %d '%s' x%d -> slot %d '%s' %d\n",
						 action.frame, action.name.str(), action.slot, action.selector.str(), taken, action.targetSlot,
						 action.targetSelector.str(), target->getID()));
	return TRUE;
}

/** A player's click with the seat's first matching factory selected on a building or transport
	  (issue #299): one MSG_SET_RALLY_POINT with the target's id after its position, as CommandXlat
	  sends it.  Run before any group is built, as produce is: the order groups take no structures. */
static Bool executeClickRally( const ScenarioAction &action, Player *player )
{
	Object *factory = findFirstMatching( player, action.selector );
	Object *target = NULL;
	if (factory != NULL && action.targetSlot == SCENARIO_CIVILIAN_SLOT)
		target = findNearestCivilian( action.targetSelector, factory->getPosition() );
	else if (factory != NULL)
	{
		Player *targetPlayer = findPlayerForSlot( action.targetSlot );
		target = (targetPlayer != NULL) ? findFirstMatching( targetPlayer, action.targetSelector ) : NULL;
	}
	if (factory == NULL || target == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d clickrally: no '%s' of slot %d or no '%s' of slot %d\n",
							 action.frame, action.selector.str(), action.slot, action.targetSelector.str(), action.targetSlot));
		return FALSE;
	}

	// the building selected, as the click has it; the dispatcher destroys the group
	AIGroup *selected = TheAI->createGroup();
	selected->add( factory );
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_SET_RALLY_POINT );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendObjectIDArgument( factory->getID() );
	msg->appendLocationArgument( *target->getPosition() );
	msg->appendObjectIDArgument( target->getID() );
	TheGameLogic->logicMessageDispatcher( msg, selected );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d clickrally slot %d '%s' %d -> slot %d '%s' %d\n",
						 action.frame, action.slot, action.selector.str(), factory->getID(), action.targetSlot,
						 action.targetSelector.str(), target->getID()));
	return TRUE;
}

/** A FIRE_WEAPON button with NEED_TARGET_POS, clicked on the ground (the Comanche's rocket pods): the
	  arguments GUICommandTranslator gives MSG_DO_WEAPON_AT_LOCATION, the button's default shot count and
	  nothing under the cursor, handed to the dispatcher with the matching units as the selection.  The
	  dispatcher destroys the group. */
static Bool executeWeaponAt( const ScenarioAction &action, Player *player, const Coord3D &dest, AIGroup *group, Int taken )
{
	const WeaponSlotType weaponSlot = (action.name == "primary") ? PRIMARY_WEAPON
																	: (action.name == "secondary") ? SECONDARY_WEAPON : TERTIARY_WEAPON;
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DO_WEAPON_AT_LOCATION );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendIntegerArgument( weaponSlot );
	msg->appendLocationArgument( dest );
	msg->appendIntegerArgument( 0x7fffffff );		// CommandButton's MaxShotsToFire when the INI says none
	msg->appendObjectIDArgument( INVALID_ID );
	TheGameLogic->logicMessageDispatcher( msg, group );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d weaponat slot %d '%s' x%d %s at (%.0f,%.0f)\n",
						 action.frame, action.slot, action.selector.str(), taken, action.name.str(), dest.x, dest.y));
	return TRUE;
}

/** A SWITCH_WEAPON button (the Nuke Cannon's Neutron Shells): MSG_SWITCH_WEAPONS with the slot, handed
	  to the dispatcher with the matching units as the selection.  The log line counts the units whose
	  current weapon is that slot afterwards, so a switch the logic refused reads as 0.  The dispatcher
	  destroys the group, so the units are counted from the player's objects. */
static Bool executeSwitchWeapon( const ScenarioAction &action, Player *player, AIGroup *group, Int taken )
{
	const WeaponSlotType weaponSlot = (action.name == "primary") ? PRIMARY_WEAPON
																	: (action.name == "secondary") ? SECONDARY_WEAPON : TERTIARY_WEAPON;
	std::vector<ObjectID> members;
	const VecObjectID &ids = group->getAllIDs();
	members.assign( ids.begin(), ids.end() );

	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_SWITCH_WEAPONS );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendIntegerArgument( weaponSlot );
	TheGameLogic->logicMessageDispatcher( msg, group );
	msg->deleteInstance();

	Int switched = 0;
	for (std::vector<ObjectID>::const_iterator it = members.begin(); it != members.end(); ++it)
	{
		const Object *obj = TheGameLogic->findObjectByID( *it );
		if (obj && obj->getCurrentWeapon() && obj->getCurrentWeapon()->getWeaponSlot() == weaponSlot)
			++switched;
	}

	DEBUG_LOG(("SCENARIO: frame %d switchweapon slot %d '%s' x%d %s: %d on that weapon\n",
						 action.frame, action.slot, action.selector.str(), taken, action.name.str(), switched));
	return TRUE;
}

/** The rank tree's button: the player is raised to the rank the science asks for and given the points
	  it costs, and then MSG_PURCHASE_SCIENCE goes to the dispatcher as the control bar sends it, so the
	  purchase itself is the one a click makes. */
static Bool executePurchase( const ScenarioAction &action, Player *player )
{
	const ScienceType science = TheScienceStore->getScienceFromInternalName( action.selector );
	if (science == SCIENCE_INVALID)
	{
		DEBUG_LOG(("SCENARIO: frame %d purchase: there is no science '%s'\n", action.frame, action.selector.str()));
		return FALSE;
	}

	// setRankLevel says no at the top rank, which a mod's own table may put lower
	while (!TheScienceStore->playerHasPrereqsForScience( player, science ) && player->setRankLevel( player->getRankLevel() + 1 ))
		;
	const Int cost = TheScienceStore->getSciencePurchaseCost( science );
	if (player->getSciencePurchasePoints() < cost)
		player->addSciencePurchasePoints( cost - player->getSciencePurchasePoints() );

	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_PURCHASE_SCIENCE );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendIntegerArgument( TheScienceStore->getScienceMessageID( science ) );
	TheGameLogic->logicMessageDispatcher( msg, NULL );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d purchase slot %d '%s' rank %d: %s\n", action.frame, action.slot,
						 action.selector.str(), player->getRankLevel(), player->hasScience( science ) ? "bought" : "refused"));
	return player->hasScience( science );
}

void ScenarioDrill_watchLaneMarch( Int slot, const AsciiString &label, AIGroup *group, Real dx )
{
	ScenarioLaneMarch march;
	march.slot = slot;
	march.selector = label;
	march.fromFrame = TheGameLogic->getFrame();
	march.reports = 0;

	Real fastest = 0.0f;
	const VecObjectID &ids = group->getAllIDs();
	for (size_t i = 0; i < ids.size(); ++i)
	{
		const Object *obj = TheGameLogic->findObjectByID( ids[ i ] );
		const AIUpdateInterface *ai = obj != NULL ? obj->getAI() : NULL;
		if (ai == NULL)
			continue;
		march.ids.push_back( ids[ i ] );
		march.laneY.push_back( obj->getPosition()->y );
		if (ai->getCurLocomotorSpeed() > fastest)
			fastest = ai->getCurLocomotorSpeed();
	}
	theScenarioLaneMarches.push_back( march );

	// out of the log line: getSpeed recomputes a dirty group, which is CRC'd state, and a build
	// without logging must do the same as one with it
	const Real speed = group->getSpeed();
	DEBUG_LOG(("LANEMARCH: frame %u slot %d '%s' x%d by %.0f along x, speed %.2f a frame (fastest member %.2f)\n",
						 march.fromFrame, slot, label.str(), (Int)march.ids.size(), dx, speed, fastest));
}

/** lanemarch: the seat's newest wave walks the lane, each unit straight along its own y to dx further
	  on, fighting what it meets, and none faster than the slowest (AIGroup::groupLaneMarch). */
static Bool executeLaneMarch( const ScenarioAction &action, Player *player )
{
	std::vector<ObjectID> &fresh = theScenarioFreshSpawns[ action.slot ];
	std::vector<ObjectID> untaken;
	AIGroup *group = TheAI->createGroup();
	for (size_t i = 0; i < fresh.size(); ++i)
	{
		Object *obj = TheGameLogic->findObjectByID( fresh[ i ] );
		if (obj == NULL || obj->isEffectivelyDead())
			continue;
		if (isOrderableMatch( player, action.selector, obj ))
			group->add( obj );
		else
			untaken.push_back( fresh[ i ] );
	}
	fresh.swap( untaken );

	if (group->isEmpty())
	{
		TheAI->destroyGroup( group );
		DEBUG_LOG(("SCENARIO: frame %d lanemarch: slot %d spawned nothing matching '%s' since its last lanemarch\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	group->groupLaneMarch( action.at.x, SCENARIO_ATTACK_SHOTS, CMD_FROM_SCRIPT );
	ScenarioDrill_watchLaneMarch( action.slot, action.selector, group, action.at.x );
	return TRUE;
}

/** Every SCENARIO_LANEMARCH_REPORT_FRAMES, where each lanemarch wave is: how many stand, the x of its
	  rearmost and its foremost, and how far the worst of them has strayed off the y it was sent along.
	  A depth that holds says nobody outran the slowest; a small drift says each kept its own line. */
static void updateLaneMarches( UnsignedInt now )
{
	for (size_t m = 0; m < theScenarioLaneMarches.size(); ++m)
	{
		ScenarioLaneMarch &march = theScenarioLaneMarches[ m ];
		if (march.reports >= SCENARIO_LANEMARCH_MAX_REPORTS || now <= march.fromFrame
				|| (now - march.fromFrame) % SCENARIO_LANEMARCH_REPORT_FRAMES != 0)
			continue;

		Int alive = 0;
		Real minX = 0.0f, maxX = 0.0f, drift = 0.0f;
		for (size_t i = 0; i < march.ids.size(); ++i)
		{
			const Object *obj = TheGameLogic->findObjectByID( march.ids[ i ] );
			if (obj == NULL || obj->isEffectivelyDead())
				continue;
			const Coord3D *pos = obj->getPosition();
			if (alive == 0 || pos->x < minX)
				minX = pos->x;
			if (alive == 0 || pos->x > maxX)
				maxX = pos->x;
			const Real off = (Real)fabs( pos->y - march.laneY[ i ] );
			if (off > drift)
				drift = off;
			++alive;
		}
		if (alive == 0)
		{
			march.reports = SCENARIO_LANEMARCH_MAX_REPORTS;
			continue;
		}

		++march.reports;
		DEBUG_LOG(("HEADLESS LANEMARCH: frame %u (+%u) slot %d '%s' from %u: %d of %d alive, x %.0f..%.0f depth %.0f, worst y drift %.0f\n",
							 now, now - march.fromFrame, march.slot, march.selector.str(), march.fromFrame,
							 alive, (Int)march.ids.size(), minX, maxX, maxX - minX, drift));
	}
}

/** health's work on one object: the rank first, since a rank's health bonus moves the maximum the
	  share is taken of, then the share. */
static void setScenarioHealth( const ScenarioAction &action, Object *obj )
{
	BodyModuleInterface *body = obj->getBodyModule();
	if (body == NULL)
		return;
	if (action.targetSlot >= 0 && obj->getExperienceTracker())
		obj->getExperienceTracker()->setVeterancyLevel( (VeterancyLevel)action.targetSlot, FALSE );
	body->internalChangeHealth( body->getMaxHealth() * action.count / 100.0f - body->getHealth() );
	DEBUG_LOG(("SCENARIO: frame %d health slot %d '%s' %d rank %d: %.0f of %.0f\n", action.frame, action.slot,
						 obj->getTemplate()->getName().str(), obj->getID(), (Int)obj->getVeterancyLevel(), body->getHealth(), body->getMaxHealth()));
}

/** health on what takes no order (a Command Center, a wall: no AI, so no group can hold it), set here
	  before the group is gathered.  TRUE when nothing that does take orders matches, so no group is
	  made: a match with orderable units makes the same group it always did. */
static Bool setHealthOfStructures( const ScenarioAction &action, Player *player, Int *set )
{
	Bool orderable = FALSE;
	*set = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead() || !selectorMatches( action.selector, obj ))
			continue;
		if (obj->getAIUpdateInterface() != NULL)
		{
			orderable = TRUE;
			continue;
		}
		setScenarioHealth( action, obj );
		++*set;
	}
	return !orderable;
}

static Bool executeOrder( const ScenarioAction &action, Player *player, const Coord3D &dest )
{
	if (action.action == SCENARIO_ACTION_SHIFTUPGRADE)
		return executeShiftUpgrade( action, player );
	Int structures = 0;
	if (action.action == SCENARIO_ACTION_HEALTH && setHealthOfStructures( action, player, &structures ))
	{
		if (structures == 0)
			DEBUG_LOG(("SCENARIO: frame %d: slot %d owns nothing matching '%s'\n", action.frame, action.slot, action.selector.str()));
		return structures > 0;
	}

	AIGroup *group = TheAI->createGroup();
	const Int taken = gatherIntoGroup( player, action.selector, group );
	if (taken == 0)
	{
		TheAI->destroyGroup( group );
		DEBUG_LOG(("SCENARIO: frame %d: slot %d owns nothing matching '%s'\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	Bool ordered = TRUE;
	switch (action.action)
	{
		case SCENARIO_ACTION_MOVE:
		case SCENARIO_ACTION_PLAYERMOVE:
		case SCENARIO_ACTION_ATTACKMOVE:
		case SCENARIO_ACTION_PLAYERATTACKMOVE:
		{
			// A player's move takes a different branch of groupMoveToPosition (every member gathers on
			// the clicked point), so a script order cannot stand in for a right click.  The same goes
			// for an attack move, which only a player's or a computer's takes through the tunnels.
			const Bool attacks = action.action == SCENARIO_ACTION_ATTACKMOVE || action.action == SCENARIO_ACTION_PLAYERATTACKMOVE;
			if (action.action == SCENARIO_ACTION_MOVE)
				group->groupMoveToPosition( &dest, FALSE, CMD_FROM_SCRIPT );
			else if (action.action == SCENARIO_ACTION_PLAYERMOVE)
				group->groupMoveToPosition( &dest, FALSE, CMD_FROM_PLAYER );
			else if (action.action == SCENARIO_ACTION_PLAYERATTACKMOVE)
				group->groupAttackMoveToPosition( &dest, SCENARIO_ATTACK_SHOTS, CMD_FROM_PLAYER );
			else
				group->groupAttackMoveToPosition( &dest, SCENARIO_ATTACK_SHOTS, CMD_FROM_SCRIPT );

			DEBUG_LOG(("SCENARIO: frame %d %s slot %d '%s' x%d to (%.0f,%.0f)\n",
								 action.frame,
								 attacks ? "attackmove" : "move",
								 action.slot, action.selector.str(), taken, dest.x, dest.y));
			break;
		}

		case SCENARIO_ACTION_ATTACK:
		case SCENARIO_ACTION_ENTER:
		case SCENARIO_ACTION_RESUME:
		case SCENARIO_ACTION_DOCK:
		case SCENARIO_ACTION_GUARD:
		{
			const char *verb = (action.action == SCENARIO_ACTION_ATTACK) ? "attack"
											 : (action.action == SCENARIO_ACTION_DOCK) ? "dock"
											 : (action.action == SCENARIO_ACTION_GUARD) ? "guard"
											 : (action.action == SCENARIO_ACTION_RESUME) ? "resume" : "enter";
			Object *target = NULL;
			if (action.targetSlot == SCENARIO_CIVILIAN_SLOT)
			{
				Coord3D center;
				group->getCenter( &center );
				target = findNearestCivilian( action.targetSelector, &center );
			}
			else
			{
				Player *targetPlayer = findPlayerForSlot( action.targetSlot );
				target = (targetPlayer != NULL) ? findFirstMatching( targetPlayer, action.targetSelector ) : NULL;
			}
			if (target == NULL)
			{
				DEBUG_LOG(("SCENARIO: frame %d %s: slot %d owns nothing matching '%s'\n",
									 action.frame, verb, action.targetSlot, action.targetSelector.str()));
				ordered = FALSE;
				break;
			}

			if (action.action == SCENARIO_ACTION_ATTACK)
				group->groupAttackObject( target, SCENARIO_ATTACK_SHOTS, CMD_FROM_SCRIPT );
			else if (action.action == SCENARIO_ACTION_DOCK)
				group->groupDock( target, CMD_FROM_SCRIPT );
			else if (action.action == SCENARIO_ACTION_GUARD)
				group->groupGuardObject( target, GUARDMODE_NORMAL, CMD_FROM_SCRIPT );
			else if (action.action == SCENARIO_ACTION_RESUME)
				group->groupResumeConstruction( target, CMD_FROM_PLAYER );
			else
				group->groupEnter( target, CMD_FROM_SCRIPT );

			DEBUG_LOG(("SCENARIO: frame %d %s slot %d '%s' x%d -> slot %d '%s'\n",
								 action.frame, verb, action.slot, action.selector.str(), taken,
								 action.targetSlot, action.targetSelector.str()));
			break;
		}

		case SCENARIO_ACTION_SHIFTMOVE:
		case SCENARIO_ACTION_SHIFTATTACKMOVE:
		case SCENARIO_ACTION_SHIFTATTACK:
		case SCENARIO_ACTION_SHIFTGUARD:
		case SCENARIO_ACTION_SHIFTPOWER:
			return executeShiftOrder( action, player, dest, group, taken );		// the group is gone either way

		case SCENARIO_ACTION_STANCE:
			return executeStance( action, player, group, taken );		// the dispatcher destroys the group

		case SCENARIO_ACTION_FORCEATTACK:
			return executeForceAttack( action, player, group, taken );		// so does this, or it does itself

		case SCENARIO_ACTION_CLICKENTER:
			return executeClickEnter( action, player, group, taken );		// the dispatcher again


		case SCENARIO_ACTION_WEAPONAT:
			return executeWeaponAt( action, player, dest, group, taken );		// the dispatcher again

		case SCENARIO_ACTION_SWITCHWEAPON:
			return executeSwitchWeapon( action, player, group, taken );		// the dispatcher again

		case SCENARIO_ACTION_AUTOGARRISON:
		case SCENARIO_ACTION_AUTOREPAIR:
		{
			// the key's message, through the dispatcher, which destroys the group
			GameMessage *msg = newInstance( GameMessage )( action.action == SCENARIO_ACTION_AUTOGARRISON ? GameMessage::MSG_DO_AUTO_GARRISON : GameMessage::MSG_DO_AUTO_REPAIR );
			msg->friend_setPlayerIndex( player->getPlayerIndex() );
			TheGameLogic->logicMessageDispatcher( msg, group );
			msg->deleteInstance();
			DEBUG_LOG(("SCENARIO: frame %d %s slot %d '%s' x%d\n", action.frame,
								 action.action == SCENARIO_ACTION_AUTOGARRISON ? "autogarrison" : "autorepair",
								 action.slot, action.selector.str(), taken));
			return TRUE;
		}

		case SCENARIO_ACTION_FORCEGROUND:
		{
			// the attack key's click on open ground, through the dispatcher, which destroys the group
			GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DO_FORCE_ATTACK_GROUND );
			msg->friend_setPlayerIndex( player->getPlayerIndex() );
			msg->appendLocationArgument( dest );
			TheGameLogic->logicMessageDispatcher( msg, group );
			msg->deleteInstance();
			DEBUG_LOG(("SCENARIO: frame %d forceground slot %d '%s' x%d at (%.0f,%.0f)\n",
								 action.frame, action.slot, action.selector.str(), taken, dest.x, dest.y));
			return TRUE;
		}

		case SCENARIO_ACTION_REAIM:
		{
			// the right click CommandXlat sends while a power's aim can be moved; the dispatcher destroys the group
			GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION );
			msg->friend_setPlayerIndex( player->getPlayerIndex() );
			msg->appendLocationArgument( dest );
			msg->appendIntegerArgument( SPECIAL_INVALID );
			msg->appendObjectIDArgument( INVALID_ID );
			TheGameLogic->logicMessageDispatcher( msg, group );
			msg->deleteInstance();
			DEBUG_LOG(("SCENARIO: frame %d reaim slot %d '%s' x%d at (%.0f,%.0f)\n",
								 action.frame, action.slot, action.selector.str(), taken, dest.x, dest.y));
			return TRUE;
		}

		case SCENARIO_ACTION_STOP:
		{
			group->groupIdle( CMD_FROM_SCRIPT );
			DEBUG_LOG(("SCENARIO: frame %d stop slot %d '%s' x%d\n",
								 action.frame, action.slot, action.selector.str(), taken));
			break;
		}

		case SCENARIO_ACTION_CLICKSTOP:
		{
			group->groupIdle( CMD_FROM_PLAYER );		// what GameLogicDispatch does with MSG_DO_STOP
			DEBUG_LOG(("SCENARIO: frame %d clickstop slot %d '%s' x%d\n",
								 action.frame, action.slot, action.selector.str(), taken));
			break;
		}

		case SCENARIO_ACTION_HEALTH:
		{
			const VecObjectID &ids = group->getAllIDs();
			for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
			{
				Object *obj = TheGameLogic->findObjectByID( *it );
				if (obj)
					setScenarioHealth( action, obj );
			}
			break;
		}

		case SCENARIO_ACTION_SPAWN:
		case SCENARIO_ACTION_ARRIVE:
		case SCENARIO_ACTION_PARTICLES:
		case SCENARIO_ACTION_POWER:
		case SCENARIO_ACTION_PRODUCE:
		case SCENARIO_ACTION_CLICKRALLY:
		case SCENARIO_ACTION_REPEAT:
		case SCENARIO_ACTION_GROUPQUEUE:
		case SCENARIO_ACTION_GIVEMONEY:
		case SCENARIO_ACTION_TALLY:
		case SCENARIO_ACTION_RESPOND:
		case SCENARIO_ACTION_REACHPROOF:
		case SCENARIO_ACTION_TOPUP:
		case SCENARIO_ACTION_HANDOVER:
		case SCENARIO_ACTION_LANEMARCH:
		case SCENARIO_ACTION_LANEPLACE:
		case SCENARIO_ACTION_LANETIER:
		case SCENARIO_ACTION_LANESELL:
		case SCENARIO_ACTION_LANEMOVE:
		case SCENARIO_ACTION_LANEUPGRADE:
		case SCENARIO_ACTION_LANEABILITY:
		case SCENARIO_ACTION_LANEVET:
		case SCENARIO_ACTION_LANEGARRISON:
		case SCENARIO_ACTION_LANEUNITUPGRADE:
		case SCENARIO_ACTION_LANECASH:
		case SCENARIO_ACTION_LANEREVEAL:
			ordered = FALSE;		// handled before the group is built
			break;
	}

	TheAI->destroyGroup( group );
	return ordered;
}

/** Every matching defence of the seat put through ReachOverlay_prove against the first matching unit
	  of the target seat, which is moved about for it and put back. */
static Bool executeReachProof( const ScenarioAction &action, Player *player )
{
	Player *targetPlayer = findPlayerForSlot( action.targetSlot );
	Object *probe = NULL;
	for( Object *obj = TheGameLogic->getFirstObject(); obj && targetPlayer; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() == targetPlayer && !obj->isEffectivelyDead() && obj->getContainedBy() == NULL
				&& selectorMatches( action.targetSelector, obj ))
		{
			probe = obj;
			break;
		}
	}
	if (probe == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d reachproof slot %d: no '%s' of slot %d to stand in\n",
							 action.frame, action.slot, action.targetSelector.str(), action.targetSlot));
		return FALSE;
	}

	Int proven = 0;
	Int passed = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead() || !selectorMatches( action.selector, obj ))
			continue;
		++proven;
		if (ReachOverlay_prove( obj, probe, action.count ))
			++passed;
	}
	DEBUG_LOG(("SCENARIO: frame %d reachproof slot %d '%s' against '%s': %d of %d passed\n",
						 action.frame, action.slot, action.selector.str(), probe->getTemplate()->getName().str(), passed, proven));
	return proven > 0 && passed == proven;
}

/** A placement click, as PlaceEventTranslator sends it: one MSG_DOZER_CONSTRUCT onto the message
	  stream, so it is recorded in the replay and reaches every machine of a network game, and the
	  logic picks the builder from whatever is selected then - with nothing selected, the player's idle
	  builder nearest the site.  Only the local player can click, so any other slot is refused. */
static Bool executeConstruct( const ScenarioAction &action, Player *player, const Coord3D &dest )
{
	const ThingTemplate *build = TheThingFactory->findTemplate( action.selector );
	if (player != ThePlayerList->getLocalPlayer() || build == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d construct: slot %d is not the local player, or '%s' is no template\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	// shiftconstruct: the mark PlaceEventTranslator puts in front of a placement made with shift held
	const Bool shift = action.action == SCENARIO_ACTION_SHIFTCONSTRUCT;
	if (shift)
	{
		GameMessage *mark = TheMessageStream->appendMessage( GameMessage::MSG_QUEUE_NEXT_ORDER );
		mark->appendIntegerArgument( ORDER_QUEUE_APPEND );
	}

	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DOZER_CONSTRUCT );
	msg->appendIntegerArgument( build->getTemplateID() );
	msg->appendLocationArgument( dest );
	msg->appendRealArgument( 0.0f );

	DEBUG_LOG(("SCENARIO: frame %d %s slot %d '%s' at (%.0f,%.0f)\n",
						 action.frame, shift ? "shiftconstruct" : "construct", action.slot, action.selector.str(), dest.x, dest.y));
	return TRUE;
}

/** The Ctrl+Alt build key on a factory: one MSG_SET_REPEAT_UNIT onto the message stream, recorded and
	  sent to every machine like construct, so only the local player can press it. */
static Bool executeRepeat( const ScenarioAction &action, Player *player )
{
	Object *building = findFirstMatching( player, action.selector );
	const ThingTemplate *made = TheThingFactory->findTemplate( action.targetSelector );
	if (player != ThePlayerList->getLocalPlayer() || building == NULL || made == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d repeat: slot %d is not the local player, has no '%s', or '%s' is no template\n",
							 action.frame, action.slot, action.selector.str(), action.targetSelector.str()));
		return FALSE;
	}

	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SET_REPEAT_UNIT );
	msg->appendIntegerArgument( made->getTemplateID() );
	msg->appendObjectIDArgument( building->getID() );
	msg->appendBooleanArgument( action.name == "on" );

	DEBUG_LOG(("SCENARIO: frame %d repeat slot %d '%s' %d '%s' %s\n", action.frame, action.slot,
						 action.selector.str(), building->getID(), action.targetSelector.str(), action.name.str()));
	return TRUE;
}

/** A command bar unit tab's click, count times: MSG_QUEUE_UNIT_FOR_GROUP with squad -1 onto the message
	  stream, as ControlBarCommand sends it, so the dispatcher picks the factory with the shortest queue,
	  the replay records it and a network match sends it on.  Only the local player can click. */
static Bool executeGroupQueue( const ScenarioAction &action, Player *player )
{
	const ThingTemplate *made = TheThingFactory->findTemplate( action.selector );
	if (player != ThePlayerList->getLocalPlayer() || made == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d groupqueue: slot %d is not the local player, or '%s' is no template\n",
							 action.frame, action.slot, action.selector.str()));
		return FALSE;
	}

	for (Int i = 0; i < action.count; ++i)
	{
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_QUEUE_UNIT_FOR_GROUP );
		msg->appendIntegerArgument( made->getTemplateID() );
		msg->appendIntegerArgument( -1 );
	}

	DEBUG_LOG(("SCENARIO: frame %d groupqueue slot %d '%s' x%d squad -1\n", action.frame, action.slot,
						 action.selector.str(), action.count));
	return TRUE;
}

/** An ally signal: MSG_PLACE_SIGNAL handed to the dispatcher as that seat's.  The dispatcher's one a
	  second per seat still holds. */
static Bool executeSignal( const ScenarioAction &action, Player *player, const Coord3D &point )
{
	const Object *target = NULL;
	if (!action.targetSelector.isEmpty())
	{
		Real best = 0.0f;
		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			if (obj->isEffectivelyDead() || !selectorMatches( action.targetSelector, obj ))
				continue;
			const Real distance = ThePartitionManager->getDistanceSquared( obj, &point, FROM_CENTER_2D );
			if (target == NULL || distance < best)
			{
				target = obj;
				best = distance;
			}
		}
	}

	const Int kind = signalKindNamed( action.selector );
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_PLACE_SIGNAL );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendLocationArgument( target ? *target->getPosition() : point );
	msg->appendIntegerArgument( kind );
	if (target != NULL)
		msg->appendObjectIDArgument( target->getID() );
	TheGameLogic->logicMessageDispatcher( msg, NULL );
	msg->deleteInstance();

	DEBUG_LOG(("SCENARIO: frame %d signal slot %d %s at (%.0f, %.0f) on object %u\n", action.frame, action.slot,
						 action.selector.str(), point.x, point.y, target ? (UnsignedInt)target->getID() : 0u));
	return TRUE;
}

/** The Tab screen's Send: one MSG_TRANSFER_MONEY onto the message stream, recorded and checked in
	  GameLogic like a click on the button, so only the local player can send it.  The target is a seat;
	  the screen never offers an enemy, and this is how a request to pay one gets made anyway. */
static Bool executeGiveMoney( const ScenarioAction &action, Player *player )
{
	Player *target = findPlayerForSlot( action.targetSlot );
	if (player != ThePlayerList->getLocalPlayer() || target == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d givemoney: slot %d is not the local player, or nobody sits in slot %d\n",
							 action.frame, action.slot, action.targetSlot));
		return FALSE;
	}

	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_TRANSFER_MONEY );
	msg->appendIntegerArgument( target->getPlayerIndex() );
	msg->appendIntegerArgument( action.count );

	DEBUG_LOG(("SCENARIO: frame %d givemoney slot %d to slot %d (player %d) %d\n", action.frame, action.slot,
						 action.targetSlot, target->getPlayerIndex(), action.count));
	return TRUE;
}

/** A building changing hands with nothing in between: setTeam, the call a capture, a hijack, a
	  defeated player's tech buildings and a script's change of owner all end in, so the owner change
	  runs Object::onCapture and every module's onCapture as a capture would.  Each upgrade module's
	  state is logged before and after, which is what shows a FollowsOwner part going away or coming. */
static Bool executeHandover( const ScenarioAction &action, Player *player, const Coord3D &point )
{
	Player *target = findPlayerForSlot( action.targetSlot );
	Object *building = NULL;
	Real best = 0.0f;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead() || !selectorMatches( action.selector, obj ))
			continue;
		const Real dx = obj->getPosition()->x - point.x;
		const Real dy = obj->getPosition()->y - point.y;
		if (building == NULL || dx * dx + dy * dy < best)
		{
			building = obj;
			best = dx * dx + dy * dy;
		}
	}
	if (building == NULL || target == NULL || target == player)
	{
		DEBUG_LOG(("SCENARIO: frame %d handover: slot %d owns no '%s', or slot %d is nobody else\n",
							 action.frame, action.slot, action.selector.str(), action.targetSlot));
		return FALSE;
	}

	std::vector<Bool> before;
	for (BehaviorModule **module = building->getBehaviorModules(); *module; ++module)
		if ((*module)->getUpgrade())
			before.push_back( (*module)->getUpgrade()->isAlreadyUpgraded() );

	building->setTeam( target->getDefaultTeam() );

	const Bool arrived = building->getControllingPlayer() == target;
	DEBUG_LOG(("SCENARIO: frame %d handover slot %d '%s' %d to slot %d: %s\n", action.frame, action.slot,
						 action.selector.str(), building->getID(), action.targetSlot, arrived ? "owned" : "refused"));

	Int index = 0;
	for (BehaviorModule **module = building->getBehaviorModules(); *module; ++module)
	{
		UpgradeModuleInterface *upgrade = (*module)->getUpgrade();
		if (upgrade == NULL)
			continue;
		const Bool after = upgrade->isAlreadyUpgraded();
		DEBUG_LOG(("SCENARIO: frame %d handover %d module %s: %s -> %s%s\n", action.frame, building->getID(),
							 TheNameKeyGenerator->keyToName( (*module)->getModuleTagNameKey() ).str(),
							 before[ index ] ? "executed" : "not", after ? "executed" : "not",
							 before[ index ] != after ? "  CHANGED" : ""));
		++index;
	}
	return arrived;
}

Bool ScenarioDrill_execute( const ScenarioAction &action )
{
	// before the seat test: nobody is seated yet on frame 0, where the files put this line
	if (action.action == SCENARIO_ACTION_STATUES)
	{
		theStatuesWanted = TRUE;
		DEBUG_LOG(("SCENARIO: frame %d statues: counting units that stand in reach without a shot\n", action.frame));
		return TRUE;
	}

	Player *player = findPlayerForSlot( action.slot );
	if (player == NULL)
	{
		DEBUG_LOG(("SCENARIO: frame %d: nobody is sitting in slot %d\n", action.frame, action.slot));
		return FALSE;
	}

	if (action.action == SCENARIO_ACTION_TOPUP)
	{
		if (TheThingFactory->findTemplate( action.selector, FALSE ) == NULL)
		{
			DEBUG_LOG(("SCENARIO: frame %d topup: no template named '%s'\n", action.frame, action.selector.str()));
			return FALSE;
		}
		theScenarioTopups.push_back( action );
		const Coord3D centre = mapCentre();
		DEBUG_LOG(("SCENARIO: frame %d topup slot %d '%s' to %d objects, road to (%.0f,%.0f)\n", action.frame, action.slot,
							 action.selector.str(), action.count, centre.x, centre.y));
		return TRUE;
	}

	if (action.action == SCENARIO_ACTION_LANEMARCH)
		return executeLaneMarch( action, player );

	if (action.action == SCENARIO_ACTION_LANEPLACE)
		return TheDirectStrikeDirector->placeUnit( player, TheThingFactory->findTemplate( action.selector, FALSE ),
																					(Int)action.at.x, (Int)action.at.y );

	if (action.action == SCENARIO_ACTION_LANEABILITY)
	{
		const ThingTemplate *tmpl = TheThingFactory->findTemplate( action.selector, FALSE );
		const Int args[ 3 ] = { tmpl ? (Int)tmpl->getTemplateID() : -1, (Int)action.at.x, (Int)action.at.y };
		TheDirectStrikeDirector->onOrder( player, DIRECTSTRIKE_ORDER_ABILITY, args, 3 );
		return TRUE;
	}

	if (action.action == SCENARIO_ACTION_LANECASH)
	{
		player->getMoney()->deposit( (UnsignedInt)action.count, FALSE );
		DEBUG_LOG(("SCENARIO: frame %d lanecash slot %d %d, %u now\n", action.frame, action.slot, action.count, player->getMoney()->countMoney()));
		return TRUE;
	}

	if (action.action == SCENARIO_ACTION_LANEREVEAL)
	{
		Int args[ 2 ] = { -1, -1 };
		sscanf( action.name.str(), "%d %d", &args[ 0 ], &args[ 1 ] );
		if (args[ 0 ] == 0 && args[ 1 ] == 0)
		{
			// 0 0: the lane's middle, which the map knows and the file does not
			args[ 0 ] = REAL_TO_INT( TheDirectStrikeDirector->getMiddle()->x );
			args[ 1 ] = REAL_TO_INT( TheDirectStrikeDirector->getMiddle()->y );
		}
		TheDirectStrikeDirector->onOrder( player, DIRECTSTRIKE_ORDER_REVEAL, args, 2 );
		return TRUE;
	}

	// a garrison names its man and an object upgrade its upgrade, found on the plot unit's command set
	if (action.action == SCENARIO_ACTION_LANEGARRISON || action.action == SCENARIO_ACTION_LANEUNITUPGRADE)
	{
		Int args[ 4 ] = { -1, -1, -1, -1 };
		sscanf( action.name.str(), "%d %d %d", &args[ 0 ], &args[ 1 ], &args[ 2 ] );
		if (action.action == SCENARIO_ACTION_LANEGARRISON)
		{
			const ThingTemplate *tmpl = TheThingFactory->findTemplate( action.selector, FALSE );
			args[ 3 ] = tmpl ? (Int)tmpl->getTemplateID() : -1;
			TheDirectStrikeDirector->onOrder( player, DIRECTSTRIKE_ORDER_GARRISON, args, 4 );
			return TRUE;
		}
		const Int index = TheDirectStrikeDirector->plotUnitAt( player, args[ 0 ], args[ 1 ], args[ 2 ] );
		DirectStrikeDirector::UnitUpgrade list[ MAX_COMMANDS_PER_SET ];
		const Int listed = index >= 0 ? TheDirectStrikeDirector->getUnitUpgrades( index, list, MAX_COMMANDS_PER_SET ) : 0;
		for (Int i = 0; i < listed; ++i)
			if (list[ i ].upgrade->getUpgradeName() == action.selector)
				args[ 3 ] = list[ i ].slot;
		if (args[ 3 ] < 0)
			DEBUG_LOG(("SCENARIO: frame %d laneunitupgrade: no '%s' on the command set of slot %d's plot unit there\n", action.frame,
								 action.selector.str(), action.slot));
		TheDirectStrikeDirector->onOrder( player, DIRECTSTRIKE_ORDER_UNIT_UPGRADE, args, 4 );
		return TRUE;
	}

	// the other Direct Strike orders go in as MSG_DIRECTSTRIKE_ORDER's integers do
	if (action.action == SCENARIO_ACTION_LANETIER || action.action == SCENARIO_ACTION_LANESELL
			|| action.action == SCENARIO_ACTION_LANEMOVE || action.action == SCENARIO_ACTION_LANEUPGRADE
			|| action.action == SCENARIO_ACTION_LANEVET)
	{
		Int args[ 6 ];
		Int argCount = 0;
		Int kind = DIRECTSTRIKE_ORDER_TIER;
		if (action.action == SCENARIO_ACTION_LANEUPGRADE)
		{
			kind = DIRECTSTRIKE_ORDER_UPGRADE;
			const UpgradeTemplate *list[ DIRECTSTRIKE_ROSTER_MAX ];
			const Int listed = DirectStrike_upgrades( player, list, DIRECTSTRIKE_ROSTER_MAX );
			args[ argCount++ ] = -1;
			for (Int i = 0; i < listed; ++i)
				if (list[ i ]->getUpgradeName() == action.selector)
					args[ 0 ] = i;
		}
		else
		{
			kind = action.action == SCENARIO_ACTION_LANESELL ? DIRECTSTRIKE_ORDER_SELL
					 : action.action == SCENARIO_ACTION_LANEMOVE ? DIRECTSTRIKE_ORDER_MOVE
					 : action.action == SCENARIO_ACTION_LANEVET ? DIRECTSTRIKE_ORDER_VETERANCY : DIRECTSTRIKE_ORDER_TIER;
			const char *at = action.name.str();
			Int value = 0, used = 0;
			while (argCount < 6 && sscanf( at, "%d%n", &value, &used ) == 1)
			{
				args[ argCount++ ] = value;
				at += used;
			}
		}
		TheDirectStrikeDirector->onOrder( player, kind, args, argCount );
		// a scenario's tech tier opens at once, a test's shortcut past DIRECTSTRIKE_TECH_RESEARCH_SECONDS
		if (kind == DIRECTSTRIKE_ORDER_TIER && argCount >= 1 && args[ 0 ] == DIRECTSTRIKE_TRACK_TECH)
			TheDirectStrikeDirector->openTechNow( player );
		return TRUE;
	}

	if (action.action == SCENARIO_ACTION_SELL || action.action == SCENARIO_ACTION_SCIENCE)
	{
		AsciiString members;
		return ScenarioDrill_controlOrder( action, &members );
	}

	Coord3D position;
	if (!resolveScenarioPosition( action, &position ))
		return FALSE;

	if (action.action == SCENARIO_ACTION_SPAWN)
		return executeSpawn( action, player, position );

	if (action.action == SCENARIO_ACTION_SIGNAL)
		return executeSignal( action, player, position );

	if (action.action == SCENARIO_ACTION_PARTICLES)
		return executeParticles( action, position );

	if (action.action == SCENARIO_ACTION_ARRIVE)
		return executeArrive( action, player, position );

	if (action.action == SCENARIO_ACTION_RESPOND)
		return executeRespond( action, player, position );

	if (action.action == SCENARIO_ACTION_POWER)
		return executePower( action, player, position );

	if (action.action == SCENARIO_ACTION_PRODUCE)
		return executeProduce( action, player );

	if (action.action == SCENARIO_ACTION_CLICKRALLY)
		return executeClickRally( action, player );

	if (action.action == SCENARIO_ACTION_REPEAT)
		return executeRepeat( action, player );

	if (action.action == SCENARIO_ACTION_GROUPQUEUE)
		return executeGroupQueue( action, player );

	if (action.action == SCENARIO_ACTION_GIVEMONEY)
		return executeGiveMoney( action, player );

	if (action.action == SCENARIO_ACTION_TALLY)
		return executeTally( action, player );

	if (action.action == SCENARIO_ACTION_REACHPROOF)
		return executeReachProof( action, player );

	if (action.action == SCENARIO_ACTION_PURCHASE)
		return executePurchase( action, player );

	if (action.action == SCENARIO_ACTION_HANDOVER)
		return executeHandover( action, player, position );

	if (action.action == SCENARIO_ACTION_CONSTRUCT || action.action == SCENARIO_ACTION_SHIFTCONSTRUCT)
		return executeConstruct( action, player, position );

	return executeOrder( action, player, position );
}

// ------------------------------------------------------------------------------------------------
// the tick
// ------------------------------------------------------------------------------------------------

void ScenarioDrill_tick( void )
{
	// the shell map is a running game too, and an army spawned onto the main menu is not the match
	// anybody asked to measure
	if (TheGameLogic->isInShellGame())
		return;

	const UnsignedInt now = TheGameLogic->getFrame();

	// a restart runs the clock back, and the file should play again rather than sit finished
	if (now < theScenarioLastFrame)
		resetScenario();
	theScenarioLastFrame = now;

	// before the file test, because an arrive typed down the control socket has no file behind it
	updateArrivals( now );
	updateResponses( now );
	updateLaneMarches( now );

	if (TheGlobalData->m_scenarioFile.isEmpty())
		return;

	if (!theScenarioLoaded)
	{
		loadScenario();
		theJitterTracks.clear();
		theJitterWanted = FALSE;
		for (size_t i = 0; i < theScenarioActions.size(); ++i)
			if (theScenarioActions[ i ].action == SCENARIO_ACTION_TALLY)
				theJitterWanted = TRUE;
	}
	if (theJitterWanted)
		updateJitter( now );

	/* Only a file that asks for it (statues).  The count walks every unit every frame through a map and
		 sends a range query a game second for each one standing still: 3.25 ms of gxcompare's 25 ms tick,
		 7656 units, all of it a measurement of the harness rather than the game. */
	if (theStatuesWanted)
		updateStatues( now );
	runTopups( now );

	// a scenario file counts 30 Hz frames, so the files written before 60 Hz logic play at the same seconds
	while (theScenarioCursor < (Int)theScenarioActions.size()
				 && ConvertRetailFrames( theScenarioActions[ theScenarioCursor ].frame ) <= now)
	{
		if (ScenarioDrill_execute( theScenarioActions[ theScenarioCursor ] ))
			++theScenarioActionsRun;
		else
			++theScenarioActionsFailed;
		++theScenarioCursor;
	}
}

const char *ScenarioDrill_report( void )
{
	sprintf( theScenarioReport, "%d actions, %d ran, %d refused, %d units spawned",
					 (Int)theScenarioActions.size(), theScenarioActionsRun,
					 theScenarioActionsFailed, theScenarioUnitsSpawned );
	return theScenarioReport;
}

// ------------------------------------------------------------------------------------------------
// the control socket's own produce, construct, objects and buildspot
// ------------------------------------------------------------------------------------------------
//
// A script learning a build order needs to know why an order did not take, and the file's verbs only
// log it.  These are the socket's versions: the same checks the dispatcher and the factory make, each
// refusal named in the reply.  The file's verbs above are left exactly as they were.
//

/** A builder that can take an order now: alive, finished, with a dozer's AI.  NULL for anything else. */
static DozerAIInterface *controlDozerOf( Object *obj )
{
	if (obj == NULL || obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION )
			|| obj->testStatus( OBJECT_STATUS_SOLD ))
		return NULL;
	AIUpdateInterface *ai = obj->getAI();
	return ai ? ai->getDozerAIInterface() : NULL;
}

/** GameLogicDispatch's considerBuilder calls a builder idle when no dozer task is pending and it is
	  not hauling supplies; the same test here, so the builder named is one the order takes. */
static Bool controlBuilderIsIdle( Object *obj, DozerAIInterface *dozer )
{
	const SupplyTruckAIInterface *supply = obj->getAI()->getSupplyTruckAIInterface();
	return !dozer->isAnyTaskPending() && !(supply && supply->isCurrentlyFerryingSupplies());
}

static const char *controlBuilderTask( Object *obj, DozerAIInterface *dozer )
{
	static const char *const TASK_NAMES[ DOZER_NUM_TASKS ] = { "build", "repair", "fortify" };
	const DozerTask current = dozer->getCurrentTask();
	if (current >= DOZER_TASK_FIRST && current < DOZER_NUM_TASKS)
		return TASK_NAMES[ current ];
	for (Int task = DOZER_TASK_FIRST; task < DOZER_NUM_TASKS; ++task)
	{
		if (dozer->getTaskTarget( (DozerTask)task ) != INVALID_ID)
			return TASK_NAMES[ task ];
	}
	const SupplyTruckAIInterface *supply = obj->getAI()->getSupplyTruckAIInterface();
	if (supply && supply->isCurrentlyFerryingSupplies())
		return "supplies";
	return obj->getAI()->isIdle() ? "idle" : "busy";
}

/** The legality construct asks of the ground: the dispatcher's (terrain and overlap, terrain dropped
	  for the build anywhere cheat), and for a human's builder what DozerAIUpdate::construct adds, a
	  clear path and revealed shroud. */
static UnsignedInt controlBuildFlags( Player *player )
{
	UnsignedInt flags = BuildAssistant::NO_OBJECT_OVERLAP;
	if (!player->hasCheat( CHEAT_BUILD_ANYWHERE ))
		flags |= BuildAssistant::TERRAIN_RESTRICTIONS;
	if (player->getPlayerType() == PLAYER_HUMAN)
		flags |= BuildAssistant::CLEAR_PATH | BuildAssistant::SHROUD_REVEALED;
	return flags;
}

static const char *controlLegalName( LegalBuildCode code )
{
	switch (code)
	{
		case LBC_OK:												return "ok";
		case LBC_RESTRICTED_TERRAIN:				return "restricted terrain or off the map";
		case LBC_NOT_FLAT_ENOUGH:						return "ground not flat enough";
		case LBC_OBJECTS_IN_THE_WAY:				return "objects in the way";
		case LBC_NO_CLEAR_PATH:							return "no path for the builder";
		case LBC_SHROUD:										return "under the shroud";
		case LBC_TOO_CLOSE_TO_SUPPLIES:			return "too close to supplies";
		case LBC_TOO_CLOSE_TO_ENEMY:				return "too close to an enemy structure";
		case LBC_TOO_MANY_DERRICK_DEFENSES:	return "too many defences at this derrick";
		default:														return "generic failure";
	}
}

/** Why the maker (a factory or a builder) cannot make it, in words, for a CanMakeType that is not OK. */
static AsciiString controlRefusal( Object *maker, const ThingTemplate *made, CanMakeType code )
{
	Player *player = maker->getControllingPlayer();
	const ThingTemplate *button = TheBuildAssistant->findBuildButtonTemplate( maker, made );
	const ThingTemplate *priced = button ? button : made;
	const char *makerName = maker->getTemplate()->getName().str();
	AsciiString why;
	switch (code)
	{
		case CANMAKE_NO_PREREQ:
		{
			if (button == NULL)
			{
				why.format( "%s is not on %s's build list", made->getName().str(), makerName );
				break;
			}
			AsciiString missing;
			for (Int i = 0; i < button->getPrereqCount(); ++i)
			{
				const AsciiString names = button->getNthPrereq( i )->getMissingNames( player );
				if (names.isEmpty())
					continue;
				if (missing.isNotEmpty())
					missing.concat( " " );
				missing.concat( names );
			}
			// the rest of Player::canBuild and offersPlayerBuildButton, each named
			const char *buttonName = button->getName().str();
			if (missing.isNotEmpty())
				why.format( "missing prerequisites: %s", missing.str() );
			else if (!player->allowedToBuild( button ))
				why.format( "the player may not build %s now (a script holds it)", buttonName );
			else if (button->getBuildable() == BSTATUS_NO
							 || (button->getBuildable() == BSTATUS_ONLY_BY_AI && player->getPlayerType() != PLAYER_COMPUTER))
				why.format( "%s is not buildable by this player", buttonName );
			else if (!player->canBuildMoreOfType( button ))
				why.format( "the player already has as many %s as it may", buttonName );
			else if (!TheBuildAssistant->offersPlayerBuildButton( maker, made ))
				why.format( "%s's button for %s is locked: script only, or it waits for an upgrade", makerName, buttonName );
			else
				why.format( "%s refused %s", makerName, buttonName );
			break;
		}
		case CANMAKE_NO_MONEY:
			why.format( "not enough money: %s costs %d, the player has %u", priced->getName().str(),
									priced->calcCostToBuild( player ), player->getMoney()->countMoney() );
			break;
		case CANMAKE_FACTORY_IS_DISABLED:
			why.format( "%s %d is %s", makerName, maker->getID(),
									maker->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) ? "still under construction"
									: (maker->testStatus( OBJECT_STATUS_SOLD ) ? "being sold" : "disabled") );
			break;
		case CANMAKE_QUEUE_FULL:
			why.format( "%s %d has a full production queue", makerName, maker->getID() );
			break;
		case CANMAKE_PARKING_PLACES_FULL:
			why.format( "%s %d has no free parking place", makerName, maker->getID() );
			break;
		case CANMAKE_MAXED_OUT_FOR_PLAYER:
			why.format( "the player already has as many %s as it may", priced->getName().str() );
			break;
		default:
			why.format( "refused (%d)", (Int)code );
			break;
	}
	return why;
}

/** Of the player's builders, the one that could put this up from its own bar (considerBuilder's
	  test), nearest the point: the idle one when idleOnly, else any.  Counts every builder and every
	  capable one, and lists what the busy capable ones are doing as "id:task". */
static Object *controlPickBuilder( Player *player, const ThingTemplate *build, const Coord3D &at, Bool idleOnly,
																	 Int *builders, Int *capable, AsciiString *busy, Object **anyBuilder )
{
	Object *best = NULL;
	Real bestDistSqr = 0.0f;
	*builders = *capable = 0;
	*anyBuilder = NULL;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != player)
			continue;
		DozerAIInterface *dozer = controlDozerOf( obj );
		if (dozer == NULL)
			continue;
		++*builders;
		if (*anyBuilder == NULL)
			*anyBuilder = obj;
		if (!TheBuildAssistant->isPossibleToMakeUnit( obj, build ) || !TheBuildAssistant->offersPlayerBuildButton( obj, build ))
			continue;
		++*capable;
		const Bool idle = controlBuilderIsIdle( obj, dozer );
		if (!idle && busy)
		{
			AsciiString piece;
			piece.format( "%s%d:%s", busy->isEmpty() ? "" : " ", obj->getID(), controlBuilderTask( obj, dozer ) );
			busy->concat( piece );
		}
		if (idleOnly && !idle)
			continue;
		const Real dx = obj->getPosition()->x - at.x;
		const Real dy = obj->getPosition()->y - at.y;
		const Real distSqr = dx * dx + dy * dy;
		if (best == NULL || distSqr < bestDistSqr)
		{
			best = obj;
			bestDistSqr = distSqr;
		}
	}
	return best;
}

static void controlError( AsciiString *members, const AsciiString &why )
{
	// concatenated, not formatted: format throws past its buffer, and a list of busy builders has no bound
	members->set( "\"error\":\"" );
	members->concat( why );
	members->concat( "\"" );
}

/** produce: the building is a template name, the one of them with the shortest queue that takes the
	  unit getting each, or an object id from objects. */
static Bool controlProduce( const ScenarioAction &action, Player *player, AsciiString *members )
{
	AsciiString why;
	const ThingTemplate *made = TheThingFactory->findTemplate( action.targetSelector, FALSE );
	if (made == NULL)
	{
		why.format( "no template named %s", action.targetSelector.str() );
		controlError( members, why );
		return FALSE;
	}

	const char *selector = action.selector.str();
	const Bool byId = *selector && strspn( selector, "0123456789" ) == strlen( selector );
	const ObjectID wantedId = byId ? (ObjectID)atoi( selector ) : INVALID_ID;
	std::vector<Object *> factories;
	Bool sawMatch = FALSE;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != player || obj->isEffectivelyDead())
			continue;
		if (byId ? obj->getID() != wantedId : !selectorMatches( action.selector, obj ))
			continue;
		sawMatch = TRUE;
		if (obj->getProductionUpdateInterface() != NULL)
			factories.push_back( obj );
	}
	if (factories.empty())
	{
		if (sawMatch)
			why.format( "%s produces nothing", selector );
		else
			why.format( "slot %d has no %s", action.slot, selector );
		controlError( members, why );
		return FALSE;
	}

	Int queued = 0;
	Object *lastFactory = NULL;
	for (Int each = 0; each < action.count; ++each)
	{
		Object *best = NULL;
		UnsignedInt bestCount = 0;
		Object *refuser = NULL;
		CanMakeType refusal = CANMAKE_OK;
		for (size_t i = 0; i < factories.size(); ++i)
		{
			const CanMakeType code = TheBuildAssistant->canMakeUnit( factories[ i ], made );
			if (code != CANMAKE_OK)
			{
				// an unfinished factory says less than a finished one that refused
				if (refuser == NULL || refusal == CANMAKE_FACTORY_IS_DISABLED)
				{
					refuser = factories[ i ];
					refusal = code;
				}
				continue;
			}
			const UnsignedInt inQueue = factories[ i ]->getProductionUpdateInterface()->getProductionCount();
			if (best == NULL || inQueue < bestCount)
			{
				best = factories[ i ];
				bestCount = inQueue;
			}
		}
		if (best == NULL)
		{
			why = controlRefusal( refuser, made, refusal );
			break;
		}
		ProductionUpdateInterface *queue = best->getProductionUpdateInterface();
		if (!queue->queueCreateUnit( made, queue->requestUniqueUnitID() ))
		{
			why.format( "%s %d has no free exit door", best->getTemplate()->getName().str(), best->getID() );
			break;
		}
		++queued;
		lastFactory = best;
	}

	DEBUG_LOG(("CONTROL: frame %d produce slot %d '%s' queued %d of %d '%s'%s%s\n", TheGameLogic->getFrame(), action.slot,
						 selector, queued, action.count, action.targetSelector.str(), why.isEmpty() ? "" : ": ", why.str()));
	if (queued == 0)
	{
		controlError( members, why );
		return FALSE;
	}
	members->format( "\"queued\":%d,\"producer\":%d", queued, lastFactory->getID() );
	if (why.isNotEmpty())
	{
		AsciiString refused;
		refused.format( ",\"refused\":\"%s\"", why.str() );
		members->concat( refused );
	}
	return TRUE;
}

/** construct: an idle builder only, named to the dispatcher by the ObjectID it takes after the fixed
	  arguments, and the message handed straight to it inside this frame for the player in that slot,
	  so the outcome is known when the call returns.  Like every other socket world command it is not
	  in the recorded command stream. */
static Bool controlConstruct( const ScenarioAction &action, Player *player, const Coord3D &site, AsciiString *members )
{
	AsciiString why;
	const ThingTemplate *build = TheThingFactory->findTemplate( action.selector, FALSE );
	if (build == NULL)
	{
		why.format( "no template named %s", action.selector.str() );
		controlError( members, why );
		return FALSE;
	}

	Int builders = 0, capable = 0;
	AsciiString busy;
	Object *anyBuilder = NULL;
	Object *idle = controlPickBuilder( player, build, site, TRUE, &builders, &capable, &busy, &anyBuilder );
	if (builders == 0)
	{
		why.format( "slot %d has no builder", action.slot );
		controlError( members, why );
		return FALSE;
	}
	if (capable == 0)
	{
		why = controlRefusal( anyBuilder, build, CANMAKE_NO_PREREQ );
		controlError( members, why );
		return FALSE;
	}

	Object *checker = idle;
	if (checker == NULL)
		checker = controlPickBuilder( player, build, site, FALSE, &builders, &capable, NULL, &anyBuilder );
	const CanMakeType canMake = TheBuildAssistant->canMakeUnit( checker, build );
	if (canMake != CANMAKE_OK)
	{
		controlError( members, controlRefusal( checker, build, canMake ) );
		return FALSE;
	}

	const LegalBuildCode legal = TheBuildAssistant->isLocationLegalToBuild( &site, build, 0.0f, controlBuildFlags( player ), checker, NULL );
	TheTerrainVisual->removeAllBibs();	// the check's red feedback, client only
	if (legal != LBC_OK)
	{
		why.format( "illegal location (%.0f,%.0f): %s", site.x, site.y, controlLegalName( legal ) );
		controlError( members, why );
		return FALSE;
	}

	if (idle == NULL)
	{
		why.set( "every builder is busy: " );
		why.concat( busy );
		controlError( members, why );
		return FALSE;
	}

	const UnsignedInt moneyBefore = player->getMoney()->countMoney();
	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_DOZER_CONSTRUCT );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendIntegerArgument( build->getTemplateID() );
	msg->appendLocationArgument( site );
	msg->appendRealArgument( 0.0f );
	msg->appendObjectIDArgument( idle->getID() );
	TheGameLogic->logicMessageDispatcher( msg, NULL );
	msg->deleteInstance();
	const UnsignedInt moneyAfter = player->getMoney()->countMoney();

	DozerAIInterface *dozer = controlDozerOf( idle );
	const ObjectID siteId = dozer ? dozer->getTaskTarget( DOZER_TASK_BUILD ) : INVALID_ID;
	Object *placed = TheGameLogic->findObjectByID( siteId );
	DEBUG_LOG(("CONTROL: frame %d construct slot %d '%s' at (%.0f,%.0f) by %d: %s %d\n", TheGameLogic->getFrame(), action.slot,
						 action.selector.str(), site.x, site.y, idle->getID(), placed ? "site" : "dropped", siteId));
	if (placed == NULL && moneyAfter == moneyBefore)
	{
		controlError( members, AsciiString( "the dispatcher dropped the order (units in the way would not move)" ) );
		return FALSE;
	}
	members->format( "\"id\":%d,\"builder\":%d,\"template\":\"%s\",\"cost\":%u", placed ? placed->getID() : INVALID_ID,
									 idle->getID(), placed ? placed->getTemplate()->getName().str() : build->getName().str(), moneyBefore - moneyAfter );
	return TRUE;
}

/** sell: the sell button on one structure, as MSG_SELL with its id handed to the dispatcher for that
	  seat inside this frame, the checks the dispatcher makes in silence answered out loud first.  The
	  money comes when the sale finishes, as it does for the player. */
/** Why the seat's sell button would not sell the object named by text (an id, '#' optional), or empty
	  when it would; *found is the object, NULL when there is none.  sell and cmd's sell both ask. */
static AsciiString controlSellRefusal( const char *text, Player *player, Int slot, Object **found )
{
	AsciiString why;
	const char *named = text;
	if (*text == SCENARIO_COMMENT_CHAR)
		++text;
	Int id = 0;
	const Bool fits = strlen( text ) <= 9;	// parseWholeNumber has no overflow check
	Object *obj = fits && parseWholeNumber( AsciiString( text ), &id ) ? TheGameLogic->findObjectByID( (ObjectID)id ) : NULL;
	*found = obj;
	if (obj == NULL || obj->isEffectivelyDead())
		why.format( "no living object %s", named );
	else if (obj->getControllingPlayer() != player)
		why.format( "%s %d is not slot %d's", obj->getTemplate()->getName().str(), id, slot );
	else if (!obj->isKindOf( KINDOF_STRUCTURE ))
		why.format( "%s %d is not a structure", obj->getTemplate()->getName().str(), id );
	else if (obj->testStatus( OBJECT_STATUS_SOLD ))
		why.format( "%s %d is already being sold", obj->getTemplate()->getName().str(), id );
	else if (!AIGroup::mayPlayerSell( obj ))
		why.format( "%s %d cannot be sold (no sell button, unfinished or held)", obj->getTemplate()->getName().str(), id );
	return why;
}

static Bool controlSell( const ScenarioAction &action, Player *player, AsciiString *members )
{
	Object *obj = NULL;
	const AsciiString why = controlSellRefusal( action.selector.str(), player, action.slot, &obj );
	const Int id = obj ? (Int)obj->getID() : 0;
	if (why.isNotEmpty())
	{
		DEBUG_LOG(("CONTROL: frame %d sell slot %d %s refused: %s\n", TheGameLogic->getFrame(), action.slot, action.selector.str(), why.str()));
		controlError( members, why );
		return FALSE;
	}

	GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_SELL );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	msg->appendObjectIDArgument( obj->getID() );
	TheGameLogic->logicMessageDispatcher( msg, NULL );
	msg->deleteInstance();

	const Bool selling = obj->testStatus( OBJECT_STATUS_SOLD );
	DEBUG_LOG(("CONTROL: frame %d sell slot %d '%s' %d: %s\n", TheGameLogic->getFrame(), action.slot,
						 obj->getTemplate()->getName().str(), id, selling ? "selling" : "dropped"));
	if (!selling)
	{
		controlError( members, AsciiString( "the dispatcher dropped the order" ) );
		return FALSE;
	}
	members->format( "\"id\":%d,\"template\":\"%s\"", id, obj->getTemplate()->getName().str() );
	return TRUE;
}

/** science: the general's powers window's purchase on the seat's own rank and points, as
	  MSG_PURCHASE_SCIENCE handed to the dispatcher inside this frame; every refusal the window would
	  grey the button for is named first.  The file's purchase grants rank and points; this does not. */
/** Why the general's powers window would grey the purchase of that science for the seat, or empty when
	  it would not; science and cost are what it would buy.  science and cmd's science both ask. */
static AsciiString controlScienceRefusal( const AsciiString &name, Player *player, Int slot, ScienceType *scienceOut, Int *costOut )
{
	AsciiString why;
	// a name the INI never defined still comes back as a key, so ask the store whether it holds it
	ScienceType science = TheScienceStore->getScienceFromInternalName( name );
	if (!TheScienceStore->isValidScience( science ))
		science = SCIENCE_INVALID;
	const Int cost = (science != SCIENCE_INVALID && !player->isTalent( science )) ? TheScienceStore->getSciencePurchaseCost( science ) : 0;
	if (science == SCIENCE_INVALID)
		why.format( "no science named %s", name.str() );
	else if (player->hasScience( science ))
		why.format( "%s is already owned", name.str() );
	else if (player->isScienceDisabled( science ) || player->isScienceHidden( science ))
		why.format( "%s is not open to this seat", name.str() );
	else if (!player->hasPrereqsForScience( science ))
		why.format( "%s: prerequisites missing (rank %d)", name.str(), player->getRankLevel() );
	else if (!player->isTalent( science ) && cost == 0)
		why.format( "%s cannot be purchased", name.str() );
	else if (cost > player->getSciencePurchasePoints())
		why.format( "%s costs %d points, slot %d has %d", name.str(), cost, slot, player->getSciencePurchasePoints() );
	else if (!player->isCapableOfPurchasingScience( science ))
		why.format( "%s cannot be purchased now", name.str() );
	*scienceOut = science;
	*costOut = cost;
	return why;
}

static Bool controlScience( const ScenarioAction &action, Player *player, AsciiString *members )
{
	ScienceType science = SCIENCE_INVALID;
	Int cost = 0;
	AsciiString why = controlScienceRefusal( action.selector, player, action.slot, &science, &cost );
	if (why.isEmpty())
	{
		GameMessage *msg = newInstance( GameMessage )( GameMessage::MSG_PURCHASE_SCIENCE );
		msg->friend_setPlayerIndex( player->getPlayerIndex() );
		msg->appendIntegerArgument( TheScienceStore->getScienceMessageID( science ) );
		TheGameLogic->logicMessageDispatcher( msg, NULL );
		msg->deleteInstance();
		if (!player->hasScience( science ))
			why.set( "the dispatcher dropped the purchase" );
	}

	DEBUG_LOG(("CONTROL: frame %d science slot %d '%s': %s\n", TheGameLogic->getFrame(), action.slot, action.selector.str(),
						 why.isEmpty() ? "bought" : why.str()));
	if (why.isNotEmpty())
	{
		controlError( members, why );
		return FALSE;
	}
	members->format( "\"science\":\"%s\",\"cost\":%d,\"pointsLeft\":%d", action.selector.str(), cost, player->getSciencePurchasePoints() );
	return TRUE;
}

Bool ScenarioDrill_controlOrder( const ScenarioAction &action, AsciiString *members )
{
	Player *player = findPlayerForSlot( action.slot );
	if (player == NULL)
	{
		AsciiString why;
		why.format( "nobody is sitting in slot %d", action.slot );
		controlError( members, why );
		return FALSE;
	}
	if (action.action == SCENARIO_ACTION_PRODUCE)
		return controlProduce( action, player, members );
	if (action.action == SCENARIO_ACTION_SELL)
		return controlSell( action, player, members );
	if (action.action == SCENARIO_ACTION_SCIENCE)
		return controlScience( action, player, members );

	Coord3D site;
	if (!resolveScenarioPosition( action, &site ))
	{
		controlError( members, AsciiString( "this map has no such start position" ) );
		return FALSE;
	}
	return controlConstruct( action, player, site, members );
}

Bool ScenarioDrill_describeObjects( Int slot, Int maxObjects, std::string *members )
{
	Player *player = findPlayerForSlot( slot );
	if (player == NULL && slot != SCENARIO_CIVILIAN_SLOT)
		return FALSE;

	std::string out;
	char piece[ 512 ];
	if (player != NULL && slot != SCENARIO_CIVILIAN_SLOT)
	{
		snprintf( piece, sizeof( piece ), "\"money\":%u,\"power\":{\"produced\":%d,\"consumed\":%d},\"defeated\":%s,\"objects\":[",
							player->getMoney()->countMoney(), player->getEnergy()->getProduction(), player->getEnergy()->getConsumption(),
							TheVictoryConditions->hasSinglePlayerBeenDefeated( player ) ? "true" : "false" );
	}
	else
		snprintf( piece, sizeof( piece ), "\"money\":0,\"power\":{\"produced\":0,\"consumed\":0},\"defeated\":false,\"objects\":[" );
	out += piece;

	Int count = 0;
	Bool truncated = FALSE;
	const NameKeyType warehouseKey = NAMEKEY( "SupplyWarehouseDockUpdate" );
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getTemplate() == NULL)
			continue;
		const Player *owner = obj->getControllingPlayer();
		if (slot == SCENARIO_CIVILIAN_SLOT)
		{
			// the map's own: the civilians' and the neutral player's structures (supply docks, oil, tech)
			if (owner == NULL || !obj->isKindOf( KINDOF_STRUCTURE ) || ThePlayerList->getSlotIndex( owner->getPlayerIndex() ) >= 0)
				continue;
		}
		else if (owner != player)
			continue;
		// what a player fields, not the shots, poison fields and wreck fires a seat also owns
		else if (!(obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )
							 || obj->isKindOf( KINDOF_AIRCRAFT ))
						 || obj->isKindOf( KINDOF_PROJECTILE ) || obj->isKindOf( KINDOF_INERT ))
			continue;

		if (count >= maxObjects)
		{
			truncated = TRUE;
			continue;
		}

		const Bool structure = obj->isKindOf( KINDOF_STRUCTURE );
		AIUpdateInterface *ai = obj->getAI();
		DozerAIInterface *dozer = (!structure && ai) ? ai->getDozerAIInterface() : NULL;
		const Bool building = obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION );
		const Real built = building ? obj->getConstructionPercent() : 100.0f;
		const BodyModuleInterface *body = obj->getBodyModule();
		const Real maxHealth = body ? body->getMaxHealth() : 0.0f;
		Int health = maxHealth > 0.0f ? (Int)(100.0f * body->getHealth() / maxHealth + 0.5f) : 100;
		health = health < 0 ? 0 : (health > 100 ? 100 : health);
		snprintf( piece, sizeof( piece ), "%s{\"template\":\"%s\",\"id\":%d,\"x\":%.0f,\"y\":%.0f,\"kind\":\"%s\",\"health\":%d,\"underConstruction\":%s,\"built\":%.0f,\"queue\":[",
							count ? "," : "", obj->getTemplate()->getName().str(), obj->getID(), obj->getPosition()->x, obj->getPosition()->y,
							structure ? "structure" : (dozer ? "builder" : "unit"), health, building ? "true" : "false", built < 0.0f ? 100.0f : built );
		out += piece;

		Real headPercent = 0.0f;
		const ProductionUpdateInterface *queue = obj->getProductionUpdateInterface();
		Int entries = 0;
		for (const ProductionEntry *entry = queue ? queue->firstProduction() : NULL; entry; entry = queue->nextProduction( entry ))
		{
			const char *name = entry->getProductionObject() ? entry->getProductionObject()->getName().str()
											 : (entry->getProductionUpgrade() ? entry->getProductionUpgrade()->getUpgradeName().str() : "");
			if (entries == 0)
				headPercent = entry->getPercentComplete();
			snprintf( piece, sizeof( piece ), "%s\"%s\"", entries ? "," : "", name );
			out += piece;
			++entries;
		}
		snprintf( piece, sizeof( piece ), "],\"headPercent\":%.0f", headPercent );
		out += piece;
		if (dozer)
		{
			snprintf( piece, sizeof( piece ), ",\"idle\":%s,\"task\":\"%s\"",
								controlDozerOf( obj ) && controlBuilderIsIdle( obj, dozer ) ? "true" : "false", controlBuilderTask( obj, dozer ) );
			out += piece;
		}
		// what a unit's micro reads: heading in radians, velocity in world units a logic frame
		const PhysicsBehavior *physics = obj->getPhysics();
		const Coord3D *velocity = physics ? physics->getVelocity() : NULL;
		snprintf( piece, sizeof( piece ), ",\"facing\":%.3f,\"vx\":%.3f,\"vy\":%.3f", obj->getOrientation(),
							velocity ? velocity->x : 0.0f, velocity ? velocity->y : 0.0f );
		out += piece;
		const Weapon *weapon = obj->getCurrentWeapon();
		if (weapon)
		{
			// a peek, so asking does not refresh the weapon's cached status the way a logic caller would
			Weapon::StatusPeek peek;
			snprintf( piece, sizeof( piece ), ",\"ready\":%d", (Int)(100.0f * weapon->getPercentReadyToFire() + 0.5f) );
			out += piece;
		}
		if (ai)
		{
			const Object *victim = ai->getCurrentVictim();
			snprintf( piece, sizeof( piece ), ",\"victim\":%d,\"moving\":%d", victim ? (Int)victim->getID() : 0, ai->isMoving() ? 1 : 0 );
			out += piece;
		}
		// a supply pile or dock: what is left in it, so a spent one shows while the object stays
		const SupplyWarehouseDockUpdate *pile = (const SupplyWarehouseDockUpdate *)obj->findUpdateModule( warehouseKey );
		if (pile)
		{
			snprintf( piece, sizeof( piece ), ",\"boxes\":%d", pile->getBoxesStored() );
			out += piece;
		}
		out += "}";
		++count;
	}

	snprintf( piece, sizeof( piece ), "],\"count\":%d,\"truncated\":%s", count, truncated ? "true" : "false" );
	out += piece;
	members->swap( out );
	return TRUE;
}

/* How an object the observer can see shows itself to them: hidden by stealth nobody detected, or worn
	 under a disguise.  The rule AIPlayer's observerKnowsAbout applies, except that a unit dressed as the
	 observer's friend is still there to see, as that friend's.  FALSE when the observer sees nothing. */
static Bool observeHowShown( Object *obj, const Player *observer, const ThingTemplate **shown, const Player **shownOwner )
{
	if( !obj->testStatus( OBJECT_STATUS_STEALTHED ) || obj->testStatus( OBJECT_STATUS_DETECTED ) )
		return TRUE;
	if( observer->getRelationship( obj->getTeam() ) == ALLIES )
		return TRUE;
	if( !obj->isKindOf( KINDOF_DISGUISER ) )
		return FALSE;
	StealthUpdate *stealth = obj->getStealth();
	if( !obj->testStatus( OBJECT_STATUS_DISGUISED ) || stealth == NULL || !stealth->isDisguised() )
		return TRUE;
	*shown = stealth->getDisguisedTemplate();
	*shownOwner = ThePlayerList->getNthPlayer( stealth->getDisguisedPlayerIndex() );
	return TRUE;
}

static const CommandButton *cmdPowerButton( const Object *obj, const SpecialPowerTemplate *power );

/* The power's button is greyed or hidden (ControlBar::getCommandAvailability): the map's script turned the
	 object off, or it is disabled (underpowered, EMP, hacked and the rest), except a button that ignores
	 underpowered when that is the only cause.  SpecialPowerModule::doSpecialPower refuses a disabled source
	 too, and a disabled object's countdown stands still (getReadyFrame slides with the frame). */
static Bool powerSourceDisabled( const Object *obj, const SpecialPowerTemplate *tmpl )
{
	if (obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_DISABLED ) || obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNPOWERED ))
		return TRUE;
	if (!obj->isDisabled())
		return FALSE;
	const CommandButton *button = cmdPowerButton( obj, tmpl );
	const DisabledMaskType flags = obj->getDisabledFlags();
	return !(button && BitTest( button->getOptions(), IGNORES_UNDERPOWERED ) && flags.test( DISABLED_UNDERPOWERED ) && flags.count() == 1);
}

/* A power's countdown as observe reports it: ready, the frame it comes ready on (0 when ready) and the
	 share charged, 0 to 1.  Read only: a shared power's getters start the player's timer when none runs
	 yet, so that case is answered from the peek.  A disabled source is never ready, and its share is the
	 one its standing countdown says, not the module's percent, which keeps climbing when the disable
	 came without a pause. */
static void observePowerState( SpecialPowerModuleInterface *power, const SpecialPowerTemplate *tmpl, const Player *owner,
															 Bool building, Bool disabled, Bool *ready, UnsignedInt *readyFrame, Real *percent )
{
	UnsignedInt shared;
	if (tmpl->isSharedNSync() && !owner->peekSpecialPowerReadyFrame( tmpl, &shared ))
	{
		// what the getters would answer once they started the timer at this frame
		*ready = !building && !disabled;
		*readyFrame = TheGameLogic->getFrame();
		*percent = 1.0f;
	}
	else
	{
		*ready = power->isReady();
		*readyFrame = power->getReadyFrame();
		*percent = power->getPercentReady();
		if (disabled)
		{
			const UnsignedInt reload = owner->getSpecialPowerReloadTime( tmpl );
			const UnsignedInt now = TheGameLogic->getFrame();
			*ready = FALSE;
			*percent = reload == 0 || *readyFrame <= now ? 1.0f : 1.0f - (Real)(*readyFrame - now) / (Real)reload;
		}
	}
	if (building)
		*percent = 0.0f;
	*percent = *percent < 0.0f ? 0.0f : (*percent > 1.0f ? 1.0f : *percent);
	if (*ready)
		*readyFrame = 0;
}

/* The special powers an object carries, as observe lists them.  The owner gets every power they could
	 fire: not a script-only one, not one waiting on a science they lack, not one the match's rules refuse.
	 Anybody else gets only what the superweapon countdown shows every player (InGameUI's timer list): a
	 PublicTimer power on a finished structure. */
struct ObservePower
{
	AsciiString name;
	Bool ready;
	UnsignedInt readyFrame;
	Real percent;
	Bool disabled;	///< greyed by a disable, told to the owner only
};

static void observeCollectPowers( std::vector<ObservePower> &powers, Object *obj, const Player *owner, Bool own )
{
	powers.clear();
	if (owner == NULL)
		return;
	const Bool building = obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION );
	if (!own && (building || !obj->isKindOf( KINDOF_STRUCTURE )))
		return;
	for (BehaviorModule **module = obj->getBehaviorModules(); *module; ++module)
	{
		SpecialPowerModuleInterface *power = (*module)->getSpecialPower();
		const SpecialPowerTemplate *tmpl = power ? power->getSpecialPowerTemplate() : NULL;
		if (tmpl == NULL || ProRulesRefuseSpecialPower( owner, tmpl ))
			continue;
		const ScienceType science = own ? power->getRequiredScience() : tmpl->getRequiredScience();
		if (science != SCIENCE_INVALID && !owner->hasScience( science ))
			continue;
		if (own ? power->isScriptOnly() : !tmpl->hasPublicTimer())
			continue;

		ObservePower listed;
		const Bool disabled = powerSourceDisabled( obj, tmpl );
		observePowerState( power, tmpl, owner, building, disabled, &listed.ready, &listed.readyFrame, &listed.percent );
		listed.name = tmpl->getName();
		listed.disabled = disabled && own;
		powers.push_back( listed );
	}
}

static void observeAppendPowers( std::string &out, Object *obj, const Player *owner, Bool own )
{
	std::vector<ObservePower> powers;
	observeCollectPowers( powers, obj, owner, own );
	char piece[ 256 ];
	for (size_t i = 0; i < powers.size(); ++i)
	{
		const ObservePower &power = powers[ i ];
		snprintf( piece, sizeof( piece ), "%s{\"name\":\"%s\",\"ready\":%s,\"readyFrame\":%u,\"percent\":%.3f%s}",
							i ? "," : ",\"powers\":[", power.name.str(), power.ready ? "true" : "false", power.readyFrame, power.percent,
							power.disabled ? ",\"disabled\":true" : "" );
		out += piece;
	}
	if (!powers.empty())
		out += "]";
}

/* Every superweapon countdown the game shows every player, whoever owns it and whatever the fog: the
	 rule InGameUI::addSuperweapon and the timer loop in InGameUI::draw apply (a PublicTimer power on a
	 finished structure, its science held, not refused by Pro Rules or the superweapon setting, a shared
	 power once a player), read from the objects since that list is the client's.  No id and no position,
	 because the countdown shows neither.  A timer a map script hid lives only in the client's list and
	 is still listed. */
static void observeAppendPublicTimers( std::string &out )
{
	out += ",\"publicTimers\":[";
	std::set< std::pair<Int, const SpecialPowerTemplate *> > sharedListed;	// membership only; the order is the object list's
	char piece[ 256 ];
	Int listed = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Player *owner = obj->getControllingPlayer();
		if (owner == NULL || obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_STRUCTURE )
				|| obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
			continue;
		for (BehaviorModule **module = obj->getBehaviorModules(); *module; ++module)
		{
			SpecialPowerModuleInterface *power = (*module)->getSpecialPower();
			const SpecialPowerTemplate *tmpl = power ? power->getSpecialPowerTemplate() : NULL;
			if (tmpl == NULL || !tmpl->hasPublicTimer() || ProRulesRefuseSpecialPower( owner, tmpl ))
				continue;
			if (tmpl->getRequiredScience() != SCIENCE_INVALID && !owner->hasScience( tmpl->getRequiredScience() ))
				continue;
			if (tmpl->isSharedNSync() && !sharedListed.insert( std::make_pair( owner->getPlayerIndex(), tmpl ) ).second)
				continue;
			Bool ready;
			UnsignedInt readyFrame;
			Real percent;
			observePowerState( power, tmpl, owner, FALSE, powerSourceDisabled( obj, tmpl ), &ready, &readyFrame, &percent );
			const Int ownerSlot = ThePlayerList->getSlotIndex( owner->getPlayerIndex() );
			snprintf( piece, sizeof( piece ), "%s{\"owner\":%d,\"power\":\"%s\",\"readyFrame\":%u,\"percent\":%.3f}",
								listed ? "," : "", ownerSlot < 0 ? -1 : ownerSlot, tmpl->getName().str(), readyFrame, percent );
			out += piece;
			++listed;
		}
	}
	out += "]";
}

/* The names of the upgrades done: the player's own (obj NULL) or one object's. */
static void observeCollectUpgrades( std::vector<const char *> &names, const Player *player, const Object *obj )
{
	names.clear();
	for (UpgradeTemplate *tmpl = TheUpgradeCenter->firstUpgradeTemplate(); tmpl; tmpl = tmpl->friend_getNext())
	{
		const Bool done = obj ? tmpl->getUpgradeType() == UPGRADE_TYPE_OBJECT && obj->getObjectCompletedUpgradeMask().testForAny( tmpl->getUpgradeMask() )
										: tmpl->getUpgradeType() == UPGRADE_TYPE_PLAYER && player->getCompletedUpgradeMask().testForAny( tmpl->getUpgradeMask() );
		if (done)
			names.push_back( tmpl->getUpgradeName().str() );
	}
}

static void observeAppendUpgrades( std::string &out, const Player *player, const Object *obj )
{
	std::vector<const char *> names;
	observeCollectUpgrades( names, player, obj );
	out += ",\"upgrades\":[";
	for (size_t i = 0; i < names.size(); ++i)
	{
		out += i ? ",\"" : "\"";
		out += names[ i ];
		out += "\"";
	}
	out += "]";
}

/* The seat's own sight, one character a partition cell: '0' shrouded (never seen, or shrouded again by
	 a script or a shroud generator), '1' fogged (seen before, nobody looking now), '2' clear (in sight).
	 PartitionCell::getShroudStatusForPlayer, the logic's per-player shroud level the CRC folds in, not
	 the client's cached or "ever seen" answers.  Rows from the map's low y up, x fastest; cell (0,0)
	 starts at the world's (0,0).  Packed, the same grid is a byte a cell, 0, 1 or 2, in section SHRD. */
static void observeAppendShroud( std::string &out, Int playerIndex, ScenarioPackedReply *packed )
{
	const Int w = ThePartitionManager->getCellCountX();
	const Int h = ThePartitionManager->getCellCountY();
	char piece[ 128 ];
	snprintf( piece, sizeof( piece ), ",\"shroud\":{\"cell\":%.0f,\"w\":%d,\"h\":%d%s", ThePartitionManager->getCellSize(), w, h,
						packed ? "}" : ",\"data\":\"" );
	out += piece;
	const char zero = packed ? 0 : '0';
	std::string grid;
	std::string &cells = packed ? grid : out;
	cells.reserve( cells.size() + w * h + 4 );
	for (Int y = 0; y < h; ++y)
	{
		for (Int x = 0; x < w; ++x)
		{
			const CellShroudStatus status = ThePartitionManager->getCellAt( x, y )->getShroudStatusForPlayer( playerIndex );
			cells += (char)(zero + (status == CELLSHROUD_CLEAR ? 2 : (status == CELLSHROUD_FOGGED ? 1 : 0)));
		}
	}
	if (packed)
		packed->sections.push_back( std::make_pair( std::string( "SHRD" ), grid ) );
	else
		out += "\"}";
}

/* The packed observe's tables, little-endian as every platform the game builds for.  UNIT is one 56-byte
	 record a unit in the JSON's order; POWR, PROD and UPGR are a unit's powers, production queue and object
	 upgrades, each record naming its unit by its row in UNIT, rows in order; every name is an index into
	 STRS, the reply's own names, each ended by a zero byte. */
struct PackedUnit
{
	UnsignedInt id;
	UnsignedInt victim;
	Real x, y, facing, vx, vy, hp, hpMax, buildPercent;
	UnsignedInt kindOf;			///< bit k is kindNames[k]
	UnsignedShort name;			///< the template it shows
	Short owner;						///< slot, -1 for the map's own side
	UnsignedShort flags;		///< PACKED_UNIT_*
	UnsignedByte health;		///< 0 to 100
	UnsignedByte veterancy;
	UnsignedByte ready;			///< 0 to 100
	UnsignedByte unused[ 3 ];
};
static_assert( sizeof( PackedUnit ) == 56, "the packed unit record is 56 bytes" );

enum
{
	PACKED_UNIT_BUILDER = 1,					///< bits 0-1 the kind: 0 unit, 1 builder, 2 structure
	PACKED_UNIT_STRUCTURE = 2,
	PACKED_UNIT_VISIBLE = 1 << 2,			///< else a snapshot
	PACKED_UNIT_MOVING = 1 << 3,
	PACKED_UNIT_BUILDING = 1 << 4,
	PACKED_UNIT_DAMAGED = 1 << 5,			///< a snapshot below full health when last seen
	PACKED_UNIT_READY = 1 << 6,				///< ready is sent
	PACKED_UNIT_VICTIM = 1 << 7,			///< victim is sent
	PACKED_UNIT_PRODUCING = 1 << 8,		///< a producing list is sent, maybe empty
	PACKED_UNIT_UPGRADES = 1 << 9,		///< an upgrades list is sent
};

struct PackedPower
{
	UnsignedInt row;
	UnsignedInt readyFrame;
	Real percent;
	UnsignedShort name;
	UnsignedByte ready;
	UnsignedByte disabled;
};
static_assert( sizeof( PackedPower ) == 16, "the packed power record is 16 bytes" );

struct PackedEntry		///< a production queue entry, or an upgrade with percent 0
{
	UnsignedInt row;
	Real percent;
	UnsignedShort name;
	UnsignedShort unused;
};
static_assert( sizeof( PackedEntry ) == 12, "the packed entry record is 12 bytes" );

/* The reply's names, numbered in the order they first come up. */
struct PackedNames
{
	std::map<std::string, UnsignedShort, std::less<> > index;
	std::string table;

	UnsignedShort of( const char *name )
	{
		std::map<std::string, UnsignedShort, std::less<> >::const_iterator found = index.find( name );
		if (found != index.end())
			return found->second;
		const UnsignedShort next = (UnsignedShort)index.size();
		index[ name ] = next;
		table += name;
		table += '\0';
		return next;
	}
};

template <class Record> static void packRecord( std::string &out, const Record &record )
{
	out.append( (const char *)&record, sizeof( record ) );
}

/* The KindOf flags observe names, the ones a player sorts the field by. */
static const struct { KindOfType kind; const char *name; } OBSERVE_KINDS[] =
{
	{ KINDOF_INFANTRY, "INFANTRY" }, { KINDOF_VEHICLE, "VEHICLE" }, { KINDOF_AIRCRAFT, "AIRCRAFT" },
	{ KINDOF_STRUCTURE, "STRUCTURE" }, { KINDOF_DOZER, "DOZER" }, { KINDOF_HARVESTER, "HARVESTER" },
	{ KINDOF_COMMANDCENTER, "COMMANDCENTER" }, { KINDOF_FS_FACTORY, "FS_FACTORY" }, { KINDOF_FS_BARRACKS, "FS_BARRACKS" },
	{ KINDOF_FS_WARFACTORY, "FS_WARFACTORY" }, { KINDOF_FS_AIRFIELD, "FS_AIRFIELD" }, { KINDOF_FS_POWER, "FS_POWER" },
	{ KINDOF_POWERED, "POWERED" }, { KINDOF_FS_BASE_DEFENSE, "FS_BASE_DEFENSE" }, { KINDOF_FS_SUPERWEAPON, "FS_SUPERWEAPON" },
	{ KINDOF_TRANSPORT, "TRANSPORT" }, { KINDOF_HERO, "HERO" },
};

Bool ScenarioDrill_describeVisible( Int slot, Int maxObjects, std::string *members, ScenarioPackedReply *packed )
{
	Player *player = findPlayerForSlot( slot );
	if (player == NULL || slot == SCENARIO_CIVILIAN_SLOT)
		return FALSE;
	const Int me = player->getPlayerIndex();

	char piece[ 512 ];
	// the clock, so frames read as seconds: wall seconds and game seconds at this match's speed
	snprintf( piece, sizeof( piece ), "\"fps\":%d,\"gameFps\":%d,\"player\":{\"money\":%u,\"power\":{\"produced\":%d,\"consumed\":%d},\"rank\":%d,\"skillPoints\":%d,\"sciences\":[",
						(Int)LOGICFRAMES_PER_SECOND, (Int)LOGICFRAMES_PER_GAME_SECOND, player->getMoney()->countMoney(),
						player->getEnergy()->getProduction(), player->getEnergy()->getConsumption(), player->getRankLevel(),
						player->getSciencePurchasePoints() );
	std::string out( piece );
	const ScienceVec &sciences = player->getSciences();
	for (ScienceVec::const_iterator it = sciences.begin(); it != sciences.end(); ++it)
	{
		snprintf( piece, sizeof( piece ), "%s\"%s\"", it == sciences.begin() ? "" : ",", TheScienceStore->getInternalNameForScience( *it ).str() );
		out += piece;
	}
	out += "]";
	observeAppendUpgrades( out, player, NULL );
	// every seat, with what the score screen shows anybody: the side, the standing toward this seat, out or not
	out += "},\"players\":[";
	Int seats = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Int seat = ThePlayerList->getSlotIndex( i );
		Player *other = ThePlayerList->getNthPlayer( i );
		if (seat < 0 || other == NULL)
			continue;
		const char *relation = "self";
		if (other != player)
		{
			const Relationship standing = player->getRelationship( other->getDefaultTeam() );
			relation = standing == ALLIES ? "ally" : (standing == ENEMIES ? "enemy" : "neutral");
		}
		snprintf( piece, sizeof( piece ), "%s{\"slot\":%d,\"side\":\"%s\",\"relation\":\"%s\",\"defeated\":%s}", seats ? "," : "", seat,
							other->getSide().str(), relation, TheVictoryConditions->hasSinglePlayerBeenDefeated( other ) ? "true" : "false" );
		out += piece;
		++seats;
	}
	out += "]";
	observeAppendPublicTimers( out );
	if (!packed)
		out += ",\"units\":[";
	PackedNames names;
	std::string unitTable, powerTable, producingTable, upgradeTable;
	std::vector<ObservePower> powers;
	std::vector<const char *> upgrades;
	Int count = 0;
	Bool truncated = FALSE;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getTemplate() == NULL)
			continue;
		if (!(obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )
					|| obj->isKindOf( KINDOF_AIRCRAFT )) || obj->isKindOf( KINDOF_PROJECTILE ) || obj->isKindOf( KINDOF_INERT ))
			continue;

		const Player *owner = obj->getControllingPlayer();
		const ThingTemplate *shown = obj->getTemplate();
		const Player *shownOwner = owner;
		Bool visible = TRUE;
		Bool damagedWhenSeen = FALSE;	// a snapshot's memory: not at full health when it was last in sight
		if (owner != player)
		{
			// carried inside something: what the observer sees is the carrier
			PartitionData *partition = obj->friend_getPartitionData();
			if (partition == NULL || !observeHowShown( obj, player, &shown, &shownOwner ))
				continue;
			// the drawing's own answer, read without the cache, "ever seen" or ghost writes getShroudedStatus makes
			const ObjectShroudStatus status = obj->isKindOf( KINDOF_ALWAYS_VISIBLE ) ? OBJECTSHROUD_CLEAR : partition->peekShroudedStatus( me );
			visible = status == OBJECTSHROUD_CLEAR || status == OBJECTSHROUD_PARTIAL_CLEAR;
			if (!visible)
			{
				// a structure the logic remembers this player seeing, or a neutral one the fog shows from
				// the start; anything else out of sight is unknown
				if (obj->isUnknownTo( me ))
					continue;
				const ObjectSeenState *seen = obj->getSeenStateFor( me );
				if (seen)
				{
					damagedWhenSeen = !seen->atFullHealth;
					const Team *seenTeam = TheTeamFactory->findTeamByID( seen->teamID );
					if (seen->apparentPlayerIndex != ObjectSeenState::NO_APPARENT_PLAYER)
						shownOwner = ThePlayerList->getNthPlayer( seen->apparentPlayerIndex );
					else if (seenTeam)
						shownOwner = seenTeam->getControllingPlayer();
				}
			}
			else
			{
				// a garrison that hides its occupants shows the owner it pretends to
				const ContainModuleInterface *contain = obj->getContain();
				const Player *apparent = contain ? contain->getApparentControllingPlayer( player ) : NULL;
				if (apparent)
					shownOwner = apparent;
			}
		}

		if (count >= maxObjects)
		{
			truncated = TRUE;
			continue;
		}

		const Bool structure = obj->isKindOf( KINDOF_STRUCTURE );
		AIUpdateInterface *ai = obj->getAI();
		const Bool builder = !structure && ai && ai->getDozerAIInterface();
		const Int ownerSlot = shownOwner ? ThePlayerList->getSlotIndex( shownOwner->getPlayerIndex() ) : -1;
		if (packed)
		{
			// the same fields as the JSON below, as one record and its side tables
			PackedUnit unit;
			memset( &unit, 0, sizeof( unit ) );
			unit.id = (UnsignedInt)obj->getID();
			unit.name = names.of( shown->getName().str() );
			unit.owner = (Short)(ownerSlot < 0 ? -1 : ownerSlot);
			unit.x = obj->getPosition()->x;
			unit.y = obj->getPosition()->y;
			unit.flags = (UnsignedShort)(structure ? PACKED_UNIT_STRUCTURE : (builder ? PACKED_UNIT_BUILDER : 0));
			const UnsignedInt row = (UnsignedInt)count;
			if (visible)
			{
				const BodyModuleInterface *body = obj->getBodyModule();
				const Real maxHealth = body ? body->getMaxHealth() : 0.0f;
				Int health = maxHealth > 0.0f ? (Int)(100.0f * body->getHealth() / maxHealth + 0.5f) : 100;
				unit.health = (UnsignedByte)(health < 0 ? 0 : (health > 100 ? 100 : health));
				const PhysicsBehavior *physics = obj->getPhysics();
				const Coord3D *velocity = physics ? physics->getVelocity() : NULL;
				unit.facing = obj->getOrientation();
				unit.vx = velocity ? velocity->x : 0.0f;
				unit.vy = velocity ? velocity->y : 0.0f;
				unit.flags |= PACKED_UNIT_VISIBLE | (ai && ai->isMoving() ? PACKED_UNIT_MOVING : 0);
				if (obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
				{
					Real built = obj->getConstructionPercent() / 100.0f;
					unit.buildPercent = built < 0.0f ? 0.0f : (built > 1.0f ? 1.0f : built);
					unit.flags |= PACKED_UNIT_BUILDING;
				}
				unit.hp = body ? body->getHealth() : 0.0f;
				unit.hpMax = maxHealth;
				unit.veterancy = (UnsignedByte)obj->getVeterancyLevel();
				for (Int k = 0; k < ARRAY_SIZE( OBSERVE_KINDS ); ++k)
					if (shown->isKindOf( OBSERVE_KINDS[ k ].kind ))
						unit.kindOf |= 1u << k;
				observeCollectPowers( powers, obj, owner, owner == player );
				for (size_t i = 0; i < powers.size(); ++i)
				{
					PackedPower record;
					record.row = row;
					record.readyFrame = powers[ i ].readyFrame;
					record.percent = powers[ i ].percent;
					record.name = names.of( powers[ i ].name.str() );
					record.ready = powers[ i ].ready ? 1 : 0;
					record.disabled = powers[ i ].disabled ? 1 : 0;
					packRecord( powerTable, record );
				}
				const ProductionUpdateInterface *queue = owner == player && structure ? obj->getProductionUpdateInterface() : NULL;
				if (queue)
				{
					unit.flags |= PACKED_UNIT_PRODUCING;
					for (const ProductionEntry *entry = queue->firstProduction(); entry; entry = queue->nextProduction( entry ))
					{
						PackedEntry record;
						record.row = row;
						record.percent = entry->getPercentComplete() / 100.0f;
						record.name = names.of( entry->getProductionObject() ? entry->getProductionObject()->getName().str()
							: (entry->getProductionUpgrade() ? entry->getProductionUpgrade()->getUpgradeName().str() : "") );
						record.unused = 0;
						packRecord( producingTable, record );
					}
				}
				if (owner == player)
				{
					const Weapon *weapon = obj->getCurrentWeapon();
					if (weapon)
					{
						Weapon::StatusPeek peek;
						unit.ready = (UnsignedByte)(Int)(100.0f * weapon->getPercentReadyToFire() + 0.5f);
						unit.flags |= PACKED_UNIT_READY;
					}
					if (ai)
					{
						const Object *victim = ai->getCurrentVictim();
						unit.victim = victim ? (UnsignedInt)victim->getID() : 0;
						unit.flags |= PACKED_UNIT_VICTIM;
					}
					if (obj->getObjectCompletedUpgradeMask().any())
					{
						unit.flags |= PACKED_UNIT_UPGRADES;
						observeCollectUpgrades( upgrades, player, obj );
						for (size_t i = 0; i < upgrades.size(); ++i)
						{
							PackedEntry record;
							record.row = row;
							record.percent = 0.0f;
							record.name = names.of( upgrades[ i ] );
							record.unused = 0;
							packRecord( upgradeTable, record );
						}
					}
				}
			}
			else if (damagedWhenSeen)
				unit.flags |= PACKED_UNIT_DAMAGED;
			packRecord( unitTable, unit );
			++count;
			continue;
		}
		snprintf( piece, sizeof( piece ), "%s{\"id\":%d,\"template\":\"%s\",\"owner\":%d,\"x\":%.0f,\"y\":%.0f,\"kind\":\"%s\",\"vis\":\"%s\"",
							count ? "," : "", obj->getID(), shown->getName().str(), ownerSlot < 0 ? -1 : ownerSlot, obj->getPosition()->x,
							obj->getPosition()->y, structure ? "structure" : (builder ? "builder" : "unit"), visible ? "visible" : "snapshot" );
		out += piece;
		if (visible)
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			const Real maxHealth = body ? body->getMaxHealth() : 0.0f;
			Int health = maxHealth > 0.0f ? (Int)(100.0f * body->getHealth() / maxHealth + 0.5f) : 100;
			health = health < 0 ? 0 : (health > 100 ? 100 : health);
			const PhysicsBehavior *physics = obj->getPhysics();
			const Coord3D *velocity = physics ? physics->getVelocity() : NULL;
			snprintf( piece, sizeof( piece ), ",\"health\":%d,\"facing\":%.3f,\"vx\":%.3f,\"vy\":%.3f,\"moving\":%d", health,
								obj->getOrientation(), velocity ? velocity->x : 0.0f, velocity ? velocity->y : 0.0f, ai && ai->isMoving() ? 1 : 0 );
			out += piece;
			// scaffolding is drawn for anyone who sees it, a site a dozer has only placed included (it is an object at 0)
			if (obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
			{
				Real built = obj->getConstructionPercent() / 100.0f;
				built = built < 0.0f ? 0.0f : (built > 1.0f ? 1.0f : built);
				snprintf( piece, sizeof( piece ), ",\"building\":true,\"buildPercent\":%.3f", built );
				out += piece;
			}
			else
				out += ",\"building\":false";
			snprintf( piece, sizeof( piece ), ",\"hp\":%.2f,\"hpMax\":%.2f,\"veterancy\":%d,\"kindOf\":[", body ? body->getHealth() : 0.0f, maxHealth,
								(Int)obj->getVeterancyLevel() );
			out += piece;
			Int kinds = 0;
			for (Int k = 0; k < ARRAY_SIZE( OBSERVE_KINDS ); ++k)
			{
				// the template it shows, so a disguise keeps its secret
				if (!shown->isKindOf( OBSERVE_KINDS[ k ].kind ))
					continue;
				snprintf( piece, sizeof( piece ), "%s\"%s\"", kinds ? "," : "", OBSERVE_KINDS[ k ].name );
				out += piece;
				++kinds;
			}
			out += "]";
			observeAppendPowers( out, obj, owner, owner == player );
			if (owner == player && structure)
			{
				const ProductionUpdateInterface *queue = obj->getProductionUpdateInterface();
				if (queue)
				{
					out += ",\"producing\":[";
					Int entries = 0;
					for (const ProductionEntry *entry = queue->firstProduction(); entry; entry = queue->nextProduction( entry ))
					{
						const char *name = entry->getProductionObject() ? entry->getProductionObject()->getName().str()
														 : (entry->getProductionUpgrade() ? entry->getProductionUpgrade()->getUpgradeName().str() : "");
						snprintf( piece, sizeof( piece ), "%s{\"name\":\"%s\",\"percent\":%.3f}", entries ? "," : "", name,
											entry->getPercentComplete() / 100.0f );
						out += piece;
						++entries;
					}
					out += "]";
				}
			}
			if (owner == player)
			{
				const Weapon *weapon = obj->getCurrentWeapon();
				if (weapon)
				{
					Weapon::StatusPeek peek;
					snprintf( piece, sizeof( piece ), ",\"ready\":%d", (Int)(100.0f * weapon->getPercentReadyToFire() + 0.5f) );
					out += piece;
				}
				if (ai)
				{
					const Object *victim = ai->getCurrentVictim();
					snprintf( piece, sizeof( piece ), ",\"victim\":%d", victim ? (Int)victim->getID() : 0 );
					out += piece;
				}
				if (obj->getObjectCompletedUpgradeMask().any())
					observeAppendUpgrades( out, player, obj );
			}
		}
		else
			out += damagedWhenSeen ? ",\"damaged\":true" : ",\"damaged\":false";
		out += "}";
		++count;
	}

	snprintf( piece, sizeof( piece ), "%s,\"count\":%d,\"truncated\":%s", packed ? "" : "]", count, truncated ? "true" : "false" );
	out += piece;
	if (packed)
	{
		out += ",\"kindNames\":[";
		for (Int k = 0; k < ARRAY_SIZE( OBSERVE_KINDS ); ++k)
		{
			out += k ? ",\"" : "\"";
			out += OBSERVE_KINDS[ k ].name;
			out += "\"";
		}
		out += "]";
		packed->sections.push_back( std::make_pair( std::string( "UNIT" ), unitTable ) );
		packed->sections.push_back( std::make_pair( std::string( "STRS" ), names.table ) );
		packed->sections.push_back( std::make_pair( std::string( "POWR" ), powerTable ) );
		packed->sections.push_back( std::make_pair( std::string( "PROD" ), producingTable ) );
		packed->sections.push_back( std::make_pair( std::string( "UPGR" ), upgradeTable ) );
	}
	observeAppendShroud( out, me, packed );
	members->swap( out );
	return TRUE;
}

/* -control's mapinfo: what does not change in a match, asked once.  Every grid is one string, rows from
	 the map's low y up, x fastest, on the pathfinder's cells (PATHFIND_CELL_SIZE_F world units, cell (0,0)
	 at the world's (0,0), the heightmap's own spacing). */
Bool ScenarioDrill_describeMap( std::string *members, ScenarioPackedReply *packed )
{
	if (TheAI == NULL || TheAI->pathfinder() == NULL || TheTerrainLogic == NULL)
		return FALSE;
	Pathfinder *pathfinder = TheAI->pathfinder();
	const ICoord2D *last = pathfinder->getExtent();
	const Int cols = last->x + 1;
	const Int rows = last->y + 1;
	Region3D playable, withBorder;
	TheTerrainLogic->getExtent( &playable );
	TheTerrainLogic->getExtentIncludingBorder( &withBorder );

	std::string out( "\"map\":\"" );
	for (const char *c = TheGlobalData->m_mapName.str(); *c; ++c)
	{
		if (*c == '\\' || *c == '"')
			out += '\\';
		out += *c;
	}
	char piece[ 512 ];
	snprintf( piece, sizeof( piece ), "\",\"x0\":%.0f,\"y0\":%.0f,\"width\":%.0f,\"height\":%.0f,\"border\":%.0f,\"cell\":%.0f,\"cols\":%d,\"rows\":%d,\"heightScale\":%.4f",
						playable.lo.x, playable.lo.y, playable.width(), playable.height(), -withBorder.lo.x, PATHFIND_CELL_SIZE_F, cols, rows,
						MAP_HEIGHT_SCALE );
	out += piece;

	// each seat's start in seat order (null where the seat has none), then every start the map has
	out += ",\"startPositions\":[";
	Int maxSeat = -1;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		maxSeat = max( maxSeat, ThePlayerList->getSlotIndex( i ) );
	AsciiString waypointName;
	for (Int seat = 0; seat <= maxSeat; ++seat)
	{
		Player *player = findPlayerForSlot( seat );
		const Waypoint *start = NULL;
		if (player)
		{
			waypointName.format( "Player_%d_Start", player->getMpStartIndex() + 1 );
			start = TheTerrainLogic->getWaypointByName( waypointName );
		}
		if (start)
			snprintf( piece, sizeof( piece ), "%s[%.0f,%.0f]", seat ? "," : "", start->getLocation()->x, start->getLocation()->y );
		else
			snprintf( piece, sizeof( piece ), "%snull", seat ? "," : "" );
		out += piece;
	}
	out += "],\"mapStarts\":[";
	for (Int n = 1; ; ++n)
	{
		waypointName.format( "Player_%d_Start", n );
		const Waypoint *start = TheTerrainLogic->getWaypointByName( waypointName );
		if (start == NULL)
			break;
		snprintf( piece, sizeof( piece ), "%s[%.0f,%.0f]", n > 1 ? "," : "", start->getLocation()->x, start->getLocation()->y );
		out += piece;
	}
	out += "]";

	/* pathing: the ground cell's PathfindCell::CellType as a digit, now: 0 clear, 1 water, 2 cliff, 3 rubble,
		 4 structure, 5 impassable bridge piece, 6 impassable.  A ground unit crosses 0 and 3.
		 buildable: '1' where the terrain lets a foundation stand, by construct's per-sample test
		 (checkSampleBuildLocation): not water, cliff or impassable, no tile that restricts construction, off
		 the map's edge margin, and the cell's four corners within AllowedHeightVariationForBuilding.  A
		 footprint wider than a cell can still fail on flatness, and objects are not in it (buildspot is).
		 elevation: the terrain height at each cell's low corner, a heightmap point, as two hex digits, the
		 height being that number times heightScale.
		 Packed, GRID is a byte a cell, the pathing type in bits 0-2 and buildable in bit 3, and ELEV a byte a
		 cell, the height level. */
	const Int cells = cols * rows;
	std::string pathing, buildable, elevation, grid, levels;
	if (packed)
	{
		grid.reserve( cells );
		levels.reserve( cells );
	}
	else
	{
		pathing.reserve( cells );
		buildable.reserve( cells );
		elevation.reserve( 2 * cells );
	}
	static const char HEX[] = "0123456789abcdef";
	const Real margin = TheGlobalData->m_MinDistFromEdgeOfMapForBuild;
	for (Int y = 0; y < rows; ++y)
	{
		for (Int x = 0; x < cols; ++x)
		{
			const PathfindCell *cell = pathfinder->getCell( LAYER_GROUND, x, y );
			const Int type = cell ? (Int)cell->getType() : (Int)PathfindCell::CELL_IMPASSABLE;

			const Real wx = x * PATHFIND_CELL_SIZE_F, wy = y * PATHFIND_CELL_SIZE_F;
			const Real z = TheTerrainLogic->getGroundHeight( wx, wy );
			Int level = REAL_TO_INT_FLOOR( z / MAP_HEIGHT_SCALE + 0.5f );
			level = level < 0 ? 0 : (level > 255 ? 255 : level);
			if (packed)
				levels += (char)level;
			else
			{
				pathing += (char)('0' + type);
				elevation += HEX[ level >> 4 ];
				elevation += HEX[ level & 15 ];
			}

			Bool ok = type != PathfindCell::CELL_WATER && type != PathfindCell::CELL_CLIFF && type != PathfindCell::CELL_IMPASSABLE
				&& wx >= playable.lo.x + margin && wx + PATHFIND_CELL_SIZE_F <= playable.hi.x - margin
				&& wy >= playable.lo.y + margin && wy + PATHFIND_CELL_SIZE_F <= playable.hi.y - margin;
			if (ok)
			{
				const Bool restricted = TheTerrainLogic->isConstructionRestrictedAt( wx + 0.5f * PATHFIND_CELL_SIZE_F, wy + 0.5f * PATHFIND_CELL_SIZE_F );
				const Bool hasShallows = TheTerrainLogic->getWadeDepth() > 0.0f;	// clear cells under water
				Bool wet = FALSE;
				Real lo = z, hi = z;
				for (Int corner = 0; corner < 4; ++corner)
				{
					const Real cx = wx + (corner & 1) * PATHFIND_CELL_SIZE_F, cy = wy + (corner >> 1) * PATHFIND_CELL_SIZE_F;
					const Real cz = TheTerrainLogic->getGroundHeight( cx, cy );
					lo = min( lo, cz );
					hi = max( hi, cz );
					wet = wet || (hasShallows && TheTerrainLogic->isUnderwater( cx, cy ));
				}
				ok = !restricted && !wet && hi - lo <= TheGlobalData->m_allowedHeightVariationForBuilding;
			}
			if (packed)
				grid += (char)(type | (ok ? 8 : 0));
			else
				buildable += ok ? '1' : '0';
		}
	}
	if (packed)
	{
		packed->sections.push_back( std::make_pair( std::string( "GRID" ), grid ) );
		packed->sections.push_back( std::make_pair( std::string( "ELEV" ), levels ) );
	}
	else
		out += ",\"pathing\":\"" + pathing + "\",\"buildable\":\"" + buildable + "\",\"elevation\":\"" + elevation + "\"";
	members->swap( out );
	return TRUE;
}

Bool ScenarioDrill_findBuildSpot( Int slot, const AsciiString &templateName, Real x, Real y, Real radius,
																	Coord3D *found, AsciiString *why )
{
	Player *player = findPlayerForSlot( slot );
	if (player == NULL || slot == SCENARIO_CIVILIAN_SLOT)
	{
		why->format( "nobody who builds is sitting in slot %d", slot );
		return FALSE;
	}
	const ThingTemplate *build = TheThingFactory->findTemplate( templateName, FALSE );
	if (build == NULL)
	{
		why->format( "no template named %s", templateName.str() );
		return FALSE;
	}

	// the builder construct would send, so the overlap and path tests answer for the same one; a human's
	// shroud test needs one, so without a builder there is nothing to ask
	Coord3D centre;
	centre.x = x;
	centre.y = y;
	centre.z = TheTerrainLogic->getGroundHeight( x, y );
	Int builders = 0, capable = 0;
	Object *anyBuilder = NULL;
	Object *builder = controlPickBuilder( player, build, centre, TRUE, &builders, &capable, NULL, &anyBuilder );
	if (builder == NULL)
		builder = controlPickBuilder( player, build, centre, FALSE, &builders, &capable, NULL, &anyBuilder );
	if (builder == NULL)
	{
		if (builders == 0)
			why->format( "slot %d has no builder", slot );
		else
			*why = controlRefusal( anyBuilder, build, CANMAKE_NO_PREREQ );
		return FALSE;
	}

	/* Every point of a grid over the circle, nearest first.  A pathfind cell apart, coarser on a wide
		 circle so a search stays near 12000 checks; ties broken on y then x so the answer is the same
		 every time it is asked. */
	// ponytail: a flat sorted grid; a ring walk that stops at the first legal ring if this ever shows up in a profile
	const Real step = radius > 600.0f ? radius / 60.0f : PATHFIND_CELL_SIZE_F;
	const Int reach = (Int)(radius / step);
	struct Candidate { Real distSqr; Int dy; Int dx; };
	std::vector<Candidate> candidates;
	for (Int dy = -reach; dy <= reach; ++dy)
	{
		for (Int dx = -reach; dx <= reach; ++dx)
		{
			const Real distSqr = (dx * step) * (dx * step) + (dy * step) * (dy * step);
			if (distSqr > radius * radius)
				continue;
			Candidate c = { distSqr, dy, dx };
			candidates.push_back( c );
		}
	}
	struct CandidateIsNearer
	{
		bool operator()( const Candidate &a, const Candidate &b ) const
		{
			if (a.distSqr != b.distSqr)
				return a.distSqr < b.distSqr;
			return a.dy != b.dy ? a.dy < b.dy : a.dx < b.dx;
		}
	};
	std::sort( candidates.begin(), candidates.end(), CandidateIsNearer() );

	const UnsignedInt flags = controlBuildFlags( player );
	Bool ok = FALSE;
	for (size_t i = 0; i < candidates.size() && !ok; ++i)
	{
		Coord3D pos;
		pos.x = x + candidates[ i ].dx * step;
		pos.y = y + candidates[ i ].dy * step;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
		if (TheBuildAssistant->isLocationLegalToBuild( &pos, build, 0.0f, flags, builder, NULL ) == LBC_OK)
		{
			*found = pos;
			ok = TRUE;
		}
	}
	TheTerrainVisual->removeAllBibs();	// the checks' red feedback, client only
	if (!ok)
		why->format( "no legal spot for %s within %.0f of (%.0f,%.0f)", build->getName().str(), radius, x, y );
	return ok;
}

// ------------------------------------------------------------------------------------------------
// -control's cmd: a seat's orders as the messages its own clicks would make
// ------------------------------------------------------------------------------------------------
//
// Everything else the socket orders acts on the world from inside a frame, outside the command
// stream.  cmd builds the GameMessages a player's selection and clicks put on TheCommandList, stamped
// with the seat's player index, and ControlServer appends them in the next logic frame: the recorder
// writes them down, a replay plays them back, and the dispatcher checks them as it checks anyone's.
// The checks made here are the ones that live only in the interface (which buttons an object has, a
// placement's path and revealed ground, a power's countdown, only clicking on what the seat can see),
// and the dispatcher's own, repeated only so a refusal comes back in words.  Nothing here writes logic
// state: it runs on the render pass, where a write would be this machine's alone.

typedef std::vector<GameMessage *> CmdMessages;

static GameMessage *cmdAppend( CmdMessages *out, GameMessage::Type type, const Player *player )
{
	GameMessage *msg = newInstance( GameMessage )( type );
	msg->friend_setPlayerIndex( player->getPlayerIndex() );
	out->push_back( msg );
	return msg;
}

/** "#12,40" or "12": object ids, digits only and at most nine each (no strtoul: its long differs). */
static Bool cmdParseIds( const AsciiString &token, std::vector<ObjectID> *ids )
{
	const char *at = token.str();
	if (*at == SCENARIO_COMMENT_CHAR)
		++at;
	for (;;)
	{
		Int id = 0, digits = 0;
		for (; *at >= '0' && *at <= '9'; ++at)
		{
			if (++digits > 9)
				return FALSE;
			id = id * 10 + (*at - '0');
		}
		if (digits == 0)
			return FALSE;
		ids->push_back( (ObjectID)id );
		if (*at == 0)
			return TRUE;
		if (*at != ',')
			return FALSE;
		++at;
	}
}

static Bool cmdParseReal( const AsciiString &token, Real *value )
{
	char *end = NULL;
	const double read = strtod( token.str(), &end );
	if (token.isEmpty() || end == NULL || *end != 0)
		return FALSE;
	*value = (Real)read;
	return TRUE;
}

/** A point on the ground the seat could click: inside the playable area. */
static Bool cmdParsePoint( const AsciiString &xToken, const AsciiString &yToken, Coord3D *pos, AsciiString *why )
{
	if (!cmdParseReal( xToken, &pos->x ) || !cmdParseReal( yToken, &pos->y ))
	{
		why->format( "%s %s is not a point", xToken.str(), yToken.str() );
		return FALSE;
	}
	Region3D extent;
	TheTerrainLogic->getExtent( &extent );
	if (pos->x < extent.lo.x || pos->x > extent.hi.x || pos->y < extent.lo.y || pos->y > extent.hi.y)
	{
		why->format( "(%.0f,%.0f) is off the map", pos->x, pos->y );
		return FALSE;
	}
	pos->z = TheTerrainLogic->getGroundHeight( pos->x, pos->y );
	return TRUE;
}

/** The seat's own living object by id, one it could have selected; NULL with why set otherwise.  The
	  shortcut bar fires a power from an object no click reaches, so a power's order does not ask that. */
static Object *cmdOwnObject( const Player *player, ObjectID id, AsciiString *why, Bool mustBeSelectable = TRUE )
{
	Object *obj = TheGameLogic->findObjectByID( id );
	if (obj == NULL || obj->isEffectivelyDead())
		why->format( "no living object %d", (Int)id );
	else if (obj->getControllingPlayer() != player)
		why->format( "%s %d is not the seat's", obj->getTemplate()->getName().str(), (Int)id );
	else if (mustBeSelectable && !obj->isSelectable())
		why->format( "%s %d cannot be selected", obj->getTemplate()->getName().str(), (Int)id );
	else
		return obj;
	return NULL;
}

/** Someone's object the seat could click on: alive, and in its sight or remembered (Object::isUnknownTo,
	  the rule the dispatcher's blind-order witness counts by). */
static Object *cmdSeenObject( const Player *player, ObjectID id, AsciiString *why )
{
	Object *obj = TheGameLogic->findObjectByID( id );
	if (obj == NULL || obj->isEffectivelyDead())
		why->format( "no living object %d", (Int)id );
	else if (obj->getControllingPlayer() != player && obj->isUnknownTo( player->getPlayerIndex() ))
		why->format( "%s %d is out of the seat's sight", obj->getTemplate()->getName().str(), (Int)id );
	else
		return obj;
	return NULL;
}

/** The units of a group order: every id the seat's, selectable and able to take an order. */
static Bool cmdGatherUnits( const Player *player, const AsciiString &token, std::vector<ObjectID> *ids, AsciiString *why )
{
	if (!cmdParseIds( token, ids ))
	{
		why->format( "%s is not a list of ids (#12,40)", token.str() );
		return FALSE;
	}
	for (size_t i = 0; i < ids->size(); ++i)
	{
		Object *obj = cmdOwnObject( player, (*ids)[ i ], why );
		if (obj == NULL)
			return FALSE;
		if (obj->getAI() == NULL)
		{
			why->format( "%s %d takes no orders", obj->getTemplate()->getName().str(), (Int)obj->getID() );
			return FALSE;
		}
	}
	return TRUE;
}

/** What a click on units does first: the old selection goes and these become it, so an order whose
	  units all died before its frame reaches nobody rather than whatever was selected before. */
static void cmdSelect( CmdMessages *out, const Player *player, const std::vector<ObjectID> &ids )
{
	cmdAppend( out, GameMessage::MSG_DESTROY_SELECTED_GROUP, player );
	GameMessage *msg = cmdAppend( out, GameMessage::MSG_CREATE_SELECTED_GROUP, player );
	msg->appendBooleanArgument( TRUE );
	for (size_t i = 0; i < ids.size(); ++i)
		msg->appendObjectIDArgument( ids[ i ] );
}

/** The button that fires this power from the object: its own command set's, else a shortcut bar's, which
	  fires the general's powers from wherever they live.  NULL when no button fires it. */
static const CommandButton *cmdPowerButton( const Object *obj, const SpecialPowerTemplate *power )
{
	const CommandSet *set = TheCommandStore->findCommandSet( obj->getCommandSetString() );
	for (Int i = 0; set != NULL && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton( i );
		if (button && button->getSpecialPowerTemplate() == power && !BitTest( button->getOptions(), SCRIPT_ONLY ))
			return button;
	}
	for (const CommandButton *button = TheCommandStore->getCommandButtons(); button; button = button->getNext())
	{
		const Bool isShortcut = button->getCommandType() == GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT
			|| button->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT;
		if (isShortcut && button->getSpecialPowerTemplate() == power && !BitTest( button->getOptions(), SCRIPT_ONLY ))
			return button;
	}
	return NULL;
}

/** The order words after the slot, checked and turned into messages.  FALSE with why on a refusal. */
static Bool cmdBuild( const Player *constPlayer, const AsciiString *tokens, Int count, Int slot, CmdMessages *out,
											Int *queued, AsciiString *why )
{
	Player *player = const_cast<Player *>( constPlayer );
	const AsciiString &order = tokens[ 0 ];
	std::vector<ObjectID> ids;
	Coord3D pos;
	pos.zero();
	*queued = 1;

	/* A selection alone, and a move for whatever the seat has selected: two clicks apart, as a player makes
		 them.  A co-op mission keeps a selection per seat, which these two are how a script proves. */
	if (order == "select")
	{
		if (count != 2)
		{
			why->set( "select <ids>" );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ))
			return FALSE;
		cmdSelect( out, player, ids );
		*queued = 0;
		return TRUE;
	}
	if (order == "moveselected")
	{
		if (count != 3)
		{
			why->set( "moveselected <x> <y>" );
			return FALSE;
		}
		if (!cmdParsePoint( tokens[ 1 ], tokens[ 2 ], &pos, why ))
			return FALSE;
		cmdAppend( out, GameMessage::MSG_DO_MOVETO, player )->appendLocationArgument( pos );
		return TRUE;
	}

	// the group orders: a selection, then one message for all of it
	const Bool isMove = order == "move", isAttackMove = order == "attackmove", isForceGround = order == "forceattack";
	if (isMove || isAttackMove || isForceGround)
	{
		if (count != 4)
		{
			why->format( "%s <ids> <x> <y>", order.str() );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ) || !cmdParsePoint( tokens[ 2 ], tokens[ 3 ], &pos, why ))
			return FALSE;
		cmdSelect( out, player, ids );
		cmdAppend( out, isMove ? GameMessage::MSG_DO_MOVETO : isAttackMove ? GameMessage::MSG_DO_ATTACKMOVETO
							 : GameMessage::MSG_DO_FORCE_ATTACK_GROUND, player )->appendLocationArgument( pos );
		return TRUE;
	}
	if (order == "stop")
	{
		if (count != 2)
		{
			why->set( "stop <ids>" );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ))
			return FALSE;
		cmdSelect( out, player, ids );
		cmdAppend( out, GameMessage::MSG_DO_STOP, player );
		return TRUE;
	}
	if (order == "attack" || order == "enter")
	{
		const Bool attack = order == "attack";
		std::vector<ObjectID> target;
		if (count != 3 || !cmdParseIds( tokens[ 2 ], &target ) || target.size() != 1)
		{
			why->format( "%s <ids> <%s>", order.str(), attack ? "targetId" : "containerId" );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ))
			return FALSE;
		Object *goal = cmdSeenObject( player, target[ 0 ], why );
		if (goal == NULL)
			return FALSE;
		if (attack && goal->getControllingPlayer() == player)
		{
			why->format( "%s %d is the seat's own: forceattack is the order for that", goal->getTemplate()->getName().str(), (Int)goal->getID() );
			return FALSE;
		}
		if (!attack)
		{
			Bool fits = FALSE;
			for (size_t i = 0; i < ids.size() && !fits; ++i)
				fits = TheActionManager->canEnterObject( TheGameLogic->findObjectByID( ids[ i ] ), goal, CMD_FROM_PLAYER, CHECK_CAPACITY );
			if (!fits)
			{
				why->format( "none of them can get into %s %d", goal->getTemplate()->getName().str(), (Int)goal->getID() );
				return FALSE;
			}
		}
		cmdSelect( out, player, ids );
		GameMessage *msg = cmdAppend( out, attack ? GameMessage::MSG_DO_ATTACK_OBJECT : GameMessage::MSG_ENTER, player );
		if (!attack)
			msg->appendObjectIDArgument( INVALID_ID );	// the selection, as CommandXlat's enter sends it
		msg->appendObjectIDArgument( goal->getID() );
		return TRUE;
	}
	if (order == "dock")
	{
		// a right click on a supply pile or the seat's supply center with gatherers selected (CommandXlat's
		// MSG_DOCK, offered only when every selected unit passes canDockAt)
		std::vector<ObjectID> target;
		if (count != 3 || !cmdParseIds( tokens[ 2 ], &target ) || target.size() != 1)
		{
			why->set( "dock <ids> <targetId>" );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ))
			return FALSE;
		Object *goal = cmdSeenObject( player, target[ 0 ], why );
		if (goal == NULL)
			return FALSE;
		for (size_t i = 0; i < ids.size(); ++i)
		{
			const Object *unit = TheGameLogic->findObjectByID( ids[ i ] );
			if (!TheActionManager->canDockAt( unit, goal, CMD_FROM_PLAYER ))
			{
				why->format( "%s %d cannot dock at %s %d", unit->getTemplate()->getName().str(), (Int)unit->getID(),
										 goal->getTemplate()->getName().str(), (Int)goal->getID() );
				return FALSE;
			}
		}
		cmdSelect( out, player, ids );
		cmdAppend( out, GameMessage::MSG_DOCK, player )->appendObjectIDArgument( goal->getID() );
		return TRUE;
	}
	if (order == "guard")
	{
		if (count != 3 && count != 4)
		{
			why->set( "guard <ids> <x> <y> | guard <ids> #<targetId>" );
			return FALSE;
		}
		if (!cmdGatherUnits( player, tokens[ 1 ], &ids, why ))
			return FALSE;
		if (count == 3)
		{
			std::vector<ObjectID> target;
			if (tokens[ 2 ].str()[ 0 ] != SCENARIO_COMMENT_CHAR || !cmdParseIds( tokens[ 2 ], &target ) || target.size() != 1)
			{
				why->set( "guard <ids> #<targetId>" );
				return FALSE;
			}
			Object *goal = cmdSeenObject( player, target[ 0 ], why );
			if (goal == NULL)
				return FALSE;
			cmdSelect( out, player, ids );
			GameMessage *msg = cmdAppend( out, GameMessage::MSG_DO_GUARD_OBJECT, player );
			msg->appendObjectIDArgument( goal->getID() );
			msg->appendIntegerArgument( GUARDMODE_NORMAL );
			return TRUE;
		}
		if (!cmdParsePoint( tokens[ 2 ], tokens[ 3 ], &pos, why ))
			return FALSE;
		cmdSelect( out, player, ids );
		GameMessage *msg = cmdAppend( out, GameMessage::MSG_DO_GUARD_POSITION, player );
		msg->appendLocationArgument( pos );
		msg->appendIntegerArgument( GUARDMODE_NORMAL );
		return TRUE;
	}

	// the rest name one object of the seat's, or none
	if (order == "science")
	{
		if (count != 2)
		{
			why->set( "science <SCIENCE_Name>" );
			return FALSE;
		}
		ScienceType science = SCIENCE_INVALID;
		Int cost = 0;
		*why = controlScienceRefusal( tokens[ 1 ], player, slot, &science, &cost );
		if (why->isNotEmpty())
			return FALSE;
		cmdAppend( out, GameMessage::MSG_PURCHASE_SCIENCE, player )->appendIntegerArgument( TheScienceStore->getScienceMessageID( science ) );
		return TRUE;
	}
	if (order == "sell")
	{
		if (count != 2)
		{
			why->set( "sell <id>" );
			return FALSE;
		}
		Object *obj = NULL;
		*why = controlSellRefusal( tokens[ 1 ].str(), player, slot, &obj );
		if (why->isNotEmpty())
			return FALSE;
		cmdAppend( out, GameMessage::MSG_SELL, player )->appendObjectIDArgument( obj->getID() );
		return TRUE;
	}

	static const char *const ONE_OBJECT_ORDERS[] = { "build", "train", "canceltrain", "upgrade", "cancelupgrade", "power",
		"evacuate", "rally" };
	Bool known = FALSE;
	for (size_t i = 0; i < sizeof( ONE_OBJECT_ORDERS ) / sizeof( ONE_OBJECT_ORDERS[ 0 ] ); ++i)
		known = known || order == ONE_OBJECT_ORDERS[ i ];
	if (!known)
	{
		why->format( "no order %s: move attackmove attack forceattack stop guard dock build train canceltrain upgrade cancelupgrade power enter evacuate sell science rally", order.str() );
		return FALSE;
	}
	if (count < 2 || !cmdParseIds( tokens[ 1 ], &ids ) || ids.size() != 1)
	{
		why->format( "%s wants one object id first", order.str() );
		return FALSE;
	}
	Object *obj = cmdOwnObject( player, ids[ 0 ], why, order != "power" );
	if (obj == NULL)
		return FALSE;
	const char *objName = obj->getTemplate()->getName().str();
	const Int objId = (Int)obj->getID();
	ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();

	if (order == "build")
	{
		Real angle = 0.0f;
		if ((count != 5 && count != 6) || (count == 6 && !cmdParseReal( tokens[ 5 ], &angle )))
		{
			why->set( "build <dozerId> <Template> <x> <y> [angle in radians]" );
			return FALSE;
		}
		const ThingTemplate *build = TheThingFactory->findTemplate( tokens[ 2 ], FALSE );
		if (build == NULL)
		{
			why->format( "no template named %s", tokens[ 2 ].str() );
			return FALSE;
		}
		if (controlDozerOf( obj ) == NULL)
		{
			why->format( "%s %d is no builder that can work now", objName, objId );
			return FALSE;
		}
		if (!TheBuildAssistant->isPossibleToMakeUnit( obj, build ) || !TheBuildAssistant->offersPlayerBuildButton( obj, build ))
		{
			*why = controlRefusal( obj, build, CANMAKE_NO_PREREQ );
			return FALSE;
		}
		const CanMakeType canMake = TheBuildAssistant->canMakeUnit( obj, build );
		if (canMake != CANMAKE_OK)
		{
			*why = controlRefusal( obj, build, canMake );
			return FALSE;
		}
		if (!cmdParsePoint( tokens[ 3 ], tokens[ 4 ], &pos, why ))
			return FALSE;
		const LegalBuildCode legal = TheBuildAssistant->isLocationLegalToBuild( &pos, build, angle, controlBuildFlags( player ), obj, NULL );
		TheTerrainVisual->removeAllBibs();	// the check's red feedback, client only
		if (legal != LBC_OK)
		{
			why->format( "illegal location (%.0f,%.0f): %s", pos.x, pos.y, controlLegalName( legal ) );
			return FALSE;
		}
		// the sidebar's builder pick: the builder named after the fixed arguments, selected or not
		GameMessage *msg = cmdAppend( out, GameMessage::MSG_DOZER_CONSTRUCT, player );
		msg->appendIntegerArgument( build->getTemplateID() );
		msg->appendLocationArgument( pos );
		msg->appendRealArgument( angle );
		msg->appendObjectIDArgument( obj->getID() );
		return TRUE;
	}
	if (order == "train")
	{
		Int units = 1;
		if ((count != 3 && count != 4) || (count == 4 && (!parseWholeNumber( tokens[ 3 ], &units ) || tokens[ 3 ].getLength() > 3)))
		{
			why->set( "train <factoryId> <Template> [count]" );
			return FALSE;
		}
		const ThingTemplate *made = TheThingFactory->findTemplate( tokens[ 2 ], FALSE );
		if (made == NULL)
		{
			why->format( "no template named %s", tokens[ 2 ].str() );
			return FALSE;
		}
		if (pu == NULL)
		{
			why->format( "%s %d produces nothing", objName, objId );
			return FALSE;
		}
		if (!TheBuildAssistant->offersPlayerBuildButton( obj, made ))
		{
			*why = controlRefusal( obj, made, CANMAKE_NO_PREREQ );
			return FALSE;
		}
		const CanMakeType canMake = TheBuildAssistant->canMakeUnit( obj, made );
		if (canMake != CANMAKE_OK)
		{
			*why = controlRefusal( obj, made, canMake );
			return FALSE;
		}
		const Int room = (Int)pu->getMaxQueueEntries() - (Int)pu->getProductionCount();
		if (units < 1 || units > room)
		{
			why->format( "%s %d has room for %d more in its queue, not %d", objName, objId, room, units );
			return FALSE;
		}
		// the build button's click on a selected factory, once a unit of the batch
		ids.push_back( obj->getID() );
		cmdSelect( out, player, ids );
		for (Int i = 0; i < units; ++i)
		{
			GameMessage *msg = cmdAppend( out, GameMessage::MSG_QUEUE_UNIT_CREATE, player );
			msg->appendIntegerArgument( made->getTemplateID() );
			msg->appendIntegerArgument( PRODUCTIONID_INVALID );
			msg->appendObjectIDArgument( obj->getID() );
		}
		*queued = units;
		return TRUE;
	}
	if (order == "canceltrain")
	{
		const ProductionEntry *last = NULL;
		for (const ProductionEntry *entry = pu ? pu->firstProduction() : NULL; entry; entry = pu->nextProduction( entry ))
		{
			if (entry->getProductionType() == PRODUCTION_UNIT)
				last = entry;
		}
		if (count != 2 || last == NULL)
		{
			why->format( count != 2 ? "canceltrain <factoryId>" : "%s %d is training nothing", objName, objId );
			return FALSE;
		}
		// the production strip's cancel on the queue's last unit, the producer named
		GameMessage *msg = cmdAppend( out, GameMessage::MSG_CANCEL_UNIT_CREATE, player );
		msg->appendIntegerArgument( last->getProductionID() );
		msg->appendObjectIDArgument( obj->getID() );
		return TRUE;
	}
	if (order == "upgrade" || order == "cancelupgrade")
	{
		const Bool cancel = order == "cancelupgrade";
		const UpgradeTemplate *upgrade = count == 3 ? TheUpgradeCenter->findUpgrade( tokens[ 2 ] ) : NULL;
		if (upgrade == NULL)
		{
			if (count == 3)
				why->format( "no upgrade named %s", tokens[ 2 ].str() );
			else
				why->format( "%s <objectId> <UpgradeName>", order.str() );
			return FALSE;
		}
		const char *upgradeName = upgrade->getUpgradeName().str();
		const Bool forPlayer = upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER;
		if (pu == NULL)
			why->format( "%s %d researches nothing", objName, objId );
		else if (cancel)
		{
			if (!pu->isUpgradeInQueue( upgrade ))
				why->format( "%s %d is not researching %s", objName, objId, upgradeName );
		}
		else if (obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
			why->format( "%s %d is still under construction", objName, objId );
		else if (!obj->canProduceUpgrade( upgrade ))
			why->format( "%s %d has no button for %s", objName, objId, upgradeName );
		else if (forPlayer ? player->hasUpgradeComplete( upgrade ) : obj->hasUpgrade( upgrade ))
			why->format( "%s is already done", upgradeName );
		else if (forPlayer ? player->hasUpgradeInProduction( upgrade ) : pu->isUpgradeInQueue( upgrade ))
			why->format( "%s is already being researched", upgradeName );
		else if (!forPlayer && !obj->affectedByUpgrade( upgrade ))
			why->format( "%s does not apply to %s %d", upgradeName, objName, objId );
		else if (!TheUpgradeCenter->canAffordUpgrade( player, upgrade, FALSE ))
			why->format( "not enough money: %s costs %d, the player has %u", upgradeName, upgrade->calcCostToBuild( player ),
									 player->getMoney()->countMoney() );
		else if (pu->canQueueUpgrade( upgrade ) == CANMAKE_QUEUE_FULL)
			why->format( "%s %d has a full production queue", objName, objId );
		if (why->isNotEmpty())
			return FALSE;
		GameMessage *msg = cmdAppend( out, cancel ? GameMessage::MSG_CANCEL_UPGRADE : GameMessage::MSG_QUEUE_UPGRADE, player );
		if (cancel)
		{
			msg->appendIntegerArgument( upgrade->getUpgradeNameKey() );
			msg->appendObjectIDArgument( obj->getID() );
		}
		else
		{
			msg->appendObjectIDArgument( obj->getID() );
			msg->appendIntegerArgument( upgrade->getUpgradeNameKey() );
		}
		return TRUE;
	}
	if (order == "power")
	{
		if (count < 3 || count > 5)
		{
			why->set( "power <objectId> <SpecialPower> [<x> <y> | #<targetId>]" );
			return FALSE;
		}
		const SpecialPowerTemplate *power = TheSpecialPowerStore->findSpecialPowerTemplate( tokens[ 2 ] );
		SpecialPowerModuleInterface *module = power ? obj->getSpecialPowerModule( power ) : NULL;
		const CommandButton *button = module ? cmdPowerButton( obj, power ) : NULL;
		const UnsignedInt options = button ? button->getOptions() : 0;
		const Bool wantsObject = BitTest( options, COMMAND_OPTION_NEED_OBJECT_TARGET ) != 0;
		// a Sneak Attack's button places a building instead of asking for a target, so its options name no point
		const Bool placesBuilding = button && (button->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT
			|| button->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT);
		const Bool wantsPoint = !wantsObject && (placesBuilding || BitTest( options, NEED_TARGET_POS ) != 0);
		Real placedAngle = INVALID_ANGLE;
		Bool ready = FALSE;
		UnsignedInt readyFrame = 0;
		Real percent = 0.0f;
		const Bool disabled = module != NULL && powerSourceDisabled( obj, power );
		if (module)
			observePowerState( module, power, player, obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ), disabled, &ready, &readyFrame, &percent );
		if (power == NULL)
			why->format( "no special power named %s", tokens[ 2 ].str() );
		else if (module == NULL)
			why->format( "%s %d has no %s", objName, objId, tokens[ 2 ].str() );
		else if (button == NULL)
			why->format( "no button fires %s from %s %d", tokens[ 2 ].str(), objName, objId );
		else if (power->getRequiredScience() != SCIENCE_INVALID && !player->hasScience( power->getRequiredScience() ))
			why->format( "%s needs %s", tokens[ 2 ].str(), TheScienceStore->getInternalNameForScience( power->getRequiredScience() ).str() );
		else if (obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
			why->format( "%s %d is still under construction", objName, objId );
		else if (disabled)
		{
			// the button's grey, named: every disable the object carries, and the seat's grid for underpowered
			AsciiString kinds;
			const DisabledMaskType flags = obj->getDisabledFlags();
			for (Int t = 0; t < DISABLED_COUNT; ++t)
			{
				const char *name = flags.getBitNameIfSet( t );
				if (name == NULL)
					continue;
				if (kinds.isNotEmpty())
					kinds.concat( " " );
				kinds.concat( name );
			}
			if (obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_DISABLED ) || obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNPOWERED ))
				kinds.concat( kinds.isEmpty() ? "turned off by the map's script" : " and turned off by the map's script" );
			why->format( "%s %d is disabled (%s; the seat makes %d power, draws %d)", objName, objId, kinds.str(),
									 player->getEnergy()->getProduction(), player->getEnergy()->getConsumption() );
		}
		else if (!ready)
			why->format( "%s is not ready: ready on frame %u", tokens[ 2 ].str(), readyFrame );
		else if (wantsObject && (count != 4 || tokens[ 3 ].str()[ 0 ] != SCENARIO_COMMENT_CHAR))
			why->format( "%s wants a target: power <objectId> %s #<targetId>", tokens[ 2 ].str(), tokens[ 2 ].str() );
		else if (wantsPoint && count != 5)
			why->format( "%s wants a point: power <objectId> %s <x> <y>", tokens[ 2 ].str(), tokens[ 2 ].str() );
		else if (!wantsObject && !wantsPoint && count != 3)
			why->format( "%s takes no target", tokens[ 2 ].str() );
		if (why->isNotEmpty())
			return FALSE;

		/* The target checks below leave the source to the lines above (checkSourceRequirements FALSE): the
			 action manager's own source check asks isReady, which starts a shared power's timer, a write to
			 the logic from this render pass that no recording would carry. */
		if (wantsObject)
		{
			std::vector<ObjectID> target;
			Object *goal = cmdParseIds( tokens[ 3 ], &target ) && target.size() == 1 ? cmdSeenObject( player, target[ 0 ], why ) : NULL;
			if (goal == NULL)
			{
				if (why->isEmpty())
					why->format( "%s is not one id", tokens[ 3 ].str() );
				return FALSE;
			}
			if (!TheActionManager->canDoSpecialPowerAtObject( obj, goal, CMD_FROM_PLAYER, power, options, FALSE ))
			{
				why->format( "%s cannot be used on %s %d", tokens[ 2 ].str(), goal->getTemplate()->getName().str(), (Int)goal->getID() );
				return FALSE;
			}
			GameMessage *msg = cmdAppend( out, GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT, player );
			msg->appendIntegerArgument( power->getID() );
			msg->appendObjectIDArgument( goal->getID() );
			msg->appendIntegerArgument( options );
			msg->appendObjectIDArgument( obj->getID() );
			return TRUE;
		}
		if (wantsPoint)
		{
			if (!cmdParsePoint( tokens[ 3 ], tokens[ 4 ], &pos, why ))
				return FALSE;
			if (!TheActionManager->canDoSpecialPowerAtLocation( obj, &pos, CMD_FROM_PLAYER, power, NULL, options, FALSE ))
			{
				why->format( "%s cannot be used at (%.0f,%.0f)", tokens[ 2 ].str(), pos.x, pos.y );
				return FALSE;
			}
			if (placesBuilding)
			{
				const ThingTemplate *placed = button->getThingTemplate();
				if (placed == NULL)
				{
					why->format( "the button for %s names no building", tokens[ 2 ].str() );
					return FALSE;
				}
				placedAngle = placed->getPlacementViewAngle();
				const LegalBuildCode legal = TheBuildAssistant->isLocationLegalToBuild( &pos, placed, placedAngle, controlBuildFlags( player ), obj, NULL );
				TheTerrainVisual->removeAllBibs();	// the check's red feedback, client only
				if (legal != LBC_OK)
				{
					why->format( "illegal location (%.0f,%.0f): %s", pos.x, pos.y, controlLegalName( legal ) );
					return FALSE;
				}
			}
			GameMessage *msg = cmdAppend( out, GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION, player );
			msg->appendIntegerArgument( power->getID() );
			msg->appendLocationArgument( pos );
			msg->appendRealArgument( placedAngle );
			msg->appendObjectIDArgument( INVALID_ID );
			msg->appendIntegerArgument( options );
			msg->appendObjectIDArgument( obj->getID() );
			return TRUE;
		}
		if (!TheActionManager->canDoSpecialPower( obj, power, CMD_FROM_PLAYER, options, FALSE ))
		{
			why->format( "%s cannot be used now", tokens[ 2 ].str() );
			return FALSE;
		}
		GameMessage *msg = cmdAppend( out, GameMessage::MSG_DO_SPECIAL_POWER, player );
		msg->appendIntegerArgument( power->getID() );
		msg->appendIntegerArgument( options );
		msg->appendObjectIDArgument( obj->getID() );
		return TRUE;
	}
	if (order == "evacuate")
	{
		const ContainModuleInterface *contain = obj->getContain();
		if (count != 2 || contain == NULL || contain->getContainCount() == 0)
		{
			why->format( count != 2 ? "evacuate <containerId>" : "%s %d carries nobody", objName, objId );
			return FALSE;
		}
		// the Evacuate button with that one selected: it empties where it stands
		cmdSelect( out, player, ids );
		cmdAppend( out, GameMessage::MSG_EVACUATE, player );
		return TRUE;
	}

	// rally
	if (count != 4)
	{
		why->set( "rally <factoryId> <x> <y>" );
		return FALSE;
	}
	if (!obj->isKindOf( KINDOF_AUTO_RALLYPOINT ))
	{
		why->format( "%s %d has no rally point", objName, objId );
		return FALSE;
	}
	if (!cmdParsePoint( tokens[ 2 ], tokens[ 3 ], &pos, why ))
		return FALSE;
	GameMessage *msg = cmdAppend( out, GameMessage::MSG_SET_RALLY_POINT, player );
	msg->appendObjectIDArgument( obj->getID() );
	msg->appendLocationArgument( pos );
	return TRUE;
}

Bool ScenarioDrill_playerCommand( const char *line, std::vector<GameMessage *> *messages, Int *queued, AsciiString *why )
{
	static const Int CMD_MAX_TOKENS = 8;
	AsciiString tokens[ CMD_MAX_TOKENS ];
	const Int count = tokenizeScenarioLine( line, tokens, CMD_MAX_TOKENS );
	Int slot = 0;
	if (count < 2 || count > CMD_MAX_TOKENS || !parseWholeNumber( tokens[ 0 ], &slot ) || tokens[ 0 ].getLength() > 2)
	{
		why->set( "cmd <slot> <order> ..." );
		return FALSE;
	}
	Player *player = findPlayerForSlot( slot );
	if (player == NULL)
	{
		why->format( "nobody is sitting in slot %d", slot );
		return FALSE;
	}

	CmdMessages built;
	*queued = 0;
	if (!cmdBuild( player, tokens + 1, count - 1, slot, &built, queued, why ))
	{
		for (size_t i = 0; i < built.size(); ++i)
			built[ i ]->deleteInstance();
		DEBUG_LOG(("CONTROL: frame %u cmd %s refused: %s\n", TheGameLogic->getFrame(), line, why->str()));
		return FALSE;
	}
	messages->insert( messages->end(), built.begin(), built.end() );
	DEBUG_LOG(("CONTROL: frame %u cmd %s: %d messages for player %d\n", TheGameLogic->getFrame(), line, (Int)built.size(),
						 (Int)player->getPlayerIndex()));
	return TRUE;
}
