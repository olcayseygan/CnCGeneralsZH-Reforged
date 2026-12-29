// See SkinMark.h.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/SkinMark.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicThread.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CaptureLook.h"
#include "GameClient/CinemaDirector.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/Shadow.h"
#include "GameClient/TankSkin.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "Lib/Clock.h"

#include <vector>

namespace
{

/// past this many selected units the game draws its own rings, which it merges where they touch
// ponytail: a decal a ring, each found by a walk over all of them; a map by drawable if the number has to go up
const size_t MOST_RINGS = 60;
const Int MOST_ON_THE_WAY = 40;

/// one picture on the ground
struct Laid
{
	Shadow *decal = NULL;
	Int picture = 0;
	UnsignedInt bornMs = 0;
	Real heading = 0.0f;				///< the way it faces
	Real turnedBy = 0.0f;				///< how far off that it was as it last turned to it
	UnsignedInt turnedMs = 0;
};

/// what one lies under
struct Ground
{
	Coord3D spot;
	Real heading;
	Coord2D hull;								///< half as long and half as wide as what stands there, 0 for bare ground
	Color playerColor;
	Real share;									///< what a counting picture shows, 0 to 1
	Color warning = 0;					///< in the place of any other colour
};

struct Standing : Laid
{
	DrawableID under;
	const TankSkinMark *mark;
	Int nth;										///< along the way to a rally point
	Bool isWanted;
};

struct Passing : Laid
{
	SkinMarkLook look;
	Ground ground;
	Bool isSeenThere;						///< left in sight, so it goes when the fog comes; an order into the fog stays
};

struct Placing
{
	DrawableID preview;
	Bool isLegal;
};

struct Area
{
	ObjectID ship;
	Coord3D middle;
	Real radius;
	UnsignedInt frame;					///< it was last told of
};

std::vector<Standing> s_standing;
std::vector<Passing> s_passing;
std::vector<Placing> s_placing;
std::vector<Area> s_areas;

Real secondsBetween( UnsignedInt fromMs, UnsignedInt nowMs ) { return ( nowMs - fromMs ) * 0.001f; }

SkinLoadout localLoadout( void )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return local ? TankSkin_ofPlayer( local->getPlayerIndex() ) : 0;
}

Bool isInSight( const Coord3D &spot )
{
	return ThePartitionManager->getShroudStatusForPlayer( TheObserverCamera.getShroudPlayerIndex(), &spot ) == CELLSHROUD_CLEAR;
}

void lift( Laid &laid )
{
	if( laid.decal )
		laid.decal->release();
	laid.decal = NULL;
}

/// the decal of that picture; the manager keeps the texture between two uses
void lay( Laid &laid, const SkinMarkLook &look, Int picture )
{
	if( laid.decal && laid.picture == picture )
		return;
	lift( laid );
	Shadow::ShadowTypeInfo info;
	info.allowWorldAlign = TRUE;		// wrapped over the ground
	info.overFog = TRUE;						// and at its own height on a bridge
	info.m_type = look.adds ? SHADOW_ADDITIVE_DECAL : SHADOW_ALPHA_DECAL;
	info.m_sizeX = info.m_sizeY = 1.0f;
	AsciiString name = look.picture;
	if( look.pictures > 1 )
		name.format( "%s%02d", look.picture.str(), picture );
	snprintf( info.m_ShadowName, sizeof( info.m_ShadowName ), "%s", name.str() );
	laid.decal = TheProjectedShadowManager->addDecal( &info );
	laid.picture = picture;
}

Real acrossOf( const SkinMarkLook &look, Real halfHull )
{
	return look.hullShare > 0.0f && halfHull > 0.0f ? 2.0f * halfHull * look.hullShare : look.size;
}

