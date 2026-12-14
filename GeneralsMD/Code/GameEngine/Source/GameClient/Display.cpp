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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Display.cpp //////////////////////////////////////////////////////////
// The implementation of the Display class
// Author: Michael S. Booth, March 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"
#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"

#include "GameClient/Display.h"
#include "GameClient/Mouse.h"
#include "GameClient/VideoPlayer.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameText.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/TouchUI.h"
#include "GameClient/TouchControls.h"
//#include "GameLogic/ScriptEngine.h"
//#include "GameLogic/GameLogic.h"

/// The Display singleton instance.
Display *TheDisplay = NULL;

UIRect TheUIRect( void )
{
	if( TheDisplay == NULL )
	{
		UIRect none = { 0, 0, 800, 600 };
		return none;
	}
	return UIRectForScreen( TheDisplay->getWidth(), TheDisplay->getHeight() );
}

//-------------------------------------------------------------------------------------------------
static void setRegion( IRegion2D *r, Int x0, Int y0, Int x1, Int y1 )
{
	r->lo.x = x0;
	r->lo.y = y0;
	r->hi.x = x1;
	r->hi.y = y1;
}

//-------------------------------------------------------------------------------------------------
IRegion2D HudAreaForScreen( Int screenWidth, Int screenHeight, Int hudWidth )
{
	IRegion2D r;
	setRegion( &r, 0, 0, screenWidth > 0 ? screenWidth : 0, screenHeight > 0 ? screenHeight : 0 );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return r;

	Int width = screenWidth;
	if( hudWidth == HUD_WIDTH_16_9 )
		width = ( screenHeight * 16 + 4 ) / 9;
	else if( hudWidth == HUD_WIDTH_21_9 )
		width = ( screenHeight * 43 + 9 ) / 18;
	if( width >= screenWidth )
		return r;

	r.lo.x = ( screenWidth - width ) / 2;
	r.hi.x = r.lo.x + width;
	return r;
}

//-------------------------------------------------------------------------------------------------
IRegion2D HudFitAspect( const IRegion2D &cell, Int w, Int h )
{
	const Int cw = cell.width(), ch = cell.height();
	if( cw <= 0 || ch <= 0 || w <= 0 || h <= 0 )
		return cell;
	Int fw = cw, fh = ( cw * h + w / 2 ) / w;
	if( fh > ch )
	{
		fh = ch;
		fw = MIN( cw, ( ch * w + h / 2 ) / h );
	}
	const Int x = cell.lo.x + ( cw - fw ) / 2, y = cell.lo.y + ( ch - fh ) / 2;
	IRegion2D r;
	setRegion( &r, x, y, x + fw, y + fh );
	return r;
}

//-------------------------------------------------------------------------------------------------
void HudLayoutForScreen( Int screenWidth, Int screenHeight, Int hudWidth, HudLayoutRects *out )
{
	if( out == NULL )
		return;
	memset( out, 0, sizeof( *out ) );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return;

	setRegion( &out->screen, 0, 0, screenWidth, screenHeight );
	out->world = out->screen;
	out->area = HudAreaForScreen( screenWidth, screenHeight, hudWidth );
	out->play = out->area;

	// the design is 1920x1080, scaled by H/1080 and no more than an area 1328 design pixels wide allows
	enum { DESIGN_H = 1080, DESIGN_MIN_AREA_W = 1328 };
	Real k = (Real)screenHeight / DESIGN_H;
	if( (Real)out->area.width() / DESIGN_MIN_AREA_W < k )
		k = (Real)out->area.width() / DESIGN_MIN_AREA_W;
	out->scale = k;
}

//-------------------------------------------------------------------------------------------------
/** The phone bar's measures in dp, the drawer look the owner picked on 2026-12-13 (C): every size is
	* the body of a piece Tools/hud_touch_pc.py paints at the same size, so each piece lands on its rect. */
