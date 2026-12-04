/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.cpp: see TouchControls.h.  Every piece looks for its art by name first (the Touch*
// mapped images) and falls back to lines and filled strips, so a missing piece leaves the layout
// working.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/SelectionPriority.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/TouchControls.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "Lib/Clock.h"

#include <math.h>

namespace {

/* The round keys first, in arc order, then the boxes.  CONTROL_PLATE is the steel round the boxes,
	 where a touch reaches nothing; CONTROL_GESTURE is no spot on the screen but the two fingers of a
	 pan and pinch on the map. */
enum Control
{
	CONTROL_NONE = -1,
	CONTROL_MAIN, CONTROL_SELECT, CONTROL_MOVE, CONTROL_PRODUCE, CONTROL_CONTEXT,
	CONTROL_POWERS, CONTROL_BUILD, CONTROL_STOP, CONTROL_RALLY,
	CONTROL_STICK,
	CONTROL_MINIMAP, CONTROL_POINTS, CONTROL_OPTIONS, CONTROL_CLOSE, CONTROL_BIG_MAP, CONTROL_GRID,
	CONTROL_PLATE,
	CONTROL_GESTURE
};
enum { ARC_KEYS = CONTROL_STICK };

/* Where everything sits, in dp from the screen's edges as the mockups in the wrapper's
	 experiments/android-touch-mockups/ (thumb.py) give it.  A dp is 1/460.8 of the screen's height,
	 3.125 pixels on the 1440 high phone they were drawn for, so a key keeps its size under the thumb
	 at any width; a narrower screen gets less room, never smaller keys. */
const Real DP_PER_HEIGHT = 460.8f;
const Real SAFE_SIDE = 36.0f;					///< the camera hole and the edge swipe for Back
const Real SAFE_FOOT = 18.0f;

const Real MAIN_RADIUS = 54.0f;
const Real KEY_RADIUS = 36.0f;
const Real INNER_RING = 158.0f;				///< from the main key's centre to each inner arc key's
const Real OUTER_RING = 252.0f;				///< and to each outer one's, 22 dp of gap between the two rings' keys
const Real MAIN_FROM_RIGHT = SAFE_SIDE + 12.0f + MAIN_RADIUS;
const Real MAIN_FROM_BOTTOM = SAFE_FOOT + 8.0f + MAIN_RADIUS;
const Real MAIN_FROM_GRID = 14.0f + MAIN_RADIUS;		///< from the grid's plate when it is open
/// the plan's key set (ANDROID-SMART-COMMANDS.md): the main key's entries are unused
const Real theArcDegrees[ ARC_KEYS ] = { 0.0f, 180.0f, 210.0f, 240.0f, 270.0f, 195.0f, 220.0f, 245.0f, 270.0f };
const Real theArcRings[ ARC_KEYS ] = { 0.0f, INNER_RING, INNER_RING, INNER_RING, INNER_RING, OUTER_RING, OUTER_RING, OUTER_RING, OUTER_RING };
const Real STICK_RADIUS = 72.0f;
const Real STICK_FROM_LEFT = SAFE_SIDE + 14.0f + STICK_RADIUS;
const Real STICK_FROM_BOTTOM = SAFE_FOOT + 10.0f + STICK_RADIUS;
const Real REACH = 1.1f;							///< a thumb on a key's rim still counts; at 1.1 two arc keys never overlap

const Real PLATE_GAP = 12.0f;					///< steel between a plate's edge and what it carries
const Real MINIMAP_LEFT = SAFE_SIDE + 6.0f, MINIMAP_TOP = 10.0f, MINIMAP_SIZE = 118.0f;
const Real COLUMN_WIDTH = 150.0f;			///< the money, power and points beside the big map
const Real MINIMAP_PLATE_WIDTH = 198.1f, MINIMAP_PLATE_HEIGHT = 140.0f;	///< TouchMinimapPower: the minimap and the power bar standing beside it
const Real MONEY_PLATE_LEFT = 194.1f, MONEY_PLATE_RIGHT = 354.2f, MONEY_PLATE_HEIGHT = 56.0f;	///< TouchMoneyPlate, its art starting under the minimap plate's edge
const Real MONEY_INSET_DP = 8.0f;			///< from the glass's left edge to the $
const Real POINTS_PLATE_INSET = 407.3f, POINTS_PLATE_WIDTH = 181.8f, POINTS_PLATE_HEIGHT = 76.2f;	///< TouchPointsPlate, its left edge that far from the screen's right
const Real POINTS_KEY_INSET = 393.3f, POINTS_KEY_RIGHT_INSET = 253.8f;	///< its key's left and right edges, from the screen's right
const Real MESSAGE_GAP = 6.0f;					///< between the minimap's plate and the messages under it
const Real SQUARE_KEY = 52.0f;				///< settings and close
const Real CHIP_WIDTH = 128.0f;
const Real TOP_RIGHT_FOOT = 74.0f;
const Real CELL_WIDTH = 68.0f, CELL_HEIGHT = 52.0f, CELL_GAP = 6.0f;
const Real GRID_HEAD_TOP = 84.0f, GRID_HEAD_FOOT = 130.0f;
const Real GRID_TOP = GRID_HEAD_FOOT + 8.0f;
const Real BIG_MAP_TOP = 10.0f;
const Real LEGEND_TOP = 210.0f;
const Real BIG_COLUMN_FOOT = 352.0f;

const Real LABEL_DP = 12.0f;					///< the mockups' 12 sp floor
const Real MAIN_LABEL_DP = 14.0f;
const Real FIGURE_DP = 18.0f;					///< the money
const Real KEY_LABEL_DP = 16.0f;			///< a word on a square key: KAPAT
const Real GLYPH_DP = 28.0f;					///< a glyph drawn from a letter: the sell key's $ without its art

const Real SELECT_RADIUS_MIN = 0.06f;		///< of the height: the circle a tap picks the nearest unit in when the crosshair is on none, about a thumb's width
const Real SELECT_RADIUS_MAX = 0.30f;
const UnsignedInt SELECT_TAP_MS = 220;	///< shorter is a tap: the nearest one of yours
const UnsignedInt SELECT_GROW_MS = 1200;	///< from the smallest circle to the largest
const UnsignedInt MINIMAP_HOLD_MS = 450;	///< a press on the small minimap this long opens the big one
const UnsignedInt MINIMAP_AGAIN_MS = 600;	///< and so does a second tap this soon after the first
const Real STICK_DEAD = 0.12f;					///< of the stick's radius, so a resting thumb does not drift the camera
const Real GRID_SCROLL_SLOP = 0.33f;		///< of a row: a finger that moved less pressed the key it went down on
const Real TURN_SLOP_DP = 12.0f;				///< a finger on the placed building's key that moved further turns the building instead of tapping

/* A key held past SELECT_TAP_MS opens a fan of items round it, their axis from the key towards the
	 crosshair; the finger's direction from the key picks one, so a thumb that knows the fan never looks. */
const Real RADIAL_RING = 132.0f;				///< from the key's centre to each item's
const Real RADIAL_ITEM_RADIUS = 32.0f;
const Real RADIAL_STEP_DEGREES = 32.0f;
const Real RADIAL_CANCEL = 48.0f;				///< a finger let go nearer the key than this picks nothing
const Real RADIAL_CAMEO = 44.0f;				///< a unit's picture inside its item
enum { RADIAL_MOST = 6 };							///< items on a fan: past this the plan's "More" slice, not built yet
const UnsignedInt SENT_FORGET_MS = 2000;	///< an aircraft sent this recently is not offered again, while the order is on its way

const Real SELECT_SQUASH = 0.56f;				///< the circle lies on the ground: its height on the screen over its width
const Real SELECT_RING_ART_DP = 170.0f;	///< the radius TouchSelectRing is painted at
const Real SELECT_START_ART_DP = 59.5f;	///< and TouchSelectStart

/* The art is the mapped images of ReforgedHudTouchPlates and ReforgedHudTouchKeys (the wrapper's
	 experiments/android-touch-mockups/GAME-IMAGES.md), painted at the S25 Ultra's 3.125 pixels a dp
	 and drawn at their size in this screen's dp.  A name with no image draws the primitive. */
const Real ART_PIXELS_PER_DP = 3.125f;

enum Glyph
{
	GLYPH_ATTACK, GLYPH_ARMY, GLYPH_RALLY, GLYPH_SELECT, GLYPH_MOVE, GLYPH_STOP, GLYPH_SELL, GLYPH_POWERS, GLYPH_OPTIONS, GLYPH_CLOSE,
	GLYPH_REPAIR, GLYPH_PRODUCE, GLYPH_BUILD, GLYPH_STRIKE, GLYPH_COUNT
};
const char *const theIcons[ GLYPH_COUNT ] =
{
	"TouchIconAttack", "TouchIconSelectArmy", "TouchIconRally", "TouchIconSelect", "TouchIconMove", "TouchIconStop",
	"TouchIconSell", "TouchIconPowers", "TouchIconOptions", "TouchIconClose", "TouchIconRepair", "TouchIconProduce",
	"TouchIconBuild", "TouchIconStrike",
};

const Image *imageNamed( const AsciiString &name )
{
	return TheMappedImageCollection != NULL ? TheMappedImageCollection->findImageByName( name ) : NULL;
}

AsciiString nameWith( const char *name, const char *suffix )
{
	AsciiString full( name );
	full.concat( suffix );
	return full;
}

struct Grab { Int64 id; Control control; ICoord2D from, at; UnsignedInt since; Int gridRowFrom; Bool moved; };
enum { MAX_GRABS = 10 };
Grab theGrabs[ MAX_GRABS ];
Int theGrabCount = 0;

ICoord2D theStickAt;							///< the stick's finger, while it holds the stick
Bool theStickHeld = FALSE;
UnsignedInt theSelectSince = 0;		///< when the select button went down, while it is held
Bool theSelectHeld = FALSE;
UnsignedInt theMinimapTapAt = 0;	///< when the small minimap was last tapped
Bool theBigMapOpen = FALSE;
Bool thePowersOpen = FALSE;				///< the general's powers tray is up

/* Orders wait for the next frame tick, so a finger SDL hands over between two passes acts where
	 the mouse's own clicks act, inside the message stream. */
struct Order { Control control; Real radius; Bool tap; ICoord2D at; Int slot; const CommandButton *button; const ThingTemplate *thing; };
enum { MAX_ORDERS = 8 };
Order theOrders[ MAX_ORDERS ];
Int theOrderCount = 0;

/* Fingers on the map rather than on a control.  Two of them are a gesture: the ground under their
	 midpoint stays under it as they move, and the camera's height follows their spread. */
struct MapFinger { Int64 id; ICoord2D at; };
enum { GESTURE_FINGERS = 2 };
MapFinger theMapFingers[ GESTURE_FINGERS ];
Int theMapFingerCount = 0;
Bool theGestureOn = FALSE;
Real theGestureSpread = 0.0f;			///< the fingers' distance when the gesture began
Real theGestureHeight = 0.0f;			///< the camera's height above the ground then
Coord3D theGestureGround;					///< the ground under the fingers' midpoint then
Bool theGestureGroundFound = FALSE;

/* The right edge's grid: what the desktop bar's command buttons offer the selection now, read off
	 those buttons each frame (the bar keeps working, hidden), and pressed through them, so a key here
	 sends what a click there sends. */
struct Cell { Int slot; const CommandButton *button; Bool enabled; };
Cell theCells[ MAX_COMMANDS_PER_SET ];
Int theCellCount = 0;
Int theSellSlot = -1;								///< the bar's sell button, for the arc's SELL
const CommandButton *theSellButton = NULL;
Int theGridRow = 0;									///< the first row shown
ObjectID theGridFor = INVALID_ID;		///< the object the grid was last filled for

enum
{
	TEXT_MAIN, TEXT_KEY,
	TEXT_CAMERA = TEXT_KEY + ARC_KEYS,		///< the arc keys' names, one each
	TEXT_DOLLAR, TEXT_MONEY, TEXT_POWER, TEXT_POINTS, TEXT_CHIP, TEXT_SELL_GLYPH,
	TEXT_HEAD_NAME, TEXT_HEAD_PERCENT, TEXT_HEAD_QUEUE, TEXT_CLOSE,
	TEXT_LEGEND_CAMERA, TEXT_LEGEND_YOU, TEXT_LEGEND_ALLY, TEXT_LEGEND_ENEMY, TEXT_UNITS,
	TEXT_BADGE,
	TEXT_RADIAL_NAME = TEXT_BADGE + MAX_COMMANDS_PER_SET,
	TEXT_RADIAL_BADGE = TEXT_RADIAL_NAME + RADIAL_MOST,
	TEXT_COUNT = TEXT_RADIAL_BADGE + RADIAL_MOST
};
DisplayString *theTexts[ TEXT_COUNT ] = { NULL };

const Color WHITE = GameMakeColor( 236, 238, 242, 255 );
const Color DIM = GameMakeColor( 128, 134, 144, 255 );
const Color GOLD = GameMakeColor( 255, 200, 60, 255 );
const Color POWER_WORD_COLOUR = GameMakeColor( 190, 198, 210, 255 );
const Color CYAN = GameMakeColor( 0, 227, 255, 255 );
const Color SHADOW = GameMakeColor( 0, 0, 0, 255 );

Bool controlsLive( void )
{
	if (TheGlobalData == NULL || !TheGlobalData->m_touchControls)
		return FALSE;
	if (TheGameLogic == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	if (TheInGameUI == NULL || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible())
		return FALSE;
	if (TheControlBar == NULL || TheControlBar->isPurchaseScienceVisible())
		return FALSE;
	return TheTacticalView != NULL && TheDisplay != NULL && TheDisplay->getHeight() > 0
		&& ThePlayerList != NULL && ThePlayerList->getLocalPlayer() != NULL;
}

//-------------------------------------------------------------------------------------------------
// where things are

Real dpPixels( void )
{
	return TheDisplay->getHeight() / DP_PER_HEIGHT;
}

Int px( Real dp )
{
	return REAL_TO_INT( dp * dpPixels() );
}

/// a box given in dp from the top left corner
IRegion2D boxAt( Real left, Real top, Real right, Real foot )
{
	IRegion2D box;
	box.lo.x = px( left );
	box.lo.y = px( top );
	box.hi.x = px( right );
	box.hi.y = px( foot );
	return box;
}

Real screenWidthDp( void )
{
	return TheDisplay->getWidth() / dpPixels();
}

Real screenHeightDp( void )
{
	return DP_PER_HEIGHT;
}

Bool inside( const IRegion2D &box, Int x, Int y )
{
	return x >= box.lo.x && x < box.hi.x && y >= box.lo.y && y < box.hi.y;
}

Bool gridOpen( void )
{
	return theCellCount > 0 && !thePowersOpen;
}

/// the arc steps left of the grid, or of the powers tray standing at the right edge
Bool arcShifted( void )
{
	return gridOpen() || thePowersOpen;
}

IRegion2D topLeftPlate( void ) { return boxAt( 0.0f, 0.0f, MINIMAP_PLATE_WIDTH, MINIMAP_PLATE_HEIGHT ); }
IRegion2D minimapBox( void ) { return boxAt( MINIMAP_LEFT, MINIMAP_TOP, MINIMAP_LEFT + MINIMAP_SIZE, MINIMAP_TOP + MINIMAP_SIZE ); }

/// the channel TouchMinimapPower's bar fills up, right of its divider, at the art's own measures
IRegion2D powerChannel( void ) { return boxAt( 174.1f, 9.9f, 185.9f, 128.0f ); }

IRegion2D moneyPlate( void ) { return boxAt( MONEY_PLATE_LEFT, 0.0f, MONEY_PLATE_RIGHT, MONEY_PLATE_HEIGHT ); }
IRegion2D moneyGlass( void ) { return boxAt( 210.2f, 9.9f, 342.1f, 46.1f ); }

/// TouchPointsPlate runs under the top right plate, so it is drawn first
IRegion2D pointsPlate( void )
{
	const Real left = screenWidthDp() - POINTS_PLATE_INSET;
	return boxAt( left, 0.0f, left + POINTS_PLATE_WIDTH, POINTS_PLATE_HEIGHT );
}

IRegion2D pointsKey( void ) { return boxAt( screenWidthDp() - POINTS_KEY_INSET, 9.9f, screenWidthDp() - POINTS_KEY_RIGHT_INSET, 62.1f ); }

/// the money, the power bar and the points key in a column beside the big map, starting at `left` dp, its top `top` dp down
struct Column { IRegion2D money, power, powerBar, points; };
Column columnAt( Real left, Real top )
{
	Column column;
	column.money = boxAt( left, top, left + COLUMN_WIDTH, top + 38.0f );
	column.power = boxAt( left, top + 46.0f, left + COLUMN_WIDTH, top + 68.0f );
	column.powerBar = boxAt( left + 62.0f, top + 52.0f, left + COLUMN_WIDTH - 4.0f, top + 62.0f );
	column.points = boxAt( left, top + 74.0f, left + COLUMN_WIDTH, top + 118.0f );
	return column;
}

Real topRightPlateLeftDp( void )
{
	return screenWidthDp() - SAFE_SIDE - 4.0f - SQUARE_KEY - 10.0f - CHIP_WIDTH - PLATE_GAP;
}

IRegion2D optionsBox( void )
{
	const Real right = screenWidthDp() - SAFE_SIDE - 4.0f;
	return boxAt( right - SQUARE_KEY, 10.0f, right, 10.0f + SQUARE_KEY );
}

IRegion2D chipBox( void )
{
	const Real right = screenWidthDp() - SAFE_SIDE - 4.0f - SQUARE_KEY - 10.0f;
	return boxAt( right - CHIP_WIDTH, 10.0f, right, 10.0f + SQUARE_KEY );
}

IRegion2D topRightPlate( void )
{
	return boxAt( topRightPlateLeftDp(), 0.0f, screenWidthDp(), TOP_RIGHT_FOOT );
}

Real gridKeysLeftDp( void )
{
	return screenWidthDp() - SAFE_SIDE - 4.0f - 2.0f * CELL_WIDTH - CELL_GAP;
}

IRegion2D gridPlate( void ) { return boxAt( gridKeysLeftDp() - PLATE_GAP, TOP_RIGHT_FOOT, screenWidthDp(), screenHeightDp() ); }
IRegion2D gridHead( void ) { return boxAt( gridKeysLeftDp(), GRID_HEAD_TOP, screenWidthDp() - SAFE_SIDE - 4.0f, GRID_HEAD_FOOT ); }

Int gridRowsShown( void )
{
	return max( 1, (Int)((screenHeightDp() - SAFE_FOOT - 6.0f - GRID_TOP + CELL_GAP) / (CELL_HEIGHT + CELL_GAP)) );
}

Int gridRowsTotal( void )
{
	return (theCellCount + 1) / 2;
}

/// cell `place` counted from the first shown, left to right then down
IRegion2D gridCell( Int place )
{
	const Real left = gridKeysLeftDp() + (place % 2) * (CELL_WIDTH + CELL_GAP);
	const Real top = GRID_TOP + (place / 2) * (CELL_HEIGHT + CELL_GAP);
	return boxAt( left, top, left + CELL_WIDTH, top + CELL_HEIGHT );
}

Real bigMapSizeDp( void ) { return screenHeightDp() - SAFE_FOOT - 8.0f - BIG_MAP_TOP; }
IRegion2D bigMapBox( void ) { return boxAt( SAFE_SIDE + 10.0f, BIG_MAP_TOP, SAFE_SIDE + 10.0f + bigMapSizeDp(), BIG_MAP_TOP + bigMapSizeDp() ); }
Real bigColumnLeftDp( void ) { return SAFE_SIDE + 10.0f + bigMapSizeDp() + 14.0f; }
IRegion2D bigMapPlate( void ) { return boxAt( 0.0f, 0.0f, SAFE_SIDE + 10.0f + bigMapSizeDp() + PLATE_GAP, screenHeightDp() ); }
IRegion2D bigColumnPlate( void ) { return boxAt( 0.0f, 0.0f, bigColumnLeftDp() + COLUMN_WIDTH + PLATE_GAP, BIG_COLUMN_FOOT ); }
IRegion2D closeBox( void ) { return boxAt( bigColumnLeftDp(), 10.0f, bigColumnLeftDp() + COLUMN_WIDTH, 10.0f + SQUARE_KEY ); }
Column bigColumn( void ) { return columnAt( bigColumnLeftDp(), 76.0f ); }

void spotOf( Control control, ICoord2D &centre, Int &radius )
{
	const Real dp = dpPixels();
	if (control == CONTROL_STICK)
	{
		centre.x = REAL_TO_INT( STICK_FROM_LEFT * dp );
		centre.y = REAL_TO_INT( TheDisplay->getHeight() - STICK_FROM_BOTTOM * dp );
		radius = REAL_TO_INT( STICK_RADIUS * dp );
		return;
	}
	const Real right = arcShifted() ? gridKeysLeftDp() - PLATE_GAP - MAIN_FROM_GRID : screenWidthDp() - MAIN_FROM_RIGHT;
	const Real mainX = right * dp;
	const Real mainY = TheDisplay->getHeight() - MAIN_FROM_BOTTOM * dp;
	if (control == CONTROL_MAIN)
	{
		centre.x = REAL_TO_INT( mainX );
		centre.y = REAL_TO_INT( mainY );
		radius = REAL_TO_INT( MAIN_RADIUS * dp );
		return;
	}
	const Real angle = theArcDegrees[ control ] * PI / 180.0f;
	centre.x = REAL_TO_INT( mainX + theArcRings[ control ] * dp * cosf( angle ) );
	centre.y = REAL_TO_INT( mainY + theArcRings[ control ] * dp * sinf( angle ) );
	radius = REAL_TO_INT( KEY_RADIUS * dp );
}

ICoord2D crosshair( void )
{
	ICoord2D centre = { (Int)TheDisplay->getWidth() / 2, (Int)TheDisplay->getHeight() / 2 };
	return centre;
}

Bool onKey( Control control, Int x, Int y )
{
	ICoord2D centre;
	Int radius;
	spotOf( control, centre, radius );
	const Real reach = radius * REACH;
	const Real dx = (Real)(x - centre.x), dy = (Real)(y - centre.y);
	return dx * dx + dy * dy <= reach * reach;
}

/// The control under a point, a little generous around each key so a thumb that lands on the rim counts
Control controlAt( Int x, Int y )
{
	for (Int i = 0; i < ARC_KEYS; ++i)
		if (onKey( (Control)i, x, y ))
			return (Control)i;

	if (theBigMapOpen)
	{
		if (inside( closeBox(), x, y ))
			return CONTROL_CLOSE;
		if (inside( bigMapBox(), x, y ))
			return CONTROL_BIG_MAP;
		if (inside( bigMapPlate(), x, y ) || inside( bigColumnPlate(), x, y ))
			return CONTROL_PLATE;
	}
	else
	{
		if (onKey( CONTROL_STICK, x, y ))
			return CONTROL_STICK;
		if (inside( minimapBox(), x, y ))
			return CONTROL_MINIMAP;
		if (inside( topLeftPlate(), x, y ))
			return CONTROL_PLATE;
		if (inside( moneyPlate(), x, y ))
			return CONTROL_PLATE;
		if (inside( pointsKey(), x, y ))
			return CONTROL_POINTS;
		if (inside( pointsPlate(), x, y ))
			return CONTROL_PLATE;
	}

	if (!thePowersOpen)
	{
		if (inside( optionsBox(), x, y ))
			return CONTROL_OPTIONS;
		if (inside( topRightPlate(), x, y ))
			return CONTROL_PLATE;
	}
	if (gridOpen())
	{
		const IRegion2D plate = gridPlate();
		if (inside( plate, x, y ) && y >= px( GRID_TOP ))
			return CONTROL_GRID;
		if (inside( plate, x, y ))
			return CONTROL_PLATE;
	}
	return CONTROL_NONE;
}

/// the grid's cell under a point, as an index into theCells, or -1
Int cellAt( Int x, Int y, Int firstRow )
{
	const Int shown = gridRowsShown() * 2;
	for (Int place = 0; place < shown; ++place)
	{
		const Int index = firstRow * 2 + place;
		if (index >= theCellCount)
			break;
		if (inside( gridCell( place ), x, y ))
			return index;
	}
	return -1;
}

Grab *grabOf( Int64 id )
{
	for (Int i = 0; i < theGrabCount; ++i)
		if (theGrabs[ i ].id == id)
			return &theGrabs[ i ];
	return NULL;
}

const Grab *grabOn( Control control )
{
	for (Int i = 0; i < theGrabCount; ++i)
		if (theGrabs[ i ].control == control)
			return &theGrabs[ i ];
	return NULL;
}

Bool isHeld( Control control )
{
	return grabOn( control ) != NULL;
}

/// held past a tap: the key's fan is open
Bool heldPastTap( const Grab *grab )
{
	return grab != NULL && Clock_Milliseconds() - grab->since >= SELECT_TAP_MS;
}

/// what a fan's pick carries in an order's slot
enum { PICKED_SELECTION, PICKED_KIND };

//-------------------------------------------------------------------------------------------------
// the selection, and what each key can do with it

Object *firstSelected( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
		return NULL;
	return selected->front()->getObject();
}

/// A factory selected: the main button sets its rally point instead of attack moving
Bool mainIsRally( void )
{
	return TheInGameUI->getSelectCount() > 0
		&& TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_SET_RALLY_POINT, NULL, InGameUI::SELECTION_ALL, FALSE );
}

/// a building is what is selected: the main key is the rally point and the stop key sells
Bool buildingSelected( void )
{
	const Object *obj = firstSelected();
	return obj != NULL && obj->isKindOf( KINDOF_STRUCTURE );
}

/* Dozers and workers only: the main key repairs. A selection mixing them with an army keeps
	 ATTACK, the army's key, and the dozers ride along on the attack move. */
Bool mainIsRepair( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
		return FALSE;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
		if ((*it)->getObject() == NULL || !(*it)->getObject()->isKindOf( KINDOF_DOZER ))
			return FALSE;
	return TRUE;
}

/// the structure under the crosshair the selection can repair (own or allied, damaged), or none
Object *repairTarget( void )
{
	const ICoord2D centre = crosshair();
	Drawable *underCrosshair = TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE );
	Object *obj = underCrosshair != NULL ? underCrosshair->getObject() : NULL;
	if (obj == NULL || !TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_REPAIR_OBJECT, obj, InGameUI::SELECTION_ANY ))
		return NULL;
	return obj;
}

