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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: PartitionManager.h //////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information					         
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  PartitionManager.h
//
// Created:    Steven Johnson, September 2001
//
// Desc:       Partition management, this system will allow us to partition the
//						 objects in space, iterate objects in specified volumes, 
//						 regions, by types and other properties.
//
//-----------------------------------------------------------------------------

#pragma once

#ifndef __PARTITIONMANAGER_H_
#define __PARTITIONMANAGER_H_

//-----------------------------------------------------------------------------
//           Includes                                                      
//-----------------------------------------------------------------------------
#include "Common/GameCommon.h"	// ensure we get DUMP_PERF_STATS, or not
#include "GameLogic/ObjectIter.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/KindOf.h"
#include "Common/Snapshot.h"
#include "Common/Geometry.h"
#include "GameClient/Display.h"	// for ShroudLevel

//-----------------------------------------------------------------------------
//           defines                                                      
//-----------------------------------------------------------------------------

/*
	Note, this isn't very accurate currently, so use with caution. (srj)
*/
#define PM_CACHE_TERRAIN_HEIGHT

/*
	5% speed improvement, at cost of more memory.
*/
#define FASTER_GCO

const Real HUGE_DIST = 1000000.0f;

//-----------------------------------------------------------------------------
//           Type Definitions                                                      
//-----------------------------------------------------------------------------

struct Coord3D;

class CellAndObjectIntersection;
class Object;
class PartitionManager;
class PartitionData;
class PartitionFilter;
class PartitionCell;
class Player;
class PolygonTrigger;
class Squad;
class Team;
class ThingTemplate;
class GhostObject;

// The scanline callbacks PartitionManager befriends, below.  Declared here so that its friend
// declarations name these functions and ordinary lookup finds them: MSVC found them through the
// friend declarations alone, which standard C++ does not, and then accepted their static
// definitions as the same functions.  They are defined in PartitionManager.cpp.
void hLineAddLooker(Int x1, Int x2, Int y, void *playerIndex);
void hLineRemoveLooker(Int x1, Int x2, Int y, void *playerIndex);
void hLineAddShrouder(Int x1, Int x2, Int y, void *playerIndex);
void hLineRemoveShrouder(Int x1, Int x2, Int y, void *playerIndex);
void hLineAddThreat(Int x1, Int x2, Int y, void *threatValueParms);
void hLineRemoveThreat(Int x1, Int x2, Int y, void *threatValueParms);
void hLineAddValue(Int x1, Int x2, Int y, void *threatValueParms);
void hLineRemoveValue(Int x1, Int x2, Int y, void *threatValueParms);
class CommandButton;

enum CommandSourceType : Int;

// ----------------------------------------------------------------------------------------------
enum ValueOrThreat
{
	VOT_CashValue = 1,
	VOT_ThreatValue,
	VOT_NumItems
};

// ----------------------------------------------------------------------------------------------
enum FindPositionFlags
{
	FPF_NONE															= 0x00000000,		// no options, default behavior
	FPF_IGNORE_WATER											= 0x00000001,		// a position found underwater is ok
	FPF_WATER_ONLY												= 0x00000002,		// find positions in the water only
	FPF_IGNORE_ALL_OBJECTS								= 0x00000004,		// ignore all objects, positions inside objects are ok
	FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS			= 0x00000008,		// ignore friendly units (requires relationshipObject)
	FPF_IGNORE_ALLY_OR_NEUTRAL_STRUCTURES	= 0x00000010,		// ignore friendly structures (requires relationshipObject)
	FPF_IGNORE_ENEMY_UNITS								= 0x00000020,		// ignore enemy units (requires relationshipObject)
	FPF_IGNORE_ENEMY_STRUCTURES						= 0x00000040,		// ignore enemy structures (requires relationshipObject)
	FPF_USE_HIGHEST_LAYER									= 0x00000080,		// examine pos on highest layer at given xy (rather than on ground layer)
	FPF_CLEAR_CELLS_ONLY									= 0x00000100,		// Reject anything that is not PathFindCell::Clear
};
// ----------------------------------------------------------------------------------------------

const Real RANDOM_START_ANGLE = -99999.9f;			///< no start angle (an unlikely number to use for the start angle)

struct FindPositionOptions
{
	FindPositionOptions( void )
	{
		flags									= FPF_NONE;
		minRadius							= 0.0f;
		maxRadius							= 0.0f;
		startAngle						= RANDOM_START_ANGLE;
		maxZDelta							= 1e10f;	// ie, any z delta.
		ignoreObject					= NULL;
		sourceToPathToDest    = NULL;
		relationshipObject		= NULL;
	};
	FindPositionFlags flags;					///< flags for finding the legal position
	Real minRadius;										///< min radius to search around
	Real maxRadius;										///< max radius to search around
	Real startAngle;									///< use this angle to start the search at
	Real maxZDelta;										///< maximum delta-z we will allow
	const Object *ignoreObject;				///< ignore this object in legal position checks
	const Object *sourceToPathToDest;	///< object that must be able to path to the position chosen
	const Object *relationshipObject;	///< object to use for relationship tests
};

//=====================================
/** */
//=====================================
enum DistanceCalculationType
{
	FROM_CENTER_2D					= 0,	///< measure from Object center in 2d.
	FROM_CENTER_3D					= 1,	///< measure from Object center in 3d.
	FROM_BOUNDINGSPHERE_2D	= 2,	///< measure from Object bounding sphere in 2d.
	FROM_BOUNDINGSPHERE_3D	= 3		///< measure from Object bounding sphere in 3d.
};

//=====================================
/**
	a Plain Old Data structure that is used to get optional results from collidesWith().
*/
struct CollideLocAndNormal
{
	Coord3D loc;
	Coord3D normal;
};

//=====================================
/** 
	PartitionContactList is a utility class used by the Partition Manager
	to find the pairs of objects that touch, once every dirty one is back in
	its cells, and to hand each pair to its collide actions.
*/
//=====================================
class PartitionContactList;



//=====================================
/** 
	This class (often called COI for short) is the abstraction
	of the intersection between an Object and a Partition Cell.
	For every Cell that an Object's geometry touches, even partially,
	we allocate a COI. This allows us to maintain an efficient two-way
	list, such that for every Object, we know the Cells that it touches;
	and, for every Cell, we know the Objects that touch it.
*/
//=====================================
class CellAndObjectIntersection	// not MPO: we allocate these in arrays
{
private:
	PartitionCell							*m_cell;									///< the cell being touched
	PartitionData							*m_module;								///< the module (and thus, Object) touching
	CellAndObjectIntersection *m_prevCoi, *m_nextCoi;		///< if in use, next/prev in this cell. if not in use, next/prev free in this module.
	/* The circle round the module's Object, where it stood when the PartitionManager last looked at it: beside
		 the links, so the search for contacts turns down most of a crowded cell without reading a module or an
		 Object, each of them somewhere else in memory. */
	Real											m_bodyX, m_bodyY, m_bodyRadius;
	Int												m_moduleIndex;						///< m_module's slot in PartitionManager's m_moduleArray, likewise beside the links

public:

	// Note, we allocate these in arrays, thus we must have a default ctor (and NOT descend from MPO)
	CellAndObjectIntersection();
	~CellAndObjectIntersection();

	/**
		make 'this' refer to the specified cell and module. Normally, this
		involves updated the member variables and adding 'this' to the Cell's
		list of COIs.
	*/
	void addCoverage(PartitionCell *cell, PartitionData *module);
	
	/**
		make 'this' refer to nothing at all. this involves resetting the member
		variables to null, and removing 'this' from the Cell's list of COI's.
	*/
	void removeAllCoverage();

	/**
		return the Cell for this COI (null if the COI is not in use)
	*/
	inline PartitionCell *getCell() { return m_cell; }

	/**
		return the Module for this COI (null if the COI is not in use)
	*/
	inline PartitionData *getModule() { return m_module; }

	/**
		return the previous COI in the Cell's list of COIs.
	*/
	inline CellAndObjectIntersection *getPrevCoi() { return m_prevCoi; }

	/**
		return the next COI in the Cell's list of COIs.
	*/
	inline CellAndObjectIntersection *getNextCoi() { return m_nextCoi; }

	void noteBody(Real x, Real y, Real radius) { m_bodyX = x; m_bodyY = y; m_bodyRadius = radius; }
	Int getModuleIndex() const { return m_moduleIndex; }
	void friend_setModuleIndex(Int index) { m_moduleIndex = index; }		///< for PartitionData alone

	/// TRUE when nothing within reach of x, y can touch the body, however it is turned
	Bool isBodyBeyond(Real x, Real y, Real reach) const
	{
		return sqr(m_bodyX - x) + sqr(m_bodyY - y) > sqr(m_bodyRadius + reach);
	}

	// only for use by PartitionCell.
	void friend_addToCellList(CellAndObjectIntersection **pListHead);
	void friend_removeFromCellList(CellAndObjectIntersection **pListHead);
};

/**
	This class encapsulates one area interaction with PartitionCells.  The user decides what to do with it.
*/
class SightingInfo : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SightingInfo, "SightingInfo" );

public:

	SightingInfo();
	void reset();
	Bool isInvalid() const;

	Coord3D					m_where;
	Real						m_howFar;
	PlayerMaskType	m_forWhom;	// ask not for whom the sighting is masked; it masks for thee

	/** For a sighting that hills and buildings cut short, the cells it actually revealed: one entry per
		cell of the square around m_where, row by row, nonzero for revealed. Kept rather than worked out
		again at undo time, because a building that went up or came down in between would hide a
		different set and the looker counts would never come back. Empty for a whole circle. */
	std::vector<UnsignedByte>	m_revealedCells;

	UnsignedInt			m_data;			// Threat and value use as the value.  Sighting uses it for a Timestamp