//-------------------------------------------------------------------------------------------------
namespace
{
	const Real PHONE_FOOT_DP = 16.0f;				///< the gesture bar's band under the bar where the OS keeps none
	const Real PHONE_COMPACT_BELOW_DP = 960.0f;	///< a screen narrower than this (a 16:9 phone) takes the compact set
	const Real PHONE_POD_FOOT_DP = 66.0f;			///< the pods' bodies from the top
	const Real PHONE_POD_KEY_TOP_DP = 4.0f;
	const Real PHONE_POD_KEY_DP = 56.0f;
	const Real PHONE_POD_LEFT_W_DP = 202.0f;
	const Real PHONE_POD_RIGHT_W_DP = 186.0f;
	const Real PHONE_MENU_X_DP = 2.0f;				///< the left pod's keys: menu, the scope (wider), alert
	const Real PHONE_SCOPE_X_DP = 62.0f;
	const Real PHONE_SCOPE_W_DP = 72.0f;
	const Real PHONE_ALERT_X_DP = 138.0f;
	const Real PHONE_CAM_X_DP = 8.0f;				///< the right pod's keys: the camera's spring, powers, general
	const Real PHONE_POWERS_X_DP = 68.0f;
	const Real PHONE_GENERAL_X_DP = 128.0f;
	const Real PHONE_POD_KEY_PITCH_DP = 60.0f;	///< the wide pods' added key: chat after alert, the beacon before the camera
	const Real PHONE_CHAT_X_DP = 198.0f;
	const Real PHONE_POD_LEFT_WIDE_W_DP = 262.0f;
	const Real PHONE_POD_RIGHT_WIDE_W_DP = 246.0f;
	const Real PHONE_KEEL_W_DP = 160.0f;
	const Real PHONE_KEEL_H_DP = 52.0f;
	const Real PHONE_KEEL_GLA_H_DP = 40.0f;		///< the GLA's keel, the money's glass alone (W3DControlBar draws it)
	const Real PHONE_KEEL_GLASS_X_DP = 9.0f;		///< the money's line in the keel's glass, over the gauge
	const Real PHONE_KEEL_GLASS_Y_DP = 5.0f;
	const Real PHONE_KEEL_TEXT_FOOT_DP = 32.0f;
	const Real PHONE_GAUGE_X0_DP = 27.0f;			///< the gauge track in the keel (hud_touch_pc.py KEEL_GAUGE)
	const Real PHONE_GAUGE_Y0_DP = 34.0f;
	const Real PHONE_GAUGE_X1_DP = 116.0f;
	const Real PHONE_GAUGE_Y1_DP = 40.0f;
	const Real PHONE_MAP_DP = 120.0f;
	const Real PHONE_MAP_COMPACT_DP = 108.0f;
	const Real PHONE_MAP_RIM_DP = 10.0f;			///< the minimap's frame past its glass on the closed sides
	const Real PHONE_TOWER_W_DP = 363.0f;
	const Real PHONE_TOWER_H_DP = 156.0f;
	const Real PHONE_STEP_KEY_INSET_DP = 7.0f;	///< the type row's first key from the tower's corner
	const Real PHONE_STEP_KEY_PITCH_DP = 60.0f;
	const Real PHONE_STEP_FOOT_DP = 69.0f;			///< the step plate's foot from the tower's top
	const Real PHONE_BUILD_DP = 76.0f;
	const Real PHONE_STRIP_MAP_GAP_DP = 12.0f;		///< the strip's room clear of the minimap's frame
	const Real PHONE_STRIP_BUILD_GAP_DP = 18.0f;	///< and of BUILD
	const Real PHONE_STRIP_ROW_DP = 6.0f;			///< the strip's plate past its key row, top and foot
	const Real PHONE_SLOT_GAP_DP = 4.0f;			///< a strip slot past its key, half each side
	const Real PHONE_RAIL_LEFT_DP = 3.0f;			///< the squad rail from x -3 to 5 of the left safe line
	const Real PHONE_RAIL_RIGHT_DP = 5.0f;
	const Real PHONE_RAIL_CAP_DP = 12.0f;			///< the rail's top cap over the first tab
	const Real PHONE_RAIL_FOOT_DP = 8.0f;
	const Real PHONE_TAB_X0_DP = 7.0f;				///< a squad tab from the left safe line
	const Real PHONE_TAB_X1_DP = 74.0f;
	const Real PHONE_TAB_H_DP = 58.0f;
	const Real PHONE_TAB_PITCH_DP = 64.0f;			///< the rail's tiled middle, one a tab
	const Real PHONE_ORDER_GAP_DP = 6.0f;			///< FORCE and ROUTE over the minimap's frame, and between them
	const Real PHONE_TAB_CLEAR_DP = 8.0f;			///< the rail's foot over the order keys' word plates
	const Real PHONE_ORDER_PLATE_DP = 22.0f;		///< an order key's word plate over its key (TouchControls' chip, 18 tall, 4 up)
	const Real PHONE_TRAY_GAP_DP = 6.0f;			///< the queue over the strip, and clear of the tower
	const Real PHONE_CARD_LIFT_DP = 6.0f;			///< a held key's card over the select step
	/// the bar draws its words at 11 times the scale, which this makes 13 dp, the touch text floor
	const Real PHONE_TEXT_SCALE = 13.0f / 11.0f;
	/// hud_touch_pc.py's STRIP and STRIP_COMPACT: chip, key, height, sec, padx, band, keyband
	const HudPhoneStripMetrics PHONE_STRIP = { 70.0f, 58.0f, 74.0f, 12.0f, 8.0f, 18.0f, 18.0f };
	const HudPhoneStripMetrics PHONE_STRIP_COMPACT = { 56.0f, 48.0f, 64.0f, 10.0f, 6.0f, 14.0f, 17.0f };
	/// the build drawer, hud_touch_pc.py's pieces: DrawerEdge 22 wide, the header's keys and plates, a row's
	/// bed BED_H tall with its plaque seat (BedL 90) and its right end (BedR 10), TILE 206 x 112
	const Real DRAWER_EDGE_DP = 22.0f;
	const Real DRAWER_HEAD_TOP_DP = 6.0f;
	const Real DRAWER_CLOSE_W_DP = 60.0f, DRAWER_CLOSE_H_DP = 58.0f;
	const Real DRAWER_BUILDER_W_DP = 210.0f, DRAWER_BUILDER_H_DP = 56.0f;
	const Real DRAWER_MONEY_W_DP = 258.0f, DRAWER_MONEY_GLA_W_DP = 140.0f, DRAWER_MONEY_H_DP = 50.0f;
	const Real DRAWER_PAGE_W_DP = 58.0f;			///< the strip's page key (Cmd 58 x 74) in the header
	const Real DRAWER_HEAD_GAP_DP = 8.0f;
	const Real DRAWER_ROWS_TOP_DP = 70.0f;			///< the first bed under the header
	const Real DRAWER_BED_H_DP = 118.0f;
	const Real DRAWER_BED_GAP_DP = 4.0f;
	const Real DRAWER_BED_SEAT_DP = 90.0f;
	const Real DRAWER_BED_END_DP = 10.0f;
	const Real DRAWER_PLAQUE_X_DP = 5.0f, DRAWER_PLAQUE_Y_DP = 2.0f;
	const Real DRAWER_TILE_W_DP = 206.0f, DRAWER_TILE_H_DP = 112.0f;
	const Real DRAWER_TILE_GAP_DP = 4.0f;
	const Real DRAWER_TILE_Y_DP = 3.0f;
}

//-------------------------------------------------------------------------------------------------
HudPhoneStripMetrics HudPhoneStripMetricsFor( Bool compact )
{
	return compact ? PHONE_STRIP_COMPACT : PHONE_STRIP;
}

