/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.h: the twin-thumb touch layer (docs/plans/ANDROID-UI.md and ANDROID-SMART-COMMANDS.md
// in the wrapper).  A stick on the left pans the camera and TAKIM over it picks hotkey squads; a
// crosshair in the middle of the screen is where every order lands, and a thumb arc on the right
// selects under the crosshair and gives the orders.  BAĞLAM, ÜRET, İNŞA, GÜÇLER, TOPLANMA and TAKIM
// each open a radial under the thumb.  Two fingers on the map pan and pinch the camera.  The desktop
// command bar and powers tray are hidden under it: a minimap with the money, power and points stands
// top left with the chat key beside it, the selection and settings top right.  On by default on
// Android, -touch on any other build.  It lives in the client only and sends nothing a mouse or a key
// cannot: selections, the orders a right click gives, MSG_QUEUE_UNIT_FOR_GROUP, MSG_QUEUE_UPGRADE,
// MSG_SELL, MSG_DO_REPAIR, MSG_ENTER, MSG_EVACUATE, the team keys' messages, the hidden tray's power
// buttons, and a click at the crosshair to put down a building or aim a power.  A single touch that
// misses every control is the mouse it always was, except while a building is placed: then the map
// ignores it.

#pragma once

#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H

#include "Common/MessageStream.h"
#include "Common/UnicodeString.h"
#include "GameClient/Color.h"

struct HudLayoutRects;

/// Takes the mouse's left button where it lands on a control, and gives the queued orders out on the frame tick
class TouchControlsTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage( const GameMessage *msg );
	virtual ~TouchControlsTranslator() { }
};

enum { TOUCH_POINTER_MOUSE = -1 };	///< the pointer id the mouse (and the finger SDL made the mouse) goes by

/// A finger or the mouse, in the game's pixels.  Down answers whether a control took it; a pointer a
/// control took stays with that control until it goes up
Bool TouchControls_pointerDown( Int64 id, Int x, Int y );
void TouchControls_pointerMove( Int64 id, Int x, Int y );
void TouchControls_pointerUp( Int64 id, Int x, Int y );

/// Whether the controls are switched on for this run (Android, or -touch); drawn only in a match
Bool TouchControls_enabled( void );

/// Where orders land, and where a building being placed stands: the middle of the screen
ICoord2D TouchControls_crosshair( void );

/// The screen's columns no key stands in, in pixels: from the camera stick's right edge to the left edge of
/// the leftmost arc key shown.  FALSE when the controls are off
Bool TouchControls_openColumns( Int *left, Int *right );

/// The message lines at the top middle, newest first, each on a dark plate at touch size, a chat line's
/// speaker in his colour and his words in white run on to a second row; as many of the newest as the band
/// under the top plates holds
void TouchControls_drawMessages( const UnicodeString *lines, const Color *colours, Int count );

/// A chat line's "[name] words" apart (the tests); FALSE, the whole line as words, for a line naming nobody
Bool TouchControls_splitChatLine( const UnicodeString &line, UnicodeString &name, UnicodeString &words );

/// The lowest pixel a message line may reach: the focus area's top, or three rows under the top plates
Int TouchControls_messageFoot( void );

/// The message rows on a width x height screen, top to bottom (for the tests); how many
Int TouchControls_messageRows( Int width, Int height, IRegion2D *rows, Int most );

/// The same rows under the PC layout's bar `hud` (HudLayoutForPhone) on a width x height screen (the tests);
/// matchClock: as in an Apocalypse match, with its clock hung in the ribbon (HudPhoneRibbonSlot)
Int TouchControls_phoneMessageRows( Int width, Int height, const HudLayoutRects &hud, IRegion2D *rows, Int most, Bool matchClock = FALSE );

/// TRUE while the message lines are the touch HUD's rows: the twin thumbs, or the PC layout's bar on a phone
Bool TouchControls_drawsMessages( void );

