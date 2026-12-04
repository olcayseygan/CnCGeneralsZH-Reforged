/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.cpp: see TouchControls.h.  Every piece looks for its art by name first (the Touch*
// mapped images) and falls back to lines and filled strips, so a missing piece leaves the layout
// working.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ActionManager.h"
#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/SpecialPower.h"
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
	 crosshair; the finger's direction from the key picks one, so a thumb that knows the fan never looks.
	 A category's items open as a second level further out, turned toward the thumb. */
const Real RADIAL_RING = 132.0f;				///< level one: from the key's centre to each item's
const Real RADIAL_STEP_DEGREES = 32.0f;
const Real RADIAL_SECOND_RING = 236.0f;	///< level two at its widest, from the same centre
const Real RADIAL_SECOND_SMALLEST = 200.0f;	///< and at its narrowest, clear of level one's items
const Real RADIAL_SECOND_SHRINK = 2.0f;	///< level two's radius tried in steps of this
const Real RADIAL_ITEM_RADIUS = 32.0f;
const Real RADIAL_ITEM_GAP = 2.0f;			///< between two neighbouring level two items at any radius
const Real RADIAL_CLEARANCE = 4.0f;			///< between a level two item and a key or a level one item
const Real RADIAL_CANCEL = 48.0f;				///< a finger let go nearer the key than this picks nothing
const Real RADIAL_CAMEO = 45.0f;				///< a unit's picture inside its item
const Real RADIAL_CAMEO_HOLE = RADIAL_ITEM_RADIUS - 9.0f;	///< the round window TouchFanFrame shows the picture through
const Real RADIAL_OPEN_REACH = 0.75f;		///< of level one's radius: a finger this far out on a category opens its second level
const Real RADIAL_TOP = 6.0f;						///< no item nearer the screen's top than this
const Real RADIAL_NAME_GAP = 10.0f;			///< from an item's rim to its name
const Real RADIAL_INWARD_NAME = 30.0f;	///< level one's names, inside the ring while level two is open
const Real TITLE_HEIGHT = 40.0f;				///< TouchFanTitle, hanging from the screen's top
const Real TITLE_PAD = 24.0f;
const Real TITLE_DP = 14.0f;
const Real NAMEPLATE_DROP = 28.0f;			///< a ring key's name, this far under its centre
const Real NAMEPLATE_PAD = 10.0f;
const Real NAMEPLATE_HALF_HEIGHT = 11.0f;
const UnsignedInt RADIAL_OPEN_MS = 300;	///< a finger resting on a category this long opens it too
const UnsignedInt RADIAL_MORE_MS = 400;	///< and on More this long turns the page
const UnsignedInt REPEAT_MS = 250;			///< a unit held in a fan: one queued this long after the finger came, one more each time again
const Real WEDGE_INNER = RADIAL_CANCEL / (RADIAL_RING + RADIAL_ITEM_RADIUS + 6.0f);	///< TouchFanWedge's hole, of its radius
const Real WEDGE_BEYOND = 6.0f;					///< the lit wedge reaches this far past its item
const UnsignedInt FADED_ALPHA = 72;			///< the keys under an open fan
const UnsignedInt FADED_LEVEL_ALPHA = 145;	///< level one's items while level two is open
enum { RADIAL_MOST = 6 };							///< items on a level; past this five and a More slice

/* The thumb's reach, as the mockups measure it (experiments/android-touch-mockups/README.md): its
	 pivot just outside the screen's bottom right corner, every fan item inside 80 mm of it. */
const Real DP_PER_MM = 6.3f;
const Real THUMB_PIVOT_RIGHT_MM = 6.0f, THUMB_PIVOT_FOOT_MM = 4.0f;
const Real THUMB_REACH_MM = 80.0f;

const UnsignedInt SENT_FORGET_MS = 2000;	///< an aircraft sent this recently is not offered again, while the order is on its way
const UnsignedInt CLAIM_FORGET_MS = 3000;	///< an infantry sent to capture is not offered again until the logic shows it walking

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
	GLYPH_REPAIR, GLYPH_PRODUCE, GLYPH_BUILD, GLYPH_STRIKE, GLYPH_CONTEXT, GLYPH_CAPTURE, GLYPH_TEAM, GLYPH_UPGRADE,
	GLYPH_UNITS, GLYPH_INFANTRY, GLYPH_BASE, GLYPH_DEFENCE, GLYPH_SUPPORT, GLYPH_MORE, GLYPH_COUNT
};
const char *const theIcons[ GLYPH_COUNT ] =
{
	"TouchIconAttack", "TouchIconSelectArmy", "TouchIconRally", "TouchIconSelect", "TouchIconMove", "TouchIconStop",
	"TouchIconSell", "TouchIconPowers", "TouchIconOptions", "TouchIconClose", "TouchIconRepair", "TouchIconProduce",
	"TouchIconBuild", "TouchIconAirStrike", "TouchIconContext", "TouchIconCapture", "TouchIconTeam", "TouchIconUpgrade",
	"TouchIconUnits", "TouchIconInfantry", "TouchIconBase", "TouchIconDefence", "TouchIconSupport", "TouchIconMore",
};

/// what a fan's item does when the finger lets go on it
enum Job
{
	JOB_OPEN,					///< a category: its items open as the fan's second level
	JOB_MORE,					///< the slice past five: the rest of the level in the same places
	JOB_ATTACK,				///< the selection attacks the target, a right click's order
	JOB_STRIKE,				///< one aircraft of `thing`'s kind, the nearest ready one
	JOB_CAPTURE,			///< one infantry of `thing`'s kind, the nearest able one
	JOB_QUEUE_UNIT,		///< one `thing` queued, in `object` or in a factory the logic picks
	JOB_QUEUE_UPGRADE,	///< `button`'s upgrade researched in `object`
	JOB_REPAIR,				///< `object` repaired by a builder the logic picks
	JOB_SELL,					///< `object` sold
	JOB_EVACUATE,			///< `object` lets out what it holds
	JOB_RALLY,				///< the factories of kind `category` (any with -1) rally on the crosshair
	JOB_PLACE,				///< `button`'s structure stands on the crosshair as a ghost
	JOB_POWER,				///< the general's power on the tray's place `category`
	JOB_GARRISON,			///< `category` infantry of `thing`'s kind (any when NULL, as many as fit when 0) into `object`
	JOB_TEAM,					///< team `category` selected
	JOB_TEAM_NEW			///< the selection made the first free team
};

struct Item
{
	Job job;
	Int category;
	const ThingTemplate *thing;
	const CommandButton *button;
	ObjectID object;
	Int badge;								///< the count on its corner, -1 for none
	Int cost;									///< what it costs, 0 for nothing
	Real progress;						///< of what it makes now, 0 to 1, -1 when it makes nothing
	Bool usable;
	const Image *picture;			///< a cameo, else the glyph
	Glyph glyph;
	UnicodeString name;
};

const Image *imageNamed( const AsciiString &name )
{
	return TheMappedImageCollection != NULL ? TheMappedImageCollection->findImageByName( name ) : NULL;
}

