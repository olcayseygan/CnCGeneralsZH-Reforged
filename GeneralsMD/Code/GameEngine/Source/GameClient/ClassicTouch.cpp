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

// ClassicTouch.cpp: see ClassicTouch.h.
//
// Reforged Mobile Classic @port 2026-12-13 Adapted from MYSOREZ's GeneralsZH Android port
// (Core/GameEngineDevice/Source/SDL3GameEngine.cpp, the TouchState machine).  The phases,
// thresholds and the reasons for each are kept; the SDL event plumbing, the mouse-message
// helpers and the camera calls are mapped onto this engine's APIs.  Every place where the
// mapping is not one-to-one is marked "Reforged Mobile Classic @port".

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ClassicTouch.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/TouchInput.h"
#include "GameClient/TouchTrace.h"
#include "GameClient/TouchUI.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "Lib/Clock.h"

#include <math.h>

namespace {

// ------------------------------------------------------------------------------------------------
// Thresholds (MYSOREZ's constants, unchanged).
// ------------------------------------------------------------------------------------------------

// A held-still finger released without ever moving is a long press.
const UnsignedInt LONG_PRESS_MS = 600;

// Area-selection's hold-then-drag threshold is deliberately its own (shorter) constant, not
// LONG_PRESS_MS -- reusing the full long-press delay felt too laggy before a selection box would
// even start responding to the drag. Kept separate so the long-press timing (a released tap, not
// a drag) is untouched.
const UnsignedInt SELECT_HOLD_MS = 250;

// Single dead-zone distance is the ONLY thing deciding tap vs. drag -- no settle timer.  16px
// doubles as both the standard Android touch-slop range and enough slack to absorb
// stationary-hold tremor while waiting out LONG_PRESS_MS.
const Real TAP_DEAD_ZONE_PX = 16.0f;

// Double-tap: select all of the clicked unit's type on screen, matching the PC's double-click.
// 350ms/40px roughly matches Android's own double-tap timeout plus slack for finger imprecision.
const UnsignedInt DOUBLE_TAP_MS = 350;
const Real DOUBLE_TAP_DIST_PX = 40.0f;

// Two-finger tap-to-cancel: both fingers must stay within this distance of where they landed for
// the whole gesture to count as a tap instead of a pan/zoom.  A bit more generous than
// TAP_DEAD_ZONE_PX since two simultaneous fingers naturally drift a little more than one.
const Real TWO_FINGER_TAP_MAX_PX = 24.0f;

// Momentum (inertia): releasing a single-finger pan while it is still moving fast coasts for a
// bit, decelerating, instead of stopping dead.  Everything is per SECOND -- at 240 fps the touch
// panel delivers no sample in many frames, so a per-frame speed was often exactly zero and the
// coast depended on the frame rate.
const Real MOMENTUM_MIN_START_PX_PER_SEC = 120.0f;	// below this release speed, don't bother coasting
const Real MOMENTUM_STOP_PX_PER_SEC = 30.0f;				// below this, coasting has died down enough to stop
const Real MOMENTUM_FRICTION_PER_60TH = 0.92f;			// velocity *= this per 1/60 s while coasting
const UnsignedInt PAN_VELOCITY_WINDOW_MS = 80;			// release speed: finger path over the last 80 ms
const UnsignedInt PAN_REST_BEFORE_LIFT_MS = 100;		// no sample for 100 ms before lifting = finger stopped

// Pinch zoom calibration.  MYSOREZ derives 0.25 world-height units per pixel from its wheel tick
// (40 px == one tick == 10 units).  Reforged's wheel notch is ZOOM_STEP_HEIGHT, 60 units (View.cpp),
// so the same 40 px pinch is 1.5 units here and a pinch feels like the wheel it replaces.
const Real ZOOM_HEIGHT_PER_PIXEL = 1.5f;

// ------------------------------------------------------------------------------------------------
// Gesture state.
// ------------------------------------------------------------------------------------------------

struct TouchState
{
	enum Phase
	{
		IDLE,					// no fingers tracked
		PENDING,			// finger1 down, gesture identity not yet known, nothing sent
		PANNING,			// finger1 dragged past the dead zone -- direct camera pan, no mouse involved
		TWOFINGER,		// two fingers down -- direct camera pan (centroid) + zoom (spread) + twist, per frame
		MOMENTUM,			// finger lifted after a fast pan -- coasting with decaying velocity, no finger involved
		PLACING,			// finger1 dragged past the dead zone while a building placement is pending --
									// anchor already sent, drag now sets rotation angle (PlaceEventTranslator)
		SELECTING,		// finger1 held past SELECT_HOLD_MS, THEN dragged past the dead zone -- area
									// selection box, anchor already sent (SelectionXlat)
		TARGETING,		// finger1 landed on the battlefield while a GUI command (ability, special power)
									// was armed -- the finger IS the aiming reticle, and release commits it
		LIST_SCROLL,	// finger1 landed on a list box and dragged past the dead zone -- the list follows
									// the finger, nothing goes to the window manager, release selects nothing
		LIST_FLING,		// the finger lifted from a list mid-swipe -- the list coasts, slowing down
		UI_PRESS			// finger1 landed directly on a GameWindow -- LEFT_BUTTON_DOWN already sent
	};

	static const Int PAN_SAMPLES = 16;

	Phase phase;
	Int64 finger1;
	Int64 finger2;
	Int downX, downY;							// finger1 down position (game pixels), fixed until release
	Int lastX, lastY;							// finger1 latest position
	UnsignedInt downTicks;
	GameWindow *listBox;					// list box under finger1 at touch-down, see LIST_SCROLL
	Bool deferredPress;						// UI_PRESS on a fire-on-down button: press sent at release

	// Native touch camera control: pan/zoom go straight to TheTacticalView, driven by real
	// per-frame finger deltas -- no synthetic mouse motion, no wheel-tick translation.
	Real panLastPxX, panLastPxY;		// last processed finger1 pixel pos, single-finger PANNING

	// Momentum: the finger's velocity at release, in pixels per SECOND, carried over as the
	// coasting phase's starting velocity.
	Real panVelX, panVelY;
	// A virtual "finger" position that MOMENTUM advances by panVel each frame (screenToTerrain
	// needs real screen coordinates to project, even though no finger is there any more).
	Real momentumX, momentumY;
	UnsignedInt momentumLastMs;		// when MOMENTUM last advanced

	// The finger's recent path while PANNING, as timestamped touch samples, so the release
	// velocity comes from the finger rather than from the rendered frame.
	Real panSampleX[PAN_SAMPLES];
	Real panSampleY[PAN_SAMPLES];
	UnsignedInt panSampleMs[PAN_SAMPLES];
	Int panSampleCount;						// valid samples, newest at index (panSampleNext - 1)
	Int panSampleNext;

	// TWOFINGER tracking: both fingers' current pixel positions, plus the last-processed
	// centroid/spread so the per-frame step can diff against them.  No classification: both
	// signals are always live.
	Real f1px, f1py, f2px, f2py;
	Real twoCentroidLastX, twoCentroidLastY;
	Real twoDistLastPx;
	// Two-finger twist -> camera rotation.  twoAngleLastRad is the finger-to-finger angle on the
	// previous frame; twoTwistAccumRad is how far the gesture has twisted in total, used only to
	// decide whether the player MEANT to rotate.
	Real twoAngleLastRad;
	Real twoTwistAccumRad;
	Bool twoRotateArmed;

	// Two-finger tap-to-cancel: frozen landing position of each finger (never overwritten by
	// later motion), so release can tell "barely moved, that was a tap" from "a real pan/zoom".
	Real twoDownX1, twoDownY1, twoDownX2, twoDownY2;

	// Double-tap tracking (single-finger taps only).
	Bool hasLastTap;
	UnsignedInt lastTapTicks;
	Real lastTapX, lastTapY;