protected:

	// snapshot method
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess();

};

/** How far each cell of a square around an eye sits above the steepest ground between it and the eye.
	heights and sightMargin are (2 * cellRadius + 1) cells a side, row by row, with the eye over the
	middle cell; a cell is in sight when its margin is zero or more. */
extern void PartitionManager_findSightMargins( const Real *heights, Int cellRadius, Real cellSize, Real eyeZ,
																							 Real *sightMargin );

/** What a hill-blocked sighting records for one cell: SIGHT_CELL_GROUND when the ground there is in
	sight, SIGHT_CELL_AIR when the air over it is. The air is in sight anywhere within the looker's flat
	range, whatever hill or roof stands between: an aircraft behind a ridge sees down over it, so the
	units it shoots at must see it back. */
enum { SIGHT_CELL_GROUND = 0x01, SIGHT_CELL_AIR = 0x02 };
extern UnsignedByte PartitionManager_sightCellFlags( Bool groundRevealed, Int offsetX, Int offsetY, Int flatCellRadius );

/** Open the one-cell holes and streaks a tree or a bump in the ground leaves in a hill-blocked
	sighting, side cells a side: a hidden cell with SIGHT_GAP_SEEN_NEIGHBOURS of its eight neighbours
	in sight comes into sight. Judged on the sighting as it was, so one opened hole never opens the
	next, and the square's border is left alone, so the sight never grows past its edge. */
enum { SIGHT_GAP_SEEN_NEIGHBOURS = 6 };
extern void PartitionManager_closeSightGaps( UnsignedByte *revealedCells, Int side );

//=====================================
/**
	We sometimes need to save whether or not an area was fogged or permanently revealed through a 
	script. This helps us do so.
*/
//=====================================
enum
{
	STORE_DONTTOUCH = 0,
	STORE_FOG = 1,
	STORE_PERMANENTLY_REVEALED = 2
};

struct ShroudStatusStoreRestore
{
	std::vector<UnsignedByte> m_foggedOrRevealed[MAX_PLAYER_COUNT];
	Int m_cellsWide;	// m_cellsHigh is computed by m_foggedOrRevealed[0].size() / m_cellsWide 
};

//=====================================
/** 
	The world's terrain is partitioned into a large grid of Partition Cells.
	The Cell is the fundamental unit of space in the Partition Manager.
*/
//=====================================
class PartitionCell : public Snapshot	// not MPO: allocated in an array
{
private:
	// A cell is near 800 bytes (16 a player) and the walks over cells - range queries, collision passes, sight
	// tests, moving an Object's coverage - read only these first few fields of each, so they sit
	// together at the front where one cache line holds them; the per-player arrays follow.
	CellAndObjectIntersection*		m_firstCoiInCell;	///< list of COIs in this cell (may be null).
	Short													m_coiCount;					///< number of COIs in this cell.
	PlayerMaskType								m_playerCoiMask;		///< players whose m_playerCoiCount is nonzero
	Short													m_cellX;						///< x-coord of this cell within the Partition Mgr coords (NOT in world coords)
	Short													m_cellY;						///< y-coord of this cell within the Partition Mgr coords (NOT in world coords)
	UnsignedShort									m_sightBlockerCoiCount;	///< COIs here of structures and shrubbery, the things that can hide what is behind them
	Bool													m_alwaysShrouded;		///< shrouded for every player whoever looks (the Apocalypse fog ring); set from the map on every load, never saved
#ifdef PM_CACHE_TERRAIN_HEIGHT
	Real													m_loTerrainZ;			///< lowest terrain-pt in this cell
	Real													m_hiTerrainZ;			///< highest terrain-pt in this cell
#endif
	UnsignedShort									m_playerCoiCount[MAX_PLAYER_COUNT];	///< COIs in this cell whose Object belongs to each player
	ShroudLevel										m_shroudLevel[MAX_PLAYER_COUNT];
	Short													m_airLookers[MAX_PLAYER_COUNT];	///< lookers whose circle takes in the air over this cell, hills and roofs or not
	Int														m_threatValue[MAX_PLAYER_COUNT];
	Int														m_cashValue[MAX_PLAYER_COUNT];

public:

	// Note, we allocate these in arrays, thus we must have a default ctor (and NOT descend from MPO)
	PartitionCell();
#ifdef PM_CACHE_TERRAIN_HEIGHT
	void init(Int x, Int y, Real loZ, Real hiZ) { m_cellX = x; m_cellY = y; m_loTerrainZ = loZ; m_hiTerrainZ = hiZ; }
#else
	void init(Int x, Int y) { m_cellX = x; m_cellY = y; }
#endif
	~PartitionCell();

	// --------------- inherited from Snapshot interface --------------
	void crc( Xfer *xfer );
	void xfer( Xfer *xfer );
	void loadPostProcess( void );

	Int getCoiCount() const { return m_coiCount; }		///< return number of COIs touching this cell.
	Bool hasCoiOfPlayers( PlayerMaskType players ) const { return (m_playerCoiMask & players) != 0; }	///< does any Object of these players touch this cell?
	void addPlayerCoi( Int playerIndex );
	void removePlayerCoi( Int playerIndex );
	Bool hasSightBlockerCoi() const { return m_sightBlockerCoiCount != 0; }	///< false: no structure or shrub touches this cell
	void addSightBlockerCoi() { ++m_sightBlockerCoiCount; }
	void removeSightBlockerCoi() { DEBUG_ASSERTCRASH(m_sightBlockerCoiCount > 0, ("sight blocker coi count underflow")); --m_sightBlockerCoiCount; }
	Int getCellX() const { return m_cellX; }
	Int getCellY() const { return m_cellY; }

	void addLooker( Int playerIndex );
	void removeLooker( Int playerIndex );
	// the counting half of the two above: TRUE when the cell came into the player's sight or went out of
	// it, which the caller owes an onShroudEdge. They write this cell's counts alone, so jobs may call them.
	Bool countLooker( Int playerIndex );
	Bool uncountLooker( Int playerIndex );
	void onShroudEdge( Int playerIndex, Bool wentOutOfSight );
	void addShrouder( Int playerIndex );
	void removeShrouder( Int playerIndex );
	CellShroudStatus getShroudStatusForPlayer( Int playerIndex ) const;
	const ShroudLevel &getShroudLevel( Int playerIndex ) const { return m_shroudLevel[playerIndex]; }	///< as crc() folds it in
	Bool isAlwaysShrouded() const { return m_alwaysShrouded; }
	void setAlwaysShrouded( Bool on ) { m_alwaysShrouded = on; }
	/* Only an aircraft reads the air count, and only where the ground is not in sight; TRUE when the air over
		 the cell came into sight or went out of it, and the objects here have to think again. */
	Bool countAirLooker( Int playerIndex );
	Bool uncountAirLooker( Int playerIndex );
	Bool isAirSeenByPlayer( Int playerIndex ) const { return m_airLookers[playerIndex] > 0; }

	// @todo: All of these are inline candidates
	UnsignedInt getThreatValue( Int playerIndex );
	void addThreatValue( Int playerIndex, UnsignedInt threatValue );
	void removeThreatValue( Int playerIndex, UnsignedInt threatValue );

	UnsignedInt getCashValue( Int playerIndex );
	void addCashValue( Int playerIndex, UnsignedInt cashValue );
	void removeCashValue( Int playerIndex, UnsignedInt cashValue );

	void invalidateShroudedStatusForAllCois(Int playerIndex);
	void updateSeenStructures(Int playerIndex, Bool wentOutOfSight);	///< this cell just changed for that player: who kept or lost sight of which structure

#ifdef PM_CACHE_TERRAIN_HEIGHT
	inline Real getLoTerrain() const { return m_loTerrainZ; }
	inline Real getHiTerrain() const { return m_hiTerrainZ; }
#endif

	void getCellCenterPos(Real& x, Real& y);

	inline CellAndObjectIntersection *getFirstCoiInCell() { return m_firstCoiInCell; }
	inline const void *getHotFieldsAddress() const { return &m_firstCoiInCell; }	///< for a prefetch hint only

	#ifdef _DEBUG
	void validateCoiList();
	#endif

	// intended only for CellAndObjectIntersection.
	void friend_addToCellList(CellAndObjectIntersection *coi);

	// intended only for CellAndObjectIntersection.
	void friend_removeFromCellList(CellAndObjectIntersection *coi);
};

//=====================================
/** 
	A PartitionData is the part of an Object that understands
	how to maintain the Object in the space partitioning system.
*/
//=====================================
class PartitionData : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(PartitionData, "PartitionDataPool" )

	friend class PartitionManager;	// the center grid's links
	friend class PartitionContactList;

