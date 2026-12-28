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
// FILE: BoardPaint.cpp ///////////////////////////////////////////////////////////////////////////
// Drawing for the story screens (BoardPaint.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/BoardPaint.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "GameClient/MatchBoardLayout.h"

const Color BoardPaint::WHITE = GameMakeColor( 255, 255, 255, 255 );

static const Real BOARD_WIDE = 1920.0f, BOARD_TALL = 1080.0f;
static const Real BASELINE = 0.3465f;				///< how far under a line's middle Arial's baseline is, of its size

Color BoardMotion::faded( Color color, Real share )
{
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( color, &red, &green, &blue, &alpha );
	return GameMakeColor( red, green, blue, REAL_TO_INT( alpha * min( max( share, 0.0f ), 1.0f ) ) );
}

Color BoardMotion::mixed( Color from, Color to, Real share )
{
	UnsignedByte red[ 2 ], green[ 2 ], blue[ 2 ], alpha[ 2 ];
	GameGetColorComponents( from, &red[ 0 ], &green[ 0 ], &blue[ 0 ], &alpha[ 0 ] );
	GameGetColorComponents( to, &red[ 1 ], &green[ 1 ], &blue[ 1 ], &alpha[ 1 ] );
	return GameMakeColor( REAL_TO_INT( between( red[ 0 ], red[ 1 ], share ) ), REAL_TO_INT( between( green[ 0 ], green[ 1 ], share ) ),
		REAL_TO_INT( between( blue[ 0 ], blue[ 1 ], share ) ), REAL_TO_INT( between( alpha[ 0 ], alpha[ 1 ], share ) ) );
}

//-------------------------------------------------------------------------------------------------
// Shapes.
//-------------------------------------------------------------------------------------------------
static Display::ImageCorner corner( Real x, Real y, Real u, Real v, Color color )
{
	Display::ImageCorner made = { x, y, u, v, color };
	return made;
}

BoardShape BoardShape_box( const BoardBox &box, Color color )
{
	BoardShape shape;
	shape.push_back( corner( box.left, box.top, 0.0f, 0.0f, color ) );
	shape.push_back( corner( box.right, box.top, 1.0f, 0.0f, color ) );
	shape.push_back( corner( box.right, box.bottom, 1.0f, 1.0f, color ) );
	shape.push_back( corner( box.left, box.bottom, 0.0f, 1.0f, color ) );
	return shape;
}

BoardShape BoardShape_card( Real u, Real y, Real wide, Real tall, Color top, Color foot )
{
	const Real topX = MatchBoard_lean( u, y ), footX = MatchBoard_lean( u, y + tall );
	BoardShape shape;
	shape.push_back( corner( topX, y, 0.0f, 0.0f, top ) );
	shape.push_back( corner( topX + wide, y, 1.0f, 0.0f, top ) );
	shape.push_back( corner( footX + wide, y + tall, 1.0f, 1.0f, foot ) );
	shape.push_back( corner( footX, y + tall, 0.0f, 1.0f, foot ) );
	return shape;
}

BoardShape BoardShape_cutAlong( const BoardShape &shape, Real across, Real down, Real offset )
{
	BoardShape left;
	for (size_t i = 0; i < shape.size(); ++i)
	{
		const Display::ImageCorner &from = shape[ i ], &to = shape[ ( i + 1 ) % shape.size() ];
		const Real fromSide = across * from.x + down * from.y + offset, toSide = across * to.x + down * to.y + offset;
		if (fromSide >= 0.0f)
			left.push_back( from );
		if (( fromSide >= 0.0f ) == ( toSide >= 0.0f ))
			continue;
		const Real share = fromSide / ( fromSide - toSide );
		left.push_back( corner( BoardMotion::between( from.x, to.x, share ), BoardMotion::between( from.y, to.y, share ),
			BoardMotion::between( from.u, to.u, share ), BoardMotion::between( from.v, to.v, share ), BoardMotion::mixed( from.color, to.color, share ) ) );
	}
	return left;
}

BoardShape BoardShape_cut( const BoardShape &shape, const BoardShape &within )
{
	BoardShape left = shape;
	for (size_t i = 0; i < within.size() && !left.empty(); ++i)
	{
		const Display::ImageCorner &from = within[ i ], &to = within[ ( i + 1 ) % within.size() ];
		const Real across = from.y - to.y, down = to.x - from.x;		// square to the edge, inward
		left = BoardShape_cutAlong( left, across, down, -( across * from.x + down * from.y ) );
	}
	return left;
}

//-------------------------------------------------------------------------------------------------
// The board on the screen.
//-------------------------------------------------------------------------------------------------
BoardPaint::BoardPaint( void ) : m_fit( UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() ) )
{
	whole();
	m_screen = boardBox( min( boardX( 0.0f ), 0.0f ), min( boardY( 0.0f ), 0.0f ),
		max( boardX( (Real)TheDisplay->getWidth() ), BOARD_WIDE ), max( boardY( (Real)TheDisplay->getHeight() ), BOARD_TALL ) );
}

void BoardPaint::slab( Real fromU, Real toU, Real shiftX, Real shiftY )
{
	whole( shiftX, shiftY );
	m_isCut = TRUE;
	m_fromU = fromU;
	m_toU = toU;
}

void BoardPaint::whole( Real shiftX, Real shiftY )
{
	m_isCut = FALSE;
	m_fromU = m_toU = 0.0f;
	m_shiftX = shiftX;
	m_shiftY = shiftY;
}