//-------------------------------------------------------------------------------------------------
Bool HudPhoneStripLayout( const HudLayoutRects &hud, const Bool *chip, Int count, Int split, HudPhoneStrip *out, Bool folded )
{
	memset( out, 0, sizeof( *out ) );
	count = MIN( count, (Int)HUD_PHONE_STRIP_ITEMS );
	folded = folded && hud.phoneStripSpaceFolded.width() > 0;
	out->folded = folded;
	if( !hud.phone || count <= 0 )
		return TRUE;
	const IRegion2D &space = folded ? hud.phoneStripSpaceFolded : hud.phoneStripSpace;
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	const HudPhoneStripMetrics m = HudPhoneStripMetricsFor( hud.phoneCompact );
	const Bool separated = split > 0 && split < count;
	Real width = 2.0f * m.padx + ( separated ? m.sec : 0.0f );
	for( Int i = 0; i < count; i++ )
		width += ( chip[ i ] ? m.chip : m.key ) + PHONE_SLOT_GAP_DP;

	// right-aligned against BUILD, so the bottom's middle left of it stays the world's; each slot from
	// the rounded sum of the dp before it (hud_touch_pc.py's rule for the slices)
	const Int right = space.hi.x;
	const Int plateLeft = right - (Int)( width * perDp + 0.5f );
	setRegion( &out->plate, plateLeft, space.lo.y, right, space.hi.y );
	const Int rowTop = out->plate.lo.y + (Int)( PHONE_STRIP_ROW_DP * perDp + 0.5f );
	const Int rowFoot = rowTop + (Int)( m.height * perDp + 0.5f );
	Real at = m.padx;
	for( Int i = 0; i < count; i++ )
	{
		if( separated && i == split )
			at += m.sec;
		const Real w = chip[ i ] ? m.chip : m.key;
		const Int x0 = plateLeft + (Int)( ( at + PHONE_SLOT_GAP_DP / 2 ) * perDp + 0.5f );
		const Int x1 = plateLeft + (Int)( ( at + PHONE_SLOT_GAP_DP / 2 + w ) * perDp + 0.5f );
		setRegion( &out->items[ i ], x0, rowTop, x1, rowFoot );
		at += w + PHONE_SLOT_GAP_DP;
	}
	out->count = count;
	out->split = MAX( 0, MIN( split, count ) );
	// the bottom's middle stays the world's: at least HUD_PHONE_OPEN_MIDDLE_DP between the space's left and
	// the plate (the minimap's frame, or the left safe line with the map folded)
	return plateLeft >= space.lo.x + (Int)( HUD_PHONE_OPEN_MIDDLE_DP * perDp + 0.5f );
}

//-------------------------------------------------------------------------------------------------
void HudPhonePowerTrayLayout( const HudLayoutRects &hud, Int count, HudPhonePowerTray *out )
{
	memset( out, 0, sizeof( *out ) );
	count = MIN( count, (Int)HUD_PHONE_POWER_CELLS );
	if( !hud.phone || count <= 0 )
		return;
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	const Real trayEnd = 22.0f, cellPitch = 74.0f, trayRightEnd = 8.0f, rowPitch = 84.0f, cellTop = 8.0f, cell = 70.0f;
	const Int right = hud.phoneGeneralPlate.hi.x;
	const Real room = ( right - hud.phoneTopMoney.hi.x ) / perDp - trayEnd - trayRightEnd - PHONE_TRAY_GAP_DP;
	out->perRow = MAX( 1, (Int)( room / cellPitch ) );
	out->rows = ( count + out->perRow - 1 ) / out->perRow;
	out->count = count;
	for( Int i = 0; i < count; i++ )
	{
		const Int row = i / out->perRow, place = i % out->perRow;
		const Int inRow = MIN( out->perRow, count - row * out->perRow );
		const Real top = row * rowPitch;
		const Real left = -( trayRightEnd + inRow * cellPitch + trayEnd );		// dp from the safe line
		const Int y = hud.phoneGeneralPlate.hi.y + px( top );
		setRegion( &out->row[ row ], right + px( left ), y, right, y + px( 90.0f ) );
		const Int x = right + px( left + trayEnd + place * cellPitch );
		setRegion( &out->cells[ i ], x, y + px( cellTop ), x + px( cell ), y + px( cellTop + cell ) );
		setRegion( &out->wells[ i ], out->cells[ i ].lo.x + px( 4.0f ), out->cells[ i ].lo.y + px( 4.0f ),
			out->cells[ i ].lo.x + px( 66.0f ), out->cells[ i ].lo.y + px( 52.0f ) );
	}
}