void show( Laid &laid, const SkinMarkLook &look, const Ground &ground, Real age, Bool staysThere, UnsignedInt nowMs )
{
	SkinMarkPose pose;
	if( !SkinMark_at( look, age, ground.share, staysThere, pose ) )
	{
		lift( laid );
		return;
	}
	lay( laid, look, pose.picture );
	if( laid.decal == NULL )
		return;
	const Real offBy = laid.turnedBy * SkinMark_swingLeft( look, secondsBetween( laid.turnedMs, nowMs ) );
	laid.decal->setPosition( ground.spot.x, ground.spot.y, ground.spot.z );
	laid.decal->setAngle( laid.heading + pose.angle + offBy );
	laid.decal->setSize( acrossOf( look, ground.hull.x ) * pose.width, acrossOf( look, ground.hull.y ) * pose.width );
	const Color own = look.color != 0 ? look.color : ground.playerColor;
	laid.decal->setColor( ground.warning != 0 ? ground.warning : own );
	laid.decal->setOpacity( REAL_TO_INT( 255.0f * pose.strength ) );
}

/// what it is turned to has moved: it swings there from where it points now
void turnTo( Laid &laid, const SkinMarkLook &look, Real heading, UnsignedInt nowMs )
{
	const Real MOVED = 0.01f;
	const Real past = normalizeAngle( laid.heading - heading );
	if( fabs( past ) < MOVED )
		return;
	laid.turnedBy = normalizeAngle( past + laid.turnedBy * SkinMark_swingLeft( look, secondsBetween( laid.turnedMs, nowMs ) ) );
	laid.heading = heading;
	laid.turnedMs = nowMs;
}

Standing &standingFor( DrawableID under, const TankSkinMark &mark, Int nth, Real heading, UnsignedInt nowMs )
{
	for( size_t i = 0; i < s_standing.size(); ++i )
		if( s_standing[ i ].under == under && s_standing[ i ].mark == &mark && s_standing[ i ].nth == nth )
			return s_standing[ i ];
	Standing fresh;
	fresh.under = under;
	fresh.mark = &mark;
	fresh.nth = nth;
	fresh.isWanted = TRUE;
	fresh.bornMs = fresh.turnedMs = nowMs;
	fresh.heading = heading;
	fresh.turnedBy = mark.look.swing;
	s_standing.push_back( fresh );
	return s_standing.back();
}

void stand( const Drawable &under, const TankSkinMark &mark, Int nth, const Ground &ground, UnsignedInt nowMs )
{
	Standing &standing = standingFor( under.getID(), mark, nth, ground.heading, nowMs );
	standing.isWanted = TRUE;
	turnTo( standing, mark.look, ground.heading, nowMs );
	show( standing, mark.look, ground, secondsBetween( standing.bornMs, nowMs ) - nth * mark.lag, TRUE, nowMs );
}

/// where the model is drawn, which smooth motion puts a fraction of a tick behind the logic
Coord3D shownSpot( const Drawable &draw, Real tickShare )
{
	Coord3D spot = *draw.getPosition();
	if( tickShare < 1.0f )
		draw.getSmoothMotionPosition( tickShare, &spot );
	return spot;
}

Coord2D hullOf( const GeometryInfo &geometry )
{
	const Coord2D hull = { geometry.getMajorRadius(), geometry.getGeomType() == GEOMETRY_BOX ? geometry.getMinorRadius() : geometry.getMajorRadius() };
	return hull;
}

Coord2D circleOf( const GeometryInfo &geometry )
{
	const Coord2D circle = { geometry.getBoundingCircleRadius(), geometry.getBoundingCircleRadius() };
	return circle;
}

Bool wearsRing( const Drawable &draw )
{
	const Object *object = draw.getObject();
	return object && !object->isEffectivelyDead() && !object->isContained() && !draw.isDrawableEffectivelyHidden() && !draw.getFullyObscuredByShroud()
		&& !object->isKindOf( KINDOF_STRUCTURE ) && !object->isAirborneTarget()
		&& !object->isKindOf( KINDOF_MOB_NEXUS ) && !object->isKindOf( KINDOF_IGNORED_IN_GUI );		// a mob keeps the game's
}

Bool ringsAreDrawn( void )
{
	return TheGlobalData->m_selectionOutlines && !CinemaDirector_hidesHud() && TheInGameUI->getAllSelectedDrawables()->size() <= MOST_RINGS;
}

