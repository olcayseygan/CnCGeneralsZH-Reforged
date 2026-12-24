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

// FILE: LoadScreenLayout.h ///////////////////////////////////////////////////////////////////////
//
// The load board's layout decisions that need no window and no font, so a test can walk every wing
// from one player to thirty-two: the board in the menu language (README-loading.md beside loading.py
// under the wrapper's experiments/proofs/2026-11-24/screens/loading), frame A's panel, the teams as
// two wings with the map between them, the foot's tip and load bar.  Every number is on the
// 1920x1080 board; LoadScreen.cpp scales them by the screen's smaller axis.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _LOADSCREENLAYOUT_H_
#define _LOADSCREENLAYOUT_H_

#include <algorithm>
#include <math.h>
#include <string.h>
#include <vector>
#include "Lib/BaseType.h"

/// the content and the header stand where every converted screen's do (UIStyle::MENU_INSET, its right
/// at MENU_PANEL_RIGHT - 32, the title row and the header rule at 110), so nothing jumps between screens;
/// README-loading.md drew the content from 60 and the rule at 112
const Int LOAD_LEFT = 64;
const Int LOAD_RIGHT = 1856;
const Int LOAD_TITLE_TOP = 46;
const Int LOAD_TITLE_BOTTOM = 94;
const Int LOAD_HEADER_RULE = 110;
const Int LOAD_BODY_TOP = 132;
const Int LOAD_BODY_BOTTOM = 880;
const Int LOAD_WING_WIDTH = 650;				///< 64 to 714 and 1206 to 1856, 26 short of the middle each side
const Int LOAD_MIDDLE_LEFT = 740;
const Int LOAD_MIDDLE_RIGHT = 1180;
const Int LOAD_FOOT_RULE = 892;
const Int LOAD_TIP_TOP = 904;
const Int LOAD_TIP_BOTTOM = 944;
const Int LOAD_BAR_TOP = 964;
const Int LOAD_BAR_BOTTOM = 1024;
const Int LOAD_SECTION_HEAD = 34;				///< RULES, OBSERVERS: the words, the rule at 26, then the rows
const Int LOAD_MAP_LARGEST = 440;
const Int LOAD_RULE_PITCH = 38;					///< a rule's row at most
const Int LOAD_OBSERVERS_ROOM = 84;			///< the observers' gap, head and line
const Int LOAD_NIGHTS_WELL = 190;				///< Apocalypse's map well, the nights panel under it
const Int LOAD_NIGHTS_HEIGHT = 216;			///< the head, the band of four phases, three rows of 38
const Int LOAD_NIGHT_LEAST = 92;				///< a phase's segment, wide enough for DUSK and its clock
const Int LOAD_CARD_LEAST = 140;				///< a row stays a card while its pitch holds a human's four lines
const Int LOAD_LINE_MOST = 88;					///< a line row's pitch at most
const Int LOAD_POSTER_LEAST = 420;			///< a card this tall is a poster: the portrait over the lines
const Int LOAD_PORTRAIT_MOST = 300;			///< a card's portrait
const Int LOAD_PLAIN_PORTRAIT_MOST = 360;	///< a poster's picture of a plain side, a small piece of art
const Int LOAD_PITCH_NAME = 34;					///< a card's lines: the name,
const Int LOAD_PITCH_LINE = 28;					///< the army, the general's persona, a computer's personality,
const Int LOAD_PITCH_BAR = 40;					///< a human's load channel with its figure
const Int LOAD_TRANSFER_ROW_MOST = 76;	///< a map transfer's row
const Int LOAD_TRANSFER_WIDTH = 880;		///< a map transfer's column, 64 to 944 and 976 to 1856
/// the mission and saved-game frame: glass under the header and the foot, the briefing on the left
const Int LOAD_MISSION_HEADER_BOTTOM = 132;
const Int LOAD_MISSION_FOOT_TOP = 884;
const Int LOAD_BRIEFING_TOP = 152;
const Int LOAD_BRIEFING_RIGHT = 724;
const Int LOAD_BRIEFING_LEAST = 407;		///< the briefing glass's foot at least
const Int LOAD_BRIEFING_PITCH = 44;			///< a briefing line
const Int LOAD_PIP_WIDTH = 22;					///< a mission's pip, 12 high, 30 apart
const Int LOAD_PIP_GAP = 8;

/// what stands over a team's rows in a wing
enum LoadHeadKind
{
	LOAD_HEAD_NONE,				///< a free-for-all: every team one player, no heads
	LOAD_HEAD_RULE,				///< more than four teams: a rule in the team's colour
	LOAD_HEAD_LINE,				///< over line rows: TEAM n 18 and its ready count 24
	LOAD_HEAD_CARD				///< over cards: TEAM n 22 and its ready count 40
};

/// how a player's row is drawn
enum LoadRowKind
{
	LOAD_ROW_LINE,				///< stripe, small portrait, name, general, personality or load on one line
	LOAD_ROW_CARD,				///< the portrait as tall as the row, the lines beside it
	LOAD_ROW_POSTER				///< one player a team: the portrait as large as the wing allows, the lines under it
};

/// one wing's teams and rows, from the body's top
struct LoadWingPlan
{
	LoadHeadKind head;
	Int headHeight;				///< a head and its rule, to its first row
	Int gap;							///< after a team's last row
	LoadRowKind row;
	Int rowPitch;					///< one row's top to the next
	Int rowHeight;				///< what a row draws in: the pitch less the air under it
	Int used;							///< the wing's whole height
};

/** A wing holding teams teams of rows players in all, everyTeamAlone when each of them is one player:
	* a free-for-all (more than two teams of one) has no heads, more than four teams a rule each; a row
	* is a card while the body gives it LOAD_CARD_LEAST, else a line row of at most LOAD_LINE_MOST under
	* the smaller head; a card past LOAD_POSTER_LEAST is a poster. */