UnicodeString word( const char *key )
{
	return TheGameText->fetch( key );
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
struct Order { Control control; Real radius; Bool tap; ICoord2D at; Int slot; const CommandButton *button; Item item; };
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
	TEXT_RADIAL_NAME = TEXT_BADGE + MAX_COMMANDS_PER_SET,		///< level one's, then level two's
	TEXT_RADIAL_BADGE = TEXT_RADIAL_NAME + 2 * RADIAL_MOST,
	TEXT_TITLE = TEXT_RADIAL_BADGE + 2 * RADIAL_MOST,
	TEXT_COUNT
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
// BAĞLAM: what the crosshair is on decides what the key offers.  Over an enemy, aircraft of yours
// sent at it one at a time without selecting them; over a building to take, the nearest infantry
// that can; over your own building, its units, upgrades, repair and sale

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

/* Who is on the way to take a building: an infantry sent is claimed until the logic shows it walking
	 there (Object::getCaptureTarget), it dies or CLAIM_FORGET_MS pass, so two derricks side by side get
	 two infantry and a second tap does not send the same one again. */
struct Claim { ObjectID unit; ObjectID building; UnsignedInt at; };
enum { CLAIM_MOST = 16 };
Claim theClaims[ CLAIM_MOST ];
Int theClaimCount = 0;

void forgetClaims( void )
{
	const UnsignedInt now = Clock_Milliseconds();
	for (Int i = 0; i < theClaimCount; )
	{
		const Object *unit = TheGameLogic->findObjectByID( theClaims[ i ].unit );
		ObjectID taking = INVALID_ID;
		const Bool walking = unit != NULL && unit->getCaptureTarget( &taking );
		if (now - theClaims[ i ].at > CLAIM_FORGET_MS || unit == NULL || unit->isEffectivelyDead() || walking)
			theClaims[ i ] = theClaims[ --theClaimCount ];
		else
			++i;
	}
}

Bool unitClaimed( ObjectID unit )
{
	for (Int i = 0; i < theClaimCount; ++i)
		if (theClaims[ i ].unit == unit)
			return TRUE;
	return FALSE;
}

void claim( ObjectID unit, ObjectID building )
{
	if (theClaimCount < CLAIM_MOST)
	{
		const Claim made = { unit, building, Clock_Milliseconds() };
		theClaims[ theClaimCount++ ] = made;
	}
}

/// what the crosshair is on, for BAĞLAM
enum Aim { AIM_NONE, AIM_ENEMY, AIM_CAPTURE, AIM_OWN };
struct Target { Object *obj; Aim aim; };

/* What is under the crosshair as the mouse's hover finds it: drawn there, and for anything not yours
	 seen now, so nothing here knows more than the screen shows. */
Target targetUnderCrosshair( void )
{
	Target target = { NULL, AIM_NONE };
	const ICoord2D centre = crosshair();
	Drawable *draw = TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE );
	Object *obj = draw != NULL ? draw->getObject() : NULL;
	if (obj == NULL || obj->isEffectivelyDead())
		return target;
	const Player *local = ThePlayerList->getLocalPlayer();
	if (obj->isLocallyControlled())
	{
		if (obj->isKindOf( KINDOF_STRUCTURE ) && !obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !obj->testStatus( OBJECT_STATUS_SOLD ))
		{
			target.obj = obj;
			target.aim = AIM_OWN;
		}
		return target;
	}
	const ObjectShroudStatus seen = obj->getShroudedStatus( local->getPlayerIndex() );
	if (seen != OBJECTSHROUD_CLEAR && seen != OBJECTSHROUD_PARTIAL_CLEAR)
		return target;
	const Relationship relation = local->getRelationship( obj->getTeam() );
	if (relation == ENEMIES)
		target.aim = AIM_ENEMY;
	else if (relation != ALLIES && obj->isKindOf( KINDOF_STRUCTURE ) && obj->isKindOf( KINDOF_CAPTURABLE ))
		target.aim = AIM_CAPTURE;
	target.obj = target.aim != AIM_NONE ? obj : NULL;
	return target;
}

/// one kind of unit able to act on the target: the generals' copies of a type count as the type
struct Kind { const ThingTemplate *type; Int ready; ObjectID nearest; Real nearestDistance; };
enum { KINDS_MOST = 16 };
struct Kinds { const Object *target; Kind kinds[ KINDS_MOST ]; Int count; };

Real distanceSquared( const Object *a, const Object *b )
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return dx * dx + dy * dy;
}

/// `unit` counted under its kind, the nearest to the target remembered, the smaller ID on a tie
void countKind( Kinds &kinds, const Object *unit )
{
	Kind *kind = NULL;
	for (Int i = 0; i < kinds.count && kind == NULL; ++i)
		if (kinds.kinds[ i ].type->isEquivalentTo( unit->getTemplate() ))
			kind = &kinds.kinds[ i ];
	if (kind == NULL)
	{
		if (kinds.count >= KINDS_MOST)
			return;
		kind = &kinds.kinds[ kinds.count++ ];
		kind->type = unit->getTemplate();
		kind->ready = 0;
		kind->nearest = INVALID_ID;
		kind->nearestDistance = 0.0f;
	}
	++kind->ready;
	const Real distance = distanceSquared( unit, kinds.target );
	if (kind->nearest == INVALID_ID || distance < kind->nearestDistance || (distance == kind->nearestDistance && unit->getID() < kind->nearest))
	{
		kind->nearest = unit->getID();
		kind->nearestDistance = distance;
	}
}

/// the kind of `type` in the list, NULL when none of it is ready
const Kind *kindOf( const Kinds &kinds, const ThingTemplate *type )
{
	for (Int i = 0; i < kinds.count; ++i)
		if (kinds.kinds[ i ].type == type)
			return &kinds.kinds[ i ];
	return NULL;
}

/// a tap's choice: the kind with the most ready
const Kind *mostReady( const Kinds &kinds )
{
	const Kind *best = NULL;
	for (Int i = 0; i < kinds.count; ++i)
		if (best == NULL || kinds.kinds[ i ].ready > best->ready)
			best = &kinds.kinds[ i ];
	return best;
}

/// the nearest of every kind, for a tap that sends one whatever it is
const Kind *nearestOfAll( const Kinds &kinds )
{
	const Kind *best = NULL;
	for (Int i = 0; i < kinds.count; ++i)
		if (best == NULL || kinds.kinds[ i ].nearestDistance < best->nearestDistance
			|| (kinds.kinds[ i ].nearestDistance == best->nearestDistance && kinds.kinds[ i ].nearest < best->nearest))
			best = &kinds.kinds[ i ];
	return best;
}

/* An aircraft of yours counts when it is idle (parked, or in the air with nothing to do), armed, not
	 a spawner's drone, not just sent, and its weapons can reach this target (an Aurora cannot hit what
	 flies). */
void countReadyAircraft( Object *obj, void *userData )
{
	Kinds *kinds = (Kinds *)userData;
	if (!obj->isKindOf( KINDOF_AIRCRAFT ) || !obj->isSelectable() || obj->isEffectivelyDead() || obj->getSlavedUpdateInterface() != NULL)
		return;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == NULL || !ai->isIdle() || !obj->isAbleToAttack() || obj->isOutOfAmmo() || wasSent( obj->getID() ))
		return;
	if (obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, kinds->target, CMD_FROM_PLAYER ) == ATTACKRESULT_NOT_POSSIBLE)
		return;
	countKind( *kinds, obj );
}

Kinds readyAircraft( const Object *target )
{
	Kinds kinds;
	kinds.target = target;
	kinds.count = 0;
	ThePlayerList->getLocalPlayer()->iterateObjects( countReadyAircraft, &kinds );
	return kinds;
}

/// the capture button on `unit`'s command bar, the one a right click on the building presses (CommandXlat)
const CommandButton *captureButton( const Object *unit )
{
	const CommandSet *set = TheControlBar->findCommandSet( unit->getCommandSetString() );
	if (set == NULL)
		return NULL;
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton( i );
		if (button == NULL || button->getCommandType() != GUI_COMMAND_SPECIAL_POWER || button->getSpecialPowerTemplate() == NULL)
			continue;
		const SpecialPowerType type = button->getSpecialPowerTemplate()->getSpecialPowerType();
		if (type == SPECIAL_INFANTRY_CAPTURE_BUILDING || type == SPECIAL_BLACKLOTUS_CAPTURE_BUILDING)
			return button;
	}
	return NULL;
}

/* An infantry of yours counts when it stands free (in nothing), takes no other building, is not
	 already sent, its capture button is lit (the barracks' upgrade bought) and the game's own test says
	 it can take this one. */