void standUnderSelected( SkinLoadout own, Real tickShare, UnsignedInt nowMs )
{
	std::vector<const TankSkinMark *> marks;
	TankSkin_marksAt( own, TANK_SKIN_MARK_RING, marks );
	if( marks.empty() || !ringsAreDrawn() )
		return;
	const DrawableList &selected = *TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected.begin(); it != selected.end(); ++it )
	{
		const Drawable &draw = **it;
		if( !wearsRing( draw ) )
			continue;
		const Object &object = *draw.getObject();
		const BodyModuleInterface *body = object.getBodyModule();
		Ground ground;
		ground.spot = shownSpot( draw, tickShare );
		ground.heading = 0.0f;		// a ring does not turn with its unit
		ground.hull = circleOf( object.getGeometryInfo() );
		ground.playerColor = clientPlayerColor( object.getControllingPlayer() );
		ground.share = body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
		for( size_t i = 0; i < marks.size(); ++i )
			if( marks[ i ]->when.holds( draw.getModelConditionFlags(), 0.0f, draw.getObjectForDraw().researched, TankSkinWhen::NOTHING ) )
				stand( draw, *marks[ i ], 0, ground, nowMs );
	}
}

/// FALSE for a building that sends nothing anywhere
Bool rallyOf( const Object &building, Coord3D &door, Coord3D &point )
{
	const ExitInterface *exit = building.getObjectExitInterface();
	if( exit == NULL || !exit->getNaturalRallyPoint( door, FALSE ) )
		return FALSE;
	// one just sent and not yet run by logic is drawn at once
	const Coord3D *predicted = TheInGameUI->getPredictedRallyPoint( building.getID() );
	const Coord3D *set = predicted ? predicted : exit->getRallyPoint();
	if( set )
		point = *set;
	return set != NULL;
}

void standOnTheWay( const Drawable &building, const TankSkinMark &mark, const Coord3D &door, const Coord3D &point, Ground ground, UnsignedInt nowMs )
{
	const Real length = (Real)hypot( point.x - door.x, point.y - door.y );
	const Int count = min( MOST_ON_THE_WAY, REAL_TO_INT( length / mark.step ) );
	for( Int nth = 0; nth < count; ++nth )
	{
		const Real way = ( nth + 0.5f ) / count;
		ground.share = ( nth % mark.look.pictures + 0.5f ) / mark.look.pictures;		// of several pictures each has its turn
		ground.spot.x = door.x + ( point.x - door.x ) * way;
		ground.spot.y = door.y + ( point.y - door.y ) * way;
		ground.spot.z = TheTerrainLogic->getGroundHeight( ground.spot.x, ground.spot.y );
		stand( building, mark, nth, ground, nowMs );
	}
}

void standAtRally( SkinLoadout own, UnsignedInt nowMs )
{
	std::vector<const TankSkinMark *> atPoint, onTheWay, atDoor;
	TankSkin_marksAt( own, TANK_SKIN_MARK_RALLY, atPoint );
	TankSkin_marksAt( own, TANK_SKIN_MARK_TO_RALLY, onTheWay );
	TankSkin_marksAt( own, TANK_SKIN_MARK_DOOR, atDoor );
	if( ( atPoint.empty() && onTheWay.empty() && atDoor.empty() ) || CinemaDirector_hidesHud() )
		return;
	const DrawableList &selected = *TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected.begin(); it != selected.end(); ++it )
	{
		const Object *building = (*it)->getObject();
		Coord3D door, point;
		if( building == NULL || !building->isKindOf( KINDOF_STRUCTURE ) || !building->isLocallyControlled() || !rallyOf( *building, door, point ) )
			continue;
		Ground ground = {};
		ground.heading = (Real)atan2( point.y - door.y, point.x - door.x );
		ground.playerColor = clientPlayerColor( building->getControllingPlayer() );
		ground.share = 1.0f;
		ground.spot = point;
		for( size_t i = 0; i < atPoint.size(); ++i )
			stand( **it, *atPoint[ i ], 0, ground, nowMs );
		ground.spot = door;
		for( size_t i = 0; i < atDoor.size(); ++i )
			stand( **it, *atDoor[ i ], 0, ground, nowMs );
		for( size_t i = 0; i < onTheWay.size(); ++i )
			standOnTheWay( **it, *onTheWay[ i ], door, point, ground, nowMs );
	}
}

