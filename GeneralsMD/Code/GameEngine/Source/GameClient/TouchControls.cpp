/* Command & Conquer Generals Zero Hour - GPL-3.0-or-later */

// TouchControls.cpp: see TouchControls.h.  The pieces are drawn with lines and filled strips until
// the art in the wrapper's experiments/android-touch-mockups/ comes in.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/SelectionPriority.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/TouchControls.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Lib/Clock.h"

#include <math.h>

namespace {

/* CONTROL_GESTURE is no spot on the screen: it holds the two fingers of a pan and pinch on the map. */
enum Control { CONTROL_NONE = -1, CONTROL_MAIN, CONTROL_SELECT, CONTROL_MOVE, CONTROL_STOP, CONTROL_STICK, CONTROL_GESTURE };
enum { BUTTON_COUNT = CONTROL_STICK };

/* Where everything sits, in dp as the mockups in the wrapper's experiments/android-touch-mockups/
	 (thumb.py) give it.  A dp is 1/460.8 of the screen's height, 3.125 pixels on the 1440 high phone
	 they were drawn for, so a key keeps its size under the thumb at any width.  The main key sits in
	 the bottom right corner with the others on an arc round its upper left, the stick in the bottom
	 left.  The smallest key is 72 dp across, 225 pixels on that phone. */
const Real DP_PER_HEIGHT = 460.8f;
const Real MAIN_FROM_RIGHT = 102.0f;		///< the main key's centre, from the right edge
const Real MAIN_FROM_BOTTOM = 80.0f;
const Real MAIN_RADIUS = 54.0f;
const Real ARC_RADIUS = 158.0f;				///< from the main key's centre to each arc key's
const Real KEY_RADIUS = 36.0f;
const Real theArcDegrees[ BUTTON_COUNT ] = { 0.0f, 180.0f, 210.0f, 240.0f };	///< the main key's is unused; 270 is the powers key, not built
const Real STICK_FROM_LEFT = 122.0f;
const Real STICK_FROM_BOTTOM = 100.0f;
const Real STICK_RADIUS = 72.0f;
const Real REACH = 1.1f;							///< a thumb on a key's rim still counts; at 1.1 two arc keys never overlap
const Real LABEL_DP = 12.0f;					///< an arc key's word, the mockups' 12 sp floor
const Real MAIN_LABEL_DP = 14.0f;
const Real LABEL_WRAP = 1.7f;					///< of the main key's radius: a wider label goes on two lines

const Real SELECT_RADIUS_MIN = 0.03f;		///< of the height: the circle a tap picks the nearest unit in
const Real SELECT_RADIUS_MAX = 0.30f;
const UnsignedInt SELECT_TAP_MS = 220;	///< shorter is a tap: the nearest one of yours
const UnsignedInt SELECT_GROW_MS = 1200;	///< from the smallest circle to the largest
const Real STICK_DEAD = 0.12f;					///< of the stick's radius, so a resting thumb does not drift the camera

struct Grab { Int64 id; Control control; };
enum { MAX_GRABS = 10 };
Grab theGrabs[ MAX_GRABS ];
Int theGrabCount = 0;

ICoord2D theStickAt;							///< the stick's finger, while it holds the stick
Bool theStickHeld = FALSE;
UnsignedInt theSelectSince = 0;		///< when the select button went down, while it is held
Bool theSelectHeld = FALSE;

/* Orders wait for the next frame tick, so a finger SDL hands over between two passes acts where
	 the mouse's own clicks act, inside the message stream. */
struct Order { Control control; Real radius; Bool tap; };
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

enum { LABEL_RALLY = BUTTON_COUNT, LABEL_ARMY, LABEL_COUNT };	///< after each key's own word, the main key's other two
DisplayString *theLabels[ LABEL_COUNT ] = { NULL };

Bool controlsLive( void )
{
	if (TheGlobalData == NULL || !TheGlobalData->m_touchControls)
		return FALSE;
	if (TheGameLogic == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	if (TheInGameUI == NULL || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible())
		return FALSE;
	return TheTacticalView != NULL && TheDisplay != NULL && TheDisplay->getHeight() > 0;
}

void spotOf( Control control, ICoord2D &centre, Int &radius )
{
	const Real width = (Real)TheDisplay->getWidth();
	const Real height = (Real)TheDisplay->getHeight();
	const Real dp = height / DP_PER_HEIGHT;
	if (control == CONTROL_STICK)
	{
		centre.x = REAL_TO_INT( STICK_FROM_LEFT * dp );
		centre.y = REAL_TO_INT( height - STICK_FROM_BOTTOM * dp );
		radius = REAL_TO_INT( STICK_RADIUS * dp );
		return;
	}
	const Real mainX = width - MAIN_FROM_RIGHT * dp;
	const Real mainY = height - MAIN_FROM_BOTTOM * dp;
	if (control == CONTROL_MAIN)
	{
		centre.x = REAL_TO_INT( mainX );
		centre.y = REAL_TO_INT( mainY );
		radius = REAL_TO_INT( MAIN_RADIUS * dp );
		return;
	}
	const Real angle = theArcDegrees[ control ] * PI / 180.0f;
	centre.x = REAL_TO_INT( mainX + ARC_RADIUS * dp * cosf( angle ) );
	centre.y = REAL_TO_INT( mainY + ARC_RADIUS * dp * sinf( angle ) );
	radius = REAL_TO_INT( KEY_RADIUS * dp );
}

ICoord2D crosshair( void )
{
	ICoord2D centre = { (Int)TheDisplay->getWidth() / 2, (Int)TheDisplay->getHeight() / 2 };
	return centre;
}

/// The control under a point, a little generous around each so a thumb that lands on the rim counts
Control controlAt( Int x, Int y )
{
	for (Int i = 0; i <= CONTROL_STICK; ++i)
	{
		ICoord2D centre;
		Int radius;
		spotOf( (Control)i, centre, radius );
		const Real reach = radius * REACH;
		const Real dx = (Real)(x - centre.x), dy = (Real)(y - centre.y);
		if (dx * dx + dy * dy <= reach * reach)
			return (Control)i;
	}
	return CONTROL_NONE;
}

Grab *grabOf( Int64 id )
{
	for (Int i = 0; i < theGrabCount; ++i)
		if (theGrabs[ i ].id == id)
			return &theGrabs[ i ];
	return NULL;
}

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

/* Both map fingers become the gesture's until each goes up, so the mouse's moves and its lift reach
	 nothing behind this translator: no drag box, no click when the gesture ends. */
void startGesture( void )
{
	for (Int i = 0; i < GESTURE_FINGERS; ++i)
	{
		const Int64 id = theMapFingers[ i ].id;
		if (grabOf( id ) != NULL || theGrabCount >= MAX_GRABS)
			continue;
		theGrabs[ theGrabCount ].id = id;
		theGrabs[ theGrabCount ].control = CONTROL_GESTURE;
		++theGrabCount;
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

void queueOrder( Control control, Real radius, Bool tap )
{
	if (theOrderCount >= MAX_ORDERS)
		return;
	Order &order = theOrders[ theOrderCount++ ];
	order.control = control;
	order.radius = radius;
	order.tap = tap;
}

Real selectRadius( UnsignedInt heldMs )
{
	const Real height = (Real)TheDisplay->getHeight();
	Real grown = 0.0f;
	if (heldMs > SELECT_TAP_MS)
		grown = min( 1.0f, (Real)(heldMs - SELECT_TAP_MS) / (Real)SELECT_GROW_MS );
	return height * (SELECT_RADIUS_MIN + (SELECT_RADIUS_MAX - SELECT_RADIUS_MIN) * grown);
}

/// A factory selected on its own: the main button sets its rally point instead of attack moving
Bool mainIsRally( void )
{
	return TheInGameUI->getSelectCount() > 0
		&& TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_SET_RALLY_POINT, NULL, InGameUI::SELECTION_ALL, FALSE );
}

struct CircleHits { ICoord2D centre; Real radius; DrawableList found; };

Bool collectInCircle( Drawable *draw, void *userData )
{
	CircleHits *hits = (CircleHits *)userData;
	ICoord2D at;
	if (draw == NULL || !TheTacticalView->worldToScreen( draw->getPosition(), &at ))
		return FALSE;
	const Real dx = (Real)(at.x - hits->centre.x), dy = (Real)(at.y - hits->centre.y);
	if (dx * dx + dy * dy <= hits->radius * hits->radius)
		hits->found.push_back( draw );
	return FALSE;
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
	hits.centre = crosshair();
	hits.radius = radius;
	IRegion2D region;
	region.lo.x = hits.centre.x - REAL_TO_INT( radius );
	region.lo.y = hits.centre.y - REAL_TO_INT( radius );
	region.hi.x = hits.centre.x + REAL_TO_INT( radius );
	region.hi.y = hits.centre.y + REAL_TO_INT( radius );
	TheTacticalView->iterateDrawablesInRegion( &region, collectInCircle, &hits );

	DrawableList chosen;
	if (tap)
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

void giveOrder( const Order &order )
{
	if (order.control == CONTROL_SELECT)
	{
		selectUnderCrosshair( order.radius, order.tap );
		return;
	}
	if (order.control == CONTROL_STOP)
	{
		// the stop key's own message, so stopping a building that is still going up cancels it as the key does
		TheMessageStream->appendMessage( GameMessage::MSG_META_STOP );
		return;
	}

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (selected == NULL || selected->empty())
	{
		if (order.control == CONTROL_MAIN)
			selectArmyOnScreen();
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

void drawRing( Int cx, Int cy, Int radius, Real width, Color color )
{
	enum { SEGMENTS = 40 };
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

DisplayString *label( Int index, const char *key, Real sizeDp, Int wrapWidth )
{
	enum { SMALLEST_POINT_SIZE = 8 };
	if (theLabels[ index ] == NULL)
	{
		theLabels[ index ] = TheDisplayStringManager->newDisplayString();
		theLabels[ index ]->setText( TheGameText->fetch( key ) );
		theLabels[ index ]->setWordWrapCentered( TRUE );
	}
	theLabels[ index ]->setWordWrap( wrapWidth );
	const Int size = max( REAL_TO_INT( sizeDp * TheDisplay->getHeight() / DP_PER_HEIGHT ), (Int)SMALLEST_POINT_SIZE );
	GameFont *font = TheFontLibrary->getFont( "Arial", size, TRUE );
	if (theLabels[ index ]->getFont() != font)
		theLabels[ index ]->setFont( font );
	return theLabels[ index ];
}

Bool isHeld( Control control )
{
	for (Int i = 0; i < theGrabCount; ++i)
		if (theGrabs[ i ].control == control)
			return TRUE;
	return FALSE;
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

	theGrabs[ theGrabCount ].id = id;
	theGrabs[ theGrabCount ].control = control;
	++theGrabCount;

	if (control == CONTROL_STICK)
	{
		theStickHeld = TRUE;
		theStickAt.x = x;
		theStickAt.y = y;
	}
	else if (control == CONTROL_SELECT)
	{
		theSelectHeld = TRUE;
		theSelectSince = Clock_Milliseconds();
	}
	else
		queueOrder( control, 0.0f, FALSE );		// the order buttons act as they go down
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
	const Grab *grab = grabOf( id );
	if (grab != NULL && grab->control == CONTROL_STICK)
	{
		theStickAt.x = x;
		theStickAt.y = y;
	}
}

void TouchControls_pointerUp( Int64 id, Int x, Int y )
{
	removeMapFinger( id );
	Grab *grab = grabOf( id );
	if (grab == NULL)
		return;
	if (grab->control == CONTROL_STICK)
		theStickHeld = FALSE;
	else if (grab->control == CONTROL_SELECT && theSelectHeld)
	{
		theSelectHeld = FALSE;
		if (TheDisplay != NULL)
		{
			const UnsignedInt held = Clock_Milliseconds() - theSelectSince;
			queueOrder( CONTROL_SELECT, selectRadius( held ), held < SELECT_TAP_MS );
		}
	}
	*grab = theGrabs[ --theGrabCount ];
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

	const Color rim = GameMakeColor( 230, 230, 230, 170 );
	const Color glass = GameMakeColor( 0, 0, 0, 90 );
	const Color pressed = GameMakeColor( 255, 255, 255, 70 );
	const Real lineWidth = max( 1.0f, TheDisplay->getHeight() / 400.0f );

	// the crosshair, and the circle the select button is growing
	const ICoord2D centre = crosshair();
	const Int arm = max( 6, (Int)TheDisplay->getHeight() / 60 );
	const Int gap = arm / 2;
	const Color cross = GameMakeColor( 255, 255, 255, 200 );
	TheDisplay->drawLine( centre.x - gap - arm, centre.y, centre.x - gap, centre.y, lineWidth, cross );
	TheDisplay->drawLine( centre.x + gap, centre.y, centre.x + gap + arm, centre.y, lineWidth, cross );
	TheDisplay->drawLine( centre.x, centre.y - gap - arm, centre.x, centre.y - gap, lineWidth, cross );
	TheDisplay->drawLine( centre.x, centre.y + gap, centre.x, centre.y + gap + arm, lineWidth, cross );
	if (theSelectHeld)
		drawRing( centre.x, centre.y, REAL_TO_INT( selectRadius( Clock_Milliseconds() - theSelectSince ) ),
			lineWidth * 1.5f, GameMakeColor( 90, 255, 90, 220 ) );

	// the stick: its well, and the knob where the thumb is, held to the rim
	ICoord2D stick;
	Int stickRadius;
	spotOf( CONTROL_STICK, stick, stickRadius );
	fillDisc( stick.x, stick.y, stickRadius, glass );
	drawRing( stick.x, stick.y, stickRadius, lineWidth, rim );
	ICoord2D knob = stick;
	if (theStickHeld)
	{
		Real dx = (Real)(theStickAt.x - stick.x), dy = (Real)(theStickAt.y - stick.y);
		const Real length = sqrtf( dx * dx + dy * dy );
		if (length > stickRadius)
		{
			dx *= stickRadius / length;
			dy *= stickRadius / length;
		}
		knob.x = stick.x + REAL_TO_INT( dx );
		knob.y = stick.y + REAL_TO_INT( dy );
	}
	fillDisc( knob.x, knob.y, stickRadius / 3, theStickHeld ? GameMakeColor( 255, 255, 255, 150 ) : GameMakeColor( 255, 255, 255, 90 ) );

	// the arc
	static const char *const keys[ LABEL_COUNT ] = { "GUI:TouchAttack", "GUI:TouchSelect", "GUI:TouchMove", "GUI:TouchStop", "GUI:TouchRally", "GUI:TouchSelectArmy" };
	const Bool rally = mainIsRally();
	const Bool army = TheInGameUI->getSelectCount() == 0;
	for (Int i = 0; i < BUTTON_COUNT; ++i)
	{
		ICoord2D at;
		Int radius;
		spotOf( (Control)i, at, radius );
		Color tint = glass;
		if (i == CONTROL_MAIN)
			tint = rally ? GameMakeColor( 200, 160, 40, 120 ) : GameMakeColor( 190, 40, 30, 120 );
		fillDisc( at.x, at.y, radius, isHeld( (Control)i ) ? pressed : tint );
		drawRing( at.x, at.y, radius, lineWidth, rim );

		Int index = i;
		if (i == CONTROL_MAIN && rally)
			index = LABEL_RALLY;
		else if (i == CONTROL_MAIN && army)
			index = LABEL_ARMY;
		const Bool isMainKey = i == CONTROL_MAIN;
		DisplayString *text = label( index, keys[ index ], isMainKey ? MAIN_LABEL_DP : LABEL_DP, isMainKey ? REAL_TO_INT( radius * LABEL_WRAP ) : 0 );
		Int width = 0, height = 0;
		text->getSize( &width, &height );
		text->draw( at.x - width / 2, at.y - height / 2, GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
	}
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

		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			return TouchControls_pointerDown( TOUCH_POINTER_MOUSE, at.x, at.y ) ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_MOUSE_POSITION:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
		{
			// a pointer a control or a gesture holds is theirs, not the map's: no hover, no drag box
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL;
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			TouchControls_pointerMove( TOUCH_POINTER_MOUSE, at.x, at.y );
			return held ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			const Bool held = grabOf( TOUCH_POINTER_MOUSE ) != NULL;
			const ICoord2D &at = msg->getArgument( 0 )->pixel;
			TouchControls_pointerUp( TOUCH_POINTER_MOUSE, at.x, at.y );
			return held ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}

		default:
			return KEEP_MESSAGE;
	}
}