inline LoadWingPlan LoadScreen_planWing( Int teams, Int rows, Bool everyTeamAlone )
{
	teams = max( teams, 1 );
	rows = max( rows, 1 );
	const Int body = LOAD_BODY_BOTTOM - LOAD_BODY_TOP;
	const Bool freeForAll = teams > 2 && everyTeamAlone;
	const Bool crowded = teams > 4 && !freeForAll;
	LoadWingPlan plan;
	plan.head = freeForAll ? LOAD_HEAD_NONE : crowded ? LOAD_HEAD_RULE : LOAD_HEAD_CARD;
	plan.headHeight = freeForAll ? 0 : crowded ? 10 : 56;
	plan.gap = freeForAll ? 0 : crowded ? 4 : 12;
	Int room = body - plan.headHeight * teams - plan.gap * ( teams - 1 );
	const Bool cards = room / rows >= LOAD_CARD_LEAST;
	if( !cards && plan.head == LOAD_HEAD_CARD )
	{
		plan.head = LOAD_HEAD_LINE;
		plan.headHeight = 46;
		room = body - plan.headHeight * teams - plan.gap * ( teams - 1 );
	}
	plan.rowPitch = max( 1, cards ? room / rows : min( room / rows, LOAD_LINE_MOST ) );
	plan.row = !cards ? LOAD_ROW_LINE : plan.rowPitch > LOAD_POSTER_LEAST ? LOAD_ROW_POSTER : LOAD_ROW_CARD;
	plan.rowHeight = max( 1, plan.rowPitch - ( cards ? 8 : 2 ) );
	plan.used = plan.headHeight * teams + plan.rowPitch * rows + plan.gap * ( teams - 1 );
	return plan;
}

/// a card's lines from their top: the name, the army, the persona when the general has one, and the
/// last, a computer's personality (LOAD_PITCH_LINE), a human's load (LOAD_PITCH_BAR) or nothing (0)
inline Int LoadScreen_cardText( Bool persona, Int lastPitch )
{
	return LOAD_PITCH_NAME + LOAD_PITCH_LINE + ( persona ? LOAD_PITCH_LINE : 0 ) + lastPitch;
}

/// a card's portrait: as tall as the row less 8 above and below, at most LOAD_PORTRAIT_MOST
inline Int LoadScreen_cardPortrait( Int rowHeight )
{
	return max( 1, min( rowHeight - 16, LOAD_PORTRAIT_MOST ) );
}

/// a poster's portrait, over its text and 20 of air, inside the row's 18 and 18 of margin
inline Int LoadScreen_posterPortrait( Int width, Int rowHeight, Int text, Bool plainSide )
{
	Int side = min( width - 36, rowHeight - 16 - ( text + 20 ) );
	if( plainSide )
		side = min( side, LOAD_PLAIN_PORTRAIT_MOST );
	return max( 1, side );
}

/** Which wing each team stands in, the teams in their order: two teams face each other (and a lone
	* team starts on the left; the board runs it on into the right wing itself); more go whole, the
	* largest first, each to the wing with fewer rows, a head counting as one. */
inline std::vector< Int > LoadScreen_wingOfTeams( const std::vector< Int > &sizes )
{
	const Int count = (Int)sizes.size();
	std::vector< Int > wing( count, 0 );
	if( count <= 2 )
	{
		for( Int t = 0; t < count; t++ )
			wing[ t ] = t;
		return wing;
	}
	std::vector< Int > order( count );
	for( Int t = 0; t < count; t++ )
		order[ t ] = t;
	std::stable_sort( order.begin(), order.end(), [ &sizes ]( Int a, Int b ) { return sizes[ a ] > sizes[ b ]; } );
	Int rows[ 2 ] = { 0, 0 };
	for( Int each = 0; each < count; each++ )
	{
		const Int t = order[ each ];
		const Int side = rows[ 1 ] < rows[ 0 ] ? 1 : 0;
		wing[ t ] = side;
		rows[ side ] += sizes[ t ] + 1;
	}
	return wing;
}

/// the middle column, top to bottom
struct LoadMiddlePlan
{
	Int vsTop;						///< VS's box, 50 high; -1 with no versus
	IRegion2D map;				///< the preview in the map's shape, or the well
	Int nightsTop;				///< Apocalypse's nights panel; -1 without
	Int rulesTop;					///< the RULES head; -1 with no rules
	Int rulePitch;
	Int observersTop;			///< the OBSERVERS head; -1 with nobody watching
	Int bottom;						///< where the stack ends
};

/** The middle for a board: VS over the map in a versus; the map as large as the rest leaves, at most
	* LOAD_MAP_LARGEST either way, in its shape (aspect, width over height) or as a well the full width
	* (well: a hidden or generated map); the nights panel under a smaller well (nights); the rules at
	* LOAD_RULE_PITCH or less; the observers' line. */