void standRoundTaken( UnsignedInt nowMs )
{
	std::vector<const TankSkinMark *> marks;
	CaptureLookForDraw look;
	for( Int i = 0; i < CaptureLook_count(); ++i )
	{
		const Drawable *draw = CaptureLook_nth( i, look );
		if( draw == NULL || draw->getObject() == NULL || draw->getFullyObscuredByShroud() )
			continue;
		TankSkin_marksAt( TankSkin_ofPlayer( look.captorIndex ), TANK_SKIN_MARK_TAKEN, marks );
		Ground ground;
		ground.spot = *draw->getPosition();
		ground.heading = 0.0f;
		ground.hull = circleOf( draw->getObject()->getGeometryInfo() );
		ground.playerColor = look.captor;
		ground.share = look.held;
		for( size_t j = 0; j < marks.size(); ++j )
			stand( *draw, *marks[ j ], 0, ground, nowMs );
	}
}

void standUnderPlacing( SkinLoadout own, UnsignedInt nowMs )
{
	const Color ILLEGAL = GameMakeColor( 255, 40, 30, 255 );
	std::vector<const TankSkinMark *> marks;
	TankSkin_marksAt( own, TANK_SKIN_MARK_PLACING, marks );
	for( size_t i = 0; i < s_placing.size(); )
	{
		const Drawable *preview = TheGameClient->findDrawableByID( s_placing[ i ].preview );
		if( preview == NULL )
		{
			s_placing.erase( s_placing.begin() + i );
			continue;
		}
		Ground ground;
		ground.spot = *preview->getPosition();
		ground.heading = preview->getOrientation();
		ground.hull = hullOf( preview->getTemplate()->getTemplateGeometryInfo() );
		ground.playerColor = clientPlayerColor( ThePlayerList->getLocalPlayer() );
		ground.warning = s_placing[ i ].isLegal ? 0 : ILLEGAL;
		ground.share = 1.0f;
		for( size_t j = 0; j < marks.size(); ++j )
			stand( *preview, *marks[ j ], 0, ground, nowMs );
		++i;
	}
}

void standOverAreas( SkinLoadout own, UnsignedInt nowMs )
{
	const UnsignedInt TOLD_LATELY = 2;		// ticks
	std::vector<const TankSkinMark *> marks;
	if( !CinemaDirector_hidesHud() )
		TankSkin_marksAt( own, TANK_SKIN_MARK_AREA, marks );
	for( size_t i = 0; i < s_areas.size(); )
	{
		const Area &area = s_areas[ i ];
		const Object *ship = TheGameLogic->findObjectByID( area.ship );
		if( ship == NULL || ship->getDrawable() == NULL || area.frame + TOLD_LATELY < TheGameLogic->getFrame() )
		{
			s_areas.erase( s_areas.begin() + i );
			continue;
		}
		Ground ground;
		ground.spot = area.middle;
		ground.heading = 0.0f;
		ground.hull.x = ground.hull.y = area.radius;
		ground.playerColor = clientPlayerColor( ship->getControllingPlayer() );
		ground.share = 1.0f;
		for( size_t j = 0; j < marks.size(); ++j )
			stand( *ship->getDrawable(), *marks[ j ], 0, ground, nowMs );
		++i;
	}
}

}  // namespace

//-------------------------------------------------------------------------------------------------
SkinMarkLook::SkinMarkLook( void ) : pictures( 1 ), plays( 0.0f ), color( 0 ), adds( FALSE ), size( 20.0f ), hullShare( 0.0f ), begins( 1.0f ), grows( 0.0f ),
	strength( 1.0f ), angle( 0.0f ), turn( 0.0f ), swing( 0.0f ), swingTime( 1.0f ), bounces( FALSE ), delay( 0.0f ), seconds( 0.0f ), rest( 0.0f ),
	fadeIn( 0.15f ), fadeOut( 0.3f )
{
}

/// Pictures = how many, two digits' worth
static void parsePictures( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const Int MOST = 100;
	const Int count = INI::scanInt( ini->getNextToken() );
	if( count < 1 || count > MOST )
		throw INI_INVALID_DATA;
	*(Int *)store = count;
}

