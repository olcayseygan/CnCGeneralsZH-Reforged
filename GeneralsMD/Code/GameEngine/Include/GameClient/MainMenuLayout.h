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

// FILE: MainMenuLayout.h /////////////////////////////////////////////////////////////////////////
//
// The main menu's geometry, with no window and no font, so a test can check it at any screen size:
// the rail on the right and the panels it opens to its left (docs/plans/MENU-REDESIGN.md, package 4;
// the rects are experiments/proofs/2026-11-24/screens/main-menu/README-main-menu.md in the wrapper).
// Every number is at 1080 on the 1920 board.  The menu stands on one scale, the screen's height over
// 1080, anchored to the screen's right edge, so the rail keeps its size and its 32 px off the edge at
// 21:9 and 4:3 alike and the shell map fills whatever is left.  MainMenu.cpp places and draws by it.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MAINMENULAYOUT_H_
#define _MAINMENULAYOUT_H_

#include "Lib/BaseType.h"

namespace MainMenuLayout
{
	const Int BOARD_WIDTH = 1920;
	const Int BOARD_HEIGHT = 1080;

	// the rail: 552 wide, 32 off the right edge, 28 off the top, its height by what it holds
	const Int RAIL_LEFT = 1336;
	const Int RAIL_RIGHT = 1888;
	const Int RAIL_TOP = 28;
	const Int RAIL_PAD = 28;											///< content inset: 1364 to 1860
	const Int CONTENT_LEFT = RAIL_LEFT + RAIL_PAD;
	const Int CONTENT_RIGHT = RAIL_RIGHT - RAIL_PAD;
	const Int FAMILY_TOP = 56;										///< the family line and the version, 18 tall
	const Int WORDMARK_TOP = 84;									///< 60 tall
	const Int HEADER_RULE = 156;									///< 2 tall
	const Int LIST_TOP = 180;											///< a sub-list's caption, or the first button
	const Int CAPTION_STEP = 34;
	const Int BUTTON_HEIGHT = 64;									///< 8 apart: every gap on the screen is on the 8 px grid
	const Int BUTTON_STEP = 72;
	const Int SPLIT = 24;													///< the air before the leaving button
	const Int RAIL_FOOT = 28;											///< under the leaving button

	// a panel the rail opens stands 48 to its left
	const Int PANEL_GAP = 48;
	const Int PANEL_RIGHT = RAIL_LEFT - PANEL_GAP;
	const Int PANEL_PAD = 28;
	const Int PANEL_TITLE_STEP = 68;							///< the title, then the lit rule
	const Int PANEL_HEAD = PANEL_PAD + PANEL_TITLE_STEP + 2 + 24;

	const Int CAMPAIGN_WIDTH = 472;
	const Int CAMPAIGN_LEFT = PANEL_RIGHT - CAMPAIGN_WIDTH;
	const Int TAB_HEIGHT = 44;
	const Int TAB_GAP = 8;
	const Int LABEL_STEP = 32;										///< MISSION, DIFFICULTY: the label and its air
	const Int TILE_HEIGHT = 72;
	const Int TILE_GAP = 8;
	const Int SECTION_GAP = 24;
	const Int KEY_GAP = 8;

	// the Mods panel (B, Spotlight, 2026-12-07): the shown mode's painting large over a strip of five
	// 16:9 cards, as wide as the screen leaves left of the rail, 32 off its left edge, 1256 at most
	const Int MODE_CARDS = 5;											///< Direct Strike, Apocalypse, Art of Defense, King of the Hill, Deathmatch
	const Int MODS_EDGE = 32;											///< off the screen's left edge
	const Int MODS_MAX_WIDTH = 1256;							///< 32 to 1288 on the 1920 board
	const Int MODS_BOTTOM_MOST = 1052;
	const Int CARD_GAP = 12;
	const Int HERO_GAP = 16;											///< between the painting and the strip

	const Int TOOLTIP_HEIGHT = 42;
	const Int TOOLTIP_OFF = 38;										///< the card's right edge this far left of what it names
	const Int TOOLTIP_UNDER = 14;									///< or this far under a panel

	struct Rect { Int left, top, right, bottom; };