inline LoadMiddlePlan LoadScreen_planMiddle( Bool versus, Real aspect, Bool well, Int rules, Bool observers, Bool nights )
{
	LoadMiddlePlan plan;
	Int y = LOAD_BODY_TOP;
	plan.vsTop = -1;
	if( versus )
	{
		plan.vsTop = y - 6;
		y += 60;
	}
	else
		y += 4;
	const Int width = LOAD_MIDDLE_RIGHT - LOAD_MIDDLE_LEFT;
	const Int rulesHeight = rules > 0 ? LOAD_SECTION_HEAD + rules * 30 : 0;
	Int room = LOAD_BODY_BOTTOM - y - ( rules > 0 ? 18 + rulesHeight : 0 ) - ( observers ? LOAD_OBSERVERS_ROOM : 0 );
	room = min( room, LOAD_MAP_LARGEST );
	if( nights )
		room = LOAD_NIGHTS_WELL;
	room = max( room, 1 );
	Int mapWidth = width, mapHeight = min( room, width );
	if( !well )
	{
		if( aspect <= 0.0f )
			aspect = 1.0f;
		mapHeight = REAL_TO_INT( width / aspect + 0.5f );
		if( mapHeight > room )
		{
			mapHeight = room;
			mapWidth = min( width, REAL_TO_INT( mapHeight * aspect + 0.5f ) );
		}
		mapWidth = max( mapWidth, 1 );
		mapHeight = max( mapHeight, 1 );
	}
	plan.map.lo.x = LOAD_MIDDLE_LEFT + ( width - mapWidth ) / 2;
	plan.map.lo.y = y;
	plan.map.hi.x = plan.map.lo.x + mapWidth;
	plan.map.hi.y = y + mapHeight;
	y += mapHeight;
	plan.nightsTop = -1;
	if( nights )
	{
		plan.nightsTop = y + 18;
		y = plan.nightsTop + LOAD_NIGHTS_HEIGHT;
	}
	plan.rulesTop = -1;
	plan.rulePitch = 0;
	if( rules > 0 )
	{
		plan.rulesTop = y + 18;
		const Int left = LOAD_BODY_BOTTOM - plan.rulesTop - ( observers ? LOAD_OBSERVERS_ROOM : 0 ) - LOAD_SECTION_HEAD;
		plan.rulePitch = max( 1, min( LOAD_RULE_PITCH, left / rules ) );
		y = plan.rulesTop + LOAD_SECTION_HEAD + rules * plan.rulePitch;
	}
	plan.observersTop = -1;
	if( observers )
	{
		plan.observersTop = y + 14;
		y = plan.observersTop + LOAD_SECTION_HEAD + 30;
	}
	plan.bottom = y;
	return plan;
}

/// the four phases' segments across total: each its share of the cycle, never under least, the day
/// giving up what the floor took
inline void LoadScreen_nightWidths( Int total, const Int seconds[ 4 ], Int least, Int widths[ 4 ] )
{
	Int cycle = 0;
	for( Int each = 0; each < 4; each++ )
		cycle += seconds[ each ];
	Int sum = 0;
	for( Int each = 0; each < 4; each++ )
	{
		widths[ each ] = max( least, cycle > 0 ? ( total * seconds[ each ] * 2 + cycle ) / ( cycle * 2 ) : 0 );
		sum += widths[ each ];
	}
	widths[ 0 ] -= sum - total;
}

/// game seconds as the wall clock passes them at the match's speed (percent of retail), rounded:
/// Apocalypse's day of 240 is 160 at 150
inline Int LoadScreen_wallSeconds( Int gameSeconds, Int speedPercent )
{
	if( speedPercent <= 0 )
		return gameSeconds;
	return ( gameSeconds * 200 + speedPercent ) / ( speedPercent * 2 );
}

/// a map transfer's rows in one of its two columns, under the heads
inline Int LoadScreen_transferRow( Int rows )
{
	const Int top = LOAD_BODY_TOP + 4 + LOAD_SECTION_HEAD;
	return max( 1, min( LOAD_TRANSFER_ROW_MOST, ( LOAD_BODY_BOTTOM - top ) / max( rows, 1 ) ) );
}

/** A mission's place in its campaign, 1 for the first: its index in the chain the campaign plays,
	* FirstMission and each NextMission in turn (chain, count names), which is not the number in its
	* name (GEN_GLA skips Mission03); 0 when it is not on the chain. */
inline Int LoadScreen_missionPlace( const char *const chain[], Int count, const char *mission )
{
	for( Int each = 0; each < count; each++ )
	{
		if( chain[ each ] && mission && strcmp( chain[ each ], mission ) == 0 )
			return each + 1;
	}
	return 0;
}

// The versus showcase (kanban 1142) ////////////////////////////////////////////////////////////////
/* A match board's teams stand on one fixed hillside, LSScene, each player as his general's signature
	 vehicle, the teams in turn.  The rows and the camera rule are the approved proof's, ported line for
	 line from C:\zhr-proofs\2026-12-14\loadscreen-3d\natural2: placement.py (where unit i of a team of n
	 stands) and render_natural.py's fit_camera (one rig whose pitch and dolly follow the deepest row used).
	 Scene coordinates are the art's: game units, Z up, the hero's spot at the origin, +X screen right, the
	 hill rising toward +Y away from a camera at -Y.  W3D vehicles face +X in model space. */

