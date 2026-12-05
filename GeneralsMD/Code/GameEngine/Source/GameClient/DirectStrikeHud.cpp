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

// FILE: DirectStrikeHud.cpp //////////////////////////////////////////////////////////////////////////////
//
// The Direct Strike HUD.  A seated player wears the owner's design 2 of 2026-11-30, "classic plus one line"
// (the wrapper's experiments/ds-hud-designs2/): his side's own command bar painting without its right box,
// the radar glass showing the island with the lane's plots, fortresses, towers, waves and the camera, its
// letterbox bands the fortress and tower health and the army values with the middle's bonus, the build grid
// selling the cards, the money window, the command tabs holding the wave and its clock, and the power bar
// turned into the front, our push blue from the left and theirs red from the right.  A watcher keeps the
// floating top of 2026-11-21.  Where the boxes stand is DirectStrikeHudLayout.h; what is in them is read from
// TheDirectStrikeDirector, the players and their money.  Few words: money, income, prices and countdowns
// are numbers, everything else a picture, a colour or a shape, and a name shows in the tooltip.
//
// Thread: LOGIC-THREAD.md.  DirectStrikeHud_draw runs from InGameUI::postDraw and DirectStrikeHud_preDraw from
// InGameUI::preDraw, both at the render's sync point, and the presses come on the input path, which
// runs there too; so the director, the objects and the money are read here as GroupPanel reads its
// squads.  Nothing here writes the logic: a purchase, a sale, a tier, an upgrade, a move and an
// ability switch go out as MSG_DIRECTSTRIKE_ORDER and DirectStrikeDirector checks each again (whyNotPlace is
// the same test the ghost is tinted by).  The one thing written outside the HUD is a client flag on
// each plot unit's drawable, so the board draws no health bar or pips over its pieces, and the
// income derricks behind each plot, drawables with no Object made from the income levels.
//
// Art: the bar is the side's own command bar painting (ControlBarSchemeManager::drawPaintingPiece) and
// the island the radar's own terrain picture (Radar::drawTerrain); the keys, marks, cards and panels are
// the side's Direct Strike sheet through DirectStrikeTheme: the pieces by name, the flat stand-ins where
// one is missing, the type and the shapes.  A piece not in the data yet is a flat fill.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/DirectStrikeHud.h"
#include "GameClient/DirectStrikeHudLayout.h"
#include "GameClient/DirectStrikeTheme.h"

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/DirectStrikeEndScreen.h"
#include "GameClient/Line2D.h"
#include "GameClient/Mouse.h"
#include "GameClient/TouchControls.h"
#include "GameClient/UIStyle.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/BodyModule.h"

#include <vector>

using namespace DirectStrikeTheme;

namespace
{
	// the HUD's own colours; the flat stand-ins and the shared ones are DirectStrikeTheme's
	const Color DIM							= GameMakeColor( 140, 140, 140, 255 );	///< an image drawn through it: about the README's luminance times 0.55
	const Color LANE_GROUND			= GameMakeColor( 128, 112, 78, 255 );
	const Color LANE_EDGE				= GameMakeColor( 58, 52, 40, 255 );
	const Color PLOT_FILL				= GameMakeColor( 40, 46, 40, 255 );
	const Color VIEW_BOX				= GameMakeColor( 240, 240, 240, 230 );
	const Color BLOCKED					= GameMakeColor( 240, 60, 45, 255 );
	const Color INCOME					= GameMakeColor( 110, 230, 110, 255 );
	const Color AMBER						= GameMakeColor( 240, 170, 50, 255 );
	const Color DOWN						= GameMakeColor( 70, 70, 70, 255 );

	const Color US							= TEAM_US;			///< the front, the bands and the marks: our team blue, theirs red
	const Color THEM						= TEAM_THEM;

	enum { ABILITY_ART_ROWS = 6 };		///< rows the AbilitiesPanel piece's glass holds
	enum { NO_CARD = -1 };
	enum { DSHUD_STRIP_JETS = 64 };		///< jets in the air the strip map marks, six seats' squadrons with room
	Int s_jetsShown = 0;										///< the last draw's airborne jets, for DirectStrikeHud_describe

	DirectStrikeHudLayout s_layout;
	Bool s_showing = FALSE;
	Bool s_seated = FALSE;
	Int s_team = 0, s_seat = 0;
	Player *s_player = NULL;
	Bool s_upgradesOpen = FALSE;
	Bool s_abilitiesOpen = FALSE;
	Bool s_scoreboard = FALSE;							///< Tab held
	Bool s_homed = FALSE;										///< the camera went to the plot when the match opened
	Int s_touchFit = 0;											///< draws left before the plot is slid clear of the touch keys
	Coord3D s_touchPlotAt;										///< where lookAtPlot looked
	Bool s_touchZoomed = FALSE;							///< the camera was pulled back once to fit the plot between the keys

	/** The build grid's cells as the last draw filled them, for the press after it.  The hero keeps the top
		* row's last cell; the rest run row by row: every unit of the open tiers in tier order, then one locked
		* card for the next tier, which buys it.  Past what twelve hold, the bottom row's last cell turns the page. */
	enum CellKind { CELL_EMPTY, CELL_UNIT, CELL_HERO, CELL_LOCK, CELL_PAGE };
	enum { HERO_CELL = DSHUD_GRID_COLS - 1, PAGE_CELL = DSHUD_GRID_CELLS - 1 };
	struct GridCell
	{
		Int kind;
		const ThingTemplate *thing;		///< the unit, or the locked tier's first for its picture
		Int tier;
	};
	GridCell s_cells[ DSHUD_GRID_CELLS ];
	Int s_page = 0, s_pages = 1;
	const ThingTemplate *s_hero = NULL;
	Int s_upgradeCount = 0;									///< cards in the open upgrades
	Int s_upgradeIndex[ DSHUD_UPGRADE_CELLS ];	///< each card's entry of DirectStrike_upgrades
	struct AbilityRow
	{
		const ThingTemplate *thing;
		DirectStrikeAbility ability;
	};
	AbilityRow s_rows[ DSHUD_ABILITY_ROWS ];
	Int s_rowCount = 0;

	// held: a card armed (by a click, or riding the pointer while the button is down), a plot unit picked up
	const ThingTemplate *s_armed = NULL;
	Bool s_dragging = FALSE;								///< the card's press is still down
	Int s_dragCard = NO_CARD;								///< the grid cell it came from
	DirectStrikeHudBox s_pressBox;									///< let go inside it, the press was a click: the card stays armed
	ObjectID s_moving = INVALID_ID;

	// the plot unit the pointer rests on, and its row of chips floating over it: kept while the pointer is in the row
	ObjectID s_clusterUnit = INVALID_ID;
	DirectStrikeHudBox s_clusterBox;						///< the row and the gap down to the unit
	DirectStrikeHudBox s_clusterRow;						///< the chips alone
	enum ChipKind { CHIP_RANK, CHIP_UPGRADE, CHIP_PASSENGER, CHIP_ROOM, CHIP_PREFILLED };
	struct Chip
	{
		Int kind;
		DirectStrikeHudBox box;
		Int value;												///< the upgrade's command set slot, the passenger's index
	};
	enum { CLUSTER_CHIPS = 16 };
	Chip s_chips[ CLUSTER_CHIPS ];
	Int s_chipCount = 0;

	// a passenger chip pressed and riding the pointer: let go on the bar, that passenger is sold
	ObjectID s_passengerOf = INVALID_ID;
	Int s_passenger = -1;

	// an infantry card held over a plot unit that carries men: in it, if it has room
	Int s_garrisonIndex = -1;
	Bool s_garrisonRoom = FALSE;
	Int s_moveGrid = 0, s_moveCol = 0, s_moveRow = 0;

	/// where the armed or picked up unit would go, worked out from the pointer at the sync point
	struct Target
	{
		Bool on;					///< the pointer is over the world with something to place
		const ThingTemplate *thing;
		Int grid, col, row, size;
		Bool legal;
		Coord3D at;				///< the block's middle, or the pointer's ground when far off the plot
		Bool onPlot;
	};
	Target s_target;
	DrawableID s_ghost = INVALID_DRAWABLE_ID;
	const ThingTemplate *s_ghostOf = NULL;

	// where the last draw put each seat's plot on the strip map, for the hover
	DirectStrikeHudBox s_stripPlot[ DIRECTSTRIKE_TEAMS ][ DIRECTSTRIKE_SEATS ];

	// the tooltip the draw found under the pointer, drawn last
	UnicodeString s_tip;

	// the satellite scan key pressed: the next click on the world buys the scan there
	Bool s_revealArmed = FALSE;
}

//-------------------------------------------------------------------------------------------------
// Small helpers
//-------------------------------------------------------------------------------------------------

/// a 1080 length at this screen's height, one pixel at least
static Int pxs( Real at1080 )
{
	return DirectStrikeHud_px( at1080, s_layout.scale );
}

static Bool inside( const DirectStrikeHudBox &b, const ICoord2D *p )
{
	return b.contains( p->x, p->y );
}

/// under touch the screen's middle, where the touch HUD's crosshair puts every order and the ghost rides
static const ICoord2D *mousePos( void )
{
	if( TouchControls_enabled() )
	{
		static ICoord2D centre;
		centre = TouchControls_crosshair();
		return &centre;
	}
	return &TheMouse->getMouseStatus()->pos;
}

static DirectStrikeHudBox grow( const DirectStrikeHudBox &b, Int by )
{
	return DirectStrikeHud_box( b.x - by, b.y - by, b.w + 2 * by, b.h + 2 * by );
}

static GameFont *smallFont( void ) { return hudFont( UIStyle::TEXT_SMALL ); }
static GameFont *bodyFont( void ) { return hudFont( UIStyle::TEXT_BODY ); }
static GameFont *priceFont( void ) { return hudFont( UIStyle::TEXT_STRONG ); }
static GameFont *bigFont( void ) { return hudFont( UIStyle::TEXT_TITLE ); }

static UnicodeString label( const char *key )
{
	return TheGameText->fetch( key );
}

static UnicodeString money( Int amount )
{
	UnicodeString text;
	text.format( u"$%s", UIStyle::grouped( amount ).str() );
	return text;
}

static UnicodeString clockText( Int seconds )
{
	UnicodeString text;
	text.format( u"%d:%02d", seconds / 60, seconds % 60 );
	return text;
}

/// the tooltip for this draw, when the pointer is over the box
static void tip( const DirectStrikeHudBox &b, const UnicodeString &text )
{
	if( !inside( b, mousePos() ) || text.isEmpty() )
		return;
	// a command button's label carries its hotkey as '&'
	s_tip.clear();
	for( const WideChar *c = text.str(); *c != 0; ++c )
		if( *c != u'&' )
			s_tip.concat( *c );
}

/// the set the HUD wears: the seated player's side, the common frame for a watcher (an observer, a replay), who is no side
static Side hudSide( void )
{
	return s_seated ? sideOf( s_player->getSide() ) : SIDE_COMMON;
}

//-------------------------------------------------------------------------------------------------
// Glyphs drawn in lines where a piece is missing
//-------------------------------------------------------------------------------------------------

static void line( Real x0, Real y0, Real x1, Real y1, const DirectStrikeHudBox &b, Color c, Real width = 2.0f )
{
	TheDisplay->drawLine( b.x + REAL_TO_INT( x0 * b.w ), b.y + REAL_TO_INT( y0 * b.h ), b.x + REAL_TO_INT( x1 * b.w ),
		b.y + REAL_TO_INT( y1 * b.h ), width, c );
}

/// the padlock: TabLock, or a body and a shackle
static void lockMark( const DirectStrikeHudBox &b )
{
	const Image *image = art( LANE_TAB_LOCK );
	if( image != NULL )
	{
		drawImage( image, b );
		return;
	}
	TheDisplay->drawFillRect( b.x, b.y + b.h / 2, b.w, b.h - b.h / 2, WHITE );
	TheDisplay->drawOpenRect( b.x + b.w / 4, b.y, b.w / 2, b.h / 2 + 1, 2.0f, WHITE );
}

/// the green check: Done, or two strokes
static void doneMark( const DirectStrikeHudBox &b )
{
	const Image *image = art( LANE_DONE );
	if( image != NULL )
	{
		drawImage( image, b );
		return;
	}
	line( 0.15f, 0.55f, 0.4f, 0.8f, b, LEGAL, 3.0f );
	line( 0.4f, 0.8f, 0.85f, 0.2f, b, LEGAL, 3.0f );
}

/// a jet: AirMark, or a flat arrowhead
static void airMark( const DirectStrikeHudBox &b )
{
	const Image *image = art( LANE_AIR_MARK );
	if( image != NULL )
	{
		drawImage( image, b );
		return;
	}
	line( 0.5f, 0.05f, 0.1f, 0.9f, b, WHITE );
	line( 0.5f, 0.05f, 0.9f, 0.9f, b, WHITE );
	line( 0.1f, 0.6f, 0.9f, 0.6f, b, WHITE );
}

/// a filled triangle pointing down with its tip at x, tip, `half` wide each way and as tall, in rows
static void triangleDown( Int x, Int tip, Int half, Color color )
{
	for( Int r = 0; r <= half; ++r )
		TheDisplay->drawFillRect( x - r, tip - r, 2 * r + 1, 1, color );
}

static Color playerColor( Int team, Int seat )
{
	const Int index = TheDirectStrikeDirector->getSeatPlayer( team, seat );
	const Player *p = index >= 0 ? ThePlayerList->getNthPlayer( index ) : NULL;
	return p ? UIStyle::readable( p->getPlayerColor() ) : UIStyle::MUTED;
}

static Player *seatPlayer( Int team, Int seat )
{
	const Int index = TheDirectStrikeDirector->getSeatPlayer( team, seat );
	return index >= 0 ? ThePlayerList->getNthPlayer( index ) : NULL;
}

/// the team's colour, its first seated player's
static Color teamColor( Int team )
{
	for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		if( TheDirectStrikeDirector->getSeatPlayer( team, s ) >= 0 )
			return playerColor( team, s );
	return UIStyle::MUTED;
}

/// a seat's name and what it is paid, for a tooltip
static UnicodeString seatTip( Int team, Int seat )
{
	Player *p = seatPlayer( team, seat );
	if( p == NULL )
		return UnicodeString::TheEmptyString;
	UnicodeString text;
	text.format( u"%s  +%u", p->getPlayerDisplayName().str(), TheDirectStrikeDirector->getIncome( team, seat ) );
	return text;
}

static void sendOrder( Int kind, Int a = -1, Int b = -1, Int c = -1, Int d = -1, Int e = -1 )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DIRECTSTRIKE_ORDER );
	msg->appendIntegerArgument( kind );
	const Int args[] = { a, b, c, d, e };
	// a sale or a rank takes a fourth integer only for a passenger
	Int count = kind == DIRECTSTRIKE_ORDER_READY ? 0 : kind == DIRECTSTRIKE_ORDER_UPGRADE ? 1 : kind == DIRECTSTRIKE_ORDER_TIER || kind == DIRECTSTRIKE_ORDER_REVEAL ? 2 : kind == DIRECTSTRIKE_ORDER_MOVE ? 5 : 3;
	if( kind == DIRECTSTRIKE_ORDER_GARRISON || kind == DIRECTSTRIKE_ORDER_UNIT_UPGRADE
			|| ( ( kind == DIRECTSTRIKE_ORDER_SELL || kind == DIRECTSTRIKE_ORDER_VETERANCY ) && d >= 0 ) )
		count = 4;
	for( Int i = 0; i < count; ++i )
		msg->appendIntegerArgument( args[ i ] );
}

static void dropHeld( void )
{
	s_armed = NULL;
	s_dragging = FALSE;
	s_dragCard = NO_CARD;
	s_moving = INVALID_ID;
	s_passengerOf = INVALID_ID;
	s_passenger = -1;
	s_revealArmed = FALSE;
}

static Int localMoney( void )
{
	return s_player ? (Int)s_player->getMoney()->countMoney() : 0;
}

static Int techLevel( void )
{
	return TheDirectStrikeDirector->getTechLevel( s_team, s_seat );
}

//-------------------------------------------------------------------------------------------------
// The plot under the pointer
//-------------------------------------------------------------------------------------------------

/** The block of `size` slots of the player's grid the world point would put a unit on: its front
	* left slot, the inverse of DirectStrike_slotPlace with the block centred on the point.  A point on the
	* grid snaps the block inside it.  FALSE when the grid does not exist. */
static Bool slotUnder( const Coord3D &world, Int grid, Int size, Int *col, Int *row, Bool *onGrid )
{
	Coord2D lo, hi;
	if( !TheDirectStrikeDirector->getGridBounds( s_team, s_seat, grid, &lo, &hi ) )
		return FALSE;
	const Real front = TheDirectStrikeDirector->towardEnemy( s_team );
	const Real frontX = front > 0.0f ? hi.x : lo.x;
	const Real leftY = front > 0.0f ? hi.y : lo.y;
	const Real slot = (Real)DIRECTSTRIKE_SLOT_SIZE;
	*col = (Int)floor( ( leftY - world.y ) / ( front * slot ) - 0.5f * size + 0.5f );
	*row = (Int)floor( ( frontX - world.x ) / ( front * slot ) - 0.5f * size + 0.5f );
	*onGrid = world.x >= lo.x && world.x <= hi.x && world.y >= lo.y && world.y <= hi.y;
	if( *onGrid )
	{
		const Int cols = TheDirectStrikeDirector->getGridCols( s_team, s_seat, grid );
		const Int rows = TheDirectStrikeDirector->getGridRows( s_team, s_seat, grid );
		*col = max( 0, min( *col, cols - size ) );
		*row = max( 0, min( *row, rows - size ) );
	}
	return TRUE;
}

/// the player's plot unit under a world point; -1 for none
static Int plotUnitUnder( const Coord3D &world )
{
	for( Int grid = 0; grid < DIRECTSTRIKE_GRIDS; ++grid )
	{
		Int col, row;
		Bool onGrid;
		if( slotUnder( world, grid, 1, &col, &row, &onGrid ) && onGrid )
		{
			const Int index = TheDirectStrikeDirector->plotUnitAt( s_player, grid, col, row );
			if( index >= 0 )
				return index;
		}
	}
	return -1;
}

/// the abilities panel as the last draw sized it
static DirectStrikeHudBox abilitiesPanel( void )
{
	return DirectStrikeHud_abilitiesPanel( s_layout, max( (Int)ABILITY_ART_ROWS, s_rowCount ) );
}