//-------------------------------------------------------------------------------------------------
// BAĞLAM over an enemy: aircraft of yours sent at it one at a time, without selecting them

struct Sent { ObjectID id; UnsignedInt at; };
enum { SENT_MOST = 16 };
Sent theSent[ SENT_MOST ];
Int theSentCount = 0;

/* An order takes a few hundred ms to reach the logic in a network match, and the aircraft looks
	 idle until then; one sent that recently is not offered twice. */
Bool wasSent( ObjectID id )
{
	const UnsignedInt now = Clock_Milliseconds();
	for (Int i = 0; i < theSentCount; )
	{
		if (now - theSent[ i ].at > SENT_FORGET_MS)
			theSent[ i ] = theSent[ --theSentCount ];
		else if (theSent[ i ].id == id)
			return TRUE;
		else
			++i;
	}
	return FALSE;
}

void markSent( ObjectID id )
{
	if (theSentCount < SENT_MOST)
	{
		theSent[ theSentCount ].id = id;
		theSent[ theSentCount ].at = Clock_Milliseconds();
		++theSentCount;
	}
}

/* The enemy under the crosshair, as the mouse's hover finds it: what is drawn there and seen now,
	 so nothing here knows more than the screen shows. */
Object *enemyUnderCrosshair( void )
{
	const ICoord2D centre = crosshair();
	Drawable *draw = TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE );
	Object *obj = draw != NULL ? draw->getObject() : NULL;
	const Player *local = ThePlayerList->getLocalPlayer();
	if (obj == NULL || obj->isEffectivelyDead() || local->getRelationship( obj->getTeam() ) != ENEMIES)
		return NULL;
	const ObjectShroudStatus seen = obj->getShroudedStatus( local->getPlayerIndex() );
	return seen == OBJECTSHROUD_CLEAR || seen == OBJECTSHROUD_PARTIAL_CLEAR ? obj : NULL;
}

