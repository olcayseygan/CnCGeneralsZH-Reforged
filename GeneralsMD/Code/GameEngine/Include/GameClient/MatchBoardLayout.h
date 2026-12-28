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
// FILE: MatchBoardLayout.h ///////////////////////////////////////////////////////////////////////
//
// The versus board: where every player stands from 2 to 32, and when each thing on it happens; and the
// count down from five that opens the match.  Pure arithmetic, like LoadScreenLayout.h: no window, no
// font, so a test can walk every head count and every second of the opening.
// Every number is on the 1920x1080 board; the drawing scales them by the screen's smaller axis.
// Seconds count from the board's first picture, on the board's own clock (MatchBoard_advance).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MATCHBOARDLAYOUT_H_
#define _MATCHBOARDLAYOUT_H_

#include <algorithm>
#include <math.h>
#include <vector>
#include "Lib/BaseType.h"

// ---- time --------------------------------------------------------------------------------------

const Real MATCH_BOARD_TILES = 0.15f;			///< the map's tiles start to lock in
const Real MATCH_BOARD_NAME = 0.55f;			///< the map's name
const Real MATCH_BOARD_PINS = 1.05f;			///< the first start spot, the next ones 0.11 apart
const Real MATCH_BOARD_CLOSE = 2.55f;			///< the doors start to close over the map
const Real MATCH_BOARD_SHUT = 2.83f;			///< they meet
const Real MATCH_BOARD_GENERALS = 2.92f;	///< the first general comes in, dark
const Real MATCH_BOARD_V = 3.50f;					///< V lands and the light comes on
const Real MATCH_BOARD_S = 3.63f;
const Real MATCH_BOARD_PLATES = 3.86f;		///< names and load bars under the busts
const Real MATCH_BOARD_SETTLED = 5.0f;		///< nothing new after this: the load may end from here on
const Real MATCH_BOARD_STAGE = 9.0f;			///< still loading: the doors open on the 3D stage of favourite units
const Real MATCH_BOARD_HOLD = 0.46f;			///< everyone ready, until the doors open on the match
const Real MATCH_BOARD_DOORS = 0.50f;			///< the doors' opening, the match running behind them
const Real MATCH_BOARD_LONGEST_STEP = 1.0f / 20.0f;

/// the board's clock after a picture that took seconds: a long hitch in the load holds it back instead of skipping what it hid
inline Real MatchBoard_advance( Real clock, Real seconds )
{
	return clock + min( max( seconds, 0.0f ), MATCH_BOARD_LONGEST_STEP );
}

/// how far each door stands from the middle while they close (k 0 to 1), and while they open
inline Real MatchBoard_closingGap( Real k ) { k = min( max( k, 0.0f ), 1.0f ); return 1080.0f * ( 1.0f - k * k * k ); }
inline Real MatchBoard_openingGap( Real k ) { k = min( max( k, 0.0f ), 1.0f ); return 1120.0f * powf( k, 2.1f ); }

// ---- place -------------------------------------------------------------------------------------

/// the one slant: everything leans along the line between the teams
const Real MATCH_BOARD_SLANT = 0.14f;
inline Real MatchBoard_lean( Real u, Real y ) { return u - ( y - 540.0f ) * MATCH_BOARD_SLANT; }

const Real MATCH_BOARD_LEFT = 74.0f;
const Real MATCH_BOARD_RIGHT = 1846.0f;
const Real MATCH_BOARD_TOP = 150.0f;
const Real MATCH_BOARD_HEIGHT = 776.0f;

/// what kind of board the match asks for
enum MatchBoardKind
{
	MATCH_BOARD_VERSUS,		///< teams, or everyone alone
	MATCH_BOARD_COOP,			///< one side against the machine (Apocalypse, Art of Defense, a shared mission): one row under the mode's name
	MATCH_BOARD_PHOTO,		///< an army here has no cut-out general of its own (a mod's): cards only, large ones for one or two a team
	MATCH_BOARD_FLAG			///< one army a team: a single general each, the team's people listed under it
};

struct MatchBoardSeat
{
	Int team;							///< 0 to teams - 1, none empty
	Bool local;
};