void BoardPaint::shape( const Image *image, const BoardShape &corners, Display::DrawImageMode mode ) const
{
	BoardShape shown = corners;
	if (m_isCut)
	{
		// the side of the leaning line through u that x is on: x - lean( u, y )
		const Real leanAtTop = MatchBoard_lean( 0.0f, 0.0f );
		shown = BoardShape_cutAlong( shown, 1.0f, MATCH_BOARD_SLANT, -( m_fromU + leanAtTop ) );
		shown = BoardShape_cutAlong( shown, -1.0f, -MATCH_BOARD_SLANT, m_toU + leanAtTop );
	}
	enum { CORNERS_OF_ONE = 3 };
	if (shown.size() < CORNERS_OF_ONE)
		return;
	for (size_t i = 0; i < shown.size(); ++i)
	{
		shown[ i ].x = m_fit.x + ( shown[ i ].x + m_shiftX ) * m_fit.scale;
		shown[ i ].y = m_fit.y + ( shown[ i ].y + m_shiftY ) * m_fit.scale;
	}
	std::vector< Display::ImageCorner > triangles;
	for (size_t i = 2; i < shown.size(); ++i)
	{
		triangles.push_back( shown[ 0 ] );
		triangles.push_back( shown[ i - 1 ] );
		triangles.push_back( shown[ i ] );
	}
	TheDisplay->drawImageTriangles( image, triangles, mode );
}

void BoardPaint::picture( const Image *image, const BoardBox &at, Color color, Display::DrawImageMode mode, const BoardShape *within,
	const BoardBox *part ) const
{
	if (image == NULL)
		return;
	BoardShape corners = BoardShape_box( at, color );
	if (part)
	{
		corners[ 0 ].u = corners[ 3 ].u = part->left;
		corners[ 1 ].u = corners[ 2 ].u = part->right;
		corners[ 0 ].v = corners[ 1 ].v = part->top;
		corners[ 2 ].v = corners[ 3 ].v = part->bottom;
	}
	shape( image, within ? BoardShape_cut( corners, *within ) : corners, mode );
}

void BoardPaint::light( const Image *image, const BoardBox &at, Color color, Real share, const BoardShape *within ) const
{
	static const Color DARK = GameMakeColor( 0, 0, 0, 255 );
	if (share > 0.0f)
		picture( image, at, BoardMotion::mixed( DARK, color, min( share, 1.0f ) ), Display::DRAW_IMAGE_ADDITIVE, within );
}

void BoardPaint::fill( const BoardBox &at, Color color ) const
{
	shape( NULL, BoardShape_box( at, color ) );
}

void BoardPaint::fadeDown( const BoardBox &at, Color top, Color foot ) const
{
	BoardShape corners = BoardShape_box( at, top );
	corners[ 2 ].color = corners[ 3 ].color = foot;
	shape( NULL, corners );
}

void BoardPaint::fadeAcross( const BoardBox &at, Color left, Color right ) const
{
	BoardShape corners = BoardShape_box( at, left );
	corners[ 1 ].color = corners[ 2 ].color = right;
	shape( NULL, corners );
}

void BoardPaint::line( Real x0, Real y0, Real x1, Real y1, Real thick, Color color, Display::DrawImageMode mode ) const
{
	const Real length = hypotf( x1 - x0, y1 - y0 );
	if (length <= 0.0f)
		return;
	const Real across = -( y1 - y0 ) / length * thick / 2, down = ( x1 - x0 ) / length * thick / 2;
	BoardShape corners;
	corners.push_back( corner( x0 - across, y0 - down, 0.0f, 0.0f, color ) );
	corners.push_back( corner( x1 - across, y1 - down, 1.0f, 0.0f, color ) );
	corners.push_back( corner( x1 + across, y1 + down, 1.0f, 1.0f, color ) );
	corners.push_back( corner( x0 + across, y0 + down, 0.0f, 1.0f, color ) );
	shape( NULL, corners, mode );
}

void BoardPaint::frame( const BoardShape &corners, Real thick, Color color ) const
{
	for (size_t i = 0; i < corners.size(); ++i)
	{
		const Display::ImageCorner &from = corners[ i ], &to = corners[ ( i + 1 ) % corners.size() ];
		line( from.x, from.y, to.x, to.y, thick, color );
	}
}

Real BoardPaint::words( Real x, Real baseline, const UnicodeString &text, Int size, Color color, HomeAlign align, Bool bold, Real room, Bool isName ) const
{
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( color, &red, &green, &blue, &alpha );
	if (alpha == 0)
		return 0.0f;
	const IRegion2D slab = { { pixelsX( MatchBoard_lean( m_fromU, baseline ) ), 0 }, { pixelsX( MatchBoard_lean( m_toU, baseline ) ), (Int)TheDisplay->getHeight() } };
	return homeWords( text, UIStyle::menuFont( size, bold ), pixelsX( x ), pixelsY( baseline - BASELINE * size ), color, align,
		REAL_TO_INT( room * m_fit.scale ), isName, m_isCut ? &slab : NULL ) / m_fit.scale;
}

Real BoardPaint::wordsWidth( const UnicodeString &text, Int size, Bool bold ) const
{
	return homeWidth( text, UIStyle::menuFont( size, bold ) ) / m_fit.scale;
}

Int BoardPaint::fitting( const UnicodeString &text, Int most, Int least, Real room, Bool bold ) const
{
	const Real wide = wordsWidth( text, most, bold );
	return wide <= room ? most : max( least, REAL_TO_INT( most * room / wide ) );
}