/// one kind of aircraft ready for the target: the generals' copies of a type count as the type
struct AirKind { const ThingTemplate *type; Int ready; ObjectID nearest; Real nearestDistance; };

/// what BAĞLAM offers over an enemy: the selection's attack first, then each kind of aircraft
struct Strike { Object *target; Bool selection; AirKind kinds[ RADIAL_MOST ]; Int kindCount; };

Real distanceSquared( const Object *a, const Object *b )
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return dx * dx + dy * dy;
}

/* An aircraft of yours counts when it is idle (parked, or in the air with nothing to do), armed, not
	 a spawner's drone, not just sent, and its weapons can reach this target (an Aurora cannot hit what
	 flies). */
void countReadyAircraft( Object *obj, void *userData )
{
	Strike *strike = (Strike *)userData;
	if (!obj->isKindOf( KINDOF_AIRCRAFT ) || !obj->isSelectable() || obj->isEffectivelyDead() || obj->getSlavedUpdateInterface() != NULL)
		return;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == NULL || !ai->isIdle() || !obj->isAbleToAttack() || obj->isOutOfAmmo() || wasSent( obj->getID() ))
		return;
	if (obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, strike->target, CMD_FROM_PLAYER ) == ATTACKRESULT_NOT_POSSIBLE)
		return;
	AirKind *kind = NULL;
	for (Int i = 0; i < strike->kindCount && kind == NULL; ++i)
		if (strike->kinds[ i ].type->isEquivalentTo( obj->getTemplate() ))
			kind = &strike->kinds[ i ];
	if (kind == NULL)
	{
		if (strike->kindCount + (strike->selection ? 1 : 0) >= RADIAL_MOST)
			return;
		kind = &strike->kinds[ strike->kindCount++ ];
		kind->type = obj->getTemplate();
		kind->ready = 0;
		kind->nearest = INVALID_ID;
		kind->nearestDistance = 0.0f;
	}
	++kind->ready;
	const Real distance = distanceSquared( obj, strike->target );
	if (kind->nearest == INVALID_ID || distance < kind->nearestDistance || (distance == kind->nearestDistance && obj->getID() < kind->nearest))
	{
		kind->nearest = obj->getID();
		kind->nearestDistance = distance;
	}
}

Strike scanStrike( void )
{
	Strike strike;
	strike.kindCount = 0;
	strike.target = enemyUnderCrosshair();
	strike.selection = strike.target != NULL && TheInGameUI->getSelectCount() > 0
		&& TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_ATTACK_OBJECT, strike.target, InGameUI::SELECTION_ANY );
	if (strike.target != NULL)
		ThePlayerList->getLocalPlayer()->iterateObjects( countReadyAircraft, &strike );
	return strike;
}

Int radialItemCount( const Strike &strike )
{
	return (strike.selection ? 1 : 0) + strike.kindCount;
}

/// the kind on item `item` of the fan, or NULL for the selection's own attack
const AirKind *kindOnItem( const Strike &strike, Int item )
{
	const Int index = item - (strike.selection ? 1 : 0);
	return index >= 0 && index < strike.kindCount ? &strike.kinds[ index ] : NULL;
}

/// a tap's choice: one aircraft of the kind with the most ready, else the selection
const AirKind *mostReady( const Strike &strike )
{
	const AirKind *best = NULL;
	for (Int i = 0; i < strike.kindCount; ++i)
		if (best == NULL || strike.kinds[ i ].ready > best->ready)
			best = &strike.kinds[ i ];
	return best;
}

/// the attack circle's form (InGameUI's assignment): this target for that one aircraft, selected or not
void sendAircraft( const Object *target, ObjectID aircraft )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_ATTACK_OBJECT );
	msg->appendObjectIDArgument( target->getID() );
	msg->appendObjectIDArgument( aircraft );
	markSent( aircraft );
	Object *obj = TheGameLogic->findObjectByID( aircraft );
	if (obj != NULL && obj->getDrawable() != NULL)
	{
		DrawableList one;
		one.push_back( obj->getDrawable() );
		pickAndPlayUnitVoiceResponse( &one, GameMessage::MSG_DO_ATTACK_OBJECT );
	}
}

/* `kind` NULL is the tap's choice; `selection` the selection's attack, a right click's order on the
	 target.  Read again on the tick, so what went is what is ready then. */
void giveStrike( Bool tap, Bool selection, const ThingTemplate *kind )
{
	const Strike strike = scanStrike();
	if (strike.target == NULL)
		return;
	const AirKind *chosen = NULL;
	if (tap)
		chosen = mostReady( strike );
	else if (!selection)
		for (Int i = 0; i < strike.kindCount && chosen == NULL; ++i)
			if (strike.kinds[ i ].type == kind)
				chosen = &strike.kinds[ i ];
	if (chosen != NULL)
	{
		sendAircraft( strike.target, chosen->nearest );
		return;
	}
	if ((tap || selection) && strike.selection)
	{
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_ATTACK_OBJECT );
		msg->appendObjectIDArgument( strike.target->getID() );
		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_ATTACK_OBJECT );
	}
}

//-------------------------------------------------------------------------------------------------
// the fan

ICoord2D keyCentre( Control control )
{
	ICoord2D centre;
	Int radius;
	spotOf( control, centre, radius );
	return centre;
}

/// item `item` of `count`'s direction from the key, in radians: centred on the way to the crosshair
Real radialItemAngle( Control control, Int item, Int count )
{
	const ICoord2D key = keyCentre( control );
	const ICoord2D aim = crosshair();
	const Real axis = atan2f( (Real)(aim.y - key.y), (Real)(aim.x - key.x) );
	return axis + (item - (count - 1) * 0.5f) * RADIAL_STEP_DEGREES * PI / 180.0f;
}

ICoord2D radialItemCentre( Control control, Int item, Int count )
{
	const ICoord2D key = keyCentre( control );
	const Real angle = radialItemAngle( control, item, count );
	const Real ring = RADIAL_RING * dpPixels();
	ICoord2D centre = { key.x + REAL_TO_INT( ring * cosf( angle ) ), key.y + REAL_TO_INT( ring * sinf( angle ) ) };
	return centre;
}

/// the item the finger's direction from the key points at, -1 inside the cancel ring
Int radialItemPicked( Control control, Int count, const ICoord2D &finger )
{
	const ICoord2D key = keyCentre( control );
	const Real dx = (Real)(finger.x - key.x), dy = (Real)(finger.y - key.y);
	const Real cancel = RADIAL_CANCEL * dpPixels();
	if (count <= 0 || dx * dx + dy * dy < cancel * cancel)
		return -1;
	const Real pointing = atan2f( dy, dx );
	Int best = -1;
	Real bestOff = 0.0f;
	for (Int i = 0; i < count; ++i)
	{
		Real off = fabsf( pointing - radialItemAngle( control, i, count ) );
		while (off > PI)
			off = fabsf( off - 2.0f * PI );
		if (best < 0 || off < bestOff)
		{
			best = i;
			bestOff = off;
		}
	}
	return best;
}

Bool keyUsable( Control control )
{
	const Bool any = TheInGameUI->getSelectCount() > 0;
	switch (control)
	{
		case CONTROL_MAIN:		return mainIsRepair() ? repairTarget() != NULL : !buildingSelected() || mainIsRally();
		case CONTROL_MOVE:		return any && !buildingSelected();
		case CONTROL_STOP:		return buildingSelected() ? theSellSlot >= 0 : any;
		case CONTROL_POWERS:	return ThePlayerList->getLocalPlayer()->hasAnyShortcutSpecialPower();
		case CONTROL_CONTEXT:	return radialItemCount( scanStrike() ) > 0;
		case CONTROL_PRODUCE:
		case CONTROL_BUILD:
		case CONTROL_RALLY:		return FALSE;		// their fans come in the plan's later phases
		default:							return TRUE;
	}
}

GameWindow *commandWindow( Int slot )
{
	static NameKeyType ids[ MAX_COMMANDS_PER_SET ];
	static Bool named = FALSE;
	if (!named)
	{
		for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		{
			AsciiString name;
			name.format( "ControlBar.wnd:ButtonCommand%02d", i + 1 );
			ids[ i ] = TheNameKeyGenerator->nameToKey( name );
		}
		named = TRUE;
	}
	return TheWindowManager->winGetWindowFromId( NULL, ids[ slot ] );
}

Bool belongsInGrid( GUICommandType type )
{
	switch (type)
	{
		case GUI_COMMAND_DOZER_CONSTRUCT:
		case GUI_COMMAND_UNIT_BUILD:
		case GUI_COMMAND_PLAYER_UPGRADE:
		case GUI_COMMAND_OBJECT_UPGRADE:
		case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT:
			return TRUE;
		default:
			return FALSE;
	}
}

/* Once a frame: the grid's keys from the bar's buttons, for a builder or a building only (a mixed
	 selection's bar offers no builds, so it closes by itself), and the sell button for the arc. */
void readCommandBar( void )
{
	theCellCount = 0;
	theSellSlot = -1;
	theSellButton = NULL;
	const Object *obj = firstSelected();
	const ObjectID gridFor = obj != NULL ? obj->getID() : INVALID_ID;
	if (gridFor != theGridFor)
	{
		theGridFor = gridFor;
		theGridRow = 0;
	}
	if (obj == NULL || !obj->isLocallyControlled())
		return;
	const Bool builds = obj->isKindOf( KINDOF_DOZER ) || obj->isKindOf( KINDOF_STRUCTURE );
	for (Int slot = 0; slot < MAX_COMMANDS_PER_SET; ++slot)
	{
		GameWindow *window = commandWindow( slot );
		if (window == NULL || window->winIsHidden())
			continue;
		const CommandButton *button = (const CommandButton *)GadgetButtonGetData( window );
		if (button == NULL)
			continue;
		if (button->getCommandType() == GUI_COMMAND_SELL)
		{
			theSellSlot = slot;
			theSellButton = button;
		}
		else if (builds && belongsInGrid( button->getCommandType() ))
		{
			Cell &cell = theCells[ theCellCount++ ];
			cell.slot = slot;
			cell.button = button;
			cell.enabled = window->winGetEnabled();
		}
	}
	theGridRow = max( 0, min( theGridRow, gridRowsTotal() - gridRowsShown() ) );
}

/// the bar's own click on its button in `slot`, if it still carries `button`
void pressCommandSlot( Int slot, const CommandButton *button )
{
	GameWindow *window = commandWindow( slot );
	if (window == NULL || window->winIsHidden() || !window->winGetEnabled() || GadgetButtonGetData( window ) != button)
		return;
	TheControlBar->processContextSensitiveButtonClick( window, GBM_SELECTED );
}

/// the grid key whose building stands as a ghost on the crosshair, waiting to go down
Bool placingWith( const CommandButton *button )
{
	const ThingTemplate *pending = TheInGameUI->getPendingPlaceType();
	return pending != NULL && button != NULL && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT
		&& button->getThingTemplate() == pending;
}

Int theCrosshairPresses = 0;		///< mouse messages of ours the map must let through while a building is placed

/* The ghost's key pressed again puts it down at the crosshair: a press and release there, as a
	 mouse click on the map, so the placement translator checks the spot and sends the order
	 exactly as it does on the desktop, the red ghost's refusal and its sound included. */
void placeAtCrosshair( void )
{
	const ICoord2D centre = crosshair();
	const GameMessage::Type presses[] = { GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP };
	for (Int i = 0; i < 2; ++i)
	{
		GameMessage *msg = TheMessageStream->appendMessage( presses[ i ] );
		msg->appendPixelArgument( centre );
		msg->appendIntegerArgument( 0 );
		msg->appendIntegerArgument( TheMouse->getMouseStatus()->time );
	}
	theCrosshairPresses = 2;
}

/// one of placeAtCrosshair's own press or release, which the map lets through
Bool isCrosshairPress( const ICoord2D &at )
{
	const ICoord2D centre = crosshair();
	if (theCrosshairPresses == 0 || at.x != centre.x || at.y != centre.y)
		return FALSE;
	--theCrosshairPresses;
	return TRUE;
}

void togglePowers( void )
{
	thePowersOpen = !thePowersOpen;
	if (thePowersOpen)
		TheControlBar->showSpecialPowerShortcut();
	else
		TheControlBar->hideSpecialPowerShortcut();
}

/* The desktop bar stays alive under the controls, hidden: its buttons are what the grid presses.
	 The powers tray is its own window and shows only while GÜÇLER holds it open. */
void keepDesktopBarAway( void )
{
	GameWindow *bar = TheControlBar->getMasterParent();
	if (bar != NULL && !bar->winIsHidden())
		bar->winHide( TRUE );
	if (!thePowersOpen)
		TheControlBar->hideSpecialPowerShortcut();
}

//-------------------------------------------------------------------------------------------------
// fingers on the map

MapFinger *mapFingerOf( Int64 id )
{
	for (Int i = 0; i < theMapFingerCount; ++i)
		if (theMapFingers[ i ].id == id)
			return &theMapFingers[ i ];
	return NULL;
}

ICoord2D gestureMidpoint( void )
{
	ICoord2D mid;
	mid.x = (theMapFingers[ 0 ].at.x + theMapFingers[ 1 ].at.x) / 2;
	mid.y = (theMapFingers[ 0 ].at.y + theMapFingers[ 1 ].at.y) / 2;
	return mid;
}

Real gestureSpread( void )
{
	const Real dx = (Real)(theMapFingers[ 0 ].at.x - theMapFingers[ 1 ].at.x);
	const Real dy = (Real)(theMapFingers[ 0 ].at.y - theMapFingers[ 1 ].at.y);
	return sqrtf( dx * dx + dy * dy );
}

/* The mouse's press already reached the selection translator, which is drawing a box from it or will
	 click where it lifts.  A gesture takes the finger, so the press is forgotten as if it never came. */
void forgetMousePress( void )
{
	TheSelectionTranslator->setLeftMouseButton( FALSE );
	TheSelectionTranslator->setDragSelecting( FALSE );
	TheInGameUI->setSelecting( FALSE );
	TheInGameUI->endAreaSelectHint( NULL );
	TheTacticalView->setMouseLock( FALSE );
}

void addGrab( Int64 id, Control control, Int x, Int y )
{
	Grab &grab = theGrabs[ theGrabCount++ ];
	grab.id = id;
	grab.control = control;
	grab.from.x = x;
	grab.from.y = y;
	grab.at = grab.from;
	grab.since = Clock_Milliseconds();
	grab.gridRowFrom = theGridRow;
	grab.moved = FALSE;
}

