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
// FILE: OpeningBoard.h ////////////////////////////////////////////////////////////////////////////
//
// The game's own opening: the world on a table that fills tile by tile while the engine loads and
// carries the three armies' bases, then two doors that carry the emblem's halves together and open on the main menu.  Pure arithmetic, like
// LoadScreenLayout.h: no window, no device, no engine, because the first half of it runs before there
// is one.  Every number is on the 1920x1080 board, scaled by the screen's smaller axis.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENINGBOARD_H_
#define _OPENINGBOARD_H_

#include <math.h>

// ---- the load: which tile, and where it stands ---------------------------------------------------

const int OPENING_BOARD_ACROSS = 32;
const int OPENING_BOARD_DOWN = 15;
const int OPENING_BOARD_TILES = OPENING_BOARD_ACROSS * OPENING_BOARD_DOWN;

/// the tiles in the order they lock, row x 32 + column: from Ankara outwards
const unsigned short OPENING_BOARD_ORDER[ OPENING_BOARD_TILES ] =
{
	113, 177, 145, 81, 147, 115, 114, 84, 146, 178, 80, 48, 83, 79, 82, 142, 47, 148, 241, 176,
	144, 111, 112, 50, 141, 174, 149, 206, 239, 210, 19, 110, 213, 179, 52, 175, 238, 116, 143, 209,
	180, 16, 207, 243, 240, 208, 242, 245, 53, 49, 211, 212, 117, 244, 45, 14, 109, 150, 85, 151,
	51, 46, 17, 277, 77, 181, 246, 272, 21, 182, 78, 76, 236, 20, 140, 215, 237, 214, 173, 307,
	269, 139, 18, 107, 87, 205, 309, 13, 118, 108, 56, 247, 302, 306, 119, 152, 273, 172, 75, 204,
	305, 54, 276, 308, 235, 248, 270, 15, 86, 310, 275, 337, 185, 22, 274, 304, 88, 24, 203, 44,
	339, 57, 271, 216, 279, 184, 23, 333, 120, 341, 11, 171, 183, 12, 267, 278, 74, 340, 370, 300,
	169, 10, 55, 138, 301, 334, 367, 366, 170, 217, 332, 137, 336, 299, 58, 202, 43, 342, 136, 218,
	402, 303, 234, 153, 268, 311, 90, 338, 105, 106, 400, 154, 122, 335, 89, 104, 121, 369, 368, 364,
	91, 398, 374, 266, 280, 156, 343, 312, 345, 59, 297, 403, 40, 73, 330, 25, 42, 432, 281, 314,
	375, 186, 250, 233, 188, 231, 201, 433, 436, 155, 344, 372, 249, 298, 371, 135, 41, 8, 70, 125,
	404, 346, 9, 365, 265, 124, 430, 405, 313, 282, 399, 373, 331, 72, 283, 26, 407, 437, 168, 397,
	199, 7, 315, 123, 465, 103, 101, 435, 328, 187, 251, 406, 69, 219, 429, 200, 378, 252, 434, 198,
	395, 363, 463, 264, 401, 232, 431, 167, 220, 230, 71, 60, 92, 427, 166, 327, 190, 39, 263, 126,
	133, 134, 27, 409, 359, 438, 316, 165, 28, 428, 379, 262, 102, 296, 222, 38, 295, 468, 317, 221,
	377, 329, 360, 376, 62, 30, 472, 396, 285, 196, 393, 362, 229, 284, 223, 467, 408, 157, 411, 164,
	358, 68, 29, 391, 361, 349, 99, 439, 127, 61, 93, 466, 464, 260, 94, 253, 294, 189, 442, 286,
	469, 158, 394, 261, 6, 460, 36, 159, 461, 457, 292, 380, 347, 348, 254, 424, 426, 326, 197, 67,
	473, 474, 31, 228, 462, 443, 255, 470, 100, 423, 4, 440, 350, 131, 191, 441, 37, 471, 287, 410,
	412, 425, 5, 35, 351, 459, 3, 293, 392, 195, 132, 319, 97, 129, 325, 290, 382, 318, 95, 390,
	2, 381, 163, 422, 458, 63, 413, 455, 476, 291, 324, 194, 389, 257, 444, 477, 454, 98, 357, 227,
	33, 226, 259, 130, 34, 456, 322, 383, 289, 162, 323, 475, 64, 161, 1, 288, 414, 421, 66, 445,
	388, 356, 387, 225, 453, 96, 479, 32, 420, 386, 446, 256, 258, 193, 355, 353, 0, 321, 65, 192,
	478, 128, 352, 415, 451, 160, 447, 452, 450, 354, 385, 320, 449, 224, 419, 416, 418, 417, 384, 448
};