static Bool overHud( const ICoord2D *mouse )
{
	const DirectStrikeHudLayout &l = s_layout;
	if( TouchControls_enabled() )
		return FALSE;		// not drawn under touch: none of its boxes stands on the screen
	if( !s_seated )
		return inside( l.map, mouse ) || inside( l.waveBar, mouse ) || inside( l.countdown, mouse ) || inside( l.matchClock, mouse )
			|| inside( l.menu, mouse ) || inside( l.diplomacy, mouse );
	if( inside( l.radarPlate, mouse ) || inside( l.barPlate, mouse ) || inside( l.moneyPlate, mouse ) || inside( l.tabPlate, mouse ) )
		return TRUE;
	if( s_upgradesOpen )
		for( Int c = 0; c < s_upgradeCount; ++c )
			if( inside( DirectStrikeHud_upgradeCell( l, s_upgradeCount, c ), mouse ) )
				return TRUE;
	if( s_abilitiesOpen && inside( abilitiesPanel(), mouse ) )
		return TRUE;
	return s_clusterUnit != INVALID_ID && s_chipCount > 0 && inside( s_clusterRow, mouse );
}

/// a block's middle on the ground of the local seat's grid, and half its side
static Bool blockPlace( Int grid, Int col, Int row, Int size, Coord2D *centre, Real *half )
{
	Coord2D lo, hi;
	if( !TheDirectStrikeDirector->getGridBounds( s_team, s_seat, grid, &lo, &hi ) )
		return FALSE;
	*centre = DirectStrike_slotPlace( lo.x, lo.y, hi.x, hi.y, TheDirectStrikeDirector->towardEnemy( s_team ), col, row, size );
	*half = 0.5f * size * DIRECTSTRIKE_SLOT_SIZE;
	return TRUE;
}

/// the four corners of a block of slots on screen, FALSE when one is off it
static Bool blockOnScreen( Int grid, Int col, Int row, Int size, ICoord2D corner[ 4 ] )
{
	Coord2D centre;
	Real half;
	if( !blockPlace( grid, col, row, size, &centre, &half ) )
		return FALSE;
	const Real dx[ 4 ] = { -half, half, half, -half }, dy[ 4 ] = { -half, -half, half, half };
	for( Int i = 0; i < 4; ++i )
	{
		Coord3D w;
		w.x = centre.x + dx[ i ];
		w.y = centre.y + dy[ i ];
		w.z = TheTerrainLogic->getGroundHeight( w.x, w.y );
		if( !TheTacticalView->worldToScreen( &w, &corner[ i ] ) )
			return FALSE;
	}
	return TRUE;
}

static void outline( const ICoord2D corner[ 4 ], Color color )
{
	for( Int i = 0; i < 4; ++i )
	{
		const ICoord2D &a = corner[ i ], &b = corner[ ( i + 1 ) % 4 ];
		TheDisplay->drawLine( a.x, a.y, b.x, b.y, 2.0f, color );
	}
}

//-------------------------------------------------------------------------------------------------
/** Who sits where and whether the HUD is up: a lane map, a match, not the shell, not under the end
	* screen.  The local player seated on a plot gets the whole HUD and the command bar goes; a watcher
	* gets the top plate. */
//-------------------------------------------------------------------------------------------------
static Bool refreshShowing( void )
{
	s_showing = FALSE;
	s_seated = FALSE;
	s_player = NULL;
	if( TheDirectStrikeDirector == NULL || !TheDirectStrikeDirector->isActive() || !TheGameLogic->isInGame()
			|| TheGameLogic->isInShellGame() || TheGameLogic->getFrame() == 0 || DirectStrikeEndScreen_isShowing() )
		return FALSE;

	const Int width = (Int)TheDisplay->getWidth(), height = (Int)TheDisplay->getHeight();
	const IRegion2D area = HudAreaForScreen( width, height, TheGlobalData->m_hudWidth );
	DirectStrikeHud_layout( width, height, &s_layout, area.lo.x, area.hi.x );
	s_player = ThePlayerList->getLocalPlayer();
	s_team = 0;
	s_seat = 0;
	s_seated = s_player != NULL && TheDirectStrikeDirector->seatOf( s_player, &s_team, &s_seat ) && !TheGameLogic->isInReplayGame();
	s_showing = TRUE;
	return TRUE;
}

/// the classic bar's parts stay hidden under the HUD: radar, command grid, money, General button, powers tray
static void keepClassicBarDown( void )
{
	static NameKeyType barKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" );
	GameWindow *bar = TheWindowManager->winGetWindowFromId( NULL, barKey );
	if( bar != NULL && !bar->winIsHidden() )
		HideControlBar( TRUE );
}

/// every plot unit's drawable shows no health bar, pips, rank or status icons: the board's pieces
static void hidePlotUnitIcons( void )
{
	const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
	for( size_t i = 0; i < units.size(); ++i )
	{
		Object *obj = TheGameLogic->findObjectByID( units[ i ].id );
		Drawable *draw = obj != NULL ? obj->getDrawable() : NULL;
		if( draw != NULL )
			draw->setIconUIHidden( TRUE );
	}
}

//-------------------------------------------------------------------------------------------------
// The top plate: money and income, the strip map, the wave clock
//-------------------------------------------------------------------------------------------------

/// the seat of a team whose wave goes out on that tick, -1 for none
static Int seatOnTick( Int team, Int tick )
{
	if( tick < 0 )
		return -1;
	Bool occupied[ DIRECTSTRIKE_SEATS ];
	for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		occupied[ s ] = TheDirectStrikeDirector->getSeatPlayer( team, s ) >= 0;
	return DirectStrike_seatForTick( occupied, (UnsignedInt)tick );
}

/// wall seconds to the next spawn tick, rounded up
static Int secondsToTick( void )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const UnsignedInt next = TheDirectStrikeDirector->getNextTickFrame();
	return next > frame ? (Int)( ( next - frame + LOGICFRAMES_PER_SECOND - 1 ) / LOGICFRAMES_PER_SECOND ) : 0;
}

/// wall seconds one spawn tick lasts at the match's speed (45 at 1.5x, 67.5 at 1.0x, rounded up)
static Int tickSeconds( void )
{
	return (Int)( ( DIRECTSTRIKE_TICK_FRAMES + LOGICFRAMES_PER_SECOND - 1 ) / LOGICFRAMES_PER_SECOND );
}

/// a map of the lane on the screen: the world rectangle it shows, the box it shows it in, and whether it is turned
struct StripFrame
{
	Real x0, x1, y0, y1;	///< the world it shows
	Bool flip;						///< the player's own end lies towards +x: turned half round
	DirectStrikeHudBox box;	///< where on the screen
};

/// a watcher's strip map: the plots' bounds in the lane chip's glass
static Bool stripFrame( StripFrame *f )
{
	Bool any = FALSE;
	f->x0 = f->x1 = 0.0f;
	f->box = s_layout.lane;
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			Coord2D lo, hi;
			if( !TheDirectStrikeDirector->getPlotBounds( t, s, &lo, &hi ) )
				continue;
			f->x0 = any ? min( f->x0, lo.x ) : lo.x;
			f->x1 = any ? max( f->x1, hi.x ) : hi.x;
			f->y0 = any ? min( f->y0, lo.y ) : lo.y;
			f->y1 = any ? max( f->y1, hi.y ) : hi.y;
			any = TRUE;
		}
	if( !any || f->x1 <= f->x0 || f->y1 <= f->y0 )
		return FALSE;
	// a 1v1's one plot an end is 320 across, short of the lane's 450: the frame keeps the lane and its waves in
	const Real least = 480.0f;
	if( f->y1 - f->y0 < least )
	{
		const Real mid = 0.5f * ( f->y0 + f->y1 );
		f->y0 = mid - 0.5f * least;
		f->y1 = mid + 0.5f * least;
	}
	f->flip = TheDirectStrikeDirector->towardEnemy( s_team ) < 0.0f;
	return TRUE;
}

/** The seated player's radar: the whole map letterboxed in the radar glass by its own shape, as
	* Radar::findDrawPositions fits it, turned like the strip so his own end is on the left. */
static Bool radarFrame( StripFrame *f )
{
	const Region3D *extent = TheRadar != NULL ? TheRadar->getMapExtent() : NULL;
	const DirectStrikeHudBox &glass = s_layout.radarGlass;
	if( extent == NULL || extent->width() <= 0.0f || extent->height() <= 0.0f || glass.w <= 0 || glass.h <= 0 )
		return FALSE;
	f->x0 = extent->lo.x;
	f->x1 = extent->hi.x;
	f->y0 = extent->lo.y;
	f->y1 = extent->hi.y;
	f->flip = TheDirectStrikeDirector->towardEnemy( s_team ) < 0.0f;
	const Real fit = min( glass.w / extent->width(), glass.h / extent->height() );
	const Int w = REAL_TO_INT( extent->width() * fit ), h = REAL_TO_INT( extent->height() * fit );
	f->box = DirectStrikeHud_box( glass.x + ( glass.w - w ) / 2, glass.y + ( glass.h - h ) / 2, w, h );
	return TRUE;
}

static ICoord2D toStrip( const StripFrame &f, Real x, Real y )
{
	const DirectStrikeHudBox &lane = f.box;
	Real u = ( x - f.x0 ) / ( f.x1 - f.x0 ), v = ( y - f.y0 ) / ( f.y1 - f.y0 );
	if( f.flip )
	{
		u = 1.0f - u;
		v = 1.0f - v;
	}
	ICoord2D p;
	p.x = lane.x + REAL_TO_INT( u * lane.w );
	p.y = lane.y + REAL_TO_INT( ( 1.0f - v ) * lane.h );
	return p;
}

static Coord3D fromStrip( const StripFrame &f, const ICoord2D *p )
{
	const DirectStrikeHudBox &lane = f.box;
	Real u = (Real)( p->x - lane.x ) / lane.w, v = 1.0f - (Real)( p->y - lane.y ) / lane.h;
	if( f.flip )
	{
		u = 1.0f - u;
		v = 1.0f - v;
	}
	Coord3D w;
	w.x = f.x0 + u * ( f.x1 - f.x0 );
	w.y = f.y0 + v * ( f.y1 - f.y0 );
	w.z = TheTerrainLogic->getGroundHeight( w.x, w.y );
	return w;
}

/// a rectangle of the world on the map, cut to its box; where it went, empty when off it
static DirectStrikeHudBox stripRect( const StripFrame &f, Real lx, Real ly, Real hx, Real hy, Color fill, Color edge, Int least = 0 )
{
	const DirectStrikeHudBox &lane = f.box;
	ICoord2D a = toStrip( f, lx, ly ), b = toStrip( f, hx, hy );
	Int x0 = min( a.x, b.x ), x1 = max( a.x, b.x ), y0 = min( a.y, b.y ), y1 = max( a.y, b.y );
	if( x1 - x0 < least )
	{
		const Int c = ( x0 + x1 ) / 2;
		x0 = c - least / 2;
		x1 = x0 + least;
	}
	if( y1 - y0 < least )
	{
		const Int c = ( y0 + y1 ) / 2;
		y0 = c - least / 2;
		y1 = y0 + least;
	}
	x0 = max( x0, lane.x );
	y0 = max( y0, lane.y );
	x1 = min( x1, lane.x + lane.w );
	y1 = min( y1, lane.y + lane.h );
	if( x1 <= x0 || y1 <= y0 )
		return DirectStrikeHud_box( 0, 0, 0, 0 );
	if( fill != 0 )
		TheDisplay->drawFillRect( x0, y0, x1 - x0, y1 - y0, fill );
	if( edge != 0 )
		TheDisplay->drawOpenRect( x0, y0, x1 - x0, y1 - y0, 1.0f, edge );
	return DirectStrikeHud_box( x0, y0, x1 - x0, y1 - y0 );
}

/// a fortress or tower mark: its piece tinted, or a square
static void stripMark( const StripFrame &f, const Coord3D &at, Piece piece, Int size, Color tint )
{
	const ICoord2D p = toStrip( f, at.x, at.y );
	const DirectStrikeHudBox b = DirectStrikeHud_box( p.x - size / 2, p.y - size / 2, size, size );
	const Image *image = art( piece );
	if( image != NULL )
		drawImage( image, b, tint );
	else
	{
		TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, tint );
		TheDisplay->drawOpenRect( b.x, b.y, b.w, b.h, 1.0f, GameMakeColor( 0, 0, 0, 255 ) );
	}
}

static Real healthShare( const Object *obj )
{
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : NULL;
	if( body == NULL || obj->isEffectivelyDead() || body->getMaxHealth() <= 0.0f )
		return 0.0f;
	return body->getHealth() / body->getMaxHealth();
}

/// a team's colour on the seated player's radar and bands: ours blue, theirs red
static Color sideColor( Int team )
{
	return team == s_team ? US : THEM;
}

/** What the lane maps share: the plots, the centre line, the fortresses and towers, the wave copies, the
	* jets and the camera.  The watcher's strip lies on a flat ground with the fortresses' health along its
	* top; the seated player's radar on the terrain's own picture, with every plot unit a dot. */
static void drawLaneMarks( const StripFrame &f, Bool radar )
{
	const DirectStrikeHudBox &lane = f.box;
	if( !radar )
		TheDisplay->drawFillRect( lane.x, lane.y, lane.w, lane.h, LANE_GROUND );

	// the plots at the ends, each in its player's colour
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			Coord2D lo, hi;
			if( TheDirectStrikeDirector->getSeatPlayer( t, s ) >= 0 && TheDirectStrikeDirector->getPlotBounds( t, s, &lo, &hi ) )
				s_stripPlot[ t ][ s ] = stripRect( f, lo.x, lo.y, hi.x, hi.y, radar ? UIStyle::withAlpha( PLOT_FILL, 150 ) : PLOT_FILL,
					UIStyle::withAlpha( playerColor( t, s ), 220 ) );
		}
	if( !radar )
		TheDisplay->drawOpenRect( lane.x, lane.y, lane.w, lane.h, 1.0f, LANE_EDGE );
	else
	{
		// the units standing on the plots, a dot each in their player's colour
		const Int dot = max( 2, pxs( 2 ) );
		const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
		for( size_t i = 0; i < units.size(); ++i )
		{
			const Object *obj = TheGameLogic->findObjectByID( units[ i ].id );
			if( obj == NULL )
				continue;
			const ICoord2D p = toStrip( f, obj->getPosition()->x, obj->getPosition()->y );
			if( inside( lane, &p ) )
				TheDisplay->drawFillRect( p.x - dot / 2, p.y - dot / 2, dot, dot, playerColor( units[ i ].team, units[ i ].seat ) );
		}
	}

	// the centre line, dashed: gold while nobody holds the middle, the holder's colour while one does
	const Coord3D *middle = TheDirectStrikeDirector->getMiddle();
	const Int holder = TheDirectStrikeDirector->getMiddleHolder();
	const Int mx = toStrip( f, middle->x, middle->y ).x;
	const Int dash = pxs( 3 );
	for( Int y = lane.y + pxs( 6 ); y < lane.y + lane.h; y += 2 * dash )
		TheDisplay->drawFillRect( mx - 1, y, holder < 0 ? 2 : 3, min( dash, lane.y + lane.h - y ), holder < 0 ? PRICE : radar ? sideColor( holder ) : teamColor( holder ) );

	// fortresses and towers in their team's colour; a tower down is grey where it last stood
	static Coord3D s_towerAt[ DIRECTSTRIKE_TEAMS ][ 2 ];
	static Bool s_towerKnown[ DIRECTSTRIKE_TEAMS ][ 2 ];
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
	{
		const Color tint = radar ? sideColor( t ) : teamColor( t );
		for( Int k = 0; k < 2; ++k )
		{
			const ObjectID id = TheDirectStrikeDirector->getTower( t, k );
			const Object *tower = id != INVALID_ID ? TheGameLogic->findObjectByID( id ) : NULL;
			if( tower != NULL && !tower->isEffectivelyDead() )
			{
				s_towerAt[ t ][ k ] = *tower->getPosition();
				s_towerKnown[ t ][ k ] = TRUE;
				stripMark( f, s_towerAt[ t ][ k ], LANE_MAP_TOWER, pxs( 10 ), tint );
			}
			else if( id != INVALID_ID && s_towerKnown[ t ][ k ] )
				stripMark( f, s_towerAt[ t ][ k ], LANE_MAP_TOWER, pxs( 10 ), DOWN );
		}
		const Object *fortress = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getFortress( t ) );
		if( fortress != NULL )
		{
			const Bool down = fortress->isEffectivelyDead() || TheDirectStrikeDirector->isFortressDown( t );
			stripMark( f, *fortress->getPosition(), LANE_MAP_FORTRESS, pxs( 16 ), down ? DOWN : tint );
		}
	}

	// the wave copies, a dot each in their owner's colour
	const Int dot = max( 2, pxs( 4 ) );
	for( Int i = 0; i < TheDirectStrikeDirector->getCopyCount(); ++i )
	{
		const Object *obj = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getCopyID( i ) );
		if( obj == NULL || obj->isEffectivelyDead() )
			continue;
		const ICoord2D p = toStrip( f, obj->getPosition()->x, obj->getPosition()->y );
		if( !inside( lane, &p ) )
			continue;
		const Player *owner = obj->getControllingPlayer();
		TheDisplay->drawFillRect( p.x - dot / 2, p.y - dot / 2, dot, dot, owner ? UIStyle::readable( owner->getPlayerColor() ) : UIStyle::INK );
	}

	// the jets in the air, out on a strike or flying home, as small jet marks in their owner's colour;
	// a parked jet is off the map and nowhere on the strip
	Coord3D jetAt[ DSHUD_STRIP_JETS ];
	Int jetOwner[ DSHUD_STRIP_JETS ];
	const Int jets = TheDirectStrikeDirector->getAirborneJets( jetAt, jetOwner, DSHUD_STRIP_JETS );
	const Int mark = pxs( 11 );
	for( Int j = 0; j < jets; ++j )
	{
		const ICoord2D p = toStrip( f, jetAt[ j ].x, jetAt[ j ].y );
		if( !inside( lane, &p ) )
			continue;
		const Player *owner = jetOwner[ j ] >= 0 ? ThePlayerList->getNthPlayer( jetOwner[ j ] ) : NULL;
		const Color tint = owner ? UIStyle::readable( owner->getPlayerColor() ) : UIStyle::INK;
		const DirectStrikeHudBox b = DirectStrikeHud_box( p.x - mark / 2, p.y - mark / 2, mark, mark );
		const Image *image = art( LANE_AIR_MARK );
		if( image != NULL )
			drawImage( image, b, tint );
		else
			TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, tint );
	}
	s_jetsShown = jets;

	// where the camera looks; View names its third and fourth corners wrongly, they come round the screen in order
	Coord3D corner[ 4 ];
	TheTacticalView->getScreenCornerWorldPointsAtZ( &corner[ 0 ], &corner[ 1 ], &corner[ 2 ], &corner[ 3 ], middle->z );
	IRegion2D clip;
	clip.lo.x = lane.x;
	clip.lo.y = lane.y;
	clip.hi.x = lane.x + lane.w;
	clip.hi.y = lane.y + lane.h;
	for( Int i = 0; i < 4; ++i )
	{
		const Coord3D &a = corner[ i ], &b = corner[ ( i + 1 ) % 4 ];
		ICoord2D pa = toStrip( f, a.x, a.y ), pb = toStrip( f, b.x, b.y ), ca, cb;
		if( ClipLine2D( &pa, &pb, &ca, &cb, &clip ) )
			TheDisplay->drawLine( ca.x, ca.y, cb.x, cb.y, 1.0f, VIEW_BOX );
	}

	// the strip's fortresses' health along the well's top, each from its own end: ours green, amber when low; theirs
	// amber (the radar's are in its band)
	if( radar )
		return;
	const Int barY = lane.y + pxs( 2 ), barH = pxs( 3 ), most = lane.w / 2 - pxs( 4 );
	for( Int side = 0; side < 2; ++side )
	{
		const Int team = side == 0 ? s_team : 1 - s_team;
		const Real share = healthShare( TheGameLogic->findObjectByID( TheDirectStrikeDirector->getFortress( team ) ) );
		const Int w = REAL_TO_INT( most * share );
		const Color color = side == 0 && share > 0.6f ? INCOME : AMBER;
		TheDisplay->drawFillRect( side == 0 ? lane.x + pxs( 2 ) : lane.x + lane.w - pxs( 2 ) - w, barY, w, barH, color );
	}
}