/* Both map fingers become the gesture's until each goes up, so the mouse's moves and its lift reach
	 nothing behind this translator: no drag box, no click when the gesture ends. */
void startGesture( void )
{
	for (Int i = 0; i < GESTURE_FINGERS; ++i)
	{
		const Int64 id = theMapFingers[ i ].id;
		if (grabOf( id ) != NULL || theGrabCount >= MAX_GRABS)
			continue;
		addGrab( id, CONTROL_GESTURE, theMapFingers[ i ].at.x, theMapFingers[ i ].at.y );
		if (id == TOUCH_POINTER_MOUSE)
			forgetMousePress();
	}
	theGestureOn = TRUE;
	theGestureSpread = gestureSpread();
	theGestureHeight = TheTacticalView->getHeightAboveGround();
	const ICoord2D mid = gestureMidpoint();
	theGestureGroundFound = TheTacticalView->screenToTerrain( &mid, &theGestureGround );
}

/* Once a frame while two fingers are down.  The camera's height is the height it had times the
	 spread it had over the spread now, then the camera slides so the ground the midpoint started on is
	 under the midpoint again.  screenToTerrain reads the last drawn camera, so the slide lands a frame
	 behind the fingers and settles there. */
void followGesture( void )
{
	const Real spread = gestureSpread();
	if (theGestureSpread > 0.0f && spread > 0.0f)
		TheTacticalView->setHeightAboveGround( theGestureHeight * theGestureSpread / spread );
	if (!theGestureGroundFound)
		return;
	const ICoord2D mid = gestureMidpoint();
	Coord3D ground;
	if (!TheTacticalView->screenToTerrain( &mid, &ground ))
		return;
	Coord3D position;
	TheTacticalView->getPosition( &position );
	position.x += theGestureGround.x - ground.x;
	position.y += theGestureGround.y - ground.y;
	TheTacticalView->lookAt( &position );
}

void addMapFinger( Int64 id, Int x, Int y )
{
	if (theMapFingerCount >= GESTURE_FINGERS || mapFingerOf( id ) != NULL)
		return;
	MapFinger &finger = theMapFingers[ theMapFingerCount++ ];
	finger.id = id;
	finger.at.x = x;
	finger.at.y = y;
	if (theMapFingerCount == GESTURE_FINGERS)
		startGesture();
}

void removeMapFinger( Int64 id )
{
	MapFinger *finger = mapFingerOf( id );
	if (finger == NULL)
		return;
	*finger = theMapFingers[ --theMapFingerCount ];
	theGestureOn = FALSE;
}

//-------------------------------------------------------------------------------------------------
// orders

void queueOrder( Control control, Real radius, Bool tap, Int x = 0, Int y = 0, Int slot = -1, const CommandButton *button = NULL,
	const ThingTemplate *thing = NULL )
{
	if (theOrderCount >= MAX_ORDERS)
		return;
	Order &order = theOrders[ theOrderCount++ ];
	order.control = control;
	order.radius = radius;
	order.tap = tap;
	order.at.x = x;
	order.at.y = y;
	order.slot = slot;
	order.button = button;
	order.thing = thing;
}

Real selectRadius( UnsignedInt heldMs )
{
	const Real height = (Real)TheDisplay->getHeight();
	Real grown = 0.0f;
	if (heldMs > SELECT_TAP_MS)
		grown = min( 1.0f, (Real)(heldMs - SELECT_TAP_MS) / (Real)SELECT_GROW_MS );
	return height * (SELECT_RADIUS_MIN + (SELECT_RADIUS_MAX - SELECT_RADIUS_MIN) * grown);
}

struct CircleHits { ICoord2D centre; Real radius; DrawableList found; };

Bool collectInCircle( Drawable *draw, void *userData )
{
	CircleHits *hits = (CircleHits *)userData;
	ICoord2D at;
	if (draw == NULL || !TheTacticalView->worldToScreen( draw->getPosition(), &at ))
		return FALSE;
	const Real dx = (Real)(at.x - hits->centre.x), dy = (Real)(at.y - hits->centre.y) / SELECT_SQUASH;
	if (dx * dx + dy * dy <= hits->radius * hits->radius)
		hits->found.push_back( draw );
	return FALSE;
}

/// what is on the screen inside the select circle of this radius round the crosshair
void collectUnderCrosshair( Real radius, CircleHits &hits )
{
	hits.centre = crosshair();
	hits.radius = radius;
	IRegion2D region;
	region.lo.x = hits.centre.x - REAL_TO_INT( radius );
	region.lo.y = hits.centre.y - REAL_TO_INT( radius * SELECT_SQUASH );
	region.hi.x = hits.centre.x + REAL_TO_INT( radius );
	region.hi.y = hits.centre.y + REAL_TO_INT( radius * SELECT_SQUASH );
	TheTacticalView->iterateDrawablesInRegion( &region, collectInCircle, &hits );
}

Bool isMineToBoxSelect( Drawable *draw )
{
	const Object *obj = draw->getObject();
	return CanSelectDrawable( draw, TRUE ) && obj->getContainedBy() == NULL && isMilitaryBoxSelectionUnit( obj );
}

/* What the select button picked: a tap the one of yours nearest the crosshair, buildings too; a hold
	 every unit of yours in the circle, the army before the workers as a box takes it (SelectionPriority.h).
	 Nothing of yours in it clears the selection. */
void selectUnderCrosshair( Real radius, Bool tap )
{
	CircleHits hits;
	collectUnderCrosshair( radius, hits );

	DrawableList chosen;
	// a tap first takes what a mouse click there would: the model under the crosshair, a big building's
	// edge included, which the nearest pivot in the circle can miss
	const ICoord2D centre = crosshair();
	Drawable *underCrosshair = tap ? TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE ) : NULL;
	if (underCrosshair != NULL && CanSelectDrawable( underCrosshair, FALSE ) && underCrosshair->getObject()->isLocallyControlled()
		&& underCrosshair->getObject()->getContainedBy() == NULL)
		chosen.push_back( underCrosshair );
	else if (tap)
	{
		Drawable *nearest = NULL;
		Real best = 0.0f;
		for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
		{
			Drawable *draw = *it;
			if (!CanSelectDrawable( draw, FALSE ) || !draw->getObject()->isLocallyControlled() || draw->getObject()->getContainedBy() != NULL)
				continue;
			ICoord2D at;
			TheTacticalView->worldToScreen( draw->getPosition(), &at );
			const Real dx = (Real)(at.x - hits.centre.x), dy = (Real)(at.y - hits.centre.y);
			if (nearest == NULL || dx * dx + dy * dy < best)
			{
				nearest = draw;
				best = dx * dx + dy * dy;
			}
		}
		if (nearest != NULL)
			chosen.push_back( nearest );
	}
	else
	{
		for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
			if (CanSelectDrawable( *it, TRUE ) && (*it)->getObject()->getContainedBy() == NULL)
				chosen.push_back( *it );
		prioritizeMilitaryBoxSelection( chosen, isMineToBoxSelect );
	}

	TheInGameUI->deselectAllDrawables();	// sends MSG_DESTROY_SELECTED_GROUP when there was one
	if (chosen.empty())
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP );
	msg->appendBooleanArgument( TRUE );
	for (DrawableListIt it = chosen.begin(); it != chosen.end(); ++it)
	{
		TheInGameUI->selectDrawable( *it );
		msg->appendObjectIDArgument( (*it)->getObject()->getID() );
	}
}

/* The main key with nothing selected: every unit of yours on the screen, as the select-all key takes
	 them before it widens to the map (CommandXlat's MSG_META_SELECT_ALL), so the next press attacks. */
void selectArmyOnScreen( void )
{
	KindOfMaskType required;
	KindOfMaskType refused;
	refused.set( KINDOF_IGNORES_SELECT_ALL );
	refused.set( KINDOF_DOZER );
	refused.set( KINDOF_HARVESTER );
	refused.set( KINDOF_STRUCTURE );
	TheInGameUI->selectAllUnitsByTypeAcrossScreen( required, refused, FALSE );	// sends MSG_CREATE_SELECTED_GROUP
}

/// the world under a pixel of the minimap drawn in `box` (the radar's own zoom is never used here)
Bool minimapToWorld( const IRegion2D &box, const ICoord2D &at, Coord3D *world )
{
	ICoord2D ul, lr;
	TheRadar->findDrawPositions( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, &ul, &lr );
	if (at.x < ul.x || at.x >= lr.x || at.y < ul.y || at.y >= lr.y)
		return FALSE;
	const Region3D *extent = TheRadar->getMapExtent();
	RadarZoomView whole;
	whole.reset();
	RadarPictureTransform transform;
	transform.set( whole, extent->width(), extent->height(), ul, lr );
	transform.toWorld( at, &world->x, &world->y );
	world->z = 0.0f;
	return TRUE;
}

void lookAtMinimap( const IRegion2D &box, const ICoord2D &at )
{
	Coord3D world;
	if (minimapToWorld( box, at, &world ))
		TheTacticalView->lookAt( &world );
}

void giveOrder( const Order &order )
{
	switch (order.control)
	{
		case CONTROL_SELECT:
			selectUnderCrosshair( order.radius, order.tap );
			return;
		case CONTROL_POWERS:
			togglePowers();
			return;
		case CONTROL_CONTEXT:
			giveStrike( order.tap, order.slot == PICKED_SELECTION, order.thing );
			return;
		case CONTROL_POINTS:
			TheMessageStream->appendMessage( GameMessage::MSG_META_TOGGLE_PURCHASE_SCIENCE );
			return;
		case CONTROL_OPTIONS:
			TheMessageStream->appendMessage( GameMessage::MSG_META_OPTIONS );
			return;
		case CONTROL_GRID:
			if (placingWith( order.button ))
				placeAtCrosshair();
			else
				pressCommandSlot( order.slot, order.button );
			return;
		case CONTROL_STOP:
			if (TheInGameUI->getPendingPlaceType() != NULL)
				TheInGameUI->placeBuildAvailable( NULL, NULL );
			else if (buildingSelected())
				pressCommandSlot( theSellSlot, theSellButton );
			else
				TheMessageStream->appendMessage( GameMessage::MSG_META_STOP );	// the stop key's own message, so a building still going up is cancelled as the key does
			return;
		default:
			break;
	}

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
	{
		if (order.control == CONTROL_MAIN)
			selectArmyOnScreen();
		return;
	}
	if (order.control == CONTROL_MAIN && mainIsRepair())
	{
		// the order a right click on the damaged building gives (CommandTranslator::evaluateContextCommand)
		Object *target = repairTarget();
		if (target == NULL)
			return;
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_REPAIR );
		msg->appendObjectIDArgument( target->getID() );
		pickAndPlayUnitVoiceResponse( selected, GameMessage::MSG_DO_REPAIR );
		return;
	}
	const ICoord2D centre = crosshair();
	Coord3D world;
	if (!TheTacticalView->screenToTerrain( &centre, &world ))
		return;

	if (order.control == CONTROL_MAIN && mainIsRally())
	{
		for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
		{
			if ((*it)->getObject() == NULL)
				continue;
			GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SET_RALLY_POINT );
			msg->appendObjectIDArgument( (*it)->getObject()->getID() );
			msg->appendLocationArgument( world );
		}
		return;
	}

	const GameMessage::Type type = order.control == CONTROL_MAIN ? GameMessage::MSG_DO_ATTACKMOVETO : GameMessage::MSG_DO_MOVETO;
	GameMessage *msg = TheMessageStream->appendMessage( type );
	msg->appendLocationArgument( world );
	pickAndPlayUnitVoiceResponse( selected, type );
}

//-------------------------------------------------------------------------------------------------
// drawing

enum Align { ALIGN_START, ALIGN_MIDDLE, ALIGN_END };

DisplayString *textOf( Int slot, const UnicodeString &string, Real sizeDp )
{
	enum { SMALLEST_POINT_SIZE = 8 };
	if (theTexts[ slot ] == NULL)
		theTexts[ slot ] = TheDisplayStringManager->newDisplayString();
	DisplayString *text = theTexts[ slot ];
	if (text->getText().compare( string ) != 0)
		text->setText( string );
	// a font is asked for in points, which GDI draws at 96 to the inch: a pixel is three quarters of a point
	const Real POINTS_PER_PIXEL = 72.0f / 96.0f;
	const Int size = max( REAL_TO_INT( px( sizeDp ) * POINTS_PER_PIXEL ), (Int)SMALLEST_POINT_SIZE );
	GameFont *font = TheFontLibrary->getFont( "Arial", size, TRUE );
	if (text->getFont() != font)
		text->setFont( font );
	return text;
}

/// a line of text with its box placed by (x, y) and the two alignments; returns the box
IRegion2D drawText( Int slot, const UnicodeString &string, Real sizeDp, Int x, Int y, Align across, Align down, Color color )
{
	DisplayString *text = textOf( slot, string, sizeDp );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	IRegion2D box;
	box.lo.x = across == ALIGN_START ? x : across == ALIGN_MIDDLE ? x - width / 2 : x - width;
	box.lo.y = down == ALIGN_START ? y : down == ALIGN_MIDDLE ? y - height / 2 : y - height;
	box.hi.x = box.lo.x + width;
	box.hi.y = box.lo.y + height;
	text->draw( box.lo.x, box.lo.y, color, SHADOW );
	return box;
}

void fillBox( const IRegion2D &box, Color color )
{
	TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, color );
}

void outlineBox( const IRegion2D &box, Real width, Color color )
{
	TheDisplay->drawOpenRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, width, color );
}

Real lineWidth( void )
{
	return max( 1.0f, 1.2f * dpPixels() );
}

void drawRing( Int cx, Int cy, Int radius, Real width, Color color )
{
	enum { SEGMENTS = 48 };
	Int lastX = cx + radius, lastY = cy;
	for (Int i = 1; i <= SEGMENTS; ++i)
	{
		const Real angle = 2.0f * PI * i / SEGMENTS;
		const Int x = cx + REAL_TO_INT( radius * cosf( angle ) );
		const Int y = cy + REAL_TO_INT( radius * sinf( angle ) );
		TheDisplay->drawLine( lastX, lastY, x, y, width, color );
		lastX = x;
		lastY = y;
	}
}

