// The Red Alert style sidebar (HudLayout 1, docs/plans/HUD-SIDEBAR-LAYOUT.md): four production tabs,
// a grid of build cameos HUD_SIDEBAR_CAMEO_COLUMNS to a row that scrolls a row at a time, and the
// two arrows under it, made in code as children of ControlBarParent.  ControlBar::layoutSidebar
// places the bar's own windows (radar, money, the strip's ButtonCommand01..14) and then hands the
// rest here; every rectangle comes from
// HudLayoutForScreen (GameClient/Display.h), nothing here is a pixel of its own.  Client only: the logic
// hears of a cameo only through the messages a click sends (MSG_QUEUE_UNIT_FOR_GROUP, structure
// placement, MSG_CANCEL_UNIT_CREATE, and Sat's and Onar's MSG_SELL and MSG_DO_REPAIR).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __CONTROLBARSIDEBAR_H__
#define __CONTROLBARSIDEBAR_H__

#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "GameClient/Display.h"

#include <vector>

class Image;
class ControlBar;
class GameWindow;

/** The sidebar art for the local player's side: the MappedImage `<Prefix>Sidebar<piece>`, Prefix
	* AmericaPro, ChinaPro (Boss too), GLAPro or TurkiyePro, AmericaPro for a side it does not know; NULL
	* when that side has no such piece.  Looked up once a piece and side, then kept.  `piece` is the name after
	* "Sidebar": "TabBuildingsH", "CameoWell", "Plate". */
const Image *Sidebar_image( const char *piece );

class DisplayString;
class GameFont;

/** The one key letter font of the sidebar layout, the tabs' and the strip's alike (10 points at 1080,
	* times the layout's k); NULL while the sidebar is not shown, so a caller falls back to Classic's. */
GameFont *Sidebar_keyFont( void );

/** A key badge, the same on every tab and button of the sidebar layout: a dark plate with a grey rim,
	* square at the line's height so every letter stands on the same plate (a chord's name widens it),
	* `designInset` (at 1080, scaled by k) in from `window`'s top left corner, the letter centred on it in
	* `color` over a dark edge.  Tabs stand it 6 in, inside their face; a command button 2, inside its
	* picture's border.  `letter` is set in Sidebar_keyFont's font. */
void Sidebar_drawKeyBadge( DisplayString *letter, const IRegion2D &window, Real designInset, Color color );

/** The power rail's state (W3DPowerDrawV), Red Alert's three colours. */
enum PowerRailState
{
	POWER_RAIL_GREEN,		///< room to spare
	POWER_RAIL_YELLOW,	///< consumption within `yellowRange` of production, as the Classic bar's yellow
	POWER_RAIL_RED,			///< consumption over production: brownout

	POWER_RAIL_STATES
};

/** Pure: the rail's state for `production` and `consumption`; nothing used is green. */
Int PowerRail_state( Int production, Int consumption, Int yellowRange );

/** Pure: how many of the rail's `blocks` `amount` lights, on the one linear scale the rail draws
	* production and consumption on: its top a quarter over the larger of the two, so that one stands at
	* four fifths of the rail.  Anything above nothing lights at least one block; none when both are 0. */
Int PowerRail_blocks( Int amount, Int production, Int consumption, Int blocks );

/** The builder a structure on the cursor was put there for by the sidebar's lit builder chips, while it
	* is still that placement; INVALID_ID otherwise.  With several lit, the one the logic picks among
	* selected builders, of them: the free one nearest the placement anchor, else the nearest of those
	* with the fewest jobs; one already named in this placement (a Shift run) counts as busy.
	* PlaceEventTranslator appends it to MSG_DOZER_CONSTRUCT (and _LINE) so that builder takes the job,
	* selected or not. */
ObjectID Sidebar_placementBuilder( void );

/** Pure: a press on the factory picker over a tab's lit set `picks` (sorted by ObjectID, empty for
	* Tümü).  Tümü (`chip` INVALID_ID) empties it; a plain press lights `chip` alone; with `toggle`
	* (Shift held) `chip` goes into the set, or out of it when it was lit. */
void Sidebar_pressChip( std::vector< ObjectID > &picks, ObjectID chip, Bool toggle );

/** Pure: the lit factory that takes the next unit of a batch, as the bar spreads a build over several
	* selected factories: the fewest in its queue (`queued`, this batch's units included) of those under
	* their `caps`, the first on a tie.  Counts the unit into `queued` and returns its index, -1 when
	* every queue is full. */
Int Sidebar_nextFactory( std::vector< UnsignedInt > &queued, const std::vector< UnsignedInt > &caps );

/** The tabs, left to right, keyed Q W E R; GUI:SidebarTab0..3 name them. */
enum SidebarTab
{
	SIDEBAR_TAB_BUILDINGS,		///< Bina: every structure the builders put up, base defences included
	SIDEBAR_TAB_POWERS,				///< Yükseltmeler ve güçler: the powers tray's buttons (bought general's powers, superweapons), then every research the player's buildings offer
	SIDEBAR_TAB_INFANTRY,			///< Piyade: KINDOF_INFANTRY units
	SIDEBAR_TAB_VEHICLES,			///< Araç: every other unit, aircraft included

	SIDEBAR_TAB_COUNT
};
static_assert( SIDEBAR_TAB_COUNT == HUD_SIDEBAR_TABS, "one tab cell per sidebar tab" );