/// a watcher's strip map in the lane chip
static void drawStripMap( void )
{
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
			s_stripPlot[ t ][ s ] = DirectStrikeHud_box( 0, 0, 0, 0 );
	StripFrame f;
	if( stripFrame( &f ) )
		drawLaneMarks( f, FALSE );
}

/// a bar filled to share from its left in the colour, on a dark groove, with `ticks` hairlines across it
static void healthBar( const DirectStrikeHudBox &b, Real share, Color color, Int ticks )
{
	TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, SLOT );
	TheDisplay->drawFillRect( b.x, b.y, REAL_TO_INT( b.w * max( 0.0f, min( 1.0f, share ) ) ), b.h, color );
	for( Int k = 1; k < ticks; ++k )
		TheDisplay->drawFillRect( b.x + b.w * k / ticks, b.y, 1, b.h, KEYLINE );
	TheDisplay->drawOpenRect( b.x - 1, b.y - 1, b.w + 2, b.h + 2, 1.0f, KEYLINE );
}

/// the value of a team's plots: every unit with its ranks, upgrades and passengers, as bought
static Int armyValue( Int team )
{
	Int value = 0;
	const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
	for( size_t i = 0; i < units.size(); ++i )
	{
		const DirectStrikeDirector::PlotUnit &u = units[ i ];
		if( u.team != team )
			continue;
		value += u.cost + u.veterancyPaid + u.upgradesPaid;
		for( size_t p = 0; p < u.passengers.size(); ++p )
			value += u.passengers[ p ].cost + u.passengers[ p ].veterancyPaid;
	}
	return value;
}

/// a mark piece tinted, centred in b, or a square
static void markIn( const DirectStrikeHudBox &b, Piece piece, Color tint )
{
	const Image *image = art( piece );
	if( image != NULL )
		drawImage( image, b, tint );
	else
		TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, tint );
}

/** The radar glass: the island as the radar's own terrain picture, the lane's marks over it, and in the
	* letterbox bands what the map cannot show.  The top band holds each side's fortress and tower health,
	* ours from the left and theirs from the middle; the bottom band each side's army on the plots, ours
	* left and theirs right, and the middle's bonus between them in the holder's colour. */
static void drawRadar( void )
{
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
			s_stripPlot[ t ][ s ] = DirectStrikeHud_box( 0, 0, 0, 0 );
	const DirectStrikeHudBox &glass = s_layout.radarGlass;
	TheDisplay->drawFillRect( glass.x, glass.y, glass.w, glass.h, GameMakeColor( 6, 9, 12, 255 ) );
	StripFrame f;
	if( !radarFrame( &f ) )
		return;
	TheRadar->drawTerrain( f.box.x, f.box.y, f.box.x + f.box.w, f.box.y + f.box.h, f.flip );
	drawLaneMarks( f, TRUE );

	// the bands: the letterbox where the map leaves one, at least a line of text high either way
	const Int least = pxs( 22 );
	const Int topH = max( least, f.box.y - glass.y ), footY = min( f.box.y + f.box.h, glass.y + glass.h - least );
	const DirectStrikeHudBox top = DirectStrikeHud_box( glass.x, glass.y, glass.w, topH );
	const DirectStrikeHudBox foot = DirectStrikeHud_box( glass.x, footY, glass.w, glass.y + glass.h - footY );
	TheDisplay->drawFillRect( top.x, top.y, top.w, top.h, GameMakeColor( 6, 9, 12, 210 ) );
	TheDisplay->drawFillRect( foot.x, foot.y, foot.w, foot.h, GameMakeColor( 6, 9, 12, 210 ) );

	const Int half = top.w / 2, cy = top.y + top.h / 2;
	for( Int side = 0; side < 2; ++side )
	{
		const Int team = side == 0 ? s_team : 1 - s_team;
		const Color color = sideColor( team );
		Int x = top.x + side * half + pxs( 6 );
		const Int right = top.x + ( side + 1 ) * half - pxs( 6 );
		const Object *fortress = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getFortress( team ) );
		const Real fortShare = TheDirectStrikeDirector->isFortressDown( team ) ? 0.0f : healthShare( fortress );
		const Int mark = pxs( 14 );
		const DirectStrikeHudBox fortMark = DirectStrikeHud_box( x, cy - mark / 2, mark, mark );
		markIn( fortMark, LANE_MAP_FORTRESS, fortShare > 0.0f ? color : DOWN );
		x += mark + pxs( 4 );
		// the towers share what the fortress's bar leaves, a mark and a bar each
		Int towers = 0;
		for( Int k = 0; k < 2; ++k )
			towers += TheDirectStrikeDirector->getTower( team, k ) != INVALID_ID ? 1 : 0;
		const Int room = right - x;
		const Int fortW = towers > 0 ? room * 45 / 100 : room;
		const DirectStrikeHudBox fortBar = DirectStrikeHud_box( x, cy - pxs( 4 ), fortW, pxs( 8 ) );
		healthBar( fortBar, fortShare, color, 5 );
		UnicodeString name;
		name.format( u"%d%%", REAL_TO_INT( fortShare * 100.0f + 0.5f ) );
		tip( DirectStrikeHud_box( fortMark.x, top.y, fortBar.x + fortBar.w - fortMark.x, top.h ), name );
		x += fortW + pxs( 8 );
		const Int each = towers > 0 ? ( right - x ) / towers : 0;
		for( Int k = 0; k < 2; ++k )
		{
			const ObjectID id = TheDirectStrikeDirector->getTower( team, k );
			if( id == INVALID_ID )
				continue;
			const Real share = healthShare( TheGameLogic->findObjectByID( id ) );
			const Int tm = pxs( 10 );
			markIn( DirectStrikeHud_box( x, cy - tm / 2, tm, tm ), LANE_MAP_TOWER, share > 0.0f ? color : DOWN );
			if( share > 0.0f )
				healthBar( DirectStrikeHud_box( x + tm + pxs( 3 ), cy - pxs( 3 ), each - tm - pxs( 8 ), pxs( 6 ) ), share, color, 1 );
			else
			{
				// down: a cross through its mark
				TheDisplay->drawLine( x, cy - tm / 2, x + tm, cy + tm / 2, 2.0f, BLOCKED );
				TheDisplay->drawLine( x, cy + tm / 2, x + tm, cy - tm / 2, 2.0f, BLOCKED );
			}
			x += each;
		}
	}

	GameFont *figure = font( TYPE_ROW );
	const Int holder = TheDirectStrikeDirector->getMiddleHolder();
	drawText( money( armyValue( s_team ) ), figure, foot.x + pxs( 8 ), foot.y, foot.h, UIStyle::readable( US ) );
	drawText( money( armyValue( 1 - s_team ) ), figure, foot.x + foot.w - pxs( 8 ), foot.y, foot.h, UIStyle::readable( THEM ), 1 );
	UnicodeString bonus;
	bonus.format( u"+%d%%", (Int)DIRECTSTRIKE_MIDDLE_BONUS_PERCENT );
	const Color bonusColor = holder < 0 ? TEXT_DIM : holder == s_team ? TEXT_GREEN : UIStyle::readable( THEM );
	drawText( bonus, figure, foot.x + foot.w / 2, foot.y, foot.h, bonusColor, 0 );
	tip( DirectStrikeHud_box( foot.x, foot.y, foot.w / 3, foot.h ), label( "GUI:LaneArmyTip" ) );
	tip( DirectStrikeHud_box( foot.x + foot.w * 2 / 3, foot.y, foot.w / 3, foot.h ), label( "GUI:LaneArmyTip" ) );
	tip( DirectStrikeHud_box( foot.x + foot.w / 3, foot.y, foot.w / 3, foot.h ), label( "GUI:LaneMiddleTip" ) );
}

/// wall seconds to the seated player's own next wave, -1 when he has none coming
static Int yourWaveSeconds( void )
{
	const Int tick = (Int)TheDirectStrikeDirector->getTickCount();
	for( Int k = 0; k < DIRECTSTRIKE_SEATS; ++k )
		if( seatOnTick( s_team, tick + k ) == s_seat )
			return secondsToTick() + k * tickSeconds();
	return -1;
}

/** The wave bar under the lane: each team's next wave in its seat's colour, ours filling from the
	* left and theirs from the right, each (1 - f) of its half, meeting at the gold middle tick as the
	* waves go out; f is the share of the tick still to run.  The pointer over a half names that seat. */
static void drawWaveBar( void )
{
	const DirectStrikeHudBox &b = s_layout.waveBar;
	chip( b, LANE_BAR_CHIP );
	// the groove 4 in, the fills 1 inside its rim
	const Int in = pxs( 4 );
	const DirectStrikeHudBox groove = DirectStrikeHud_box( b.x + in, b.y + in, b.w - 2 * in, b.h - 2 * in );
	if( art( LANE_BAR_CHIP ) == NULL )
		TheDisplay->drawFillRect( groove.x, groove.y, groove.w, groove.h, GameMakeColor( 34, 40, 48, 255 ) );
	const DirectStrikeHudBox fills = DirectStrikeHud_box( groove.x + 1, groove.y + 1, groove.w - 2, groove.h - 2 );
	const Real f = min( 1.0f, (Real)secondsToTick() / (Real)tickSeconds() );
	const Int tick = (Int)TheDirectStrikeDirector->getTickCount();
	const Int half = fills.w / 2;
	for( Int side = 0; side < 2; ++side )
	{
		const Int team = side == 0 ? s_team : 1 - s_team;
		const Int next = seatOnTick( team, tick );
		if( next < 0 )
			continue;
		const Int w = REAL_TO_INT( half * ( 1.0f - f ) );
		TheDisplay->drawFillRect( side == 0 ? fills.x : fills.x + fills.w - w, fills.y, w, fills.h, playerColor( team, next ) );
		tip( DirectStrikeHud_box( side == 0 ? b.x : b.x + b.w / 2, b.y, b.w / 2, b.h ), seatTip( team, next ) );
	}
	TheDisplay->drawFillRect( fills.x + half - 1, b.y + pxs( 3 ), 2, pxs( 8 ), GameMakeColor( 242, 194, 48, 255 ) );
}

/// the countdown to the next spawn tick, in its own chip under the bar
static void drawCountdown( void )
{
	const DirectStrikeHudBox &c = s_layout.countdown;
	chip( c, LANE_COUNT_CHIP );
	// the chip's 36 px is 24 at 720, short of the title face the readable floor grows there
	GameFont *font = bigFont()->height <= c.h - pxs( 6 ) ? bigFont() : priceFont();
	drawText( clockText( secondsToTick() ), font, c.x + c.w / 2, c.y, c.h, WHITE, 0 );
}

/// the match clock under the your-wave chip: wall time since the start, in the secondary ink
static void drawMatchClock( void )
{
	const DirectStrikeHudBox &b = s_layout.matchClock;
	chip( b, LANE_COUNT_CHIP );
	drawText( clockText( (Int)( TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND ) ), priceFont(), b.x + b.w / 2, b.y, b.h, TEXT_GREY, 0 );
	tip( b, label( "GUI:LaneMatchClock" ) );
}

