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

// FILE: ScenarioDrill.h /////////////////////////////////////////////////////////////////////////
//
// -scenario <name>: play a match out of a text file instead of out of a person or an AI.
//
// A measurement needs the same units doing the same thing twice, and -autoskirmish cannot give
// that: it hands every slot PLAYERTEMPLATE_RANDOM and the faction falls out of the seed, so
// "enough angry mobs to see them cost anything" is a thing you wait for rather than a thing you
// ask for.  A scenario file names the unit, the place, the count and the frame, so the same
// command line puts the same army on the same ground in two different builds.
//
// Orders go out as an AIGroup built inside the logic frame, ordered with
// CMD_FROM_SCRIPT - and not through TheMessageStream.  Two reasons.  A GameMessage is stamped with
// the local player and the fake index a harness would write does not survive a network game
// (NetCommandMsg re-stamps it with the sender's).  Worse for a measurement, messages propagate on
// the render pass, so which logic frame an order lands on depends on how fast the machine drew -
// and two builds that draw at different speeds would then be playing different scenarios.  A tick
// keyed to the logic frame has neither problem.
//
// The bill for that: these orders exist nowhere in the command
// stream, so a run driven by a scenario cannot be replayed.  Repeatability comes from the file
// plus -seed instead, which is what an A/B needs anyway.
//
// The shift verbs are the exception to the script source.  They hand the order to the seat's order
// queue exactly as a message with MSG_QUEUE_NEXT_ORDER in front of it would arrive, so the queue
// dispatches them as the player's own, which is the only way to exercise it without a mouse.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __SCENARIODRILL_H_
#define __SCENARIODRILL_H_

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

#include <string>
#include <vector>

