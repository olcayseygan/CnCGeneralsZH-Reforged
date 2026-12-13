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

// SdlInput.cpp: see SdlInput.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ClassicTouch.h"
#include "GameClient/Display.h"
#include "GameClient/IMEManagerPosix.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchTrace.h"
#include "SdlDevice/GameClient/SdlInput.h"
#include "SdlDevice/GameClient/SdlKeyTable.h"
#include "SdlDevice/GameClient/SdlKeyboard.h"
#include "SdlDevice/GameClient/SdlMouse.h"

#include <SDL3/SDL.h>

#include <math.h>

namespace {

Real theWheelCarry = 0.0f;		///< the fraction of a WM_MOUSEWHEEL unit not yet reported

void startTextInput( Int x, Int y, Int width, Int height )
{
	SDL_Window *window = SdlInput_gameWindow();
	if (window == NULL)
		return;
	/* The field's rectangle is in the game's pixels; SDL wants the window's points.  It is where the
		 platform puts its candidate list, so near enough is enough. */
	Int windowWidth = 0, windowHeight = 0;
	SDL_GetWindowSize( window, &windowWidth, &windowHeight );
	const Real sx = (TheDisplay != NULL && TheDisplay->getWidth() > 0) ? (Real)windowWidth / TheDisplay->getWidth() : 1.0f;
	const Real sy = (TheDisplay != NULL && TheDisplay->getHeight() > 0) ? (Real)windowHeight / TheDisplay->getHeight() : 1.0f;
	SDL_Rect area = { (int)(x * sx), (int)(y * sy), (int)(width * sx), (int)(height * sy) };
	SDL_SetTextInputArea( window, &area, 0 );
	SDL_StartTextInput( window );
}

void stopTextInput( void )
{
	SDL_Window *window = SdlInput_gameWindow();
	if (window != NULL)
		SDL_StopTextInput( window );
}

PosixIMEManager *theIME( void )
{
	// Off Windows CreateIMEManagerInterface makes a PosixIMEManager and nothing else
	return static_cast<PosixIMEManager *>( TheIMEManager );
}

UnsignedInt milliseconds( Uint64 timestampNs )
{
	return (UnsignedInt)(timestampNs / 1000000u);
}

SDL_FingerID theMouseFinger = 0;	///< the finger SDL is turning into the mouse, while theMouseFingerDown
Bool theMouseFingerDown = FALSE;

/* Reforged Mobile Classic @port 2026-12-13 In the PC touch layout ClassicTouch owns every finger,
	 so SDL's own touch-to-mouse synthesis must be off there -- otherwise each finger also arrives as
	 a mouse event and the tap is handled twice.  Every other layout keeps the default (on), because
	 the twin-thumb controls are built on the first finger being the mouse.  Applied on change only;
	 SdlInput_dispatch also drops a synthesized mouse event if the hint did not take in time. */
void syncTouchMouseHint( void )
{
	static Int theAppliedLayout = -1;
	const Int layout = TheGlobalData != NULL ? TheGlobalData->m_touchLayout : -1;
	if( layout == theAppliedLayout )
		return;
	// Only the PC touch layout changes the hint: it owns every finger, so SDL must not also
	// synthesize a mouse from them.  Every other layout keeps whatever the hint was (SDL's
	// default is on, which the twin-thumb controls expect), so leaving PC restores it.
	if( theAppliedLayout == TOUCH_LAYOUT_PC )
		SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "1" );
	if( layout == TOUCH_LAYOUT_PC )
		SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "0" );
	theAppliedLayout = layout;
}

/* SDL makes the first finger down the mouse and every other finger only a finger (SDL_touch.c, its
	 touch_mouse_events).  The mouse events already carry that one to the touch controls, so it is only
	 followed here to know which finger it is, by the same rule; the others go to the controls straight,
	 which is how a thumb on the stick and a thumb on the arc work at once, and how a second finger on
	 the map makes the pan and pinch gesture. */
