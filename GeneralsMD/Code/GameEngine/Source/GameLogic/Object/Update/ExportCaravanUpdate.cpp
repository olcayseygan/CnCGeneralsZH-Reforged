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

// FILE: ExportCaravanUpdate.cpp //////////////////////////////////////////////////////////////////
//
// The export caravan's route and pay.  It reads logic state (players, their objects, positions,
// the truck's AI) and writes the truck's own orders, its player's money and, as a write only, the
// money text.  The destination is the farthest post, ties going to the lower ObjectID, so the pick
// does not hang on the player's object list order, which a load can change.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ExportCaravanUpdate.h"

//-------------------------------------------------------------------------------------------------
ExportCaravanUpdateModuleData::ExportCaravanUpdateModuleData()
{
	m_alliedPosts = TRUE;
	m_baseAmount = 100;
	m_amountPerDistance = 0.25f;
	m_maximumAmount = 0;
	m_minimumDistance = 300.0f;
	m_deliveryRadius = 30.0f;
	m_tripsBeforeRemoval = 0;
	m_scanDelay.setRaw( 500 );
	m_idleResumeDelay.setRaw( 3000 );
	m_arrivalFX = NULL;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void ExportCaravanUpdateModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "TradeObjects",				INI::parseAsciiStringVectorAppend,	NULL, offsetof( ExportCaravanUpdateModuleData, m_tradeObjects ) },
		{ "AlliedPosts",				INI::parseBool,											NULL, offsetof( ExportCaravanUpdateModuleData, m_alliedPosts ) },
		{ "BaseAmount",					INI::parseInt,											NULL, offsetof( ExportCaravanUpdateModuleData, m_baseAmount ) },
		{ "AmountPerDistance",	INI::parseReal,											NULL, offsetof( ExportCaravanUpdateModuleData, m_amountPerDistance ) },
		{ "MaximumAmount",			INI::parseInt,											NULL, offsetof( ExportCaravanUpdateModuleData, m_maximumAmount ) },
		{ "MinimumDistance",		INI::parseReal,											NULL, offsetof( ExportCaravanUpdateModuleData, m_minimumDistance ) },
		{ "DeliveryRadius",			INI::parseReal,											NULL, offsetof( ExportCaravanUpdateModuleData, m_deliveryRadius ) },
		{ "TripsBeforeRemoval",	INI::parseInt,											NULL, offsetof( ExportCaravanUpdateModuleData, m_tripsBeforeRemoval ) },
		{ "ScanDelay",					SPEED_FIELD( ExportCaravanUpdateModuleData, m_scanDelay ) },
		{ "IdleResumeDelay",		SPEED_FIELD( ExportCaravanUpdateModuleData, m_idleResumeDelay ) },
		{ "ArrivalFX",					INI::parseFXList,										NULL, offsetof( ExportCaravanUpdateModuleData, m_arrivalFX ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
ExportCaravanUpdate::ExportCaravanUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_destinationID = INVALID_ID;
	m_legStart.zero();
	m_idleSinceFrame = 0;
	m_trips = 0;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
ExportCaravanUpdate::~ExportCaravanUpdate( void )
{
}

//-------------------------------------------------------------------------------------------------
static Bool mutualAllies( const Player *a, const Player *b )
{
	return a->getRelationship( b->getDefaultTeam() ) == ALLIES && b->getRelationship( a->getDefaultTeam() ) == ALLIES;
}

//-------------------------------------------------------------------------------------------------
/** post is a finished, live trade post of player's, or of a mutual ally's when AlliedPosts allows */
Bool ExportCaravanUpdate::isPostFor( const Object *post, const Player *player ) const
{
	if( post == getObject() || post->isEffectivelyDead() || post->isDestroyed()
			|| post->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || post->testStatus( OBJECT_STATUS_SOLD ) )
		return FALSE;

	const Player *owner = post->getControllingPlayer();
	if( !owner )
		return FALSE;
	const ExportCaravanUpdateModuleData *data = getExportCaravanUpdateModuleData();
	if( owner != player && !( data->m_alliedPosts && mutualAllies( owner, player ) ) )
		return FALSE;

	for( size_t i = 0; i < data->m_tradeObjects.size(); ++i )
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate( data->m_tradeObjects[ i ], FALSE );
		if( tt && post->getTemplate()->isEquivalentTo( tt ) )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
struct CaravanPick
{
	const ExportCaravanUpdate *caravan;
	const Player *player;
	Coord3D from;
	Real minDistSqr;
	Real bestDistSqr;
	Object *best;
	Bool (ExportCaravanUpdate::*isPost)( const Object *, const Player * ) const;
};

//-------------------------------------------------------------------------------------------------
static void considerPost( Object *post, void *userData )
{
	CaravanPick *pick = (CaravanPick *)userData;
	if( !( pick->caravan->*pick->isPost )( post, pick->player ) )
		return;
	const Real dx = post->getPosition()->x - pick->from.x;
	const Real dy = post->getPosition()->y - pick->from.y;
	const Real d = dx * dx + dy * dy;
	if( d < pick->minDistSqr )
		return;
	if( !pick->best || d > pick->bestDistSqr || ( d == pick->bestDistSqr && post->getID() < pick->best->getID() ) )
	{
		pick->best = post;
		pick->bestDistSqr = d;
	}
}

//-------------------------------------------------------------------------------------------------
/** the farthest post from the truck, at least MinimumDistance away, or NULL */
Object *ExportCaravanUpdate::pickDestination( const Player *player ) const
{
	const ExportCaravanUpdateModuleData *data = getExportCaravanUpdateModuleData();
	CaravanPick pick;
	pick.caravan = this;
	pick.player = player;
	pick.from = *getObject()->getPosition();
	pick.minDistSqr = data->m_minimumDistance * data->m_minimumDistance;
	pick.bestDistSqr = 0.0f;
	pick.best = NULL;
	pick.isPost = &ExportCaravanUpdate::isPostFor;

	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *other = ThePlayerList->getNthPlayer( i );
		if( other == player || ( data->m_alliedPosts && mutualAllies( other, player ) ) )
			other->iterateObjects( considerPost, &pick );
	}
	return pick.best;
}

//-------------------------------------------------------------------------------------------------
/** head for post: to the near edge of it, so the goal is open ground and inside the arrival reach */
void ExportCaravanUpdate::driveTo( const Object *post )
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if( !ai )
		return;

	const Coord3D *at = post->getPosition();
	Coord3D goal = *at;
	const Real dx = obj->getPosition()->x - at->x;
	const Real dy = obj->getPosition()->y - at->y;
	const Real len = sqrtf( dx * dx + dy * dy );
	if( len > 0.0f )
	{
		const Real edge = post->getGeometryInfo().getBoundingCircleRadius() + getExportCaravanUpdateModuleData()->m_deliveryRadius * 0.5f;
		goal.x += dx / len * edge;
		goal.y += dy / len * edge;
	}
	ai->aiMoveToPosition( &goal, CMD_FROM_AI );
	m_idleSinceFrame = 0;
}

//-------------------------------------------------------------------------------------------------
void ExportCaravanUpdate::startLeg( const Player *player )
{
	m_legStart = *getObject()->getPosition();
	m_idleSinceFrame = 0;
	const Object *post = pickDestination( player );
	m_destinationID = post ? post->getID() : INVALID_ID;
	if( post )
		driveTo( post );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime ExportCaravanUpdate::update( void )
{
	const ExportCaravanUpdateModuleData *data = getExportCaravanUpdateModuleData();
	Object *obj = getObject();
	if( obj->isEffectivelyDead() )
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt scan = (UnsignedInt)data->m_scanDelay;
	const UpdateSleepTime sleep = UPDATE_SLEEP( scan > 0 ? scan : 1 );

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if( !ai )
		return UPDATE_SLEEP_FOREVER;

	Player *player = obj->getControllingPlayer();
	if( !player || obj->isNeutralControlled() )
		return sleep;

	// carried in something: the leg waits, and the drive counts from where the leg began
	if( obj->getContainedBy() )
		return sleep;

	const Object *post = TheGameLogic->findObjectByID( m_destinationID );
	if( !post || !isPostFor( post, player ) )
	{
		if( m_destinationID == INVALID_ID )
		{
			// no leg yet: let it leave the factory and finish what it was told first
			if( ai->isIdle() )
				startLeg( player );
		}
		else
		{
			// its post went (destroyed, sold, captured): another one, and the drive so far still counts
			post = pickDestination( player );
			m_destinationID = post ? post->getID() : INVALID_ID;
			if( post )
				driveTo( post );
		}
		return sleep;
	}

	const Coord3D *pos = obj->getPosition();
	const Real px = pos->x - post->getPosition()->x;
	const Real py = pos->y - post->getPosition()->y;
	const Real reach = post->getGeometryInfo().getBoundingCircleRadius() + data->m_deliveryRadius;
	if( px * px + py * py <= reach * reach )
	{
		const Real lx = pos->x - m_legStart.x;
		const Real ly = pos->y - m_legStart.y;
		const Real leg = sqrtf( lx * lx + ly * ly );
		if( leg >= data->m_minimumDistance )
		{
			Int amount = data->m_baseAmount + (Int)( leg * data->m_amountPerDistance );
			if( data->m_maximumAmount > 0 && amount > data->m_maximumAmount )
				amount = data->m_maximumAmount;
			if( amount > 0 )
			{
				const UnsignedInt paid = player->earnIncome( (UnsignedInt)amount, FALSE );
				Coord3D textPos = *pos;
				textPos.z += 10.0f;
				TheInGameUI->addMoneyText( (Int)paid, &textPos, player );
				FXList::doFXObj( data->m_arrivalFX, obj );
				DEBUG_LOG(( "EXPORT CARAVAN frame %d player %d truck %d leg %.0f paid %u\n", TheGameLogic->getFrame(),
					player->getPlayerIndex(), obj->getID(), leg, paid ));
			}
			++m_trips;
			if( data->m_tripsBeforeRemoval > 0 && m_trips >= data->m_tripsBeforeRemoval )
			{
				TheGameLogic->destroyObject( obj );
				return UPDATE_SLEEP_FOREVER;
			}
		}
		startLeg( player );
		return sleep;
	}

	// an order of its player's (or a blocked road) left it standing: take the leg up again after a while
	if( ai->isIdle() )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if( m_idleSinceFrame == 0 )
			m_idleSinceFrame = now > 0 ? now : 1;
		else if( now - m_idleSinceFrame >= (UnsignedInt)data->m_idleResumeDelay )
			driveTo( post );
	}
	else
		m_idleSinceFrame = 0;

	return sleep;
}

//-------------------------------------------------------------------------------------------------
void ExportCaravanUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void ExportCaravanUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferObjectID( &m_destinationID );
	xfer->xferCoord3D( &m_legStart );
	xfer->xferUnsignedInt( &m_idleSinceFrame );
	xfer->xferInt( &m_trips );
}

//-------------------------------------------------------------------------------------------------
void ExportCaravanUpdate::loadPostProcess( void )
{
	UpdateModule::loadPostProcess();
}
