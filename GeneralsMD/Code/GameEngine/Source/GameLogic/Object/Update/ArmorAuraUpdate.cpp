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

// FILE: ArmorAuraUpdate.cpp //////////////////////////////////////////////////////////////////////
//
// The Altay's cover for infantry.  It reads logic state only (the partition, relationships, its
// own status, its player's upgrades) and writes only the damage scalar of the bodies it holds, on
// as s and off as 1/s, as Hold the Line does.  Which aura holds a unit can depend on which tank
// updated first, which is the object walk's order and the same on every machine; what the unit
// takes does not depend on it at all.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>

#include "Common/Player.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/ArmorAuraUpdate.h"
#include "GameLogic/Module/BodyModule.h"

ArmorAuraUpdate *ArmorAuraUpdate::s_first = NULL;

//-------------------------------------------------------------------------------------------------
ArmorAuraUpdateModuleData::ArmorAuraUpdateModuleData()
{
	m_radius = 150.0f;
	m_damageScalar = 0.8f;
	m_scanDelay.setRaw( 500 );
	m_kindOf = MAKE_KINDOF_MASK( KINDOF_INFANTRY );
	m_forbiddenKindOf.clear();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void ArmorAuraUpdateModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "Radius",						INI::parseReal,									NULL, offsetof( ArmorAuraUpdateModuleData, m_radius ) },
		{ "DamageScalar",			INI::parsePercentToReal,				NULL, offsetof( ArmorAuraUpdateModuleData, m_damageScalar ) },
		{ "ScanDelay",				SPEED_FIELD( ArmorAuraUpdateModuleData, m_scanDelay ) },
		{ "AffectsKindOf",		KindOfMaskType::parseFromINI,		NULL, offsetof( ArmorAuraUpdateModuleData, m_kindOf ) },
		{ "ForbiddenKindOf",	KindOfMaskType::parseFromINI,		NULL, offsetof( ArmorAuraUpdateModuleData, m_forbiddenKindOf ) },
		{ "RequiredUpgrade",	INI::parseAsciiString,					NULL, offsetof( ArmorAuraUpdateModuleData, m_requiredUpgrade ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
ArmorAuraUpdate::ArmorAuraUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	const ArmorAuraUpdateModuleData *data = getArmorAuraUpdateModuleData();
	m_upgrade = data->m_requiredUpgrade.isEmpty() ? NULL : TheUpgradeCenter->findUpgrade( data->m_requiredUpgrade );
	DEBUG_ASSERTCRASH( data->m_requiredUpgrade.isEmpty() || m_upgrade, ( "ArmorAuraUpdate: no upgrade named %s", data->m_requiredUpgrade.str() ) );

	m_next = s_first;
	s_first = this;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
ArmorAuraUpdate::~ArmorAuraUpdate( void )
{
	ArmorAuraUpdate **link = &s_first;
	while( *link != this )
		link = &(*link)->m_next;
	*link = m_next;
}

//-------------------------------------------------------------------------------------------------
/** the tank is about to go: hand every body it holds its own damage back */
void ArmorAuraUpdate::onDelete( void )
{
	releaseAll();
}

//-------------------------------------------------------------------------------------------------
Bool ArmorAuraUpdate::holds( ObjectID id ) const
{
	return std::find( m_held.begin(), m_held.end(), id ) != m_held.end();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool ArmorAuraUpdate::heldByAnother( const ArmorAuraUpdate *self, ObjectID id )
{
	for( const ArmorAuraUpdate *aura = s_first; aura; aura = aura->m_next )
		if( aura != self && aura->holds( id ) )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void ArmorAuraUpdate::release( ObjectID id )
{
	Object *unit = TheGameLogic->findObjectByID( id );
	const Real scalar = getArmorAuraUpdateModuleData()->m_damageScalar;
	if( unit && scalar > 0.0f )
		unit->getBodyModule()->applyDamageScalar( 1.0f / scalar );
}

//-------------------------------------------------------------------------------------------------
void ArmorAuraUpdate::releaseAll( void )
{
	for( size_t i = 0; i < m_held.size(); ++i )
		release( m_held[ i ] );
	m_held.clear();
}

//-------------------------------------------------------------------------------------------------
/** covers anybody now: alive, built, not sold, owned by a real player, not disabled by anything
	* but being held, not shut inside a container, and its upgrade owned */
Bool ArmorAuraUpdate::isActive( void ) const
{
	const Object *obj = getObject();
	if( obj->isEffectivelyDead() || obj->isDestroyed()
			|| obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ) )
		return FALSE;

	const Player *player = obj->getControllingPlayer();
	if( !player || obj->isNeutralControlled() )
		return FALSE;

	if( obj->isDisabled() )
	{
		DisabledMaskType allButHeld = MAKE_DISABLED_MASK( DISABLED_HELD );
		FLIP_DISABLEDMASK( allButHeld );
		if( TEST_DISABLEDMASK_ANY( obj->getDisabledFlags(), allButHeld ) )
			return FALSE;
	}

	if( obj->getEnclosingContainedBy() )
		return FALSE;

	if( m_upgrade )
	{
		if( m_upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER )
			return player->hasUpgradeComplete( m_upgrade );
		return obj->hasUpgrade( m_upgrade );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime ArmorAuraUpdate::update( void )
{
	const ArmorAuraUpdateModuleData *data = getArmorAuraUpdateModuleData();
	Object *self = getObject();
	const UnsignedInt scan = (UnsignedInt)data->m_scanDelay;
	const UpdateSleepTime sleep = UPDATE_SLEEP( scan > 0 ? scan : 1 );

	if( !isActive() )
	{
		releaseAll();
		return self->isEffectivelyDead() ? UPDATE_SLEEP_FOREVER : sleep;
	}

	// who is in reach now
	PartitionFilterRelationship relationship( self, PartitionFilterRelationship::ALLOW_ALLIES );
	PartitionFilterAlive filterAlive;
	PartitionFilterSameMapStatus filterMapStatus( self );
	PartitionFilter *filters[] = { &relationship, &filterAlive, &filterMapStatus, NULL };

	std::vector<ObjectID> inReach;
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( self->getPosition(), data->m_radius, FROM_CENTER_2D, filters );
	MemoryPoolObjectHolder hold( iter );
	for( Object *unit = iter->first(); unit; unit = iter->next() )
	{
		if( unit == self || unit->getContainedBy() )
			continue;
		if( !unit->isAnyKindOf( data->m_kindOf ) || unit->isAnyKindOf( data->m_forbiddenKindOf ) )
			continue;
		inReach.push_back( unit->getID() );
	}

	// let go of those that left (or died, or changed sides)
	for( size_t i = 0; i < m_held.size(); )
	{
		if( std::find( inReach.begin(), inReach.end(), m_held[ i ] ) == inReach.end() )
		{
			release( m_held[ i ] );
			m_held.erase( m_held.begin() + i );
		}
		else
			++i;
	}

	// take up those nobody holds
	const Real scalar = data->m_damageScalar;
	if( scalar > 0.0f )
	{
		for( size_t i = 0; i < inReach.size(); ++i )
		{
			const ObjectID id = inReach[ i ];
			if( holds( id ) || heldByAnother( this, id ) )
				continue;
			Object *unit = TheGameLogic->findObjectByID( id );
			if( !unit )
				continue;
			unit->getBodyModule()->applyDamageScalar( scalar );
			m_held.push_back( id );
		}
	}

	return sleep;
}

//-------------------------------------------------------------------------------------------------
void ArmorAuraUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void ArmorAuraUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferSTLObjectIDVector( &m_held );
}

//-------------------------------------------------------------------------------------------------
void ArmorAuraUpdate::loadPostProcess( void )
{
	UpdateModule::loadPostProcess();
}