const Int LOAD_SHOWCASE_ROWS = 5;
const Int LOAD_SHOWCASE_CAPS[ LOAD_SHOWCASE_ROWS ] = { 1, 4, 6, 7, 13 };	///< the mound, then four tiers: 31 a stage
const Int LOAD_SHOWCASE_MOST = 31;
const Real LOAD_SHOWCASE_ARC_Y = -120.0f;			///< the rows' common centre, on the axis behind the camera's side
const Real LOAD_SHOWCASE_ROW1_RADIUS = 160.0f;	///< row 1's mid radius from that centre
const Real LOAD_SHOWCASE_ROW_DEPTH = 46.0f;			///< front to back of one tier
const Real LOAD_SHOWCASE_RISE = 12.0f;					///< each tier this much higher than the one in front
const Real LOAD_SHOWCASE_MOUND = 4.0f;					///< the hero's mound, nominal height
const Real LOAD_SHOWCASE_GAP = 2.0f;						///< between neighbours along a row
const Real LOAD_SHOWCASE_HERO_GAP = 30.0f;			///< row 1's hole behind the hero (arc length)
const Real LOAD_SHOWCASE_HALF_ANGLE = 0.66f;		///< every tier spans this either side of the axis (radians)
const Real LOAD_SHOWCASE_PITCH[ LOAD_SHOWCASE_ROWS ] = { 11.0f, 13.0f, 19.0f, 22.0f, 25.0f };	///< degrees down, by the deepest row
const Real LOAD_SHOWCASE_HORIZON = 0.80f;				///< where the horizon sits in the board, 0 its foot
const Real LOAD_SHOWCASE_TAN_HALF_X = 0.46630766f;	///< tan 25 degrees: the game's 50 degree field across the board
const Real LOAD_SHOWCASE_ASPECT = 1080.0f / 1920.0f;
const Real LOAD_SHOWCASE_HEAD = 36.0f;					///< every unit framed as if as tall as an Emperor,
const Real LOAD_SHOWCASE_HEADS = 2.0f;					///< but no more than this many times the team's tallest,
const Real LOAD_SHOWCASE_HEAD_LEAST = 26.0f;		///< nor less than this: from nearer the ground is all there is to see
/// the band the units are fitted into, fractions of the board from its left and its foot: over the foot's
/// glass (y 884 on) with room for the hero's plate, kept LOAD_SHOWCASE_DRIFT_MARGIN in from the proof's
/// 0.06, 0.94, 0.25, 0.70 so the camera's drift never pushes a unit out of it
const Real LOAD_SHOWCASE_DRIFT_MARGIN = 0.02f;
const Real LOAD_SHOWCASE_BAND_LEFT = 0.06f + LOAD_SHOWCASE_DRIFT_MARGIN;
const Real LOAD_SHOWCASE_BAND_RIGHT = 0.94f - LOAD_SHOWCASE_DRIFT_MARGIN;
const Real LOAD_SHOWCASE_BAND_FOOT = 0.25f + LOAD_SHOWCASE_DRIFT_MARGIN;
const Real LOAD_SHOWCASE_BAND_TOP = 0.70f - LOAD_SHOWCASE_DRIFT_MARGIN;
/// the team cycle on the showcase's clock: each team held, then black and back
const UnsignedInt LOAD_SHOWCASE_HOLD_MS = 5000;
const UnsignedInt LOAD_SHOWCASE_FADE_MS = 400;
/// a team with units on the ground and in the air instead: the hill, the way up through a cloud, the sky
const UnsignedInt LOAD_SHOWCASE_GROUND_MS = 2600;
const UnsignedInt LOAD_SHOWCASE_RISE_MS = 1400;
const UnsignedInt LOAD_SHOWCASE_AIR_MS = 3000;
const UnsignedInt LOAD_SHOWCASE_PLATE_FADE_MS = 200;		///< its plates go with the hill and come with the sky
/// the match starts only once every team has stood this long in the light (the owner, 2026-12-14)
const UnsignedInt LOAD_SHOWCASE_LEAST_MS = 3000;
const UnsignedInt LOAD_SHOWCASE_AIR_LEAST_MS = 2000;		///< and a team in both halves this long in the second
/// the showcase's clock moves at most this much a picture, so a picture the load held back resumes the
/// drift and the fades where they stopped instead of jumping past what was not drawn
const UnsignedInt LOAD_SHOWCASE_STEP_MOST_MS = 50;
/// the load bar fills toward the percent reported at most this fast, so a step that jumps is still seen
const Real LOAD_BAR_PERCENT_PER_SECOND = 40.0f;

/// the load bar's shown percent ms after it showed shown, filling toward target (never back down)
inline Real LoadBar_fill( Real shown, Int target, UnsignedInt ms )
{
	const Real goal = (Real)min( max( target, 0 ), 100 );
	if( shown >= goal )
		return shown;
	return min( goal, shown + LOAD_BAR_PERCENT_PER_SECOND * (Real)ms / 1000.0f );
}

/// a board not drawn for this long has nobody before it: a minimised window, an interface a film hides
const UnsignedInt LOAD_UNSEEN_MS = 1000;

/// nothing moves on a board that is not drawn, so a wait for it to finish would never end
inline Bool LoadBoard_unseen( UnsignedInt lastDrawn, UnsignedInt now )
{
	return now - lastDrawn > LOAD_UNSEEN_MS;
}
/// name plates: kept between the header's glass and the foot's (board pixels)
const Int LOAD_SHOWCASE_CLEAR_TOP = 140;
const Int LOAD_SHOWCASE_CLEAR_BOTTOM = 878;
const Int LOAD_SHOWCASE_NAMED_MOST = 8;					///< past this many on a stage only rows 0 and 1 are named

/// how many of a team of count stand on each row: each row full before the next starts
inline void LoadShowcase_rowsFor( Int count, Int rows[ LOAD_SHOWCASE_ROWS ] )
{
	count = min( max( count, 0 ), LOAD_SHOWCASE_MOST );
	for( Int r = 0; r < LOAD_SHOWCASE_ROWS; r++ )
	{
		rows[ r ] = min( LOAD_SHOWCASE_CAPS[ r ], count );
		count -= rows[ r ];
	}
}

/** The arc offsets (from the axis, along the row) of a row's units in fill order, given each one's width
	* across: the row's first at the middle, the rest alternating left, right, outward (u4 u2 u0 u1 u3),
	* neighbours their widths plus LOAD_SHOWCASE_GAP apart; row 1 parts round the hero's hole. */
inline void LoadShowcase_rowLayout( Int row, const Real *widths, Int count, Real *out )
{
	std::vector< Int > left, right;
	for( Int u = 0; u < count; u += 2 )
		left.insert( left.begin(), u );		// u4 u2 u0
	for( Int u = 1; u < count; u += 2 )
		right.push_back( u );								// u1 u3
	if( row == 1 )
	{
		Real x = -LOAD_SHOWCASE_HERO_GAP / 2;
		for( Int k = (Int)left.size() - 1; k >= 0; k-- )		// inner first, outward
		{
			out[ left[ k ] ] = x - widths[ left[ k ] ] / 2;
			x -= widths[ left[ k ] ] + LOAD_SHOWCASE_GAP;
		}
		x = LOAD_SHOWCASE_HERO_GAP / 2;
		for( size_t k = 0; k < right.size(); k++ )
		{
			out[ right[ k ] ] = x + widths[ right[ k ] ] / 2;
			x += widths[ right[ k ] ] + LOAD_SHOWCASE_GAP;
		}
		return;
	}
	Real total = LOAD_SHOWCASE_GAP * (Real)( count - 1 );
	for( Int u = 0; u < count; u++ )
		total += widths[ u ];
	Real x = -total / 2;
	left.insert( left.end(), right.begin(), right.end() );
	for( size_t k = 0; k < left.size(); k++ )
	{
		out[ left[ k ] ] = x + widths[ left[ k ] ] / 2;
		x += widths[ left[ k ] ] + LOAD_SHOWCASE_GAP;
	}
}

