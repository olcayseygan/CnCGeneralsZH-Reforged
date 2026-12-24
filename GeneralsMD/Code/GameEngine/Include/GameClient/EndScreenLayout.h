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

// FILE: EndScreenLayout.h ////////////////////////////////////////////////////////////////////////
//
// The end-of-match screens in the menu language (MENU-REDESIGN.md package 13, the design in
// experiments/proofs/2026-11-24/spirit/c-bridge/README-end3.md): the rects of frame A's header, the
// two wings, the foot and the key row, how the Summary's rows are cut for 2 to 32 players, the
// standings' columns, and the build order's folded time axis.  Pure, on the 1920x1080 board, so a test
// walks every team split through them; ScoreScreenGraphs.cpp, ScoreScreen.cpp and
// DirectStrikeEndScreen.cpp draw them.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ENDSCREENLAYOUT_H_
#define _ENDSCREENLAYOUT_H_

#include "Lib/BaseType.h"
#include "GameClient/TouchUI.h"

#include <algorithm>
#include <vector>

namespace EndScreen
{
	// frame A's panel and the header, every number at 1080
	const Int PANEL_LEFT = 32;
	const Int PANEL_TOP = 28;
	const Int PANEL_RIGHT = 1888;
	const Int PANEL_BOTTOM = 1052;
	const Int INSET_LEFT = 60;
	const Int INSET_RIGHT = 1860;
	const Int TITLE_TOP = 46;
	const Int TITLE_BOTTOM = 94;
	const Int TABS_TOP = 50;
	const Int TAB_WIDTH = 156;
	const Int TAB_HEIGHT = 38;
	const Int TAB_GAP = 8;
	const Int FACTS_TOP = 98;
	const Int FACTS_BOTTOM = 120;
	const Int RULE_Y = 130;						///< the lit 2 px FRAME rule
	const Int SHARE_TOP = 133;				///< the share line under it, 2 px
	const Int SHARE_BOTTOM = 135;
	const Int CONTENT_TOP = 146;

	// the two wings of the Summary and the build order at more than sixteen
	const Int WING_LEFT_X0 = 60;
	const Int WING_LEFT_X1 = 932;
	const Int WING_RIGHT_X0 = 988;
	const Int WING_RIGHT_X1 = 1860;

	// the foot and the keys on its last line, where the menu language keeps its key row
	const Int FOOT_GAP = 8;
	const Int FOOT_LINE = 132;
	const Int FOOT_WIDE = 260;
	const Int FOOT_PAD = 12;					///< the foot's content under its rule
	const Int FOOT_BOTTOM = 1036;			///< and its foot
	const Int PAGE_FOOT_RULE = 962;		///< Graphs and Build order: the faint rule over the key row
	const Int KEYS_TOP = 976;
	const Int KEYS_BOTTOM = 1028;
	const Int KEY_PRIMARY = 300;
	const Int KEY_SECONDARY = 150;
	const Int KEY_SECONDARY_ROOMY = 210;	///< three keys or fewer: "SAVE REPLAY" and "TEKRARI KAYDET" whole in the bold 20
	const Int KEYS_ROOMY_MOST = 3;
	const Int KEY_SECONDARY_FOUR = 174;		///< four keys: "QUICK MATCH" whole after a match against the computer
	const Int KEYS_MOST = 5;					///< Continue, the way out, Ladder or Quick Match, Save Replay, Chat
	const Int KEY_GAP = 16;

	// the Summary's heads and rows
	const Int TEAM_HEAD = 98;					///< two teams: bar, name, verdict, score, column heads, rule
	const Int WING_HEAD = 46;					///< several teams or a free for all: PLACES a-b and the heads
	const Int TOTALS = 36;						///< two teams of more than one: the TOTAL line
	const Int LINE_ROW_MAX = 45;
	const Int BAND = 34;							///< a team's band over its line rows
	const Int BAND_TIGHT = 28;				///< when the lines would fall under LINE_ROW_TIGHT
	const Int LINE_ROW_TIGHT = 32;
	const Int CARD_ROWS_MOST = 4;			///< up to four a team stand as cards
	const Int WIDE_FOOT_MOST = 2;			///< up to two a team get the wide foot
	const Int DENSE_FROM = 16;				///< sixteen a wing and more narrow the columns

	// the Graphs page: the chips' row, the plot and the legend
	const Int CHIP_HEIGHT = 34;
	const Int PLOT_TOP = 200;
	const Int PLOT_BOTTOM = 924;
	const Int PLOT_LEGEND_GAP = 36;