	// LIST_SCROLL: the list's finger position on the last motion, and the sub-pixel carry.
	Int listLastY;
	Real listScrollCarry;
	// LIST_FLING: the list's coasting speed, in pixels per SECOND (positive = towards later
	// rows), and when it last advanced.
	Real listMomentumY;
	UnsignedInt listMomentumLastMs;

	TouchState()
	{
		phase = IDLE;
		finger1 = 0;
		finger2 = 0;
		downX = downY = lastX = lastY = 0;
		downTicks = 0;
		listBox = NULL;
		deferredPress = FALSE;
		panLastPxX = panLastPxY = 0.0f;
		panVelX = panVelY = 0.0f;
		momentumX = momentumY = 0.0f;
		momentumLastMs = 0;
		for( Int i = 0; i < PAN_SAMPLES; ++i )
		{
			panSampleX[i] = panSampleY[i] = 0.0f;
			panSampleMs[i] = 0;
		}
		panSampleCount = panSampleNext = 0;
		f1px = f1py = f2px = f2py = 0.0f;
		twoCentroidLastX = twoCentroidLastY = 0.0f;
		twoDistLastPx = 0.0f;
		twoAngleLastRad = twoTwistAccumRad = 0.0f;
		twoRotateArmed = FALSE;
		twoDownX1 = twoDownY1 = twoDownX2 = twoDownY2 = 0.0f;
		hasLastTap = FALSE;
		lastTapTicks = 0;
		lastTapX = lastTapY = 0.0f;
		listLastY = 0;
		listScrollCarry = 0.0f;
		listMomentumY = 0.0f;
		listMomentumLastMs = 0;
	}
};

TouchState s_touch;

// The SDL timestamp (ms) of the finger event being handled, so every message pushed in response
// carries the same time base as SdlMouse's messages.  Set at the top of ClassicTouch_handleFinger.
UnsignedInt s_eventMs = 0;

// ------------------------------------------------------------------------------------------------
// Camera: what the gesture means directly, with no message stream in between.
//
// MYSOREZ gates these on TheShell being active and on the script owning the camera.  The same
// checks are made here -- a finger must not fight a cutscene, and a menu's decorative background
// map is not the player's camera.
// ------------------------------------------------------------------------------------------------

Bool scriptOwnsCamera( void )
{
	if( TheTacticalView == NULL )
		return TRUE;

	if( TheShell != NULL && TheShell->isShellActive() )
		return TRUE;

	// No client UI yet (early startup): there is no match camera to drive, and the
	// W3DView zoom path asks TheInGameUI about scrolling.
	if( TheInGameUI == NULL )
		return TRUE;

	// Disable Input is what stops the mouse from scrolling on the PC as well
	// (LookAtTranslator::setScrolling returns immediately when input is disabled).
	if( !TheInGameUI->getInputEnabled() )
		return TRUE;

	if( !TheTacticalView->isCameraMovementFinished() )
		return TRUE;
	if( TheTacticalView->getCameraLock() != INVALID_ID )
		return TRUE;
	if( TheTacticalView->getCameraLockDrawable() != NULL )
		return TRUE;
	if( TheTacticalView->isFreeCamera() )
		return TRUE;

	return FALSE;
}

// Applies a camera pan by projecting the finger's previous and current screen position onto the
// ground (View::screenToTerrain) and moving the camera by the resulting world-space difference.
// Dimensionally exact by construction -- it asks "where does this screen point actually sit on the
// ground" rather than guessing a pixel-to-world ratio -- and it adapts to zoom, angle and screen
// resolution.  Sign: the ground point that was under the finger before should be under the finger
// after (drag-the-map feel), so the camera moves by (worldAtOld - worldAtNew).
void applyCameraPan( Real fromPxX, Real fromPxY, Real toPxX, Real toPxY )
{
	if( TheTacticalView == NULL || scriptOwnsCamera() )
		return;

	// Sub-pixel steps: screenToTerrain() takes whole pixels, and a coast or a slow drag moves
	// well under one pixel per frame.  Project a stretched copy of the step instead (at least
	// PAN_PROJECT_MIN_PX long, same direction) and scale the world delta back down -- the
	// projection is locally linear over a few pixels, so this is the step's true size.
	const Real PAN_PROJECT_MIN_PX = 16.0f;
	const Real stepX = toPxX - fromPxX;
	const Real stepY = toPxY - fromPxY;
	const Real absX = fabsf( stepX );
	const Real absY = fabsf( stepY );
	const Real stepLen = ( absX > absY ) ? absX : absY;
	if( stepLen <= 0.0f )
		return;
	const Real stretch = ( stepLen < PAN_PROJECT_MIN_PX ) ? ( PAN_PROJECT_MIN_PX / stepLen ) : 1.0f;

	ICoord2D fromScreen, toScreen;
	fromScreen.x = (Int)floorf( fromPxX + 0.5f );
	fromScreen.y = (Int)floorf( fromPxY + 0.5f );
	toScreen.x = (Int)floorf( fromPxX + stepX * stretch + 0.5f );
	toScreen.y = (Int)floorf( fromPxY + stepY * stretch + 0.5f );

	Coord3D worldFrom, worldTo;
	const Bool fromOk = TheTacticalView->screenToTerrain( &fromScreen, &worldFrom );
	const Bool toOk = TheTacticalView->screenToTerrain( &toScreen, &worldTo );
	if( !fromOk || !toOk )
		return;		// off the playable terrain (map edge, above the horizon): skip this increment

	Coord3D pos;
	TheTacticalView->getPosition( &pos );
	pos.x += ( worldFrom.x - worldTo.x ) / stretch;
	pos.y += ( worldFrom.y - worldTo.y ) / stretch;
	TheTacticalView->userSetPosition( &pos );

	// View::setPosition() is a bare m_pos assignment; W3DView only rebuilds its camera
	// transform (and invalidates screenToTerrain's cache) when m_recalcCamera is set.
	TheTacticalView->forceRedraw();
}

// A one-frame camera zoom from a change in inter-finger pixel distance.  Fingers moving apart
// (distance growing) zooms in.
void applyCameraZoom( Real distDeltaPx )
{
	if( TheTacticalView == NULL || distDeltaPx == 0.0f || scriptOwnsCamera() )
		return;
	TheTacticalView->userZoom( -distDeltaPx * ZOOM_HEIGHT_PER_PIXEL );
}

// Two-finger twist -> camera yaw.  MYSOREZ calls userSetAngle(); this engine has no user-control
// lock and setAngle is the public, immediate yaw the keyboard's own rotate ends at, so it is
// called directly.
void applyCameraRotate( Real deltaRad )
{
	if( TheTacticalView == NULL || deltaRad == 0.0f || scriptOwnsCamera() )
		return;
	TheTacticalView->setAngle( TheTacticalView->getAngle() + deltaRad );
}

// ------------------------------------------------------------------------------------------------
// The message-stream bridge for everything that is not direct camera control.
//
// Each pushes exactly the GameMessage a real mouse would have produced for the same physical
// action, straight onto TheMessageStream, and nothing else.  No phantom pointer persists between
// gestures: a position is published only when a real finger event gives a real position.
// ------------------------------------------------------------------------------------------------

ICoord2D touchPixel( Int x, Int y )
{
	ICoord2D p;
	p.x = x;
	p.y = y;
	return p;
}

void pushMousePosition( Int x, Int y )
{
	if( TheMessageStream == NULL )
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_RAW_MOUSE_POSITION );
	msg->appendPixelArgument( touchPixel( x, y ) );
	msg->appendIntegerArgument( TheKeyboard ? TheKeyboard->getModifierFlags() : 0 );
}

