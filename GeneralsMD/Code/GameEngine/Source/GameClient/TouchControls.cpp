/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.cpp: see TouchControls.h.  No grid and no tray: every command the desktop bar
// carries is an item on one key's radial.  Every piece looks for its art by name first (the Touch*
// mapped images) and falls back to lines and filled strips, so a missing piece leaves the layout
// working.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ActionManager.h"
#include "Common/DeviceInsets.h"
#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/DirectStrikeHud.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GroupPanel.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/SelectionPriority.h"
#include "GameClient/MatchClock.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/TouchBox.h"
#include "GameClient/TouchControls.h"
#include "GameClient/UIStyle.h"

#include <string>
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"
#include "GameNetwork/NetworkInterface.h"
#include "Lib/Clock.h"

#include <algorithm>
#include <vector>

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

/* The round keys first, in arc order, then the boxes.  CONTROL_PLATE is the steel round the boxes,
	 where a touch reaches nothing; CONTROL_GESTURE is no spot on the screen but the two fingers of a
	 pan and pinch on the map. */
enum Control
{
	CONTROL_NONE = -1,
	CONTROL_MAIN, CONTROL_SELECT, CONTROL_MOVE, CONTROL_PRODUCE, CONTROL_CONTEXT,
	CONTROL_POWERS, CONTROL_BUILD, CONTROL_STOP, CONTROL_RALLY,
	CONTROL_STICK, CONTROL_TEAM,
	CONTROL_ALERT, CONTROL_IDLE,				///< the left thumb's d-pad over TAKIM: the last alarm (held, the base) and the idle units
	CONTROL_MINIMAP, CONTROL_POINTS, CONTROL_OPTIONS, CONTROL_CLOSE, CONTROL_BIG_MAP, CONTROL_CHAT, CONTROL_TAB,
	CONTROL_ZOOM, CONTROL_TURN,				///< the camera's sliders by the stick: its height and its heading
	CONTROL_MODE_CHIP, CONTROL_MODE_BACK,	///< a mode's chip, which opens its window, and the window's BACK
	CONTROL_SELECTION,						///< the selection chip at the top right while something is selected: its type
	CONTROL_PLATE,
	CONTROL_GESTURE
};
enum { ARC_KEYS = CONTROL_STICK };

/* Where everything sits, in dp from the screen's edges as the mockups in the wrapper's
	 experiments/android-touch-mockups/ (thumb.py) give it.  A dp is TouchUI's: 1/460.8 of the screen's
	 height, 3.125 pixels on the 1440 high phone they were drawn for, and never more than 1/819.2 of its
	 width.  So every cluster stands at its own corner or edge at the size it has on a 16:9 phone: a
	 wider screen gets more room between them, a squarer one (a 4:3 tablet) more map above them, and
	 neither grows a cluster past what the short side allows. */
const Real SAFE_SIDE = 36.0f;					///< the camera hole and the edge swipe for Back
const Real SAFE_FOOT = 18.0f;

const Real MAIN_RADIUS = 54.0f;
const Real KEY_RADIUS = 36.0f;					///< the shared art's key, painted at this radius; the layout's keys are smaller
/* The act key's housing reaches the safe side and the safe foot (the look the owner picked, 2026-12-13: the
	 corner console of experiments/phone-hud-design/android-c-radial): its centre ACT_HOUSING in from both. */
const Real ACT_HOUSING = 60.0f;				///< TouchAActBody's housing radius (hud_touch_android.py's RH)
const Real MAIN_FROM_RIGHT = SAFE_SIDE + ACT_HOUSING;
const Real MAIN_FROM_BOTTOM = SAFE_FOOT + ACT_HOUSING;

/* The focus area (owner, 2026-12-05: "no permanently shown UI may enter it, you can't see the field"):
	 the middle FOCUS_ACROSS of the screen's width by FOCUS_DOWN of its height, round the crosshair.  The
	 keys, the stick and the plates stay outside it at every aspect; a fan, the aim ring, a toast or an
	 opened sheet may cross it while it is up.  The size is what the corners leave: the narrowest screen
	 in dp is 819.2 x 460.8 (16:9; dp is capped by both sides), where the arc's two columns need the
	 right 214 dp (27% of the width minus 7 dp) and its foot row the lowest 98 dp (22% of the height
	 minus 3); every other shape has more dp on one side and the same fractions of it. */
const Real FOCUS_ACROSS = 0.46f;
const Real FOCUS_DOWN = 0.56f;

/* The arc keys on two rails round the act key (hud_touch_android.py's R1, R2, INNER and OUTER), at degrees as
	 the screen turns them (180 left, 270 up): SEÇ, HAREKET and DUR on the inner rail, 48 dp, and BAĞLAM, İNŞA, ÜRET
	 and GÜÇLER on the outer one in the inner rail's gaps, 54 dp, their lips toward the wheel.  Where the focus area
	 reaches İNŞA's 208 degree slot (a 16:9 or 4:3 screen, at most 248 dp from the right edge to it) İNŞA takes
	 BAĞLAM's 174 and BAĞLAM stands on the foot left of it, and the outer rail is cut round the slot: no ring of
	 seven keys fits that corner outside the focus area.  TOPLANMA stands over GÜÇLER.  Every pair 6 dp or more
	 apart at the rims and their reach never overlapping at REACH; the farthest key is 55 mm from the thumb's pivot
	 (BAĞLAM on a 16:9 screen's foot; TOPLANMA, 52 mm, on a wider one), where the two columns before it reached 67. */
const Real INNER_RAIL = 94.0f, OUTER_RAIL = 142.0f;
const Real CMD_KEY_RADIUS = 24.0f, WHEEL_KEY_RADIUS = 27.0f;	///< TouchAKey<K>'s 48 dp and the wheel keys' 54
const Real KEY_GAP = 8.0f;									///< between a key off the rails and its neighbour
const Real theArcDegrees[ ARC_KEYS ] = { 0.0f, 191.0f, 225.0f, 242.0f, 174.0f, 276.0f, 208.0f, 259.0f, 0.0f };
const Real NARROW_BUILD_DEGREES = 174.0f;
/* The stick with its two sliders (owner, 2026-12-05): ZOOM standing on its right, TURN lying under it, each a
	 SLIDER_THICK track whose thumb is as big.  The stick gave up 12 dp of radius for them: at 72 the ZOOM track
	 crossed into the focus area on a 16:9 screen, whose left edge is 221 dp in. */
const Real SLIDER_THICK = 48.0f;				///< a slider's track across, and its thumb's size: the spec's smallest target
const Real SLIDER_GAP = 6.0f;					///< between the stick's rim and ZOOM's track
const Real STICK_RADIUS = 60.0f;
const Real STICK_FROM_LEFT = SAFE_SIDE + 8.0f + STICK_RADIUS;
const Real STICK_FROM_BOTTOM = SAFE_FOOT + SLIDER_THICK + 8.0f + STICK_RADIUS;
/* TAKIM on the stick's ring at its top right, as the mockup stands it (experiments/phone-hud-design/android-c-radial),
	 TEAM_RING dp from the stick's middle at 68 degrees over its right: its rim 3 dp off the stick's, its box short
	 of ZOOM's track.  ALERT and IDLE, the d-pad jobs of a console RTS (PHONE-HUD-PLAN.md, Android 7), dock on its
	 top left as TAKIM does on its right (review 18-2: a row 130 px over the stick floated): ALERT on the stick's ring
	 at 120 degrees, its rim 3 dp off the stick's and its box half a dp in from the safe side, IDLE KEY_GAP over it.
	 No ring place further left stays inside the safe side, so the pair stands as a column. */
const Real SMALL_KEY_RADIUS = 24.0f;
const Real TEAM_RING = 90.0f;
const Real TEAM_FROM_LEFT = STICK_FROM_LEFT + TEAM_RING * 0.3746f;		///< cos 68
const Real TEAM_FROM_BOTTOM = STICK_FROM_BOTTOM + TEAM_RING * 0.9272f;	///< sin 68
const Real ALERT_RING = STICK_RADIUS + 3.0f + SMALL_KEY_RADIUS;
const Real ALERT_FROM_LEFT = STICK_FROM_LEFT - ALERT_RING * 0.5f;		///< cos 120
const Real ALERT_FROM_BOTTOM = STICK_FROM_BOTTOM + ALERT_RING * 0.8660f;	///< sin 120
const Real IDLE_FROM_BOTTOM = ALERT_FROM_BOTTOM + 2.0f * SMALL_KEY_RADIUS + KEY_GAP;
const UnsignedInt ALERT_FRESH_SECONDS = 10;	///< an alarm this young lights ALERT
const Real REACH = 1.1f;							///< a thumb on a key's rim still counts; at 1.1 two arc keys never overlap

/* The top plates hug what they carry, about 5 dp of steel round it (round 7, kanban #1059: they
	 took about 11% of a phone's screen and read heavy): the measures are the art's, sides.py's MAP,
	 MONEY_GLASS, POINTS_KEY, CHIP and OPTIONS in the wrapper's experiments/android-touch-mockups/. */
/* The minimap's plate is drawn RADAR_SCALE times its art (owner, 2026-12-05: "make the radar somewhat
	 bigger"), grown from the safe line down and right, so the strip left of the line stays the camera
	 hole's and the minimap's glass grows from 76 dp to 95.  radarX and radarY take an art measure there. */
const Real RADAR_SCALE = 1.25f;
inline Real radarX( Real art ) { return SAFE_SIDE + (art - SAFE_SIDE) * RADAR_SCALE; }
inline Real radarY( Real art ) { return art * RADAR_SCALE; }
const Real MINIMAP_LEFT = radarX( SAFE_SIDE + 5.0f ), MINIMAP_TOP = radarY( 5.0f ), MINIMAP_SIZE = 76.0f * RADAR_SCALE;
const Real MINIMAP_PLATE_WIDTH = radarX( 143.0f ), MINIMAP_PLATE_HEIGHT = radarY( 90.0f );	///< TouchMinimapPower: the minimap and the power bar standing beside it
/// TouchMoneyPlate at its own size, its art starting 4 dp under the minimap plate's edge; MONEY_SHIFT is how far the bigger minimap moved it
const Real MONEY_SHIFT = MINIMAP_PLATE_WIDTH - 143.0f;
const Real MONEY_PLATE_LEFT = 139.0f + MONEY_SHIFT, MONEY_PLATE_RIGHT = 288.0f + MONEY_SHIFT, MONEY_PLATE_HEIGHT = 42.0f;
const Real MONEY_INSET_DP = 8.0f;			///< from the glass's left edge to the $
/* The top right reads as one row (owner, 2026-12-05: "the top right is messy"): the points key, the
	 selection chip and the settings key 8 dp apart, as the chip and the key always were; the points plate
	 and its key moved 4 and 6 dp right for it. */
const Real POINTS_PLATE_INSET = 394.0f, POINTS_PLATE_WIDTH = 180.0f, POINTS_PLATE_HEIGHT = 61.0f;	///< TouchPointsPlate, its left edge that far from the screen's right
const Real POINTS_KEY_INSET = 362.0f, POINTS_KEY_RIGHT_INSET = 232.0f;	///< its key's left and right edges, from the screen's right
/* The message and chat lines at the top middle (owner, 2026-12-05), in the band under the top plates, every
	 row centred on the screen and as wide as the key row on the left and the group on the right leave it.
	 Each line stands on a dark plate at KEY_LABEL_DP in white, a chat line's speaker cut to a third of the row
	 in his colour before it, and a message too long for its row runs on to the next.  The band runs down to
	 the focus area, or MESSAGE_LEAST_ROWS rows where the focus area starts sooner: they fade, the keys stay.
	 A row is the text's 18.4 dp line and a little. */
const Real MESSAGE_GAP = 6.0f;					///< between a row and the open chat line under it
const Real MESSAGE_ROW = 22.0f, MESSAGE_PITCH = 23.0f;
const Real MESSAGE_PAD = 8.0f;					///< across, from the strip's ends to its text
const Real MESSAGE_CLEAR = 8.0f;				///< from a strip to a plate or key beside it
const Real MESSAGE_LEAST = 160.0f;			///< a row narrower than this is skipped: about twenty letters
const Real MESSAGE_NAME_SHARE = 1.0f / 3.0f;	///< the most of a row a speaker's name takes
const Real MESSAGE_NAME_GAP = 6.0f;			///< between the name and his words
enum { MESSAGE_ROWS = 6 };						///< InGameUI's CLASSIC_MESSAGES, and the most rows the band holds
enum { MESSAGE_LEAST_ROWS = 3 };				///< the band's rows however soon the focus area starts
enum { MESSAGE_PLATE_ALPHA = 215 };			///< the plate's darkness at full strength: 84%
const Real SQUARE_KEY = 52.0f;				///< close, and a watcher's chat and players' keys
const Real TOP_KEY = 48.0f;						///< settings and the points key on the top plates: the spec's smallest target
const Real TOP_KEY_TOP = 5.0f;
const Real CHIP_WIDTH = 128.0f;
const Real TOP_RIGHT_FOOT = 61.0f;
/// under the money, right of the minimap's plate
/// (6 dp under it, so the row's foot stays over the focus area at 16:9 now it starts further right)
const Real CHAT_KEY_LEFT = MINIMAP_PLATE_WIDTH + 16.0f, CHAT_KEY_TOP = MONEY_PLATE_HEIGHT + 6.0f;
const Real TAB_KEY_WIDTH = 120.0f;			///< OYUNCULAR, a watcher's key to the Tab screen: its word at KEY_LABEL_DP
const Real CHAT_BAR_HEIGHT = 48.0f;		///< the chat line while it is open, the spec's smallest target
const Real CHAT_BAR_LEAST = 300.0f;		///< narrower than this between the stick and the arc, it stands under the top plates
const Real CHAT_GAP = 8.0f;
const Real TRAY_GAP = 8.0f;						///< between the superweapon tray and the points plate
/* The big map (owner, 2026-12-05: "nothing but the map"): the screen black, the map as large and square as
	 the safe area holds on its middle, and nothing else, no key, plate, frame or line of chat.  A tap off the
	 map closes it, as the phone's Back does. */
const Real BIG_MAP_MARGIN = 8.0f;			///< from the safe area's top and foot to the map

const Real LABEL_DP = 13.0f;					///< ANDROID-TOUCH-MENUS.md's small text floor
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
const Real STICK_CURVE = 1.6f;					///< the push's power past the dead zone: a half push pans at a third of full speed
const Real STICK_TAP_DP = 30.0f;				///< a stick tap goes down this near its middle; two within MINIMAP_AGAIN_MS open the big map
const Real AIM_SNAP_DP = 20.0f;					///< BAĞLAM takes an enemy or a building this near the crosshair when none is exactly under it
const Real AIM_HOLD_DP = 30.0f;					///< and keeps it until it is this far, so the lock does not flicker between two infantry
const Real AIM_FRICTION = 0.5f;					///< the stick's speed while the crosshair holds a target
const Real AIM_FRICTION_BELOW = 0.6f;		///< a push this strong or more (after the curve) pans at full speed whatever it holds
const Real TURN_SLOP_DP = 12.0f;				///< a finger on YERLEŞTİR that moved further turns the building instead of putting it down
const UnsignedInt LONG_PRESS_MS = 500;	///< a finger resting this long on a team before it lets go also takes the camera there

/* A key held past SELECT_TAP_MS opens a fan of items round it, their axis from the key towards the
	 crosshair; the finger's direction from the key picks one, so a thumb that knows the fan never looks.
	 A category's items open as a second level further out, turned toward the thumb. */
const Real RADIAL_RING = 132.0f;				///< level one: from the key's centre to each item's
const Real RADIAL_STEP_DEGREES = 36.0f;	///< 82 dp between neighbours' centres, 18 dp of gap: at 32 two cameo frames touched and a count sat on the next rim
const Real RADIAL_SECOND_RING = 236.0f;	///< level two at its widest, from the same centre
const Real RADIAL_SECOND_SMALLEST = 200.0f;	///< and at its narrowest, clear of level one's items
const Real RADIAL_SECOND_SHRINK = 2.0f;	///< level two's radius tried in steps of this
const Real RADIAL_ITEM_RADIUS = 32.0f;
const Real RADIAL_ITEM_GAP = 8.0f;			///< between two neighbouring level two items at any radius, the spec's gap
const Real RADIAL_CLEARANCE = 4.0f;			///< between a level two item and a key or a level one item
const Real RADIAL_CANCEL = 48.0f;				///< a finger let go nearer the key than this picks nothing
const Real RADIAL_CAMEO = 45.0f;				///< a unit's picture inside its item
const Real RADIAL_CAMEO_HOLE = RADIAL_ITEM_RADIUS - 9.0f;	///< the round window TouchFanFrame shows the picture through
const Real RADIAL_OPEN_REACH = 0.75f;		///< of level one's radius: a finger this far out on a category opens its second level
const Real RADIAL_TOP = 6.0f;						///< no item nearer the screen's top than this
const Real RADIAL_NAME_GAP = 10.0f;			///< from an item's rim to its name's tag: at 6 a corner tag read as touching the rim
const Real TITLE_HEIGHT = 40.0f;				///< TouchFanTitle, hanging from the screen's top
const Real TITLE_PAD = 24.0f;
const Real TITLE_PAD_LEAST = 16.0f;			///< what a title that fills its slot keeps of the pad each side: the plate's bevel
const Real TITLE_DP = 14.0f;
const Real NAMEPLATE_DROP = 28.0f;			///< a ring key's name, this far under its centre
const Real NAMEPLATE_PAD = 6.0f;					///< each side of its word; the word is fitted so the plate is never wider than its key
const Real NAMEPLATE_HALF_HEIGHT = 11.0f;
const UnsignedInt RADIAL_OPEN_MS = 300;	///< a finger resting on a category this long opens it too
const UnsignedInt RADIAL_MORE_MS = 400;	///< and on More this long turns the page
const UnsignedInt REPEAT_MS = 250;			///< a unit held in a fan: one queued this long after the finger came, one more each time again
const Real WEDGE_INNER = RADIAL_CANCEL / (RADIAL_RING + RADIAL_ITEM_RADIUS + 6.0f);	///< TouchFanWedge's hole, of its radius
const Real WEDGE_BEYOND = 6.0f;					///< the lit wedge reaches this far past its item
const UnsignedInt FADED_ALPHA = 46;			///< the keys under an open fan, 18%: at 72 they still read as live and tangled with its items
const Real RADIAL_BACK = 0.5f;					///< of level one's radius: a finger that went out to the fan and came back this near the key cancels
const UnsignedInt FADED_LEVEL_ALPHA = 145;	///< level one's items while level two is open
enum { RADIAL_ROOM = 6 };							///< items on a level; past this five and a More slice
enum { RADIAL_MOST = 8 };							///< and on GÜÇLER's first level, wider (RADIAL_POWERS_RING)
const Real RADIAL_POWERS_RING = 170.0f;	///< GÜÇLER's level one: wide enough to pass round the crosshair with eight items
const Real POWERS_CROSSHAIR_CLEAR = 24.0f;	///< and no item nearer the crosshair than this past its rim

/* A power that waits for a target (AIM): picked, the fan closes and the crosshair aims it, the power's
	 own radius on the ground round it; ATEŞ (the main key) fires, VAZGEÇ (STOP's place) or the phone's
	 Back drops it.  Fired, a mark stays on the ground where it went for STRIKE_MARK_MS. */
const UnsignedInt STRIKE_MARK_MS = 2500;
const Real AIM_SMALLEST_RADIUS = 25.0f;	///< world units: a power without a radius cursor still gets a ring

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
	 and drawn at their size in this screen's dp; each side has its own pair of sheets of the same
	 pieces at the same anchors (imageNamed).  A name with no image draws the primitive. */
const Real ART_PIXELS_PER_DP = 3.125f;

enum Glyph
{
	GLYPH_ATTACK, GLYPH_ARMY, GLYPH_RALLY, GLYPH_SELECT, GLYPH_MOVE, GLYPH_STOP, GLYPH_SELL, GLYPH_POWERS, GLYPH_OPTIONS, GLYPH_CLOSE,
	GLYPH_REPAIR, GLYPH_PRODUCE, GLYPH_BUILD, GLYPH_STRIKE, GLYPH_CONTEXT, GLYPH_CAPTURE, GLYPH_TEAM, GLYPH_UPGRADE,
	GLYPH_UNITS, GLYPH_INFANTRY, GLYPH_BASE, GLYPH_DEFENCE, GLYPH_SUPPORT, GLYPH_MORE, GLYPH_GARRISON, GLYPH_CHAT,
	GLYPH_EVACUATE, GLYPH_STASH, GLYPH_PLAYERS,
	GLYPH_RANK,		///< one rank star, the points key's own: PROMOTE in the POWERS fan
	GLYPH_COUNT
};
const char *const theIcons[ GLYPH_COUNT ] =
{
	"TouchIconAttack", "TouchIconSelectArmy", "TouchIconRally", "TouchIconSelect", "TouchIconMove", "TouchIconStop",
	"TouchIconSell", "TouchIconPowers", "TouchIconOptions", "TouchIconClose", "TouchIconRepair", "TouchIconProduce",
	"TouchIconBuild", "TouchIconAirStrike", "TouchIconContext", "TouchIconCapture", "TouchIconTeam", "TouchIconUpgrade",
	"TouchIconUnits", "TouchIconInfantry", "TouchIconBase", "TouchIconDefence", "TouchIconSupport", "TouchIconMore",
	"TouchIconGarrison", "TouchIconChat", "TouchIconEvacuate", "TouchIconStash", "TouchIconPlayers",
	"TouchIconRank",	// no art: drawn in lines, as the points key's stars are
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
	JOB_CANCEL,				///< an entry of `object`'s line taken back: production `value` (`category` 0) or upgrade key `value` (1)
	JOB_ABILITY,			///< `button`'s power, one that wants no target, used by `object`
	JOB_REPAIR,				///< `object` repaired by a builder the logic picks
	JOB_SELL,					///< `object` sold
	JOB_EVACUATE,			///< `object` lets out what it holds
	JOB_RALLY,				///< the factories of RallyGroup `category` (every one with RALLY_ALL) rally on the crosshair
	JOB_PLACE,				///< `button`'s structure stands on the crosshair as a ghost
	JOB_POWER,				///< the general's power on the hidden tray's place `category`, fired at the crosshair
	JOB_GARRISON,			///< `category` infantry of `thing`'s kind (any when NULL, as many as fit when 0) into `object`
	JOB_TEAM,					///< team `category` selected
	JOB_TEAM_NEW,			///< the selection made the first free team
	JOB_PROMOTE,			///< the promotion screen, where the points buy the general's ranks
	JOB_IDLE,					///< IdleKind `category`: the next idle one selected and looked at, or the idle army
	JOB_FORCE,				///< the selection force fires on what is under the crosshair, the ground with nothing there (Ctrl's click)
	JOB_ROUTE,				///< waypoint mode on or off (Alt held): every order then goes on the end of the units' list
	JOB_LANE			///< Direct Strike: DirectStrikeTouchKind `category` with `value` and `thing` (DirectStrikeHud_touchDo)
};

struct Item
{
	Job job;
	Int category;
	Int value;								///< JOB_LANE's DirectStrikeTouchItem::value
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
	UnicodeString shortName;	///< the hand-written short form a wheel slot falls back to, empty for none
};

AsciiString nameWith( const char *name, const char *suffix )
{
	AsciiString full( name );
	full.concat( suffix );
	return full;
}

/* The local player's side's sheets (ReforgedHudTouchPlates<Side>, ReforgedHudTouchKeys<Side>): every
	 piece carries the side last, after its state and slice (TouchArcKeyIChina, TouchButtonPTLGla).  Asked
	 every pass by noticeSide, never latched: the match shows a pass before its player list is the match's
	 (prepareNewGame sets the game mode, startNewGame makes the players on the next update), and a side
	 read then was the shell's, so every side drew the shared sheets.  Empty for a watcher, who draws the
	 shared sheets. */
const char *theSideSuffix = "";		///< TouchControls_sideSuffix's literal
Bool theSideLogged = FALSE;				///< the sheets chosen are in the log for this match

/// a piece of the side's own sheet first, then the shared one, so a piece a side lacks still draws
const Image *imageNamed( const AsciiString &name )
{
	if (TheMappedImageCollection == NULL)
		return NULL;
	if (theSideSuffix[ 0 ] != '\0')
	{
		const Image *own = TheMappedImageCollection->findImageByName( nameWith( name.str(), theSideSuffix ) );
		if (own != NULL)
			return own;
	}
	return TheMappedImageCollection->findImageByName( name );
}

UnicodeString word( const char *key )
{
	return TheGameText->fetch( key );
}

struct Grab { Int64 id; Control control; ICoord2D from, at; UnsignedInt since; Bool moved; };
enum { MAX_GRABS = 10 };
Grab theGrabs[ MAX_GRABS ];
Int theGrabCount = 0;

ICoord2D theStickAt;							///< the stick's finger, while it holds the stick
Bool theStickHeld = FALSE;
UnsignedInt theSelectSince = 0;		///< when the select button went down, while it is held
Bool theSelectHeld = FALSE;
UnsignedInt theSelectTapAt = 0;		///< when the last tap on the select button let go, 0 after a hold
Int theSelectTapStep = 0;					///< and which of a run of quick taps it was: 1 picks, 2 the type, 3 the map
std::vector<ObjectID> thePainted;	///< yours the select circle has passed over while it is held, IDs since a unit dies mid-hold
UnsignedInt theMinimapTapAt = 0;	///< when the small minimap was last tapped
UnsignedInt theStickTapAt = 0;		///< when the stick was last tapped, 0 after a push or a hold
Bool theBigMapOpen = FALSE;
Bool theBigMapEscape = FALSE;			///< Escape closed the big map: its key up is eaten too
Int theLitTeam = -1;							///< the hotkey squad TAKIM picked last: ÜRET's units are born into it, -1 none
const char *theToastKey = NULL;			///< a word over the crosshair saying why a key did nothing (ORDU YOK), NULL for none
UnsignedInt theToastUntil = 0;			///< and the wall clock it goes at
const UnsignedInt TOAST_MS = 1500;

/* Orders wait for the next frame tick, so a finger SDL hands over between two passes acts where
	 the mouse's own clicks act, inside the message stream.  A fan's item rides along; `rested` says
	 the finger rested on it LONG_PRESS_MS before letting go; `times`, how often its job is done (a unit
	 held in ÜRET's fan). */
struct Order { Control control; Real radius; Bool tap; Bool rested; Int times; Item item; };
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
Real theGestureTwist = 0.0f;			///< the line between the fingers' bearing on the screen then, radians
Real theGestureHeading = 0.0f;		///< and the camera's heading
Coord3D theGestureGround;					///< the ground under the fingers' midpoint then
Coord3D theGestureCamera;					///< the camera's position then
Bool theGestureGroundFound = FALSE;

enum
{
	TEXT_MAIN, TEXT_KEY,							///< the arc keys' names, one each
	TEXT_DOLLAR = TEXT_KEY + ARC_KEYS, TEXT_MONEY, TEXT_POWER, TEXT_POINTS, TEXT_CHIP, TEXT_SELL_GLYPH, TEXT_UNITS,
	TEXT_TEAM, TEXT_TEAM_LIT, TEXT_ALERT, TEXT_IDLE_BADGE, TEXT_TAB, TEXT_NO_RADAR, TEXT_NO_RADAR_LINE, TEXT_NORTH, TEXT_EMPTY_FAN, TEXT_TOAST, TEXT_MODE_CHIP, TEXT_LANE_MONEY, TEXT_LANE_CLOCK,
	TEXT_MODE_PHASE,	///< Apocalypse's chip: the time left in the phase, before the wave's countdown
	TEXT_RANK,				///< the general's rank on the side's rank key's ribbon
	TEXT_CHIP_MORE,		///< the selection chip's +N: kinds selected beyond the portrait's
	TEXT_LIT_CATEGORY,	///< the wheel's callout: the lit item's category, dim, before its name
	TEXT_TRAY_CELL,			///< the side's tray: each type cell's "x3", one each
	TEXT_ORDER_KEY = TEXT_TRAY_CELL + 3,		///< the PC layout's FORCE and ROUTE, one each
	TEXT_SQUAD_TAB = TEXT_ORDER_KEY + HUD_PHONE_ORDER_KEYS,		///< the PC layout's squad tabs: each one's number, then each one's count
	TEXT_RADIAL_NAME = TEXT_SQUAD_TAB + 2 * HUD_PHONE_SQUAD_TABS,		///< level one's, then level two's
	TEXT_RADIAL_BADGE = TEXT_RADIAL_NAME + 2 * RADIAL_MOST,
	TEXT_TITLE = TEXT_RADIAL_BADGE + 2 * RADIAL_MOST,
	TEXT_LIT_TAG, TEXT_LIT_PRICE, TEXT_TITLE_MEASURE,	///< the lit item's tag measured whole, its price, the title's fitting
	TEXT_MESSAGE,			///< the message lines' words at the top middle, one a row
	TEXT_MESSAGE_NAME = TEXT_MESSAGE + MESSAGE_ROWS,	///< the speaker's name on a row that starts a chat line
	TEXT_MESSAGE_MEASURE = TEXT_MESSAGE_NAME + MESSAGE_ROWS,
	TEXT_COUNT
};
DisplayString *theTexts[ TEXT_COUNT ] = { NULL };

const Color WHITE = GameMakeColor( 236, 238, 242, 255 );
const Color DIM = GameMakeColor( 128, 134, 144, 255 );
const Color GOLD = GameMakeColor( 255, 200, 60, 255 );
const Color POWER_WORD_COLOUR = GameMakeColor( 190, 198, 210, 255 );
const Color CYAN = GameMakeColor( 0, 227, 255, 255 );
const Color SHADOW = GameMakeColor( 0, 0, 0, 255 );

/// a match on the screen under touch: the science screen and the chat take touch sizes then
Bool matchShown( void )
{
	if (!TouchControls_enabled())		// the PC layout's match is the desktop's but for its bar, messages and science page
		return FALSE;
	if (TheGameLogic == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	return TheDisplay != NULL && TheDisplay->getHeight() > 0;
}

Bool controlsLive( void )
{
	if (!matchShown())
		return FALSE;
	if (TheInGameUI == NULL || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible())
		return FALSE;
	if (TheControlBar == NULL || TheControlBar->isPurchaseScienceVisible())
		return FALSE;
	// the Tab screen over the match takes every finger until its CLOSE
	if (Diplomacy_isShown())
		return FALSE;
	return TheTacticalView != NULL && ThePlayerList != NULL && ThePlayerList->getLocalPlayer() != NULL;
}

//-------------------------------------------------------------------------------------------------
// where things are

/// a screen the layout is worked out for instead of the display's (TouchControls_permanentRects), 0 wide for none
Int theLayoutWidth = 0, theLayoutHeight = 0;

Int screenPixelsWide( void ) { return theLayoutWidth > 0 ? theLayoutWidth : (Int)TheDisplay->getWidth(); }
Int screenPixelsHigh( void ) { return theLayoutWidth > 0 ? theLayoutHeight : (Int)TheDisplay->getHeight(); }

Real dpPixels( void )
{
	if (theLayoutWidth > 0)
		return TouchUI_pixelsPerDpOn( theLayoutWidth, theLayoutHeight );
	return TouchUI_pixelsPerDp();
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
	return screenPixelsWide() / dpPixels();
}

Real screenHeightDp( void )
{
	return screenPixelsHigh() / dpPixels();
}

Bool inside( const IRegion2D &box, Int x, Int y )
{
	return x >= box.lo.x && x < box.hi.x && y >= box.lo.y && y < box.hi.y;
}

/* The OS's safe area (TheDeviceInsets, game pixels): where it reaches past the layout's own margins
	 the corner clusters move in by the difference, in dp.  The top has no margin of its own. */
Real insetPast( Int pixels, Real marginDp )
{
	return max( 0.0f, pixels / dpPixels() - marginDp );
}

Real leftShift( void ) { return insetPast( TheDeviceInsets().left, SAFE_SIDE ); }
Real rightShift( void ) { return insetPast( TheDeviceInsets().right, SAFE_SIDE ); }
Real topShift( void ) { return insetPast( TheDeviceInsets().top, 0.0f ); }
Real footShift( void ) { return insetPast( TheDeviceInsets().bottom, SAFE_FOOT ); }

IRegion2D shifted( IRegion2D box, Real acrossDp, Real downDp )
{
	box.lo.x += px( acrossDp );
	box.hi.x += px( acrossDp );
	box.lo.y += px( downDp );
	box.hi.y += px( downDp );
	return box;
}

/// a box of the top left cluster, laid out from the screen's corner, moved into the safe area
IRegion2D fromTopLeft( const IRegion2D &box ) { return shifted( box, leftShift(), topShift() ); }
IRegion2D fromTopRight( const IRegion2D &box ) { return shifted( box, -rightShift(), topShift() ); }

IRegion2D topLeftPlate( void ) { return fromTopLeft( boxAt( 0.0f, 0.0f, MINIMAP_PLATE_WIDTH, MINIMAP_PLATE_HEIGHT ) ); }

/// the channel TouchMinimapPower's bar fills up, right of its divider, at the art's own measures
const Real POWER_CHANNEL_LEFT = 125.0f, POWER_CHANNEL_RIGHT = 135.0f;
IRegion2D powerChannel( void ) { return fromTopLeft( boxAt( radarX( POWER_CHANNEL_LEFT ), MINIMAP_TOP, radarX( POWER_CHANNEL_RIGHT ), MINIMAP_TOP + MINIMAP_SIZE ) ); }

IRegion2D moneyPlate( void ) { return fromTopLeft( boxAt( MONEY_PLATE_LEFT, 0.0f, MONEY_PLATE_RIGHT, MONEY_PLATE_HEIGHT ) ); }
IRegion2D moneyGlass( void ) { return fromTopLeft( boxAt( 151.0f + MONEY_SHIFT, 5.0f, 271.0f + MONEY_SHIFT, 33.0f ) ); }

/// the local player watches: an observer, or a player out of the match
Bool watching( void )
{
	const Player *local = ThePlayerList != NULL ? ThePlayerList->getLocalPlayer() : NULL;
	return local != NULL && !local->isPlayerActive();
}

/// no power bar to show: a watcher, or GLA (every GLA general's base side), which makes no power at all
Bool powerless( void )
{
	if (watching())
		return TRUE;
	const Player *local = ThePlayerList != NULL ? ThePlayerList->getLocalPlayer() : NULL;
	const PlayerTemplate *side = local != NULL ? local->getPlayerTemplate() : NULL;
	return side != NULL && side->getBaseSide().compareNoCase( "GLA" ) == 0;
}

/* the minimap's glass, the plate's square well for a watcher too: stretched over the power slot it ran
	 across the well's divider.  GLA keeps its channel on the top plate (owner, 2026-12-05): it reads as
	 the desktop bar's does for GLA, empty while the side makes and uses no power, red if a captured
	 building draws power it lacks, filling from a captured plant */
IRegion2D minimapBox( void )
{
	return fromTopLeft( boxAt( MINIMAP_LEFT, MINIMAP_TOP, MINIMAP_LEFT + MINIMAP_SIZE, MINIMAP_TOP + MINIMAP_SIZE ) );
}

/// the radar shows, by the desktop's own rule (W3DLeftHUDDraw): forced, or the player's and not hidden
Bool radarShown( const Player *player )
{
	return TheRadar->isRadarForced() || (!TheRadar->isRadarHidden() && player->hasRadar());
}

/// SOHBET's and OYUNCULAR's top: under the money, or in its place for a watcher, who has none
Real keyRowTop( void )
{
	return watching() ? MINIMAP_TOP : CHAT_KEY_TOP;
}

/// SOHBET's size: a player's row under the money is TOP_KEY tall, so chat, points and players share both
/// edges; a watcher's pairs with the 52 dp OYUNCULAR beside it
Real chatKeySize( void )
{
	return watching() ? SQUARE_KEY : TOP_KEY;
}

/// SOHBET: under the money, beside the minimap's plate, where no width of screen puts anything else
IRegion2D chatKey( void )
{
	const Real top = keyRowTop(), size = chatKeySize();
	return fromTopLeft( boxAt( CHAT_KEY_LEFT, top, CHAT_KEY_LEFT + size, top + size ) );
}

/// a player's key right of SOHBET on the row under the money
const Real AFTER_CHAT_LEFT = CHAT_KEY_LEFT + TOP_KEY + 8.0f;

/// OYUNCULAR, a watcher's: right of SOHBET, or in its place where the match has nobody to talk to; on a
/// watcher's key row, since nobody else has the key
IRegion2D tabKeyBeside( Bool chat )
{
	const Real left = chat ? CHAT_KEY_LEFT + SQUARE_KEY + 8.0f : CHAT_KEY_LEFT;
	const Real top = MINIMAP_TOP;
	return fromTopLeft( boxAt( left, top, left + TAB_KEY_WIDTH, top + SQUARE_KEY ) );
}

IRegion2D tabKey( void ) { return tabKeyBeside( InGameChat_communicatorAvailable() ); }

/// a player's key to the Tab screen: right of SOHBET under the money (or in its place with nobody to talk
/// to), as tall as the top keys so it stays over the focus area, clear of the mode's chip to its right
IRegion2D playerTabKeyBeside( Bool chat )
{
	const Real left = chat ? AFTER_CHAT_LEFT : CHAT_KEY_LEFT;
	return fromTopLeft( boxAt( left, CHAT_KEY_TOP, left + TOP_KEY, CHAT_KEY_TOP + TOP_KEY ) );
}

/* A screen too narrow for the money and the points plate side by side along the top (4:3 is 614 dp
	 wide, the two need 690): the points key stands on its own under the money, beside SOHBET, and its
	 plate is left out, where it used to slide over the money's glass. */
Bool pointsBelow( void )
{
	return screenWidthDp() - rightShift() - POINTS_PLATE_INSET < MONEY_PLATE_RIGHT + leftShift() + 4.0f;
}

const Real POINTS_KEY_WIDTH = POINTS_KEY_INSET - POINTS_KEY_RIGHT_INSET;

Bool laneMatch( void );

/* B's tray on the side's art (hud_touch_android.py's TrayCount and TraySlot, TRAY_CELL_DP each): the count socket and
	 up to three type cells, wider than the shared chip, so the rank key beside it stands SIDE_TRAY_SHIFT further left
	 inside the points plate's old room (review 19-2: one portrait and a loose figure stood for three cells). */
const Real TRAY_CELL_DP = 40.0f, TRAY_CELL_HEIGHT_DP = 44.0f, TRAY_GAP_DP = 2.0f;
const Int TRAY_CELLS = 3;
const Real SIDE_TRAY_WIDTH = TRAY_CELL_DP * (TRAY_CELLS + 1) + TRAY_GAP_DP * TRAY_CELLS;
const Real SIDE_TRAY_SHIFT = 40.0f;
const Real SIDE_POINTS_KEY_WIDTH = 108.0f;		///< the rank key's 64 dp art and its badge, inside the old plate's left edge

Bool sideTray( void )
{
	return !laneMatch() && !watching() && imageNamed( "TouchATrayCount" ) != NULL;
}

Real chipWidth( void )
{
	return sideTray() ? SIDE_TRAY_WIDTH : CHIP_WIDTH;
}

IRegion2D pointsKey( void )
{
	if (pointsBelow())
	{
		return fromTopLeft( boxAt( AFTER_CHAT_LEFT, CHAT_KEY_TOP, AFTER_CHAT_LEFT + POINTS_KEY_WIDTH, CHAT_KEY_TOP + TOP_KEY ) );
	}
	if (sideTray())
	{
		const Real right = screenWidthDp() - POINTS_KEY_RIGHT_INSET - SIDE_TRAY_SHIFT;
		return fromTopRight( boxAt( right - SIDE_POINTS_KEY_WIDTH, TOP_KEY_TOP, right, TOP_KEY_TOP + TOP_KEY ) );
	}
	return fromTopRight( boxAt( screenWidthDp() - POINTS_KEY_INSET, TOP_KEY_TOP, screenWidthDp() - POINTS_KEY_RIGHT_INSET, TOP_KEY_TOP + TOP_KEY ) );
}

/// the player's Tab key where it stands now: after the points key where that stands below the money too
IRegion2D playerTabKey( void )
{
	const Bool chat = InGameChat_communicatorAvailable();
	if (!chat || !pointsBelow())
		return playerTabKeyBeside( chat );
	const Real left = AFTER_CHAT_LEFT + POINTS_KEY_WIDTH + 8.0f;
	return fromTopLeft( boxAt( left, CHAT_KEY_TOP, left + TOP_KEY, CHAT_KEY_TOP + TOP_KEY ) );
}

/// TouchPointsPlate runs under the top right plate, so it is drawn first; standing below, the key alone
IRegion2D pointsPlate( void )
{
	if (pointsBelow())
		return pointsKey();
	const Real left = screenWidthDp() - POINTS_PLATE_INSET;
	return fromTopRight( boxAt( left, 0.0f, left + POINTS_PLATE_WIDTH, POINTS_PLATE_HEIGHT ) );
}

Real topRightPlateLeftDp( void )
{
	return screenWidthDp() - SAFE_SIDE - 4.0f - TOP_KEY - 8.0f - chipWidth() - 4.0f;
}

IRegion2D optionsBox( void )
{
	const Real right = screenWidthDp() - SAFE_SIDE - 4.0f;
	return fromTopRight( boxAt( right - TOP_KEY, TOP_KEY_TOP, right, TOP_KEY_TOP + TOP_KEY ) );
}

IRegion2D chipBox( void )
{
	const Real right = screenWidthDp() - SAFE_SIDE - 4.0f - TOP_KEY - 8.0f;
	return fromTopRight( boxAt( right - chipWidth(), TOP_KEY_TOP, right, TOP_KEY_TOP + TOP_KEY ) );
}

IRegion2D topRightPlate( void )
{
	return fromTopRight( boxAt( topRightPlateLeftDp(), 0.0f, screenWidthDp(), TOP_RIGHT_FOOT ) );
}

/// the left edge of what hangs from the top right: the points plate, or the top right plate once the points stand below
Int topRightClusterLeft( void )
{
	return pointsBelow() ? topRightPlate().lo.x : pointsPlate().lo.x;
}

/* The game modes (the owner, 2026-12-05).  Direct Strike: no top plates; the arc keeps PLACE, UNITS, BUILD
	 (its shop), BAĞLAM (the plot unit under the crosshair) and STOP, the bar's purchases in their fans, and a
	 small read-only chip at the top middle with the money, the income and the wave's clock.  Art of Defense
	 and Apocalypse keep the whole touch HUD; their panel at the top (the waves, the match clock) moves into
	 a window a chip right of the money opens. */
Bool laneMatch( void )
{
	return DirectStrikeHud_touchSeated();
}

enum ModeWindow { MODE_WINDOW_NONE, MODE_WINDOW_AOD, MODE_WINDOW_APOCALYPSE };

/// the window this match's mode has, and the desktop draws its panel for this player: none for a watcher
ModeWindow modeWindow( void )
{
	if (watching())
		return MODE_WINDOW_NONE;
	if (TheAodDirector != NULL && TheAodDirector->isActive() && !TheAodDirector->isOver())
		return MODE_WINDOW_AOD;
	if (MatchClock_wanted())
		return MODE_WINDOW_APOCALYPSE;
	return MODE_WINDOW_NONE;
}

Bool theModeWindowOpen = FALSE;

Bool modeWindowShown( void )
{
	return theModeWindowOpen && modeWindow() != MODE_WINDOW_NONE;
}

const Real MODE_CHIP_WIDTH = 132.0f;

/// the mode's chip: right of the money's plate on the top row, as wide as the room before the points allows
IRegion2D modeChipBox( void )
{
	const Real left = MONEY_PLATE_RIGHT + 8.0f;
	IRegion2D box = fromTopLeft( boxAt( left, TOP_KEY_TOP, left + MODE_CHIP_WIDTH, TOP_KEY_TOP + TOP_KEY ) );
	box.hi.x = min( box.hi.x, topRightClusterLeft() - px( 8.0f ) );
	return box;
}

/// Direct Strike's chip, the money, the income and the wave's clock, at the top middle
IRegion2D laneInfoBox( void )
{
	const Real middle = screenWidthDp() / 2.0f;
	return fromTopLeft( boxAt( middle - 150.0f, TOP_KEY_TOP, middle + 150.0f, TOP_KEY_TOP + TOP_KEY ) );
}

/* Where a fan's title plate may stand: between the money's plate and what hangs from the top right, 8 dp
	 off each (110 dp at 16:9, 72 at 4:3, 315 at 20:9), or in Direct Strike under its strip, which has no
	 money plate.  The superweapon clocks hang in the same span; the title is drawn over them while a fan
	 with no room for its lit tag or an aimed power is up, and they show again as it goes. */
IRegion2D titleSlot( void )
{
	if (laneMatch())
	{
		IRegion2D slot = laneInfoBox();
		slot.lo.y = slot.hi.y;
		slot.hi.y = slot.lo.y + px( TITLE_HEIGHT );
		return slot;
	}
	IRegion2D slot = fromTopLeft( boxAt( 0.0f, 0.0f, 0.0f, TITLE_HEIGHT ) );
	slot.lo.x = moneyPlate().hi.x + px( 8.0f );
	slot.hi.x = max( slot.lo.x, topRightClusterLeft() - px( 8.0f ) );
	return slot;
}

/// the wheel's art is there: a kind of unit's items on ÜRET's wheel start with its factories' rally
Bool rallyOnWheel( void )
{
	return !laneMatch() && imageNamed( "TouchAWheelBed" ) != NULL;
}

/* An arc key not drawn: in Direct Strike the ones it has no use for (nothing of the player's walks on
	 his orders); elsewhere RALLY once the wheel holds it (the reviewer's 18-2, a key off both rails) */
Bool keyHidden( Control control )
{
	if (control == CONTROL_RALLY && rallyOnWheel())
		return TRUE;
	return laneMatch() && (control == CONTROL_SELECT || control == CONTROL_MOVE || control == CONTROL_POWERS
		|| control == CONTROL_RALLY || control == CONTROL_TEAM || control == CONTROL_IDLE);
}

/* The map: square, as large as the safe area holds BIG_MAP_MARGIN in from its top and foot, on the middle
	 of the safe area's width; every screen is wider than tall, so there is room off it to tap either side */
IRegion2D bigMapBox( void )
{
	const Real left = SAFE_SIDE + leftShift(), right = screenWidthDp() - SAFE_SIDE - rightShift();
	const Real top = topShift() + BIG_MAP_MARGIN, foot = screenHeightDp() - footShift() - BIG_MAP_MARGIN;
	const Real size = max( 0.0f, min( right - left, foot - top ) );
	const Real middle = (left + right) / 2.0f;
	const Real down = top + (foot - top - size) / 2.0f;
	return boxAt( middle - size / 2.0f, down, middle + size / 2.0f, down + size );
}

/// ZOOM's track, standing on the stick's right as tall as the stick's ring (the slim rail of the picked look)
IRegion2D zoomTrack( void )
{
	const Real left = STICK_FROM_LEFT + STICK_RADIUS + SLIDER_GAP + leftShift();
	const Real middle = screenHeightDp() - STICK_FROM_BOTTOM - footShift();
	return boxAt( left, middle - STICK_RADIUS, left + SLIDER_THICK, middle + STICK_RADIUS );
}

/// TURN's track, lying under the stick across its width
IRegion2D turnTrack( void )
{
	const Real foot = screenHeightDp() - SAFE_FOOT - footShift();
	return boxAt( STICK_FROM_LEFT - STICK_RADIUS + leftShift(), foot - SLIDER_THICK, STICK_FROM_LEFT + STICK_RADIUS + leftShift(), foot );
}

IRegion2D sliderTrack( Control control ) { return control == CONTROL_ZOOM ? zoomTrack() : turnTrack(); }

/// a spot on a rail round the act key at `degrees` (180 left, 270 up), in dp from the right and the foot
void railSpot( Real degrees, Real rail, Real &fromRight, Real &fromBottom )
{
	const Real angle = degrees * PI / 180.0f;
	fromRight = MAIN_FROM_RIGHT - rail * cosf( angle );
	fromBottom = MAIN_FROM_BOTTOM - rail * sinf( angle );
}

/// the focus area reaches İNŞA's 208 degree slot on the outer rail (16:9, 4:3): the narrow arc, İNŞA at 174
Bool narrowArc( void )
{
	Real fromRight, fromBottom;
	railSpot( theArcDegrees[ CONTROL_BUILD ], OUTER_RAIL, fromRight, fromBottom );
	const Real focusFromRight = screenWidthDp() * (1.0f - FOCUS_ACROSS) / 2.0f;
	const Real focusFoot = screenHeightDp() * (1.0f - FOCUS_DOWN) / 2.0f;
	// a dp to spare for the pixels' rounding
	return fromRight + rightShift() + WHEEL_KEY_RADIUS + 1.0f > focusFromRight
		&& fromBottom + footShift() + WHEEL_KEY_RADIUS + 1.0f > focusFoot;
}

/// an arc key's middle in dp from the right and the foot, before the safe area's shift, and its radius
void arcSpot( Control control, Real &fromRight, Real &fromBottom, Real &radius )
{
	/* Direct Strike draws the shared art, 72 dp keys each wearing a nameplate under it: the rails' spacing is too
		 tight for those plates (UNITS' met STOP's), so a lane match keeps the grid it was proven on before the rails */
	if (laneMatch())
	{
		const Real LANE_MAIN_FROM_RIGHT = SAFE_SIDE + 12.0f + MAIN_RADIUS, LANE_MAIN_FROM_BOTTOM = SAFE_FOOT + 8.0f + MAIN_RADIUS;
		const Real laneFromRight[ ARC_KEYS ] = { LANE_MAIN_FROM_RIGHT, 202.0f, 166.0f, 166.0f, 76.0f, 292.0f, 166.0f, 76.0f, 76.0f };
		const Real laneFromBottom[ ARC_KEYS ] = { LANE_MAIN_FROM_BOTTOM, 62.0f, 182.0f, 262.0f, 182.0f, 62.0f, 342.0f, 262.0f, 342.0f };
		fromRight = laneFromRight[ control ];
		fromBottom = laneFromBottom[ control ];
		radius = control == CONTROL_MAIN ? MAIN_RADIUS : KEY_RADIUS;
		return;
	}
	const Bool narrow = narrowArc();
	switch (control)
	{
		case CONTROL_MAIN:
			fromRight = MAIN_FROM_RIGHT;
			fromBottom = MAIN_FROM_BOTTOM;
			radius = MAIN_RADIUS;
			return;
		case CONTROL_RALLY:
			// over GÜÇLER, a gap between their rims
			railSpot( theArcDegrees[ CONTROL_POWERS ], OUTER_RAIL, fromRight, fromBottom );
			fromBottom += WHEEL_KEY_RADIUS + KEY_GAP + CMD_KEY_RADIUS;
			radius = CMD_KEY_RADIUS;
			return;
		case CONTROL_CONTEXT:
			railSpot( theArcDegrees[ CONTROL_CONTEXT ], OUTER_RAIL, fromRight, fromBottom );
			if (narrow)
				fromRight += 2.0f * WHEEL_KEY_RADIUS + KEY_GAP;		// on the foot, left of İNŞA in its slot
			radius = WHEEL_KEY_RADIUS;
			return;
		case CONTROL_SELECT:
		case CONTROL_MOVE:
		case CONTROL_STOP:
			railSpot( theArcDegrees[ control ], INNER_RAIL, fromRight, fromBottom );
			radius = CMD_KEY_RADIUS;
			return;
		default:
			railSpot( control == CONTROL_BUILD && narrow ? NARROW_BUILD_DEGREES : theArcDegrees[ control ], OUTER_RAIL, fromRight, fromBottom );
			radius = WHEEL_KEY_RADIUS;
			return;
	}
}

void spotOf( Control control, ICoord2D &centre, Int &radius )
{
	const Real dp = dpPixels();
	if (control == CONTROL_STICK || control == CONTROL_TEAM)
	{
		const Bool stick = control == CONTROL_STICK;
		centre.x = REAL_TO_INT( ((stick ? STICK_FROM_LEFT : TEAM_FROM_LEFT) + leftShift()) * dp );
		centre.y = REAL_TO_INT( screenPixelsHigh() - ((stick ? STICK_FROM_BOTTOM : TEAM_FROM_BOTTOM) + footShift()) * dp );
		radius = REAL_TO_INT( (stick ? STICK_RADIUS : WHEEL_KEY_RADIUS) * dp );
		return;
	}
	if (control == CONTROL_ALERT || control == CONTROL_IDLE)
	{
		centre.x = REAL_TO_INT( (ALERT_FROM_LEFT + leftShift()) * dp );
		centre.y = REAL_TO_INT( screenPixelsHigh() - ((control == CONTROL_ALERT ? ALERT_FROM_BOTTOM : IDLE_FROM_BOTTOM) + footShift()) * dp );
		radius = REAL_TO_INT( SMALL_KEY_RADIUS * dp );
		return;
	}
	Real fromRight, fromBottom, keyRadius;
	arcSpot( control, fromRight, fromBottom, keyRadius );
	centre.x = REAL_TO_INT( (screenWidthDp() - fromRight - rightShift()) * dp );
	centre.y = REAL_TO_INT( screenPixelsHigh() - (fromBottom + footShift()) * dp );
	radius = REAL_TO_INT( keyRadius * dp );
}

/// the focus area in pixels: the middle of the screen no key, stick or plate stands in (FOCUS_ACROSS, FOCUS_DOWN)
IRegion2D focusArea( void )
{
	const Real width = (Real)screenPixelsWide(), height = (Real)screenPixelsHigh();
	IRegion2D box;
	box.lo.x = REAL_TO_INT( width * (1.0f - FOCUS_ACROSS) / 2.0f );
	box.hi.x = REAL_TO_INT( width * (1.0f + FOCUS_ACROSS) / 2.0f );
	box.lo.y = REAL_TO_INT( height * (1.0f - FOCUS_DOWN) / 2.0f );
	box.hi.y = REAL_TO_INT( height * (1.0f + FOCUS_DOWN) / 2.0f );
	return box;
}

ICoord2D crosshair( void )
{
	ICoord2D centre = { screenPixelsWide() / 2, screenPixelsHigh() / 2 };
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
	// a mode's window open over the match takes every finger: BACK closes it
	if (modeWindowShown())
		return TouchBox::holds( TouchBox::sheet( FALSE ).back, x, y ) ? CONTROL_MODE_BACK : CONTROL_PLATE;

	// and so does the big map: the map, and off it the dark that closes it
	if (theBigMapOpen && !laneMatch())
		return inside( bigMapBox(), x, y ) ? CONTROL_BIG_MAP : CONTROL_CLOSE;

	// a watcher has no arc and no TAKIM: a finger there is the map's
	const Bool watcher = watching();
	for (Int i = 0; i < ARC_KEYS && !watcher; ++i)
		if (!keyHidden( (Control)i ) && onKey( (Control)i, x, y ))
			return (Control)i;

	// the camera's sliders, beside and under the stick in every match
	if (inside( zoomTrack(), x, y ))
		return CONTROL_ZOOM;
	if (inside( turnTrack(), x, y ))
		return CONTROL_TURN;

	// the left thumb's d-pad, a player's in every match; Direct Strike has no idle units to find
	for (Int key = CONTROL_ALERT; key <= CONTROL_IDLE && !watcher; ++key)
		if (!keyHidden( (Control)key ) && onKey( (Control)key, x, y ))
			return (Control)key;

	if (laneMatch())
	{
		// no plates: the stick, the chat key and the options key
		if (onKey( CONTROL_STICK, x, y ))
			return CONTROL_STICK;
		if (InGameChat_communicatorAvailable() && inside( chatKey(), x, y ))
			return CONTROL_CHAT;
		if (inside( optionsBox(), x, y ))
			return CONTROL_OPTIONS;
		return CONTROL_NONE;
	}

	{
		// TAKIM on the stick's ring first: its reach and the stick's meet where it sits on the ring
		if (!watcher && onKey( CONTROL_TEAM, x, y ))
			return CONTROL_TEAM;
		if (onKey( CONTROL_STICK, x, y ))
			return CONTROL_STICK;
		if (inside( minimapBox(), x, y ))
			return CONTROL_MINIMAP;
		if (inside( topLeftPlate(), x, y ))
			return CONTROL_PLATE;
		if (!watcher && inside( moneyPlate(), x, y ))
			return CONTROL_PLATE;
		if (InGameChat_communicatorAvailable() && inside( chatKey(), x, y ))
			return CONTROL_CHAT;
		if (inside( watcher ? tabKey() : playerTabKey(), x, y ))
			return CONTROL_TAB;
		if (modeWindow() != MODE_WINDOW_NONE && inside( modeChipBox(), x, y ))
			return CONTROL_MODE_CHIP;
		if (!watcher && TheInGameUI->getSelectCount() > 0 && inside( chipBox(), x, y ))
			return CONTROL_SELECTION;
		if (!watcher && inside( pointsKey(), x, y ))
			return CONTROL_POINTS;
		if (!watcher && inside( pointsPlate(), x, y ))
			return CONTROL_PLATE;
	}

	if (inside( optionsBox(), x, y ))
		return CONTROL_OPTIONS;
	if (inside( topRightPlate(), x, y ))
		return CONTROL_PLATE;
	return CONTROL_NONE;
}

/* The chat line while it is open, in pixels: above the soft keyboard across the screen while that
	 shows, else along the foot between the stick and the arc, else (a narrow screen) under the top
	 plates.  Nothing of it under a key, so a finger on it is the line's. */
/// the left edge, in dp, of the reach of the arc keys shown whose reach meets the rows `top` to `foot` (dp)
Real arcLeftDp( Real top, Real foot )
{
	const Real dp = dpPixels();
	Real left = screenWidthDp();
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		if (keyHidden( (Control)i ))
			continue;
		ICoord2D centre;
		Int radius;
		spotOf( (Control)i, centre, radius );
		const Real reach = radius * REACH / dp, x = centre.x / dp, y = centre.y / dp;
		if (y + reach > top && y - reach < foot)
			left = min( left, x - reach );
	}
	return left;
}

IRegion2D chatBar( void )
{
	const Int keyboard = TheDeviceInsets().keyboardTop;
	if (keyboard >= 0)
	{
		const Real foot = keyboard / dpPixels() - CHAT_GAP;
		return boxAt( SAFE_SIDE + leftShift(), foot - CHAT_BAR_HEIGHT, screenWidthDp() - SAFE_SIDE - rightShift(), foot );
	}
	const Real afterStick = STICK_FROM_LEFT + STICK_RADIUS + SLIDER_GAP + SLIDER_THICK + CHAT_GAP + leftShift();
	const Real foot = screenHeightDp() - SAFE_FOOT - footShift();
	const Real beforeArc = arcLeftDp( foot - CHAT_BAR_HEIGHT, foot ) - CHAT_GAP;
	if (beforeArc - afterStick >= CHAT_BAR_LEAST)
		return boxAt( afterStick, foot - CHAT_BAR_HEIGHT, beforeArc, foot );
	// left of the arc's columns, which stand over the main key
	const Real top = keyRowTop() + chatKeySize() + CHAT_GAP + topShift();
	const Real beforeColumns = arcLeftDp( top, top + CHAT_BAR_HEIGHT ) - CHAT_GAP;
	return boxAt( CHAT_KEY_LEFT + leftShift(), top, beforeColumns, top + CHAT_BAR_HEIGHT );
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

/// a building is what is selected: the main key is the rally point and the stop key only cancels a build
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

/// the structure at the crosshair the selection can repair (own or allied, damaged), or none; with the aim assist
Object *repairTarget( void );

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
enum Aim { AIM_NONE, AIM_ENEMY, AIM_CAPTURE, AIM_OWN, AIM_GARRISON };

/// a building infantry can garrison: a civilian one or a bunker, with a seat free or a tunnel's room
Bool garrisonable( const Object *building )
{
	const ContainModuleInterface *contain = building->getContain();
	if (contain == NULL || !building->isKindOf( KINDOF_STRUCTURE ) || (!contain->isGarrisonable() && !contain->isTunnelContain()))
		return FALSE;
	return contain->isTunnelContain() || (Int)contain->getContainCount() < contain->getContainMax();
}
struct Target { Object *obj; Aim aim; };

/* What BAĞLAM makes of one drawable: drawn, and for anything not yours seen now, so nothing here knows
	 more than the screen shows. */
Target classify( Drawable *draw )
{
	Target target = { NULL, AIM_NONE };
	Object *obj = draw != NULL ? draw->getObject() : NULL;
	if (obj == NULL || obj->isEffectivelyDead())
		return target;
	const Player *local = ThePlayerList->getLocalPlayer();
	if (obj->isLocallyControlled())
	{
		// a unit of yours too: its fan holds its upgrades and powers (an Overlord's add-ons), empty for most
		if (!obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !obj->testStatus( OBJECT_STATUS_SOLD ))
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
	else if (garrisonable( obj ))
		target.aim = AIM_GARRISON;
	target.obj = target.aim != AIM_NONE ? obj : NULL;
	return target;
}

/// the one model exactly under the crosshair as the mouse's hover finds it: the main key's target, never snapped
Target targetUnderCrosshair( void )
{
	const ICoord2D centre = crosshair();
	return classify( TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE ) );
}

/// BAĞLAM's target, with the aim assist: the exact pick, else an enemy or a building near the crosshair
Target aimTarget( void );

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
	const Target target = aimTarget();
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

/* The right click's own test (CommandXlat): an attack now or after a drive.  canSelectedObjectsDoAction
	 refuses ACTIONTYPE_ATTACK_OBJECT outright, so asked that way BAĞLAM never offered the selection's attack. */
Bool selectionCanAttack( const Object *target )
{
	if (TheInGameUI->getSelectCount() == 0)
		return FALSE;
	const CanAttackResult result = TheInGameUI->getCanSelectedObjectsAttack( InGameUI::ACTIONTYPE_ATTACK_OBJECT, target, InGameUI::SELECTION_ANY );
	return result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

/// the selection's attack on the enemy under the crosshair, a right click's order
void giveAttack( void )
{
	const Target target = aimTarget();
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
	const Target target = aimTarget();
	if (target.aim != AIM_ENEMY)
		return;
	const Kinds kinds = readyAircraft( target.obj );
	const Kind *chosen = kind != NULL ? kindOf( kinds, kind ) : mostReady( kinds );
	if (chosen != NULL)
		sendAircraft( target.obj, chosen->nearest );
}

/* The logic's selected group back on the selection the player sees after a select-and-restore order,
	 or none (boardIntoContainer's pattern, CommandXlat.cpp). */
void restoreSelection( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
	{
		TheMessageStream->appendMessage( GameMessage::MSG_DESTROY_SELECTED_GROUP );
		return;
	}
	GameMessage *back = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND );
	back->appendBooleanArgument( TRUE );
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
		if ((*it)->getObject() != NULL)
			back->appendObjectIDArgument( (*it)->getObject()->getID() );
}

/// the logic's selected group made `ids` alone for the order after it, without the selection's voice
void groupAlone( const std::vector< ObjectID > &ids )
{
	GameMessage *alone = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND );
	alone->appendBooleanArgument( TRUE );
	for (size_t i = 0; i < ids.size(); ++i)
		alone->appendObjectIDArgument( ids[ i ] );
}

/// one infantry of yours free to garrison a building, and how far from it
struct Rider { Real distance; ObjectID id; };
struct Riders { const Object *building; std::vector< Rider > found; };

bool nearerRider( const Rider &a, const Rider &b )
{
	return a.distance < b.distance || (a.distance == b.distance && a.id < b.id);
}

/* An infantry of yours counts when it stands free (in nothing), is not already sent in, and the
	 game's own test of a right click (CommandXlat) says it may go into this building now. */
void countRiders( Object *obj, void *userData )
{
	Riders *riders = (Riders *)userData;
	if (!obj->isKindOf( KINDOF_INFANTRY ) || !obj->isSelectable() || obj->isEffectivelyDead() || obj->getContainedBy() != NULL)
		return;
	if (unitClaimed( obj->getID() ) || !TheActionManager->canEnterObject( obj, riders->building, CMD_FROM_PLAYER, CHECK_CAPACITY ))
		return;
	const Rider rider = { distanceSquared( obj, riders->building ), obj->getID() };
	riders->found.push_back( rider );
}

/// the infantry able to garrison `building`, nearest first
std::vector< Rider > readyRiders( const Object *building )
{
	forgetClaims();
	Riders riders;
	riders.building = building;
	ThePlayerList->getLocalPlayer()->iterateObjects( countRiders, &riders );
	std::sort( riders.found.begin(), riders.found.end(), nearerRider );
	return riders.found;
}

/// seats free in `building`; a tunnel's room has no end, so it takes one at a time
Int seatsFree( const Object *building )
{
	const ContainModuleInterface *contain = building->getContain();
	return contain->isTunnelContain() ? 1 : max( 0, contain->getContainMax() - (Int)contain->getContainCount() );
}

/* `count` infantry of `kind` (any when NULL) into the building under the crosshair, the nearest
	 first, 0 as many as it has seats: the passengers made the group, MSG_ENTER, the selection put back.
	 Read again on the tick, so who goes is who can then. */
void giveGarrison( const ThingTemplate *kind, Int count )
{
	const Target target = aimTarget();
	if (target.obj == NULL || !garrisonable( target.obj ))
		return;
	if (count <= 0)
		count = seatsFree( target.obj );
	const std::vector< Rider > riders = readyRiders( target.obj );
	std::vector< ObjectID > going;
	DrawableList voices;
	for (size_t i = 0; i < riders.size() && (Int)going.size() < count; ++i)
	{
		Object *obj = TheGameLogic->findObjectByID( riders[ i ].id );
		if (obj == NULL || (kind != NULL && !obj->getTemplate()->isEquivalentTo( kind )))
			continue;
		going.push_back( riders[ i ].id );
		claim( riders[ i ].id, target.obj->getID() );
		if (obj->getDrawable() != NULL)
			voices.push_back( obj->getDrawable() );
	}
	if (going.empty())
		return;
	PickAndPlayInfo info;
	info.m_drawTarget = target.obj->getDrawable();
	pickAndPlayUnitVoiceResponse( &voices, GameMessage::MSG_ENTER, &info );
	groupAlone( going );
	GameMessage *enter = TheMessageStream->appendMessage( GameMessage::MSG_ENTER );
	enter->appendObjectIDArgument( going.front() );
	enter->appendObjectIDArgument( target.obj->getID() );
	restoreSelection();
}

/// a damaged building of yours, which a builder mends; a unit is mended at a repair bay, never by a dozer
Bool repairable( const Object *obj )
{
	const BodyModuleInterface *body = obj->getBodyModule();
	return obj->isKindOf( KINDOF_STRUCTURE ) && body != NULL && body->getHealth() < body->getMaxHealth();
}

/// the bar's checks before it offers Sell
Bool sellable( const Object *obj )
{
	return !obj->testStatus( OBJECT_STATUS_SOLD ) && AIGroup::mayPlayerSell( obj );
}

/// a builder the logic picks repairs `building`, nobody selected
void giveRepair( ObjectID building )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_REPAIR );
	msg->appendObjectIDArgument( building );
	msg->appendBooleanArgument( TRUE );
}

void giveSell( ObjectID building )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SELL );
	msg->appendObjectIDArgument( building );
}

/// MSG_EVACUATE empties the logic's selected group, so `building` is that group for the one order
void giveEvacuate( ObjectID building )
{
	groupAlone( std::vector< ObjectID >( 1, building ) );
	TheMessageStream->appendMessage( GameMessage::MSG_EVACUATE );
	restoreSelection();
}

/// a research press: `button`'s upgrade in `building`
void giveUpgrade( ObjectID building, const CommandButton *button )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_QUEUE_UPGRADE );
	msg->appendObjectIDArgument( building );
	msg->appendIntegerArgument( button->getUpgradeTemplate()->getUpgradeNameKey() );
}

/// a JOB_CANCEL item's entry taken back, refund and all: the production strip's cancel, the producer named
void giveCancel( const Item &item )
{
	GameMessage *msg = TheMessageStream->appendMessage( item.category == 0 ? GameMessage::MSG_CANCEL_UNIT_CREATE : GameMessage::MSG_CANCEL_UPGRADE );
	msg->appendIntegerArgument( item.value );
	msg->appendObjectIDArgument( item.object );
}

/// the bar's press of a power that wants no target (a battle plan): used by `holder` alone, nobody selected
void giveAbility( ObjectID holder, const CommandButton *button )
{
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_DO_SPECIAL_POWER );
	msg->appendIntegerArgument( button->getSpecialPowerTemplate()->getID() );
	msg->appendIntegerArgument( button->getOptions() );
	msg->appendObjectIDArgument( holder );
}

/* Money sent to a queue the logic has not read yet.  A network match runs an order the run-ahead's
	 frames late, and the queue shows nothing until then: without this a unit held for two seconds at
	 240 ms ping sends eleven orders for eight units (ANDROID-SMART-COMMANDS.md, "Üret"). */
struct Spent { Int cost; UnsignedInt frame; };
enum { SPENT_MOST = 32 };
Spent theSpent[ SPENT_MOST ];
Int theSpentCount = 0;

Int moneyOnTheWay( void )
{
	const UnsignedInt lands = TheNetwork != NULL ? TheNetwork->getRunAhead() : 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	Int total = 0;
	for (Int i = 0; i < theSpentCount; )
	{
		// a frame ahead of now is a past match's or a loaded game's, never money on the way
		if (now > theSpent[ i ].frame + lands || theSpent[ i ].frame > now)
			theSpent[ i ] = theSpent[ --theSpentCount ];
		else
			total += theSpent[ i++ ].cost;
	}
	return total;
}

/// a hotkey squad's live members and its commonest type, for TAKIM's items
struct TeamLook { Int count; const ThingTemplate *most; };
TeamLook lookAtTeam( Int squad );

/* One `thing` queued, in `factory` or the one the logic picks, born into TAKIM's lit team.  The
	 group panel's sender cuts it to the bank and the free slots as the logic stands; what is still on
	 its way is cut here, silently, so only the first press of a short purse says so.  The logic drops
	 a squad with a named factory and a squad with nobody alive (GameLogicDispatch, the
	 MSG_QUEUE_UNIT_FOR_GROUP case), so neither goes out: a named factory queues plain, and a lit team
	 that has died goes dark. */
void queueUnit( const ThingTemplate *thing, ObjectID factory )
{
	Player *player = ThePlayerList->getLocalPlayer();
	const Int cost = thing->calcCostToBuild( player );
	const Int onTheWay = moneyOnTheWay();
	if (onTheWay > 0 && (Int)player->getMoney()->countMoney() < onTheWay + cost)
		return;
	if (theLitTeam >= 0 && lookAtTeam( theLitTeam ).count == 0)
		theLitTeam = -1;
	const Int sent = GroupPanel_queueUnit( thing, factory != INVALID_ID ? -1 : theLitTeam, factory );
	if (sent > 0 && theSpentCount < SPENT_MOST)
	{
		const Spent spent = { cost * sent, TheGameLogic->getFrame() };
		theSpent[ theSpentCount++ ] = spent;
	}
}

/// how many of a unit or an upgrade wait in line, and how far the one under way at a line's head is
struct LineLook { const ThingTemplate *thing; const UpgradeTemplate *upgrade; Int count; Real progress; };

void lookAtLine( Object *obj, void *userData )
{
	LineLook *look = (LineLook *)userData;
	ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
	if (production == NULL)
		return;
	const ProductionEntry *head = production->firstProduction();
	for (const ProductionEntry *entry = head; entry != NULL; entry = production->nextProduction( entry ))
	{
		const ThingTemplate *made = entry->getProductionObject();
		const Bool same = look->upgrade != NULL ? entry->getProductionUpgrade() == look->upgrade
			: made != NULL && made->isEquivalentTo( look->thing );
		if (!same)
			continue;
		++look->count;
		if (entry == head)
			look->progress = max( look->progress, entry->getPercentComplete() / 100.0f );
	}
}

/// an item's badge and progress arc from `factory`'s line, or every line of yours with NULL
void showLine( Item &item, Object *factory )
{
	const Bool unit = item.job == JOB_QUEUE_UNIT;
	LineLook look = { unit ? item.thing : NULL, unit ? NULL : item.button->getUpgradeTemplate(), 0, -1.0f };
	if (factory != NULL)
		lookAtLine( factory, &look );
	else
		ThePlayerList->getLocalPlayer()->iterateObjects( lookAtLine, &look );
	item.badge = look.count > 0 ? look.count : -1;
	item.progress = look.progress;
}

/// a building of yours that sets a rally point (KINDOF_AUTO_RALLYPOINT, the desktop's test), standing and working
Bool rallies( const Object *obj )
{
	return obj->isKindOf( KINDOF_STRUCTURE ) && obj->isKindOf( KINDOF_AUTO_RALLYPOINT ) && obj->isLocallyControlled()
		&& !obj->isEffectivelyDead() && !obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !obj->testStatus( OBJECT_STATUS_SOLD );
}

/// TOPLANMA's kinds; RALLY_ALL is every building that rallies
enum RallyGroup { RALLY_ALL = -1, RALLY_BARRACKS, RALLY_FACTORY, RALLY_AIRFIELD, RALLY_GROUPS };

Int rallyGroupOf( const Object *obj )
{
	if (obj->isKindOf( KINDOF_FS_BARRACKS ))
		return RALLY_BARRACKS;
	if (obj->isKindOf( KINDOF_FS_WARFACTORY ))
		return RALLY_FACTORY;
	return obj->isKindOf( KINDOF_FS_AIRFIELD ) ? RALLY_AIRFIELD : RALLY_ALL;
}

struct Rally { Int group; Coord3D at; Int counts[ RALLY_GROUPS ]; Int any; };

void rallyOne( Object *obj, void *userData )
{
	Rally *rally = (Rally *)userData;
	if (!rallies( obj ) || (rally->group != RALLY_ALL && rallyGroupOf( obj ) != rally->group))
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SET_RALLY_POINT );
	msg->appendObjectIDArgument( obj->getID() );
	msg->appendLocationArgument( rally->at );
}

/// the buildings of `group` rally on the ground under the crosshair, selected or not
void giveRally( Int group )
{
	const ICoord2D centre = crosshair();
	Rally rally;
	rally.group = group;
	if (TheTacticalView->screenToTerrain( &centre, &rally.at ))
		ThePlayerList->getLocalPlayer()->iterateObjects( rallyOne, &rally );
}

void countRally( Object *obj, void *userData )
{
	Rally *rally = (Rally *)userData;
	if (!rallies( obj ))
		return;
	++rally->any;
	const Int group = rallyGroupOf( obj );
	if (group != RALLY_ALL)
		++rally->counts[ group ];
}

TeamLook lookAtTeam( Int squad )
{
	TeamLook look = { 0, NULL };
	Squad *members = ThePlayerList->getLocalPlayer()->getHotkeySquad( squad, ThePlayerList->getLocalSeat() );
	if (members == NULL)
		return look;
	enum { TYPES_MOST = 16 };
	const ThingTemplate *types[ TYPES_MOST ];
	Int counts[ TYPES_MOST ];
	Int typeCount = 0, best = 0;
	const VecObjectID &ids = members->getObjectIDs();
	for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
	{
		const Object *obj = TheGameLogic->findObjectByID( *it );
		if (obj == NULL || obj->isEffectivelyDead())
			continue;
		++look.count;
		Int type = 0;
		while (type < typeCount && !types[ type ]->isEquivalentTo( obj->getTemplate() ))
			++type;
		if (type == typeCount)
		{
			if (typeCount >= TYPES_MOST)
				continue;
			types[ typeCount ] = obj->getTemplate();
			counts[ typeCount++ ] = 0;
		}
		if (++counts[ type ] > best)
		{
			best = counts[ type ];
			look.most = types[ type ];
		}
	}
	return look;
}

/// the number keys' order, 1 to 9 then 0
Int teamAt( Int place )
{
	return (place + 1) % NUM_HOTKEY_SQUADS;
}

/// the first team with nobody alive in it, -1 when all ten have someone
Int firstFreeTeam( void )
{
	for (Int place = 0; place < NUM_HOTKEY_SQUADS; ++place)
		if (lookAtTeam( teamAt( place ) ).count == 0)
			return teamAt( place );
	return -1;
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
	item.value = 0;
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
	item.shortName.clear();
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

/* A garrison's items: as many as fit (not for a tunnel, whose room has no end), one of any kind,
	 and one of each kind, each with how many stand ready. */
void fillGarrison( const Object *building, Fan &fan )
{
	const std::vector< Rider > riders = readyRiders( building );
	if (riders.empty())
		return;
	Kinds kinds;
	kinds.target = building;
	kinds.count = 0;
	for (size_t i = 0; i < riders.size(); ++i)
		countKind( kinds, TheGameLogic->findObjectByID( riders[ i ].id ) );
	if (!building->getContain()->isTunnelContain())
	{
		Item &fill = addItem( fan, JOB_GARRISON, word( "GUI:TouchFill" ), GLYPH_GARRISON );
		fill.badge = min( (Int)riders.size(), seatsFree( building ) );
	}
	if (kinds.count > 1)
		addItem( fan, JOB_GARRISON, word( "GUI:TouchOne" ), GLYPH_INFANTRY ).category = 1;
	addKinds( fan, JOB_GARRISON, kinds, GLYPH_INFANTRY );
	for (Int i = fan.count - kinds.count; i < fan.count; ++i)
		fan.items[ i ].category = 1;
}

/// the categories of your own building's (or unit's) fan
enum OwnGroup { OWN_UNITS, OWN_UPGRADES, OWN_ABILITIES, OWN_GARRISON };

/// a power the bar fires at a press, with no target to pick: a Strategy Center's battle plans
Bool untargetedPower( const CommandButton *button )
{
	return button->getCommandType() == GUI_COMMAND_SPECIAL_POWER && button->getSpecialPowerTemplate() != NULL
		&& !BitTest( button->getOptions(), COMMAND_OPTION_NEED_TARGET );
}

/* `building`'s units, its upgrades or its untargeted powers (`group`), read off its command set as the
	 bar would show them, each with its availability there, its line and its price, nobody selected.  The
	 power the building has on now (the battle plan it stands in) is shown dimmed. */
void addOwnButtons( Fan &fan, Object *building, Int group )
{
	const CommandSet *set = TheControlBar->findCommandSet( building->getCommandSetString() );
	if (set == NULL)
		return;
	Player *player = ThePlayerList->getLocalPlayer();
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton( i );
		if (button == NULL)
			continue;
		const GUICommandType type = button->getCommandType();
		const Bool unit = type == GUI_COMMAND_UNIT_BUILD && button->getThingTemplate() != NULL
			&& GroupPanel_isPlayerBuildButton( type, button->getOptions(), TRUE );
		const Bool upgrade = (type == GUI_COMMAND_OBJECT_UPGRADE || type == GUI_COMMAND_PLAYER_UPGRADE) && button->getUpgradeTemplate() != NULL;
		const Bool wanted = group == OWN_UNITS ? unit : group == OWN_UPGRADES ? upgrade : untargetedPower( button );
		if (!wanted)
			continue;
		const CommandAvailability now = TheControlBar->getButtonAvailability( button, building );
		if (now == COMMAND_HIDDEN || (upgrade && now == COMMAND_ACTIVE))
			continue;
		if (group == OWN_ABILITIES)
		{
			Item &power = addItem( fan, JOB_ABILITY, TheGameText->fetch( button->getTextLabel() ), GLYPH_POWERS, button->getButtonImage() );
			power.button = button;
			power.object = building->getID();
			power.usable = now == COMMAND_AVAILABLE;
			continue;
		}
		Item &item = unit
			? addItem( fan, JOB_QUEUE_UNIT, button->getThingTemplate()->getDisplayName(), GLYPH_PRODUCE, button->getButtonImage() )
			: addItem( fan, JOB_QUEUE_UPGRADE, TheGameText->fetch( button->getUpgradeTemplate()->getDisplayNameLabel() ), GLYPH_UPGRADE,
				button->getButtonImage() );
		item.thing = button->getThingTemplate();
		item.button = button;
		item.object = building->getID();
		item.cost = unit ? item.thing->calcCostToBuild( player ) : button->getUpgradeTemplate()->calcCostToBuild( player );
		item.usable = now == COMMAND_AVAILABLE;
		showLine( item, building );
	}
}

/* Your own building's or unit's fan: its units, its upgrades (an Overlord's add-ons), its untargeted
	 powers (a Strategy Center's battle plans), a garrison, repair while a building is damaged, sale, and
	 the way out while it holds anyone. */
void fillOwn( Object *building, const Item *category, Fan &fan )
{
	if (category != NULL)
	{
		if (category->category == OWN_GARRISON)
			fillGarrison( building, fan );
		else
			addOwnButtons( fan, building, category->category );
		return;
	}
	const Int groups[] = { OWN_UNITS, OWN_UPGRADES, OWN_ABILITIES };
	const char *const words[] = { "GUI:TouchUnitList", "GUI:TouchUpgrades", "GUI:TouchAbilities" };
	const Glyph glyphs[] = { GLYPH_UNITS, GLYPH_UPGRADE, GLYPH_POWERS };
	for (Int i = 0; i < (Int)( sizeof( groups ) / sizeof( groups[ 0 ] ) ); ++i)
	{
		Fan some;
		some.count = 0;
		addOwnButtons( some, building, groups[ i ] );
		if (some.count > 0)
			addItem( fan, JOB_OPEN, word( words[ i ] ), glyphs[ i ] ).category = groups[ i ];
	}
	if (garrisonable( building ) && !readyRiders( building ).empty())
		addItem( fan, JOB_OPEN, word( "GUI:TouchGarrison" ), GLYPH_GARRISON ).category = OWN_GARRISON;
	if (repairable( building ))
		addItem( fan, JOB_REPAIR, word( "GUI:TouchRepair" ), GLYPH_REPAIR ).object = building->getID();
	if (sellable( building ))
		addItem( fan, JOB_SELL, word( "GUI:TouchSell" ), GLYPH_SELL ).object = building->getID();
	const ContainModuleInterface *contain = building->getContain();
	if (contain != NULL && contain->getContainCount() > 0)
		addItem( fan, JOB_EVACUATE, word( "GUI:TouchEvacuate" ), GLYPH_EVACUATE ).object = building->getID();
}

/* FORCE's target: what a Ctrl click at the crosshair would force fire on, by the desktop's own pick and test
	 (CommandXlat's evaluateForceAttack), the ground when nothing is there.  BAĞLAM's snapped target first, so
	 FORCE fires on the thing the fan is ringed round.  Never an enemy, whose attack BAĞLAM's ATTACK already
	 gives.  FALSE when the selection can force fire on neither. */
Bool forceTarget( Drawable **draw, Coord3D *world )
{
	*draw = NULL;
	if (TheInGameUI->getSelectCount() == 0 || !TheInGameUI->areSelectedObjectsControllable())
		return FALSE;
	const ICoord2D centre = crosshair();
	if (!TheTacticalView->screenToTerrain( &centre, world ))
		return FALSE;
	const Target aimed = aimTarget();
	Drawable *picked = aimed.obj != NULL ? aimed.obj->getDrawable()
		: TheTacticalView->pickDrawable( &centre, TRUE, (PickType)getPickTypesForContext( TRUE ) );
	if (picked != NULL && (picked->getObject() == NULL || classify( picked ).aim == AIM_ENEMY))
		return FALSE;
	if (TheGameClient->evaluateForceAttack( picked, world, CommandTranslator::EVALUATE_ONLY ) == GameMessage::MSG_INVALID)
		return FALSE;
	*draw = picked;
	return TRUE;
}

/// the selection holds something that walks or flies, which ROUTE's points are for
Bool selectionMoves( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || !TheInGameUI->areSelectedObjectsControllable())
		return FALSE;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
	{
		const Object *obj = (*it)->getObject();
		if (obj != NULL && !obj->isKindOf( KINDOF_STRUCTURE ) && !obj->isKindOf( KINDOF_IMMOBILE ))
			return TRUE;
	}
	return FALSE;
}

/* The two orders a mouse gives with a key held, at the end of BAĞLAM's fan: FORCE, Ctrl's force fire on the
	 crosshair's own building, a bridge, a neutral or the bare ground; ROUTE over the ground, Alt's waypoint
	 mode, which stays on until ROUTE is lifted on again.  Neither lights BAĞLAM (contextLook). */
void addKeyOrders( const Target &target, Fan &fan )
{
	Drawable *draw = NULL;
	Coord3D world;
	if (forceTarget( &draw, &world ))
		addItem( fan, JOB_FORCE, word( "GUI:TouchForce" ), GLYPH_ATTACK );
	if (target.aim == AIM_NONE && (selectionMoves() || TheInGameUI->isInWaypointMode()))
		addItem( fan, JOB_ROUTE, word( "GUI:TouchRoute" ), GLYPH_RALLY );
}

/// FORCE lifted on: the desktop's own Ctrl click at the crosshair, its voice and a route's queue mark with it
void giveForce( void )
{
	Drawable *draw = NULL;
	Coord3D world;
	if (forceTarget( &draw, &world ))
		TheGameClient->evaluateForceAttack( draw, &world, CommandTranslator::DO_COMMAND );
}

/// ROUTE lifted on: Alt pressed or let go, the desktop's own messages
void toggleRoute( void )
{
	TheMessageStream->appendMessage( TheInGameUI->isInWaypointMode() ? GameMessage::MSG_META_END_WAYPOINTS : GameMessage::MSG_META_BEGIN_WAYPOINTS );
}

/* BAĞLAM's items for what the crosshair is on.  Over an enemy the selection's attack, each kind of
	 aircraft ready for it and, at a building, each kind of infantry that can take it; over a building
	 to take, the infantry; over one to garrison, the infantry that fit; over your own, its fan.  FORCE
	 and ROUTE close it where they serve. */
void addContextTargets( const Target &target, Fan &fan );
void fillContext(const Target &target, const Item *category, Fan &fan )
{
	if (target.aim == AIM_OWN)
	{
		fillOwn( target.obj, category, fan );
		if (category == NULL)
			addKeyOrders( target, fan );
		return;
	}
	if (category != NULL)
		return;
	addContextTargets( target, fan );
	addKeyOrders( target, fan );
}

/// BAĞLAM's items for a target not yours: fillContext's first part
void addContextTargets( const Target &target, Fan &fan )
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
		case AIM_GARRISON:
			fillGarrison( target.obj, fan );
			break;
		default:
			break;
	}
}

/* `all`'s items under level one's categories, each item's `category` naming its group, the groups
	 named by `words` and drawn by `glyphs`; a list in one group only stands on level one itself.  With
	 `category` the items of that group. */
void fillGrouped( Fan &fan, const Fan &all, Int groupCount, const char *const *words, const Glyph *glyphs, const Item *category )
{
	enum { GROUPS_MOST = 8 };
	Bool used[ GROUPS_MOST ] = { FALSE };
	Int usedCount = 0;
	for (Int i = 0; i < all.count; ++i)
	{
		const Int group = all.items[ i ].category;
		if (category != NULL && group == category->category)
			fan.items[ fan.count < FAN_MOST ? fan.count++ : FAN_MOST - 1 ] = all.items[ i ];
		if (!used[ group ])
		{
			used[ group ] = TRUE;
			++usedCount;
		}
	}
	if (category != NULL)
		return;
	// the wheel always stands its groups on the inner ring, one group too (Direct Strike's lists never come here)
	if (usedCount <= 1 && imageNamed( "TouchAWheelBed" ) == NULL)
	{
		fan = all;
		return;
	}
	for (Int group = 0; group < groupCount; ++group)
		if (used[ group ])
		{
			Item &item = addItem( fan, JOB_OPEN, word( words[ group ] ), glyphs[ group ] );
			item.category = group;
			const AsciiString shortKey = nameWith( words[ group ], "_Short" );
			if (UIStyle::hasText( shortKey.str() ))
				item.shortName = word( shortKey.str() );
		}
}

/// ÜRET's kinds of unit, which are its kinds of factory (in RallyGroup's order); UNITS_QUEUE is its CANCEL,
/// every line's entries
enum UnitGroup { UNITS_INFANTRY, UNITS_VEHICLES, UNITS_AIRCRAFT, UNIT_GROUPS, UNITS_QUEUE = UNIT_GROUPS };
static_assert( (Int)UNITS_INFANTRY == (Int)RALLY_BARRACKS && (Int)UNITS_VEHICLES == (Int)RALLY_FACTORY
	&& (Int)UNITS_AIRCRAFT == (Int)RALLY_AIRFIELD, "a kind of unit names its kind of factory's rally" );

void fillRally( Fan &fan );

/// on the wheel a kind of unit's items start with TOPLANMA for its kind of factory, since RALLY left the arc
void addFactoryRally( Fan &fan, Int group )
{
	Fan rallies;
	rallies.count = 0;
	fillRally( rallies );
	for (Int i = 0; i < rallies.count; ++i)
		if (rallies.items[ i ].category == group)
			fan.items[ fan.count++ ] = rallies.items[ i ];
}
const char *const theUnitGroupWords[ UNIT_GROUPS ] = { "GUI:TouchInfantry", "GUI:TouchVehicles", "GUI:TouchAircraft" };
const Glyph theUnitGroupGlyphs[ UNIT_GROUPS ] = { GLYPH_INFANTRY, GLYPH_PRODUCE, GLYPH_STRIKE };

Int unitGroupOf( const ThingTemplate *thing )
{
	if (thing->isKindOf( KINDOF_INFANTRY ))
		return UNITS_INFANTRY;
	return thing->isKindOf( KINDOF_AIRCRAFT ) ? UNITS_AIRCRAFT : UNITS_VEHICLES;
}

/// İNŞA's categories, from the structure's KindOf (ANDROID-SMART-COMMANDS.md, "İnşa radyali")
enum BuildGroup { BUILD_BASE, BUILD_PRODUCTION, BUILD_DEFENCE, BUILD_SUPPORT, BUILD_GROUPS };
const char *const theBuildGroupWords[ BUILD_GROUPS ] = { "GUI:TouchBase", "GUI:TouchProduction", "GUI:TouchDefence", "GUI:TouchSupport" };
const Glyph theBuildGroupGlyphs[ BUILD_GROUPS ] = { GLYPH_BASE, GLYPH_PRODUCE, GLYPH_DEFENCE, GLYPH_SUPPORT };

Int buildGroupOf( const ThingTemplate *thing )
{
	if (thing->isKindOf( KINDOF_FS_POWER ) || thing->isKindOf( KINDOF_FS_SUPPLY_CENTER ) || thing->isKindOf( KINDOF_COMMANDCENTER )
		|| thing->isKindOf( KINDOF_FS_SUPPLY_DROPZONE ))
		return BUILD_BASE;
	if (thing->isKindOf( KINDOF_FS_BARRACKS ) || thing->isKindOf( KINDOF_FS_WARFACTORY ) || thing->isKindOf( KINDOF_FS_AIRFIELD ))
		return BUILD_PRODUCTION;
	return thing->isKindOf( KINDOF_FS_BASE_DEFENSE ) ? BUILD_DEFENCE : BUILD_SUPPORT;
}

/* One building's line for ÜRET's CANCEL, its last entry first, the head's progress on its arc: what the
	 production strip on the desktop lists and takes back at a right click, the producer named. */
void addLineEntries( Object *obj, void *userData )
{
	Fan &fan = *(Fan *)userData;
	ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
	if (production == NULL || obj->isEffectivelyDead())
		return;
	const ProductionEntry *entries[ FAN_MOST ];
	Int count = 0;
	for (const ProductionEntry *entry = production->firstProduction(); entry != NULL && count < FAN_MOST; entry = production->nextProduction( entry ))
		entries[ count++ ] = entry;
	while (count > 0)
	{
		const ProductionEntry *entry = entries[ --count ];
		const ThingTemplate *made = entry->getProductionType() == PRODUCTION_UNIT ? entry->getProductionObject() : NULL;
		const UpgradeTemplate *upgrade = entry->getProductionType() == PRODUCTION_UPGRADE ? entry->getProductionUpgrade() : NULL;
		if (made == NULL && upgrade == NULL)
			continue;
		Item &item = made != NULL
			? addItem( fan, JOB_CANCEL, made->getDisplayName(), GLYPH_PRODUCE, made->getButtonImage() )
			: addItem( fan, JOB_CANCEL, TheGameText->fetch( upgrade->getDisplayNameLabel() ), GLYPH_UPGRADE, upgrade->getButtonImage() );
		item.thing = made;
		item.object = obj->getID();
		item.category = made != NULL ? 0 : 1;
		item.value = made != NULL ? (Int)entry->getProductionID() : (Int)upgrade->getUpgradeNameKey();
		if (count == 0)
			item.progress = entry->getPercentComplete() / 100.0f;
	}
}

/* ÜRET's fan (`structures` FALSE) or İNŞA's: every unit your factories offer, or every structure your
	 builders do, in their groups.  A unit carries its lines.  While anything of yours is in a line, ÜRET's
	 first level ends in CANCEL (gap 1 of PHONE-HUD-PLAN.md), whose items are every entry, each line's last
	 first: letting go on one takes it back. */
void fillMakeable( const Item *category, Bool structures, Fan &fan )
{
	Player *player = ThePlayerList->getLocalPlayer();
	if (!structures && category != NULL && category->category == UNITS_QUEUE)
	{
		player->iterateObjects( addLineEntries, &fan );
		return;
	}
	std::vector< GroupPanelBuildable > list;
	if (structures)
		GroupPanel_gatherConstructible( player, list );
	else
		GroupPanel_gatherBuildable( player, list );
	Fan all;
	all.count = 0;
	for (size_t i = 0; i < list.size(); ++i)
	{
		const GroupPanelBuildable &entry = list[ i ];
		if (entry.best == COMMAND_HIDDEN)
			continue;
		Item &item = addItem( all, structures ? JOB_PLACE : JOB_QUEUE_UNIT, entry.thing->getDisplayName(),
			structures ? GLYPH_BUILD : GLYPH_PRODUCE, entry.button->getButtonImage() );
		item.category = structures ? buildGroupOf( entry.thing ) : unitGroupOf( entry.thing );
		item.thing = entry.thing;
		item.button = entry.button;
		item.cost = entry.thing->calcCostToBuild( player );
		item.usable = entry.best == COMMAND_AVAILABLE;
	}
	if (structures)
	{
		// BASE draws the power plant's bolt only where it holds one: GLA's base is its command centre and
		// its stashes, never power, so it takes the stash's crates (the builder's crane is İNŞA's own key,
		// open beside it)
		Glyph glyphs[ BUILD_GROUPS ];
		for (Int group = 0; group < BUILD_GROUPS; ++group)
			glyphs[ group ] = theBuildGroupGlyphs[ group ];
		Bool power = FALSE;
		for (Int i = 0; i < all.count && !power; ++i)
			power = all.items[ i ].thing->isKindOf( KINDOF_FS_POWER );
		if (!power)
			glyphs[ BUILD_BASE ] = GLYPH_STASH;
		fillGrouped( fan, all, BUILD_GROUPS, theBuildGroupWords, glyphs, category );
	}
	else
	{
		if (category != NULL && rallyOnWheel())
			addFactoryRally( fan, category->category );
		fillGrouped( fan, all, UNIT_GROUPS, theUnitGroupWords, theUnitGroupGlyphs, category );
	}
	for (Int i = 0; i < fan.count; ++i)
		if (fan.items[ i ].job == JOB_QUEUE_UNIT)
			showLine( fan.items[ i ], NULL );
	if (structures || category != NULL)
		return;
	Fan line;
	line.count = 0;
	player->iterateObjects( addLineEntries, &line );
	if (line.count > 0)
	{
		Item &cancel = addItem( fan, JOB_OPEN, word( "GUI:TouchCancel" ), GLYPH_CLOSE );
		cancel.category = UNITS_QUEUE;
		cancel.badge = line.count;
	}
}

/// what a power on the tray fires from: its most ready holder, as the tray asks
Object *powerHolder( const CommandButton *button )
{
	Player *player = ThePlayerList->getLocalPlayer();
	if (button->getSpecialPowerTemplate() != NULL)
		return player->findMostReadyShortcutSpecialPowerOfType( button->getSpecialPowerTemplate()->getSpecialPowerType() );
	return button->getThingTemplate() != NULL ? player->findAnyExistingObjectWithThingTemplate( button->getThingTemplate() ) : NULL;
}

/* GÜÇLER's fan: the hidden powers tray's buttons as populateSpecialPowerShortcut filled them, bought
	 powers and superweapons, captured ones too, one still charging dimmed with its seconds on the badge;
	 then, while the points plate has points to spend, the promotion screen that spends them (its count
	 on the badge).  So the key is lit by one rule on every side: its fan has something in it. */
void fillPowers( Fan &fan )
{
	for (Int i = 0; i < MAX_SPECIAL_POWER_SHORTCUTS; ++i)
	{
		GameWindow *cell = TheControlBar->getShownPowerShortcut( i );
		if (cell == NULL)
			continue;
		const CommandButton *button = (const CommandButton *)GadgetButtonGetData( cell );
		Object *holder = powerHolder( button );
		const CommandAvailability availability = TheControlBar->getButtonAvailability( button, holder );
		if (availability == COMMAND_HIDDEN)
			continue;
		Item &item = addItem( fan, JOB_POWER, TheGameText->fetch( button->getTextLabel() ), GLYPH_POWERS, button->getButtonImage() );
		item.category = i;
		item.button = button;
		item.usable = availability == COMMAND_AVAILABLE;
		const SpecialPowerModuleInterface *module = holder != NULL && button->getSpecialPowerTemplate() != NULL
			? holder->getSpecialPowerModule( button->getSpecialPowerTemplate() ) : NULL;
		if (module == NULL || item.usable)
			continue;
		// the seconds left on the wall clock, rounded up
		const UnsignedInt frame = TheGameLogic->getFrame();
		item.progress = module->getPercentReady();
		if (module->getReadyFrame() > frame)
			item.badge = (Int)((module->getReadyFrame() - frame + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
	}
	// last, so ringOne stands it at the end farthest from the thumb, the powers nearest
	const Int points = ThePlayerList->getLocalPlayer()->getSciencePurchasePoints();
	if (points > 0)
		addItem( fan, JOB_PROMOTE, word( "GUI:TouchPromote" ), GLYPH_RANK ).badge = points;
}

/// TOPLANMA's fan: every building that rallies, then each kind of factory there is
void fillRally( Fan &fan )
{
	Rally rally;
	rally.group = RALLY_ALL;
	rally.any = 0;
	for (Int group = 0; group < RALLY_GROUPS; ++group)
		rally.counts[ group ] = 0;
	ThePlayerList->getLocalPlayer()->iterateObjects( countRally, &rally );
	if (rally.any == 0)
		return;
	Item &all = addItem( fan, JOB_RALLY, word( "GUI:TouchAll" ), GLYPH_RALLY );
	all.category = RALLY_ALL;
	all.badge = rally.any;
	const char *const words[ RALLY_GROUPS ] = { "GUI:TouchBarracks", "GUI:TouchFactory", "GUI:TouchAirfield" };
	const Glyph glyphs[ RALLY_GROUPS ] = { GLYPH_INFANTRY, GLYPH_PRODUCE, GLYPH_STRIKE };
	for (Int group = 0; group < RALLY_GROUPS; ++group)
		if (rally.counts[ group ] > 0)
		{
			Item &item = addItem( fan, JOB_RALLY, word( words[ group ] ), glyphs[ group ] );
			item.category = group;
			item.badge = rally.counts[ group ];
		}
}

/// TAKIM's fan: the hotkey squads with anyone in them, 1 to 9 then 0, and a new one for the selection
void fillTeams( Fan &fan )
{
	for (Int place = 0; place < NUM_HOTKEY_SQUADS; ++place)
	{
		const Int squad = teamAt( place );
		const TeamLook look = lookAtTeam( squad );
		if (look.count == 0)
			continue;
		UnicodeString number;
		number.format( u"%d", squad );
		Item &item = addItem( fan, JOB_TEAM, number, GLYPH_TEAM, look.most != NULL ? look.most->getButtonImage() : NULL );
		item.category = squad;
		item.badge = look.count;
	}
	if (TheInGameUI->getSelectCount() > 0 && firstFreeTeam() >= 0)
		addItem( fan, JOB_TEAM_NEW, word( "GUI:TouchNewTeam" ), GLYPH_TEAM );
}

/* IDLE's kinds, in its fan's order: the worker key's dozers and workers, the three Next Idle keys' kinds and
	 every idle fighting unit at once.  Each kind's art is the desktop bar's button for it, kept filled by the
	 side's scheme while the bar stands hidden, so the fan wears the side's look. */
enum IdleKind { IDLE_WORKER, IDLE_INFANTRY, IDLE_VEHICLE, IDLE_AIRCRAFT, IDLE_ARMY, IDLE_KINDS };
const GameMessage::Type theIdleKeys[ IDLE_KINDS ] =
{
	GameMessage::MSG_META_SELECT_NEXT_IDLE_WORKER, GameMessage::MSG_META_SELECT_NEXT_IDLE_INFANTRY,
	GameMessage::MSG_META_SELECT_NEXT_IDLE_VEHICLE, GameMessage::MSG_META_SELECT_NEXT_IDLE_AIRCRAFT,
	GameMessage::MSG_META_SELECT_NEXT_IDLE_UNIT
};

const Image *barButtonImage( const char *window )
{
	GameWindow *win = TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( window ) );
	return win != NULL ? win->winGetEnabledImage( 0 ) : NULL;
}

/// how many of each kind stand idle, read once a second: the key's badge and dim, and the fan's counts
const Int *idleCounts( void )
{
	static Int counts[ IDLE_KINDS ] = { 0 };
	static UnsignedInt readAt = 0;
	const UnsignedInt now = Clock_Milliseconds();
	if (readAt != 0 && now - readAt < 1000)
		return counts;
	readAt = now;
	for (Int kind = 0; kind < IDLE_KINDS; ++kind)
		counts[ kind ] = 0;
	counts[ IDLE_WORKER ] = InGameUI::idleWorkerCount();
	KindOfMaskType set[ IDLE_ARMY ], clear[ IDLE_ARMY ];
	for (Int kind = IDLE_INFANTRY; kind < IDLE_ARMY; ++kind)
		InGameUI::idleUnitKinds( theIdleKeys[ kind ], &set[ kind ], &clear[ kind ] );
	for (Object *obj = TheGameLogic->getFirstObject(); obj != NULL; obj = obj->getNextObject())
	{
		if (!InGameUI::isIdleCombatUnit( obj ))
			continue;
		++counts[ IDLE_ARMY ];
		for (Int kind = IDLE_INFANTRY; kind < IDLE_ARMY; ++kind)
			if (obj->isKindOfMulti( set[ kind ], clear[ kind ] ))
				++counts[ kind ];
	}
	return counts;
}

Bool anyIdle( void )
{
	return idleCounts()[ IDLE_WORKER ] > 0 || idleCounts()[ IDLE_ARMY ] > 0;
}

/// IDLE's fan: a kind with none idle stands dim, so the five always sit in the same places
void fillIdle( Fan &fan )
{
	const char *const words[ IDLE_KINDS ] = { "GUI:TouchWorker", "GUI:TouchInfantry", "GUI:TouchVehicles", "GUI:TouchAircraft", "GUI:TouchArmy" };
	const char *const art[ IDLE_KINDS ] = { "ControlBar.wnd:ButtonIdleWorker", "ControlBar.wnd:ButtonIdleInfantry",
		"ControlBar.wnd:ButtonIdleVehicle", "ControlBar.wnd:ButtonIdleAircraft", "ControlBar.wnd:ButtonSelectArmy" };
	const Glyph glyphs[ IDLE_KINDS ] = { GLYPH_BUILD, GLYPH_INFANTRY, GLYPH_PRODUCE, GLYPH_STRIKE, GLYPH_ARMY };
	const Int *counts = idleCounts();
	for (Int kind = 0; kind < IDLE_KINDS; ++kind)
	{
		Item &item = addItem( fan, JOB_IDLE, word( words[ kind ] ), glyphs[ kind ], barButtonImage( art[ kind ] ) );
		item.category = kind;
		item.badge = counts[ kind ] > 0 ? counts[ kind ] : -1;
		item.usable = counts[ kind ] > 0;
	}
}

/// the camera onto what an idle key picked, on every layout: off the screen it would be no use to a thumb
void lookAtPicked( const Object *picked )
{
	if (picked != NULL)
		TheTacticalView->lookAt( picked->getPosition() );
}

/// one of IDLE's kinds: the next idle one of it selected and looked at, or every idle fighting unit (ARMY)
void giveIdle( Int kind )
{
	KindOfMaskType set, clear;
	InGameUI::idleUnitKinds( theIdleKeys[ kind ], &set, &clear );
	if (kind == IDLE_ARMY)
		TheInGameUI->selectAllIdleUnits( set, clear );
	else if (kind == IDLE_WORKER)
		lookAtPicked( TheInGameUI->selectNextIdleWorker() );
	else
		lookAtPicked( TheInGameUI->selectNextIdleUnit( set, clear ) );
}

/// the items of `key`'s fan: level one, or with `category` the items under that level one item
/// a Direct Strike list as fan items: a card's cameo, the rest a glyph; the upgrades a category of their own
void fillLane( Int list, Fan &fan )
{
	DirectStrikeTouchItem items[ FAN_MOST ];
	const Int count = DirectStrikeHud_touchList( list, items, FAN_MOST );
	for (Int i = 0; i < count; ++i)
	{
		const DirectStrikeTouchItem &from = items[ i ];
		Glyph glyph = GLYPH_UPGRADE;
		switch (from.kind)
		{
			case DSTOUCH_TECH:		glyph = GLYPH_UNITS; break;
			case DSTOUCH_INCOME:	glyph = GLYPH_BASE; break;
			case DSTOUCH_SCAN:		glyph = GLYPH_SELECT; break;
			case DSTOUCH_READY:		glyph = GLYPH_ATTACK; break;
			case DSTOUCH_SELL:		glyph = GLYPH_SELL; break;
			default:							break;
		}
		Item &item = addItem( fan, from.kind == DSTOUCH_UPGRADES ? JOB_OPEN : JOB_LANE, from.name, glyph, from.picture );
		item.category = from.kind;
		item.value = from.value;
		item.thing = from.thing;
		item.cost = from.cost;
		item.usable = from.usable;
	}
}

Fan fanOf( Control key, const Item *category )
{
	Fan fan;
	fan.count = 0;
	if (laneMatch())
	{
		switch (key)
		{
			case CONTROL_PRODUCE:	if (category == NULL) fillLane( DSTOUCH_LIST_CARDS, fan ); break;
			case CONTROL_BUILD:		fillLane( category == NULL ? DSTOUCH_LIST_SHOP : DSTOUCH_LIST_UPGRADES, fan ); break;
			case CONTROL_CONTEXT:	if (category == NULL) fillLane( DSTOUCH_LIST_UNIT, fan ); break;
			default:							break;
		}
		return fan;
	}
	switch (key)
	{
		case CONTROL_CONTEXT:	fillContext( aimTarget(), category, fan ); break;
		case CONTROL_PRODUCE:	fillMakeable( category, FALSE, fan ); break;
		case CONTROL_BUILD:		fillMakeable( category, TRUE, fan ); break;
		case CONTROL_POWERS:	if (category == NULL) fillPowers( fan ); break;
		case CONTROL_RALLY:		if (category == NULL) fillRally( fan ); break;
		case CONTROL_TEAM:		if (category == NULL) fillTeams( fan ); break;
		case CONTROL_IDLE:		if (category == NULL) fillIdle( fan ); break;
		default:							break;
	}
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

/* no item of `ring` on the top plates, their keys or the fan's title (the owner's phone, 2026-12-05: İNŞA's
	 top item stood under the points plate, a unit of BAĞLAM's on the selection's well) */
Bool ringClearOfPlates( const Ring &ring )
{
	const Int reach = px( RADIAL_ITEM_RADIUS + RADIAL_CLEARANCE );
	const IRegion2D title = titleSlot();
	const IRegion2D plates[] = { topLeftPlate(), moneyPlate(), pointsPlate(), pointsKey(), topRightPlate(), title,
		InGameChat_communicatorAvailable() ? chatKey() : topLeftPlate(), modeWindow() != MODE_WINDOW_NONE ? modeChipBox() : topLeftPlate(),
		watching() ? topLeftPlate() : playerTabKey() };
	for (Int i = 0; i < ring.count; ++i)
		for (Int j = 0; j < (Int)(sizeof( plates ) / sizeof( plates[ 0 ] )); ++j)
		{
			const IRegion2D &box = plates[ j ];
			const ICoord2D &at = ring.centre[ i ];
			const Int dx = max( box.lo.x, min( at.x, box.hi.x ) ) - at.x;
			const Int dy = max( box.lo.y, min( at.y, box.hi.y ) ) - at.y;
			if (dx * dx + dy * dy < reach * reach)
				return FALSE;
		}
	return TRUE;
}

/// every item of `ring` inside the safe area and, with `plates`, off the top plates
Bool ringOnScreen( const Ring &ring, Bool plates = TRUE )
{
	if (plates && !ringClearOfPlates( ring ))
		return FALSE;
	const Int item = px( RADIAL_ITEM_RADIUS );
	const Int left = px( SAFE_SIDE + leftShift() ) + item, right = (Int)TheDisplay->getWidth() - px( SAFE_SIDE + rightShift() ) - item;
	const Int top = px( RADIAL_TOP + topShift() ) + item, foot = (Int)TheDisplay->getHeight() - px( SAFE_FOOT + footShift() ) - item;
	for (Int i = 0; i < ring.count; ++i)
	{
		const ICoord2D &at = ring.centre[ i ];
		if (at.x < left || at.x > right || at.y < top || at.y > foot)
			return FALSE;
	}
	return TRUE;
}

/// no item of `ring` over the crosshair, where GÜÇLER's power will be aimed
Bool ringClearOfCrosshair( const Ring &ring )
{
	const Real clear = (RADIAL_ITEM_RADIUS + POWERS_CROSSHAIR_CLEAR) * dpPixels();
	for (Int i = 0; i < ring.count; ++i)
		if (distanceBetween( ring.centre[ i ], crosshair() ) < clear)
			return FALSE;
	return TRUE;
}

/// the items in the other order, so the last stands at the other end
void reverseRing( Ring &ring )
{
	for (Int i = 0, j = ring.count - 1; i < j; ++i, --j)
	{
		const ICoord2D centre = ring.centre[ i ];
		const Real angle = ring.angle[ i ];
		ring.centre[ i ] = ring.centre[ j ];
		ring.angle[ i ] = ring.angle[ j ];
		ring.centre[ j ] = centre;
		ring.angle[ j ] = angle;
	}
}

/* Level one: centred on the way to the crosshair, turned the least either way that keeps it on the
	 screen.  GÜÇLER's turns the other way, wider and off the crosshair, so the target stays in sight, its
	 first item (the powers) nearest the thumb and the last (PROMOTE) farthest. */
Ring ringOne( Control key, Int count )
{
	const Bool powers = key == CONTROL_POWERS;
	const ICoord2D origin = keyCentre( key );
	const Real axis = powers ? directionTo( crosshair(), origin ) : directionTo( origin, crosshair() );
	const Real radius = powers ? RADIAL_POWERS_RING : RADIAL_RING;
	const Real step = powers ? 2.0f * asinf( (RADIAL_ITEM_RADIUS + RADIAL_ITEM_GAP * 0.5f) / RADIAL_POWERS_RING ) : RADIAL_STEP_DEGREES * PI / 180.0f;
	const Real degree = PI / 180.0f;
	enum { MOST_TURN = 180 };
	Ring found = layRing( origin, radius * dpPixels(), axis, step, count );
	Bool fits = FALSE;
	for (Int turn = 0; turn <= MOST_TURN && !fits; ++turn)
		for (Int side = 1; side >= -1 && !fits; side -= 2)
		{
			const Ring ring = layRing( origin, radius * dpPixels(), axis + side * turn * degree, step, count );
			if (ringOnScreen( ring ) && (!powers || ringClearOfCrosshair( ring )))
			{
				found = ring;
				fits = TRUE;
			}
		}
	// where no turn keeps off the top plates (a tall fan on a short screen), the safe area alone counts
	for (Int turn = 0; turn <= MOST_TURN && !fits && !powers; ++turn)
		for (Int side = 1; side >= -1 && !fits; side -= 2)
		{
			const Ring ring = layRing( origin, radius * dpPixels(), axis + side * turn * degree, step, count );
			if (ringOnScreen( ring, FALSE ))
			{
				found = ring;
				fits = TRUE;
			}
		}
	/* A screen taller than 16:9 (a 4:3 tablet) stands the crosshair as far from GÜÇLER as the fan's own radius,
		 and no turn of a full fan kept off it: the fan fell off the screen's foot.  A wider fan, its items the
		 same step apart, is tried first, up to 60 dp more; then the screen alone counts, the crosshair's
		 clearance given up, since GÜÇLER's own aim mode moves the fan aside anyway. */
	for (Int pass = 0; pass < 2 && !fits && powers; ++pass)
		for (Real wider = 0.0f; wider <= 60.0f && !fits; wider += 10.0f)
		{
			const Real r = radius + (pass == 0 ? wider : 0.0f);
			const Real s = 2.0f * asinf( (RADIAL_ITEM_RADIUS + RADIAL_ITEM_GAP * 0.5f) / r );
			for (Int turn = 0; turn <= MOST_TURN && !fits; ++turn)
				for (Int side = 1; side >= -1 && !fits; side -= 2)
				{
					const Ring ring = layRing( origin, r * dpPixels(), axis + side * turn * degree, s, count );
					if (ringOnScreen( ring ) && (pass == 1 || ringClearOfCrosshair( ring )))
					{
						found = ring;
						fits = TRUE;
					}
				}
			if (pass == 1)
				break;
		}
	if (powers && found.count > 1
		&& distanceBetween( found.centre[ 0 ], thumbPivot() ) > distanceBetween( found.centre[ found.count - 1 ], thumbPivot() ))
		reverseRing( found );
	return found;
}

/// no level two item over the held key, the main key or a level one item, which stay live under it
Bool ringClear( const Ring &ring, Control key, const Ring &one )
{
	const Real item = RADIAL_ITEM_RADIUS * dpPixels(), gap = RADIAL_CLEARANCE * dpPixels();
	ICoord2D held;
	Int heldRadius;
	spotOf( key, held, heldRadius );
	const ICoord2D main = keyCentre( CONTROL_MAIN );
	for (Int i = 0; i < ring.count; ++i)
	{
		if (distanceBetween( ring.centre[ i ], held ) < heldRadius + item + gap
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
	const Real thumbSide = turnBetween( axis, directionTo( origin, thumbPivot() ) ) < 0.0f ? -1.0f : 1.0f;
	const Real degree = PI / 180.0f;
	enum { MOST_TURN = 180 };
	Ring best = layRing( origin, RADIAL_SECOND_RING * dpPixels(), axis, 2.0f * asinf( 0.5f ), count );
	Real bestFarthest = -1.0f;
	Bool fits = FALSE;
	/* Turned toward the thumb first.  Where that never fits (BAĞLAM's units opening down and right of the
		 key, the thumb's way, ran off the screen's foot and the fan was left there) the other way, and then
		 with the top plates given up; a level spilling off the screen is never kept while one fits. */
	for (Int pass = 0; pass < 3 && bestFarthest < 0.0f; ++pass)
	{
		const Real side = pass == 0 ? thumbSide : -thumbSide;
		for (Real radius = RADIAL_SECOND_RING; radius >= RADIAL_SECOND_SMALLEST && !fits; radius -= RADIAL_SECOND_SHRINK)
		{
			const Real step = 2.0f * asinf( min( 1.0f, (RADIAL_ITEM_RADIUS + RADIAL_ITEM_GAP * 0.5f) / radius ) );
			for (Int turn = 0; turn <= MOST_TURN && !fits; ++turn)
				for (Int way = 0; way < (pass == 2 ? 2 : 1) && !fits; ++way)
				{
					const Ring ring = layRing( origin, radius * dpPixels(), axis + (way == 0 ? side : -side) * turn * degree, step, count );
					if (!ringOnScreen( ring, pass < 2 ) || !ringClear( ring, key, one ))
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

/* The wheel (the look the owner picked, 2026-12-13): a right thumb's fan opens as one quarter disc anchored on the
	 act key, hud_touch_android.py's WheelBed with WheelInner<n> on it, never as loose round items.  The categories
	 stand on the inner ring (INNER_RING: n of 2 to 4 slots between 180 and 270 degrees), a category's items or a
	 flat list on the outer ring's six 15 degree slots (OUTER_RING), each cameo masked to its slot's window, its
	 price at the window's outer end, a lit rim on the slot the finger is on and one callout tag naming it.  The
	 act key under it is the cancel zone.  Every measure is the art's, in dp from the act key's centre. */
const Real WHEEL_INNER_FROM = 66.0f, WHEEL_INNER_TO = 140.0f;
const Real WHEEL_OUTER_FROM = 146.0f, WHEEL_OUTER_TO = 250.0f;
const Real WHEEL_WINDOW_FROM = WHEEL_OUTER_FROM + 5.0f, WHEEL_WINDOW_TO = WHEEL_OUTER_TO - 15.0f;	///< the cameo's window
const Real WHEEL_SLOT_GAP = 1.6f;					///< degrees between two slots, and the window's inset in its slot
const Real WHEEL_REACH = 272.0f;					///< the bed's reach: a tap inside it is the wheel's
const Real WHEEL_LEAVE_KEY = 16.0f;				///< the finger lights nothing until it has gone this far from the key it opened
const Real WHEEL_PRICE_AT = 226.0f;				///< the price's middle, just inside the window's outer end
const Real WHEEL_BADGE_AT = 164.0f;				///< a count's middle, at the window's inner end
const Real WHEEL_CALLOUT_AT = 258.0f;			///< the callout tag's pointer, just past the bed's rim
const UnsignedInt WHEEL_SWITCH_MS = 250;		///< a finger rests this long on another category before it opens
enum { WHEEL_OUTER_SLOTS = 6, WHEEL_INNER_MOST = 4 };

/// the slot `place` of `slots` between 180 and 270 degrees, its two edges in degrees with the gap taken off
void wheelSlot( Int place, Int slots, Real &from, Real &to )
{
	const Real pitch = 90.0f / slots;
	from = 180.0f + pitch * place + WHEEL_SLOT_GAP / 2.0f;
	to = 180.0f + pitch * (place + 1) - WHEEL_SLOT_GAP / 2.0f;
}

/// the inner ring's slots for `count` categories: the art has WheelInner2 to 4
Int wheelInnerSlots( Int count )
{
	return max( 2, min( count, (Int)WHEEL_INNER_MOST ) );
}

/// a wheel's level as a Ring: its origin the act key's centre, each item's centre its slot's middle
Ring wheelRing( const ICoord2D &act, Int count, Bool inner )
{
	Ring ring;
	ring.count = min( count, inner ? (Int)WHEEL_INNER_MOST : (Int)WHEEL_OUTER_SLOTS );
	ring.origin = act;
	const Real middle = inner ? (WHEEL_INNER_FROM + WHEEL_INNER_TO) / 2.0f : (WHEEL_OUTER_FROM + WHEEL_OUTER_TO) / 2.0f;
	ring.radius = middle * dpPixels();
	const Int slots = inner ? wheelInnerSlots( count ) : WHEEL_OUTER_SLOTS;
	for (Int i = 0; i < ring.count; ++i)
	{
		Real from, to;
		wheelSlot( i, slots, from, to );
		ring.angle[ i ] = (from + to) / 2.0f * PI / 180.0f;
		ring.centre[ i ].x = act.x + REAL_TO_INT( ring.radius * cosf( ring.angle[ i ] ) );
		ring.centre[ i ].y = act.y + REAL_TO_INT( ring.radius * sinf( ring.angle[ i ] ) );
	}
	return ring;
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
	Int repeats;							///< units the finger holds on the lit one, queued only when it lets go there
	Real reached;							///< the farthest the held finger has gone from the key, in pixels
	Bool openedFirst;					///< the wheel opened its first category itself, no finger on one yet
	Bool firstOffered;				///< it did so once already: a category closed later (CANCEL emptied) stays closed
};
FanState theFan = { CONTROL_NONE, FALSE, { 0, 0 }, -1, -1, -1, 0, 0, 0.0f, FALSE, FALSE };

/// the power being aimed (AIM), and the mark where the last one went
struct PowerAim { Bool on; Item item; };
PowerAim theAim;
Bool theAimEscape = FALSE;
struct StrikeMark { Coord3D at; Real radius; UnsignedInt since; Bool on; };
StrikeMark theStrike;

Bool aiming( void )
{
	return theAim.on;
}

void openFan( Control key, Bool sticky )
{
	theFan.key = key;
	theFan.sticky = sticky;
	theFan.page[ 0 ] = theFan.page[ 1 ] = 0;
	theFan.opened = -1;
	theFan.litLevel = theFan.litPlace = -1;
	theFan.litSince = Clock_Milliseconds();
	theFan.repeats = 0;
	theFan.reached = 0.0f;
	theFan.openedFirst = FALSE;
	theFan.firstOffered = FALSE;
}

void closeFan( void )
{
	theFan.key = CONTROL_NONE;
	theFan.sticky = FALSE;
}

/* A new match keeps nothing of the last: its lit team, its money on the way, an open fan or the
	 big map.  Seen as the match coming onto the screen, or the logic's frame going back (a match
	 started without the shell in between, a save loaded). */
Bool theMatchWasShown = FALSE;
UnsignedInt theLastFrame = 0;

void noticeNewMatch( void )
{
	const Bool shown = matchShown();
	const UnsignedInt frame = shown ? TheGameLogic->getFrame() : 0;
	if (shown && (!theMatchWasShown || frame < theLastFrame))
	{
		theLitTeam = -1;
		theSpentCount = 0;
		closeFan();
		theAim.on = FALSE;
		theStrike.on = FALSE;
		theBigMapOpen = FALSE;
		theModeWindowOpen = FALSE;
		theSideLogged = FALSE;
		theToastKey = NULL;
	}
	theMatchWasShown = shown;
	theLastFrame = frame;
}

/* The local player's side's sheets, from the template's side, not the base side (Türkiye's base side is
	 USA).  The log names the pair once a match, and again whenever the side changes (a seat taken over),
	 with whether the side's own pieces are there: "MISSING" is the shared art drawn in their place. */
void noticeSide( void )
{
	const Player *local = ThePlayerList != NULL ? ThePlayerList->getLocalPlayer() : NULL;
	const PlayerTemplate *side = local != NULL ? local->getPlayerTemplate() : NULL;
	const char *suffix = TouchControls_sideSuffix( side != NULL ? side->getSide().str() : NULL );
	if (theSideLogged && strcmp( suffix, theSideSuffix ) == 0)
		return;
	theSideSuffix = suffix;
	theSideLogged = TRUE;
	if (suffix[ 0 ] == '\0')
	{
		DEBUG_LOG(( "TOUCH HUD SHEETS: side '%s' draws the shared ReforgedHudTouchKeys and ReforgedHudTouchPlates\n",
			side != NULL ? side->getSide().str() : "none" ));
		return;
	}
	const Bool keys = TheMappedImageCollection != NULL && TheMappedImageCollection->findImageByName( nameWith( "TouchArcKey", suffix ) ) != NULL;
	const Bool plates = TheMappedImageCollection != NULL && TheMappedImageCollection->findImageByName( nameWith( "TouchMoneyPlate", suffix ) ) != NULL;
	DEBUG_LOG(( "TOUCH HUD SHEETS: side '%s' draws ReforgedHudTouchKeys%s (%s) and ReforgedHudTouchPlates%s (%s)\n",
		side->getSide().str(), suffix, keys ? "found" : "MISSING", suffix, plates ? "found" : "MISSING" ));
}

/// a level as it shows: from its page, five and More when the rest does not fit in six
/// the items a level of the open fan holds: GÜÇLER's first, eight; every other, six
/// the open fan is a wheel: a right thumb's key on a side with the wheel's art (TEAM and IDLE, a watcher and
/// Direct Strike keep the round items)
Bool wheelFan( void )
{
	return theFan.key != CONTROL_NONE && theFan.key != CONTROL_TEAM && theFan.key != CONTROL_IDLE && !laneMatch()
		&& imageNamed( "TouchAWheelBed" ) != NULL;
}

/// the wheel's first level stands on the inner ring (it holds categories), as viewFan last found it
Bool theWheelInner = FALSE;

Int levelRoom( Int level )
{
	if (wheelFan())
		return level == 0 && theWheelInner ? (Int)WHEEL_INNER_MOST : (Int)WHEEL_OUTER_SLOTS;
	return theFan.key == CONTROL_POWERS && level == 0 ? RADIAL_MOST : RADIAL_ROOM;
}

Fan levelShown( const Fan &all, Int page, Int most )
{
	Fan shown;
	shown.count = 0;
	const Bool paged = all.count > most;
	const Int first = paged ? min( page, all.count - 1 ) : 0;
	const Int room = paged ? most - 1 : most;
	for (Int i = first; i < all.count && shown.count < room; ++i)
		shown.items[ shown.count++ ] = all.items[ i ];
	if (paged)
		addItem( shown, JOB_MORE, word( "GUI:TouchMore" ), GLYPH_MORE );
	return shown;
}

/// the page after `page`, back to the first after the last
Int nextPage( const Fan &all, Int page, Int level )
{
	const Int next = page + levelRoom( level ) - 1;
	return next < all.count ? next : 0;
}

/// the open fan's two levels as they show and where they stand; `two` empty while no second level is open
/// `wheel` a wheel's view, `inner` its first level on the inner ring
struct FanView { Fan all[ 2 ]; Fan shown[ 2 ]; Ring ring[ 2 ]; Bool wheel, inner; };

FanView viewFan( void )
{
	FanView view;
	view.all[ 0 ] = fanOf( theFan.key, NULL );
	view.wheel = wheelFan();
	view.inner = FALSE;
	for (Int i = 0; i < view.all[ 0 ].count && view.wheel && !view.inner; ++i)
		view.inner = view.all[ 0 ].items[ i ].job == JOB_OPEN;
	theWheelInner = view.inner;
	const ICoord2D act = keyCentre( CONTROL_MAIN );
	view.shown[ 0 ] = levelShown( view.all[ 0 ], theFan.page[ 0 ], levelRoom( 0 ) );
	view.ring[ 0 ] = view.wheel ? wheelRing( act, view.shown[ 0 ].count, view.inner ) : ringOne( theFan.key, view.shown[ 0 ].count );
	view.all[ 1 ].count = view.shown[ 1 ].count = view.ring[ 1 ].count = 0;
	if (theFan.opened >= view.shown[ 0 ].count || (theFan.opened >= 0 && view.shown[ 0 ].items[ theFan.opened ].job != JOB_OPEN))
		theFan.opened = -1;
	// a flat wheel's items are all on the outer ring: none opens a level past it
	if (view.wheel && !view.inner)
		theFan.opened = -1;
	/* a wheel of categories never opens empty: the first one stands lit with its items out on the rim.  Once only, so
		 a category that closes later (CANCEL's last entry taken back) leaves the rim empty, and the next tap at the
		 same place queues nothing of another category's */
	if (view.inner && !theFan.firstOffered && theFan.opened < 0 && view.shown[ 0 ].count > 0 && view.shown[ 0 ].items[ 0 ].job == JOB_OPEN)
	{
		theFan.opened = 0;
		theFan.openedFirst = TRUE;
	}
	if (view.inner)
		theFan.firstOffered = TRUE;
	if (theFan.opened >= 0)
	{
		view.all[ 1 ] = fanOf( theFan.key, &view.shown[ 0 ].items[ theFan.opened ] );
		view.shown[ 1 ] = levelShown( view.all[ 1 ], theFan.page[ 1 ], levelRoom( 1 ) );
		view.ring[ 1 ] = view.wheel ? wheelRing( act, view.shown[ 1 ].count, FALSE )
			: ringTwo( theFan.key, view.ring[ 0 ], theFan.opened, view.shown[ 1 ].count );
	}
	// a unit under a held finger counts what the lift will add to its line
	if (theFan.repeats > 0 && theFan.litLevel >= 0 && theFan.litPlace >= 0 && theFan.litPlace < view.shown[ theFan.litLevel ].count)
	{
		Item &held = view.shown[ theFan.litLevel ].items[ theFan.litPlace ];
		if (held.job == JOB_QUEUE_UNIT)
			held.badge = max( held.badge, 0 ) + theFan.repeats;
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

/* The wheel's slot under `at`: its level and place, FALSE on the act key (the cancel zone), right of or under
	 it, or on an empty slot.  Past the inner ring's reach it is the outer ring at any distance, so a thumb that
	 overshoots the rim still picks; a flat wheel's items are picked by the finger's direction alone. */
Bool wheelSlotAt( const FanView &view, const ICoord2D &at, Int &level, Int &place )
{
	const ICoord2D &act = view.ring[ 0 ].origin;
	if (distanceBetween( at, act ) < ACT_HOUSING * dpPixels())
		return FALSE;
	// the key that opened the wheel, hidden under its bed, is still where the thumb comes back to cancel: a finger
	// lifted or tapped there picks nothing, as on the round fans
	ICoord2D key;
	Int keyRadius;
	spotOf( theFan.key, key, keyRadius );
	if (distanceBetween( at, key ) < keyRadius)
		return FALSE;
	Real degrees = directionTo( act, at ) * 180.0f / PI;
	if (degrees < 0.0f)
		degrees += 360.0f;
	if (degrees < 90.0f)
		return FALSE;
	degrees = min( 270.0f, max( 180.0f, degrees ) );
	const Bool outer = !view.inner || distanceBetween( at, act ) >= (WHEEL_INNER_TO + WHEEL_OUTER_FROM) / 2.0f * dpPixels();
	level = outer && view.inner ? 1 : 0;
	const Int slots = outer ? WHEEL_OUTER_SLOTS : wheelInnerSlots( view.shown[ 0 ].count );
	place = min( slots - 1, (Int)((degrees - 180.0f) * slots / 90.0f) );
	return place < view.ring[ level ].count;
}

/// the finger held on an open wheel: a category lights and opens as soon as the finger is on it, an outer
/// slot lights while it stays there, More turns its page as the finger rests on it
void followWheel( const FanView &view, const ICoord2D &finger, UnsignedInt now )
{
	theFan.reached = max( theFan.reached, distanceBetween( finger, keyCentre( theFan.key ) ) );
	Int level = 0, place = 0;
	if (theFan.reached < WHEEL_LEAVE_KEY * dpPixels() || !wheelSlotAt( view, finger, level, place ))
	{
		light( -1, -1, now );
		return;
	}
	light( level, place, now );
	const Item &item = view.shown[ level ].items[ place ];
	if (level == 0 && view.inner)
	{
		/* The first category opens at once.  Another, while one is open, only once the finger rests on it: a thumb
			 going out from its category to an item on the outer ring crosses its neighbours on the way */
		const Bool rested = theFan.opened < 0 || theFan.openedFirst || now - theFan.litSince >= WHEEL_SWITCH_MS;
		if (item.job == JOB_OPEN && rested)
			theFan.openedFirst = FALSE;
		if (item.job == JOB_OPEN && theFan.opened != place && rested)
		{
			theFan.opened = place;
			theFan.page[ 1 ] = 0;
		}
		else if (item.job != JOB_OPEN && rested)
			theFan.opened = -1;
	}
	if (item.job == JOB_MORE && now - theFan.litSince >= RADIAL_MORE_MS)
	{
		theFan.page[ level ] = nextPage( view.all[ level ], theFan.page[ level ], level );
		if (level == 0 && view.inner)
			theFan.opened = -1;
		theFan.litSince = now;
	}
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
	if (view.wheel)
	{
		followWheel( view, finger, now );
		return;
	}
	/* Pulled back: a finger that went out to the fan and came back toward its key lights nothing, so letting
		 go there closes the fan with nothing done (owner, 2026-12-05).  Before it went out, the cancel ring
		 alone counts, so a short flick still picks. */
	const Real out = distanceBetween( finger, view.ring[ 0 ].origin );
	theFan.reached = max( theFan.reached, out );
	if (theFan.reached >= RADIAL_OPEN_REACH * view.ring[ 0 ].radius && out < RADIAL_BACK * view.ring[ 0 ].radius)
	{
		theFan.opened = -1;			// a second level folds back too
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
				theFan.page[ 1 ] = nextPage( view.all[ 1 ], theFan.page[ 1 ], 1 );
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
		theFan.page[ 0 ] = nextPage( view.all[ 0 ], theFan.page[ 0 ], 0 );
		theFan.opened = -1;
		theFan.litSince = now;
	}
}

/// the item of the open fan a tap at (x, y) lands on: its level and place, FALSE for none
Bool tappedItem( const FanView &view, Int x, Int y, Int &level, Int &place )
{
	const ICoord2D at = { x, y };
	if (view.wheel)
		return wheelSlotAt( view, at, level, place );
	const Real reach = RADIAL_ITEM_RADIUS * dpPixels() * REACH;
	for (level = 1; level >= 0; --level)
		for (place = 0; place < view.ring[ level ].count; ++place)
			if (distanceBetween( at, view.ring[ level ].centre[ place ] ) <= reach)
				return TRUE;
	return FALSE;
}

Bool fanKey( Control control )
{
	switch (control)
	{
		case CONTROL_CONTEXT:
		case CONTROL_PRODUCE:
		case CONTROL_POWERS:
		case CONTROL_BUILD:
		case CONTROL_RALLY:
		case CONTROL_TEAM:
		case CONTROL_IDLE:
			return TRUE;
		default:
			return FALSE;
	}
}

/// the left thumb's keys over the stick: TAKIM and the d-pad
Bool leftKey( Control control )
{
	return control == CONTROL_TEAM || control == CONTROL_ALERT || control == CONTROL_IDLE;
}

/// a fan stands open: left open by a tap, or held past a tap
Bool fanShown( void )
{
	return theFan.key != CONTROL_NONE && (theFan.sticky || heldPastTap( grabOn( theFan.key ) ));
}

/// a key an open fan dims: every arc key and the left thumb's but the fan's own, which take no finger while it is up
Bool dimmedUnderFan( Control control )
{
	return fanShown() && control != theFan.key && ((control >= 0 && control < ARC_KEYS) || leftKey( control ));
}

/// a structure stands on the crosshair as a ghost: the main key is YERLEŞTİR
Bool placing( void )
{
	return TheInGameUI->getPendingPlaceType() != NULL;
}

/// with a ghost up the arc is PLACE, CANCEL and BUILD (to switch structure), as aim mode is FIRE and CANCEL
Bool placeHides( Control control )
{
	return control < ARC_KEYS && control != CONTROL_MAIN && control != CONTROL_STOP && control != CONTROL_BUILD
		&& !laneMatch() && placing();
}

/* One structure of yours still going up: DUR's stop message cancels it, refund and all, by
	 CommandXlat's own rule. DUR never sells; SAT lives in the CONTEXT fan, aimed at one building. */
Bool cancellableSelected( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	const Int count = selected != NULL ? (Int)selected->size() : 0;
	const Object *obj = count == 1 ? selected->front()->getObject() : NULL;
	return Command_stopMeansCancelConstruction( count, obj != NULL && obj->isLocallyControlled(),
		obj != NULL && obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) );
}

Bool keyUsable( Control control )
{
	// a watcher owns nothing: the arc and the left thumb's keys are not there for them
	if (watching() && (control < ARC_KEYS || leftKey( control )))
		return FALSE;
	// ALERT always has its hold, the base, with no alarm to go to
	if (control == CONTROL_ALERT)
		return TRUE;
	if (laneMatch())
	{
		// PLACE puts down or picks up at the crosshair, STOP drops what is held
		const Int hold = DirectStrikeHud_touchHolding();
		if (control == CONTROL_MAIN)
			return hold != DSTOUCH_HOLD_NONE;
		if (control == CONTROL_STOP)
			return hold == DSTOUCH_HOLD_CARD || hold == DSTOUCH_HOLD_UNIT;
		return fanKey( control ) && !keyHidden( control ) && fanOf( control, NULL ).count > 0;
	}
	if (placeHides( control ))
		return FALSE;
	const Bool any = TheInGameUI->getSelectCount() > 0;
	switch (control)
	{
		case CONTROL_MAIN:		return placing() ? TheInGameUI->isPlacementLegal() : (mainIsRepair() ? repairTarget() != NULL : !buildingSelected() || mainIsRally());
		case CONTROL_MOVE:		return any && !buildingSelected();
		case CONTROL_STOP:		return placing() || (buildingSelected() ? cancellableSelected() : any);
		case CONTROL_TEAM:		return theLitTeam >= 0 || fanOf( CONTROL_TEAM, NULL ).count > 0;
		case CONTROL_IDLE:		return anyIdle();
		default:						return fanKey( control ) ? fanOf( control, NULL ).count > 0 : TRUE;
	}
}

Int theCrosshairPresses = 0;		///< mouse messages of ours the map must let through while a building is placed

/* YERLEŞTİR, and a power that waits for its target: a press and release at the crosshair, as a mouse
	 click on the map, so the placement translator checks the spot and sends the order exactly as it
	 does on the desktop, the red ghost's refusal and its sound included, and a power fires where a
	 click would fire it (CommandXlat's MSG_DO_SPECIAL_POWER_AT_LOCATION or _AT_OBJECT). */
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

/* The desktop bar stays alive under the controls, hidden, and so does the powers tray: its buttons
	 are what GÜÇLER fires, kept filled by the bar (populateSpecialPowerShortcut) with their parent hidden. */
void keepDesktopBarAway( void )
{
	GameWindow *bar = TheControlBar->getMasterParent();
	if (bar != NULL && !bar->winIsHidden())
		bar->winHide( TRUE );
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

/// the line from the first map finger to the second's bearing on the screen, radians
Real gestureTwist( void )
{
	return atan2f( (Real)(theMapFingers[ 1 ].at.y - theMapFingers[ 0 ].at.y), (Real)(theMapFingers[ 1 ].at.x - theMapFingers[ 0 ].at.x) );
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
	theGestureTwist = gestureTwist();
	theGestureHeading = TheTacticalView->getAngle();
	theGestureHeight = TheTacticalView->getHeightAboveGround();
	TheTacticalView->getPosition( &theGestureCamera );
	const ICoord2D mid = gestureMidpoint();
	theGestureGroundFound = TheTacticalView->screenToTerrain( &mid, &theGestureGround );
}

/* Once a frame while two fingers are down.  The camera's height is the height it had times the
	 spread it had over the spread now, then the camera slides so the ground the midpoint started on is
	 under the midpoint again.  screenToTerrain reads the last drawn camera, so the slide lands a frame
	 behind the fingers and settles there.  The Map Drag Speed option scales the whole slide from where
	 the gesture began: at 100 the ground stays under the fingers, at 200 the camera travels twice as
	 far.  Scaling the slide as a whole, not each frame's step, keeps it a fixed target instead of a
	 loop that overshoots. */
void followGesture( void )
{
	const Real spread = gestureSpread();
	if (theGestureSpread > 0.0f && spread > 0.0f)
		TheTacticalView->setHeightAboveGround( theGestureHeight * theGestureSpread / spread );
	// the twist turns the camera with the fingers, so the ground turns under them as it slides; a pinch wobbles a
	// few degrees, so the turn starts only past TWIST_DEAD and follows from there without a jump
	const Real TWIST_DEAD = 8.0f * PI / 180.0f;
	Real twist = gestureTwist() - theGestureTwist;
	while (twist > PI)
		twist -= 2.0f * PI;
	while (twist < -PI)
		twist += 2.0f * PI;
	if (fabsf( twist ) > TWIST_DEAD)
		TheTacticalView->setAngle( theGestureHeading + twist - (twist > 0.0f ? TWIST_DEAD : -TWIST_DEAD) );
	if (!theGestureGroundFound)
		return;
	const ICoord2D mid = gestureMidpoint();
	Coord3D ground;
	if (!TheTacticalView->screenToTerrain( &mid, &ground ))
		return;
	Coord3D position;
	TheTacticalView->getPosition( &position );
	const Real PERCENT = 100.0f;
	const Real speed = TheGlobalData->m_touchDragSpeed / PERCENT;
	position.x = theGestureCamera.x + (position.x + theGestureGround.x - ground.x - theGestureCamera.x) * speed;
	position.y = theGestureCamera.y + (position.y + theGestureGround.y - ground.y - theGestureCamera.y) * speed;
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
// the camera's sliders

/* ZOOM and TURN are springs: the thumb follows the finger from where it went down, as far as the track
	 lets it either way, and goes back to the middle as it lets go; while it stands off the middle the
	 camera zooms (ZOOM pushed up is in) or turns (TURN) at a rate in proportion to how far.  A spring
	 rather than a thumb that stays where it is put: a heading has no ends a track could show, and the
	 zoom's own range is the view's to clamp (setHeightAboveGround), so a thumb at rest always means the
	 camera is still.  Two quick taps on a track put its axis back: the default zoom, the default heading
	 (the game's own camera reset). */
const Real SLIDER_DEAD = 0.08f;							///< of the travel: a resting thumb moves nothing
const Real ZOOM_STEPS_PER_SECOND = 7.0f;			///< View::zoomIn's steps at the track's end
const Real TURN_RADIANS_PER_SECOND = 1.6f;		///< at the track's end, about a quarter turn a second
const UnsignedInt SLIDER_TAP_MS = 250;				///< shorter, and moved less than SLIDER_TAP_DP, is a tap
const Real SLIDER_TAP_DP = 10.0f;
const UnsignedInt SLIDER_AGAIN_MS = 400;			///< a second tap this soon after the first resets the axis
UnsignedInt theSliderTapAt[ 2 ] = { 0, 0 };	///< ZOOM's and TURN's last tap
UnsignedInt theSliderTick = 0;								///< the wall clock the sliders last moved the camera at

Int sliderIndex( Control control ) { return control == CONTROL_ZOOM ? 0 : 1; }

/// how far a slider's thumb goes from the middle each way, in pixels
Int sliderTravel( Control control )
{
	const IRegion2D track = sliderTrack( control );
	const Int length = control == CONTROL_ZOOM ? track.hi.y - track.lo.y : track.hi.x - track.lo.x;
	return max( 1, (length - px( SLIDER_THICK )) / 2 );
}

/// the slider's push, -1 to 1 (ZOOM up, TURN right), 0 while nobody holds it
Real sliderPush( Control control )
{
	const Grab *grab = grabOn( control );
	if (grab == NULL)
		return 0.0f;
	const Int moved = control == CONTROL_ZOOM ? grab->from.y - grab->at.y : grab->at.x - grab->from.x;
	return max( -1.0f, min( 1.0f, (Real)moved / sliderTravel( control ) ) );
}

/// the push past the dead middle, scaled back to -1 to 1
Real sliderRate( Control control )
{
	const Real push = sliderPush( control );
	const Real beyond = fabsf( push ) - SLIDER_DEAD;
	if (beyond <= 0.0f)
		return 0.0f;
	return (push < 0.0f ? -1.0f : 1.0f) * beyond / (1.0f - SLIDER_DEAD);
}

/// once a frame tick: the held sliders move the camera for the time since the last
void followSliders( void )
{
	const UnsignedInt now = Clock_Milliseconds();
	const Real seconds = theSliderTick != 0 ? min( 100u, now - theSliderTick ) / 1000.0f : 0.0f;
	theSliderTick = now;
	const Real zoom = sliderRate( CONTROL_ZOOM ), turn = sliderRate( CONTROL_TURN );
	if (zoom != 0.0f)
		TheTacticalView->zoomIn( zoom * ZOOM_STEPS_PER_SECOND * seconds );
	if (turn != 0.0f)
		TheTacticalView->setAngle( TheTacticalView->getAngle() + turn * TURN_RADIANS_PER_SECOND * seconds );
}

/// two taps on a slider: its axis back to where the match opened
void resetSlider( Control control )
{
	if (control == CONTROL_ZOOM)
		TheTacticalView->setZoomToStart( FALSE );
	else
		TheTacticalView->setAngleAndPitchToDefault();
}

//-------------------------------------------------------------------------------------------------
// orders

void queueOrder( Control control, Real radius, Bool tap, const Item *item = NULL, Bool rested = FALSE, Int times = 1 )
{
	if (theOrderCount >= MAX_ORDERS)
		return;
	Order &order = theOrders[ theOrderCount++ ];
	order.control = control;
	order.radius = radius;
	order.tap = tap;
	order.rested = rested;
	order.times = times;
	if (item != NULL)
		order.item = *item;
}

/// a fan's item let go on: its job, done `times` over on the frame tick
void queueItem( const Item &item, Bool rested = FALSE, Int times = 1 )
{
	queueOrder( theFan.key, 0.0f, FALSE, &item, rested, times );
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

/// how far `draw` stands from the crosshair on the screen, measured as the select circle lies on the ground
Real crosshairDistance( const Drawable *draw )
{
	ICoord2D at;
	if (!TheTacticalView->worldToScreen( draw->getPosition(), &at ))
		return 1.0e9f;
	const ICoord2D centre = crosshair();
	const Real dx = (Real)(at.x - centre.x), dy = (Real)(at.y - centre.y) / SELECT_SQUASH;
	return sqrtf( dx * dx + dy * dy );
}

/// one the aim assist may take: drawn and not hidden from this player, standing in nothing
Bool snappable( const Drawable *draw )
{
	const Object *obj = draw != NULL ? draw->getObject() : NULL;
	return obj != NULL && !obj->isEffectivelyDead() && obj->getContainedBy() == NULL
		&& !draw->isDrawableEffectivelyHidden() && draw->getStealthLook() != STEALTHLOOK_INVISIBLE;
}

/// on an equal distance: enemy units, enemy structures, then a building to take, then one to garrison
Int snapRank( const Target &target )
{
	switch (target.aim)
	{
		case AIM_ENEMY:			return target.obj->isKindOf( KINDOF_STRUCTURE ) ? 1 : 0;
		case AIM_CAPTURE:		return 2;
		case AIM_GARRISON:	return 3;
		default:						return 4;
	}
}

Bool snapsTo( const Target &target )
{
	return target.aim == AIM_ENEMY || target.aim == AIM_CAPTURE || target.aim == AIM_GARRISON;
}

/* BAĞLAM's target once a drawing pass: the exact pick when it is anything BAĞLAM acts on, your own
	 included; else the enemy, building to take or building to garrison nearest the crosshair inside
	 AIM_SNAP_DP, held until it leaves AIM_HOLD_DP.  Only drawn, seen, unhidden ones, the same test the
	 exact pick passes, so the snap knows no more than the screen shows.  Your own units never snap:
	 SELECT already does. */
UnsignedInt theDrawPass = 0;				///< counts TouchControls_draw's passes; the aim is read once in each
UnsignedInt theAimPass = ~0u;
ObjectID theAimID = INVALID_ID;
Aim theAimKind = AIM_NONE;
ObjectID theAimLock = INVALID_ID;		///< the snapped one the crosshair holds, kept while it stays near

Target findAimTarget( void )
{
	Target exact = targetUnderCrosshair();
	if (exact.aim != AIM_NONE)
	{
		theAimLock = INVALID_ID;
		return exact;
	}
	Target none = { NULL, AIM_NONE };
	if (TheDisplay == NULL)
		return none;
	Object *locked = theAimLock != INVALID_ID ? TheGameLogic->findObjectByID( theAimLock ) : NULL;
	if (locked != NULL && snappable( locked->getDrawable() ) && crosshairDistance( locked->getDrawable() ) <= px( AIM_HOLD_DP ))
	{
		const Target held = classify( locked->getDrawable() );
		if (snapsTo( held ))
			return held;
	}
	theAimLock = INVALID_ID;
	CircleHits hits;
	collectUnderCrosshair( (Real)px( AIM_SNAP_DP ), hits );
	Target best = none;
	Real bestDistance = 0.0f;
	for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
	{
		if (!snappable( *it ))
			continue;
		const Target target = classify( *it );
		if (!snapsTo( target ))
			continue;
		const Real distance = crosshairDistance( *it );
		if (best.obj == NULL || distance < bestDistance || (distance == bestDistance && snapRank( target ) < snapRank( best )))
		{
			best = target;
			bestDistance = distance;
		}
	}
	if (best.obj != NULL)
		theAimLock = best.obj->getID();
	return best;
}

Target aimTarget( void )
{
	Target target = { NULL, AIM_NONE };
	if (theAimPass != theDrawPass)
	{
		theAimPass = theDrawPass;
		target = findAimTarget();
		theAimID = target.obj != NULL ? target.obj->getID() : INVALID_ID;
		theAimKind = target.aim;
		return target;
	}
	// IDs only across the pass: what was aimed at may have died since
	Object *obj = theAimID != INVALID_ID ? TheGameLogic->findObjectByID( theAimID ) : NULL;
	if (obj != NULL && !obj->isEffectivelyDead())
	{
		target.obj = obj;
		target.aim = theAimKind;
	}
	return target;
}

Bool canRepair( const Object *obj )
{
	return obj != NULL && TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_REPAIR_OBJECT, obj, InGameUI::SELECTION_ANY );
}

/// the exact pick when the selection can repair it, else the nearest such near the crosshair, as BAĞLAM snaps
Object *repairTarget( void )
{
	const ICoord2D centre = crosshair();
	Drawable *underCrosshair = TheTacticalView->pickDrawable( &centre, FALSE, PICK_TYPE_SELECTABLE );
	Object *exact = underCrosshair != NULL ? underCrosshair->getObject() : NULL;
	if (canRepair( exact ))
		return exact;
	if (TheDisplay == NULL)
		return NULL;
	CircleHits hits;
	collectUnderCrosshair( (Real)px( AIM_SNAP_DP ), hits );
	Object *best = NULL;
	Real bestDistance = 0.0f;
	for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
	{
		if (!snappable( *it ) || !canRepair( (*it)->getObject() ))
			continue;
		const Real distance = crosshairDistance( *it );
		if (best == NULL || distance < bestDistance)
		{
			best = (*it)->getObject();
			bestDistance = distance;
		}
	}
	return best;
}

/* The crosshair holds something the aim assist acts on: BAĞLAM's enemy or building, or the dozers'
	 repair.  The stick slows over it and the crosshair draws brighter, so a lock is felt and seen.  Not
	 while a ghost, an aim, a fan or the big map is up, where the crosshair's target means nothing. */
Bool aimLocked( void )
{
	if (watching() || laneMatch() || placing() || aiming() || fanShown() || theBigMapOpen || TheInGameUI == NULL)
		return FALSE;
	return snapsTo( aimTarget() ) || (mainIsRepair() && repairTarget() != NULL);
}

Bool isMineToBoxSelect( Drawable *draw )
{
	const Object *obj = draw->getObject();
	return CanSelectDrawable( draw, TRUE ) && obj->getContainedBy() == NULL && isMilitaryBoxSelectionUnit( obj );
}

/// the selection made `chosen` alone, nothing when it is empty; TAKIM's lit team goes out with the old one
void selectOnly( const DrawableList &chosen )
{
	theLitTeam = -1;
	TheInGameUI->deselectAllDrawables();	// sends MSG_DESTROY_SELECTED_GROUP when there was one
	if (chosen.empty())
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP );
	msg->appendBooleanArgument( TRUE );
	for (DrawableList::const_iterator it = chosen.begin(); it != chosen.end(); ++it)
	{
		TheInGameUI->selectDrawable( *it );
		msg->appendObjectIDArgument( (*it)->getObject()->getID() );
	}
}

/// one the held select circle takes: drag-selectable, standing outside every building and transport
Bool sweepable( Drawable *draw )
{
	return draw != NULL && CanSelectDrawable( draw, TRUE ) && draw->getObject()->getContainedBy() == NULL
		&& draw->getObject()->isLocallyControlled();
}

/// SELECT held past a tap, every frame: whatever of yours the circle is over joins those it passed, so a
/// stick panning the camera under a held SELECT sweeps up everything on the way
void paintUnderCrosshair( void )
{
	const UnsignedInt held = Clock_Milliseconds() - theSelectSince;
	if (held < SELECT_TAP_MS || TheDisplay == NULL)
		return;
	CircleHits hits;
	collectUnderCrosshair( selectRadius( held ), hits );
	for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
	{
		if (!sweepable( *it ))
			continue;
		const ObjectID id = (*it)->getObject()->getID();
		if (std::find( thePainted.begin(), thePainted.end(), id ) == thePainted.end())
			thePainted.push_back( id );
	}
}

/// what a held SELECT holds now: those it passed, those still alive and free, and what the circle is over
void sweptUnderCrosshair( Real radius, DrawableList &swept )
{
	for (std::vector<ObjectID>::const_iterator it = thePainted.begin(); it != thePainted.end(); ++it)
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		Drawable *draw = obj != NULL && !obj->isEffectivelyDead() ? obj->getDrawable() : NULL;
		if (sweepable( draw ))
			swept.push_back( draw );
	}
	CircleHits hits;
	collectUnderCrosshair( radius, hits );
	for (DrawableListIt it = hits.found.begin(); it != hits.found.end(); ++it)
		if (sweepable( *it ) && std::find( swept.begin(), swept.end(), *it ) == swept.end())
			swept.push_back( *it );
}

/* What the select button picked: a tap the one of yours nearest the crosshair, buildings too; a hold
	 every unit of yours the circle was over while it grew, the army before the workers as a box takes it
	 (SelectionPriority.h).  Nothing of yours in it clears the selection. */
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
		sweptUnderCrosshair( radius, chosen );
		prioritizeMilitaryBoxSelection( chosen, isMineToBoxSelect );
	}
	selectOnly( chosen );
}

/* A second quick tap on SELECT takes every one of the picked one's type on the screen, a third the whole
	 map: the calls MSG_META_SELECT_MATCHING_UNITS makes, at the same SELECT_MATCHING_AGAIN_MS, made here
	 since the first tap was no matching press.  With nothing picked the second tap takes the whole army,
	 the step the main key cannot take.  The engine's own line says the scope. */
void widenSelection( Int step )
{
	theLitTeam = -1;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	Int found;
	if (selected == NULL || selected->empty())
	{
		KindOfMaskType required;
		KindOfMaskType refused;
		refused.set( KINDOF_IGNORES_SELECT_ALL );
		refused.set( KINDOF_DOZER );
		refused.set( KINDOF_HARVESTER );
		refused.set( KINDOF_STRUCTURE );
		// the region call, not ...AcrossMap: that one says "selected across map" even when it took nothing
		found = TheInGameUI->selectAllUnitsByTypeAcrossRegion( NULL, required, refused, FALSE );
		if (found > 0)
			TheInGameUI->message( TheGameText->fetch( "GUI:SelectedAcrossMap" ) );
		else
			found = -1;
	}
	else if (step == 2)
		found = TheInGameUI->selectUnitsMatchingCurrentSelection();
	else
		found = TheInGameUI->selectMatchingAcrossMap();
	if (found < 0)
	{
		theToastKey = "GUI:TouchNoArmy";
		theToastUntil = Clock_Milliseconds() + TOAST_MS;
	}
}

/* The selection chip tapped: every one of the portrait's type on the screen, tapped again soon after the
	 whole map, as the desktop's select-matching key (PHONE-HUD-PLAN.md, critic gap 11).  A mixed selection is cut
	 to the portrait's type first, so the tap means the unit the chip shows. */
UnsignedInt theChipTapAt = 0;		///< when the selection chip was last tapped
void selectChipType( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
		return;
	const UnsignedInt now = Clock_Milliseconds();
	const Bool again = theChipTapAt != 0 && now - theChipTapAt <= SELECT_MATCHING_AGAIN_MS;
	theChipTapAt = now;
	const ThingTemplate *shown = selected->front()->getTemplate();
	DrawableList same;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
		if ((*it)->getTemplate() == shown)
			same.push_back( *it );
	if (same.size() != selected->size())
		selectOnly( same );
	widenSelection( again ? 3 : 2 );
}

/// a working factory of yours: ÜRET's tap selects them all (not the airfields, whose rally is their pads)
void collectFactory( Object *obj, void *userData )
{
	DrawableList *found = (DrawableList *)userData;
	if (rallies( obj ) && obj->getProductionUpdateInterface() != NULL && !obj->isKindOf( KINDOF_FS_AIRFIELD ) && obj->getDrawable() != NULL)
		found->push_back( obj->getDrawable() );
}

void selectFactories( void )
{
	DrawableList found;
	ThePlayerList->getLocalPlayer()->iterateObjects( collectFactory, &found );
	selectOnly( found );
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
	theLitTeam = -1;
	// sends MSG_CREATE_SELECTED_GROUP; none on the screen (-1, or 0) says so over the crosshair, since the
	// desktop's own line for it stands in the message list a phone never reads
	if (TheInGameUI->selectAllUnitsByTypeAcrossScreen( required, refused, FALSE ) <= 0)
	{
		theToastKey = "GUI:TouchNoArmy";
		theToastUntil = Clock_Milliseconds() + TOAST_MS;
	}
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

/// `blind`: the big map, which shows the ground without a radar and moves the camera on it all the same
void lookAtMinimap( const IRegion2D &box, const ICoord2D &at, Bool blind = FALSE )
{
	// no radar, no map to point at on the small one: the desktop's radar eats the click then (LeftHUDInput)
	if (!blind && !radarShown( ThePlayerList->getLocalPlayer() ))
		return;
	Coord3D world;
	if (minimapToWorld( box, at, &world ))
		TheTacticalView->lookAt( &world );
}

/// whether `obj` is a live builder whose bar puts `thing` up now
Bool offersStructure( Object *obj, const ThingTemplate *thing )
{
	if( obj == NULL || obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_DOZER ) )
		return FALSE;
	const CommandSet *set = TheControlBar->findCommandSet( obj->getCommandSetString() );
	if( set == NULL )
		return FALSE;
	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( button != NULL && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT && button->getThingTemplate() == thing )
			return TheControlBar->getButtonAvailability( button, obj ) == COMMAND_AVAILABLE;
	}
	return FALSE;
}

struct BuilderSearch
{
	const ThingTemplate *thing;
	Object *found;
};

void findBuilder( Object *obj, void *userData )
{
	BuilderSearch *search = (BuilderSearch *)userData;
	if( search->found == NULL && offersStructure( obj, search->thing ) )
		search->found = obj;
}

/** The builder to place `thing` for: the bar's stand-in when it offers it, a free one first, else the
	* first of the player's builders that does (a captured one for a structure only it offers); NULL
	* when none can. */
Object *builderFor( const ThingTemplate *thing )
{
	for( Int freeOnly = 1; freeOnly >= 0; freeOnly-- )
	{
		Drawable *standIn = TheControlBar->findStandInBuilder( freeOnly != 0 );
		if( standIn != NULL && offersStructure( standIn->getObject(), thing ) )
			return standIn->getObject();
	}
	BuilderSearch search = { thing, NULL };
	ThePlayerList->getLocalPlayer()->iterateObjects( findBuilder, &search );
	return search.found;
}

/// İNŞA's structure as a ghost on the crosshair for its builder (builderFor), nobody selected
void placeStructure( const Item &item )
{
	Object *builder = builderFor( item.thing );
	if (builder != NULL)
		ControlBar::startStructurePlacement( item.button, builder );
}

/* GÜÇLER's power: the hidden tray's own button pressed, if it still carries it.  A power that then
	 waits for a target gets the crosshair's click; one that puts a structure down leaves its ghost for
	 YERLEŞTİR; one with no target has already gone. */
void firePower( const Item &item )
{
	GameWindow *cell = TheControlBar->getShownPowerShortcut( item.category );
	if (cell == NULL || GadgetButtonGetData( cell ) != item.button)
		return;
	TheControlBar->firePowerCell( cell );
	if (!placing() && TheInGameUI->getGUICommand() != NULL)
		placeAtCrosshair();
}

/// the power's own targeting circle in world units, as the desktop's radius cursor reads it
Real aimRadius( const Item &item )
{
	const SpecialPowerTemplate *power = item.button != NULL ? item.button->getSpecialPowerTemplate() : NULL;
	const Real radius = power != NULL ? power->getRadiusCursorRadius( ThePlayerList->getLocalPlayer() ) : 0.0f;
	return max( radius, AIM_SMALLEST_RADIUS );
}

/// a power that waits for a spot or a target: aimed first.  One with no target (Cash Hack) fires on the pick
void pickPower( const Item &item )
{
	if (item.button == NULL || (item.button->getOptions() & COMMAND_OPTION_NEED_TARGET) == 0)
	{
		firePower( item );
		return;
	}
	theAim.on = TRUE;
	theAim.item = item;
}

/// ATEŞ: the power fired at the crosshair by the tray's own button, the mark left where it went
void fireAim( void )
{
	if (!theAim.on)
		return;
	theAim.on = FALSE;
	const ICoord2D centre = crosshair();
	theStrike.on = TheTacticalView->screenToTerrain( &centre, &theStrike.at );
	theStrike.radius = aimRadius( theAim.item );
	theStrike.since = Clock_Milliseconds();
	firePower( theAim.item );
}

void cancelAim( void )
{
	theAim.on = FALSE;
}

/// the number key's own messages: team `squad` selected, and with `look` the camera taken there too
void pickTeam( Int squad, Bool look )
{
	if (!isValidHotkeySquadIndex( squad ))
		return;
	TheMessageStream->appendMessage( (GameMessage::Type)(GameMessage::MSG_META_SELECT_TEAM0 + squad) );
	if (look)
		TheMessageStream->appendMessage( (GameMessage::Type)(GameMessage::MSG_META_VIEW_TEAM0 + squad) );
	theLitTeam = squad;
}

/// the selection made the first free team, as ctrl and its number would
void makeTeam( void )
{
	const Int squad = firstFreeTeam();
	if (squad < 0)
		return;
	TheMessageStream->appendMessage( (GameMessage::Type)(GameMessage::MSG_META_CREATE_TEAM0 + squad) );
	theLitTeam = squad;
}

/// the building an item names, NULL when it is gone since the fan was read
Object *itemBuilding( const Item &item )
{
	Object *building = TheGameLogic->findObjectByID( item.object );
	return building != NULL && !building->isEffectivelyDead() && building->isLocallyControlled() ? building : NULL;
}

/// a fan item's job; `rested`, the finger rested on it before letting go
void doItem( const Item &item, Bool rested )
{
	switch (item.job)
	{
		case JOB_ATTACK:					giveAttack(); return;
		case JOB_STRIKE:					giveStrike( item.thing ); return;
		case JOB_CAPTURE:					giveCapture( item.thing ); return;
		case JOB_GARRISON:				giveGarrison( item.thing, item.category ); return;
		case JOB_RALLY:						giveRally( item.category ); return;
		case JOB_PLACE:						placeStructure( item ); return;
		case JOB_POWER:						pickPower( item ); return;
		case JOB_TEAM:						pickTeam( item.category, rested ); return;
		case JOB_TEAM_NEW:				makeTeam(); return;
		case JOB_IDLE:						giveIdle( item.category ); return;
		case JOB_FORCE:						giveForce(); return;
		case JOB_ROUTE:						toggleRoute(); return;
		case JOB_PROMOTE:					TheMessageStream->appendMessage( GameMessage::MSG_META_TOGGLE_PURCHASE_SCIENCE ); return;	// the points key's own message
		case JOB_LANE:
		{
			DirectStrikeTouchItem lane;
			lane.kind = item.category;
			lane.value = item.value;
			lane.thing = item.thing;
			lane.picture = NULL;
			lane.cost = item.cost;
			lane.usable = item.usable;
			DirectStrikeHud_touchDo( lane );
			return;
		}
		case JOB_QUEUE_UNIT:
			if (item.object == INVALID_ID || itemBuilding( item ) != NULL)
				queueUnit( item.thing, item.object );
			return;
		default:
			break;
	}
	if (itemBuilding( item ) == NULL)
		return;
	switch (item.job)
	{
		case JOB_QUEUE_UPGRADE:		giveUpgrade( item.object, item.button ); return;
		case JOB_CANCEL:					giveCancel( item ); return;
		case JOB_ABILITY:					giveAbility( item.object, item.button ); return;
		case JOB_REPAIR:					giveRepair( item.object ); return;
		case JOB_SELL:						giveSell( item.object ); return;
		case JOB_EVACUATE:				giveEvacuate( item.object ); return;
		default:									return;
	}
}

/* BAĞLAM tapped: the target's first job.  Over an enemy one aircraft of the kind with the most ready,
	 else the selection's attack, else the nearest infantry to take it; over a building to take, the
	 nearest infantry; over one to garrison, as many as fit; over your own damaged one, its repair. */
void giveContextDefault( void )
{
	const Target target = aimTarget();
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
		case AIM_GARRISON:
			giveGarrison( NULL, 0 );
			return;
		case AIM_OWN:
			if (repairable( target.obj ))
				giveRepair( target.obj->getID() );
			return;
		default:
			return;
	}
}

/// a fan key tapped: what it does without its fan
void giveKeyDefault( Control key )
{
	switch (key)
	{
		case CONTROL_CONTEXT:	giveContextDefault(); return;
		case CONTROL_PRODUCE:	selectFactories(); return;
		case CONTROL_RALLY:		giveRally( RALLY_ALL ); return;
		case CONTROL_TEAM:		pickTeam( theLitTeam, FALSE ); return;
		case CONTROL_IDLE:		giveIdle( IDLE_WORKER ); return;
		default:							return;
	}
}

/* The main key on the one thing exactly under the crosshair: the selection's own right click on it
	 (evaluateContextCommand, as a press on an enemy's radar blip gives), an attack on an enemy, a ride
	 into a building or a capture.  MAIN_NONE over ground, over your own or where the selection has no
	 such order, and the key attack-moves.  The exact pick only, so a near miss never turns the attack
	 move into one target; the selection only, never a unit from outside it as BAĞLAM's tap may send.
	 The face follows what the order does, not its message: a hijack or a sabotage is an MSG_ENTER and a
	 hack a special power like a capture, all on an enemy, so they read ATTACK (MAIN_TARGET).  On a
	 building not an enemy's only a ride in or a capture is taken; anything else there attack-moves. */
enum MainAct { MAIN_NONE, MAIN_TARGET, MAIN_GARRISON, MAIN_CAPTURE };

MainAct mainTargetAct( Bool give )
{
	if (placing() || aiming() || laneMatch() || TheInGameUI->getSelectCount() == 0
		|| buildingSelected() || mainIsRally() || mainIsRepair())
		return MAIN_NONE;
	const Target target = targetUnderCrosshair();
	Drawable *draw = target.obj != NULL ? target.obj->getDrawable() : NULL;
	if (draw == NULL || (target.aim != AIM_ENEMY && target.aim != AIM_GARRISON && target.aim != AIM_CAPTURE))
		return MAIN_NONE;
	Coord3D world = *target.obj->getPosition();
	const GameMessage::Type order = TheGameClient->evaluateContextCommand( draw, &world, CommandTranslator::EVALUATE_ONLY );
	if (order == GameMessage::MSG_INVALID || order == GameMessage::MSG_IMPOSSIBLE_ATTACK_HINT)
		return MAIN_NONE;
	// the capture branch stands before the hacks in evaluateContextCommand, so a selection able to
	// capture this building got a capture, and one that can't got something else
	MainAct act = MAIN_NONE;
	if (order != GameMessage::MSG_ENTER && order != GameMessage::MSG_DO_ATTACK_OBJECT
		&& target.obj->isKindOf( KINDOF_STRUCTURE ) && target.obj->isKindOf( KINDOF_CAPTURABLE )
		&& TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_CAPTURE_BUILDING, target.obj, InGameUI::SELECTION_ANY ))
		act = MAIN_CAPTURE;
	else if (order == GameMessage::MSG_ENTER && target.aim != AIM_ENEMY && garrisonable( target.obj ))
		act = MAIN_GARRISON;
	else if (target.aim == AIM_ENEMY)
		act = MAIN_TARGET;
	if (give && act != MAIN_NONE)
		TheGameClient->evaluateContextCommand( draw, &world, CommandTranslator::DO_COMMAND );
	return act;
}

void giveOrder( const Order &order )
{
	if (aiming() && (order.control == CONTROL_MAIN || order.control == CONTROL_STOP))
	{
		if (order.control == CONTROL_MAIN)
			fireAim();
		else
			cancelAim();
		return;
	}
	if (order.control == CONTROL_ALERT)
	{
		// the spacebar's own message, older alarms on each tap soon after; held, the base's (Direct Strike: the plot)
		TheMessageStream->appendMessage( order.tap ? GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT : GameMessage::MSG_META_VIEW_COMMAND_CENTER );
		return;
	}
	if (fanKey( order.control ))
	{
		if (order.tap)
			giveKeyDefault( order.control );
		else
			for (Int i = 0; i < order.times; ++i)
				doItem( order.item, order.rested );
		return;
	}
	if (laneMatch())
	{
		if (order.control == CONTROL_MAIN)
			DirectStrikeHud_touchPress();
		else if (order.control == CONTROL_STOP)
			DirectStrikeHud_touchDrop();
		else if (order.control == CONTROL_OPTIONS)
			TheMessageStream->appendMessage( GameMessage::MSG_META_OPTIONS );
		else if (order.control == CONTROL_CHAT)
			Diplomacy_showCommunicator();
		return;
	}
	switch (order.control)
	{
		case CONTROL_SELECT:
			if (order.tap && order.times >= 2)
				widenSelection( order.times );
			else
				selectUnderCrosshair( order.radius, order.tap );
			return;
		case CONTROL_POINTS:
			TheMessageStream->appendMessage( GameMessage::MSG_META_TOGGLE_PURCHASE_SCIENCE );
			return;
		case CONTROL_SELECTION:
			selectChipType();
			return;
		case CONTROL_OPTIONS:
			TheMessageStream->appendMessage( GameMessage::MSG_META_OPTIONS );
			return;
		case CONTROL_CHAT:
			Diplomacy_showCommunicator();	// the Communicator's sheet, its line raising the soft keyboard
			return;
		case CONTROL_TAB:
			TheMessageStream->appendMessage( GameMessage::MSG_META_DIPLOMACY );	// the Tab key's own message
			return;
		case CONTROL_STOP:
			if (placing())
				TheInGameUI->placeBuildAvailable( NULL, NULL );
			else
				TheMessageStream->appendMessage( GameMessage::MSG_META_STOP );	// the stop key's own message, so a building still going up is cancelled as the key does
			return;
		case CONTROL_MAIN:
			if (!placing())
				break;
			placeAtCrosshair();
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

	// on an enemy, a building to enter or one to take: the selection's right click on it, else the attack move
	if (order.control == CONTROL_MAIN && mainTargetAct( TRUE ) != MAIN_NONE)
		return;

	const GameMessage::Type type = order.control == CONTROL_MAIN ? GameMessage::MSG_DO_ATTACKMOVETO : GameMessage::MSG_DO_MOVETO;
	// ROUTE on: a point on the end of the units' list, as a click with Alt held (CommandXlat) gives
	if (TheInGameUI->isInWaypointMode())
		TheInGameUI->markNextOrderQueued( ORDER_QUEUE_APPEND );
	GameMessage *msg = TheMessageStream->appendMessage( type );
	msg->appendLocationArgument( world );
	pickAndPlayUnitVoiceResponse( selected, type );
}

//-------------------------------------------------------------------------------------------------
// the fan's fingers

/// BAĞLAM's fan for `target` holds an item aimed at it, not only FORCE and ROUTE, which serve anywhere
Bool contextAimed( const Target &target )
{
	Fan fan;
	fan.count = 0;
	fillContext( target, NULL, fan );
	for (Int i = 0; i < fan.count; ++i)
		if (fan.items[ i ].job != JOB_FORCE && fan.items[ i ].job != JOB_ROUTE)
			return TRUE;
	return FALSE;
}

/* A fan key tapped rather than held: its default on the tick, or its fan left open for a second tap
	 where it has none (GÜÇLER, İNŞA, TAKIM with no team lit, IDLE with no idle worker, BAĞLAM over your own
	 sound building or with only FORCE and ROUTE in it). */
void tapFanKey( Control key )
{
	if (!keyUsable( key ))
		return;
	Bool stays = key == CONTROL_POWERS || key == CONTROL_BUILD || (key == CONTROL_TEAM && theLitTeam < 0)
		|| (key == CONTROL_IDLE && idleCounts()[ IDLE_WORKER ] == 0);
	if (laneMatch())
		stays = TRUE;		// no key of Direct Strike's has a job of its own: the fan stays for a second tap
	else if (key == CONTROL_CONTEXT)
	{
		// over your own sound building, and wherever the fan holds only FORCE and ROUTE: the ground, or
		// a building to take with only vehicles selected
		const Target target = aimTarget();
		stays = target.aim == AIM_OWN ? !repairable( target.obj ) : !contextAimed( target );
	}
	if (stays)
		openFan( key, TRUE );
	else
		queueOrder( key, 0.0f, TRUE );
}

/// the units a finger on `item` since it lit holds now, cut to the purse less what is on its way
Int unitsHeld( const Item &item, UnsignedInt now )
{
	const Int purse = (Int)ThePlayerList->getLocalPlayer()->getMoney()->countMoney() - moneyOnTheWay();
	return TouchControls_unitsForHold( now - theFan.litSince, item.cost, purse );
}

/* The finger leaves a held fan key.  A tap is the key's default.  Off an open fan: the lit item's
	 job; a category or More stays open for a second tap; a unit goes as many times as the finger held
	 it.  Let go inside the cancel ring, nothing is lit and nothing goes. */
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
			theFan.openedFirst = FALSE;
			theFan.sticky = TRUE;
			return;
		case JOB_MORE:
			theFan.page[ theFan.litLevel ] = nextPage( view.all[ theFan.litLevel ], theFan.page[ theFan.litLevel ], theFan.litLevel );
			if (theFan.litLevel == 0)
				theFan.opened = -1;
			theFan.sticky = TRUE;
			return;
		case JOB_QUEUE_UNIT:
			if (lit->usable)
				queueItem( *lit, FALSE, unitsHeld( *lit, Clock_Milliseconds() ) );
			break;
		default:
			if (lit->usable)
				queueItem( *lit, Clock_Milliseconds() - theFan.litSince >= LONG_PRESS_MS );
			break;
	}
	closeFan();
}

/* A tap while a fan stands open: on an item it picks it (a category opens, More turns its page, a
	 unit queues one or an entry goes back and the fan stays); anywhere else the fan closes, and only a tap on its own key is
	 the fan's. */
Bool tapOpenFan( Int x, Int y )
{
	const FanView view = viewFan();
	Int level = 0, place = 0;
	if (!tappedItem( view, x, y, level, place ))
	{
		// a wheel's tap anywhere on its bed or the act key under it is its own: it closes, and no key hidden
		// under the bed takes it
		const ICoord2D at = { x, y };
		const Bool ownKey = controlAt( x, y ) == theFan.key
			|| (view.wheel && distanceBetween( at, view.ring[ 0 ].origin ) < WHEEL_REACH * dpPixels());
		closeFan();
		return ownKey;
	}
	const Item &item = view.shown[ level ].items[ place ];
	switch (item.job)
	{
		case JOB_OPEN:
			theFan.opened = place;
			theFan.openedFirst = FALSE;
			theFan.page[ 1 ] = 0;
			return TRUE;
		case JOB_MORE:
			theFan.page[ level ] = nextPage( view.all[ level ], theFan.page[ level ], level );
			if (level == 0)
				theFan.opened = -1;
			return TRUE;
		case JOB_QUEUE_UNIT:
		case JOB_CANCEL:					// the fan stays, for the next unit or the next entry back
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
	 a unit held under it counts one more every REPEAT_MS, shown on its badge and queued as the finger
	 lets go on it (ANDROID-SMART-COMMANDS.md: let go inside 48 dp of the key is a cancel, so nothing
	 goes out before then); an open fan with nothing left closes. */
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
	theFan.repeats = lit != NULL && lit->job == JOB_QUEUE_UNIT && lit->usable ? unitsHeld( *lit, now ) : 0;
}

//-------------------------------------------------------------------------------------------------
// drawing

enum Align { ALIGN_START, ALIGN_MIDDLE, ALIGN_END };

/// the font every text of the controls at `sizeDp` is drawn in
GameFont *fontOf( Real sizeDp )
{
	enum { SMALLEST_POINT_SIZE = 8 };
	// a font is asked for in points, which GDI draws at 96 to the inch: a pixel is three quarters of a point
	const Real POINTS_PER_PIXEL = 72.0f / 96.0f;
	const Int size = max( REAL_TO_INT( px( sizeDp ) * POINTS_PER_PIXEL ), (Int)SMALLEST_POINT_SIZE );
	return TheFontLibrary->getFont( "Arial", size, TRUE );
}

DisplayString *textOf( Int slot, const UnicodeString &string, Real sizeDp )
{
	if (theTexts[ slot ] == NULL)
		theTexts[ slot ] = TheDisplayStringManager->newDisplayString();
	DisplayString *text = theTexts[ slot ];
	if (text->getText().compare( string ) != 0)
		text->setText( string );
	GameFont *font = fontOf( sizeDp );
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

/// a line centred on (x, y) keyed out of a busy picture under it: a dark outline all round, then the ink
void drawOutlinedText( Int slot, const UnicodeString &string, Real sizeDp, Int x, Int y, Color color )
{
	DisplayString *text = textOf( slot, string, sizeDp );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int left = x - width / 2, top = y - height / 2;
	const Int o = max( 1, px( 1.0f ) );
	const Color dark = GameMakeColor( 0, 0, 0, 230 );
	// each pass draws the ink's shape twice in the dark: at the pass's corner and at its opposite one
	const Int corners[ 2 ][ 2 ] = { { -o, -o }, { o, -o } };
	for (Int i = 0; i < 2; ++i)
		text->draw( left + corners[ i ][ 0 ], top + corners[ i ][ 1 ], dark, dark, -2 * corners[ i ][ 0 ], -2 * corners[ i ][ 1 ] );
	text->draw( left - o, top, dark, dark, 2 * o, 0 );
	text->draw( left, top - o, dark, dark, 0, 2 * o );
	text->draw( left, top, color, SHADOW );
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

/* The Android HUD's own pieces (Tools/hud_touch_android.py, TouchA<Piece><Side>), each painted for the place it
	 stands; a side's sheet only, so a watcher, who has no side, keeps the shared art.  Sizes in dp they are
	 painted for, so a key the layout sizes otherwise still fits its spot. */
const Real ANDROID_KEY_DP = 48.0f;				///< TouchAKey<K>: ALERT, IDLE and the arc's small keys
const Real ANDROID_STICK_DP = 60.0f;			///< TouchAStick's radius
const Real ACT_WORD_DP = 27.0f;					///< the act key's word this far under its centre, its glyph 6 dp over it (hud_touch_android.py)
const UnsignedInt ANDROID_DIM_SHADE = 150;	///< a key with nothing to do drawn this grey
const UnsignedInt ANDROID_PRESS_LIFT = 56;	///< and a held one's face added this much light

/// `image` at its own size times `scale`, centred on (cx, cy), in `colour` and `mode`
void drawImageCentred( const Image *image, Int cx, Int cy, Real scale, Color colour, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA )
{
	const Int halfWidth = REAL_TO_INT( artPixels( image->getImageWidth() ) * scale / 2.0f );
	const Int halfHeight = REAL_TO_INT( artPixels( image->getImageHeight() ) * scale / 2.0f );
	TheDisplay->drawImage( image, cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight, colour, mode );
}

const char *theActFaceShown = "";		///< the act key's face the last pass drew, empty for the shared key

/// the act key's corner housing and the lens of `face` (Ground, Own, Enemy, ...) over it; FALSE without the art
Bool drawActKey( Int cx, Int cy, Int radius, const char *face, Bool pressed, Bool dim )
{
	const Image *body = imageNamed( "TouchAActBody" );
	const Image *lens = imageNamed( nameWith( "TouchAActFace", face ) );
	if (body == NULL || lens == NULL)
		return FALSE;
	theActFaceShown = face;
	const Real scale = radius / (MAIN_RADIUS * dpPixels());
	const UnsignedInt shade = dim ? ANDROID_DIM_SHADE : 255;
	const Color colour = GameMakeColor( shade, shade, shade, theKeyAlpha );
	drawImageCentred( body, cx, cy, scale, colour );
	drawImageCentred( lens, cx, cy, scale, colour );
	if (pressed)
	{
		const UnsignedInt lift = ANDROID_PRESS_LIFT * theKeyAlpha / 255;
		drawImageCentred( lens, cx, cy, scale, GameMakeColor( lift, lift, lift, 255 ), Display::DRAW_IMAGE_ADDITIVE );
	}
	return TRUE;
}

/// TouchAKey<kind><state> fitted to a key of `radius`; FALSE without the art, and in Direct Strike, whose match keeps
/// the shared art as its act key does
Bool drawAndroidKey( const char *kind, const char *state, Int cx, Int cy, Int radius )
{
	if (laneMatch())
		return FALSE;
	AsciiString name = nameWith( "TouchAKey", kind );
	name.concat( state );
	return drawCentred( name, cx, cy, radius / (ANDROID_KEY_DP / 2.0f * dpPixels()) );
}

/// TouchAKey<kind><state> at the size it was painted for (48 dp, the wheel keys 54), centred on (cx, cy): the arc's
/// keys take more ground to the finger than they show, never a stretched picture
Bool drawAndroidKeyOwn( const char *kind, const char *state, Int cx, Int cy )
{
	if (laneMatch())
		return FALSE;
	AsciiString name = nameWith( "TouchAKey", kind );
	name.concat( state );
	return drawCentred( name, cx, cy );
}

/// the half width the key art of `kind` shows, in pixels (its shadow's pad left out), the key's radius where it
/// draws at its own size: 24 dp, or 27 for the wheel keys
Int androidKeyRadius( const char *kind )
{
	const Bool wheel = strcmp( kind, "Team" ) == 0 || strcmp( kind, "Build" ) == 0 || strcmp( kind, "Units" ) == 0
		|| strcmp( kind, "Powers" ) == 0 || strcmp( kind, "Context" ) == 0;
	return px( wheel ? 27.0f : ANDROID_KEY_DP / 2.0f );
}

/// an act-anchored piece (Rails, WheelBed, ...) at its own size: hud_touch_android.py paints the act key's centre
/// ANCHOR_DP in from the piece's right and foot, so that point lands on (cx, cy)
Bool drawAnchored( const AsciiString &name, Int cx, Int cy )
{
	const Real ANCHOR_DP = 48.0f;
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int right = cx + px( ANCHOR_DP ), foot = cy + px( ANCHOR_DP );
	TheDisplay->drawImage( image, right - artPixels( image->getImageWidth() ), foot - artPixels( image->getImageHeight() ),
		right, foot, faded( theKeyAlpha ) );
	return TRUE;
}

/// the side's own glyph TouchAGlyph<name> (32 dp) at `size` dp centred on (cx, cy), grey when dim; FALSE without it
Bool drawAndroidGlyph( const char *name, Int cx, Int cy, Real size, Bool dim )
{
	const Image *glyph = laneMatch() ? NULL : imageNamed( nameWith( "TouchAGlyph", name ) );
	if (glyph == NULL)
		return FALSE;
	const UnsignedInt shade = dim ? ANDROID_DIM_SHADE : 255;
	drawImageCentred( glyph, cx, cy, size / 32.0f, GameMakeColor( shade, shade, shade, theKeyAlpha ) );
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

/// a piece at its own size centred on (cx, cy) as drawCentred puts it, only the part a wedge from that centre
/// covers: `fromDegrees` clockwise from twelve o'clock through `sweepDegrees`; FALSE without the art
Bool drawCentredWedge( const char *name, Int cx, Int cy, Real fromDegrees, Real sweepDegrees, Color color )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int halfWidth = REAL_TO_INT( artPixels( image->getImageWidth() ) / 2.0f );
	const Int halfHeight = REAL_TO_INT( artPixels( image->getImageHeight() ) / 2.0f );
	TheDisplay->drawImageWedge( image, cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight, fromDegrees, sweepDegrees, color );
	return TRUE;
}

/// the side's light (hud_touch_android.py's accent): America's ice blue, China's gold, the GLA's orange
Color sideLight( UnsignedInt alpha = 255 )
{
	if (strcmp( theSideSuffix, "China" ) == 0)
		return GameMakeColor( 255, 196, 82, alpha );
	if (strcmp( theSideSuffix, "Gla" ) == 0)
		return GameMakeColor( 255, 162, 52, alpha );
	return GameMakeColor( 110, 186, 255, alpha );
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

const Real TAG_PAD_ACROSS = 6.0f, TAG_PAD_DOWN = 4.0f;

/// a tag's plate for `string` placed by (x, y) and the two alignments, its padding included
IRegion2D tagBox( Int slot, const UnicodeString &string, Int x, Int y, Align across, Align down )
{
	DisplayString *text = textOf( slot, string, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int padX = px( TAG_PAD_ACROSS ), padY = px( TAG_PAD_DOWN );
	const Int left = (across == ALIGN_START ? x : across == ALIGN_MIDDLE ? x - width / 2 : x - width);
	const Int top = (down == ALIGN_START ? y : down == ALIGN_MIDDLE ? y - height / 2 : y - height);
	IRegion2D box;
	box.lo.x = left - padX;
	box.lo.y = top - padY;
	box.hi.x = left + width + padX;
	box.hi.y = top + height + padY;
	return box;
}

/// a word over the battlefield on a small dark plate filling `box`, as tagBox measured it
void drawTagIn( Int slot, const UnicodeString &string, const IRegion2D &box, Bool dim )
{
	DisplayString *text = textOf( slot, string, LABEL_DP );
	if (!drawNine( "TouchTag", box ))
	{
		fillBox( box, GameMakeColor( 6, 9, 13, 200 ) );
		outlineBox( box, lineWidth(), GameMakeColor( 96, 104, 118, 255 ) );
	}
	text->draw( box.lo.x + px( TAG_PAD_ACROSS ), box.lo.y + px( TAG_PAD_DOWN ), dim ? DIM : WHITE, SHADOW );
}

/// a word over the battlefield on a small dark plate: the arc keys' names
void drawTag( Int slot, const UnicodeString &string, Int x, Int y, Align across, Align down, Bool dim )
{
	drawTagIn( slot, string, tagBox( slot, string, x, y, across, down ), dim );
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
		case GLYPH_RANK:
			drawStar( cx, cy, h, width, color );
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
		case GLYPH_GARRISON:
			// a house with a man's head in its door
			TheDisplay->drawOpenRect( cx - h * 3 / 4, cy - h / 6, h * 3 / 2, h * 7 / 6, width, color );
			TheDisplay->drawLine( cx - h, cy - h / 6, cx, cy - h, width, color );
			TheDisplay->drawLine( cx, cy - h, cx + h, cy - h / 6, width, color );
			fillDisc( cx, cy + h / 3, size / 9, color );
			break;
		case GLYPH_EVACUATE:
			// a door with an arrow leaving it
			TheDisplay->drawOpenRect( cx - h, cy - h, h, 2 * h, width, color );
			TheDisplay->drawLine( cx - h / 2, cy, cx + h, cy, width, color );
			TheDisplay->drawLine( cx + h, cy, cx + h / 2, cy - h / 2, width, color );
			TheDisplay->drawLine( cx + h, cy, cx + h / 2, cy + h / 2, width, color );
			break;
		case GLYPH_PLAYERS:
		{
			// three heads and shoulders side by side, the middle one in front
			for (Int i = -1; i <= 1; i += 2)
			{
				const Int x = cx + i * size / 3;
				fillDisc( x, cy - h / 3, size / 10, color );
				TheDisplay->drawFillRect( x - size / 7, cy + h / 8, 2 * (size / 7), h * 5 / 8, color );
			}
			fillDisc( cx, cy - h / 2, size / 8, color );
			TheDisplay->drawFillRect( cx - size / 5, cy, 2 * (size / 5), h, color );
			break;
		}
		case GLYPH_CHAT:
			// a speech bubble with its tail at the bottom left
			TheDisplay->drawOpenRect( cx - h, cy - h * 3 / 4, 2 * h, h * 5 / 4, width, color );
			TheDisplay->drawLine( cx - h / 2, cy + h / 2, cx - h * 3 / 4, cy + h, width, color );
			TheDisplay->drawLine( cx - h * 3 / 4, cy + h, cx - h / 6, cy + h / 2, width, color );
			break;
		case GLYPH_STASH:
		{
			// a stash: three crates stacked, two below and one on them, each with its lid's line
			const Int gap = max( 2, size / 14 );
			const Int side = (size - gap) / 2;
			const Int top = cy - side - gap / 2;
			const Int lefts[ 3 ] = { cx - side / 2, cx - side - gap / 2, cx + gap - gap / 2 };
			const Int tops[ 3 ] = { top, top + side + gap, top + side + gap };
			for (Int i = 0; i < 3; ++i)
			{
				TheDisplay->drawFillRect( lefts[ i ], tops[ i ], side, side, color );
				TheDisplay->drawLine( lefts[ i ], tops[ i ] + side / 3, lefts[ i ] + side, tops[ i ] + side / 3, width, GameMakeColor( 0, 0, 0, 170 ) );
			}
			break;
		}
		case GLYPH_TEAM:
			// three heads, the middle one in front
			for (Int i = -1; i <= 1; i += 2)
				drawRing( cx + i * h * 2 / 3, cy - h / 4, h / 4, width, color );
			fillDisc( cx, cy - h / 6, h / 3, color );
			TheDisplay->drawLine( cx - h, cy + h, cx + h, cy + h, width, color );
			break;
		default:
			// a glyph with no lines of its own: a ring, so the item still reads as one
			drawRing( cx, cy, h * 2 / 3, width, color );
			break;
	}
}

/// a round key: its steel, its glass, pressed lighter, dimmed darker
/// a round key; the arc key's art is painted at KEY_RADIUS, so a smaller key (the d-pad's) draws it scaled down
void drawKey( Int cx, Int cy, Int radius, Bool main, Bool pressed, Bool dim )
{
	const Real scale = main || radius >= px( KEY_RADIUS ) ? 1.0f : radius / (KEY_RADIUS * dpPixels());
	if (!drawCentred( nameWith( main ? "TouchMainKey" : "TouchArcKey", dim ? "I" : pressed ? "P" : "" ), cx, cy, scale ))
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

/* The general's rank as that many stars in a row centred on (cx, cy), no wider than `room`: the
	 points key showed the same three stars at every rank, so the HUD never said the rank at all. */
void drawRankStars( Int cx, Int cy, Int room, Int rank, Color color )
{
	const Int MOST_RANK = 5;
	rank = max( 1, min( MOST_RANK, rank ) );
	const Int pitch = room / rank;
	const Int radius = min( px( 7.0f ), pitch * 9 / 20 );
	const Real width = lineWidth();
	for (Int i = 0; i < rank; ++i)
		drawStar( cx + (2 * i - (rank - 1)) * pitch / 2, cy, radius, width, color );
}

IRegion2D badgeBox( Int slot, Int count, Int right, Int foot );
void drawBadge( Int slot, Int count, Int right, Int foot, Color ink );
IRegion2D sideBadgeBox( Int slot, Int count, Int cx, Int cy );
Bool drawSideBadge( Int slot, Int count, Int cx, Int cy );

IRegion2D thePointsBadge = { { 0, 0 }, { 0, 0 } };	///< the points key's count where the last pass drew it, all zero when hidden
Int thePointsBadgeCount = 0;											///< and the count it showed, 0 when hidden

/* The points key, which opens the promotion screen: the general's rank in stars centred on it, gold
	 and breathing on a 2 s wall-clock beat while points wait, dim with none, and the unspent count on a
	 gold corner badge, none at zero.  It wrote "1 POINT" before, and nothing pulled the eye to it. */
/* The side's rank key (TouchARank, hud_touch_android.py) at its own size on the points key's middle: the side's rank
	 sign, the general's rank written on its promotion ribbon, the ribbon lit and breathing (TouchARankL faded in on a
	 2 s beat, the rank sign gold and the rim glowing) while points wait, and the unspent count on the side's gold badge
	 seated on its top right corner.  FALSE
	 without the art. */
Bool drawSideRankKey( const IRegion2D &key, Player *player )
{
	const Image *rest = laneMatch() ? NULL : imageNamed( "TouchARank" );
	if (rest == NULL)
		return FALSE;
	const Int points = player->getSciencePurchasePoints();
	const Int cx = (key.lo.x + key.hi.x) / 2, cy = (key.lo.y + key.hi.y) / 2;
	const UnsignedInt shade = isHeld( CONTROL_POINTS ) ? 200 : 255;
	drawImageCentred( rest, cx, cy, 1.0f, GameMakeColor( shade, shade, shade, 255 ) );
	if (points > 0)
	{
		const Real beat = 0.5f + 0.5f * cosf( 2.0f * PI * (Clock_Milliseconds() % 2000) / 2000.0f );
		if (const Image *lit = imageNamed( "TouchARankL" ))
			drawImageCentred( lit, cx, cy, 1.0f, GameMakeColor( 255, 255, 255, (Int)(150 + 105 * beat) ) );
	}
	// the ribbon: hud_touch_android.py's rank_key() puts it 23 to 5 dp from the key's right, 4 to 38 dp down its 44
	const Real KEY_WIDTH_DP = 64.0f, KEY_HEIGHT_DP = 44.0f, RIBBON_MID_DP = 14.0f, RIBBON_TOP_DP = 4.0f, RIBBON_TEXT_DP = 16.0f;
	const Int ribbonX = cx + px( KEY_WIDTH_DP / 2.0f - RIBBON_MID_DP );
	const Int ribbonY = cy - px( KEY_HEIGHT_DP / 2.0f - RIBBON_TOP_DP - RIBBON_TEXT_DP / 2.0f );
	UnicodeString rank;
	rank.format( u"%d", player->getRankLevel() );
	// white with a 1 dp dark outline, so it holds on the pale ribbon, lit or not, on every side (the mockup's; a dark
	// figure on the lit ribbon read as a smudge, review 19-2)
	drawOutlinedText( TEXT_RANK, rank, LABEL_DP, ribbonX, ribbonY, WHITE );
	thePointsBadge.lo.x = thePointsBadge.lo.y = thePointsBadge.hi.x = thePointsBadge.hi.y = 0;
	thePointsBadgeCount = 0;
	if (points <= 0)
		return TRUE;
	// seated on the key's top right corner, 4 dp further out and up than review 19-1 sat it (a third over the rim), so it
	// clears the ribbon's figure, which it touched (review 19-2)
	const Real BADGE_HALF_DP = 9.0f, BADGE_OVER_DP = 6.0f, BADGE_OUT_DP = 4.0f;
	const Int badgeX = cx + px( KEY_WIDTH_DP / 2.0f + BADGE_HALF_DP - BADGE_OVER_DP + BADGE_OUT_DP );
	const Int badgeY = cy - px( KEY_HEIGHT_DP / 2.0f - BADGE_HALF_DP + BADGE_OUT_DP );
	if (!drawSideBadge( TEXT_POINTS, points, badgeX, badgeY ))
		return TRUE;
	thePointsBadge = sideBadgeBox( TEXT_POINTS, points, badgeX, badgeY );
	thePointsBadgeCount = points;
	return TRUE;
}

void drawPointsKey( const IRegion2D &key, Player *player )
{
	if (drawSideRankKey( key, player ))
		return;
	const Int points = player->getSciencePurchasePoints();
	drawButton( key, isHeld( CONTROL_POINTS ), FALSE );
	Color stars = DIM;
	if (points > 0)
	{
		const Real beat = 0.5f + 0.5f * cosf( 2.0f * PI * (Clock_Milliseconds() % 2000) / 2000.0f );
		stars = GameMakeColor( 255, 200, 60, (Int)(110 + 145 * beat) );
	}
	drawRankStars( (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2, px( 70.0f ), player->getRankLevel(), stars );
	thePointsBadge.lo.x = thePointsBadge.lo.y = thePointsBadge.hi.x = thePointsBadge.hi.y = 0;
	thePointsBadgeCount = 0;
	if (points <= 0)
		return;
	const Int right = key.hi.x - px( 6.0f );
	const Int foot = key.lo.y + px( 20.0f );
	thePointsBadge = badgeBox( TEXT_POINTS, points, right, foot );
	thePointsBadgeCount = points;
	drawBadge( TEXT_POINTS, points, right, foot, GOLD );
}

/* The map, or without a radar (GLA before its Radar Van, whose Upgrade_GLARadar is the side's only
	 radar; USA and China before their Command Center's; a script hiding it) the desktop bar's empty
	 radar glass: dark, its scan lines, a glow rising from its foot, and the word saying so, since the
	 dark glass alone reads as a fault.  Never a black hole. */
void drawMinimap( const IRegion2D &well, Player *player )
{
	// a map not square fills the well one way only: the glass takes the map's shape and the plate's
	// own glass shows round it, where the radar painted black bands
	IRegion2D box = well;
	const Bool radar = radarShown( player );
	if (radar)
		TheRadar->findDrawPositions( well.lo.x, well.lo.y, well.hi.x - well.lo.x, well.hi.y - well.lo.y, &box.lo, &box.hi );
	// the empty glass in the side's own light (America's ice blue, China's ember, the GLA's amber): America's blue was
	// every side's (review 23-2)
	const Bool china = strcmp( theSideSuffix, "China" ) == 0, gla = strcmp( theSideSuffix, "Gla" ) == 0;
	const Color glass = china ? GameMakeColor( 12, 7, 6, 255 ) : gla ? GameMakeColor( 11, 9, 5, 255 ) : GameMakeColor( 6, 10, 12, 255 );
	const Color rim = china ? GameMakeColor( 182, 150, 120, 255 ) : gla ? GameMakeColor( 178, 162, 128, 255 ) : GameMakeColor( 140, 160, 180, 255 );
	fillBox( box, glass );
	if (radar)
		TheRadar->draw( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y );
	else
	{
		enum { GLOW_BANDS = 12 };
		const Int glowR = china ? 110 : gla ? 104 : 40, glowG = china ? 46 : gla ? 74 : 80, glowB = china ? 26 : gla ? 30 : 100;
		const Int glow = (box.hi.y - box.lo.y) * 2 / 5;
		for (Int i = 0; i < GLOW_BANDS; ++i)
		{
			IRegion2D band = box;
			band.hi.y = box.hi.y - glow * i / GLOW_BANDS;
			band.lo.y = box.hi.y - glow * (i + 1) / GLOW_BANDS;
			fillBox( band, GameMakeColor( glowR, glowG, glowB, 64 * (GLOW_BANDS - i) / GLOW_BANDS ) );
		}
		const Int pitch = max( 3, px( 1.4f ) );
		for (Int y = box.lo.y + pitch - 1; y < box.hi.y; y += pitch)
		{
			IRegion2D line = box;
			line.lo.y = y;
			line.hi.y = y + 1;
			fillBox( line, GameMakeColor( 0, 0, 0, 110 ) );
		}
		// the plates' label size and light grey: the glass's one word, which fits the 76 dp glass in both languages
		drawText( TEXT_NO_RADAR, UIStyle::capitals( word( "GUI:TouchNoRadar" ) ), LABEL_DP, (box.lo.x + box.hi.x) / 2, (box.lo.y + box.hi.y) / 2,
			ALIGN_MIDDLE, ALIGN_MIDDLE, POWER_WORD_COLOUR );
	}
	outlineBox( box, lineWidth(), rim );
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
	// a watcher owns no money and buys no powers: the minimap's plate alone
	const Bool watcher = watching();
	const Bool moneyArt = !watcher && drawPlatePiece( "TouchMoneyPlate", moneyPlate() );
	// TouchMinimapPower at RADAR_SCALE, its safe line standing where it stood at its own size
	Bool minimapArt = FALSE;
	if (const Image *plate = imageNamed( "TouchMinimapPower" ))
	{
		const IRegion2D box = topLeftPlate();
		const Int left = box.lo.x + px( radarX( 0.0f ) );		// left of the screen: the bare strip the camera hole takes
		stretch( plate, left, box.lo.y, left + REAL_TO_INT( artPixels( plate->getImageWidth() ) * RADAR_SCALE ),
			box.lo.y + REAL_TO_INT( artPixels( plate->getImageHeight() ) * RADAR_SCALE ) );
		minimapArt = TRUE;
	}
	else
		drawPlate( topLeftPlate() );
	drawMinimap( minimapBox(), player );
	if (!watcher)
		drawPowerBar( powerChannel(), player, TRUE, minimapArt );
	if (watcher)
		return;
	drawMoney( moneyGlass(), MONEY_INSET_DP, player, moneyArt );

	// the side's rank key stands on its own: the wide shared plate under it read empty round a key a third its width
	if (!pointsBelow() && (laneMatch() || imageNamed( "TouchARank" ) == NULL))
		drawPlatePiece( "TouchPointsPlate", pointsPlate() );
	drawPointsKey( pointsKey(), player );
}

/// a piece standing on the safe area's right edge, its top `y` pixels down; FALSE when the art is missing
Bool drawOnRightEdge( const char *name, Int y )
{
	const Image *image = imageNamed( name );
	if (image == NULL)
		return FALSE;
	const Int right = TheDisplay->getWidth() - px( rightShift() );
	stretch( image, right - artPixels( image->getImageWidth() ), y, right, y + artPixels( image->getImageHeight() ) );
	return TRUE;
}

Int theChipMore = 0;		///< the +N the selection chip showed last pass, 0 for none

/// how many kinds of thing the selection holds
Int selectedKinds( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL)
		return 0;
	std::vector< const ThingTemplate * > kinds;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
	{
		const Object *obj = (*it)->getObject();
		if (obj != NULL && std::find( kinds.begin(), kinds.end(), obj->getTemplate() ) == kinds.end())
			kinds.push_back( obj->getTemplate() );
	}
	return (Int)kinds.size();
}

/* B's tray on the side's art, laid in chipBox from its left: the count socket (the army struck in, the total, the
	 group's health along its foot, 3 dp tall) and a cell a type, the portrait's type first then the most numerous,
	 each its portrait over "x3".  More types than TRAY_CELLS: the last cell is "+N" for the types left over.  Nothing
	 selected: the count socket alone at 0, no empty plate (review 19-2). */
void drawSideTray( void )
{
	const IRegion2D chip = chipBox();
	const Int cellWidth = px( TRAY_CELL_DP ), cellHeight = px( TRAY_CELL_HEIGHT_DP ), gap = px( TRAY_GAP_DP );
	const Int top = (chip.lo.y + chip.hi.y - cellHeight) / 2;
	const UnsignedInt shade = isHeld( CONTROL_SELECTION ) ? 200 : 255;
	const Color colour = GameMakeColor( shade, shade, shade, 255 );
	struct Kind { const ThingTemplate *thing; const Image *portrait; Int count; };
	std::vector< Kind > kinds;
	Real health = 0.0f;
	Int bodies = 0;
	const Object *first = firstSelected();
	static const DrawableList none;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL)
		selected = &none;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
	{
		const Object *obj = (*it)->getObject();
		if (obj == NULL)
			continue;
		if (const BodyModuleInterface *body = obj->getBodyModule())
			if (body->getMaxHealth() > 0.0f)
			{
				health += body->getHealth() / body->getMaxHealth();
				++bodies;
			}
		size_t k = 0;
		while (k < kinds.size() && kinds[ k ].thing != obj->getTemplate())
			++k;
		if (k == kinds.size())
		{
			const Image *portrait = obj->getTemplate()->getSelectedPortraitImage();
			Kind kind = { obj->getTemplate(), portrait != NULL ? portrait : obj->getTemplate()->getButtonImage(), 0 };
			kinds.push_back( kind );
		}
		++kinds[ k ].count;
	}
	// the portrait's type first, as a tap on the tray takes it; then the most numerous
	for (size_t i = 0; i < kinds.size(); ++i)
		for (size_t j = i + 1; j < kinds.size(); ++j)
		{
			const Bool firstJ = first != NULL && kinds[ j ].thing == first->getTemplate();
			const Bool firstI = first != NULL && kinds[ i ].thing == first->getTemplate();
			if (firstJ || (!firstI && kinds[ j ].count > kinds[ i ].count))
				std::swap( kinds[ i ], kinds[ j ] );
		}
	const Int count = TheInGameUI->getSelectCount();

	// the count socket
	Int x = chip.lo.x;
	if (const Image *socket = imageNamed( "TouchATrayCount" ))
		drawImageCentred( socket, x + cellWidth / 2, top + cellHeight / 2, 1.0f, colour );
	UnicodeString figure;
	figure.format( u"%d", count );
	drawText( TEXT_CHIP, figure, 16.0f, x + cellWidth / 2, top + px( 26.0f ), ALIGN_MIDDLE, ALIGN_MIDDLE, count > 0 ? WHITE : DIM );
	if (bodies > 0)
	{
		// hud_touch_android.py's TRAY_BAR: 6 to 34 dp across, 37 to 40 down
		IRegion2D bar = { { x + px( 6.0f ), top + px( 37.0f ) }, { x + px( 34.0f ), top + px( 40.0f ) } };
		const Real share = health / bodies;
		bar.hi.x = bar.lo.x + REAL_TO_INT( (bar.hi.x - bar.lo.x) * share );
		fillBox( bar, share > 0.5f ? GameMakeColor( 110, 226, 90, 255 ) : share > 0.25f ? GameMakeColor( 240, 200, 60, 255 )
			: GameMakeColor( 240, 70, 50, 255 ) );
	}

	// a cell a type, the last "+N" when they overflow
	theChipMore = 0;
	const Int shown = (Int)kinds.size() > TRAY_CELLS ? TRAY_CELLS - 1 : (Int)kinds.size();
	const Int cells = (Int)kinds.size() > TRAY_CELLS ? TRAY_CELLS : shown;
	for (Int i = 0; i < cells; ++i)
	{
		x = chip.lo.x + (i + 1) * (cellWidth + gap);
		if (const Image *slot = imageNamed( "TouchATraySlot" ))
			drawImageCentred( slot, x + cellWidth / 2, top + cellHeight / 2, 1.0f, colour );
		// hud_touch_android.py's TRAY_WINDOW (3 to 37 across, 3 to 29 down) and TRAY_FOOT (31 to 41 down)
		const Int wx0 = x + px( 3.0f ), wy0 = top + px( 3.0f ), wx1 = x + px( 37.0f ), wy1 = top + px( 29.0f );
		const Int footMid = top + px( 36.0f );
		UnicodeString tag;
		if (i < shown)
		{
			const Kind &kind = kinds[ i ];
			if (kind.portrait != NULL && kind.portrait->getImageHeight() > 0)
			{
				// the portrait whole inside the window at its own shape, the glass round it
				const Real aspect = (Real)kind.portrait->getImageWidth() / kind.portrait->getImageHeight();
				Int w = wx1 - wx0, h = wy1 - wy0;
				if (w > REAL_TO_INT( h * aspect ))
					w = REAL_TO_INT( h * aspect );
				else
					h = REAL_TO_INT( w / aspect );
				const Int cx = (wx0 + wx1) / 2, cy = (wy0 + wy1) / 2;
				TheDisplay->drawImage( kind.portrait, cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h, colour );
			}
			tag.format( u"x%d", kind.count );
			drawText( TEXT_TRAY_CELL + i, tag, 11.0f, wx1 - px( 2.0f ), footMid, ALIGN_END, ALIGN_MIDDLE, WHITE );
		}
		else
		{
			theChipMore = (Int)kinds.size() - shown;
			tag.format( u"+%d", theChipMore );
			drawText( TEXT_TRAY_CELL + i, tag, FIGURE_DP, (wx0 + wx1) / 2, (wy0 + wy1) / 2, ALIGN_MIDDLE, ALIGN_MIDDLE, sideLight() );
		}
	}
}

/// the top right plate: the selection chip and the options key
void drawTopRight( void )
{
	if (sideTray())
	{
		drawSideTray();
		const IRegion2D options = optionsBox();
		if (drawAndroidKeyOwn( "Menu", isHeld( CONTROL_OPTIONS ) ? "P" : "", (options.lo.x + options.hi.x) / 2, (options.lo.y + options.hi.y) / 2 ))
			return;
	}
	const Bool artPlate = drawOnRightEdge( "TouchTopRight", px( topShift() ) );
	if (!artPlate)
		drawPlate( topRightPlate() );

	// a key while a tap on it takes the portrait's type, a recessed readout while it has nothing to take
	const IRegion2D chip = chipBox();
	const Int count = TheInGameUI->getSelectCount();
	if (count > 0 && !watching())
		drawButton( chip, isHeld( CONTROL_SELECTION ), FALSE );
	else
		drawWell( chip, artPlate );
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
	// nothing selected on a side with its own art: the empty count tile, the squad glyph struck in dim, never a sentence
	const Bool emptyTile = count == 0 && !laneMatch() && drawAndroidGlyph( "Team", (chip.lo.x + chip.hi.x) / 2, mid, 26.0f, TRUE );
	// B's tray on the side's art: the count beside the portrait as a figure, no word, and the kinds the portrait does
	// not show on the side's +N chip after it (TouchAChip, 18 dp tall)
	const Bool sideChip = count > 0 && !laneMatch() && !watching() && imageNamed( "TouchAChipL" ) != NULL;
	theChipMore = 0;
	if (sideChip)
	{
		UnicodeString figure;
		figure.format( u"%d", count );
		Int width = 0, height = 0;
		textOf( TEXT_CHIP, figure, FIGURE_DP )->getSize( &width, &height );
		drawText( TEXT_CHIP, figure, FIGURE_DP, x, mid, ALIGN_START, ALIGN_MIDDLE, WHITE );
		const Int more = selectedKinds() - 1;
		if (more > 0)
		{
			UnicodeString plus;
			plus.format( u"+%d", more );
			DisplayString *text = textOf( TEXT_CHIP_MORE, plus, LABEL_DP );
			Int plusWidth = 0, plusHeight = 0;
			text->getSize( &plusWidth, &plusHeight );
			IRegion2D plate;
			plate.lo.x = x + width + px( 6.0f );
			plate.hi.x = plate.lo.x + max( plusWidth + 2 * px( NAMEPLATE_PAD ), px( 18.0f ) );
			plate.lo.y = mid - px( 9.0f );
			plate.hi.y = plate.lo.y + px( 18.0f );
			if (plate.hi.x <= chip.hi.x - px( 4.0f ) && drawThree( "TouchAChip", plate ))
			{
				text->draw( (plate.lo.x + plate.hi.x - plusWidth) / 2, (plate.lo.y + plate.hi.y - plusHeight) / 2, WHITE, SHADOW );
				theChipMore = more;
			}
		}
	}
	if (!emptyTile && !sideChip)
	{
		// in capitals, as every other plate's word, by the language's rule; a count with its word too wide
		// for the well beside the portrait is the count alone, never a word cut off
		UnicodeString chipText = word( "GUI:TouchNoneSelected" );
		if (count > 0)
			chipText.format( word( "GUI:TouchSelected" ), count );
		chipText = UIStyle::capitals( chipText );
		if (count > 0)
		{
			Int width = 0, height = 0;
			textOf( TEXT_CHIP, chipText, LABEL_DP )->getSize( &width, &height );
			if (x + width > chip.hi.x - px( 8.0f ))
				chipText.format( u"%d", count );
		}
		drawText( TEXT_CHIP, chipText, LABEL_DP, x, mid, ALIGN_START, ALIGN_MIDDLE, count > 0 ? WHITE : POWER_WORD_COLOUR );
	}

	const IRegion2D options = optionsBox();
	// the side's menu key, the gear struck in, painted 48 dp for this box
	if (drawAndroidKeyOwn( "Menu", isHeld( CONTROL_OPTIONS ) ? "P" : "", (options.lo.x + options.hi.x) / 2, (options.lo.y + options.hi.y) / 2 ))
		return;
	drawButton( options, isHeld( CONTROL_OPTIONS ), FALSE );
	drawGlyph( GLYPH_OPTIONS, (options.lo.x + options.hi.x) / 2, (options.lo.y + options.hi.y) / 2, px( 26.0f ), FALSE );
}

/// a count's plate with its right and foot edges there
IRegion2D badgeBox( Int slot, Int count, Int right, Int foot )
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
	return box;
}

void drawBadge( Int slot, Int count, Int right, Int foot, Color ink = WHITE )
{
	const IRegion2D box = badgeBox( slot, count, right, foot );
	DisplayString *text = theTexts[ slot ];
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	if (!drawThree( "TouchBadge", box ))
	{
		fillBox( box, GameMakeColor( 6, 10, 14, 225 ) );
		outlineBox( box, lineWidth(), GameMakeColor( 170, 180, 190, 255 ) );
	}
	text->draw( box.lo.x + px( 4.0f ), (box.lo.y + box.hi.y - height) / 2, ink, SHADOW );
}

/// `count` on the side's gold badge (TouchABadge, 18 dp tall), centred on (cx, cy) and never narrower than tall,
/// in dark ink as a stamped figure; FALSE without the art
IRegion2D sideBadgeBox( Int slot, Int count, Int cx, Int cy )
{
	const Real BADGE_DP = 18.0f, BADGE_PAD_DP = 5.0f;
	UnicodeString number;
	number.format( u"%d", count );
	DisplayString *text = textOf( slot, number, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int half = max( px( BADGE_DP ), width + 2 * px( BADGE_PAD_DP ) ) / 2;
	IRegion2D box;
	box.lo.x = cx - half;
	box.hi.x = cx + half;
	box.lo.y = cy - px( BADGE_DP / 2.0f );
	box.hi.y = cy + px( BADGE_DP / 2.0f );
	return box;
}

Bool drawSideBadge( Int slot, Int count, Int cx, Int cy )
{
	if (laneMatch() || imageNamed( "TouchABadgeL" ) == NULL)
		return FALSE;
	const IRegion2D box = sideBadgeBox( slot, count, cx, cy );
	DisplayString *text = theTexts[ slot ];
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	drawThree( "TouchABadge", box );
	text->draw( cx - width / 2, cy - height / 2, GameMakeColor( 28, 20, 6, theKeyAlpha ), GameMakeColor( 255, 236, 160, theKeyAlpha / 2 ) );
	return TRUE;
}

/* The big map without a radar: the ground's own picture where the map stands, dark under the radar
	 glass's scan lines and its glow, and two lines saying what is missing and what a tap still does.  The
	 picture is the terrain alone (Radar::drawTerrain), never a unit or the shroud's edge. */
void drawBlindMap( const IRegion2D &glass )
{
	ICoord2D ul, lr;
	TheRadar->findDrawPositions( glass.lo.x, glass.lo.y, glass.hi.x - glass.lo.x, glass.hi.y - glass.lo.y, &ul, &lr );
	if (TheRadar->drawTerrain( ul.x, ul.y, lr.x, lr.y, FALSE ))
		fillBox( glass, GameMakeColor( 4, 8, 10, 175 ) );
	enum { GLOW_BANDS = 12 };
	const Int glow = (glass.hi.y - glass.lo.y) * 2 / 5;
	for (Int i = 0; i < GLOW_BANDS; ++i)
	{
		IRegion2D band = glass;
		band.hi.y = glass.hi.y - glow * i / GLOW_BANDS;
		band.lo.y = glass.hi.y - glow * (i + 1) / GLOW_BANDS;
		fillBox( band, GameMakeColor( 40, 80, 100, 48 * (GLOW_BANDS - i) / GLOW_BANDS ) );
	}
	const Int pitch = max( 3, px( 1.4f ) );
	for (Int y = glass.lo.y + pitch - 1; y < glass.hi.y; y += pitch)
	{
		IRegion2D line = glass;
		line.lo.y = y;
		line.hi.y = y + 1;
		fillBox( line, GameMakeColor( 0, 0, 0, 90 ) );
	}
	// where the crosshair looks, as the legend's camera mark, so the legend's first row holds here too
	const ICoord2D crosshair = { (Int)TheDisplay->getWidth() / 2, (Int)TheDisplay->getHeight() / 2 };
	Coord3D look;
	ICoord2D cell;
	if (TheTacticalView && TheTacticalView->screenToTerrain( &crosshair, &look ) && TheRadar->worldToRadar( &look, &cell ))
	{
		const Int x = ul.x + cell.x * (lr.x - ul.x) / RADAR_CELL_WIDTH;
		const Int y = ul.y + (RADAR_CELL_HEIGHT - 1 - cell.y) * (lr.y - ul.y) / RADAR_CELL_HEIGHT;
		const Int half = px( 9.0f ), narrow = half * 2 / 3;
		TheDisplay->drawLine( x - narrow, y - half, x + narrow, y - half, lineWidth(), WHITE );
		TheDisplay->drawLine( x + narrow, y - half, x + half, y + half, lineWidth(), WHITE );
		TheDisplay->drawLine( x + half, y + half, x - half, y + half, lineWidth(), WHITE );
		TheDisplay->drawLine( x - half, y + half, x - narrow, y - half, lineWidth(), WHITE );
	}

	const Int cx = (glass.lo.x + glass.hi.x) / 2, cy = (glass.lo.y + glass.hi.y) / 2;
	// the word on a tag of its own, so the ground under it never eats it
	const UnicodeString title = UIStyle::capitals( word( "GUI:TouchNoRadar" ) );
	const IRegion2D tag = tagBox( TEXT_NO_RADAR, title, cx, cy - px( 4.0f ), ALIGN_MIDDLE, ALIGN_END );
	drawTagIn( TEXT_NO_RADAR, title, tag, FALSE );
	drawText( TEXT_NO_RADAR_LINE, word( "GUI:TouchNoRadarLine" ), LABEL_DP, cx, cy + px( 8.0f ), ALIGN_MIDDLE, ALIGN_START, POWER_WORD_COLOUR );
}

void drawBigMap( Player *player )
{
	// the screen black over everything the HUD drew before it, the world, the trays and the message lines
	fillBox( boxAt( 0.0f, 0.0f, screenWidthDp() + 1.0f, screenHeightDp() + 1.0f ), GameMakeColor( 0, 0, 0, 255 ) );
	// the map alone: the radar, or without one the ground in the dark
	const IRegion2D glass = bigMapBox();
	if (radarShown( player ))
		TheRadar->draw( glass.lo.x, glass.lo.y, glass.hi.x - glass.lo.x, glass.hi.y - glass.lo.y );
	else
		drawBlindMap( glass );
}

/// a small chevron at (cx, cy) pointing `dx`, `dy` (one of them 0, the other 1 or -1), `size` pixels long
void drawChevron( Int cx, Int cy, Int dx, Int dy, Int size, Color color )
{
	const Int half = size / 2;
	const Int tipX = cx + dx * half / 2, tipY = cy + dy * half / 2;
	const Int backX = cx - dx * half / 2, backY = cy - dy * half / 2;
	TheDisplay->drawLine( backX - dy * half, backY - dx * half, tipX, tipY, lineWidth() * 1.5f, color );
	TheDisplay->drawLine( backX + dy * half, backY + dx * half, tipX, tipY, lineWidth() * 1.5f, color );
}

void drawStick( void )
{
	ICoord2D stick;
	Int radius;
	spotOf( CONTROL_STICK, stick, radius );
	// the art is painted for a 72 dp stick
	const Real ART_STICK_RADIUS = 72.0f;
	// the side's own stick, painted for this radius with its direction notches cut in the rim
	const Bool android = !laneMatch() && drawCentred( "TouchAStick", stick.x, stick.y, STICK_RADIUS / ANDROID_STICK_DP );
	const Real scale = android ? STICK_RADIUS / ANDROID_STICK_DP : STICK_RADIUS / ART_STICK_RADIUS;
	if (!android && !drawCentred( "TouchStick", stick.x, stick.y, scale ))
	{
		fillDisc( stick.x, stick.y, radius, GameMakeColor( 6, 16, 24, 190 ) );
		drawRing( stick.x, stick.y, radius, lineWidth() * 2.0f, GameMakeColor( 120, 145, 170, 255 ) );
	}
	// four chevrons pointing out, their tips 6 dp inside the rim, in place of a written CAMERA: the stick says
	// what it does by its look, and the knob passes over them
	const Int CHEVRON_DP = 12;
	const Int out = radius - px( 6.0f + CHEVRON_DP / 4.0f );
	const Color mark = GameMakeColor( 170, 178, 190, 255 );
	if (!android)
	{
		drawChevron( stick.x, stick.y - out, 0, -1, px( (Real)CHEVRON_DP ), mark );
		drawChevron( stick.x + out, stick.y, 1, 0, px( (Real)CHEVRON_DP ), mark );
		drawChevron( stick.x, stick.y + out, 0, 1, px( (Real)CHEVRON_DP ), mark );
		drawChevron( stick.x - out, stick.y, -1, 0, px( (Real)CHEVRON_DP ), mark );
	}
	const char *knobName = android ? (theStickHeld ? "TouchAKnobP" : "TouchAKnob") : "TouchStickKnob";
	const Image *knobArt = imageNamed( knobName );
	const Int knobRadius = knobArt != NULL ? REAL_TO_INT( artPixels( knobArt->getImageWidth() ) * scale / 2.0f ) : radius / 3;
	ICoord2D knob = stick;
	if (theStickHeld && radius > 0)
	{
		Real dx = (Real)(theStickAt.x - stick.x), dy = (Real)(theStickAt.y - stick.y);
		const Real length = sqrtf( dx * dx + dy * dy );
		if (length > radius)
		{
			dx *= radius / length;
			dy *= radius / length;
		}
		// the input reads the full throw; the knob travels only until its edge meets the rim, so at full push
		// it stays inside its ring and off ZOOM's track beside it
		const Real travel = (Real)max( 0, radius - knobRadius ) / radius;
		knob.x = stick.x + REAL_TO_INT( dx * travel );
		knob.y = stick.y + REAL_TO_INT( dy * travel );
	}
	if (!drawCentred( knobName, knob.x, knob.y, scale ))
	{
		fillDisc( knob.x, knob.y, knobRadius, theStickHeld ? GameMakeColor( 80, 110, 140, 240 ) : GameMakeColor( 40, 60, 80, 230 ) );
		drawRing( knob.x, knob.y, knobRadius, lineWidth(), GameMakeColor( 170, 190, 210, 255 ) );
	}
}

/* ZOOM and TURN: each a TouchButton well with its ends marked (+ and - for the zoom, the way it turns for
	 the heading) and a round key of the arc's art as its thumb, off the middle as far as the finger pushes.
	 TURN's thumb carries the compass: its needle points where the map's north stands on the screen. */
/// the bearing `bearing` (radians, 0 north, east a quarter turn on) as an offset from the heading the camera faces,
/// -PI to PI
Real bearingOff( Real bearing )
{
	Real off = bearing - TheTacticalView->getAngle();
	while (off > PI)
		off -= 2.0f * PI;
	while (off < -PI)
		off += 2.0f * PI;
	return off;
}

/* ZOOM and TURN in the side's art, each at the size it was painted for, centred in its track (whose whole 48 dp the
	 finger still has): the slim rail with the magnifiers at its ends and its thumb across it, and the N strip with
	 the heading's tape in its glass, read under TURN's frame (a cardinal tick every quarter, a short one between, N
	 written where north lies).  FALSE without the art: a watcher and Direct Strike keep the shared track. */
Bool drawSideSlider( Control control, const IRegion2D &track, Int travel )
{
	const Bool zoom = control == CONTROL_ZOOM;
	if (laneMatch() || imageNamed( zoom ? "TouchARail" : "TouchACompass" ) == NULL)
		return FALSE;
	const Int cx = (track.lo.x + track.hi.x) / 2, cy = (track.lo.y + track.hi.y) / 2;
	if (zoom)
	{
		drawCentred( "TouchARail", cx, cy );
		drawCentred( "TouchARailThumb", cx, cy - travel );
		return TRUE;
	}
	drawCentred( "TouchACompass", cx, cy );
	const Real GLASS_HALF_DP = 50.0f, GLASS_HALF_DOWN_DP = 8.0f;		// hud_touch_android.py's compass(): 10 to 110 of 120, 4 to 20 of 24
	const Real perRadian = px( GLASS_HALF_DP - 4.0f ) / (PI / 2.0f);		// a quarter turn either way shows
	const Color tick = GameMakeColor( 186, 192, 200, theKeyAlpha );
	for (Int k = 0; k < 8; ++k)
	{
		const Real off = bearingOff( k * PI / 4.0f );
		const Int x = cx + REAL_TO_INT( off * perRadian );
		if (x < cx - px( GLASS_HALF_DP - 4.0f ) || x > cx + px( GLASS_HALF_DP - 4.0f ))
			continue;
		if (k == 0)
		{
			drawText( TEXT_NORTH, word( "GUI:TouchNorth" ), LABEL_DP, x, cy, ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
			continue;
		}
		const Int reach = px( k % 2 == 0 ? GLASS_HALF_DOWN_DP - 2.0f : 3.0f );
		TheDisplay->drawLine( x, cy - reach, x, cy + reach, lineWidth() * (k % 2 == 0 ? 1.5f : 1.0f), tick );
	}
	drawCentred( "TouchACompassThumb", cx + travel, cy );
	return TRUE;
}

void drawSlider( Control control )
{
	const IRegion2D track = sliderTrack( control );
	const Bool held = grabOn( control ) != NULL;
	if (drawSideSlider( control, track, REAL_TO_INT( sliderPush( control ) * sliderTravel( control ) ) ))
		return;
	drawButton( track, FALSE, FALSE );
	const Bool zoom = control == CONTROL_ZOOM;
	const Int cx = (track.lo.x + track.hi.x) / 2, cy = (track.lo.y + track.hi.y) / 2;
	const Int end = px( SLIDER_THICK * 0.5f ) - px( 2.0f );
	const Color mark = GameMakeColor( 170, 178, 190, 255 );
	if (zoom)
	{
		// + and - drawn as strokes the way TURN's chevrons are, so the minus is as long as the plus
		const Int arm = px( 12.0f ) / 2;
		const Int plusY = track.lo.y + end, minusY = track.hi.y - end;
		TheDisplay->drawLine( cx - arm, plusY, cx + arm, plusY, lineWidth() * 1.5f, mark );
		TheDisplay->drawLine( cx, plusY - arm, cx, plusY + arm, lineWidth() * 1.5f, mark );
		TheDisplay->drawLine( cx - arm, minusY, cx + arm, minusY, lineWidth() * 1.5f, mark );
	}
	else
	{
		drawChevron( track.lo.x + end, cy, -1, 0, px( 12.0f ), mark );
		drawChevron( track.hi.x - end, cy, 1, 0, px( 12.0f ), mark );
	}
	const Int travel = REAL_TO_INT( sliderPush( control ) * sliderTravel( control ) );
	const Int tx = zoom ? cx : cx + travel, ty = zoom ? cy - travel : cy;
	const Real thumb = SLIDER_THICK * 0.5f;
	if (!drawCentred( nameWith( "TouchArcKey", held ? "P" : "" ), tx, ty, thumb / KEY_RADIUS ))
		drawKey( tx, ty, px( thumb ), FALSE, held, FALSE );
	if (zoom)
	{
		// a magnifier: the lens and its handle
		const Int lens = px( 7.0f );
		drawRing( tx - px( 2.0f ), ty - px( 2.0f ), lens, lineWidth() * 1.5f, WHITE );
		TheDisplay->drawLine( tx + px( 3.0f ), ty + px( 3.0f ), tx + px( 9.0f ), ty + px( 9.0f ), lineWidth() * 2.5f, WHITE );
		return;
	}
	// the compass needle, and the north's letter at its tip
	const Real north = -PI / 2.0f - TheTacticalView->getAngle();
	const Real across = cosf( north ), down = sinf( north );
	const Int tail = px( 8.0f ), tip = px( 5.0f ), letter = px( 13.0f );
	TheDisplay->drawLine( tx - REAL_TO_INT( tail * across ), ty - REAL_TO_INT( tail * down ), tx, ty, lineWidth() * 1.5f, mark );
	TheDisplay->drawLine( tx, ty, tx + REAL_TO_INT( tip * across ), ty + REAL_TO_INT( tip * down ), lineWidth() * 2.5f, GameMakeColor( 230, 70, 50, 255 ) );
	drawText( TEXT_NORTH, word( "GUI:TouchNorth" ), LABEL_DP, tx + REAL_TO_INT( letter * across ), ty + REAL_TO_INT( letter * down ),
		ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
}

void drawSliders( void )
{
	drawSlider( CONTROL_ZOOM );
	drawSlider( CONTROL_TURN );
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

/// a circle of `radius` world units lying on the ground round `at`, as the camera sees it; FALSE off the screen
Bool drawWorldRing( const Coord3D &at, Real radius, Real width, Color color )
{
	enum { SEGMENTS = 48 };
	ICoord2D last, here;
	Bool lastSeen = FALSE, any = FALSE;
	for (Int i = 0; i <= SEGMENTS; ++i)
	{
		const Real angle = 2.0f * PI * i / SEGMENTS;
		// ponytail: flat at the centre's height; a ring on a slope floats or sinks a little
		const Coord3D point = { at.x + radius * cosf( angle ), at.y + radius * sinf( angle ), at.z };
		const Bool seen = TheTacticalView->worldToScreen( &point, &here );
		if (seen && lastSeen)
			TheDisplay->drawLine( last.x, last.y, here.x, here.y, width, color );
		any = any || seen;
		last = here;
		lastSeen = seen;
	}
	return any;
}

/* AIM: the power's own radius on the ground round the crosshair (its name on the title plate is drawn
	 after the top plates, over them); and for STRIKE_MARK_MS after one fired, a ring closing on the spot
	 where it went, fading. */
void drawAim( void )
{
	const UnsignedInt now = Clock_Milliseconds();
	if (theStrike.on && now - theStrike.since < STRIKE_MARK_MS)
	{
		const Real left = 1.0f - (Real)(now - theStrike.since) / STRIKE_MARK_MS;
		const UnsignedInt alpha = (UnsignedInt)(230 * left);
		drawWorldRing( theStrike.at, theStrike.radius, lineWidth() * 2.0f, GameMakeColor( 242, 194, 48, alpha ) );
		drawWorldRing( theStrike.at, theStrike.radius * (0.25f + 0.75f * left), lineWidth(), GameMakeColor( 255, 255, 255, alpha ) );
	}
	else
		theStrike.on = FALSE;
	if (!aiming())
		return;
	const ICoord2D centre = crosshair();
	Coord3D ground;
	if (TheTacticalView->screenToTerrain( &centre, &ground ))
	{
		drawWorldRing( ground, aimRadius( theAim.item ), lineWidth() * 3.0f, GameMakeColor( 0, 0, 0, 120 ) );
		drawWorldRing( ground, aimRadius( theAim.item ), lineWidth() * 1.5f, GameMakeColor( 0, 227, 255, 230 ) );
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

/// `locked`: the crosshair holds a target (aimLocked), and its art goes down twice, the soft edges brighter.
/// `state`: the side's reticle TouchACross<state> for what the act key does there (crossState), NULL for the plain one
const char *theCrossShown = "";		///< the side's reticle state the last pass drew, empty for the shared one

void drawCrosshair( Bool locked = FALSE, const char *state = NULL )
{
	const ICoord2D centre = crosshair();
	AsciiString cross( "TouchCrosshair" );
	theCrossShown = "";
	if (state != NULL && imageNamed( nameWith( "TouchACross", state ) ) != NULL)
	{
		cross = nameWith( "TouchACross", state );
		theCrossShown = state;
	}
	if (drawCentred( cross, centre.x, centre.y ))
	{
		if (locked)
			drawCentred( cross, centre.x, centre.y );
		return;
	}
	const Int radius = px( 13.0f );
	const Real width = max( 2.0f, (locked ? 1.8f : 1.1f) * dpPixels() );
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

	// what the release would take, those the circle passed included, each of them on a small ring of its own
	DrawableList swept;
	sweptUnderCrosshair( radius, swept );
	Int count = 0;
	for (DrawableListIt it = swept.begin(); it != swept.end(); ++it)
	{
		if (!isMineToBoxSelect( *it ))
			continue;
		++count;
		ICoord2D at;
		if (held > SELECT_TAP_MS && TheTacticalView->worldToScreen( (*it)->getPosition(), &at ))
			drawGroundRing( at.x, at.y, start * 0.5f, lineWidth(), GameMakeColor( 0, 227, 255, 150 ) );
	}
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

/* How far a plate under the key at (cx, cy) slides sideways to keep off the other arc keys' rims, which
	 the art's stepped and bevelled corners reach past by a few dp: PRODUCE's plate lay on MOVE's top
	 right rim, below and left of it.  Never so far that the plate leaves its own key's centre. */
Int nameplateSlide( const IRegion2D &plate, Int cx, Int cy )
{
	const Real NAMEPLATE_CLEAR = 4.0f;
	const Int big = 1 << 20;
	Int atLeast = -big, atMost = big;
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		ICoord2D at;
		Int radius;
		spotOf( (Control)i, at, radius );
		if (at.x == cx && at.y == cy)
			continue;
		const Int reach = radius + px( NAMEPLATE_CLEAR );
		const Int dy = at.y < plate.lo.y ? plate.lo.y - at.y : at.y > plate.hi.y ? at.y - plate.hi.y : 0;
		if (dy >= reach)
			continue;
		const Int half = REAL_TO_INT( sqrtf( (Real)(reach * reach - dy * dy) ) );
		if (at.x <= cx)
			atLeast = max( atLeast, at.x + half - plate.lo.x );
		else
			atMost = min( atMost, at.x - half - plate.hi.x );
	}
	Int slide = atLeast > atMost ? (atLeast + atMost) / 2 : atLeast > 0 ? atLeast : atMost < 0 ? atMost : 0;
	const Int most = max( 0, (plate.hi.x - plate.lo.x) / 2 - px( NAMEPLATE_PAD ) );
	return max( -most, min( most, slide ) );
}

/// the most any nameplate drawn this match ran past its key's width, in pixels (0 or less: none did)
Int theNameplateOver = INT_MIN;

/// a nameplate slot's last word as asked, the room and font it was fitted to, and what fitting gave: the
/// fitting measures in a fresh string, so it runs again only when one of the three changes.  std strings,
/// as UIStyle's caches keep: a UnicodeString left in a global would be freed after the allocator is gone
struct FittedPlate { std::basic_string< WideChar > whole; Int widest; GameFont *font; std::basic_string< WideChar > fitted; };
FittedPlate theFittedPlates[ TEXT_COUNT ];
Int theContextPlateSlot = -1;			///< the slot of CONTEXT's plate in the last arc drawn, -1 when it had none

/* A ring key's word on TouchNameplate standing under the key's centre, or on a tag without the art.  The
	 word is fitted to the key's width less the pad (UIStyle's abbreviation, the ellipsis last), so the plate
	 is never wider than the key of `radius` it hangs from and no two plates overlap. */
/// `whole` fitted to a key of `radius` in `slot`'s plate, by the language's short form before any ellipsis; kept,
/// so a key that shows no plate (the side's glyph-only keys) still says what word its job is
UnicodeString fitPlate( Int slot, const UnicodeString &whole, Int radius, const UnicodeString &shortForm )
{
	const Int widest = max( 1, 2 * radius - 2 * px( NAMEPLATE_PAD ) );
	GameFont *font = fontOf( LABEL_DP );
	FittedPlate &fit = theFittedPlates[ slot ];
	if (fit.widest != widest || fit.font != font || fit.whole.compare( whole.str() ) != 0)
	{
		fit.whole = whole.str();
		fit.widest = widest;
		fit.font = font;
		fit.fitted = UIStyle::fitText( whole, font, widest, shortForm ).str();
	}
	return UnicodeString( fit.fitted.c_str() );
}

void drawNameplate( Int slot, const UnicodeString &whole, Int cx, Int cy, Int radius, Bool dim,
	const UnicodeString &shortForm = UnicodeString::TheEmptyString )
{
	const UnicodeString string = fitPlate( slot, whole, radius, shortForm );
	DisplayString *text = textOf( slot, string, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const Int y = cy + px( NAMEPLATE_DROP );
	IRegion2D plate;
	plate.lo.x = cx - width / 2 - px( NAMEPLATE_PAD );
	plate.hi.x = cx + width / 2 + px( NAMEPLATE_PAD );
	plate.lo.y = y - px( NAMEPLATE_HALF_HEIGHT );
	plate.hi.y = y + px( NAMEPLATE_HALF_HEIGHT );
	theNameplateOver = max( theNameplateOver, (plate.hi.x - plate.lo.x) - 2 * radius );
	const Int slide = nameplateSlide( plate, cx, cy );
	plate.lo.x += slide;
	plate.hi.x += slide;
	const Int mid = cx + slide;
	if (!drawThree( "TouchNameplate", plate ))
	{
		drawTag( slot, string, mid, y, ALIGN_MIDDLE, ALIGN_MIDDLE, dim );
		return;
	}
	text->draw( mid - width / 2, y - height / 2, dim ? DIM : WHITE, SHADOW );
}

/// a word already fitted to a key of `radius` on the side's chip (TouchAChip, 18 dp tall), its foot at `foot`,
/// centred over cx; the shared tag without the art.  Counted against the key's width as a nameplate is
void drawChipWord( Int slot, const UnicodeString &string, Int cx, Int foot, Int radius, Bool lit )
{
	const Real CHIP_DP = 18.0f;
	DisplayString *text = textOf( slot, string, LABEL_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	IRegion2D plate;
	plate.lo.x = cx - width / 2 - px( NAMEPLATE_PAD );
	plate.hi.x = cx + width / 2 + px( NAMEPLATE_PAD );
	plate.lo.y = foot - px( CHIP_DP );
	plate.hi.y = foot;
	theNameplateOver = max( theNameplateOver, (plate.hi.x - plate.lo.x) - 2 * radius );
	if (!drawThree( "TouchAChip", plate ))
	{
		drawTagIn( slot, string, plate, FALSE );
		return;
	}
	text->draw( cx - width / 2, (plate.lo.y + plate.hi.y - height) / 2, lit ? GOLD : WHITE, SHADOW );
}

/* How BAĞLAM looks for what the crosshair is on: its glyph, its word and whether it acts.  With
	 nothing to do, and over your own sound building whose fan it opens, it is BAĞLAM itself, the spec's
	 name, dim when it does nothing; a watcher has no BAĞLAM (`glyph` GLYPH_COUNT, no word). */
struct ContextLook { Glyph glyph; UnicodeString label; Bool usable; Target target; MainAct main; };

ContextLook contextLook( void )
{
	ContextLook look;
	look.glyph = GLYPH_COUNT;
	look.usable = FALSE;
	look.target.obj = NULL;
	look.target.aim = AIM_NONE;
	look.main = MAIN_NONE;
	if (watching())
		return look;
	// what the main key does to the thing under the crosshair, read once a frame with the rest
	look.main = mainTargetAct( FALSE );
	look.glyph = GLYPH_CONTEXT;
	look.label = word( "GUI:TouchContext" );
	if (laneMatch())
	{
		// the plot unit under the crosshair: its rank and its sale
		look.usable = keyUsable( CONTROL_CONTEXT );
		return look;
	}
	// AIM and a ghost hide the CONTEXT key, so no mark over the target either
	if (aiming() || placeHides( CONTROL_CONTEXT ))
		return look;
	look.target = aimTarget();
	Fan fan;
	fan.count = 0;
	fillContext( look.target, NULL, fan );
	Bool strike = FALSE, attack = FALSE, capture = FALSE;
	Int aimed = 0;		// FORCE and ROUTE serve anywhere, so they never light the key: lit still means a target
	for (Int i = 0; i < fan.count; ++i)
	{
		strike = strike || fan.items[ i ].job == JOB_STRIKE;
		attack = attack || fan.items[ i ].job == JOB_ATTACK;
		capture = capture || fan.items[ i ].job == JOB_CAPTURE;
		aimed += fan.items[ i ].job != JOB_FORCE && fan.items[ i ].job != JOB_ROUTE ? 1 : 0;
	}
	look.usable = aimed > 0;
	if (look.target.aim == AIM_OWN && look.usable)
	{
		// a tap repairs a damaged one; a sound one has no tap of its own, the key opens its fan
		const Bool repair = repairable( look.target.obj );
		look.glyph = repair ? GLYPH_REPAIR : GLYPH_CONTEXT;
		look.label = word( repair ? "GUI:TouchRepair" : "GUI:TouchContext" );
	}
	else if (look.target.aim == AIM_GARRISON && look.usable)
	{
		// the long states take one short word on the key's plate (ENTER, STRIKE, TAKE); the fan's items and
		// title keep the whole names, and the glyph already tells the state
		look.glyph = GLYPH_GARRISON;
		look.label = word( "GUI:TouchGarrison_Short" );
	}
	else if (strike)
	{
		look.glyph = GLYPH_STRIKE;
		look.label = word( "GUI:TouchStrike_Short" );
	}
	else if (attack)
	{
		look.glyph = GLYPH_ATTACK;
		look.label = word( "GUI:TouchAttack" );
	}
	else if (capture)
	{
		look.glyph = GLYPH_CAPTURE;
		look.label = word( "GUI:TouchCapture_Short" );
	}
	else if (look.target.obj != NULL && look.target.obj->isKindOf( KINDOF_STRUCTURE )
		&& (look.target.aim == AIM_CAPTURE || look.target.aim == AIM_ENEMY) && beingTaken( look.target.obj ))
	{
		// one of yours is already on the way: the key stays dim and says so
		look.glyph = GLYPH_CAPTURE;
		look.label = word( "GUI:TouchCaptureGoing" );
	}
	return look;
}

/// ROUTE on: the route's flag on a dark disc in a gold ring, on the corner of the key whose orders it queues
void drawRoutePip( Int cx, Int cy )
{
	fillDisc( cx, cy, px( 11.0f ), GameMakeColor( 6, 12, 18, 220 * theKeyAlpha / 255 ) );
	drawRing( cx, cy, px( 11.0f ), lineWidth() * 1.5f, GOLD );
	drawGlyph( GLYPH_RALLY, cx, cy, px( 14.0f ), FALSE );
}

/// the act key's face (TouchAActFace<face>) for what it does now, the same choice its glyph and word make
const char *actFace( const ContextLook &context, Bool place, Bool army, Bool repair, Bool rally )
{
	if (context.main == MAIN_GARRISON)
		return "Enter";
	if (context.main == MAIN_CAPTURE)
		return "Capture";
	if (place)
		return "Place";
	if (army)
		return "Own";
	if (repair)
		return "Repair";
	if (rally)
		return "Rally";
	return context.main == MAIN_TARGET ? "Enemy" : "Ground";
}

/* The crosshair's state (TouchACross<state>) from the look the arc draws, so its colour is the act key's job:
	 red on the enemy the key attacks, amber where it captures, blue where it goes in, green on your own, white
	 where it attack-moves; plain white while placing, aiming or under a fan.  The act key takes the exact pick
	 only (mainTargetAct), so the aim assist's snap never colours the reticle: an enemy CONTEXT holds near the
	 crosshair wears CONTEXT's own mark, and the reticle stays white over the attack move the key would give.
	 Your own unit under the crosshair turns it green while the key still attack-moves: green says whose it is,
	 the key's face says what a tap does. */
const char *crossState( const ContextLook &context )
{
	if (watching() || placing() || aiming() || fanShown() || theBigMapOpen)
		return "Ground";
	switch (context.main)
	{
		case MAIN_TARGET:		return "Enemy";
		case MAIN_CAPTURE:	return "Capture";
		case MAIN_GARRISON:	return "Enter";
		default:						break;
	}
	return context.target.aim == AIM_OWN ? "Own" : "Ground";		// your own never snaps: AIM_OWN is the exact pick
}

/// the side's ink (hud_touch_android.py's SIDES ink): America's cold white, China's and the GLA's warm bone
Color sideInk( void )
{
	if (strcmp( theSideSuffix, "China" ) == 0)
		return GameMakeColor( 250, 236, 206, 255 );
	if (strcmp( theSideSuffix, "Gla" ) == 0)
		return GameMakeColor( 242, 232, 208, 255 );
	return GameMakeColor( 236, 242, 250, 255 );
}

const Real ACT_WORD_FONT_DP = 11.0f;		///< B's one short word under the act face's glyph
const Real ACT_WORD_WIDEST_DP = 48.0f;	///< the lens's width at the word's line, on the narrowest side's cut

/* The act key's word, fitted to the lens under the face's glyph and written there in the side's ink, B's one short
	 word (ATTACK, CHARGE, TAKE, ENTER, CANCEL): the hand-written "<key>_Short" form where the whole does not fit,
	 then the language's abbreviation, never a second line.  Fitted once per word and room, as a nameplate is; the
	 fitted word is also what the status and the drill read.  `ink` DIM draws it dim, anything else in the side's ink. */
void drawActWord( const char *key, Int cx, Int cy, Int radius, Color ink )
{
	const Int widest = min( REAL_TO_INT( radius * 1.2f ), px( ACT_WORD_WIDEST_DP ) );
	GameFont *font = fontOf( ACT_WORD_FONT_DP );
	const UnicodeString whole = word( key );
	FittedPlate &fit = theFittedPlates[ TEXT_MAIN ];
	if (fit.widest != widest || fit.font != font || fit.whole.compare( whole.str() ) != 0)
	{
		AsciiString shortKey( key );
		shortKey.concat( "_Short" );
		fit.whole = whole.str();
		fit.widest = widest;
		fit.font = font;
		fit.fitted = UIStyle::fitText( whole, font, widest,
			UIStyle::hasText( shortKey.str() ) ? word( shortKey.str() ) : UnicodeString::TheEmptyString ).str();
	}
	DisplayString *text = textOf( TEXT_MAIN, UnicodeString( fit.fitted.c_str() ), ACT_WORD_FONT_DP );
	text->setWordWrap( 0 );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const UnsignedInt alpha = theKeyAlpha;
	const Color face = ink == DIM ? DIM : sideInk();
	text->draw( cx - width / 2, cy - height / 2, GameMakeColor( (face >> 16) & 0xFF, (face >> 8) & 0xFF, face & 0xFF, alpha ),
		GameMakeColor( 0, 0, 0, alpha * 3 / 4 ) );
}

/// CONTEXT's job in the side's glyph set (TouchAGlyph<name>), NULL for one the set lacks
const char *contextGlyphName( Glyph glyph )
{
	switch (glyph)
	{
		case GLYPH_CONTEXT:		return "Context";
		case GLYPH_ATTACK:		return "Attack";
		case GLYPH_CAPTURE:		return "Capture";
		case GLYPH_GARRISON:	return "Enter";
		case GLYPH_REPAIR:		return "Repair";
		case GLYPH_STRIKE:		return "Powers";
		default:							return NULL;
	}
}

/// the powers on POWERS' fan: how many stand ready, and with none ready how far the one nearest to ready has
/// charged, 0 to 1 (-1 with one ready, or none charging)
Real powersCharged( Int &ready )
{
	const Fan fan = fanOf( CONTROL_POWERS, NULL );
	Real charged = -1.0f;
	ready = 0;
	for (Int i = 0; i < fan.count; ++i)
	{
		const Item &item = fan.items[ i ];
		if (item.job != JOB_POWER)
			continue;
		if (item.usable)
			++ready;
		else if (item.progress >= 0.0f)
			charged = max( charged, item.progress );
	}
	return ready > 0 ? -1.0f : charged;
}

const UnsignedInt POWER_READY_FLASH_MS = 3000;	///< a power just charged: POWERS' rim beats twice and settles
const UnsignedInt POWER_READY_REST = 170;				///< then stays lit this bright while one waits

/* B's state language on POWERS, drawn over the side's key: while every power still charges, the glass darkened
	 for the share still to run, swept clockwise from twelve with the rim lit for the share done; while one is ready,
	 the rim lit, beating twice for POWER_READY_FLASH_MS when one has just charged.  A key with no power at all is
	 the hatched passive key, so the three states read apart without a word. */
void drawPowersState( const ICoord2D &at )
{
	static Int lastReady = 0;
	static UnsignedInt readyAt = 0;
	Int ready = 0;
	const Real charged = powersCharged( ready );
	const UnsignedInt now = Clock_Milliseconds();
	if (ready > lastReady)
		readyAt = now;
	lastReady = ready;
	if (charged >= 0.0f)
	{
		const Real done = min( 1.0f, charged ) * 360.0f;
		drawCentredWedge( "TouchAKeyPowersShade", at.x, at.y, done, 360.0f - done, faded( theKeyAlpha ) );
		if (done > 0.0f)
		{
			// the ring for the share charged, its last 1 dp (4.5 degrees on the 13 dp ring) near white: the leading edge
			const Real EDGE_DEGREES = 4.5f;
			drawCentredWedge( "TouchAKeyPowersSweep", at.x, at.y, 0.0f, done, faded( theKeyAlpha ) );
			const Real edge = min( done, EDGE_DEGREES );
			drawCentredWedge( "TouchAKeyPowersEdge", at.x, at.y, done - edge, edge, faded( theKeyAlpha ) );
		}
		return;
	}
	if (ready == 0)
		return;
	UnsignedInt alpha = POWER_READY_REST;
	if (readyAt != 0 && now - readyAt < POWER_READY_FLASH_MS)
	{
		const Real t = (now - readyAt) / (Real)POWER_READY_FLASH_MS;
		const Real beat = 0.5f + 0.5f * cosf( 2.0f * PI * 2.0f * t );
		alpha = max( alpha, (UnsignedInt)(255.0f * (1.0f - t * 0.6f) * beat) );
	}
	if (const Image *glow = imageNamed( "TouchAKeyPowersReady" ))
		drawImageCentred( glow, at.x, at.y, 1.0f, faded( alpha * theKeyAlpha / 255 ) );
}

/* An arc key other than the act key in the side's own art (TouchAKey<K>, hud_touch_android.py), at the size it was
	 painted for round the key's centre: the glyph struck into it, CONTEXT's laid on from the side's set, so one side
	 never shows two glyph colours.  No word plate (the look the owner picked has none on these keys); the word is
	 fitted all the same, so TouchControls_contextPlate still says CONTEXT's job.  FALSE without the art, a watcher's
	 and Direct Strike's case, where the shared key and its plate draw. */
Bool drawSideArcKey( Control control, const ContextLook &context, const ICoord2D &at, Int radius, Bool pressed, Bool usable, Bool place )
{
	const char *kind = NULL;
	const char *key = NULL;
	switch (control)
	{
		case CONTROL_SELECT:		kind = "Select"; key = "GUI:TouchSelect"; break;
		case CONTROL_MOVE:			kind = "Move"; key = "GUI:TouchMove"; break;
		case CONTROL_PRODUCE:		kind = "Units"; key = "GUI:TouchProduce"; break;
		case CONTROL_CONTEXT:		kind = "Context"; break;
		case CONTROL_POWERS:		kind = "Powers"; key = "GUI:TouchPowers"; break;
		case CONTROL_BUILD:			kind = "Build"; key = "GUI:TouchBuild"; break;
		case CONTROL_STOP:			kind = place ? "Cancel" : "Stop"; key = place ? "GUI:TouchCancel" : "GUI:TouchStop"; break;
		case CONTROL_RALLY:			kind = "Rally"; key = "GUI:TouchRally"; break;
		default:								return FALSE;
	}
	const char *glyph = control == CONTROL_CONTEXT ? contextGlyphName( context.glyph ) : NULL;
	if (control == CONTROL_CONTEXT && glyph == NULL)
		return FALSE;
	const Bool cancel = strcmp( kind, "Cancel" ) == 0;
	const char *state = pressed ? "P" : (!usable && !cancel) ? "I" : "";
	if (!drawAndroidKeyOwn( kind, state, at.x, at.y ))
		return FALSE;
	if (control == CONTROL_POWERS && usable && !pressed)
		drawPowersState( at );
	// a passive CONTEXT's glyph at hud_touch_android.py's PASSIVE_GLYPH, inside the porthole its cover's bars leave clear
	if (glyph != NULL)
		drawAndroidGlyph( glyph, at.x, at.y, usable || pressed ? 24.0f : 24.0f * 0.65f, !usable );
	// fitted as the shared key's plate would be, its 72 dp key's width: no plate is drawn, the word is what status says
	const Int slot = TEXT_KEY + control;
	fitPlate( slot, key != NULL ? word( key ) : context.label, max( radius, px( KEY_RADIUS ) ), UnicodeString::TheEmptyString );
	if (control == CONTROL_CONTEXT)
		theContextPlateSlot = slot;
	return TRUE;
}

void drawArc( const ContextLook &context )
{
	const Bool building = buildingSelected();
	const Bool rally = mainIsRally();
	const Bool army = !laneMatch() && TheInGameUI->getSelectCount() == 0;
	const Bool repair = mainIsRepair();
	const Bool place = placing();
	const Bool fanOpen = theFan.key != CONTROL_NONE && (theFan.sticky || heldPastTap( grabOn( theFan.key ) ));
	theContextPlateSlot = -1;
	// an open wheel covers the corner: only the act key stands over it, its cancel zone
	const Bool wheel = fanOpen && wheelFan();
	// the two rails the keys stand on, under them, faint with the rest while a fan is open over the corner; none while a
	// structure is placed, when the arc keeps only its placing keys and bare rails read as a broken layout (review 23-2)
	if (!laneMatch() && !aiming() && !wheel && !place)
	{
		const ICoord2D act = keyCentre( CONTROL_MAIN );
		theKeyAlpha = fanOpen ? FADED_ALPHA : 255;
		drawAnchored( narrowArc() ? "TouchARailsNarrow" : "TouchARails", act.x, act.y );
		theKeyAlpha = 255;
	}
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		const Control control = (Control)i;
		ICoord2D at;
		Int radius;
		spotOf( control, at, radius );
		// an arc fan stands over the arc: its other keys go, the main key stays faint beside it
		if (fanOpen && theFan.key < ARC_KEYS && control != theFan.key && control != CONTROL_MAIN)
			continue;
		if (wheel && control != CONTROL_MAIN)
			continue;
		if (keyHidden( control ))
			continue;
		if (aiming())
		{
			// AIM: ATEŞ on the main key, VAZGEÇ on DUR's, nothing else of the arc
			if (control != CONTROL_MAIN && control != CONTROL_STOP)
				continue;
			const Bool fire = control == CONTROL_MAIN;
			const Bool fireArt = fire && drawActKey( at.x, at.y, radius, "Fire", isHeld( control ), FALSE );
			// CANCEL on STOP's spot: the side's red-rimmed abort key, glyph only, its word kept for the drill
			if (!fire && drawAndroidKeyOwn( "Cancel", isHeld( control ) ? "P" : "", at.x, at.y ))
			{
				fitPlate( TEXT_KEY + i, word( "GUI:TouchCancel" ), radius, UnicodeString::TheEmptyString );
				continue;
			}
			if (!fireArt)
			{
				drawKey( at.x, at.y, radius, fire, isHeld( control ), FALSE );
				drawGlyph( fire ? GLYPH_POWERS : GLYPH_CLOSE, at.x, fire ? at.y - px( 18.0f ) : at.y, px( fire ? 30.0f : 26.0f ), FALSE );
			}
			if (fireArt)
				drawActWord( "GUI:TouchFire", at.x, at.y + px( ACT_WORD_DP ), radius, WHITE );
			else if (fire)
				drawText( TEXT_MAIN, word( "GUI:TouchFire" ), MAIN_LABEL_DP, at.x, at.y + px( 13.0f ), ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
			else
				drawNameplate( TEXT_KEY + i, word( "GUI:TouchCancel" ), at.x, at.y, radius, FALSE );
			continue;
		}
		if (placeHides( control ))
			continue;
		const Bool usable = control == CONTROL_CONTEXT ? context.usable : keyUsable( control );
		const Color ink = usable ? WHITE : DIM;
		theKeyAlpha = fanOpen && control != theFan.key ? FADED_ALPHA : 255;
		const Bool pressed = isHeld( control ) || (fanOpen && control == theFan.key);
		// the act key in the side's corner housing, its lens painted for the job: the glyph is in the art.  Under
		// an open fan it is CANCEL at full strength, as a tap or a lift on it closes the fan and does nothing more
		if (control == CONTROL_MAIN && !laneMatch() && fanOpen && theFan.key != CONTROL_MAIN)
		{
			theKeyAlpha = 255;
			if (drawActKey( at.x, at.y, radius, "Cancel", FALSE, FALSE ))
			{
				drawActWord( "GUI:TouchCancel", at.x, at.y + px( ACT_WORD_DP ), radius, WHITE );
				continue;
			}
			theKeyAlpha = FADED_ALPHA;
		}
		const Bool actArt = control == CONTROL_MAIN && !laneMatch()
			&& drawActKey( at.x, at.y, radius, actFace( context, place, army, repair, building || rally ), pressed, !usable );
		// the side's own key painted for the arc, its glyph struck in (CONTEXT's laid on, as its job changes): no word
		// plate, as the picked look has none; the word is still fitted, so the drill and the status say what it means
		if (control != CONTROL_MAIN && drawSideArcKey( control, context, at, radius, pressed, usable, place ))
			continue;
		if (!actArt)
			drawKey( at.x, at.y, radius, control == CONTROL_MAIN, pressed, !usable );

		if (control == CONTROL_MAIN && actArt)
		{
			// the face's one word under its glyph, one line: CHARGE where it attack-moves, ATTACK only on the one enemy
			const char *key = place ? "GUI:TouchPlace" : army ? "GUI:TouchArmy" : repair ? "GUI:TouchRepair"
				: (building || rally) ? "GUI:TouchRally" : context.main == MAIN_TARGET ? "GUI:TouchAttack" : "GUI:TouchCharge";
			if (context.main == MAIN_GARRISON)
				key = "GUI:TouchGarrison";
			else if (context.main == MAIN_CAPTURE)
				key = "GUI:TouchCapture";
			if (TheInGameUI->isInWaypointMode())
				drawRoutePip( at.x - radius * 7 / 10, at.y - radius * 7 / 10 );
			drawActWord( key, at.x, at.y + px( ACT_WORD_DP ), radius, ink );
			continue;
		}
		if (control == CONTROL_MAIN)
		{
			// the icon over the middle, the word under it, two lines for ORDUYU SEÇ and never smaller
			Glyph glyph = place ? GLYPH_BUILD : army ? GLYPH_ARMY : repair ? GLYPH_REPAIR : (building || rally) ? GLYPH_RALLY : GLYPH_ATTACK;
			const char *key = place ? "GUI:TouchPlace" : army ? "GUI:TouchSelectArmy" : repair ? "GUI:TouchRepair"
				: (building || rally) ? "GUI:TouchRally" : "GUI:TouchAttack";
			if (context.main == MAIN_GARRISON)
			{
				glyph = GLYPH_GARRISON;
				key = "GUI:TouchGarrison";
			}
			else if (context.main == MAIN_CAPTURE)
			{
				glyph = GLYPH_CAPTURE;
				key = "GUI:TouchCapture";
			}
			else if (context.main == MAIN_TARGET)
			{
				// that one enemy: a red ring round the crosshair, so it is told from the attack move at a glance
				// (the side's own crosshair turns red itself)
				const ICoord2D centre = crosshair();
				if (imageNamed( "TouchACrossEnemy" ) == NULL)
					drawRing( centre.x, centre.y, px( 15.0f ), 3.0f * dpPixels(), GameMakeColor( 240, 70, 50, 255 ) );
			}
			if (laneMatch())
			{
				// a unit under the crosshair with nothing held is picked up to move; anything held goes down
				const Bool pickUp = DirectStrikeHud_touchHolding() == DSTOUCH_HOLD_UNDER;
				glyph = pickUp ? GLYPH_MOVE : GLYPH_BUILD;
				key = pickUp ? "GUI:TouchMove" : "GUI:TouchPlace";
			}
			if (!actArt)
				drawGlyph( glyph, at.x, at.y - px( army ? 22.0f : 18.0f ), px( 30.0f ), !usable );
			// ROUTE on: each order a point on the path, and while placing each building queued behind the dozer's job
			if (TheInGameUI->isInWaypointMode() && !laneMatch())
				drawRoutePip( at.x - radius * 7 / 10, at.y - radius * 7 / 10 );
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
			case CONTROL_CONTEXT:	glyph = context.glyph; key = NULL; break;
			case CONTROL_POWERS:	glyph = GLYPH_POWERS; key = "GUI:TouchPowers"; break;
			case CONTROL_BUILD:		glyph = GLYPH_BUILD; key = laneMatch() ? "GUI:TouchLaneShop" : "GUI:TouchBuild"; break;
			case CONTROL_STOP:		glyph = place && !laneMatch() ? GLYPH_CLOSE : GLYPH_STOP; key = place && !laneMatch() ? "GUI:TouchCancel" : "GUI:TouchStop"; break;
			case CONTROL_RALLY:		glyph = GLYPH_RALLY; key = "GUI:TouchRally"; break;
			default:							break;
		}
		if (glyph != GLYPH_COUNT)
			drawGlyph( glyph, at.x, at.y, px( 26.0f ), !usable );
		const UnicodeString name = key != NULL ? word( key ) : context.label;
		if (!name.isEmpty() && !fanOpen)
		{
			drawNameplate( TEXT_KEY + i, name, at.x, at.y, radius, !usable );
			if (control == CONTROL_CONTEXT)
				theContextPlateSlot = TEXT_KEY + i;
		}
	}
	theKeyAlpha = 255;
}

/// TAKIM over the stick, the lit squad's number on its corner; faded while another key's fan is open
void drawTeamKey( void )
{
	ICoord2D at;
	Int radius;
	spotOf( CONTROL_TEAM, at, radius );
	const Bool fanOpen = theFan.key != CONTROL_NONE && (theFan.sticky || heldPastTap( grabOn( theFan.key ) ));
	const Bool usable = keyUsable( CONTROL_TEAM );
	// another key's fan hides the left cluster whole: no ghost of it under the wheel's callout
	if (fanOpen && theFan.key != CONTROL_TEAM && !laneMatch())
		return;
	theKeyAlpha = fanOpen && theFan.key != CONTROL_TEAM ? FADED_ALPHA : 255;
	const Bool pressed = isHeld( CONTROL_TEAM ) || (fanOpen && theFan.key == CONTROL_TEAM);
	// the side's opaque wheel key, the dog tag struck in, as the rest of the cluster; the lit squad on its gold badge
	if (drawAndroidKeyOwn( "Team", pressed ? "P" : !usable ? "I" : "", at.x, at.y ))
	{
		fitPlate( TEXT_TEAM, word( "GUI:TouchTeam" ), radius, UnicodeString::TheEmptyString );
		const Int rim = androidKeyRadius( "Team" ) * 7 / 10;
		if (theLitTeam >= 0 && !drawSideBadge( TEXT_TEAM_LIT, theLitTeam, at.x + rim, at.y - rim ))
			drawBadge( TEXT_TEAM_LIT, theLitTeam, at.x + radius, at.y - radius + px( 16.0f ) );
		theKeyAlpha = 255;
		return;
	}
	drawKey( at.x, at.y, radius, FALSE, pressed, !usable );
	drawGlyph( GLYPH_TEAM, at.x, at.y, px( 26.0f ), !usable );
	if (!fanOpen)
		drawNameplate( TEXT_TEAM, word( "GUI:TouchTeam" ), at.x, at.y, radius, !usable );
	if (theLitTeam >= 0)
		drawBadge( TEXT_TEAM_LIT, theLitTeam, at.x + radius, at.y - radius + px( 16.0f ) );
	theKeyAlpha = 255;
}

/// the desktop bar's art for a d-pad key inside it, grey when it has nothing to do; FALSE without the art
Bool drawKeyArt( const char *window, const ICoord2D &at, Bool dim )
{
	const Image *image = barButtonImage( window );
	if (image == NULL)
		return FALSE;
	const Int half = px( 15.0f );
	TheDisplay->drawImage( image, at.x - half, at.y - half, at.x + half, at.y + half, faded( theKeyAlpha ),
		dim ? Display::DRAW_IMAGE_GRAYSCALE : Display::DRAW_IMAGE_ALPHA );
	return TRUE;
}

/// ALERT's second job, home: a small house on a dark disc (the BASE glyph is a power plant's bolt on some sides)
void drawHousePip( Int cx, Int cy )
{
	const Int half = px( 5.0f );
	fillDisc( cx, cy, px( 9.0f ), GameMakeColor( 6, 12, 18, 220 * theKeyAlpha / 255 ) );
	const Color ink = GameMakeColor( 236, 238, 242, theKeyAlpha );
	const Real width = lineWidth() * 1.5f;
	TheDisplay->drawLine( cx - half - px( 1.5f ), cy, cx, cy - half - px( 1.0f ), width, ink );
	TheDisplay->drawLine( cx, cy - half - px( 1.0f ), cx + half + px( 1.5f ), cy, width, ink );
	TheDisplay->drawOpenRect( cx - half, cy, 2 * half, half + px( 1.0f ), width, ink );
}

/* ALERT and IDLE over TAKIM, no word on either.  ALERT wears the bar's "!" key: dim before the first alarm, a
	 steady cyan rim while one is under ALERT_FRESH_SECONDS old, a red rim beating once a second for an attack, an
	 infiltration or a building lost, and a house in its corner for the hold.  IDLE wears the worker button, the
	 idle workers' count on a gold badge, dim while nothing of yours stands idle. */
void drawDpad( void )
{
	const Bool fanOpen = fanShown();
	// a wheel in the right corner leaves them where they are, faded, docked on the stick's ring as the mockup keeps them
	// (review 19-2: they vanished); any other fan still clears them away
	const Bool wheel = fanOpen && wheelFan();
	for (Int key = CONTROL_ALERT; key <= CONTROL_IDLE; ++key)
	{
		const Control control = (Control)key;
		if (keyHidden( control ) || (fanOpen && !wheel && theFan.key != control && !laneMatch()))
			continue;
		ICoord2D at;
		Int radius;
		spotOf( control, at, radius );
		// under the wheel they stand opaque in their side's resting dim face ("I"): at 18% alpha they read as half drawn
		// (review 23-2)
		const Bool under = wheel && theFan.key != control;
		theKeyAlpha = fanOpen && theFan.key != control && !under ? FADED_ALPHA : 255;
		const Bool held = isHeld( control ) || (fanOpen && theFan.key == control);
		if (control == CONTROL_ALERT)
		{
			RadarEventType type = RADAR_EVENT_INVALID;
			UnsignedInt made = 0;
			const Bool event = TheRadar != NULL && TheRadar->getLastEvent( &type, &made );
			const UnsignedInt frame = TheGameLogic->getFrame();
			const Bool fresh = event && frame >= made && frame - made < ALERT_FRESH_SECONDS * LOGICFRAMES_PER_SECOND;
			const Bool alarm = fresh && (type == RADAR_EVENT_UNDER_ATTACK || type == RADAR_EVENT_INFILTRATION || type == RADAR_EVENT_STRUCTURE_LOST);
			// the alarm's beat on the wall clock, once a second, never quite out
			const Real beat = 0.5f + 0.5f * cosf( 2.0f * PI * (Clock_Milliseconds() % 1000) / 1000.0f );
			const UnsignedInt alpha = alarm ? (UnsignedInt)(90 + 165 * beat) : 255;
			// the side's own key: at rest with no alert (its hold still goes home, so it is never drawn passive), an
			// amber ring while one is fresh, the red rim beating for an alarm
			const Bool android = drawAndroidKey( "Alert", under ? "I" : held ? "P" : fresh && !alarm ? "L" : "", at.x, at.y, radius );
			if (android && alarm && !under)
			{
				const UnsignedInt keyAlpha = theKeyAlpha;
				theKeyAlpha = alpha * keyAlpha / 255;
				drawAndroidKey( "Alert", "R", at.x, at.y, radius );
				theKeyAlpha = keyAlpha;
			}
			if (!android)
			{
				drawKey( at.x, at.y, radius, FALSE, held, !event );
				if (!drawKeyArt( "ControlBar.wnd:ButtonPlaceBeacon", at, !event ))
					drawText( TEXT_ALERT, UnicodeString( u"!" ), GLYPH_DP, at.x, at.y, ALIGN_MIDDLE, ALIGN_MIDDLE, event ? WHITE : DIM );
			}
			// home, the hold: the side's own pip seated on the rim at 45 degrees, painted for that spot
			if (!android || !drawCentred( "TouchAPipBase", at.x + radius * 7 / 10, at.y + radius * 7 / 10, radius / (ANDROID_KEY_DP / 2.0f * dpPixels()) ))
				drawHousePip( at.x + radius * 7 / 10, at.y + radius * 7 / 10 );
			if (fresh && !android)
			{
				const Color rim = alarm ? GameMakeColor( 240, 70, 50, alpha * theKeyAlpha / 255 ) : GameMakeColor( 0, 227, 255, theKeyAlpha );
				drawRing( at.x, at.y, radius + px( 2.0f ), 3.0f * dpPixels(), rim );
			}
			continue;
		}
		const Int workers = idleCounts()[ IDLE_WORKER ];
		const Bool usable = keyUsable( control );
		const Bool android = drawAndroidKey( "Idle", !usable || under ? "I" : held ? "P" : "", at.x, at.y, radius );
		if (!android)
		{
			drawKey( at.x, at.y, radius, FALSE, held, !usable );
			if (!drawKeyArt( "ControlBar.wnd:ButtonIdleWorker", at, !usable ))
				drawGlyph( GLYPH_BUILD, at.x, at.y, px( 22.0f ), !usable );
		}
		// the count on the side's gold badge seated on the rim at 45 degrees, or the shared badge off the corner
		if (workers > 0 && !fanOpen
				&& !(android && drawSideBadge( TEXT_IDLE_BADGE, workers, at.x + radius * 7 / 10, at.y - radius * 7 / 10 )))
			drawBadge( TEXT_IDLE_BADGE, workers, at.x + radius + px( 4.0f ), at.y - radius + px( 12.0f ), GOLD );
	}
	theKeyAlpha = 255;
}

/// the chat key beside the money plate, while the match has anyone to talk to: the Communicator's sheet
void drawChatKey( void )
{
	if (!InGameChat_communicatorAvailable())
		return;
	const IRegion2D key = chatKey();
	const Bool held = isHeld( CONTROL_CHAT ) || IsInGameChatActive();
	// the side's small key, as the arc's are cut (TouchAKeyChat, 48 dp); a watcher's 52 dp key keeps the plain one
	if (!watching() && drawAndroidKeyOwn( "Chat", held ? "P" : "", (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2 ))
		return;
	drawButton( key, held, FALSE );
	drawGlyph( GLYPH_CHAT, (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2, px( 24.0f ), FALSE );
}

/// OYUNCULAR while watching, a player's three figures beside the chat key: the Tab screen, as the Tab key opens it
void drawTabKey( void )
{
	if (!watching())
	{
		const IRegion2D key = playerTabKey();
		if (drawAndroidKeyOwn( "Players", isHeld( CONTROL_TAB ) ? "P" : "", (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2 ))
			return;
		drawButton( key, isHeld( CONTROL_TAB ), FALSE );
		drawGlyph( GLYPH_PLAYERS, (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2, px( 24.0f ), FALSE );
		return;
	}
	const IRegion2D key = tabKey();
	drawButton( key, isHeld( CONTROL_TAB ), FALSE );
	drawText( TEXT_TAB, word( "GUI:ObsConPlayers" ), KEY_LABEL_DP, (key.lo.x + key.hi.x) / 2, (key.lo.y + key.hi.y) / 2,
		ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
}

/// the fans wear the side's Android art: its lit sector, and no separate cancel ring round the open key
Bool sideFanArt( void )
{
	return !laneMatch() && imageNamed( "TouchAFanWedge" ) != NULL;
}

/// the lit direction: TouchFanWedge over the sector from `apex`, its two straight sides drawn as lines
void drawLitWedge( const ICoord2D &apex, Real from, Real to, Int radius, Bool strong )
{
	const UnsignedInt alpha = strong ? 255 : 147;
	// the side's own sector (TouchAFanWedge): the slot darkened under a band of the side's light rising to a lit rim,
	// its straight sides in the same light; the shared cyan one without it
	const char *sideName = theSideSuffix;
	const Bool sideArt = sideFanArt();
	drawWedge( sideArt ? "TouchAFanWedge" : "TouchFanWedge", apex.x, apex.y, radius, from, to - from, faded( alpha ) );
	Color side = GameMakeColor( 0, 227, 255, strong ? 200 : 120 );
	if (sideArt)
	{
		// hud_touch_android.py's FAN_GLOW: ice blue, gold, hazard yellow
		const Bool china = strcmp( sideName, "China" ) == 0, gla = strcmp( sideName, "Gla" ) == 0;
		side = china ? GameMakeColor( 255, 196, 82, strong ? 220 : 130 ) : gla ? GameMakeColor( 250, 214, 70, strong ? 220 : 130 )
			: GameMakeColor( 128, 200, 255, strong ? 220 : 130 );
	}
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

/// an item's count, on its top right
IRegion2D itemBadgeBox( const Item &item, const ICoord2D &at, Int slot )
{
	return badgeBox( TEXT_RADIAL_BADGE + slot, item.badge, at.x + px( RADIAL_ITEM_RADIUS + 4.0f ), at.y - px( RADIAL_ITEM_RADIUS ) + px( 14.0f ) );
}

/* What a fan's names keep clear of: its items and their counts, the keys still drawn round it, the
	 top plates, the title and the names already placed.  The items'
	 centres are kept apart too, so a name is never as near another item as its own. */
struct Clearance
{
	enum { DISCS_MOST = 2 * RADIAL_MOST + 6, BOXES_MOST = 4 * RADIAL_MOST + 6, ITEMS_MOST = 2 * RADIAL_MOST };
	ICoord2D disc[ DISCS_MOST ];
	Int discRadius[ DISCS_MOST ];
	Int discCount;
	IRegion2D box[ BOXES_MOST ];
	Int boxCount;
	ICoord2D item[ ITEMS_MOST ];
	Int itemCount;
};

void keepClearOf( Clearance &clear, const ICoord2D &at, Int radius )
{
	if (clear.discCount >= Clearance::DISCS_MOST)
		return;
	clear.disc[ clear.discCount ] = at;
	clear.discRadius[ clear.discCount++ ] = radius;
}

void keepClearOf( Clearance &clear, const IRegion2D &box )
{
	if (clear.boxCount < Clearance::BOXES_MOST)
		clear.box[ clear.boxCount++ ] = box;
}

Bool boxesMeet( const IRegion2D &a, const IRegion2D &b )
{
	return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y;
}

/// from `at` to the nearest pixel of `box`, 0 inside it
Real boxDistance( const IRegion2D &box, const ICoord2D &at )
{
	const Real dx = (Real)(max( box.lo.x, min( at.x, box.hi.x ) ) - at.x);
	const Real dy = (Real)(max( box.lo.y, min( at.y, box.hi.y ) ) - at.y);
	return sqrtf( dx * dx + dy * dy );
}

Bool boxMeetsDisc( const IRegion2D &box, const ICoord2D &at, Int radius )
{
	return boxDistance( box, at ) < (Real)radius;
}

/* a name's tag that stands nearly as near another item as its own, so it could be either's.  A tag
	 straight beside or over its item lines up with that item's middle, which says whose it is, so it
	 only has to stand nearer its own; a corner's tag lines up with nothing and keeps a margin. */
Bool ambiguous( const Clearance &clear, const IRegion2D &box, const ICoord2D &own, Bool straight )
{
	const Real ownGap = boxDistance( box, own );
	const Real apart = straight ? 0.0f : (Real)px( RADIAL_NAME_GAP + 6.0f );
	for (Int i = 0; i < clear.itemCount; ++i)
	{
		const ICoord2D &other = clear.item[ i ];
		if ((other.x != own.x || other.y != own.y) && boxDistance( box, other ) < ownGap + apart)
			return TRUE;
	}
	return FALSE;
}

Int meetings( const Clearance &clear, const IRegion2D &box )
{
	Int count = 0;
	for (Int i = 0; i < clear.discCount; ++i)
		count += boxMeetsDisc( box, clear.disc[ i ], clear.discRadius[ i ] ) ? 1 : 0;
	for (Int i = 0; i < clear.boxCount; ++i)
		count += boxesMeet( box, clear.box[ i ] ) ? 1 : 0;
	return count;
}

/// `box` moved the least that puts it inside `area`
IRegion2D keptInside( IRegion2D box, const IRegion2D &area )
{
	const Int dx = box.lo.x < area.lo.x ? area.lo.x - box.lo.x : box.hi.x > area.hi.x ? area.hi.x - box.hi.x : 0;
	const Int dy = box.lo.y < area.lo.y ? area.lo.y - box.lo.y : box.hi.y > area.hi.y ? area.hi.y - box.hi.y : 0;
	box.lo.x += dx;
	box.hi.x += dx;
	box.lo.y += dy;
	box.hi.y += dy;
	return box;
}

/// a side of an item its name's tag can stand on: four sides and four corners
struct NameSide { Int dx, dy; Align across, down; };
enum { NAME_SIDES = 8 };
const NameSide theNameSides[ NAME_SIDES ] =
{
	{ -1, 0, ALIGN_END, ALIGN_MIDDLE }, { 1, 0, ALIGN_START, ALIGN_MIDDLE },
	{ 0, -1, ALIGN_MIDDLE, ALIGN_END }, { 0, 1, ALIGN_MIDDLE, ALIGN_START },
	{ -1, -1, ALIGN_END, ALIGN_END }, { 1, -1, ALIGN_START, ALIGN_END },
	{ -1, 1, ALIGN_END, ALIGN_START }, { 1, 1, ALIGN_START, ALIGN_START },
};

/// beside its item first, so the name stands on its button's middle line; over or under it next; a corner last
Int sideRank( const NameSide &side )
{
	return side.dy == 0 ? 0 : side.dx == 0 ? 1 : 2;
}

/* The sides facing away from the key along `angle`, two to four, all on the same hand, ranked by
	 sideRank and then most along it; returns how many.  Most-along first put a fan reaching up and left
	 on its corner and one reaching left beside its items, so the names hopped with the item count. */
Int facingSides( Real angle, Int order[ NAME_SIDES ] )
{
	const Real FACING = 0.01f;
	Real along[ NAME_SIDES ];
	for (Int i = 0; i < NAME_SIDES; ++i)
	{
		order[ i ] = i;
		const NameSide &side = theNameSides[ i ];
		const Real length = sqrtf( (Real)(side.dx * side.dx + side.dy * side.dy) );
		along[ i ] = (side.dx * cosf( angle ) + side.dy * sinf( angle )) / length;
	}
	Int count = 0;
	for (Int i = 0; i < NAME_SIDES; ++i)
		count += along[ i ] > FACING ? 1 : 0;
	for (Int i = 1; i < NAME_SIDES; ++i)
		for (Int j = i; j > 0; --j)
		{
			const Int a = order[ j ], b = order[ j - 1 ];
			const Bool facesA = along[ a ] > FACING, facesB = along[ b ] > FACING;
			const Bool before = facesA != facesB ? facesA
				: facesA && sideRank( theNameSides[ a ] ) != sideRank( theNameSides[ b ] ) ? sideRank( theNameSides[ a ] ) < sideRank( theNameSides[ b ] )
				: along[ a ] > along[ b ];
			if (!before)
				break;
			order[ j ] = b;
			order[ j - 1 ] = a;
		}
	return max( 1, count );
}

/// an item's name on its tag on `side` of it, inside the safe area
IRegion2D nameTag( Int slot, const UnicodeString &name, const ICoord2D &at, const NameSide &side )
{
	const IRegion2D area = boxAt( SAFE_SIDE + leftShift(), RADIAL_TOP + topShift(),
		screenWidthDp() - SAFE_SIDE - rightShift(), screenHeightDp() - SAFE_FOOT - footShift() );
	const Int reach = px( RADIAL_ITEM_RADIUS + RADIAL_NAME_GAP );
	const Int corner = REAL_TO_INT( reach * 0.7071f );	// a corner's tag touches the same circle at 45 degrees
	const Int step = side.dx != 0 && side.dy != 0 ? corner : reach;
	return keptInside( tagBox( slot, name, at.x + side.dx * step, at.y + side.dy * step, side.across, side.down ), area );
}

/// what a tag meets in `clear`, and one more when it stands nearly as near another item as its own
Int nameFaults( const Clearance &clear, const IRegion2D &box, const ICoord2D &at, const NameSide &side )
{
	return meetings( clear, box ) + (ambiguous( clear, box, at, sideRank( side ) < 2 ) ? 1 : 0);
}

/* A fan item's name as it stands on its tag and the title: in capitals, as the categories, the keys'
	 names and the HUD's other words are, by the language's own rule (Turkish's dotted İ).  A command
	 button's label carries its hotkey as '&' ("UAV Swa&rm"), which a finger has no use for. */
UnicodeString itemLabel( const Item &item )
{
	return UIStyle::capitals( TouchControls_withoutHotkey( item.name ) );
}

/// an item's price as its tag and the title write it, "$1,000"; empty for an item with none
UnicodeString priceOf( const Item &item )
{
	UnicodeString price;
	if (item.cost > 0)
	{
		price = UnicodeString( u"$" );
		price.concat( grouped( item.cost ) );
	}
	return price;
}

/// the purse cannot pay for `item`: the money less what is already on its way to a queue or a site
Bool shortOf( const Item &item )
{
	return item.cost > (Int)ThePlayerList->getLocalPlayer()->getMoney()->countMoney() - moneyOnTheWay();
}

/* Whether the wheel wears the lock on `item`: what cannot be had yet, its prerequisites missing or its queue full,
	 never a thing whose only lack is money.  The bar reports a short purse as RESTRICTED as well, so a short item
	 wore the chains of a locked one; its red price says it now, and its cameo keeps its colour (review 19-1). */
Bool lockedOf( const Item &item )
{
	if (item.usable || item.progress >= 0.0f || item.job == JOB_MORE)
		return FALSE;
	Player *player = ThePlayerList->getLocalPlayer();
	if (player == NULL || item.cost <= 0 || !shortOf( item ))
		return TRUE;
	if (item.thing != NULL)
		return !player->canBuild( item.thing );
	// an upgrade short of money: the bar's money test stands before its science test, so a missing science still locks
	if (item.job == JOB_QUEUE_UPGRADE && item.button != NULL)
	{
		const ScienceVec &need = item.button->getScienceVec();
		for (size_t i = 0; i < need.size(); ++i)
			if (!player->hasScience( need[ i ] ))
				return TRUE;
		return FALSE;
	}
	return TRUE;
}

/// between a name and its price on the lit tag and the title
UnicodeString priceJoiner( void )
{
	return UnicodeString( u" \u00B7 " );
}

/// the lit item's name, and its price when it has one
UnicodeString fanTitle( const Item &item )
{
	UnicodeString title = itemLabel( item );
	if (item.cost > 0)
	{
		title.concat( priceJoiner() );
		title.concat( priceOf( item ) );
	}
	return title;
}

Int titleWidth( const UnicodeString &text, void * )
{
	Int width = 0, height = 0;
	textOf( TEXT_TITLE_MEASURE, text, TITLE_DP )->getSize( &width, &height );
	return width;
}

/// the title plate's words for `item`, fitted to titleSlot less TITLE_PAD_LEAST a side: only the name is
/// shortened, and with no room for it the price stands alone.  An aimed power's name has the same room
/// and is cut only where it would reach the money or the top right plates
UnicodeString fittedTitle( const Item &item )
{
	const IRegion2D slot = titleSlot();
	return TouchControls_fitFanTitle( itemLabel( item ), priceOf( item ), slot.hi.x - slot.lo.x - 2 * px( TITLE_PAD_LEAST ),
		TheGlobalData->m_textLanguage, titleWidth, NULL );
}

/* What the last drawing pass showed of the lit item, for a drill on the -control port: its tag with the
	 price beside the item, the title plate at the top when that tag found no clear side or a power is
	 aimed, and whether the price was drawn red. */
IRegion2D theLitTagBox, theTitleBox;
Bool theLitTagShown = FALSE, theTitleShown = FALSE, theLitShort = FALSE;
Bool theLitCategoryShown = FALSE;		///< the wheel's callout led with the lit item's category
Int theLitCost = 0;

/// TouchFanTitle's plate for `title` (fittedTitle's), on the middle of titleSlot and never wider; a title
/// that fills the slot keeps only TITLE_PAD_LEAST of the pad
IRegion2D fanTitlePlate( const UnicodeString &title )
{
	DisplayString *text = textOf( TEXT_TITLE, title, TITLE_DP );
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	const IRegion2D slot = titleSlot();
	const Int mid = (slot.lo.x + slot.hi.x) / 2;
	IRegion2D plate = slot;
	plate.lo.x = max( slot.lo.x, mid - width / 2 - px( TITLE_PAD ) );
	plate.hi.x = min( slot.hi.x, mid + width / 2 + px( TITLE_PAD ) );
	return plate;
}

void drawFanTitle( const Item &item )
{
	const IRegion2D plate = fanTitlePlate( fittedTitle( item ) );
	DisplayString *text = theTexts[ TEXT_TITLE ];
	Int width = 0, height = 0;
	text->getSize( &width, &height );
	if (!drawThree( "TouchFanTitle", plate ))
		drawPlate( plate );
	text->draw( (plate.lo.x + plate.hi.x - width) / 2, (plate.lo.y + plate.hi.y - height) / 2, WHITE, SHADOW );
	theTitleShown = TRUE;
	theTitleBox = plate;
}

/// the lit item's tag, name and price: the name as every tag's, the price after it, red when the purse,
/// less what is on its way, cannot pay it
void drawLitTag( Int slot, const Item &item, const IRegion2D &box, Bool dim )
{
	const UnicodeString label = itemLabel( item );
	drawTagIn( slot, label, box, dim );
	Int width = 0, height = 0;
	theTexts[ slot ]->getSize( &width, &height );
	UnicodeString tail = priceJoiner();
	tail.concat( priceOf( item ) );
	theLitShort = shortOf( item );
	theLitCost = item.cost;
	const Color ink = theLitShort ? GameMakeColor( 255, 110, 90, 255 ) : dim ? DIM : WHITE;
	textOf( TEXT_LIT_PRICE, tail, LABEL_DP )->draw( box.lo.x + px( TAG_PAD_ACROSS ) + width, box.lo.y + px( TAG_PAD_DOWN ), ink, SHADOW );
}

/* Where a fan's items stand, in the log once each time its layout changes (a fan opened, a level opened
	 or paged, the screen resized): "TOUCH FAN key level: name@x,y ...", what a scripted proof aims at. */
void logFanLayout( const FanView &view )
{
	static Int lastKey = CONTROL_NONE, lastOpened = -2, lastPage[ 2 ] = { -1, -1 }, lastCount[ 2 ] = { -1, -1 };
	static ICoord2D lastFirst = { 0, 0 };
	const ICoord2D first = view.ring[ 0 ].count > 0 ? view.ring[ 0 ].centre[ 0 ] : lastFirst;
	if (theFan.key == lastKey && theFan.opened == lastOpened && theFan.page[ 0 ] == lastPage[ 0 ] && theFan.page[ 1 ] == lastPage[ 1 ]
		&& view.ring[ 0 ].count == lastCount[ 0 ] && view.ring[ 1 ].count == lastCount[ 1 ] && first.x == lastFirst.x && first.y == lastFirst.y)
		return;
	lastKey = theFan.key;
	lastOpened = theFan.opened;
	lastFirst = first;
	for (Int level = 0; level < 2; ++level)
	{
		lastPage[ level ] = theFan.page[ level ];
		lastCount[ level ] = view.ring[ level ].count;
		if (view.ring[ level ].count == 0)
			continue;
		AsciiString line;
		line.format( "TOUCH FAN key %d level %d:", (Int)theFan.key, level );
		for (Int place = 0; place < view.ring[ level ].count; ++place)
		{
			AsciiString name;
			name.translate( itemLabel( view.shown[ level ].items[ place ] ) );
			AsciiString item;
			item.format( "|%s@%d,%d", name.str(), view.ring[ level ].centre[ place ].x, view.ring[ level ].centre[ place ].y );
			line.concat( item );
		}
		DEBUG_LOG(( "%s\n", line.str() ));
	}
}

/// a fan item's glyph in the side's set (TouchAGlyph<name>), NULL for one the set lacks
const char *sideGlyphName( Glyph glyph )
{
	switch (glyph)
	{
		case GLYPH_ATTACK:		return "Attack";
		case GLYPH_ARMY:			return "Amove";
		case GLYPH_RALLY:			return "Rally";
		case GLYPH_SELECT:		return "Select";
		case GLYPH_MOVE:			return "Move";
		case GLYPH_STOP:			return "Stop";
		case GLYPH_POWERS:		return "Powers";
		case GLYPH_OPTIONS:		return "Settings";
		case GLYPH_CLOSE:			return "Cancel";
		case GLYPH_REPAIR:		return "Repair";
		case GLYPH_PRODUCE:		return "Factory";
		case GLYPH_BUILD:			return "Build";
		case GLYPH_STRIKE:		return "Jet";
		case GLYPH_CONTEXT:		return "Context";
		case GLYPH_CAPTURE:		return "Capture";
		case GLYPH_TEAM:			return "Team";
		case GLYPH_UNITS:			return "Units";
		case GLYPH_INFANTRY:	return "Infantry";
		case GLYPH_BASE:			return "Base";
		case GLYPH_STASH:			return "Base";
		case GLYPH_DEFENCE:		return "Defense";
		case GLYPH_SUPPORT:		return "Support";
		case GLYPH_GARRISON:	return "Enter";
		case GLYPH_CHAT:			return "Chat";
		case GLYPH_RANK:			return "Points";
		default:							return NULL;
	}
}

/// the side's glyph of `glyph` at `size` dp on (cx, cy), the shared one where the side's set lacks it
void drawItemGlyph( Glyph glyph, Int cx, Int cy, Real size, Bool dim )
{
	const char *name = sideGlyphName( glyph );
	if (name == NULL || !drawAndroidGlyph( name, cx, cy, size, dim ))
		drawGlyph( glyph, cx, cy, px( size ), dim );
}

/// a point `dp` out from the act key at `degrees`
ICoord2D wheelPoint( const ICoord2D &act, Real dp, Real degrees )
{
	const Real angle = degrees * PI / 180.0f;
	ICoord2D at = { act.x + REAL_TO_INT( dp * dpPixels() * cosf( angle ) ), act.y + REAL_TO_INT( dp * dpPixels() * sinf( angle ) ) };
	return at;
}

/// the box `string` at `sizeDp` takes centred on (x, y), with no plate round it
IRegion2D textBox( Int slot, const UnicodeString &string, Real sizeDp, Int x, Int y )
{
	Int width = 0, height = 0;
	textOf( slot, string, sizeDp )->getSize( &width, &height );
	IRegion2D box;
	box.lo.x = x - width / 2;
	box.lo.y = y - height / 2;
	box.hi.x = box.lo.x + width;
	box.hi.y = box.lo.y + height;
	return box;
}

/* A category's word under its glyph on the wheel's inner ring: the mockup's 11 dp, under LABEL_DP's floor on
	 purpose (review 18-2), since four slots of 22 degrees hold no 13 dp word whole and the callout tag names the
	 lit one at LABEL_DP anyway */
const Real WHEEL_WORD_DP = 11.0f;

/// `box` lies wholly inside the ring's piece from `inner` to `outer` dp between `from` and `to` degrees round the act key
Bool boxInSlot( const IRegion2D &box, const ICoord2D &act, Real inner, Real outer, Real from, Real to )
{
	const ICoord2D corners[ 4 ] = { { box.lo.x, box.lo.y }, { box.hi.x, box.lo.y }, { box.lo.x, box.hi.y }, { box.hi.x, box.hi.y } };
	for (Int i = 0; i < 4; ++i)
	{
		const Real reach = distanceBetween( corners[ i ], act ) / dpPixels();
		Real degrees = directionTo( act, corners[ i ] ) * 180.0f / PI;
		if (degrees < 0.0f)
			degrees += 360.0f;
		if (reach < inner || reach > outer || degrees < from || degrees > to)
			return FALSE;
	}
	return TRUE;
}

/* An inner slot's word centred on (x, y): whole where its box lies inside the slot clear of its trim, else the
	 hand-written short form (PROD, DEF) where that does, else nothing and the glyph alone.  Never cut with an
	 ellipsis: "PR..." on a primary control read as broken (review 19-1), and the callout names the lit one whole.
	 Kept per slot, since it measures the words again. */
UnicodeString slotWord( Int slot, const UnicodeString &word, const UnicodeString &shortWord, const ICoord2D &act, Int x, Int y,
	Real from, Real to )
{
	const Real TRIM_DP = 4.0f, TRIM_DEGREES = 1.5f;
	static UnicodeString asked[ 2 * RADIAL_MOST ], fitted[ 2 * RADIAL_MOST ];
	static ICoord2D askedAt[ 2 * RADIAL_MOST ];
	if (asked[ slot ].compare( word ) == 0 && askedAt[ slot ].x == x && askedAt[ slot ].y == y)
		return fitted[ slot ];
	asked[ slot ] = word;
	askedAt[ slot ].x = x;
	askedAt[ slot ].y = y;
	const Real inner = WHEEL_INNER_FROM + TRIM_DP, outer = WHEEL_INNER_TO - TRIM_DP;
	const Real first = from + TRIM_DEGREES, last = to - TRIM_DEGREES;
	const UnicodeString tries[ 2 ] = { word, UIStyle::capitals( shortWord ) };
	for (Int i = 0; i < 2; ++i)
	{
		fitted[ slot ] = tries[ i ];
		if (!fitted[ slot ].isEmpty()
			&& boxInSlot( textBox( TEXT_RADIAL_NAME + slot, fitted[ slot ], WHEEL_WORD_DP, x, y ), act, inner, outer, first, last ))
			return fitted[ slot ];
	}
	fitted[ slot ] = UnicodeString::TheEmptyString;
	return fitted[ slot ];
}

/* An outer slot's cameo masked to its window: the picture over the window's bounds at its own shape, only the
	 part inside the window drawn; grey where it cannot be had, darkened over what is still to make or charge. */
void drawWheelCameo( const Item &item, const ICoord2D &act, Real from, Real to )
{
	const Real windowFrom = from + WHEEL_SLOT_GAP, windowTo = to - WHEEL_SLOT_GAP;
	// the window's bounds: its corners and the arcs' points between them
	Int left = act.x, right = act.x, top = act.y, foot = act.y;
	Bool first = TRUE;
	for (Real degrees = windowFrom; degrees <= windowTo + 0.01f; degrees += (windowTo - windowFrom) / 4.0f)
		for (Int edge = 0; edge < 2; ++edge)
		{
			const ICoord2D at = wheelPoint( act, edge == 0 ? WHEEL_WINDOW_FROM : WHEEL_WINDOW_TO, degrees );
			left = first ? at.x : min( left, at.x );
			right = first ? at.x : max( right, at.x );
			top = first ? at.y : min( top, at.y );
			foot = first ? at.y : max( foot, at.y );
			first = FALSE;
		}
	// grown to the picture's shape round the bounds' middle, so it is cropped, never squeezed
	const Real aspect = item.picture->getImageHeight() > 0 ? (Real)item.picture->getImageWidth() / item.picture->getImageHeight() : 1.0f;
	Real width = (Real)(right - left), height = (Real)(foot - top);
	if (width < height * aspect)
		width = height * aspect;
	else
		height = width / aspect;
	const Int cx = (left + right) / 2, cy = (top + foot) / 2;
	const Int x0 = cx - REAL_TO_INT( width / 2.0f ) - 1, y0 = cy - REAL_TO_INT( height / 2.0f ) - 1;
	const Int x1 = cx + REAL_TO_INT( width / 2.0f ) + 1, y1 = cy + REAL_TO_INT( height / 2.0f ) + 1;
	const Real inner = WHEEL_WINDOW_FROM * dpPixels(), outer = WHEEL_WINDOW_TO * dpPixels();
	const Real a0 = windowFrom * PI / 180.0f, sweep = (windowTo - windowFrom) * PI / 180.0f;
	// a thing only money stands between keeps its colour: its red price says what it lacks
	const Bool moneyOnly = !item.usable && item.progress < 0.0f && item.job != JOB_MORE && !lockedOf( item );
	const UnsignedInt shade = item.usable || moneyOnly ? 255 : 120;
	TheDisplay->drawImageSector( item.picture, x0, y0, x1, y1, act.x, act.y, inner, outer, a0, sweep, GameMakeColor( shade, shade, shade, 255 ) );
	if (item.progress >= 0.0f && item.progress < 1.0f)
	{
		// the part still to make or charge, darkened from the slot's top round: the cooldown sweep
		const Real done = max( 0.0f, item.progress );
		TheDisplay->drawImageSector( item.picture, x0, y0, x1, y1, act.x, act.y, inner, outer, a0 + sweep * done, sweep * (1.0f - done),
			GameMakeColor( 0, 0, 0, 170 ) );
		// the sweep's leading edge across the window in the side's light, so the charge reads as it moves
		const Real edge = windowFrom + (windowTo - windowFrom) * done;
		const ICoord2D edgeIn = wheelPoint( act, WHEEL_WINDOW_FROM, edge ), edgeOut = wheelPoint( act, WHEEL_WINDOW_TO, edge );
		TheDisplay->drawLine( edgeIn.x, edgeIn.y, edgeOut.x, edgeOut.y, lineWidth() * 2.0f, sideLight() );
	}
}

/* The open wheel: the bed with the outer ring's slots, the inner ring when the level holds categories, each item
	 in its slot (a cameo masked to the window, else the side's glyph, the price at the window's end, a count on its
	 badge, the lock on what cannot be had yet), the lit slot's raised rim, and one callout tag naming what the
	 finger is on.  Nothing of it stands loose on the map. */
/* The bed with its outer ring stopped after the last of `outerCount` items: the art's six pockets drawn only as far
	 as items stand in them, cut in the gap after the last one, so a short list leaves no empty stone across the
	 screen (review 19-1: six empty pockets of eight covered a quarter of a 16:9 screen on the GLA).  The part round
	 the act key and under the inner ring is drawn whole.  Both pieces stay inside the art's box, as
	 drawImageSector asks: the act key's centre is ANCHOR_DP in from the box's right and foot. */
void drawWheelBed( const ICoord2D &act, Int outerCount )
{
	const Image *bed = imageNamed( "TouchAWheelBed" );
	if (bed == NULL)
		return;
	if (outerCount >= WHEEL_OUTER_SLOTS)
	{
		drawAnchored( "TouchAWheelBed", act.x, act.y );
		return;
	}
	const Real ANCHOR_DP = 48.0f;
	const Int right = act.x + px( ANCHOR_DP ), foot = act.y + px( ANCHOR_DP );
	const Int left = right - artPixels( bed->getImageWidth() ), top = foot - artPixels( bed->getImageHeight() );
	const Real dp = dpPixels(), RADIANS = PI / 180.0f;
	const Real split = (WHEEL_INNER_TO + WHEEL_OUTER_FROM) / 2.0f * dp;		// the gap between the two rings
	const Real reach = (Real)min( act.x - left, act.y - top );
	const Color color = faded( theKeyAlpha );
	// round the act key and under the inner ring: 165 to 285 degrees keeps a 143 dp reach inside the 48 dp anchor
	TheDisplay->drawImageSector( bed, left, top, right, foot, act.x, act.y, 0.0f, split, 165.0f * RADIANS, 120.0f * RADIANS, color );
	if (outerCount <= 0)
		return;
	// the outer ring from just before its first pocket (175 degrees: its full reach still inside the anchor) to the
	// gap after its last item
	const Real end = 180.0f + 90.0f * outerCount / WHEEL_OUTER_SLOTS;
	TheDisplay->drawImageSector( bed, left, top, right, foot, act.x, act.y, split, reach, 175.0f * RADIANS, (end - 175.0f) * RADIANS, color );
}

void drawWheel( const FanView &view )
{
	const ICoord2D act = view.ring[ 0 ].origin;
	drawWheelBed( act, view.ring[ view.inner ? 1 : 0 ].count );
	const Int innerSlots = wheelInnerSlots( view.shown[ 0 ].count );
	if (view.inner)
	{
		AsciiString inner;
		inner.format( "TouchAWheelInner%d", innerSlots );
		drawAnchored( inner, act.x, act.y );
	}
	logFanLayout( view );
	const Item *lit = litItem( view );
	theLitTagShown = FALSE;
	theLitCategoryShown = FALSE;
	for (Int level = 0; level < 2; ++level)
	{
		const Bool inner = level == 0 && view.inner;
		if (level == 1 && !view.inner)
			break;
		const Int slots = inner ? innerSlots : WHEEL_OUTER_SLOTS;
		for (Int place = 0; place < view.ring[ level ].count; ++place)
		{
			const Item &item = view.shown[ level ].items[ place ];
			Real from, to;
			wheelSlot( place, slots, from, to );
			const Real middle = (from + to) / 2.0f;
			const Bool isLit = (level == theFan.litLevel && place == theFan.litPlace) || (inner && place == theFan.opened);
			const Int slot = level * RADIAL_MOST + place;
			if (inner)
			{
				// a category: its glyph on top and its word under it, both on the slot's middle, as the mockup stacks
				// them (review 19-2: the word stood out past the glyph, over it on the upright slots); whole where it
				// fits inside the slot, else the short form.  A slot of five or more is too narrow at the middle for
				// four letters (18 degrees there is about 27 dp), so it keeps the earlier layout: the glyph in, the word
				// out where the ring is widest, else the glyph alone
				const ICoord2D centre = wheelPoint( act, (WHEEL_INNER_FROM + WHEEL_INNER_TO) / 2.0f, middle );
				ICoord2D glyphAt = { centre.x, centre.y - px( 8.0f ) };
				ICoord2D wordAt = { centre.x, centre.y + px( 10.0f ) };
				UnicodeString label = slotWord( slot, itemLabel( item ), item.shortName, act, wordAt.x, wordAt.y, from, to );
				if (label.isEmpty())
				{
					glyphAt = wheelPoint( act, WHEEL_INNER_FROM + 27.0f, middle );
					wordAt = wheelPoint( act, WHEEL_INNER_FROM + 53.0f, middle );
					label = slotWord( slot, itemLabel( item ), item.shortName, act, wordAt.x, wordAt.y, from, to );
				}
				drawItemGlyph( item.glyph, glyphAt.x, glyphAt.y, 22.0f, !item.usable );
				drawText( TEXT_RADIAL_NAME + slot, label, WHEEL_WORD_DP, wordAt.x, wordAt.y, ALIGN_MIDDLE, ALIGN_MIDDLE, item.usable ? WHITE : DIM );
				if (item.badge >= 0)
				{
					// on the glyph's top right corner, as IDLE's count sits on its key
					const Int corner = px( 11.0f );
					drawSideBadge( TEXT_RADIAL_BADGE + slot, item.badge, glyphAt.x + corner, glyphAt.y - corner );
				}
				if (isLit)
				{
					AsciiString rim;
					rim.format( "TouchAWheelLitInner%d_%d", innerSlots, place );
					const ICoord2D at = wheelPoint( act, (WHEEL_INNER_FROM + WHEEL_INNER_TO) / 2.0f, middle );
					drawCentred( rim, at.x, at.y );
				}
				continue;
			}
			if (item.picture != NULL)
				drawWheelCameo( item, act, from, to );
			else
			{
				const ICoord2D at = wheelPoint( act, (WHEEL_WINDOW_FROM + WHEEL_WINDOW_TO) / 2.0f, middle );
				drawItemGlyph( item.glyph, at.x, at.y, 28.0f, !item.usable );
			}
			if (lockedOf( item ))
			{
				const ICoord2D at = wheelPoint( act, (WHEEL_WINDOW_FROM + WHEEL_WINDOW_TO) / 2.0f, middle );
				drawCentred( "TouchALock", at.x, at.y );
			}
			if (item.cost > 0)
			{
				// the price in the side's gold at the window's rim, red when short, keyed out of the cameo by a dark
				// outline all round it (a drop shadow alone lost "$2,000" on a pale building, review 19-1)
				const ICoord2D at = wheelPoint( act, WHEEL_PRICE_AT, middle );
				const Color ink = shortOf( item ) ? GameMakeColor( 255, 110, 90, 255 ) : GameMakeColor( 242, 194, 48, 255 );
				drawOutlinedText( TEXT_RADIAL_NAME + slot, priceOf( item ), LABEL_DP, at.x, at.y, ink );
			}
			if (item.badge >= 0)
			{
				const ICoord2D at = wheelPoint( act, WHEEL_BADGE_AT, middle );
				if (!drawSideBadge( TEXT_RADIAL_BADGE + slot, item.badge, at.x, at.y ))
					drawBadge( TEXT_RADIAL_BADGE + slot, item.badge, at.x, at.y );
			}
			if (isLit)
			{
				AsciiString rim;
				rim.format( "TouchAWheelLitOuter%d", place );
				const ICoord2D at = wheelPoint( act, (WHEEL_OUTER_FROM + WHEEL_OUTER_TO) / 2.0f, middle );
				drawCentred( rim, at.x, at.y );
			}
		}
	}
	if (lit == NULL)
		return;

	// the callout: one tag pointing at the lit slot from just past the rim, B's name plate on it: the category the
	// item sits in dim before its name, the name white (a locked item says so by its lock and its grey cameo), the
	// price gold, red when the purse less what is on its way cannot pay it
	Real from, to;
	wheelSlot( theFan.litPlace, theFan.litLevel == 0 && view.inner ? innerSlots : WHEEL_OUTER_SLOTS, from, to );
	const ICoord2D tip = wheelPoint( act, WHEEL_CALLOUT_AT, (from + to) / 2.0f );
	const UnicodeString label = itemLabel( *lit );
	DisplayString *name = textOf( TEXT_LIT_TAG, label, LABEL_DP );
	Int nameWidth = 0, height = 0;
	name->getSize( &nameWidth, &height );
	DisplayString *category = NULL;
	Int categoryWidth = 0;
	const Int wordGap = px( 8.0f );
	if (theFan.litLevel == 1 && view.inner && theFan.opened >= 0 && theFan.opened < view.shown[ 0 ].count)
	{
		category = textOf( TEXT_LIT_CATEGORY, itemLabel( view.shown[ 0 ].items[ theFan.opened ] ), LABEL_DP );
		Int categoryHeight = 0;
		category->getSize( &categoryWidth, &categoryHeight );
		categoryWidth += wordGap;
	}
	UnicodeString tail;
	Int tailWidth = 0;
	if (lit->cost > 0)
	{
		tail = priceJoiner();
		tail.concat( priceOf( *lit ) );
		Int tailHeight = 0;
		textOf( TEXT_LIT_PRICE, tail, LABEL_DP )->getSize( &tailWidth, &tailHeight );
	}
	const Int tagHeight = px( 26.0f ), pointer = px( 14.0f ), pad = px( 10.0f );
	// a thing not yet allowed wears the lock before its name as it does on its slot (review 19-2)
	const Real LOCK_DP = 15.0f;
	const Bool locked = lockedOf( *lit ) && imageNamed( "TouchAGlyphLock" ) != NULL;
	const Int lockWidth = locked ? px( LOCK_DP + 4.0f ) : 0;
	IRegion2D box;
	box.hi.x = tip.x;
	box.lo.x = tip.x - pointer - pad - categoryWidth - lockWidth - nameWidth - tailWidth - pad;
	box.lo.y = tip.y - tagHeight / 2;
	box.hi.y = box.lo.y + tagHeight;
	box = keptInside( box, boxAt( SAFE_SIDE + leftShift(), TOP_RIGHT_FOOT + topShift(), screenWidthDp() - SAFE_SIDE - rightShift(),
		screenHeightDp() - SAFE_FOOT - footShift() ) );
	if (!drawThree( "TouchATag", box ))
		drawPlate( box );
	const Int textTop = (box.lo.y + box.hi.y - height) / 2;
	if (category != NULL)
		category->draw( box.lo.x + pad, textTop, GameMakeColor( 168, 176, 188, 255 ), SHADOW );	// dim, yet readable on the glass
	theLitCategoryShown = category != NULL;
	if (locked)
		drawAndroidGlyph( "Lock", box.lo.x + pad + categoryWidth + px( LOCK_DP / 2.0f ), (box.lo.y + box.hi.y) / 2, LOCK_DP, FALSE );
	const Int nameLeft = box.lo.x + pad + categoryWidth + lockWidth;
	name->draw( nameLeft, textTop, WHITE, SHADOW );
	theLitShort = lit->cost > 0 && shortOf( *lit );
	theLitCost = lit->cost;
	if (lit->cost > 0)
		theTexts[ TEXT_LIT_PRICE ]->draw( nameLeft + nameWidth, textTop,
			theLitShort ? GameMakeColor( 255, 110, 90, 255 ) : GameMakeColor( 242, 194, 48, 255 ), SHADOW );
	theLitTagBox = box;
	theLitTagShown = TRUE;
}

/* The open fan: the lit direction, the cancel ring round the key, level one (faint under an open
	 level two), level two, their counts and names, and the lit item's name on the title plate. */
void drawFan( void )
{
	if (theFan.key == CONTROL_NONE || (!theFan.sticky && !heldPastTap( grabOn( theFan.key ) )))
		return;
	const FanView view = viewFan();
	if (view.wheel && view.shown[ 0 ].count > 0)
	{
		drawWheel( view );
		return;
	}
	if (view.shown[ 0 ].count == 0)
	{
		// nothing to offer (GÜÇLER with no power bought and no point to spend): the cancel ring, and the
		// word on the held key itself, where the finger is; a word out where items would stand floated
		// off on its own and read as an item
		const ICoord2D origin = keyCentre( theFan.key );
		if (!sideFanArt() && !drawCentred( "TouchFanCancel", origin.x, origin.y ))
			drawRing( origin.x, origin.y, px( RADIAL_CANCEL ), lineWidth(), GameMakeColor( 255, 200, 60, 160 ) );
		drawTag( TEXT_EMPTY_FAN, word( "GUI:TouchNone" ), origin.x, origin.y, ALIGN_MIDDLE, ALIGN_MIDDLE, TRUE );
		return;
	}
	const Bool second = view.shown[ 1 ].count > 0;
	const Ring &one = view.ring[ 0 ];
	logFanLayout( view );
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
	// the cancel ring round the open key; the side's own key, drawn pressed with its rim lit, is that ring already
	if (!sideFanArt() && !drawCentred( "TouchFanCancel", one.origin.x, one.origin.y ))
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

	// the names keep off every item, count, key, plate and each other, level two's placed first
	Clearance clear;
	clear.discCount = clear.boxCount = clear.itemCount = 0;
	const Int itemReach = px( RADIAL_ITEM_RADIUS + 2.0f );
	for (Int level = 0; level < 2; ++level)
		for (Int place = 0; place < view.ring[ level ].count; ++place)
		{
			const Item &item = view.shown[ level ].items[ place ];
			keepClearOf( clear, view.ring[ level ].centre[ place ], itemReach );
			if (clear.itemCount < Clearance::ITEMS_MOST)
				clear.item[ clear.itemCount++ ] = view.ring[ level ].centre[ place ];
			if (item.badge >= 0)
				keepClearOf( clear, itemBadgeBox( item, view.ring[ level ].centre[ place ], level * RADIAL_MOST + place ) );
		}
	keepClearOf( clear, one.origin, px( RADIAL_CANCEL ) );
	keepClearOf( clear, keyCentre( CONTROL_MAIN ), px( MAIN_RADIUS ) );
	keepClearOf( clear, keyCentre( CONTROL_STICK ), px( STICK_RADIUS ) );
	// not the crosshair nor BAĞLAM's mark: every fan opens round the screen's middle, so keeping off them
	// only moved the names to a corner in one fan and back beside their items in the next
	keepClearOf( clear, topLeftPlate() );
	keepClearOf( clear, topRightPlate() );
	if (!watching())
	{
		keepClearOf( clear, moneyPlate() );
		keepClearOf( clear, pointsPlate() );
	}
	// the title plate drawn only when the lit tag finds no side, but kept clear always: which it is is known
	// only once every tag stands
	if (lit != NULL)
		keepClearOf( clear, fanTitlePlate( fittedTitle( *lit ) ) );
	Bool litTagDrawn = FALSE;
	for (Int level = 1; level >= 0; --level)
	{
		/* Every name on a level stands on one side of its item, so they read as one column and the eye
			 never zigzags (a side per item put DEFENSE above and PRODUCTION below theirs, each nearer the
			 wrong item).  The side is the one facing away from the key, along the level's own direction (its
			 items' directions summed), whose tags meet the least in `clear` and stand nearest their own
			 items, the first in facingSides' rank on a tie.  The safe area's edge pushing a tag back over
			 its own item counts as meeting it, so another side wins.  The trial weighs the plain names, the
			 lit one's price left out, so the column holds still while the thumb slides from item to item. */
		const Ring &ring = view.ring[ level ];
		Real acrossSum = 0.0f, downSum = 0.0f;
		for (Int place = 0; place < ring.count; ++place)
		{
			acrossSum += cosf( ring.angle[ place ] );
			downSum += sinf( ring.angle[ place ] );
		}
		Int order[ NAME_SIDES ];
		const Int facing = facingSides( atan2f( downSum, acrossSum ), order );
		Int bestSide = order[ 0 ], bestFaults = -1;
		for (Int i = 0; i < facing && bestFaults != 0; ++i)
		{
			Clearance trial = clear;
			Int faults = 0;
			for (Int place = 0; place < ring.count; ++place)
			{
				const IRegion2D tag = nameTag( TEXT_RADIAL_NAME + level * RADIAL_MOST + place, itemLabel( view.shown[ level ].items[ place ] ),
					ring.centre[ place ], theNameSides[ order[ i ] ] );
				faults += nameFaults( trial, tag, ring.centre[ place ], theNameSides[ order[ i ] ] );
				keepClearOf( trial, tag );
			}
			if (bestFaults < 0 || faults < bestFaults)
			{
				bestSide = order[ i ];
				bestFaults = faults;
			}
		}
		for (Int place = 0; place < ring.count; ++place)
		{
			const Item &item = view.shown[ level ].items[ place ];
			const Int slot = level * RADIAL_MOST + place;
			const UnicodeString label = itemLabel( item );
			const Bool dim = !item.usable || (level == 0 && second);
			// the lit item's tag carries its price beside it, where the thumb is: on the column's side, else the
			// first clear one in the level's facing order; with none the name goes alone as any other, and the
			// title plate takes the price
			const Bool isLit = level == theFan.litLevel && place == theFan.litPlace;
			if (isLit)
			{
				const UnicodeString title = fanTitle( item );
				IRegion2D tag = nameTag( TEXT_LIT_TAG, title, ring.centre[ place ], theNameSides[ bestSide ] );
				for (Int i = 0; i < NAME_SIDES && meetings( clear, tag ) > 0; ++i)
					tag = nameTag( TEXT_LIT_TAG, title, ring.centre[ place ], theNameSides[ order[ i ] ] );
				if (meetings( clear, tag ) == 0)
				{
					keepClearOf( clear, tag );
					if (item.cost > 0)
						drawLitTag( TEXT_RADIAL_NAME + slot, item, tag, dim );
					else
						drawTagIn( TEXT_RADIAL_NAME + slot, label, tag, dim );
					litTagDrawn = TRUE;
					theLitTagBox = tag;
				}
			}
			if (!isLit || !litTagDrawn)
			{
				IRegion2D tag = nameTag( TEXT_RADIAL_NAME + slot, label, ring.centre[ place ], theNameSides[ bestSide ] );
				// a name that would lie over another or an item takes the side of its own that meets nothing; with
				// none it is left off, and the title plate names the item under the finger
				for (Int side = 0; side < NAME_SIDES && meetings( clear, tag ) > 0; ++side)
					tag = nameTag( TEXT_RADIAL_NAME + slot, label, ring.centre[ place ], theNameSides[ side ] );
				if (meetings( clear, tag ) == 0)
				{
					keepClearOf( clear, tag );
					drawTagIn( TEXT_RADIAL_NAME + slot, label, tag, dim );
				}
			}
			if (item.badge >= 0)
				drawBadge( TEXT_RADIAL_BADGE + slot, item.badge, view.ring[ level ].centre[ place ].x + px( RADIAL_ITEM_RADIUS + 4.0f ),
					view.ring[ level ].centre[ place ].y - px( RADIAL_ITEM_RADIUS ) + px( 14.0f ) );
		}
	}
	theLitTagShown = litTagDrawn;
	if (lit != NULL && !litTagDrawn)
		drawFanTitle( *lit );
}

/// BAĞLAM's glyph small over the target it would act on
void drawContextMark( const ContextLook &context )
{
	if (context.target.obj == NULL || !context.usable || context.glyph == GLYPH_COUNT)
		return;
	// CONTEXT's own glyph is a reticle that says only "its fan opens" (mostly over your own thing under the
	// crosshair): with the side's art the crosshair already wears the target's colour, and a second reticle
	// over it read as a second aim
	const Bool sideArt = imageNamed( "TouchACrossOwn" ) != NULL;
	if (context.glyph == GLYPH_CONTEXT && sideArt)
		return;
	// and on the very thing under the crosshair the side's crosshair frames it already: the mark stays for a snap,
	// where it shows which thing near the crosshair CONTEXT took
	if (sideArt && targetUnderCrosshair().obj == context.target.obj)
		return;
	ICoord2D at;
	if (!TheTacticalView->worldToScreen( context.target.obj->getPosition(), &at ))
		return;
	const Real MARK_SCALE = 0.6f;
	const Int y = at.y - px( 40.0f );
	// the side's own glyph (TouchAGlyph<G>, 32 dp, so 19 dp here) where the set has the job, the shared icon otherwise
	const char *sideGlyph = context.glyph == GLYPH_ATTACK ? "TouchAGlyphAttack" : context.glyph == GLYPH_CAPTURE ? "TouchAGlyphCapture"
		: context.glyph == GLYPH_GARRISON ? "TouchAGlyphEnter" : context.glyph == GLYPH_REPAIR ? "TouchAGlyphRepair"
		: context.glyph == GLYPH_STRIKE ? "TouchAGlyphPowers" : NULL;
	if (sideGlyph != NULL && drawCentred( sideGlyph, at.x, y, MARK_SCALE ))
		return;
	if (!drawCentred( theIcons[ context.glyph ], at.x, y, MARK_SCALE ))
		drawGlyph( context.glyph, at.x, y, px( 18.0f ), FALSE );
}

/// the toast, in capitals on a tag over the crosshair, until its time is up
void drawToast( void )
{
	if (theToastKey == NULL)
		return;
	if ((Int)(theToastUntil - Clock_Milliseconds()) <= 0)
	{
		theToastKey = NULL;
		return;
	}
	const Real TOAST_RISE_DP = 64.0f;
	const ICoord2D centre = crosshair();
	const UnicodeString text = UIStyle::capitals( word( theToastKey ) );
	DisplayString *string = textOf( TEXT_TOAST, text, KEY_LABEL_DP );
	Int width = 0, height = 0;
	string->getSize( &width, &height );
	const Int padX = px( 2.0f * TAG_PAD_ACROSS ), padY = px( 2.0f * TAG_PAD_DOWN );
	IRegion2D box;
	box.lo.x = centre.x - width / 2 - padX;
	box.hi.x = centre.x + width / 2 + padX;
	box.hi.y = centre.y - px( TOAST_RISE_DP );
	box.lo.y = box.hi.y - height - 2 * padY;
	if (!drawNine( "TouchTag", box ))
	{
		fillBox( box, GameMakeColor( 6, 9, 13, 220 ) );
		outlineBox( box, lineWidth(), GameMakeColor( 96, 104, 118, 255 ) );
	}
	string->draw( centre.x - width / 2, box.lo.y + padY, WHITE, SHADOW );
}

/// m:ss
UnicodeString clockOf( Int seconds )
{
	UnicodeString text;
	text.format( u"%d:%02d", max( 0, seconds ) / 60, max( 0, seconds ) % 60 );
	return text;
}

/// Direct Strike's read-only chip at the top middle: the money and the income left, the wave and its clock right
void drawLaneInfo( void )
{
	DirectStrikeTouchInfo info;
	if (!DirectStrikeHud_touchInfo( &info ))
		return;
	const IRegion2D box = laneInfoBox();
	drawWell( box, FALSE );
	const Int mid = (box.lo.y + box.hi.y) / 2;
	UnicodeString money;
	money.format( u"$%s  +%d", grouped( (UnsignedInt)max( 0, info.money ) ).str(), info.income );
	drawText( TEXT_LANE_MONEY, money, FIGURE_DP, box.lo.x + px( 12.0f ), mid, ALIGN_START, ALIGN_MIDDLE, GOLD );
	UnicodeString clock;
	clock.format( u"W%d  %s", info.wave, clockOf( info.seconds ).str() );
	drawText( TEXT_LANE_CLOCK, clock, FIGURE_DP, box.hi.x - px( 12.0f ), mid, ALIGN_END, ALIGN_MIDDLE, info.ready ? CYAN : WHITE );
}

/// the options key alone, without the top right plate (Direct Strike)
void drawOptionsKey( void )
{
	const IRegion2D options = optionsBox();
	drawButton( options, isHeld( CONTROL_OPTIONS ), FALSE );
	drawGlyph( GLYPH_OPTIONS, (options.lo.x + options.hi.x) / 2, (options.lo.y + options.hi.y) / 2, px( 26.0f ), FALSE );
}

const Real MODE_CHIP_GLASS_DP = 6.0f;		///< hud_touch_android.py's ModeChip: its frame, the glass inside it

/* Apocalypse in the chip's glass, as the PC layout's clock plate draws it (MatchClock.cpp): the wave's mark (the gate's
	 arrow, the chevrons with no gate named, a skull for a boss) with its countdown in gold right after it, and where the
	 glass has room the phase's sun, moon or Blood Moon with the time left in it before them.  The marks are the PC
	 clock's own (Tools/hud_touch_pc.py's Clock* pieces).  It wrote "W1 0:22" before (review 23-2).  FALSE without the
	 marks or with nothing to show, for the written fallback. */
Bool drawApocalypseChip( const IRegion2D &box )
{
	MatchClockState clock;
	MatchClock_gather( TheGameLogic->getFrame(), clock );
	const UnsignedInt fps = max( 1u, clock.framesPerSecond );
	struct Pair { AsciiString mark; UnicodeString text; Color ink; Int slot; Int width; };
	Pair pairs[ 2 ];
	Int count = 0;
	if (clock.hasCycle)
	{
		Pair &p = pairs[ count++ ];
		p.mark = clock.phase == 0 ? "ClockSun" : clock.bloodMoon ? "ClockBlood" : "ClockMoon";
		const UnsignedInt left = clock.phaseFrames[ clock.phase ] > clock.intoPhase ? clock.phaseFrames[ clock.phase ] - clock.intoPhase : 0;
		p.text = clockOf( (Int)(left / fps) );
		p.ink = clock.bloodMoon ? GameMakeColor( 255, 120, 100, 255 ) : WHITE;
		p.slot = TEXT_MODE_PHASE;
	}
	if (clock.wave > 0)
	{
		Pair &p = pairs[ count++ ];
		if (clock.bosses > 0)
			p.mark = "ClockSkull";
		else if (clock.gate >= 0)
			p.mark.format( "ClockArrow%d", clock.gateStep );
		else
			p.mark = "ClockWave";
		p.text = clockOf( (Int)(clock.waveFrames / fps) );
		p.ink = clock.bosses > 0 ? GameMakeColor( 255, 112, 92, 255 ) : GOLD;
		p.slot = TEXT_MODE_CHIP;
	}
	ICoord2D size, origin;
	if (count == 0 || !ControlBar_touchPieceSize( pairs[ 0 ].mark.str(), &size, &origin ))
		return FALSE;
	// the PC clock's figure size: at the money's 18 dp both pairs overran the 132 dp chip of a 20:9 phone
	const Real figureDp = 15.0f;
	const Int glyph = px( 18.0f ), gap = px( 3.0f ), pairGap = px( 10.0f );		// hud_touch_pc.py's CLOCK_GLYPH
	const Int room = box.hi.x - box.lo.x - 2 * px( MODE_CHIP_GLASS_DP + 2.0f );
	Int total = 0;
	for (Int i = 0; i < count; ++i)
	{
		Int height = 0;
		textOf( pairs[ i ].slot, pairs[ i ].text, figureDp )->getSize( &pairs[ i ].width, &height );
		total += glyph + gap + pairs[ i ].width;
	}
	total += pairGap * (count - 1);
	Int first = 0;
	if (total > room && count == 2)		// the wave's pair alone where both do not fit: it is what the chip is for
	{
		total -= glyph + gap + pairs[ 0 ].width + pairGap;
		first = 1;
	}
	const Int mid = (box.lo.y + box.hi.y) / 2;
	Int x = (box.lo.x + box.hi.x) / 2 - total / 2;
	for (Int i = first; i < count; ++i)
	{
		ControlBar_drawTouchPiece( pairs[ i ].mark.str(), x, mid - glyph / 2 );
		x += glyph + gap;
		drawText( pairs[ i ].slot, pairs[ i ].text, figureDp, x, mid, ALIGN_START, ALIGN_MIDDLE, pairs[ i ].ink );
		x += pairs[ i ].width + pairGap;
	}
	return TRUE;
}

/// the mode's chip, a key that opens its window: Art of Defense's lives and wave, Apocalypse's next wave's clock
void drawModeChip( void )
{
	const ModeWindow mode = modeWindow();
	if (mode == MODE_WINDOW_NONE)
		return;
	const IRegion2D box = modeChipBox();
	if (box.hi.x - box.lo.x < px( TOP_KEY ))
		return;
	// the side's chip plate (hud_touch_android.py's ModeChip), Apocalypse's clocks as the PC clock's marks and figures
	if (drawThree( "TouchAModeChip", box ))
	{
		if (isHeld( CONTROL_MODE_CHIP ))
		{
			IRegion2D glass = box;
			const Int frame = px( MODE_CHIP_GLASS_DP );
			glass.lo.x += frame; glass.lo.y += frame; glass.hi.x -= frame; glass.hi.y -= frame;
			fillBox( glass, GameMakeColor( 0, 0, 0, 90 ) );
		}
		if (mode == MODE_WINDOW_APOCALYPSE && drawApocalypseChip( box ))
			return;
	}
	else
		drawButton( box, isHeld( CONTROL_MODE_CHIP ), FALSE );
	UnicodeString text;
	Color ink = WHITE;
	if (mode == MODE_WINDOW_AOD)
	{
		UnicodeString rest;
		rest.format( u"%d  W%d", TheAodDirector->getLives(), max( 1, TheAodDirector->getWave() ) );
		text.concat( (WideChar)0x2665 );		// a heart for the lives the seats share
		text.concat( rest );
	}
	else
	{
		MatchClockState clock;
		MatchClock_gather( TheGameLogic->getFrame(), clock );
		if (clock.wave > 0)
			text.format( u"W%d  %s", clock.wave, clockOf( (Int)(clock.waveFrames / max( 1u, clock.framesPerSecond )) ).str() );
		else
			text = clockOf( (Int)(clock.matchFrames / max( 1u, clock.framesPerSecond )) );
		if (clock.bloodMoon || clock.bosses > 0)
			ink = GameMakeColor( 255, 120, 100, 255 );
	}
	drawText( TEXT_MODE_CHIP, text, FIGURE_DP, (box.lo.x + box.hi.x) / 2, (box.lo.y + box.hi.y) / 2, ALIGN_MIDDLE, ALIGN_MIDDLE, ink );
}

//-------------------------------------------------------------------------------------------------
/* The mode's sheet (the owner, 2026-12-05: a real touch screen, sections and no void): the full safe area in
	 the menus' touch language (TouchBox::drawSheet, UIStyle's cards), laid out in dp from the sheet's body.
	 Its strings come from a pool used in order every draw, as many as the page needs. */
std::vector< DisplayString * > theSheetStrings;
size_t theSheetStringsUsed = 0;

/// a string of the page at `sizeDp`, drawn with its `across` and `down` edge on x, y; its box
IRegion2D sheetText( const UnicodeString &text, Real sizeDp, Bool bold, Int x, Int y, Align across, Align down, Color color )
{
	if (theSheetStringsUsed == theSheetStrings.size())
		theSheetStrings.push_back( TheDisplayStringManager->newDisplayString() );
	DisplayString *string = theSheetStrings[ theSheetStringsUsed++ ];
	GameFont *font = TouchUI_font( sizeDp, bold );
	if (string->getFont() != font)
		string->setFont( font );
	if (string->getText().compare( text ) != 0)
		string->setText( text );
	Int w = 0, h = 0;
	string->getSize( &w, &h );
	const Int left = across == ALIGN_START ? x : across == ALIGN_END ? x - w : x - w / 2;
	const Int top = down == ALIGN_START ? y : down == ALIGN_END ? y - h : y - h / 2;
	string->draw( left, top, color, UIStyle::SHADOW );
	IRegion2D box = { { left, top }, { left + w, top + h } };
	return box;
}

/// a card of the page: UIStyle's card fill and frame
void sheetCard( const IRegion2D &box, Color edge = UIStyle::FRAME )
{
	TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, UIStyle::CARD );
	TheDisplay->drawOpenRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, max( 1.0f, (Real)px( 1.0f ) ), edge );
}

/// a section's head: its word in the layouts' green and a faint rule under it across the body; the y under it
Int sheetSection( const char *key, const IRegion2D &body, Int top )
{
	sheetText( UIStyle::capitals( word( key ) ), TOUCH_TEXT_SMALL_DP, TRUE, body.lo.x, top, ALIGN_START, ALIGN_START, UIStyle::ACTIVE );
	const Int rule = top + px( 20.0f );
	TheDisplay->drawFillRect( body.lo.x, rule, body.hi.x - body.lo.x, max( 1, px( 1.0f ) ), UIStyle::GRID );
	return rule + px( 6.0f );
}

/// a stat tile: its label small and muted at the top, its value large under it
void sheetStat( const IRegion2D &box, const UnicodeString &label, const UnicodeString &value, Color ink, Color edge = UIStyle::FRAME )
{
	sheetCard( box, edge );
	sheetText( UIStyle::capitals( label ), TOUCH_TEXT_SMALL_DP, TRUE, box.lo.x + px( 10.0f ), box.lo.y + px( 6.0f ), ALIGN_START, ALIGN_START, UIStyle::MUTED );
	// the value as large as its tile lets it: 30 dp in a 64 dp tile, more in a taller one, down to the body's 16
	const Real tallDp = (box.hi.y - box.lo.y) / dpPixels();
	Real size = min( 48.0f, max( 30.0f, (Real)REAL_TO_INT( (tallDp - 34.0f) / 2.0f ) * 2.0f ) );
	while (size > TOUCH_TEXT_BODY_DP && UIStyle::fitText( value, TouchUI_font( size, TRUE ), box.hi.x - box.lo.x - px( 20.0f ) ).compare( value ) != 0)
		size -= 2.0f;
	sheetText( value, size, TRUE, box.lo.x + px( 10.0f ), box.hi.y - px( 6.0f ), ALIGN_START, ALIGN_END, ink );
}

UnicodeString counted( const char *key, Int n )
{
	UnicodeString text;
	text.format( word( key ).str(), n );
	return text;
}

const Color ALARM = GameMakeColor( 240, 70, 50, 255 );
const Color AIR_INK = GameMakeColor( 110, 200, 255, 255 );
const Color DANGER_INK = GameMakeColor( 255, 150, 40, 255 );
const Color HEALTH_INK = GameMakeColor( 120, 230, 110, 255 );
const Color GATE_INK = GameMakeColor( 255, 150, 140, 255 );
const Color BUFF_INK[ AOD_BUFF_COUNT ] =
{
	GameMakeColor( 90, 200, 255, 255 ), GameMakeColor( 120, 220, 70, 255 ), GameMakeColor( 255, 140, 40, 255 ),
	GameMakeColor( 200, 150, 255, 255 ), GameMakeColor( 205, 210, 220, 255 ), GameMakeColor( 240, 225, 60, 255 )
};

/// a tag in its colour, its left edge at x; the x after it
Int sheetTag( const UnicodeString &text, Int x, Int middle, Color ink )
{
	const IRegion2D box = sheetText( text, TOUCH_TEXT_SMALL_DP, TRUE, x + px( 4.0f ), middle, ALIGN_START, ALIGN_MIDDLE, ink );
	TheDisplay->drawOpenRect( box.lo.x - px( 3.0f ), box.lo.y - px( 1.0f ), box.hi.x - box.lo.x + px( 6.0f ), box.hi.y - box.lo.y + px( 2.0f ), 1.0f, ink );
	return box.hi.x + px( 7.0f );
}

/// one wave kind's card: its cameo, how many, its health as it comes, its tags and resistances
void aodKindCard( const IRegion2D &box, Int kind, Int count, Int wave, Int plainBuffs )
{
	const ThingTemplate *thing = TheAodDirector->kindTemplate( kind );
	const Bool boss = kind < 0;
	sheetCard( box, boss ? ALARM : UIStyle::FRAME );
	const Int pad = px( 8.0f );
	const Int cameo = box.hi.y - box.lo.y - 2 * pad;
	const Image *picture = thing != NULL ? thing->getButtonImage() : NULL;
	if (picture != NULL)
		TheDisplay->drawImage( picture, box.lo.x + pad, box.lo.y + pad, box.lo.x + pad + cameo * 4 / 3, box.hi.y - pad );
	const Int x = box.lo.x + pad + cameo * 4 / 3 + pad;
	UnicodeString text;
	text.format( u"x%d", count );
	// the count 24 dp on a 62 dp card, larger on a card grown to fill the sheet
	const Real countDp = min( 48.0f, max( 24.0f, (Real)REAL_TO_INT( (box.hi.y - box.lo.y) / dpPixels() * 0.38f ) ) );
	const IRegion2D countBox = sheetText( text, countDp, TRUE, x, box.lo.y + pad, ALIGN_START, ALIGN_START, boss ? ALARM : UIStyle::INK );
	const Int level = TheAodDirector->getLevel();
	const Int rank = Aod_waveRank( wave, level );
	Real hp = thing != NULL ? thing->calcMaxHealth( TRUE ) * TheGlobalData->m_healthBonus[ rank >= 0 && rank < LEVEL_COUNT ? rank : 0 ] : 0.0f;
	hp = hp * (Real)Aod_unitHealthPercent( wave, boss, level ) / 100.0f;
	if (hp > 0.0f)
	{
		text.format( u"%d HP", REAL_TO_INT( hp + 0.5f ) );
		sheetText( text, TOUCH_TEXT_BODY_DP, TRUE, countBox.hi.x + px( 10.0f ), (countBox.lo.y + countBox.hi.y) / 2, ALIGN_START, ALIGN_MIDDLE, HEALTH_INK );
	}
	// the tags along the foot: the boss, what flies, what shoots on the move, then the resistances
	Int tx = x;
	const Int middle = box.hi.y - pad - px( 9.0f );
	if (boss)
		tx = sheetTag( word( "GUI:AodBoss" ), tx, middle, ALARM );
	if (thing != NULL && thing->isKindOf( KINDOF_AIRCRAFT ))
		tx = sheetTag( word( "GUI:AodAir" ), tx, middle, AIR_INK );
	else if (thing != NULL && Aod_firesOnTheMove( thing ))
		tx = sheetTag( word( "GUI:AodDanger" ), tx, middle, DANGER_INK );
	const Int buffs = boss ? TheAodDirector->getBuffs( wave, TRUE ) : plainBuffs;
	for (Int k = 0; k < AOD_BUFF_COUNT; ++k)
		if (buffs & (1 << k))
			tx = sheetTag( word( Aod_buffLabel( k ) ), tx, middle, BUFF_INK[ k ] );
}

/// how many of `kind` a row shows: the next wave's drawn kinds, or what is left of them in the lane
Int aodKindCount( Int kind, const std::vector< Int > *kinds, Int lane )
{
	if (TheAodDirector->kindTemplate( kind ) == NULL)
		return 0;
	Int count = 0;
	if (kinds != NULL)
	{
		for (size_t i = 0; i < kinds->size(); ++i)
			count += (*kinds)[ i ] == kind ? 1 : 0;
	}
	else
		count = TheAodDirector->countLeft( lane, kind );
	return count;
}

/// the columns a kind row lays its cards in: as many as 230 dp cards fit across the body, never more than it has cards
Int aodKindColumns( const IRegion2D &body, Int cards )
{
	const Int gap = px( 8.0f );
	return max( 1, min( max( 1, cards ), (body.hi.x - body.lo.x + gap) / (px( 230.0f ) + gap) ) );
}

/// the lines a kind row takes, at most `lines`; 1 for the "clear" line when it has no card
Int aodKindLines( const IRegion2D &body, const std::vector< Int > *kinds, Int lane, Int lines )
{
	Int cards = 0;
	for (Int kind = -1; kind < Aod_kindCount(); ++kind)
		cards += aodKindCount( kind, kinds, lane ) > 0 ? 1 : 0;
	const Int columns = aodKindColumns( body, cards );
	return max( 1, min( lines, (cards + columns - 1) / columns ) );
}

/// a row of kind cards `cardH` tall under `top`, as many as fit, the cards across the body's width; the y under it
Int aodKindRow( const IRegion2D &body, Int top, Int wave, const std::vector< Int > *kinds, Int lane, Int lines, Int cardH )
{
	const Int gap = px( 8.0f );
	Int cards = 0;
	for (Int kind = -1; kind < Aod_kindCount(); ++kind)
		cards += aodKindCount( kind, kinds, lane ) > 0 ? 1 : 0;
	const Int columns = aodKindColumns( body, cards );
	const Int cardW = (body.hi.x - body.lo.x - (columns - 1) * gap) / columns;
	const Int plain = TheAodDirector->getBuffs( wave, FALSE );
	Int shown = 0;
	for (Int kind = -1; kind < Aod_kindCount() && shown < columns * lines; ++kind)
	{
		const Int count = aodKindCount( kind, kinds, lane );
		if (count <= 0)
			continue;
		const Int x = body.lo.x + (shown % columns) * (cardW + gap);
		const Int y = top + (shown / columns) * (cardH + gap);
		const IRegion2D card = { { x, y }, { x + cardW, y + cardH } };
		aodKindCard( card, kind, count, wave, plain );
		++shown;
	}
	if (shown == 0)
	{
		sheetText( word( "GUI:TouchSheetClear" ), TOUCH_TEXT_BODY_DP, FALSE, body.lo.x, top + px( 4.0f ), ALIGN_START, ALIGN_START, UIStyle::MUTED );
		return top + px( 28.0f );
	}
	return top + ((shown + columns - 1) / columns) * (cardH + gap);
}

UnicodeString secondsText( UnsignedInt frames, UnsignedInt perSecond )
{
	return clockOf( (Int)((frames + perSecond - 1) / max( 1u, perSecond )) );
}

/// the waves: lives, wave, the next one's clock and the pay along the top; this lane's units left; the next wave's; every lane's count
void drawAodSheet( const IRegion2D &body )
{
	Player *local = ThePlayerList->getLocalPlayer();
	const Int lanes = TheAodDirector->getLaneCount();
	const Int lane = lanes > 0 ? max( 0, min( local->getMpStartIndex(), lanes - 1 ) ) : 0;
	const Int wave = TheAodDirector->getWave();
	const Int coming = TheAodDirector->getNextWave();
	const UnsignedInt frame = TheGameLogic->getFrame(), at = TheAodDirector->getNextWaveFrame();

	/* The page fills its body at every aspect (the owner, 2026-12-05: a 4:3 tablet showed 60% of it empty): the
		 lanes' strip stands on the body's foot, the tiles grow with the body's height and the kind cards share what
		 is between, from 62 dp up to 150 a line. */
	const Int bodyH = body.hi.y - body.lo.y;
	const Bool laneStrip = lanes > 1;
	const Int stripH = laneStrip ? px( 20.0f ) + px( 6.0f ) + px( 48.0f ) : 0;
	const Int gap = px( 8.0f ), tileH = max( px( 64.0f ), min( px( 130.0f ), bodyH / 4 ) );
	const Int yourLines = wave > 0 ? aodKindLines( body, NULL, lane, 2 ) : 0;
	const Int comingLines = coming > 0 ? aodKindLines( body, &TheAodDirector->getNextKinds(), lane, 2 ) : 0;
	const Int sections = (wave > 0 ? 1 : 0) + (coming > 0 ? 1 : 0);
	const Int lines = yourLines + comingLines;
	const Int cardRoom = bodyH - tileH - px( 12.0f ) - stripH - sections * (px( 26.0f ) + px( 4.0f )) - lines * gap;
	const Int cardH = lines > 0 ? max( px( 62.0f ), min( px( 150.0f ), cardRoom / lines ) ) : px( 62.0f );

	// the stat tiles
	const Int tileW = (body.hi.x - body.lo.x - 3 * gap) / 4;
	IRegion2D tile = { { body.lo.x, body.lo.y }, { body.lo.x + tileW, body.lo.y + tileH } };
	UnicodeString value;
	value.format( u"%d", TheAodDirector->getLives() );
	sheetStat( tile, word( "GUI:AodLives" ), value, TheAodDirector->getLives() <= 5 ? ALARM : UIStyle::INK, TheAodDirector->getLives() <= 5 ? ALARM : UIStyle::FRAME );
	tile.lo.x += tileW + gap; tile.hi.x += tileW + gap;
	value.format( u"%d", max( 0, wave ) );
	sheetStat( tile, word( "GUI:AodWave" ), value, Aod_isBossWave( wave ) ? ALARM : UIStyle::INK );
	tile.lo.x += tileW + gap; tile.hi.x += tileW + gap;
	value = at > frame ? secondsText( at - frame, LOGICFRAMES_PER_SECOND ) : UnicodeString( u"-" );
	sheetStat( tile, word( "GUI:TouchSheetNextWave" ), value, UIStyle::GOLD );
	tile.lo.x += tileW + gap; tile.hi.x = body.hi.x;
	const Int perPoint = AOD_KILL_PAY_PER_POINT * Aod_killPayPercent( lanes, TheAodDirector->getLevel() ) / 100;
	value.format( word( "GUI:TouchSheetPerPoint" ).str(), Aod_wavePay( max( 1, wave ), perPoint ) );
	sheetStat( tile, word( "GUI:TouchSheetKillPay" ), value, HEALTH_INK );

	// this lane now, then the next wave as drawn
	Int y = body.lo.y + tileH + px( 12.0f );
	if (wave > 0)
	{
		y = sheetSection( "GUI:TouchSheetYourLane", body, y );
		y = aodKindRow( body, y, wave, NULL, lane, 2, cardH ) + px( 4.0f );
	}
	if (coming > 0)
	{
		y = sheetSection( "GUI:TouchSheetComing", body, y );
		y = aodKindRow( body, y, coming, &TheAodDirector->getNextKinds(), lane, 2, cardH ) + px( 4.0f );
	}

	// every lane's units left, its seat's colour, on the body's foot
	if (laneStrip && max( y, body.hi.y - stripH ) + stripH <= body.hi.y)
	{
		y = sheetSection( "GUI:TouchSheetLanes", body, max( y, body.hi.y - stripH ) );
		const Int chipW = min( px( 320.0f ), (body.hi.x - body.lo.x - (lanes - 1) * gap) / lanes );
		for (Int l = 0; l < lanes; ++l)
		{
			Color seat = UIStyle::MUTED;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer( i );
				if (p != NULL && p->isPlayableSide() && !p->isPlayerObserver() && p->getMpStartIndex() == l)
					seat = p->getPlayerColor();
			}
			Int left = 0;
			for (Int kind = -1; kind < Aod_kindCount(); ++kind)
				left += TheAodDirector->countLeft( l, kind );
			const IRegion2D chip = { { body.lo.x + l * (chipW + gap), y }, { body.lo.x + l * (chipW + gap) + chipW, y + px( 44.0f ) } };
			sheetCard( chip, l == lane ? UIStyle::EDGE_LIT : UIStyle::FRAME );
			TheDisplay->drawFillRect( chip.lo.x, chip.lo.y, px( 6.0f ), chip.hi.y - chip.lo.y, seat );
			value.format( u"%d", left );
			sheetText( value, 20.0f, TRUE, chip.hi.x - px( 10.0f ), (chip.lo.y + chip.hi.y) / 2, ALIGN_END, ALIGN_MIDDLE, left > 0 ? UIStyle::INK : UIStyle::MUTED );
			value.format( u"%d", l + 1 );
			sheetText( value, TOUCH_TEXT_BODY_DP, TRUE, chip.lo.x + px( 14.0f ), (chip.lo.y + chip.hi.y) / 2, ALIGN_START, ALIGN_MIDDLE, UIStyle::MUTED );
		}
	}
}

/// the gate's bearing as a compass: a ring, north marked, the arrow from the middle towards the gate (0 north, clockwise in eighths)
void drawCompass( Int cx, Int cy, Int radius, Int step, Bool known )
{
	drawRing( cx, cy, radius, lineWidth(), UIStyle::FRAME );
	sheetText( UnicodeString( u"N" ), TOUCH_TEXT_SMALL_DP, TRUE, cx, cy - radius - px( 2.0f ), ALIGN_MIDDLE, ALIGN_END, UIStyle::MUTED );
	if (!known)
	{
		fillDisc( cx, cy, px( 4.0f ), UIStyle::MUTED );
		return;
	}
	const Real angle = step * PI / 4.0f;		// clockwise from up: x = sin, y = -cos
	const Real dx = sinf( angle ), dy = -cosf( angle );
	const Int tipX = cx + REAL_TO_INT( dx * radius * 0.85f ), tipY = cy + REAL_TO_INT( dy * radius * 0.85f );
	TheDisplay->drawLine( cx - REAL_TO_INT( dx * radius * 0.4f ), cy - REAL_TO_INT( dy * radius * 0.4f ), tipX, tipY, (Real)px( 4.0f ), ALARM );
	// the head: two short strokes back from the tip
	for (Int side = -1; side <= 1; side += 2)
	{
		const Real back = angle + PI + side * 0.5f;
		TheDisplay->drawLine( tipX, tipY, tipX + REAL_TO_INT( sinf( back ) * radius * 0.3f ), tipY - REAL_TO_INT( cosf( back ) * radius * 0.3f ), (Real)px( 4.0f ), ALARM );
	}
	fillDisc( cx, cy, px( 5.0f ), UIStyle::INK );
}

/// the night's clock: the phase and its time left large, the cycle's bar, the night and the time survived; the next wave with its gate's compass; the boss and the Blood Moon; every seat
void drawApocalypseSheet( const IRegion2D &body )
{
	MatchClockState s;
	MatchClock_gather( TheGameLogic->getFrame(), s );
	const UnsignedInt fps = max( 1u, s.framesPerSecond );
	const Int gap = px( 10.0f );
	const Int mid = body.lo.x + (body.hi.x - body.lo.x) * 55 / 100;
	static const char *const PHASE_KEYS[ MATCHCLOCK_PHASES ] = { "GUI:TouchPhaseDay", "GUI:TouchPhaseDusk", "GUI:TouchPhaseNight", "GUI:TouchPhaseDawn" };
	const Color phaseInk = s.phase == 2 ? (s.bloodMoon ? ALARM : GameMakeColor( 150, 170, 255, 255 )) : GOLD;

	/* The page fills its body at every aspect (the owner, 2026-12-05: 40 to 50% of it stood empty): the seats
		 stand on the body's foot, the two cards take the height over them, the survived tile a share of the left
		 one's, and the clocks and the compass grow with the cards. */
	const Bool seatStrip = s.seats > 0;
	const Int seatsH = seatStrip ? px( 26.0f ) + px( 48.0f ) : 0;
	const Int cardsBottom = max( body.lo.y + px( 224.0f ), body.hi.y - seatsH - (seatStrip ? px( 14.0f ) : 0) );
	const Int cardsH = cardsBottom - body.lo.y;
	const Int survivedH = max( px( 64.0f ), min( px( 110.0f ), cardsH * 3 / 10 ) );
	const Int phaseBottom = cardsBottom - gap - survivedH;
	const Real clockDp = min( 80.0f, max( 48.0f, (Real)REAL_TO_INT( (phaseBottom - body.lo.y) / dpPixels() * 0.32f ) ) );

	// the phase card, left
	const IRegion2D phase = { { body.lo.x, body.lo.y }, { mid - gap / 2, phaseBottom } };
	sheetCard( phase, s.bloodMoon ? ALARM : UIStyle::FRAME );
	const Int pad = px( 12.0f );
	UnicodeString text = UIStyle::capitals( word( PHASE_KEYS[ s.phase >= 0 && s.phase < MATCHCLOCK_PHASES ? s.phase : 0 ] ) );
	if (s.nightCount > 0)
	{
		UnicodeString number;
		number.format( u"  %d", s.nightCount );
		text.concat( number );
	}
	sheetText( text, 22.0f, TRUE, phase.lo.x + pad, phase.lo.y + pad, ALIGN_START, ALIGN_START, phaseInk );
	const UnsignedInt left = s.phaseFrames[ s.phase ] > s.intoPhase ? s.phaseFrames[ s.phase ] - s.intoPhase : 0;
	sheetText( secondsText( left, fps ), clockDp, TRUE, phase.lo.x + pad, phase.lo.y + px( 40.0f ), ALIGN_START, ALIGN_START, UIStyle::INK );
	// the cycle: each phase's share of the bar in its colour, the part gone by shaded, a mark at now
	if (s.hasCycle)
	{
		UnsignedInt cycle = 0;
		for (Int p = 0; p < MATCHCLOCK_PHASES; ++p)
			cycle += s.phaseFrames[ p ];
		const Int barX = phase.lo.x + pad, barW = phase.hi.x - phase.lo.x - 2 * pad, barY = phase.hi.y - pad - px( 12.0f ), barH = px( 12.0f );
		static const Color PHASE_INK[ MATCHCLOCK_PHASES ] =
		{
			GameMakeColor( 196, 160, 64, 255 ), GameMakeColor( 214, 120, 40, 255 ), GameMakeColor( 110, 18, 16, 255 ), GameMakeColor( 190, 150, 150, 255 )
		};
		Int x = barX;
		UnsignedInt before = 0;
		for (Int p = 0; p < MATCHCLOCK_PHASES && cycle > 0; ++p)
		{
			const Int w = (Int)((UnsignedInt64)s.phaseFrames[ p ] * barW / cycle);
			TheDisplay->drawFillRect( x, barY, w, barH, p == 2 && s.bloodMoon ? GameMakeColor( 170, 30, 24, 255 ) : PHASE_INK[ p ] );
			if (p < s.phase)
				before += s.phaseFrames[ p ];
			x += w;
		}
		const Int now = barX + (cycle > 0 ? (Int)((UnsignedInt64)(before + min( s.intoPhase, s.phaseFrames[ s.phase ] )) * barW / cycle) : 0);
		TheDisplay->drawFillRect( barX, barY, now - barX, barH, GameMakeColor( 0, 0, 0, 120 ) );
		TheDisplay->drawFillRect( now - px( 2.0f ), barY - px( 4.0f ), px( 4.0f ), barH + px( 8.0f ), UIStyle::INK );
	}
	// survived, under the phase card
	const IRegion2D survived = { { body.lo.x, phase.hi.y + gap }, { mid - gap / 2, cardsBottom } };
	sheetStat( survived, word( "GUI:TouchSheetSurvived" ), secondsText( s.matchFrames, fps ), UIStyle::INK );

	// the next wave, right: its number and clock, the gate's compass beside them, as tall as the left column
	const IRegion2D next = { { mid + gap / 2, body.lo.y }, { body.hi.x, cardsBottom } };
	sheetCard( next, s.bosses > 0 ? ALARM : UIStyle::FRAME );
	if (s.wave > 0)
	{
		sheetText( counted( "GUI:ApocalypseHudWave", s.wave ), 22.0f, TRUE, next.lo.x + pad, next.lo.y + pad, ALIGN_START, ALIGN_START, UIStyle::INK );
		sheetText( secondsText( s.waveFrames, fps ), clockDp, TRUE, next.lo.x + pad, next.lo.y + px( 40.0f ), ALIGN_START, ALIGN_START, GOLD );
	}
	// the compass in the card's right part, as large as it leaves room for the clock and the gate's line under it
	const Int compassRoom = min( (next.hi.x - next.lo.x) * 2 / 5, next.hi.y - next.lo.y - 2 * pad - px( 14.0f ) - px( 30.0f ) );
	const Int radius = max( px( 46.0f ), min( px( 110.0f ), compassRoom / 2 ) );
	const Int cx = next.hi.x - pad - radius;
	const Int cy = max( next.lo.y + pad + px( 14.0f ) + radius, (next.lo.y + next.hi.y) / 2 - px( 12.0f ) );
	drawCompass( cx, cy, radius, s.gateStep, s.gate >= 0 );
	text = s.gate >= 0 ? counted( "GUI:ApocalypseHudGate", s.gate + 1 ) : word( "GUI:TouchSheetNoGate" );
	if (s.moreGates > 0)
	{
		UnicodeString more;
		more.format( u" +%d", s.moreGates );
		text.concat( more );
	}
	sheetText( text, TOUCH_TEXT_BODY_DP, TRUE, next.hi.x - pad, cy + radius + px( 8.0f ), ALIGN_END, ALIGN_START, s.gate >= 0 ? GATE_INK : UIStyle::MUTED );
	// the boss and the Blood Moon: a word and one short line
	Int y = next.hi.y - pad;
	if (s.bloodMoon)
	{
		sheetText( word( "GUI:TouchSheetBloodLine" ), TOUCH_TEXT_BODY_DP, FALSE, next.lo.x + pad, y, ALIGN_START, ALIGN_END, ALARM );
		y -= px( 24.0f );
	}
	if (s.bosses > 0)
	{
		UnicodeString line;
		line.format( word( "GUI:TouchSheetBossLine" ).str(), s.bossName.isEmpty() ? word( "GUI:AodBoss" ).str() : s.bossName.str() );
		sheetText( line, TOUCH_TEXT_BODY_DP, TRUE, next.lo.x + pad, y, ALIGN_START, ALIGN_END, ALARM );
	}

	// every seat, along the foot: its colour, alive or fallen
	Int top = next.hi.y + px( 14.0f );
	if (seatStrip && top + seatsH <= body.hi.y)
	{
		top = sheetSection( "GUI:TouchSheetSeats", body, top );
		const Int chipW = min( px( 260.0f ), (body.hi.x - body.lo.x - (s.seats - 1) * gap) / s.seats );
		Int shown = 0;
		for (Int i = 0; i < ThePlayerList->getPlayerCount() && shown < s.seats; ++i)
		{
			Player *p = ThePlayerList->getNthPlayer( i );
			if (p == NULL || !p->isPlayableSide() || p->isPlayerObserver())
				continue;
			const Bool alive = s.seatAlive[ shown ];
			const IRegion2D chip = { { body.lo.x + shown * (chipW + gap), top }, { body.lo.x + shown * (chipW + gap) + chipW, top + px( 48.0f ) } };
			sheetCard( chip, alive ? UIStyle::FRAME : ALARM );
			TheDisplay->drawFillRect( chip.lo.x, chip.lo.y, px( 6.0f ), chip.hi.y - chip.lo.y, alive ? s.seatColor[ shown ] : UIStyle::MUTED );
			const UnicodeString name = UIStyle::fitName( p->getPlayerDisplayName(), TouchUI_font( TOUCH_TEXT_SMALL_DP, TRUE ), chipW - px( 20.0f ) );
			sheetText( name, TOUCH_TEXT_SMALL_DP, TRUE, chip.lo.x + px( 12.0f ), (chip.lo.y + chip.hi.y) / 2, ALIGN_START, ALIGN_MIDDLE, alive ? UIStyle::INK : UIStyle::MUTED );
			if (!alive)
				TheDisplay->drawLine( chip.lo.x + px( 10.0f ), (chip.lo.y + chip.hi.y) / 2, chip.hi.x - px( 8.0f ), (chip.lo.y + chip.hi.y) / 2, (Real)px( 2.0f ), ALARM );
			++shown;
		}
	}
}

/// the open mode window: the sheet's frame with BACK and its title, its page in the body
void drawModeSheet( void )
{
	theSheetStringsUsed = 0;
	const TouchBox::Sheet sheet = TouchBox::sheet( FALSE );
	static DisplayString *title = NULL;
	if (title == NULL)
		title = TheDisplayStringManager->newDisplayString();
	const Bool aod = modeWindow() == MODE_WINDOW_AOD;
	const UnicodeString text = UIStyle::capitals( word( aod ? "GUI:TouchWaves" : "GUI:Apocalypse" ) );
	if (title->getText().compare( text ) != 0)
		title->setText( text );
	TouchBox::drawSheet( sheet, title, isHeld( CONTROL_MODE_BACK ) ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, TRUE );
	if (aod)
		drawAodSheet( sheet.body );
	else
		drawApocalypseSheet( sheet.body );
}

}  // namespace

//-------------------------------------------------------------------------------------------------
const char *TouchControls_sideSuffix( const char *side )
{
	if (side == NULL)
		return "";
	if (strncmp( side, "China", 5 ) == 0)
		return "China";
	if (strncmp( side, "GLA", 3 ) == 0)
		return "Gla";
	if (strncmp( side, "America", 7 ) == 0)
		return "America";
	return "";
}

Int TouchControls_unitsForHold( UnsignedInt heldMs, Int cost, Int purse )
{
	Int units = max( 1, (Int)(heldMs / REPEAT_MS) );
	if (cost > 0)
		units = min( units, max( 1, purse / cost ) );
	return units;
}

UnicodeString TouchControls_withoutHotkey( const UnicodeString &label )
{
	UnicodeString name;
	for (const WideChar *c = label.str(); *c != 0; ++c)
		if (*c != u'&')
			name.concat( *c );
	return name;
}

IRegion2D TouchControls_focusArea( Int width, Int height )
{
	// put back what was laid out before: HudPhoneRibbonSlot asks this from inside the message rows' own layout
	const Int savedWidth = theLayoutWidth, savedHeight = theLayoutHeight;
	theLayoutWidth = width;
	theLayoutHeight = height;
	const IRegion2D box = focusArea();
	theLayoutWidth = savedWidth;
	theLayoutHeight = savedHeight;
	return box;
}

Int TouchControls_permanentRects( Int width, Int height, IRegion2D *rects, Int most )
{
	// a nameplate's half width at its widest: its word is fitted to the 72 dp key it hangs from.  Only Direct Strike's
	// shared keys wear one; the side's own keys show their glyph alone
	const Real NAMEPLATE_WIDEST_HALF = KEY_RADIUS;
	const Bool plates = laneMatch();
	theLayoutWidth = width;
	theLayoutHeight = height;
	Int count = 0;
	// the arc (ATEŞ and VAZGEÇ while aiming stand on the main key and DUR), TAKIM, the stick and the d-pad
	for (Int i = 0; i <= CONTROL_IDLE && count < most; ++i)
	{
		ICoord2D centre;
		Int radius;
		spotOf( (Control)i, centre, radius );
		IRegion2D &box = rects[ count++ ];
		const Bool plate = plates && i != CONTROL_MAIN && i != CONTROL_STICK && i != CONTROL_ALERT && i != CONTROL_IDLE;
		const Int half = plate ? max( radius, px( NAMEPLATE_WIDEST_HALF ) ) : radius;
		box.lo.x = centre.x - half;
		box.hi.x = centre.x + half;
		box.lo.y = centre.y - radius;
		box.hi.y = plate ? centre.y + px( NAMEPLATE_DROP + NAMEPLATE_HALF_HEIGHT ) : centre.y + radius;
	}
	// the plates and their keys, the mode's chip, Direct Strike's strip and a fan's title plate
	const IRegion2D title = titleSlot();
	const IRegion2D boxes[] = { topLeftPlate(), moneyPlate(), chatKey(), tabKeyBeside( TRUE ), tabKeyBeside( FALSE ),
		playerTabKeyBeside( TRUE ), playerTabKeyBeside( FALSE ),
		pointsKey(), pointsPlate(), modeChipBox(), topRightPlate(), optionsBox(), chipBox(), laneInfoBox(), title, zoomTrack(), turnTrack() };
	for (Int i = 0; i < (Int)(sizeof( boxes ) / sizeof( boxes[ 0 ] )) && count < most; ++i)
		rects[ count++ ] = boxes[ i ];
	theLayoutWidth = theLayoutHeight = 0;
	return count;
}

Int TouchControls_keySpots( ICoord2D *centres, Int *radii, Int most )
{
	Int count = 0;
	for (; count <= CONTROL_IDLE && count < most; ++count)
		spotOf( (Control)count, centres[ count ], radii[ count ] );
	return count;
}

Int TouchControls_fanItems( ICoord2D *centres, Int most, Int level )
{
	if (!fanShown() || level < 0 || level > 1)
		return 0;
	const FanView view = viewFan();
	Int count = 0;
	for (; count < view.ring[ level ].count && count < most; ++count)
		centres[ count ] = view.ring[ level ].centre[ count ];
	return count;
}

Bool TouchControls_fanPrice( IRegion2D *litTag, IRegion2D *title, IRegion2D *money, Bool *shortOfIt, Int *cost )
{
	*money = moneyPlate();
	litTag->lo.x = litTag->lo.y = litTag->hi.x = litTag->hi.y = 0;
	*title = *litTag;
	*shortOfIt = FALSE;
	*cost = 0;
	if (!fanShown() && !aiming())
		return FALSE;
	if (theLitTagShown)
	{
		*litTag = theLitTagBox;
		*shortOfIt = theLitShort;
		*cost = theLitCost;
	}
	if (theTitleShown)
		*title = theTitleBox;
	return TRUE;
}

UnicodeString TouchControls_fitFanTitle( const UnicodeString &name, const UnicodeString &price, Int widest, Int language,
	Int (*measure)( const UnicodeString &text, void *context ), void *context )
{
	if (price.isEmpty())
		return UIStyle::abbreviate( name, UnicodeString::TheEmptyString, widest, language, measure, context );
	UnicodeString tail = priceJoiner();
	tail.concat( price );
	const Int room = widest - measure( tail, context );
	if (room > 0)
	{
		UnicodeString title = UIStyle::abbreviate( name, UnicodeString::TheEmptyString, room, language, measure, context );
		// a name cut to one or two letters ("CO…", "S…" in a 4:3 tablet's slot) says nothing the item's own
		// tag does not; the price goes alone then
		Int letters = 0;
		for (Int i = 0; i < title.getLength(); ++i)
		{
			const WideChar c = title.getCharAt( i );
			letters += c != u' ' && c != u'.' && c != (WideChar)0x2026 ? 1 : 0;
		}
		if (letters >= 3 && measure( title, context ) <= room)
		{
			title.concat( tail );
			return title;
		}
	}
	return price;
}

Int TouchControls_nameplateOver( void )
{
	return theNameplateOver;
}

Int TouchControls_pointsBadge( IRegion2D *key, IRegion2D *badge )
{
	*key = pointsKey();
	*badge = thePointsBadge;
	return thePointsBadgeCount;
}

void TouchControls_drawnStates( AsciiString *actFace, AsciiString *cross, Int *chipMore, Real *powersCharge, Int *powersReady,
	Bool *litCategory )
{
	*actFace = theActFaceShown;
	*cross = theCrossShown;
	*chipMore = theChipMore;
	*powersReady = 0;
	*powersCharge = TheGameLogic != NULL && TheGameLogic->isInGame() && TheControlBar != NULL ? powersCharged( *powersReady ) : -1.0f;
	*litCategory = theLitCategoryShown;
}

UnicodeString TouchControls_contextPlate( void )
{
	return theContextPlateSlot >= 0 ? UnicodeString( theFittedPlates[ theContextPlateSlot ].fitted.c_str() ) : UnicodeString();
}

UnsignedInt TouchControls_aimTarget( Bool *contextLit, UnsignedInt *exact )
{
	*contextLit = FALSE;
	*exact = 0;
	if (!controlsLive())
		return 0;
	const ContextLook look = contextLook();
	const Target picked = targetUnderCrosshair();
	*exact = picked.obj != NULL ? (UnsignedInt)picked.obj->getID() : 0;
	*contextLit = look.usable;
	return look.target.obj != NULL ? (UnsignedInt)look.target.obj->getID() : 0;
}

Bool TouchControls_enabled( void )
{
	return TheGlobalData != NULL && TheGlobalData->m_touchControls && TheGlobalData->m_touchLayout != TOUCH_LAYOUT_PC;
}

/* The PC layout (TOUCH_LAYOUT_PC): the phone UI with the desktop's bar.  None of the keys above; the
	 first finger is the mouse as it is, and a second one on the map makes the same pan and pinch. */
static Bool pcLayout( void )
{
	return TheGlobalData != NULL && TheGlobalData->m_touchControls && TheGlobalData->m_touchLayout == TOUCH_LAYOUT_PC;
}

static Bool pcLayoutLive( void )
{
	return pcLayout() && TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
		&& TheTacticalView != NULL && TheInGameUI != NULL && TheInGameUI->getInputEnabled();
}

static const HudLayoutRects *phoneBarHud( HudLayoutRects &hud );

/// the selection holds something of yours that can shoot, which FORCE is for
static Bool selectionCanForce( void )
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || !TheInGameUI->areSelectedObjectsControllable())
		return FALSE;
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
		if ((*it)->getObject() != NULL && (*it)->getObject()->isAbleToAttack())
			return TRUE;
	return FALSE;
}

/* The PC layout's FORCE and ROUTE (HudLayoutRects::phoneOrderKeys), one finger's Ctrl and Alt.  FORCE arms force
	 fire for the next tap as the desktop's attack key does (MSG_META_TOGGLE_FORCEATTACK, spent by the tap's order);
	 ROUTE holds waypoint mode until it is tapped again, so every order goes on the end of the units' list.  Each
	 shows for a selection it serves, and while it is on, so it can always be put off.  The C look's keys of ours
	 follow them: the scope opening the big map, the alert, the powers key folding the tray, BUILD, the strip's
	 page key, ADD (Shift) and CAM, and the squad tabs down the left edge; and while the big map is open, the whole
	 screen is its key. */
enum
{
	PC_KEY_FORCE, PC_KEY_ROUTE,
	PC_KEY_SCOPE = HUD_PHONE_ORDER_KEYS, PC_KEY_ALERT, PC_KEY_POWERS, PC_KEY_BUILD, PC_KEY_PAGE, PC_KEY_RELEASE, PC_KEY_SHIFT,
	PC_KEY_CAM, PC_KEY_BIG_MAP,
	PC_KEY_SQUAD,		///< the first squad tab, HUD_PHONE_SQUAD_TABS of them
	PC_KEY_COUNT = PC_KEY_SQUAD + HUD_PHONE_SQUAD_TABS
};
enum { SQUAD_TAB_NONE = -1, SQUAD_TAB_PLUS = -2, SQUAD_TAB_MORE = -3 };
static Int theSquadFirst = 0;		///< the first live squad the tabs show when there are more than tabs
static Bool pcOrderKeyShown( Int key );
const Real SQUAD_GLASS_MIDDLE_DP = 26.0f;	///< the number glass's middle on a tab (4 + 44 / 2)
const Real SQUAD_PLATE_MIDDLE_DP = 57.0f;	///< the count plate's middle (50.5 to 63.5)
const Int SQUAD_COUNT_MOST = 99;			///< two figures fit the plate

/// the squad each tab stands for: the teams with someone alive in the number keys' order, then a PLUS tab making
/// the selection the first free team; SQUAD_TAB_NONE past them.  More than the rail holds: the last tab turns the
/// rest over (SQUAD_TAB_MORE), theSquadFirst the first shown
static void pcSquadTabs( Int *squads, Int *hidden = NULL )
{
	// FIRE and PATH stand in the strip's keys, so the rail keeps every tab whatever is selected
	HudLayoutRects hud;
	const Int tabCount = phoneBarHud( hud ) == NULL ? 0 : hud.squadTabCount;
	for (Int tab = 0; tab < HUD_PHONE_SQUAD_TABS; ++tab)
		squads[ tab ] = SQUAD_TAB_NONE;
	Int live[ NUM_HOTKEY_SQUADS + 1 ];
	Int liveCount = 0;
	for (Int place = 0; place < NUM_HOTKEY_SQUADS; ++place)
		if (lookAtTeam( teamAt( place ) ).count > 0)
			live[ liveCount++ ] = teamAt( place );
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected != NULL && !selected->empty() && TheInGameUI->areSelectedObjectsControllable() && firstFreeTeam() >= 0)
		live[ liveCount++ ] = SQUAD_TAB_PLUS;
	const Bool turns = liveCount > tabCount && tabCount > 1;
	const Int room = turns ? tabCount - 1 : tabCount;
	if (!turns || theSquadFirst >= liveCount)
		theSquadFirst = 0;
	Int shown = 0;
	for (; shown < room && theSquadFirst + shown < liveCount; ++shown)
		squads[ shown ] = live[ theSquadFirst + shown ];
	if (hidden != NULL)
		*hidden = turns ? liveCount - shown : 0;
	if (turns)
		squads[ shown ] = SQUAD_TAB_MORE;
}

/// a strip key of ours (the page key, RELEASE), from the bar's last strip: FALSE while the strip has none
static Bool pcStripKey( Int kind, IRegion2D *box )
{
	const PhoneStripState &state = ControlBar_phoneStrip();
	for (Int i = 0; state.shown && i < state.strip.count; ++i)
		if (state.items[ i ].kind == kind)
		{
			*box = state.strip.items[ i ];
			return TRUE;
		}
	return FALSE;
}

/// a key of ours' box on this bar: FALSE when it has none here
static Bool pcKeyBox( const HudLayoutRects &hud, Int key, IRegion2D *box )
{
	switch (key)
	{
		case PC_KEY_FORCE: return pcStripKey( PHONE_ITEM_FORCE, box );
		case PC_KEY_ROUTE: return pcStripKey( PHONE_ITEM_ROUTE, box );
		case PC_KEY_SCOPE: *box = hud.scopeButton; return TRUE;
		case PC_KEY_ALERT: *box = hud.alertButton; return TRUE;
		case PC_KEY_POWERS: *box = hud.powersButton; return TRUE;
		case PC_KEY_BUILD: *box = hud.buildButton; return TRUE;
		case PC_KEY_PAGE: return pcStripKey( PHONE_ITEM_PAGE, box );
		case PC_KEY_RELEASE: return pcStripKey( PHONE_ITEM_RELEASE, box );
		case PC_KEY_SHIFT: *box = hud.shiftButton; return TRUE;
		case PC_KEY_CAM: *box = hud.camButton; return TRUE;
		case PC_KEY_BIG_MAP: *box = boxAt( 0.0f, 0.0f, screenWidthDp() + 1.0f, screenHeightDp() + 1.0f ); return TRUE;
		default:
			if (key - PC_KEY_SQUAD >= hud.squadTabCount)
				return FALSE;
			*box = hud.squadTabs[ key - PC_KEY_SQUAD ];
			return TRUE;
	}
}

static Bool pcOrderKeyShown( Int key )
{
	if (!pcLayoutLive() || laneMatch() || watching())
		return FALSE;
	// the quit menu, the general's page, the Tab screen, a mode's window or a message box over the match:
	// the keys would paint over it and take its taps (the overlay draws after the windows, and this
	// translator runs before theirs).  controlsLive's own tests: it reads the Android layout's switch, off here
	if (TheInGameUI->isQuitMenuVisible() || TheControlBar == NULL || TheControlBar->isPurchaseScienceVisible()
			|| Diplomacy_isShown() || modeWindowShown() || TheWindowManager->winGetModalWindow() != NULL)
	{
		// the big map closes under it, so it does not pop back when it goes
		theBigMapOpen = FALSE;
		return FALSE;
	}
	// the big map stands over everything, alone
	if (theBigMapOpen)
		return key == PC_KEY_BIG_MAP;
	switch (key)
	{
		case PC_KEY_FORCE: return TheInGameUI->isForceAttackArmed() || selectionCanForce();
		case PC_KEY_ROUTE: return TheInGameUI->isInWaypointMode() || selectionMoves();
		case PC_KEY_BIG_MAP: return FALSE;
		case PC_KEY_SCOPE: case PC_KEY_ALERT: case PC_KEY_POWERS: case PC_KEY_BUILD: case PC_KEY_PAGE: case PC_KEY_RELEASE:
		case PC_KEY_SHIFT: case PC_KEY_CAM:
			return TRUE;
		default:
		{
			Int squads[ HUD_PHONE_SQUAD_TABS ];
			pcSquadTabs( squads );
			return squads[ key - PC_KEY_SQUAD ] != SQUAD_TAB_NONE;
		}
	}
}

static Bool pcOrderKeyOn( Int key )
{
	return key == PC_KEY_FORCE ? TheInGameUI->isForceAttackArmed() : TheInGameUI->isInWaypointMode();
}

/// the shown order key under a pixel, -1 for none
static Int pcOrderKeyAt( Int x, Int y )
{
	HudLayoutRects hud;
	if (!pcLayoutLive() || phoneBarHud( hud ) == NULL)
		return -1;
	for (Int key = 0; key < PC_KEY_COUNT; ++key)
	{
		IRegion2D box;
		if (pcKeyBox( hud, key, &box ) && inside( box, x, y ) && pcOrderKeyShown( key ))
			return key;
	}
	return -1;
}

/// the builders of yours, for BUILD
static void collectBuilder( Object *obj, void *userData )
{
	if (obj->isKindOf( KINDOF_DOZER ) && !obj->isEffectivelyDead() && obj->getDrawable() != NULL && obj->getContainedBy() == NULL)
		((DrawableList *)userData)->push_back( obj->getDrawable() );
}

/// BUILD: a builder selected, so the strip shows what it puts up; again, the next one
static void selectNextBuilder( void )
{
	DrawableList builders;
	ThePlayerList->getLocalPlayer()->iterateObjects( collectBuilder, &builders );
	if (builders.empty())
		return;
	Drawable *now = TheInGameUI->getSelectCount() == 1 ? TheInGameUI->getFirstSelectedDrawable() : NULL;
	DrawableList::const_iterator it = std::find( builders.begin(), builders.end(), now );
	Drawable *next = it == builders.end() || ++it == builders.end() ? builders.front() : *it;
	DrawableList chosen;
	chosen.push_back( next );
	selectOnly( chosen );
}

/* ADD, the desktop's Shift for one finger.  A tap arms it for the next action: a tap or a box adds to the
	 selection, a build key queues five, a structure lays a row.  A second tap within SHIFT_LOCK_MS locks it on
	 until a third; a tap on a lit key puts it off.  Shift is the keyboard's own state (Keyboard::setTouchShift)
	 and the add to the selection the Shift key's prefer selection mode, so everything reads it as the desktop
	 does.  An armed ADD lets go the client frame after the next lift anywhere else, once the selection
	 translator has had it; a structure on the cursor keeps it for the tap that sets the structure down. */
const UnsignedInt SHIFT_LOCK_MS = 400;
static Int theShiftLatch = TOUCH_SHIFT_OFF;
static UnsignedInt theShiftArmedMs = 0;
static UnsignedInt theShiftDropFrame = 0;		///< the client frame an armed ADD lets go on, 0 for none due
static Bool theShiftPlacingAtLift = FALSE;	///< a structure was on the cursor at that lift: the lift set it down

static void setShiftLatch( Int latch )
{
	theShiftLatch = latch;
	theShiftDropFrame = 0;
	theShiftPlacingAtLift = FALSE;
	TheKeyboard->setTouchShift( latch != TOUCH_SHIFT_OFF );
	TheInGameUI->setPreferSelectionMode( latch != TOUCH_SHIFT_OFF );
}

static void tapShiftKey( void )
{
	const UnsignedInt now = Clock_Milliseconds();
	if (theShiftLatch == TOUCH_SHIFT_OFF)
	{
		setShiftLatch( TOUCH_SHIFT_ARMED );
		theShiftArmedMs = now;
	}
	else if (theShiftLatch == TOUCH_SHIFT_ARMED && now - theShiftArmedMs <= SHIFT_LOCK_MS)
		setShiftLatch( TOUCH_SHIFT_LOCKED );
	else
		setShiftLatch( TOUCH_SHIFT_OFF );
}

/// once a frame tick: ADD off with the selection gone, the mode cleared (a lost focus) or its action spent
static void followShiftLatch( void )
{
	if (theShiftLatch == TOUCH_SHIFT_OFF)
		return;
	if (!pcLayoutLive() || !TheInGameUI->isInPreferSelectionMode() || TheInGameUI->getSelectCount() == 0)
	{
		setShiftLatch( TOUCH_SHIFT_OFF );
		return;
	}
	if (theShiftLatch != TOUCH_SHIFT_ARMED || theShiftDropFrame == 0 || TheGameClient->getFrame() < theShiftDropFrame)
		return;
	// the lift that picked a structure keeps ADD for the tap that sets it down; the tap that set one down (the
	// queue's Shift keeps the next one on the cursor) spends it
	if (TheInGameUI->getPendingPlaceType() != NULL && !theShiftPlacingAtLift)
		theShiftDropFrame = 0;
	else
		setShiftLatch( TOUCH_SHIFT_OFF );
}

Int TouchControls_shiftLatch( void )
{
	return theShiftLatch;
}

/* CAM, the camera's spring in the right pod (Android's ZOOM and TURN sliders in one key).  The push is the
	 finger's way from where it went down over CAM_TRAVEL_DP, the key's middle to the screen's top, so a full push
	 in is in reach of a key that stands at the top; the axis the push first takes past
	 the dead middle is the one it drives until the lift: up zooms in and down out, across turns, each at a rate
	 in proportion to the push (the sliders' own rates).  Two taps put the default zoom and heading back. */
const Real CAM_TRAVEL_DP = 32.0f;
enum { CAM_AXIS_NONE, CAM_AXIS_ZOOM, CAM_AXIS_TURN };
struct CamHold { Bool held; ICoord2D from; ICoord2D at; Int axis; UnsignedInt since; UnsignedInt tick; };
static CamHold theCam = { FALSE, { 0, 0 }, { 0, 0 }, CAM_AXIS_NONE, 0, 0 };
static UnsignedInt theCamTapAt = 0;

/// the push across (turn right) and up (zoom in), -1 to 1 each
static void camPushes( Real *across, Real *up )
{
	const Real travel = (Real)max( 1, px( CAM_TRAVEL_DP ) );
	*across = max( -1.0f, min( 1.0f, (theCam.at.x - theCam.from.x) / travel ) );
	*up = max( -1.0f, min( 1.0f, (theCam.from.y - theCam.at.y) / travel ) );
}

Bool TouchControls_camPush( Real *push, Int *axis )
{
	*push = 0.0f;
	*axis = theCam.axis;
	if (!theCam.held)
		return FALSE;
	Real across, up;
	camPushes( &across, &up );
	*push = theCam.axis == CAM_AXIS_TURN ? across : theCam.axis == CAM_AXIS_ZOOM ? up : 0.0f;
	return TRUE;
}

static void holdCam( const ICoord2D &at )
{
	theCam.held = TRUE;
	theCam.from = theCam.at = at;
	theCam.axis = CAM_AXIS_NONE;
	theCam.since = theCam.tick = Clock_Milliseconds();
}

/// once a frame tick while CAM is held: the axis taken, then the camera moved for the time since the last
static void followCam( void )
{
	if (!theCam.held)
		return;
	Real across, up;
	camPushes( &across, &up );
	if (theCam.axis == CAM_AXIS_NONE && max( fabsf( across ), fabsf( up ) ) > SLIDER_DEAD)
		theCam.axis = fabsf( up ) >= fabsf( across ) ? CAM_AXIS_ZOOM : CAM_AXIS_TURN;
	const UnsignedInt now = Clock_Milliseconds();
	const Real seconds = min( 100u, now - theCam.tick ) / 1000.0f;
	theCam.tick = now;
	const Real push = theCam.axis == CAM_AXIS_ZOOM ? up : across;
	const Real beyond = fabsf( push ) - SLIDER_DEAD;
	if (theCam.axis == CAM_AXIS_NONE || beyond <= 0.0f)
		return;
	const Real rate = (push < 0.0f ? -1.0f : 1.0f) * beyond / (1.0f - SLIDER_DEAD);
	if (theCam.axis == CAM_AXIS_ZOOM)
		TheTacticalView->zoomIn( rate * ZOOM_STEPS_PER_SECOND * seconds );
	else
		TheTacticalView->setAngle( TheTacticalView->getAngle() + rate * TURN_RADIANS_PER_SECOND * seconds );
}

/// CAM let go: a short still press is a tap, and a second tap soon after the first puts the default view back
static void liftCam( void )
{
	if (!theCam.held)
		return;
	theCam.held = FALSE;
	const UnsignedInt now = Clock_Milliseconds();
	const Bool tap = theCam.axis == CAM_AXIS_NONE && now - theCam.since <= SLIDER_TAP_MS;
	theCam.axis = CAM_AXIS_NONE;
	if (!tap)
		return;
	if (theCamTapAt != 0 && now - theCamTapAt <= SLIDER_AGAIN_MS)
	{
		TheTacticalView->setZoomToStart( FALSE );		// the height the match opened at
		TheTacticalView->setAngleAndPitchToDefault();
		theCamTapAt = 0;
		return;
	}
	theCamTapAt = now;
}

/// while CAM is held, its dial hangs under it (hud_touch_pc.py's cam_dial): a puck at the well's middle that runs
/// with the push along the axis taken, up the well for in and across it for the turn
const Real CAM_DIAL_DP = 96.0f;
const Real CAM_DIAL_GAP_DP = 0.0f;		///< the dial hangs flush from the pod's foot, its top edge square
const Real CAM_PUCK_DP = 28.0f;
const Real CAM_PUCK_RUN_DP = 30.0f;		///< the puck's middle from the well's at a full push
static void drawCamDial( const HudLayoutRects &hud )
{
	Real push = 0.0f;
	Int axis = CAM_AXIS_NONE;
	if (!TouchControls_camPush( &push, &axis ))
		return;
	const Int middleX = (hud.camButton.lo.x + hud.camButton.hi.x) / 2;
	const Int dialTop = hud.phoneGeneralPlate.hi.y + px( CAM_DIAL_GAP_DP );
	ControlBar_drawTouchPiece( "CamDial", middleX - px( CAM_DIAL_DP / 2.0f ), dialTop );
	const Int run = REAL_TO_INT( push * px( CAM_PUCK_RUN_DP ) );
	const Int puckX = middleX + (axis == CAM_AXIS_TURN ? run : 0);
	const Int puckY = dialTop + px( CAM_DIAL_DP / 2.0f ) - (axis == CAM_AXIS_ZOOM ? run : 0);
	ControlBar_drawTouchPiece( axis == CAM_AXIS_NONE ? "CamPuck" : "CamPuckL", puckX - px( CAM_PUCK_DP / 2.0f ), puckY - px( CAM_PUCK_DP / 2.0f ) );
}

/// a key of ours tapped at (x, y): the desktop's own messages and the bar's own switches
static void pressPcOrderKey( Int key, Int x, Int y )
{
	switch (key)
	{
		case PC_KEY_SHIFT:		// dark with nothing selected: nothing to add to
			if (TheInGameUI->getSelectCount() > 0)
				tapShiftKey();
			return;
		case PC_KEY_CAM: return;		// liftCam's
		case PC_KEY_FORCE: TheMessageStream->appendMessage( GameMessage::MSG_META_TOGGLE_FORCEATTACK ); return;
		case PC_KEY_ROUTE:
			TheMessageStream->appendMessage( TheInGameUI->isInWaypointMode() ? GameMessage::MSG_META_END_WAYPOINTS : GameMessage::MSG_META_BEGIN_WAYPOINTS );
			return;
		case PC_KEY_SCOPE: theBigMapOpen = TRUE; return;
		case PC_KEY_ALERT: TheMessageStream->appendMessage( GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT ); return;
		case PC_KEY_POWERS: TheControlBar->togglePhonePowers(); return;
		case PC_KEY_BUILD: selectNextBuilder(); return;
		case PC_KEY_PAGE: TheControlBar->turnPhoneStripPage(); return;
		case PC_KEY_RELEASE: TheInGameUI->deselectAllDrawables(); return;
		case PC_KEY_BIG_MAP:
		{
			// on the map the camera goes there, off it the dark; either way the map closes
			const ICoord2D at = { x, y };
			if (inside( bigMapBox(), x, y ))
				lookAtMinimap( bigMapBox(), at, TRUE );
			theBigMapOpen = FALSE;
			return;
		}
		default:
		{
			Int squads[ HUD_PHONE_SQUAD_TABS ];
			pcSquadTabs( squads );
			const Int squad = squads[ key - PC_KEY_SQUAD ];
			if (squad == SQUAD_TAB_MORE)
				theSquadFirst += key - PC_KEY_SQUAD;		// the next tabs' worth; pcSquadTabs wraps it
			else if (squad == SQUAD_TAB_PLUS)
				makeTeam();
			else if (squad >= 0)
				pickTeam( squad, theLitTeam == squad );		// a second tap on the lit team takes the camera there
			return;
		}
	}
}

/// the squad tabs down the left edge on their rail, the lit one raised, each with its number and its count
static void drawPcSquads( const HudLayoutRects &hud )
{
	Int squads[ HUD_PHONE_SQUAD_TABS ];
	Int hidden = 0;
	pcSquadTabs( squads, &hidden );
	Int shown = 0;
	while (shown < hud.squadTabCount && squads[ shown ] != SQUAD_TAB_NONE)
		++shown;
	if (shown == 0 || !pcOrderKeyShown( PC_KEY_SQUAD ))
		return;
	const Int railX = hud.squadRail.lo.x;
	const Int firstTab = hud.squadTabs[ 0 ].lo.y, pitch = hud.squadTabCount > 1 ? hud.squadTabs[ 1 ].lo.y - firstTab : px( 64.0f );
	ControlBar_drawTouchPiece( "SquadRailT", railX, hud.squadRail.lo.y );
	for (Int tab = 0; tab < shown; ++tab)
		ControlBar_drawTouchPiece( "SquadRailC", railX, firstTab + tab * pitch );
	ControlBar_drawTouchPiece( "SquadRailB", railX, firstTab + shown * pitch );
	for (Int tab = 0; tab < shown; ++tab)
	{
		const IRegion2D &box = hud.squadTabs[ tab ];
		const Int squad = squads[ tab ];
		// the make-a-squad tab: an empty dashed slot with the number the selection would take, dim
		if (squad == SQUAD_TAB_PLUS)
		{
			ControlBar_drawTouchPiece( "SquadPlus", box.lo.x, box.lo.y );
			UnicodeString next;
			next.format( u"%d", firstFreeTeam() );
			drawText( TEXT_SQUAD_TAB + tab, next, 26.0f, box.lo.x + px( SQUAD_GLASS_MIDDLE_DP ), (box.lo.y + box.hi.y) / 2, ALIGN_MIDDLE,
								ALIGN_MIDDLE, GameMakeColor( 150, 150, 150, 200 ) );
			continue;
		}
		// the number large in the tab's glass, the count in its plate (hud_touch_pc.py's squad_tab); the turning tab
		// an empty socket with the squads it hides
		const Bool more = squad == SQUAD_TAB_MORE;
		ControlBar_drawTouchPiece( more ? "SquadE" : squad == theLitTeam ? "SquadL" : "Squad", box.lo.x, box.lo.y );
		UnicodeString number, count;
		if (more)
			number.format( u"+%d", hidden );
		else
		{
			number.format( u"%d", squad );
			count.format( u"%d", MIN( lookAtTeam( squad ).count, SQUAD_COUNT_MOST ) );
		}
		const Int middle = (box.lo.y + box.hi.y) / 2;
		drawText( TEXT_SQUAD_TAB + tab, number, more ? 20.0f : 26.0f, box.lo.x + px( SQUAD_GLASS_MIDDLE_DP ), middle, ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
		if (!more)
			drawText( TEXT_SQUAD_TAB + HUD_PHONE_SQUAD_TABS + tab, count, 13.0f, box.lo.x + px( SQUAD_PLATE_MIDDLE_DP ), middle, ALIGN_MIDDLE, ALIGN_MIDDLE, WHITE );
	}
}

/// FIRE and PATH: drawn by the bar as two of the strip's keys (W3DControlBar's drawPhoneStrip), their boxes the
/// strip's last; a key the strip has no slot for yet answers an empty box
Int TouchControls_pcOrderKeys( IRegion2D *keys, Bool *shown, Bool *on )
{
	HudLayoutRects hud;
	const Bool bar = TheControlBar != NULL && phoneBarHud( hud ) != NULL;
	Int count = 0;
	for (Int key = 0; key < HUD_PHONE_ORDER_KEYS; ++key)
	{
		keys[ key ] = IRegion2D();
		if (bar)
			pcKeyBox( hud, key, &keys[ key ] );
		shown[ key ] = bar && pcOrderKeyShown( key );
		on[ key ] = TheInGameUI != NULL && pcOrderKeyOn( key );
		count += shown[ key ] ? 1 : 0;
	}
	return count;
}

void TouchControls_pcDrillKeys( IRegion2D *boxes )
{
	for (Int i = 0; i < TOUCH_PC_DRILL_KEYS; ++i)
		boxes[ i ] = IRegion2D();
	HudLayoutRects hud;
	if (TheControlBar == NULL || phoneBarHud( hud ) == NULL)
		return;
	boxes[ TOUCH_PC_DRILL_CAM ] = hud.camButton;
	pcKeyBox( hud, PC_KEY_SHIFT, &boxes[ TOUCH_PC_DRILL_ADD ] );
	boxes[ TOUCH_PC_DRILL_VEHICLES ] = hud.selectKeys[ 2 ];		// Army, Infantry, Vehicle, Aircraft
	const PhoneStripState &state = ControlBar_phoneStrip();
	if (state.shown && state.strip.split > 0)
		boxes[ TOUCH_PC_DRILL_CHIP ] = state.strip.items[ 0 ];
}

/* The mouse's press on the map in the PC layout, the whole game under one finger: a tap is a left click,
	 a drag the box, and held still TOUCH_LONG_PRESS_MS the finger becomes the right button there (the
	 window system does the same over its windows).  Lifted where it was held it is the right click, the
	 order, sent as it lifts (clickOwed); drawn away first it pans, the ground it went down on kept under the
	 finger as the two finger gesture keeps it (panning).  Only a drag the right button draws a line with (the
	 desktop's Shift move line) holds the real right button down from the hold on. */
struct PcPress
{
	Bool down; Bool moved; Bool taken; Bool rightHeld; ICoord2D at; UnsignedInt since; UnsignedInt rightTime;
	Bool clickOwed; Bool panning; Bool panGroundFound; Coord3D panGround; Coord3D panCamera; ICoord2D panAt;
};
static PcPress thePcPress = { FALSE, FALSE, FALSE, FALSE, { 0, 0 }, 0, 0, FALSE, FALSE, FALSE, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0 } };
static Int thePcOrderKey = -1;		///< the order key a finger went down on, -1 for none

static void appendPcRightButton( GameMessage::Type type, const ICoord2D &at, UnsignedInt time )
{
	GameMessage *msg = TheMessageStream->appendMessage( type );
	msg->appendPixelArgument( at );
	msg->appendIntegerArgument( 0 );
	msg->appendIntegerArgument( time );
}

static void pcLongPress( void )
{
	if (!thePcPress.down || thePcPress.moved || thePcPress.taken || theGestureOn
			|| Clock_Milliseconds() - thePcPress.since < TOUCH_LONG_PRESS_MS)
		return;
	thePcPress.taken = TRUE;
	forgetMousePress();
	thePcPress.rightTime = TheMouse->getMouseStatus()->time;
	if (TheInGameUI->isOrderDragButton( TRUE ) && TheInGameUI->wantsDragLine())
	{
		thePcPress.rightHeld = TRUE;
		appendPcRightButton( GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN, thePcPress.at, thePcPress.rightTime );
		return;
	}
	thePcPress.clickOwed = TRUE;
	TheTacticalView->getPosition( &thePcPress.panCamera );
	thePcPress.panGroundFound = TheTacticalView->screenToTerrain( &thePcPress.at, &thePcPress.panGround );
}

/// the held finger's pan: the camera slid so the ground the press went down on is under the finger again, scaled
/// by the Map Drag Speed option from where the pan began (followGesture's rule, one finger)
static void followPcPan( void )
{
	if (!thePcPress.panning || !thePcPress.panGroundFound)
		return;
	Coord3D ground;
	if (!TheTacticalView->screenToTerrain( &thePcPress.panAt, &ground ))
		return;
	Coord3D position;
	TheTacticalView->getPosition( &position );
	const Real PERCENT = 100.0f;
	const Real speed = TheGlobalData->m_touchDragSpeed / PERCENT;
	position.x = thePcPress.panCamera.x + (position.x + thePcPress.panGround.x - ground.x - thePcPress.panCamera.x) * speed;
	position.y = thePcPress.panCamera.y + (position.y + thePcPress.panGround.y - ground.y - thePcPress.panCamera.y) * speed;
	TheTacticalView->lookAt( &position );
}

/// a held still finger lifted: the right click it owes, at the press's own place and time
static void payPcClick( void )
{
	if (!thePcPress.clickOwed)
		return;
	thePcPress.clickOwed = FALSE;
	appendPcRightButton( GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN, thePcPress.at, thePcPress.rightTime );
	appendPcRightButton( GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP, thePcPress.at, thePcPress.rightTime );
}

/// the held right button let go: at the press's own time when the finger stayed put, so it is a click
static void pcRightLift( const ICoord2D &at )
{
	if (!thePcPress.rightHeld)
		return;
	thePcPress.rightHeld = FALSE;
	const UnsignedInt time = thePcPress.moved ? TheMouse->getMouseStatus()->time : thePcPress.rightTime;
	appendPcRightButton( GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP, thePcPress.moved ? at : thePcPress.at, time );
}

/// the PC layout's share of the translator: the gesture, the long press, and nothing of the keys
static GameMessageDisposition pcTranslate( const GameMessage *msg )
{
	switch (msg->getType())
	{
		case GameMessage::MSG_FRAME_TICK:
			if (pcLayoutLive())
			{
				if (theGestureOn)
				{
					// a second finger makes the pan and pinch: the held right button lets go, as a drag, and a held
					// finger's click or pan is the gesture's now
					thePcPress.moved = TRUE;
					thePcPress.clickOwed = thePcPress.panning = FALSE;
					pcRightLift( thePcPress.at );
					followGesture();
				}
				pcLongPress();
				followPcPan();		// the camera drawn since the last move settles the ground under the finger
				followCam();
			}
			followShiftLatch();
			return KEEP_MESSAGE;

		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			pcRightLift( at );		// a lift that never came lets the right button go first
			theCam.held = FALSE;		// and CAM's, so its dial never stays up
			theCam.axis = CAM_AXIS_NONE;
			thePcPress.down = FALSE;
			thePcPress.clickOwed = thePcPress.panning = FALSE;
			if (GeneralsExpPoints_touchBack( at.x, at.y, TRUE ))
				return DESTROY_MESSAGE;
			// a key of ours: the key's, never the map's, acting as the finger lifts on it; CAM from the press on
			thePcOrderKey = pcOrderKeyAt( at.x, at.y );
			if (thePcOrderKey == PC_KEY_CAM)
				holdCam( at );
			if (thePcOrderKey >= 0)
				return DESTROY_MESSAGE;
			if (!pcLayoutLive() || TheWindowManager->getWindowUnderCursor( at.x, at.y ) != NULL)
				return KEEP_MESSAGE;
			thePcPress.down = TRUE;
			thePcPress.moved = thePcPress.taken = FALSE;
			thePcPress.at = at;
			thePcPress.since = Clock_Milliseconds();
			TouchControls_pointerDown( TOUCH_POINTER_MOUSE, at.x, at.y );
			return KEEP_MESSAGE;		// the press is the map's until a second finger makes it a gesture
		}

		case GameMessage::MSG_RAW_MOUSE_POSITION:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			if (thePcOrderKey >= 0)
			{
				if (thePcOrderKey == PC_KEY_CAM)
					theCam.at = at;
				return msg->getType() == GameMessage::MSG_RAW_MOUSE_LEFT_DRAG ? DESTROY_MESSAGE : KEEP_MESSAGE;
			}
			if (thePcPress.down && (abs( at.x - thePcPress.at.x ) > TouchUI_tapSlop() || abs( at.y - thePcPress.at.y ) > TouchUI_tapSlop()))
				thePcPress.moved = TRUE;
			// the held finger drawn away: no click, the pan
			if (thePcPress.clickOwed && thePcPress.moved)
			{
				thePcPress.clickOwed = FALSE;
				thePcPress.panning = TRUE;
			}
			// the camera follows once a frame on the tick: screenToTerrain reads the last drawn camera, so a
			// second step before the next draw would add the same slide again and run away
			if (thePcPress.panning)
				thePcPress.panAt = at;
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL || thePcPress.taken;
			TouchControls_pointerMove( TOUCH_POINTER_MOUSE, at.x, at.y );
			// the held right button's pan follows the pointer's position, never the left button's drag
			const Bool rightPan = thePcPress.rightHeld && msg->getType() == GameMessage::MSG_RAW_MOUSE_POSITION;
			return held && !rightPan ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			if (GeneralsExpPoints_touchBack( at.x, at.y, FALSE ))
				return DESTROY_MESSAGE;
			// any lift but on ADD or CAM spends an armed ADD, the frame after this one's translators had it
			const Int pressed = thePcOrderKey;
			if (theShiftLatch == TOUCH_SHIFT_ARMED && pressed != PC_KEY_SHIFT && pressed != PC_KEY_CAM)
			{
				theShiftDropFrame = TheGameClient->getFrame() + 1;
				theShiftPlacingAtLift = TheInGameUI->getPendingPlaceType() != NULL;
			}
			if (pressed >= 0)
			{
				thePcOrderKey = -1;
				if (pressed == PC_KEY_CAM)
				{
					theCam.at = at;
					liftCam();
				}
				else if (pcOrderKeyAt( at.x, at.y ) == pressed)
					pressPcOrderKey( pressed, at.x, at.y );
				return DESTROY_MESSAGE;
			}
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL || (thePcPress.down && thePcPress.taken);
			pcRightLift( at );
			payPcClick();
			thePcPress.panning = FALSE;
			thePcPress.down = FALSE;
			TouchControls_pointerUp( TOUCH_POINTER_MOUSE, at.x, at.y );
			return held ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
			// Escape (the phone's back) closes the big map, its key up eaten too
			if (msg->getArgument( 0 )->integer != KEY_ESC || !(theBigMapOpen || theBigMapEscape))
				return KEEP_MESSAGE;
			theBigMapEscape = msg->getType() == GameMessage::MSG_RAW_KEY_DOWN;
			theBigMapOpen = FALSE;
			return DESTROY_MESSAGE;

		default:
			return KEEP_MESSAGE;
	}
}

Bool TouchControls_pointerDown( Int64 id, Int x, Int y )
{
	// the PC layout: a finger on the map is only ever half a gesture
	if (pcLayout())
	{
		if (!pcLayoutLive() || grabOf( id ) != NULL || theGrabCount >= MAX_GRABS
				|| TheWindowManager->getWindowUnderCursor( x, y ) != NULL || pcOrderKeyAt( x, y ) >= 0)
			return FALSE;
		addMapFinger( id, x, y );
		return grabOf( id ) != NULL;
	}
	if (!controlsLive() || grabOf( id ) != NULL || theGrabCount >= MAX_GRABS)
		return FALSE;
	// the open chat line takes its own fingers, the soft keyboard's field and its clear key
	if (IsInGameChatActive() && inside( chatBar(), x, y ))
		return FALSE;
	if (theFan.sticky)
	{
		// a tap on a key the fan dims closes the fan and nothing more
		const Bool dimmed = dimmedUnderFan( controlAt( x, y ) );
		if (tapOpenFan( x, y ) || dimmed)
		{
			addGrab( id, CONTROL_PLATE, x, y );		// its lift is the fan's too, not the map's
			return TRUE;
		}
	}
	const Control control = controlAt( x, y );
	if (dimmedUnderFan( control ))
	{
		addGrab( id, CONTROL_PLATE, x, y );		// a held fan's dimmed keys take no finger
		return TRUE;
	}
	const Bool footKey = control < ARC_KEYS || control == CONTROL_STICK || leftKey( control )
		|| control == CONTROL_ZOOM || control == CONTROL_TURN;
	if (footKey && control != CONTROL_NONE && TheDeviceInsets().keyboardTop >= 0)
		return FALSE;		// not drawn while the soft keyboard is up
	if (control == CONTROL_NONE)
	{
		// on the map, not on the interface: the start of a gesture, and the mouse's own press until one starts
		if (TheWindowManager->getWindowUnderCursor( x, y ) == NULL)
			addMapFinger( id, x, y );
		return grabOf( id ) != NULL;
	}
	if ((control == CONTROL_STICK && theStickHeld) || (control == CONTROL_SELECT && theSelectHeld))
		return FALSE;
	if ((control == CONTROL_ZOOM || control == CONTROL_TURN) && grabOn( control ) != NULL)
		return FALSE;
	// AIM: of the arc only ATEŞ and VAZGEÇ are there, each acting as it goes down
	if (aiming() && control < ARC_KEYS)
	{
		if (control == CONTROL_MAIN || control == CONTROL_STOP)
		{
			addGrab( id, control, x, y );
			queueOrder( control, 0.0f, FALSE );
		}
		return TRUE;
	}
	// a ghost up: a press on a hidden arc key is nothing, never the map's click that would place it
	if (placeHides( control ))
		return TRUE;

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
			thePainted.clear();
			break;
		case CONTROL_ZOOM:
		case CONTROL_TURN:
		{
			// the second of two quick taps resets the axis
			UnsignedInt &tapAt = theSliderTapAt[ sliderIndex( control ) ];
			if (tapAt != 0 && Clock_Milliseconds() - tapAt <= SLIDER_AGAIN_MS)
			{
				resetSlider( control );
				tapAt = 0;
			}
			break;
		}
		case CONTROL_BIG_MAP:
		{
			const ICoord2D at = { x, y };
			lookAtMinimap( bigMapBox(), at, TRUE );
			break;
		}
		case CONTROL_CLOSE:
			theBigMapOpen = FALSE;
			break;
		case CONTROL_MODE_CHIP:
			closeFan();
			theModeWindowOpen = TRUE;
			break;
		case CONTROL_MODE_BACK:
			theModeWindowOpen = FALSE;
			break;
		case CONTROL_MINIMAP:
		case CONTROL_ALERT:
		case CONTROL_PLATE:
			break;		// they act as they lift, or never
		default:
			if (control == CONTROL_MAIN && placing())
				break;		// YERLEŞTİR: a drag turns the ghost, the lift places it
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
		if (abs( x - grab->from.x ) > TouchUI_tapSlop() || abs( y - grab->from.y ) > TouchUI_tapSlop())
			grab->moved = TRUE;		// a push, not a tap
	}
	else if (grab->control == CONTROL_BIG_MAP && controlsLive())
	{
		const ICoord2D at = { x, y };
		lookAtMinimap( bigMapBox(), at, TRUE );
	}
	else if (grab->control == CONTROL_MAIN && TheDisplay != NULL && placing())
	{
		// on YERLEŞTİR a drag turns the ghost to face the way the finger went, as the desktop's drag
		// does; letting go puts it down facing that way
		const Real dx = (Real)(x - grab->from.x), dy = (Real)(y - grab->from.y);
		const Real slop = TURN_SLOP_DP * dpPixels();
		if (dx * dx + dy * dy > slop * slop)
			grab->moved = TRUE;
		if (grab->moved)
		{
			const ICoord2D finger = { x, y };
			TheInGameUI->setPlacementAngle( TheInGameUI->computePlacementAngle( &grab->from, &finger ) );
		}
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
		{
			theStickHeld = FALSE;
			/* two quick taps near its middle open the big map, the minimap's job without the regrip to the top
				 left; on the lift, so the second finger is never the open map's CLOSE */
			const ICoord2D centre = keyCentre( CONTROL_STICK );
			const Real dx = (Real)(grab->from.x - centre.x), dy = (Real)(grab->from.y - centre.y);
			const Real reach = STICK_TAP_DP * dpPixels();
			const Bool tap = !grab->moved && now - grab->since < SELECT_TAP_MS && dx * dx + dy * dy <= reach * reach;
			if (tap && theStickTapAt != 0 && now - theStickTapAt <= MINIMAP_AGAIN_MS && controlsLive() && !laneMatch())
			{
				theBigMapOpen = TRUE;
				theStickTapAt = 0;
			}
			else
				theStickTapAt = tap ? now : 0;
			break;
		}
		case CONTROL_SELECT:
			if (theSelectHeld)
			{
				theSelectHeld = FALSE;
				if (TheDisplay != NULL)
				{
					const UnsignedInt held = now - theSelectSince;
					const Bool tap = held < SELECT_TAP_MS;
					// a tap let go this soon after the last one widens what that one took; the first still picks at once
					if (!tap)
						theSelectTapStep = 0;
					else if (theSelectTapStep > 0 && theSelectTapStep < 3 && now - theSelectTapAt <= SELECT_MATCHING_AGAIN_MS)
						++theSelectTapStep;
					else
						theSelectTapStep = 1;
					theSelectTapAt = tap ? now : 0;
					queueOrder( CONTROL_SELECT, selectRadius( held ), tap, NULL, FALSE, max( 1, theSelectTapStep ) );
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
		case CONTROL_ALERT:
			// a tap: the last alarm; held as long as the minimap's hold, the base
			if (controlsLive())
				queueOrder( CONTROL_ALERT, 0.0f, now - grab->since < MINIMAP_HOLD_MS );
			break;
		case CONTROL_MAIN:
			/* YERLEŞTİR lifted: the building goes down at once, turned or not (owner, 2026-12-05: a turn
				 used to keep its heading and wait for a second tap).  The heading is the one the drag left on
				 the ghost; PlaceEventTranslator keeps it (getPlacementDrag reads no drag under touch). */
			if (controlsLive() && placing())
			{
				if (grab->moved && TheDisplay != NULL)
				{
					const ICoord2D finger = { x, y };
					TheInGameUI->setPlacementAngle( TheInGameUI->computePlacementAngle( &grab->from, &finger ) );
				}
				queueOrder( CONTROL_MAIN, 0.0f, TRUE );
			}
			break;
		case CONTROL_ZOOM:
		case CONTROL_TURN:
		{
			// a short touch that hardly moved is a tap: two of them reset the axis
			const Real dx = (Real)(x - grab->from.x), dy = (Real)(y - grab->from.y);
			const Real slop = SLIDER_TAP_DP * dpPixels();
			if (now - grab->since <= SLIDER_TAP_MS && dx * dx + dy * dy <= slop * slop)
				theSliderTapAt[ sliderIndex( grab->control ) ] = now;
			break;
		}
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

Bool TouchControls_openColumns( Int *left, Int *right )
{
	if (!TouchControls_enabled() || TheDisplay == NULL)
		return FALSE;
	ICoord2D centre;
	Int radius;
	*left = zoomTrack().hi.x;		// the stick and ZOOM standing on its right
	spotOf( CONTROL_MAIN, centre, radius );
	*right = centre.x - radius;
	for (Int i = 0; i < ARC_KEYS; ++i)
	{
		if (i == CONTROL_MAIN || keyHidden( (Control)i ))
			continue;
		spotOf( (Control)i, centre, radius );
		*right = min( *right, centre.x - radius );
	}
	return *right > *left;
}

/* The PC layout's bar on a phone (HudLayoutForPhone) while the message rows are laid out for it, else NULL:
	 the rows then go under the money's glass, centred and clear of the bar's top keys, MESSAGE_ROWS of them. */
static const HudLayoutRects *thePhoneHud = NULL;
static Bool thePhoneClockLaidOut = FALSE;		///< TouchControls_phoneMessageRows' word that Apocalypse's clock is up

/// Apocalypse's clock on the PC layout's bar (HudPhoneRibbonSlot), which the message rows keep clear of; FALSE without it
static Bool phoneClockPlate( IRegion2D &plate )
{
	const Bool shown = thePhoneClockLaidOut || ( MatchClock_wanted() && !watching() );
	return thePhoneHud != NULL && shown && HudPhoneRibbonSlot( *thePhoneHud, &plate );
}

/// the PC layout's bar as it stands now, in `hud`; NULL while the match is not on that bar
static const HudLayoutRects *phoneBarHud( HudLayoutRects &hud )
{
	if (TheControlBar == NULL || !TheControlBar->isPhoneLayout())
		return NULL;
	TheControlBar->getHudLayoutRects( &hud );
	return hud.phone ? &hud : NULL;
}

/* The span of rows y0 to y1 centred on `middle` inside left to right, `clear` off every box beside it,
	 narrowed to the same width each side; FALSE when a box stands across the middle there or the span is
	 under MESSAGE_LEAST */
static Bool spanBetween( const IRegion2D *boxes, Int count, Int y0, Int y1, Int middle, Int clear, Int &left, Int &right )
{
	for (Int i = 0; i < count; ++i)
	{
		const IRegion2D &box = boxes[ i ];
		if (box.hi.y <= y0 || box.lo.y >= y1)
			continue;
		if (box.lo.x < middle && box.hi.x > middle)
			return FALSE;
		if (box.hi.x <= middle)
			left = max( left, box.hi.x + clear );
		else
			right = min( right, box.lo.x - clear );
	}
	const Int half = min( middle - left, right - middle );
	left = middle - half;
	right = middle + half;
	return 2 * half >= px( MESSAGE_LEAST );
}

/* The message band's top: under the plates across the top (the money, the points, the top right plate,
	 Direct Strike's strip, the mode's chip), not under the minimap's plate and the key row beside it, which
	 stand at the band's left side instead */
static Int messageTop( void )
{
	if (thePhoneHud != NULL)
	{
		// under the superweapon clocks when they hang from the keel (HudPhoneClockLayout)
		IRegion2D clock[ HUD_PHONE_CLOCK_CELLS ], window[ HUD_PHONE_CLOCK_CELLS ], label[ HUD_PHONE_CLOCK_CELLS ];
		const Int clocks = TheInGameUI != NULL ? TheInGameUI->superweaponCellsShown() : 0;
		Int foot = HudPhoneClockLayout( *thePhoneHud, powerless(), clocks, clock, window, label ) > 0 ? clock[ 0 ].hi.y
			: thePhoneHud->phoneTopMoney.hi.y;
		// and under Apocalypse's clock where it hangs in the ribbon beside the keel, taller than the keel
		IRegion2D plate;
		if( phoneClockPlate( plate ) && plate.lo.y < thePhoneHud->phoneTopMoney.hi.y )
			foot = max( foot, plate.hi.y );
		return foot + px( MESSAGE_CLEAR );
	}
	const Bool live = matchShown();
	Int foot = topRightPlate().hi.y;
	if (live && laneMatch())
		foot = max( foot, laneInfoBox().hi.y );
	else
	{
		if (!watching() && !pointsBelow())
			foot = max( foot, max( moneyPlate().hi.y, pointsPlate().hi.y ) );
		if (live && modeWindow() != MODE_WINDOW_NONE)
			foot = max( foot, modeChipBox().hi.y );
	}
	return foot + px( MESSAGE_CLEAR );
}

/// the lowest pixel a message row reaches: the focus area's top or MESSAGE_LEAST_ROWS rows down, whichever is
/// lower, and over the open chat line where that stands higher; on the PC layout's bar MESSAGE_ROWS rows down
Int messageFoot( void )
{
	const Int top = messageTop();
	if (thePhoneHud != NULL)
		return min( top + MESSAGE_ROWS * px( MESSAGE_PITCH ), thePhoneHud->play.hi.y - px( MESSAGE_CLEAR ) );
	Int foot = max( focusArea().lo.y, top + MESSAGE_LEAST_ROWS * px( MESSAGE_PITCH ) );
	if (matchShown() && IsInGameChatActive())
	{
		const IRegion2D bar = chatBar();
		if (bar.lo.y > top && bar.lo.y - px( MESSAGE_GAP ) < foot)
			foot = bar.lo.y - px( MESSAGE_GAP );
	}
	return foot;
}

/* The free span of the rows y0 to y1 centred on the screen, between the safe edges, the top plates, their
	 keys and the arc keys' reach, MESSAGE_CLEAR off each; FALSE when something stands across the middle there
	 or the span is under MESSAGE_LEAST */
Bool messageSpan( Int y0, Int y1, Int &left, Int &right )
{
	const Bool live = matchShown();
	const Bool watcher = watching();
	const Bool lane = live && laneMatch();
	const Int clear = px( MESSAGE_CLEAR );
	left = px( SAFE_SIDE + leftShift() );
	right = screenPixelsWide() - px( SAFE_SIDE + rightShift() );
	const Int middle = screenPixelsWide() / 2;
	IRegion2D boxes[ 8 + HUD_PHONE_SELECT_KEYS + HUD_PHONE_ORDER_KEYS + HUD_PHONE_SQUAD_TABS ];
	Int count = 0;
	if (thePhoneHud != NULL)
	{
		// the PC layout's ribbon: the two pods in the top corners with the keel between, and the type row on
		// the tower; the pods stand on the safe area's edges, so the rows keep between them
		const HudLayoutRects &hud = *thePhoneHud;
		left = hud.phoneMenuPlate.lo.x;
		right = max( hud.phoneGeneralPlate.hi.x, hud.workerButton.hi.x );
		boxes[ count++ ] = hud.phoneMenuPlate;
		boxes[ count++ ] = hud.phoneGeneralPlate;
		boxes[ count++ ] = hud.shiftButton;
		boxes[ count++ ] = hud.workerButton;
		boxes[ count++ ] = hud.phoneTopMoney;
		// the squad tabs too, whether a team stands on them or not
		for (Int i = 0; i < hud.squadTabCount; ++i)
			boxes[ count++ ] = hud.squadTabs[ i ];
		for (Int i = 0; i < HUD_PHONE_SELECT_KEYS; ++i)
			boxes[ count++ ] = hud.selectKeys[ i ];
		// FORCE and ROUTE kept clear whether they show or not, so the rows never hop with the selection
		for (Int i = 0; i < HUD_PHONE_ORDER_KEYS; ++i)
			boxes[ count++ ] = hud.phoneOrderKeys[ i ];
		// Apocalypse's clock, in the ribbon or (16:9 with chat) hung from the left pod beside the squads
		IRegion2D plate;
		if (phoneClockPlate( plate ))
			boxes[ count++ ] = plate;
		return spanBetween( boxes, count, y0, y1, middle, clear, left, right );
	}
	// SOHBET's place is kept clear whether or not this match has it, so the rows never hop
	boxes[ count++ ] = chatKey();
	boxes[ count++ ] = optionsBox();
	if (lane)
		boxes[ count++ ] = laneInfoBox();
	else
	{
		boxes[ count++ ] = topLeftPlate();
		// the Communicator is only asked in a match: outside one (the tests) it waits on a chat that is not there
		boxes[ count++ ] = watcher ? tabKey() : live ? playerTabKey() : playerTabKeyBeside( TRUE );
		boxes[ count++ ] = topRightPlate();
		if (!watcher)
		{
			boxes[ count++ ] = moneyPlate();
			boxes[ count++ ] = pointsPlate();
			boxes[ count++ ] = pointsKey();
		}
		if (live && modeWindow() != MODE_WINDOW_NONE)
			boxes[ count++ ] = modeChipBox();
	}
	// a pixel more off the arc: its reach is rounded to the pixel, its keys' edges are not
	right = min( right, px( arcLeftDp( y0 / dpPixels(), y1 / dpPixels() ) ) - clear - 1 );
	return spanBetween( boxes, count, y0, y1, middle, clear, left, right );
}

/// the message rows, top to bottom from under the top plates, each as wide as messageSpan leaves it; how many
Int messageRows( IRegion2D *rows, Int most )
{
	const Int height = px( MESSAGE_ROW ), pitch = px( MESSAGE_PITCH ), step = max( 1, px( 1.0f ) );
	const Int foot = messageFoot();
	Int count = 0;
	for (Int y = messageTop(); y + height <= foot && count < most; )
	{
		Int left = 0, right = 0;
		if (!messageSpan( y, y + height, left, right ))
		{
			y += step;
			continue;
		}
		IRegion2D &row = rows[ count++ ];
		row.lo.x = left;
		row.hi.x = right;
		row.lo.y = y;
		row.hi.y = y + height;
		y += pitch;
	}
	return count;
}

Int TouchControls_messageRows( Int width, Int height, IRegion2D *rows, Int most )
{
	theLayoutWidth = width;
	theLayoutHeight = height;
	const Int count = messageRows( rows, most );
	theLayoutWidth = theLayoutHeight = 0;
	return count;
}

Int TouchControls_phoneMessageRows( Int width, Int height, const HudLayoutRects &hud, IRegion2D *rows, Int most, Bool matchClock )
{
	theLayoutWidth = width;
	theLayoutHeight = height;
	thePhoneHud = &hud;
	thePhoneClockLaidOut = matchClock;
	const Int count = messageRows( rows, most );
	thePhoneClockLaidOut = FALSE;
	thePhoneHud = NULL;
	theLayoutWidth = theLayoutHeight = 0;
	return count;
}

Bool TouchControls_drawsMessages( void )
{
	HudLayoutRects hud;
	return TouchControls_enabled() || phoneBarHud( hud ) != NULL;
}

Int TouchControls_messageFoot( void )
{
	HudLayoutRects hud;
	thePhoneHud = TouchControls_enabled() ? NULL : phoneBarHud( hud );
	const Int foot = messageFoot();
	thePhoneHud = NULL;
	return foot;
}

/// a chat line's "[name] words" apart, its leading tags ("[ADMIN] [name]") joined into the name; FALSE, with
/// the whole line as the words, for a line that names nobody
Bool TouchControls_splitChatLine( const UnicodeString &line, UnicodeString &name, UnicodeString &words )
{
	const Int length = line.getLength();
	Int at = 0;
	name.clear();
	while (at < length && line.getCharAt( at ) == u'[')
	{
		Int close = at + 1;
		while (close < length && line.getCharAt( close ) != u']')
			++close;
		if (close >= length)
			break;
		if (!name.isEmpty())
			name.concat( u' ' );
		for (Int i = at + 1; i < close; ++i)
			name.concat( line.getCharAt( i ) );
		at = close + 1;
		while (at < length && line.getCharAt( at ) == u' ')
			++at;
	}
	words.clear();
	if (name.isEmpty())
		at = 0;
	for (Int i = at; i < length; ++i)
		words.concat( line.getCharAt( i ) );
	return !name.isEmpty();
}

static Int messageWidth( const UnicodeString &text )
{
	return text.isEmpty() ? 0 : textOf( TEXT_MESSAGE_MEASURE, text, KEY_LABEL_DP )->getWidth( -1 );
}

static Int measureMessage( const UnicodeString &text, void * )
{
	return messageWidth( text );
}

/* One message laid on rows from first: its plate, the speaker's name fitted to a third of the row in his
	 colour, then his words in white, run on to the next row where they do not fit and cut with an ellipsis
	 where two rows still do not hold them (or one, when last is the only row left and cut is set).  Draws
	 when draw is set; the rows it takes, 0 when it needs a second row that is not there and may not be cut. */
static Int layMessage( const UnicodeString &line, Color colour, const IRegion2D *rows, Int first, Int last, Bool cut, Bool draw )
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents( colour, &r, &g, &b, &a );
	GameFont *font = textOf( TEXT_MESSAGE_MEASURE, line, KEY_LABEL_DP )->getFont();
	const Int pad = px( MESSAGE_PAD );
	UnicodeString name, words;
	const Bool named = TouchControls_splitChatLine( line, name, words );

	// the run on needs the narrower of its two rows for both
	const Bool second = first + 1 <= last;
	const Int wide = rows[ first ].hi.x - rows[ first ].lo.x;
	const Int pairWide = second ? min( wide, rows[ first + 1 ].hi.x - rows[ first + 1 ].lo.x ) : wide;
	UnicodeString shownName = named ? UIStyle::fitName( name, font, REAL_TO_INT( (wide - 2 * pad) * MESSAGE_NAME_SHARE ) ) : UnicodeString();
	Int nameRoom = named ? messageWidth( shownName ) + px( MESSAGE_NAME_GAP ) : 0;
	Int inner = wide - 2 * pad;
	UnicodeString head = words, tail;
	Int taken = 1;
	if (messageWidth( words ) > inner - nameRoom)
	{
		if (second)
		{
			inner = pairWide - 2 * pad;
			if (named)
			{
				shownName = UIStyle::fitName( name, font, REAL_TO_INT( inner * MESSAGE_NAME_SHARE ) );
				nameRoom = messageWidth( shownName ) + px( MESSAGE_NAME_GAP );
			}
			std::vector< UnicodeString > broken;
			UIStyle::wrapLines( words, max( inner - nameRoom, 1 ), measureMessage, NULL, broken );
			const Int headLength = broken.empty() ? 0 : broken[ 0 ].getLength();
			head = broken.empty() ? words : broken[ 0 ];
			Int at = headLength;
			while (at < words.getLength() && words.getCharAt( at ) == u' ')
				++at;
			for (Int i = at; i < words.getLength(); ++i)
				tail.concat( words.getCharAt( i ) );
			taken = tail.isEmpty() ? 1 : 2;
		}
		else if (!cut)
			return 0;
	}
	if (!draw)
		return taken;

	// the plate: hugging a one-row line round the screen's middle, the pair's full width for a run on
	const Int headWidth = messageWidth( UIStyle::fitName( head, font, max( inner - nameRoom, 1 ) ) );
	const Int middle = (rows[ first ].lo.x + rows[ first ].hi.x) / 2;
	const Int used = taken == 2 ? inner : nameRoom + headWidth;
	IRegion2D plate;
	plate.lo.x = middle - used / 2 - pad;
	plate.hi.x = middle + (used + 1) / 2 + pad;
	plate.lo.y = rows[ first ].lo.y;
	plate.hi.y = rows[ first + taken - 1 ].hi.y;
	fillBox( plate, GameMakeColor( 6, 12, 18, MESSAGE_PLATE_ALPHA * a / 255 ) );
	outlineBox( plate, lineWidth(), GameMakeColor( 70, 90, 110, 160 * a / 255 ) );

	const Color white = GameMakeColor( 255, 255, 255, a ), shadow = GameMakeColor( 0, 0, 0, a );
	const Int x = plate.lo.x + pad;
	for (Int row = 0; row < taken; ++row)
	{
		const IRegion2D &band = rows[ first + row ];
		Int at = x;
		if (row == 0 && named)
		{
			DisplayString *speaker = textOf( TEXT_MESSAGE_NAME + first, shownName, KEY_LABEL_DP );
			Int width = 0, high = 0;
			speaker->getSize( &width, &high );
			speaker->draw( at, (band.lo.y + band.hi.y - high) / 2, UIStyle::withAlpha( UIStyle::readable( colour ), a ), shadow );
			at += nameRoom;
		}
		const UnicodeString &said = row == 0 ? head : tail;
		// fitted to the row's room, as it was laid out: the plate hugs the measured words, and fitting to the
		// plate's own edge cut a line that just fit by its last letters
		DisplayString *text = textOf( TEXT_MESSAGE + first + row, UIStyle::fitName( said, font, max( x + inner - at, 1 ) ), KEY_LABEL_DP );
		Int width = 0, high = 0;
		text->getSize( &width, &high );
		text->draw( at, (band.lo.y + band.hi.y - high) / 2, white, shadow );
	}
	return taken;
}

/// the newest lines (lines[ 0 ] the newest) that fit the rows with every run on whole, the oldest of them on top
void TouchControls_drawMessages( const UnicodeString *lines, const Color *colours, Int count )
{
	if (theBigMapOpen)
		return;
	IRegion2D rows[ MESSAGE_ROWS ];
	HudLayoutRects hud;
	thePhoneHud = TouchControls_enabled() ? NULL : phoneBarHud( hud );
	const Int rowCount = messageRows( rows, MESSAGE_ROWS );
	thePhoneHud = NULL;
	if (rowCount == 0)
		return;
	Int shown = min( count, rowCount );
	for (; shown > 1; --shown)
	{
		Int row = 0, line = shown - 1;
		for (; line >= 0 && row < rowCount; --line)
		{
			const Int taken = layMessage( lines[ line ], colours[ line ], rows, row, rowCount - 1, line == 0, FALSE );
			if (taken == 0)
				break;
			row += taken;
		}
		if (line < 0)
			break;
	}
	Int row = 0;
	for (Int line = shown - 1; line >= 0 && row < rowCount; --line)
		row += max( 1, layMessage( lines[ line ], colours[ line ], rows, row, rowCount - 1, TRUE, TRUE ) );
}

Int TouchControls_topTrayRight( void )
{
	return topRightClusterLeft() - px( TRAY_GAP );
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
	Real response = TouchControls_stickResponse( length );
	if (response <= 0.0f)
	{
		push.x = push.y = 0.0f;
		return push;
	}
	// friction: a fine push slows further over a target, so the crosshair stays on it; a full one never does
	if (response < AIM_FRICTION_BELOW && aimLocked())
		response *= AIM_FRICTION;
	push.x *= response / length;
	push.y *= response / length;
	return push;
}

Real TouchControls_stickResponse( Real push )
{
	if (push <= STICK_DEAD)
		return 0.0f;
	// past the dead zone the push starts again from nothing and ends at the rim, curved so a wobbling
	// thumb near the centre moves the camera slowly enough to aim
	const Real t = min( 1.0f, (push - STICK_DEAD) / (1.0f - STICK_DEAD) );
	return powf( t, STICK_CURVE );
}

void TouchControls_draw( void )
{
	++theDrawPass;		// BAĞLAM's aim is found again, once for this pass
	theLitTagShown = theTitleShown = theLitShort = FALSE;
	theLitCost = 0;
	theActFaceShown = "";		// set again by drawActKey when the side's act key draws this pass
	noticeNewMatch();
	if (matchShown())
	{
		noticeSide();
		// the science screen and the chat line at thumb sizes, inside the safe area
		const Real dp = dpPixels();
		const IRegion2D area = boxAt( SAFE_SIDE + leftShift(), 8.0f + topShift(),
			screenWidthDp() - SAFE_SIDE - rightShift(), screenHeightDp() - SAFE_FOOT - footShift() );
		GeneralsExpPoints_touchLayout( area, dp );
		if (IsInGameChatActive())
			InGameChat_touchLayout( chatBar(), dp );
	}
	else if (TheControlBar != NULL && TheControlBar->isPhoneLayout())
		GeneralsExpPoints_touchLayout( IRegion2D(), dpPixels() );	// the page fills the screen; it reads no area
	if (pcLayoutLive())
	{
		noticeSide();		// FIRE and PATH wear the side's keys
		HudLayoutRects hud;
		if (pcOrderKeyShown( PC_KEY_BIG_MAP ))
		{
			drawBigMap( ThePlayerList->getLocalPlayer() );
			return;
		}
		if (phoneBarHud( hud ) != NULL)
		{
			ControlBar_drawPhoneStripRims();
			drawPcSquads( hud );
			drawCamDial( hud );
		}
	}
	if (!controlsLive())
		return;
	keepDesktopBarAway();
	// the focus area's outline, for the layout's proof stills only: ZH_TOUCH_FOCUS=1 in the environment
	static const Bool focusShown = getenv( "ZH_TOUCH_FOCUS" ) != NULL && getenv( "ZH_TOUCH_FOCUS" )[ 0 ] == '1';
	if (focusShown)
		outlineBox( focusArea(), max( 2.0f, dpPixels() ), CYAN );

	// the soft keyboard covers the foot: the keys under it go until it is put away
	const Bool keyboard = TheDeviceInsets().keyboardTop >= 0;
	Player *player = ThePlayerList->getLocalPlayer();
	// a mode's window stands over everything, alone
	if (modeWindowShown())
	{
		closeFan();
		drawModeSheet();
		return;
	}
	if (laneMatch())
	{
		drawCrosshair();
		drawLaneInfo();
		drawChatKey();
		drawOptionsKey();
		if (keyboard)
			return;
		drawStick();
		drawSliders();
		if (!watching())
			drawDpad();
		drawArc( contextLook() );
		drawFan();
		drawToast();
		return;
	}
	// the big map's sheet stands over everything, alone
	if (theBigMapOpen)
	{
		closeFan();
		drawBigMap( player );
		return;
	}
	// what the act key does under the crosshair, read once for the pass: the crosshair's colour, the mark and the arc
	const ContextLook context = contextLook();
	drawCrosshair( aimLocked(), crossState( context ) );
	drawSelectCircle();
	drawAim();
	drawTopHud( player );
	drawModeChip();
	drawChatKey();
	drawTabKey();
	if (!keyboard)
	{
		drawStick();
		drawSliders();
		if (!watching())
		{
			drawTeamKey();
			drawDpad();
		}
	}
	drawTopRight();
	if (aiming())
		drawFanTitle( theAim.item );		// over the top plates, so a power's name is never under one
	// a watcher gets the camera, OYUNCULAR, the minimap and the chat: no arc, no fan
	if (watching())
	{
		closeFan();
		theAim.on = FALSE;
	}
	if (keyboard || watching())
		return;
	drawContextMark( context );
	drawArc( context );
	drawFan();
	drawToast();
}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition TouchControlsTranslator::translateGameMessage( const GameMessage *msg )
{
	if (!TouchControls_enabled())
		return pcLayout() ? pcTranslate( msg ) : KEEP_MESSAGE;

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
				if (theSelectHeld)
					paintUnderCrosshair();
				followHeldFan();
				followSliders();
				if (theGestureOn)
					followGesture();
			}
			return KEEP_MESSAGE;
		}

		// Escape, and the phone's Back (SDL makes it Escape), close an open mode window before the options menu sees them
		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
			if (msg->getArgument( 0 )->integer != KEY_ESC)
				return KEEP_MESSAGE;
			// and drop a power being aimed (theAimEscape eats its key up too)
			if (aiming() || theAimEscape)
			{
				theAimEscape = msg->getType() == GameMessage::MSG_RAW_KEY_DOWN;
				cancelAim();
				return DESTROY_MESSAGE;
			}
			// and close the big map, as its KAPAT does (theBigMapEscape eats the key up)
			if ((theBigMapOpen && controlsLive()) || theBigMapEscape)
			{
				theBigMapEscape = msg->getType() == GameMessage::MSG_RAW_KEY_DOWN;
				theBigMapOpen = FALSE;
				return DESTROY_MESSAGE;
			}
			if (!modeWindowShown())
				return KEEP_MESSAGE;
			if (msg->getType() == GameMessage::MSG_RAW_KEY_DOWN)
				theModeWindowOpen = FALSE;
			return DESTROY_MESSAGE;

		// while a building is placed it goes down only at the crosshair (placeAtCrosshair): a tap on
		// the map neither places it nor selects
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			if (GeneralsExpPoints_touchBack( at.x, at.y, TRUE ))
				return DESTROY_MESSAGE;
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
			if (GeneralsExpPoints_touchBack( at.x, at.y, FALSE ))
				return DESTROY_MESSAGE;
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