private:

	enum DirtyStatus
	{
		NOT_DIRTY,
		NEED_COLLISION_CHECK,
		NEED_CELL_UPDATE_AND_COLLISION_CHECK
	};

	enum { CENTER_NONE = -1, CENTER_BIG = -2 };	///< m_centerCell when in no list, and in the wide Objects' list

	Object											*m_object;								///< Object this module is for
	Int													m_doneFlag;								///< beside m_object: a range query reads both of every COI it walks
	Int													m_coiInUseCount;					///< number of COIs that are actually in use; the whole-map walk reads it with m_object and m_next
	GhostObject										*m_ghostObject;							///< Temporary object used when real object is gone but player thinks it's there because of fog.
	PartitionData								*m_next;									///< next module in master list
	PartitionData								*m_prev;									///< prev module in master list
	Int													m_moduleIndex;						///< its slot in PartitionManager's m_moduleArray
	Int													m_dirtyPlace;							///< its slot in PartitionManager's m_dirtyModules while it is dirty

	Int													m_coiArrayCount;					///< number of COIs allocated (may be more than are in use)
	CellAndObjectIntersection		*m_coiArray;							///< The array of COIs
	UnsignedInt64								m_colliderTurn;						///< when it last went looking for contacts, counted over every module that ever did (PartitionContactList)
	Int													m_countedPlayer;					///< player index this module's COIs are counted under in their cells, -1 for none
	Bool												m_sightBlocker;						///< its COIs count in their cells' m_sightBlockerCoiCount; fixed from attachToObject on
	Bool												m_noCollide;							///< its Object is KINDOF_NO_COLLIDE, for collidesWith
	Bool												m_immobile;								///< its Object is KINDOF_IMMOBILE: it is touched, it never goes looking
	Bool												m_wasInTheAir;						///< its Object was an airborne target when its cells were last looked at; such a one is seen by other rules
	DirtyStatus									m_dirtyStatus;
	PartitionData								*m_centerNext;						///< next in its center-grid list (PartitionManager::visitNearestFirst)
	PartitionData								*m_centerPrev;
	Int													m_centerCell;							///< the cell its Object's center is in, CENTER_BIG, or CENTER_NONE
	ObjectShroudStatus					m_shroudedness[MAX_PLAYER_COUNT];
	ObjectShroudStatus					m_shroudednessPrevious[MAX_PLAYER_COUNT];	///<previous frames value of m_shroudedness						
	Bool												m_everSeenByPlayer[MAX_PLAYER_COUNT];		///<whether this object has ever been seen by a given player.
	const PartitionCell					*m_lastCell;							///< The last cell I thought my center was in.
	
	/**
		Given a shape's geometry and size parameters, calculate the maximum number of COIs
		that the object could possibly occupy.
	*/
	Int calcMaxCoiForShape(GeometryType geom, Real majorRadius, Real minorRadius, Bool isSmall);

	/**
		Given an object's geometry and size parameters, calculate the maximum number of COIs
		that the object could possibly occupy. (This simply extracts the information from the object
		and calls calcMaxCoiForShape.)
	*/
	Int calcMaxCoiForObject();

	/**
		allocate the array of COIs (m_coiArray) for this module.
	*/
	void allocCoiArray();

	/** 
		free the array of COIs (m_coiArray) for this module (if any).
	*/
	void freeCoiArray();

	/**
			marks self as touching no cells. (and any previous cells as not touching self!)
	*/
	void removeAllTouchedCells();									

	/**
		this discards all current 'touch' information (via removeAllTouchedCells) and recalculates
		the cells touched by this module, based on the object's geometry. this will be called frequently and so
		needs to be as efficient as possible.
	*/
	void updateCellsTouched();

	/// the ground an Object or a ghost stands on
	struct Footprint
	{
		GeometryType	m_geom;
		Bool					m_isSmall;			///< at most four cells, so a simpler fill does
		Coord3D				m_pos;
		Real					m_angle;
		Real					m_majorRadius;
		Real					m_minorRadius;
	};
	Footprint getFootprint() const;

	/// calls visit with every cell the footprint overlaps, each once and always in the same order
	template <class Visit> static void visitCells(const Footprint &footprint, Visit visit);

	/** TRUE when updateCellsTouched would change nothing but the shroud status: its Object still covers
		the cells it is listed in, its center is in the same one and it has the same owner. */
	Bool isInItsCells() const;

	void noteBodyInCells();		///< tells its COIs where its Object stands now

	/**
		do a careful test of the geometries of 'this' and 'that', and return
		true iff the geometries touch (or intersect). if true is returned,
		loc will be filled in to the collision location, and normal will be
		filled in to the normal to the surface of 'this' at the collide location.
	*/
	Bool collidesWith(const PartitionData *that, CollideLocAndNormal *cinfo) const;

public:

	PartitionData();

	void attachToObject( Object* object );
	void detachFromObject( void );
	void prefetchHotFields( void ) const;		///< asks for the lines a moving object's updates read
	/// as many cell intersections as the object's geometry needs now (Object::xfer, a loaded geometry)
	void resizeCoisForGeometry( void );
	void attachToGhostObject(GhostObject* object);
	void detachFromGhostObject(void);

	void setNext( PartitionData *next ) { m_next = next; }			///< set next pointer
	PartitionData *getNext( void ) { return m_next; }						///< get the next pointer
	void setPrev( PartitionData *prev ) { m_prev = prev; }			///< set the prev pointer
	PartitionData *getPrev( void ) { return m_prev; }						///< get the prev pointer

	/// mark the given module as being "dirty", needing recalcing during next update phase.
	// if needToUpdateCells is true, we'll recalc the partition cells it touches and do collision testing.
	// if needToUpdateCells is false, we'll just do the collision testing.
	void makeDirty(Bool needToUpdateCells);

	Bool isInNeedOfUpdatingCells() const { return m_dirtyStatus == NEED_CELL_UPDATE_AND_COLLISION_CHECK; }
	Bool isDirty() const { return m_dirtyStatus != NOT_DIRTY; }

	void invalidateShroudedStatusForPlayer(Int playerIndex);
	void invalidateShroudedStatusForAllPlayers();

	Bool isInSightOf(Int playerIndex);	///< is any cell it touches clear for that player, read straight from the cells
	Bool isFullyShroudedFor(Int playerIndex);	///< is every cell it touches shrouded for that player

	ObjectShroudStatus getShroudedStatus(Int playerIndex);
	/** What getShroudedStatus would answer now, writing nothing: no cached status, no previous status,
		no "ever seen", no ghost snapshot. A logic job asks this and the logic thread replays the real
		question later in the same order (ShroudPeekRecord). */
	ObjectShroudStatus peekShroudedStatus(Int playerIndex) const;

	inline Int wasSeenByAnyPlayers() const	///<check if a player in the game has seen the object but is now looking at fogged version.
	{	
		// i is declared outside the loop because the trailing return reads it:
		// under VC6 for-scope that was MAX_PLAYER_COUNT, and callers treat any
		// value >= MAX_PLAYER_COUNT as "nobody".
		Int i;
		for (i=0; i<MAX_PLAYER_COUNT; i++)
			if (m_everSeenByPlayer[i] && m_shroudedness[i] == OBJECTSHROUD_FOGGED)
				return i;
		return i;
	}


	Int getControllingPlayerIndex() const;


	Object *getObject() { return m_object; }				///< return the Object that owns this module
	const Object *getObject() const { return m_object; }				///< return the Object that owns this module
	void friend_setObject(Object *object) { m_object = object;}	///< to be used only by the partition manager.
	GhostObject *getGhostObject() const { return m_ghostObject; }	///< return the ghost object that serves as fogged memory of object.
	void friend_setGhostObject(GhostObject *object) {m_ghostObject=object;}	///<used by ghost object manager to free link to partition data.
	void friend_setShroudednessPrevious(Int playerIndex,ObjectShroudStatus status); ///<only used to restore state after map border resizing and/or xfer!
	ObjectShroudStatus friend_getShroudednessPrevious(Int playerIndex) {return m_shroudednessPrevious[playerIndex];}
	
	void friend_removeAllTouchedCells() { removeAllTouchedCells(); }	///< this is only for use by PartitionManager
	void friend_updateCellsTouched()	{ updateCellsTouched(); } ///< this is only for use by PartitionManager
	Int friend_getCoiInUseCount() { return m_coiInUseCount; } ///< this is only for use by PartitionManager
	Int friend_getCountedPlayer() const { return m_countedPlayer; } ///< only for CellAndObjectIntersection
	Bool friend_isSightBlocker() const { return m_sightBlocker; } ///< only for CellAndObjectIntersection
	void refreshCountedPlayer();	///< move this module's per-player cell counts to its Object's current controlling player
	Bool friend_collidesWith(const PartitionData *that, CollideLocAndNormal *cinfo) const { return collidesWith(that, cinfo); }	///< this is only for use by PartitionContactList

	// these are only for use by getClosestObjects.
	// (note, if we ever use other bits in this, smarten this up...)
	Int friend_getDoneFlag() { return m_doneFlag; }
	void friend_setDoneFlag(Int i) { m_doneFlag = i; }

	// these are only for use by PartitionManager's module array
	Int friend_getModuleIndex() const { return m_moduleIndex; }
	void friend_setModuleIndex(Int index)
	{
		m_moduleIndex = index;
		for (Int i = 0; i < m_coiInUseCount; ++i)
			m_coiArray[i].friend_setModuleIndex(index);
	}

};

