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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// HintSpy.cpp
// The HintSpy sits on the message stream and watches for certain messages, 
// for which it then generates visual "hints".
// Author: Michael S. Booth, March 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/MessageStream.h"
#include "GameClient/HintSpy.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameClient.h"
#include "GameClient/Drawable.h"
#include "GameLogic/FogOrder.h"
/**
 * This message handler displays UI "hints" (ie: a rectangle for drag selection) based
 * upon the messages that pass through it.
 */
// The message before this one was MSG_QUEUE_NEXT_ORDER: the order goes into the units' list and runs
// later, from wherever they are then, so it lays no order rings.  The mark is appended right in front
// of its order.
static Bool s_lastWasQueueMark = FALSE;

// An order at a building the fog only remembers shows as one at the ground there: nothing of the building
// itself blinks, since it may be gone (InGameUI::aimOrderHint).
static void HintSpy_showFogOrder( FogOrderKind order, const Coord3D &position, Bool queued )
{
	const InGameUI::OrderHintKind hint = order == FOG_ORDER_ATTACK ? InGameUI::ORDER_HINT_ATTACK_GROUND : InGameUI::ORDER_HINT_MOVE;
	if( order == FOG_ORDER_ATTACK )
		Drawable_noteAttackOrder();

	if( queued )
		TheInGameUI->rememberQueuedClicks( hint, position );
	else
		TheInGameUI->predictOrderHints( hint, &position, INVALID_ID );
}

