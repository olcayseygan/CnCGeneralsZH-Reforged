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

// FILE: FogOrder.h ///////////////////////////////////////////////////////////////////////////////
//
// Orders at a building under the fog (the owner, 2026-12-24): gather, attack and capture given on the picture
// the fog keeps of it (GhostObject).  The building may be gone by then, and nothing may tell the player so
// before a unit of theirs gets there.  The order therefore carries what the picture shows, the template and the
// spot, behind its own arguments.  The logic gives the order at the building if it stands and at the spot if it
// does not: gatherers and capturers drive there, attackers fire one shot at the ground and are done.  A building
// that falls unseen while units are on their way to it turns their order into the same one at its spot.
//
// Whether a unit can take the order is judged on the picture alone (FogOrder_canCarryOut), the same for a
// building that stands as for one that is gone.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __FOGORDER_H_
#define __FOGORDER_H_

#include "Common/GameType.h"
#include "Common/MessageStream.h"
#include "GameLogic/Object.h"

class AIGroup;
class ThingTemplate;

enum FogOrderKind : Int
{
	FOG_ORDER_NONE,
	FOG_ORDER_GATHER,
	FOG_ORDER_ATTACK,
	FOG_ORDER_CAPTURE,

	FOG_ORDER_KIND_COUNT
};

/// what an order carries of the building it was given on
struct RememberedSpot
{
	const ThingTemplate *thing;
	Coord3D position;
};

/// a building as one player last saw it
struct RememberedStructure
{
	ObjectID id;
	RememberedSpot spot;
	ObjectSeenState seen;
};

/// FALSE when the player has no memory of it: it is in sight, or was never seen
extern Bool FogOrder_recall( const Object *structure, Int playerIndex, RememberedStructure *remembered );

/// the kind of order a message is when it is given on a remembered building
extern FogOrderKind FogOrder_kindOf( GameMessage::Type type );

/// the two special powers a capture is
extern Bool FogOrder_isCapturePower( const SpecialPowerTemplate *power );

/// write the spot behind the order's own arguments, and read it back; FALSE when the order carries none
enum { SPOT_ARGUMENT_COUNT = 2 };		///< the template's ID and the position
extern void FogOrder_writeSpot( GameMessage *msg, const RememberedSpot &spot );
extern Bool FogOrder_readSpot( const GameMessage *msg, RememberedSpot *spot );

/// would the unit take this order on the building as its player remembers it
extern Bool FogOrder_canCarryOut( FogOrderKind kind, const Object *unit, const RememberedStructure &structure );

/// Can the player's order still be given at the building itself?  A sale takes seconds and the logic turns every
/// order at it down meanwhile, and a building that has become nobody's enemy is not attacked: at either one the
/// units would stand still, which tells the player.
extern Bool FogOrder_isStillThere( FogOrderKind kind, const Object *target, const Player *player );

/// The dispatcher's: TRUE when the order's building is no longer there and the units were sent to its spot instead.
extern Bool FogOrder_goToEmptySpot( const GameMessage *msg, const Object *target, AIGroup *group );

/// A building died, was sold or ran dry.  The orders human players gave at it go to its spot; for a player who saw
/// it go they end there, as they always did.
extern void FogOrder_structureGone( const Object *structure );

/// The neutral buildings the fog shows from the first frame, as every human player knows them from then on.
extern void FogOrder_rememberOpening( void );

#endif // __FOGORDER_H_