const float OPENING_BOARD_FALL = 0.30f;			///< a tile's way down
const float OPENING_BOARD_GLOW = 0.50f;			///< how long it stays bright after it has locked
const float OPENING_BOARD_RATE = 400.0f;		///< tiles a second at most, so a long step that ends does not drop them all at once
const float OPENING_BOARD_LAST_RATE = 1600.0f;	///< ... and once the load is over: nothing waits for the tiles

/// a point of the table, u and v 0 to 1 from its far left corner; the pictures are 320 wider on each side, so add 320 to x there
inline void OpeningBoard_point( float u, float v, float &x, float &y, float &scale )
{
	const float across = ( u - 0.5f ) * 2.0f, away = ( 0.5f - v ) * 2.0f * 0.405f;
	const float sine = sinf( 1.02f ), cosine = cosf( 1.02f );
	scale = 3.4f / ( 3.4f + away * cosine );
	x = 960.0f + across * 1015.0f * scale;
	y = 552.0f - away * sine * 1015.0f * scale;
}

/// the four corners of the tile that locks in nth place, clockwise from the far left; returns how large it stands (its fall scales with it)
inline float OpeningBoard_tile( int nth, float x[ 4 ], float y[ 4 ] )
{
	const int column = OPENING_BOARD_ORDER[ nth ] % OPENING_BOARD_ACROSS, row = OPENING_BOARD_ORDER[ nth ] / OPENING_BOARD_ACROSS;
	float scale[ 4 ];
	for( int i = 0; i < 4; i++ )
		OpeningBoard_point( ( column + ( i == 1 || i == 2 ) ) / (float)OPENING_BOARD_ACROSS, ( row + ( i >= 2 ) ) / (float)OPENING_BOARD_DOWN,
			x[ i ], y[ i ], scale[ i ] );
	return scale[ 0 ];
}

/// how far above its place a tile is, in pixels, and how much of it shows, seconds after it started down
inline float OpeningBoard_height( float seconds, float scale, float &alpha )
{
	float k = seconds / OPENING_BOARD_FALL;
	k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
	float a = k * 2.2f > 1.0f ? 1.0f : k * 2.2f;
	alpha = a * a * ( 3.0f - 2.0f * a );
	const float back = 1.0f + 2.4f * ( k - 1.0f ) * ( k - 1.0f ) * ( k - 1.0f ) + 1.4f * ( k - 1.0f ) * ( k - 1.0f );
	return ( 1.0f - back ) * 120.0f * scale;
}

// ---- the three armies' bases on the world ---------------------------------------------------------

/// where a place on earth lies on the table, u and v 0 to 1: the picture runs from 168 west round to 168 west and from 78 north to 56 south
inline void OpeningBoard_place( float latitude, float longitude, float &u, float &v )
{
	u = fmodf( longitude + 168.0f + 720.0f, 360.0f ) / 360.0f;
	v = ( 78.0f - latitude ) / 134.0f;
}

enum OpeningArmy { OPENING_ARMY_USA, OPENING_ARMY_CHINA, OPENING_ARMY_GLA };	///< also the column in AcilisUs and AcilisUsHalka

/// made up, like every base of the game: a code and a place, never a country's name.  The nth has the nth cell of AcilisUsYazi
struct OpeningBase { const char *code; float latitude, longitude; OpeningArmy army; };

const int OPENING_BASES = 9;
const OpeningBase OPENING_BASE[ OPENING_BASES ] =
{
	{ "US-01", 50.00f, 8.30f, OPENING_ARMY_USA },
	{ "GLA-02", 15.40f, 47.20f, OPENING_ARMY_GLA },
	{ "GLA-01", 23.00f, 12.00f, OPENING_ARMY_GLA },
	{ "CN-01", 43.80f, 87.60f, OPENING_ARMY_CHINA },
	{ "CN-03", 23.00f, 103.00f, OPENING_ARMY_CHINA },
	{ "US-02", 38.90f, -77.00f, OPENING_ARMY_USA },
	{ "CN-02", 45.80f, 126.60f, OPENING_ARMY_CHINA },
	{ "GLA-03", -9.00f, -62.00f, OPENING_ARMY_GLA },
	{ "US-03", 34.00f, -118.20f, OPENING_ARMY_USA },
};
const float OPENING_BASE_FALL = 0.26f;		///< a base's way down
const float OPENING_BASE_AFTER = 0.10f;		///< it lands this long after its tile has locked

/// where a base's foot stands and how large it is; returns which tile, counted as they lock, it stands on
inline int OpeningBoard_base( int which, float &x, float &y, float &scale )
{
	float u, v;
	OpeningBoard_place( OPENING_BASE[ which ].latitude, OPENING_BASE[ which ].longitude, u, v );
	OpeningBoard_point( u, v, x, y, scale );
	const int tile = (int)( v * OPENING_BOARD_DOWN ) * OPENING_BOARD_ACROSS + (int)( u * OPENING_BOARD_ACROSS );
	for( int nth = 0; nth < OPENING_BOARD_TILES; nth++ )
		if( OPENING_BOARD_ORDER[ nth ] == tile )
			return nth;
	return 0;
}