// ------------------------------------------------------------------------------------------------
/** What one scenario line asks for. */
// ------------------------------------------------------------------------------------------------
//
// A <position> is two numbers, x and y, or one token naming a start position: start<N> is where
// seat N began (-scenario pins seat i to start i), and start<N>:<dx>:<dy> stands that far off it.
// The token form is what lets one file play on a generated map, whose starts move with the seed.
//
// A <selector> is a template name, a prefix ending in '*' ("GLAVehicleTechnical*"), "*" for the
// seat's army (builders left out), or '#' and a comma-separated list of object ids ("#12,40,77",
// the ids objects reports): the ones still alive and owned by the seat, builders included.  A '#'
// starting a token with a digit after it is that list; anywhere else '#' still starts a comment.
//
enum ScenarioActionType
{
	SCENARIO_ACTION_SPAWN = 0,		///< spawn <slot> <template> <count> <position> [spacing]
	SCENARIO_ACTION_MOVE,					///< move <slot> <selector> <position>
	SCENARIO_ACTION_ATTACKMOVE,		///< attackmove <slot> <selector> <position>
	SCENARIO_ACTION_ATTACK,				///< attack <slot> <selector> <targetSlot> <targetSelector>
	SCENARIO_ACTION_STOP,					///< stop <slot> <selector>
	SCENARIO_ACTION_ARRIVE,				///< arrive <slot> <selector> <position> [radius]
	SCENARIO_ACTION_PARTICLES,		///< particles <slot> <systemTemplate> <count> <position> [spacing]; slot is read and ignored
	SCENARIO_ACTION_ENTER,				///< enter <slot> <selector> <targetSlot> <targetSelector>
	SCENARIO_ACTION_PLAYERMOVE,		///< playermove <slot> <selector> <position>; a right click, not a script order
	SCENARIO_ACTION_POWER,					///< power <slot> <building> <position> [powerName]; fire its special powers (or the one named) there now, charged or not
	SCENARIO_ACTION_PLAYERATTACKMOVE,	///< playerattackmove <slot> <selector> <position>; the player's attack move, not a script's
	SCENARIO_ACTION_PRODUCE,			///< produce <slot> <building> <template> <count>; queue that many in its first matching building
	SCENARIO_ACTION_TALLY,				///< tally <slot> <selector> [count] [widest]; log how many are alive, their health and what they cost, and expect that many standing within that distance of their middle
	SCENARIO_ACTION_RESUME,				///< resume <slot> <selector> <targetSlot> <targetSelector>; a player's right click of builders on a half-built structure
	SCENARIO_ACTION_PURCHASE,			///< purchase <slot> <science>; the rank needed and the points, then MSG_PURCHASE_SCIENCE as the science button sends it
	SCENARIO_ACTION_SHIFTMOVE,				///< shiftmove <slot> <selector> <position>; a shift right click, onto the units' order queue
	SCENARIO_ACTION_SHIFTATTACKMOVE,	///< shiftattackmove <slot> <selector> <position>; the same with attack move
	SCENARIO_ACTION_SHIFTATTACK,			///< shiftattack <slot> <selector> <targetSlot> <targetSelector>; the same with an attack on one unit
	SCENARIO_ACTION_SHIFTGUARD,				///< shiftguard <slot> <selector> <position> [radius]; the same with the guard key, and the circle the wheel set
	SCENARIO_ACTION_SHIFTPOWER,				///< shiftpower <slot> <selector> <targetSlot> <targetSelector> <power>; the same with a special power armed, on one object
	SCENARIO_ACTION_SHIFTUPGRADE,			///< shiftupgrade <slot> <selector> <upgrade>; shift on an object upgrade button, bought by every unit that matches
	SCENARIO_ACTION_DOCK,							///< dock <slot> <selector> <targetSlot> <targetSelector>; a right click on a supply point or a dock
	SCENARIO_ACTION_CONSTRUCT,				///< construct <slot> <template> <position>; the local player's placement click, whatever is selected, as a message that is recorded and crosses the network
	SCENARIO_ACTION_SHIFTCONSTRUCT,		///< shiftconstruct <slot> <template> <position>; the same click with shift, onto the builder's order queue
	SCENARIO_ACTION_STANCE,						///< stance <slot> <selector> aggressive|defensive; the stance key, as MSG_SET_STANCE
	SCENARIO_ACTION_FORCEATTACK,			///< forceattack <slot> <selector> <targetSlot> <targetSelector> [primary|secondary|tertiary]; the attack key's click on one unit, as MSG_DO_FORCE_ATTACK_OBJECT, or with a slot a FIRE_WEAPON button's click on it (Kell's snipe), as MSG_DO_WEAPON_AT_OBJECT
	SCENARIO_ACTION_CLICKENTER,				///< clickenter <slot> <selector> <targetSlot> <targetSelector>; a player's click into a building or transport, as MSG_ENTER
	SCENARIO_ACTION_WEAPONAT,					///< weaponat <slot> <selector> <position> [primary|secondary|tertiary]; a FIRE_WEAPON button's click on the ground, as MSG_DO_WEAPON_AT_LOCATION; tertiary when left out
	SCENARIO_ACTION_SWITCHWEAPON,			///< switchweapon <slot> <selector> primary|secondary|tertiary; a SWITCH_WEAPON button (the Nuke Cannon's Neutron Shells), as MSG_SWITCH_WEAPONS
	SCENARIO_ACTION_FORCEGROUND,			///< forceground <slot> <selector> <position>; the attack key's click on the ground, as MSG_DO_FORCE_ATTACK_GROUND
	SCENARIO_ACTION_REAIM,						///< reaim <slot> <selector> <position>; a right click that moves a running power's aim (the Spectre Gunship's), as MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION
	SCENARIO_ACTION_RESPOND,					///< respond <slot> <selector> <position>; from now, how long each unit takes to point its gun at the position, fire with it pointed there, and get closer to it
	SCENARIO_ACTION_GUARD,						///< guard <slot> <selector> <targetSlot> <targetSelector>; a guard order on one object, as a script gives it
	SCENARIO_ACTION_REPEAT,						///< repeat <slot> <building> <template> on|off; the Ctrl+Alt build key, as MSG_SET_REPEAT_UNIT onto the message stream
	SCENARIO_ACTION_GIVEMONEY,				///< givemoney <slot> <targetSlot> <amount>; the Tab screen's Send, as MSG_TRANSFER_MONEY onto the message stream
	SCENARIO_ACTION_CLICKSTOP,				///< clickstop <slot> <selector>; the Stop key, the group idle MSG_DO_STOP gives (CMD_FROM_PLAYER)
	SCENARIO_ACTION_AUTOGARRISON,			///< autogarrison <slot> <selector>; the auto garrison key, as MSG_DO_AUTO_GARRISON
	SCENARIO_ACTION_AUTOREPAIR,				///< autorepair <slot> <selector>; the auto repair key, as MSG_DO_AUTO_REPAIR
	SCENARIO_ACTION_REACHPROOF,				///< reachproof <slot> <selector> <targetSlot> <probe> [samples]; every matching defence's reach overlay against the logic, the probe stood on each sample point (ReachOverlay_prove)
	SCENARIO_ACTION_HANDOVER,					///< handover <slot> <selector> <position> <targetSlot>; the match nearest the position goes to that seat through setTeam, as a capture does, and each upgrade module's state before and after is logged
	SCENARIO_ACTION_TOPUP,						///< topup <slot> <template> <objects>; from now on, while the world holds fewer objects than that, this line's turn makes one on the road from the seat's start to the map's centre and attack-moves it there
	SCENARIO_ACTION_AIRLIFT,					///< airlift <slot> <building> <position> <template>:<count>[,<template>:<count>...]; the airlift panel's OK, as MSG_DO_AIRLIFT_ORDER handed to the dispatcher for that seat
	SCENARIO_ACTION_HEALTH,						///< health <slot> <selector> <percent> [rank]; every match set to that share of its health, and first to that veterancy rank (0-3, in targetSlot) when one is given; outside the command stream, as handover is
	SCENARIO_ACTION_LANEMARCH,				///< lanemarch <slot> <selector> <dx>; the seat's units spawned since its last lanemarch that match, each attack-moving dx (in at.x) along x on its own y, as one formation at its slowest member's speed
	SCENARIO_ACTION_LANEPLACE,				///< laneplace <slot> <template> <column> <row>; a Direct Strike purchase onto the seat's own plot at that grid slot (in at; column across the plot's front from the left, row back from it), through DirectStrikeDirector::placeUnit as MSG_DIRECTSTRIKE_ORDER is
	SCENARIO_ACTION_LANETIER,					///< lanetier <slot> <track> <level>; a Direct Strike tier, track 0 income and 1 tech, as DIRECTSTRIKE_ORDER_TIER (the numbers in name)
	SCENARIO_ACTION_LANESELL,					///< lanesell <slot> <grid> <column> <row> [passenger]; sell the seat's plot unit on that slot, grid 0 ground and 1 air, as DIRECTSTRIKE_ORDER_SELL
	SCENARIO_ACTION_LANEMOVE,					///< lanemove <slot> <grid> <column> <row> <to column> <to row>; move the seat's plot unit, as DIRECTSTRIKE_ORDER_MOVE
	SCENARIO_ACTION_LANEUPGRADE,			///< laneupgrade <slot> <upgrade>; buy that player upgrade off the seat's Direct Strike list, as DIRECTSTRIKE_ORDER_UPGRADE
	SCENARIO_ACTION_LANEVET,					///< lanevet <slot> <grid> <column> <row> [passenger]; raise the seat's plot unit on that slot one rank, as DIRECTSTRIKE_ORDER_VETERANCY
	SCENARIO_ACTION_LANEGARRISON,			///< lanegarrison <slot> <template> <grid> <column> <row>; buy that infantryman into the seat's plot unit on that slot, as DIRECTSTRIKE_ORDER_GARRISON
	SCENARIO_ACTION_LANEUNITUPGRADE,	///< laneunitupgrade <slot> <upgrade> <grid> <column> <row>; buy that object upgrade on the seat's plot unit on that slot, its button found in the unit's command set, as DIRECTSTRIKE_ORDER_UNIT_UPGRADE
	SCENARIO_ACTION_LANECASH,					///< lanecash <slot> <amount>; the seat is paid that much, a test's shortcut past the ticks
	SCENARIO_ACTION_LANEREVEAL,				///< lanereveal <slot> <x> <y>; the seat buys a satellite scan of that world spot, as DIRECTSTRIKE_ORDER_REVEAL (the numbers in name; 0 0 is the lane's middle)
	SCENARIO_ACTION_LANEABILITY,			///< laneability <slot> <template> <buttonSlot> <0|1>; switch the seat's wave units of that template off or on for the button in that command set slot (from 0, the INI's number less one), as DIRECTSTRIKE_ORDER_ABILITY (slot and switch in at)
	SCENARIO_ACTION_GROUPQUEUE,				///< groupqueue <slot> <template> <count>; a command bar unit tab's click that many times, as MSG_QUEUE_UNIT_FOR_GROUP with squad -1 onto the message stream, the logic picking the factory
	SCENARIO_ACTION_SELL,							///< sell <slot> <id>; the sell button on that one structure (an id from objects, '#' optional), as MSG_SELL handed to the dispatcher for that seat
	SCENARIO_ACTION_SCIENCE,					///< science <slot> <science>; the general's powers window's purchase with the seat's own rank and points, as MSG_PURCHASE_SCIENCE handed to the dispatcher (purchase grants rank and points first)
	SCENARIO_ACTION_CLICKRALLY,				///< clickrally <slot> <building> <targetSlot> <targetSelector>; a player's click that puts the building's rally point in a building or transport, as MSG_SET_RALLY_POINT with the target's id
	SCENARIO_ACTION_STATUES,					///< statues <slot> <anything>; turn the statue count (STATUE, HEADLESS STATUE) on from this frame; a file without it runs no count
	SCENARIO_ACTION_SIGNAL						///< signal <slot> attack|defend|look <position>; the Alt+Z/X/C ally signal, as MSG_PLACE_SIGNAL handed to the dispatcher for that seat (one a second per seat, as ever)
};

