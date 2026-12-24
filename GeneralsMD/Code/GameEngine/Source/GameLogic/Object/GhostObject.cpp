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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE GhostObject.cpp ///////////////////////////////////////////////////////////////////////////
// Simple base object
// Author: Michael S. Booth, October 2000
///////////////////////////////////////////////////////////////////////////////////////////////////
 
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Object.h"

GhostObjectManager *TheGhostObjectManager=NULL;

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
GhostObject::GhostObject(void):
//Added By Sadullah Nader
//Initializations missing and needed
m_parentAngle(0.0f),
m_parentGeometryIsSmall(0.0f),
m_parentGeometryMajorRadius(0.0f),
m_parentGeometryminorRadius(0.0f),
m_parentObject(NULL),
m_partitionData(NULL)
{ 
	m_parentPosition.zero();
	// End Initializations
	m_goneParent.spot.thing = NULL;
}  // end Object

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
GhostObject::~GhostObject()
{

}

// ------------------------------------------------------------------------------------------------
Bool GhostObject::recall( RememberedStructure *remembered ) const
{
	if( m_parentObject )
		return FogOrder_recall( m_parentObject, TheGhostObjectManager->getLocalPlayerIndex(), remembered );

	*remembered = m_goneParent;
	return m_goneParent.spot.thing != NULL;
}

// ------------------------------------------------------------------------------------------------
// ponytail: the local player's memory alone, so whoever takes over another seat in the middle of a match
// cannot order at a building that seat remembers and that fell before then
// ------------------------------------------------------------------------------------------------
void GhostObject::rememberLeavingParent( void )
{
	if( !FogOrder_recall( m_parentObject, TheGhostObjectManager->getLocalPlayerIndex(), &m_goneParent ) )
		m_goneParent.spot.thing = NULL;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void GhostObject::crc( Xfer *xfer )
{

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info:
	* 1: Initial version
	* 2: the building that is gone */
// ------------------------------------------------------------------------------------------------
void GhostObject::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// parent object
	ObjectID parentObjectID = INVALID_ID;
	if( m_parentObject )
		parentObjectID = m_parentObject->getID();
	xfer->xferObjectID( &parentObjectID );
	if( xfer->getXferMode() == XFER_LOAD )
	{

		// tie up parent object pointer
		m_parentObject = TheGameLogic->findObjectByID( parentObjectID );

		// sanity
		if( parentObjectID != INVALID_ID && m_parentObject == NULL )
		{

			DEBUG_CRASH(( "GhostObject::xfer - Unable to connect m_parentObject\n" ));
			throw INI_INVALID_DATA;

		}  // end if

	}  // end if

	// parent geometry type
	xfer->xferUser( &m_parentGeometryType, sizeof( GeometryType ) );

	// parent geometry is small
	xfer->xferBool( &m_parentGeometryIsSmall );

	// parent geometry major radius
	xfer->xferReal( &m_parentGeometryMajorRadius );

	// parent geometry minor radius
	xfer->xferReal( &m_parentGeometryminorRadius );

	// parent angle
	xfer->xferReal( &m_parentAngle );

	// parent position
	xfer->xferCoord3D( &m_parentPosition );

	// partition data
	///@todo write me ---> !!!!!
	// PartitionData	*m_partitionData;	///< our PartitionData

	if( version >= 2 )
	{
		AsciiString goneName;
		if( m_parentObject == NULL && m_goneParent.spot.thing != NULL )
			goneName = m_goneParent.spot.thing->getName();
		xfer->xferAsciiString( &goneName );
		m_goneParent.spot.thing = goneName.isEmpty() ? NULL : TheThingFactory->findTemplate( goneName );
		if( goneName.isNotEmpty() )
		{
			xfer->xferObjectID( &m_goneParent.id );
			xfer->xferCoord3D( &m_goneParent.spot.position );
			m_goneParent.seen.xfer( xfer, TRUE );
		}
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void GhostObject::loadPostProcess( void )
{

}  // end loadPostProcess

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
GhostObjectManager::GhostObjectManager(void)
{
	m_lockGhostObjects = FALSE;
	m_saveLockGhostObjects = FALSE;
	m_localPlayer = 0;
	m_trackAllPlayers = FALSE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
GhostObjectManager::~GhostObjectManager()
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::reset(void)
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
GhostObject *GhostObjectManager::addGhostObject(Object *object, PartitionData *pd)
{
	return 0;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::removeGhostObject(GhostObject *mod)
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::updateOrphanedObjects(int *playerIndexList, int numNonLocalPlayers)
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::releasePartitionData(void)
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::restorePartitionData(void)
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::crc( Xfer *xfer )
{

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method:
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// local player
	xfer->xferInt( &m_localPlayer );

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void GhostObjectManager::loadPostProcess( void )
{

}  // end loadPostProcess