	// the plot's event pictures: the hovered time's chip on the area's top edge, then up to EVENT_LEVELS
	// levels of pictures down to the plot, and for the second of two teams as many up from the time axis
	const Int TIME_CHIP_WIDTH = 76;
	const Int TIME_CHIP_HEIGHT = 26;
	const Int EVENTS_DROP = 34;				///< the first level under the area's top edge
	const Int EVENT_WIDTH = 38;
	const Int EVENT_HEIGHT = 29;
	const Int EVENT_GAP = 3;
	const Int EVENT_LEVELS = 3;
	const Int EVENTS_OVER_PLOT = 8;
	const Int EVENTS_RISE = 4;				///< the second team's first level over the time axis
	const Int EVENTS_UNDER_PLOT = 10;
	const Int AXIS_ROOM = 72;					///< the values left of the plot, wider where they need it

	// the crosshair's card and the legend's rows
	const Int CARD_ROW = 44;
	const Int CARD_WIDTH = 316;
	const Int LEAD_CARD_WIDTH = 380;
	const Int CARD_OFF_LINE = 22;			///< the card's clear room from the crosshair
	const Int LEGEND_ROW_MOST = 104;
	const Int LEGEND_HEAD = 44;
	const Int LEGEND_FIGURE = 36;			///< a team's army value and its income under its head, on LEAD

	// the build order: the axis's labels over the tracks, the name block and the pictures
	const Int TRACKS_TOP = 206;
	const Int TRACKS_BOTTOM = 940;
	const Int NAME_BLOCK = 260;
	const Int NAME_BLOCK_TIGHT = 190;		///< two wings at more than sixteen
	const Int BUILD_PICTURE_MOST = 64;
	const Int BUILD_LANES_MOST = 5;
	const Int FOLD_PX = 34;

	/// what the Summary's rows are
	enum RowKind
	{
		ROWS_CARD,				///< one to four a team, two teams (or one): picture, name, army chart, figures
		ROWS_LINE,				///< five to sixteen a team, two teams: a stripe, the name, the figures
		ROWS_BANDED,			///< several teams: a band per team of two or more over its line rows
		ROWS_PLACES				///< a free for all: a line per player with his place
	};

	struct SummaryPlan
	{
		RowKind kind;
		Int foot;									///< FOOT_LINE or FOOT_WIDE
		Int head;									///< TEAM_HEAD or WING_HEAD
		Bool totals;							///< the TOTAL line under each team
		Bool single;							///< one team alone: its wing runs the whole width
		Int rowHeight;
		Int bandHeight;						///< ROWS_BANDED only
		std::vector< Int > wing;	///< per team in standings order: 0 the left wing, 1 the right
		Int rows[ 2 ];						///< rows in each wing (a band not counted)
		Int bands[ 2 ];						///< bands in each wing
	};

	/// where the foot starts for a foot that tall
	inline Int footTop( Int foot )
	{
		return PANEL_BOTTOM - FOOT_GAP - foot;
	}

	/// a ROWS_BANDED team's band: only a team of two or more; a player alone is his own team's line
	inline Bool bandedHasBand( Int teamSize )
	{
		return teamSize >= 2;
	}