void pushMouseButton( GameMessage::Type type, Int x, Int y )
{
	if( TheMessageStream == NULL )
		return;
	GameMessage *msg = TheMessageStream->appendMessage( type );
	msg->appendPixelArgument( touchPixel( x, y ) );
	msg->appendIntegerArgument( TheKeyboard ? TheKeyboard->getModifierFlags() : 0 );
	msg->appendIntegerArgument( (Int)s_eventMs );	// the finger event's own time, as Mouse.cpp reports it
}

// One wheel notch at a point, as Mouse.cpp writes it: "Real spin in notches, + is away, - is toward user".
void pushMouseWheel( Real notches, Int x, Int y )
{
	if( TheMessageStream == NULL )
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_RAW_MOUSE_WHEEL );
	msg->appendPixelArgument( touchPixel( x, y ) );
	msg->appendRealArgument( notches );
	msg->appendIntegerArgument( TheKeyboard ? TheKeyboard->getModifierFlags() : 0 );
}

// The truthful statement after a lift is not "the pointer moved somewhere else", it is "there is
// no pointer".  An off-screen position says exactly that: getWindowUnderCursor() finds nothing
// there, so winProcessMouseEvent's enter/leave tail sends MOUSE_LEAVING to whatever held the
// region and clears it.  Must come AFTER the button-up: the leave tail only runs while the grab
// window is null, and the up is what clears the grab.
void pushPointerGone( void )
{
	pushMousePosition( -1, -1 );
}

// ------------------------------------------------------------------------------------------------
// Window-manager helpers.
// ------------------------------------------------------------------------------------------------

// A raw getWindowUnderCursor() hit is not by itself proof a touch landed on real, click-blocking
// UI.  The bug the UI_PRESS path exists for is specifically about PUSH-BUTTON hold timing, so
// only a leaf window whose own STYLE includes GWS_PUSH_BUTTON counts as a real UI press.
// getWindowUnderCursor() already recurses to the deepest child at the point, so this is checking
// the actual clicked widget, not a container it happens to sit inside.
Bool isRealUiHit( GameWindow *hit )
{
	return hit != NULL && BitTest( hit->winGetStyle(), GWS_PUSH_BUTTON );
}

// "Does this finger position mean a point on the battlefield?"  Ask the window manager the same
// thing winProcessMouseEvent asks itself: which window does a press here belong to?  A null
// answer -- and only a null answer -- means the press belongs to the world.  That covers
// dialogs, list boxes, sliders and panels alike, and excludes WIN_STATUS_NO_INPUT decorative
// windows, because getWindowUnderCursor() excludes them too.
Bool touchPointBelongsToUi( Int px, Int py )
{
	return TheWindowManager != NULL && TheWindowManager->getWindowUnderCursor( px, py ) != NULL;
}

// The list box (map list, replays, combo drop-down, lobby lists) a finger at this point would
// scroll, or null: the hit window itself or the nearest ancestor that is a list.  The scroll
// bar's arrows and thumb are push buttons and never get here -- they take the UI_PRESS path.
GameWindow *listBoxAt( Int px, Int py )
{
	if( TheWindowManager == NULL )
		return NULL;
	for( GameWindow *w = TheWindowManager->getWindowUnderCursor( px, py ); w != NULL; w = w->winGetParent() )
	{
		if( BitTest( w->winGetStyle(), GWS_SCROLL_LISTBOX ) )
			return w;
	}
	return NULL;
}

// ------------------------------------------------------------------------------------------------
// Pan velocity from the finger's own timestamped samples.
// ------------------------------------------------------------------------------------------------

void resetPanSamples( void )
{
	s_touch.panSampleCount = 0;
	s_touch.panSampleNext = 0;
}

void recordPanSample( Real x, Real y, UnsignedInt ms )
{
	const Int i = s_touch.panSampleNext;
	s_touch.panSampleX[i] = x;
	s_touch.panSampleY[i] = y;
	s_touch.panSampleMs[i] = ms;
	s_touch.panSampleNext = ( i + 1 ) % TouchState::PAN_SAMPLES;
	if( s_touch.panSampleCount < TouchState::PAN_SAMPLES )
		++s_touch.panSampleCount;
}

// The finger's velocity at lift, in pixels per second: the straight line from the oldest sample
// inside PAN_VELOCITY_WINDOW_MS to the newest one.  Zero when the finger rested before lifting --
// a deliberate stop must stay a stop.  All arithmetic is on SDL's own timestamps, so only their
// differences matter; unsigned subtraction is wrap-safe.
void panReleaseVelocity( UnsignedInt liftMs, Real &velX, Real &velY )
{
	velX = velY = 0.0f;
	if( s_touch.panSampleCount < 2 )
		return;
	const Int n = TouchState::PAN_SAMPLES;
	const Int newest = ( s_touch.panSampleNext - 1 + n ) % n;
	const UnsignedInt newestMs = s_touch.panSampleMs[newest];
	if( (UnsignedInt)( liftMs - newestMs ) > PAN_REST_BEFORE_LIFT_MS )
		return;
	Int oldest = newest;
	for( Int k = 1; k < s_touch.panSampleCount; ++k )
	{
		const Int i = ( newest - k + n ) % n;
		if( (UnsignedInt)( newestMs - s_touch.panSampleMs[i] ) > PAN_VELOCITY_WINDOW_MS )
			break;
		oldest = i;
	}
	if( oldest == newest )
		return;
	const Real dt = (Real)(UnsignedInt)( newestMs - s_touch.panSampleMs[oldest] ) * 0.001f;
	if( dt <= 0.0f )
		return;
	velX = ( s_touch.panSampleX[newest] - s_touch.panSampleX[oldest] ) / dt;
	velY = ( s_touch.panSampleY[newest] - s_touch.panSampleY[oldest] ) / dt;
}

// ------------------------------------------------------------------------------------------------
// Finger down.
// ------------------------------------------------------------------------------------------------