void fillDisc( Int cx, Int cy, Int radius, Color color )
{
	const Int step = max( 1, radius / 16 );
	for (Int y = -radius; y < radius; y += step)
	{
		const Real mid = y + step * 0.5f;
		const Int half = REAL_TO_INT( sqrtf( max( 0.0f, (Real)(radius * radius) - mid * mid ) ) );
		TheDisplay->drawFillRect( cx - half, cy + y, 2 * half, min( step, radius - y ), color );
	}
}

/// a piece of art's own pixels on this screen
Int artPixels( Int pixels )
{
	return REAL_TO_INT( pixels * dpPixels() / ART_PIXELS_PER_DP );
}

/// a whole piece at its own size with its top left at (x, y); FALSE when the art is missing
Bool drawPiece( const AsciiString &name, Int x, Int y )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	TheDisplay->drawImage( image, x, y, x + artPixels( image->getImageWidth() ), y + artPixels( image->getImageHeight() ) );
	return TRUE;
}

/// a whole piece at its own size times `scale`, its centre on (cx, cy)
Bool drawCentred( const AsciiString &name, Int cx, Int cy, Real scale = 1.0f )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int halfWidth = REAL_TO_INT( artPixels( image->getImageWidth() ) * scale / 2.0f );
	const Int halfHeight = REAL_TO_INT( artPixels( image->getImageHeight() ) * scale / 2.0f );
	TheDisplay->drawImage( image, cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight );
	return TRUE;
}

void stretch( const Image *image, Int x0, Int y0, Int x1, Int y1 )
{
	if (image != NULL && x1 > x0 && y1 > y0)
		TheDisplay->drawImage( image, x0, y0, x1, y1 );
}

/// a 9-slice piece over the box: corners at their size, edges and centre stretched
Bool drawNine( const char *prefix, const IRegion2D &box )
{
	const Image *topLeft = imageNamed( nameWith( prefix, "TL" ) );
	const Image *bottomRight = imageNamed( nameWith( prefix, "BR" ) );
	if (topLeft == NULL || bottomRight == NULL)
		return FALSE;
	const Int left = box.lo.x + artPixels( topLeft->getImageWidth() );
	const Int top = box.lo.y + artPixels( topLeft->getImageHeight() );
	const Int right = box.hi.x - artPixels( bottomRight->getImageWidth() );
	const Int foot = box.hi.y - artPixels( bottomRight->getImageHeight() );
	stretch( imageNamed( nameWith( prefix, "C" ) ), left, top, right, foot );
	stretch( imageNamed( nameWith( prefix, "T" ) ), left, box.lo.y, right, top );
	stretch( imageNamed( nameWith( prefix, "B" ) ), left, foot, right, box.hi.y );
	stretch( imageNamed( nameWith( prefix, "L" ) ), box.lo.x, top, left, foot );
	stretch( imageNamed( nameWith( prefix, "R" ) ), right, top, box.hi.x, foot );
	stretch( topLeft, box.lo.x, box.lo.y, left, top );
	stretch( imageNamed( nameWith( prefix, "TR" ) ), right, box.lo.y, box.hi.x, top );
	stretch( imageNamed( nameWith( prefix, "BL" ) ), box.lo.x, foot, left, box.hi.y );
	stretch( bottomRight, right, foot, box.hi.x, box.hi.y );
	return TRUE;
}

/// a 3-slice piece across the box: the ends at their width, the middle stretched
Bool drawThree( const char *prefix, const IRegion2D &box )
{
	const Image *leftEnd = imageNamed( nameWith( prefix, "L" ) );
	const Image *rightEnd = imageNamed( nameWith( prefix, "R" ) );
	if (leftEnd == NULL || rightEnd == NULL)
		return FALSE;
	const Int left = min( box.lo.x + artPixels( leftEnd->getImageWidth() ), (box.lo.x + box.hi.x) / 2 );
	const Int right = max( box.hi.x - artPixels( rightEnd->getImageWidth() ), left );
	stretch( leftEnd, box.lo.x, box.lo.y, left, box.hi.y );
	stretch( imageNamed( nameWith( prefix, "C" ) ), left, box.lo.y, right, box.hi.y );
	stretch( rightEnd, right, box.lo.y, box.hi.x, box.hi.y );
	return TRUE;
}

/// the same standing up: T and B at their height, C stretched between
Bool drawThreeDown( const char *prefix, const IRegion2D &box )
{
	const Image *topEnd = imageNamed( nameWith( prefix, "T" ) );
	const Image *footEnd = imageNamed( nameWith( prefix, "B" ) );
	if (topEnd == NULL || footEnd == NULL)
		return FALSE;
	const Int top = min( box.lo.y + artPixels( topEnd->getImageHeight() ), (box.lo.y + box.hi.y) / 2 );
	const Int foot = max( box.hi.y - artPixels( footEnd->getImageHeight() ), top );
	stretch( topEnd, box.lo.x, box.lo.y, box.hi.x, top );
	stretch( imageNamed( nameWith( prefix, "C" ) ), box.lo.x, top, box.hi.x, foot );
	stretch( footEnd, box.lo.x, foot, box.hi.x, box.hi.y );
	return TRUE;
}

/// a dark pane with a lit edge, for a plate whose art is missing
void drawPlate( const IRegion2D &box )
{
	fillBox( box, GameMakeColor( 16, 24, 32, 215 ) );
	outlineBox( box, lineWidth(), GameMakeColor( 110, 130, 150, 220 ) );
}

/// a recessed pane inside a plate, where a figure sits; the plates' art has its glass painted in
void drawWell( const IRegion2D &box, Bool artPlate )
{
	if (artPlate)
		return;
	fillBox( box, GameMakeColor( 6, 12, 18, 235 ) );
	outlineBox( box, lineWidth(), GameMakeColor( 70, 90, 110, 255 ) );
}

/// a square key: TouchButton, pressed or dimmed
void drawButton( const IRegion2D &box, Bool pressed, Bool dim )
{
	if (drawNine( dim ? "TouchButtonI" : pressed ? "TouchButtonP" : "TouchButton", box ))
		return;
	fillBox( box, pressed ? GameMakeColor( 40, 70, 90, 235 ) : GameMakeColor( 6, 12, 18, 235 ) );
	outlineBox( box, lineWidth(), GameMakeColor( 110, 130, 150, 255 ) );
}

/// a word over the battlefield on a small dark plate: the arc keys' names
void drawTag( Int slot, const UnicodeString &string, Int x, Int y, Align across, Align down, Bool dim )
{
	DisplayString *text = textOf( slot, string, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int padX = px( 6.0f ), padY = px( 4.0f );
	const Int left = (across == ALIGN_START ? x : across == ALIGN_MIDDLE ? x - width / 2 : x - width);
	const Int top = (down == ALIGN_START ? y : down == ALIGN_MIDDLE ? y - height / 2 : y - height);
	IRegion2D box;
	box.lo.x = left - padX;
	box.lo.y = top - padY;
	box.hi.x = left + width + padX;
	box.hi.y = top + height + padY;
	if (!drawNine( "TouchTag", box ))
	{
		fillBox( box, GameMakeColor( 6, 9, 13, 200 ) );
		outlineBox( box, lineWidth(), GameMakeColor( 96, 104, 118, 255 ) );
	}
	text->draw( left, top, dim ? DIM : WHITE, SHADOW );
}

void drawStar( Int cx, Int cy, Int radius, Real width, Color color )
{
	enum { POINTS = 5 };
	for (Int i = 0; i < POINTS; ++i)
	{
		const Real a = -PI / 2 + 2.0f * PI * i / POINTS;
		const Real b = -PI / 2 + 2.0f * PI * ((i + 2) % POINTS) / POINTS;
		TheDisplay->drawLine( cx + REAL_TO_INT( radius * cosf( a ) ), cy + REAL_TO_INT( radius * sinf( a ) ),
			cx + REAL_TO_INT( radius * cosf( b ) ), cy + REAL_TO_INT( radius * sinf( b ) ), width, color );
	}
}

void drawStars( Int cx, Int cy, Int size, Color color )
{
	const Real width = lineWidth();
	drawStar( cx - size, cy + size / 6, size / 3, width, color );
	drawStar( cx, cy, size / 2, width, color );
	drawStar( cx + size, cy + size / 6, size / 3, width, color );
}

/// a key's glyph centred on (cx, cy): its icon, dimmed or not, else lines `size` pixels across
void drawGlyph( Glyph art, Int cx, Int cy, Int size, Bool dim )
{
	if (drawCentred( nameWith( theIcons[ art ], dim ? "I" : "" ), cx, cy ))
		return;
	const Color color = dim ? DIM : WHITE;
	if (art == GLYPH_SELL)
	{
		drawText( TEXT_SELL_GLYPH, UnicodeString( u"$" ), GLYPH_DP, cx, cy, ALIGN_MIDDLE, ALIGN_MIDDLE, color );
		return;
	}
	const Real width = max( 2.0f, size / 9.0f );
	const Int h = size / 2;
	switch (art)
	{
		case GLYPH_SELECT:
		case GLYPH_ARMY:
		{
			const Int arm = size / 4;
			for (Int sx = -1; sx <= 1; sx += 2)
				for (Int sy = -1; sy <= 1; sy += 2)
				{
					TheDisplay->drawLine( cx + sx * h, cy + sy * h, cx + sx * (h - arm), cy + sy * h, width, color );
					TheDisplay->drawLine( cx + sx * h, cy + sy * h, cx + sx * h, cy + sy * (h - arm), width, color );
				}
			if (art == GLYPH_SELECT)
				fillDisc( cx, cy, size / 9, color );
			else
				for (Int i = -1; i <= 1; ++i)
					fillDisc( cx + i * size / 4, cy, size / 11, color );
			break;
		}
		case GLYPH_MOVE:
			TheDisplay->drawLine( cx - h, cy, cx + h, cy, width, color );
			TheDisplay->drawLine( cx + h, cy, cx + h / 4, cy - h * 3 / 4, width, color );
			TheDisplay->drawLine( cx + h, cy, cx + h / 4, cy + h * 3 / 4, width, color );
			break;
		case GLYPH_STOP:
			drawRing( cx, cy, h, width, color );
			TheDisplay->drawFillRect( cx - h * 3 / 5, cy - REAL_TO_INT( width ), h * 6 / 5, 2 * REAL_TO_INT( width ), color );
			break;
		case GLYPH_ATTACK:
			drawRing( cx, cy, h * 2 / 3, width, color );
			TheDisplay->drawLine( cx - h, cy, cx - h / 3, cy, width, color );
			TheDisplay->drawLine( cx + h / 3, cy, cx + h, cy, width, color );
			TheDisplay->drawLine( cx, cy - h, cx, cy - h / 3, width, color );
			TheDisplay->drawLine( cx, cy + h / 3, cx, cy + h, width, color );
			break;
		case GLYPH_RALLY:
			TheDisplay->drawLine( cx - h / 2, cy - h, cx - h / 2, cy + h, width, color );
			for (Int i = 0; i < 4; ++i)
				TheDisplay->drawLine( cx - h / 2, cy - h + i * h / 6, cx + h - i * h / 3, cy - h + i * h / 6 + h / 6, width, color );
			break;
		case GLYPH_POWERS:
			drawStars( cx, cy, size / 3, color );
			break;
		case GLYPH_OPTIONS:
			for (Int i = -1; i <= 1; ++i)
			{
				TheDisplay->drawLine( cx - h, cy + i * h * 2 / 3, cx + h, cy + i * h * 2 / 3, width, color );
				fillDisc( cx + (i == 0 ? h / 3 : -h / 3), cy + i * h * 2 / 3, size / 9, color );
			}
			break;
		case GLYPH_CLOSE:
			TheDisplay->drawLine( cx - h, cy - h, cx + h, cy + h, width * 1.4f, color );
			TheDisplay->drawLine( cx - h, cy + h, cx + h, cy - h, width * 1.4f, color );
			break;
		case GLYPH_REPAIR:
			TheDisplay->drawLine( cx - h, cy + h, cx + h / 3, cy - h / 3, width * 1.4f, color );
			drawRing( cx + h / 2, cy - h / 2, h / 2, width, color );
			break;
		case GLYPH_PRODUCE:
			// a tank: hull, turret, gun
			TheDisplay->drawOpenRect( cx - h, cy, 2 * h, h / 2, width, color );
			TheDisplay->drawOpenRect( cx - h / 2, cy - h / 3, h, h / 3, width, color );
			TheDisplay->drawLine( cx + h / 2, cy - h / 6, cx + h, cy - h / 6, width, color );
			break;
		case GLYPH_BUILD:
			// a factory: walls and a saw-tooth roof
			TheDisplay->drawLine( cx - h, cy + h, cx + h, cy + h, width, color );
			TheDisplay->drawLine( cx - h, cy + h, cx - h, cy - h / 3, width, color );
			TheDisplay->drawLine( cx + h, cy + h, cx + h, cy - h, width, color );
			for (Int i = 0; i < 2; ++i)
				TheDisplay->drawLine( cx - h + i * h, cy - h / 3, cx + i * h, cy - h * 2 / 3 + i * h / 3, width, color );
			break;
		case GLYPH_STRIKE:
			// a plane seen from above: fuselage, wings, tail
			TheDisplay->drawLine( cx, cy - h, cx, cy + h, width * 1.4f, color );
			TheDisplay->drawLine( cx - h, cy + h / 6, cx, cy - h / 3, width, color );
			TheDisplay->drawLine( cx + h, cy + h / 6, cx, cy - h / 3, width, color );
			TheDisplay->drawLine( cx - h / 2, cy + h, cx + h / 2, cy + h, width, color );
			break;
		default:
			break;
	}
}

/// a round key: its steel, its glass, pressed lighter, dimmed darker
void drawKey( Int cx, Int cy, Int radius, Bool main, Bool pressed, Bool dim )
{
	if (!drawCentred( nameWith( main ? "TouchMainKey" : "TouchArcKey", dim ? "I" : pressed ? "P" : "" ), cx, cy ))
	{
		fillDisc( cx, cy, radius, GameMakeColor( 70, 90, 110, 230 ) );
		fillDisc( cx, cy, radius - px( 6.0f ), pressed ? GameMakeColor( 50, 90, 120, 235 ) : GameMakeColor( 6, 16, 24, 235 ) );
		drawRing( cx, cy, radius, lineWidth(), GameMakeColor( 170, 190, 210, 255 ) );
		drawRing( cx, cy, radius - px( 6.0f ), lineWidth(), main ? GameMakeColor( 90, 130, 220, 255 ) : GameMakeColor( 40, 60, 80, 255 ) );
	}
}

UnicodeString word( const char *key )
{
	return TheGameText->fetch( key );
}

UnicodeString grouped( UnsignedInt value )
{
	UnicodeString digits;
	digits.format( u"%u", value );
	const UnicodeString separator = word( "GUI:TouchThousands" );
	UnicodeString out;
	const Int length = digits.getLength();
	for (Int i = 0; i < length; ++i)
	{
		if (i > 0 && (length - i) % 3 == 0)
			out.concat( separator );
		out.concat( digits.getCharAt( i ) );
	}
	return out;
}

/// $ and the money in its glass, the $ `insetDp` in from the glass's left edge
void drawMoney( const IRegion2D &glass, Real insetDp, Player *player, Bool artPlate )
{
	drawWell( glass, artPlate );
	const Int moneyMid = (glass.lo.y + glass.hi.y) / 2;
	const Real DOLLAR_WIDTH_DP = 18.0f;
	drawText( TEXT_DOLLAR, UnicodeString( u"$" ), FIGURE_DP, glass.lo.x + px( insetDp ), moneyMid, ALIGN_START, ALIGN_MIDDLE, GOLD );
	drawText( TEXT_MONEY, grouped( player->getMoney()->countMoney() ), FIGURE_DP, glass.lo.x + px( insetDp + DOLLAR_WIDTH_DP ), moneyMid,
		ALIGN_START, ALIGN_MIDDLE, WHITE );
}

/// the power used over the power made, filling the channel along it or, `standing`, up from its foot
void drawPowerBar( const IRegion2D &channel, Player *player, Bool standing, Bool artPlate )
{
	if (!artPlate)
		fillBox( channel, GameMakeColor( 0, 0, 0, 200 ) );
	const Energy *energy = player->getEnergy();
	const Int produced = energy->getProduction(), used = energy->getConsumption();
	if (used > produced)
	{
		fillBox( channel, GameMakeColor( 230, 60, 40, 255 ) );	// short of power: the channel runs red
		return;
	}
	if (produced <= 0)
		return;
	const Real share = max( (Real)used / produced, 0.02f );
	IRegion2D filled = channel;
	Bool drawn;
	if (standing)
	{
		filled.lo.y = channel.hi.y - REAL_TO_INT( (channel.hi.y - channel.lo.y) * share );
		drawn = drawThreeDown( "TouchPowerFillV", filled );
	}
	else
	{
		filled.hi.x = channel.lo.x + REAL_TO_INT( (channel.hi.x - channel.lo.x) * share );
		drawn = drawThree( "TouchPowerFill", filled );
	}
	if (!drawn)
		fillBox( filled, GameMakeColor( 84, 214, 64, 255 ) );
}

/// the points key, which opens the promotion screen, with its stars and count
void drawPointsKey( const IRegion2D &key, Player *player )
{
	const Int points = player->getSciencePurchasePoints();
	drawButton( key, isHeld( CONTROL_POINTS ), FALSE );
	const Int pointsMid = (key.lo.y + key.hi.y) / 2;
	if (!drawCentred( nameWith( "TouchIconPowers", points > 0 ? "" : "I" ), key.lo.x + px( 34.0f ), pointsMid ))
		drawStars( key.lo.x + px( 30.0f ), pointsMid, px( 13.0f ), points > 0 ? GOLD : DIM );
	UnicodeString pointsText;
	pointsText.format( word( "GUI:TouchPoints" ), points );
	drawText( TEXT_POINTS, pointsText, LABEL_DP, key.lo.x + px( 64.0f ), pointsMid, ALIGN_START, ALIGN_MIDDLE, points > 0 ? GOLD : DIM );
}

/// the big map's column: the money, ENERJİ and its bar, the points key
void drawColumn( const Column &column, Player *player, Bool artPlate )
{
	const Real BIG_MONEY_INSET_DP = 10.0f;
	drawMoney( column.money, BIG_MONEY_INSET_DP, player, artPlate );
	drawText( TEXT_POWER, word( "GUI:TouchPower" ), LABEL_DP, column.power.lo.x, (column.powerBar.lo.y + column.powerBar.hi.y) / 2,
		ALIGN_START, ALIGN_MIDDLE, POWER_WORD_COLOUR );
	drawPowerBar( column.powerBar, player, FALSE, artPlate );
	drawPointsKey( column.points, player );
}

void drawMinimap( const IRegion2D &box, Player *player )
{
	fillBox( box, GameMakeColor( 0, 0, 0, 255 ) );
	if (player->hasRadar() || TheRadar->isRadarForced())
		TheRadar->draw( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y );
	outlineBox( box, lineWidth(), GameMakeColor( 140, 160, 180, 255 ) );
}

/// a plate's art at its own size, or the plain plate over `box` without it; whether the art drew
Bool drawPlatePiece( const char *name, const IRegion2D &box )
{
	if (drawPiece( name, box.lo.x, box.lo.y ))
		return TRUE;
	drawPlate( box );
	return FALSE;
}

/* The minimap top left with the power bar standing beside it, the money on a plate flush against
	 theirs and tucked under its edge (so drawn first), and the points key on a plate that runs under
	 the top right one, so drawn before it. */
void drawTopHud( Player *player )
{
	const Bool moneyArt = drawPlatePiece( "TouchMoneyPlate", moneyPlate() );
	const Bool minimapArt = drawPlatePiece( "TouchMinimapPower", topLeftPlate() );
	drawMinimap( minimapBox(), player );
	drawPowerBar( powerChannel(), player, TRUE, minimapArt );
	drawMoney( moneyGlass(), MONEY_INSET_DP, player, moneyArt );

	drawPlatePiece( "TouchPointsPlate", pointsPlate() );
	drawPointsKey( pointsKey(), player );
}

/// a piece standing on the screen's right edge, its top `y` pixels down; FALSE when the art is missing
Bool drawOnRightEdge( const char *name, Int y, Int height = -1 )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int right = TheDisplay->getWidth();
	stretch( image, right - artPixels( image->getImageWidth() ), y, right, height < 0 ? y + artPixels( image->getImageHeight() ) : y + height );
	return TRUE;
}