void countCapturers( Object *obj, void *userData )
{
	Kinds *kinds = (Kinds *)userData;
	if (!obj->isKindOf( KINDOF_INFANTRY ) || !obj->isSelectable() || obj->isEffectivelyDead() || obj->getContainedBy() != NULL)
		return;
	ObjectID taking = INVALID_ID;
	if (obj->getCaptureTarget( &taking ) || unitClaimed( obj->getID() ))
		return;
	const CommandButton *button = captureButton( obj );
	if (button == NULL || TheControlBar->getButtonAvailability( button, obj ) != COMMAND_AVAILABLE)
		return;
	if (!TheActionManager->canCaptureBuilding( obj, kinds->target, CMD_FROM_PLAYER ))
		return;
	countKind( *kinds, obj );
}

/// whether one of yours already walks to take `building`, or was just sent to
struct Taker { ObjectID building; Bool found; };

void findTaker( Object *obj, void *userData )
{
	Taker *taker = (Taker *)userData;
	ObjectID taking = INVALID_ID;
	if (!taker->found && !obj->isEffectivelyDead() && obj->getCaptureTarget( &taking ) && taking == taker->building)
		taker->found = TRUE;
}

Bool beingTaken( const Object *building )
{
	for (Int i = 0; i < theClaimCount; ++i)
		if (theClaims[ i ].building == building->getID())
			return TRUE;
	Taker taker = { building->getID(), FALSE };
	ThePlayerList->getLocalPlayer()->iterateObjects( findTaker, &taker );
	return taker.found;
}

/// infantry able to take `building` now, none while one is already on its way
Kinds readyCapturers( const Object *building )
{
	Kinds kinds;
	kinds.target = building;
	kinds.count = 0;
	forgetClaims();
	if (building->isKindOf( KINDOF_STRUCTURE ) && !beingTaken( building ))
		ThePlayerList->getLocalPlayer()->iterateObjects( countCapturers, &kinds );
	return kinds;
}

/// the capture order a right click on the building gives, sent for that one infantry, selected or not
void sendCapturer( const Object *building, ObjectID unit )
{
	Object *obj = TheGameLogic->findObjectByID( unit );
	const CommandButton *button = obj != NULL ? captureButton( obj ) : NULL;
	if (button == NULL)
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT );
	msg->appendIntegerArgument( button->getSpecialPowerTemplate()->getID() );
	msg->appendObjectIDArgument( building->getID() );
	msg->appendIntegerArgument( button->getOptions() );
	msg->appendObjectIDArgument( unit );
	claim( unit, building->getID() );
	if (obj->getDrawable() != NULL)
	{
		DrawableList one;
		one.push_back( obj->getDrawable() );
		PickAndPlayInfo info;
		info.m_drawTarget = building->getDrawable();
		info.m_specialPowerType = button->getSpecialPowerTemplate()->getSpecialPowerType();
		pickAndPlayUnitVoiceResponse( &one, GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT, &info );
	}
}

/// `kind` NULL: the nearest infantry of any kind.  Read again on the tick, so who goes is who can then
void giveCapture( const ThingTemplate *kind )
{
	const Target target = targetUnderCrosshair();
	if (target.obj == NULL || (target.aim != AIM_CAPTURE && target.aim != AIM_ENEMY))
		return;
	const Kinds kinds = readyCapturers( target.obj );
	const Kind *chosen = kind != NULL ? kindOf( kinds, kind ) : nearestOfAll( kinds );
	if (chosen != NULL)
		sendCapturer( target.obj, chosen->nearest );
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

Bool selectionCanAttack( const Object *target )
{
	return TheInGameUI->getSelectCount() > 0
		&& TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_ATTACK_OBJECT, target, InGameUI::SELECTION_ANY );
}

/// the selection's attack on the enemy under the crosshair, a right click's order
void giveAttack( void )
{
	const Target target = targetUnderCrosshair();
	if (target.aim != AIM_ENEMY || !selectionCanAttack( target.obj ))
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_ATTACK_OBJECT );
	msg->appendObjectIDArgument( target.obj->getID() );
	pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_ATTACK_OBJECT );
}

/* One aircraft of `kind` at the enemy under the crosshair, NULL the kind with the most ready.  Read
	 again on the tick, so what goes is what is ready then. */
void giveStrike( const ThingTemplate *kind )
{
	const Target target = targetUnderCrosshair();
	if (target.aim != AIM_ENEMY)
		return;
	const Kinds kinds = readyAircraft( target.obj );
	const Kind *chosen = kind != NULL ? kindOf( kinds, kind ) : mostReady( kinds );
	if (chosen != NULL)
		sendAircraft( target.obj, chosen->nearest );
}

//-------------------------------------------------------------------------------------------------
// the fans' items

enum { FAN_MOST = 48 };
struct Fan { Item items[ FAN_MOST ]; Int count; };

Item &addItem( Fan &fan, Job job, const UnicodeString &name, Glyph glyph, const Image *picture = NULL )
{
	Item &item = fan.items[ fan.count < FAN_MOST ? fan.count++ : FAN_MOST - 1 ];
	item.job = job;
	item.category = 0;
	item.thing = NULL;
	item.button = NULL;
	item.object = INVALID_ID;
	item.badge = -1;
	item.cost = 0;
	item.progress = -1.0f;
	item.usable = TRUE;
	item.picture = picture;
	item.glyph = glyph;
	item.name = name;
	return item;
}

/// one item for each kind, its cameo, its name and how many are ready
void addKinds( Fan &fan, Job job, const Kinds &kinds, Glyph glyph )
{
	for (Int i = 0; i < kinds.count; ++i)
	{
		const Kind &kind = kinds.kinds[ i ];
		Item &item = addItem( fan, job, kind.type->getDisplayName(), glyph, kind.type->getButtonImage() );
		item.thing = kind.type;
		item.object = kind.nearest;
		item.badge = kind.ready;
	}
}

/* BAĞLAM's items for what the crosshair is on.  Over an enemy the selection's attack, each kind of
	 aircraft ready for it and, at a building, each kind of infantry that can take it; over a building
	 to take, the infantry. */
void fillContext( const Target &target, Fan &fan )
{
	switch (target.aim)
	{
		case AIM_ENEMY:
			if (selectionCanAttack( target.obj ))
				addItem( fan, JOB_ATTACK, word( "GUI:TouchStrikeSelected" ), GLYPH_ATTACK );
			addKinds( fan, JOB_STRIKE, readyAircraft( target.obj ), GLYPH_STRIKE );
			addKinds( fan, JOB_CAPTURE, readyCapturers( target.obj ), GLYPH_CAPTURE );
			break;
		case AIM_CAPTURE:
			addKinds( fan, JOB_CAPTURE, readyCapturers( target.obj ), GLYPH_CAPTURE );
			break;
		default:
			break;
	}
}

/// the items of `key`'s fan: level one, or with `category` the items under that level one item
Fan fanOf( Control key, const Item *category )
{
	Fan fan;
	fan.count = 0;
	if (key == CONTROL_CONTEXT && category == NULL)
		fillContext( targetUnderCrosshair(), fan );
	return fan;
}

//-------------------------------------------------------------------------------------------------
// the fans' places: level one round the key towards the crosshair, level two further out

ICoord2D keyCentre( Control control )
{
	ICoord2D centre;
	Int radius;
	spotOf( control, centre, radius );
	return centre;
}

/// the thumb's pivot, outside the screen's bottom right corner
ICoord2D thumbPivot( void )
{
	ICoord2D pivot = { (Int)TheDisplay->getWidth() + px( THUMB_PIVOT_RIGHT_MM * DP_PER_MM ),
		(Int)TheDisplay->getHeight() + px( THUMB_PIVOT_FOOT_MM * DP_PER_MM ) };
	return pivot;
}

Real distanceBetween( const ICoord2D &a, const ICoord2D &b )
{
	const Real dx = (Real)(a.x - b.x), dy = (Real)(a.y - b.y);
	return sqrtf( dx * dx + dy * dy );
}