/// how far above its place a base is, in pixels, and how much of it shows, seconds after it started down
inline float OpeningBase_height( float seconds, float scale, float &alpha )
{
	float k = seconds / OPENING_BASE_FALL;
	k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
	alpha = k * 2.4f > 1.0f ? 1.0f : k * 2.4f;
	const float back = 1.0f + 2.4f * ( k - 1.0f ) * ( k - 1.0f ) * ( k - 1.0f ) + 1.4f * ( k - 1.0f ) * ( k - 1.0f );
	return ( 1.0f - back ) * 150.0f * scale;
}

/// how much of the bright row of AcilisUs shows over the plain one, seconds after the base landed or the ring of light went by
inline float OpeningBase_flare( float since ) { return since < 0.0f ? 0.0f : expf( -5.0f * since ); }

/// the ring on the ground round a base that has just landed (AcilisUsHalka, 100 pixels of it are the radius); false when it is over
inline bool OpeningBase_ring( float since, float scale, float &radius, float &alpha )
{
	const float k = since / 0.60f;
	if( k <= 0.0f || k >= 1.0f )
		return false;
	radius = 8.0f + 74.0f * ( 1.0f - ( 1.0f - k ) * ( 1.0f - k ) * ( 1.0f - k ) ) * scale;
	alpha = 0.9f * powf( 1.0f - k, 1.6f );
	return true;
}

/// when, in seconds from the load's end, the ring of light that runs out over a full table goes by a base that stands at x, y
inline float OpeningBase_wake( float x, float y )
{
	float cx, cy, scale;
	OpeningBoard_point( 201.0f / 360.0f, 38.0f / 134.0f, cx, cy, scale );
	const float across = x - cx, down = ( y - cy ) / 0.62f;
	return 0.8f * sqrtf( across * across + down * down ) / 2160.0f;
}

// ---- the load: how far it is ---------------------------------------------------------------------

/** How far the load is, 0 to 1.  took is what every step took at the last start on this machine, in
	* milliseconds, in order; done is how many are behind us; running is how long the present one has run.
	* A step that runs over its time creeps on towards its end and never reaches it, so the bar never
	* stands still and never goes back.  A step with no time yet counts as the mean of the others. */
inline float OpeningBoard_progress( const float *took, int steps, int done, float running )
{
	float sum = 0.0f;
	int known = 0;
	for( int i = 0; i < steps; i++ )
		if( took[ i ] > 0.0f )
		{
			sum += took[ i ];
			known++;
		}
	const float mean = known ? sum / known : 1.0f;
	float all = 0.0f, behind = 0.0f, now = 0.0f;
	for( int i = 0; i < steps; i++ )
	{
		const float cost = took[ i ] > 0.0f ? took[ i ] : mean;
		all += cost;
		if( i < done )
			behind += cost;
		else if( i == done )
			now = cost;
	}
	if( done >= steps || all <= 0.0f )
		return 1.0f;
	const float k = running / now;
	return ( behind + now * ( k < 0.8f ? ( k > 0.0f ? k : 0.0f ) : 1.0f - 0.2f * expf( -( k - 0.8f ) / 0.2f ) ) ) / all;
}

/// how many tiles have started down after seconds more, from shown: they follow the load at a pace the eye can take
inline float OpeningBoard_follow( float shown, float progress, float seconds )
{
	const float want = progress * OPENING_BOARD_TILES, step = seconds * ( progress >= 1.0f ? OPENING_BOARD_LAST_RATE : OPENING_BOARD_RATE );
	return shown + step < want ? shown + step : want > shown ? want : shown;
}

// ---- the doors: seconds from the load's end, or from the moment the last tile has landed -----------

const float OPENING_DOORS_CLOSE = 0.35f;		///< they start in, MatchBoard_closingGap over 0.28
const float OPENING_DOORS_SHUT = 0.63f;			///< they meet and the emblem is whole; the main menu is built from here, behind them
const float OPENING_DOORS_ZERO = 0.87f;			///< "ZERO HOUR" lands
const float OPENING_DOORS_REFORGED = 1.01f;	///< "REFORGED" lands
const float OPENING_DOORS_OPEN = 2.08f;			///< they open, MatchBoard_openingGap over 0.50, once the menu has drawn a picture of its own
const float OPENING_DOORS_ALL = 2.58f;			///< nothing of the opening is left on the screen
const float OPENING_DOORS_HURRY = 0.25f;		///< a key: whatever is left of the opening is over in this time

#endif // _OPENINGBOARD_H_