GameMessageDisposition HintSpyTranslator::translateGameMessage(const GameMessage *msg)
{
	GameMessageDisposition disp = KEEP_MESSAGE;
	const Bool queued = s_lastWasQueueMark;
	s_lastWasQueueMark = ( msg->getType() == GameMessage::MSG_QUEUE_NEXT_ORDER );

	RememberedSpot spot;
	if( FogOrder_readSpot( msg, &spot ) )
	{
		HintSpy_showFogOrder( FogOrder_kindOf( msg->getType() ), spot.position, queued );
		return disp;
	}

	/// @todo Create an automated way to associate method callbacks with messages
	switch( msg->getType() )
	{
		//-----------------------------------------------------------------------------
		case GameMessage::MSG_MOUSEOVER_DRAWABLE_HINT:
			{
				TheInGameUI->createMouseoverHint( msg );

				disp = DESTROY_MESSAGE; //hint no longer needed by anyone.  Eat it.
			}
			break;
		case GameMessage::MSG_MOUSEOVER_LOCATION_HINT:
			{
				TheInGameUI->createMouseoverHint( msg );

				disp = DESTROY_MESSAGE; //hint no longer needed by anyone.  Eat it.
			}
			break;

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_DEFECTOR_HINT:

			disp = DESTROY_MESSAGE; //hint no longer needed by anyone.  Eat it.

		case GameMessage::MSG_DO_MOVETO_HINT:
		case GameMessage::MSG_DO_ATTACKMOVETO_HINT:
		case GameMessage::MSG_DO_ATTACK_OBJECT_HINT:
		case GameMessage::MSG_DO_ATTACK_OBJECT_AFTER_MOVING_HINT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND_HINT:
		case GameMessage::MSG_ADD_WAYPOINT_HINT:
		case GameMessage::MSG_GET_REPAIRED_HINT:
		case GameMessage::MSG_DOCK_HINT:
		case GameMessage::MSG_GET_HEALED_HINT:
		case GameMessage::MSG_DO_REPAIR_HINT:
		case GameMessage::MSG_RESUME_CONSTRUCTION_HINT:
		case GameMessage::MSG_ENTER_HINT:
		case GameMessage::MSG_HIJACK_HINT:
		case GameMessage::MSG_SABOTAGE_HINT:
		case GameMessage::MSG_CONVERT_TO_CARBOMB_HINT:
#ifdef ALLOW_SURRENDER
		case GameMessage::MSG_PICK_UP_PRISONER_HINT:
#endif
		case GameMessage::MSG_VALID_GUICOMMAND_HINT:
		case GameMessage::MSG_INVALID_GUICOMMAND_HINT:
		case GameMessage::MSG_CAPTUREBUILDING_HINT:
		case GameMessage::MSG_HACK_HINT:
		case GameMessage::MSG_SET_RALLY_POINT_HINT:
		case GameMessage::MSG_IMPOSSIBLE_ATTACK_HINT:
		case GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION_HINT:
		case GameMessage::MSG_DO_SALVAGE_HINT:
		case GameMessage::MSG_DO_INVALID_HINT:
			TheInGameUI->createCommandHint( msg );
			disp = DESTROY_MESSAGE; //hint no longer needed by anyone.  Eat it.
			break;

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_BEGIN_AREA_SELECTION_HINT:
			TheInGameUI->beginAreaSelectHint( msg );
			disp = DESTROY_MESSAGE;	// a hint about a rectangle on this screen; nobody downstream wants it
			break;

		//-----------------------------------------------------------------------------
		// A BEGIN_AREA_SELECTION_HINT is always followed by an END_AREA_SELECTION_HINT, so
		// watch for it to stop hinting.
		case GameMessage::MSG_END_AREA_SELECTION_HINT:
			TheInGameUI->endAreaSelectHint( msg );
			disp = DESTROY_MESSAGE;
			break;

		//-----------------------------------------------------------------------------
		// the target flashes, and each unit's line points at it before logic runs the order
		// (InGameUI::predictOrderHints).  The attack circle and line name their attacker and are
		// always queued, so they draw no line early
		// Every attack order, the moving kind and the forced kinds too, also sets each ordered unit's
		// selection ring pulsing (Drawable_noteAttackOrder), so the order reads on the units themselves,
		// and an order aimed at something makes that target's outline blink (Drawable_noteOrderTarget)
		case GameMessage::MSG_DO_ATTACK_OBJECT:
			Drawable_noteAttackOrder();
			if( msg->getArgumentCount() == 1 )
				Drawable_noteOrderTarget( msg->getArgument( 0 )->objectID );
			TheInGameUI->createAttackHint( msg );
			if( !queued && msg->getArgumentCount() == 1 )
				TheInGameUI->predictOrderHints( InGameUI::ORDER_HINT_ATTACK, NULL, msg->getArgument( 0 )->objectID );
			break;

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
			Drawable_noteAttackOrder();
			TheInGameUI->createForceAttackHint( msg );
			TheInGameUI->createMoveHint( msg->getArgument( 0 )->location, InGameUI::ORDER_HINT_ATTACK_GROUND );
			if( !queued )
				TheInGameUI->predictOrderHints( InGameUI::ORDER_HINT_ATTACK_GROUND, &msg->getArgument( 0 )->location, INVALID_ID );
			else
				TheInGameUI->rememberQueuedClicks( InGameUI::ORDER_HINT_ATTACK_GROUND, msg->getArgument( 0 )->location );
			break;
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
			Drawable_noteAttackOrder();
			Drawable_noteOrderTarget( msg->getArgument( 0 )->objectID );
			TheInGameUI->createForceAttackHint( msg );
			if( !queued )
				TheInGameUI->predictOrderHints( InGameUI::ORDER_HINT_FORCE_ATTACK, NULL, msg->getArgument( 0 )->objectID );
			break;

		//-----------------------------------------------------------------------------
		// the line and the flag go where the player clicked before logic runs the order
		case GameMessage::MSG_SET_RALLY_POINT:
			TheInGameUI->predictRallyPoint( msg->getArgument( 0 )->objectID, msg->getArgument( 1 )->location );
			break;

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_ENTER:
			if( msg->getArgumentCount() >= 2 )
				Drawable_noteOrderTarget( msg->getArgument( 1 )->objectID );		// what is entered (CommandXlat)
			TheInGameUI->createGarrisonHint( msg );
			break;

		//-----------------------------------------------------------------------------
		// the marker where a move lands
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_ADD_WAYPOINT:
		{
			if( msg->getType() == GameMessage::MSG_DO_ATTACKMOVETO )
				Drawable_noteAttackOrder();
			const InGameUI::OrderHintKind kind = msg->getType() == GameMessage::MSG_DO_ATTACKMOVETO ? InGameUI::ORDER_HINT_ATTACK_MOVE
																				: msg->getType() == GameMessage::MSG_ADD_WAYPOINT ? InGameUI::ORDER_HINT_WAYPOINT
																				: InGameUI::ORDER_HINT_MOVE;
			TheInGameUI->createMoveHint( msg->getArgument( 0 )->location, kind );
			if( !queued )
			{
				TheInGameUI->armOrderRings( kind );
				// a waypoint goes on the end of the unit's list, which its own line already draws
				if( kind != InGameUI::ORDER_HINT_WAYPOINT )
					TheInGameUI->predictOrderHints( kind, &msg->getArgument( 0 )->location, INVALID_ID );
			}
			// a point on the end of the list: its leg ends on the click (InGameUI::applyCommandedPoints)
			if( queued || kind == InGameUI::ORDER_HINT_WAYPOINT )
				TheInGameUI->rememberQueuedClicks( kind, msg->getArgument( 0 )->location );
			break;
		}

		//-----------------------------------------------------------------------------
		// a ring under each unit where the order really sends it (InGameUI::armOrderRings), and the
		// line just drawn kept on the ground until logic runs it; a marker on every station
		case GameMessage::MSG_DO_FORMATION_MOVETO:
			TheInGameUI->createFormationMoveHints();
			if( !queued )
			{
				TheInGameUI->armOrderRings( InGameUI::ORDER_HINT_MOVE );
				TheInGameUI->predictFormationOrderHints();
			}
			break;
		case GameMessage::MSG_DO_FORMATION_ATTACKMOVETO:
			Drawable_noteAttackOrder();
			TheInGameUI->createFormationMoveHints();
			if( !queued )
			{
				TheInGameUI->armOrderRings( InGameUI::ORDER_HINT_ATTACK_MOVE );
				TheInGameUI->predictFormationOrderHints();
			}
			break;
		case GameMessage::MSG_DO_FORMATION_GUARD:
			TheInGameUI->createFormationMoveHints();
			if( !queued )
			{
				TheInGameUI->armOrderRings( InGameUI::ORDER_HINT_GUARD );
				TheInGameUI->predictFormationOrderHints();
			}
			break;
		case GameMessage::MSG_DO_GUARD_POSITION:
			TheInGameUI->createMoveHint( msg->getArgument( 0 )->location, InGameUI::ORDER_HINT_GUARD );
			if( !queued )
			{
				TheInGameUI->armOrderRings( InGameUI::ORDER_HINT_GUARD );
				TheInGameUI->predictOrderHints( InGameUI::ORDER_HINT_GUARD, &msg->getArgument( 0 )->location, INVALID_ID );
			}
			else
				TheInGameUI->rememberQueuedClicks( InGameUI::ORDER_HINT_GUARD, msg->getArgument( 0 )->location );
			break;

	}	
	return disp;
}