Real directionTo( const ICoord2D &from, const ICoord2D &to )
{
	return atan2f( (Real)(to.y - from.y), (Real)(to.x - from.x) );
}

/// how far `angle` is from `from`, -PI to PI
Real turnBetween( Real from, Real angle )
{
	Real turn = fmodf( angle - from, 2.0f * PI );
	if (turn > PI)
		turn -= 2.0f * PI;
	if (turn < -PI)
		turn += 2.0f * PI;
	return turn;
}

/// a level's items in pixels: their centres round `origin` and each one's direction from it
struct Ring { Int count; ICoord2D origin; Real radius; ICoord2D centre[ RADIAL_MOST ]; Real angle[ RADIAL_MOST ]; };

Ring layRing( const ICoord2D &origin, Real radius, Real axis, Real step, Int count )
{
	Ring ring;
	ring.count = min( count, (Int)RADIAL_MOST );
	ring.origin = origin;
	ring.radius = radius;
	for (Int i = 0; i < ring.count; ++i)
	{
		ring.angle[ i ] = axis + (i - (ring.count - 1) * 0.5f) * step;
		ring.centre[ i ].x = origin.x + REAL_TO_INT( radius * cosf( ring.angle[ i ] ) );
		ring.centre[ i ].y = origin.y + REAL_TO_INT( radius * sinf( ring.angle[ i ] ) );
	}
	return ring;
}

Bool ringOnScreen( const Ring &ring )
{
	const Int item = px( RADIAL_ITEM_RADIUS );
	for (Int i = 0; i < ring.count; ++i)
	{
		const ICoord2D &at = ring.centre[ i ];
		if (at.x < px( SAFE_SIDE ) + item || at.x > (Int)TheDisplay->getWidth() - px( SAFE_SIDE ) - item
			|| at.y < px( RADIAL_TOP ) + item || at.y > (Int)TheDisplay->getHeight() - px( SAFE_FOOT ) - item)
			return FALSE;
	}
	return TRUE;
}

/// level one: centred on the way to the crosshair, turned the least either way that keeps it on the screen
Ring ringOne( Control key, Int count )
{
	const ICoord2D origin = keyCentre( key );
	const Real axis = directionTo( origin, crosshair() );
	const Real step = RADIAL_STEP_DEGREES * PI / 180.0f;
	const Real degree = PI / 180.0f;
	enum { MOST_TURN = 180 };
	for (Int turn = 0; turn <= MOST_TURN; ++turn)
		for (Int side = 1; side >= -1; side -= 2)
		{
			const Ring ring = layRing( origin, RADIAL_RING * dpPixels(), axis + side * turn * degree, step, count );
			if (ringOnScreen( ring ))
				return ring;
		}
	return layRing( origin, RADIAL_RING * dpPixels(), axis, step, count );
}

/// no level two item over the held key, the main key or a level one item, which stay live under it
Bool ringClear( const Ring &ring, Control key, const Ring &one )
{
	const Real item = RADIAL_ITEM_RADIUS * dpPixels(), gap = RADIAL_CLEARANCE * dpPixels();
	const ICoord2D held = keyCentre( key ), main = keyCentre( CONTROL_MAIN );
	for (Int i = 0; i < ring.count; ++i)
	{
		if (distanceBetween( ring.centre[ i ], held ) < KEY_RADIUS * dpPixels() + item + gap
			|| distanceBetween( ring.centre[ i ], main ) < MAIN_RADIUS * dpPixels() + item + gap)
			return FALSE;
		for (Int j = 0; j < one.count; ++j)
			if (distanceBetween( ring.centre[ i ], one.centre[ j ] ) < 2.0f * item + gap)
				return FALSE;
	}
	return TRUE;
}

Real farthestFromThumb( const Ring &ring )
{
	const ICoord2D pivot = thumbPivot();
	Real farthest = 0.0f;
	for (Int i = 0; i < ring.count; ++i)
		farthest = max( farthest, distanceBetween( ring.centre[ i ], pivot ) );
	return farthest;
}

/* Level two, round the same centre as level one: its axis starts on the opened item's direction and
	 turns toward the thumb's pivot a degree at a time until every item is on the screen, clear of the
	 live keys and items, and inside the thumb's reach.  Where no turn gets there the radius shrinks
	 (the owner's choice over covering keys), its items staying apart; where none does either, the
	 placement whose farthest item is nearest the thumb.  Computed per fan and kept while it stays the same. */
Ring ringTwo( Control key, const Ring &one, Int opened, Int count )
{
	static Ring kept;
	static Control keptKey = CONTROL_NONE;
	static Int keptOpened = -1, keptCount = 0, keptLevelOne = 0, keptWidth = 0;
	const Int width = (Int)TheDisplay->getWidth();
	if (key == keptKey && opened == keptOpened && count == keptCount && one.count == keptLevelOne && width == keptWidth)
		return kept;

	const ICoord2D origin = keyCentre( key );
	const Real reach = px( THUMB_REACH_MM * DP_PER_MM );
	const Real axis = one.angle[ opened ];
	const Real side = turnBetween( axis, directionTo( origin, thumbPivot() ) ) < 0.0f ? -1.0f : 1.0f;
	const Real degree = PI / 180.0f;
	enum { MOST_TURN = 180 };
	Ring best = layRing( origin, RADIAL_SECOND_RING * dpPixels(), axis, 2.0f * asinf( 0.5f ), count );
	Real bestFarthest = -1.0f;
	Bool fits = FALSE;
	for (Real radius = RADIAL_SECOND_RING; radius >= RADIAL_SECOND_SMALLEST && !fits; radius -= RADIAL_SECOND_SHRINK)
	{
		const Real step = 2.0f * asinf( min( 1.0f, (RADIAL_ITEM_RADIUS + RADIAL_ITEM_GAP * 0.5f) / radius ) );
		for (Int turn = 0; turn <= MOST_TURN && !fits; ++turn)
		{
			const Ring ring = layRing( origin, radius * dpPixels(), axis + side * turn * degree, step, count );
			if (!ringOnScreen( ring ) || !ringClear( ring, key, one ))
				continue;
			const Real farthest = farthestFromThumb( ring );
			fits = farthest <= reach;
			if (fits || bestFarthest < 0.0f || farthest < bestFarthest)
			{
				best = ring;
				bestFarthest = farthest;
			}
		}
	}
	kept = best;
	keptKey = key;
	keptOpened = opened;
	keptCount = count;
	keptLevelOne = one.count;
	keptWidth = width;
	return kept;
}

/// the item of `ring` the finger's direction from `apex` points at, -1 when it points nowhere near one
Int pointedAt( const Ring &ring, const ICoord2D &apex, const ICoord2D &finger, Bool anywhere )
{
	if (ring.count <= 0 || distanceBetween( finger, apex ) < RADIAL_CANCEL * dpPixels())
		return -1;
	const Real pointing = directionTo( apex, finger );
	Int best = -1;
	Real bestOff = 0.0f;
	for (Int i = 0; i < ring.count; ++i)
	{
		const Real off = fabsf( turnBetween( directionTo( apex, ring.centre[ i ] ), pointing ) );
		if (best < 0 || off < bestOff)
		{
			best = i;
			bestOff = off;
		}
	}
	if (anywhere)
		return best;
	// beside the level's ends only as far as half the gap to the next item
	Real halfGap = PI / 6.0f;
	const Real here = directionTo( apex, ring.centre[ best ] );
	if (best > 0)
		halfGap = fabsf( turnBetween( here, directionTo( apex, ring.centre[ best - 1 ] ) ) ) * 0.5f;
	if (best + 1 < ring.count)
		halfGap = max( halfGap * (best > 0 ? 1.0f : 0.0f), fabsf( turnBetween( here, directionTo( apex, ring.centre[ best + 1 ] ) ) ) * 0.5f );
	return bestOff <= halfGap ? best : -1;
}