/// a unit's visible box in its own model space: along is X (its length, W3D faces +X), across is Y
struct LoadShowcaseFootprint
{
	Real alongLo, alongHi, acrossLo, acrossHi;
};

/// where a unit stands: its row, the model origin (z the tier's nominal height; the ground decides) and
/// its turn about Z, the model's +X toward the rows' centre
struct LoadShowcaseSpot
{
	Int row;
	Real x, y, z, yaw;
};

/** Every unit of a team (its first player the hero) on the hill: rows filled in order, each unit centred on
	* its own footprint at its row's mid radius, facing the arc centre (the hero faces -Y, the camera). */
inline std::vector< LoadShowcaseSpot > LoadShowcase_place( const std::vector< LoadShowcaseFootprint > &units )
{
	std::vector< LoadShowcaseSpot > out;
	Int rows[ LOAD_SHOWCASE_ROWS ];
	LoadShowcase_rowsFor( (Int)units.size(), rows );
	Int first = 0;
	for( Int r = 0; r < LOAD_SHOWCASE_ROWS && rows[ r ] > 0; r++ )
	{
		std::vector< Real > widths( rows[ r ] ), offsets( rows[ r ] );
		for( Int k = 0; k < rows[ r ]; k++ )
			widths[ k ] = units[ first + k ].acrossHi - units[ first + k ].acrossLo;
		LoadShowcase_rowLayout( r, &widths[ 0 ], rows[ r ], &offsets[ 0 ] );
		const Real radius = r == 0 ? -LOAD_SHOWCASE_ARC_Y : LOAD_SHOWCASE_ROW1_RADIUS + ( r - 1 ) * LOAD_SHOWCASE_ROW_DEPTH;
		for( Int k = 0; k < rows[ r ]; k++ )
		{
			const LoadShowcaseFootprint &f = units[ first + k ];
			const Real cx = ( f.alongLo + f.alongHi ) / 2;
			const Real cy = ( f.acrossLo + f.acrossHi ) / 2;
			const Real theta = offsets[ k ] / radius;
			const Real sx = radius * sinf( theta );
			const Real sy = LOAD_SHOWCASE_ARC_Y + radius * cosf( theta );
			LoadShowcaseSpot spot;
			spot.row = r;
			spot.yaw = atan2f( -cosf( theta ), -sinf( theta ) );
			const Real c = cosf( spot.yaw ), s = sinf( spot.yaw );
			spot.x = sx - ( c * cx - s * cy );
			spot.y = sy - ( s * cx + c * cy );
			spot.z = r == 0 ? LOAD_SHOWCASE_MOUND : LOAD_SHOWCASE_MOUND + LOAD_SHOWCASE_RISE * r;
			out.push_back( spot );
		}
		first += rows[ r ];
	}
	return out;
}

/** The showcase's camera on the 1920x1080 board: aimed down +Y at pitch degrees, its view window shifted so
	* the horizon sits at LOAD_SHOWCASE_HORIZON with sky above.  The view plane (at distance one) spans
	* -tanHalfX..tanHalfX across and centreY -+ tanHalfY up. */
struct LoadShowcaseCamera
{
	Real pitch;										///< radians down
	Real eye[ 3 ];
	Real tanHalfX, tanHalfY, centreY;
};

inline LoadShowcaseCamera LoadShowcase_camera( Real pitchDegrees )
{
	LoadShowcaseCamera camera;
	camera.pitch = pitchDegrees * 3.14159265f / 180.0f;
	camera.eye[ 0 ] = camera.eye[ 1 ] = camera.eye[ 2 ] = 0.0f;
	camera.tanHalfX = LOAD_SHOWCASE_TAN_HALF_X;
	camera.tanHalfY = LOAD_SHOWCASE_TAN_HALF_X * LOAD_SHOWCASE_ASPECT;
	camera.centreY = tanf( camera.pitch ) - ( LOAD_SHOWCASE_HORIZON - 0.5f ) * 2.0f * camera.tanHalfY;
	return camera;
}

/** A scene point on the board: across from its left and up from its foot as fractions, and its depth along
	* the view (FALSE behind the eye). */
inline Bool LoadShowcase_project( const LoadShowcaseCamera &camera, const Real point[ 3 ], Real *across, Real *up )
{
	const Real s = sinf( camera.pitch ), c = cosf( camera.pitch );
	const Real dx = point[ 0 ] - camera.eye[ 0 ], dy = point[ 1 ] - camera.eye[ 1 ], dz = point[ 2 ] - camera.eye[ 2 ];
	const Real depth = dy * c - dz * s;			// along (0, cos, -sin)
	const Real high = dy * s + dz * c;			// along (0, sin, cos)
	if( depth <= 0.0f )
		return FALSE;
	*across = 0.5f + dx / ( depth * 2.0f * camera.tanHalfX );
	*up = 0.5f + ( high / depth - camera.centreY ) / ( 2.0f * camera.tanHalfY );
	return TRUE;
}

/** fit_camera: from the points' middle, dolly back until every point lies across the band and they span no
	* more than its height, then slide along the camera's up so their middle sits in the band's; sixteen
	* rounds, since the dolly that follows moves the picture too.  points are x, y, z triples. */