void touchFinger( const SDL_TouchFingerEvent &finger, Uint32 type )
{
	if (finger.touchID == SDL_MOUSE_TOUCHID || finger.touchID == SDL_PEN_TOUCHID)
		return;

	// Reforged Mobile Classic @port 2026-12-13 The PC layout's classic touch model takes every real
	// finger, including the first one SDL would otherwise turn into the mouse: no mouse-finger
	// bookkeeping runs there because there is no synthesized mouse to follow.
	if (ClassicTouch_enabled())
	{
		SDL_Window *window = SdlInput_gameWindow();
		if (window == NULL)
			return;
		Int windowWidth = 0, windowHeight = 0;
		SDL_GetWindowSize( window, &windowWidth, &windowHeight );
		Int x = 0, y = 0;
		SdlInput_toGamePixels( finger.x * windowWidth, finger.y * windowHeight, x, y );

		ClassicTouchFingerEvent classic = CLASSIC_TOUCH_FINGER_MOTION;
		switch (type)
		{
			case SDL_EVENT_FINGER_DOWN:		classic = CLASSIC_TOUCH_FINGER_DOWN; break;
			case SDL_EVENT_FINGER_UP:			classic = CLASSIC_TOUCH_FINGER_UP; break;
			case SDL_EVENT_FINGER_CANCELED:	classic = CLASSIC_TOUCH_FINGER_CANCELED; break;
			default: break;		// SDL_EVENT_FINGER_MOTION
		}
		// The lifecycle's first two stages: the SDL window coordinate and the game pixel it
		// became. Only down and up -- motion would flood the log.
		if( classic != CLASSIC_TOUCH_FINGER_MOTION )
		{
			touchTrace( "map", (Int)( finger.x * windowWidth ), (Int)( finger.y * windowHeight ), (Int)classic );
			touchTrace( "px", x, y, (Int)classic );
		}
		ClassicTouch_handleFinger( (Int64)finger.fingerID, classic, x, y,
			(UnsignedInt)( finger.timestamp / 1000000ULL ) );
		return;
	}

	const Bool down = type == SDL_EVENT_FINGER_DOWN;
	const Bool up = type == SDL_EVENT_FINGER_UP || type == SDL_EVENT_FINGER_CANCELED;
	if (theMouseFingerDown && finger.fingerID == theMouseFinger)
	{
		if (up)
			theMouseFingerDown = FALSE;
		return;
	}
	if (down && !theMouseFingerDown)
	{
		theMouseFingerDown = TRUE;
		theMouseFinger = finger.fingerID;
		return;
	}

	SDL_Window *window = SdlInput_gameWindow();
	if (window == NULL)
		return;
	Int windowWidth = 0, windowHeight = 0;
	SDL_GetWindowSize( window, &windowWidth, &windowHeight );
	Int x, y;
	SdlInput_toGamePixels( finger.x * windowWidth, finger.y * windowHeight, x, y );
	const Int64 id = (Int64)finger.fingerID;
	if (down)
		TouchControls_pointerDown( id, x, y );
	else if (up)
		TouchControls_pointerUp( id, x, y );
	else
		TouchControls_pointerMove( id, x, y );
}

}  // namespace

void SdlInput_install( void )
{
	static Bool installed = FALSE;
	if (installed)
		return;
	installed = TRUE;
	SDL_SetHint( SDL_HINT_MAC_CTRL_CLICK_EMULATE_RIGHT_CLICK, "0" );	// force fire is Control + LEFT click
	SDL_SetHint( SDL_HINT_IME_IMPLEMENTED_UI, "composition" );				// W3DTextEntry draws it; the platform draws candidates
	syncTouchMouseHint();		// Reforged Mobile Classic @port 2026-12-13 off in the PC touch layout
	PosixIMEManager::DeviceHooks hooks = { startTextInput, stopTextInput };
	PosixIMEManager::setDeviceHooks( hooks );
}