	inline Rect rect( Int left, Int top, Int right, Int bottom )
	{
		Rect r = { left, top, right, bottom };
		return r;
	}

	/// the rail's height holding items buttons and the leaving one, with a caption over them or not
	inline Int railHeight( Bool caption, Int items )
	{
		const Int rows = items + 1;
		return ( LIST_TOP - RAIL_TOP ) + ( caption ? CAPTION_STEP : 0 ) + rows * BUTTON_HEIGHT
			+ ( rows - 1 ) * ( BUTTON_STEP - BUTTON_HEIGHT ) + SPLIT + RAIL_FOOT;
	}

	inline Rect railRect( Bool caption, Int items )
	{
		return rect( RAIL_LEFT, RAIL_TOP, RAIL_RIGHT, RAIL_TOP + railHeight( caption, items ) );
	}

	/// button index of a rail of items; index == items is the leaving button, set apart
	inline Rect railButton( Bool caption, Int index, Int items )
	{
		Int top = LIST_TOP + ( caption ? CAPTION_STEP : 0 ) + index * BUTTON_STEP;
		if( index >= items )
			top += SPLIT - ( BUTTON_STEP - BUTTON_HEIGHT );
		return rect( CONTENT_LEFT, top, CONTENT_RIGHT, top + BUTTON_HEIGHT );
	}

	/// the campaign panel's rows: tabs when the side's original campaign is installed, mission tiles
	/// for a campaign (Generals' Challenge has none), the difficulty keys always
	struct CampaignPanel
	{
		Rect panel;
		Int tabsTop;				///< -1 without tabs
		Int missionLabel;		///< -1 without tiles
		Int tilesTop;
		Int difficultyLabel;
		Int keysTop;
	};

	inline CampaignPanel campaignPanel( Bool tabs, Bool tiles )
	{
		CampaignPanel p;
		Int y = RAIL_TOP + PANEL_HEAD;
		p.tabsTop = -1;
		p.missionLabel = -1;
		p.tilesTop = -1;
		if( tabs )
		{
			p.tabsTop = y;
			y += TAB_HEIGHT + SECTION_GAP;
		}
		if( tiles )
		{
			p.missionLabel = y;
			p.tilesTop = y + LABEL_STEP;
			y = p.tilesTop + TILE_HEIGHT + SECTION_GAP;
		}
		p.difficultyLabel = y;
		p.keysTop = y + LABEL_STEP;
		p.panel = rect( CAMPAIGN_LEFT, RAIL_TOP, PANEL_RIGHT, p.keysTop + BUTTON_HEIGHT + PANEL_PAD );
		return p;
	}

	/// the two tabs, Generals then Zero Hour, side by side over the content's width
	inline Rect campaignTab( Int index, Int top )
	{
		const Int left = CAMPAIGN_LEFT + PANEL_PAD, right = PANEL_RIGHT - PANEL_PAD;
		const Int half = ( right - left - TAB_GAP ) / 2;
		return index == 0 ? rect( left, top, left + half, top + TAB_HEIGHT ) : rect( right - half, top, right, top + TAB_HEIGHT );
	}

	/// mission tile index of count in one row, 8 apart
	inline Rect missionTile( Int index, Int count, Int top )
	{
		const Int left = CAMPAIGN_LEFT + PANEL_PAD, right = PANEL_RIGHT - PANEL_PAD;
		if( count < 1 )
			count = 1;
		const Real width = ( right - left - TILE_GAP * ( count - 1 ) ) / (Real)count;
		const Int x0 = left + (Int)( index * ( width + TILE_GAP ) + 0.5f );
		const Int x1 = left + (Int)( index * ( width + TILE_GAP ) + width + 0.5f );
		return rect( x0, top, x1, top + TILE_HEIGHT );
	}

	/// Easy, Medium, Hard in one row
	inline Rect difficultyKey( Int index, Int top )
	{
		const Int left = CAMPAIGN_LEFT + PANEL_PAD, right = PANEL_RIGHT - PANEL_PAD;
		const Real width = ( right - left - 2 * KEY_GAP ) / 3.0f;
		const Int x0 = left + (Int)( index * ( width + KEY_GAP ) + 0.5f );
		const Int x1 = left + (Int)( index * ( width + KEY_GAP ) + width + 0.5f );
		return rect( x0, top, x1, top + BUTTON_HEIGHT );
	}