/// The right edge, in pixels, of the superweapon timers along the top: left of the points plate
Int TouchControls_topTrayRight( void );

/// The stick's push, -1..1 on each axis (y down the screen), zero when nobody holds it
Coord2D TouchControls_stick( void );

/// The camera speed, 0..1, of a stick pushed `push` of its radius out: nothing inside the dead zone, then
/// a curve that keeps the slow speeds wide for aiming and reaches full speed at the rim
Real TouchControls_stickResponse( Real push );

/// The suffix of a side's own touch sheets for a player template's side ("AmericaLaserGeneral" is
/// "America", "GLAToxinGeneral" "Gla"); "" for an observer or a civilian, who draw the shared sheets
const char *TouchControls_sideSuffix( const char *side );

/// The units a finger held `heldMs` on a unit in ÜRET's fan queues when it lets go there: one, then one
/// more each REPEAT_MS, no more than `purse` pays for at `cost` each (never fewer than one, which the
/// queue's own bank check then refuses).  Nothing is sent while the finger is down, so a finger brought
/// back onto the key, the cancel, queues none
Int TouchControls_unitsForHold( UnsignedInt heldMs, Int cost, Int purse );

/// A command button's label as a fan's item names it: its hotkey's '&' dropped ("UAV Swa&rm" is
/// "UAV Swarm"), the letter kept
UnicodeString TouchControls_withoutHotkey( const UnicodeString &label );

/// The focus area of a screen `width` x `height` pixels: the middle no key, stick or plate stands in.  Fans,
/// the aim ring, toasts and opened sheets may cross it while they are up
IRegion2D TouchControls_focusArea( Int width, Int height );

/// Every control the match HUD shows for good, laid out on a screen `width` x `height` pixels with no
/// insets, into `rects` (at most `most`): the arc with its nameplates, TAKIM, the stick, the plates and
/// their keys, the mode's chip, Direct Strike's strip and a fan's title plate.  Returns how many
Int TouchControls_permanentRects( Int width, Int height, IRegion2D *rects, Int most );

/// The round keys where this screen stands them, in screen pixels: centre and radius of the act key, the arc's
/// keys, the stick, TAKIM, ALERT and IDLE in that order (13), into `centres` and `radii` (at most `most`).  For a
/// drill on the -control port, which presses a key where it is drawn.  Returns how many
Int TouchControls_keySpots( ICoord2D *centres, Int *radii, Int most );

/// The open fan's first level (`level` 0) or its open second level (1), item centres in screen pixels into
/// `centres` (at most `most`), in the fan's own order; 0 with no fan or no such level up.  For a drill on the
/// -control port, which presses an item where it stands
Int TouchControls_fanItems( ICoord2D *centres, Int most, Int level = 0 );

/// What the last drawing pass showed of the open fan's lit item, in screen pixels: its tag with the price
/// beside it into `litTag`, the title plate at the top (drawn when that tag found no clear side, or for an
/// aimed power) into `title`, each all zero when not drawn, and the money's plate into `money`; whether the
/// tag's price was drawn red and that price into `shortOfIt` and `cost`.  FALSE with no fan up and no aim
Bool TouchControls_fanPrice( IRegion2D *litTag, IRegion2D *title, IRegion2D *money, Bool *shortOfIt, Int *cost );

/// The fan's title for an item named `name` costing `price` ("$1,000", empty for none), fitted to `widest`
/// pixels as `measure` measures: whole, else the name shortened (UIStyle::abbreviate, three letters at the
/// least) before " · price", else the price alone, since the name stands on the item's own tag
UnicodeString TouchControls_fitFanTitle( const UnicodeString &name, const UnicodeString &price, Int widest, Int language,
	Int (*measure)( const UnicodeString &text, void *context ), void *context );

