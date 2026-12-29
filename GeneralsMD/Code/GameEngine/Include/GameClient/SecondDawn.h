// A blast that lights the horizon like a second sunrise (the FX list's Dawn): the match's light turns orange and comes in so low
// that every shadow grows long, the far edge of the picture glows, and after some seconds all of it goes back.  Only drawing.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include "Lib/BaseType.h"

struct FieldParse;

/// in seconds
struct SecondDawn
{
	Real rise;		///< until all of it is there
	Real stay;
	Real fall;

	SecondDawn( void );
	/// how much of it there is that long after it began, `from` being what there was of the one before it
	Real shareAt( Real seconds, Real from ) const;
};
extern const FieldParse *const THE_SECOND_DAWN_FIELDS;

void SecondDawn_begin( const SecondDawn &dawn );
/// once a picture, on the main thread
void SecondDawn_update( void );
/// over the finished world and under the interface
void SecondDawn_draw( void );
void SecondDawn_clear( void );