//=====================================
/**
	this is an ABC. PartitionData::iterate allows you to pass multiple filters
	to filter out objects you don't want. it calls this method on the objects
	in question; any that get false returned, are not iterated. Note that
	either modMain or posMain will be null, but not both: the filter must be aware
	of this, and respond appropriately. (ie, the filter may be used for filtering
	against an object, or against a position.)
*/
class PartitionFilter
{
public:
	virtual Bool allow(Object *objOther) = 0;
	/** TRUE when allow() only reads: it writes no member, cache, counter or Object, allocates nothing and
		draws no random number, along every path. A gather whose filters all say so splits its walk across
		the logic thread's job pool (LOGIC-PARALLEL.md), where allow() runs on several threads at once and
		may be asked twice of one Object. A worker is not the logic thread: anything keyed on
		LogicThread::t_isLogicThread or GameLogic::isInGameLogicUpdate answers differently there, so a
		filter that reaches one stays FALSE. FALSE, the default, keeps the walk on one thread. */
	virtual Bool isReadOnly() const { return FALSE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() = 0;
#endif
};

//=====================================
/** 
	Reject any objects that aren't currently flying.
*/
class PartitionFilterIsFlying : public PartitionFilter
{
public:
	PartitionFilterIsFlying() { }
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterIsFlying"; }
#endif
};

//=====================================
class PartitionFilterWouldCollide : public PartitionFilter
{
private:
	Coord3D m_position;
	GeometryInfo m_geom;
	Real m_angle;
  Bool m_desiredCollisionResult;  // collision must match this for allow to return true
public:
	PartitionFilterWouldCollide(const Coord3D& pos, const GeometryInfo& geom, Real angle, Bool desired);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterWouldCollide"; }
#endif
};

//=====================================
/** 
	Reject any objects that aren't controlled by the same player.
*/
class PartitionFilterSamePlayer : public PartitionFilter
{
private:
	const Player *m_player;
public:
	PartitionFilterSamePlayer(const Player *player) : m_player(player) { }
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterSamePlayer"; }
#endif
};

//=====================================
/** 
	Reject any objects that don't match the alliance
	affiliations compared with 'm_obj'. You 
	may reject objects that are allied, neutral,
	or enemy with respect to it.
*/
class PartitionFilterRelationship : public PartitionFilter
{
private:
	const Object *m_obj;
	Int m_flags;
public:
	enum RelationshipAllowTypes
	{
		ALLOW_ALLIES					= (1<<ALLIES),		///< allow objects that m_obj considers allies
		ALLOW_ENEMIES					= (1<<ENEMIES),		///< allow objects that m_obj considers enemy 
		ALLOW_NEUTRAL					= (1<<NEUTRAL)		///< allow objects that m_obj considers neutral
	};
	PartitionFilterRelationship(const Object *obj, Int flags) : m_obj(obj), m_flags(flags) { }
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRelationship"; }
#endif
};

//=====================================
/**
	Reject any objects that aren't on the specific 
	team.
*/
class PartitionFilterAcceptOnTeam : public PartitionFilter
{
private:
	const Team *m_team;
public:
	PartitionFilterAcceptOnTeam(const Team *team);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterAcceptOnTeam"; }
#endif
};

//=====================================
/**
	Reject any objects that aren't on the specific 
	squad.
*/
class PartitionFilterAcceptOnSquad : public PartitionFilter
{
private:
	const Squad *m_squad;
public:
	PartitionFilterAcceptOnSquad(const Squad *squad);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterAcceptOnSquad"; }
#endif
};

//=====================================
/** 
	Reject any objects that are not within clear line-of-sight
	of a given object. "Line of sight" takes into account
	terrain (ie, no hills between 'em) but does not
	yet take into account structures. Note that this
	requires more computation that other filters, so
	this should generally put toward the end of the filter
	list so that simpler filters can reject other (simpler)
	cases earlier.
*/
class PartitionFilterLineOfSight : public PartitionFilter
{
private:
	const Object *m_obj;
public:
	PartitionFilterLineOfSight(const Object *obj);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterLineOfSight"; }
#endif
};

//=====================================
/**
	Only objects that Can Possibly be attacked by the given object
*/
class PartitionFilterPossibleToAttack : public PartitionFilter
{
private:
	const Object *m_obj;
	CommandSourceType m_commandSource;
	AbleToAttackType m_attackType;
public:
	PartitionFilterPossibleToAttack(AbleToAttackType t, const Object *obj, CommandSourceType commandSource);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPossibleToAttack"; }
#endif
};

//=====================================
/**
	Only objects that Can Possibly be entered by the given object
*/
class PartitionFilterPossibleToEnter : public PartitionFilter
{
private:
	const Object *m_obj;
	CommandSourceType m_commandSource;

public:
	PartitionFilterPossibleToEnter(const Object *obj, CommandSourceType commandSource);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPossibleToEnter"; }
#endif
};

//=====================================
/**
	Only objects that Can Possibly be hijacked by the given object
*/
class PartitionFilterPossibleToHijack : public PartitionFilter
{
private:
	const Object *m_obj;
	CommandSourceType m_commandSource;

public:
	PartitionFilterPossibleToHijack(const Object *obj, CommandSourceType commandSource);
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPossibleToHijack"; }
#endif
};

//=====================================
/**
 * Accept only the last object who attacked me. Very fast.
 */
class PartitionFilterLastAttackedBy : public PartitionFilter
{
private:
	ObjectID m_lastAttackedBy;
public:
	PartitionFilterLastAttackedBy(Object *obj);
	virtual Bool allow(Object *other);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterLastAttackedBy"; }
#endif
};

//=====================================
/** 
	Only objects that match the given masks are accepted.
*/
class PartitionFilterAcceptByObjectStatus : public PartitionFilter
{
private:
	ObjectStatusMaskType m_mustBeSet, m_mustBeClear;
public:
	PartitionFilterAcceptByObjectStatus( ObjectStatusMaskType mustBeSet, ObjectStatusMaskType mustBeClear) : m_mustBeSet(mustBeSet), m_mustBeClear(mustBeClear) { }
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterAcceptByObjectStatus"; }
#endif
};

//=====================================
/** 
	Just like PartitionFilterAcceptByObjectStatus, except that objects
	that match the given masks are REJECTED.
*/
class PartitionFilterRejectByObjectStatus : public PartitionFilter
{
private:
	ObjectStatusMaskType m_mustBeSet, m_mustBeClear;
public:
	PartitionFilterRejectByObjectStatus( ObjectStatusMaskType mustBeSet, ObjectStatusMaskType mustBeClear ) 
		: m_mustBeSet(mustBeSet), m_mustBeClear(mustBeClear)
	{
	}
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRejectByObjectStatus"; }
#endif
};

//=====================================
/** 
	Objects that are stealthed and not detected or disguised are accepted or rejected based on allow bool.
*/
class PartitionFilterStealthedAndUndetected : public PartitionFilter
{
private:
	const Object *m_obj;
	Bool m_allow;
public:
	PartitionFilterStealthedAndUndetected( const Object *obj, Bool allow ) { m_obj = obj; m_allow = allow; }
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterStealthedAndUndetected"; }
#endif
};

//=====================================
/** 
	Only objects that match the given masks are accepted.
*/
class PartitionFilterAcceptByKindOf : public PartitionFilter
{
private:
	KindOfMaskType m_mustBeSet, m_mustBeClear;
public:
	PartitionFilterAcceptByKindOf(const KindOfMaskType& mustBeSet, const KindOfMaskType& mustBeClear) : m_mustBeSet(mustBeSet), m_mustBeClear(mustBeClear) { }
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterAcceptByKindOf"; }
#endif
};

//=====================================
/** 
	Just like PartitionFilterAcceptByKindOf, except that objects
	that match the given masks are REJECTED.
*/
class PartitionFilterRejectByKindOf : public PartitionFilter
{
private:
	KindOfMaskType m_mustBeSet, m_mustBeClear;
public:
	PartitionFilterRejectByKindOf(const KindOfMaskType& mustBeSet, const KindOfMaskType& mustBeClear) 
		: m_mustBeSet(mustBeSet), m_mustBeClear(mustBeClear)
	{
	}
	virtual Bool allow(Object *objOther);
	virtual Bool isReadOnly() const { return TRUE; }
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRejectByKindOf"; }
#endif
};

//=====================================
/** 
 * Reject any objects "behind" the given object.
 * This is a 3D check.
 */
class PartitionFilterRejectBehind: public PartitionFilter
{
private:
	Object *m_obj;
public:
	PartitionFilterRejectBehind( Object *obj );
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRejectBehind"; }
#endif
};

//=====================================
/**
 * Allow only living victims
 */
class PartitionFilterAlive : public PartitionFilter
{
public:
	PartitionFilterAlive(void) { }
	virtual Bool isReadOnly() const { return TRUE; }
protected:
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterAlive"; }
#endif
};

//=====================================
/**
 * If obj is on the map, reject all off-map objects.
 * If obj is off the map, reject all on-map objects.
 */
class PartitionFilterSameMapStatus : public PartitionFilter
{
private:
	const Object *m_obj;
public:
	PartitionFilterSameMapStatus(const Object *obj) : m_obj(obj) { }
	virtual Bool isReadOnly() const { return TRUE; }
protected:
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterSameMapStatus"; }
#endif
};

//=====================================
/**
 * If obj is on the map, accept it.
 */
class PartitionFilterOnMap : public PartitionFilter
{
public:
	PartitionFilterOnMap() { }
	virtual Bool isReadOnly() const { return TRUE; }
protected:
	virtual Bool allow(Object *objOther);
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterOnMap"; }
#endif
};

//=====================================
/**
 * Reject buildings, unless they can attack, or 
 * we are the computer-controlled AI and the building
 * is owned by the enemy.
 */
class PartitionFilterRejectBuildings : public PartitionFilter
{
private:
	const Object *m_self;
	Bool m_acquireEnemies;
public:
	PartitionFilterRejectBuildings(const Object *o);
	virtual Bool isReadOnly() const { return TRUE; }
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRejectBuildings"; }
#endif
};

//=====================================
/**
 * Accept/Reject Insignificant buildings
 * Note: This will allow things that 
 */
class PartitionFilterInsignificantBuildings : public PartitionFilter
{
private:
	Bool m_allowNonBuildings;
	Bool m_allowInsignificant;
public:
	PartitionFilterInsignificantBuildings(Bool allowNonBuildings, Bool allowInsignificant) : 
			m_allowNonBuildings(allowNonBuildings), m_allowInsignificant(allowInsignificant) {}
	virtual Bool isReadOnly() const { return TRUE; }
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterInsignificantBuildings"; }
#endif
};

//=====================================
/**
 * Accept if they are at least partly clear, not wholly fogged or shrouded
 */
/** The shroud questions a logic job asked, in order, with whether peekShroudedStatus's answer let the
	object through. The logic thread asks them again for real (replayShroudPeeks): the same side effects in
	the same order, and the job's answer stands only if every reply lets the same objects through. The
	verdict, not the status: fogged against shrouded hangs on "ever seen", which the drawing loop writes
	on each machine for its own player, while at least partly clear is the cells' alone. */
struct ShroudPeekRecord
{
	enum { CAPACITY = 48 };
	const Object				*objects[ CAPACITY ];
	Bool								inSight[ CAPACITY ];	///< the answer was CLEAR or PARTIAL_CLEAR, what the fog filter lets through
	Int									playerIndex;
	Int									count;
	Bool								overflowed;
};
Bool replayShroudPeeks( const ShroudPeekRecord &record );

class PartitionFilterFreeOfFog : public PartitionFilter
{
private:
	Int m_comparisonIndex;
	ShroudPeekRecord *m_peeks;		///< when set, peek and record instead of asking (a logic job's search)
public:
	PartitionFilterFreeOfFog(Int toWhom) :
			m_comparisonIndex(toWhom), m_peeks(NULL){}
	void peekInto( ShroudPeekRecord *record ) { m_peeks = record; }
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterFreeOfFog"; }
#endif
};

//=====================================
/**
 * Accept repulsor (enemies, or flagged as repulsor).
 */
class PartitionFilterRepulsor : public PartitionFilter
{
private:
	const Object *m_self;
public:
	PartitionFilterRepulsor(const Object *o) : m_self(o) { }
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRepulsor"; }
#endif
};

//=====================================
/**
 * Reject all objects outside of the irregularly shaped area defined by the set of points
 * passed in at creation. This is done using the even-odd rule against the points, assuming
 * that the area is closed.
 */
class PartitionFilterIrregularArea : public PartitionFilter
{
private:
	Coord3D *m_area;
	Int m_numPointsInArea;

public:
	PartitionFilterIrregularArea(Coord3D* area, Int numPointsInArea) : m_area(area), m_numPointsInArea(numPointsInArea) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterIrregularArea"; }
#endif
};

//=====================================
/**
 * Reject all objects inside the irregularly trigger area
 * passed in at creation. This is done using the even-odd rule against the points, assuming
 * that the area is closed.
 */
class PartitionFilterPolygonTrigger : public PartitionFilter
{
private:
	const PolygonTrigger *m_trigger;

public:
	PartitionFilterPolygonTrigger(const PolygonTrigger *trigger) : m_trigger(trigger) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPolygonTrigger"; }
#endif
};

//=====================================
/**
 * Reject all objects that aren't (or are) the player
 * passed in at creation. .
 */
class PartitionFilterPlayer : public PartitionFilter
{
private:
	const Player *m_player;
	Bool  m_match;

public:
	PartitionFilterPlayer(const Player *player, Bool match) : m_player(player), m_match(match) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPlayer"; }
#endif
};

//=====================================
/**
 * Allow or reject (based on match) all Objects whose affiliation matches one of those
 * specified by 
 */
class PartitionFilterPlayerAffiliation : public PartitionFilter
{
private:
	const Player *m_player;
	Bool  m_match;
	UnsignedInt m_affiliation;

public:
	// whichAffiliation should use AllowPlayerRelationship flags specified in PlayerList.h
	PartitionFilterPlayerAffiliation(const Player *player, UnsignedInt whichAffiliation, Bool match)
		: m_player(player), m_affiliation(whichAffiliation), m_match(match) 
	{
	}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterPlayerAffiliation"; }
#endif
};

//=====================================
/**
 * Accept all objects that aren't (or are) the thing
 * passed in at creation. .
 */
class PartitionFilterThing : public PartitionFilter
{
private:
	const ThingTemplate *m_tThing;
	Bool  m_match;

public:
	PartitionFilterThing(const ThingTemplate *thing, Bool match) : m_tThing(thing), m_match(match) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterThing"; }
#endif
};

//=====================================
/**
 * Accept all objects that can/cannot be garrisoned by anyone.
 */
class PartitionFilterGarrisonable : public PartitionFilter
{
private:
	Player *m_player;
	Bool  m_match;

public:
	PartitionFilterGarrisonable( Bool match ) : m_match(match) 
	{
		//Added By Sadullah Nader
		//Initializations 
		m_player = NULL;
		//
	}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterGarrisonable"; }
#endif
};

//=====================================
/**
 * Accept all objects that can/cannot be garrisoned by source *Player*.
 */
class PartitionFilterGarrisonableByPlayer : public PartitionFilter
{
private:
	Player *m_player;
	Bool  m_match;
	CommandSourceType m_commandSource;

public:
	PartitionFilterGarrisonableByPlayer( Player *player, Bool match, CommandSourceType commandSource ):
			m_player(player), m_match(match), m_commandSource(commandSource) 
	{
	}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterGarrisonableByPlayer"; }
#endif
};

//=====================================
/**
 * Accept all objects that are/n't unmanned. 
 */
class PartitionFilterUnmannedObject : public PartitionFilter
{
private:
	Bool  m_match;

public:
	PartitionFilterUnmannedObject( Bool match ) : m_match(match) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterUnmannedObject"; }
#endif
};

//=====================================
/**
 * Accept all objects that can/cannot have object X perform a command ability on them
 */
class PartitionFilterValidCommandButtonTarget : public PartitionFilter
{
private:
	Object *m_source;
	const CommandButton *m_commandButton;
	Bool m_match;
	CommandSourceType m_commandSource;

public:
	PartitionFilterValidCommandButtonTarget( Object *source, const CommandButton *commandButton, Bool match, CommandSourceType commandSource) : 
		m_source(source), m_commandButton(commandButton), m_match(match), m_commandSource(commandSource) {}
protected:
	virtual Bool allow( Object *other );
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterValidCommandButtonTarget"; }
#endif
};

//=====================================
/**
	Which objects the gather that PartitionManager::visitNearestFirst stands in for would hold, and in what
	order its list would hand them out. It walks the master list when its range reaches every cell and the
	cells in rings otherwise (getClosestObjects), and the ring walk holds only objects in a cell of a ring it
	reaches that some player of the mask touches.
*/
//=====================================
class PartitionGatherOrder
{
public:
	Bool holds( const Object *obj ) const;
	Bool listsBefore( const Object *a, const Object *b ) const;
private:
	friend class PartitionManager;
	PartitionManager	*m_manager;
	Bool							m_rings;
	Int								m_cellX, m_cellY;		///< the gather's center cell, unclamped
	Int								m_ringLimit;
	PlayerMaskType		m_players;
};

//=====================================
/**
	What PartitionManager::visitNearestFirst hands the objects to. visit gets every object that passes the
	gather's distance and filters, in no order the answer may depend on; the order says which of them the
	gather would hold and how it would list them. isSettled is asked before each ring further out whether no
	object at least minDist away, by the distance FROM_BOUNDINGSPHERE_2D measures, could change the answer.
*/
//=====================================
class PartitionNearestFirstVisitor
{
public:
	virtual ~PartitionNearestFirstVisitor() { }
	virtual void visit( Object *obj, Real distSqr, const PartitionGatherOrder &order ) = 0;
	virtual Bool isSettled( Real minDist ) const = 0;
};

//=====================================
/**
	PartitionManager is the singleton class that manages the entire partition/collision
	system. It maintains the set of PartitionCells that correspond to the world system,
	and updates the PartitionDatas as needed during update phase.
*/
class PartitionManager : public SubsystemInterface, public Snapshot
{
	friend class PartitionContactList;	// the module array and the jobs' stamps

private:

#ifdef FASTER_GCO
	typedef std::vector<ICoord2D>		OffsetVec;
	typedef std::vector<OffsetVec>	RadiusVec;
#endif

