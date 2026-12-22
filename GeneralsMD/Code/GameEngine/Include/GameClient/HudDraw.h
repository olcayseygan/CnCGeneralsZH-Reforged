// The hand the match's own painted pieces are drawn with (the chat, the feed, the build card): 1080 to the
// screen with the command bar, words in the bar's face, and a picture in a box.  Main thread.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __HUDDRAW_H__
#define __HUDDRAW_H__

#include "Common/UnicodeString.h"
#include "GameClient/Color.h"

#include <vector>

class DisplayString;
class GameFont;
class Image;

namespace HudDraw
{
	/// a rectangle at 1080, where the bar's own painting has it
	struct Place
	{
		Real x, y, w, h;
	};

	/// 1080 to the screen: the bar's place now, or the screen's edges with the bar away
	struct Placement
	{
		Real x, y, scale;
		Int atX( Real x1080 ) const { return REAL_TO_INT_FLOOR( x + x1080 * scale + 0.5f ); }
		Int atY( Real y1080 ) const { return REAL_TO_INT_FLOOR( y + y1080 * scale + 0.5f ); }
		Int length( Real at1080 ) const { return max( REAL_TO_INT_FLOOR( at1080 * scale + 0.5f ), 1 ); }
		IRegion2D rect( const Place &place ) const
		{
			IRegion2D r;
			r.lo.x = atX( place.x );
			r.lo.y = atY( place.y );
			r.hi.x = atX( place.x + place.w );
			r.hi.y = atY( place.y + place.h );
			return r;
		}
	};

	/** The bar's centre piece as it stands, dropping and sliding with it (MatchClock.cpp's gaugePlace).  Under
		* Key Grid what stands over the bar stands on the deck's top row; with the bar away (a watcher, Direct
		* Strike) in the middle of the screen, where the bar would have had it. */
	Placement barPlacement( void );

	/// the text one surface draws, kept so a line that stands is set once
	struct TextPool
	{
		std::vector< DisplayString * > strings;
		size_t used;
	};

	GameFont *faceOf( Real size, Real scale );												///< bold, size pixels high at 1080, never under 13 on the screen
	Int widthOf( const UnicodeString &words, GameFont *font );
	/// a line's words with their left end on x and their middle on middle
	void write( TextPool &pool, const UnicodeString &words, GameFont *font, Int x, Int middle, Color color );
	void freePool( TextPool &pool );

	void drawPiece( const Image *image, const IRegion2D &box, Color color = GameMakeColor( 255, 255, 255, 255 ) );	///< nothing for a NULL image
}

#endif // __HUDDRAW_H__