static const FieldParse theMarkFields[] =
{
	{ "Picture",		INI::parseAsciiString,					NULL, offsetof( SkinMarkLook, picture ) },
	{ "Pictures",		parsePictures,									NULL, offsetof( SkinMarkLook, pictures ) },
	{ "Plays",			INI::parseReal,									NULL, offsetof( SkinMarkLook, plays ) },
	{ "Color",			INI::parseColorInt,							NULL, offsetof( SkinMarkLook, color ) },
	{ "Adds",				INI::parseBool,									NULL, offsetof( SkinMarkLook, adds ) },
	{ "Size",				INI::parsePositiveNonZeroReal,	NULL, offsetof( SkinMarkLook, size ) },
	{ "HullShare",	INI::parseReal,									NULL, offsetof( SkinMarkLook, hullShare ) },
	{ "Begins",			INI::parseReal,									NULL, offsetof( SkinMarkLook, begins ) },
	{ "Grows",			INI::parseReal,									NULL, offsetof( SkinMarkLook, grows ) },
	{ "Strength",		INI::parseReal,									NULL, offsetof( SkinMarkLook, strength ) },
	{ "Angle",			INI::parseAngleReal,						NULL, offsetof( SkinMarkLook, angle ) },
	{ "Turn",				INI::parseAngleReal,						NULL, offsetof( SkinMarkLook, turn ) },
	{ "Swing",			INI::parseAngleReal,						NULL, offsetof( SkinMarkLook, swing ) },
	{ "SwingTime",	INI::parsePositiveNonZeroReal,	NULL, offsetof( SkinMarkLook, swingTime ) },
	{ "Bounces",		INI::parseBool,									NULL, offsetof( SkinMarkLook, bounces ) },
	{ "Delay",			INI::parseReal,									NULL, offsetof( SkinMarkLook, delay ) },
	{ "Seconds",		INI::parseReal,									NULL, offsetof( SkinMarkLook, seconds ) },
	{ "Rest",				INI::parseReal,									NULL, offsetof( SkinMarkLook, rest ) },
	{ "FadeIn",			INI::parsePositiveNonZeroReal,	NULL, offsetof( SkinMarkLook, fadeIn ) },
	{ "FadeOut",		INI::parsePositiveNonZeroReal,	NULL, offsetof( SkinMarkLook, fadeOut ) },
	{ NULL,					NULL,														NULL, 0 }
};
const FieldParse *const THE_SKIN_MARK_FIELDS = theMarkFields;

