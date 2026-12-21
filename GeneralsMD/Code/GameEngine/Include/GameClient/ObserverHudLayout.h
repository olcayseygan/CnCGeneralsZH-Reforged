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

// FILE: ObserverHudLayout.h //////////////////////////////////////////////////////////////////////
//
// Where the watcher's HUD stands, in plain integers at 1920x1080 so test_observerhud checks it alone.  The owner's
// pick of 2026-11-24, the watcher's HUD as one more side bar (the wrapper's
// experiments/proofs/2026-11-24/spirit/b-bar/README-spec.md): America's radar box bottom left with five keys beside
// its square glass and China's centre panel for the followed player where the command grid stands.  Since
// 2026-12-21 the standings are the ledger, a rack hung from the top right.  The paintings are
// Tools/hud_command_bar.py's (paint_obs_*), drawn by InGameUI.cpp, which maps these numbers onto the screen: the
// radar box hangs from the left edge and the panel from the middle, both on the foot, the rack from the top right.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __OBSERVERHUDLAYOUT_H_
#define __OBSERVERHUDLAYOUT_H_

struct ObsRect
{
	int x0, y0, x1, y1;
	int w( void ) const { return x1 - x0; }
	int h( void ) const { return y1 - y0; }
};

inline ObsRect ObsHud_rect( int x0, int y0, int x1, int y1 ) { ObsRect r = { x0, y0, x1, y1 }; return r; }

enum
{
	OBSHUD_KEYS					= 5,			///< standings, vision, chat, options, quit
	OBSHUD_KEY_STANDINGS = 0, OBSHUD_KEY_VISION, OBSHUD_KEY_CHAT, OBSHUD_KEY_OPTIONS, OBSHUD_KEY_QUIT,
	OBSHUD_STATS				= 7,			///< money, income, army, kills, power, builds, super
	OBSHUD_STAT_ARMY		= 2,
	OBSHUD_COLUMNS			= 5,			///< the ledger's second line: money, income, army, kills and losses, power
	OBSHUD_FLOOR				= 14,			///< no text under 14 px at 1080 (9 at 720)
	// the ledger (round 24, the owner's pick of 2026-12-21): a rack of two drawers hung top right, the camera's
	// over the standings', every seat a two-line row grouped by team, an eye tab out of each row's left
	OBSHUD_RACK_X0			= 1516,		///< the rack's left edge; its right is the screen's
	OBSHUD_RACK_STAND_Y	= 106,		///< the standings drawer's top (its cap)
	OBSHUD_RACK_HEADS_Y	= 137,		///< the column heads' line
	OBSHUD_RACK_ROWS_Y	= 162,		///< the first row's top, under the heads' rule
	OBSHUD_RACK_ROW			= 46,			///< a seat's two lines
	OBSHUD_RACK_TEAM		= 30,			///< a team's head
	OBSHUD_RACK_DETAILS	= 66,			///< the followed seat's details under his row
	OBSHUD_RACK_LEGEND	= 44,			///< the two-line legend's well, 4 under the last row
	OBSHUD_RACK_FOOT_PAD	= 12,		///< the drawer's floor under the legend's well
	OBSHUD_RACK_STAND_FOOT	= 16,		///< the drawer's last rows, its closed foot (LedgerStandFoot)
	OBSHUD_RACK_TAB_OUT	= 40			///< how far an eye tab stands out left of the rack
};

/// the radar box with its ledge (BlockRadar), its square glass (RadarUL/LR) and the five keys down its recess
inline ObsRect ObsHud_radarBox( void ) { return ObsHud_rect( 0, 795, 345, 1080 ); }
inline ObsRect ObsHud_radarGlass( void ) { return ObsHud_rect( 5, 828, 249, 1072 ); }
inline ObsRect ObsHud_key( int i ) { return ObsHud_rect( 270, 858 + 44 * i, 328, 894 + 44 * i ); }
/// the key's tooltip card on the radar's ledge, as wide as its words
inline ObsRect ObsHud_tip( int w ) { return ObsHud_rect( 0, 704, w, 790 ); }