	PartitionData		*m_moduleList;		///< master partition module list

	/** m_moduleList again as an array, oldest first, with NULL where a module left: walked from the back
		it is the list's order. The whole-map walk reads it, so it waits on independent loads instead of on
		each m_next in turn (most of a hunt scan's time), and can split it across threads. */
	std::vector<PartitionData *>	m_moduleArray;
	Int							m_moduleArrayHoles;

	/** gatherFromJob's visited marks, one array a JobSystem::threadSlot indexed like m_moduleArray: a
		module is visited in this query when its stamp is the slot's current epoch. */
	enum { JOB_GATHER_SLOTS = 32 };
	std::vector<Int>	m_jobStamps[ JOB_GATHER_SLOTS ];
	/// padded to a cache line, because every thread counts its own up for every query
	struct JobEpoch
	{
		Int							m_count = 0;
		Byte						m_padding[ 60 ];
	};
	JobEpoch				m_jobEpoch[ JOB_GATHER_SLOTS ];

	void addToModuleArray( PartitionData *mod );
	void removeFromModuleArray( PartitionData *mod );

	Region3D				m_worldExtents;		///< should be same as TheTerrainLogic->getExtents()
	Real						m_cellSize;				///< edge size of each cell, in world coord space
	Real						m_cellSizeInv;		///< 1/cellSize (used for efficiency)
	Int							m_cellCountX;			///< number of cells, x
	Int							m_cellCountY;			///< number of cells, y
	Int							m_totalCellCount;	///< x * y
	PartitionCell*	m_cells;					///< array of cells