/// a watcher's floating top: each chip stands on its own rect
static void drawTop( void )
{
	const DirectStrikeHudLayout &l = s_layout;
	chip( l.map, LANE_LANE_CHIP );
	drawStripMap();
	drawWaveBar();
	drawCountdown();
	drawMatchClock();

	// the menu keys
	const struct { const DirectStrikeHudBox *box; Piece piece; const char *tipKey; } KEYS[ 2 ] =
	{
		{ &l.menu, SIDEBAR_KEY_MENU, "GUI:LaneMenu" },
		{ &l.diplomacy, SIDEBAR_KEY_DIPLOMACY, "GUI:LaneDiplomacy" },
	};
	for( Int k = 0; k < 2; ++k )
	{
		const DirectStrikeHudBox &b = *KEYS[ k ].box;
		const Bool flat = art( KEYS[ k ].piece ) == NULL;
		key( b, KEYS[ k ].piece, FALSE );
		if( flat && k == 0 )
			for( Int i = 0; i < 3; ++i )
				line( 0.38f, 0.3f + 0.2f * i, 0.62f, 0.3f + 0.2f * i, b, WHITE );
		else if( flat )
		{
			const DirectStrikeHudBox bubble = DirectStrikeHud_box( b.x + b.w * 3 / 8, b.y + b.h / 4, b.w / 4, b.h * 2 / 5 );
			TheDisplay->drawOpenRect( bubble.x, bubble.y, bubble.w, bubble.h, 2.0f, WHITE );
			line( 0.44f, 0.65f, 0.42f, 0.82f, b, WHITE );
		}
		tip( b, label( KEYS[ k ].tipKey ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** A seat's frame: its colour, what it is paid, what its plot is worth, and the plot itself small.
	* Held Tab lays these out for every other seat; the pointer over a plot on
	* the strip map raises one under the plate. */
//-------------------------------------------------------------------------------------------------
static void drawPlotFrame( const DirectStrikeHudBox &b, Int team, Int seat )
{
	const Image *frame = art( LANE_ENEMY_PLOT_FRAME );
	if( frame != NULL )
		drawImage( frame, b );
	else
		plate( b );
	const DirectStrikeHudBox glass = DirectStrikeHud_box( b.x + pxs( 5 ), b.y + pxs( 5 ), b.w - pxs( 10 ), b.h - pxs( 10 ) );
	TheDisplay->drawFillRect( glass.x, glass.y, pxs( 3 ), glass.h, playerColor( team, seat ) );

	Int army = 0;
	const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
	for( size_t i = 0; i < units.size(); ++i )
		if( units[ i ].team == team && units[ i ].seat == seat )
			army += units[ i ].cost;
	UnicodeString pay;
	pay.format( u"+%u", TheDirectStrikeDirector->getIncome( team, seat ) );
	drawText( pay, priceFont(), glass.x + pxs( 9 ), glass.y + pxs( 4 ), pxs( 24 ), INCOME );
	drawText( money( army ), bodyFont(), glass.x + pxs( 9 ), glass.y + pxs( 30 ), pxs( 20 ), PRICE );

	// the plot to scale, front at the bottom
	const Int cols = TheDirectStrikeDirector->getGridCols( team, seat, DIRECTSTRIKE_GRID_GROUND );
	const Int rows = TheDirectStrikeDirector->getGridRows( team, seat, DIRECTSTRIKE_GRID_GROUND );
	if( cols <= 0 || rows <= 0 )
		return;
	const Int roomW = glass.w / 2, roomH = glass.h - pxs( 6 );
	const Int cell = max( 1, min( pxs( 3 ), min( roomW / cols, roomH / rows ) ) );
	const Int right = glass.x + glass.w - pxs( 4 );
	const Int bottom = glass.y + glass.h - pxs( 3 );
	const Color owner = playerColor( team, seat );
	const DirectStrikeHudBox g = DirectStrikeHud_box( right - cols * cell, bottom - rows * cell, cols * cell, rows * cell );
	TheDisplay->drawFillRect( g.x, g.y, g.w, g.h, PLOT_FILL );
	TheDisplay->drawOpenRect( g.x - 1, g.y - 1, g.w + 2, g.h + 2, 1.0f, UIStyle::withAlpha( owner, 160 ) );
	for( size_t i = 0; i < units.size(); ++i )
	{
		const DirectStrikeDirector::PlotUnit &u = units[ i ];
		if( u.team != team || u.seat != seat )
			continue;
		const Int x = g.x + u.col * cell, y = g.y + g.h - ( u.row + u.size ) * cell;
		TheDisplay->drawFillRect( x, y, u.size * cell, u.size * cell, owner );
	}
}

static void drawScoreboard( void )
{
	const DirectStrikeHudLayout &l = s_layout;
	Int frame = 0;
	for( Int pass = 0; pass < 2; ++pass )
	{
		const Int team = pass == 0 ? 1 - s_team : s_team;
		for( Int seat = 0; seat < DIRECTSTRIKE_SEATS && frame < DSHUD_PLOT_FRAMES; ++seat )
		{
			if( TheDirectStrikeDirector->getSeatPlayer( team, seat ) < 0 || ( s_seated && team == s_team && seat == s_seat ) )
				continue;
			drawPlotFrame( l.plotFrame[ frame ], team, seat );
			tip( l.plotFrame[ frame ], seatTip( team, seat ) );
			++frame;
		}
	}
}

/** The pointer over a seat's plot on a lane map: its frame over the radar box for a seated player, under the
	* wave bar beside the countdown for a watcher. */
static void drawStripHover( void )
{
	const ICoord2D *mouse = mousePos();
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			if( s_stripPlot[ t ][ s ].w <= 0 || !inside( grow( s_stripPlot[ t ][ s ], 1 ), mouse ) )
				continue;
			const DirectStrikeHudBox &bar = s_layout.waveBar, &count = s_layout.countdown, &radar = s_layout.radarPlate;
			const Int w = s_layout.plotFrame[ 0 ].w, h = s_layout.plotFrame[ 0 ].h;
			const Int x = mouse->x < count.x + count.w / 2 ? max( bar.x, count.x - pxs( 10 ) - w ) : count.x + count.w + pxs( 10 );
			drawPlotFrame( s_seated ? DirectStrikeHud_box( radar.x + pxs( 8 ), radar.y - pxs( 8 ) - h, w, h )
				: DirectStrikeHud_box( x, bar.y + bar.h + pxs( 8 ), w, h ), t, s );
			s_tip = seatTip( t, s );
			return;
		}
}

//-------------------------------------------------------------------------------------------------
// The bar: its painting, the build grid's cards, the money, the tabs' clock, the front, the keys; the cards
// the open upgrades and a dragged unit show
//-------------------------------------------------------------------------------------------------

/// a part of a card, in the art's 100x116 frame
static DirectStrikeHudBox cardPart( const DirectStrikeHudBox &card, Int x0, Int y0, Int x1, Int y1 )
{
	const Int lx = card.x + card.w * x0 / 100, ly = card.y + card.h * y0 / 116;
	return DirectStrikeHud_box( lx, ly, card.x + card.w * x1 / 100 - lx, card.y + card.h * y1 / 116 - ly );
}

/** A card: its frame (gold for the hero), the picture, and in the band under it the price, or the
	* check when it is done.  `dim` greys the picture; `lit` rings the card that is armed. */
static void drawCard( const DirectStrikeHudBox &c, const Image *picture, Int price, Bool dim, Bool done, Bool hero, Bool lit, Bool air )
{
	const Image *frame = art( hero ? LANE_CARD_HERO : LANE_CARD );
	const DirectStrikeHudBox well = cardPart( c, 5, 5, 95, 77 ), band = cardPart( c, 8, 84, 92, 108 );
	if( frame != NULL )
		drawImage( frame, c );
	else
	{
		TheDisplay->drawFillRect( c.x, c.y, c.w, c.h, CARD_FACE );
		TheDisplay->drawFillRect( well.x, well.y, well.w, well.h, WELL );
		TheDisplay->drawFillRect( band.x, band.y, band.w, band.h, WELL );
		TheDisplay->drawOpenRect( c.x, c.y, c.w, c.h, hero ? 2.0f : 1.0f, hero ? PRICE : PLATE_EDGE );
	}
	if( picture != NULL )
	{
		const DirectStrikeHudBox p = cardPart( c, 7, 7, 93, 76 );
		drawImage( picture, p, dim ? DIM : 0xFFFFFFFF );
	}
	if( air )
		airMark( cardPart( c, 8, 56, 26, 74 ) );
	if( done )
		doneMark( cardPart( c, 40, 86, 60, 106 ) );
	else if( price >= 0 )
	{
		// at 720 the readable face overruns a $1,500 band; the dollar goes first
		UnicodeString text = money( price );
		Int w = 0, h = 0;
		DisplayString *measure = pooled( text, priceFont() );
		if( measure != NULL )
			measure->getSize( &w, &h );
		if( w > band.w )
			text = UIStyle::grouped( price );
		drawText( text, priceFont(), band.x + band.w / 2, band.y, band.h, dim ? UIStyle::MUTED : PRICE, 0 );
	}
	if( lit )
		TheDisplay->drawOpenRect( c.x - 1, c.y - 1, c.w + 2, c.h + 2, 2.0f, UIStyle::ACTIVE );
}

/// the wall seconds before the seat's paid tech tier opens, 0 when none is on the way
static Int techWait( void )
{
	const UnsignedInt ready = TheDirectStrikeDirector->getTechReadyFrame( s_team, s_seat ), now = TheGameLogic->getFrame();
	return ready > now ? (Int)( ( ready - now + LOGICFRAMES_PER_SECOND - 1 ) / LOGICFRAMES_PER_SECOND ) : 0;
}

/** The build grid's cells (s_cells) for this draw: the hero in the top row's last cell, then every unit of
	* the open tiers in tier order and one locked card for the next tier, row by row round the hero.  Past
	* the twelve a page holds beside its page key, the bottom row's last cell turns the page. */
static void fillGrid( void )
{
	for( Int c = 0; c < DSHUD_GRID_CELLS; ++c )
	{
		s_cells[ c ].kind = CELL_EMPTY;
		s_cells[ c ].thing = NULL;
		s_cells[ c ].tier = 0;
	}
	s_hero = NULL;
	DirectStrikeRosterItem roster[ DIRECTSTRIKE_ROSTER_MAX ];
	const Int count = DirectStrike_roster( s_player, roster, DIRECTSTRIKE_ROSTER_MAX );
	GridCell list[ DIRECTSTRIKE_ROSTER_MAX ];
	Int listed = 0;
	const Int tech = techLevel();
	for( Int tier = 1; tier <= DIRECTSTRIKE_TECH_TIERS && tier <= tech + 1; ++tier )
		for( Int i = 0; i < count && listed < DIRECTSTRIKE_ROSTER_MAX; ++i )
		{
			if( roster[ i ].hero || roster[ i ].tier != tier )
				continue;
			list[ listed ].kind = tier <= tech ? CELL_UNIT : CELL_LOCK;
			list[ listed ].thing = roster[ i ].thing;
			list[ listed ].tier = tier;
			++listed;
			if( tier > tech )
				break;
		}
	for( Int i = 0; i < count && s_hero == NULL; ++i )
		if( roster[ i ].hero )
			s_hero = roster[ i ].thing;
	if( s_hero != NULL )
	{
		s_cells[ HERO_CELL ].kind = CELL_HERO;
		s_cells[ HERO_CELL ].thing = s_hero;
	}

	// the cells the list runs through, the hero's skipped
	Int order[ DSHUD_GRID_CELLS ];
	Int open = 0;
	for( Int c = 0; c < DSHUD_GRID_CELLS; ++c )
		if( c != HERO_CELL )
			order[ open++ ] = c;
	const Int perPage = listed > open ? open - 1 : open;
	s_pages = max( 1, ( listed + perPage - 1 ) / perPage );
	s_page = min( s_page, s_pages - 1 );
	for( Int k = 0; k < perPage && s_page * perPage + k < listed; ++k )
		s_cells[ order[ k ] ] = list[ s_page * perPage + k ];
	if( s_pages > 1 )
		s_cells[ PAGE_CELL ].kind = CELL_PAGE;
}

/// a dark band at alpha over the box, as the design lays one under a price
static void shade( const DirectStrikeHudBox &b, Int alpha )
{
	TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, GameMakeColor( 0, 0, 0, alpha ) );
}

/** A cell of the build grid as design 2 draws it: the cameo filling the cell two pixels in, a dark band at
	* its foot with the price (white, red when the money is short, gold for the hero), a locked tier's card
	* grey with the lock and the tier's price, the hero gold-rimmed with a star.  A tier's first card wears
	* its tier mark in the corner. */
static void drawCell( Int c )
{
	const GridCell &cell = s_cells[ c ];
	const DirectStrikeHudBox &r = s_layout.cells[ c ];
	const DirectStrikeHudBox in = DirectStrikeHud_box( r.x + pxs( 2 ), r.y + pxs( 2 ), r.w - pxs( 4 ), r.h - pxs( 4 ) );
	const Int band = pxs( 17 );
	const DirectStrikeHudBox foot = DirectStrikeHud_box( in.x, in.y + in.h - band, in.w, band );
	const Bool hot = inside( r, mousePos() ) && !s_dragging && s_moving == INVALID_ID && s_passengerOf == INVALID_ID;
	const Int cash = localMoney();
	GameFont *priceFace = font( TYPE_PRICE );

	if( cell.kind == CELL_PAGE )
	{
		TheDisplay->drawFillRect( in.x, in.y, in.w, in.h, hot ? KEY_FACE_HOT : KEY_FACE );
		TheDisplay->drawOpenRect( in.x, in.y, in.w, in.h, 1.0f, hot ? UIStyle::EDGE_LIT : PLATE_EDGE );
		UnicodeString page;
		page.format( u"%d/%d", s_page + 1, s_pages );
		drawText( page, font( TYPE_BODY ), in.x + in.w / 2, in.y, in.h - band, WHITE, 0 );
		// a chevron pointing on
		const Int cx = in.x + in.w / 2, cy = in.y + in.h - band / 2 - pxs( 4 );
		TheDisplay->drawLine( cx - pxs( 8 ), cy - pxs( 4 ), cx, cy + pxs( 3 ), 2.0f, PRICE );
		TheDisplay->drawLine( cx, cy + pxs( 3 ), cx + pxs( 8 ), cy - pxs( 4 ), 2.0f, PRICE );
		return;
	}
	if( cell.kind == CELL_EMPTY || cell.thing == NULL || ( s_dragging && s_dragCard == c ) )
		return;

	const Bool hero = cell.kind == CELL_HERO, lock = cell.kind == CELL_LOCK;
	const Bool bought = hero && TheDirectStrikeDirector->isHeroBought( s_team, s_seat );
	const Int price = lock ? DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_TECH, cell.tier ) : cell.thing->calcCostToBuild( s_player );
	const Bool poor = cash < price;
	if( cell.thing->getButtonImage() != NULL )
		drawImage( cell.thing->getButtonImage(), in, lock || bought ? DIM : 0xFFFFFFFF );
	if( lock )
		shade( in, 120 );
	else if( poor && !bought )
		shade( in, 110 );
	if( DirectStrikeDirector::isJet( cell.thing ) && !lock )
		airMark( DirectStrikeHud_box( in.x + pxs( 3 ), foot.y - pxs( 17 ), pxs( 16 ), pxs( 16 ) ) );
	shade( foot, 178 );

	if( lock )
	{
		const Int wait = techWait();
		const DirectStrikeHudBox lockBox = DirectStrikeHud_box( in.x + ( in.w - pxs( 18 ) ) / 2, in.y + ( in.h - band - pxs( 20 ) ) / 2, pxs( 18 ), pxs( 20 ) );
		if( wait > 0 )
		{
			// paid and on the way: the card fills from the foot as the wait runs out, the time left in the band
			const Int total = (Int)( ( DIRECTSTRIKE_TECH_RESEARCH_FRAMES + LOGICFRAMES_PER_SECOND - 1 ) / LOGICFRAMES_PER_SECOND );
			const Int filled = ( in.h - band ) * ( total - min( wait, total ) ) / max( total, 1 );
			TheDisplay->drawFillRect( in.x, foot.y - filled, in.w, filled, GameMakeColor( 242, 194, 48, 80 ) );
			drawText( clockText( wait ), priceFace, foot.x + foot.w / 2, foot.y, foot.h, PRICE, 0 );
		}
		else
		{
			lockMark( lockBox );
			drawText( money( price ), priceFace, foot.x + foot.w / 2, foot.y, foot.h, poor ? TEXT_GREY : PRICE, 0 );
		}
	}
	else if( bought )
		doneMark( DirectStrikeHud_box( foot.x + ( foot.w - foot.h ) / 2, foot.y, foot.h, foot.h ) );
	else
		drawText( money( price ), priceFace, foot.x + foot.w / 2, foot.y, foot.h, poor ? TEXT_RED : hero ? TEXT_GOLD : WHITE, 0 );

	if( hero )
	{
		TheDisplay->drawOpenRect( r.x + 1, r.y + 1, r.w - 2, r.h - 2, 2.0f, TEXT_GOLD );
		const Image *star = art( LANE_HERO_STAR );
		if( star != NULL )
			drawImage( star, DirectStrikeHud_box( r.x + r.w - pxs( 21 ), r.y + pxs( 3 ), pxs( 18 ), pxs( 18 ) ) );
	}

	// the first card of a tier wears its mark
	const Int previous = c == 0 ? -1 : c - 1 == HERO_CELL ? c - 2 : c - 1;
	if( !hero && ( previous < 0 || s_cells[ previous ].tier != cell.tier ) )
	{
		const DirectStrikeHudBox tag = DirectStrikeHud_box( in.x, in.y, pxs( 20 ), pxs( 20 ) );
		shade( tag, 170 );
		const Image *mark = art( (Piece)( LANE_TIER_MARK1 + cell.tier - 1 ) );
		if( mark != NULL )
			drawImage( mark, tag );
	}

	if( s_armed == cell.thing && !s_dragging )
		TheDisplay->drawOpenRect( r.x, r.y, r.w, r.h, 2.0f, UIStyle::ACTIVE );
	else if( hot && !bought )
		TheDisplay->drawOpenRect( r.x, r.y, r.w, r.h, 1.0f, UIStyle::EDGE_LIT );

	if( lock )
	{
		UnicodeString name;
		name.format( label( "GUI:LaneTier" ).str(), cell.tier );
		tip( r, name );
	}
	else
		tip( r, cell.thing->getDisplayName() );
}

/** The side's own command bar, its radar box and centre box, from the scheme on screen: the bar's windows
	* are hidden under the HUD, the painting is drawn here, and its right box stays off (Direct Strike has
	* nothing to select). */
static void drawBarPainting( void )
{
	ControlBarSchemeManager *schemes = TheControlBar != NULL ? TheControlBar->getControlBarSchemeManager() : NULL;
	if( schemes == NULL )
		return;
	schemes->drawPaintingPiece( ControlBar::CB_PANEL_LEFT );
	schemes->drawPaintingPiece( ControlBar::CB_PANEL_CENTER );
}

/// the money window: the money gold after the painted "$", what the next tick pays green at its right end
static void drawMoneyTab( void )
{
	const DirectStrikeHudBox &m = s_layout.money;
	drawText( UIStyle::grouped( localMoney() ), font( 20.0f ), m.x, m.y, m.h, TEXT_GOLD );
	UnicodeString pay;
	pay.format( u"+%u", TheDirectStrikeDirector->getIncome( s_team, s_seat ) );
	drawText( pay, font( TYPE_BODY ), m.x + m.w - pxs( 5 ), m.y, m.h, TEXT_GREEN, 1 );
	UnicodeString level;
	level.format( label( "GUI:LaneIncome" ).str(), TheDirectStrikeDirector->getIncomeLevel( s_team, s_seat ), (Int)DIRECTSTRIKE_INCOME_TIERS );
	tip( s_layout.moneyPlate, level );
}

/** The command tabs' three boxes: the wave's number in the first, the clock to the next wave across the
	* other two, their divider glassed over.  The clock's tooltip says when the player's own wave goes. */
static void drawTabs( void )
{
	const DirectStrikeHudLayout &l = s_layout;
	const DirectStrikeHudBox clock = DirectStrikeHud_box( l.tabs[ 1 ].x, l.tabs[ 1 ].y, l.tabs[ 2 ].x + l.tabs[ 2 ].w - l.tabs[ 1 ].x, l.tabs[ 1 ].h );
	const Bool ready = s_player != NULL && TheDirectStrikeDirector->isPlayerReady( s_player->getPlayerIndex() );
	Int readyCount = 0, humanCount = 0;
	TheDirectStrikeDirector->getReadyCounts( &readyCount, &humanCount );
	const Bool hot = inside( clock, mousePos() );
	TheDisplay->drawFillRect( clock.x, clock.y, clock.w, clock.h,
														ready ? GameMakeColor( 14, 38, 18, 255 ) : hot ? GameMakeColor( 20, 26, 16, 255 ) : GameMakeColor( 10, 14, 8, 255 ) );
	if( ready )
		TheDisplay->drawOpenRect( clock.x, clock.y, clock.w, clock.h, 2.0f, TEXT_GREEN );
	else if( hot )
		TheDisplay->drawOpenRect( clock.x, clock.y, clock.w, clock.h, 1.0f, UIStyle::EDGE_LIT );
	UnicodeString wave;
	wave.format( u"W%u", TheDirectStrikeDirector->getTickCount() + 1 );
	drawText( wave, font( TYPE_ROW ), l.tabs[ 0 ].x + l.tabs[ 0 ].w / 2, l.tabs[ 0 ].y, l.tabs[ 0 ].h, TEXT_GREY, 0 );
	drawText( clockText( secondsToTick() ), font( 20.0f ), clock.x + clock.w / 2, clock.y, clock.h, ready ? TEXT_GREEN : TEXT_GOLD, 0 );
	if( readyCount > 0 && humanCount > 1 )
	{
		UnicodeString vote;
		vote.format( u"%d/%d", readyCount, humanCount );
		drawText( vote, font( TYPE_ROW ), clock.x + clock.w - pxs( 4 ), clock.y, clock.h, TEXT_GREEN, 1 );
	}
	UnicodeString matchTime;
	matchTime.format( u"%s %s", label( "GUI:LaneMatchClock" ).str(), clockText( (Int)( TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND ) ).str() );
	tip( l.tabs[ 0 ], matchTime );
	UnicodeString clockTip;
	const Int yours = yourWaveSeconds();
	if( yours >= 0 )
		clockTip.format( label( "GUI:LaneYourWave" ).str(), clockText( yours ).str() );
	if( humanCount > 0 )
	{
		UnicodeString readyStr;
		readyStr.format( label( ready ? "GUI:LaneReadyWaiting" : "GUI:LaneReadyTip" ).str(), readyCount, humanCount );
		if( !clockTip.isEmpty() )
			clockTip.concat( u"  |  " );
		clockTip.concat( readyStr );
	}
	if( !clockTip.isEmpty() )
		tip( clock, clockTip );
}

/** How far each team's push has come along the lane, 0 at our fortress and 1 at theirs: our furthest wave
	* copy and their furthest, each at its own end while it has none out. */
static void frontOf( Real *ours, Real *theirs )
{
	*ours = 0.0f;
	*theirs = 1.0f;
	const Object *a = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getFortress( s_team ) );
	const Object *b = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getFortress( 1 - s_team ) );
	const Real from = a != NULL ? a->getPosition()->x : TheDirectStrikeDirector->getSpawn( s_team )->x;
	const Real to = b != NULL ? b->getPosition()->x : TheDirectStrikeDirector->getSpawn( 1 - s_team )->x;
	if( fabs( to - from ) < 1.0f )
		return;
	for( Int i = 0; i < TheDirectStrikeDirector->getCopyCount(); ++i )
	{
		const Object *obj = TheGameLogic->findObjectByID( TheDirectStrikeDirector->getCopyID( i ) );
		const Player *owner = obj != NULL && !obj->isEffectivelyDead() ? obj->getControllingPlayer() : NULL;
		Int team, seat;
		if( owner == NULL || !TheDirectStrikeDirector->seatOf( owner, &team, &seat ) )
			continue;
		const Real t = max( 0.0f, min( 1.0f, ( obj->getPosition()->x - from ) / ( to - from ) ) );
		if( team == s_team )
			*ours = max( *ours, t );
		else
			*theirs = min( *theirs, t );
	}
}

