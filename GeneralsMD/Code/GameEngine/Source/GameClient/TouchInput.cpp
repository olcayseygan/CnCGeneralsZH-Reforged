/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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

// TouchInput.cpp -- see TouchInput.h for why this exists.
//
// Reforged Mobile Classic @port 2026-12-13 Adapted from MYSOREZ's
// GeneralsZH-Android-Port.  The resolution rules are unchanged; the call sites
// that do not exist in this engine are noted where they occur.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/AcademyStats.h"
#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/TouchInput.h"
#include "GameClient/View.h"
#include "GameLogic/Object.h"

#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace
{
	// Reforged Mobile Classic @port 14/12/2026 The same logcat trace as ClassicTouch.cpp's
	// (tag gxtouch): which rule a committed tap resolved to, so a device log shows why a tap
	// selected, ordered or did nothing.
	void trace( const char *what, Int a = 0, Int b = 0 )
	{
#ifdef __ANDROID__
		__android_log_print( ANDROID_LOG_INFO, "gxtouch", "%s %d %d", what, a, b );
#else
		fprintf( stderr, "[gxtouch] %s %d %d\n", what, a, b );
		fflush( stderr );
#endif
	}


	// Reforged Mobile Classic @port 2026-12-13 The MYSOREZ control bar has two touch hooks
	// this engine's ControlBar does not expose yet: a hold point that keeps a held command
	// button's description alive, and a visibility test for the description popup.  They are
	// declared narrowly here -- ControlBar.h already does not compile standalone from every
	// include order, and expanding it is not this port's business -- with a no-op fallback.
	//
	// TODO(port): add ControlBar::setTouchHoldPoint(Int x, Int y, Bool held) and
	// ControlBar::isBuildTooltipLayoutVisible(), then delegate to them below.
	void controlBarSetTouchHoldPoint( Int x, Int y, Bool held )
	{
		(void)x;
		(void)y;
		(void)held;
	}

	Bool controlBarIsBuildTooltipLayoutVisible( void )
	{
		return FALSE;
	}

	/**
		The object under a screen point, as the ORDER path sees it.

		Mirrors what CommandXlat does before every evaluateContextCommand() call: pick with
		the context's pick types, then discard a corpse. A dead unit left in the pick result
		blocks positional orders -- you would aim past the wreck and the order would be read
		as "interact with the wreck" instead of "go there".
	*/
	Drawable *pickForOrder( const ICoord2D &pixel )
	{
		if( TheTacticalView == NULL || TheInGameUI == NULL )
			return NULL;

		const Bool forceAttack = TheInGameUI->isInForceAttackMode();
		const UnsignedInt pickType = getPickTypesForContext( forceAttack );
		Drawable *draw = TheTacticalView->pickDrawable( &pixel, forceAttack, (PickType)pickType );

		const Object *obj = draw ? draw->getObject() : NULL;
		if( obj == NULL || ( obj->isEffectivelyDead() && !obj->isKindOf( KINDOF_ALWAYS_SELECTABLE ) ) )
			return NULL;

		return draw;
	}

	/// The object under a screen point that the player could SELECT, or null.
	Drawable *pickForSelection( const ICoord2D &pixel )
	{
		if( TheTacticalView == NULL )
			return NULL;

		Drawable *draw = TheTacticalView->pickDrawable( &pixel, FALSE, PICK_TYPE_SELECTABLE );
		if( !CanSelectDrawable( draw, FALSE ) )
			return NULL;

		return draw;
	}

	/**
		Replace the whole selection with this one drawable, and tell the logic about it.

		The selection is game state, not a local highlight: it travels over the network and
		into replays. Skipping the message would make the unit look selected and take no
		orders.

		playSound exists because the two message types are not interchangeable, and an
		earlier port shipped using the wrong one. Reported: tapping a unit or a building was
		silent, where a click makes it answer.

		MSG_CREATE_SELECTED_GROUP is what an ordinary click sends (SelectionXlat.cpp) and is
		what produces the voice response or the building's select sound.
		MSG_CREATE_SELECTED_GROUP_NO_SOUND exists for exactly one caller -- the double-click
		path, which selects one unit and then widens the selection to every matching unit on
		screen; that second step sends the sound-carrying message itself, so the first one
		has to stay quiet or the unit answers twice.
	*/
	void selectOnly( Drawable *draw, Bool playSound )
	{
		if( draw == NULL || TheInGameUI == NULL )
			return;

		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable( draw );

		Object *obj = draw->getObject();
		if( obj != NULL && TheMessageStream != NULL )
		{
			GameMessage *msg = TheMessageStream->appendMessage(
				playSound ? GameMessage::MSG_CREATE_SELECTED_GROUP
									: GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND );
			msg->appendBooleanArgument( TRUE );
			msg->appendObjectIDArgument( obj->getID() );
		}
	}

	/**
		Does the current selection have a MORE SPECIFIC interaction with this object than
		simply moving to where it stands?

		This is the one genuinely ambiguous tap on a touchscreen. Tapping something the
		player owns usually means "select that instead". But tapping your own transport
		while infantry is selected means "get in", and tapping your own damaged tank while a
		repair vehicle is selected means "repair it" -- and on a mouse those are separate
		buttons, which a finger does not have.

		Rather than guess, ask the engine. evaluateContextCommand in EVALUATE_ONLY mode
		returns the order that WOULD be issued without issuing it. If that order is a plain
		move (or nothing), the tap carries no special meaning and is a selection. If it is
		anything else, the engine has already decided the two objects interact, and that is
		what the player meant.
	*/
	Bool selectionInteractsWith( Drawable *draw, const Coord3D &pos )
	{
		if( draw == NULL || TheGameClient == NULL )
			return FALSE;

		const GameMessage::Type t =
			TheGameClient->evaluateContextCommand( draw, &pos, CommandTranslator::EVALUATE_ONLY );

		switch( t )
		{
			case GameMessage::MSG_INVALID:
			case GameMessage::MSG_DO_MOVETO:
			case GameMessage::MSG_DO_ATTACKMOVETO:
			// Waypoint mode (the touch Alt button) turns every order into a waypoint, so a tap
			// on your own unit would always "interact". With Alt held, a click on your own
			// unit still selects it.
			case GameMessage::MSG_ADD_WAYPOINT:
				return FALSE;
			default:
				return TRUE;
		}
	}

	/// Issue the context order for a point, exactly as the click path does.
	void issueContextOrder( Drawable *draw, const Coord3D &pos )
	{
		if( TheGameClient == NULL || TheInGameUI == NULL )
			return;

		// Force attack is answered in tap() before this is reached (forceAttackTap).
		TheGameClient->evaluateContextCommand( draw, &pos, CommandTranslator::DO_COMMAND );

		TheInGameUI->clearAttackMoveToMode();
	}

	/**
		The tap after the force-attack mode was turned on.

		A mouse player force-attacks by clicking with Ctrl held, and CommandXlat answers
		that click with evaluateForceAttack() instead of evaluateContextCommand()
		(CommandXlat.cpp, the MSG_MOUSE_LEFT_CLICK case) -- which is what lets the target
		be your own unit or bare ground. Do exactly that, with the same pick.

		The mode stays on after the order, so artillery can be aimed shot after shot --
		the way Ctrl stays down for as long as the key is held.  The button or
		cancelOrDeselect() turns it off.

		Returns FALSE when the mode is not armed, or armed with nothing controllable
		selected -- then there is nothing to order, the mode is dropped, and the tap is an
		ordinary one.
	*/
	Bool forceAttackTap( const ICoord2D &pixel )
	{
		if( TheInGameUI == NULL || !TheInGameUI->isInForceAttackMode() )
			return FALSE;

		if( !TheInGameUI->areSelectedObjectsControllable() )
		{
			TheInGameUI->setForceAttackMode( FALSE );
			return FALSE;
		}

		Coord3D pos;
		if( TheTacticalView != NULL && TheGameClient != NULL &&
				TheTacticalView->screenToTerrain( &pixel, &pos ) )
		{
			TheGameClient->evaluateForceAttack( pickForOrder( pixel ), &pos, CommandTranslator::DO_COMMAND );
		}
		// Off the terrain: keep the mode armed, the player simply missed the map.
		return TRUE;
	}

}  // anonymous namespace