	/** The Summary for teams of these sizes in standings order.  A row is whatever the content area
		* divided by the rows gives, line rows capped at LINE_ROW_MAX: nothing is left to a grid.  Two
		* teams stand one a wing; several teams are cut into the wings where the taller wing comes out
		* shortest, standings order kept; a free for all puts the first half of the places on the left. */
	inline SummaryPlan summaryPlan( const std::vector< Int > &teamSizes, Bool freeForAll )
	{
		SummaryPlan plan;
		plan.kind = ROWS_LINE;
		plan.foot = FOOT_LINE;
		plan.head = WING_HEAD;
		plan.totals = FALSE;
		plan.single = FALSE;
		plan.rowHeight = LINE_ROW_MAX;
		plan.bandHeight = 0;
		plan.rows[ 0 ] = plan.rows[ 1 ] = 0;
		plan.bands[ 0 ] = plan.bands[ 1 ] = 0;
		const Int teams = (Int)teamSizes.size();
		plan.wing.assign( teams, 0 );
		if( teams == 0 )
			return plan;

		Int biggest = 0;
		for( Int t = 0; t < teams; t++ )
			biggest = max( biggest, teamSizes[ t ] );

		if( freeForAll )
		{
			plan.kind = ROWS_PLACES;
			const Int left = ( teams + 1 ) / 2;
			for( Int t = 0; t < teams; t++ )
			{
				plan.wing[ t ] = t < left ? 0 : 1;
				plan.rows[ plan.wing[ t ] ] += teamSizes[ t ];
			}
			const Int room = footTop( plan.foot ) - CONTENT_TOP - plan.head;
			plan.rowHeight = min( LINE_ROW_MAX, room / max( max( plan.rows[ 0 ], plan.rows[ 1 ] ), 1 ) );
			return plan;
		}

		if( teams <= 2 )
		{
			plan.single = teams == 1;
			plan.kind = biggest <= CARD_ROWS_MOST ? ROWS_CARD : ROWS_LINE;
			plan.foot = biggest <= WIDE_FOOT_MOST ? FOOT_WIDE : FOOT_LINE;
			plan.head = TEAM_HEAD;
			plan.totals = biggest > 1;
			for( Int t = 0; t < teams; t++ )
			{
				plan.wing[ t ] = t;
				plan.rows[ t ] = teamSizes[ t ];
			}
			const Int room = footTop( plan.foot ) - CONTENT_TOP - plan.head - ( plan.totals ? TOTALS : 0 );
			plan.rowHeight = room / max( biggest, 1 );
			if( plan.kind == ROWS_LINE )
				plan.rowHeight = min( plan.rowHeight, LINE_ROW_MAX );
			return plan;
		}

		// several teams: a team costs its players and its band; the cut leaves the taller wing shortest
		plan.kind = ROWS_BANDED;
		std::vector< Int > cost( teams, 0 );
		Int total = 0;
		for( Int t = 0; t < teams; t++ )
		{
			cost[ t ] = teamSizes[ t ] + ( bandedHasBand( teamSizes[ t ] ) ? 1 : 0 );
			total += cost[ t ];
		}
		Int cut = 1, tallest = total + 1, left = 0;
		for( Int k = 1; k < teams; k++ )
		{
			left += cost[ k - 1 ];
			const Int tall = max( left, total - left );
			if( tall < tallest )
			{
				tallest = tall;
				cut = k;
			}
		}
		for( Int t = 0; t < teams; t++ )
		{
			plan.wing[ t ] = t < cut ? 0 : 1;
			plan.rows[ plan.wing[ t ] ] += teamSizes[ t ];
			if( bandedHasBand( teamSizes[ t ] ) )
				plan.bands[ plan.wing[ t ] ]++;
		}
		const Int room = footTop( plan.foot ) - CONTENT_TOP - plan.head;
		plan.bandHeight = BAND;
		for( Int pass = 0; pass < 2; pass++ )
		{
			plan.rowHeight = LINE_ROW_MAX;
			for( Int w = 0; w < 2; w++ )
			{
				if( plan.rows[ w ] > 0 )
					plan.rowHeight = min( plan.rowHeight, ( room - plan.bands[ w ] * plan.bandHeight ) / plan.rows[ w ] );
			}
			if( plan.rowHeight >= LINE_ROW_TIGHT )
				break;
			plan.bandHeight = BAND_TIGHT;
		}
		return plan;
	}

	/// the picture of a card row that tall
	inline Int cardPicture( Int rowHeight )
	{
		return min( 180, rowHeight - 20 );
	}

	/// the Summary's columns, in the standings' order: score, units built, lost, destroyed, buildings
	/// built, lost, destroyed, money earned, spent
	enum { COLUMNS = 9 };

	const Int COLUMN_GAP = 10;				///< between two columns of a group
	const Int GROUP_GAP = 16;					///< between two groups
	const Int COLUMNS_SPAN = 544;			///< from the score's right edge to the last column's
	const Int COLUMNS_SPAN_DENSE = 489;
	const Int COLUMNS_SPAN_CARD = 604;	///< the most a card's columns take of the room its score leaves
	const Int SCORE_WIDTH = 76;
	const Int SCORE_WIDTH_DENSE = 68;
	const Int SCORE_WIDTH_CARD = 112;		///< a card's score is set larger

	/// what the Summary's columns have to hold, on the board: each head's word and each widest figure
	struct SummaryNeeds
	{
		Int head[ COLUMNS ];
		Int figure[ COLUMNS ];
	};