/// the top right plate, with the grid's sheet hanging from it while the grid is open
void drawTopRight( void )
{
	Bool artPlate = FALSE;
	if (gridOpen())
	{
		const Image *foot = imageNamed( "TouchGridFoot" );
		artPlate = foot != NULL && drawOnRightEdge( "TouchGridTop", 0 );
		if (artPlate)
		{
			const Int footTop = TheDisplay->getHeight() - artPixels( foot->getImageHeight() );
			drawOnRightEdge( "TouchGridMid", px( GRID_TOP ), footTop - px( GRID_TOP ) );
			drawOnRightEdge( "TouchGridFoot", footTop );
		}
		else
		{
			drawPlate( gridPlate() );
			drawPlate( topRightPlate() );
		}
	}
	else
	{
		artPlate = drawOnRightEdge( "TouchTopRight", 0 );
		if (!artPlate)
			drawPlate( topRightPlate() );
	}

	const IRegion2D chip = chipBox();
	drawWell( chip, artPlate );
	const Int count = TheInGameUI->getSelectCount();
	Int x = chip.lo.x + px( 8.0f );
	const Int mid = (chip.lo.y + chip.hi.y) / 2;
	const Object *obj = firstSelected();
	if (obj != NULL)
	{
		const Image *portrait = obj->getTemplate()->getSelectedPortraitImage();
		if (portrait == NULL)
			portrait = obj->getTemplate()->getButtonImage();
		if (portrait != NULL)
		{
			TheDisplay->drawImage( portrait, x, mid - px( 18.0f ), x + px( 46.0f ), mid + px( 18.0f ) );
			x += px( 52.0f );
		}
	}
	UnicodeString chipText = word( "GUI:TouchNoneSelected" );
	if (count > 0)
		chipText.format( word( "GUI:TouchSelected" ), count );
	drawText( TEXT_CHIP, chipText, LABEL_DP, x, mid, ALIGN_START, ALIGN_MIDDLE, count > 0 ? WHITE : DIM );

	const IRegion2D options = optionsBox();
	drawButton( options, isHeld( CONTROL_OPTIONS ), FALSE );
	drawGlyph( GLYPH_OPTIONS, (options.lo.x + options.hi.x) / 2, (options.lo.y + options.hi.y) / 2, px( 26.0f ), FALSE );
}

/// what the selected object is making now: the factory's first in line, the builder's building
struct Making { const Image *image; UnicodeString name; Real percent; Int queue; const ThingTemplate *thing; const UpgradeTemplate *upgrade; };

Making whatIsMade( Object *obj )
{
	Making making;
	making.image = NULL;
	making.percent = -1.0f;
	making.queue = 0;
	making.thing = NULL;
	making.upgrade = NULL;
	making.name = obj->getTemplate()->getDisplayName();
	ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
	const ProductionEntry *first = production != NULL ? production->firstProduction() : NULL;
	if (first != NULL)
	{
		making.queue = production->getProductionCount();
		making.percent = first->getPercentComplete();
		making.thing = first->getProductionObject();
		making.upgrade = first->getProductionUpgrade();
		if (making.thing != NULL)
		{
			making.image = making.thing->getButtonImage();
			making.name = making.thing->getDisplayName();
		}
		else if (making.upgrade != NULL)
		{
			making.image = making.upgrade->getButtonImage();
			making.name = TheGameText->fetch( making.upgrade->getDisplayNameLabel() );
		}
		return making;
	}
	AIUpdateInterface *ai = obj->getAI();
	DozerAIInterface *dozer = ai != NULL ? ai->getDozerAIInterface() : NULL;
	const Object *building = dozer != NULL ? TheGameLogic->findObjectByID( dozer->getTaskTarget( DOZER_TASK_BUILD ) ) : NULL;
	if (building != NULL)
	{
		making.thing = building->getTemplate();
		making.image = making.thing->getButtonImage();
		making.name = making.thing->getDisplayName();
		making.percent = max( 0.0f, building->getConstructionPercent() );
	}
	return making;
}

/// how many of a key's unit or upgrade wait in the factory's line
Int queuedOf( Object *obj, const CommandButton *button )
{
	ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
	if (production == NULL)
		return 0;
	Int count = 0;
	for (const ProductionEntry *entry = production->firstProduction(); entry != NULL; entry = production->nextProduction( entry ))
	{
		const Bool unit = entry->getProductionObject() != NULL && entry->getProductionObject() == button->getThingTemplate();
		const Bool upgrade = entry->getProductionUpgrade() != NULL && entry->getProductionUpgrade() == button->getUpgradeTemplate();
		if (unit || upgrade)
			++count;
	}
	return count;
}