//-------------------------------------------------------------------------------------------------
Bool SkinMark_at( const SkinMarkLook &look, Real age, Real share, Bool staysThere, SkinMarkPose &pose )
{
	Real lain = age - look.delay;
	if( lain < 0.0f )
		return FALSE;
	const Bool passes = look.seconds > 0.0f;
	if( passes && staysThere )
		lain = (Real)fmod( lain, look.seconds + look.rest );
	if( passes && lain >= look.seconds )
		return FALSE;

	const Real growing = look.grows > 0.0f ? look.grows : look.seconds;
	const Real left = growing > 0.0f ? max( 0.0f, 1.0f - lain / growing ) : 0.0f;
	pose.width = 1.0f + ( look.begins - 1.0f ) * left * left;
	pose.strength = clamp( 0.0f, look.strength, 1.0f ) * min( 1.0f, lain / look.fadeIn );
	if( passes )
		pose.strength *= min( 1.0f, ( look.seconds - lain ) / look.fadeOut );
	pose.angle = look.angle + look.turn * lain;
	const Int last = max( 0, look.pictures - 1 );
	pose.picture = look.plays > 0.0f ? (Int)( lain * look.plays ) % ( last + 1 ) : clamp( 0, (Int)( share * look.pictures ), last );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Real SkinMark_swingLeft( const SkinMarkLook &look, Real seconds )
{
	const Real SETTLES = 1.6f;		// a swing
	if( look.swing == 0.0f )
		return 0.0f;
	const Real swings = seconds / look.swingTime;
	const Real way = (Real)( exp( -SETTLES * swings ) * cos( 2.0 * PI * swings ) );
	return look.bounces ? (Real)fabs( way ) : way;
}

//-------------------------------------------------------------------------------------------------
void SkinMark_leave( const SkinMarkLook &look, const Coord3D &spot, Real heading, Real radius, Color playerColor )
{
	if( TheProjectedShadowManager == NULL )		// headless, or a device without decals
		return;
	Passing passing;
	passing.look = look;
	passing.ground.spot = spot;
	passing.ground.heading = heading;
	passing.ground.hull.x = passing.ground.hull.y = radius;
	passing.ground.playerColor = playerColor;
	passing.ground.share = 1.0f;
	passing.bornMs = passing.turnedMs = Clock_Milliseconds();
	passing.heading = heading;
	passing.turnedBy = look.swing;
	passing.isSeenThere = isInSight( spot );
	s_passing.push_back( passing );
}

//-------------------------------------------------------------------------------------------------
void SkinMark_notePlacing( const Drawable *preview, Bool isLegal )
{
	for( size_t i = 0; i < s_placing.size(); ++i )
		if( s_placing[ i ].preview == preview->getID() )
		{
			s_placing[ i ].isLegal = isLegal;
			return;
		}
	const Placing fresh = { preview->getID(), isLegal };
	s_placing.push_back( fresh );
}

//-------------------------------------------------------------------------------------------------
void SkinMark_noteArea( const Object *ship, const Coord3D &middle, Real radius )
{
	if( !ship->isLocallyControlled() || !SkinMark_coversAreas() )
		return;
	const Area told = { ship->getID(), middle, radius, TheGameLogic->getFrame() };
	LogicThread::callAfterTick( [told]() {
		for( size_t i = 0; i < s_areas.size(); ++i )
			if( s_areas[ i ].ship == told.ship )
			{
				s_areas[ i ] = told;
				return;
			}
		s_areas.push_back( told );
	} );
}

//-------------------------------------------------------------------------------------------------
Bool SkinMark_coversAreas( void )
{
	std::vector<const TankSkinMark *> marks;
	TankSkin_marksAt( localLoadout(), TANK_SKIN_MARK_AREA, marks );
	return !marks.empty() && TheProjectedShadowManager != NULL;
}

//-------------------------------------------------------------------------------------------------
Bool SkinMark_replacesRings( void )
{
	std::vector<const TankSkinMark *> marks;
	TankSkin_marksAt( localLoadout(), TANK_SKIN_MARK_RING, marks );
	for( size_t i = 0; i < marks.size(); ++i )
		if( marks[ i ]->replacesRing )
			return TheProjectedShadowManager != NULL && ringsAreDrawn();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void SkinMark_update( Real tickShare )
{
	if( TheProjectedShadowManager == NULL )
		return;
	const UnsignedInt nowMs = Clock_Milliseconds();
	const SkinLoadout own = localLoadout();
	for( size_t i = 0; i < s_standing.size(); ++i )
		s_standing[ i ].isWanted = FALSE;
	standUnderSelected( own, tickShare, nowMs );
	standAtRally( own, nowMs );
	standRoundTaken( nowMs );
	standUnderPlacing( own, nowMs );
	standOverAreas( own, nowMs );
	for( size_t i = 0; i < s_standing.size(); )
	{
		if( s_standing[ i ].isWanted )
		{
			++i;
			continue;
		}
		lift( s_standing[ i ] );
		s_standing.erase( s_standing.begin() + i );
	}

	for( size_t i = 0; i < s_passing.size(); )
	{
		Passing &passing = s_passing[ i ];
		const Real age = secondsBetween( passing.bornMs, nowMs );
		show( passing, passing.look, passing.ground, age, FALSE, nowMs );
		if( age < passing.look.delay + passing.look.seconds && ( !passing.isSeenThere || isInSight( passing.ground.spot ) ) )
		{
			++i;
			continue;
		}
		lift( passing );
		s_passing.erase( s_passing.begin() + i );
	}
}

//-------------------------------------------------------------------------------------------------
void SkinMark_clear( void )
{
	for( size_t i = 0; i < s_standing.size(); ++i )
		lift( s_standing[ i ] );
	for( size_t i = 0; i < s_passing.size(); ++i )
		lift( s_passing[ i ] );
	s_standing.clear();
	s_passing.clear();
	s_placing.clear();
	s_areas.clear();
}