/// the followed player's panel: the painting, its blocker, its wells
inline ObsRect ObsHud_panel( void ) { return ObsHud_rect( 540, 800, 1410, 1080 ); }
inline ObsRect ObsHud_panelBlock( void ) { return ObsHud_rect( 556, 820, 1394, 1080 ); }
inline ObsRect ObsHud_panelMoney( void ) { return ObsHud_rect( 899, 840, 1051, 868 ); }
inline ObsRect ObsHud_panelPower( void ) { return ObsHud_rect( 646, 888, 1304, 898 ); }
inline ObsRect ObsHud_panelPortrait( void ) { return ObsHud_rect( 584, 924, 708, 1048 ); }
/// the four fact wells: name, income, kills and lost, power
inline ObsRect ObsHud_panelFact( int i )
{
	static const int Y[ 4 ][ 2 ] = { { 922, 952 }, { 958, 986 }, { 992, 1020 }, { 1026, 1054 } };
	return ObsHud_rect( 718, Y[ i ][ 0 ], 928, Y[ i ][ 1 ] );
}
inline ObsRect ObsHud_panelCells( void ) { return ObsHud_rect( 940, 918, 1374, 1074 ); }
/// a cameo in the cells' well: rows 0 and 1 the army (seven each), row 2 the queue (three)
inline ObsRect ObsHud_panelCell( int row, int i ) { const int x = 940 + 66 + i * 50, y = 918 + 6 + row * 50; return ObsHud_rect( x, y, x + 44, y + 44 ); }
/// the powers' word and its two cells, the powers tray's shape, on row 2 after the queue
inline ObsRect ObsHud_panelPowersWord( void ) { const int x = 940 + 66 + 3 * 50 + 6, y = 918 + 6 + 100; return ObsHud_rect( x, y, x + 64, y + 44 ); }
inline ObsRect ObsHud_panelPower( int i ) { const int x = ObsHud_panelPowersWord().x0 + 68 + i * 56, y = 918 + 6 + 100; return ObsHud_rect( x, y, x + 52, y + 44 ); }

/// The ledger, laid out from the screen's top right (the wrapper's experiments/hud-sides-modern/observer/
/// round24-ledger).  Its camera drawer: the three mode keys (free, follow, director), the clock's well, who is
/// followed.  x is from the rack's left edge in the pieces; these are the screen's
inline ObsRect ObsHud_rackCamera( void ) { return ObsHud_rect( OBSHUD_RACK_X0, 0, 1920, 104 ); }
inline ObsRect ObsHud_rackMode( int i )
{
	static const int X[ 4 ] = { 16, 78, 152, 246 };		// 60, 72 and 92 wide, 2 apart
	return ObsHud_rect( OBSHUD_RACK_X0 + X[ i ], 36, OBSHUD_RACK_X0 + X[ i + 1 ] - 2, 66 );
}
inline ObsRect ObsHud_rackClock( void ) { return ObsHud_rect( OBSHUD_RACK_X0 + 252, 34, OBSHUD_RACK_X0 + 392, 68 ); }
inline ObsRect ObsHud_rackStatus( void ) { return ObsHud_rect( OBSHUD_RACK_X0 + 16, 74, OBSHUD_RACK_X0 + 392, 96 ); }
/// a column of the rows' second line with its head over it, words and figures right-aligned on its right edge
inline ObsRect ObsHud_rackColumn( int k )
{
	static const int X[ OBSHUD_COLUMNS ][ 2 ] = { { 24, 96 }, { 104, 174 }, { 182, 252 }, { 260, 316 }, { 324, 392 } };
	return ObsHud_rect( OBSHUD_RACK_X0 + X[ k ][ 0 ], OBSHUD_RACK_HEADS_Y, OBSHUD_RACK_X0 + X[ k ][ 1 ], OBSHUD_RACK_HEADS_Y + 16 );
}
/// a seat's row from its top y: its well (LedgerRow), and the eye tab out of its left that follows him
inline ObsRect ObsHud_rackRow( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 + 14, y + 2, OBSHUD_RACK_X0 + 396, y + 44 ); }
inline ObsRect ObsHud_rackTab( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 - OBSHUD_RACK_TAB_OUT, y + 2, OBSHUD_RACK_X0, y + 28 ); }
inline ObsRect ObsHud_rackTeam( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 + 14, y + 3, OBSHUD_RACK_X0 + 396, y + 27 ); }
inline ObsRect ObsHud_rackDetails( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 + 20, y + 2, OBSHUD_RACK_X0 + 396, y + 62 ); }
/// the details' power channel and queue cell i
inline ObsRect ObsHud_rackPower( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 + 92, y + 9, OBSHUD_RACK_X0 + 300, y + 21 ); }
inline ObsRect ObsHud_rackQueue( int y, int i ) { return ObsHud_rect( OBSHUD_RACK_X0 + 30 + 42 * i, y + 28, OBSHUD_RACK_X0 + 68 + 42 * i, y + 56 ); }
inline ObsRect ObsHud_rackLegend( int y ) { return ObsHud_rect( OBSHUD_RACK_X0 + 16, y, OBSHUD_RACK_X0 + 392, y + OBSHUD_RACK_LEGEND ); }