void handleFingerDown( Int64 fingerID, Int px, Int py )
{
	touchTrace( "down", px, py, (Int)fingerID );
	if( s_touch.phase == TouchState::IDLE || s_touch.phase == TouchState::MOMENTUM || s_touch.phase == TouchState::LIST_FLING )
	{
		// Reforged Mobile Classic @port 14/12/2026 The window manager publishes
		// TheMouse's stored point every frame; on a touchscreen nothing moves it, so
		// it stays wherever the last real mouse event left it.  The WM's touch
		// scroll then reads that stale point as a huge drag right after a press,
		// takes the press back (clearing the button's selected state, so the
		// release is ignored and no command runs) and replays wheel notches.
		// While the classic model owns the fingers, the stored point is the
		// finger's.  (MYSOREZ: "the mouse's own position each pass is the
		// finger's, not the cursor's".)
		if( TheMouse != NULL )
			TheMouse->setPosition( px, py );

		// A finger landing directly on a GUI window skips the PENDING classification and gets
		// a REAL, immediate LEFT_BUTTON_DOWN instead: holding a group-panel button must start
		// accumulating WIN_STATE_SELECTED at the physical touch-down, not 0-250ms later at a
		// motion event.  A UI press is unambiguous the instant it happens, exactly like a
		// mouse press over a button.
		GameWindow *uiHit = ( TheWindowManager != NULL ) ? TheWindowManager->getWindowUnderCursor( px, py ) : NULL;

		// A DISABLED button is a UI press too: getWindowUnderCursor() does not descend into
		// disabled windows, so on a command the player cannot use yet it returns the panel
		// behind it.  Descend from that hit container, and from it only, with ignoreEnabled:
		// a global ignoreEnabled test would also find disabled overlay windows such as the
		// description popup itself.  The press is still delivered as a mouse press, which
		// the window manager routes by its own enabled-only hit test, so a disabled button
		// stays unpressable exactly as with a mouse.
		if( uiHit != NULL && !isRealUiHit( uiHit ) )
		{
			GameWindow *disabledHit = uiHit->winPointInChild( px, py, TRUE );
			if( isRealUiHit( disabledHit ) && !BitTest( disabledHit->winGetStatus(), WIN_STATUS_ENABLED ) )
				uiHit = disabledHit;
		}

		if( isRealUiHit( uiHit ) )
		{
			s_touch.finger1 = fingerID;
			s_touch.phase = TouchState::UI_PRESS;
			s_touch.downX = s_touch.lastX = px;
			s_touch.downY = s_touch.lastY = py;
			s_touch.downTicks = Clock_Milliseconds();
			pushMousePosition( px, py );
			// Window identity, status (the enabled bit is WIN_STATUS_ENABLED) and style.
			touchTrace( "hit", touchPtr( uiHit ), (Int)uiHit->winGetStatus(), (Int)uiHit->winGetStyle() );
			touchTrace( "ui_down", px, py, 0 );

			// Command buttons act on the DOWN (WIN_STATUS_ON_MOUSE_DOWN), so no handling of
			// the release could take it back.  A finger cannot hover, so the hold is its only
			// way to ask "what is this?" -- hold the press back for such a button and decide
			// at release: a tap sends down and up together, a hold released while the
			// description is up sends neither.
			s_touch.deferredPress =
				BitTest( uiHit->winGetStyle(), GWS_PUSH_BUTTON ) &&
				BitTest( uiHit->winGetStatus(), WIN_STATUS_ON_MOUSE_DOWN ) &&
				BitTest( uiHit->winGetStatus(), WIN_STATUS_ENABLED ) &&
				!BitTest( uiHit->winGetStatus(), WIN_STATUS_CHECK_LIKE );
			if( !s_touch.deferredPress )
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, px, py );

			// Tell the control bar a finger is down here, so it can keep the held button's
			// description alive.  It re-hit-tests this point every frame rather than
			// trusting a window pointer its own rebuilds invalidate.
			TouchInput::reportUiHold( px, py, TRUE );
			return;
		}

		// An armed command removes the ambiguity entirely -- there is nothing else a
		// battlefield touch can mean while one is pending -- so classify on that instead of
		// on the gesture.  Without this, a targeting drag came out as SELECTING (a selection
		// box over the battlefield) or PANNING (the camera moves, the radius decal freezes
		// because a pan publishes no positions).  Position only, no button: the command
		// must not fire until the finger lifts, which is what makes drag-to-aim work.
		// A touch the window manager would route to a widget is excluded: an armed command
		// does not make the whole screen a targeting surface.
		if( TheInGameUI != NULL && TheInGameUI->getGUICommand() != NULL && !touchPointBelongsToUi( px, py ) )
		{
			s_touch.finger1 = fingerID;
			s_touch.phase = TouchState::TARGETING;
			s_touch.downX = s_touch.lastX = px;
			s_touch.downY = s_touch.lastY = py;
			s_touch.downTicks = Clock_Milliseconds();
			TouchInput::beginAiming( px, py );
			return;
		}

		// A finger touching down during MOMENTUM grabs the map and stops the coast immediately.
		//
		// Defer BUTTON output: a finger landing could become a tap, a pan, a long-press, or
		// the first finger of a two-finger gesture.  A premature LMB down+up is a real click
		// to the game (e.g. it sets a rally point when a production building is selected).
		s_touch.finger1 = fingerID;
		s_touch.phase = TouchState::PENDING;
		s_touch.downX = s_touch.lastX = px;
		s_touch.downY = s_touch.lastY = py;
		s_touch.downTicks = Clock_Milliseconds();
		s_touch.listBox = listBoxAt( px, py );
		touchTrace( "list_at", touchPtr( s_touch.listBox ), px, py );
		{
			// What the finger actually landed on (style and status say what kind of window it
			// is and whether it is enabled), so a swipe that should scroll a list but does not
			// shows whether the list was even under the finger.
			GameWindow *under = TheWindowManager != NULL ? TheWindowManager->getWindowUnderCursor( px, py ) : NULL;
			touchTrace( "under", touchPtr( under ),
				under != NULL ? (Int)under->winGetStyle() : 0,
				under != NULL ? (Int)under->winGetStatus() : 0 );
		}

		// Move the cursor to the touch point NOW (motion clicks nothing, so the deferred-tap
		// protection is intact).  This lets the GUI process hover over the next frame(s)
		// before the tap commits -- hover-driven widgets (the Generals Challenge general
		// buttons, checkboxes that ignore a click unless WIN_STATE_HILITED was set by a
		// prior mouse-enter) then accept the click.
		//
		// Menus only: in a game the battlefield tap is resolved natively (TouchInput) and
		// needs no pointer, while in-game buttons take the UI_PRESS path above -- so
		// publishing a position here would only put a phantom pointer on the battlefield.
		const Bool inRealGame = ( TheGameLogic != NULL && TheGameLogic->isInGame() &&
		                          !TheGameLogic->isInShellGame() );
		if( !inRealGame )
			pushMousePosition( px, py );
	}
	else if( s_touch.phase == TouchState::PENDING || s_touch.phase == TouchState::PANNING ||
	         s_touch.phase == TouchState::TARGETING )
	{
		// Second finger: always becomes direct two-finger pan+zoom immediately, no
		// classification.  Pan and zoom are both continuous, real-pixel, 1:1 camera control,
		// so feeding both signals every frame is correct: two hands never move in perfect
		// lockstep, and the small pan drift is imperceptible next to the zoom.
		s_touch.finger2 = fingerID;
		s_touch.f1px = (Real)s_touch.lastX;		// finger1's current pixel pos
		s_touch.f1py = (Real)s_touch.lastY;
		s_touch.f2px = (Real)px;							// finger2's landing pixel pos
		s_touch.f2py = (Real)py;
		s_touch.twoDownX1 = s_touch.f1px;
		s_touch.twoDownY1 = s_touch.f1py;
		s_touch.twoDownX2 = s_touch.f2px;
		s_touch.twoDownY2 = s_touch.f2py;
		s_touch.twoCentroidLastX = ( s_touch.f1px + s_touch.f2px ) * 0.5f;
		s_touch.twoCentroidLastY = ( s_touch.f1py + s_touch.f2py ) * 0.5f;
		const Real ddx = s_touch.f2px - s_touch.f1px;
		const Real ddy = s_touch.f2py - s_touch.f1py;
		s_touch.twoDistLastPx = sqrtf( ddx * ddx + ddy * ddy );
		s_touch.twoAngleLastRad = atan2f( ddy, ddx );
		s_touch.twoTwistAccumRad = 0.0f;
		s_touch.twoRotateArmed = FALSE;
		s_touch.phase = TouchState::TWOFINGER;
	}
	else if( s_touch.phase == TouchState::PLACING )
	{
		// A second finger while rotating a pending building has no other meaning here
		// (PLACING deliberately does not support two-finger pan/zoom), so treat it as an
		// immediate cancel: this also clears the anchor/ghost icon, so finger1's subsequent
		// events are harmless no-ops.
		if( TheInGameUI != NULL )
			TheInGameUI->placeBuildAvailable( NULL, NULL );
		s_touch.phase = TouchState::IDLE;
	}
	else if( s_touch.phase == TouchState::SELECTING )
	{
		// A second finger during a selection box has no clean "abort" to call into:
		// SelectionTranslator only clears its internal drag-lock state from its
		// MSG_RAW_MOUSE_LEFT_BUTTON_UP handler, so leaving that message unsent would leave
		// the camera/selection state stuck.  Finalize with whatever box has been drawn so
		// far -- selecting the "wrong" units is trivially undone by tapping again, unlike
		// a half-placed building.
		pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, s_touch.lastX, s_touch.lastY );
		s_touch.phase = TouchState::IDLE;
	}
	// TWOFINGER with a third finger: ignored
}