/// ScenarioAction::atStart when the position is plain numbers
enum { SCENARIO_NO_START = -1 };

// ------------------------------------------------------------------------------------------------
/** Why a line was not turned into an action.  A scenario that silently drops half its orders is
	  worse than one that refuses to load, because the run still produces numbers. */
// ------------------------------------------------------------------------------------------------
enum ScenarioParseResult
{
	SCENARIO_PARSE_OK = 0,
	SCENARIO_PARSE_BLANK,					///< a comment or an empty line: nothing to do, not an error
	SCENARIO_PARSE_BAD_FRAME,
	SCENARIO_PARSE_BAD_ACTION,
	SCENARIO_PARSE_BAD_SLOT,
	SCENARIO_PARSE_BAD_COUNT,
	SCENARIO_PARSE_MISSING_ARGS,
	SCENARIO_PARSE_BAD_POSITION
};

// ------------------------------------------------------------------------------------------------
/** One parsed line.  Which fields carry anything depends on the action - see the enum above. */
// ------------------------------------------------------------------------------------------------
struct ScenarioAction
{
	UnsignedInt frame;						///< the logic frame this fires on
	ScenarioActionType action;
	Int slot;											///< the seat, the same number -side takes; not an index into ThePlayerList
	AsciiString selector;					///< a template name, or "*" for the seat's army (the starting dozer or worker is skipped)
	Coord2D at;										///< spawn, move, attackmove and arrive target, or the offset from atStart; lanemarch's dx in x
	Int atStart;									///< the start position at is measured from, SCENARIO_NO_START for none
	Int count;										///< how many to spawn; for tally, how many should be standing, -1 for no opinion
	Real spacing;									///< how far apart to spawn them, in world units
	Real radius;									///< how close to the target counts as arrived; for tally, how far from their middle they may stand
	Int targetSlot;								///< whose units to attack
	AsciiString targetSelector;		///< which of them
	AsciiString name;							///< shiftpower's special power, shiftupgrade's upgrade, weaponat's weapon slot
};

