// See SkinProp.h.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/SkinProp.h"

#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicThread.h"
#include "Common/ThingFactory.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"

namespace
{

struct Thrown
{
	SkinPropLook look;
	Matrix3D from;
	SkinLoadout worn;
	Color playerColor;
	UnsignedInt frame;							///< the tick the list played in
	DrawableID drawable;						///< made when its first key comes up
};

struct HeldBack
{
	DrawableID wreck;
	Real until;											///< a logic frame
};

std::vector<Thrown> s_thrown;
std::vector<HeldBack> s_heldBack;

/// Key = <seconds> <forward> <left> <up> <yaw> <pitch> <roll>, the angles in degrees
void parseKey( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	SkinPropKey key;
	key.seconds = INI::scanReal( ini->getNextToken() );
	key.at.x = INI::scanReal( ini->getNextToken() );
	key.at.y = INI::scanReal( ini->getNextToken() );
	key.at.z = INI::scanReal( ini->getNextToken() );
	INI::parseAngleReal( ini, NULL, &key.yaw, NULL );
	INI::parseAngleReal( ini, NULL, &key.pitch, NULL );
	INI::parseAngleReal( ini, NULL, &key.roll, NULL );
	std::vector<SkinPropKey> &keys = *(std::vector<SkinPropKey> *)store;
	if( !keys.empty() && key.seconds <= keys.back().seconds )
	{
		DEBUG_LOG(( "A Prop's Key at %g s comes after one at %g s, wanted them in order\n", key.seconds, keys.back().seconds ));
		throw INI_INVALID_DATA;
	}
	keys.push_back( key );
}

const FieldParse thePropFields[] =
{
	{ "Model",		INI::parseAsciiString,							NULL, offsetof( SkinPropLook, model ) },
	{ "Hidden",		INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinPropLook, hidden ) },
	{ "Bone",			INI::parseAsciiString,							NULL, offsetof( SkinPropLook, bone ) },
	{ "Trail",		INI::parseAsciiString,							NULL, offsetof( SkinPropLook, trail ) },
	{ "Offset",		INI::parseCoord3D,									NULL, offsetof( SkinPropLook, offset ) },
	{ "Key",			parseKey,														NULL, offsetof( SkinPropLook, keys ) },
	{ NULL,				NULL,																NULL, 0 }
};

Real between( Real from, Real to, Real share ) { return from + ( to - from ) * share; }

Matrix3D placeOf( const SkinPropKey &pose )
{
	Matrix3D place( 1 );
	place.Translate( pose.at.x, pose.at.y, pose.at.z );
	place.Rotate_Z( pose.yaw );
	place.Rotate_Y( -pose.pitch );
	place.Rotate_X( pose.roll );
	return place;
}

/// how much higher the ground is there than the plane the wearer stood on, so what flies far comes down on the land
Real groundOverPlane( const Matrix3D &from, const SkinPropKey &pose )
{
	Vector3 inPlane;
	Matrix3D::Transform_Vector( from, Vector3( pose.at.x, pose.at.y, 0.0f ), &inPlane );
	const Vector3 start = from.Get_Translation();
	const Real climbed = TheTerrainLogic->getGroundHeight( inPlane.X, inPlane.Y ) - TheTerrainLogic->getGroundHeight( start.X, start.Y );
	return climbed - ( inPlane.Z - start.Z );
}

DebrisDrawInterface *modelOf( Drawable &draw )
{
	for( DrawModule **module = draw.getDrawModules(); *module; ++module )
		if( DebrisDrawInterface *debris = ( *module )->getDebrisDrawInterface() )
			return debris;
	return NULL;
}

Drawable *make( const Thrown &thrown )
{
	Drawable *draw = TheThingFactory->newDrawable( TheThingFactory->findTemplate( "GenericDebris" ), DRAWABLE_STATUS_NO_SAVE );
	DebrisDrawInterface *model = draw ? modelOf( *draw ) : NULL;
	if( model == NULL )
		return draw;
	draw->setSelectable( FALSE );
	model->setProp( thrown.look.model, thrown.playerColor, TankSkin_forModel( thrown.worn, thrown.look.model.str(), TANK_SKIN_LOOK ), thrown.look.hidden );
	const ParticleSystemTemplate *trail = TheParticleSystemManager->findTemplate( thrown.look.trail );
	if( trail )
		TheParticleSystemManager->createParticleSystem( trail )->attachToDrawable( draw );
	return draw;
}

void show( Drawable &draw, Bool isShown )
{
	draw.setDrawableHidden( !isShown );
	draw.setShadowsEnabled( isShown );
}