/// the rack's foot under a list this tall: the rows' top, the list, the legend's well 4 under it, the floor
inline int ObsHud_rackFoot( int list ) { return OBSHUD_RACK_ROWS_Y + list + 4 + OBSHUD_RACK_LEGEND + OBSHUD_RACK_FOOT_PAD; }
/// the most list the rack shows: it stops at the screen's foot and scrolls past
inline int ObsHud_rackListRoom( void ) { return 1080 - ObsHud_rackFoot( 0 ); }
/// the list's height: team heads (none when every team is one seat), seat rows, the followed seat's details
inline int ObsHud_rackList( int teams, int rows, int details ) { return teams * OBSHUD_RACK_TEAM + rows * OBSHUD_RACK_ROW + details * OBSHUD_RACK_DETAILS; }
/// what a press on the rack is the HUD's: the drawers and the tabs out of their left
inline ObsRect ObsHud_rackBlock( int foot ) { return ObsHud_rect( OBSHUD_RACK_X0 - OBSHUD_RACK_TAB_OUT, 0, 1920, foot ); }

/// The computer's head, the followed AI seat's drawer hung off the screen's left edge, the ledger's steel: its cap
/// names the seat and its general, three fields (how it plays, whom it means to fight, what it saves for), and
/// its last decisions newest first in a list well, one line each.  LedgerThink is the whole drawer, one piece
enum
{
	OBSHUD_THINK_Y			= 194,		///< the drawer's top: under the power-used lines at the top left
	OBSHUD_THINK_W			= 420,
	OBSHUD_THINK_H			= 288,
	OBSHUD_THINK_FIELDS	= 3,
	OBSHUD_THINK_LINES	= 6,			///< AIPlayer::THOUGHT_COUNT
	OBSHUD_THINK_LINE		= 22
};
inline ObsRect ObsHud_think( void ) { return ObsHud_rect( 0, OBSHUD_THINK_Y, OBSHUD_THINK_W, OBSHUD_THINK_Y + OBSHUD_THINK_H ); }
inline ObsRect ObsHud_thinkName( void ) { return ObsHud_rect( 12, OBSHUD_THINK_Y + 7, 330, OBSHUD_THINK_Y + 25 ); }
/// field i's well, the word in its first 104 px and the value after it
inline ObsRect ObsHud_thinkField( int i ) { const int y = OBSHUD_THINK_Y + 38 + 30 * i; return ObsHud_rect( 12, y, 408, y + 26 ); }
inline ObsRect ObsHud_thinkList( void ) { return ObsHud_rect( 12, OBSHUD_THINK_Y + 132, 408, OBSHUD_THINK_Y + 132 + 10 + OBSHUD_THINK_LINES * OBSHUD_THINK_LINE ); }
inline ObsRect ObsHud_thinkLine( int i ) { const ObsRect l = ObsHud_thinkList(); const int y = l.y0 + 5 + OBSHUD_THINK_LINE * i; return ObsHud_rect( l.x0 + 10, y, l.x1 - 10, y + OBSHUD_THINK_LINE ); }

/// the Tab screen (Diplomacy.wnd's window at 1379x714): the titles, a column a team in the table, the facts
inline ObsRect ObsHud_tabTitles( void ) { return ObsHud_rect( 16, 14, 1362, 58 ); }
inline ObsRect ObsHud_tabTable( void ) { return ObsHud_rect( 16, 66, 1362, 640 ); }
inline ObsRect ObsHud_tabFacts( void ) { return ObsHud_rect( 16, 650, 1130, 702 ); }
/// the table holds at most four columns of eight: a team takes a column for every eight of its seats while that
/// fits, and past it (a free-for-all of nine or more) the seats run on down four columns in team order
enum { OBSHUD_TAB_COLUMNS = 4, OBSHUD_TAB_ROWS = 8, OBSHUD_TAB_ROW_H = 70 };
/// column c of n in the table (and its title over it), and seat j of rows in it, never taller than 70; four rows
/// or fewer take twice that, so a small match fills the table with bigger pictures instead of empty glass
inline ObsRect ObsHud_tabColumn( int c, int n, const ObsRect &band )
{
	const int cw = ( band.w() - 16 ) / ( n > 0 ? n : 1 );
	const int x0 = band.x0 + 8 + c * cw;
	return ObsHud_rect( x0, band.y0, x0 + cw - 8, band.y1 );
}
inline ObsRect ObsHud_tabRow( const ObsRect &column, int j, int rows )
{
	const ObsRect t = ObsHud_tabTable();
	const int fit = ( t.h() - 12 ) / ( rows > 0 ? rows : 1 );
	const int cap = rows <= OBSHUD_TAB_ROWS / 2 ? 2 * OBSHUD_TAB_ROW_H : OBSHUD_TAB_ROW_H;
	const int rh = fit < cap ? fit : cap;
	const int y0 = t.y0 + 6 + j * rh;
	return ObsHud_rect( column.x0, y0, column.x1, y0 + rh );
}
/// a row's mute key, 6 in from the column's right edge, centred on the row
inline ObsRect ObsHud_tabMute( const ObsRect &row ) { const int cy = ( row.y0 + row.y1 ) / 2; return ObsHud_rect( row.x1 - 40, cy - 16, row.x1 - 6, cy + 16 ); }

#endif // __OBSERVERHUDLAYOUT_H_