struct MatchBoardSpot
{
	Int seat;							///< which of the seats
	Int side;							///< 0 left, 1 right, -1 when the board is not split between two teams
	Int group;						///< the team's block, left to right
	Bool bust;						///< a whole general; otherwise a leaning card
	// a bust
	Int nearness;					///< 0 alone, 1 next to the middle and in front, 2 behind it
	Real centre;					///< the head's middle
	Real head;						///< from the hat's top to the chin
	Real chin;
	Real plate;						///< the width of the name and the bar under it
	// a card: a parallelogram, u its left edge where it would stand at y 540
	Real u, y, w, h;
};

/** Every player's place.  Two teams stand either side of the middle, the local player's on the left,
	* each laid out by its own size: one or two as whole busts, three and more in cards, four across at
	* most.  Three and more teams share the width, two across to four teams and one from five.  When
	* everyone is alone they make one block, eight across; two players alone are two teams. */
inline void MatchBoard_layout( const std::vector< MatchBoardSeat > &seats, Bool freeForAll, std::vector< MatchBoardSpot > &spots,
	MatchBoardKind kind = MATCH_BOARD_VERSUS )
{
	spots.clear();
	if( kind == MATCH_BOARD_COOP )
	{
		const Int players = (Int)seats.size();
		MatchBoardSpot spot = {};
		spot.side = -1;
		spot.w = min( players <= 2 ? 330.0f : 300.0f, ( MATCH_BOARD_RIGHT - MATCH_BOARD_LEFT - 14.0f * ( players - 1 ) ) / players );
		spot.h = 440.0f;
		spot.y = 452.0f;
		for( Int i = 0; i < players; i++ )
		{
			spot.seat = i;
			spot.u = 960.0f - ( players * spot.w + 14.0f * ( players - 1 ) ) / 2.0f + i * ( spot.w + 14.0f );
			spots.push_back( spot );
		}
		return;
	}
	freeForAll = freeForAll && seats.size() > 2;
	std::vector< std::vector< Int > > teams;
	for( Int i = 0; i < (Int)seats.size(); i++ )
	{
		const Int team = freeForAll ? 0 : seats[ i ].team;
		if( team >= (Int)teams.size() )
			teams.resize( team + 1 );
		teams[ team ].push_back( i );
	}
	for( Int i = (Int)teams.size() - 1; i >= 0; i-- )
		if( teams[ i ].empty() )
			teams.erase( teams.begin() + i );
	const Int count = (Int)teams.size();
	const Bool two = count == 2;
	if( two )
		for( Int i = 0; i < (Int)teams[ 1 ].size(); i++ )
			if( seats[ teams[ 1 ][ i ] ].local )
			{
				std::swap( teams[ 0 ], teams[ 1 ] );
				break;
			}

	for( Int t = 0; t < count; t++ )
	{
		std::vector< Int > order = teams[ t ];
		const Int players = (Int)order.size();
		MatchBoardSpot spot = {};
		spot.group = t;
		spot.side = two ? t : -1;
		if( two && kind == MATCH_BOARD_FLAG )
		{
			spot.seat = order[ 0 ];		// the picture is the team's army, so whose seat it is does not show
			spot.bust = TRUE;
			spot.centre = t ? 1442.0f : 478.0f;
			spot.head = 500.0f;
			spot.chin = 610.0f;
			spot.plate = 560.0f;
			spots.push_back( spot );
			continue;
		}
		const Bool large = kind == MATCH_BOARD_PHOTO && players <= 2;
		if( two && players <= 2 && !large )
		{
			const Real away = t ? 1.0f : -1.0f;
			// the local player stands next to the middle
			if( t == 0 && players == 2 && seats[ order[ 0 ] ].local )
				std::swap( order[ 0 ], order[ 1 ] );
			for( Int i = 0; i < players; i++ )
			{
				spot.seat = order[ i ];
				spot.bust = TRUE;
				spot.nearness = players == 1 ? 0 : ( i == ( t ? 0 : 1 ) ) ? 1 : 2;
				spot.centre = 960.0f + away * ( spot.nearness == 0 ? 482.0f : spot.nearness == 1 ? 318.0f : 708.0f );
				spot.head = spot.nearness == 0 ? 545.0f : spot.nearness == 1 ? 420.0f : 392.0f;
				spot.chin = spot.nearness == 0 ? 668.0f : spot.nearness == 1 ? 604.0f : 588.0f;
				spot.plate = spot.nearness == 0 ? 560.0f : 356.0f;
				spots.push_back( spot );
			}
			continue;
		}
		const Real share = ( MATCH_BOARD_RIGHT - MATCH_BOARD_LEFT - 34.0f * ( count - 1 ) ) / count;
		const Real left = two ? ( t ? 1038.0f : MATCH_BOARD_LEFT ) : MATCH_BOARD_LEFT + t * ( share + 34.0f );
		const Real right = two ? ( t ? MATCH_BOARD_RIGHT : 882.0f ) : left + share;
		const Int most = count == 1 ? 8 : two ? 4 : count <= 4 ? 2 : 1;
		const Int across = min( most, players );
		const Int rows = ( players + most - 1 ) / most;
		const Real gap = rows > 2 ? 9.0f : 12.0f;
		spot.w = min( !large ? 300.0f : players == 1 ? 600.0f : 380.0f, ( right - left - gap * ( across - 1 ) ) / across );
		spot.h = ( MATCH_BOARD_HEIGHT - gap * ( rows - 1 ) ) / rows;
		if( rows == 1 )
			spot.h = min( large ? 640.0f : 560.0f, spot.h );
		const Real x0 = ( left + right ) / 2.0f - ( across * spot.w + gap * ( across - 1 ) ) / 2.0f;
		const Real y0 = MATCH_BOARD_TOP + ( MATCH_BOARD_HEIGHT - rows * spot.h - gap * ( rows - 1 ) ) / 2.0f;
		for( Int i = 0; i < players; i++ )
		{
			const Int row = i / most;
			const Int here = row == rows - 1 ? ( players - 1 ) % most + 1 : across;	// a short last row stands in the middle
			spot.seat = order[ i ];
			spot.u = x0 + ( i % most ) * ( spot.w + gap ) + ( across - here ) * ( spot.w + gap ) / 2.0f;
			spot.y = y0 + row * ( spot.h + gap );
			spots.push_back( spot );
		}
	}
}