	/// the board's x at a screen's left edge: 0 at 16:9, 480 at 4:3, -640 at 2560x1080
	inline Int boardLeft( Int screenWidth, Int screenHeight )
	{
		return BOARD_WIDTH - (Int)( screenWidth * (Real)BOARD_HEIGHT / screenHeight + 0.5f );
	}

	inline Int modsLeft( Int boardLeftX )
	{
		const Int left = boardLeftX + MODS_EDGE;
		return left > PANEL_RIGHT - MODS_MAX_WIDTH ? left : PANEL_RIGHT - MODS_MAX_WIDTH;
	}

	/// a strip card's height: 16:9 of its width
	inline Int modeCardHeight( Int boardLeftX )
	{
		const Int inner = PANEL_RIGHT - modsLeft( boardLeftX ) - 2 * PANEL_PAD;
		return (Int)( ( inner - ( MODE_CARDS - 1 ) * CARD_GAP ) / (Real)MODE_CARDS * 9.0f / 16.0f + 0.5f );
	}

	/// the painting: 16:9 of the panel's inside, never past the screen's foot, never ending above the
	/// rail's foot (at 4:3 it grows taller and the picture is cropped to it)
	inline Rect modsHero( Int railBottom, Int boardLeftX )
	{
		const Int left = modsLeft( boardLeftX ) + PANEL_PAD, right = PANEL_RIGHT - PANEL_PAD;
		const Int top = RAIL_TOP + PANEL_HEAD, under = HERO_GAP + modeCardHeight( boardLeftX ) + PANEL_PAD;
		Int height = (Int)( ( right - left ) * 9.0f / 16.0f + 0.5f );
		if( top + height + under > MODS_BOTTOM_MOST )
			height = MODS_BOTTOM_MOST - under - top;
		if( top + height + under < railBottom )
			height = railBottom - under - top;
		return rect( left, top, right, top + height );
	}

	/// the panel stands on the rail's top, beside it; Mods' green line runs straight in
	inline Rect modsPanel( Int railBottom, Int boardLeftX )
	{
		const Rect hero = modsHero( railBottom, boardLeftX );
		return rect( modsLeft( boardLeftX ), RAIL_TOP, PANEL_RIGHT, hero.bottom + HERO_GAP + modeCardHeight( boardLeftX ) + PANEL_PAD );
	}

	inline Rect modeCard( Int index, Int railBottom, Int boardLeftX )
	{
		const Rect hero = modsHero( railBottom, boardLeftX );
		const Real width = ( hero.right - hero.left - ( MODE_CARDS - 1 ) * CARD_GAP ) / (Real)MODE_CARDS;
		const Int x0 = hero.left + (Int)( index * ( width + CARD_GAP ) + 0.5f );
		const Int x1 = hero.left + (Int)( index * ( width + CARD_GAP ) + width + 0.5f );
		const Int top = hero.bottom + HERO_GAP;
		return rect( x0, top, x1, top + modeCardHeight( boardLeftX ) );
	}

	/// a length at 1080 on a screen this many pixels tall
	inline Int length( Real at1080, Int screenHeight )
	{
		const Int n = (Int)( at1080 * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
		return n == 0 && at1080 > 0.0f ? 1 : n;
	}

	/// a board x at 1080 on a screen: measured from the right edge at the height's scale
	inline Int screenX( Int x1080, Int screenWidth, Int screenHeight )
	{
		return screenWidth - (Int)( ( BOARD_WIDTH - x1080 ) * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
	}

	inline Int screenY( Int y1080, Int screenHeight )
	{
		return (Int)( y1080 * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
	}

	inline Rect onScreen( const Rect &r, Int screenWidth, Int screenHeight )
	{
		return rect( screenX( r.left, screenWidth, screenHeight ), screenY( r.top, screenHeight ),
			screenX( r.right, screenWidth, screenHeight ), screenY( r.bottom, screenHeight ) );
	}
}

#endif // _MAINMENULAYOUT_H_
