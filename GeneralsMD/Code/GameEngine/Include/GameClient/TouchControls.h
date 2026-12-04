/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.h: the twin-thumb touch layer (docs/plans/ANDROID-UI.md in the wrapper).  A stick on
// the left pans the camera, a crosshair in the middle of the screen is where every order lands, and
// a thumb arc on the right selects under the crosshair and gives the orders.  Two fingers on the map
// pan and pinch the camera.  The desktop command bar is hidden under it: a minimap with the money,
// power and points stands top left, the selection and settings top right, and a builder's or a
// factory's buttons in a grid down the right edge, pressed through the hidden bar's own buttons.
// On by default on Android, -touch on any other build.  It lives in the client only and sends
// nothing a mouse cannot: selections, MSG_DO_ATTACKMOVETO, MSG_DO_MOVETO, MSG_SET_RALLY_POINT,
// MSG_DO_REPAIR, the stop, options and promotion keys' messages, the bar's button clicks, and a
// click at the crosshair to put down a building being placed.  A single touch that misses every
// control is the mouse it always was, except while a building is placed: then the map ignores it.

#pragma once

#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H

#include "Common/MessageStream.h"

/// Takes the mouse's left button where it lands on a control, and gives the queued orders out on the frame tick
class TouchControlsTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage( const GameMessage *msg );
	virtual ~TouchControlsTranslator() { }
};

enum { TOUCH_POINTER_MOUSE = -1 };	///< the pointer id the mouse (and the finger SDL made the mouse) goes by

/// A finger or the mouse, in the game's pixels.  Down answers whether a control took it; a pointer a
/// control took stays with that control until it goes up
Bool TouchControls_pointerDown( Int64 id, Int x, Int y );
void TouchControls_pointerMove( Int64 id, Int x, Int y );
void TouchControls_pointerUp( Int64 id, Int x, Int y );

/// Whether the controls are switched on for this run (Android, or -touch); drawn only in a match
Bool TouchControls_enabled( void );

/// Where orders land, and where a building being placed stands: the middle of the screen
ICoord2D TouchControls_crosshair( void );

/// Where the message lines start: under the minimap's plate, clear of the camera hole
ICoord2D TouchControls_messageCorner( void );

/// The stick's push, -1..1 on each axis (y down the screen), zero when nobody holds it
Coord2D TouchControls_stick( void );

/// Draws the controls over the interface, its windows included; recorded with the HUD overlay (W3DInGameUI)
void TouchControls_draw( void );

#endif