inline LoadShowcaseCamera LoadShowcase_fit( const std::vector< Real > &points, Real pitchDegrees )
{
	LoadShowcaseCamera camera = LoadShowcase_camera( pitchDegrees );
	const Int count = (Int)points.size() / 3;
	if( count == 0 )
		return camera;
	const Real fwd[ 3 ] = { 0.0f, cosf( camera.pitch ), -sinf( camera.pitch ) };
	const Real upAxis[ 3 ] = { 0.0f, sinf( camera.pitch ), cosf( camera.pitch ) };
	Real target[ 3 ] = { 0.0f, 0.0f, 0.0f };
	for( Int i = 0; i < count; i++ )
	{
		target[ 1 ] += points[ i * 3 + 1 ] / count;
		target[ 2 ] += points[ i * 3 + 2 ] / count;
	}
	Real hi = 4000.0f;
	for( Int round = 0; round < 16; round++ )
	{
		Real lo = 10.0f;
		hi = 4000.0f;
		for( Int step = 0; step < 40; step++ )
		{
			const Real distance = ( lo + hi ) / 2;
			for( Int a = 0; a < 3; a++ )
				camera.eye[ a ] = target[ a ] - fwd[ a ] * distance;
			Real minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
			Bool front = TRUE;
			for( Int i = 0; i < count && front; i++ )
			{
				Real x, y;
				front = LoadShowcase_project( camera, &points[ i * 3 ], &x, &y );
				minX = min( minX, x );
				maxX = max( maxX, x );
				minY = min( minY, y );
				maxY = max( maxY, y );
			}
			const Bool fits = front && minX >= LOAD_SHOWCASE_BAND_LEFT && maxX <= LOAD_SHOWCASE_BAND_RIGHT
				&& maxY - minY <= LOAD_SHOWCASE_BAND_TOP - LOAD_SHOWCASE_BAND_FOOT;
			if( fits )
				hi = distance;
			else
				lo = distance;
		}
		for( Int a = 0; a < 3; a++ )
			camera.eye[ a ] = target[ a ] - fwd[ a ] * hi;
		Real minY = 1e9f, maxY = -1e9f;
		for( Int i = 0; i < count; i++ )
		{
			Real x, y;
			if( LoadShowcase_project( camera, &points[ i * 3 ], &x, &y ) )
			{
				minY = min( minY, y );
				maxY = max( maxY, y );
			}
		}
		const Real middle = ( minY + maxY ) / 2;
		const Real want = ( LOAD_SHOWCASE_BAND_FOOT + LOAD_SHOWCASE_BAND_TOP ) / 2;
		const Real height = 2.0f * hi * camera.tanHalfY;		// the frame's height in world units at that depth
		for( Int a = 0; a < 3; a++ )
			target[ a ] += upAxis[ a ] * ( middle - want ) * height * 0.6f;		// damped
	}
	for( Int a = 0; a < 3; a++ )
		camera.eye[ a ] = target[ a ] - fwd[ a ] * hi;
	return camera;
}

/** The camera's handheld drift at seconds on the wall clock: a few units of sway and a fraction of a degree
	* of yaw and pitch, each a sum of slow sines at unrelated periods, so the hill reads as live.  Never more
	* than LOAD_SHOWCASE_DRIFT_UNITS each way or LOAD_SHOWCASE_DRIFT_TURN radians; the band's margin holds it. */
const Real LOAD_SHOWCASE_DRIFT_UNITS = 3.0f;
const Real LOAD_SHOWCASE_DRIFT_TURN = 0.006f;		///< about a third of a degree
struct LoadShowcaseDrift
{
	Real x, y, z, yaw, pitch;
};
inline LoadShowcaseDrift LoadShowcase_drift( Real seconds )
{
	// three sines a channel, weights summing to one, periods between 5 and 19 s that share no ratio
	struct Wave { Real period, weight, phase; };
	static const Wave waves[ 5 ][ 3 ] =
	{
		{ { 7.3f, 0.5f, 0.0f }, { 11.9f, 0.3f, 1.7f }, { 5.1f, 0.2f, 4.1f } },
		{ { 9.7f, 0.5f, 2.3f }, { 13.1f, 0.3f, 0.4f }, { 6.7f, 0.2f, 5.3f } },
		{ { 8.9f, 0.5f, 3.1f }, { 17.3f, 0.3f, 2.9f }, { 5.9f, 0.2f, 0.9f } },
		{ { 10.3f, 0.5f, 1.1f }, { 18.7f, 0.3f, 3.7f }, { 7.9f, 0.2f, 2.2f } },
		{ { 12.7f, 0.5f, 4.4f }, { 15.1f, 0.3f, 1.3f }, { 6.1f, 0.2f, 3.3f } },
	};
	Real value[ 5 ];
	for( Int channel = 0; channel < 5; channel++ )
	{
		value[ channel ] = 0.0f;
		for( Int k = 0; k < 3; k++ )
		{
			const Wave &w = waves[ channel ][ k ];
			value[ channel ] += w.weight * sinf( 6.2831853f * seconds / w.period + w.phase );
		}
	}
	LoadShowcaseDrift drift;
	drift.x = value[ 0 ] * LOAD_SHOWCASE_DRIFT_UNITS;
	drift.y = value[ 1 ] * LOAD_SHOWCASE_DRIFT_UNITS;
	drift.z = value[ 2 ] * LOAD_SHOWCASE_DRIFT_UNITS;
	drift.yaw = value[ 3 ] * LOAD_SHOWCASE_DRIFT_TURN;
	drift.pitch = value[ 4 ] * LOAD_SHOWCASE_DRIFT_TURN;
	return drift;
}

/** A turret on the hill looking for targets: it holds a bearing a few seconds, then swings to another, never
	* more than LOAD_SHOWCASE_SCAN_TURN either side of straight ahead.  The bearings, how long each is held and
	* where in its cycle a turret starts all come from its seed, so two turrets never swing together. */