/** The power bar as the front: our push blue from the left to our furthest copy, theirs red from the right to
	* theirs, the ground nobody holds dark between them, a white mark where they meet, and the centre line in
	* the middle's holder's colour, gold while nobody holds it. */
static void drawTug( void )
{
	const DirectStrikeHudBox &b = s_layout.power;
	Real ours, theirs;
	frontOf( &ours, &theirs );
	TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, SLOT );
	if( ours >= theirs )
		ours = theirs = 0.5f * ( ours + theirs );
	const Int xo = b.x + REAL_TO_INT( b.w * ours ), xt = b.x + REAL_TO_INT( b.w * theirs );
	TheDisplay->drawFillRect( b.x, b.y, xo - b.x, b.h, US );
	TheDisplay->drawFillRect( xt, b.y, b.x + b.w - xt, b.h, THEM );
	TheDisplay->drawFillRect( b.x, b.y, b.w, max( 1, b.h / 3 ), GameMakeColor( 255, 255, 255, 40 ) );
	const Int holder = TheDirectStrikeDirector->getMiddleHolder();
	const Int xc = b.x + b.w / 2;
	TheDisplay->drawFillRect( xc - 1, b.y - pxs( 3 ), 2, b.h + pxs( 6 ), holder < 0 ? PRICE : sideColor( holder ) );
	if( xo == xt )
	{
		triangleDown( xo, b.y, pxs( 6 ) + 1, KEYLINE );
		triangleDown( xo, b.y - 1, pxs( 6 ), WHITE );
	}
	tip( DirectStrikeHud_box( b.x, b.y - pxs( 6 ), b.w, b.h + pxs( 12 ) ), label( "GUI:LaneFrontTip" ) );
}

/** The right column's last two boxes: whose wave goes next on each side, ours over theirs, a colour stripe
	* and the name, the local player's own as "YOU" in gold. */
static void drawNextSeats( void )
{
	const Int tick = (Int)TheDirectStrikeDirector->getTickCount();
	for( Int k = 0; k < 2; ++k )
	{
		const DirectStrikeHudBox &b = s_layout.side[ 2 + k ];
		const Int team = k == 0 ? s_team : 1 - s_team;
		const Int seat = seatOnTick( team, tick );
		TheDisplay->drawFillRect( b.x + 1, b.y + 1, b.w - 2, b.h - 2, GameMakeColor( 0, 0, 0, 200 ) );
		if( seat < 0 )
			continue;
		const Bool me = team == s_team && seat == s_seat;
		TheDisplay->drawOpenRect( b.x + 1, b.y + 1, b.w - 2, b.h - 2, 1.0f, me ? TEXT_GOLD : KEYLINE );
		TheDisplay->drawFillRect( b.x + pxs( 3 ), b.y + pxs( 4 ), pxs( 5 ), b.h - pxs( 8 ), playerColor( team, seat ) );
		Player *p = seatPlayer( team, seat );
		UnicodeString name = me ? label( "GUI:LaneYou" ) : p != NULL ? p->getPlayerDisplayName() : UnicodeString::TheEmptyString;
		GameFont *face = font( TYPE_ROW );
		const Int room = b.w - pxs( 12 );
		// a name past the box loses letters from its end behind an ellipsis
		if( textWidth( name, face ) > room )
		{
			UnicodeString cut;
			do
			{
				name.removeLastChar();
				cut = name;
				cut.concat( (WideChar)0x2026 );
			}
			while( name.getLength() > 1 && textWidth( cut, face ) > room );
			name = cut;
		}
		drawText( name, face, b.x + pxs( 9 ) + room / 2, b.y, b.h, me ? TEXT_GOLD : WHITE, 0 );
		tip( b, seatTip( team, seat ) );
	}
}

static_assert( DIRECTSTRIKE_MIXED_UPGRADES_MAX <= DSHUD_UPGRADE_CELLS, "the open upgrades show every one a Mixed seat may buy" );

/// the side's upgrades the seat may buy, as the open row lists them
static Int listUpgrades( const UpgradeTemplate **list )
{
	return min( DirectStrike_upgrades( s_player, list, DIRECTSTRIKE_ROSTER_MAX ), (Int)DSHUD_UPGRADE_CELLS );
}

/// the open upgrades over the bar: each a card with its price, or the check once bought
static void drawUpgrades( void )
{
	s_upgradeCount = 0;
	if( !s_upgradesOpen )
		return;
	const UpgradeTemplate *list[ DIRECTSTRIKE_ROSTER_MAX ];
	s_upgradeCount = listUpgrades( list );
	const Int cash = localMoney();
	for( Int i = 0; i < s_upgradeCount; ++i )
	{
		const DirectStrikeHudBox c = DirectStrikeHud_upgradeCell( s_layout, s_upgradeCount, i );
		const UpgradeTemplate *u = list[ i ];
		s_upgradeIndex[ i ] = i;
		const Bool done = s_player->hasUpgradeComplete( u );
		const Int price = u->calcCostToBuild( s_player );
		drawCard( c, u->getButtonImage(), price, done || cash < price, done, FALSE, FALSE, FALSE );
		tip( c, TheGameText->fetch( u->getDisplayNameLabel() ) );
	}
}

/// the wall seconds before the seat may buy its next satellite scan, 0 when it may now
static Int revealWait( void )
{
	const UnsignedInt ready = TheDirectStrikeDirector->getRevealReady( s_team, s_seat ), now = TheGameLogic->getFrame();
	return ready > now ? (Int)( ( ready - now + LOGICFRAMES_PER_SECOND - 1 ) / LOGICFRAMES_PER_SECOND ) : 0;
}

static void gatherAbilities( void );

/// a key's count in its top right corner, gold
static void badge( const DirectStrikeHudBox &b, Int count )
{
	if( count <= 0 )
		return;
	UnicodeString text;
	text.format( u"%d", count );
	drawText( text, font( TYPE_ROW ), b.x + b.w - pxs( 4 ), b.y + pxs( 1 ), pxs( 14 ), TEXT_GOLD, 1 );
}

/** The bar's two button columns.  Left: the upgrades (how many are still to buy), the abilities (how many are
	* on), the next income level (its level), the satellite scan (armed for the next click on the world, its
	* seconds while it recharges).  Right: the menu, the chat, then whose waves go next (drawNextSeats). */
static void drawKeys( void )
{
	const DirectStrikeHudLayout &l = s_layout;
	const Int cash = localMoney();

	const UpgradeTemplate *list[ DIRECTSTRIKE_ROSTER_MAX ];
	const Int upgrades = listUpgrades( list );
	Int toBuy = 0;
	for( Int i = 0; i < upgrades; ++i )
		toBuy += s_player->hasUpgradeComplete( list[ i ] ) ? 0 : 1;
	key( l.tools[ 0 ], LANE_BAR_UPGRADES, s_upgradesOpen, upgrades == 0 );
	badge( l.tools[ 0 ], toBuy );
	tip( l.tools[ 0 ], label( "GUI:LaneUpgrades" ) );

	gatherAbilities();
	Int on = 0;
	for( Int r = 0; r < s_rowCount; ++r )
		on += TheDirectStrikeDirector->isAbilityOn( s_player->getPlayerIndex(), s_rows[ r ].thing, s_rows[ r ].ability.slot ) ? 1 : 0;
	key( l.tools[ 1 ], LANE_BAR_ABILITIES, s_abilitiesOpen, s_rowCount == 0 );
	badge( l.tools[ 1 ], on );
	tip( l.tools[ 1 ], label( "GUI:LaneAbilities" ) );

	const Int level = TheDirectStrikeDirector->getIncomeLevel( s_team, s_seat );
	const Bool maxed = level >= DIRECTSTRIKE_INCOME_TIERS;
	const Int incomePrice = maxed ? 0 : DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_INCOME, level + 1 );
	key( l.tools[ 2 ], LANE_BAR_INCOME, FALSE, maxed || cash < incomePrice );
	badge( l.tools[ 2 ], level );
	UnicodeString income;
	income.format( label( "GUI:LaneIncome" ).str(), level, (Int)DIRECTSTRIKE_INCOME_TIERS );
	if( !maxed )
	{
		income.concat( u"  " );
		income.concat( money( incomePrice ) );
	}
	tip( l.tools[ 2 ], income );

	const DirectStrikeHudBox &scan = l.tools[ 3 ];
	const Int wait = revealWait();
	key( scan, LANE_BAR_SCAN, s_revealArmed, wait > 0 || cash < DIRECTSTRIKE_REVEAL_PRICE );
	if( wait > 0 )
	{
		UnicodeString text;
		text.format( u"%d", wait );
		drawText( text, font( TYPE_BODY ), scan.x + scan.w / 2, scan.y, scan.h, WHITE, 0 );
	}
	UnicodeString name;
	name.format( label( "GUI:LaneReveal" ).str(), (Int)DIRECTSTRIKE_REVEAL_PRICE );
	tip( scan, name );

	key( l.side[ 0 ], LANE_BAR_MENU, FALSE );
	tip( l.side[ 0 ], label( "GUI:LaneMenu" ) );
	key( l.side[ 1 ], LANE_BAR_CHAT, FALSE );
	tip( l.side[ 1 ], label( "GUI:LaneDiplomacy" ) );
	drawNextSeats();
}

//-------------------------------------------------------------------------------------------------
/** The abilities panel: one row a roster unit's button the director presses, the unit's picture, the
	* button's and its switch.  A click on the row turns it; the order goes out as DIRECTSTRIKE_ORDER_ABILITY
	* and the switch shows what the logic holds, read here at the sync point. */
//-------------------------------------------------------------------------------------------------
static void gatherAbilities( void )
{
	s_rowCount = 0;
	Int wanted = 0;
	DirectStrikeRosterItem roster[ DIRECTSTRIKE_ROSTER_MAX ];
	const Int count = DirectStrike_roster( s_player, roster, DIRECTSTRIKE_ROSTER_MAX );
	for( Int i = 0; i < count; ++i )
	{
		DirectStrikeAbility list[ DIRECTSTRIKE_ABILITIES_MAX ];
		const Int listed = DirectStrike_abilitiesOf( roster[ i ].thing, list, DIRECTSTRIKE_ABILITIES_MAX );
		for( Int k = 0; k < listed; ++k, ++wanted )
		{
			if( s_rowCount >= DSHUD_ABILITY_ROWS )
				continue;
			s_rows[ s_rowCount ].thing = roster[ i ].thing;
			s_rows[ s_rowCount ].ability = list[ k ];
			++s_rowCount;
		}
	}
	// the panel grows to DSHUD_ABILITY_ROWS, all a 16:9 screen holds under the top chips; say so once if a roster outgrows it
	static AsciiString s_warned;
	if( wanted > s_rowCount && s_warned != s_player->getSide() )
	{
		s_warned = s_player->getSide();
		DEBUG_LOG(( "DSHUD: %s has %d ability rows, the panel shows %d\n", s_warned.str(), wanted, s_rowCount ));
	}
}

/** The AbilitiesPanel piece cut across in three, the vertical 3-slice README-v4 asks for past six rows:
	* 0 its head (the plate's top edge and the glass's first row), 1 one row from the glass's middle, 2
	* its foot (the last row and the bottom edge).  The glass's scanlines repeat every two pixels, so a
	* 48 pixel row laid end to end carries them on unbroken where a stretch would smear them.  Each is a
	* mapped image of its own on the piece's sheet, <Prefix>LaneAbilitiesPanel{Head,Row,Foot}, handed to
	* the image collection the first time a side asks.  NULL while the piece is missing. */