// ------------------------------------------------------------------------------------------------
// Finger motion.
// ------------------------------------------------------------------------------------------------

void handleFingerMotion( Int64 fingerID, Int px, Int py, UnsignedInt timestampMs )
{
	if( fingerID == s_touch.finger1 )
	{
		s_touch.lastX = px;
		s_touch.lastY = py;
		// the stored pointer follows the finger a press decision depends on, and the window the
		// replayed wheel notches go to is the one under it
		if( ( s_touch.phase == TouchState::UI_PRESS || s_touch.phase == TouchState::PENDING ||
				s_touch.phase == TouchState::LIST_SCROLL ) && TheMouse != NULL )
			TheMouse->setPosition( px, py );
		if( s_touch.phase == TouchState::PANNING )
			recordPanSample( (Real)px, (Real)py, timestampMs );
		if( s_touch.phase == TouchState::TWOFINGER )
		{
			s_touch.f1px = (Real)px;
			s_touch.f1py = (Real)py;
		}
	}
	else if( s_touch.phase == TouchState::TWOFINGER && fingerID == s_touch.finger2 )
	{
		s_touch.f2px = (Real)px;
		s_touch.f2py = (Real)py;
	}
	else
	{
		return;
	}

	if( s_touch.phase == TouchState::PENDING && fingerID == s_touch.finger1 )
	{
		const Real moved = fabsf( (Real)px - (Real)s_touch.downX ) + fabsf( (Real)py - (Real)s_touch.downY );
		if( moved >= TAP_DEAD_ZONE_PX )
		{
			// A drag that started on a list scrolls the list, not the camera.  Re-hit-tested at
			// the press point rather than trusting the pointer taken at touch-down: a screen
			// change in between destroys windows, and a stale list must not be touched.
			if( s_touch.listBox != NULL && listBoxAt( s_touch.downX, s_touch.downY ) == s_touch.listBox )
			{
				s_touch.phase = TouchState::LIST_SCROLL;
				s_touch.listLastY = s_touch.downY;
				s_touch.listScrollCarry = 0.0f;
				touchTrace( "list_scroll", s_touch.downX, s_touch.downY, 0 );
			}
			else if( !( TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() ) )
			{
				// Reforged Mobile Classic @port 14/12/2026 In the menus a swipe scrolls what
				// is under it, as on any phone: the drag becomes wheel notches over the
				// window at the finger (WindowXlat hands them to the list or panel there).
				// No camera pan in the shell -- its camera does not move -- which is why the
				// swipe used to do nothing at all.  Same phase as a list scroll, with no list:
				// the motion branch replays notches instead of moving a list directly.
				s_touch.phase = TouchState::LIST_SCROLL;
				s_touch.listLastY = s_touch.downY;
				s_touch.listScrollCarry = 0.0f;
				touchTrace( "menu_scroll", s_touch.downX, s_touch.downY, 0 );
			}
			else if( TheInGameUI != NULL && TheInGameUI->getPendingPlaceType() != NULL )
			{
				// Building placement: a drag past the dead zone while a build is pending is
				// the rotate gesture, not a camera pan.  Send the button-down NOW, at the
				// ORIGINAL press point -- exactly like a real mouse press, which fires
				// before any drag -- so PlaceEventTranslator anchors the building where the
				// finger first touched, not where it dragged to.  Its
				// MSG_RAW_MOUSE_LEFT_BUTTON_DOWN case consumes the message, so this cannot
				// also register as an ordinary click/select.
				pushMousePosition( s_touch.downX, s_touch.downY );
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, s_touch.downX, s_touch.downY );
				// Feed the current position immediately too, so the rotation angle starts
				// responding without waiting for the next motion event.
				pushMousePosition( px, py );
				s_touch.phase = TouchState::PLACING;
			}
			else if( ( Clock_Milliseconds() - s_touch.downTicks ) >= SELECT_HOLD_MS )
			{
				// Area selection: held past SELECT_HOLD_MS WITHOUT crossing the dead zone,
				// then dragged -- draw a selection box instead of panning.  Quick drags (the
				// vastly more common case) are unaffected: this branch is only reachable once
				// SELECT_HOLD_MS has already elapsed.  Nothing is sent until this exact
				// moment, when the drag has genuinely started, so there is no premature
				// dispatch to corrupt.
				//
				// SelectionXlat's MSG_RAW_MOUSE_LEFT_BUTTON_DOWN handler records the anchor;
				// its MSG_RAW_MOUSE_POSITION handler starts drawing the box once past the
				// drag tolerance -- both shared with the desktop mouse path.
				pushMousePosition( s_touch.downX, s_touch.downY );
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, s_touch.downX, s_touch.downY );
				pushMousePosition( px, py );
				s_touch.phase = TouchState::SELECTING;
			}
			else
			{
				// Movement always wins, however long the finger sat still first.  Straight to a
				// direct camera pan -- no message stream involvement at all.
				s_touch.phase = TouchState::PANNING;
				s_touch.panLastPxX = (Real)px;
				s_touch.panLastPxY = (Real)py;
				resetPanSamples();
				recordPanSample( (Real)px, (Real)py, timestampMs );
				touchTrace( "pan_start", s_touch.downX, s_touch.downY, 0 );
			}
		}
	}
	else if( s_touch.phase == TouchState::LIST_SCROLL && fingerID == s_touch.finger1 )
	{
		// Reforged Mobile Classic @port 2026-12-13 MYSOREZ has GadgetListBoxTouchScrollBegin/
		// Move/End; this engine has the direct equivalent, GadgetListBoxScrollPixels, so the
		// list follows the finger with no window-manager grab and nothing to release.
		recordPanSample( (Real)px, (Real)py, timestampMs );	// the swipe's speed at lift, for the flick
		if( s_touch.listBox != NULL )
		{
			if( listBoxAt( s_touch.downX, s_touch.downY ) == s_touch.listBox )
			{
				s_touch.listScrollCarry += (Real)( s_touch.listLastY - py );	// drag up = later rows
				s_touch.listLastY = py;
				const Int pixels = (Int)s_touch.listScrollCarry;
				s_touch.listScrollCarry -= (Real)pixels;
				if( pixels != 0 && GadgetListBoxScrollPixels( s_touch.listBox, pixels ) != pixels )
					s_touch.listScrollCarry = 0.0f;	// hit an end: do not bank a jump for the way back
			}
		}
		else
		{
			// Wheel mode (a menu swipe that began off a list): one notch per list row of drag,
			// signed like Mouse.cpp writes them -- drag up (later rows) is a notch toward the user.
			s_touch.listScrollCarry += (Real)( s_touch.listLastY - py );
			s_touch.listLastY = py;
			const Real notch = (Real)( TouchUI_listRow() > 1 ? TouchUI_listRow() : 1 );
			while( s_touch.listScrollCarry >= notch )
			{
				pushMouseWheel( -1.0f, px, py );
				s_touch.listScrollCarry -= notch;
			}
			while( s_touch.listScrollCarry <= -notch )
			{
				pushMouseWheel( 1.0f, px, py );
				s_touch.listScrollCarry += notch;
			}
		}
	}
	else if( s_touch.phase == TouchState::SELECTING && fingerID == s_touch.finger1 )
	{
		// Every motion event feeds SelectionXlat's MSG_RAW_MOUSE_POSITION case (grows the
		// selection-box hint rectangle) directly -- message traffic, not a direct camera
		// call, so no per-frame staleness concern.
		pushMousePosition( px, py );
	}
	else if( s_touch.phase == TouchState::TARGETING && fingerID == s_touch.finger1 )
	{
		// Aiming asks the engine a question instead of feeding it a fake pointer:
		// armedTargetValid() runs the SAME evaluation the order will run, in EVALUATE_ONLY
		// mode, so the reticle cannot disagree with what release actually does.  Publishing a
		// position here is what used to latch the edge scroll and drag the GUI hilite around.
		if( TheInGameUI != NULL )
			TheInGameUI->setTouchAimPoint( px, py, TouchInput::armedTargetValid( px, py ) );
	}
	else if( s_touch.phase == TouchState::PLACING && fingerID == s_touch.finger1 )
	{
		// Every motion event feeds PlaceEventTranslator's MSG_RAW_MOUSE_POSITION case
		// (setPlacementEnd -> rotation angle) directly.
		pushMousePosition( px, py );
	}
	// PANNING and TWOFINGER do not apply the camera effect here -- once per frame in
	// ClassicTouch_perFrame(), so screenToTerrain never projects against a transform that has
	// already moved for an earlier event in the same frame.
}

