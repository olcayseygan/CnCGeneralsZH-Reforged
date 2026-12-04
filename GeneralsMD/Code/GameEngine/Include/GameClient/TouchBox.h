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

// FILE: TouchBox.h ///////////////////////////////////////////////////////////////////////////////
// The box family and the single player's screens in touch mode (docs/plans/ANDROID-TOUCH-MENUS.md,
// "Screen patterns"): the same glass, frame A and lit lines as the desktop box, laid out in dp inside
// the safe area instead of on the 1920x1080 board.  A box: a 64 dp head with its title at 24 dp, the
// content, a 96 dp foot whose keys are 64 dp tall and up to 200 dp wide, Enter's key rightmost.  A
// screen: a top bar with BACK at its left and the title after it, the main key at the bottom right,
// the others at the bottom left.  Every rect here is in screen pixels.  Nothing here reads the flag:
// the callers branch on TouchUI_enabled() and leave their desktop path as it was.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __TOUCHBOX_H_
#define __TOUCHBOX_H_

#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/GameWindow.h"
#include "GameClient/MenuBoxParts.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"

namespace TouchBox
{
	const Real PAD_DP = 24.0f;					///< the content's inset in a box
	const Real HEAD_DP = 64.0f;					///< the title band, down to its lit rule
	const Real LINE_DP = 28.0f;					///< a body line at 16 dp
	const Real KEY_FOOT_DP = 16.0f;			///< under a box's keys, and under a screen's key row
	const Real FOOT_DP = 96.0f;					///< the key band: 16, the 64 dp key, 16
	const Real BACK_WIDTH_DP = 144.0f;	///< BACK in a screen's top bar, the target's height
	const Real BAR_DP = 64.0f;					///< a screen's top bar: 8, BACK's 48, 8

	inline Int dp( Real v ) { return TouchUI_dp( v ); }
	inline Int pad( void ) { return dp( PAD_DP ); }
	inline Int head( void ) { return dp( HEAD_DP ); }
	inline Int line( void ) { return dp( LINE_DP ); }
	inline Int foot( void ) { return dp( FOOT_DP ); }

	/// the screen inside the safe area
	inline IRegion2D safe( void )
	{
		return MenuBox::region( TouchUI_insetLeft(), TouchUI_insetTop(),
			TheDisplay->getWidth() - TouchUI_insetRight(), TheDisplay->getHeight() - TouchUI_insetBottom() );
	}

	/// window to a rect on the screen, its parent's screen position taken off
	inline void place( GameWindow *window, const IRegion2D &r )
	{
		if( window == NULL )
			return;
		Int px = 0, py = 0;
		if( window->winGetParent() )
			window->winGetParent()->winGetScreenPosition( &px, &py );
		window->winSetPosition( r.lo.x - px, r.lo.y - py );
		window->winSetSize( r.hi.x - r.lo.x, r.hi.y - r.lo.y );
	}

	/// a box widthDp wide (never wider than the safe area) and heightPx tall, centred in the safe area
	inline IRegion2D rect( Real widthDp, Int heightPx )
	{
		const IRegion2D s = safe();
		const Int w = min( dp( widthDp ), s.hi.x - s.lo.x );
		const Int h = min( heightPx, s.hi.y - s.lo.y );
		const Int x0 = s.lo.x + ( s.hi.x - s.lo.x - w ) / 2;
		const Int y0 = s.lo.y + ( s.hi.y - s.lo.y - h ) / 2;
		return MenuBox::region( x0, y0, x0 + w, y0 + h );
	}

	/// the height a box takes for that much content between its head and its foot
	inline Int heightFor( Int contentPx ) { return head() + contentPx + foot(); }

	/// key index of count in a box's foot, 0 the rightmost (Enter's); 200 dp wide while they fit
	inline IRegion2D keyRect( const IRegion2D &box, Int index, Int count )
	{
		const Int gap = TouchUI_gap();
		const Int room = box.hi.x - box.lo.x - 2 * pad() - ( max( 1, count ) - 1 ) * gap;
		const Int w = min( TouchUI_primaryKeyWidth(), room / max( 1, count ) );
		const Int right = box.hi.x - pad() - index * ( w + gap );
		const Int bottom = box.hi.y - dp( KEY_FOOT_DP );
		return MenuBox::region( right - w, bottom - TouchUI_primaryKeyHeight(), right, bottom );
	}