static const Image *panelSlice( Int part )
{
	const Piece piece = (Piece)( LANE_ABILITIES_PANEL_HEAD + part );
	// rows of the piece at 1080: an 8 pixel edge, six glass rows of 48, an 8 pixel edge
	static const Int FROM[ 3 ] = { 0, 104, 248 }, TO[ 3 ] = { 56, 152, 304 }, HEIGHT = 304;
	const Image *made = art( piece );
	if( made != NULL )
		return made;
	const Image *whole = art( LANE_ABILITIES_PANEL );
	if( whole == NULL || BitTest( whole->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
		return NULL;
	Image *slice = newInstance( Image );
	slice->setName( pieceName( piece ) );
	slice->setFilename( whole->getFilename() );
	slice->setTextureWidth( whole->getTextureSize()->x );
	slice->setTextureHeight( whole->getTextureSize()->y );
	slice->setStatus( whole->getStatus() );
	const Region2D *uv = whole->getUV();
	Region2D cut = *uv;
	cut.lo.y = uv->lo.y + ( uv->hi.y - uv->lo.y ) * FROM[ part ] / HEIGHT;
	cut.hi.y = uv->lo.y + ( uv->hi.y - uv->lo.y ) * TO[ part ] / HEIGHT;
	slice->setUV( &cut );
	ICoord2D size;
	size.x = whole->getImageWidth();
	size.y = whole->getImageHeight() * ( TO[ part ] - FROM[ part ] ) / HEIGHT;
	slice->setImageSize( &size );
	TheMappedImageCollection->addImage( slice );
	forgetPieces();		// the theme kept the name as missing
	return slice;
}

static void drawToggle( const DirectStrikeHudBox &b, Bool on )
{
	const Image *image = art( on ? LANE_TOGGLE_ON : LANE_TOGGLE_OFF );
	if( image != NULL )
	{
		drawImage( image, b );
		return;
	}
	TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, on ? KEY_FACE_LIT : WELL );
	TheDisplay->drawOpenRect( b.x, b.y, b.w, b.h, 1.0f, on ? UIStyle::ACTIVE : PLATE_EDGE );
	const Int knob = b.h - pxs( 6 );
	const Int kx = on ? b.x + b.w - pxs( 3 ) - knob : b.x + pxs( 3 );
	TheDisplay->drawFillRect( kx, b.y + pxs( 3 ), knob, knob, on ? WHITE : UIStyle::MUTED );
}

static void drawAbilities( void )
{
	if( !s_abilitiesOpen )
		return;
	gatherAbilities();
	const DirectStrikeHudLayout &l = s_layout;
	const Int rows = max( (Int)ABILITY_ART_ROWS, s_rowCount );
	const DirectStrikeHudBox panel = DirectStrikeHud_abilitiesPanel( l, rows );
	const Image *panelArt = art( LANE_ABILITIES_PANEL );
	const Image *head = panelSlice( 0 ), *middle = panelSlice( 1 ), *foot = panelSlice( 2 );
	if( panelArt != NULL && rows == ABILITY_ART_ROWS )
		drawImage( panelArt, panel );
	else if( head != NULL && middle != NULL && foot != NULL )
	{
		// more rows than the art's six: its head, one glass row repeated, its foot
		const Int end = l.abilityPad + l.abilityRowH;
		drawImage( head, DirectStrikeHud_box( panel.x, panel.y, panel.w, end ) );
		for( Int r = 1; r < rows - 1; ++r )
			drawImage( middle, DirectStrikeHud_box( panel.x, panel.y + l.abilityPad + r * l.abilityRowH, panel.w, l.abilityRowH ) );
		drawImage( foot, DirectStrikeHud_box( panel.x, panel.y + panel.h - end, panel.w, end ) );
	}
	else
	{
		plate( panel );
		TheDisplay->drawFillRect( panel.x + l.abilityPad, panel.y + l.abilityPad, panel.w - 2 * l.abilityPad, panel.h - 2 * l.abilityPad, WELL );
	}
	const Int playerIndex = s_player->getPlayerIndex();
	for( Int r = 0; r < s_rowCount; ++r )
	{
		const AbilityRow &row = s_rows[ r ];
		const DirectStrikeHudBox box = DirectStrikeHud_abilityRow( l, rows, r );
		const Bool on = TheDirectStrikeDirector->isAbilityOn( playerIndex, row.thing, row.ability.slot );
		if( inside( box, mousePos() ) )
			TheDisplay->drawFillRect( box.x, box.y, box.w, box.h, GameMakeColor( 255, 255, 255, 18 ) );
		const DirectStrikeHudBox cameo = DirectStrikeHud_at( box, l.abilityCameo ), icon = DirectStrikeHud_at( box, l.abilityIcon );
		if( row.thing->getButtonImage() != NULL )
			drawImage( row.thing->getButtonImage(), cameo );
		if( row.ability.button->getButtonImage() != NULL )
			drawImage( row.ability.button->getButtonImage(), icon, on ? 0xFFFFFFFF : DIM );
		drawToggle( DirectStrikeHud_at( box, l.abilityToggle ), on );
		tip( cameo, row.thing->getDisplayName() );
		tip( DirectStrikeHud_box( icon.x, box.y, box.x + box.w - icon.x, box.h ), TheGameText->fetch( row.ability.button->getTextLabel() ) );
	}
}

Bool DirectStrikeHud_abilitiesPanelIsOpen( void )
{
	return s_abilitiesOpen;
}

void DirectStrikeHud_abilitiesPanelSetOpen( Bool open )
{
	s_abilitiesOpen = open;
	if( open )
		s_upgradesOpen = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** The block the armed card or the picked up unit would take, for the ground wash under it
	* (W3DInGameUI::drawLanePlotGrids): its middle, half its side, and whether it may go there.  FALSE
	* while nothing is held over the plot.  Read in the terrain pass from what preDraw worked out. */
//-------------------------------------------------------------------------------------------------
Bool DirectStrikeHud_heldFootprint( Coord2D *centre, Real *half, Bool *legal )
{
	if( !s_showing || !s_target.on || !s_target.onPlot
			|| !blockPlace( s_target.grid, s_target.col, s_target.row, s_target.size, centre, half ) )
		return FALSE;
	*legal = s_target.legal;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// What rides the pointer: a dragged card, the target block over the world, and a plot unit carried
// over the bar with what selling it brings back
//-------------------------------------------------------------------------------------------------
static void drawHeld( void )
{
	const ICoord2D *mouse = mousePos();
	ICoord2D corner[ 4 ];
	if( s_target.on && s_target.onPlot && blockOnScreen( s_target.grid, s_target.col, s_target.row, s_target.size, corner ) )
		outline( corner, s_target.legal ? LEGAL : BLOCKED );

	if( s_dragging && s_armed != NULL )
	{
		// over the plot the card shrinks below and right of the pointer, so the ghost and its outline stay in sight
		const Bool overPlot = ( s_target.on && s_target.onPlot ) || s_garrisonIndex >= 0;
		const DirectStrikeHudBox c = overPlot
			? DirectStrikeHud_box( mouse->x + pxs( 20 ), mouse->y + pxs( 20 ), pxs( 60 ), pxs( 70 ) )
			: DirectStrikeHud_box( mouse->x + pxs( 24 ), mouse->y - pxs( 44 ), pxs( 115 ), pxs( 133 ) );
		drawCard( c, s_armed->getButtonImage(), overPlot ? -1 : s_armed->calcCostToBuild( s_player ), FALSE, FALSE, s_dragCard == HERO_CELL, FALSE,
			DirectStrikeDirector::isJet( s_armed ) );
	}

	// an infantry card over a plot unit that carries men: the unit green with room, red without
	const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
	if( s_garrisonIndex >= 0 && s_garrisonIndex < (Int)units.size() )
	{
		const DirectStrikeDirector::PlotUnit &u = units[ s_garrisonIndex ];
		if( blockOnScreen( u.grid, u.col, u.row, u.size, corner ) )
			outline( corner, s_garrisonRoom ? LEGAL : BLOCKED );
	}

	// a passenger carried off his unit: his picture at the pointer, and over the hand what he sells for
	if( s_passengerOf != INVALID_ID )
	{
		for( size_t i = 0; i < units.size(); ++i )
		{
			if( units[ i ].id != s_passengerOf || s_passenger < 0 || s_passenger >= (Int)units[ i ].passengers.size() )
				continue;
			const DirectStrikeDirector::PlotUnit::Passenger &p = units[ i ].passengers[ s_passenger ];
			const DirectStrikeHudBox c = DirectStrikeHud_box( mouse->x + pxs( 12 ), mouse->y - pxs( 30 ), pxs( 44 ), pxs( 36 ) );
			if( p.thing->getButtonImage() != NULL )
				drawImage( p.thing->getButtonImage(), c );
			if( inside( s_layout.barPlate, mouse ) )
			{
				const DirectStrikeHudBox &h = s_layout.barPlate;
				TheDisplay->drawOpenRect( h.x, h.y, h.w, h.h, 2.0f, PRICE );
				UnicodeString refund;
				refund.format( u"+%s", money( DirectStrike_refund( p.cost, units[ i ].sent ) + DirectStrike_refund( p.veterancyPaid, units[ i ].sent ) ).str() );
				drawText( refund, bigFont(), mouse->x + pxs( 60 ), mouse->y - pxs( 34 ), pxs( 30 ), PRICE );
			}
		}
		return;
	}

	if( s_moving == INVALID_ID || !inside( s_layout.barPlate, mouse ) )
		return;
	for( size_t i = 0; i < units.size(); ++i )
	{
		if( units[ i ].id != s_moving )
			continue;
		const Object *obj = TheGameLogic->findObjectByID( s_moving );
		const Bool hero = obj != NULL && DirectStrike_isHero( s_player, obj->getTemplate() );
		const DirectStrikeHudBox &h = s_layout.barPlate;
		TheDisplay->drawOpenRect( h.x, h.y, h.w, h.h, 2.0f, hero ? BLOCKED : PRICE );
		if( !hero )
		{
			// everything selling it pays back: the unit, its ranks, its upgrades and its passengers
			UnicodeString refund;
			refund.format( u"+%s", money( TheDirectStrikeDirector->getSellValue( (Int)i ) ).str() );
			drawText( refund, bigFont(), mouse->x + pxs( 18 ), mouse->y - pxs( 34 ), pxs( 30 ), PRICE );
		}
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** The row of chips over the plot unit the pointer rests on: for now the rank chip, the next rank's
	* chevrons and its price, a click buying it (DIRECTSTRIKE_ORDER_VETERANCY), the check at Heroic.  The
	* unit's own upgrades and its passengers join this row as the director gains them. */
//-------------------------------------------------------------------------------------------------
static Int clusterIndex( void )
{
	const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
	for( size_t i = 0; i < units.size(); ++i )
		if( units[ i ].id == s_clusterUnit )
			return (Int)i;
	return -1;
}

/// which unit the row stands over: the one under the pointer, or the last one while the pointer is in its row
static void refreshCluster( const ICoord2D *mouse )
{
	if( s_armed != NULL || s_moving != INVALID_ID )
	{
		s_clusterUnit = INVALID_ID;
		return;
	}
	if( s_clusterUnit != INVALID_ID && clusterIndex() >= 0 && inside( s_clusterBox, mouse ) )
		return;
	s_clusterUnit = INVALID_ID;
	Coord3D world;
	if( overHud( mouse ) || !TheTacticalView->screenToTerrain( mouse, &world ) )
		return;
	const Int index = plotUnitUnder( world );
	if( index >= 0 )
		s_clusterUnit = TheDirectStrikeDirector->getPlotUnits()[ index ].id;
}

/// the screen point over a plot unit's block: its middle across and its top edge
static Bool overUnit( const DirectStrikeDirector::PlotUnit &u, Int *cx, Int *top )
{
	ICoord2D corner[ 4 ];
	if( !blockOnScreen( u.grid, u.col, u.row, u.size, corner ) )
		return FALSE;
	*top = corner[ 0 ].y;
	*cx = 0;
	for( Int i = 0; i < 4; ++i )
	{
		*top = min( *top, (Int)corner[ i ].y );
		*cx += corner[ i ].x;
	}
	*cx /= 4;
	return TRUE;
}

/// a chip's face, as a card's: lit under the pointer when it can be pressed
static void chipFace( const DirectStrikeHudBox &b, Bool live )
{
	const Bool hot = live && inside( b, mousePos() );
	const Image *face = art( LANE_UNIT_CHIP );
	if( face != NULL )
	{
		drawImage( face, b );
		if( hot )
			TheDisplay->drawOpenRect( b.x, b.y, b.w, b.h, 1.0f, UIStyle::EDGE_LIT );
		return;
	}
	TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, CARD_FACE );
	TheDisplay->drawOpenRect( b.x, b.y, b.w, b.h, 1.0f, hot ? UIStyle::EDGE_LIT : PLATE_EDGE );
}

/// a chip's price band, or the check when there is nothing left to buy
static void chipPrice( const DirectStrikeHudBox &b, Int price, Bool can )
{
	const DirectStrikeHudBox band = DirectStrikeHud_box( b.x, b.y + b.h * 3 / 5, b.w, b.h * 2 / 5 );
	if( price <= 0 )
		doneMark( DirectStrikeHud_box( b.x + b.w / 2 - pxs( 8 ), band.y, pxs( 16 ), pxs( 16 ) ) );
	else
		drawText( UIStyle::grouped( price ), smallFont(), b.x + b.w / 2, band.y, band.h, can ? PRICE : UIStyle::MUTED, 0 );
}

/// rank chevrons, `count` of them stacked in the chip's top
static void chevrons( const DirectStrikeHudBox &b, Int count, Color color )
{
	const DirectStrikeHudBox glyph = DirectStrikeHud_box( b.x + b.w / 4, b.y + pxs( 3 ), b.w / 2, b.h / 2 );
	for( Int k = 0; k < count; ++k )
	{
		const Real y = 0.15f + 0.25f * k;
		line( 0.1f, y, 0.5f, y + 0.25f, glyph, color );
		line( 0.5f, y + 0.25f, 0.9f, y, glyph, color );
	}
}

/** The row over the plot unit the pointer rests on, calm and wordless: its rank chip (the next rank's
	* chevrons and price, the check at Heroic), a chip for each upgrade on its own command set (price,
	* the check once owned, greyed where another one rules it out), then a chip a passenger (his picture
	* and his next rank's price) and an empty outline for each place still free. */
static void drawCluster( void )
{
	s_clusterBox = s_clusterRow = DirectStrikeHud_box( 0, 0, 0, 0 );
	s_chipCount = 0;
	const Int index = s_clusterUnit != INVALID_ID ? clusterIndex() : -1;
	if( index < 0 )
		return;
	const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ index ];
	Int cx, top;
	if( !overUnit( u, &cx, &top ) )
		return;

	// what the row holds
	DirectStrikeDirector::UnitUpgrade upgrades[ 6 ];
	const Int upgradeCount = TheDirectStrikeDirector->getUnitUpgrades( index, upgrades, 6 );
	Int used = 0, most = 0;
	TheDirectStrikeDirector->getPassengerRoom( index, &used, &most );
	const ThingTemplate *preFilledTmpl = NULL;
	const Int preFilled = most == 0 ? TheDirectStrikeDirector->getPreFilledCount( index, &preFilledTmpl ) : 0;
	const Int passengers = (Int)u.passengers.size();
	const Int room = max( 0, min( most - used, (Int)CLUSTER_CHIPS - 1 - upgradeCount - passengers ) );
	s_chips[ s_chipCount++ ].kind = CHIP_RANK;
	for( Int k = 0; k < upgradeCount; ++k, ++s_chipCount )
	{
		s_chips[ s_chipCount ].kind = CHIP_UPGRADE;
		s_chips[ s_chipCount ].value = k;
	}
	for( Int p = 0; p < passengers && s_chipCount < CLUSTER_CHIPS; ++p, ++s_chipCount )
	{
		s_chips[ s_chipCount ].kind = CHIP_PASSENGER;
		s_chips[ s_chipCount ].value = p;
	}
	for( Int r = 0; r < room; ++r, ++s_chipCount )
		s_chips[ s_chipCount ].kind = CHIP_ROOM;
	if( preFilled > 0 && s_chipCount < CLUSTER_CHIPS )
	{
		s_chips[ s_chipCount ].kind = CHIP_PREFILLED;
		s_chips[ s_chipCount ].value = preFilled;
		++s_chipCount;
	}

	// a chip holds a four-figure price in the readable face, which does not shrink with the screen
	const Int size = max( pxs( 44 ), smallFont()->height * 5 / 2 ), gap = pxs( 4 );
	const Int rowW = s_chipCount * size + ( s_chipCount - 1 ) * gap;
	s_clusterRow = DirectStrikeHud_box( cx - rowW / 2, top - pxs( 8 ) - size, rowW, size );
	s_clusterBox = DirectStrikeHud_box( s_clusterRow.x - pxs( 6 ), s_clusterRow.y - pxs( 6 ), s_clusterRow.w + pxs( 12 ), top - s_clusterRow.y + pxs( 10 ) );

	const Int cash = localMoney();
	for( Int c = 0; c < s_chipCount; ++c )
	{
		Chip &chip = s_chips[ c ];
		chip.box = DirectStrikeHud_box( s_clusterRow.x + c * ( size + gap ), s_clusterRow.y, size, size );
		const DirectStrikeHudBox &b = chip.box;
		const DirectStrikeHudBox picture = DirectStrikeHud_box( b.x + pxs( 3 ), b.y + pxs( 3 ), b.w - pxs( 6 ), b.h * 3 / 5 - pxs( 3 ) );
		if( chip.kind == CHIP_RANK )
		{
			const Int price = TheDirectStrikeDirector->getNextVeterancyPrice( index );
			const Bool can = price > 0 && cash >= price;
			chipFace( b, can );
			chevrons( b, min( 3, u.veterancy + ( price > 0 ? 1 : 0 ) ), can ? PRICE : UIStyle::MUTED );
			chipPrice( b, price, can );
		}
		else if( chip.kind == CHIP_UPGRADE )
		{
			const DirectStrikeDirector::UnitUpgrade &up = upgrades[ chip.value ];
			const Bool can = up.available && !up.owned && cash >= up.price;
			chipFace( b, can );
			if( up.upgrade->getButtonImage() != NULL )
				drawImage( up.upgrade->getButtonImage(), picture, up.owned || can ? 0xFFFFFFFF : DIM );
			chipPrice( b, up.owned ? 0 : up.price, can );
			if( !up.owned && !up.available )
				TheDisplay->drawFillRect( b.x, b.y, b.w, b.h, GREYED );
			tip( b, TheGameText->fetch( up.upgrade->getDisplayNameLabel() ) );
		}
		else if( chip.kind == CHIP_PASSENGER )
		{
			const DirectStrikeDirector::PlotUnit::Passenger &p = u.passengers[ chip.value ];
			const Int price = TheDirectStrikeDirector->getNextPassengerVeterancyPrice( index, chip.value );
			const Bool can = price > 0 && cash >= price;
			chipFace( b, TRUE );
			if( !( s_passengerOf == u.id && s_passenger == chip.value ) && p.thing->getButtonImage() != NULL )
				drawImage( p.thing->getButtonImage(), picture );
			if( p.veterancy > 0 )
				chevrons( DirectStrikeHud_box( b.x + b.w * 3 / 5, b.y, b.w * 2 / 5, b.h / 2 ), p.veterancy, PRICE );
			chipPrice( b, price, can );
			tip( b, p.thing->getDisplayName() );
		}
		else if( chip.kind == CHIP_PREFILLED )
		{
			chipFace( b, FALSE );
			if( preFilledTmpl != NULL && preFilledTmpl->getButtonImage() != NULL )
				drawImage( preFilledTmpl->getButtonImage(), picture, DIM );
			const DirectStrikeHudBox band = DirectStrikeHud_box( b.x, b.y + b.h * 3 / 5, b.w, b.h * 2 / 5 );
			UnicodeString countText;
			countText.format( u"x%d", chip.value );
			drawText( countText, smallFont(), b.x + b.w / 2, band.y, band.h, TEXT_GREY, 0 );
			UnicodeString info;
			info.format( label( "GUI:LanePreFilledTip" ).str(), chip.value );
			tip( b, info );
		}
		else
			TheDisplay->drawOpenRect( b.x + pxs( 4 ), b.y + pxs( 4 ), b.w - pxs( 8 ), b.h - pxs( 8 ), 1.0f, PLATE_EDGE );
	}
}

/** A press in the row: the rank chip buys the next rank, an upgrade chip its upgrade, a passenger
	* chip his next rank by its price band and otherwise picks him up to be dragged onto the hand. */
static Bool pressCluster( const ICoord2D *mouse )
{
	const Int index = s_clusterUnit != INVALID_ID ? clusterIndex() : -1;
	if( index < 0 || s_chipCount == 0 || !inside( s_clusterRow, mouse ) )
		return FALSE;
	const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ index ];
	for( Int c = 0; c < s_chipCount; ++c )
	{
		const Chip &chip = s_chips[ c ];
		if( !inside( chip.box, mouse ) )
			continue;
		if( chip.kind == CHIP_RANK && TheDirectStrikeDirector->getNextVeterancyPrice( index ) > 0 )
			sendOrder( DIRECTSTRIKE_ORDER_VETERANCY, u.grid, u.col, u.row );
		else if( chip.kind == CHIP_UPGRADE )
		{
			DirectStrikeDirector::UnitUpgrade upgrades[ 6 ];
			const Int count = TheDirectStrikeDirector->getUnitUpgrades( index, upgrades, 6 );
			if( chip.value < count && upgrades[ chip.value ].available && !upgrades[ chip.value ].owned )
				sendOrder( DIRECTSTRIKE_ORDER_UNIT_UPGRADE, u.grid, u.col, u.row, upgrades[ chip.value ].slot );
		}
		else if( chip.kind == CHIP_PASSENGER )
		{
			const Bool onPrice = mouse->y >= chip.box.y + chip.box.h * 3 / 5;
			if( onPrice && TheDirectStrikeDirector->getNextPassengerVeterancyPrice( index, chip.value ) > 0 )
				sendOrder( DIRECTSTRIKE_ORDER_VETERANCY, u.grid, u.col, u.row, chip.value );
			else if( !onPrice )
			{
				s_passengerOf = u.id;
				s_passenger = chip.value;
			}
		}
		return TRUE;
	}
	return TRUE;
}

static void drawTip( void )
{
	if( s_tip.isEmpty() || s_dragging || s_moving != INVALID_ID || s_passengerOf != INVALID_ID )
		return;
	GameFont *font = bodyFont();
	DisplayString *s = pooled( s_tip, font );
	if( s == NULL )
		return;
	Int w = 0, h = 0;
	s->getSize( &w, &h );
	const ICoord2D *mouse = mousePos();
	const Int pad = pxs( 5 );
	Int x = mouse->x + pxs( 14 ), y = mouse->y - h - 2 * pad - pxs( 6 );
	x = min( x, (Int)TheDisplay->getWidth() - w - 2 * pad - 1 );
	y = max( y, 0 );
	TheDisplay->drawFillRect( x, y, w + 2 * pad, h + 2 * pad, GameMakeColor( 10, 12, 16, 235 ) );
	TheDisplay->drawOpenRect( x, y, w + 2 * pad, h + 2 * pad, 1.0f, PLATE_EDGE );
	s->draw( x + pad, y + pad, WHITE, UIStyle::SHADOW );
}

//-------------------------------------------------------------------------------------------------
Bool DirectStrikeHud_isShowing( void )
{
	return s_showing;
}

//-------------------------------------------------------------------------------------------------
/** The target under the pointer and the ghost riding it: the armed unit, or the plot unit picked up,
	* on the block of slots the pointer centres, red where whyNotPlace says no. */
//-------------------------------------------------------------------------------------------------
static void lookAtPlot( void );
static void fitPlotToTouch( void );

static void destroyGhost( void )
{
	Drawable *ghost = s_ghost != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID( s_ghost ) : NULL;
	if( ghost != NULL )
		TheGameClient->destroyDrawable( ghost );
	s_ghost = INVALID_DRAWABLE_ID;
	s_ghostOf = NULL;
}

//-------------------------------------------------------------------------------------------------
/** The owner's rule of 2026-11-22: every income level a player has bought stands as an oil derrick in
	* one evenly spaced row just behind his plot's back edge, for everyone, watchers and replays
	* included.  Only a picture: a drawable of the retail TechOilDerrick with no Object, so it pays
	* nothing, cannot be selected, shot or captured, blocks nobody and is in no CRC.  It is not saved
	* (DRAWABLE_STATUS_NO_SAVE); the income level is director state every client agrees on and a save
	* carries, so the row is put back from it every frame.  The generator keeps props off that strip
	* (RMG_LANE_DERRICK_CLEAR). */
//-------------------------------------------------------------------------------------------------
namespace
{
	DrawableID s_derrick[ DIRECTSTRIKE_TEAMS ][ DIRECTSTRIKE_SEATS ][ DIRECTSTRIKE_INCOME_TIERS ];
	Bool s_derricksOut = FALSE;
	const Real DERRICK_GAP = 10.0f;					///< world units between the plot's back edge and a derrick's footprint
	const Real DERRICK_HALF_DEPTH = 23.0f;	///< half of TechOilDerrick's 46 by 42 footprint, along the lane
}

/// the derrick an id names, or NULL when the id is stale: a load or a new match wiped the client's drawables
static Drawable *derrickAt( DrawableID id, const ThingTemplate *thing )
{
	Drawable *draw = id != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID( id ) : NULL;
	return draw != NULL && draw->getObject() == NULL && draw->getTemplate() == thing ? draw : NULL;
}

/// every derrick away, and every id forgotten
static void destroyDerricks( void )
{
	if( !s_derricksOut )
		return;
	const ThingTemplate *thing = TheThingFactory->findTemplate( "TechOilDerrick", FALSE );
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
			for( Int n = 0; n < DIRECTSTRIKE_INCOME_TIERS; ++n )
			{
				Drawable *draw = derrickAt( s_derrick[ t ][ s ][ n ], thing );
				if( draw != NULL )
					TheGameClient->destroyDrawable( draw );
				s_derrick[ t ][ s ][ n ] = INVALID_DRAWABLE_ID;
			}
	s_derricksOut = FALSE;
}

/** Each seat's derricks to its income level: n from 0 at the player's left as he faces the lane, the
	* slotPlace convention, across the plot's width in quarters.  Every stale id goes in a first pass,
	* before anything is made, so an id a wipe left behind can never name a derrick made this frame. */
static void syncDerricks( void )
{
	const ThingTemplate *thing = TheThingFactory->findTemplate( "TechOilDerrick", FALSE );
	if( thing == NULL )
		return;
	s_derricksOut = TRUE;
	Int level[ DIRECTSTRIKE_TEAMS ][ DIRECTSTRIKE_SEATS ];
	Coord2D lo[ DIRECTSTRIKE_TEAMS ][ DIRECTSTRIKE_SEATS ] = {}, hi[ DIRECTSTRIKE_TEAMS ][ DIRECTSTRIKE_SEATS ] = {};
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			level[ t ][ s ] = TheDirectStrikeDirector->getSeatPlayer( t, s ) >= 0 && TheDirectStrikeDirector->getPlotBounds( t, s, &lo[ t ][ s ], &hi[ t ][ s ] )
				? TheDirectStrikeDirector->getIncomeLevel( t, s ) : 0;
			for( Int n = 0; n < DIRECTSTRIKE_INCOME_TIERS; ++n )
			{
				DrawableID &id = s_derrick[ t ][ s ][ n ];
				Drawable *draw = derrickAt( id, thing );
				if( draw != NULL && n >= level[ t ][ s ] )
				{
					TheGameClient->destroyDrawable( draw );
					draw = NULL;
				}
				if( draw == NULL )
					id = INVALID_DRAWABLE_ID;
			}
		}

	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
	{
		const Real front = TheDirectStrikeDirector->towardEnemy( t );
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
			for( Int n = 0; n < level[ t ][ s ] && n < DIRECTSTRIKE_INCOME_TIERS; ++n )
			{
				DrawableID &id = s_derrick[ t ][ s ][ n ];
				if( id != INVALID_DRAWABLE_ID )
					continue;
				Drawable *draw = TheThingFactory->newDrawable( thing, DRAWABLE_STATUS_NO_SAVE );
				if( draw == NULL )
					continue;
				Player *owner = ThePlayerList->getNthPlayer( TheDirectStrikeDirector->getSeatPlayer( t, s ) );
				if( owner != NULL )
					draw->setIndicatorColor( owner->getPlayerColor() );
				// the template's SELECTABLE gives its model the pick ray's selectable type; taken off, a click
				// on the derrick goes through to what stands behind it, as on open ground
				draw->setSelectable( FALSE );
				const Real back = front > 0.0f ? lo[ t ][ s ].x : hi[ t ][ s ].x;
				const Real left = front > 0.0f ? hi[ t ][ s ].y : lo[ t ][ s ].y;
				Coord3D at;
				at.x = back - front * ( DERRICK_GAP + DERRICK_HALF_DEPTH );
				at.y = left - front * ( (Real)n + 0.5f ) * ( hi[ t ][ s ].y - lo[ t ][ s ].y ) / (Real)DIRECTSTRIKE_INCOME_TIERS;
				at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
				draw->setPosition( &at );
				draw->setOrientation( front > 0.0f ? 0.0f : PI );
				id = draw->getID();
			}
	}
}

void DirectStrikeHud_preDraw( void )
{
	if( TheDirectStrikeDirector != NULL && TheDirectStrikeDirector->isActive() && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
		syncDerricks();
	else
		destroyDerricks();

	s_target.on = FALSE;
	s_garrisonIndex = -1;
	if( !refreshShowing() )
	{
		dropHeld();
		s_abilitiesOpen = s_upgradesOpen = s_scoreboard = FALSE;
		s_clusterUnit = INVALID_ID;
		s_page = 0;
		s_homed = FALSE;
		destroyGhost();
		return;
	}
	hidePlotUnitIcons();
	if( !s_seated )
	{
		destroyGhost();
		return;
	}
	keepClassicBarDown();
	if( !s_homed )
	{
		// the match opens on the player's plot, turned as Home turns it
		s_homed = TRUE;
		lookAtPlot();
	}
	if( s_touchFit > 0 && --s_touchFit == 0 )
		fitPlotToTouch();
	fillGrid();

	// a picked up unit that has gone, an armed unit the player can no longer pay for or a hero now bought
	const Object *moving = s_moving != INVALID_ID ? TheGameLogic->findObjectByID( s_moving ) : NULL;
	if( s_moving != INVALID_ID && moving == NULL )
		s_moving = INVALID_ID;
	if( s_armed != NULL && ( localMoney() < s_armed->calcCostToBuild( s_player )
			|| ( DirectStrike_isHero( s_player, s_armed ) && TheDirectStrikeDirector->isHeroBought( s_team, s_seat ) ) ) )
	{
		s_armed = NULL;
		s_dragging = FALSE;
		s_dragCard = NO_CARD;
	}

	const ICoord2D *mouse = mousePos();
	refreshCluster( mouse );
	Coord3D world;
	const ThingTemplate *thing = s_armed != NULL ? s_armed : moving != NULL ? moving->getTemplate() : NULL;
	if( thing != NULL && !overHud( mouse ) && TheTacticalView->screenToTerrain( mouse, &world ) )
	{
		Target &t = s_target;
		t.thing = thing;
		t.grid = DIRECTSTRIKE_GRID_GROUND;
		t.size = DirectStrikeDirector::sizeFor( thing );
		if( slotUnder( world, t.grid, t.size, &t.col, &t.row, &t.onPlot ) )
		{
			t.on = TRUE;
			t.legal = TheDirectStrikeDirector->whyNotPlace( s_player, thing, t.col, t.row, moving ? moving->getID() : INVALID_ID ) == NULL;
			t.at = t.onPlot ? TheDirectStrikeDirector->slotCentre( s_team, s_seat, t.grid, t.col, t.row, t.size ) : world;
		}
	}

	// an infantry card over one of the player's units that carries men goes in it, not onto a slot
	s_garrisonIndex = -1;
	if( s_armed != NULL && s_armed->isKindOf( KINDOF_INFANTRY ) && !overHud( mouse ) && TheTacticalView->screenToTerrain( mouse, &world ) )
	{
		const Int index = plotUnitUnder( world );
		Int used = 0, most = 0;
		if( index >= 0 )
			TheDirectStrikeDirector->getPassengerRoom( index, &used, &most );
		if( most > 0 )
		{
			s_garrisonIndex = index;
			s_garrisonRoom = used < most && localMoney() >= s_armed->calcCostToBuild( s_player );
			s_target.on = FALSE;
		}
	}

	if( !s_target.on )
	{
		destroyGhost();
		return;
	}

	Drawable *ghost = s_ghost != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID( s_ghost ) : NULL;
	if( ghost == NULL || s_ghostOf != s_target.thing )
	{
		destroyGhost();
		ghost = TheThingFactory->newDrawable( s_target.thing, DRAWABLE_STATUS_NO_STATE_PARTICLES );
		if( ghost == NULL )
			return;
		ghost->setIndicatorColor( s_player->getPlayerColor() );
		ghost->setDrawableOpacity( TheGlobalData->m_buildPlacementOpacity );
		ghost->setShadowsEnabled( FALSE );
		s_ghost = ghost->getID();
		s_ghostOf = s_target.thing;
	}
	ghost->setPosition( &s_target.at );
	ghost->setOrientation( TheDirectStrikeDirector->towardEnemy( s_team ) > 0.0f ? 0.0f : PI );
	static const RGBColor illegal = { 1.0f, 0.0f, 0.0f };
	ghost->colorTint( s_target.legal ? NULL : &illegal );
}

//-------------------------------------------------------------------------------------------------
void DirectStrikeHud_draw( void )
{
	begin( hudSide(), s_layout.scale );
	s_tip.clear();
	// under touch the touch HUD carries the mode: its fans buy, its crosshair places, its chip reads the clock
	if( !s_showing || TouchControls_enabled() )
		return;
	if( s_seated )
	{
		drawBarPainting();
		drawRadar();
		drawMoneyTab();
		drawTabs();
		drawTug();
		for( Int c = 0; c < DSHUD_GRID_CELLS; ++c )
			drawCell( c );
		drawKeys();
		drawUpgrades();
		drawAbilities();
	}
	else
		drawTop();
	if( s_scoreboard )
		drawScoreboard();
	else
		drawStripHover();
	if( s_seated )
	{
		drawCluster();
		drawHeld();
	}
	drawTip();
}

//-------------------------------------------------------------------------------------------------
// Presses
//-------------------------------------------------------------------------------------------------

/** The owner's rule of 2026-11-21 for both teams: the camera looks at the lane from the side, never from
	* behind the units, so the lane runs across the screen with the player's own end on the left and the
	* enemy on the right, as the strip map draws it.  The view's angle 0 looks along +y with +x to the
	* right (a world heading h is angle h - 90 degrees, W3DView's rotateCameraTowardPosition), so the team
	* whose enemy lies towards -x is turned half round.  Pitch and zoom stay as they are. */
void DirectStrikeHud_turnToLane( Int team )
{
	TheTacticalView->setAngle( TheDirectStrikeDirector->towardEnemy( team ) > 0.0f ? 0.0f : PI );
}

static void turnToLane( void )
{
	DirectStrikeHud_turnToLane( s_team );
}

/// the camera to the middle of the player's own plot, turned to the lane
static void lookAtPlot( void )
{
	Coord2D lo, hi;
	if( !TheDirectStrikeDirector->getPlotBounds( s_team, s_seat, &lo, &hi ) )
		return;
	Coord3D at;
	at.x = 0.5f * ( lo.x + hi.x );
	at.y = 0.5f * ( lo.y + hi.y );
	at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
	turnToLane();
	TheTacticalView->lookAt( &at );
	// the touch keys stand over the screen's right part: once the camera has drawn there, slide the plot clear of them
	s_touchPlotAt = at;
	s_touchFit = TouchControls_enabled() ? 2 : 0;
	s_touchZoomed = FALSE;
}

/** On a touch screen the arc's keys cover the right of the screen and the camera stick its bottom left, and the
	* plot centred on the screen ran under the arc's inner keys (the owner, 2026-12-05).  The plot's corners as the
	* camera now draws them are centred in the columns between the two, by sliding the camera sideways only. */
static void fitPlotToTouch( void )
{
	Int left = 0, right = 0;
	Coord2D lo, hi;
	if( !TouchControls_openColumns( &left, &right ) || !TheDirectStrikeDirector->getPlotBounds( s_team, s_seat, &lo, &hi ) )
		return;
	Int least = 0x7fffffff, most = -0x7fffffff;
	for( Int corner = 0; corner < 4; ++corner )
	{
		Coord3D world;
		world.x = corner & 1 ? hi.x : lo.x;
		world.y = corner & 2 ? hi.y : lo.y;
		world.z = TheTerrainLogic->getGroundHeight( world.x, world.y );
		ICoord2D screen;
		if( TheTacticalView->worldToScreenTriReturn( &world, &screen ) == View::WTS_INVALID )
			return;
		least = min( least, (Int)screen.x );
		most = max( most, (Int)screen.x );
	}
	/* A plot wider than the columns (a 16:9 phone, a 4:3 tablet: the plot ran from under the stick to under the
		 arc) has the camera pulled back first, never more than twice as far, and is slid on the next draws */
	const Int wide = most - least, open = right - left - 2 * ( right - left ) / 40;
	if( !s_touchZoomed && wide > open && open > 0 )
	{
		s_touchZoomed = TRUE;
		// the height is what the view settles its zoom on every draw; the zoom is set too so the next draw has it
		const Real farther = min( 2.0f, (Real)wide / (Real)open );
		TheTacticalView->setHeightAboveGround( TheTacticalView->getHeightAboveGround() * farther );
		TheTacticalView->setZoom( TheTacticalView->getZoom() * farther );
		TheTacticalView->lookAt( &s_touchPlotAt );
		s_touchFit = 2;
		return;
	}
	const Int shift = ( left + right ) / 2 - ( least + most ) / 2;
	if( shift == 0 )
		return;
	// the ground point that stands `shift` pixels left of the middle is the camera's new target
	ICoord2D middle, moved;
	middle.x = TheTacticalView->getWidth() / 2;
	middle.y = moved.y = TheTacticalView->getHeight() / 2;
	moved.x = middle.x - shift;
	Coord3D was, now;
	TheTacticalView->screenToWorldAtZ( &middle, &was, s_touchPlotAt.z );
	TheTacticalView->screenToWorldAtZ( &moved, &now, s_touchPlotAt.z );
	Coord3D at = s_touchPlotAt;
	at.x += now.x - was.x;
	at.y += now.y - was.y;
	TheTacticalView->lookAt( &at );
}

/// a card or the hero pressed: armed and riding the pointer until the button comes up; pressed again, put back
static void pickCard( const ThingTemplate *thing, Int slot, const DirectStrikeHudBox &box )
{
	s_moving = INVALID_ID;
	if( s_armed == thing )
	{
		dropHeld();
		return;
	}
	s_armed = thing;
	s_dragging = TRUE;
	s_dragCard = slot;
	s_pressBox = box;
}

/// a press on the bar or the panels over it; TRUE when it was on one of them
static Bool pressRow( const ICoord2D *mouse )
{
	const DirectStrikeHudLayout &l = s_layout;
	if( s_upgradesOpen )
		for( Int c = 0; c < s_upgradeCount; ++c )
		{
			if( !inside( DirectStrikeHud_upgradeCell( l, s_upgradeCount, c ), mouse ) )
				continue;
			sendOrder( DIRECTSTRIKE_ORDER_UPGRADE, s_upgradeIndex[ c ] );
			return TRUE;
		}
	if( s_abilitiesOpen && inside( abilitiesPanel(), mouse ) )
	{
		const Int rows = max( (Int)ABILITY_ART_ROWS, s_rowCount );
		for( Int r = 0; r < s_rowCount; ++r )
			if( inside( DirectStrikeHud_abilityRow( l, rows, r ), mouse ) )
			{
				const AbilityRow &row = s_rows[ r ];
				const Bool on = TheDirectStrikeDirector->isAbilityOn( s_player->getPlayerIndex(), row.thing, row.ability.slot );
				sendOrder( DIRECTSTRIKE_ORDER_ABILITY, row.thing->getTemplateID(), row.ability.slot, on ? 0 : 1 );
			}
		return TRUE;
	}

	// the build grid: a unit or the hero picked up, a locked tier bought, the page turned
	for( Int c = 0; c < DSHUD_GRID_CELLS; ++c )
	{
		if( !inside( l.cells[ c ], mouse ) )
			continue;
		const GridCell &cell = s_cells[ c ];
		if( cell.kind == CELL_PAGE )
			s_page = ( s_page + 1 ) % max( 1, s_pages );
		else if( cell.kind == CELL_LOCK && techWait() == 0 && localMoney() >= DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_TECH, cell.tier ) )
			sendOrder( DIRECTSTRIKE_ORDER_TIER, DIRECTSTRIKE_TRACK_TECH, cell.tier );
		else if( cell.kind == CELL_HERO && !TheDirectStrikeDirector->isHeroBought( s_team, s_seat ) )
			pickCard( cell.thing, c, l.cells[ c ] );
		else if( cell.kind == CELL_UNIT )
			pickCard( cell.thing, c, l.cells[ c ] );
		return TRUE;
	}

	const DirectStrikeHudBox clock = DirectStrikeHud_box( l.tabs[ 1 ].x, l.tabs[ 1 ].y, l.tabs[ 2 ].x + l.tabs[ 2 ].w - l.tabs[ 1 ].x, l.tabs[ 1 ].h );
	if( inside( clock, mouse ) )
	{
		sendOrder( DIRECTSTRIKE_ORDER_READY );
		return TRUE;
	}
	if( inside( l.tools[ 0 ], mouse ) )
	{
		s_upgradesOpen = !s_upgradesOpen;
		s_abilitiesOpen = FALSE;
		return TRUE;
	}
	if( inside( l.tools[ 1 ], mouse ) )
	{
		DirectStrikeHud_abilitiesPanelSetOpen( !s_abilitiesOpen );
		return TRUE;
	}
	if( inside( l.tools[ 2 ], mouse ) )
	{
		const Int level = TheDirectStrikeDirector->getIncomeLevel( s_team, s_seat );
		if( level < DIRECTSTRIKE_INCOME_TIERS && localMoney() >= DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_INCOME, level + 1 ) )
			sendOrder( DIRECTSTRIKE_ORDER_TIER, DIRECTSTRIKE_TRACK_INCOME, level + 1 );
		return TRUE;
	}
	if( inside( l.tools[ 3 ], mouse ) )
	{
		// armed for the next click on the world; pressed again, or not ready, or too dear, nothing held
		const Bool arm = !s_revealArmed && revealWait() == 0 && localMoney() >= DIRECTSTRIKE_REVEAL_PRICE;
		dropHeld();
		s_upgradesOpen = s_abilitiesOpen = FALSE;
		s_revealArmed = arm;
		return TRUE;
	}
	if( inside( l.side[ 0 ], mouse ) )
	{
		TheMessageStream->appendMessage( GameMessage::MSG_META_OPTIONS );
		return TRUE;
	}
	if( inside( l.side[ 1 ], mouse ) )
	{
		TheMessageStream->appendMessage( GameMessage::MSG_META_DIPLOMACY );
		return TRUE;
	}
	return FALSE;
}