namespace TouchInput
{

	Bool hasArmedCommand()
	{
		return ( TheInGameUI != NULL && TheInGameUI->getGUICommand() != NULL );
	}

	Bool hasControllableSelection()
	{
		return ( TheInGameUI != NULL && TheInGameUI->areSelectedObjectsControllable() );
	}

	//-------------------------------------------------------------------------------------
	Bool skipMovieIfPlaying()
	{
		// Reported on the MYSOREZ port: the intro could no longer be skipped by tapping,
		// only with the system Back gesture.
		//
		// Skipping a movie was never handled by the translator chain at all -- WindowXlat
		// watches for a raw MSG_RAW_MOUSE_LEFT_BUTTON_DOWN that nothing else consumed and
		// calls stopMovie() on it (WindowXlat.cpp, the movie branch). The moment battlefield
		// taps stopped synthesizing that button, the only way to reach that branch was gone.
		// Handled here instead, before anything else: while a movie is up, the only thing a
		// tap anywhere can mean is "skip it".
		if( TheDisplay != NULL && TheDisplay->isMoviePlaying() &&
				TheGlobalData != NULL && TheGlobalData->m_allowExitOutOfMovies )
		{
			TheDisplay->stopMovie();
			return TRUE;
		}
		return FALSE;
	}