/// three teams and more: the line between block group and the next one, where their slabs meet
inline Real MatchBoard_seam( Int teams, Int group )
{
	const Real share = ( MATCH_BOARD_RIGHT - MATCH_BOARD_LEFT - 34.0f * ( teams - 1 ) ) / teams;
	return MATCH_BOARD_LEFT + ( group + 1 ) * ( share + 34.0f ) - 17.0f;
}

/** ... and how far slab group stands from its place while the two doors would be gap apart: the slabs
	* come one after the other, the first from above, the second from below.  Beyond 1200 it is out of sight. */
inline Real MatchBoard_slabOffset( Int teams, Int group, Real gap )
{
	const Real k = min( max( ( 1.0f - gap / 1080.0f ) * 1.5f - 0.5f * group / ( teams - 1 ), 0.0f ), 1.0f );
	return ( group % 2 ? 1.0f : -1.0f ) * ( 1.0f - k ) * 1210.0f;
}

/// what stands in a card, from the card's top left corner; the card is w + lean wide, its top edge lean to the right of its foot
struct MatchBoardCard
{
	Real lean;
	Real head, headTop, headCentre;	///< the head's height, the hat's top, its middle
	Bool large;						///< draw MacGeneral<Army>; otherwise a cell of MacKafalar is enough
	Real nameLeft, nameBase;
	Int nameSize, nameLeast;
	Bool army;						///< the army's line fits
	Int armySize;
	Real armyDrop;				///< how far it is under the name
	Real barTop, barHeight;	///< the load bar, from 6 + 0.14 x ( barHeight + 4 ) to w - 6
	Bool percent;					///< the figure at the top right
};

inline MatchBoardCard MatchBoard_card( Real w, Real h )
{
	const Bool wide = w > 320.0f, tall = h > 300.0f, middle = h > 230.0f, poster = h > 500.0f;
	MatchBoardCard card;
	card.lean = MATCH_BOARD_SLANT * h;
	card.head = min( h * ( poster ? 0.44f : tall ? 0.60f : 0.74f ), w * ( tall ? 1.17f : 0.74f ) );
	card.headTop = h * ( poster ? 0.12f : tall ? 0.07f : 0.05f );
	card.headCentre = ( w + card.lean ) / 2.0f + ( poster ? card.lean * 0.22f : 0.0f );
	card.large = card.head > 200.0f;
	card.nameBase = h - ( wide ? 72.0f : tall ? 62.0f : middle ? 50.0f : 20.0f );
	card.nameLeft = card.lean * ( h - card.nameBase ) / h + 11.0f;
	card.nameSize = wide ? 44 : tall ? 28 : middle ? 25 : 21;
	card.nameLeast = tall ? 21 : 17;
	card.army = middle;
	card.armySize = wide ? 28 : tall ? 21 : 18;
	card.armyDrop = wide ? 36.0f : 28.0f;
	card.barHeight = middle ? 8.0f : 6.0f;
	card.barTop = h - card.barHeight - 4.0f;
	card.percent = h > 170.0f;
	return card;
}