	/** Each column's left and right on the board, the last ending at right - 8.  A column is as wide as its
		* widest figure and its head; heads that do not all fit the span share one longest width, and what is
		* left over goes evenly between the columns.  Fixed widths wrote "$141,965$132,100" and cut Turkish
		* heads beside half empty columns.  Figures are never cut: where they need more than the span they
		* push the score left.  scoreLeft is a card's picture's edge, 0 on a line. */
	inline void summaryColumns( Int right, Bool dense, Int scoreLeft, const SummaryNeeds &needs, Int left[ COLUMNS ], Int rightEdge[ COLUMNS ] )
	{
		static const Int group[ COLUMNS ] = { 0, 1, 1, 1, 2, 2, 2, 3, 3 };
		const Int last = right - 8;
		Int span = dense ? COLUMNS_SPAN_DENSE : COLUMNS_SPAN;
		if( scoreLeft > 0 )
			span = max( span, min( (Int)COLUMNS_SPAN_CARD, last - scoreLeft - SCORE_WIDTH_CARD ) );

		Int longestHead = *std::max_element( needs.head, needs.head + COLUMNS );
		const auto widthOf = [ & ]( Int col ) { return max( needs.figure[ col ], min( needs.head[ col ], longestHead ) ); };
		const auto gapBefore = [ & ]( Int col ) { return (Int)( group[ col ] != group[ col - 1 ] ? GROUP_GAP : COLUMN_GAP ); };
		const auto spareRoom = [ & ]()
		{
			Int spare = span;
			for( Int col = 1; col < COLUMNS; col++ )
				spare -= widthOf( col ) + gapBefore( col );
			return spare;
		};
		while( spareRoom() < 0 && longestHead > 0 )
			longestHead--;

		const Int share = max( spareRoom(), 0 ) / ( COLUMNS - 1 );
		Int x = last;
		for( Int col = COLUMNS - 1; col > 0; col-- )
		{
			rightEdge[ col ] = x;
			x -= widthOf( col ) + share;
			left[ col ] = x;
			x -= gapBefore( col );
		}
		rightEdge[ 0 ] = x;
		left[ 0 ] = scoreLeft > 0 ? scoreLeft : x - ( dense ? SCORE_WIDTH_DENSE : SCORE_WIDTH );
	}

	/// a secondary key's width on a row of keys keys: a short row's keys wide enough for their words, a full
	/// one's KEY_SECONDARY so five keys still leave the foot's middle its room
	inline Int keySecondary( Int keys )
	{
		return keys <= KEYS_ROOMY_MOST ? KEY_SECONDARY_ROOMY : keys < KEYS_MOST ? KEY_SECONDARY_FOUR : KEY_SECONDARY;
	}

	/** The keys on a key row of keys keys, right to left: the primary KEY_PRIMARY wide, then each other
		* keySecondary( keys ).  index 0 is the primary; returns the key's left and right on the board. */
	inline void keyRect( Int index, Int &x0, Int &x1, Int keys = KEYS_MOST )
	{
		const Int secondary = keySecondary( keys );
		x1 = INSET_RIGHT;
		if( index > 0 )
			x1 -= KEY_PRIMARY + KEY_GAP + ( index - 1 ) * ( secondary + KEY_GAP );
		x0 = x1 - ( index == 0 ? KEY_PRIMARY : secondary );
	}

	/// the foot's map square, its left at INSET_LEFT under the foot's rule
	inline Int footMap( Int foot )
	{
		return foot - 2 * FOOT_PAD + 4;
	}

	/// where the foot's middle (highlights, the chat, the rating card) starts and ends with keys keys
	inline Int footMiddleLeft( Int foot )
	{
		return INSET_LEFT + footMap( foot ) + ( foot == FOOT_WIDE ? 250 : 200 );
	}

	/// the strip of the XP a match brought, over the keys: as tall as a wide foot leaves, a line in the low one
	const Int XP_STRIP_LEFT = 896;
	const Int MIDDLE_GAP = 24;

	inline Int xpStripTop( Int foot )
	{
		return footTop( foot ) + ( foot == FOOT_WIDE ? FOOT_PAD : FOOT_GAP );
	}

	inline Int xpStripBottom( Int foot )
	{
		return KEYS_TOP - ( foot == FOOT_WIDE ? FOOT_PAD + 2 : FOOT_GAP );
	}

	inline Int footMiddleRight( Int keys, Bool hasXpStrip = FALSE )
	{
		Int x0, x1;
		keyRect( max( keys, 1 ) - 1, x0, x1, keys );
		return ( hasXpStrip ? min( x0, XP_STRIP_LEFT ) : x0 ) - MIDDLE_GAP;
	}

	/// the Graphs page: the legend's left edge (two columns of sixteen at more than sixteen players)
	inline Int legendLeft( Int players )
	{
		return players > 16 ? 1240 : 1440;
	}

	/// where an event stands on its side of the plot
	struct EventPlace
	{
		Int level;
		Int holder;		///< the event whose picture it is on: itself, or the crowd's last picture, which counts it
	};