	//-------------------------------------------------------------------------------------
	void beginAiming( Int x, Int y )
	{
		// Reported on the MYSOREZ port: no circle when aiming an ability -- the satellite
		// scan simply went off with no radius shown.
		//
		// The radius decal is created by setRadiusCursor(), which on the mouse path is
		// called from createCommandHint() every time a fresh hint is produced. Native
		// aiming sends no position messages, so no hint was ever created, so
		// setRadiusCursor() was never called and the radius cursor stayed empty. Create it
		// here, at the moment a finger actually starts aiming -- which is also the right
		// moment: not when the button is pressed (there is nowhere to draw it yet) and not
		// on every motion (it only needs creating once).
		if( TheInGameUI == NULL )
			return;

		const CommandButton *command = TheInGameUI->getGUICommand();
		if( command == NULL )
			return;

		// Reforged Mobile Classic @port 2026-12-13 The aim point is recorded BEFORE the radius
		// cursor is created: setRadiusCursor ends by positioning the decal through
		// handleRadiusCursor, and on this fork a known-but-unset touch point falls back to the
		// mouse for the benefit of hardware-mouse players -- so setting it afterwards would
		// flash the decal at the stale mouse position for one call.
		TheInGameUI->setTouchAimPoint( x, y, armedTargetValid( x, y ) );
		TheInGameUI->setRadiusCursor( command->getRadiusCursorType(),
																	command->getSpecialPowerTemplate(),
																	command->getWeaponSlot() );
	}

	//-------------------------------------------------------------------------------------
	void tap( Int x, Int y )
	{
		if( skipMovieIfPlaying() )
			return;

		if( TheInGameUI == NULL || TheTacticalView == NULL )
			return;

		ICoord2D pixel;
		pixel.x = x;
		pixel.y = y;

		// 1. An armed command owns the tap outright -- but it is not dispatched here.
		// A battlefield touch with a command armed enters the TARGETING phase, which
		// commits it as a real click on release, because GUICommandTranslator (guard,
		// evacuate, ...) acts on nothing else. See the comment at that call site. This
		// branch exists so a tap arriving by some other route cannot fall through and
		// be read as a move order.
		if( hasArmedCommand() )
		{
			trace( "tap_armed", x, y );
			return;
		}

		// 1b. The force-attack mode owns the next tap the same way: whatever is under the
		//     finger, your own units included, is the target -- never a selection.
		if( forceAttackTap( pixel ) )
		{
			trace( "tap_force", x, y );
			return;
		}

		Coord3D pos;
		const Bool onTerrain = TheTacticalView->screenToTerrain( &pixel, &pos );

		// 2. Something of the player's own under the finger.
		Drawable *selectable = pickForSelection( pixel );
		if( selectable != NULL )
		{
			const Object *obj = selectable->getObject();
			const Bool isOwn = ( obj != NULL && obj->isLocallyControlled() );

			if( isOwn )
			{
				const Bool interacts = onTerrain && hasControllableSelection() &&
															 !selectable->isSelected() &&
															 selectionInteractsWith( selectable, pos );
				if( !interacts )
				{
					trace( "tap_select", x, y );
					selectOnly( selectable, TRUE );
					return;
				}
				// else: fall through and let it be an order onto that object
			}
		}

		if( !onTerrain )
			return;

		// 3. An order, if there is anything to order.
		if( hasControllableSelection() )
		{
			trace( "tap_order", x, y );
			issueContextOrder( pickForOrder( pixel ), pos );
			return;
		}

		// 4. Nothing selectable, nothing to order: a tap on empty ground clears the
		//    selection, the same as a click on empty ground does.
		trace( "tap_clear", x, y );
		if( selectable != NULL )
			selectOnly( selectable, TRUE );
		else
			TheInGameUI->deselectAllDrawables();
	}

