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
// FILE: BoardPaint.h /////////////////////////////////////////////////////////////////////////////
//
// Drawing for the story screens (docs: STORY-SCREENS.md): every place in units of the 1920 by 1080 board, every shape
// free to lean, to be cut along a slanted line and to be shifted as a whole, the way a door carries its half of a
// picture away.  And the few curves their motion is made of.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _BOARD_PAINT_H_
#define _BOARD_PAINT_H_

#include <math.h>
#include <vector>

#include "Common/UnicodeString.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/UIStyle.h"

namespace BoardMotion
{
	inline Real between( Real from, Real to, Real share ) { return from + ( to - from ) * share; }
	Color faded( Color color, Real share );
	Color mixed( Color from, Color to, Real share );
	/// past its place by a tenth or so and back to it
	inline Real springing( Real share, Real past = 1.4f )
	{
		const Real left = share - 1.0f;
		return 1.0f + ( past + 1.0f ) * left * left * left + past * left * left;
	}
	/// fast in, long to settle
	inline Real landing( Real share ) { return 1.0f - powf( 1.0f - share, 5.0f ); }
	inline Real smooth( Real share ) { return share * share * ( 3.0f - 2.0f * share ); }
	/// a light that goes out from at on, 0 before
	inline Real fading( Real seconds, Real at, Real speed ) { return seconds < at ? 0.0f : expf( -speed * ( seconds - at ) ); }
	inline Real shaking( Real seconds, Real at, Real reach, Real turns, Real calms = 8.0f )
	{
		return seconds < at ? 0.0f : reach * sinf( turns * ( seconds - at ) ) * fading( seconds, at, calms );
	}
}

/// the corners of a convex shape in turn, clockwise on the screen
typedef std::vector< Display::ImageCorner > BoardShape;

struct BoardBox
{
	Real left, top, right, bottom;
	Real width( void ) const { return right - left; }
	Real height( void ) const { return bottom - top; }
	Real middleX( void ) const { return ( left + right ) / 2; }
	Real middleY( void ) const { return ( top + bottom ) / 2; }
};
inline BoardBox boardBox( Real left, Real top, Real right, Real bottom ) { BoardBox box = { left, top, right, bottom }; return box; }
/// around a middle
inline BoardBox boardAround( Real x, Real y, Real wide, Real tall ) { return boardBox( x - wide / 2, y - tall / 2, x + wide / 2, y + tall / 2 ); }

BoardShape BoardShape_box( const BoardBox &box, Color color );
/// a box leaning along the board's slant, u its left edge where it would stand at y 540 (MatchBoard_lean)
BoardShape BoardShape_card( Real u, Real y, Real wide, Real tall, Color top, Color foot );
/// what of shape is inside within, both convex; the picture and the colours follow the cut
BoardShape BoardShape_cut( const BoardShape &shape, const BoardShape &within );
/// what of shape is where across * x + down * y + offset is not negative
BoardShape BoardShape_cutAlong( const BoardShape &shape, Real across, Real down, Real offset );

class BoardPaint
{
public:
	BoardPaint( void );

	/// the screen on the board: wider than 0 to 1920 on a wide screen, taller than 0 to 1080 on a narrow one
	const BoardBox &screen( void ) const { return m_screen; }
	Real scale( void ) const { return m_fit.scale; }
	Int pixelsX( Real x ) const { return m_fit.x + REAL_TO_INT( ( x + m_shiftX ) * m_fit.scale + 0.5f ); }
	Int pixelsY( Real y ) const { return m_fit.y + REAL_TO_INT( ( y + m_shiftY ) * m_fit.scale + 0.5f ); }
	Real boardX( Real pixels ) const { return ( pixels - m_fit.x ) / m_fit.scale; }
	Real boardY( Real pixels ) const { return ( pixels - m_fit.y ) / m_fit.scale; }

	/// from here on only what is between the two leaning lines is drawn, moved by that much; words are not cut, they
	/// belong to the slab they are anchored in
	void slab( Real fromU, Real toU, Real shiftX, Real shiftY );
	/// the whole board again
	void whole( Real shiftX = 0.0f, Real shiftY = 0.0f );

	void shape( const Image *image, const BoardShape &corners, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA ) const;
	/// a picture in at, the part of it in part (0 to 1 both ways), and only what of it stands inside within
	void picture( const Image *image, const BoardBox &at, Color color = WHITE, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA,
		const BoardShape *within = NULL, const BoardBox *part = NULL ) const;
	/// light: a picture added to what is there, share of its strength
	void light( const Image *image, const BoardBox &at, Color color, Real share, const BoardShape *within = NULL ) const;
	void fill( const BoardBox &at, Color color ) const;
	void fadeDown( const BoardBox &at, Color top, Color foot ) const;
	void fadeAcross( const BoardBox &at, Color left, Color right ) const;
	void line( Real x0, Real y0, Real x1, Real y1, Real thick, Color color, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA ) const;
	void frame( const BoardShape &corners, Real thick, Color color ) const;
	/// words on a baseline; room shortens them.  How wide they stand
	Real words( Real x, Real baseline, const UnicodeString &text, Int size, Color color, HomeAlign align = HOME_LEFT, Bool bold = TRUE,
		Real room = 0.0f, Bool isName = FALSE ) const;
	Real wordsWidth( const UnicodeString &text, Int size, Bool bold = TRUE ) const;
	/// the largest size from most down to least they fit the room at
	Int fitting( const UnicodeString &text, Int most, Int least, Real room, Bool bold = TRUE ) const;

	static const Color WHITE;

private:
	UIStyle::BoardFit m_fit;
	BoardBox m_screen;
	Real m_shiftX, m_shiftY;
	Bool m_isCut;
	Real m_fromU, m_toU;
};

#endif // _BOARD_PAINT_H_
