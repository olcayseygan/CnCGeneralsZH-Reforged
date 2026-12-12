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
// the others at the bottom left.  A sheet (Sheet, sheet(), drawSheet()): a box or popup that fills the
// whole safe area, as every one opened in touch mode does.  Every rect here is in screen pixels.  Nothing here reads the flag:
// the callers branch on TouchUI_enabled() and leave their desktop path as it was.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __TOUCHBOX_H_
#define __TOUCHBOX_H_

#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameText.h"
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

	/// the box's shell: UIStyle's glass and the touch frame, wholly inside the box (the veil over a
	/// menu), the title, the lit rule under the head and the faint rule over the foot; title may be NULL
	inline void shell( const IRegion2D &box, DisplayString *words, Bool overMatch, Bool withFoot = TRUE )
	{
		if( !overMatch )
			UIStyle::veil( 150 );
		UIStyle::glass( box, 200 );
		UIStyle::frameTouch( box, 120 );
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
		UIStyle::frameTouch( panel, 120 );
		const IRegion2D back = backRect();
		const Int middle = ( back.lo.y + back.hi.y ) / 2;
		Int x = back.hi.x + dp( 16.0f );
		x += MenuBox::words( words, TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), x, middle, UIStyle::INK );
		MenuBox::words( subtitle, body(), x + dp( 12.0f ), middle, UIStyle::MUTED );
		const Int edge = max( 1, dp( 1.0f ) );
		UIStyle::litLine( s.lo.x, barBottom() - edge, s.hi.x - s.lo.x, edge, UIStyle::FRAME );
		MenuBox::rule( s.lo.x, s.hi.x, keysTop() - TouchUI_gap(), 110 );
	}

	//---------------------------------------------------------------------------------------------
	// a sheet: every box, popup and choice list touch mode opens takes the whole safe area
	//---------------------------------------------------------------------------------------------

	/** The full-screen sheet (the owner's 2026-12-04 decision: in touch mode an opened panel fills the
		* safe area, nothing of the screen beneath at its sides).  Glass and frame A over the safe area, a
		* 64 dp bar with BACK at its left and the title after it, the body, and a 64 dp key row whose right
		* end is the main key's.  A screen opts in by laying its windows out on sheet() and drawing
		* drawSheet() from its panel's draw; it wires BACK itself (a press in back), since a sheet has no
		* window of its own.  The body scrolls as its content does: a list window in it scrolls by drag,
		* drawn rows step their first row with scrolled(). */
	struct Sheet
	{
		IRegion2D whole;		///< the safe area: the glass and the touch frame (UIStyle::frameTouch)
		IRegion2D back;			///< BACK at the bar's left, 144 by 48 dp, on the body's left edge
		IRegion2D title;		///< the title's room after BACK, as tall as BACK
		IRegion2D body;			///< the content: pad in from the sides, under the bar, over the key row
		IRegion2D keys;			///< the 64 dp key row across the body's width; no height without keys
		Int barBottom;			///< the lit rule under the bar
		Int keyWidth;				///< a key in the row, 200 dp
		Int gap;
	};

	/// the sheet on a screen width by height with those safe-area insets; pure, for tests
	inline Sheet sheetOn( Int width, Int height, Int left, Int top, Int right, Int bottom, Bool withKeys )
	{
		Sheet s;
		s.gap = TouchUI_dpOn( TOUCH_GAP_DP, width, height );
		s.keyWidth = TouchUI_dpOn( TOUCH_PRIMARY_KEY_WIDTH_DP, width, height );
		const Int inset = TouchUI_dpOn( PAD_DP, width, height );
		s.whole = MenuBox::region( left, top, width - right, height - bottom );
		// BACK, the title, the body, the key row and the rules all stand pad in from the safe area's sides
		s.back = MenuBox::region( s.whole.lo.x + inset, s.whole.lo.y + s.gap,
			s.whole.lo.x + inset + TouchUI_dpOn( BACK_WIDTH_DP, width, height ), s.whole.lo.y + s.gap + TouchUI_dpOn( TOUCH_TARGET_DP, width, height ) );
		s.barBottom = s.whole.lo.y + TouchUI_dpOn( BAR_DP, width, height );
		s.title = MenuBox::region( s.back.hi.x + TouchUI_dpOn( 16.0f, width, height ), s.back.lo.y, s.whole.hi.x - inset, s.back.hi.y );
		const Int keyBottom = withKeys ? s.whole.hi.y - TouchUI_dpOn( KEY_FOOT_DP, width, height ) : s.whole.hi.y;
		const Int keyTop = withKeys ? keyBottom - TouchUI_dpOn( TOUCH_PRIMARY_KEY_DP, width, height ) : s.whole.hi.y;
		// the key row, its rule, the body and its rows share one left and one right edge
		s.keys = MenuBox::region( s.whole.lo.x + inset, keyTop, s.whole.hi.x - inset, keyBottom );
		const Int bodyTop = s.barBottom + s.gap;
		const Int bodyBottom = withKeys ? keyTop - 2 * s.gap : s.whole.hi.y - s.gap;
		s.body = MenuBox::region( s.whole.lo.x + inset, bodyTop, s.whole.hi.x - inset, max( bodyTop, bodyBottom ) );
		return s;
	}

	/// the sheet on this display, in its safe area
	inline Sheet sheet( Bool withKeys )
	{
		return sheetOn( TheDisplay->getWidth(), TheDisplay->getHeight(), TouchUI_insetLeft(), TouchUI_insetTop(),
			TouchUI_insetRight(), TouchUI_insetBottom(), withKeys );
	}

	/// key index in the sheet's key row, 0 the rightmost (the main key), the next to its left
	inline IRegion2D sheetKey( const Sheet &s, Int index )
	{
		const Int right = s.keys.hi.x - index * ( s.keyWidth + s.gap );
		return MenuBox::region( right - s.keyWidth, s.keys.lo.y, right, s.keys.hi.y );
	}

	inline Bool holds( const IRegion2D &r, Int x, Int y )
	{
		return x >= r.lo.x && x < r.hi.x && y >= r.lo.y && y < r.hi.y;
	}

	/// the first of count rows when shown of them fit, moved by step, never past either end
	inline Int scrolled( Int first, Int step, Int count, Int shown )
	{
		return max( 0, min( first + step, count - shown ) );
	}

	/// BACK's word, in capitals as every key reads
	inline DisplayString *backWords( void )
	{
		static DisplayString *words = NULL;
		if( words == NULL )
			words = TheDisplayStringManager->newDisplayString();
		const UnicodeString text = UIStyle::capitals( TheGameText->fetch( "GUI:Back" ) );
		if( words->getText().compare( text ) != 0 )
			words->setText( text );
		return words;
	}

	/// drawSheet's work: the frame stays wholly inside the safe area (UIStyle::frameTouch) and darkens
	/// the inset strips round it; without BACK the title takes BACK's place at the body's left
	inline void drawSheetFrame( const Sheet &s, DisplayString *words, Bool overMatch, UIStyle::KeyState back, Bool withBack )
	{
		if( !overMatch )
			UIStyle::veil( 150 );
		UIStyle::glass( s.whole, 216 );
		UIStyle::frameTouch( s.whole, 240 );
		if( withBack )
			UIStyle::menuKey( s.back, backWords(), back, FALSE );
		MenuBox::words( words, TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), withBack ? s.title.lo.x : s.body.lo.x,
			( s.title.lo.y + s.title.hi.y ) / 2, UIStyle::INK );
		const Int edge = max( 1, dp( 1.0f ) );
		UIStyle::litLine( s.body.lo.x, s.barBottom - edge, s.body.hi.x - s.body.lo.x, edge, UIStyle::FRAME );
		if( s.keys.hi.y > s.keys.lo.y )
			MenuBox::rule( s.keys.lo.x, s.keys.hi.x, s.keys.lo.y - s.gap, 110 );
	}

	/** The sheet's frame: over a menu the screen steps back first; the glass and the touch frame over the
		* safe area, BACK in back's state, the title (fitted by the caller to s.title, may be NULL), the lit
		* rule under the bar and, with keys, the faint rule over the key row, both across the body. */
	inline void drawSheet( const Sheet &s, DisplayString *words, UIStyle::KeyState back, Bool overMatch )
	{
		drawSheetFrame( s, words, overMatch, back, TRUE );
	}

	/// drawSheet with BACK left out: a sheet whose keys are its only exits (a message box), Escape and
	/// the phone's Back still cancel it
	inline void drawSheetNoBack( const Sheet &s, DisplayString *words, Bool overMatch )
	{
		drawSheetFrame( s, words, overMatch, UIStyle::KEY_NORMAL, FALSE );
	}
}

class Player;

/* A player's touch pages in their side's steel, the promotion page's pieces (GeneralsExpPoints.cpp): use names the
	 side the pieces after it wear, FALSE for a watcher or a side without that art, whose pages keep the menus' look. */
namespace TouchSteel
{
	Bool use( const Player *player );
	/// the side's plate over the whole screen, stepped back under what stands on it
	void backdrop( void );
	/// the hanging plate a page's top bar is (TouchFanTitle)
	void bar( const IRegion2D &r );
	/// the side's dark tag (TouchTag): a row, a panel, a field
	void tag( const IRegion2D &r );
	/// the side's key bezel round r (TouchButton), pressed or dimmed
	void bezel( const IRegion2D &r, Bool pressed, Bool dim );
}

#endif // __TOUCHBOX_H_