	/// in the order they were dirtied, NULL where one left; an update takes the newest first
	std::vector<PartitionData *>	m_dirtyModules;

	/// what the jobs found out about one of the modules this update took
	struct DirtyModule
	{
		PartitionData	*m_module;
		Bool					m_changesCells;		///< it is no longer in the cells it is listed in
		Bool					m_goesLooking;		///< for contacts, which a structure or a ghost never does
	};
	std::vector<DirtyModule>			m_takenModules;
	std::vector<PartitionData *>	m_takenOrder;			///< m_dirtyModules as this update found it
	static void takeDirtyModuleJob( Int index, void *manager );

	Bool						m_updatedSinceLastReset;	///< Used to force a return of OBJECTSHROUD_INVALID before update has been called.
	Bool						m_cellsFromSave;					///< see isKeepingCellsFromSave
	/* The objects waiting in m_dirtyModules when the game was saved, head first, and whether each wanted
		 its cells updated as well (xfer 4).  Two units standing in each other mark each other dirty on
		 every collision, so the next frame tests them again; a load that dropped the list let them stand
		 overlapped and never tested, and the loaded game played a different match.  stopKeepingCellsFromSave
		 lays it back, once the update that ends the load has emptied the list. */
	std::vector< std::pair<ObjectID, Bool> > m_loadedDirty;
	/* Each cell's objects in the order its list held them when the game was saved (xfer 5): cell index,
		 count, IDs head first, for cells listing two or more.  An object goes to the head of a cell's list
		 every time it moves, and that order is the order collisions and range searches meet the objects
		 in.  The update that ends a load lists them in load order instead; stopKeepingCellsFromSave puts
		 the saved order back. */
	std::vector< Int > m_loadedCellOrder;
	/* The objects of m_moduleArray in its order when the game was saved (xfer 6), the order those in
		 contact are looked at again in.  A unit out of a transport went to its back; a load puts them all
		 there in load order until stopKeepingCellsFromSave. */
	std::vector< ObjectID > m_loadedModuleOrder;

	std::deque<SightingInfo *> m_pendingUndoShroudReveals;	///< Undos waiting for their frame, sorted by it: an unlook waits a constant and goes on the back, a timed reveal is inserted in order

	/** A blocked reveal asked for. While update puts the moved objects back in their cells the looks they
		take gather here, and all of them are worked out together once every object stands where it is now. */
	struct QueuedLook
	{
		SightingInfo *m_sighting;
		const Object *m_looker;
		Real m_flatRange;
	};
	std::vector<QueuedLook>	m_queuedLooks;
	Bool										m_queueingLooks;

#ifdef FASTER_GCO
	Int							m_maxGcoRadius;
	RadiusVec				m_radiusVec;
	OffsetVec				m_ringOffsets;		///< m_radiusVec end to end, the ring walk's order, so a gather can split it
	std::vector<Int>	m_ringStart;			///< where each radius starts in m_ringOffsets, one past the last at the end
#endif

	/** Every registered Object again, by the cell its center stands in now, for visitNearestFirst. A cell's
		COIs are where the Object stood at the last update, and it may creep below the move threshold that
		redoes them; this list moves on every report (noteObjectMovedOrResized). An Object wider than
		CENTER_GRID_MAX_RADIUS sits in m_centerBig instead, so a cell's bound needs no radius bigger. */
	std::vector<PartitionData *>	m_centerCells;
	PartitionData		*m_centerBig;
	Bool						m_centerGridValid;	///< built by update after an init, reset or load; untouched until then
	Int centerCellOf( const Object *obj ) const;
	/// the center grid's cell for a position: clamped onto the grid, a NaN in the first column or row
	inline Int centerIndexOf( const Coord3D *pos ) const
	{
		const Real fx = (pos->x - m_worldExtents.lo.x) * m_cellSizeInv;
		const Real fy = (pos->y - m_worldExtents.lo.y) * m_cellSizeInv;
		const Int x = fx >= 0.0f ? (fx < (Real)m_cellCountX ? (Int)fx : m_cellCountX - 1) : 0;
		const Int y = fy >= 0.0f ? (fy < (Real)m_cellCountY ? (Int)fy : m_cellCountY - 1) : 0;
		return y * m_cellCountX + x;
	}
	void linkCenter( PartitionData *mod );
	void buildCenterGrid( void );

	friend class PartitionGatherOrder;
	/// where the ring walk first meets obj, as its ring, its cell's place in the ring and its place in that cell; FALSE if never
	Bool ringMeeting( const PartitionGatherOrder &order, const Object *obj, Bool firstOnly, Int &ring, Int &slot, Int &place );

protected:

	/**
		This is an internal function that is used to implement the public 
		getClosestObject and iterateObjects calls. 
	*/
	Object *getClosestObjects(
		const Object *obj, 
		const Coord3D *pos, 
		Real maxDist, 
		DistanceCalculationType dc, 
		PartitionFilter **filters, 
		SimpleObjectIterator *iter,	// if nonnull, append ALL satisfactory objects to the iterator (not just the single closest)
		Real *closestDistArg,
		Coord3D *closestVecArg,
		PlayerMaskType onlyPlayers = PLAYERMASK_ALL,
		Bool anyWillDo = false,	// stop at the first satisfactory object, whichever it is
		Bool walkAsGather = false	// with anyWillDo: walk the way a gathering query (iter) would
	);

	void shutdown( void );

	/// used to validate the positions for findPositionAround family of methods
	Bool tryPosition( const Coord3D *center, Real dist, Real angle,
										const FindPositionOptions *options, Coord3D *result );

	typedef Int (*CellAlongLineProc)(PartitionCell* cell, void* userData);

	Int iterateCellsAlongLine(const Coord3D& pos, const Coord3D& posOther, CellAlongLineProc proc, void* userData);
	
	// note iterateCellsBreadthFirst returns the cell index that made the CellBreadthFirstProc return
	// non-Zero.
	typedef Int (*CellBreadthFirstProc)(PartitionCell* cell, void* userData);
	Int iterateCellsBreadthFirst(const Coord3D *pos, CellBreadthFirstProc proc, void *userData);

#ifdef FASTER_GCO
	Int calcMinRadius(const ICoord2D& cur);
	void calcRadiusVec();
#endif

	// These are all friend functions now. They will continue to function as before, but can be passed into 
	// the DiscreteCircle::drawCircle function.
	friend void hLineAddLooker(Int x1, Int x2, Int y, void *playerIndex);
	friend void hLineRemoveLooker(Int x1, Int x2, Int y, void *playerIndex);
	friend void hLineAddShrouder(Int x1, Int x2, Int y, void *playerIndex);
	friend void hLineRemoveShrouder(Int x1, Int x2, Int y, void *playerIndex);

	friend void hLineAddThreat(Int x1, Int x2, Int y, void *threatValueParms);
	friend void hLineRemoveThreat(Int x1, Int x2, Int y, void *threatValueParms);
	friend void hLineAddValue(Int x1, Int x2, Int y, void *threatValueParms);
	friend void hLineRemoveValue(Int x1, Int x2, Int y, void *threatValueParms);

	/// add or take away a looker on every cell each sighting recorded as revealed
	void applyRecordedReveals( const SightingInfo *const *sightings, Int count, Bool reveal );

	void findRevealedCells( SightingInfo *sighting, const Object *looker, Real flatRange );
	static void findRevealedCellsJob( Int index, void *managerVoid );
	void runQueuedLooks();

	void processPendingUndoShroudRevealQueue(Bool considerTimestamp = TRUE);				///< keep popping and processing untill you get to one that is in the future
	void resetPendingUndoShroudRevealQueue();					///< Just delete everything in the queue without doing anything with them

public:

	PartitionManager( void );
	virtual ~PartitionManager( void );

	// --------------- inherited from Subsystem interface -------------
	virtual void init( void );			///< initialize
	virtual void reset( void );			///< system reset
	virtual void update( void );		///< system update

	/* Range queries made this logic frame, and objects looked at inside them. getClosestObjects is
		 the most expensive single function in an eight-player match; these say whether that is a few
		 huge queries or a great many small ones, which is not something a sampling profile can tell
		 you. GameLogic zeroes them at the top of its frame and the slow-frame log reads them. */
	static Int getQueryCountThisFrame( void );
	static Int getGatherCountThisFrame( void );		///< of those, the ones that keep every hit in a sorted iterator
	static Int getQueryObjectCountThisFrame( void );
	static void resetQueryCounts( void );
	/** The counts gathersFromJob kept to itself, added on the logic thread after the join. */
	static void noteJobGathers( Int gathers, Int objectsLookedAt );

	/** What gatherFromJob found, in the caller's own arrays (LOGIC-PARALLEL.md). */
	struct JobGather
	{
		Object	**objects;				///< in the order iterateObjectsInRange inserts them (its iterator hands them out last first)
		Real		*distSqr;					///< what the walk measured, the iterator's numeric
		Int			capacity;
		Int			count;
		Bool		overflowed;				///< more passed than there was room for: ask again on the logic thread
		Int			objectsLookedAt;	///< for noteJobGathers
	};