static Bool pressWorld( const ICoord2D *mouse );
static void releaseAt( const ICoord2D *mouse );

Bool DirectStrikeHud_press( const ICoord2D *mouse, Bool right )
{
	// under touch a finger on the map is never the plot's (the owner, 2026-12-05): the crosshair places
	if( !s_showing || TouchControls_enabled() )
		return FALSE;
	const DirectStrikeHudLayout &l = s_layout;

	if( right )
	{
		// a right press takes back whatever is held or open, and is the HUD's over any of its boxes
		const Bool held = s_armed != NULL || s_moving != INVALID_ID || s_upgradesOpen || s_abilitiesOpen || s_revealArmed;
		dropHeld();
		s_upgradesOpen = s_abilitiesOpen = FALSE;
		return held || overHud( mouse );
	}

	if( !s_seated )
	{
		if( inside( l.menu, mouse ) )
			TheMessageStream->appendMessage( GameMessage::MSG_META_OPTIONS );
		else if( inside( l.diplomacy, mouse ) )
			TheMessageStream->appendMessage( GameMessage::MSG_META_DIPLOMACY );
		StripFrame f;
		if( inside( l.lane, mouse ) && stripFrame( &f ) )
		{
			const Coord3D at = fromStrip( f, mouse );
			turnToLane();
			TheTacticalView->lookAt( &at );
		}
		return overHud( mouse );
	}

	// a press on the radar's map: the camera there
	StripFrame radar;
	if( radarFrame( &radar ) && inside( radar.box, mouse ) )
	{
		const Coord3D at = fromStrip( radar, mouse );
		turnToLane();
		TheTacticalView->lookAt( &at );
		return TRUE;
	}

	// a unit carried by clicks put down on the bar: sold
	if( s_moving != INVALID_ID && inside( l.barPlate, mouse ) )
	{
		DirectStrikeHud_release( mouse );
		return TRUE;
	}
	if( pressCluster( mouse ) || pressRow( mouse ) || overHud( mouse ) )
		return TRUE;
	return pressWorld( mouse );
}