/** Turn one line of a scenario file into an action.  Pure: no engine state is read, which is what
	  lets the parser be tested without booting a game. */
extern ScenarioParseResult ScenarioDrill_parseLine( const char *line, ScenarioAction *action );

/** The name of a parse result, for the log. */
extern const char *ScenarioDrill_parseResultName( ScenarioParseResult result );

/** Run whatever the file asks for on this logic frame.  Called from GameLogic::update. */
extern void ScenarioDrill_tick( void );

/** Carry out one action now.  The scenario file is one caller; the control server is the other, so
	  that a command typed down a socket means exactly what the same line means in a file.  Only safe
	  from inside a logic frame, and only while a match is running. */
extern Bool ScenarioDrill_execute( const ScenarioAction &action );

/** -control's produce, construct, sell and science, the socket's own versions of those lines: the same
	  work, but every refusal named (money with the cost, the missing prerequisites by name, why the ground
	  is illegal, which builders are busy at what), and construct sends only an idle builder, named to the
	  dispatcher.  sell and science are the same functions the file's lines of those names run.  Writes the reply's JSON members, without braces, to members ("error" on a refusal) and
	  returns whether the order took.  The file's verbs are untouched.  Only from inside a logic frame. */
extern Bool ScenarioDrill_controlOrder( const ScenarioAction &action, AsciiString *members );