//-------------------------------------------------------------------------------------------------
// the open fan

/* The fan open on a key: what each level shows (a page of five and More when there are more than
	 six), which level one item's second level is open, and what the finger points at. */
struct FanState
{
	Control key;							///< CONTROL_NONE while no fan is open
	Bool sticky;							///< a tap left it open: the next tap on an item picks it
	Int page[ 2 ];						///< the first item each level shows
	Int opened;								///< level one's place whose second level is open, -1 for none
	Int litLevel, litPlace;		///< what the finger points at: level 0 or 1 and its place, -1 for nothing
	UnsignedInt litSince;
	Int repeats;							///< units queued since the finger came onto the lit one
};
FanState theFan = { CONTROL_NONE, FALSE, { 0, 0 }, -1, -1, -1, 0, 0 };

void openFan( Control key, Bool sticky )
{
	theFan.key = key;
	theFan.sticky = sticky;
	theFan.page[ 0 ] = theFan.page[ 1 ] = 0;
	theFan.opened = -1;
	theFan.litLevel = theFan.litPlace = -1;
	theFan.litSince = Clock_Milliseconds();
	theFan.repeats = 0;
}

void closeFan( void )
{
	theFan.key = CONTROL_NONE;
	theFan.sticky = FALSE;
}

/// a level as it shows: from its page, five and More when the rest does not fit in six
Fan levelShown( const Fan &all, Int page )
{
	Fan shown;
	shown.count = 0;
	const Bool paged = all.count > RADIAL_MOST;
	const Int first = paged ? min( page, all.count - 1 ) : 0;
	const Int room = paged ? RADIAL_MOST - 1 : RADIAL_MOST;
	for (Int i = first; i < all.count && shown.count < room; ++i)
		shown.items[ shown.count++ ] = all.items[ i ];
	if (paged)
		addItem( shown, JOB_MORE, word( "GUI:TouchMore" ), GLYPH_MORE );
	return shown;
}

/// the page after `page`, back to the first after the last
Int nextPage( const Fan &all, Int page )
{
	const Int next = page + RADIAL_MOST - 1;
	return next < all.count ? next : 0;
}

/// the open fan's two levels as they show and where they stand; `two` empty while no second level is open
struct FanView { Fan all[ 2 ]; Fan shown[ 2 ]; Ring ring[ 2 ]; };

FanView viewFan( void )
{
	FanView view;
	view.all[ 0 ] = fanOf( theFan.key, NULL );
	view.shown[ 0 ] = levelShown( view.all[ 0 ], theFan.page[ 0 ] );
	view.ring[ 0 ] = ringOne( theFan.key, view.shown[ 0 ].count );
	view.all[ 1 ].count = view.shown[ 1 ].count = view.ring[ 1 ].count = 0;
	if (theFan.opened >= view.shown[ 0 ].count || (theFan.opened >= 0 && view.shown[ 0 ].items[ theFan.opened ].job != JOB_OPEN))
		theFan.opened = -1;
	if (theFan.opened >= 0)
	{
		view.all[ 1 ] = fanOf( theFan.key, &view.shown[ 0 ].items[ theFan.opened ] );
		view.shown[ 1 ] = levelShown( view.all[ 1 ], theFan.page[ 1 ] );
		view.ring[ 1 ] = ringTwo( theFan.key, view.ring[ 0 ], theFan.opened, view.shown[ 1 ].count );
	}
	return view;
}

/// what the finger points at, or NULL
const Item *litItem( const FanView &view )
{
	if (theFan.litLevel < 0 || theFan.litPlace < 0 || theFan.litPlace >= view.shown[ theFan.litLevel ].count)
		return NULL;
	return &view.shown[ theFan.litLevel ].items[ theFan.litPlace ];
}

void light( Int level, Int place, UnsignedInt now )
{
	if (level == theFan.litLevel && place == theFan.litPlace)
		return;
	theFan.litLevel = level;
	theFan.litPlace = place;
	theFan.litSince = now;
	theFan.repeats = 0;
}

/* The finger held on the open fan at `finger`.  Level two picks by the finger's direction from the
	 opened item while it points into level two; otherwise level one by its direction from the key.  A
	 category opens as the finger reaches it, or rests on it (not in ÜRET, where resting means a unit);
	 More turns its level's page when the finger rests on it. */
void followFinger( const ICoord2D &finger, UnsignedInt now )
{
	FanView view = viewFan();
	if (view.shown[ 0 ].count == 0)
	{
		light( -1, -1, now );
		return;
	}
	if (theFan.opened >= 0)
	{
		const Int place = pointedAt( view.ring[ 1 ], view.ring[ 0 ].centre[ theFan.opened ], finger, FALSE );
		if (place >= 0)
		{
			light( 1, place, now );
			if (view.shown[ 1 ].items[ place ].job == JOB_MORE && now - theFan.litSince >= RADIAL_MORE_MS)
			{
				theFan.page[ 1 ] = nextPage( view.all[ 1 ], theFan.page[ 1 ] );
				theFan.litSince = now;
			}
			return;
		}
	}
	const Int place = pointedAt( view.ring[ 0 ], view.ring[ 0 ].origin, finger, TRUE );
	light( 0, place, now );
	if (place < 0)
		return;
	const Item &item = view.shown[ 0 ].items[ place ];
	if (item.job == JOB_OPEN && theFan.opened != place)
	{
		const Bool reached = distanceBetween( finger, view.ring[ 0 ].origin ) >= RADIAL_OPEN_REACH * view.ring[ 0 ].radius;
		const Bool rested = theFan.key != CONTROL_PRODUCE && now - theFan.litSince >= RADIAL_OPEN_MS;
		if (reached || rested)
		{
			theFan.opened = place;
			theFan.page[ 1 ] = 0;
		}
	}
	else if (item.job == JOB_MORE && now - theFan.litSince >= RADIAL_MORE_MS)
	{
		theFan.page[ 0 ] = nextPage( view.all[ 0 ], theFan.page[ 0 ] );
		theFan.opened = -1;
		theFan.litSince = now;
	}
}

/// the item of the open fan a tap at (x, y) lands on: its level and place, FALSE for none
Bool tappedItem( const FanView &view, Int x, Int y, Int &level, Int &place )
{
	const ICoord2D at = { x, y };
	const Real reach = RADIAL_ITEM_RADIUS * dpPixels() * REACH;
	for (level = 1; level >= 0; --level)
		for (place = 0; place < view.ring[ level ].count; ++place)
			if (distanceBetween( at, view.ring[ level ].centre[ place ] ) <= reach)
				return TRUE;
	return FALSE;
}

Bool fanKey( Control control )
{
	return control == CONTROL_CONTEXT;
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
		case CONTROL_CONTEXT:	return fanOf( CONTROL_CONTEXT, NULL ).count > 0;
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
	const Item *item = NULL )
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
	if (item != NULL)
		order.item = *item;
}