SDL_Window *SdlInput_gameWindow( void )
{
	int count = 0;
	SDL_Window **windows = SDL_GetWindows( &count );
	SDL_Window *window = (windows != NULL && count > 0) ? windows[0] : NULL;
	SDL_free( windows );
	return window;
}

void SdlInput_toGamePixels( Real windowX, Real windowY, Int &gameX, Int &gameY )
{
	Int windowWidth = 0, windowHeight = 0;
	SDL_Window *window = SdlInput_gameWindow();
	if (window != NULL)
		SDL_GetWindowSize( window, &windowWidth, &windowHeight );
	Int gameWidth = TheDisplay != NULL ? (Int)TheDisplay->getWidth() : 0;
	Int gameHeight = TheDisplay != NULL ? (Int)TheDisplay->getHeight() : 0;
	if (gameWidth <= 0 || gameHeight <= 0)
	{
		gameWidth = windowWidth;		// no display yet: the window is the screen
		gameHeight = windowHeight;
	}
	SdlInput_scaleToGame( windowX, windowY, windowWidth, windowHeight, gameWidth, gameHeight, gameX, gameY );
}

void SdlInput_scaleToGame( Real windowX, Real windowY, Int windowWidth, Int windowHeight,
	Int gameWidth, Int gameHeight, Int &gameX, Int &gameY )
{
	Real x = windowX, y = windowY;
	if (windowWidth > 0 && gameWidth > 0)
		x = windowX * gameWidth / windowWidth;
	if (windowHeight > 0 && gameHeight > 0)
		y = windowY * gameHeight / windowHeight;
	gameX = (Int)floorf( x );
	gameY = (Int)floorf( y );
	// the screen's edge, as far as a captured drag outside the window can go
	if (gameWidth > 0)
		gameX = gameX < 0 ? 0 : (gameX >= gameWidth ? gameWidth - 1 : gameX);
	if (gameHeight > 0)
		gameY = gameY < 0 ? 0 : (gameY >= gameHeight ? gameHeight - 1 : gameY);
}

void SdlInput_resetWheel( void )
{
	theWheelCarry = 0.0f;
}