// ---- while the others load: the light goes round, one player a side steps forward at a time -----

/// how much a card grows at its turn; a bust only lights up
inline Real MatchBoard_turnGrowth( const MatchBoardSpot &spot, MatchBoardKind kind = MATCH_BOARD_VERSUS )
{
	return kind == MATCH_BOARD_COOP ? 1.10f : spot.bust ? 1.022f : spot.h > 500.0f ? 1.08f : spot.h > 300.0f ? 1.2f : spot.h > 200.0f ? 1.4f : 1.6f;
}

/** 0 to 1, how far spot has stepped forward at t.  allReady is when the last machine was done, or a
	* negative number while one is still loading.  Drawing only: every seat may show a different turn. */
inline Real MatchBoard_turn( const std::vector< MatchBoardSpot > &spots, Int index, Real t, Real allReady, MatchBoardKind kind = MATCH_BOARD_VERSUS )
{
	const Int count = (Int)spots.size();
	Bool cards = FALSE;
	for( Int i = 0; i < count; i++ )
		cards = cards || !spots[ i ].bust;
	Int half, turn = 0, of = 0;
	if( kind == MATCH_BOARD_COOP )
	{
		// one side: one light, and nobody to go round to when there is one player
		if( count == 1 )
			return 0.0f;
		half = 0;
		turn = index;
		of = count;
	}
	else if( spots[ index ].side >= 0 )
	{
		half = spots[ index ].side;
		for( Int i = 0; i < count; i++ )
			if( spots[ i ].side == half )
			{
				turn += i < index;
				of++;
			}
	}
	else
	{
		const Int first = ( count + 1 ) / 2;
		half = index >= first;
		turn = half ? index - first : index;
		of = half ? count - first : first;
	}
	if( allReady >= 0.0f && t > allReady )
		return 0.0f;
	const Real late = count == 2 && half ? 1.0f : half * 0.5f;
	const Real x = ( t - MATCH_BOARD_SETTLED + 0.1f ) / ( cards ? 0.85f : 1.15f ) - late;
	if( x < 0.0f || (Int)x % of != turn )
		return 0.0f;
	const Real f = x - (Int)x;
	const Real in = min( f / 0.22f, 1.0f ), out = min( ( 1.0f - f ) / 0.22f, 1.0f );
	return in * in * ( 3.0f - 2.0f * in ) * out * out * ( 3.0f - 2.0f * out );
}

// ---- the opening: five, four, three, two, one ---------------------------------------------------
//
// While it runs the match is held: the frames pass on the network and nothing in the world moves.  Seconds
// here count from the doors' first move, which is the first held frame.

const Int MATCH_OPENING_SECONDS = 5;			///< and as many looks from above, cut from one to the next
const Real MATCH_OPENING_FIRST = 0.42f;		///< the first figure waits for the doors, the others stand on the whole second
const Real MATCH_OPENING_DIVE = 4.5f;			///< the last look lets go and comes down
const Real MATCH_OPENING_LANDED = 4.92f;	///< the camera stands where the player always starts
const Real MATCH_OPENING_FLASH = 0.05f;		///< after the last second: the white picture between the feed and the game

/// how many logic frames the match is held
inline Int MatchOpening_frames( Int framesPerSecond ) { return MATCH_OPENING_SECONDS * framesPerSecond; }

/// the second a look, its figure and its blow begin
inline Real MatchOpening_beat( Int look ) { return look <= 0 ? MATCH_OPENING_FIRST : (Real)look; }