/** Make the sidebar's windows if they are not there, or ControlBarParent was made again since, and put
	* each on its cell: tabs[], cameos[], arrowUp, arrowDown.  Called from ControlBar::layoutSidebar on
	* every layout (start, resize, scheme change, rebuild after Options' Accept), so it is safe to call
	* any number of times.  Shows them. */
void Sidebar_layout( const HudLayoutRects &rects );

/** Once a client frame from ControlBar::update while the sidebar layout is on: refills the selected
	* tab's cells (what the player can build, greyed when he cannot), their build clocks and counts.
	* Outside the render window; reads the logic the way the bar's other updates do. */
void Sidebar_update( void );

/** Hide every sidebar window: the Classic layout, an observer, a replay, a defeated player. */
void Sidebar_hide( void );

/** Show tab `tab` (SidebarTab) from its first row.  The tab buttons and the Q W E R keys
	* (MSG_META_TOGGLE_COMMAND_TAB_* in sidebar mode) land here.  An unknown tab does nothing. */
void Sidebar_selectTab( Int tab );

/** The tab shown, SIDEBAR_TAB_BUILDINGS until one is picked. */
Int Sidebar_selectedTab( void );

/** Move the selected tab's cameos by `rows` rows, negative up: the arrows and the wheel over the grid.
	* Kept in range by Sidebar_scroll. */
void Sidebar_scrollBy( Int rows );

/** Pure: the order a tab shows its items in, as indices into them: by `country`, the item's country's
	* place among the player's (his own 0, each foreign one in the order he gained it), then by `seen`,
	* the place the item took when it first showed on the tab (what was there at the start in the command
	* sets' order, each one unlocked since after them).  So a newly unlocked item ends its own country's
	* group, not the list. */
void Sidebar_showOrder( const std::vector< Int > &country, const std::vector< Int > &seen, std::vector< Int > &order );

/** Pure: the first row shown when `count` cameos fill `cols` a row in a window of `rows` rows and the
	* player asked for `row`, kept between 0 and the last row that still fills the window. */
Int Sidebar_scroll( Int count, Int cols, Int rows, Int row );

/** Sat and Onar under the radar: each puts the pointer into a mode, RA2 style, in which a left click on
	* one of the player's own structures sells it (MSG_SELL with its ObjectID) or sends a builder the
	* logic picks to repair it (MSG_DO_REPAIR with TRUE after the ObjectID).  The mode stays for the next
	* click, until a right click, Esc, the button again, or a placement or targeting command taking over. */
enum SidebarCursorMode
{
	SIDEBAR_CURSOR_NONE,
	SIDEBAR_CURSOR_SELL,
	SIDEBAR_CURSOR_REPAIR
};

/** What a press on Sat does. */
enum SidebarSellPress
{
	SIDEBAR_SELL_PRESS_MODE_OFF,		///< the sell cursor was on: off
	SIDEBAR_SELL_PRESS_SELECTED,		///< own sellable structures selected: sold now, no cursor
	SIDEBAR_SELL_PRESS_MODE_ON			///< otherwise the sell cursor
};

/** Pure: a press on Sat with the sell cursor `modeOn` and `sellableSelected` of the player's own
	* structures the bar would sell selected. */
Int Sidebar_sellPress( Bool modeOn, Bool sellableSelected );

Int Sidebar_cursorMode( void );		///< SidebarCursorMode

/** Turn the mode off; TRUE when one was on (Esc takes it back before opening the menu). */
Bool Sidebar_cancelCursorMode( void );

/** Sat's and Onar's press from a key (MSG_META_SELL_MODE, MSG_META_REPAIR_MODE), in any layout: the
	* sell cursor, or the selection sold, or the mode off; the repair cursor on or off. */
void Sidebar_pressSell( void );
void Sidebar_pressRepair( void );

class Object;
class ThingTemplate;
/** The builder to place `thing` for: the bar's stand-in when it offers it, a free one first, else the
	* first of the player's builders that does (a captured one for a structure only it offers); NULL
	* when none can.  The Bina tab's and the touch BUILD radial's. */
Object *Sidebar_builderFor( const ThingTemplate *thing );

class GameMessage;
/** GUICommandTranslator's first look at every message: TRUE when the mode used it (destroy it).  The
	* left button is the mode's while it is on; the right release ends it (Sidebar_takeRightRelease). */
Bool Sidebar_translate( const GameMessage *msg );

/** SelectionXlat's right release: TRUE once when that release ended the mode, so it neither deselects
	* nor cancels anything else. */
Bool Sidebar_takeRightRelease( void );

/** HintSpy, after the hint set the pointer: the mode's cursor over the world, the valid one over a
	* structure the click would act on, the invalid one elsewhere.  Nothing with no mode on. */
void Sidebar_pointCursor( void );

/** A Classic pane (the construction timer, the beacon, the portrait) onto `to`, what it holds scaled
	* with it at one scale, through placeWindowAt.  The sidebar's and Key Grid's (ControlBarSidebarLayout.cpp). */
void ControlBar_fitWindowTree( ControlBar *bar, GameWindow *window, const IRegion2D &to );

/** The power bar stood on end (W3DPowerDrawV); restoreClassicWindows lays it down again. */
void ControlBar_standPowerOnEnd( GameWindow *power );

/** Key Grid's shelf keys back in the scheme's own art (ControlBarKeyGrid.cpp); restoreClassicWindows. */
void ControlBar_restoreKeyGridKeys( void );

#endif // __CONTROLBARSIDEBAR_H__