/// a press on the world: the armed card bought, the scan aimed, a carried unit put down, or a plot unit picked up
static Bool pressWorld( const ICoord2D *mouse )
{
	Coord3D world;
	if( !TheTacticalView->screenToTerrain( mouse, &world ) )
		return s_armed != NULL || s_moving != INVALID_ID || s_revealArmed;

	if( s_revealArmed )
	{
		sendOrder( DIRECTSTRIKE_ORDER_REVEAL, REAL_TO_INT( world.x ), REAL_TO_INT( world.y ) );
		s_revealArmed = FALSE;
		return TRUE;
	}

	if( s_armed != NULL && s_garrisonIndex >= 0 )
	{
		// an armed infantry card clicked onto a unit that carries men: one more man in it
		const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ s_garrisonIndex ];
		if( s_garrisonRoom )
			sendOrder( DIRECTSTRIKE_ORDER_GARRISON, u.grid, u.col, u.row, s_armed->getTemplateID() );
		return TRUE;
	}
	if( s_armed != NULL )
	{
		Int col, row;
		Bool onGrid;
		if( slotUnder( world, DIRECTSTRIKE_GRID_GROUND, DirectStrikeDirector::sizeFor( s_armed ), &col, &row, &onGrid ) && onGrid )
		{
			sendOrder( DIRECTSTRIKE_ORDER_PLACE, s_armed->getTemplateID(), col, row );
			// the hero goes once; anything else stays armed while the money lasts (preDraw drops it)
			if( DirectStrike_isHero( s_player, s_armed ) )
				dropHeld();
		}
		return TRUE;
	}

	if( s_moving != INVALID_ID )
	{
		releaseAt( mouse );
		return TRUE;
	}

	// a press on one of the player's own plot units picks it up: let go on a free slot it moves there,
	// on the bar it is sold, where it was it rides the pointer until the next click
	const Int index = plotUnitUnder( world );
	if( index >= 0 )
	{
		const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ index ];
		s_moving = u.id;
		s_moveGrid = u.grid;
		s_moveCol = u.col;
		s_moveRow = u.row;
		s_upgradesOpen = s_abilitiesOpen = FALSE;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void DirectStrikeHud_release( const ICoord2D *mouse )
{
	if( !s_showing || !s_seated || TouchControls_enabled() )
		return;
	releaseAt( mouse );
}

static void releaseAt( const ICoord2D *mouse )
{

	// a card let go: back where it was pressed is a click and it stays armed; on the plot it is bought there
	if( s_dragging )
	{
		s_dragging = FALSE;
		const ThingTemplate *thing = s_armed;
		if( thing == NULL || inside( s_pressBox, mouse ) )
			return;
		if( s_garrisonIndex >= 0 )
		{
			const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ s_garrisonIndex ];
			if( s_garrisonRoom )
				sendOrder( DIRECTSTRIKE_ORDER_GARRISON, u.grid, u.col, u.row, thing->getTemplateID() );
			dropHeld();
			return;
		}
		Coord3D world;
		Int col, row;
		Bool onGrid;
		if( !overHud( mouse ) && TheTacticalView->screenToTerrain( mouse, &world )
				&& slotUnder( world, DIRECTSTRIKE_GRID_GROUND, DirectStrikeDirector::sizeFor( thing ), &col, &row, &onGrid ) && onGrid )
			sendOrder( DIRECTSTRIKE_ORDER_PLACE, thing->getTemplateID(), col, row );
		dropHeld();
		return;
	}

	// a passenger let go on the bar is sold, anywhere else he stays where he is
	if( s_passengerOf != INVALID_ID )
	{
		const std::vector<DirectStrikeDirector::PlotUnit> &units = TheDirectStrikeDirector->getPlotUnits();
		for( size_t i = 0; i < units.size(); ++i )
			if( units[ i ].id == s_passengerOf && inside( s_layout.barPlate, mouse ) )
				sendOrder( DIRECTSTRIKE_ORDER_SELL, units[ i ].grid, units[ i ].col, units[ i ].row, s_passenger );
		s_passengerOf = INVALID_ID;
		s_passenger = -1;
		return;
	}

	if( s_moving == INVALID_ID )
		return;
	const Object *obj = TheGameLogic->findObjectByID( s_moving );
	if( obj == NULL )
	{
		s_moving = INVALID_ID;
		return;
	}

	// on the bar: sold, the hero excepted, who is never for sale
	if( inside( s_layout.barPlate, mouse ) )
	{
		if( !DirectStrike_isHero( s_player, obj->getTemplate() ) )
			sendOrder( DIRECTSTRIKE_ORDER_SELL, s_moveGrid, s_moveCol, s_moveRow );
		s_moving = INVALID_ID;
		return;
	}

	Coord3D world;
	if( overHud( mouse ) || !TheTacticalView->screenToTerrain( mouse, &world ) )
		return;
	Int col, row;
	Bool onGrid;
	const ThingTemplate *thing = obj->getTemplate();
	if( !slotUnder( world, s_moveGrid, DirectStrikeDirector::sizeFor( thing ), &col, &row, &onGrid ) || !onGrid )
		return;
	// let go where it was picked up: it rides the pointer until the next press, a click and a click
	if( col == s_moveCol && row == s_moveRow )
		return;
	sendOrder( DIRECTSTRIKE_ORDER_MOVE, s_moveGrid, s_moveCol, s_moveRow, col, row );
	s_moving = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool DirectStrikeHud_escape( void )
{
	if( !s_showing )
		return FALSE;
	const Bool any = s_armed != NULL || s_moving != INVALID_ID || s_upgradesOpen || s_abilitiesOpen || s_revealArmed;
	dropHeld();
	s_upgradesOpen = s_abilitiesOpen = FALSE;
	return any;
}

//-------------------------------------------------------------------------------------------------
Bool DirectStrikeHud_viewHome( void )
{
	if( !s_showing || !s_seated )
		return FALSE;
	lookAtPlot();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void DirectStrikeHud_describe( Int grid, Int col, Int row, char *out, Int size )
{
	Int x = -1, y = -1;
	ICoord2D corner[ 4 ];
	if( s_showing && s_seated && blockOnScreen( grid, col, row, 1, corner ) )
	{
		x = ( corner[ 0 ].x + corner[ 1 ].x + corner[ 2 ].x + corner[ 3 ].x ) / 4;
		y = ( corner[ 0 ].y + corner[ 1 ].y + corner[ 2 ].y + corner[ 3 ].y ) / 4;
	}
	Int used = snprintf( out, size, "\"team\":%d,\"seat\":%d,\"jets\":%d,\"slot\":[%d,%d],\"chips\":[", s_seated ? s_team : -1, s_seated ? s_seat : -1,
		s_jetsShown, x, y );
	for( Int c = 0; c < s_chipCount && used > 0 && used < size; ++c )
	{
		const DirectStrikeHudBox &b = s_chips[ c ].box;
		used += snprintf( out + used, size - used, "%s[%d,%d,%d,%d,%d]", c > 0 ? "," : "", s_chips[ c ].kind, b.x, b.y, b.w, b.h );
	}
	if( used > 0 && used < size )
		snprintf( out + used, size - used, "]" );
}

//-------------------------------------------------------------------------------------------------
void DirectStrikeHud_holdScoreboard( Bool held )
{
	s_scoreboard = held;
}

//-------------------------------------------------------------------------------------------------
// The touch HUD's way in (TouchControls.cpp): its fans list what this HUD's bar sells, the crosshair is the
// pointer (mousePos), and every purchase still goes out through sendOrder as the bar's does.
//-------------------------------------------------------------------------------------------------
Bool DirectStrikeHud_touchSeated( void )
{
	return s_showing && s_seated;
}

/// the player's plot unit under the crosshair, -1 for none
static Int unitAtCrosshair( void )
{
	Coord3D world;
	return TheTacticalView->screenToTerrain( mousePos(), &world ) ? plotUnitUnder( world ) : -1;
}

static void addTouch( DirectStrikeTouchItem *out, Int &count, Int most, Int kind, Int value, const ThingTemplate *thing,
	const Image *picture, Int cost, Bool usable, const UnicodeString &name )
{
	if( count >= most )
		return;
	DirectStrikeTouchItem &item = out[ count++ ];
	item.kind = kind;
	item.value = value;
	item.thing = thing;
	item.picture = picture;
	item.cost = cost;
	item.usable = usable;
	item.name = name;
}

Int DirectStrikeHud_touchList( Int list, DirectStrikeTouchItem *out, Int most )
{
	Int count = 0;
	if( !DirectStrikeHud_touchSeated() )
		return 0;
	const Int cash = localMoney();
	if( list == DSTOUCH_LIST_CARDS )
	{
		// the unlocked units tier by tier, then the hero while he is not bought
		DirectStrikeRosterItem roster[ DIRECTSTRIKE_ROSTER_MAX ];
		const Int n = DirectStrike_roster( s_player, roster, DIRECTSTRIKE_ROSTER_MAX );
		const Int tech = techLevel();
		for( Int tier = 1; tier <= tech; ++tier )
			for( Int i = 0; i < n; ++i )
				if( !roster[ i ].hero && roster[ i ].tier == tier )
				{
					const ThingTemplate *t = roster[ i ].thing;
					const Int price = t->calcCostToBuild( s_player );
					addTouch( out, count, most, DSTOUCH_CARD, 0, t, t->getButtonImage(), price, cash >= price, t->getDisplayName() );
				}
		for( Int i = 0; i < n; ++i )
			if( roster[ i ].hero && !TheDirectStrikeDirector->isHeroBought( s_team, s_seat ) )
			{
				const ThingTemplate *t = roster[ i ].thing;
				const Int price = t->calcCostToBuild( s_player );
				addTouch( out, count, most, DSTOUCH_CARD, 0, t, t->getButtonImage(), price, cash >= price, t->getDisplayName() );
			}
	}
	else if( list == DSTOUCH_LIST_SHOP )
	{
		UnicodeString name;
		const Int tech = techLevel();
		if( tech < DIRECTSTRIKE_TECH_TIERS )
		{
			const Int price = DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_TECH, tech + 1 );
			name.format( label( "GUI:LaneTier" ).str(), tech + 1 );
			addTouch( out, count, most, DSTOUCH_TECH, tech + 1, NULL, NULL, price, techWait() == 0 && cash >= price, name );
		}
		const Int level = TheDirectStrikeDirector->getIncomeLevel( s_team, s_seat );
		if( level < DIRECTSTRIKE_INCOME_TIERS )
		{
			const Int price = DirectStrike_tierPrice( DIRECTSTRIKE_TRACK_INCOME, level + 1 );
			name.format( label( "GUI:LaneIncome" ).str(), level + 1, (Int)DIRECTSTRIKE_INCOME_TIERS );
			addTouch( out, count, most, DSTOUCH_INCOME, level + 1, NULL, NULL, price, cash >= price, name );
		}
		const UpgradeTemplate *ups[ DIRECTSTRIKE_ROSTER_MAX ];
		if( listUpgrades( ups ) > 0 )
			addTouch( out, count, most, DSTOUCH_UPGRADES, 0, NULL, NULL, 0, TRUE, label( "GUI:LaneUpgrades" ) );
		addTouch( out, count, most, DSTOUCH_SCAN, 0, NULL, NULL, DIRECTSTRIKE_REVEAL_PRICE,
			revealWait() == 0 && cash >= DIRECTSTRIKE_REVEAL_PRICE, label( "GUI:TouchLaneScan" ) );
		addTouch( out, count, most, DSTOUCH_READY, 0, NULL, NULL, 0, TRUE, label( "GUI:TouchLaneReady" ) );
	}
	else if( list == DSTOUCH_LIST_UPGRADES )
	{
		const UpgradeTemplate *ups[ DIRECTSTRIKE_ROSTER_MAX ];
		const Int n = listUpgrades( ups );
		for( Int i = 0; i < n; ++i )
		{
			const Bool done = s_player->hasUpgradeComplete( ups[ i ] );
			const Int price = ups[ i ]->calcCostToBuild( s_player );
			addTouch( out, count, most, DSTOUCH_UPGRADE, i, NULL, ups[ i ]->getButtonImage(), done ? 0 : price, !done && cash >= price,
				TheGameText->fetch( ups[ i ]->getDisplayNameLabel() ) );
		}
	}
	else if( list == DSTOUCH_LIST_UNIT )
	{
		const Int index = unitAtCrosshair();
		if( index < 0 )
			return 0;
		const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ index ];
		const Object *obj = TheGameLogic->findObjectByID( u.id );
		if( obj == NULL )
			return 0;
		const Int rank = TheDirectStrikeDirector->getNextVeterancyPrice( index );
		if( rank > 0 )
			addTouch( out, count, most, DSTOUCH_RANK, index, NULL, NULL, rank, cash >= rank, label( "GUI:TouchLaneRank" ) );
		if( !DirectStrike_isHero( s_player, obj->getTemplate() ) )
			addTouch( out, count, most, DSTOUCH_SELL, index, NULL, NULL, 0, TRUE, label( "GUI:TouchSell" ) );
	}
	return count;
}

void DirectStrikeHud_touchDo( const DirectStrikeTouchItem &item )
{
	if( !DirectStrikeHud_touchSeated() )
		return;
	switch( item.kind )
	{
		case DSTOUCH_CARD:
			// armed: the ghost rides the crosshair until PLACE puts it down
			dropHeld();
			s_armed = item.thing;
			return;
		case DSTOUCH_TECH:		sendOrder( DIRECTSTRIKE_ORDER_TIER, DIRECTSTRIKE_TRACK_TECH, item.value ); return;
		case DSTOUCH_INCOME:	sendOrder( DIRECTSTRIKE_ORDER_TIER, DIRECTSTRIKE_TRACK_INCOME, item.value ); return;
		case DSTOUCH_UPGRADE:	sendOrder( DIRECTSTRIKE_ORDER_UPGRADE, item.value ); return;
		case DSTOUCH_READY:		sendOrder( DIRECTSTRIKE_ORDER_READY ); return;
		case DSTOUCH_SCAN:
			dropHeld();
			s_revealArmed = TRUE;
			return;
		default:
			break;
	}
	// the unit under the crosshair now, which must still be the one the fan listed
	const Int index = unitAtCrosshair();
	if( index < 0 || index != item.value )
		return;
	const DirectStrikeDirector::PlotUnit &u = TheDirectStrikeDirector->getPlotUnits()[ index ];
	if( item.kind == DSTOUCH_RANK )
		sendOrder( DIRECTSTRIKE_ORDER_VETERANCY, u.grid, u.col, u.row );
	else if( item.kind == DSTOUCH_SELL )
		sendOrder( DIRECTSTRIKE_ORDER_SELL, u.grid, u.col, u.row );
}

Int DirectStrikeHud_touchHolding( void )
{
	if( !DirectStrikeHud_touchSeated() )
		return DSTOUCH_HOLD_NONE;
	if( s_armed != NULL || s_revealArmed )
		return DSTOUCH_HOLD_CARD;
	if( s_moving != INVALID_ID )
		return DSTOUCH_HOLD_UNIT;
	return unitAtCrosshair() >= 0 ? DSTOUCH_HOLD_UNDER : DSTOUCH_HOLD_NONE;
}

void DirectStrikeHud_touchPress( void )
{
	if( DirectStrikeHud_touchSeated() )
		pressWorld( mousePos() );
}

void DirectStrikeHud_touchDrop( void )
{
	dropHeld();
}

Bool DirectStrikeHud_touchInfo( DirectStrikeTouchInfo *info )
{
	if( !DirectStrikeHud_touchSeated() )
		return FALSE;
	info->money = localMoney();
	info->income = (Int)TheDirectStrikeDirector->getIncome( s_team, s_seat );
	info->seconds = secondsToTick();
	info->wave = (Int)TheDirectStrikeDirector->getTickCount() + 1;
	info->ready = TheDirectStrikeDirector->isPlayerReady( s_player->getPlayerIndex() );
	return TRUE;
}