Bool SdlInput_dispatch( const SDL_Event &event )
{
	SdlInput_install();
	syncTouchMouseHint();		// the layout can change from the options menu
	switch (event.type)
	{
		case SDL_EVENT_WINDOW_RESIZED:
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
		case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		{
			// An attached field survives native fullscreen and Retina/display changes.
			// Recompute its rectangle in the current window's points while keeping the
			// active input session and composition. Ignore events from other windows.
			SDL_Window *window = SdlInput_gameWindow();
			if (window != NULL && event.window.windowID == SDL_GetWindowID( window )
					&& SDL_TextInputActive( window ) && theIME() != NULL)
				theIME()->refreshTextInputArea();
			return TRUE;
		}

		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
		{
			if (event.key.repeat)
				return TRUE;		// the engine repeats keys itself; DirectInput never did
			const Bool down = event.type == SDL_EVENT_KEY_DOWN;
			if (down && (event.key.scancode == SDL_SCANCODE_RETURN || event.key.scancode == SDL_SCANCODE_KP_ENTER)
					&& theIME() != NULL)
				theIME()->enterPressed();
			UnsignedByte dik = SdlKeyTable_dikFor( event.key.scancode );
#ifdef __ANDROID__
			// Back, trapped (SdlGameEngine.cpp), is Escape: every screen's way out.  Not in SdlKeyTable, where
			// a desktop keyboard's browser Back key would have become Escape as well.
			if (event.key.scancode == SDL_SCANCODE_AC_BACK)
				dik = DIK_ESCAPE;
#endif
			if (dik != 0 && SdlKeyboard::active() != NULL)
				SdlKeyboard::active()->addKey( dik, down );
			return TRUE;
		}

		case SDL_EVENT_TEXT_INPUT:
			if (theIME() != NULL)
				theIME()->commitText( event.text.text );
			return TRUE;

		case SDL_EVENT_TEXT_EDITING:
			if (theIME() != NULL)
				theIME()->setComposition( event.edit.text, event.edit.start );
			return TRUE;

		case SDL_EVENT_MOUSE_MOTION:
		{
			// Reforged Mobile Classic @port 2026-12-13 In the PC touch layout the finger's
			// synthesized mouse copy is dropped: ClassicTouch already handled the finger.
			if (ClassicTouch_enabled() && event.motion.which == SDL_TOUCH_MOUSEID)
				return TRUE;
			if (SdlMouse::active() == NULL)
				return TRUE;
			Int x, y;
			SdlInput_toGamePixels( event.motion.x, event.motion.y, x, y );
			SdlMouse::active()->addEvent( SdlMouse::EVENT_MOVE, x, y, SdlMouse::BUTTON_LEFT, 0, 0, milliseconds( event.motion.timestamp ) );
			return TRUE;
		}

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		{
			// Reforged Mobile Classic @port 2026-12-13 As above, for the synthesized button.
			if (ClassicTouch_enabled() && event.button.which == SDL_TOUCH_MOUSEID)
				return TRUE;
			SdlMouse::Button button;
			switch (event.button.button)
			{
				case SDL_BUTTON_LEFT:		button = SdlMouse::BUTTON_LEFT; break;
				case SDL_BUTTON_MIDDLE:	button = SdlMouse::BUTTON_MIDDLE; break;
				case SDL_BUTTON_RIGHT:	button = SdlMouse::BUTTON_RIGHT; break;		// a trackpad's secondary click too
				case SDL_BUTTON_X1:			button = SdlMouse::BUTTON_X1; break;		// back: a camera tilt step, as WM_XBUTTONDOWN
				case SDL_BUTTON_X2:			button = SdlMouse::BUTTON_X2; break;
				default:								return TRUE;
			}
			if (SdlMouse::active() == NULL)
				return TRUE;
			Int x, y;
			SdlInput_toGamePixels( event.button.x, event.button.y, x, y );
			SdlMouse::active()->addEvent( event.button.down ? SdlMouse::EVENT_BUTTON_DOWN : SdlMouse::EVENT_BUTTON_UP,
				x, y, button, event.button.clicks, 0, milliseconds( event.button.timestamp ) );
			return TRUE;
		}

		case SDL_EVENT_MOUSE_WHEEL:
		{
			// Reforged Mobile Classic @port 2026-12-13 As above, for the synthesized wheel.
			if (ClassicTouch_enabled() && event.wheel.which == SDL_TOUCH_MOUSEID)
				return TRUE;
			// 120 a notch, WHEEL_DELTA; SDL has already applied the user's natural-scrolling setting
			theWheelCarry += event.wheel.y * 120.0f;
			const Int delta = (Int)theWheelCarry;		// toward zero: the fraction waits for the next event
			theWheelCarry -= (Real)delta;
			// Reforged Mobile Classic @port 14/12/2026 Where a wheel event comes from, and who it is for.
			touchTrace( "wheel_in", (Int)event.wheel.which, (Int)event.wheel.y, delta );
			if (delta == 0 || SdlMouse::active() == NULL)
				return TRUE;
			Int x, y;
			SdlInput_toGamePixels( event.wheel.mouse_x, event.wheel.mouse_y, x, y );
			SdlMouse::active()->addEvent( SdlMouse::EVENT_WHEEL, x, y, SdlMouse::BUTTON_LEFT, 0, delta, milliseconds( event.wheel.timestamp ) );
			return TRUE;
		}

		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_MOTION:
		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			touchFinger( event.tfinger, event.type );
			return TRUE;

		case SDL_EVENT_WINDOW_MOUSE_ENTER:
		case SDL_EVENT_WINDOW_MOUSE_LEAVE:
			return TRUE;		// SdlMouse::update asks SDL's mouse focus each frame, as Win32Mouse asks Windows

		default:
			return FALSE;
	}
}
