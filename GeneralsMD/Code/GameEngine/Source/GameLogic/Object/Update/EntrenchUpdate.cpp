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

// FILE: EntrenchUpdate.cpp ///////////////////////////////////////////////////////////////////////
//
// A soldier that stands still digs in.  It reads only logic state (its position, its container,
// its player's upgrades, the frame) and writes only its own body's damage scalar and its own
// weapon bonus condition.  The scalar goes on and comes off as a pair (s, then 1/s), as Hold the
// Line's does (Player::applyBattlePlanBonusesForObject), and the body saves it.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#define DEFINE_WEAPONBONUSCONDITION_NAMES	// TheWeaponBonusNames, for BonusCondition

#include "GameLogic/Weapon.h"
#include "Common/Player.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/EntrenchUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"

// a soldier sliding faster than this (distance a frame) is moving, whatever its spot says
static const Real ENTRENCH_MOVING_SPEED = 0.1f;

//-------------------------------------------------------------------------------------------------
/** how often the soldier looks at itself: half a game second, read every time (the speed is per match) */
static UnsignedInt entrenchPollFrames( void )
{
	const UnsignedInt frames = LOGICFRAMES_PER_GAME_SECOND / 2;
	return frames > 0 ? frames : 1;
}

//-------------------------------------------------------------------------------------------------
EntrenchUpdateModuleData::EntrenchUpdateModuleData()
{
	m_digInDelay.setRaw( 3000 );
	m_damageScalar = 0.75f;
	m_moveTolerance = 3.0f;
	m_bonusCondition = WEAPONBONUSCONDITION_DUG_IN;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void EntrenchUpdateModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "DigInDelay",				SPEED_FIELD( EntrenchUpdateModuleData, m_digInDelay ) },
		{ "DamageScalar",			INI::parsePercentToReal,	NULL, offsetof( EntrenchUpdateModuleData, m_damageScalar ) },
		{ "MoveTolerance",		INI::parseReal,						NULL, offsetof( EntrenchUpdateModuleData, m_moveTolerance ) },
		{ "BonusCondition",		INI::parseIndexList,			TheWeaponBonusNames, offsetof( EntrenchUpdateModuleData, m_bonusCondition ) },
		{ "RequiredUpgrade",	INI::parseAsciiString,		NULL, offsetof( EntrenchUpdateModuleData, m_requiredUpgrade ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
EntrenchUpdate::EntrenchUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	const EntrenchUpdateModuleData *data = getEntrenchUpdateModuleData();
	m_upgrade = data->m_requiredUpgrade.isEmpty() ? NULL : TheUpgradeCenter->findUpgrade( data->m_requiredUpgrade );
	DEBUG_ASSERTCRASH( data->m_requiredUpgrade.isEmpty() || m_upgrade, ( "EntrenchUpdate: no upgrade named %s", data->m_requiredUpgrade.str() ) );

	m_anchor.zero();
	m_stillSinceFrame = 0;
	m_anchorSet = FALSE;
	m_dugIn = FALSE;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
EntrenchUpdate::~EntrenchUpdate( void )
{
}

//-------------------------------------------------------------------------------------------------
/** may dig in at all: the upgrade is owned (by the player or the object, as its type says) and the
	* soldier is not inside anything (a transport, a building, a bunker) */
Bool EntrenchUpdate::isAllowed( void ) const
{
	const Object *obj = getObject();
	if( obj->getContainedBy() )
		return FALSE;
	if( !m_upgrade )
		return TRUE;
	if( m_upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER )
	{
		const Player *player = obj->getControllingPlayer();
		return player && player->hasUpgradeComplete( m_upgrade );
	}
	return obj->hasUpgrade( m_upgrade );
}

//-------------------------------------------------------------------------------------------------
void EntrenchUpdate::digIn( void )
{
	const EntrenchUpdateModuleData *data = getEntrenchUpdateModuleData();
	Object *obj = getObject();
	if( data->m_damageScalar > 0.0f )
		obj->getBodyModule()->applyDamageScalar( data->m_damageScalar );
	obj->setWeaponBonusCondition( data->m_bonusCondition );
	m_dugIn = TRUE;
}

//-------------------------------------------------------------------------------------------------
void EntrenchUpdate::climbOut( void )
{
	const EntrenchUpdateModuleData *data = getEntrenchUpdateModuleData();
	Object *obj = getObject();
	if( data->m_damageScalar > 0.0f )
		obj->getBodyModule()->applyDamageScalar( 1.0f / data->m_damageScalar );
	obj->clearWeaponBonusCondition( data->m_bonusCondition );
	m_dugIn = FALSE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime EntrenchUpdate::update( void )
{
	const EntrenchUpdateModuleData *data = getEntrenchUpdateModuleData();
	Object *obj = getObject();
	if( obj->isEffectivelyDead() )
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	const Coord3D *pos = obj->getPosition();

	Bool moved = !m_anchorSet;
	if( !moved )
	{
		const Real dx = pos->x - m_anchor.x;
		const Real dy = pos->y - m_anchor.y;
		moved = dx * dx + dy * dy > data->m_moveTolerance * data->m_moveTolerance;
	}
	if( !moved )
	{
		const PhysicsBehavior *physics = obj->getPhysics();
		if( physics )
		{
			const Coord3D *vel = physics->getVelocity();
			moved = vel->x * vel->x + vel->y * vel->y > ENTRENCH_MOVING_SPEED * ENTRENCH_MOVING_SPEED;
		}
	}

	if( moved )
	{
		m_anchor = *pos;
		m_anchorSet = TRUE;
		m_stillSinceFrame = now;
		if( m_dugIn )
			climbOut();
	}

	if( !isAllowed() )
	{
		if( m_dugIn )
			climbOut();
		m_stillSinceFrame = now;	// the full wait again once it may dig
	}
	else if( !m_dugIn && now - m_stillSinceFrame >= (UnsignedInt)data->m_digInDelay )
	{
		digIn();
	}

	return UPDATE_SLEEP( entrenchPollFrames() );
}

//-------------------------------------------------------------------------------------------------
void EntrenchUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void EntrenchUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferCoord3D( &m_anchor );
	xfer->xferUnsignedInt( &m_stillSinceFrame );
	xfer->xferBool( &m_anchorSet );
	xfer->xferBool( &m_dugIn );
}

//-------------------------------------------------------------------------------------------------
void EntrenchUpdate::loadPostProcess( void )
{
	UpdateModule::loadPostProcess();
}