	/** iterateObjectsInRange's walk around obj for a job the logic thread forks: the same Objects with
		the same distances in the same order, the visited modules marked in this thread's own stamps instead
		of the done flags every other query shares, nothing allocated and no shared counter touched.
		prepareJobGathers sizes the stamps on the logic thread before the fork. FALSE, with nothing found,
		when a filter is not PartitionFilter::isReadOnly or this thread has no stamps; then the caller asks
		on its own thread. */
	Bool gatherFromJob( const Object *obj, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
											PlayerMaskType onlyPlayers, JobGather &out );

	void prepareJobGathers( void );

	/// how many objects a gather can find at most
	Int getModuleCount() const { return (Int)m_moduleArray.size(); }

	/** While one lives on a thread, a whole range query asked there (getClosestObjects and all that is
		built on it, which share done flags and allocate) answers nothing and says so in refused(). A logic
		job's search can reach one down a path nobody made job-safe, a contact weapon's reach against a
		building for one; its caller throws that job's answer away and asks on the logic thread. */
	class JobQueryGuard
	{
	public:
		JobQueryGuard( void );
		~JobQueryGuard( void );
		Bool refused( void ) const;
	};

	/** While one lives, the blocked reveals asked for gather, and its end works them all out on the job pool.
		For a pass that makes many objects look again on one frame, each of them no more than once. */
	class LookBatch
	{
	public:
		LookBatch( void );
		~LookBatch( void );
		LookBatch( const LookBatch & ) = delete;
		LookBatch &operator=( const LookBatch & ) = delete;
	private:
		const Bool m_insideAnother;
	};
	// ----------------------------------------------------------------

	// --------------- inherited from Snapshot interface --------------
	void crc( Xfer *xfer );
	void xfer( Xfer *xfer );
	void loadPostProcess( void );

	inline Bool getUpdatedSinceLastReset( void ) const { return m_updatedSinceLastReset; }

	void registerObject( Object *object );				///< add thing to system
	void unRegisterObject( Object *object );			///< remove thing from system
	void registerGhostObject( GhostObject* object);	///<recreate partition data needed to hold object (only used to restore after PM reset).
	void unRegisterGhostObject (GhostObject *object);	///< release partition data held for ghost object.

	void processEntirePendingUndoShroudRevealQueue(); ///< process every pending one regardless of timestamp

	/** A load of a save from version 3 on has every cell's shroud, air sight, threat and value as
			saved, each object's last look, shroud, threat and value with them, and the undo queue.  The
			first update after it only notes the cell each object stands in: the cell change it sees for
			every object would otherwise undo each sighting late, through the queue, and do it again at
			once, so every looker counted twice for a few seconds and a look the save did not have was
			added.  GameState clears it again after that update. */
	Bool isKeepingCellsFromSave( void ) const { return m_cellsFromSave; }
	void stopKeepingCellsFromSave( void );	///< and puts the saved dirty list back (xfer 4)

	/// return the number of PartitionCells in the x-dimension.
	Int getCellCountX() { DEBUG_ASSERTCRASH(m_cellCountX != 0, ("partition not inited")); return m_cellCountX; }

	/// return the number of PartitionCells in the y-dimension.
	Int getCellCountY() { DEBUG_ASSERTCRASH(m_cellCountY != 0, ("partition not inited")); return m_cellCountY; }

	/// return the PartitionCell located at cell coordinates (x,y).
	PartitionCell *getCellAt(Int x, Int y);
	const PartitionCell *getCellAt(Int x, Int y) const;

	/** Read only, for the mismatch dump: each of the first playerCount players' shroud levels hashed in
			cell order, one hash per band of rowsPerBand cell rows (the last band takes any rows left over),
			into bandCRCs[player * bandCount + band].  One pass over the cells. */
	void getShroudBandCRCs( Int playerCount, Int bandCount, Int rowsPerBand, UnsignedInt *bandCRCs ) const;

	/// A convenience funtion to reveal shroud at some location 
	// Queueing does not give you control of the timestamp to enforce the queue.  I own the delay, you don't.
	void doShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask);
	void undoShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask);
	void queueUndoShroudReveal( SightingInfo *sighting );	///< takes the sighting's recorded cells with it
	void doTimedShroudReveal( const Coord3D *center, Real radius, PlayerMaskType playerMask, UnsignedInt frames );	///< reveal now, undone after frames

	/** Reveal the circle around an eye except where a hill or a building stands between the eye and
		the ground, and record in the sighting which cells that was. The looker never hides behind
		itself or the building it sits in. The sighting's range is the furthest the looker could see
		from high ground; a cell lies inside it only as far as flatRange stretches from the height the
		looker stands above that cell. */
	void doBlockedShroudReveal( SightingInfo *sighting, const Object *looker, Real flatRange );

	void doShroudCover( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask);
	void undoShroudCover( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask);

	/// Perform threat map and value map updates.
	void doThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask);
	void undoThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask);
	void doValueAffect( Real centerX, Real centerY, Real radius, UnsignedInt valueVal, PlayerMaskType playerMask);
	void undoValueAffect( Real centerX, Real centerY, Real radius, UnsignedInt valueVal, PlayerMaskType playerMask);

	void getCellCenterPos(Int x, Int y, Real& xx, Real& yy);

	// find the cell that covers the world coords (wx,wy) and return its coords.
	void worldToCell(Real wx, Real wy, Int *cx, Int *cy);

	// given a distance in world coords, return the number of cells needed to cover that distance (rounding up)
	Int worldToCellDist(Real w);

	/** onlyPlayers, here and on the overloads below that take it, skips every cell no Object of those
		players touches. Pass it only when the filters already reject every Object outside them (an
		ALLOW_ENEMIES relationship filter with the asker's Team::getEnemyPlayerMask), so the answer is
		the one a full search gives. */
	Object *getClosestObject(
		const Object *obj,
		Real maxDist,
		DistanceCalculationType dc,
		PartitionFilter **filters = NULL,
		Real *closestDist = NULL,
		Coord3D *closestDistVec = NULL,
		PlayerMaskType onlyPlayers = PLAYERMASK_ALL
	);
	Object *getClosestObject(
		const Coord3D *pos,
		Real maxDist,
		DistanceCalculationType dc,
		PartitionFilter **filters = NULL,
		Real *closestDist = NULL,
		Coord3D *closestDistVec = NULL,
		PlayerMaskType onlyPlayers = PLAYERMASK_ALL
	);
	/** Some object within maxDist that the filters pass, NULL exactly when getClosestObject's answer is
		(asGathered: when iterateObjectsInRange's is empty): the first one that search meets, walking the
		way it walks, so a caller that only asks whether there is one stops there. */
	Object *getAnyObject(
		const Object *obj,
		Real maxDist,
		DistanceCalculationType dc,
		PartitionFilter **filters,
		PlayerMaskType onlyPlayers,
		Bool asGathered
	);

	/** Hands the visitor the objects iterateObjectsInRange( obj, maxDist, FROM_BOUNDINGSPHERE_2D, filters,
		ITER_FASTEST, onlyPlayers ) would look at and keep, the cells nearest obj first, until it says it is
		settled, with the order that gather would list them in. FALSE, having visited nothing, before update
		has built the center grid. */
	Bool visitNearestFirst( const Object *obj, Real maxDist, PartitionFilter **filters, PlayerMaskType onlyPlayers,
		PartitionNearestFirstVisitor *visitor );

	/// Object's report of a size change that keeps its registration
	void noteObjectMovedOrResized( PartitionData *mod );
	/** Object's report of every transform change, from where it stood to where it stands. Its list is the
		cell of the first, so a move inside one cell, most of them, costs a look at the two positions and
		leaves the module, which a still unit's jitter would otherwise fetch every frame, alone. */
	inline void noteObjectMoved( PartitionData *mod, const Coord3D *from, const Coord3D *to )
	{
		if (m_centerGridValid && centerIndexOf( from ) != centerIndexOf( to ))
			noteObjectMovedOrResized( mod );
	}
	void unlinkCenter( PartitionData *mod );	///< out of the center grid; for unRegisterObject and ~PartitionData

	Real getRelativeAngle2D( const Object *obj, const Object *otherObj );
	Real getRelativeAngle2D( const Object *obj, const Coord3D *pos );

	void getVectorTo(const Object *obj, const Object *otherObj, DistanceCalculationType dc, Coord3D& vec);
	void getVectorTo(const Object *obj, const Coord3D *pos, DistanceCalculationType dc, Coord3D& vec);

	// just like 'getDistance', but return the dist-sqr, meaning we save a sqrt() call if you don't need it.
	Real getDistanceSquared(const Object *obj, const Object *otherObj, DistanceCalculationType dc, Coord3D *vec = NULL);
	Real getDistanceSquared(const Object *obj, const Coord3D *pos, DistanceCalculationType dc, Coord3D *vec = NULL);

	// just like 'getDistanceSquared', but return the dist-sqr where the obj is at goalPos.
	Real getGoalDistanceSquared(const Object *obj, const Coord3D *goalPos, const Object *otherObj, DistanceCalculationType dc, Coord3D *vec = NULL);
	Real getGoalDistanceSquared(const Object *obj, const Coord3D *goalPos, const Coord3D *otherPos, DistanceCalculationType dc, Coord3D *vec = NULL);