void drawBadge( Int slot, Int count, Int right, Int foot )
{
	UnicodeString number;
	number.format( u"%d", count );
	DisplayString *text = textOf( slot, number, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	IRegion2D box;
	box.lo.x = right - width - px( 8.0f );
	box.lo.y = foot - px( 16.0f );
	box.hi.x = right;
	box.hi.y = foot;
	if (!drawThree( "TouchBadge", box ))
	{
		fillBox( box, GameMakeColor( 6, 10, 14, 225 ) );
		outlineBox( box, lineWidth(), GameMakeColor( 170, 180, 190, 255 ) );
	}
	text->draw( box.lo.x + px( 4.0f ), (box.lo.y + box.hi.y - height) / 2, WHITE, SHADOW );
}

void drawGrid( void )
{
	Object *obj = firstSelected();
	const Making making = whatIsMade( obj );
	const Bool artPlate = imageNamed( "TouchGridTop" ) != NULL;

	// the head: what is being made, how far along, how many wait
	const IRegion2D head = gridHead();
	drawWell( head, artPlate );
	const Int pad = px( 4.0f );
	const Int pictureRight = head.lo.x + pad + px( 46.0f );
	if (making.image != NULL)
		TheDisplay->drawImage( making.image, head.lo.x + pad, head.lo.y + pad, pictureRight, head.lo.y + pad + px( 36.0f ) );
	const Int textLeft = making.image != NULL ? pictureRight + px( 6.0f ) : head.lo.x + pad + px( 6.0f );
	// a long name is cut at the head's edge rather than running over the plate
	IRegion2D nameClip = head;
	nameClip.lo.x = textLeft;
	nameClip.hi.x -= pad;
	textOf( TEXT_HEAD_NAME, making.name, LABEL_DP )->setClipRegion( &nameClip );
	drawText( TEXT_HEAD_NAME, making.name, LABEL_DP, textLeft, head.lo.y + pad, ALIGN_START, ALIGN_START, WHITE );
	if (making.percent >= 0.0f)
	{
		UnicodeString percent;
		percent.format( u"%d%%", REAL_TO_INT( making.percent ) );
		drawText( TEXT_HEAD_PERCENT, percent, LABEL_DP, head.hi.x - pad, head.hi.y - px( 9.0f ), ALIGN_END, ALIGN_MIDDLE, CYAN );
		IRegion2D bar;
		bar.lo.x = textLeft;
		bar.lo.y = head.hi.y - px( 12.0f );
		bar.hi.x = head.hi.x - px( 32.0f );
		bar.hi.y = head.hi.y - px( 2.0f );
		if (!drawThree( "TouchProgress", bar ))
			fillBox( bar, GameMakeColor( 0, 0, 0, 200 ) );
		bar.hi.x = bar.lo.x + REAL_TO_INT( (bar.hi.x - bar.lo.x) * min( 1.0f, making.percent / 100.0f ) );
		if (!drawThree( "TouchProgressFill", bar ))
			fillBox( bar, GameMakeColor( 0, 200, 235, 255 ) );
	}
	if (making.queue > 0)
		drawBadge( TEXT_HEAD_QUEUE, making.queue, pictureRight, head.lo.y + pad + px( 36.0f ) );

	// the keys, a whole row a step, never smaller
	const Int shown = gridRowsShown() * 2;
	for (Int place = 0; place < shown; ++place)
	{
		const Int index = theGridRow * 2 + place;
		if (index >= theCellCount)
			break;
		const Cell &cell = theCells[ index ];
		const IRegion2D key = gridCell( place );
		drawButton( key, FALSE, !cell.enabled );
		const Int inset = px( 2.9f );
		IRegion2D box = key;
		box.lo.x += inset;
		box.lo.y += inset;
		box.hi.x -= inset;
		box.hi.y -= inset;
		const Image *cameo = cell.button->getButtonImage();
		if (cameo != NULL)
			TheDisplay->drawImage( cameo, box.lo.x, box.lo.y, box.hi.x, box.hi.y, 0xFFFFFFFF,
				cell.enabled ? Display::DRAW_IMAGE_ALPHA : Display::DRAW_IMAGE_GRAYSCALE );
		if (!cell.enabled)
			fillBox( box, GameMakeColor( 0, 0, 0, 110 ) );
		const Bool beingMade = (making.thing != NULL && making.thing == cell.button->getThingTemplate())
			|| (making.upgrade != NULL && making.upgrade == cell.button->getUpgradeTemplate());
		if (beingMade && making.percent >= 0.0f)
		{
			// the part still to make, darkened from the top as the desktop's clock darkens it round
			IRegion2D left = box;
			left.hi.y = box.lo.y + REAL_TO_INT( (box.hi.y - box.lo.y) * (1.0f - min( 1.0f, making.percent / 100.0f )) );
			fillBox( left, GameMakeColor( 0, 0, 0, 150 ) );
		}
		const Int queued = queuedOf( obj, cell.button );
		if (queued > 0)
			drawBadge( TEXT_BADGE + place, queued, box.hi.x - px( 2.0f ), box.hi.y - px( 2.0f ) );
	}

	// the scroll bar: the lit part of the groove is what shows
	const Int total = gridRowsTotal();
	if (total > gridRowsShown())
	{
		const Int grooveTop = px( GRID_TOP );
		const Int grooveFoot = px( GRID_TOP + gridRowsShown() * (CELL_HEIGHT + CELL_GAP) - CELL_GAP );
		const Int grooveX = px( gridKeysLeftDp() - PLATE_GAP + 4.0f );
		const Int length = grooveFoot - grooveTop;
		IRegion2D lit;
		lit.lo.x = grooveX;
		lit.hi.x = grooveX + px( 2.0f );
		lit.lo.y = grooveTop + length * theGridRow / total;
		lit.hi.y = grooveTop + length * (theGridRow + gridRowsShown()) / total;
		fillBox( lit, GameMakeColor( 0, 227, 255, 220 ) );
	}
}

void drawLegendRow( Int slot, const UnicodeString &string, Int row, Color square, Bool camera )
{
	const Real top = LEGEND_TOP + 12.0f + row * 24.0f;
	const Int x = px( bigColumnLeftDp() + 14.0f );
	const Int mid = px( top + 8.0f );
	const Int half = px( 5.0f );
	if (camera)
	{
		const Int narrow = half * 2 / 3;
		TheDisplay->drawLine( x - narrow + half, mid - half, x + narrow + half, mid - half, lineWidth(), WHITE );
		TheDisplay->drawLine( x + narrow + half, mid - half, x + 2 * half, mid + half, lineWidth(), WHITE );
		TheDisplay->drawLine( x + 2 * half, mid + half, x, mid + half, lineWidth(), WHITE );
		TheDisplay->drawLine( x, mid + half, x - narrow + half, mid - half, lineWidth(), WHITE );
	}
	else
		TheDisplay->drawFillRect( x, mid - half, 2 * half, 2 * half, square );
	drawText( slot, string, LABEL_DP, x + px( 22.0f ), mid, ALIGN_START, ALIGN_MIDDLE, WHITE );
}

void drawBigMap( Player *player )
{
	// the panel round the map's glass runs to the screen's top, left and foot, its lip on the right
	const IRegion2D glass = bigMapBox();
	IRegion2D panel;
	panel.lo.x = 0;
	panel.lo.y = 0;
	panel.hi.x = glass.hi.x + px( 16.0f );
	panel.hi.y = TheDisplay->getHeight();
	Bool artPlate = drawNine( "TouchBigMap", panel );
	artPlate = artPlate && drawPiece( "TouchBigColumn", glass.hi.x + px( 4.0f ), 0 );
	if (!artPlate)
	{
		drawPlate( bigMapPlate() );
		drawPlate( bigColumnPlate() );
	}
	drawMinimap( glass, player );

	const IRegion2D close = closeBox();
	drawButton( close, isHeld( CONTROL_CLOSE ), FALSE );
	const Int mid = (close.lo.y + close.hi.y) / 2;
	drawGlyph( GLYPH_CLOSE, close.lo.x + px( 26.0f ), mid, px( 18.0f ), FALSE );
	drawText( TEXT_CLOSE, word( "GUI:TouchClose" ), KEY_LABEL_DP, close.lo.x + px( 48.0f ), mid, ALIGN_START, ALIGN_MIDDLE, WHITE );

	drawColumn( bigColumn(), player, artPlate );

	// the legend: the radar's three colours when it shows them, else only yours
	const IRegion2D legend = boxAt( bigColumnLeftDp(), LEGEND_TOP, bigColumnLeftDp() + COLUMN_WIDTH, BIG_COLUMN_FOOT - PLATE_GAP );
	drawWell( legend, artPlate );
	const Bool simple = TheRadar->isSimpleColors();
	drawLegendRow( TEXT_LEGEND_CAMERA, word( "GUI:TouchLegendCamera" ), 0, WHITE, TRUE );
	drawLegendRow( TEXT_LEGEND_YOU, word( "GUI:TouchLegendYou" ), 1, simple ? GameMakeColor( 40, 210, 40, 255 ) : player->getPlayerColor(), FALSE );
	if (simple)
	{
		drawLegendRow( TEXT_LEGEND_ALLY, word( "GUI:TouchLegendAlly" ), 2, GameMakeColor( 50, 120, 255, 255 ), FALSE );
		drawLegendRow( TEXT_LEGEND_ENEMY, word( "GUI:TouchLegendEnemy" ), 3, GameMakeColor( 230, 30, 30, 255 ), FALSE );
	}
}

void drawStick( void )
{
	ICoord2D stick;
	Int radius;
	spotOf( CONTROL_STICK, stick, radius );
	if (!drawCentred( "TouchStick", stick.x, stick.y ))
	{
		fillDisc( stick.x, stick.y, radius, GameMakeColor( 6, 16, 24, 190 ) );
		drawRing( stick.x, stick.y, radius, lineWidth() * 2.0f, GameMakeColor( 120, 145, 170, 255 ) );
	}
	ICoord2D knob = stick;
	if (theStickHeld)
	{
		Real dx = (Real)(theStickAt.x - stick.x), dy = (Real)(theStickAt.y - stick.y);
		const Real length = sqrtf( dx * dx + dy * dy );
		if (length > radius)
		{
			dx *= radius / length;
			dy *= radius / length;
		}
		knob.x = stick.x + REAL_TO_INT( dx );
		knob.y = stick.y + REAL_TO_INT( dy );
	}
	const Int knobRadius = radius / 3;
	if (!drawCentred( "TouchStickKnob", knob.x, knob.y ))
	{
		fillDisc( knob.x, knob.y, knobRadius, theStickHeld ? GameMakeColor( 80, 110, 140, 240 ) : GameMakeColor( 40, 60, 80, 230 ) );
		drawRing( knob.x, knob.y, knobRadius, lineWidth(), GameMakeColor( 170, 190, 210, 255 ) );
	}
	drawText( TEXT_CAMERA, word( "GUI:TouchCamera" ), LABEL_DP, stick.x, stick.y + px( 44.0f ), ALIGN_MIDDLE, ALIGN_MIDDLE,
		GameMakeColor( 170, 178, 190, 255 ) );
}

/// an ellipse on the ground: `radius` across, SELECT_SQUASH of it down
void drawGroundRing( Int cx, Int cy, Real radius, Real width, Color color )
{
	enum { SEGMENTS = 64 };
	Int lastX = cx + REAL_TO_INT( radius ), lastY = cy;
	for (Int i = 1; i <= SEGMENTS; ++i)
	{
		const Real angle = 2.0f * PI * i / SEGMENTS;
		const Int x = cx + REAL_TO_INT( radius * cosf( angle ) );
		const Int y = cy + REAL_TO_INT( radius * SELECT_SQUASH * sinf( angle ) );
		TheDisplay->drawLine( lastX, lastY, x, y, width, color );
		lastX = x;
		lastY = y;
	}
}

/// part of a circle, clockwise from the top
void drawArcPart( Int cx, Int cy, Int radius, Real fraction, Real width, Color color )
{
	enum { SEGMENTS = 48 };
	const Int steps = max( 1, REAL_TO_INT( SEGMENTS * fraction ) );
	Int lastX = cx, lastY = cy - radius;
	for (Int i = 1; i <= steps; ++i)
	{
		const Real angle = -PI / 2 + 2.0f * PI * fraction * i / steps;
		const Int x = cx + REAL_TO_INT( radius * cosf( angle ) );
		const Int y = cy + REAL_TO_INT( radius * sinf( angle ) );
		TheDisplay->drawLine( lastX, lastY, x, y, width, color );
		lastX = x;
		lastY = y;
	}
}

void drawCrosshair( void )
{
	const ICoord2D centre = crosshair();
	if (drawCentred( "TouchCrosshair", centre.x, centre.y ))
		return;
	const Int radius = px( 13.0f );
	const Real width = max( 2.0f, 1.1f * dpPixels() );
	const Color colours[ 2 ] = { GameMakeColor( 0, 0, 0, 150 ), GameMakeColor( 255, 255, 255, 235 ) };
	const Real widths[ 2 ] = { width + 3.0f, width };
	for (Int pass = 0; pass < 2; ++pass)
	{
		drawRing( centre.x, centre.y, radius, widths[ pass ], colours[ pass ] );
		const Int from = radius + px( 4.0f ), to = radius + px( 12.0f );
		TheDisplay->drawLine( centre.x - to, centre.y, centre.x - from, centre.y, widths[ pass ], colours[ pass ] );
		TheDisplay->drawLine( centre.x + from, centre.y, centre.x + to, centre.y, widths[ pass ], colours[ pass ] );
		TheDisplay->drawLine( centre.x, centre.y - to, centre.x, centre.y - from, widths[ pass ], colours[ pass ] );
		TheDisplay->drawLine( centre.x, centre.y + from, centre.x, centre.y + to, widths[ pass ], colours[ pass ] );
	}
	fillDisc( centre.x, centre.y, max( 2, px( 1.6f ) ), colours[ 1 ] );
}

/* SEÇ held: the ring on the ground growing round the crosshair from where it started, how many of
	 yours are in it over it, and an arc round the key for how long it has been held. */
void drawSelectCircle( void )
{
	if (!theSelectHeld)
		return;
	const ICoord2D centre = crosshair();
	const UnsignedInt held = Clock_Milliseconds() - theSelectSince;
	const Real radius = selectRadius( held );
	const Real start = selectRadius( 0 );
	const Real dp = dpPixels();
	if (!drawCentred( "TouchSelectStart", centre.x, centre.y, start / (SELECT_START_ART_DP * dp) ))
		drawGroundRing( centre.x, centre.y, start, lineWidth(), GameMakeColor( 0, 227, 255, 150 ) );
	if (!drawCentred( "TouchSelectRing", centre.x, centre.y, radius / (SELECT_RING_ART_DP * dp) ))
		drawGroundRing( centre.x, centre.y, radius, lineWidth() * 2.0f, GameMakeColor( 0, 227, 255, 220 ) );

	CircleHits hits;
	collectUnderCrosshair( radius, hits );
	Int count = 0;
	for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
		if (isMineToBoxSelect( *it ))
			++count;
	UnicodeString units;
	units.format( word( "GUI:TouchUnits" ), count );
	drawTag( TEXT_UNITS, units, centre.x, centre.y - REAL_TO_INT( radius * SELECT_SQUASH ) - px( 22.0f ), ALIGN_MIDDLE, ALIGN_END, FALSE );

	ICoord2D key;
	Int keyRadius;
	spotOf( CONTROL_SELECT, key, keyRadius );
	const Real grown = held <= SELECT_TAP_MS ? 0.0f : min( 1.0f, (Real)(held - SELECT_TAP_MS) / (Real)SELECT_GROW_MS );
	if (grown > 0.0f)
		drawArcPart( key.x, key.y, keyRadius + px( 5.0f ), grown, px( 3.0f ), CYAN );
}

void drawArc( void )
{
	const Bool building = buildingSelected();
	const Bool rally = mainIsRally();
	const Bool army = TheInGameUI->getSelectCount() == 0;
	const Bool repair = mainIsRepair();
	const Bool strikeKinds = scanStrike().kindCount > 0;
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		const Control control = (Control)i;
		ICoord2D at;
		Int radius;
		spotOf( control, at, radius );
		const Bool usable = keyUsable( control );
		const Color ink = usable ? WHITE : DIM;
		drawKey( at.x, at.y, radius, control == CONTROL_MAIN, isHeld( control ) || (control == CONTROL_POWERS && thePowersOpen), !usable );

		if (control == CONTROL_MAIN)
		{
			// the icon over the middle, the word under it, two lines for ORDUYU SEÇ and never smaller
			const Glyph glyph = army ? GLYPH_ARMY : repair ? GLYPH_REPAIR : (building || rally) ? GLYPH_RALLY : GLYPH_ATTACK;
			const char *key = army ? "GUI:TouchSelectArmy" : repair ? "GUI:TouchRepair" : (building || rally) ? "GUI:TouchRally" : "GUI:TouchAttack";
			drawGlyph( glyph, at.x, at.y - px( army ? 22.0f : 18.0f ), px( 30.0f ), !usable );
			DisplayString *text = textOf( TEXT_MAIN, word( key ), MAIN_LABEL_DP );
			text->setWordWrapCentered( TRUE );
			text->setWordWrap( REAL_TO_INT( radius * 1.6f ) );
			Int width = 0, height = 0;
			text->getSize( &width, &height );
			text->draw( at.x - width / 2, at.y + px( army ? 12.0f : 13.0f ) - height / 2, ink, SHADOW );
			continue;
		}

		// the glyph in the key, the word on a tag across its foot
		Glyph glyph = GLYPH_SELECT;
		const char *key = "GUI:TouchSelect";
		switch (control)
		{
			case CONTROL_MOVE:		glyph = GLYPH_MOVE; key = "GUI:TouchMove"; break;
			case CONTROL_PRODUCE:	glyph = GLYPH_PRODUCE; key = "GUI:TouchProduce"; break;
			case CONTROL_CONTEXT:	glyph = GLYPH_STRIKE; key = usable ? (strikeKinds ? "GUI:TouchStrike" : "GUI:TouchAttack") : NULL; break;
			case CONTROL_POWERS:	glyph = GLYPH_POWERS; key = "GUI:TouchPowers"; break;
			case CONTROL_BUILD:		glyph = GLYPH_BUILD; key = "GUI:TouchBuild"; break;
			case CONTROL_STOP:		glyph = building ? GLYPH_SELL : GLYPH_STOP; key = building ? "GUI:TouchSell" : "GUI:TouchStop"; break;
			case CONTROL_RALLY:		glyph = GLYPH_RALLY; key = "GUI:TouchRally"; break;
			default:							break;
		}
		drawGlyph( glyph, at.x, at.y, px( 26.0f ), !usable );
		if (key != NULL)
			drawTag( TEXT_KEY + i, word( key ), at.x, at.y + radius, ALIGN_MIDDLE, ALIGN_MIDDLE, !usable );
	}
}