// ------------------------------------------------------------------------------------------------
// Finger up / canceled.
// ------------------------------------------------------------------------------------------------

void handleFingerUp( Int64 fingerID, Bool canceled, Int px, Int py, UnsignedInt timestampMs )
{
	if( fingerID != s_touch.finger1 &&
	    !( s_touch.phase == TouchState::TWOFINGER && fingerID == s_touch.finger2 ) )
		return;

	// Set when a TWOFINGER lift continues as a single-finger pan with the remaining finger,
	// instead of resetting to IDLE.
	Bool continueAsSinglePan = FALSE;
	// Set when a fast PANNING release coasts into MOMENTUM instead of stopping dead.
	Bool startedMomentum = FALSE;
	// Set when a fast LIST_SCROLL release coasts into LIST_FLING instead.
	Bool startedListFling = FALSE;

	switch( s_touch.phase )
	{
		case TouchState::PENDING:
		{
			// A CANCELED touch (incoming call, notification shade, palm rejection) must not
			// become a committed tap -- that would be a phantom select/command click at the
			// cancel point.
			if( canceled )
				break;

			const UnsignedInt heldMs = Clock_Milliseconds() - s_touch.downTicks;
			touchTrace( "pending_up", (Int)heldMs, s_touch.downX, s_touch.downY );

			// A long press on the minimap moves the camera there instead.  Tested BEFORE the
			// deselect branch and before the window-manager replay, because both would
			// otherwise claim it: the replay turns every radar touch into a left button
			// down, and a left button down on the radar with units selected is an ORDER,
			// not a look.  On the radar a left click orders and a right click looks; a tap
			// is the left one, this is the right one.
			if( heldMs >= LONG_PRESS_MS &&
			    TouchInput::lookAtRadarPoint( s_touch.downX, s_touch.downY ) )
				break;

			// ...and not for a press that landed on UI the window manager owns.  Dwelling
			// on a dialog is not a battlefield gesture, and cancelOrDeselect() there would
			// throw away the armed command the player is holding the dialog open to use.
			// Suppressed while a building placement is pending too: the natural "press,
			// study the spot, release" pause would otherwise cancel the whole placement
			// instead of placing the building at the default angle -- falling through to
			// the plain-tap logic below places it instead.
			if( heldMs >= LONG_PRESS_MS &&
			    !( TheInGameUI != NULL && TheInGameUI->getPendingPlaceType() != NULL ) &&
			    !touchPointBelongsToUi( s_touch.downX, s_touch.downY ) )
			{
				TouchInput::cancelOrDeselect();
				break;
			}

			// The window manager gets first refusal, asked directly with no message and no
			// phantom pointer: a balanced down-then-up at the finger's own point, which is
			// exactly what a tap is.  If it takes the input, the tap was for the UI and the
			// battlefield must not also act on it.
			if( TheWindowManager != NULL )
			{
				ICoord2D uiPoint;
				uiPoint.x = s_touch.downX;
				uiPoint.y = s_touch.downY;

				// Hover first, and as its own pass.  winProcessMouseEvent does its
				// enter/leave tracking at the very end, and only while no window is
				// grabbed -- so a bare LEFT_DOWN reaches the widget while it is still
				// un-hilited, and the same call then sets the grab, meaning
				// GWM_MOUSE_ENTERING is never sent.  Widgets that ignore a click unless
				// WIN_STATE_HILITED was set by a prior mouse-enter (the generals-promotion
				// and Challenge checkboxes are exactly that) would never see a usable click.
				TheWindowManager->winProcessMouseEvent( GWM_MOUSE_POS, &uiPoint, NULL );

				// Reforged Mobile Classic @port 14/12/2026 A tap is always a LEFT click, however
				// long the finger rested: a hold used to replay a right-click on shell UI (for the
				// lobby's player menu), and a tap that lasts past the long-press delay then read
				// as a right-click on a button that wanted a left one -- "the button cannot be
				// tapped".  A right-click gesture can come back as its own explicit gesture if a
				// menu needs it; the plain tap must never carry one.
				const GameWindowMessage downMsg = GWM_LEFT_DOWN;
				const GameWindowMessage upMsg   = GWM_LEFT_UP;

				const WinInputReturnCode usedDown =
					TheWindowManager->winProcessMouseEvent( downMsg, &uiPoint, NULL );
				const WinInputReturnCode usedUp =
					TheWindowManager->winProcessMouseEvent( upMsg, &uiPoint, NULL );

				// ...and the pointer is gone again.  Direct call rather than a message
				// because this exchange is synchronous; the up above cleared the grab.
				ICoord2D nowhere;
				nowhere.x = -1;
				nowhere.y = -1;
				TheWindowManager->winProcessMouseEvent( GWM_MOUSE_POS, &nowhere, NULL );

				touchTrace( "wm", (Int)usedDown, (Int)usedUp, (Int)heldMs );
				if( usedDown == WIN_INPUT_USED || usedUp == WIN_INPUT_USED )
					break;
			}

			// Double-tap: select all of the clicked unit's type on screen, matching the PC's
			// double-click.
			const Real distFromLastTap = fabsf( (Real)s_touch.downX - s_touch.lastTapX )
			                           + fabsf( (Real)s_touch.downY - s_touch.lastTapY );
			const Bool isDoubleTap = s_touch.hasLastTap
				&& ( Clock_Milliseconds() - s_touch.lastTapTicks ) <= DOUBLE_TAP_MS
				&& distFromLastTap <= DOUBLE_TAP_DIST_PX;

			// Building placement stays a click: PlaceEventTranslator is its own
			// press/drag/release state machine with the angle and line-build rules in it, and
			// a press-and-release on a spot is exactly what a click faithfully represents.
			if( TheInGameUI != NULL && TheInGameUI->getPendingPlaceType() != NULL )
			{
				pushMousePosition( s_touch.downX, s_touch.downY );
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, s_touch.downX, s_touch.downY );
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, s_touch.downX, s_touch.downY );
			}
			else if( isDoubleTap )
			{
				TouchInput::doubleTap( s_touch.downX, s_touch.downY );
			}
			else
			{
				touchTrace( "tap", s_touch.downX, s_touch.downY, isDoubleTap ? 1 : 0 );
				TouchInput::tap( s_touch.downX, s_touch.downY );
			}

			// A completed double-tap starts a fresh sequence rather than chaining into a
			// false "triple click".
			s_touch.hasLastTap = !isDoubleTap;
			if( !isDoubleTap )
			{
				s_touch.lastTapTicks = Clock_Milliseconds();
				s_touch.lastTapX = (Real)s_touch.downX;
				s_touch.lastTapY = (Real)s_touch.downY;
			}
			break;
		}

		case TouchState::PANNING:
		{
			// A fast release coasts, decelerating, instead of stopping dead the instant the
			// finger lifts -- the per-frame MOMENTUM case keeps applying the pan with a
			// decaying velocity.  No message stream involvement either way.
			panReleaseVelocity( timestampMs, s_touch.panVelX, s_touch.panVelY );
			const Real speed = fabsf( s_touch.panVelX ) + fabsf( s_touch.panVelY );
			if( speed >= MOMENTUM_MIN_START_PX_PER_SEC )
			{
				s_touch.momentumX = (Real)s_touch.lastX;
				s_touch.momentumY = (Real)s_touch.lastY;
				s_touch.momentumLastMs = Clock_Milliseconds();
				s_touch.phase = TouchState::MOMENTUM;
				startedMomentum = TRUE;
			}
			break;
		}

		case TouchState::TWOFINGER:
		{
			// If neither finger moved more than TWO_FINGER_TAP_MAX_PX from where it landed,
			// the whole gesture was a two-finger tap -> cancel (a fast "cancel selection").
			// Otherwise the camera was already controlled per frame -- nothing to release --
			// and if the OTHER finger is still down, keep controlling the camera with it.
			if( !canceled )
			{
				const Real move1 = fabsf( s_touch.f1px - s_touch.twoDownX1 ) + fabsf( s_touch.f1py - s_touch.twoDownY1 );
				const Real move2 = fabsf( s_touch.f2px - s_touch.twoDownX2 ) + fabsf( s_touch.f2py - s_touch.twoDownY2 );
				if( move1 < TWO_FINGER_TAP_MAX_PX && move2 < TWO_FINGER_TAP_MAX_PX )
				{
					TouchInput::cancelOrDeselect();
				}
				else
				{
					if( fingerID == s_touch.finger1 )
					{
						s_touch.finger1 = s_touch.finger2;
						s_touch.lastX = (Int)s_touch.f2px;
						s_touch.lastY = (Int)s_touch.f2py;
						s_touch.panLastPxX = s_touch.f2px;
						s_touch.panLastPxY = s_touch.f2py;
					}
					else
					{
						s_touch.panLastPxX = (Real)s_touch.lastX;
						s_touch.panLastPxY = (Real)s_touch.lastY;
					}
					s_touch.finger2 = 0;
					s_touch.phase = TouchState::PANNING;
					resetPanSamples();
					recordPanSample( (Real)s_touch.lastX, (Real)s_touch.lastY, timestampMs );
					continueAsSinglePan = TRUE;
				}
			}
			break;
		}

		case TouchState::PLACING:
		{
			// A normal lift sends the button-up, which MetaEventTranslator turns into the
			// semantic MSG_MOUSE_LEFT_CLICK that PlaceEventTranslator's click case commits
			// (MSG_DOZER_CONSTRUCT) or, if the spot turned out illegal, resets the anchor to
			// try again WITHOUT leaving placement mode -- exactly like a real
			// press-drag-release.  A CANCELED touch never sends a matching up, so back out of
			// placement mode entirely instead.
			if( canceled )
			{
				if( TheInGameUI != NULL )
					TheInGameUI->placeBuildAvailable( NULL, NULL );
			}
			else
			{
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, px, py );
			}
			break;
		}

		case TouchState::SELECTING:
		{
			// Unlike PLACING, a CANCELED touch here also sends the button-up rather than
			// backing out of anything: SelectionTranslator has no equivalent to
			// placeBuildAvailable(NULL, NULL) to release its drag-lock state, so never
			// sending it would leave the camera/selection stuck -- strictly worse than
			// finalizing with whatever box was drawn so far.
			pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, px, py );
			break;
		}

		case TouchState::TARGETING:
		{
			// Release fires the ability where the finger let go.  A CANCELED touch must not:
			// leave the command armed and send nothing, so the player aims again rather than
			// having a superweapon land wherever the OS interrupted them.
			if( !canceled )
			{
				// A long press gets you out: a press held past LONG_PRESS_MS without ever
				// crossing the dead zone is the touchscreen's "get me out of here".
				// Otherwise:
				//
				// An armed command commits as a real click.  evaluateContextCommand()
				// dispatches only the CONTEXT commands -- special powers, hijack, carbomb,
				// sabotage, fire weapon, combat drop.  Guard, evacuate and the rest belong
				// to GUICommandTranslator (priority 40), which acts on MSG_MOUSE_LEFT_CLICK
				// and nothing else, and which is also what reports COMMAND_COMPLETE and so
				// clears the mode.  Dispatching them by hand would mean reimplementing
				// doGuardCommand() and its siblings.  The AIM stays native: the radius
				// circle and the valid/invalid answer come from
				// armedTargetValid()/setTouchAimPoint with no messages at all.  Only the
				// commit is a click, at the point the finger let go.
				const Real movedFromDown = fabsf( (Real)px - (Real)s_touch.downX )
				                         + fabsf( (Real)py - (Real)s_touch.downY );
				if( ( Clock_Milliseconds() - s_touch.downTicks ) >= LONG_PRESS_MS &&
				    movedFromDown < TAP_DEAD_ZONE_PX )
				{
					TouchInput::cancelOrDeselect();
				}
				else
				{
					pushMousePosition( px, py );
					pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, px, py );
					pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, px, py );
				}
			}
			break;
		}

		case TouchState::LIST_SCROLL:
		{
			// A fast swipe keeps the list moving after the finger lifts, slowing down -- the
			// phone flick everywhere else on the system.  Same velocity estimate and friction
			// as the camera's coast, applied to the list instead of the camera.
			Real velX, velY;
			panReleaseVelocity( timestampMs, velX, velY );
			const Real listSpeed = -velY;	// towards later rows, as the drag's pixels are
			if( fabsf( listSpeed ) >= MOMENTUM_MIN_START_PX_PER_SEC && s_touch.listBox != NULL )
			{
				s_touch.listMomentumY = listSpeed;
				s_touch.listMomentumLastMs = Clock_Milliseconds();
				s_touch.phase = TouchState::LIST_FLING;
				startedListFling = TRUE;	// the tail must not reset the phase
			}
			else
			{
				s_touch.listBox = NULL;
			}
			break;
		}

		case TouchState::UI_PRESS:
		{
			// Release at the ORIGINAL anchor, not wherever the finger ended up: this always
			// lands back on the same widget the press started on even if the finger drifted a
			// few pixels during a long hold -- exactly the natural tremor that used to cancel
			// a hold via GWM_MOUSE_LEAVING.
			//
			// A long hold released while the description is up takes the press back before
			// the up, exactly as a mouse sliding off the button does, so the button never
			// fires.  A tap, or a hold released before the description appeared, still acts.
			// A fire-on-down button got no press yet: the tap is sent whole here, unless the
			// hold was a read or the OS took the touch away.
			const Bool readHold = ( Clock_Milliseconds() - s_touch.downTicks ) >= LONG_PRESS_MS &&
				TouchInput::isDescriptionShown();
			pushMousePosition( s_touch.downX, s_touch.downY );
			if( s_touch.deferredPress )
			{
				if( !readHold && !canceled )
				{
					pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, s_touch.downX, s_touch.downY );
					pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, s_touch.downX, s_touch.downY );
				}
			}
			else
			{
				if( readHold )
					TouchInput::withdrawReadButtonPress();
				pushMouseButton( GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, s_touch.downX, s_touch.downY );
			}
			touchTrace( "ui_up", s_touch.deferredPress ? 1 : 0, readHold ? 1 : 0, canceled ? 1 : 0 );
			s_touch.deferredPress = FALSE;

			pushPointerGone();
			TouchInput::reportUiHold( 0, 0, FALSE );
			break;
		}

		default:
			break;
	}

	if( !continueAsSinglePan && !startedMomentum && !startedListFling )
		s_touch.phase = TouchState::IDLE;
}

}  // anonymous namespace

