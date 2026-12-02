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

// FILE: DirectStrikeHudLayout.h //////////////////////////////////////////////////////////////////////////
//
// Where the Direct Strike HUD's boxes stand on a screen (DirectStrikeHud.cpp draws them).  A seated player
// gets the owner's design 2 of 2026-11-30, "classic plus one line" (the wrapper's
// experiments/ds-hud-designs2/): the side's own command bar without its right box, the radar box holding the
// lane map, the centre box's 7x2 build grid selling the cards, its money window, its command tabs holding the
// wave and the clock, its power bar showing the front.  Every box of the bar is one of the bar's own windows
// at 1920x1080 (the scheme's keys and ControlBar.wnd), moved as ControlBarHudPieceTransform moves the
// painting's pieces: one scale, the screen's height over 1080, the radar box pinned to the HUD area's left
// edge and the centre box to its middle, both standing on the screen's foot.  A watcher keeps the floating
// top chips of 2026-11-21.  Plain integers and no engine headers, so test_directstrikehud checks it alone.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __DIRECTSTRIKEHUDLAYOUT_H_
#define __DIRECTSTRIKEHUDLAYOUT_H_

struct DirectStrikeHudBox
{
	int x, y, w, h;
	bool contains( int px, int py ) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum
{
	DSHUD_GRID_COLS = 7,					///< the bar's build grid
	DSHUD_GRID_ROWS = 2,
	DSHUD_GRID_CELLS = DSHUD_GRID_COLS * DSHUD_GRID_ROWS,
	DSHUD_KEYS = 4,								///< the bar's two button columns, four keys each
	DSHUD_TABS = 3,								///< the command tabs' boxes
	DSHUD_UPGRADE_CELLS = 13,			///< the most upgrades a side, general or Mixed seat sells
	DSHUD_UPGRADE_ROW = 7,				///< cards a row of the open upgrades, rows stacking up from the bar
	DSHUD_ABILITY_ROWS = 16,			///< one a roster unit's button the director presses; the art holds six, more grow the panel up
	DSHUD_PLOT_FRAMES = 5,				///< the other seats of a 3v3
};

struct DirectStrikeHudLayout
{
	float scale;												///< the screen's height over 1080
	// a watcher's floating top
	DirectStrikeHudBox map;											///< the lane chip
	DirectStrikeHudBox lane;										///< its glass, where the strip map is drawn
	DirectStrikeHudBox waveBar;									///< the bar chip under the lane: each team's next wave filling to the middle
	DirectStrikeHudBox countdown;								///< the countdown chip under the bar
	DirectStrikeHudBox matchClock;							///< right of the bar: the time since the match began
	DirectStrikeHudBox menu, diplomacy;					///< top right, left of the Tab frames
	// a seated player's bar
	DirectStrikeHudBox radarPlate;							///< the radar box and its ledge, BlockRadar's union over the sides
	DirectStrikeHudBox radarGlass;							///< RadarUL/LR: the island and the lane, letterboxed
	DirectStrikeHudBox barPlate;								///< the centre box under its rail, BlockProduction's union: where a unit dragged back is sold
	DirectStrikeHudBox moneyPlate;							///< the money tab, BlockMoney's union
	DirectStrikeHudBox tabPlate;								///< the command tabs' plate
	DirectStrikeHudBox money;										///< MoneyUL/LR: the figure, the painted "$" left of it
	DirectStrikeHudBox tabs[ DSHUD_TABS ];			///< the wave in the first, the clock across the other two
	DirectStrikeHudBox power;										///< PowerBarUL/LR: the front
	DirectStrikeHudBox cells[ DSHUD_GRID_CELLS ];	///< row by row, cells[ row * DSHUD_GRID_COLS + col ]
	DirectStrikeHudBox tools[ DSHUD_KEYS ];			///< the left column: upgrades, abilities, income, scan
	DirectStrikeHudBox side[ DSHUD_KEYS ];			///< the right column: menu, chat, our next seat, theirs
	int upgradeCentre, upgradeBottom;						///< the open upgrades stand centred on this x, their lowest row's foot here
	int abilitiesRight, abilitiesBottom, abilitiesWidth;	///< the abilities panel grows up from here by its rows
	int abilityRowH, abilityPad;
	DirectStrikeHudBox abilityCameo, abilityIcon, abilityToggle;	///< inside a row, from its corner
	DirectStrikeHudBox plotFrame[ DSHUD_PLOT_FRAMES ];	///< Tab held: every other seated player, down the right edge from the top
};

inline DirectStrikeHudBox DirectStrikeHud_box( int x, int y, int w, int h )
{
	DirectStrikeHudBox b;
	b.x = x;
	b.y = y;
	b.w = w;
	b.h = h;
	return b;
}

/// a 1920x1080 box on a width by height screen: anchor -1 against the left edge, +1 the right, 0 centred
inline DirectStrikeHudBox DirectStrikeHud_place( float x0, float y0, float x1, float y1, int anchor, int width, int height )
{
	const float s = (float)height / 1080.0f;
	float left;
	if( anchor < 0 )
		left = x0 * s;
	else if( anchor > 0 )
		left = (float)width - ( 1920.0f - x0 ) * s;
	else
		left = (float)width * 0.5f + ( x0 - 960.0f ) * s;
	const int lx = (int)( left + 0.5f ), ly = (int)( y0 * s + 0.5f );
	const int hx = (int)( left + ( x1 - x0 ) * s + 0.5f ), hy = (int)( y1 * s + 0.5f );
	return DirectStrikeHud_box( lx, ly, hx - lx, hy - ly );
}

/** A box of the command bar at 1920x1080 on a screen `height` high: its x from `anchorX` (the HUD area's left
	* edge for the radar box, its middle for the centre box) as the 1080 x from `designAnchor` (0 or 960), its y
	* from the screen's foot.  ControlBarHudPieceTransform's arithmetic, so the boxes stay on the painting. */
inline DirectStrikeHudBox DirectStrikeHud_bar( float x0, float y0, float x1, float y1, float anchorX, float designAnchor, int height )
{
	const float s = (float)height / 1080.0f;
	const float foot = (float)height;
	const int lx = (int)( anchorX + ( x0 - designAnchor ) * s + 0.5f ), hx = (int)( anchorX + ( x1 - designAnchor ) * s + 0.5f );
	const int ly = (int)( foot - ( 1080.0f - y0 ) * s + 0.5f ), hy = (int)( foot - ( 1080.0f - y1 ) * s + 0.5f );
	return DirectStrikeHud_box( lx, ly, hx - lx, hy - ly );
}

/// a box inside parent at its 1080 offsets, scaled the same way
inline DirectStrikeHudBox DirectStrikeHud_inside( const DirectStrikeHudBox &parent, float x0, float y0, float x1, float y1, float s )
{
	const int lx = parent.x + (int)( x0 * s + 0.5f ), ly = parent.y + (int)( y0 * s + 0.5f );
	const int hx = parent.x + (int)( x1 * s + 0.5f ), hy = parent.y + (int)( y1 * s + 0.5f );
	return DirectStrikeHud_box( lx, ly, hx - lx, hy - ly );
}

inline int DirectStrikeHud_px( float at1080, float s )
{
	const int v = (int)( at1080 * s + 0.5f );
	return v < 1 ? 1 : v;
}

/** The layout on a width by height screen whose HUD area (HudAreaForScreen) runs from areaLeft to areaRight;
	* areaRight below 0 is the whole width. */
inline void DirectStrikeHud_layout( int width, int height, DirectStrikeHudLayout *out, int areaLeft = 0, int areaRight = -1 )
{
	const float s = (float)height / 1080.0f;
	out->scale = s;
	if( areaRight < 0 )
		areaRight = width;

	// a watcher's top: floating chips like the cards, no plate behind them (README-v6, the owner's option B)
	out->map = DirectStrikeHud_place( 715, 8, 1205, 74, 0, width, height );
	out->lane = DirectStrikeHud_inside( out->map, 5, 5, 485, 61, s );
	out->waveBar = DirectStrikeHud_place( 715, 82, 1205, 96, 0, width, height );
	out->countdown = DirectStrikeHud_place( 918, 104, 1002, 140, 0, width, height );
	out->matchClock = DirectStrikeHud_place( 1221, 82, 1305, 118, 0, width, height );
	out->menu = DirectStrikeHud_place( 1552, 8, 1622, 40, 1, width, height );
	out->diplomacy = DirectStrikeHud_place( 1626, 8, 1696, 40, 1, width, height );

	// the bar: the radar box on the area's left edge, the centre box on its middle
	const float left = (float)areaLeft, mid = 0.5f * (float)( areaLeft + areaRight );
	out->radarPlate = DirectStrikeHud_bar( 0, 740, 349, 1080, left, 0, height );
	out->radarGlass = DirectStrikeHud_bar( 5, 832, 327, 1064, left, 0, height );
	out->barPlate = DirectStrikeHud_bar( 558, 864, 1392, 1080, mid, 960, height );
	out->moneyPlate = DirectStrikeHud_bar( 817, 821, 1132, 880, mid, 960, height );
	out->tabPlate = DirectStrikeHud_bar( 640, 836, 805, 880, mid, 960, height );
	out->money = DirectStrikeHud_bar( 924, 840, 1051, 868, mid, 960, height );
	for( int t = 0; t < DSHUD_TABS; ++t )
		out->tabs[ t ] = DirectStrikeHud_bar( 667.0f + 38.0f * t, 847, 701.0f + 38.0f * t, 875, mid, 960, height );
	out->power = DirectStrikeHud_bar( 646, 888, 1304, 898, mid, 960, height );
	for( int r = 0; r < DSHUD_GRID_ROWS; ++r )
		for( int c = 0; c < DSHUD_GRID_COLS; ++c )
			out->cells[ r * DSHUD_GRID_COLS + c ] = DirectStrikeHud_bar( 668.0f + 92.0f * c, 926.0f + 74.0f * r, 756.0f + 92.0f * c, 996.0f + 74.0f * r, mid, 960, height );
	for( int k = 0; k < DSHUD_KEYS; ++k )
	{
		out->tools[ k ] = DirectStrikeHud_bar( 579, 925.0f + 37.0f * k, 633, 960.0f + 37.0f * k, mid, 960, height );
		out->side[ k ] = DirectStrikeHud_bar( 1312, 925.0f + 37.0f * k, 1366, 960.0f + 37.0f * k, mid, 960, height );
	}

	// what opens over the bar: the upgrades centred on it, the abilities panel over the grid's left end (at 4:3 the
	// radar box reaches past the button column), both clear of the money tab
	out->upgradeCentre = (int)( mid + 0.5f );
	out->upgradeBottom = height - DirectStrikeHud_px( 1080 - 812, s );
	out->abilitiesWidth = DirectStrikeHud_px( 192, s );
	out->abilitiesRight = out->cells[ 0 ].x + out->abilitiesWidth;
	out->abilitiesBottom = out->upgradeBottom;
	out->abilityPad = DirectStrikeHud_px( 8, s );
	out->abilityRowH = DirectStrikeHud_px( 48, s );
	out->abilityCameo = DirectStrikeHud_box( DirectStrikeHud_px( 6, s ), DirectStrikeHud_px( 4, s ), DirectStrikeHud_px( 50, s ), DirectStrikeHud_px( 40, s ) );
	out->abilityIcon = DirectStrikeHud_box( DirectStrikeHud_px( 62, s ), DirectStrikeHud_px( 4, s ), DirectStrikeHud_px( 50, s ), DirectStrikeHud_px( 40, s ) );
	out->abilityToggle = DirectStrikeHud_box( DirectStrikeHud_px( 124, s ), DirectStrikeHud_px( 13, s ), DirectStrikeHud_px( 44, s ), DirectStrikeHud_px( 22, s ) );

	// Tab held: a frame a seat down the right edge from the top, README-v4's 1700,8 / 96 / 184 and on
	for( int i = 0; i < DSHUD_PLOT_FRAMES; ++i )
		out->plotFrame[ i ] = DirectStrikeHud_place( 1700, 8.0f + 88.0f * i, 1912, 88.0f + 88.0f * i, 1, width, height );
}

/// the open upgrades' card i of count: rows of DSHUD_UPGRADE_ROW from the lowest up, each centred on the bar
inline DirectStrikeHudBox DirectStrikeHud_upgradeCell( const DirectStrikeHudLayout &l, int count, int i )
{
	const int stride = DirectStrikeHud_px( 106, l.scale ), w = DirectStrikeHud_px( 100, l.scale ), h = DirectStrikeHud_px( 116, l.scale );
	const int rowStride = h + DirectStrikeHud_px( 6, l.scale );
	const int row = i / DSHUD_UPGRADE_ROW, inRow = count - row * DSHUD_UPGRADE_ROW < DSHUD_UPGRADE_ROW ? count - row * DSHUD_UPGRADE_ROW : DSHUD_UPGRADE_ROW;
	const int rowW = inRow * stride - ( stride - w );
	return DirectStrikeHud_box( l.upgradeCentre - rowW / 2 + ( i % DSHUD_UPGRADE_ROW ) * stride, l.upgradeBottom - h - row * rowStride, w, h );
}

/// the abilities panel holding that many rows (six fill the art's glass)
inline DirectStrikeHudBox DirectStrikeHud_abilitiesPanel( const DirectStrikeHudLayout &l, int rows )
{
	const int h = 2 * l.abilityPad + rows * l.abilityRowH;
	return DirectStrikeHud_box( l.abilitiesRight - l.abilitiesWidth, l.abilitiesBottom - h, l.abilitiesWidth, h );
}

/// a row of the panel, the glass's width
inline DirectStrikeHudBox DirectStrikeHud_abilityRow( const DirectStrikeHudLayout &l, int rows, int row )
{
	const DirectStrikeHudBox panel = DirectStrikeHud_abilitiesPanel( l, rows );
	return DirectStrikeHud_box( panel.x + l.abilityPad, panel.y + l.abilityPad + row * l.abilityRowH, panel.w - 2 * l.abilityPad, l.abilityRowH );
}

/// a box inside a row (abilityCameo, abilityIcon, abilityToggle) on the screen
inline DirectStrikeHudBox DirectStrikeHud_at( const DirectStrikeHudBox &row, const DirectStrikeHudBox &part )
{
	return DirectStrikeHud_box( row.x + part.x, row.y + part.y, part.w, part.h );
}

#endif // __DIRECTSTRIKEHUDLAYOUT_H_