const Real LOAD_SHOWCASE_SCAN_TURN = 0.35f;					///< about 20 degrees
const Real LOAD_SHOWCASE_SCAN_SWING = 0.9f;					///< seconds a swing takes, eased at both ends
const Real LOAD_SHOWCASE_SCAN_HOLD_SHORTEST = 2.4f;	///< seconds a bearing is held, swing included
const Real LOAD_SHOWCASE_SCAN_HOLD_SPREAD = 1.4f;		///< and up to this much longer, by the seed
inline UnsignedInt LoadShowcase_scanHash( UnsignedInt value )
{
	value *= 0x9E3779B1u;
	value ^= value >> 15;
	value *= 0x85EBCA77u;
	value ^= value >> 13;
	return value;
}
inline Real LoadShowcase_scanUnit( UnsignedInt value )
{
	return (Real)( LoadShowcase_scanHash( value ) & 0xFFFF ) / 65535.0f;
}
inline Real LoadShowcase_scanBearing( Int seed, Int look )
{
	if( look < 0 )
		return 0.0f;
	return ( 2.0f * LoadShowcase_scanUnit( (UnsignedInt)seed * 7919u + (UnsignedInt)look * 104729u + 1u ) - 1.0f ) * LOAD_SHOWCASE_SCAN_TURN;
}
inline Real LoadShowcase_turretScan( Real seconds, Int seed )
{
	const Real hold = LOAD_SHOWCASE_SCAN_HOLD_SHORTEST + LOAD_SHOWCASE_SCAN_HOLD_SPREAD * LoadShowcase_scanUnit( (UnsignedInt)seed );
	const Real start = hold * LoadShowcase_scanUnit( (UnsignedInt)seed + 0x51ED27u );
	const Real t = max( seconds, 0.0f ) + start;
	const Int look = (Int)floorf( t / hold );
	const Real swing = min( ( t - look * hold ) / LOAD_SHOWCASE_SCAN_SWING, 1.0f );
	const Real eased = swing * swing * ( 3.0f - 2.0f * swing );
	const Real from = LoadShowcase_scanBearing( seed, look - 1 );
	return from + ( LoadShowcase_scanBearing( seed, look ) - from ) * eased;
}

/// where a stage's units are: on the hill, over the clouds, or some on each
struct LoadShowcaseHalves
{
	Bool ground, air;

	Bool isMixed( void ) const { return ground && air; }
	UnsignedInt hold( void ) const
	{
		return isMixed() ? LOAD_SHOWCASE_GROUND_MS + LOAD_SHOWCASE_RISE_MS + LOAD_SHOWCASE_AIR_MS : LOAD_SHOWCASE_HOLD_MS;
	}
	/// in the light before the match may start
	UnsignedInt least( void ) const
	{
		return isMixed() ? LOAD_SHOWCASE_GROUND_MS + LOAD_SHOWCASE_RISE_MS + LOAD_SHOWCASE_AIR_LEAST_MS : LOAD_SHOWCASE_LEAST_MS;
	}
	/// how far up the camera is that long into it: 0 on the hill, 1 over the clouds
	Real up( UnsignedInt into ) const
	{
		if( !isMixed() )
			return air ? 1.0f : 0.0f;
		return into <= LOAD_SHOWCASE_GROUND_MS ? 0.0f : min( (Real)( into - LOAD_SHOWCASE_GROUND_MS ) / LOAD_SHOWCASE_RISE_MS, 1.0f );
	}
	/// how much of the name plates shows then: none on the way up
	Real plates( UnsignedInt into ) const
	{
		const UnsignedInt airFrom = LOAD_SHOWCASE_GROUND_MS + LOAD_SHOWCASE_RISE_MS;
		if( !isMixed() || into <= LOAD_SHOWCASE_GROUND_MS )
			return 1.0f;
		if( into < airFrom )
			return max( 1.0f - (Real)( into - LOAD_SHOWCASE_GROUND_MS ) / LOAD_SHOWCASE_PLATE_FADE_MS, 0.0f );
		return min( (Real)( into - airFrom ) / LOAD_SHOWCASE_PLATE_FADE_MS, 1.0f );
	}
};

/// from up past this the sky is drawn instead of the hill, in the thick of the cloud between them
const Real LOAD_SHOWCASE_IN_CLOUD = 0.5f;

/// one round through every stage
inline UnsignedInt LoadShowcase_cycle( const std::vector< LoadShowcaseHalves > &stages )
{
	UnsignedInt cycle = 0;
	for( size_t each = 0; each < stages.size(); each++ )
		cycle += stages[ each ].hold() + LOAD_SHOWCASE_FADE_MS;
	return cycle;
}

/** Which stage shows at elapsed milliseconds of a cycle through the teams, how far into it that is, and how
	* black it is (0 none, 1 all): each held as long as its halves need, half the fade going out at its end and
	* half coming in at the next one's start; the very first comes in with no fade.  A single team stands still,
	* but for one in both halves, which goes back to the ground through black.  A late draw lands on the right
	* state. */
inline Int LoadShowcase_stage( UnsignedInt elapsed, const std::vector< LoadShowcaseHalves > &stages, Real *black, UnsignedInt *into )
{
	*black = 0.0f;
	*into = elapsed;
	if( stages.empty() || ( stages.size() == 1 && !stages[ 0 ].isMixed() ) )
		return 0;
	UnsignedInt left = elapsed % LoadShowcase_cycle( stages );
	const Bool isFirst = left == elapsed;
	size_t stage = 0;
	while( left >= stages[ stage ].hold() + LOAD_SHOWCASE_FADE_MS )
		left -= stages[ stage++ ].hold() + LOAD_SHOWCASE_FADE_MS;
	const UnsignedInt period = stages[ stage ].hold() + LOAD_SHOWCASE_FADE_MS;
	const UnsignedInt half = LOAD_SHOWCASE_FADE_MS / 2;
	if( left < half && !( isFirst && stage == 0 ) )
		*black = 1.0f - (Real)left / (Real)half;
	else if( left >= period - half )
		*black = (Real)( left - ( period - half ) ) / (Real)half;
	*into = left > half ? left - half : 0;
	return (Int)stage;
}

const Real LOAD_FORMATION_ROW_BEHIND = 60.0f;		///< each row of aircraft farther off than the one before it,
const Real LOAD_FORMATION_ROW_OVER = 30.0f;			///< and higher, so that its own show over them
const Real LOAD_FORMATION_ROOM = 1.15f;					///< of its width each has beside the others
const Real LOAD_FORMATION_LOOSE = 7.0f;					///< and strays this far from its place, along and up