void place( Drawable &draw, const Thrown &thrown, const SkinPropKey &pose )
{
	Matrix3D at = thrown.from;
	if( thrown.look.bone.isEmpty() )
	{
		at.Adjust_Z_Translation( groundOverPlane( thrown.from, pose ) );
		at.postMul( placeOf( pose ) );
		at.Translate( thrown.look.offset.x, thrown.look.offset.y, thrown.look.offset.z );
	}
	else if( DebrisDrawInterface *model = modelOf( draw ) )
		model->bendBone( thrown.look.bone, placeOf( pose ) );
	draw.setTransformMatrix( &at );
	// it has no object to be in the fog for it
	show( draw, ThePartitionManager->getShroudStatusForPlayer( TheObserverCamera.getShroudPlayerIndex(), draw.getPosition() ) == CELLSHROUD_CLEAR );
}

void takeAway( const Thrown &thrown )
{
	if( Drawable *draw = TheGameClient->findDrawableByID( thrown.drawable ) )
		TheGameClient->destroyDrawable( draw );
}

/// shown again once its time is over
Bool isOver( const HeldBack &held, Real frame )
{
	if( frame < held.until )
		return FALSE;
	if( Drawable *wreck = TheGameClient->findDrawableByID( held.wreck ) )
		show( *wreck, TRUE );
	return TRUE;
}

}  // namespace

const FieldParse *const THE_SKIN_PROP_FIELDS = thePropFields;

//-------------------------------------------------------------------------------------------------
Bool SkinProp_at( const SkinPropLook &look, Real seconds, SkinPropKey &pose )
{
	const std::vector<SkinPropKey> &keys = look.keys;
	if( keys.empty() || seconds < keys.front().seconds || seconds >= keys.back().seconds )
		return FALSE;
	size_t next = 1;
	while( keys[ next ].seconds <= seconds )
		++next;
	const SkinPropKey &from = keys[ next - 1 ], &to = keys[ next ];
	const Real share = ( seconds - from.seconds ) / ( to.seconds - from.seconds );
	pose.seconds = seconds;
	pose.at.x = between( from.at.x, to.at.x, share );
	pose.at.y = between( from.at.y, to.at.y, share );
	pose.at.z = between( from.at.z, to.at.z, share );
	pose.yaw = between( from.yaw, to.yaw, share );
	pose.pitch = between( from.pitch, to.pitch, share );
	pose.roll = between( from.roll, to.roll, share );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void SkinProp_throw( const SkinPropLook &look, const Matrix3D &from, SkinLoadout worn, Color playerColor )
{
	if( TheGlobalData->m_headless )
		return;		// no picture comes to move it
	const Thrown thrown = { look, from, worn, playerColor, TheGameLogic->getFrame(), INVALID_DRAWABLE_ID };
	s_thrown.push_back( thrown );
}

//-------------------------------------------------------------------------------------------------
void SkinProp_holdBack( Drawable *wreck, Real seconds )
{
	if( TheGlobalData->m_headless )
		return;
	// ponytail: a game saved in that moment keeps the wreck hidden until it goes; a flag of the drawable's own if somebody minds
	show( *wreck, FALSE );
	if( seconds <= 0.0f )
		return;
	const HeldBack held = { wreck->getID(), TheGameLogic->getFrame() + seconds * LOGICFRAMES_PER_GAME_SECOND_REAL };
	LogicThread::callAfterTick( [held]() { s_heldBack.push_back( held ); } );
}

//-------------------------------------------------------------------------------------------------
void SkinProp_update( Real tickShare )
{
	const Real frame = TheGameLogic->getFrame() + tickShare - 1.0f;		// as the units are drawn, between the last tick and this one
	for( size_t i = 0; i < s_heldBack.size(); )
	{
		if( isOver( s_heldBack[ i ], frame ) )
			s_heldBack.erase( s_heldBack.begin() + i );
		else
			++i;
	}

	for( size_t i = 0; i < s_thrown.size(); )
	{
		Thrown &thrown = s_thrown[ i ];
		const Real seconds = max( 0.0f, frame - thrown.frame ) * GAME_SECONDS_PER_LOGICFRAME_REAL;
		SkinPropKey pose;
		if( seconds >= thrown.look.keys.back().seconds )
		{
			takeAway( thrown );
			s_thrown.erase( s_thrown.begin() + i );
			continue;
		}
		if( SkinProp_at( thrown.look, seconds, pose ) )
		{
			Drawable *draw = TheGameClient->findDrawableByID( thrown.drawable );
			if( draw == NULL )
				draw = make( thrown );
			thrown.drawable = draw->getID();
			place( *draw, thrown, pose );
		}
		++i;
	}
}

//-------------------------------------------------------------------------------------------------
void SkinProp_clear( void )
{
	for( size_t i = 0; i < s_thrown.size(); ++i )
		takeAway( s_thrown[ i ] );
	s_thrown.clear();
	s_heldBack.clear();
}
