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

// FILE: TouchUI.h ////////////////////////////////////////////////////////////////////////////////
//
// The phone's menus: one flag, one unit and the sizes every touch screen is built to (the wrapper's
// docs/plans/ANDROID-TOUCH-MENUS.md).  The flag is TheGlobalData->m_touchControls, TRUE on Android
// and under -touch on a desktop, so a desktop run shows what the phone shows.  The unit is the dp the
// in-match touch controls already use, the screen's height over 460.8: 2.34 pixels on a 2400x1080
// phone, 3.125 on a 1440 high one, capped at the width over 819.2 so a 4:3 tablet is laid out as wide
// as a phone (2.5 pixels on 2048x1536) rather than 614 dp across.  With the flag off nothing here changes a pixel.
//
// The window system does the generic part itself when the flag is on: a <Name>Touch.wnd master is
// loaded in place of <Name>.wnd when it exists, fonts have a 13 dp floor, lists scroll by dragging
// with a fling, a long press is a right click, a combo opens a sheet, sliders step from their ends,
// tooltips are off, a field the soft keyboard would cover lifts its screen, and small buttons are hit
// at the target size.  A screen package only lays its screen out.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _TOUCHUI_H_
#define _TOUCHUI_H_

#include "Lib/BaseType.h"

class AsciiString;
class GameFont;

/** The dp per screen height: a dp is the height over this, and never more than the width over
	* TOUCH_DP_PER_WIDTH, the width of a 16:9 screen that high.  So a screen squarer than 16:9 (a 4:3
	* tablet) is 819 dp wide like a phone and taller than 460.8 dp: the same corners, more map between. */
const Real TOUCH_DP_PER_HEIGHT = 460.8f;
const Real TOUCH_DP_PER_WIDTH = 819.2f;

/// The spec's sizes, in dp.
const Real TOUCH_TARGET_DP = 48.0f;							///< the smallest target, any control, both ways
const Real TOUCH_PRIMARY_KEY_DP = 64.0f;				///< the primary key's height (Start, Accept, Play)
const Real TOUCH_PRIMARY_KEY_WIDTH_DP = 200.0f;	///< and its least width
const Real TOUCH_GAP_DP = 8.0f;									///< between two targets
const Real TOUCH_LIST_ROW_DP = 56.0f;						///< a list row, a combo sheet's row
const Real TOUCH_TEXT_BODY_DP = 16.0f;					///< body text's em
const Real TOUCH_TEXT_SMALL_DP = 13.0f;					///< the smallest em anything is drawn at
const Real TOUCH_TEXT_TITLE_DP = 24.0f;					///< a screen's title
const Real TOUCH_SIDE_INSET_DP = 36.0f;					///< the least side inset (camera hole, Back swipe)
const Real TOUCH_TAP_SLOP_DP = 8.0f;						///< a finger that moved less still taps
const UnsignedInt TOUCH_LONG_PRESS_MS = 500;		///< a press held this long is a right click

/// the phone UI is on: TheGlobalData->m_touchControls (FALSE before GlobalData exists)
Bool TouchUI_enabled( void );

/// pixels in one dp on this display, and on a screen that many pixels wide and high; both take the
/// device's cap (TheDeviceInsets().pixelsPerDpCap), so a tablet's dp is the size it is on a phone
Real TouchUI_pixelsPerDp( void );
Real TouchUI_pixelsPerDpOn( Int screenWidth, Int screenHeight );
/// the same with the cap given, 0 for none: min( height / 460.8, width / 819.2, cap )
Real TouchUI_pixelsPerDpOn( Int screenWidth, Int screenHeight, Real cap );
/// the cap for a display of that density (pixels per Android dp) drawn `gameHeight` game pixels high
/// on `pixelHeight` of its own: the game pixels a dp takes on a phone 412 Android dp tall, the
/// tallest, so a phone keeps height / 460.8 and a tablet's clusters keep a phone's size; 0 if unknown
Real TouchUI_pixelsPerDpCapFor( Real density, Int gameHeight, Int pixelHeight );
/// a length in dp as whole pixels on this display, never 0 for a length that is not 0
Int TouchUI_dp( Real dp );
Int TouchUI_dpOn( Real dp, Int screenWidth, Int screenHeight );

/// the spec's sizes in pixels on this display
inline Int TouchUI_target( void )						{ return TouchUI_dp( TOUCH_TARGET_DP ); }
inline Int TouchUI_primaryKeyHeight( void )	{ return TouchUI_dp( TOUCH_PRIMARY_KEY_DP ); }
inline Int TouchUI_primaryKeyWidth( void )	{ return TouchUI_dp( TOUCH_PRIMARY_KEY_WIDTH_DP ); }
inline Int TouchUI_gap( void )							{ return TouchUI_dp( TOUCH_GAP_DP ); }
inline Int TouchUI_listRow( void )					{ return TouchUI_dp( TOUCH_LIST_ROW_DP ); }
inline Int TouchUI_textBody( void )					{ return TouchUI_dp( TOUCH_TEXT_BODY_DP ); }
inline Int TouchUI_textSmall( void )				{ return TouchUI_dp( TOUCH_TEXT_SMALL_DP ); }
inline Int TouchUI_textTitle( void )				{ return TouchUI_dp( TOUCH_TEXT_TITLE_DP ); }
inline Int TouchUI_tapSlop( void )					{ return TouchUI_dp( TOUCH_TAP_SLOP_DP ); }

/// The safe area in pixels: the OS's margins (TheDeviceInsets) on each edge, and on the left and
/// right never less than TOUCH_SIDE_INSET_DP.  Top and bottom are the OS's alone.
Int TouchUI_insetLeft( void );
Int TouchUI_insetRight( void );
Int TouchUI_insetTop( void );
Int TouchUI_insetBottom( void );
/// the first screen row the soft keyboard covers, -1 while it is hidden
Int TouchUI_keyboardTop( void );

/// the point size whose em is that many pixels (the font library's 96 dpi: an em of points * 4 / 3)
Int TouchUI_pointsForPixels( Int emPixels );
/// the point size of an em of that many dp on this display
Int TouchUI_pointsForDp( Real dp );
/// points raised to the 13 dp floor when the flag is on, unchanged when it is off
Int TouchUI_floorPoints( Int points );
/// Arial at an em of that many dp: the one call for text on a touch screen drawn in code
GameFont *TouchUI_font( Real dp, Bool bold = FALSE );

/** The layout lookup.  "Menus/X.wnd" (any folder, any case of ".wnd") gives "Menus/XTouch.wnd"; a
	* name that already ends in "Touch.wnd" or is not a .wnd comes back as it is.  Only the name: the
	* window manager loads it when the flag is on and the file exists, and X.wnd otherwise. */
AsciiString TouchUI_layoutName( const char *filename );

#endif // _TOUCHUI_H_