//-------------------------------------------------------------------------------------------------
Int HudPhoneClockLayout( const HudLayoutRects &hud, Bool gla, Int count, IRegion2D *cells, IRegion2D *wells, IRegion2D *labels )
{
	count = MIN( count, (Int)HUD_PHONE_CLOCK_CELLS );
	if( !hud.phone || count <= 0 )
		return 0;
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	// hud_touch_pc.py's ClockCell: 52 x 48, the picture's glass 4 in from the sides and top down to the figure's
	// dark well (CLOCK_BAND 15 over the 4 of frame at the foot).  No taller: the keel's foot is 52 dp down and the
	// focus area starts 101 dp down a 460.8 dp screen, so a cell under it has 49 dp
	const Real cellW = 52.0f, cellH = 48.0f, gap = 2.0f, window = 4.0f, labelTop = 30.5f, labelSide = 5.0f;
	const Int middle = ( hud.phoneTopMoney.lo.x + hud.phoneTopMoney.hi.x ) / 2;
	const Int left = middle - px( count * cellW + ( count - 1 ) * gap ) / 2;
	// hung from the side's own keel: the GLA's is the money's glass alone, shorter
	const Int top = hud.phoneTopMoney.lo.y + px( gla ? PHONE_KEEL_GLA_H_DP : PHONE_KEEL_H_DP );
	for( Int i = 0; i < count; i++ )
	{
		const Int x = left + px( i * ( cellW + gap ) );
		setRegion( &cells[ i ], x, top, x + px( cellW ), top + px( cellH ) );
		setRegion( &wells[ i ], x + px( window ), top + px( window ), x + px( cellW - window ), top + px( labelTop - 1.5f ) );
		setRegion( &labels[ i ], x + px( labelSide ), top + px( labelTop ), x + px( cellW - labelSide ), top + px( cellH - window ) );
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
Bool HudPhoneRibbonSlot( const HudLayoutRects &hud, IRegion2D *slot, Bool *compact )
{
	if( !hud.phone )
		return FALSE;
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	// the keel's wing and the pod's corner reach 8 dp past the plates, and the clock keeps 4 dp of air past them
	const Int gap = px( 8.0f ), air = px( 12.0f ), height = px( (Real)HUD_PHONE_CLOCK_H_DP );
	const Int roomLeft = hud.phoneTopMoney.hi.x + air, roomRight = hud.phoneGeneralPlate.lo.x - air;
	const Int wide = px( (Real)HUD_PHONE_CLOCK_W_DP ), narrow = px( (Real)HUD_PHONE_CLOCK_COMPACT_W_DP );
	if( compact != NULL )
		*compact = roomRight - roomLeft < wide;
	const Int width = roomRight - roomLeft >= wide ? wide : narrow;
	if( roomRight - roomLeft >= width )
	{
		const Int x0 = ( roomLeft + roomRight - width ) / 2;
		setRegion( slot, x0, hud.phoneTopMoney.lo.y, x0 + width, hud.phoneTopMoney.lo.y + height );
		return TRUE;
	}
	// 16:9 with chat and the beacon in the pods leaves the ribbon about 31 dp: hung from the left pod's foot then,
	// right of the squad tabs and short of the middle of the map (TouchControls_focusArea)
	const Int tabsRight = hud.squadTabCount > 0 ? MAX( hud.squadRail.hi.x, hud.squadTabs[ 0 ].hi.x ) : hud.squadRail.hi.x;
	const IRegion2D focus = TouchControls_focusArea( hud.screen.hi.x, hud.screen.hi.y );
	const Int x0 = tabsRight + gap, y0 = hud.phoneMenuPlate.hi.y;
	setRegion( slot, x0, y0, x0 + narrow, y0 + height );
	return slot->hi.x <= focus.lo.x - gap;
}

//-------------------------------------------------------------------------------------------------
void HudPhoneCardAt( const HudLayoutRects &hud, const IRegion2D &key, const ICoord2D &cardSize, ICoord2D *at )
{
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	const Int lift = (Int)( PHONE_CARD_LIFT_DP * perDp + 0.5f );
	const Int left = hud.radar.lo.x, right = hud.generalButton.hi.x;
	const Int podsFoot = MAX( hud.phoneMenuPlate.hi.y, hud.phoneGeneralPlate.hi.y );
	auto underKeyRight = [ & ]() { return MAX( left, MIN( key.hi.x, right ) - cardSize.x ); };
	if( key.hi.y <= podsFoot )
	{
		// a key in the top pods: the card's head under the pods, its right edge on the key's
		at->y = podsFoot + lift;
		at->x = underKeyRight();
	}
	else if( key.lo.y + key.hi.y < hud.screen.lo.y + hud.screen.hi.y )
	{
		// a power cell hanging under the right pod: the card left of the column, its head level with the key's
		at->x = MAX( left, key.lo.x - lift - cardSize.x );
		at->y = MAX( podsFoot + lift, MIN( key.lo.y, hud.phoneStripSpace.lo.y - lift - cardSize.y ) );
	}
	else if( key.hi.x <= hud.phoneSelectStep.lo.x )
	{
		// a strip key left of the type row: its foot over the strip's top
		at->y = MAX( 0, hud.phoneStripSpace.lo.y - lift - cardSize.y );
		at->x = underKeyRight();
	}
	else
	{
		// a type key or a strip key under the step: its foot over the step
		at->y = MAX( 0, hud.phoneSelectStep.lo.y - lift - cardSize.y );
		at->x = underKeyRight();
	}
}

//-------------------------------------------------------------------------------------------------
void HudPhoneDrawerLayout( const HudLayoutRects &hud, Bool gla, HudPhoneDrawer *out )
{
	memset( out, 0, sizeof( *out ) );
	if( !hud.phone )
		return;
	const Real perDp = hud.scale / PHONE_TEXT_SCALE;
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	// the safe lines, as HudLayoutForPhone keeps them: the squads' rail on the left, BUILD on the right
	const Int left = hud.squadRail.lo.x + px( PHONE_RAIL_LEFT_DP );
	const Int right = hud.buildButton.hi.x;
	const Int top = hud.phoneMenuPlate.lo.y;
	setRegion( &out->sheet, left, 0, hud.screen.hi.x, hud.screen.hi.y );

	// the header: close, the builder, the title in the middle, the page key and the money at the right
	const Int inner = left + px( DRAWER_EDGE_DP );
	const Int headTop = top + px( DRAWER_HEAD_TOP_DP );
	setRegion( &out->close, inner + px( DRAWER_HEAD_GAP_DP ), headTop,
		inner + px( DRAWER_HEAD_GAP_DP + DRAWER_CLOSE_W_DP ), headTop + px( DRAWER_CLOSE_H_DP ) );
	setRegion( &out->builder, out->close.hi.x + px( DRAWER_HEAD_GAP_DP ), headTop + 1,
		out->close.hi.x + px( DRAWER_HEAD_GAP_DP + DRAWER_BUILDER_W_DP ), headTop + 1 + px( DRAWER_BUILDER_H_DP ) );
	const Int moneyW = px( gla ? DRAWER_MONEY_GLA_W_DP : DRAWER_MONEY_W_DP );
	setRegion( &out->money, right - moneyW, headTop + px( 4.0f ), right, headTop + px( 4.0f + DRAWER_MONEY_H_DP ) );
	setRegion( &out->page, out->money.lo.x - px( DRAWER_HEAD_GAP_DP + DRAWER_PAGE_W_DP ), headTop,
		out->money.lo.x - px( DRAWER_HEAD_GAP_DP ), headTop + px( DRAWER_CLOSE_H_DP ) );
	setRegion( &out->title, out->builder.hi.x + px( DRAWER_HEAD_GAP_DP ), headTop, out->page.lo.x - px( DRAWER_HEAD_GAP_DP ),
		headTop + px( DRAWER_CLOSE_H_DP ) );

	// a bed a category, its tiles after the plaque's seat, as many as stand before the bed's right end
	const Int tilesLeft = inner + px( DRAWER_BED_SEAT_DP );
	const Real room = ( right - tilesLeft ) / perDp - DRAWER_BED_END_DP + DRAWER_TILE_GAP_DP;
	out->perRow = MAX( 1, MIN( (Int)HUD_PHONE_DRAWER_PER_ROW, (Int)( room / ( DRAWER_TILE_W_DP + DRAWER_TILE_GAP_DP ) ) ) );
	for( Int row = 0; row < HUD_PHONE_DRAWER_ROWS; row++ )
	{
		const Int y = top + px( DRAWER_ROWS_TOP_DP + row * ( DRAWER_BED_H_DP + DRAWER_BED_GAP_DP ) );
		setRegion( &out->bed[ row ], inner, y, right, y + px( DRAWER_BED_H_DP ) );
		setRegion( &out->plaque[ row ], inner + px( DRAWER_PLAQUE_X_DP ), y + px( DRAWER_PLAQUE_Y_DP ),
			inner + px( DRAWER_PLAQUE_X_DP + 80.0f ), y + px( DRAWER_PLAQUE_Y_DP + 114.0f ) );
		for( Int i = 0; i < out->perRow; i++ )
		{
			const Int x = tilesLeft + px( i * ( DRAWER_TILE_W_DP + DRAWER_TILE_GAP_DP ) );
			setRegion( &out->tiles[ row ][ i ], x, y + px( DRAWER_TILE_Y_DP ), x + px( DRAWER_TILE_W_DP ), y + px( DRAWER_TILE_Y_DP + DRAWER_TILE_H_DP ) );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void HudLayoutForPhone( Int screenWidth, Int screenHeight, Int insetLeft, Int insetTop, Int insetRight, Int insetBottom,
												HudLayoutRects *out, Bool commKeys )
{
	if( out == NULL )
		return;
	memset( out, 0, sizeof( *out ) );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return;

	const Real perDp = TouchUI_pixelsPerDpOn( screenWidth, screenHeight );
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	const Int key = px( PHONE_POD_KEY_DP );

	out->phone = TRUE;
	out->phoneCompact = screenWidth < px( PHONE_COMPACT_BELOW_DP );
	out->scale = perDp * PHONE_TEXT_SCALE;
	setRegion( &out->screen, 0, 0, screenWidth, screenHeight );
	out->world = out->screen;
	out->area = out->screen;

	// the safe area: the keys stay inside it, the steel runs to the screen's edges
	const Int left = MAX( insetLeft, px( TOUCH_SIDE_INSET_DP ) );
	const Int right = screenWidth - MAX( insetRight, px( TOUCH_SIDE_INSET_DP ) );
	const Int top = MAX( insetTop, 0 );
	const Int foot = screenHeight - MAX( insetBottom, px( PHONE_FOOT_DP ) );

	// The pods in the top corners, far from the thumb: menu, the radar's scope and alert at the left, the
	// powers and the general at the right; their steel runs off the screen's edges
	const Int keyTop = top + px( PHONE_POD_KEY_TOP_DP );
	auto podKey = [ & ]( IRegion2D *r, Int x, Int w ) { setRegion( r, x, keyTop, x + w, keyTop + key ); };
	// with other players in the match each pod takes a key more (PodLeftWide, PodRightWide): chat after the
	// alert, the beacon before the powers
	out->phoneCommKeys = commKeys;
	setRegion( &out->phoneMenuPlate, left, top, left + px( commKeys ? PHONE_POD_LEFT_WIDE_W_DP : PHONE_POD_LEFT_W_DP ),
		top + px( PHONE_POD_FOOT_DP ) );
	podKey( &out->menuButton, left + px( PHONE_MENU_X_DP ), key );
	podKey( &out->scopeButton, left + px( PHONE_SCOPE_X_DP ), px( PHONE_SCOPE_W_DP ) );
	podKey( &out->alertButton, left + px( PHONE_ALERT_X_DP ), key );
	setRegion( &out->phoneGeneralPlate, right - px( commKeys ? PHONE_POD_RIGHT_WIDE_W_DP : PHONE_POD_RIGHT_W_DP ), top, right,
		top + px( PHONE_POD_FOOT_DP ) );
	const Real shift = commKeys ? PHONE_POD_KEY_PITCH_DP : 0.0f;
	podKey( &out->camButton, out->phoneGeneralPlate.lo.x + px( PHONE_CAM_X_DP + shift ), key );
	podKey( &out->powersButton, out->phoneGeneralPlate.lo.x + px( PHONE_POWERS_X_DP + shift ), key );
	podKey( &out->generalButton, out->phoneGeneralPlate.lo.x + px( PHONE_GENERAL_X_DP + shift ), key );
	if( commKeys )
	{
		podKey( &out->chatButton, left + px( PHONE_CHAT_X_DP ), key );
		podKey( &out->beaconButton, out->phoneGeneralPlate.lo.x + px( PHONE_CAM_X_DP ), key );
	}

	// The keel from the top's middle: the money in its glass over the power gauge
	const Int keelLeft = screenWidth / 2 - px( PHONE_KEEL_W_DP ) / 2;
	setRegion( &out->phoneTopMoney, keelLeft, top, keelLeft + px( PHONE_KEEL_W_DP ), top + px( PHONE_KEEL_H_DP ) );
	setRegion( &out->money, keelLeft + px( PHONE_KEEL_GLASS_X_DP ), top + px( PHONE_KEEL_GLASS_Y_DP ),
		keelLeft + px( PHONE_KEEL_W_DP - PHONE_KEEL_GLASS_X_DP ), top + px( PHONE_KEEL_TEXT_FOOT_DP ) );
	setRegion( &out->powerRail, keelLeft + px( PHONE_GAUGE_X0_DP ), top + px( PHONE_GAUGE_Y0_DP ),
		keelLeft + px( PHONE_GAUGE_X1_DP ), top + px( PHONE_GAUGE_Y1_DP ) );

	// The minimap at the bottom left, its frame running off the screen's left and foot
	const Int map = px( out->phoneCompact ? PHONE_MAP_COMPACT_DP : PHONE_MAP_DP );
	const Int rim = px( PHONE_MAP_RIM_DP );
	setRegion( &out->radar, left, foot - map, left + map, foot );
	setRegion( &out->phoneRadarTower, 0, foot - map - rim, left + map + rim, screenHeight );

	// FORCE and ROUTE over the frame, the one finger's Ctrl and Alt, drawn by TouchControls and only for a
	// selection they serve
	const Int target = px( TOUCH_TARGET_DP );
	const Int orderGap = px( PHONE_ORDER_GAP_DP );
	const Int orderFoot = out->phoneRadarTower.lo.y - orderGap;
	for( Int i = 0; i < HUD_PHONE_ORDER_KEYS; i++ )
	{
		const Int x = left + i * ( target + orderGap );
		setRegion( &out->phoneOrderKeys[ i ], x, orderFoot - target, x + target, orderFoot );
	}

	// The tower at the bottom right, under the right thumb on every aspect: ADD (the latched Shift, a socket of
	// its own so it never takes a command's slot), the idle builder, infantry, vehicle and aircraft on its step
	// and select army last, over BUILD at the foot
	const Int towerLeft = right - px( PHONE_TOWER_W_DP );
	const Int towerTop = foot - px( PHONE_TOWER_H_DP );
	setRegion( &out->phoneGridTower, towerLeft, towerTop, right, foot );
	setRegion( &out->phoneSelectStep, towerLeft, towerTop, right, towerTop + px( PHONE_STEP_FOOT_DP ) );
	const Int stepTop = towerTop + px( PHONE_STEP_KEY_INSET_DP );
	auto stepKey = [ & ]( IRegion2D *r, Int slot )
	{
		const Int x = towerLeft + px( PHONE_STEP_KEY_INSET_DP + slot * PHONE_STEP_KEY_PITCH_DP );
		setRegion( r, x, stepTop, x + key, stepTop + key );
	};
	stepKey( &out->shiftButton, 0 );
	stepKey( &out->workerButton, 1 );
	setRegion( &out->selectKeys[ 0 ], right - key, stepTop, right, stepTop + key );		// the step's last, on its right end however the dp round
	for( Int i = 1; i < HUD_PHONE_SELECT_KEYS; i++ )
		stepKey( &out->selectKeys[ i ], i + 1 );
	setRegion( &out->buildButton, right - px( PHONE_BUILD_DP ), foot - px( PHONE_BUILD_DP ), right, foot );

	// The strip's room, from the minimap's frame to BUILD and one plate high off the foot, which clears the
	// tower's step; the world above it is the play area
	const HudPhoneStripMetrics strip = HudPhoneStripMetricsFor( out->phoneCompact );
	const Int stripTop = foot - px( strip.height + 2 * PHONE_STRIP_ROW_DP );
	setRegion( &out->phoneStripSpace, out->phoneRadarTower.hi.x + px( PHONE_STRIP_MAP_GAP_DP ), stripTop,
		out->buildButton.lo.x - px( PHONE_STRIP_BUILD_GAP_DP ), foot );
	// a selection too long to leave the bottom middle open beside the minimap folds the map away (mockups 1, 2
	// and 2b) and the strip may start at the left safe line
	setRegion( &out->phoneStripSpaceFolded, left, stripTop, out->phoneStripSpace.hi.x, foot );
	setRegion( &out->phoneBody, 0, stripTop, screenWidth, screenHeight );
	setRegion( &out->play, 0, 0, screenWidth, stripTop );

	// A factory's queue over the strip from its room's left, a chip each, short of the tower
	const Int cellW = px( strip.chip );
	const Int pitch = px( strip.chip + PHONE_SLOT_GAP_DP );
	const Int trayFoot = stripTop - px( PHONE_TRAY_GAP_DP );
	const Int trayTop = trayFoot - px( strip.height );
	const Int trayLeft = out->phoneStripSpace.lo.x;
	const Int trayRoom = towerLeft - px( PHONE_TRAY_GAP_DP + strip.padx ) - trayLeft;		// its plate's right end clear too
	out->trayCellCount = MAX( 0, MIN( (Int)HUD_TRAY_CELLS, ( trayRoom + pitch - cellW ) / pitch ) );
	for( Int i = 0; i < out->trayCellCount; i++ )
		setRegion( &out->trayCells[ i ], trayLeft + i * pitch, trayTop, trayLeft + i * pitch + cellW, trayFoot );
	if( out->trayCellCount > 0 )
		setRegion( &out->tray, trayLeft, trayTop, out->trayCells[ out->trayCellCount - 1 ].hi.x, trayFoot );

	// The squads on a rail down the left edge from the left pod's foot, as many tabs as stand with the rail's
	// foot (a tab's pitch, then RailB) PHONE_TAB_CLEAR_DP over the minimap's frame; squadTabCountClear of them
	// with the rail's foot on the order keys' tops and each tab as far over their word plates, the ones that
	// show while FORCE and ROUTE do
	const Int railTop = out->phoneMenuPlate.hi.y;
	const Int firstTab = railTop + px( PHONE_RAIL_CAP_DP );
	const Int plateTop = out->phoneOrderKeys[ 0 ].lo.y - px( PHONE_ORDER_PLATE_DP + PHONE_TAB_CLEAR_DP );
	const Int frameTop = out->phoneRadarTower.lo.y - px( PHONE_TAB_CLEAR_DP );
	while( out->squadTabCount < HUD_PHONE_SQUAD_TABS )
	{
		const Int y = firstTab + px( out->squadTabCount * PHONE_TAB_PITCH_DP );
		const Int railFoot = y + px( PHONE_TAB_PITCH_DP + PHONE_RAIL_FOOT_DP );
		if( railFoot > frameTop )
			break;
		if( y + px( PHONE_TAB_H_DP ) <= plateTop && railFoot <= out->phoneOrderKeys[ 0 ].lo.y )
			out->squadTabCountClear = out->squadTabCount + 1;
		setRegion( &out->squadTabs[ out->squadTabCount++ ], left + px( PHONE_TAB_X0_DP ), y, left + px( PHONE_TAB_X1_DP ), y + px( PHONE_TAB_H_DP ) );
	}
	setRegion( &out->squadRail, left - px( PHONE_RAIL_LEFT_DP ), railTop, left + px( PHONE_RAIL_RIGHT_DP ),
		firstTab + px( out->squadTabCount * PHONE_TAB_PITCH_DP + PHONE_RAIL_FOOT_DP ) );
}


Display::Display()
{
	m_viewList = NULL;
	m_width = 0;
	m_height = 0;
	m_bitDepth = 0;
	m_windowed = FALSE;
	m_videoBuffer = NULL;
	m_videoStream = NULL;
	m_debugDisplayCallback = NULL;
	m_debugDisplayUserData = NULL;
	m_debugDisplay = NULL;
	m_letterBoxFadeLevel = 0;
	m_letterBoxEnabled = FALSE;
	m_letterBoxAspect = 16.0f / 9.0f;
	m_cinematicText = AsciiString::TheEmptyString;
	m_cinematicFont = NULL;
	m_cinematicTextFrames = 0;  
	m_movieHoldTime	= -1;
	m_copyrightHoldTime = -1;
	m_elapsedMovieTime = 0;
	m_elapsedCopywriteTime = 0;
	m_copyrightDisplayString = NULL;

	// Added by Sadullah Nader
	// Initializations missing and needed
	m_currentlyPlayingMovie.clear();
	m_letterBoxFadeStartTime = 0;
	// End Add
}

/**
 * Destructor for the Display.  Destroy all views attached to it.
 */
Display::~Display()
{

	stopMovie();
	// delete all our views if present
	deleteViews();
	// before the string manager goes (GameClient's destructor deletes this first)
	freeDeferred();

}

/**
	* Delete all views in the Display
	*/
void Display::deleteViews( void )
{
	View *v, *next;

	for( v = m_viewList; v; v = next )
	{
		next = v->getNextView();
		delete v;
	}
	m_viewList = NULL;
}

/**
 * Attach the given view to the world
 * @todo Rethink the "attachView" notion...
 */
void Display::attachView( View *view )
{
	// prepend to head of list
	m_viewList = view->prependViewToList( m_viewList );
}

/**
 * The strings a recorded overlay freed (beginRecording), once nothing recorded can draw them
 */
void Display::freeDeferred( void )
{
	for( size_t i = 0; i < m_deferredFrees.size(); ++i )
		TheDisplayStringManager->freeDisplayString( m_deferredFrees[ i ] );
	m_deferredFrees.clear();
}

/**
 * Render all views of the world
 */
void Display::drawViews( void )
{

	for( View *v = m_viewList; v; v = v->getNextView() )
		v->drawView();

}

/**
 * Updates all views of the world.  This forces state variables
   to refresh without actually drawing anything.
 */
void Display::updateViews( void )
{

	for( View *v = m_viewList; v; v = v->getNextView() )
		v->updateView();

}

/// Redraw the entire display
void Display::draw( void )
{
	// redraw all views
	drawViews();
	
	// redraw the in-game user interface
	/// @todo Switch between in-game and shell interfaces

}

/** Sets screen resolution/mode*/
Bool Display::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	//Get old values
	UnsignedInt oldDisplayHeight=getHeight();
	UnsignedInt oldDisplayWidth=getWidth();
	Int oldViewWidth=TheTacticalView->getWidth();
	Int oldViewHeight=TheTacticalView->getHeight();
	Int oldViewOriginX,oldViewOriginY;
	TheTacticalView->getOrigin(&oldViewOriginX,&oldViewOriginY);

	setWidth(xres);
	setHeight(yres);

	//Adjust view to match previous proportions
	TheTacticalView->setWidth((Real)oldViewWidth/(Real)oldDisplayWidth*(Real)xres);
	TheTacticalView->setHeight((Real)oldViewHeight/(Real)oldDisplayHeight*(Real)yres);
	TheTacticalView->setOrigin((Real)oldViewOriginX/(Real)oldDisplayWidth*(Real)xres,
	(Real)oldViewOriginY/(Real)oldDisplayHeight*(Real)yres);
	return TRUE;
}

// Display::setWidth ==========================================================
/** Set the width of the display */
//=============================================================================
void Display::setWidth( UnsignedInt width )
{

	// set the new width
	m_width = width;

	// set the new mouse limits
	if( TheMouse )
		TheMouse->setMouseLimits();

}  // end setWidth

// Display::setHeight =========================================================
/** Set the height of the display */
//=============================================================================
void Display::setHeight( UnsignedInt height )
{

	// se the new height
	m_height = height;

	// set the new mouse limits
	if( TheMouse )
		TheMouse->setMouseLimits();

}  // end setHeight

//============================================================================
// Display::playLogoMovie
// minMovieLength is in milliseconds
// minCopyrightLength
//============================================================================

void Display::playLogoMovie( AsciiString movieName, Int minMovieLength, Int minCopyrightLength )
{
	
	stopMovie();

	m_videoStream = TheVideoPlayer->open( movieName );

	if ( m_videoStream == NULL )
	{
		return;
	}
	
	m_currentlyPlayingMovie = movieName;
	m_movieHoldTime = minMovieLength;
	m_copyrightHoldTime = minCopyrightLength;
	m_elapsedMovieTime = Clock_Milliseconds();  // we're using time get time becuase legal want's actual "Seconds"
	
	m_videoBuffer = createVideoBuffer();
	if (	m_videoBuffer == NULL || 
				!m_videoBuffer->allocate(	m_videoStream->width(), 
													m_videoStream->height())
		)
	{
		stopMovie();
		return;
	}
	
}

//============================================================================
// Display::playMovie
//============================================================================

void Display::playMovie( AsciiString movieName)
{
	
	stopMovie();



	m_videoStream = TheVideoPlayer->open( movieName );

	if ( m_videoStream == NULL )
	{
		return;
	}
	
	m_currentlyPlayingMovie = movieName;

	m_videoBuffer = createVideoBuffer();
	if (	m_videoBuffer == NULL || 
				!m_videoBuffer->allocate(	m_videoStream->width(), 
													m_videoStream->height())
		)
	{
		stopMovie();
		return;
	}
	
}

//============================================================================
// Display::stopMovie
//============================================================================

void Display::stopMovie( void )
{
	delete m_videoBuffer;
	m_videoBuffer = NULL;

	if ( m_videoStream )
	{
		m_videoStream->close();
		m_videoStream = NULL;
	}

	if (!m_currentlyPlayingMovie.isEmpty()) {
		//TheScriptEngine->notifyOfCompletedVideo(m_currentlyPlayingMovie); // Removing this sync-error cause MDC
		m_currentlyPlayingMovie = AsciiString::TheEmptyString;
	}
	if(m_copyrightDisplayString)
	{
		TheDisplayStringManager->freeDisplayString(m_copyrightDisplayString);
		m_copyrightDisplayString = NULL;
	}
	m_copyrightHoldTime = -1;
	m_movieHoldTime = -1;
}

//============================================================================
// Display::update
//============================================================================

void Display::update( void )
{
	if ( m_videoStream && m_videoBuffer )
	{
		if ( m_videoStream->isFrameReady())
		{
			m_videoStream->frameDecompress();
			m_videoStream->frameRender( m_videoBuffer );
			if( m_videoStream->frameIndex() != m_videoStream->frameCount() - 1)
				m_videoStream->frameNext();
			else if( m_copyrightHoldTime >= 0 ||m_movieHoldTime >= 0 )
			{
				if( m_elapsedCopywriteTime == 0 && m_elapsedCopywriteTime >= 0)
				{
					//display the copyrighttext;		
					if(m_copyrightDisplayString)
						m_copyrightDisplayString->deleteInstance();
					m_copyrightDisplayString = TheDisplayStringManager->newDisplayString();
					m_copyrightDisplayString->setText(TheGameText->fetch("GUI:EACopyright"));
					if (TheGlobalLanguageData && TheGlobalLanguageData->m_copyrightFont.name.isNotEmpty())
					{	FontDesc	*fontdesc=&TheGlobalLanguageData->m_copyrightFont;
						m_copyrightDisplayString->setFont(TheFontLibrary->getFont(fontdesc->name,
							TheGlobalLanguageData->adjustFontSize(fontdesc->size),
							fontdesc->bold));	
					}
					else
						m_copyrightDisplayString->setFont(TheFontLibrary->getFont("Courier", 
						TheGlobalLanguageData->adjustFontSize(12), TRUE));	
					m_elapsedCopywriteTime = Clock_Milliseconds();
				}
				if(m_movieHoldTime + m_elapsedMovieTime < Clock_Milliseconds() && 
						m_copyrightHoldTime + m_elapsedCopywriteTime < Clock_Milliseconds())
				{
					m_movieHoldTime = -1;
					m_elapsedMovieTime = 0;
					m_elapsedCopywriteTime = 0;
					m_copyrightHoldTime = -1;
				}
			}
			else
			{
				stopMovie();
			}
		}
	}
}

//============================================================================
// Display::reset
//============================================================================

void Display::reset()
{
	//Remove letterbox border that may have been enabled by a script
	m_letterBoxFadeLevel = 0;
	m_letterBoxEnabled = FALSE;
	stopMovie();
	freeDeferred();

	// Reset all views that need resetting
	for( View *v = m_viewList; v; v = v->getNextView() )
		v->reset();
}

//============================================================================
// Display::isMoviePlaying
//============================================================================

Bool Display::isMoviePlaying(void)
{
	return m_videoStream != NULL && m_videoBuffer != NULL;
}

//============================================================================
// Display::setDebugDisplayCallback
//============================================================================

void Display::setDebugDisplayCallback( DebugDisplayCallback *callback, void *userData )
{
	m_debugDisplayCallback = callback;
	m_debugDisplayUserData = userData;
}

//============================================================================
// Display::getDebugDisplayCallback
//============================================================================

Display::DebugDisplayCallback *Display::getDebugDisplayCallback()
{
	return m_debugDisplayCallback;
}