/** A team's aircraft in their loose formation, a middle for each: the hill's rows, the first seat's in front
	* alone, the rest behind and over it, right and left of it by turns.  widths are theirs across the picture. */
inline std::vector< LoadShowcaseSpot > LoadShowcase_fly( const std::vector< Real > &widths )
{
	std::vector< LoadShowcaseSpot > out;
	Int rows[ LOAD_SHOWCASE_ROWS ];
	LoadShowcase_rowsFor( (Int)widths.size(), rows );
	for( Int row = 0; row < LOAD_SHOWCASE_ROWS && rows[ row ] > 0; row++ )
	{
		std::vector< Real > room, offsets( rows[ row ] );
		for( Int each = 0; each < rows[ row ]; each++ )
			room.push_back( widths[ out.size() + each ] * LOAD_FORMATION_ROOM );
		LoadShowcase_rowLayout( row, &room[ 0 ], rows[ row ], &offsets[ 0 ] );
		for( Int each = 0; each < rows[ row ]; each++ )
		{
			const Real stray = row == 0 ? 0.0f : LOAD_FORMATION_LOOSE;
			const UnsignedInt seat = (UnsignedInt)out.size();
			LoadShowcaseSpot spot;
			spot.row = row;
			spot.x = offsets[ each ];
			spot.y = row * LOAD_FORMATION_ROW_BEHIND + stray * ( 2.0f * LoadShowcase_scanUnit( 2 * seat ) - 1.0f );
			spot.z = row * LOAD_FORMATION_ROW_OVER + stray * ( 2.0f * LoadShowcase_scanUnit( 2 * seat + 1 ) - 1.0f );
			spot.yaw = 0.0f;
			out.push_back( spot );
		}
	}
	return out;
}

/// a box on the board: left, top, right, bottom in 1080 pixels
struct LoadShowcaseBox
{
	Real left, top, right, bottom;
};

inline Bool LoadShowcase_overlaps( const LoadShowcaseBox &a, const LoadShowcaseBox &b )
{
	return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

/** A name plate of width by height under unit self's feet (round 4 of the proof): just under the hull's
	* lowest edge, sliding outward (away from the board's middle) and down until it clears every other unit's
	* box and every plate already down; a unit on the back row may hang it over its head instead.  FALSE when
	* no spot clears. */
inline Bool LoadShowcase_plate( Real feetX, Real feetY, Int self, const std::vector< LoadShowcaseBox > &units, Bool backRow,
	Real width, Real height, const std::vector< LoadShowcaseBox > &taken, LoadShowcaseBox *plate )
{
	const LoadShowcaseBox &own = units[ self ];
	const Real y = max( feetY, own.bottom - 4.0f );
	const Real away = feetX >= 960.0f ? 1.0f : -1.0f;
	std::vector< Real > tops;
	for( Int drop = 0; drop <= 64; drop += 16 )
		tops.push_back( y + 4.0f + drop );
	if( backRow )
	{
		tops.push_back( own.top - 6.0f - height );
		tops.push_back( own.top - 6.0f - height - 34.0f );
	}
	for( size_t t = 0; t < tops.size(); t++ )
	{
		for( Int dx = 0; dx <= 60; dx += 20 )
		{
			LoadShowcaseBox b;
			b.left = feetX + away * dx - width / 2;
			b.right = b.left + width;
			b.top = tops[ t ];
			b.bottom = b.top + height;
			if( b.bottom >= LOAD_SHOWCASE_CLEAR_BOTTOM || b.top <= LOAD_SHOWCASE_CLEAR_TOP || b.left <= LOAD_LEFT || b.right >= LOAD_RIGHT )
				continue;
			Bool clear = TRUE;
			for( size_t u = 0; u < units.size() && clear; u++ )
				clear = (Int)u == self || !LoadShowcase_overlaps( b, units[ u ] );
			for( size_t p = 0; p < taken.size() && clear; p++ )
				clear = !LoadShowcase_overlaps( b, taken[ p ] );
			if( clear )
			{
				*plate = b;
				return TRUE;
			}
		}
	}
	return FALSE;
}

/** A general's signature vehicle on the showcase, keyed by his PlayerTemplate's name (code, not INI, so
	* the INI checksum never sees it): a plain side's main tank, and a random or unknown side the American
	* one. */
inline const char *LoadShowcase_signatureUnit( const char *side )
{
	static const char *const table[][ 2 ] =
	{
		{ "FactionAmerica", "AmericaTankCrusader" },
		{ "FactionAmericaLaserGeneral", "Lazr_AmericaTankCrusader" },
		{ "FactionAmericaSuperWeaponGeneral", "SupW_AmericaTankPaladin" },
		{ "FactionAmericaAirForceGeneral", "AirF_AmericaTankAvenger" },
		{ "FactionChina", "ChinaTankBattleMaster" },
		{ "FactionChinaTankGeneral", "Tank_ChinaTankEmperor" },
		{ "FactionChinaNukeGeneral", "Nuke_ChinaTankOverlord" },
		{ "FactionChinaInfantryGeneral", "Infa_ChinaTankGattling" },
		{ "FactionGLA", "GLATankScorpion" },
		{ "FactionGLAToxinGeneral", "Chem_GLAVehicleToxinTruck" },
		{ "FactionGLADemolitionGeneral", "Demo_GLAVehicleBombTruck" },
		{ "FactionGLAStealthGeneral", "Slth_GLAVehicleRocketBuggy" },
	};
	for( size_t each = 0; side && each < sizeof( table ) / sizeof( table[ 0 ] ); each++ )
	{
		if( strcmp( table[ each ][ 0 ], side ) == 0 )
			return table[ each ][ 1 ];
	}
	return "AmericaTankCrusader";
}

#endif // _LOADSCREENLAYOUT_H_
