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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// FILE: KeptWreck.cpp
// See KeptWreck.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "GameClient/KeptWreck.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
Bool KeptWreck::areKept( void )
{
	return TheGlobalData->m_keepWrecks && !TheGlobalData->m_classicGraphics;
}

//-------------------------------------------------------------------------------------------------
/// A vehicle with its wheels on this ground, not one flying over or crossing on a bridge.
static Bool drivesOnTheGround( const Object *object )
{
	return object->isKindOf( KINDOF_VEHICLE ) && !object->isKindOf( KINDOF_AIRCRAFT )
		&& object->getLayer() == LAYER_GROUND && !object->isSignificantlyAboveTerrain();
}

//-------------------------------------------------------------------------------------------------
/** A building standing here.  Not the hole a GLA building leaves in its own ruin, not a bridge
	* overhead, and not a site no builder has reached: that one an enemy may not know of. */
static Bool standsOnTheGround( const Object *object )
{
	return object->isKindOf( KINDOF_STRUCTURE ) && !object->isKindOf( KINDOF_REBUILD_HOLE )
		&& !object->isKindOf( KINDOF_BRIDGE ) && !object->isKindOf( KINDOF_BRIDGE_TOWER )
		&& !Object_isAwaitingBuilder( object->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ), object->getConstructionPercent() );
}

//-------------------------------------------------------------------------------------------------
void KeptWreck::probe( const Coord3D &position, Real angle, const GeometryInfo &footprint )
{
	Bool drivenOver = FALSE;
	Bool builtOn = FALSE;
	ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions( &position, footprint, angle, TRUE );
	MemoryPoolObjectHolder hold( iter );
	for( Object *other = iter->first(); other; other = iter->next() )
	{
		if( other->isEffectivelyDead() )
			continue;
		drivenOver = drivenOver || drivesOnTheGround( other );
		builtOn = builtOn || standsOnTheGround( other );
	}
	touch( drivenOver, builtOn );
}

//-------------------------------------------------------------------------------------------------
void KeptWreck::touch( Bool drivenOver, Bool builtOn )
{
	if( builtOn || ( drivenOver && m_trafficLeft ) )
		m_taken = TRUE;
	if( !drivenOver )
		m_trafficLeft = TRUE;
}

//-------------------------------------------------------------------------------------------------
KeptWreck::Fate KeptWreck::look( Int viewer, ObjectShroudStatus sight )
{
	if( viewer != m_viewer )
	{
		m_viewer = viewer;
		m_seen = FALSE;
	}
	if( isInSight( sight ) )
	{
		if( m_taken )
			return m_missed ? GONE : BURNS;
		m_seen = TRUE;
		return STAYS;
	}
	m_missed = m_taken;
	return m_taken && !m_seen ? GONE : STAYS;
}
