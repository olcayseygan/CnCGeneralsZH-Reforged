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

// FILE: SwarmStrikeSpecialPower.cpp /////////////////////////////////////////////////////////////
//
// Turkiye's loitering munitions.  A nuke burns one spot; this spends one munition on each of the
// most expensive targets in a wide circle, so a spread-out army hurts more than a packed base.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/SwarmStrikeSpecialPower.h"

// ------------------------------------------------------------------------------------------------
SwarmStrikeSpecialPowerModuleData::SwarmStrikeSpecialPowerModuleData( void )
{
	m_radius = 0.0f;
	m_targetCount = 1;
	m_repeatTargets = FALSE;
	m_weapon = NULL;
	m_targetFX = NULL;
}

// ------------------------------------------------------------------------------------------------
static void parseUpgradeTargetCount( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	SwarmStrikeSpecialPowerModuleData::UpgradeTargetCount up;
	up.m_count = INI::scanInt( parseSciencesThenValue( ini, &up.m_sciences ).str() );
	((std::vector<SwarmStrikeSpecialPowerModuleData::UpgradeTargetCount> *)store)->push_back( up );
}

// ------------------------------------------------------------------------------------------------
/*static*/ void SwarmStrikeSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	SpecialPowerModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "Radius",				INI::parseReal,						NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_radius ) },
		{ "TargetCount",	INI::parseInt,						NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_targetCount ) },
		{ "UpgradeTargetCount",	parseUpgradeTargetCount,	NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_upgradeTargetCount ) },
		{ "RepeatTargets",	INI::parseBool,					NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_repeatTargets ) },
		{ "Weapon",				INI::parseWeaponTemplate,	NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_weapon ) },
		{ "TargetFX",			INI::parseFXList,					NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_targetFX ) },
		{ "Drone",				INI::parseAsciiString,		NULL, offsetof( SwarmStrikeSpecialPowerModuleData, m_droneName ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

// ------------------------------------------------------------------------------------------------
SwarmStrikeSpecialPower::SwarmStrikeSpecialPower( Thing *thing, const ModuleData *moduleData )
												: SpecialPowerModule( thing, moduleData )
{
}

// ------------------------------------------------------------------------------------------------
SwarmStrikeSpecialPower::~SwarmStrikeSpecialPower( void )
{
}

// ------------------------------------------------------------------------------------------------
/** One shot, at the target or else at the point: the Weapon, or a Drone scrambled from the
	* building's runways, which flies there and dives in. */
// ------------------------------------------------------------------------------------------------
static void fireShot( const SwarmStrikeSpecialPowerModuleData *data, Object *source, Object *target, const Coord3D *pos )
{
	if( data->m_droneName.isEmpty() )
	{
		if( target )
			TheWeaponStore->createAndFireTempWeapon( data->m_weapon, source, target );
		else
			TheWeaponStore->createAndFireTempWeapon( data->m_weapon, source, pos );
		return;
	}

	static NameKeyType parkingKey = TheNameKeyGenerator->nameToKey( "ParkingPlaceBehavior" );
	ParkingPlaceBehavior *airfield = (ParkingPlaceBehavior *)source->findUpdateModule( parkingKey );
	airfield->scramble( TheThingFactory->findTemplate( data->m_droneName ), target ? target->getID() : INVALID_ID,
		target ? target->getPosition() : pos );
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if( getObject()->isDisabled() )
		return;

	SpecialPowerModule::doSpecialPowerAtLocation( loc, angle, commandOptions );

	const SwarmStrikeSpecialPowerModuleData *data = getSwarmStrikeSpecialPowerModuleData();
	const SwarmStrikeSpecialPowerModuleData::UpgradeTargetCount *up =
		findFirstOwnedEntry( getObject()->getControllingPlayer(), data->m_upgradeTargetCount );
	const Int targetCount = up ? up->m_count : data->m_targetCount;

	// a loitering swarm: every drone goes up for the click, and the update picks the targets over it
	static const NameKeyType loiterKey = TheNameKeyGenerator->nameToKey( "SwarmStrikeUpdate" );
	SwarmStrikeUpdate *loiter = (SwarmStrikeUpdate *)getObject()->findUpdateModule( loiterKey );
	if( loiter && !data->m_droneName.isEmpty() )
	{
		for( Int shot = 0; shot < targetCount; ++shot )
			fireShot( data, getObject(), NULL, loc );
		loiter->startSwarm( loc, targetCount, data->m_radius );
		DEBUG_LOG(( "SWARM '%s' frame %d sends %d to loiter over (%.0f,%.0f)\n", getPowerName().str(),
			TheGameLogic->getFrame(), targetCount, loc->x, loc->y ));
		return;
	}

	std::vector<Object*> targets;
	Weapon_findMostValuableEnemies( getObject(), loc, data->m_radius, targetCount, targets );

	for( std::vector<Object*>::iterator it = targets.begin(); it != targets.end(); ++it )
	{
		DEBUG_LOG(( "SWARM '%s' picks '%s' %d\n", getPowerName().str(), (*it)->getTemplate()->getName().str(), (*it)->getID() ));
		FXList::doFXPos( data->m_targetFX, (*it)->getPosition() );
		fireShot( data, getObject(), *it, NULL );
	}

	// the spare shots: round the same targets again, dearest first, or at the click when none stood there
	if( data->m_repeatTargets )
		for( Int shot = (Int)targets.size(); shot < targetCount; ++shot )
			fireShot( data, getObject(), targets.empty() ? NULL : targets[ shot % targets.size() ], loc );
	DEBUG_LOG(( "SWARM '%s' frame %d sends %d at %d targets around (%.0f,%.0f)\n", getPowerName().str(),
		TheGameLogic->getFrame(), targetCount, (Int)targets.size(), loc->x, loc->y ));
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if( getObject()->isDisabled() )
		return;

	doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SwarmStrikeSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	SpecialPowerModule::xfer( xfer );
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeSpecialPower::loadPostProcess( void )
{
	SpecialPowerModule::loadPostProcess();
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// SwarmStrikeUpdate
///////////////////////////////////////////////////////////////////////////////////////////////////

/// a drone the launch scrambled is looked for this long; the scramble sends the last within 5 s
static const Int SWARM_FIND_GAME_SECONDS = 10;
/// a drone this many times LoiterRadius from the aim is over it
static const Real SWARM_OVER_AIM_FACTOR = 1.5f;
/// a dive weighs this many of the dearest enemies round the aim
static const Int SWARM_DIVE_CANDIDATES = 64;
/// a base defence round the aim counts this many times its price: the swarm takes the guns down first
static const Int SWARM_DEFENCE_WEIGHT = 2;

enum SwarmDroneState
{
	SWARM_DRONE_ROLLING,		///< on the runway or in the takeoff, holding the scramble's order
	SWARM_DRONE_CIRCLING,
	SWARM_DRONE_SENT				///< diving; its own kamikaze retarget looks after it now
};

// ------------------------------------------------------------------------------------------------
SwarmStrikeUpdateModuleData::SwarmStrikeUpdateModuleData( void )
{
	m_loiterTime.setRaw( 30000 );
	m_diveInterval.setRaw( 3000 );
	m_loiterRadius = 150.0f;
	m_overrideScience = SCIENCE_INVALID;
}

// ------------------------------------------------------------------------------------------------
/*static*/ void SwarmStrikeUpdateModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	ModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "LoiterTime",				SPEED_FIELD( SwarmStrikeUpdateModuleData, m_loiterTime ) },
		{ "DiveInterval",			SPEED_FIELD( SwarmStrikeUpdateModuleData, m_diveInterval ) },
		{ "LoiterRadius",			INI::parseReal,			NULL, offsetof( SwarmStrikeUpdateModuleData, m_loiterRadius ) },
		{ "OverrideScience",	INI::parseScience,	NULL, offsetof( SwarmStrikeUpdateModuleData, m_overrideScience ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

// ------------------------------------------------------------------------------------------------
SwarmStrikeUpdate::SwarmStrikeUpdate( Thing *thing, const ModuleData *moduleData )
									: SpecialPowerUpdateModule( thing, moduleData )
{
	m_aim.zero();
	m_radius = 0.0f;
	m_expected = 0;
	m_found = 0;
	m_findUntil = 0;
	m_loiterEnd = 0;
	m_nextDive = 0;
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

// ------------------------------------------------------------------------------------------------
SwarmStrikeUpdate::~SwarmStrikeUpdate( void )
{
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::startSwarm( const Coord3D *loc, Int count, Real radius )
{
	// a swarm still up when the next is called (a script's ready frame) is left to its own retargets
	m_drones.clear();
	m_struck.clear();
	m_aim = *loc;
	m_radius = radius;
	m_expected = count;
	m_found = 0;
	m_findUntil = TheGameLogic->getFrame() + SWARM_FIND_GAME_SECONDS * LOGICFRAMES_PER_GAME_SECOND;
	m_loiterEnd = 0;
	m_nextDive = 0;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

// ------------------------------------------------------------------------------------------------
Bool SwarmStrikeUpdate::isActive() const
{
	return m_expected > 0;
}

// ------------------------------------------------------------------------------------------------
Bool SwarmStrikeUpdate::doesSpecialPowerHaveOverridableDestination() const
{
	const ScienceType science = getSwarmStrikeUpdateModuleData()->m_overrideScience;
	const Player *player = getObject()->getControllingPlayer();
	return science != SCIENCE_INVALID && player && player->hasScience( science );
}

// ------------------------------------------------------------------------------------------------
Bool SwarmStrikeUpdate::doesSpecialPowerHaveOverridableDestinationActive() const
{
	return isActive() && doesSpecialPowerHaveOverridableDestination();
}

// ------------------------------------------------------------------------------------------------
/** The drones still circling, and those yet to come up, go round the new aim; a dive under way keeps
	* its target.  The loiter clock runs on. */
// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::setSpecialPowerOverridableDestination( const Coord3D *loc )
{
	if( !doesSpecialPowerHaveOverridableDestinationActive() )
		return;
	m_aim = *loc;
	DEBUG_LOG(( "SWARM frame %d aim moved to (%.0f,%.0f)\n", TheGameLogic->getFrame(), loc->x, loc->y ));
}

// ------------------------------------------------------------------------------------------------
struct SwarmFind
{
	ObjectID producer;
	std::vector<ObjectID> ids;
};

static void collectSwarmDrone( Object *obj, void *userData )
{
	SwarmFind *find = (SwarmFind *)userData;
	if( obj->getProducerID() == find->producer && !obj->isEffectivelyDead() &&
			obj->getAI() && obj->getAI()->getJetAIUpdate() )
		find->ids.push_back( obj->getID() );
}

// ------------------------------------------------------------------------------------------------
/** The scramble makes the drones over a few seconds (ParkingPlaceBehavior::launchScramble): the jets
	* this building produced that the swarm does not hold yet join it, in ObjectID order. */
// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::findDrones( void )
{
	SwarmFind find;
	find.producer = getObject()->getID();
	getObject()->getControllingPlayer()->iterateObjects( collectSwarmDrone, &find );
	std::sort( find.ids.begin(), find.ids.end() );
	for( std::vector<ObjectID>::const_iterator it = find.ids.begin(); it != find.ids.end() && m_found < m_expected; ++it )
	{
		Bool known = FALSE;
		for( std::vector<Drone>::const_iterator d = m_drones.begin(); d != m_drones.end(); ++d )
			known = known || d->m_id == *it;
		if( known )
			continue;
		Drone drone;
		drone.m_id = *it;
		drone.m_state = SWARM_DRONE_ROLLING;
		m_drones.push_back( drone );
		++m_found;
	}
}

// ------------------------------------------------------------------------------------------------
/** Round the aim, LoiterRadius out: a point a quarter turn on from the drone's own bearing, which it
	* never reaches before the next one, so it keeps flying the circle.  Its kamikaze area is the aim,
	* so a drone whose swarm is gone dives on what is there by itself (JetAIUpdate::update). */
// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::circle( Object *drone )
{
	const Real radius = getSwarmStrikeUpdateModuleData()->m_loiterRadius;
	Real dx = drone->getPosition()->x - m_aim.x;
	Real dy = drone->getPosition()->y - m_aim.y;
	Real len = sqrtf( dx * dx + dy * dy );
	if( len < 1.0f )
	{
		dx = 1.0f;
		dy = 0.0f;
		len = 1.0f;
	}
	Coord3D next;
	next.x = m_aim.x - dy / len * radius;
	next.y = m_aim.y + dx / len * radius;
	next.z = m_aim.z;

	JetAIUpdate *jet = drone->getAI()->getJetAIUpdate();
	jet->friend_setKamikazeArea( &m_aim );
	jet->aiMoveToPosition( &next, CMD_FROM_SCRIPT );
}

// ------------------------------------------------------------------------------------------------
struct SwarmRanked
{
	Int score;
	Object *obj;
};

static Bool swarmRanksAbove( const SwarmRanked &a, const SwarmRanked &b )
{
	if( a.score != b.score )
		return a.score > b.score;
	return a.obj->getID() < b.obj->getID();
}

/** The enemies within Radius of the aim, best first: by price, a base defence's counted
	* SWARM_DEFENCE_WEIGHT times, ties on ObjectID. */
void SwarmStrikeUpdate::rankTargets( std::vector<Object*> &ranked ) const
{
	Weapon_findMostValuableEnemies( getObject(), &m_aim, m_radius, SWARM_DIVE_CANDIDATES, ranked );
	std::vector<SwarmRanked> scored;
	for( std::vector<Object*>::const_iterator it = ranked.begin(); it != ranked.end(); ++it )
	{
		SwarmRanked r;
		r.obj = *it;
		r.score = (*it)->getTemplate()->calcCostToBuild( (*it)->getControllingPlayer() );
		if( (*it)->isKindOf( KINDOF_FS_BASE_DEFENSE ) )
			r.score *= SWARM_DEFENCE_WEIGHT;
		scored.push_back( r );
	}
	std::sort( scored.begin(), scored.end(), swarmRanksAbove );
	for( size_t i = 0; i < scored.size(); ++i )
		ranked[ i ] = scored[ i ].obj;
}

// ------------------------------------------------------------------------------------------------
/** One drone down on the best of ranked, the enemies round the aim best first: one no drone of this
	* swarm has struck yet, else one no live drone is on, else the best; FALSE with nobody there.  A
	* script's order, as the scramble gives, so it chases. */
// ------------------------------------------------------------------------------------------------
Bool SwarmStrikeUpdate::dive( Object *drone, const std::vector<Object*> &ranked, std::vector<ObjectID> &headings )
{
	Object *unstruck = NULL;
	Object *unclaimed = NULL;
	for( std::vector<Object*>::const_iterator it = ranked.begin(); it != ranked.end() && unstruck == NULL; ++it )
	{
		if( std::find( headings.begin(), headings.end(), (*it)->getID() ) != headings.end() )
			continue;
		if( unclaimed == NULL )
			unclaimed = *it;
		if( std::find( m_struck.begin(), m_struck.end(), (*it)->getID() ) == m_struck.end() )
			unstruck = *it;
	}
	Object *pick = unstruck ? unstruck : unclaimed ? unclaimed : ranked.empty() ? NULL : ranked.front();
	if( pick == NULL )
		return FALSE;

	JetAIUpdate *jet = drone->getAI()->getJetAIUpdate();
	jet->friend_setKamikazeArea( &m_aim );
	jet->aiAttackObject( pick, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT );
	headings.push_back( pick->getID() );
	if( std::find( m_struck.begin(), m_struck.end(), pick->getID() ) == m_struck.end() )
		m_struck.push_back( pick->getID() );
	DEBUG_LOG(( "SWARM frame %d drone %d dives on '%s' %d\n", TheGameLogic->getFrame(), drone->getID(),
		pick->getTemplate()->getName().str(), pick->getID() ));
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
UpdateSleepTime SwarmStrikeUpdate::update( void )
{
	if( m_expected <= 0 )
		return UPDATE_SLEEP_FOREVER;

	const SwarmStrikeUpdateModuleData *data = getSwarmStrikeUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Player *owner = getObject()->getControllingPlayer();

	if( m_found < m_expected && now <= m_findUntil )
		findDrones();

	// the dead, and any a capture left with the old owner, leave the swarm
	std::vector<Object*> drones;
	std::vector<ObjectID> headings;
	for( std::vector<Drone>::iterator it = m_drones.begin(); it != m_drones.end(); )
	{
		Object *drone = TheGameLogic->findObjectByID( it->m_id );
		if( drone == NULL || drone->isEffectivelyDead() || drone->getControllingPlayer() != owner )
		{
			it = m_drones.erase( it );
			continue;
		}
		if( it->m_state == SWARM_DRONE_SENT )
			headings.push_back( drone->getAI()->getJetAIUpdate()->friend_getKamikazeTargetID() );
		drones.push_back( drone );
		++it;
	}

	// up: off the scramble's order and onto the circle; then round it again every quarter game second
	const UnsignedInt circleFrames = max( 1, LOGICFRAMES_PER_GAME_SECOND / 4 );
	Int unsent = m_expected - m_found;
	Bool over = FALSE;
	const Real overRadius = data->m_loiterRadius * SWARM_OVER_AIM_FACTOR;
	for( size_t i = 0; i < m_drones.size(); ++i )
	{
		Drone &d = m_drones[ i ];
		if( d.m_state == SWARM_DRONE_SENT )
			continue;
		++unsent;
		if( d.m_state == SWARM_DRONE_ROLLING && drones[ i ]->isSignificantlyAboveTerrain() )
		{
			d.m_state = SWARM_DRONE_CIRCLING;
			circle( drones[ i ] );
		}
		else if( d.m_state == SWARM_DRONE_CIRCLING && now % circleFrames == 0 )
			circle( drones[ i ] );

		if( d.m_state == SWARM_DRONE_CIRCLING )
		{
			const Real dx = drones[ i ]->getPosition()->x - m_aim.x;
			const Real dy = drones[ i ]->getPosition()->y - m_aim.y;
			over = over || dx * dx + dy * dy <= overRadius * overRadius;
		}
	}

	if( m_loiterEnd == 0 && over )
	{
		m_loiterEnd = now + data->m_loiterTime.get();
		m_nextDive = now + data->m_diveInterval.get();
		DEBUG_LOG(( "SWARM frame %d over the aim, %d to come down by frame %d\n", now, unsent, m_loiterEnd ));
	}

	// a wave: enough that the rest go in the waves left, the last at the loiter's end
	if( m_loiterEnd != 0 && now >= m_nextDive )
	{
		const UnsignedInt interval = max( 1u, data->m_diveInterval.get() );
		const Bool last = now >= m_loiterEnd;
		const Int wavesLeft = last ? 1 : (Int)( ( m_loiterEnd - now ) / interval ) + 1;
		Int wave = ( unsent + wavesLeft - 1 ) / wavesLeft;

		std::vector<Object*> found;
		rankTargets( found );
		for( size_t i = 0; i < m_drones.size() && wave > 0; ++i )
		{
			Drone &d = m_drones[ i ];
			// one still rolling waits for the air: an attack order on the ground restarts its takeoff
			if( d.m_state != SWARM_DRONE_CIRCLING )
				continue;
			if( !dive( drones[ i ], found, headings ) )
			{
				if( !last )
					break;
				// nothing there at the end: into the aim, as a swarm with no target always went
				JetAIUpdate *jet = drones[ i ]->getAI()->getJetAIUpdate();
				jet->friend_setKamikazeArea( &m_aim );
				jet->aiAttackPosition( &m_aim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT );
			}
			d.m_state = SWARM_DRONE_SENT;
			--wave;
		}
		m_nextDive = now + interval;
	}

	// done once every drone is down or gone and no more can come up
	Bool waiting = m_found < m_expected && now <= m_findUntil;
	for( std::vector<Drone>::const_iterator it = m_drones.begin(); it != m_drones.end(); ++it )
		waiting = waiting || it->m_state != SWARM_DRONE_SENT;
	if( !waiting )
	{
		DEBUG_LOG(( "SWARM frame %d done\n", now ));
		m_drones.clear();
		m_expected = 0;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: the targets struck */
// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	SpecialPowerUpdateModule::xfer( xfer );

	UnsignedShort count = (UnsignedShort)m_drones.size();
	xfer->xferUnsignedShort( &count );
	if( xfer->getXferMode() == XFER_LOAD )
		m_drones.resize( count );
	for( UnsignedShort i = 0; i < count; ++i )
	{
		xfer->xferObjectID( &m_drones[ i ].m_id );
		xfer->xferInt( &m_drones[ i ].m_state );
	}
	xfer->xferCoord3D( &m_aim );
	xfer->xferReal( &m_radius );
	xfer->xferInt( &m_expected );
	xfer->xferInt( &m_found );
	xfer->xferUnsignedInt( &m_findUntil );
	xfer->xferUnsignedInt( &m_loiterEnd );
	xfer->xferUnsignedInt( &m_nextDive );

	UnsignedShort struck = (UnsignedShort)m_struck.size();
	if( version >= 2 )
		xfer->xferUnsignedShort( &struck );
	else
		struck = 0;
	if( xfer->getXferMode() == XFER_LOAD )
		m_struck.resize( struck );
	for( UnsignedShort i = 0; i < struck; ++i )
		xfer->xferObjectID( &m_struck[ i ] );
}

// ------------------------------------------------------------------------------------------------
void SwarmStrikeUpdate::loadPostProcess( void )
{
	SpecialPowerUpdateModule::loadPostProcess();
}