	/** The event pictures of one side of the plot, their left edges in time order.  A picture that would
		* cover its neighbour (pitch: a picture and its gap) goes a level nearer the plot, so each stands at
		* its true time; past the last level it joins the last picture there. */
	inline std::vector< EventPlace > placeEvents( const std::vector< Int > &lefts, Int pitch, Int levels )
	{
		std::vector< Int > lastOn( levels, -1 );
		std::vector< EventPlace > places( lefts.size() );
		for( Int each = 0; each < (Int)lefts.size(); each++ )
		{
			Int level = 0;
			while( level < levels && lastOn[ level ] >= 0 && lefts[ each ] < lefts[ lastOn[ level ] ] + pitch )
				level++;
			places[ each ].level = min( level, levels - 1 );
			if( level < levels )
				lastOn[ level ] = each;
			places[ each ].holder = lastOn[ places[ each ].level ];
		}
		return places;
	}

	/// the LEAD chart's two scales on one zero and one grid: the lines over and under zero, and a line's worth on each
	struct LeadScale
	{
		Int above;
		Int below;
		Int armyStep;
		Int incomeStep;
	};

	/// the least of 1, 2, 5, 10, 20, 50 and so on that is no smaller than least
	inline Int niceStep( Int least )
	{
		Int magnitude = 1;
		while( magnitude * 10 <= least )
			magnitude *= 10;
		if( least <= magnitude )
			return magnitude;
		if( least <= 2 * magnitude )
			return 2 * magnitude;
		return least <= 5 * magnitude ? 5 * magnitude : 10 * magnitude;
	}

	/** The scales that hold each lead at its largest, the first side's over zero and the second's under it,
		* none negative: the army's in at most linesMost lines and at least one a side, the income's in the same ones. */
	inline LeadScale leadScale( Int armyAbove, Int armyBelow, Int incomeAbove, Int incomeBelow, Int linesMost )
	{
		LeadScale scale;
		for( scale.armyStep = 100; ; scale.armyStep = niceStep( scale.armyStep + 1 ) )
		{
			scale.above = max( ( armyAbove + scale.armyStep - 1 ) / scale.armyStep, 1 );
			scale.below = max( ( armyBelow + scale.armyStep - 1 ) / scale.armyStep, 1 );
			if( scale.above + scale.below <= linesMost )
				break;
		}
		scale.incomeStep = 10;
		while( scale.incomeStep * scale.above < incomeAbove || scale.incomeStep * scale.below < incomeBelow )
			scale.incomeStep = niceStep( scale.incomeStep + 1 );
		return scale;
	}

	//-------------------------------------------------------------------------------------------------
	// The build order's time axis covers only what happened.  Every build keeps margin frames of room
	// round it, the match's start and the axis's end are kept too, and stretches that come within quiet
	// frames of each other are joined.  A longer quiet stretch, when nobody on the page built anything,
	// is folded to foldPx.  Every kept stretch runs at one scale, so no time is drawn faster than any
	// other.
	//-------------------------------------------------------------------------------------------------
	struct AxisStretch
	{
		UnsignedInt from;
		UnsignedInt to;
		Real x0;
		Real x1;
	};

	/// the axis's end: the last build rounded up to the minute after it with room seconds of room
	inline UnsignedInt buildAxisEnd( UnsignedInt lastBuild, UnsignedInt framesPerSecond, UnsignedInt roomSeconds )
	{
		const UnsignedInt minute = 60 * framesPerSecond;
		const UnsignedInt reach = lastBuild + roomSeconds * framesPerSecond;
		return max( minute, ( reach + minute - 1 ) / minute * minute );
	}

	inline std::vector< AxisStretch > foldAxis( const std::vector< UnsignedInt > &builds, UnsignedInt end, UnsignedInt margin,
		UnsignedInt quiet, Int foldPx, Int left, Int width )
	{
		std::vector< AxisStretch > kept;
		std::vector< UnsignedInt > points( builds );
		points.push_back( 0 );
		points.push_back( end );
		std::sort( points.begin(), points.end() );
		for( size_t each = 0; each < points.size(); each++ )
		{
			const UnsignedInt at = min( points[ each ], end );
			AxisStretch stretch;
			stretch.from = at > margin ? at - margin : 0;
			stretch.to = min( at + margin, end );
			stretch.x0 = stretch.x1 = 0.0f;
			if( !kept.empty() && stretch.from <= kept.back().to + quiet )
				kept.back().to = max( kept.back().to, stretch.to );
			else
				kept.push_back( stretch );
		}
		UnsignedInt keptFrames = 0;
		for( size_t each = 0; each < kept.size(); each++ )
			keptFrames += kept[ each ].to - kept[ each ].from;
		const Int folds = (Int)kept.size() - 1;
		const Real scale = keptFrames > 0 ? (Real)max( width - folds * foldPx, 1 ) / (Real)keptFrames : 0.0f;
		Real x = (Real)left;
		for( size_t each = 0; each < kept.size(); each++ )
		{
			if( each > 0 )
				x += (Real)foldPx;
			kept[ each ].x0 = x;
			x += (Real)( kept[ each ].to - kept[ each ].from ) * scale;
			kept[ each ].x1 = x;
		}
		return kept;
	}