/// BAĞLAM's target as the aim assist found it on the last drawing pass (0 for none), whether the key is lit for
/// it, and what the exact pick under the crosshair alone finds into `exact`; for a drill on the -control port
UnsignedInt TouchControls_aimTarget( Bool *contextLit, UnsignedInt *exact );

/// The most, in pixels, any ring key's nameplate drawn this match ran past its key's width: 0 or less when
/// every plate stood within its key, INT_MIN before the first was drawn.  For a drill on the -control port
Int TouchControls_nameplateOver( void );

/// The points key where it stands into `key`, and the unspent count's badge on it as the last drawing pass
/// put it into `badge` (all zero when hidden); the count that badge showed, 0 for none.  For a drill
Int TouchControls_pointsBadge( IRegion2D *key, IRegion2D *badge );

/// The states the Android art drew on the last pass, for a drill: the act key's face and the crosshair's state
/// (empty where the shared art drew), the selection chip's +N (0 for none), the POWERS key's charge with none
/// ready (-1 with one ready or none charging) and how many are ready, and whether the wheel's callout led with
/// the lit item's category
void TouchControls_drawnStates( AsciiString *actFace, AsciiString *cross, Int *chipMore, Real *powersCharge, Int *powersReady,
	Bool *litCategory );

/// the word CONTEXT's plate showed in the last arc drawn, as fitted to its key; empty when it showed none
UnicodeString TouchControls_contextPlate( void );

/// The PC layout's FORCE and ROUTE keys (HUD_PHONE_ORDER_KEYS of each): where each stands (zero off that bar),
/// whether it shows and whether it is on (force fire armed, waypoint mode); how many show.  For a drill
Int TouchControls_pcOrderKeys( IRegion2D *keys, Bool *shown, Bool *on );
/** The PC layout's keys a drill presses for the P3 packages, an empty box where one is not up: CAM, the strip's
	* ADD, the vehicles' type key and the strip's first chip. */
enum { TOUCH_PC_DRILL_CAM, TOUCH_PC_DRILL_ADD, TOUCH_PC_DRILL_VEHICLES, TOUCH_PC_DRILL_CHIP, TOUCH_PC_DRILL_KEYS };
void TouchControls_pcDrillKeys( IRegion2D *boxes );

/// The PC layout's ADD key, the desktop's Shift for one finger: TOUCH_SHIFT_OFF, armed for the next action, or
/// locked on until it is tapped again
enum { TOUCH_SHIFT_OFF, TOUCH_SHIFT_ARMED, TOUCH_SHIFT_LOCKED };
Int TouchControls_shiftLatch( void );

/// The PC layout's CAM key while a finger holds it: the push -1..1 up (zoom in) and across (turn), the axis the
/// push took (0 none, 1 zoom, 2 turn); FALSE while nobody holds it
Bool TouchControls_camPush( Real *push, Int *axis );

/// Draws the controls over the interface, its windows included; recorded with the HUD overlay (W3DInGameUI)
void TouchControls_draw( void );

/// The chat line onto `bar` (pixels) at touch sizes, its text `pixelsPerDp` times 16 dp (InGameChat.cpp)
void InGameChat_touchLayout( const IRegion2D &bar, Real pixelsPerDp );

/// The science purchase screen on the touch sheet, BACK at its bar's left (GeneralsExpPoints.cpp)
void GeneralsExpPoints_touchLayout( const IRegion2D &area, Real pixelsPerDp );
/// a finger down (or up) at x, y while that screen is open: TRUE when it was on BACK, which closes it on the lift
Bool GeneralsExpPoints_touchBack( Int x, Int y, Bool down );

/// The Tab screen (Diplomacy.wnd) is up: the controls stand aside for it until its CLOSE (Diplomacy.cpp)
Bool Diplomacy_isShown( void );
/// The Communicator: the Tab screen's sheet open on its CHAT page, from the HUD's chat key (Diplomacy.cpp)
void Diplomacy_showCommunicator( void );

#endif