/// a fan's item let go on: its job, done on the frame tick
void queueItem( const Item &item )
{
	queueOrder( theFan.key, 0.0f, FALSE, 0, 0, -1, NULL, &item );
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

/// a fan item's job
void doItem( const Item &item )
{
	switch (item.job)
	{
		case JOB_ATTACK:		giveAttack(); break;
		case JOB_STRIKE:		giveStrike( item.thing ); break;
		case JOB_CAPTURE:		giveCapture( item.thing ); break;
		default:						break;
	}
}

/* BAĞLAM tapped: the target's first job.  Over an enemy one aircraft of the kind with the most ready,
	 else the selection's attack, else the nearest infantry to take it; over a building to take, the
	 nearest infantry. */
void giveContextDefault( void )
{
	const Target target = targetUnderCrosshair();
	switch (target.aim)
	{
		case AIM_ENEMY:
			if (readyAircraft( target.obj ).count > 0)
				giveStrike( NULL );
			else if (selectionCanAttack( target.obj ))
				giveAttack();
			else
				giveCapture( NULL );
			return;
		case AIM_CAPTURE:
			giveCapture( NULL );
			return;
		default:
			return;
	}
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
			if (order.tap)
				giveContextDefault();
			else
				doItem( order.item );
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
// the fan's fingers

/// a fan key tapped rather than held: its default, or its fan left open for a second tap
void tapFanKey( Control key )
{
	if (key == CONTROL_CONTEXT && keyUsable( CONTROL_CONTEXT ))
		queueOrder( CONTROL_CONTEXT, 0.0f, TRUE );
}

/* The finger leaves a held fan key.  A tap is the key's default.  Off an open fan: the lit item's
	 job; a category or More stays open for a second tap; a unit already repeated adds none. */
void liftFan( const Grab &grab, Int x, Int y )
{
	if (!heldPastTap( &grab ))
	{
		closeFan();
		tapFanKey( grab.control );
		return;
	}
	const ICoord2D finger = { x, y };
	followFinger( finger, Clock_Milliseconds() );
	const FanView view = viewFan();
	const Item *lit = litItem( view );
	if (lit == NULL)
	{
		closeFan();
		return;
	}
	switch (lit->job)
	{
		case JOB_OPEN:
			theFan.opened = theFan.litPlace;
			theFan.sticky = TRUE;
			return;
		case JOB_MORE:
			theFan.page[ theFan.litLevel ] = nextPage( view.all[ theFan.litLevel ], theFan.page[ theFan.litLevel ] );
			if (theFan.litLevel == 0)
				theFan.opened = -1;
			theFan.sticky = TRUE;
			return;
		case JOB_QUEUE_UNIT:
			if (theFan.repeats == 0 && lit->usable)
				queueItem( *lit );
			break;
		default:
			if (lit->usable)
				queueItem( *lit );
			break;
	}
	closeFan();
}

/* A tap while a fan stands open: on an item it picks it (a category opens, More turns its page, a
	 unit queues one and the fan stays); anywhere else the fan closes, and only a tap on its own key is
	 the fan's. */
Bool tapOpenFan( Int x, Int y )
{
	const FanView view = viewFan();
	Int level = 0, place = 0;
	if (!tappedItem( view, x, y, level, place ))
	{
		const Bool ownKey = controlAt( x, y ) == theFan.key;
		closeFan();
		return ownKey;
	}
	const Item &item = view.shown[ level ].items[ place ];
	switch (item.job)
	{
		case JOB_OPEN:
			theFan.opened = place;
			theFan.page[ 1 ] = 0;
			return TRUE;
		case JOB_MORE:
			theFan.page[ level ] = nextPage( view.all[ level ], theFan.page[ level ] );
			if (level == 0)
				theFan.opened = -1;
			return TRUE;
		case JOB_QUEUE_UNIT:
			if (item.usable)
				queueItem( item );
			return TRUE;
		default:
			if (item.usable)
				queueItem( item );
			closeFan();
			return TRUE;
	}
}

/* Once a frame tick: a held fan follows its finger, so resting opens a category or turns a page, and
	 a unit held under it is queued every REPEAT_MS from the first; an open fan with nothing left closes. */
void followHeldFan( void )
{
	if (theFan.key == CONTROL_NONE)
		return;
	const UnsignedInt now = Clock_Milliseconds();
	if (theFan.sticky)
	{
		if (viewFan().shown[ 0 ].count == 0)
			closeFan();
		return;
	}
	const Grab *grab = grabOn( theFan.key );
	if (grab == NULL)
	{
		closeFan();
		return;
	}
	if (!heldPastTap( grab ))
		return;
	followFinger( grab->at, now );
	const FanView view = viewFan();
	const Item *lit = litItem( view );
	if (lit == NULL || lit->job != JOB_QUEUE_UNIT || !lit->usable)
		return;
	const Int due = (Int)((now - theFan.litSince) / REPEAT_MS);
	for (; theFan.repeats < due; ++theFan.repeats)
		doItem( *lit );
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

/// the keys' art drawn this faint while a fan is open over them; opaque otherwise
UnsignedInt theKeyAlpha = 255;

Color faded( UnsignedInt alpha )
{
	return GameMakeColor( 255, 255, 255, alpha );
}

/// a whole piece at its own size times `scale`, its centre on (cx, cy)
Bool drawCentred( const AsciiString &name, Int cx, Int cy, Real scale = 1.0f )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int halfWidth = REAL_TO_INT( artPixels( image->getImageWidth() ) * scale / 2.0f );
	const Int halfHeight = REAL_TO_INT( artPixels( image->getImageHeight() ) * scale / 2.0f );
	TheDisplay->drawImage( image, cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight, faded( theKeyAlpha ) );
	return TRUE;
}

/// the part of a round piece fitted to the circle of `radius` round (cx, cy) a wedge from its centre
/// covers: `from` clockwise from the right, through `sweep`, in radians as the screen measures them
Bool drawWedge( const char *name, Int cx, Int cy, Int radius, Real from, Real sweep, Color color )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Real DEGREES = 180.0f / PI;
	const Real FROM_TWELVE = 90.0f;		// drawImageWedge counts from 12 o'clock
	TheDisplay->drawImageWedge( image, cx - radius, cy - radius, cx + radius, cy + radius, from * DEGREES + FROM_TWELVE, sweep * DEGREES, color );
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
		case GLYPH_CAPTURE:
			// a flag on its pole
			TheDisplay->drawLine( cx - h / 2, cy - h, cx - h / 2, cy + h, width, color );
			TheDisplay->drawLine( cx - h / 2, cy - h, cx + h, cy - h / 2, width, color );
			TheDisplay->drawLine( cx + h, cy - h / 2, cx - h / 2, cy, width, color );
			break;
		case GLYPH_MORE:
			for (Int i = -1; i <= 1; ++i)
				fillDisc( cx + i * h * 2 / 3, cy, size / 10, color );
			break;
		default:
			// a glyph with no lines of its own: a ring, so the item still reads as one
			drawRing( cx, cy, h * 2 / 3, width, color );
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

/// a ring key's word on TouchNameplate standing under the key's centre, or on a tag without the art
void drawNameplate( Int slot, const UnicodeString &string, Int cx, Int cy, Bool dim )
{
	DisplayString *text = textOf( slot, string, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int y = cy + px( NAMEPLATE_DROP );
	IRegion2D plate;
	plate.lo.x = cx - width / 2 - px( NAMEPLATE_PAD );
	plate.hi.x = cx + width / 2 + px( NAMEPLATE_PAD );
	plate.lo.y = y - px( NAMEPLATE_HALF_HEIGHT );
	plate.hi.y = y + px( NAMEPLATE_HALF_HEIGHT );
	if (!drawThree( "TouchNameplate", plate ))
	{
		drawTag( slot, string, cx, y, ALIGN_MIDDLE, ALIGN_MIDDLE, dim );
		return;
	}
	text->draw( cx - width / 2, y - height / 2, dim ? DIM : WHITE, SHADOW );
}

/// how BAĞLAM looks for what the crosshair is on: its glyph, its word (NULL for none) and whether it acts
struct ContextLook { Glyph glyph; const char *label; Bool usable; Target target; };

ContextLook contextLook( void )
{
	ContextLook look = { GLYPH_CONTEXT, NULL, FALSE, targetUnderCrosshair() };
	Fan fan;
	fan.count = 0;
	fillContext( look.target, fan );
	Bool strike = FALSE, attack = FALSE, capture = FALSE;
	for (Int i = 0; i < fan.count; ++i)
	{
		strike = strike || fan.items[ i ].job == JOB_STRIKE;
		attack = attack || fan.items[ i ].job == JOB_ATTACK;
		capture = capture || fan.items[ i ].job == JOB_CAPTURE;
	}
	look.usable = fan.count > 0;
	if (strike)
	{
		look.glyph = GLYPH_STRIKE;
		look.label = "GUI:TouchStrike";
	}
	else if (attack)
	{
		look.glyph = GLYPH_ATTACK;
		look.label = "GUI:TouchAttack";
	}
	else if (capture)
	{
		look.glyph = GLYPH_CAPTURE;
		look.label = "GUI:TouchCapture";
	}
	else if (look.target.obj != NULL && look.target.obj->isKindOf( KINDOF_STRUCTURE )
		&& (look.target.aim == AIM_CAPTURE || look.target.aim == AIM_ENEMY) && beingTaken( look.target.obj ))
	{
		// one of yours is already on the way: the key stays dim and says so
		look.glyph = GLYPH_CAPTURE;
		look.label = "GUI:TouchCaptureGoing";
	}
	return look;
}

void drawArc( const ContextLook &context )
{
	const Bool building = buildingSelected();
	const Bool rally = mainIsRally();
	const Bool army = TheInGameUI->getSelectCount() == 0;
	const Bool repair = mainIsRepair();
	const Bool fanOpen = theFan.key != CONTROL_NONE && (theFan.sticky || heldPastTap( grabOn( theFan.key ) ));
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		const Control control = (Control)i;
		ICoord2D at;
		Int radius;
		spotOf( control, at, radius );
		const Bool usable = control == CONTROL_CONTEXT ? context.usable : keyUsable( control );
		const Color ink = usable ? WHITE : DIM;
		theKeyAlpha = fanOpen && control != theFan.key ? FADED_ALPHA : 255;
		drawKey( at.x, at.y, radius, control == CONTROL_MAIN, isHeld( control ) || (control == CONTROL_POWERS && thePowersOpen)
			|| (fanOpen && control == theFan.key), !usable );

		if (control == CONTROL_MAIN)
		{
			// the icon over the middle, the word under it, two lines for ORDUYU SEÇ and never smaller
			const Glyph glyph = army ? GLYPH_ARMY : repair ? GLYPH_REPAIR : (building || rally) ? GLYPH_RALLY : GLYPH_ATTACK;
			const char *key = army ? "GUI:TouchSelectArmy" : repair ? "GUI:TouchRepair" : (building || rally) ? "GUI:TouchRally" : "GUI:TouchAttack";
			drawGlyph( glyph, at.x, at.y - px( army ? 22.0f : 18.0f ), px( 30.0f ), !usable );
			if (fanOpen)
				continue;
			DisplayString *text = textOf( TEXT_MAIN, word( key ), MAIN_LABEL_DP );
			text->setWordWrapCentered( TRUE );
			text->setWordWrap( REAL_TO_INT( radius * 1.6f ) );
			Int width = 0, height = 0;
			text->getSize( &width, &height );
			text->draw( at.x - width / 2, at.y + px( army ? 12.0f : 13.0f ) - height / 2, ink, SHADOW );
			continue;
		}

		// the glyph in the key, the word on a plate under its centre while no fan covers them
		Glyph glyph = GLYPH_SELECT;
		const char *key = "GUI:TouchSelect";
		switch (control)
		{
			case CONTROL_MOVE:		glyph = GLYPH_MOVE; key = "GUI:TouchMove"; break;
			case CONTROL_PRODUCE:	glyph = GLYPH_PRODUCE; key = "GUI:TouchProduce"; break;
			case CONTROL_CONTEXT:	glyph = context.glyph; key = context.label; break;
			case CONTROL_POWERS:	glyph = GLYPH_POWERS; key = "GUI:TouchPowers"; break;
			case CONTROL_BUILD:		glyph = GLYPH_BUILD; key = "GUI:TouchBuild"; break;
			case CONTROL_STOP:		glyph = building ? GLYPH_SELL : GLYPH_STOP; key = building ? "GUI:TouchSell" : "GUI:TouchStop"; break;
			case CONTROL_RALLY:		glyph = GLYPH_RALLY; key = "GUI:TouchRally"; break;
			default:							break;
		}
		drawGlyph( glyph, at.x, at.y, px( 26.0f ), !usable );
		if (key != NULL && !fanOpen)
			drawNameplate( TEXT_KEY + i, word( key ), at.x, at.y, !usable );
	}
	theKeyAlpha = 255;
}

/// the lit direction: TouchFanWedge over the sector from `apex`, its two straight sides drawn as lines
void drawLitWedge( const ICoord2D &apex, Real from, Real to, Int radius, Bool strong )
{
	const UnsignedInt alpha = strong ? 255 : 147;
	drawWedge( "TouchFanWedge", apex.x, apex.y, radius, from, to - from, faded( alpha ) );
	const Color side = GameMakeColor( 0, 227, 255, strong ? 200 : 120 );
	const Real angles[ 2 ] = { from, to };
	for (Int i = 0; i < 2; ++i)
		TheDisplay->drawLine( apex.x + REAL_TO_INT( WEDGE_INNER * radius * cosf( angles[ i ] ) ), apex.y + REAL_TO_INT( WEDGE_INNER * radius * sinf( angles[ i ] ) ),
			apex.x + REAL_TO_INT( radius * cosf( angles[ i ] ) ), apex.y + REAL_TO_INT( radius * sinf( angles[ i ] ) ), lineWidth(), side );
}

/// the sector of `ring`'s item `place` seen from `apex`: half way to each neighbour, mirrored at the ends
void sectorOf( const Ring &ring, const ICoord2D &apex, Int place, Real &from, Real &to )
{
	const Real here = directionTo( apex, ring.centre[ place ] );
	Real before = place > 0 ? turnBetween( here, directionTo( apex, ring.centre[ place - 1 ] ) ) * 0.5f : 0.0f;
	Real after = place + 1 < ring.count ? turnBetween( here, directionTo( apex, ring.centre[ place + 1 ] ) ) * 0.5f : 0.0f;
	if (place == 0)
		before = ring.count > 1 ? -after : -PI / 12.0f;
	if (place + 1 >= ring.count)
		after = ring.count > 1 ? -before : PI / 12.0f;
	from = here + min( before, after );
	to = here + max( before, after );
}

/// a fan's round item: its disc, its cameo through the frame or its glyph, what it makes and how long it has been held
void drawFanItem( const Item &item, const ICoord2D &at, Bool lit, UnsignedInt alpha, Real held )
{
	const char *state = lit ? "P" : !item.usable ? "I" : "";
	theKeyAlpha = alpha;
	if (!drawCentred( nameWith( "TouchFanItem", state ), at.x, at.y ))
	{
		const Int radius = px( RADIAL_ITEM_RADIUS );
		fillDisc( at.x, at.y, radius, lit ? GameMakeColor( 50, 90, 120, 240 ) : GameMakeColor( 6, 16, 24, 235 ) );
		drawRing( at.x, at.y, radius, lineWidth() * (lit ? 2.0f : 1.0f), lit ? CYAN : GameMakeColor( 170, 190, 210, 255 ) );
	}
	if (item.picture != NULL)
	{
		const Int half = px( RADIAL_CAMEO ) / 2;
		TheDisplay->drawImage( item.picture, at.x - half, at.y - half, at.x + half, at.y + half, faded( alpha ),
			item.usable ? Display::DRAW_IMAGE_ALPHA : Display::DRAW_IMAGE_GRAYSCALE );
		if (item.progress >= 0.0f)
		{
			// the part still to make, shaded round from where it stands
			const Real done = min( 1.0f, item.progress ) * 2.0f * PI;
			drawWedge( "TouchFanShade", at.x, at.y, px( RADIAL_CAMEO_HOLE ), done - PI / 2.0f, 2.0f * PI - done, GameMakeColor( 0, 0, 0, 160 ) );
		}
		drawCentred( nameWith( "TouchFanFrame", state ), at.x, at.y );
	}
	else
		drawGlyph( item.glyph, at.x, at.y, px( 26.0f ), !item.usable );
	theKeyAlpha = 255;
	if (item.progress >= 0.0f)
	{
		const Int radius = px( RADIAL_ITEM_RADIUS + 6.5f );
		if (!drawWedge( "TouchFanArc", at.x, at.y, radius, -PI / 2.0f, min( 1.0f, item.progress ) * 2.0f * PI, CYAN ))
			drawArcPart( at.x, at.y, radius, min( 1.0f, item.progress ), px( 3.0f ), CYAN );
	}
	if (held > 0.0f)
	{
		const Int radius = px( RADIAL_ITEM_RADIUS + 11.5f );
		if (!drawWedge( "TouchFanArc", at.x, at.y, radius, -PI / 2.0f, held * 2.0f * PI, WHITE ))
			drawArcPart( at.x, at.y, radius, held, px( 3.0f ), WHITE );
	}
}

/// an item's count and its name, outside its level, or inside level one while level two is open
void drawItemWords( const Item &item, const Ring &ring, Int place, Bool inward, Int slot )
{
	const ICoord2D &at = ring.centre[ place ];
	const Real angle = ring.angle[ place ];
	if (item.badge >= 0)
	{
		const Int right = inward ? at.x - px( 16.0f ) : at.x + px( RADIAL_ITEM_RADIUS + 4.0f );
		drawBadge( TEXT_RADIAL_BADGE + slot, item.badge, right, at.y - px( RADIAL_ITEM_RADIUS ) + px( 14.0f ) );
	}
	const Real from = inward ? ring.radius - px( RADIAL_ITEM_RADIUS + RADIAL_INWARD_NAME ) : ring.radius + px( RADIAL_ITEM_RADIUS + RADIAL_NAME_GAP );
	const Int x = ring.origin.x + REAL_TO_INT( from * cosf( angle ) );
	const Int y = ring.origin.y + REAL_TO_INT( from * sinf( angle ) );
	const Real LEFTWARD = -0.45f;		// further round than this to the left, the name stands left of its item
	Align across = ALIGN_MIDDLE, down = ALIGN_START;
	if (inward)
		down = ALIGN_MIDDLE;
	else if (cosf( angle ) < LEFTWARD)
	{
		across = ALIGN_END;
		down = ALIGN_MIDDLE;
	}
	else if (sinf( angle ) < 0.0f)
		down = ALIGN_END;
	drawTag( TEXT_RADIAL_NAME + slot, item.name, x, y, across, down, !item.usable );
}

/// the lit item's name, and its price when it has one, on TouchFanTitle hanging between the top plates
void drawFanTitle( const Item &item )
{
	UnicodeString title = item.name;
	if (item.cost > 0)
	{
		title.concat( UnicodeString( u" · $" ) );
		title.concat( grouped( item.cost ) );
	}
	DisplayString *text = textOf( TEXT_TITLE, title, TITLE_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int mid = (px( MONEY_PLATE_RIGHT ) + pointsPlate().lo.x) / 2;
	IRegion2D plate;
	plate.lo.x = mid - width / 2 - px( TITLE_PAD );
	plate.hi.x = mid + width / 2 + px( TITLE_PAD );
	plate.lo.y = 0;
	plate.hi.y = px( TITLE_HEIGHT );
	if (!drawThree( "TouchFanTitle", plate ))
		drawPlate( plate );
	text->draw( mid - width / 2, (plate.lo.y + plate.hi.y - height) / 2, WHITE, SHADOW );
}

/* The open fan: the lit direction, the cancel ring round the key, level one (faint under an open
	 level two), level two, their counts and names, and the lit item's name on the title plate. */
void drawFan( void )
{
	if (theFan.key == CONTROL_NONE || (!theFan.sticky && !heldPastTap( grabOn( theFan.key ) )))
		return;
	const FanView view = viewFan();
	if (view.shown[ 0 ].count == 0)
		return;
	const Bool second = view.shown[ 1 ].count > 0;
	const Ring &one = view.ring[ 0 ];
	const Int lead = second ? theFan.opened : theFan.litLevel == 0 ? theFan.litPlace : -1;
	if (lead >= 0)
	{
		Real from, to;
		sectorOf( one, one.origin, lead, from, to );
		drawLitWedge( one.origin, from, to, REAL_TO_INT( one.radius ) + px( RADIAL_ITEM_RADIUS + WEDGE_BEYOND ), !second );
	}
	if (second && theFan.litLevel == 1 && theFan.litPlace >= 0)
	{
		const ICoord2D &apex = one.centre[ theFan.opened ];
		Real from, to;
		sectorOf( view.ring[ 1 ], apex, theFan.litPlace, from, to );
		const Int reach = REAL_TO_INT( distanceBetween( apex, view.ring[ 1 ].centre[ theFan.litPlace ] ) ) + px( RADIAL_ITEM_RADIUS + WEDGE_BEYOND );
		drawLitWedge( apex, from, to, reach, TRUE );
	}
	if (!drawCentred( "TouchFanCancel", one.origin.x, one.origin.y ))
		drawRing( one.origin.x, one.origin.y, px( RADIAL_CANCEL ), lineWidth(), GameMakeColor( 255, 200, 60, 160 ) );

	const UnsignedInt now = Clock_Milliseconds();
	const Item *lit = litItem( view );
	for (Int level = 0; level < 2; ++level)
		for (Int place = 0; place < view.ring[ level ].count; ++place)
		{
			const Item &item = view.shown[ level ].items[ place ];
			const Bool isLit = (level == theFan.litLevel && place == theFan.litPlace) || (level == 0 && place == theFan.opened);
			Real held = 0.0f;
			if (isLit && item.job == JOB_QUEUE_UNIT && !theFan.sticky)
				held = (Real)((now - theFan.litSince) % REPEAT_MS) / REPEAT_MS;
			drawFanItem( item, view.ring[ level ].centre[ place ], isLit, level == 0 && second ? FADED_LEVEL_ALPHA : 255, held );
		}
	for (Int level = 0; level < 2; ++level)
		for (Int place = 0; place < view.ring[ level ].count; ++place)
			drawItemWords( view.shown[ level ].items[ place ], view.ring[ level ], place, level == 0 && second, level * RADIAL_MOST + place );
	if (lit != NULL)
		drawFanTitle( *lit );
}

/// BAĞLAM's glyph small over the target it would act on
void drawContextMark( const ContextLook &context )
{
	if (context.target.obj == NULL || !context.usable)
		return;
	ICoord2D at;
	if (!TheTacticalView->worldToScreen( context.target.obj->getPosition(), &at ))
		return;
	const Real MARK_SCALE = 0.6f;
	const Int y = at.y - px( 40.0f );
	if (!drawCentred( theIcons[ context.glyph ], at.x, y, MARK_SCALE ))
		drawGlyph( context.glyph, at.x, y, px( 18.0f ), FALSE );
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
	if (theFan.sticky && tapOpenFan( x, y ))
	{
		addGrab( id, CONTROL_PLATE, x, y );		// its lift is the fan's too, not the map's
		return TRUE;
	}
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
			break;		// they act as they lift, or never
		default:
			if (fanKey( control ))
			{
				// one fan at a time: a second fan key under another thumb does nothing
				if (theFan.key == CONTROL_NONE || theFan.sticky)
					openFan( control, FALSE );
				break;
			}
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
		case CONTROL_GRID:
			if (!grab->moved && controlsLive())
			{
				const Int index = cellAt( grab->from.x, grab->from.y, grab->gridRowFrom );
				if (index >= 0 && theCells[ index ].enabled)
					queueOrder( CONTROL_GRID, 0.0f, TRUE, x, y, theCells[ index ].slot, theCells[ index ].button );
			}
			break;
		default:
			if (grab->control == theFan.key && !theFan.sticky)
			{
				if (controlsLive())
					liftFan( *grab, x, y );
				else
					closeFan();
			}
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
	const ContextLook context = contextLook();
	if (!theBigMapOpen)
		drawContextMark( context );
	drawArc( context );
	drawFan();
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
				followHeldFan();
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