	/// a frame on a folded axis: inside its stretch at the one scale, in a fold at the fold's middle
	inline Real axisX( const std::vector< AxisStretch > &axis, UnsignedInt frame )
	{
		if( axis.empty() )
			return 0.0f;
		for( size_t each = 0; each < axis.size(); each++ )
		{
			const AxisStretch &s = axis[ each ];
			if( frame <= s.to )
			{
				if( frame >= s.from )
				{
					const UnsignedInt span = s.to - s.from;
					return span > 0 ? s.x0 + ( s.x1 - s.x0 ) * (Real)( frame - s.from ) / (Real)span : s.x0;
				}
				return each == 0 ? s.x0 : ( axis[ each - 1 ].x1 + s.x0 ) * 0.5f;
			}
		}
		return axis.back().x1;
	}

	/// whether a frame falls inside a kept stretch (a tick there is drawn; one in a fold is not)
	inline Bool axisKeeps( const std::vector< AxisStretch > &axis, UnsignedInt frame )
	{
		for( size_t each = 0; each < axis.size(); each++ )
		{
			if( frame >= axis[ each ].from && frame <= axis[ each ].to )
				return TRUE;
		}
		return FALSE;
	}

	/** A build's lane among lanes of pictures width wide: the first that is clear at x, else the one
		* that ends soonest, where it overlaps the last picture at its true time.  laneRight holds where
		* each lane's last picture ends, and is moved on. */
	inline Int buildLane( std::vector< Int > &laneRight, Int x, Int width, Int gap )
	{
		Int lane = 0;
		for( Int l = 0; l < (Int)laneRight.size(); l++ )
		{
			if( x >= laneRight[ l ] )
			{
				lane = l;
				break;
			}
			if( laneRight[ l ] < laneRight[ lane ] )
				lane = l;
		}
		laneRight[ lane ] = max( laneRight[ lane ], x + width + gap );
		return lane;
	}

	//-------------------------------------------------------------------------------------------------
	// Direct Strike's end: two wings, a team head each, a row a seat, the timeline under them
	//-------------------------------------------------------------------------------------------------
	const Int DS_TIMELINE_GAP = 24;
	const Int DS_TIMELINE_BOTTOM = 950;		///< over the faint rule of the key row

	/// a Direct Strike row's height: 128 for one a team, 104 for two or three
	inline Int directStrikeRowHeight( Int seatsPerTeam )
	{
		return seatsPerTeam <= 1 ? 128 : 104;
	}

	/// a seat's seven figures: waves, units placed, earned, spent, kills, damage (the lead), the middle held
	enum { DS_COLUMNS = 7, DS_LEAD_COLUMN = 5 };

	/// each figure's left and right on the board, right to left from right - 8, 14 apart
	inline void directStrikeColumns( Int right, Int left[ DS_COLUMNS ], Int rightEdge[ DS_COLUMNS ] )
	{
		static const Int widths[ DS_COLUMNS ] = { 56, 60, 84, 84, 60, 104, 100 };		// the last by its head, "MIDDLE HELD"
		Int x = right - 8;
		for( Int col = DS_COLUMNS - 1; col >= 0; col-- )
		{
			rightEdge[ col ] = x;
			x -= widths[ col ];
			left[ col ] = x;
			x -= 14;
		}
	}

	/// where the timeline starts under seatsPerTeam rows
	inline Int directStrikeTimelineTop( Int seatsPerTeam )
	{
		return CONTENT_TOP + TEAM_HEAD + max( seatsPerTeam, 1 ) * directStrikeRowHeight( seatsPerTeam ) + DS_TIMELINE_GAP;
	}