	//-------------------------------------------------------------------------------------
	void doubleTap( Int x, Int y )
	{
		if( skipMovieIfPlaying() )
			return;

		if( TheInGameUI == NULL || TheTacticalView == NULL )
			return;

		if( hasArmedCommand() )
			return;

		// With a touch modifier mode on the second tap is just another tap: a force
		// attack, or one more waypoint -- not a select-all-of-type or a guard order that
		// the mode was never asked for.
		if( TheInGameUI->isInForceAttackMode() || TheInGameUI->isInWaypointMode() )
		{
			tap( x, y );
			return;
		}

		ICoord2D pixel;
		pixel.x = x;
		pixel.y = y;

		Drawable *picked = pickForSelection( pixel );
		Object *obj = picked ? picked->getObject() : NULL;

		// Only the player's own, mass-selectable units answer to this. Anything else falls
		// back to an ordinary tap so a double tap is never worse than a single one.
		if( picked == NULL || obj == NULL || !obj->isLocallyControlled() ||
				!picked->isMassSelectable() )
		{
			// ...except a double tap on bare ground, which has its own meaning the player
			// can switch on: Options -> CONTROL OPTIONS -> "Double Click Guard"
			// (m_doubleClickAttackMove) makes a double click on the ground an attack-move
			// instead of a plain move.  Reported on the MYSOREZ port as "the Double Click
			// Guard checkbox does nothing": the flag is only ever read while handling
			// MSG_MOUSE_LEFT_DOUBLE_CLICK in CommandXlat, and a natively resolved double
			// tap never puts that message in the stream.  So do here exactly what that
			// case does -- same message, same guard mode, same academy stat -- rather than
			// route a synthetic double click through the translators just to reach it.
			//
			// Only for a tap that picked nothing at all. Double-tapping an enemy or a
			// neutral object stays an ordinary tap (an attack, a capture), keeping the
			// "never worse than a single tap" rule above intact.
			if( picked == NULL &&
					TheGlobalData != NULL && TheGlobalData->m_doubleClickAttackMove &&
					hasControllableSelection() && TheMessageStream != NULL )
			{
				Coord3D pos;
				if( TheTacticalView->screenToTerrain( &pixel, &pos ) )
				{
					GameMessage *newMsg =
						TheMessageStream->appendMessage( GameMessage::MSG_DO_GUARD_POSITION );
					newMsg->appendLocationArgument( pos );
					newMsg->appendIntegerArgument( GUARDMODE_NORMAL );

					if( ThePlayerList != NULL && ThePlayerList->getLocalPlayer() != NULL )
						ThePlayerList->getLocalPlayer()->getAcademyStats()
							->recordDoubleClickAttackMoveOrderGiven();

					// Reforged Mobile Classic @port 2026-12-13 MYSOREZ calls the touch
					// entry point triggerTouchAttackMoveGuardHint(&pos) here, because
					// InGameUI::triggerDoubleClickAttackMoveGuardHint() reads TheMouse's
					// position and creates no decal for a finger.  Reforged has only the
					// mouse-reading version, so the guard order is given but its ground
					// hint is not drawn.
					// TODO(port): add InGameUI::triggerTouchAttackMoveGuardHint(const Coord3D *).
					return;
				}
			}

			tap( x, y );
			return;
		}

		selectOnly( picked, FALSE );
		TheInGameUI->selectMatchingAcrossScreen();
	}

	//-------------------------------------------------------------------------------------
	Bool armedTargetValid( Int x, Int y )
	{
		if( !hasArmedCommand() || TheGameClient == NULL || TheTacticalView == NULL )
			return FALSE;

		ICoord2D pixel;
		pixel.x = x;
		pixel.y = y;

		Coord3D pos;
		if( !TheTacticalView->screenToTerrain( &pixel, &pos ) )
			return FALSE;

		// EVALUATE_ONLY: the same question the engine asks itself to pick between the
		// valid and invalid cursor art, asked directly instead of read back off a bitmap.
		const GameMessage::Type t =
			TheGameClient->evaluateContextCommand( pickForOrder( pixel ), &pos, CommandTranslator::EVALUATE_ONLY );

		return ( t != GameMessage::MSG_INVALID );
	}

