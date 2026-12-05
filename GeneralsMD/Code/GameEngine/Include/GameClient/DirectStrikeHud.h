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

// FILE: DirectStrikeHud.h ////////////////////////////////////////////////////////////////////////////////
//
// The Direct Strike HUD (docs/plans/DIRECT-STRIKE.md in the wrapper): on a lane map it takes the command bar's
// place.  A seated player gets the owner's design 2 of 2026-11-30: the side's own bar without its right box,
// the lane on the radar, the cards in the build grid, the wave clock in the command tabs and the front in
// the power bar; a watcher gets the floating top of 2026-11-21.  Few words: numbers, pictures and colour,
// names in tooltips.  Drawn in code at the render's sync point like GroupPanel; every purchase goes out as
// MSG_DIRECTSTRIKE_ORDER and the logic checks it again.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __DIRECTSTRIKEHUD_H_
#define __DIRECTSTRIKEHUD_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

/// the HUD is up: a lane map in a match, the command bar hidden for it
Bool DirectStrikeHud_isShowing( void );

/// from InGameUI::preDraw: the placement ghost, and the command bar kept down
void DirectStrikeHud_preDraw( void );

/// from InGameUI::postDraw: the whole HUD
void DirectStrikeHud_draw( void );

/** A mouse press at `mouse` (PlaceEventTranslator, before placement and selection): TRUE when the
	* HUD took it, a click on one of its boxes, a card picked up, a placement or a plot unit picked up.
	* `right` is the right button, which drops whatever is held. */
Bool DirectStrikeHud_press( const ICoord2D *mouse, Bool right );

/** The left button let go after a press the HUD took: a card dragged onto the plot is bought there,
	* a plot unit dragged to another slot moves, one dragged back onto the hand is sold. */
void DirectStrikeHud_release( const ICoord2D *mouse );

/// Escape: drops a card, a picked up unit and the open panels; TRUE if it dropped one
Bool DirectStrikeHud_escape( void );

/// the command centre key (and Home): the camera to the player's own plot; FALSE off a lane map
Bool DirectStrikeHud_viewHome( void );

/// Tab down or up (MetaEventTranslator): while held, every other seat's income and plot down the right edge
void DirectStrikeHud_holdScoreboard( Bool held );

/** The abilities panel over the abilities key: one row a roster unit's button the director presses,
	* its switch sending DIRECTSTRIKE_ORDER_ABILITY.  Closed by default, by Escape and by a right click. */
Bool DirectStrikeHud_abilitiesPanelIsOpen( void );
void DirectStrikeHud_abilitiesPanelSetOpen( Bool open );

/// the camera turned side-on to the lane, the team's own end on the left (the owner's rule of 2026-11-21)
void DirectStrikeHud_turnToLane( Int team );

/// the block the armed card or carried unit would take on the ground, for the terrain pass's wash; FALSE while nothing is held over the plot
Bool DirectStrikeHud_heldFootprint( Coord2D *centre, Real *half, Bool *legal );

/** For a script driving the HUD with the mouse (the control socket's `lanehud`): JSON members naming
	* the local player's team and seat, the jets the strip map last showed in the air, the screen point
	* at the middle of his slot (grid, column, row), where the camera
	* stands now, and the chips of the row the last draw raised over a plot unit, each as
	* [kind, x, y, w, h] with kind 0 rank, 1 upgrade, 2 passenger, 3 room.  Client only. */
void DirectStrikeHud_describe( Int grid, Int col, Int row, char *out, Int size );

/* The touch HUD's way in (TouchControls.cpp).  Under touch this HUD draws nothing and takes no press; the
	 touch fans list what its bar sells, the crosshair is its pointer, and every purchase still goes out as
	 MSG_DIRECTSTRIKE_ORDER through the same calls. */
class ThingTemplate;
class Image;

enum DirectStrikeTouchKind { DSTOUCH_CARD, DSTOUCH_TECH, DSTOUCH_INCOME, DSTOUCH_UPGRADES, DSTOUCH_UPGRADE, DSTOUCH_SCAN, DSTOUCH_READY, DSTOUCH_RANK, DSTOUCH_SELL };
enum DirectStrikeTouchList { DSTOUCH_LIST_CARDS, DSTOUCH_LIST_SHOP, DSTOUCH_LIST_UPGRADES, DSTOUCH_LIST_UNIT };
enum DirectStrikeTouchHold { DSTOUCH_HOLD_NONE, DSTOUCH_HOLD_CARD, DSTOUCH_HOLD_UNIT, DSTOUCH_HOLD_UNDER };

struct DirectStrikeTouchItem
{
	Int kind;												///< DirectStrikeTouchKind
	Int value;											///< the tier or level bought, the upgrade's index, the plot unit's index
	const ThingTemplate *thing;			///< a card's unit
	const Image *picture;
	Int cost;
	Bool usable;
	UnicodeString name;
};

struct DirectStrikeTouchInfo { Int money, income, seconds, wave; Bool ready; };

/// a seated player's lane HUD is up
Bool DirectStrikeHud_touchSeated( void );
/// the items of a list: the cards, the shop (tiers, the upgrades' category, the scan, ready), the upgrades, the plot unit under the crosshair's sale and rank
Int DirectStrikeHud_touchList( Int list, DirectStrikeTouchItem *out, Int most );
/// an item's job: a card or the scan armed for the crosshair, a tier, upgrade, rank or sale bought
void DirectStrikeHud_touchDo( const DirectStrikeTouchItem &item );
/// what PLACE would do: put down a card or the scan, put down a carried unit, pick up the unit under the crosshair, or nothing
Int DirectStrikeHud_touchHolding( void );
/// PLACE: the desktop's click on the world, at the crosshair
void DirectStrikeHud_touchPress( void );
/// drops an armed card, the scan or a carried unit
void DirectStrikeHud_touchDrop( void );
/// the money, income, seconds to the next wave, its number and the ready vote; FALSE when not seated
Bool DirectStrikeHud_touchInfo( DirectStrikeTouchInfo *info );

#endif // __DIRECTSTRIKEHUD_H_