	//-------------------------------------------------------------------------------------------------
	// The phone's form (the wrapper's docs/plans/ANDROID-TOUCH-MENUS.md), under TheGlobalData's touch flag.
	// The same screens on a board of touch units: one unit is TOUCH_UNIT_DP dp, so a number written for
	// the 1080 board reads near its desktop size there (body 18 is 16 dp, a label 14 the 13 dp floor), and
	// the board is 512 units high on every phone.  It runs the screen's whole width inside the safe
	// area; its rows are cut for it, not scaled down from 1920.  The title bar holds the title, its facts
	// under it and the tabs at its right; the key row stands at the foot, the primary key at the right
	// where the thumb rests and the others from the left.
	//-------------------------------------------------------------------------------------------------
	const Real TOUCH_UNIT_DP = 0.9f;
	const Int TOUCH_EDGE = 10;						///< inside the top and foot insets
	const Int TOUCH_BAR = 56;							///< the title bar
	const Int TOUCH_TARGET = 54;					///< 48 dp, the smallest thing a finger presses
	const Int TOUCH_GAP = 9;							///< 8 dp between two targets
	const Int TOUCH_KEY_HEIGHT = 72;			///< 64 dp, the key row
	const Int TOUCH_KEY_PRIMARY = 224;		///< 200 dp and more, the primary key
	const Int TOUCH_KEY_SECONDARY = 170;
	const Int TOUCH_XP_STRIP = 76;				///< the XP's two lines at the foot of the Match page
	const Int TOUCH_TAB_WIDTH = 150;
	const Int TOUCH_TAB_LEAST = 96;
	const Int TOUCH_TITLE_LEAST = 200;		///< the title's room left of the tabs
	const Int TOUCH_TEXT_TITLE = 27;			///< 24 dp
	const Int TOUCH_ROW = 44;							///< a Summary line: words alone, nothing to press
	const Int TOUCH_BAND = 36;						///< a team's band over its lines
	const Int TOUCH_HEADS = 42;						///< the column heads over the lines
	const Int TOUCH_NAME_LEAST = 196;			///< a line's place, stripe and name over its army before the figures

	struct TouchBoard
	{
		Real unit;					///< screen pixels in one unit
		Int width;					///< units across the screen
		Int height;					///< units down it, 512
		Int left;						///< the safe area's left and right
		Int right;
		Int top;						///< the title bar's top
		Int barBottom;
		Int ruleY;					///< the lit rule under the bar, 2 units
		Int contentTop;
		Int contentBottom;
		Int keysTop;
		Int keysBottom;
	};

	/** The board on a screen that many pixels wide and high, the safe area's insets in pixels (the sides
		* already at least TouchUI's 36 dp). */
	inline TouchBoard touchBoard( Int screenWidth, Int screenHeight, Int insetLeft, Int insetRight, Int insetTop, Int insetBottom )
	{
		TouchBoard b;
		// TouchUI's dp, capped by the width so a 4:3 board is as wide as a phone's and taller, and by the
		// device so a tablet's board has a phone's units and more of them
		const Real dp = TouchUI_pixelsPerDpOn( max( screenWidth, 1 ), max( screenHeight, 1 ) );
		b.unit = dp * TOUCH_UNIT_DP;
		b.width = (Int)( (Real)screenWidth / b.unit );
		b.height = (Int)( (Real)screenHeight / b.unit + 0.5f );
		b.left = (Int)( (Real)max( insetLeft, 0 ) / b.unit + 0.999f );
		b.right = b.width - (Int)( (Real)max( insetRight, 0 ) / b.unit + 0.999f );
		b.top = (Int)( (Real)max( insetTop, 0 ) / b.unit + 0.999f ) + TOUCH_EDGE;
		b.keysBottom = b.height - (Int)( (Real)max( insetBottom, 0 ) / b.unit + 0.999f ) - TOUCH_EDGE;
		b.keysTop = b.keysBottom - TOUCH_KEY_HEIGHT;
		b.barBottom = b.top + TOUCH_BAR;
		b.ruleY = b.barBottom + 4;
		b.contentTop = b.ruleY + 12;
		b.contentBottom = b.keysTop - TOUCH_GAP;
		return b;
	}

	/** A key of count on the key row: index 0 the primary, at the safe area's right; the rest from its left
		* in order, sharing the room left of the primary, never under the target. */
	inline void touchKeyRect( const TouchBoard &b, Int index, Int count, Int &x0, Int &x1 )
	{
		const Int primaryLeft = b.right - TOUCH_KEY_PRIMARY;
		if( index == 0 )
		{
			x0 = primaryLeft;
			x1 = b.right;
			return;
		}
		const Int others = max( count - 1, 1 );
		const Int room = primaryLeft - TOUCH_GAP - b.left - ( others - 1 ) * TOUCH_GAP;
		const Int width = max( TOUCH_TARGET, min( TOUCH_KEY_SECONDARY, room / others ) );
		x0 = b.left + ( index - 1 ) * ( width + TOUCH_GAP );
		x1 = x0 + width;
	}

	/// a tab of count at the title bar's right, right-aligned to the safe area, as wide as the title's room allows
	inline void touchTabRect( const TouchBoard &b, Int index, Int count, Int &x0, Int &x1 )
	{
		const Int room = b.right - b.left - TOUCH_TITLE_LEAST - ( count - 1 ) * TOUCH_GAP;
		const Int width = max( TOUCH_TAB_LEAST, min( TOUCH_TAB_WIDTH, room / max( count, 1 ) ) );
		x0 = b.right - ( count - index ) * width - ( count - 1 - index ) * TOUCH_GAP;
		x1 = x0 + width;
	}