#ifdef PM_CACHE_TERRAIN_HEIGHT
	// note that the 2d positions aren't guaranteed to be the actual spot within the cell where the terrain
	// is lowest or highest.... just the center of the relevant cell. this function is used for rough-n-quick
	// estimates only.
	Bool estimateTerrainExtremesAlongLine(const Coord3D& startWorld, const Coord3D& endWorld, Real* minZ, Real* maxZ, Coord2D* minZPos, Coord2D* maxZPos);
#endif

#ifdef DUMP_PERF_STATS
	void getPMStats(double& gcoTimeThisFrameTotal, double& gcoTimeThisFrameAvg);
#endif

	SimpleObjectIterator *iterateObjectsInRange(
		const Object *obj,
		Real maxDist,
		DistanceCalculationType dc,
		PartitionFilter **filters = NULL,
		IterOrderType order = ITER_FASTEST,
		PlayerMaskType onlyPlayers = PLAYERMASK_ALL	///< as for getClosestObject
	);

	SimpleObjectIterator *iterateObjectsInRange(
		const Coord3D *pos,
		Real maxDist,
		DistanceCalculationType dc,
		PartitionFilter **filters = NULL,
		IterOrderType order = ITER_FASTEST,
		PlayerMaskType onlyPlayers = PLAYERMASK_ALL	///< as for getClosestObject
	);

	SimpleObjectIterator *iterateAllObjects(PartitionFilter **filters = NULL);		

	/**
		return the Objects that would (or would not) collide with the given
		geometry.
	*/
	SimpleObjectIterator* iteratePotentialCollisions(
		const Coord3D* pos, 
		const GeometryInfo& geom,
		Real angle,
		Bool use2D = false
	);
	
	Bool isColliding( const Object *a, const Object *b ) const;

	/// Checks a geometry against an arbitrary geometry. 
	Bool geomCollidesWithGeom( const Coord3D* pos1, 
							const GeometryInfo& geom1,
							Real angle1, 
							const Coord3D* pos2, 
							const GeometryInfo& geom2,
							Real angle2 
  ) const;

	/// finding legal positions in the world
	Bool findPositionAround( const Coord3D *center,
													 const FindPositionOptions *options, 
													 Coord3D *result );

	/// return the size of a PartitionCell, in world coords.
	Real getCellSize() { return m_cellSize; }				// only for the use of PartitionData!

	/// return (1.0 / getCellSize); this is used frequently, so we cache it for efficiency
	Real getCellSizeInv() { return m_cellSizeInv; }

	/** 
		return true iff there is clear line-of-sight between the two positions.
		this only takes terrain into account; it does not consider objects, units, 
		trees, buildings, etc. 
	*/
	Bool isClearLineOfSightTerrain(const Object* obj, const Coord3D& objPos, const Object* other, const Coord3D& otherPos);

	void addToDirtyModules(PartitionData *module);
	void removeFromDirtyModules(PartitionData *module);
	void removeAllDirtyModules();

	/** 
		Reveals the map for the given player, but does not override Shroud generation.  (Script)
		*/
	void revealMapForPlayer( Int playerIndex );

	/** 
		Reveals the map for the given player, AND permanently disables all Shroud generation (Observer Mode).
		*/
	void revealMapForPlayerPermanently( Int playerIndex );

	/**
		The same for the cells whose middle lies in the world rectangle lo to hi (hi excluded): a looker on each
		for good, so the player sees them with no shroud and no fog.  Direct Strike's own half of the map.  Returns
		how many cells it opened.
		*/
	Int revealAreaForPlayerPermanently( Int playerIndex, const Coord2D &lo, const Coord2D &hi );

	/**
		Adds a layer of permanent blindness.  Used solely to undo the permanent reveal for debugging
		*/
	void undoRevealMapForPlayerPermanently( Int playerIndex );

	/** 
		Resets the shroud for the given player with passive shroud (can re-explore).
		*/
	void shroudMapForPlayer( Int playerIndex );

	/** this doesn't change the actual shroud values in logic, just pushes them
		back out to the display... this should generally only be used when the local
		player changes.
		*/
	void refreshShroudForLocalPlayer();

	/** Every cell whose middle lies outside the clear area's polygon becomes shrouded for
		every player whoever looks at it, and stays so for the rest of the map (the Apocalypse fog
		ring).  Map data: set again on every load, never saved.  Returns the cells marked. */
	Int setAlwaysShroudedOutside( const PolygonTrigger *clear );
	/// push every cell to the display again and nothing else (the shroud's colour changed): client only
	void redrawShroudForLocalPlayer();
	/// the cell at x, y is one of those
	Bool isCellAlwaysShrouded( Int x, Int y ) const;

	/**
		Shrouded has no absolute meaning.  It only makes sense to say "Shrouded for him".
	*/
	CellShroudStatus getShroudStatusForPlayer( Int playerIndex, Int x, Int y ) const;
	CellShroudStatus getShroudStatusForPlayer( Int playerIndex, const Coord3D *loc ) const;

	ObjectShroudStatus getPropShroudStatusForPlayer(Int playerIndex, const Coord3D *loc ) const; 

	Real getGroundOrStructureHeight(Real posx, Real posy);

	void getMostValuableLocation( Int playerIndex, UnsignedInt whichPlayerTypes, ValueOrThreat valType, Coord3D *outLocation );

	/** The same question, asked only of ground this player has actually seen.
		*
		* The influence map is kept per player and does no fog checking of its own, so the plain
		* getMostValuableLocation above answers out of the whole map - which is fine for a script action
		* the map author wrote deliberately, and is omniscience for an AI that is supposed to have to
		* scout (AI-ROADMAP.md A2, B4).  Returns FALSE when nothing it can see has any value, which is
		* the honest answer for an AI that has not looked yet. */
	Bool getMostValuableVisibleLocation( Int playerIndex, UnsignedInt whichPlayerTypes, ValueOrThreat valType, Coord3D *outLocation );
	void getNearestGroupWithValue( Int playerIndex, UnsignedInt whichPlayerTypes, ValueOrThreat valType, const Coord3D *sourceLocation,
																 Int valueRequired, Bool greaterThan, Coord3D *outLocation );

	// If saveToFog is true, then we are writing STORE_FOG. 
	// If saveToFog is false, then we are writing STORE_PERMENANT_REVEAL
	void storeFoggedCells(ShroudStatusStoreRestore &outPartitionStore, Bool storeToFog) const;
	void restoreFoggedCells(const ShroudStatusStoreRestore &inPartitionStore, Bool restoreToFog);
};  // end class PartitionManager

// -----------------------------------------------------------------------------
inline void PartitionManager::worldToCell(Real wx, Real wy, Int *cx, Int *cy)
{
	*cx = REAL_TO_INT_FLOOR((wx - m_worldExtents.lo.x) * m_cellSizeInv);
	*cy = REAL_TO_INT_FLOOR((wy - m_worldExtents.lo.y) * m_cellSizeInv);
}

//-----------------------------------------------------------------------------
inline Int PartitionManager::worldToCellDist(Real w)
{
	// A map object can carry any vision or shroud range, and a circle a million cells wide is a
	// float-to-int overflow and then a loop over the square of it.  Twice the grid's width plus
	// height reaches every cell from a centre well off the map, so a reveal that big touches
	// exactly the cells it touched unclamped.  The threat and value falloff divides by the radius
	// and would move, but the one retail object that sees 99999 (ChinaArtilleryCannon) has no
	// shroud range and so never draws one.  NaN fails the first test and lands on the limit.
	// Before init the counts are zero and so is m_cellSizeInv.
	const Real limit = (Real)(2 * (m_cellCountX + m_cellCountY));
	Real cells = w * m_cellSizeInv;
	if (!(cells <= limit))
		cells = limit;
	else if (cells < -limit)
		cells = -limit;
	return REAL_TO_INT_CEIL(cells);
}

//-----------------------------------------------------------------------------
inline PartitionCell *PartitionManager::getCellAt(Int x, Int y)
{
	return (x < 0 || y < 0 || x >= m_cellCountX || y >= m_cellCountY) ? NULL : &m_cells[y * m_cellCountX + x];
}
	
//-----------------------------------------------------------------------------
inline const PartitionCell *PartitionManager::getCellAt(Int x, Int y) const
{
	return (x < 0 || y < 0 || x >= m_cellCountX || y >= m_cellCountY) ? NULL : &m_cells[y * m_cellCountX + x];
}

//-----------------------------------------------------------------------------

#ifdef FASTER_GCO
// nothing
#else
class CellOutwardIterator
{
private:
	PartitionManager	*m_mgr;
	Int								m_cellCenterX, m_cellCenterY;
	Int								m_maxRadius;
	Int								m_cellRadius;
	Int								m_delta[2];
	Int								m_inc;
	Int								m_cnt;
	Int								m_axis;
	Int								m_iter;
	PartitionCell *nextCell(Bool skipEmpties);
public:
	CellOutwardIterator(PartitionManager *mgr, Int x, Int y);
	~CellOutwardIterator();
	PartitionCell *next() { return nextCell(false); }
	PartitionCell *nextNonEmpty() { return nextCell(true); }
	Int getCurCellRadius() const { return m_cellRadius; }
	Int getMaxRadius() const { return m_maxRadius; }
	void setMaxRadius(Int max) { m_maxRadius = max; }
};
#endif

//-----------------------------------------------------------------------------
//           Inlining                                                       
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//           Externals                                                     
//-----------------------------------------------------------------------------
extern PartitionManager *ThePartitionManager;  ///< object manager singleton

#endif // __PARTITIONMANAGER_H_

