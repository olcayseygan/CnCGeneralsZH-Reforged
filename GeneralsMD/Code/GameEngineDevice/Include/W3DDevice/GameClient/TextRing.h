// A strip of text bent into a ring, the tops of its letters outwards, read clockwise from the top: as many times round as leaves
// the letters nearest their own width.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include <math.h>

namespace TextRing
{
	const float OUTER = 0.97f, INNER = 0.78f;		///< of half the picture's side, where the letters' tops and feet are
	const float WHOLE_TURN = 6.2831853f;

	inline int timesRound( int wide, int tall, int side )
	{
		const float radius = side / 2.0f, letters = ( OUTER - INNER ) * radius;
		const int times = (int)( WHOLE_TURN * ( OUTER + INNER ) / 2.0f * radius / ( wide * letters / tall ) + 0.5f );
		return times < 1 ? 1 : times;
	}

	/// `strip` is wide by tall and `ring` side by side, a byte a pixel
	inline void bend( const unsigned char *strip, int wide, int tall, int side, unsigned char *ring )
	{
		const int SAMPLES = 3;		// across a pixel, and down it
		const int times = timesRound( wide, tall, side );
		for( int y = 0; y < side; ++y )
			for( int x = 0; x < side; ++x )
			{
				int sum = 0;
				for( int sample = 0; sample < SAMPLES * SAMPLES; ++sample )
				{
					const float right = ( x + ( sample % SAMPLES + 0.5f ) / SAMPLES ) / side * 2.0f - 1.0f;
					const float down = ( y + ( sample / SAMPLES + 0.5f ) / SAMPLES ) / side * 2.0f - 1.0f;
					const float distance = sqrtf( right * right + down * down );
					if( distance <= INNER || distance >= OUTER )
						continue;
					const float round = atan2f( right, -down ) / WHOLE_TURN * times, along = round - floorf( round );
					const int column = (int)( along * wide ), row = (int)( ( OUTER - distance ) / ( OUTER - INNER ) * tall );
					sum += strip[ ( row < tall ? row : tall - 1 ) * wide + ( column < wide ? column : wide - 1 ) ];
				}
				ring[ y * side + x ] = (unsigned char)( sum / ( SAMPLES * SAMPLES ) );
			}
	}
}