	/// the tabs' top: the bar's middle less half a target
	inline Int touchTabTop( const TouchBoard &b )
	{
		return b.top + ( TOUCH_BAR - TOUCH_TARGET ) / 2;
	}

	/** The Summary's columns on a phone, right to left from right - 8: units lost and destroyed, buildings
		* built and money earned, nothing else (the score, units and buildings built or lost, money spent stay
		* on the desktop).  Each is wide enough for its figure at the line's name size ($123,456 at 24), so the
		* four read at arm's length; shown says which; returns where the leftmost starts. */
	const Int TOUCH_COLUMN_GAP = 24;
	inline Int touchSummaryColumns( Int right, Bool shown[ COLUMNS ], Int x0[ COLUMNS ], Int x1[ COLUMNS ] )
	{
		static const Int widths[ COLUMNS ] = { 0, 0, 96, 110, 96, 0, 0, 130, 0 };
		Int x = right - 8 + TOUCH_COLUMN_GAP;
		for( Int col = COLUMNS - 1; col >= 0; col-- )
		{
			shown[ col ] = widths[ col ] > 0;
			x0[ col ] = x1[ col ] = 0;
			if( !shown[ col ] )
				continue;
			x -= TOUCH_COLUMN_GAP;
			x1[ col ] = x;
			x -= widths[ col ];
			x0[ col ] = x;
		}
		return x;
	}

	/** Which of entries lines of the given heights a list from top to bottom shows from first on: first
		* moved back so the last page is full, and how many stand from there. */
	inline Int touchListFirst( const std::vector< Int > &heights, Int first, Int room )
	{
		Int fromEnd = 0, last = (Int)heights.size();
		while( last > 0 && fromEnd + heights[ last - 1 ] <= room )
			fromEnd += heights[ --last ];
		return max( 0, min( first, last ) );
	}

	inline Int touchListShown( const std::vector< Int > &heights, Int first, Int room )
	{
		Int used = 0, count = 0;
		for( Int each = max( first, 0 ); each < (Int)heights.size() && used + heights[ each ] <= room; each++ )
		{
			used += heights[ each ];
			count++;
		}
		return count;
	}

	/// Direct Strike's results on a phone: a team's head (its name line over its column words) and a seat's
	/// line, one under the other
	const Int TOUCH_DS_HEAD = 46;
	const Int TOUCH_DS_ROW_MOST = 60;
	const Int TOUCH_DS_ROW_LEAST = 36;		///< six seats and two heads in the 308 units under a 24 dp foot inset
	const Int TOUCH_DS_NAME_LEAST = 260;	///< a seat line's portrait, name and top unit before the figures

	/// a seat's line when both teams' heads and seats lines stand in room
	inline Int touchDirectStrikeRow( Int seats, Int room )
	{
		const Int rows = max( seats, 1 );
		return max( TOUCH_DS_ROW_LEAST, min( TOUCH_DS_ROW_MOST, ( room - 2 * TOUCH_DS_HEAD ) / rows ) );
	}

	/** A seat line's seven figures on a phone between left and right, right to left as directStrikeColumns
		* lays them, leaving out money spent, units placed, money earned and the waves in that order until the
		* line keeps nameLeast before them.  The kills, the damage and the middle always stand.  shown says
		* which; returns where the leftmost shown figure starts. */
	inline Int touchDirectStrikeColumns( Int left, Int right, Int nameLeast, Bool shown[ DS_COLUMNS ], Int x0[ DS_COLUMNS ], Int x1[ DS_COLUMNS ] )
	{
		static const Int widths[ DS_COLUMNS ] = { 56, 60, 84, 84, 60, 104, 70 };
		static const Int dropOrder[] = { 3, 1, 2, 0 };
		const Int drops = (Int)( sizeof( dropOrder ) / sizeof( dropOrder[ 0 ] ) );
		for( Int col = 0; col < DS_COLUMNS; col++ )
			shown[ col ] = TRUE;
		for( Int dropped = 0; ; dropped++ )
		{
			Int x = right - 8, edge = x;
			for( Int col = DS_COLUMNS - 1; col >= 0; col-- )
			{
				x0[ col ] = x1[ col ] = 0;
				if( !shown[ col ] )
					continue;
				x1[ col ] = x;
				x -= widths[ col ];
				x0[ col ] = x;
				edge = x;
				x -= 14;
			}
			if( edge - left >= nameLeast || dropped >= drops )
				return edge;
			shown[ dropOrder[ dropped ] ] = FALSE;
		}
	}
}

#endif // _ENDSCREENLAYOUT_H_