	//-------------------------------------------------------------------------------------
	void reportUiHold( Int x, Int y, Bool held )
	{
		controlBarSetTouchHoldPoint( x, y, held );
	}

	//-------------------------------------------------------------------------------------
	Bool isDescriptionShown()
	{
		return controlBarIsBuildTooltipLayoutVisible();
	}

	//-------------------------------------------------------------------------------------
	Bool withdrawReadButtonPress()
	{
		if( TheWindowManager == NULL )
			return FALSE;

		// The grab window is the button the press went to (the window manager grabs it on
		// the down and routes the matching up to it). Check-like buttons act on the down
		// already, so there is nothing left to take back for them.
		GameWindow *pressed = TheWindowManager->winGetGrabWindow();
		if( pressed == NULL || !BitTest( pressed->winGetStyle(), GWS_PUSH_BUTTON ) ||
				BitTest( pressed->winGetStatus(), WIN_STATUS_CHECK_LIKE ) )
			return FALSE;

		TheWindowManager->winSendInputMsg( pressed, GWM_MOUSE_LEAVING, 0, 0 );
		return TRUE;
	}

	//-------------------------------------------------------------------------------------
	void cancelOrDeselect()
	{
		if( TheInGameUI == NULL )
			return;

		// Same precedence a right-click has, minus the right-click: back out of the most
		// recent commitment first, and only clear the selection if there is nothing to
		// back out of.
		if( TheInGameUI->getGUICommand() != NULL )
		{
			TheInGameUI->setGUICommand( NULL );
			return;
		}

		// The touch modifier modes end here, together with the selection: a mode is a way
		// of giving orders to the selection, so it has no use once the selection is gone;
		// to leave the mode and keep the units, press the lit button.
		TheInGameUI->setForceAttackMode( FALSE );
		TheInGameUI->setWaypointMode( FALSE );

		if( TheInGameUI->getPendingPlaceSourceObjectID() != INVALID_ID )
		{
			TheInGameUI->placeBuildAvailable( NULL, NULL );
			TheInGameUI->setPreventLeftClickDeselectionInAlternateMouseModeForOneClick( FALSE );
			return;
		}

		TheInGameUI->deselectAllDrawables();
	}

	//-------------------------------------------------------------------------------------
	Bool lookAtRadarPoint( Int x, Int y )
	{
		if( TheRadar == NULL || TheWindowManager == NULL || TheTacticalView == NULL )
			return FALSE;

		// getWindowUnderCursor() reports the deepest window a press here would be routed
		// to, which for the radar is whatever child happens to sit at that pixel -- so walk
		// up to the radar window itself. Radar::isRadarWindow() is the engine's own test;
		// the window is looked up once per map in Radar::newMap.
		//
		// Reforged Mobile Classic @port 2026-12-13 MYSOREZ uses getWindowForInputAt(); this
		// engine's equivalent is getWindowUnderCursor(), which likewise discards
		// WIN_STATUS_NO_INPUT windows.
		Bool onRadar = FALSE;
		for( GameWindow *win = TheWindowManager->getWindowUnderCursor( x, y );
				 win != NULL;
				 win = win->winGetParent() )
		{
			if( TheRadar->isRadarWindow( win ) )
			{
				onRadar = TRUE;
				break;
			}
		}

		if( !onRadar )
			return FALSE;

		// Radar::screenPixelToWorld does the whole conversion the radar callback does by
		// hand -- window-relative pixel, radar cell, world point -- and fails cleanly for a
		// pixel that is inside the window but outside the map's part of it.
		ICoord2D pixel;
		pixel.x = x;
		pixel.y = y;

		Coord3D world;
		if( !TheRadar->screenPixelToWorld( &pixel, &world ) )
			return FALSE;

		// Straight to the view, exactly as ControlBarCallback.cpp does for a right click.
		// Not a synthesized right click: a raw right button in the message stream is what
		// left the camera latched into an edge scroll before (see the header comment on
		// this module), and nothing about moving the camera needs the message stream.
		//
		// Reforged Mobile Classic @port 2026-12-13 MYSOREZ calls userLookAt(); this engine
		// has no user-control lock, and View::lookAt is public, so call it directly.
		TheTacticalView->lookAt( &world );
		return TRUE;
	}

}  // namespace TouchInput