/// which look is on, 0 to 4; -1 before the first figure, MATCH_OPENING_SECONDS when the match is on
inline Int MatchOpening_look( Real seconds )
{
	if( seconds < MATCH_OPENING_FIRST )
		return -1;
	return min( (Int)seconds, MATCH_OPENING_SECONDS );
}

struct MatchOpeningCamera
{
	Real distance;				///< times the player's own starting distance
	Real pitch;						///< 0 the player's own angle, 1 straight down but for two degrees (88)
	Real yaw;							///< degrees off the player's own heading
	Real roll;						///< degrees
	Real aim;							///< 1 the command centre is in the middle of the screen, 0 what the player's own view has there
};

/** Where the feed looks from, seconds after the doors' first move.  Five standing looks, each nearer
	* than the last, with nothing in between: at MatchOpening_beat the next one is simply there.  Inside
	* a look the camera only creeps.  The last one lets go at MATCH_OPENING_DIVE and falls.
	* From MATCH_OPENING_LANDED on it is exactly the player's own view: 1 and then only 0, not nearly.
	* The heights do not depend on the seat, and what has not been seen yet stays black: nobody learns
	* anything from up there. */
inline MatchOpeningCamera MatchOpening_camera( Real seconds )
{
	static const MatchOpeningCamera looks[ MATCH_OPENING_SECONDS ] =
	{
		{ 4.90f, 1.000f, -31.0f, -7.0f, 1.0f },
		{ 3.35f, 0.723f,  17.0f,  4.0f, 1.0f },
		{ 2.40f, 0.505f, -13.0f, -3.0f, 1.0f },
		{ 1.75f, 0.287f,   8.0f,  2.0f, 1.0f },
		{ 1.32f, 0.129f,   0.0f,  0.0f, 1.0f },
	};
	MatchOpeningCamera camera = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	if( seconds >= MATCH_OPENING_LANDED )
		return camera;
	const Int look = max( MatchOpening_look( seconds ), 0 );
	const Real since = seconds - MatchOpening_beat( look );
	camera = looks[ look ];
	camera.distance *= 1.0f - 0.045f * since;
	camera.yaw += 1.2f * since;
	if( seconds > MATCH_OPENING_DIVE )
	{
		const Real fall = powf( ( seconds - MATCH_OPENING_DIVE ) / ( MATCH_OPENING_LANDED - MATCH_OPENING_DIVE ), 2.4f );
		camera.distance += ( 1.0f - camera.distance ) * fall;
		camera.pitch *= 1.0f - fall;
		camera.yaw *= 1.0f - fall;
		camera.aim *= 1.0f - fall;
	}
	return camera;
}

/// for how many pictures of 1/60 second a cut tears the feed, and how white the feed is meanwhile
const Int MATCH_OPENING_TEARS = 4;
inline Real MatchOpening_tearWhite( Int picture )
{
	static const Real white[ MATCH_OPENING_TEARS ] = { 0.55f, 0.28f, 0.12f, 0.04f };
	return picture < 0 || picture >= MATCH_OPENING_TEARS ? 0.0f : white[ picture ];
}

struct MatchOpeningStrip { Real top, height, shift; };

/** One strip of a torn picture, on a board 1080 high: the feed's own strip, shift to the side.  Starts
	* from *state = look * MATCH_OPENING_TEARS + picture and *top = 0; FALSE when the picture is covered.
	* Never the game's random numbers: this is only a picture. */
inline Bool MatchOpening_tear( Int picture, UnsignedInt *state, Real *top, MatchOpeningStrip *strip )
{
	static const Real reach[ MATCH_OPENING_TEARS ] = { 210.0f, 105.0f, 45.0f, 15.0f };
	if( *top >= 1080.0f || picture < 0 || picture >= MATCH_OPENING_TEARS )
		return FALSE;
	Real dice[ 2 ];
	for( Int i = 0; i < 2; i++ )
	{
		*state = *state * 1664525u + 1013904223u;
		dice[ i ] = (Real)( ( *state >> 12 ) & 0xffff ) / 65535.0f;
	}
	strip->top = *top;
	strip->height = min( 18.0f + (Real)(Int)( dice[ 0 ] * 150.0f ), 1080.0f - *top );
	strip->shift = ( dice[ 1 ] * 2.0f - 1.0f ) * reach[ picture ];
	*top += strip->height;
	return TRUE;
}

#endif // _MATCHBOARDLAYOUT_H_