class GameMessage;
/** -control's cmd: "<slot> <order> ..." turned into the GameMessages that seat's own selection and clicks
	  would make, stamped with its player index and left for the caller to put on TheCommandList on a logic
	  frame, so they are recorded and checked by the dispatcher like any player's.  The orders and their
	  words are ControlServer.h's.  What only the interface checks (the buttons an object has, a placement's
	  path and revealed ground, a power's countdown, clicking only on what the seat sees) is checked here,
	  and the dispatcher's own checks too, so a refusal comes back in words in why.  queued is how many
	  orders went on, selections not counted.  Reads logic state and writes none: it runs on the render
	  pass. */
extern Bool ScenarioDrill_playerCommand( const char *line, std::vector<GameMessage *> *messages, Int *queued, AsciiString *why );

/** -control's objects: the seat's money, power and every living structure, infantry, vehicle and
	  aircraft (template, id, position, kind, health percent, construction, production queue; a builder's
	  idle and task; a supply pile's boxes left) as JSON members, at most maxObjects of them; shots, effects and inert things are left out.  Slot -1
	  is the map's own structures.  A std::string, since a late army runs past AsciiString's 32 KB.
	  Read-only; FALSE when nobody sits there. */
extern Bool ScenarioDrill_describeObjects( Int slot, Int maxObjects, std::string *members );

/** A reply in -control's packed form: JSON members for the few things, named byte sections for the
	  many (one fixed-size record a unit, a byte a grid cell).  ControlServer puts the header on. */
struct ScenarioPackedReply
{
	std::vector< std::pair<std::string, std::string> > sections;	///< four-character name, bytes
};

/** -control's observe: what one seat's player may know, as JSON members (units, count, truncated).
	  Its own objects always; anyone else's only while that player's sight is on it, through the stealth
	  and disguise it shows them ("visible", with health and motion), or a structure the logic remembers
	  them seeing before the fog closed over it, and a neutral one the fog shows from the start
	  ("snapshot", position and owner as seen, no health).  With packed, the units, their side lists and
	  the sight grid go into its sections instead and members keeps the rest.  Read-only; FALSE when
	  nobody sits there. */
extern Bool ScenarioDrill_describeVisible( Int slot, Int maxObjects, std::string *members, ScenarioPackedReply *packed = NULL );

/** -control's mapinfo: the map's name, extent, start positions and its pathing, buildable and elevation
	  grids on the pathfinder's cells, as JSON members; with packed, the grids go into its sections.
	  Read-only; FALSE before a map is loaded. */
extern Bool ScenarioDrill_describeMap( std::string *members, ScenarioPackedReply *packed = NULL );

/** -control's buildspot: the legal spot for the template nearest (x, y) within radius, by the same test
	  construct makes, with the builder construct would send.  Read-only. */
extern Bool ScenarioDrill_findBuildSpot( Int slot, const AsciiString &templateName, Real x, Real y, Real radius,
																				 Coord3D *found, AsciiString *why );

/** One line for the end-of-run summary: how much of the file actually happened. */
extern const char *ScenarioDrill_report( void );

/** One HEADLESS ARRIVE line per arrive action: how many of the units it watched got within its
	  radius, and how many frames after the line fired the first and the last of them did.  The last
	  one's time is the choke probe's number (ROADMAP M0.3). */
extern void ScenarioDrill_logArrivals( void );

class AIGroup;
/** Log a wave just sent with AIGroup::groupLaneMarch (the lanemarch verb, the DirectStrikeDirector) on a
	  LANEMARCH line, and every 5 game seconds after on HEADLESS LANEMARCH: how many stand, its x span
	  and the worst drift off the y each member set out on.  Read-only; nothing in the logic reads it. */
extern void ScenarioDrill_watchLaneMarch( Int slot, const AsciiString &label, AIGroup *group, Real dx );

#endif // __SCENARIODRILL_H_