/// a fan's round item: its art lit or dimmed, else a disc
void drawRadialItem( Int cx, Int cy, Bool lit )
{
	if (drawCentred( nameWith( "TouchRadialItem", lit ? "P" : "" ), cx, cy ))
		return;
	const Int radius = px( RADIAL_ITEM_RADIUS );
	fillDisc( cx, cy, radius, lit ? GameMakeColor( 50, 90, 120, 240 ) : GameMakeColor( 6, 16, 24, 235 ) );
	drawRing( cx, cy, radius, lineWidth() * (lit ? 2.0f : 1.0f), lit ? CYAN : GameMakeColor( 170, 190, 210, 255 ) );
}

/* BAĞLAM's fan while it is held: the selection's attack, then each kind of aircraft with how many
	 are ready, the one the finger points at lit; inside the dashed ring nothing is picked. */
void drawContextRadial( void )
{
	const Grab *grab = grabOn( CONTROL_CONTEXT );
	if (!heldPastTap( grab ))
		return;
	const Strike strike = scanStrike();
	const Int count = radialItemCount( strike );
	if (count == 0)
		return;
	const ICoord2D key = keyCentre( CONTROL_CONTEXT );
	drawRing( key.x, key.y, px( RADIAL_CANCEL ), lineWidth(), GameMakeColor( 255, 200, 60, 160 ) );
	const Int picked = radialItemPicked( CONTROL_CONTEXT, count, grab->at );
	const Int half = px( RADIAL_CAMEO ) / 2;
	for (Int i = 0; i < count; ++i)
	{
		const ICoord2D at = radialItemCentre( CONTROL_CONTEXT, i, count );
		drawRadialItem( at.x, at.y, i == picked );
		const AirKind *kind = kindOnItem( strike, i );
		const Image *cameo = kind != NULL ? kind->type->getButtonImage() : NULL;
		if (cameo != NULL)
			TheDisplay->drawImage( cameo, at.x - half, at.y - half, at.x + half, at.y + half );
		else
			drawGlyph( kind != NULL ? GLYPH_STRIKE : GLYPH_ATTACK, at.x, at.y, px( 26.0f ), FALSE );
		if (kind != NULL)
			drawBadge( TEXT_RADIAL_BADGE + i, kind->ready, at.x + px( RADIAL_ITEM_RADIUS ), at.y - px( RADIAL_ITEM_RADIUS ) + px( 16.0f ) );
		const UnicodeString name = kind != NULL ? kind->type->getDisplayName() : word( "GUI:TouchStrikeSelected" );
		drawTag( TEXT_RADIAL_NAME + i, name, at.x - px( RADIAL_ITEM_RADIUS + 6.0f ), at.y, ALIGN_END, ALIGN_MIDDLE, FALSE );
	}
}

/// BAĞLAM's glyph small over the target it would act on
void drawContextMark( const Strike &strike )
{
	if (strike.target == NULL || radialItemCount( strike ) == 0)
		return;
	ICoord2D at;
	if (!TheTacticalView->worldToScreen( strike.target->getPosition(), &at ))
		return;
	const Int y = at.y - px( 40.0f );
	if (!drawCentred( "TouchIconStrike", at.x, y, 0.6f ))
		drawGlyph( GLYPH_STRIKE, at.x, y, px( 18.0f ), FALSE );
}

}  // namespace

//-------------------------------------------------------------------------------------------------
Bool TouchControls_enabled( void )
{
	return TheGlobalData != NULL && TheGlobalData->m_touchControls;
}

Bool TouchControls_pointerDown( Int64 id, Int x, Int y )
{
	if (!controlsLive() || grabOf( id ) != NULL || theGrabCount >= MAX_GRABS)
		return FALSE;
	const Control control = controlAt( x, y );
	if (control == CONTROL_NONE)
	{
		// on the map, not on the interface: the start of a gesture, and the mouse's own press until one starts
		if (TheWindowManager->getWindowUnderCursor( x, y ) == NULL)
			addMapFinger( id, x, y );
		return grabOf( id ) != NULL;
	}
	if ((control == CONTROL_STICK && theStickHeld) || (control == CONTROL_SELECT && theSelectHeld))
		return FALSE;

	addGrab( id, control, x, y );
	switch (control)
	{
		case CONTROL_STICK:
			theStickHeld = TRUE;
			theStickAt.x = x;
			theStickAt.y = y;
			break;
		case CONTROL_SELECT:
			theSelectHeld = TRUE;
			theSelectSince = Clock_Milliseconds();
			break;
		case CONTROL_BIG_MAP:
		{
			const ICoord2D at = { x, y };
			lookAtMinimap( bigMapBox(), at );
			break;
		}
		case CONTROL_CLOSE:
			theBigMapOpen = FALSE;
			break;
		case CONTROL_MINIMAP:
		case CONTROL_GRID:
		case CONTROL_PLATE:
		case CONTROL_CONTEXT:
			break;		// they act as they lift, or never
		default:
			if (keyUsable( control ))
				queueOrder( control, 0.0f, FALSE );		// the order keys act as they go down
			break;
	}
	return TRUE;
}

void TouchControls_pointerMove( Int64 id, Int x, Int y )
{
	MapFinger *finger = mapFingerOf( id );
	if (finger != NULL)
	{
		finger->at.x = x;
		finger->at.y = y;
	}
	Grab *grab = grabOf( id );
	if (grab == NULL)
		return;
	grab->at.x = x;
	grab->at.y = y;
	if (grab->control == CONTROL_STICK)
	{
		theStickAt.x = x;
		theStickAt.y = y;
	}
	else if (grab->control == CONTROL_BIG_MAP && controlsLive())
	{
		const ICoord2D at = { x, y };
		lookAtMinimap( bigMapBox(), at );
	}
	else if (grab->control == CONTROL_GRID && TheDisplay != NULL)
	{
		// on the key of the building being placed a drag turns it to face the way the finger went,
		// as the desktop's drag does; letting go keeps the heading and builds nothing
		const Int index = cellAt( grab->from.x, grab->from.y, grab->gridRowFrom );
		if (index >= 0 && placingWith( theCells[ index ].button ))
		{
			const Real dx = (Real)(x - grab->from.x), dy = (Real)(y - grab->from.y);
			const Real slop = TURN_SLOP_DP * dpPixels();
			if (dx * dx + dy * dy > slop * slop)
				grab->moved = TRUE;
			if (grab->moved)
			{
				const ICoord2D finger = { x, y };
				TheInGameUI->setPlacementAngle( TheInGameUI->computePlacementAngle( &grab->from, &finger ) );
			}
			return;
		}
		// a drag of the grid scrolls it a whole row at a time
		const Real pitch = (CELL_HEIGHT + CELL_GAP) * dpPixels();
		const Real rows = (grab->from.y - y) / pitch;
		if (fabsf( rows ) > GRID_SCROLL_SLOP)
			grab->moved = TRUE;
		if (grab->moved)
			theGridRow = max( 0, min( grab->gridRowFrom + REAL_TO_INT( rows ), gridRowsTotal() - gridRowsShown() ) );
	}
}

void TouchControls_pointerUp( Int64 id, Int x, Int y )
{
	removeMapFinger( id );
	Grab *grab = grabOf( id );
	if (grab == NULL)
		return;
	const UnsignedInt now = Clock_Milliseconds();
	switch (grab->control)
	{
		case CONTROL_STICK:
			theStickHeld = FALSE;
			break;
		case CONTROL_SELECT:
			if (theSelectHeld)
			{
				theSelectHeld = FALSE;
				if (TheDisplay != NULL)
				{
					const UnsignedInt held = now - theSelectSince;
					queueOrder( CONTROL_SELECT, selectRadius( held ), held < SELECT_TAP_MS );
				}
			}
			break;
		case CONTROL_MINIMAP:
			// a tap moves the camera there; a long press, or a second tap soon after, opens the big map
			if (controlsLive())
			{
				if (now - grab->since >= MINIMAP_HOLD_MS || now - theMinimapTapAt <= MINIMAP_AGAIN_MS)
				{
					theBigMapOpen = TRUE;
					theMinimapTapAt = 0;
				}
				else
				{
					lookAtMinimap( minimapBox(), grab->from );
					theMinimapTapAt = now;
				}
			}
			break;
		case CONTROL_CONTEXT:
			// a tap does the target's first job; let go of the open fan, the item the finger points at
			if (controlsLive())
			{
				if (!heldPastTap( grab ))
				{
					if (keyUsable( CONTROL_CONTEXT ))
						queueOrder( CONTROL_CONTEXT, 0.0f, TRUE );
					break;
				}
				const Strike strike = scanStrike();
				const ICoord2D finger = { x, y };
				const Int item = radialItemPicked( CONTROL_CONTEXT, radialItemCount( strike ), finger );
				if (item < 0)
					break;
				const AirKind *kind = kindOnItem( strike, item );
				queueOrder( CONTROL_CONTEXT, 0.0f, FALSE, x, y, kind != NULL ? PICKED_KIND : PICKED_SELECTION, NULL, kind != NULL ? kind->type : NULL );
			}
			break;
		case CONTROL_GRID:
			if (!grab->moved && controlsLive())
			{
				const Int index = cellAt( grab->from.x, grab->from.y, grab->gridRowFrom );
				if (index >= 0 && theCells[ index ].enabled)
					queueOrder( CONTROL_GRID, 0.0f, TRUE, x, y, theCells[ index ].slot, theCells[ index ].button );
			}
			break;
		default:
			break;
	}
	*grab = theGrabs[ --theGrabCount ];
}

ICoord2D TouchControls_crosshair( void )
{
	return crosshair();
}

ICoord2D TouchControls_messageCorner( void )
{
	ICoord2D corner = { px( SAFE_SIDE + MESSAGE_GAP ), px( MINIMAP_PLATE_HEIGHT + MESSAGE_GAP ) };
	return corner;
}

Coord2D TouchControls_stick( void )
{
	Coord2D push = { 0.0f, 0.0f };
	if (!theStickHeld || !controlsLive())
		return push;
	ICoord2D centre;
	Int radius;
	spotOf( CONTROL_STICK, centre, radius );
	if (radius <= 0)
		return push;
	push.x = (Real)(theStickAt.x - centre.x) / radius;
	push.y = (Real)(theStickAt.y - centre.y) / radius;
	const Real length = sqrtf( push.x * push.x + push.y * push.y );
	if (length <= STICK_DEAD)
	{
		push.x = push.y = 0.0f;
		return push;
	}
	// past the dead zone the push starts again from nothing and ends at the rim
	const Real scale = min( 1.0f, (length - STICK_DEAD) / (1.0f - STICK_DEAD) ) / length;
	push.x *= scale;
	push.y *= scale;
	return push;
}

void TouchControls_draw( void )
{
	if (!controlsLive())
		return;
	keepDesktopBarAway();
	if (thePowersOpen && !ThePlayerList->getLocalPlayer()->hasAnyShortcutSpecialPower())
		thePowersOpen = FALSE;
	readCommandBar();

	Player *player = ThePlayerList->getLocalPlayer();
	if (theBigMapOpen)
		drawBigMap( player );
	else
	{
		drawCrosshair();
		drawSelectCircle();
		drawTopHud( player );
		drawStick();
	}
	if (!thePowersOpen)
		drawTopRight();
	if (gridOpen())
		drawGrid();
	if (!theBigMapOpen)
		drawContextMark( scanStrike() );
	drawArc();
	drawContextRadial();
}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition TouchControlsTranslator::translateGameMessage( const GameMessage *msg )
{
	if (!TouchControls_enabled())
		return KEEP_MESSAGE;

	switch (msg->getType())
	{
		case GameMessage::MSG_FRAME_TICK:
		{
			// orders queued while no match was live (a finger as the match ended) go with the queue
			const Int count = theOrderCount;
			theOrderCount = 0;
			if (controlsLive())
			{
				for (Int i = 0; i < count; ++i)
					giveOrder( theOrders[ i ] );
				if (theGestureOn)
					followGesture();
			}
			return KEEP_MESSAGE;
		}

		// while a building is placed it goes down only at the crosshair (placeAtCrosshair): a tap on
		// the map neither places it nor selects
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			if (isCrosshairPress( at ))
				return KEEP_MESSAGE;
			const Bool taken = TouchControls_pointerDown( TOUCH_POINTER_MOUSE, at.x, at.y );
			return taken || TheInGameUI->getPendingPlaceType() != NULL ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_MOUSE_POSITION:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
		{
			// a pointer a control or a gesture holds is theirs, not the map's: no hover, no drag box
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL;
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			TouchControls_pointerMove( TOUCH_POINTER_MOUSE, at.x, at.y );
			return held || TheInGameUI->getPendingPlaceType() != NULL ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			if (isCrosshairPress( at ))
				return KEEP_MESSAGE;
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL;
			TouchControls_pointerUp( TOUCH_POINTER_MOUSE, at.x, at.y );
			return held || TheInGameUI->getPendingPlaceType() != NULL ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		default:
			return KEEP_MESSAGE;
	}
}