	/// the title in the head at 24 dp bold capitals
	inline void title( const IRegion2D &box, DisplayString *words )
	{
		if( words )
			MenuBox::words( words, TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), box.lo.x + pad(), box.lo.y + head() / 2,
				UIStyle::INK );
	}

	/// the box's shell: UIStyle's glass and frame A (the veil over a menu), the title, the lit rule
	/// under the head and the faint rule over the foot; title may be NULL
	inline void shell( const IRegion2D &box, DisplayString *words, Bool overMatch, Bool withFoot = TRUE )
	{
		UIStyle::boxShell( box, NULL, overMatch );
		title( box, words );
		const Int edge = max( 1, dp( 1.0f ) );
		UIStyle::litLine( box.lo.x + edge, box.lo.y + head() - 2 * edge, box.hi.x - box.lo.x - 2 * edge, edge, UIStyle::FRAME );
		if( withFoot )
			MenuBox::rule( box.lo.x + pad(), box.hi.x - pad(), box.hi.y - foot(), 110 );
	}

	/// body text and the small capitals' font
	inline GameFont *body( Bool bold = FALSE ) { return TouchUI_font( TOUCH_TEXT_BODY_DP, bold ); }
	inline GameFont *label( Bool bold = TRUE ) { return TouchUI_font( TOUCH_TEXT_SMALL_DP, bold ); }	// rpcndr.h owns "small"

	//---------------------------------------------------------------------------------------------
	// a screen
	//---------------------------------------------------------------------------------------------

	/// BACK at the top bar's left, inside the inset
	inline IRegion2D backRect( void )
	{
		const IRegion2D s = safe();
		const Int top = s.lo.y + TouchUI_gap();
		return MenuBox::region( s.lo.x, top, s.lo.x + dp( BACK_WIDTH_DP ), top + TouchUI_target() );
	}

	/// the top bar's foot: content starts under it
	inline Int barBottom( void ) { return safe().lo.y + dp( BAR_DP ); }

	/// the key row's top: content ends a gap over it
	inline Int keysTop( void ) { return safe().hi.y - dp( KEY_FOOT_DP ) - TouchUI_primaryKeyHeight(); }

	/** A key in the screen's bottom row, widthPx wide (never under 200 dp for the primary): right
		* counts index from the right edge leftward, else from the left edge rightward.  Only keys of one
		* width share a side, so index times width places them. */
	inline IRegion2D screenKeyRect( Bool right, Int index, Int widthPx )
	{
		const IRegion2D s = safe();
		const Int gap = TouchUI_gap();
		const Int bottom = s.hi.y - dp( KEY_FOOT_DP );
		const Int top = bottom - TouchUI_primaryKeyHeight();
		if( right )
		{
			const Int x1 = s.hi.x - index * ( widthPx + gap );
			return MenuBox::region( x1 - widthPx, top, x1, bottom );
		}
		const Int x0 = s.lo.x + index * ( widthPx + gap );
		return MenuBox::region( x0, top, x0 + widthPx, bottom );
	}

	/// the screen's frame: glass and frame A over the safe area, the title and its subtitle after
	/// BACK, the lit rule under the bar and the faint rule over the key row
	inline void screen( DisplayString *words, DisplayString *subtitle )
	{
		const IRegion2D s = safe();
		const IRegion2D panel = MenuBox::region( s.lo.x, s.lo.y, s.hi.x, s.hi.y );
		UIStyle::glass( panel, 168 );
		UIStyle::frameA( panel );
		const IRegion2D back = backRect();
		const Int middle = ( back.lo.y + back.hi.y ) / 2;
		Int x = back.hi.x + dp( 16.0f );
		x += MenuBox::words( words, TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), x, middle, UIStyle::INK );
		MenuBox::words( subtitle, body(), x + dp( 12.0f ), middle, UIStyle::MUTED );
		const Int edge = max( 1, dp( 1.0f ) );
		UIStyle::litLine( s.lo.x, barBottom() - edge, s.hi.x - s.lo.x, edge, UIStyle::FRAME );
		MenuBox::rule( s.lo.x, s.hi.x, keysTop() - TouchUI_gap(), 110 );
	}
}

#endif // __TOUCHBOX_H_