// ------------------------------------------------------------------------------------------------
// Public interface.
// ------------------------------------------------------------------------------------------------

Bool ClassicTouch_enabled( void )
{
	return TheGlobalData != NULL && TheGlobalData->m_touchLayout == TOUCH_LAYOUT_PC;
}

void ClassicTouch_handleFinger( Int64 fingerID, ClassicTouchFingerEvent event, Int x, Int y, UnsignedInt timestampMs )
{
	if( !ClassicTouch_enabled() )
		return;

	s_eventMs = timestampMs;

	// Feed the explicit aim point first, exactly where MYSOREZ does.  Anything that previews
	// where the player is pointing -- the ability radius, the building placement ghost -- reads
	// this instead of TheMouse, whose position on a touchscreen is a leftover from the last
	// gesture.  Validity only means something with a command armed; when none is, it is unread.
	// Never for a touch on the UI: a tap on a build button must not leave the aim sitting on it.
	const Bool touchIsOnUi = ( s_touch.phase == TouchState::UI_PRESS ) || touchPointBelongsToUi( x, y );
	if( TheInGameUI != NULL && !touchIsOnUi )
	{
		TheInGameUI->setTouchAimPoint( x, y,
			TouchInput::hasArmedCommand() ? TouchInput::armedTargetValid( x, y ) : FALSE );
	}

	// Reforged Mobile Classic @port 2026-12-13 MYSOREZ also writes the live finger position
	// into the mouse's cursor field (setTouchCursorPos) -- the field and nothing else, no
	// message -- so engine code that reads TheMouse's position for a preview sees the finger.
	if( TheMouse != NULL && !touchIsOnUi )
		TheMouse->setTouchCursorPos( x, y );

	switch( event )
	{
		case CLASSIC_TOUCH_FINGER_DOWN:
			handleFingerDown( fingerID, x, y );
			break;
		case CLASSIC_TOUCH_FINGER_MOTION:
			handleFingerMotion( fingerID, x, y, timestampMs );
			break;
		case CLASSIC_TOUCH_FINGER_UP:
			handleFingerUp( fingerID, FALSE, x, y, timestampMs );
			break;
		case CLASSIC_TOUCH_FINGER_CANCELED:
			handleFingerUp( fingerID, TRUE, x, y, timestampMs );
			break;
	}
}

void ClassicTouch_perFrame( void )
{
	if( !ClassicTouch_enabled() )
	{
		// The layout changed away from the classic model: stop owning the fingers.  Nothing is
		// sent -- the setting is changed from a menu, where no battlefield press is held.
		if( s_touch.phase != TouchState::IDLE )
			s_touch.phase = TouchState::IDLE;
		return;
	}

	if( s_touch.phase == TouchState::PANNING )
	{
		applyCameraPan( s_touch.panLastPxX, s_touch.panLastPxY, (Real)s_touch.lastX, (Real)s_touch.lastY );
		s_touch.panLastPxX = (Real)s_touch.lastX;
		s_touch.panLastPxY = (Real)s_touch.lastY;
	}
	else if( s_touch.phase == TouchState::TWOFINGER )
	{
		// Both signals, every frame, unconditionally.
		const Real cx = ( s_touch.f1px + s_touch.f2px ) * 0.5f;
		const Real cy = ( s_touch.f1py + s_touch.f2py ) * 0.5f;
		applyCameraPan( s_touch.twoCentroidLastX, s_touch.twoCentroidLastY, cx, cy );
		s_touch.twoCentroidLastX = cx;
		s_touch.twoCentroidLastY = cy;

		const Real dx = s_touch.f2px - s_touch.f1px;
		const Real dy = s_touch.f2py - s_touch.f1py;
		const Real dist = sqrtf( dx * dx + dy * dy );
		applyCameraZoom( dist - s_touch.twoDistLastPx );
		s_touch.twoDistLastPx = dist;

		// Twist the two fingers, rotate the camera.  It has to be ARMED, not applied
		// immediately: two fingers never pinch or drag perfectly parallel, so every zoom
		// carries a degree or two of incidental twist, and applying that would make the
		// camera creep whenever the player zooms.  Accumulate and only start rotating once
		// the gesture has clearly asked for it; from then on it is 1:1 for its lifetime.
		const Real angle = atan2f( dy, dx );
		Real twist = angle - s_touch.twoAngleLastRad;
		while( twist > PI )  { twist -= 2.0f * PI; }
		while( twist < -PI ) { twist += 2.0f * PI; }
		s_touch.twoAngleLastRad = angle;

		if( s_touch.twoRotateArmed )
		{
			applyCameraRotate( twist );
		}
		else
		{
			const Real TWIST_ARM_RAD = 0.14f;	// ~8 degrees of deliberate twist
			s_touch.twoTwistAccumRad += twist;
			if( fabsf( s_touch.twoTwistAccumRad ) >= TWIST_ARM_RAD )
				s_touch.twoRotateArmed = TRUE;
		}
	}
	else if( s_touch.phase == TouchState::MOMENTUM )
	{
		// Coast with the velocity the finger had at release, decaying every frame, using a
		// virtual "finger" that applyCameraPan's projection still needs real screen
		// coordinates for -- no actual finger is down during this phase.  Advanced by
		// elapsed time, not by frame, so the coast covers the same distance over the same
		// time at 30, 60 or 240 fps.  A long stall (a loading hitch) is clamped rather than
		// applied as one jump.
		const UnsignedInt nowMs = Clock_Milliseconds();
		Real dt = (Real)(UnsignedInt)( nowMs - s_touch.momentumLastMs ) * 0.001f;
		s_touch.momentumLastMs = nowMs;
		if( dt > 0.05f )
			dt = 0.05f;
		const Real newX = s_touch.momentumX + s_touch.panVelX * dt;
		const Real newY = s_touch.momentumY + s_touch.panVelY * dt;
		applyCameraPan( s_touch.momentumX, s_touch.momentumY, newX, newY );
		s_touch.momentumX = newX;
		s_touch.momentumY = newY;
		const Real friction = powf( MOMENTUM_FRICTION_PER_60TH, dt * 60.0f );
		s_touch.panVelX *= friction;
		s_touch.panVelY *= friction;
		const Real speed = fabsf( s_touch.panVelX ) + fabsf( s_touch.panVelY );
		if( speed < MOMENTUM_STOP_PX_PER_SEC )
			s_touch.phase = TouchState::IDLE;
	}
	else if( s_touch.phase == TouchState::LIST_FLING )
	{
		// The list coasts after a fast swipe, slowing down; advanced by elapsed time like the
		// camera's coast, and clamped the same way when a stall left a large gap.
		const UnsignedInt nowMs = Clock_Milliseconds();
		Real dt = (Real)(UnsignedInt)( nowMs - s_touch.listMomentumLastMs ) * 0.001f;
		s_touch.listMomentumLastMs = nowMs;
		if( dt > 0.05f )
			dt = 0.05f;
		s_touch.listScrollCarry += s_touch.listMomentumY * dt;
		const Int pixels = (Int)s_touch.listScrollCarry;
		s_touch.listScrollCarry -= (Real)pixels;
		if( pixels != 0 && ( s_touch.listBox == NULL ||
				GadgetListBoxScrollPixels( s_touch.listBox, pixels ) != pixels ) )
			s_touch.listMomentumY = 0.0f;	// the list is gone, or at an end
		s_touch.listMomentumY *= powf( MOMENTUM_FRICTION_PER_60TH, dt * 60.0f );
		if( fabsf( s_touch.listMomentumY ) < MOMENTUM_STOP_PX_PER_SEC )
		{
			s_touch.phase = TouchState::IDLE;
			s_touch.listBox = NULL;
		}
	}
}

GameMessageDisposition ClassicTouchTranslator::translateGameMessage( const GameMessage *msg )
{
	if( msg->getType() == GameMessage::MSG_FRAME_TICK )
		ClassicTouch_perFrame();
	return KEEP_MESSAGE;
}
