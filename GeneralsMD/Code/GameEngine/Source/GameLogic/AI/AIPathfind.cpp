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

// AIPathfind.cpp
// AI pathfinding system
// Author: Michael S. Booth, October 2001
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/FlowFieldPathfinder.h"

#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/Prefetch.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "Common/LatchRestore.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"							 

#include "GameClient/Line2D.h"
#include "GameClient/TerrainRoads.h"

#include "Common/MapObject.h"

#include "GameLogic/AI.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.	


#define no_INTENSE_DEBUG

#define DEBUG_QPF

#ifdef INTENSE_DEBUG
#include "GameLogic/ScriptEngine.h"
#endif

#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include <algorithm>
#include <atomic>
#include <functional>

//------------------------------------------------------------------------------ Performance Timers
#include "Common/PerfMetrics.h"
#include "Common/PerfTimer.h"

//-------------------------------------------------------------------------------------------------

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

static inline Bool IS_IMPASSABLE(PathfindCell::CellType type) {
	// Return true if cell is impassable to ground units. jba. [8/18/2003]
	if (type==PathfindCell::CELL_IMPASSABLE) {
		return true;
	}
	if (type==PathfindCell::CELL_OBSTACLE) {
		return true;
	}
	if (type==PathfindCell::CELL_BRIDGE_IMPASSABLE) {
		return true;
	}
	return false;
}


struct TCheckMovementInfo
{
	// Input
	ICoord2D					cell;
	PathfindLayerEnum layer;
	Int								radius;
	Bool							centerInCell;
	Bool							considerTransient;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	/* An early exit was tried here and taken out again: a flag saying "stop the scan at the first
		 unit", set by the callers that only ask whether the spot is clear. It is not the exact
		 transformation it looks like - an ally with no AI update makes the full scan return false
		 outright, and stopping early can return true before reaching it - and four matches came back
		 with 111 more searches, so it does change what the game does. It bought no measurable time
		 either. Two reasons to leave it out, and the second one alone would do. */
	// Output
	Int								allyFixedCount;
	Bool							enemyFixed;
	Bool							allyMoving;
	Bool							allyGoal;
};

inline Int IABS(Int x) {	if (x>=0) return x; return -x;};

//-------------------------------------------------------------------------------------------------
// Where a logic frame's pathfinder time actually went.  The slow-frame log charged all of it to
// `processPathfindQueue`, and most slow frames run no search big enough to log itself - so the
// cost sits in the other entry points and nothing said which.  A scope object per public entry
// charges the time to a slot; only the outermost one is timed, so a `findPath` that calls
// `findHierarchicalPath` is not counted twice.  Timing only; no simulation state is read here,
// so nothing about this can go out of sync.
//-------------------------------------------------------------------------------------------------
enum { PF_QUEUE, PF_FIND, PF_CLOSEST, PF_ATTACK, PF_SAFE, PF_PATCH, PF_MOVEAWAY,
			 PF_ADJUST, PF_GOAL, PF_POS, PF_FOOTPRINT, PF_EXIST, PF_HIER,
			 PF_ZONES, PF_ZONEMOD,
			 // count-only from here down: these sit in the innermost loops, where two
			 // QueryPerformanceCounter calls each would cost more than the thing being measured.
			 // checkForMovement is the reason this group exists and was the last one to join it:
			 // a sampling profile of a four-player match put 4.6% of the whole game inside
			 // RtlQueryPerformanceCounter, and 31,590 movement checks a frame is where it came from
			 PF_MOVECHECK, PF_EXPAND, PF_MC_EXPAND, PF_MC_LINE, PF_MC_LINEPASS, PF_NEWBUCKET,
			 PF_ZONEMERGE,
			 PF_SLOTS };
static const char *thePFSlotName[ PF_SLOTS ] =
{ "queue", "find", "closest", "attack", "safe", "patch", "moveaway",
	"adjust", "goal", "pos", "footprint", "exist", "hier",
	"zones", "zonemod",
	"movecheck", "expand", "mc.expand", "mc.line", "mc.linepass", "newbucket", "zone.merge" };
static Int64 thePFTicks[ PF_SLOTS ];
static Int thePFCalls[ PF_SLOTS ];
static Int thePFDepth = 0;
static char thePFReport[ 512 ];

// The per-frame tallies above are zeroed every frame, so they only ever describe the one frame
// that happened to run over budget. These carry the same numbers for the whole match, which is
// what a headless batch needs: two builds are compared on total search size and total time, not
// on whichever frame got logged. Plus the counts that say a pathing change made things worse
// rather than merely different.
static Int64 thePFMatchTicks[ PF_SLOTS ];
static Int thePFMatchCalls[ PF_SLOTS ];
static char thePFMatchReport[ 1024 ];
static Int thePFOutOfCells = 0;			///< a search ran the shared cell-info pool dry and gave up
static Int thePFNoPath = 0;					///< a unit asked for a path and got nothing back
// the atomic ones are counted from jobs too, by the units that march ahead (AIUpdateInterface::runAhead)
static std::atomic<Int> thePFBlockedFrames = 0;	///< unit-frames spent standing behind another unit
static std::atomic<Int> thePFStuckFrames = 0;		///< of those, the ones where the blocker was not moving either

/* The three above only ever see a collision, and the thing a player complains about is a unit that
	 has stopped without one: facing the wrong way, talked down to no speed by its own steering, or
	 wedged between two allies and a wall it never quite touches. The crowd model is the only part of
	 the game that measures that, and until these existed it measured it privately, one unit at a
	 time, where no batch could read it. */
static std::atomic<Int> thePFWedgeFrames = 0;		///< unit-frames a unit wanted to move, was not moving, and had hit nothing
static std::atomic<Int> thePFWedgeWorst = 0;			///< and the longest one unit was left that way in a row
static Int thePFEscapes = 0;				///< backing-out manoeuvres started
static std::atomic<Int> thePFCrowdRepaths = 0;		///< routes given up on because nothing on them could get past
static std::atomic<Int> thePFDithers = 0;					///< units caught driving a long way and gaining nothing
/* The queue's budget is a count of cells, and the claim it makes is about the frame: these count the
	 logic frames whose queue, the zone pass left out, ran past 3 and past 5 ms. The match's queue total
	 hides the frames that blow the budget among the many that do not. */
static Int thePFQueueOver3 = 0;
static Int thePFQueueOver5 = 0;

/* How long a request stood in the path queue before it was answered, from the frame kept beside its
	 slot (PathRequestRing::queuedFrame). */
static Int thePFQServed = 0;					///< requests taken off the queue
static Int thePFQHumanServed = 0;			///< of those, human players' units'
static Int thePFQHumanWaitMax = 0;		///< and the longest one of theirs waited
static Int64 thePFQWaitSum = 0;				///< frames they waited, summed
static Int thePFQWaitMax = 0;					///< the longest one waited
static Int thePFQLate = 0;						///< answered more than a second after asking
static Int thePFQPeak = 0;						///< the deepest the queue got
static Int thePFQFull = 0;						///< refused because the queue was full
static Int thePFQCapFrames = 0;				///< frames the request cap stopped with requests left
static Int thePFQCellFrames = 0;			///< frames the cell budget stopped with requests left
static Int thePFAttackSearches = 0;		///< attack searches run on the job pool
static Int thePFAttackRepeats = 0;		///< and how often one looked further because a unit served before took the spot

/// what a job does is left out: the counters are one thread's
inline void pfBump( Int slot )
{
	if( !JobSystem::isInsideJob() )
		thePFCalls[ slot ]++;
}

class PathProfile
{
public:
	PathProfile( Int slot ) : m_slot( slot ), m_timed( thePFDepth == 0 )
	{
		thePFCalls[ slot ]++;
		if( m_timed )
		{
			thePFDepth++;
			m_start = Clock_Ticks();
		}
	}
	~PathProfile()
	{
		if( m_timed )
		{
			Int64 end;
			end = Clock_Ticks();
			thePFTicks[ m_slot ] += end - m_start;
			thePFDepth--;
		}
	}
private:
	Int m_slot;
	Bool m_timed;
	Int64 m_start;
};

// Times unconditionally, even when nested inside a PathProfile scope - the enclosing slot's
// total then includes this one.  For costs that sit *inside* an already-timed entry point and
// would otherwise be invisible.
class PathProfileInner
{
public:
	PathProfileInner( Int slot ) : m_slot( slot )
	{
		thePFCalls[ slot ]++;
		m_start = Clock_Ticks();
	}
	~PathProfileInner()
	{
		Int64 end;
		end = Clock_Ticks();
		thePFTicks[ m_slot ] += end - m_start;
	}
private:
	Int m_slot;
	Int64 m_start;
};

//-----------------------------------------------------------------------------------
static Int frameToShowObstacles;


#define ZONE_UPDATE_FREQUENCY ((UnsignedInt)(10 * LOGICFRAMES_PER_GAME_SECOND))

//-----------------------------------------------------------------------------------
PathNode::PathNode() :
	m_nextOpti(0),
	m_next(0),
	m_prev(0),
	m_nextOptiDist2D(0),
	m_canOptimize(false),
	m_id(-1)
{
	m_nextOptiDirNorm2D.x = 0;
	m_nextOptiDirNorm2D.y = 0;
	m_pos.zero();
	m_layer = LAYER_INVALID;
}

//-----------------------------------------------------------------------------------
PathNode::~PathNode()
{
}
								 
//-----------------------------------------------------------------------------------
void PathNode::setNextOptimized(PathNode *node)
{
	m_nextOpti = node;
	if (node)
	{
		m_nextOptiDirNorm2D.x = node->getPosition()->x - getPosition()->x;
		m_nextOptiDirNorm2D.y = node->getPosition()->y - getPosition()->y;
		m_nextOptiDist2D = m_nextOptiDirNorm2D.length();
		if (m_nextOptiDist2D == 0.0f) 
		{
			//DEBUG_LOG(("Warning - Path Seg length == 0, adjusting. john a.\n"));
			m_nextOptiDist2D = 0.01f;
		}
		m_nextOptiDirNorm2D.x /= m_nextOptiDist2D;
		m_nextOptiDirNorm2D.y /= m_nextOptiDist2D;
	}
	else
	{
		m_nextOptiDist2D = 0;
	}
}

//-----------------------------------------------------------------------------------
/// given a list, prepend this node, return new list
PathNode *PathNode::prependToList( PathNode *list ) 
{ 
	m_next = list; 
	if (list)
		list->m_prev = this;
	m_prev = NULL; 
	return this; 
}

//-----------------------------------------------------------------------------------
/// given a list, append this node, return new list.  slow implementation.
/// @todo optimize this
PathNode *PathNode::appendToList( PathNode *list ) 
{ 
	if (list == NULL)
	{
		m_next = NULL;
		m_prev = NULL;
		return this;
	}

	PathNode *tail;
	for( tail = list; tail->m_next; tail = tail->m_next )
		;

	tail->m_next = this;
	m_prev = tail;
	m_next = NULL;

	return list; 
}

//-----------------------------------------------------------------------------------
/// given a node, append new node to this.
void PathNode::append( PathNode *newNode ) 
{ 
	newNode->m_next = this->m_next;	
	newNode->m_prev = this;
	if (newNode->m_next) {
		newNode->m_next->m_prev = newNode;
	}
	this->m_next = newNode;

}

//-----------------------------------------------------------------------------------
/**
 * Compute direction vector to next node
 */
const Coord3D *PathNode::computeDirectionVector( void )
{
	static Coord3D dir;

	if (m_next == NULL)
	{
		if (m_prev == NULL)
		{
			// only one node on whole path - no direction
			dir.x = 0.0f;
			dir.y = 0.0f;
			dir.z = 0.0f;
		}
		else
		{
			// tail node - continue prior direction
			return m_prev->computeDirectionVector();
		}
	}
	else
	{
		dir.x = m_next->m_pos.x - m_pos.x;
		dir.y = m_next->m_pos.y - m_pos.y;
		dir.z = m_next->m_pos.z - m_pos.z;
	}

	return &dir;
}


//-----------------------------------------------------------------------------------
Path::Path():
m_path(NULL),
m_pathTail(NULL),
m_isOptimized(FALSE), 
m_blockedByAlly(FALSE),
m_cpopRecentStart(NULL),
m_cpopCountdown(MAX_CPOP),
m_cpopValid(FALSE),
m_isFlowFieldPath(FALSE),
m_flowGoalLayer(LAYER_GROUND),
m_flowLocoClass(0)
{
	m_flowAnchorGoal.x = 0;
	m_flowAnchorGoal.y = 0;
	m_cpopIn.zero();
	m_cpopOut.distAlongPath=0;
	m_cpopOut.layer = LAYER_GROUND;
	m_cpopOut.posOnPath.zero();
	m_cpopOut.bendDist = 0.0f;
	m_cpopOut.bendCos = 1.0f;
}

Path::~Path( void )
{
	PathNode *node, *nextNode;

	// delete all of the path nodes	
	for( node = m_path; node; node = nextNode )
	{
		nextNode = node->getNext();
		node->deleteInstance();
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Path::crc( Xfer *xfer )
{
}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void Path::xfer( Xfer *xfer )
{
  // version
	// 2: the cached point on the path
	// 3: each node's direction and distance to its next optimized node, as cached.  A node moved
	//    after its link was set keeps the old values, and computePointOnPath reads them.
	// 4: flow field path metadata (anchor goal cell, goal layer, loco class)
  XferVersion currentVersion = 4;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	PathNode *node = m_path;
	Int count = 0;
	while (node) {
		count++;
		node = node->getNext();
	}
	xfer->xferInt(&count);

	if (xfer->getXferMode() == XFER_SAVE)	{	
		node = m_pathTail;  // Write them out backwards.
		while (node) {
			node->m_id = count;
			xfer->xferInt(&count);
			Coord3D pos = *node->getPosition();
			xfer->xferCoord3D(&pos);
			PathfindLayerEnum layer = node->getLayer();
			xfer->xferUser(&layer, sizeof(layer));
			Bool canOpt = node->getCanOptimize();
			xfer->xferBool(&canOpt);
			Int id = -1;
			Coord2D optDir;
			Real optDist;
			if (node->getNextOptimized(&optDir, &optDist)) {
				id = node->getNextOptimized()->m_id;
			}
			xfer->xferInt(&id);
			xfer->xferReal(&optDir.x);
			xfer->xferReal(&optDir.y);
			xfer->xferReal(&optDist);
			count--;
			node = node->getPrevious();
		}
		DEBUG_ASSERTCRASH(count==0, ("Wrong data count"));
	} else {
		m_cpopValid = FALSE;
		while (count) {
			Int nodeId;
			xfer->xferInt(&nodeId);
			DEBUG_ASSERTCRASH(nodeId==count, ("Bad data"));
			Coord3D pos;
			xfer->xferCoord3D(&pos);
			PathfindLayerEnum layer;
			xfer->xferUser(&layer, sizeof(layer));
			Bool canOpt;
			xfer->xferBool(&canOpt);
			Int optID = -1;
			xfer->xferInt(&optID);
			Coord2D optDir = { 0.0f, 0.0f };
			Real optDist = 0.0f;
			if (version >= 3) {
				xfer->xferReal(&optDir.x);
				xfer->xferReal(&optDir.y);
				xfer->xferReal(&optDist);
			}
			PathNode *node = newInstance(PathNode);
			node->m_id = nodeId;
			node->setPosition(&pos);
			node->setLayer(layer);
			node->setCanOptimize(canOpt);
			PathNode *optNode = NULL;
			if (optID > 0) {
				optNode = m_path;
				while (optNode && optNode->m_id != optID) {
					optNode = optNode->getNext();
				}
				DEBUG_ASSERTCRASH (optNode && optNode->m_id == optID, ("Could not find optimized link."));
			}
			m_path = node->prependToList(m_path);
			if (m_pathTail == NULL)
				m_pathTail = node;
			if (optNode) {
				node->setNextOptimized(optNode);
				if (version >= 3)
					node->friend_setNextOptimizedCache(optDir, optDist);
			}
			count--;
		}
	}

	xfer->xferBool(&m_isOptimized);
	Int obsolete1 = 0;
	xfer->xferInt(&obsolete1);	
	UnsignedInt obsolete2 = 0;	// was written uninitialised: two saves of one path differed by stack garbage
	xfer->xferUnsignedInt(&obsolete2);
	xfer->xferBool(&m_blockedByAlly);

	/* computePointOnPath hands back the same answer for several frames, and a vehicle brakes for the
		 next bend by it, so a game loaded without the cache drives its next frames from a fresh answer
		 the uninterrupted game never saw. */
	if (version >= 2)
	{
		xfer->xferBool(&m_cpopValid);
		xfer->xferInt(&m_cpopCountdown);
		xfer->xferCoord3D(&m_cpopIn);
		xfer->xferReal(&m_cpopOut.distAlongPath);
		xfer->xferCoord3D(&m_cpopOut.posOnPath);
		xfer->xferUser(&m_cpopOut.layer, sizeof(m_cpopOut.layer));
		xfer->xferReal(&m_cpopOut.bendDist);
		xfer->xferReal(&m_cpopOut.bendCos);
		Int recentID = m_cpopRecentStart ? m_cpopRecentStart->m_id : -1;
		xfer->xferInt(&recentID);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_cpopRecentStart = NULL;
			for (const PathNode *recent = m_path; recent && recentID > 0; recent = recent->getNext())
			{
				if (recent->m_id == recentID)
				{
					m_cpopRecentStart = recent;
					break;
				}
			}
		}
	}
	if (version >= 4)
	{
		xfer->xferBool(&m_isFlowFieldPath);
		xfer->xferInt(&m_flowAnchorGoal.x);
		xfer->xferInt(&m_flowAnchorGoal.y);
		xfer->xferUser(&m_flowGoalLayer, sizeof(m_flowGoalLayer));
		xfer->xferUnsignedByte(&m_flowLocoClass);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_isFlowFieldPath = FALSE;
		m_flowAnchorGoal.x = 0;
		m_flowAnchorGoal.y = 0;
		m_flowGoalLayer = LAYER_GROUND;
		m_flowLocoClass = 0;
	}


#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		addIcon(NULL, 0, 0, color); // erase feedback.
		for( PathNode *node = getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( node = getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		TheAI->pathfinder()->setDebugPath(this);
	}
#endif
}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Path::loadPostProcess( void )
{
}  // end loadPostProcess

/**
 * Create a new node at the head of the path
 */
void Path::prependNode( const Coord3D *pos, PathfindLayerEnum layer )
{
	PathNode *node = newInstance(PathNode);

	node->setPosition( pos );
	node->setLayer(layer);

	m_path = node->prependToList( m_path );

	if (m_pathTail == NULL)
		m_pathTail = node;

	m_isOptimized = false;
	m_routeAhead.frame = FOREVER;
}

/**
 * Create a new node at the tail of the path
 */
void Path::appendNode( const Coord3D *pos, PathfindLayerEnum layer )
{
	if (m_isOptimized && m_pathTail) 
	{
		/* Check for duplicates. */
		if (pos->x == m_pathTail->getPosition()->x && pos->y == m_pathTail->getPosition()->y) {
			DEBUG_LOG(("Warning - Path Seg length == 0, ignoring. john a.\n"));
			return;
		}
	}
	PathNode *node = newInstance(PathNode);

	node->setPosition( pos );
	node->setLayer(layer);

	// m_pathTail is always the last node of a non-empty m_path, so append there rather than
	// walking the whole list to find the end (appendToList) for every node added.
	if (m_path == NULL)
		m_path = node;
	else
		m_pathTail->append( node );

	if (m_isOptimized && m_pathTail)
	{
		m_pathTail->setNextOptimized(node);
	}

	m_pathTail = node;
	m_routeAhead.frame = FOREVER;
}
/**
 * Create a new node at the tail of the path
 */
void Path::updateLastNode( const Coord3D *pos )
{
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	m_routeAhead.frame = FOREVER;
	if (m_pathTail) {
		m_pathTail->setPosition(pos);
		m_pathTail->setLayer(layer);
	}
	if (m_isOptimized && m_pathTail) 
	{
		PathNode *node = m_path;
		while(node && node->getNextOptimized() != m_pathTail) {
			node = node->getNextOptimized();
		}
		if (node && node->getNextOptimized() == m_pathTail) {
			node->setNextOptimized(m_pathTail);
		}
	}
}

/**
 * Optimize the path by checking line of sight
 */
void Path::optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked )
{
	PathNode *node, *anchor;

	// start with first node in the path
	anchor = getFirstNode();

	Bool firstNode = true;
	PathfindLayerEnum firstLayer = anchor->getLayer();

	// backwards.

	//
	// For each node in the path, check LOS from last node in path, working forward.
	// When a clear LOS is found, keep the resulting straight line segment.
	//
	while( anchor != getLastNode() )
	{
		// find the farthest node in the path that has a clear line-of-sight to this anchor
		Bool optimizedSegment = false;
		PathfindLayerEnum layer = anchor->getLayer();
		PathfindLayerEnum curLayer = anchor->getLayer();
		Int count = 0;
		const Int ALLOWED_STEPS = 3; // we can optimize 3 steps to or from a bridge.  Otherwise, we need to insert a point. jba.
		/* How far ahead one straightening step may look.

			 This walk picks the far end of the line the loop below then tries to draw, and with no
			 limit it runs to the end of the path: a route across the map is three hundred nodes, so
			 the first line tried is three hundred cells long, isLinePassable walks every one of them
			 and runs a movement check on each cell, and when that line fails the next one is 299
			 cells, then 298. That is the shape of the path-building cost that owned three quarters of
			 the logic frames still running over 3ms.

			 The straightening still covers the whole path - the anchor advances and the next step
			 looks another thirty-two nodes on - it just cannot pay for the entire remaining route in
			 one step any more. Thirty-two cells is longer than a unit drives in a second. */
		const Int MAX_OPTIMIZE_LOOKAHEAD = 32;
		for (node = anchor->getNext(); node->getNext(); node=node->getNext()) {
			count++;
			if (count >= MAX_OPTIMIZE_LOOKAHEAD) {
				break;
			}
			if (curLayer==LAYER_GROUND) {
				if (node->getLayer() != curLayer) {
					layer = node->getLayer();
					curLayer = layer;
					if (count > ALLOWED_STEPS) break;
				}
			}	else {
				if (node->getNext()->getLayer() != curLayer) {
					if (count > ALLOWED_STEPS) break;
				}
			}
			curLayer = node->getLayer();
			if (node->getCanOptimize()==false) {
				break;
			}
		}
		if (firstNode) {
			layer = firstLayer;
			firstNode = false;
		}
		//PathfindLayerEnum curLayer = LAYER_GROUND;
		for( ; node != anchor; node = node->getPrevious() )		
		{
			Bool isPassable = false;
			//CRCDEBUG_LOG(("Path::optimize() calling isLinePassable()\n"));
			if (TheAI->pathfinder()->isLinePassable( obj, acceptableSurfaces, layer, *anchor->getPosition(), 
				*node->getPosition(), blocked, false))
			{
				isPassable = true;
			} 
			PathfindCell* cell = TheAI->pathfinder()->getCell( layer, node->getPosition());
			if (cell && cell->getType()==PathfindCell::CELL_CLIFF && !cell->getPinched()) {
				isPassable = true;
			}
			// Horizontal, diagonal, and vertical steps are passable.
			if (!isPassable) {
				Int dx = node->getPosition()->x - anchor->getPosition()->x;
				Int dy = node->getPosition()->y - anchor->getPosition()->y;
				Bool mightBePassable = false;
				if (IABS(dx)==PATHFIND_CELL_SIZE && IABS(dy)==PATHFIND_CELL_SIZE) {
					isPassable = true;
				}
				PathNode *tmpNode;
				if (dx==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						if (dx!=0) mightBePassable = false;
					}
				}
				if (dy==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=0) mightBePassable = false;
					}
				}
				if (dx == dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=dx) mightBePassable = false;
					}
				}
				if (dx == -dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=-dx) mightBePassable = false;
					}
				}
				if (mightBePassable) {
					isPassable = true;
				}
			}
			if (isPassable) 
			{
				// anchor can directly see this node, make it next in the optimized path
				anchor->setNextOptimized( node );
				anchor = node;
				optimizedSegment = true;
				break;
			}
		}
			
		if (optimizedSegment == false)
		{
			// for some reason, there is no clear LOS between the anchor node and the very next node
			anchor->setNextOptimized( anchor->getNext() );
			anchor = anchor->getNext();
		}
	}

	// the path has been optimized
	m_isOptimized = true;
}

/**
 * Optimize the path by checking line of sight
 */
void Path::optimizeGroundPath( Bool crusher, Int pathDiameter )
{
	PathNode *node, *anchor;

	// start with first node in the path
	anchor = getFirstNode();

	//
	// For each node in the path, check LOS from last node in path, working forward.
	// When a clear LOS is found, keep the resulting straight line segment.
	//
	while( anchor != getLastNode() )
	{
		// find the farthest node in the path that has a clear line-of-sight to this anchor
		Bool optimizedSegment = false;
		PathfindLayerEnum layer = anchor->getLayer();
		PathfindLayerEnum curLayer = anchor->getLayer();
		Int count = 0;
		const Int ALLOWED_STEPS = 3; // we can optimize 3 steps to or from a bridge.  Otherwise, we need to insert a point. jba.
		/* How far ahead one straightening step may look.

			 This walk picks the far end of the line the loop below then tries to draw, and with no
			 limit it runs to the end of the path: a route across the map is three hundred nodes, so
			 the first line tried is three hundred cells long, isLinePassable walks every one of them
			 and runs a movement check on each cell, and when that line fails the next one is 299
			 cells, then 298. That is the shape of the path-building cost that owned three quarters of
			 the logic frames still running over 3ms.

			 The straightening still covers the whole path - the anchor advances and the next step
			 looks another thirty-two nodes on - it just cannot pay for the entire remaining route in
			 one step any more. Thirty-two cells is longer than a unit drives in a second. */
		const Int MAX_OPTIMIZE_LOOKAHEAD = 32;
		for (node = anchor->getNext(); node->getNext(); node=node->getNext()) {
			count++;
			if (count >= MAX_OPTIMIZE_LOOKAHEAD) {
				break;
			}
			if (curLayer==LAYER_GROUND) {
				if (node->getLayer() != curLayer) {
					layer = node->getLayer();
					curLayer = layer;
					if (count > ALLOWED_STEPS) break;
				}
			}	else {
				if (node->getNext()->getLayer() != curLayer) {
					if (count > ALLOWED_STEPS) break;
				}
			}
			curLayer = node->getLayer();
		}

		// find the farthest node in the path that has a clear line-of-sight to this anchor
		for( ; node != anchor; node = node->getPrevious() )		
		{
			Bool isPassable = false;
			//CRCDEBUG_LOG(("Path::optimize() calling isLinePassable()\n"));
			if (TheAI->pathfinder()->isGroundPathPassable( crusher, *anchor->getPosition(), layer,
				*node->getPosition(), pathDiameter))
			{
				isPassable = true;
			} 
			// Horizontal, diagonal, and vertical steps are passable.
			if (!isPassable) {
				Int dx = node->getPosition()->x - anchor->getPosition()->x;
				Int dy = node->getPosition()->y - anchor->getPosition()->y;
				Bool mightBePassable = false;
				PathNode *tmpNode;
				if (dx==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						if (dx!=0) mightBePassable = false;
					}
				}
				if (dy==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=0) mightBePassable = false;
					}
				}
				if (dx == dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=dx) mightBePassable = false;
					}
				}
				if (dx == -dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=-dx) mightBePassable = false;
					}
				}
				if (mightBePassable) {
					isPassable = true;
				}
			}
			if (isPassable) 
			{
				// anchor can directly see this node, make it next in the optimized path
				anchor->setNextOptimized( node );
				anchor = node;
				optimizedSegment = true;
				break;
			}
		}
			
		if (optimizedSegment == false)
		{
			// for some reason, there is no clear LOS between the anchor node and the very next node
			anchor->setNextOptimized( anchor->getNext() );
			anchor = anchor->getNext();
		}
	}

	// Remove jig/jogs :) jba.
	for (anchor=getFirstNode(); anchor!=NULL; anchor=anchor->getNextOptimized()) {
		node = anchor->getNextOptimized();
		if (node && node->getNextOptimized()) {
			Real dx = node->getPosition()->x - anchor->getPosition()->x;
			Real dy = node->getPosition()->y - anchor->getPosition()->y;
			// If the x & y offsets are less than 2 pathfind cells, kill it.
			if (dx*dx+dy*dy < sqr(PATHFIND_CELL_SIZE_F)*3.9f) {
				anchor->setNextOptimized(node->getNextOptimized());
			}
		}
	}

	// the path has been optimized
	m_isOptimized = true;
}

inline Bool isReallyClose(const Coord3D& a, const Coord3D& b)
{
	const Real CLOSE_ENOUGH = 0.1f;
	return 
		fabs(a.x-b.x) <= CLOSE_ENOUGH &&
		fabs(a.y-b.y) <= CLOSE_ENOUGH &&
		fabs(a.z-b.z) <= CLOSE_ENOUGH;
}

/**
 * Given a location, return the closest position on the path.
 * If 'allowBacktrack' is true, the entire path is considered.
 * If it is false, the point computed cannot be prior to previously returned non-backtracking points on this path.
 * Because the path "knows" the direction of travel, it will "lead" the given position a bit
 * to ensure the path is followed in the inteded direction.
 *
 * Note: The path cleanup does not take into account rolling terrain, so we can end up with
 * these situations:
 *
 *           B
 *        ######
 *      ##########
 *  A-##----------##---C
 * #######################
 *
 *
 * When an agent gets to B, he seems far off of the path, but it really not.
 * There are similar problems with valleys.
 *
 * Since agents track the closest path, if a high hill gets close to the underside of
 * a bridge, an agent may 'jump' to the higher path.  This must be avoided in maps.
 *
 * return along-path distance to the end will be returned as function result
 */
/* How far down the line the three steering checks below are allowed to look.

	 They ask one question - can this unit drive straight at that point, or does it have to hug the
	 route - and they ask it again next frame, by which time the unit has moved a quarter of a cell.
	 The point they ask about is the next node of the *optimized* path, and optimizing is what makes
	 the legs long: a team crossing the map gets a leg three hundred cells long, and
	 Pathfinder::isLinePassable walks every cell of it running a movement check over a
	 five-by-five block on each. A sampling profile of a four-player brutal match put 17.3% of the
	 entire game inside Pathfinder::checkForMovement, and 31,590 of those checks in a single logic
	 frame - most of them about ground the unit will not reach for a minute, re-asked from scratch
	 every frame until it gets there.

	 Ten cells is thirty frames of driving at a tank's speed, which is many times longer than the
	 answer stays true anyway: the flags this reads are other units, and they move. Past that
	 distance the near part of the line decides, the unit still aims at the far node, and the frame
	 it gets close enough for the far ground to matter is the frame that checks it. */
/* Twenty cells, fitted over four Twilight Flame matches against no cap at all and against ten and
	 thirty. Ten is fast and drives worse (blocked unit-frames 9,434 a match against 8,516 uncapped);
	 thirty is a shade faster still and lets units wedge again (stuck 162 a match, one of the four
	 carrying 498); twenty is better than uncapped on every column at once. */
static const Real STEER_CHECK_CELLS = 20.0f;

static Coord3D steerCheckTarget( const Coord3D& from, const Coord3D& to )
{
	const Real maxDist = STEER_CHECK_CELLS * PATHFIND_CELL_SIZE_F;
	const Real dx = to.x - from.x;
	const Real dy = to.y - from.y;
	const Real distSqr = dx * dx + dy * dy;
	if( distSqr <= maxDist * maxDist )
		return to;

	const Real scale = maxDist / (Real)sqrt( distSqr );
	Coord3D clamped;
	clamped.x = from.x + dx * scale;
	clamped.y = from.y + dy * scale;
	clamped.z = to.z;
	return clamped;
}

Bool Path::closestPointAndDir( const Coord3D& pos, Coord3D *ptOut, Coord2D *dirOut ) const
{
	if (m_path == NULL) return false;

	Real closeDistSqr = 99999999.9f;
	Bool found = false;

	const PathNode *prevNode = m_path;
	Coord2D segmentDirNorm;
	Real segmentLength;
	for ( const PathNode *node = prevNode->getNextOptimized(&segmentDirNorm, &segmentLength);
				node != NULL;
				node = node->getNextOptimized(&segmentDirNorm, &segmentLength) )
	{
		const Coord3D *prevNodePos = prevNode->getPosition();

		Coord2D toPos;
		toPos.x = pos.x - prevNodePos->x;
		toPos.y = pos.y - prevNodePos->y;

		Real along = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;
		if (along < 0.0f) along = 0.0f;
		if (along > segmentLength) along = segmentLength;

		Coord3D pointOnPath;
		pointOnPath.x = prevNodePos->x + along * segmentDirNorm.x;
		pointOnPath.y = prevNodePos->y + along * segmentDirNorm.y;
		pointOnPath.z = prevNodePos->z;

		Real dx = pos.x - pointOnPath.x;
		Real dy = pos.y - pointOnPath.y;
		Real distSqr = dx*dx + dy*dy;
		if (distSqr < closeDistSqr)
		{
			closeDistSqr = distSqr;
			*ptOut = pointOnPath;
			*dirOut = segmentDirNorm;
			found = true;
		}

		prevNode = node;
	}

	return found;
}

Bool Path::lastFlowPointStillDoes(const Coord3D &pos, Real &drivenSqr) const
{
	const Real FLOW_REUSE_MIN_REMAINING = PATHFIND_CELL_SIZE_F * 3.0f;
	const Real FLOW_REUSE_DRIVEN = PATHFIND_CELL_SIZE_F * 0.6f;
	const Real dx = pos.x - m_cpopIn.x;
	const Real dy = pos.y - m_cpopIn.y;
	drivenSqr = dx * dx + dy * dy;
	return m_cpopValid && m_cpopOut.distAlongPath > FLOW_REUSE_MIN_REMAINING && drivenSqr < sqr(FLOW_REUSE_DRIVEN);
}

static const Int ASKS_A_TICK = 2;	///< AIUpdateInterface::getLocomotorDistanceToGoal and doLocomotor call computePointOnPath once each

/// asked after sampleFlowFieldAhead, which leaves a sample ready wherever the last point no longer does
Bool Path::hasFlowPointsAtHand(const Coord3D &pos, Real leastToGo) const
{
	Real drivenSqr;
	if (!m_isFlowFieldPath || m_pathTail == NULL)
		return FALSE;
	if (m_cpopCountdown >= ASKS_A_TICK && lastFlowPointStillDoes(pos, drivenSqr))
		return m_cpopOut.layer == LAYER_GROUND && m_cpopOut.distAlongPath - sqrtf(drivenSqr) > leastToGo;
	const FlowSampleResult &sample = m_flowAhead.result;
	// a sample the ground has moved under is asked for afresh, which may lay a shared field out: not in a job
	return TheAI->pathfinder()->flowSampleStands(m_flowAhead) && sample.valid && sample.layer == LAYER_GROUND && sample.distRemaining > leastToGo;
}

void Path::sampleFlowFieldAhead(const Object *obj)
{
	const Coord3D &pos = *obj->getPosition();
	Real drivenSqr;
	if (!m_isFlowFieldPath || m_pathTail == NULL
		|| (m_cpopCountdown >= ASKS_A_TICK && lastFlowPointStillDoes(pos, drivenSqr)))
		return;
	TheAI->pathfinder()->sampleFlowFieldAhead(pos, obj->getLayer(), *m_pathTail->getPosition(), m_flowAnchorGoal, m_flowGoalLayer, m_flowLocoClass, m_flowAhead);
}

void Path::computePointOnPath(
	const Object* obj,
	const LocomotorSet& locomotorSet,
	const Coord3D& pos,
	ClosestPointOnPathInfo& out
)
{
	CRCDEBUG_LOG(("Path::computePointOnPath() fzor %s\n", DescribeObject(obj).str()));

	out.layer = LAYER_GROUND;
	out.posOnPath.zero();
	out.distAlongPath = 0;
	out.bendDist = 0.0f;
	out.bendCos = 1.0f;

	if (m_path == NULL)
	{
		m_cpopValid = false;
		return;
	}
	if (m_isFlowFieldPath && m_pathTail != NULL && TheAI && TheAI->pathfinder())
	{
		Real drivenSqr;
		if (m_cpopCountdown > 0 && lastFlowPointStillDoes(pos, drivenSqr))
		{
			out = m_cpopOut;
			out.distAlongPath -= sqrtf(drivenSqr);
			if (out.distAlongPath < 0.0f)
				out.distAlongPath = 0.0f;
			--m_cpopCountdown;
			return;
		}
		const PathfindLayerEnum unitLayer = obj ? obj->getLayer() : m_path->getLayer();
		Bool deferred;
		if (TheAI->pathfinder()->sampleFlowField(
			pos,
			unitLayer,
			*m_pathTail->getPosition(),
			m_flowAnchorGoal,
			m_flowGoalLayer,
			m_flowLocoClass,
			m_flowAhead,
			out,
			deferred))
		{
			m_cpopIn = pos;
			m_cpopOut = out;
			m_cpopValid = TRUE;
			m_cpopCountdown = 3;
			return;
		}
		// its field is built on a later frame: keep driving at the last point the field gave
		if (deferred && m_cpopValid)
		{
			out = m_cpopOut;
			return;
		}
	}

	if (m_cpopCountdown > 0 && reuseLastRoutePoint(pos, out))
	{
		m_cpopCountdown--;
		CRCDEBUG_LOG(("Path::computePointOnPath() end because the last point still does\n"));
		return;
	}
	m_cpopCountdown = MAX_CPOP;

	if (m_routeAhead.frame == TheGameLogic->getFrame() && m_routeAhead.pos == pos)
		out = m_routeAhead.point;
	else
		findPointOnRoute(obj, locomotorSet, pos, out);

	TheAI->pathfinder()->setDebugPathPosition( &out.posOnPath );
	m_cpopIn = pos;
	m_cpopOut = out;
	m_cpopValid = true;
	CRCDEBUG_LOG(("Path::computePointOnPath() end\n"));
}

void Path::findPointOnRouteAhead(const Object *obj, const LocomotorSet &locomotorSet)
{
	const Coord3D &pos = *obj->getPosition();
	ClosestPointOnPathInfo reused;
	if (m_isFlowFieldPath || m_path == NULL || (m_cpopCountdown >= ASKS_A_TICK && reuseLastRoutePoint(pos, reused)))
		return;
	findPointOnRoute(obj, locomotorSet, pos, m_routeAhead.point);
	m_routeAhead.pos = pos;
	m_routeAhead.frame = TheGameLogic->getFrame();
}

Bool Path::reuseLastRoutePoint(const Coord3D &pos, ClosestPointOnPathInfo &out) const
{
	if (!m_cpopValid)
		return FALSE;
	if (isReallyClose(pos, m_cpopIn))
	{
		out = m_cpopOut;
		return TRUE;
	}

	/* A unit that is driving, not standing, used to miss the cache above every frame and pay for the
		 whole answer again: a check of the next twenty cells of road, twenty-five cells around each
		 one, for every moving unit, every frame. In a 530-unit battle that was the single most
		 expensive thing in the game. The steering point is a node well ahead of the unit, and half a
		 cell of driving does not move it, so the answer is kept until the unit has covered that much
		 ground. Near the end of the route, or once the point is close enough to be driven past, it is
		 worked out every frame as before, so arrival and corners are exactly what they were. */
	const Real CPOP_REUSE_DRIVEN = PATHFIND_CELL_SIZE_F * 0.5f;
	const Real CPOP_REUSE_MIN_AHEAD = PATHFIND_CELL_SIZE_F * 2.0f;
	const Real CPOP_REUSE_MIN_REMAINING = PATHFIND_CELL_SIZE_F * 4.0f;
	const Real drivenX = pos.x - m_cpopIn.x;
	const Real drivenY = pos.y - m_cpopIn.y;
	const Real drivenSqr = drivenX*drivenX + drivenY*drivenY;
	const Real aheadX = m_cpopOut.posOnPath.x - pos.x;
	const Real aheadY = m_cpopOut.posOnPath.y - pos.y;
	if (drivenSqr >= sqr(CPOP_REUSE_DRIVEN)
		|| aheadX*aheadX + aheadY*aheadY <= sqr(CPOP_REUSE_MIN_AHEAD)
		|| m_cpopOut.distAlongPath <= CPOP_REUSE_MIN_REMAINING)
		return FALSE;

	out = m_cpopOut;
	out.distAlongPath -= (Real)sqrt(drivenSqr);
	out.bendDist -= (Real)sqrt(drivenSqr);
	if (out.bendDist < 0.0f)
		out.bendDist = 0.0f;
	return TRUE;
}

void Path::findPointOnRoute(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D &pos, ClosestPointOnPathInfo &out) const
{
	out.layer = m_path->getLayer();
	out.bendDist = 0.0f;
	out.bendCos = 1.0f;

	// default pathPos to end of the path
	out.posOnPath = *m_pathTail->getPosition();

	const PathNode* closeNode = NULL;
	Coord2D toPos;
	Real closeDistSqr = 99999999.9f;
	Real totalPathLength = 0.0f;
	Real lengthAlongPathToPos = 0.0f;

	//
	// Find the closest segment of the path
	//
	const PathNode* prevNode = m_path;
	Coord2D segmentDirNorm;
	Real segmentLength;

	// note that the seg dir and len returned by this is the dist & vec from 'prevNode' to 'node'
	for ( const PathNode* node = prevNode->getNextOptimized(&segmentDirNorm, &segmentLength); 
				node != NULL; 
				node = node->getNextOptimized(&segmentDirNorm, &segmentLength) )
	{
		const Coord3D* prevNodePos = prevNode->getPosition();
		const Coord3D* nodePos = node->getPosition();

		// compute vector from start of segment to pos
		toPos.x = pos.x - prevNodePos->x;
		toPos.y = pos.y - prevNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;
				
		Coord3D pointOnPath;
		if (alongPathDist < 0.0f)
		{
			// projected point is before start of segment, use starting point
			alongPathDist = 0.0f;
			pointOnPath = *prevNodePos;
		}
		else if (alongPathDist > segmentLength)
		{
			// projected point is beyond end of segment, use end point
			if (node->getNextOptimized() == NULL)
			{
				alongPathDist = segmentLength;
				pointOnPath = *nodePos;
			}
			else
			{
				// beyond the end of this segment, skip this segment
				// if bend is sharp, start of next segment will grab this point
				// if bend is gradual, the point will project into the next segment
				totalPathLength += segmentLength;
				prevNode = node;
				continue;
			}
		}
		else
		{
			// projected point is on this segment, compute it
			pointOnPath.x = prevNodePos->x + alongPathDist * segmentDirNorm.x;
			pointOnPath.y = prevNodePos->y + alongPathDist * segmentDirNorm.y;
			pointOnPath.z = 0;
		}

		// compute distance to point on path, and track the closest we've found so far
		Coord2D offset;
		offset.x = pos.x - pointOnPath.x;
		offset.y = pos.y - pointOnPath.y;

		Real offsetDistSqr = offset.x*offset.x + offset.y*offset.y;
		if (offsetDistSqr < closeDistSqr)
		{
			closeDistSqr = offsetDistSqr;
			closeNode = prevNode;
			out.posOnPath = pointOnPath;

			lengthAlongPathToPos = totalPathLength + alongPathDist;
		}

		// add this segment's length to find total path length
		/// @todo Precompute this and store in path
		totalPathLength += segmentLength;
		prevNode = node;
	}

	//
	// Compute the goal movement position for this agent
	//
	if (closeNode && closeNode->getNextOptimized())
	{
		// note that the seg dir and len returned by this is the dist & vec from 'closeNode' to 'closeNext'
		const PathNode* closeNext = closeNode->getNextOptimized(&segmentDirNorm, &segmentLength);
		const Coord3D* nextNodePos = closeNext->getPosition();
		const Coord3D* closeNodePos = closeNode->getPosition();
		
		const PathNode* closePrev = closeNode->getPrevious();
		if (closePrev && closePrev->getLayer() > LAYER_GROUND) 
		{
			out.layer = closeNode->getLayer();
		}
		if (closeNode->getLayer() > LAYER_GROUND) 
		{
			out.layer = closeNode->getLayer();
		}

		if (closeNext->getLayer() > LAYER_GROUND) 
		{
			out.layer = closeNext->getLayer();
		}

		// compute vector from start of segment to pos
		toPos.x = pos.x - closeNodePos->x;
		toPos.y = pos.y - closeNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;

		// we know this is the closest segment, so don't allow farther back than the start node
		if (alongPathDist < 0.0f)
			alongPathDist = 0.0f;

		/* The bend at the end of this segment, for a vehicle to brake into before it gets there
			 rather than find out at the corner. The last node is no bend: the stop is planned anyway. */
		const PathNode* afterNext = closeNext->getNextOptimized();
		if (afterNext)
		{
			Real outX = afterNext->getPosition()->x - nextNodePos->x;
			Real outY = afterNext->getPosition()->y - nextNodePos->y;
			Real outLen = sqrt(outX*outX + outY*outY);
			if (outLen > 0.001f)
			{
				out.bendCos = (segmentDirNorm.x * outX + segmentDirNorm.y * outY) / outLen;
				out.bendDist = segmentLength - alongPathDist;
				if (out.bendDist < 0.0f)
					out.bendDist = 0.0f;
			}
		}

		// compute distance of point from this path segment
		Real toDistSqr = sqr(toPos.x) + sqr(toPos.y);
		Real offsetDistSq = toDistSqr - sqr(alongPathDist);
		Real offsetDist = (offsetDistSq <= 0.0) ? 0.0 : sqrt(offsetDistSq);

		// If we are basically on the path, return the next path node as the movement goal.
		// However, the farther off the path we get, the movement goal becomes closer to our
		// projected position on the path.  If we are very far off the path, we will move 
		// directly towards the nearest point on the path, and not the next path node.
		const Real maxPathError = 3.0f * PATHFIND_CELL_SIZE_F;
		const Real maxPathErrorInv = 1.0 / maxPathError;
		Real k = offsetDist * maxPathErrorInv;
		if (k > 1.0f)
			k = 1.0f;

		Bool gotPos = false;
		if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos,
			steerCheckTarget( pos, *nextNodePos ), false, true ))
		{
			out.posOnPath = *nextNodePos;
			gotPos = true;

			Bool tryAhead = alongPathDist > segmentLength * 0.5;
			if (closeNext->getCanOptimize() == false) 
			{
				tryAhead = false; // don't go past no-opt nodes.
			}
			if (closeNode->getLayer() != closeNext->getLayer()) 
			{
				tryAhead = false; // don't go past layers.
			}
			if (obj->getLayer()!=LAYER_GROUND) {
				tryAhead = false;
			}
			Bool veryClose = false;
			if (segmentLength-alongPathDist<1.0f) {
				tryAhead = true;
				veryClose = true;
			}
			if (tryAhead) 
			{
				// try next segment middle.	
				const PathNode *next = closeNext->getNextOptimized();
				if (next) 
				{
					Coord3D tryPos;
					tryPos.x = (nextNodePos->x + next->getPosition()->x) * 0.5;
					tryPos.y = (nextNodePos->y + next->getPosition()->y) * 0.5;
					tryPos.z = nextNodePos->z;
					if (veryClose || TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), closeNext->getLayer(), pos, steerCheckTarget( pos, tryPos ), false, true ))
					{
						gotPos = true;
						out.posOnPath = tryPos;
					}
				}
			}
		} 
		else if (k > 0.5f) 
		{
			Real tryDist = alongPathDist + (0.5) * (segmentLength - alongPathDist);

			// projected point is on this segment, compute it
			out.posOnPath.x = closeNodePos->x + tryDist * segmentDirNorm.x;
			out.posOnPath.y = closeNodePos->y + tryDist * segmentDirNorm.y;
			out.posOnPath.z = closeNodePos->z;

			if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos, steerCheckTarget( pos, out.posOnPath ), false, true ))
			{
				k = 0.5f;
				gotPos = true;
			}
		}	

		// if we are on the path (k == 0), then alongPathDist == segmentLength
		// if we are way off the path (k == 1), then alongPathDist is unchanged, and it projection of actual pos
		alongPathDist += (1.0f - k) * (segmentLength - alongPathDist);

		if (!gotPos) 
		{
			if (alongPathDist > segmentLength)
			{
				alongPathDist = segmentLength;
				out.posOnPath = *nextNodePos;
			}
			else
			{
				// projected point is on this segment, compute it
				out.posOnPath.x = closeNodePos->x + alongPathDist * segmentDirNorm.x;
				out.posOnPath.y = closeNodePos->y + alongPathDist * segmentDirNorm.y;
				out.posOnPath.z = closeNodePos->z;
				Real dx = fabs(pos.x - out.posOnPath.x);
				Real dy = fabs(pos.y - out.posOnPath.y);
				if (dx<1 && dy<1 && closeNode->getNextOptimized() && closeNode->getNextOptimized()->getNextOptimized()) {
					out.posOnPath = *closeNode->getNextOptimized()->getNextOptimized()->getPosition();
				}
			}
		}
	}

	/* The route is a band, not a line.
		 Everything above picked a point on the centre line, which is why twenty tanks handed twenty
		 routes down the same open ground drive nose to tail: they are all steering at the same
		 metre of it.  This slides the steering point sideways to the unit's own lane across
		 whatever width the ground allows where it is standing, so a wide field is used as a wide
		 field and a doorway squeezes the same units back into a line without anybody deciding to
		 queue.  Two things it must not break: the unit still has to reach the cell reserved for it
		 at the end, so the band closes onto the centre over the last few cells, and it still has
		 to be able to drive at whatever it is aimed at, so a lane point with something in the way
		 is dropped and the centre kept. */
	if (closeNode != NULL && closeNode->getNextOptimized() != NULL)
	{
		const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : NULL;
		if (ai && ai->hasLaneFraction())
		{
			const PathNode *nextNode = closeNode->getNextOptimized();
			const Coord3D *segA = closeNode->getPosition();
			const Coord3D *segB = nextNode->getPosition();
			Coord2D dirIn;
			dirIn.x = segB->x - segA->x;
			dirIn.y = segB->y - segA->y;
			Real segLen = dirIn.length();
			if (segLen > 0.001f)
			{
				dirIn.x /= segLen;
				dirIn.y /= segLen;

				/* Which way the route is heading where the steering point actually is, which is not
					 always the segment the unit is standing beside: everything above will happily hand
					 back the corner node itself, or the middle of the segment after it.  Measuring the
					 lane sideways to the old heading then puts the point beside the corner instead of
					 past it - on a sharp turn, behind the unit - and that is the tank that stops at the
					 bend and turns on the spot. */
				Coord2D dirOut = dirIn;
				const PathNode *afterNext = nextNode->getNextOptimized();
				if (afterNext)
				{
					Coord2D d;
					d.x = afterNext->getPosition()->x - segB->x;
					d.y = afterNext->getPosition()->y - segB->y;
					if (d.length() > 0.001f)
					{
						d.normalize();
						dirOut = d;
					}
				}

				Real atPoint = (out.posOnPath.x - segA->x) * dirIn.x + (out.posOnPath.y - segA->y) * dirIn.y;
				Coord2D dir = (atPoint >= segLen - 0.1f) ? dirOut : dirIn;

				Coord2D left, right;
				left.x = -dir.y;	left.y = dir.x;
				right.x = dir.y;	right.y = -dir.x;

				Pathfinder *pf = TheAI->pathfinder();
				Real leftRoom = pf->laneExtent( obj, locomotorSet, out.layer, &out.posOnPath, &left );
				Real rightRoom = pf->laneExtent( obj, locomotorSet, out.layer, &out.posOnPath, &right );
				Real lateral = Pathfinder_laneOffset( ai->getLaneFraction(), leftRoom, rightRoom );

				// and it is shut some way before the goal, not at it
				Real remaining = totalPathLength - lengthAlongPathToPos;
				lateral *= Pathfinder_laneTaper( remaining );

				Bool applied = FALSE;
				if (fabs(lateral) > 0.5f)
				{
					Coord3D lanePos = out.posOnPath;
					lanePos.x += left.x * lateral;
					lanePos.y += left.y * lateral;

					/* Never hand back a point on the other side of the unit from the one the route
						 asked for.  Sliding sideways can cross the unit's own position, and a unit told
						 to drive at something behind it turns round to face it instead of driving on. */
					Real ahead = (out.posOnPath.x - pos.x) * (lanePos.x - pos.x)
										 + (out.posOnPath.y - pos.y) * (lanePos.y - pos.y);

					if (ahead > 0.0f && pf->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos,
								steerCheckTarget( pos, lanePos ), false, true ))
					{
						out.posOnPath = lanePos;
						applied = TRUE;
					}
				}

				/* The last place a lane can die: the band measured as one cell wide, the taper closed
					 it, or the line to the lane point is not drivable. Logged once a second per unit -
					 every frame is a megabyte a minute and says nothing more. */
				if (TheGlobalData->m_showLanes && (TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND) == 0)
				{
					DEBUG_LOG(("SHOWLANES cpop: unit %d lane=%.2f room=%.0f/%.0f left=%.0f lateral=%.1f applied=%d\n",
						obj->getID(), ai->getLaneFraction(), leftRoom, rightRoom, remaining, lateral,
						applied ? 1 : 0));
				}
			}
		}
	}

	out.distAlongPath = totalPathLength - lengthAlongPathToPos;

	Coord3D delta;
	delta.x = out.posOnPath.x - pos.x;
	delta.y = out.posOnPath.y - pos.y;
	delta.z = 0;
	Real lenDelta = delta.length();
	if (lenDelta > out.distAlongPath && out.distAlongPath > PATHFIND_CLOSE_ENOUGH) 
	{
		out.distAlongPath = lenDelta;
	}
}


/**
	Given a position, computes the distance to the goal.  Returns 0 if we are past the goal.
	Returns the goal position in goalPos.  This is intended for use with flying paths, that go
	directly to the goal and don't consider obstacles.  jba.
 */
Real Path::computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos, Real nodeReachedDist )
{
	if (m_path == NULL)
	{
		goalPos.x = 0.0f;
		goalPos.y = 0.0f;
		goalPos.z = 0.0f;
		return 0.0f;
	}
	const PathNode *curNode = getFirstNode();
	if (m_cpopRecentStart) {
		curNode = m_cpopRecentStart;
	} else {
		m_cpopRecentStart = curNode;
	}
	const PathNode *nextNode = curNode->getNextOptimized();
	goalPos = *curNode->getPosition();
	Real distance = 0;
	Bool useNext = true;
	while (nextNode) {

		if (useNext) {
			goalPos = *nextNode->getPosition();
		}

		Coord3D startPos = *curNode->getPosition();
		Coord3D endPos = *nextNode->getPosition();

		Coord2D posToGoalVector;
		// posToGoalVector is pos to goalPos vector.
		posToGoalVector.x = endPos.x - pos->x;
		posToGoalVector.y = endPos.y - pos->y;

		// pathVector is the startPos to goal pos vector.
		Coord2D pathVector;
		pathVector.x = endPos.x - startPos.x;
		pathVector.y = endPos.y - startPos.y;

		// Normalize pathVector
		pathVector.normalize();

		// Dot product is the posToGoal vector projected onto the path vector.
		Real dotProduct = posToGoalVector.x*pathVector.x	+ posToGoalVector.y*pathVector.y;
		if (dotProduct>=nodeReachedDist) {
			distance += dotProduct;
			useNext = false;
		}	else if (useNext) {
			m_cpopRecentStart = nextNode;
		}
		curNode = nextNode;
		nextNode = curNode->getNextOptimized();
	}
	return distance;

}

//-----------------------------------------------------------------------------------
Real Path::computeFlightRouteLeft( const Coord3D *pos, Real *bendDist, Real *bendCos ) const
{
	*bendDist = 0.0f;
	*bendCos = 1.0f;
	const PathNode *curNode = m_cpopRecentStart ? m_cpopRecentStart : m_path;
	if (curNode == NULL)
		return 0.0f;
	Coord2D dir;
	Real length;
	const PathNode *nextNode = curNode->getNextOptimized(&dir, &length);
	if (nextNode == NULL)
		return 0.0f;

	Real left = (nextNode->getPosition()->x - pos->x) * dir.x + (nextNode->getPosition()->y - pos->y) * dir.y;
	if (left < 0.0f)
		left = 0.0f;
	Real toNext = left;

	/* A corner rounded into an arc is many small bends; the one braked for is the whole turn off this
		 segment's heading within BEND_LOOK past the node steered for, so the speed comes down before the
		 arc and stays down round it. */
	const Real BEND_LOOK = 4.0f * PATHFIND_CELL_SIZE_F;
	Coord2D outDir;
	for (const PathNode *node = nextNode->getNextOptimized(&outDir, &length); node; node = node->getNextOptimized(&outDir, &length))
	{
		if (left - toNext < BEND_LOOK)
		{
			Real turnCos = dir.x * outDir.x + dir.y * outDir.y;
			if (turnCos < *bendCos)
			{
				*bendCos = turnCos;
				*bendDist = toNext;
			}
		}
		left += length;
	}
	return left;
}
//-----------------------------------------------------------------------------------

/* How many cells the queued searches may look at in one logic frame. EA's 5000 is about 3.5ms of
	 searching on this machine, and the queue spends all of it whenever there is work: with every
	 other cost in the frame trimmed, the pathfind queue owned 3,798 of the 5,312 frames that still
	 ran over 3ms in a four-player match.

	 Halving it to 2500 was tried and is worse at everything except the very tail. Four matches:
	 mean frame 1.38ms to 1.47, blocked unit-frames 7,673 to 8,318, units left stuck 9.8 to 26.8,
	 and the total search work went UP - 7.56 million cell expansions to 9.79 million, 5,885ms of
	 pathfinding a match to 6,946. A unit whose answer is late does not wait quietly: it stands in
	 the way, gets shoved, and asks again.

	 Tried a second time next to the request cap below, in case the cap changed the arithmetic: it
	 does not. 2500 cells with three requests a frame gives mean 1.24ms to 1.30 and blocked 7,191 to
	 9,837. Cells are the wrong knob on this queue; requests are the right one.

	 Those numbers are at 30 logic frames a second. Logic running faster than retail divides the
	 budget by the ratio, so the queue searches the same 150,000 cells a second it was fitted at and
	 a shorter frame spends proportionally less time. */
enum { PATHFIND_CELLS_PER_FRAME = 5000 / LOGICFRAMES_PER_RETAIL_FRAME }; // Number of cells we will search pathfinding per frame.
// A* open+closed sets draw from this pool; running dry aborts the search (no path) after
// burning the time.  Retail 30000 was sized for 2003 memory - a long detour around a
// mountain on a large map can need more.  48 bytes each, so this is ~7 MB.
enum {CELL_INFOS_TO_ALLOCATE = 150000};
PathfindCellInfo *PathfindCellInfo::s_infoArray = NULL;
PathfindCellInfo *PathfindCellInfo::s_firstFree = NULL;						
/**
 * Allocates a pool of pathfind cell infos.
 */
void PathfindCellInfo::allocateCellInfos(void) 
{
	releaseCellInfos();
	s_infoArray = MSGNEW("PathfindCellInfo") PathfindCellInfo[CELL_INFOS_TO_ALLOCATE];	// pool[]ify
	s_infoArray[CELL_INFOS_TO_ALLOCATE-1].m_pathParent = NULL;
	s_infoArray[CELL_INFOS_TO_ALLOCATE-1].m_isFree = true;
	s_firstFree = s_infoArray;
	for (Int i=0; i<CELL_INFOS_TO_ALLOCATE-1; i++) {
		s_infoArray[i].m_pathParent = &s_infoArray[i+1];
		s_infoArray[i].m_isFree = true; 
	}
}

/**
 * Releases a pool of pathfind cell infos.
 */
void PathfindCellInfo::releaseCellInfos(void) 
{
	if (s_infoArray==NULL) {
		return; // haven't allocated any yet.
	}
	Int count=0;
	while (s_firstFree) {
		count++;
		DEBUG_ASSERTCRASH(s_firstFree->m_isFree, ("Should be freed."));
		s_firstFree = s_firstFree->m_pathParent;
	}
	DEBUG_ASSERTCRASH(count==CELL_INFOS_TO_ALLOCATE, ("Error - Allocated cellinfos."));
	delete s_infoArray;
	s_infoArray = NULL;
	s_firstFree = NULL;
}

/**
 * Gets a pathfindcellinfo.
 */
PathfindCellInfo *PathfindCellInfo::getACellInfo(PathfindCell *cell,const ICoord2D &pos) 
{
	PathfindCellInfo *info = s_firstFree;
	if (s_firstFree) {
		DEBUG_ASSERTCRASH(s_firstFree->m_isFree, ("Should be freed."));
		s_firstFree = s_firstFree->m_pathParent;
		/* The free list's next link lives in the info it names, scattered by the order searches
			 released them, so every allocation waited on a miss to read it: 3.6% of a 32-player
			 match's logic on this one line (GitHub #272). Asked for now, the next one is in by the
			 next allocation. The list and its order are untouched. */
		if (s_firstFree)
			prefetchLine(s_firstFree);
		info->m_isFree = false;  // Just allocated it.
		info->m_cell = cell;
		info->m_pos = pos;

		info->m_nextOpen = NULL;
		info->m_prevOpen = NULL;
		info->m_pathParent = NULL;
		info->m_costSoFar = 0;
		info->m_totalCost = 0;
		info->m_travelSoFar = 0;
		info->m_open = 0;
		info->m_closed = 0;
		info->m_openBucket = 0;
		info->m_goalUnitID = INVALID_ID;
		info->m_posUnitID = INVALID_ID;
		info->m_goalAircraftID = INVALID_ID;
	}
	return info;
}

/**
 * Returns a pathfindcellinfo.
 */
void PathfindCellInfo::releaseACellInfo(PathfindCellInfo *theInfo) 
{
	DEBUG_ASSERTCRASH(!theInfo->m_isFree, ("Shouldn't be free."));
	theInfo->m_pathParent = s_firstFree;
	s_firstFree = theInfo;
	s_firstFree->m_isFree = true;
}

//-----------------------------------------------------------------------------------

Int PathfindCell::s_zoneSlot = 0;
// the second zone slot has to stay in what was padding: the map is 692k of these on a 32-player map
static_assert( sizeof( void * ) != 8 || sizeof( PathfindCell ) <= 24, "PathfindCell grew" );

/**
 * Constructor
 */
PathfindCell::PathfindCell( void ) :m_info(NULL)
{ 
	reset();
}

/**
 * Destructor
 */
PathfindCell::~PathfindCell( void ) 
{ 	
	if (m_info) PathfindCellInfo::releaseACellInfo(m_info);
	m_info = NULL;
	static bool warn = true;
	if (warn) {
		warn = false;
		DEBUG_LOG( ("PathfindCell::~PathfindCell m_info Allocated."));
	}
}

static UnsignedInt theWalkGeneration = 0;

/** Ground the AI's ground floods may enter: AIPlayer.cpp's isBuildSearchWalkable reads the same three. */
static inline Bool walkableType( UnsignedInt type )
{
	return type == PathfindCell::CELL_CLEAR || type == PathfindCell::CELL_RUBBLE || type == PathfindCell::CELL_OBSTACLE;
}

static inline void noteWalkChange( UnsignedInt from, UnsignedInt to )
{
	if( walkableType( from ) != walkableType( to ) )
		++theWalkGeneration;
}

/*static*/ UnsignedInt PathfindCell::getWalkGeneration( void )
{
	return theWalkGeneration;
}

/**
 * Reset the cell to default values
 */
void PathfindCell::reset( )
{
	++theWalkGeneration;		// a map coming in: whatever stood here before is gone
	m_type = PathfindCell::CELL_CLEAR;
	m_flags = PathfindCell::NO_UNITS;
	clearZone();
	m_aircraftGoal = false;
	m_pinched = false;
	m_road = false;
	m_obstacleID = INVALID_ID;
	m_blockedByAlly = false;
	m_obstacleIsFence = false;
	m_obstacleIsTransparent = false;
	if (m_info) {
		PathfindCellInfo::releaseACellInfo(m_info);
		m_info = NULL;
	}
	m_connectsToLayer = LAYER_INVALID;
	m_layer = LAYER_GROUND;
	
}

/**
 * Reset the pathfinding values in the cell.
 */
Bool PathfindCell::startPathfind( PathfindCell *goalCell  ) 
{ 
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	m_info->m_nextOpen = NULL;
	m_info->m_prevOpen = NULL;
	m_info->m_pathParent = NULL;
	m_info->m_costSoFar = 0;		// start node, no cost to get here
	m_info->m_totalCost = 0;
	m_info->m_travelSoFar = 0;	// and no ground covered, which is a different number
	if (goalCell) {
		m_info->m_totalCost = clampCost( costToGoal( goalCell ) );
	}
	// the caller assigns this cell to m_openList by hand rather than linking it in, so it
	// is not really on a list; saying it is only makes releaseInfo() refuse to free it
	m_info->m_open = FALSE;
	m_info->m_closed = FALSE;
	return true;
}
/**
 * Set the parent pointer.
 */
void PathfindCell::setParentCell( PathfindCell* parent  ) 
{ 
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	m_info->m_pathParent = parent->m_info;
	Int dx = m_info->m_pos.x - parent->m_info->m_pos.x;
	Int dy = m_info->m_pos.y - parent->m_info->m_pos.y;
	if (dx<-1 || dx>1 || dy<-1 || dy>1) {
		DEBUG_CRASH(("Invalid parent index."));
	}
}

/**
 * Set the parent pointer.
 */
void PathfindCell::setParentCellHierarchical( PathfindCell* parent  ) 
{ 
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	m_info->m_pathParent = parent->m_info;
}

/**
 * Reset the parent cell.
 */
void PathfindCell::clearParentCell( void  ) 
{ 
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	m_info->m_pathParent = NULL;
}


/**
 * Allocates an info record for a cell.
 */
Bool PathfindCell::allocateInfo( const ICoord2D &pos ) 
{ 
	if (!m_info) {
		m_info = PathfindCellInfo::getACellInfo(this, pos);
		// every caller treats this as "give up on this search"; it is the signature of a search
		// that grew too large, so it is worth a count rather than a silent early out
		if (m_info == NULL)
			thePFOutOfCells++;
		return (m_info != NULL);
	}
	return true;
}

/**
 * Releases an info record for a cell.
 */
void PathfindCell::releaseInfo( void )
{
	// still on a search's open or closed list: a unit left the cell while a search stopped by the
	// queue's budget holds it.  The parent link is that search's route, and the search hands the
	// info back itself when it ends.
	if (m_info && (m_info->m_prevOpen || m_info->m_nextOpen || m_info->m_open || m_info->m_closed)) {
		return;
	}
	// a cell that did not make it onto the final path keeps its parent link, and the info
	// that link points at gets recycled under it - clear it before any of the early outs
	if (m_info) {
		m_info->m_pathParent = NULL;
	}
	if (m_type==PathfindCell::CELL_OBSTACLE) {
		return;
	}
	if (m_flags!=NO_UNITS) {
		return;
	}
	if (m_aircraftGoal) {
		return;
	}

	if (m_info) {
		DEBUG_ASSERTCRASH(m_info->m_goalUnitID==INVALID_ID && m_info->m_posUnitID==INVALID_ID, ("Shouldn't be occupied."));
		DEBUG_ASSERTCRASH(m_info->m_goalAircraftID==INVALID_ID , ("Shouldn't be occupied by aircraft."));
		PathfindCellInfo::releaseACellInfo(m_info);
		m_info = NULL;
	}
}

/**
 * Sets the goal unit into the info record for a cell.
 */
void PathfindCell::setGoalUnit(ObjectID unitID, const ICoord2D &pos )
{
	if (unitID==INVALID_ID) {
		// removing goal.
		if (m_info) {
			m_info->m_goalUnitID = INVALID_ID;
			if (m_info->m_posUnitID == INVALID_ID) {
				// No units here.
				DEBUG_ASSERTCRASH(m_flags==UNIT_GOAL, ("Bad flags."));
				m_flags = NO_UNITS;
				releaseInfo();
			} else{
				m_flags = UNIT_PRESENT_MOVING;
			}
		}	else {
			DEBUG_ASSERTCRASH(m_flags == NO_UNITS, ("Bad flags."));
		}
	} else {
		// adding goal.
		if (!m_info) {
			DEBUG_ASSERTCRASH(m_flags == NO_UNITS, ("Bad flags."));
			allocateInfo(pos);
		}
		if (!m_info) {
			DEBUG_CRASH(("Ran out of pathfind cells - fatal error!!!!! jba. "));
			return;
		}
		m_info->m_goalUnitID = unitID;
		if (unitID==m_info->m_posUnitID) {
			m_flags = UNIT_PRESENT_FIXED;
		} else if (m_info->m_posUnitID==INVALID_ID) {
			m_flags = UNIT_GOAL;
		}	else {
			m_flags = UNIT_GOAL_OTHER_MOVING;
		}
	}
}


/**
 * Sets the goal aircraft into the info record for a cell.
 */
void PathfindCell::setGoalAircraft(ObjectID unitID, const ICoord2D &pos ) 
{ 
	if (unitID==INVALID_ID) {
		// removing goal.
		if (m_info) {
			m_info->m_goalAircraftID = INVALID_ID;
			m_aircraftGoal = false;
			releaseInfo();
		}	else {
			DEBUG_ASSERTCRASH(m_aircraftGoal==false, ("Bad flags."));
		}
	} else {
		// adding goal.
		if (!m_info) {
			DEBUG_ASSERTCRASH(m_aircraftGoal==false, ("Bad flags."));
			allocateInfo(pos);
		}
		if (!m_info) {
			DEBUG_CRASH(("Ran out of pathfind cells - fatal error!!!!! jba. "));
			return;
		}
		m_info->m_goalAircraftID = unitID;
		m_aircraftGoal = true;
	}
}


/**
 * Sets the position unit into the info record for a cell.
 */
void PathfindCell::setPosUnit(ObjectID unitID, const ICoord2D &pos ) 
{ 
	if (unitID==INVALID_ID) {
		// removing position.
		if (m_info) {
			m_info->m_posUnitID = INVALID_ID;
			if (m_info->m_goalUnitID == INVALID_ID) {
				// No units here.
				DEBUG_ASSERTCRASH(m_flags==UNIT_PRESENT_MOVING, ("Bad flags."));
				m_flags = NO_UNITS;
				releaseInfo();
			}	else {
				m_flags = UNIT_GOAL;
			}
		}	else {
			DEBUG_ASSERTCRASH(m_flags == NO_UNITS, ("Bad flags."));
		}
	} else {
		// adding goal.
		if (!m_info) {
			DEBUG_ASSERTCRASH(m_flags == NO_UNITS, ("Bad flags."));
			allocateInfo(pos);
		}
		if (!m_info) {
			DEBUG_CRASH(("Ran out of pathfind cells - fatal error!!!!! jba. "));
			return;
		}
		if (m_info->m_goalUnitID!=INVALID_ID && (m_info->m_goalUnitID==m_info->m_posUnitID)) {
			// A unit is already occupying this cell.
			return;
		}
		m_info->m_posUnitID = unitID;
		if (unitID==m_info->m_goalUnitID) {
			m_flags = UNIT_PRESENT_FIXED;
		} else if (m_info->m_goalUnitID==INVALID_ID) {
			m_flags = UNIT_PRESENT_MOVING;
		}	else {
			m_flags = UNIT_GOAL_OTHER_MOVING;
		}
	}
}


/**
 * Flag this cell as an obstacle, from the given one.
 * Return true if cell was flagged.
 */
Bool PathfindCell::setTypeAsObstacle( Object *obstacle, Bool isFence, const ICoord2D &pos )
{
	if (m_type!=PathfindCell::CELL_CLEAR && m_type != PathfindCell::CELL_IMPASSABLE) {
		return false;
	}

	Bool isRubble = false;
	if (obstacle->getBodyModule() && obstacle->getBodyModule()->getDamageState() == BODY_RUBBLE) 
	{
		isRubble = true;
	}

	noteWalkChange( m_type, PathfindCell::CELL_OBSTACLE );		// rubble walks the same
	if (isRubble) {
		m_type = PathfindCell::CELL_RUBBLE;
		m_obstacleID = INVALID_ID;
		m_obstacleIsFence = false;
		m_obstacleIsTransparent = false;
		releaseInfo();
		return true;
	}

	//
	// This used to reach into the search pool for a record to hold the three values below, and
	// hand back false - "no obstacle here" - when the pool was empty.  The obstacle then stood
	// on the map with the cell still marked clear.
	//
	m_type = PathfindCell::CELL_OBSTACLE ;
	m_obstacleID = obstacle->getID();
	m_obstacleIsFence = isFence;
	m_obstacleIsTransparent = obstacle->isKindOf(KINDOF_CAN_SEE_THROUGH_STRUCTURE);
	return true;
}

/**
 * Flag this cell as given type.
 */
void PathfindCell::setType( CellType type )
{
	if (m_obstacleID != INVALID_ID) {
		DEBUG_ASSERTCRASH(type==PathfindCell::CELL_OBSTACLE, ("Wrong type."));
		noteWalkChange( m_type, PathfindCell::CELL_OBSTACLE );
		m_type = PathfindCell::CELL_OBSTACLE;
		return;
	}
	noteWalkChange( m_type, type );
	m_type = type;
}

/**
 * Unflag this cell as an obstacle, from the given one.
 * Return true if this cell was previously flagged as an obstacle by this object. 
 */
Bool PathfindCell::removeObstacle( Object *obstacle )
{
	if (m_type == PathfindCell::CELL_RUBBLE) {
		m_type = PathfindCell::CELL_CLEAR;
	}
	if (m_obstacleID != obstacle->getID()) return false;
	m_type = PathfindCell::CELL_CLEAR;
	m_obstacleID = INVALID_ID;
	m_obstacleIsFence = false;
	m_obstacleIsTransparent = false;
	releaseInfo();
	return true;
}

enum
{
	SAVED_GROUND_TYPE = 0x0F,
	SAVED_GROUND_PINCHED = 0x10,
	SAVED_GROUND_FENCE = 0x20,
	SAVED_GROUND_TRANSPARENT = 0x40,
	SAVED_GROUND_OBSTACLE = 0x80
};

UnsignedByte PathfindCell::savedGround( void ) const
{
	UnsignedByte saved = (UnsignedByte)( m_type & SAVED_GROUND_TYPE );
	if (m_pinched)
		saved |= SAVED_GROUND_PINCHED;
	if (m_obstacleIsFence)
		saved |= SAVED_GROUND_FENCE;
	if (m_obstacleIsTransparent)
		saved |= SAVED_GROUND_TRANSPARENT;
	if (m_obstacleID != INVALID_ID)
		saved |= SAVED_GROUND_OBSTACLE;
	return saved;
}

/// the cell's info is left to Pathfinder::restoreInfoCells, which runs after this
void PathfindCell::restoreSavedGround( UnsignedByte saved, ObjectID obstacle )
{
	const UnsignedInt type = saved & SAVED_GROUND_TYPE;
	noteWalkChange( m_type, type );
	m_type = type;
	m_pinched = ( saved & SAVED_GROUND_PINCHED ) != 0;
	m_obstacleIsFence = ( saved & SAVED_GROUND_FENCE ) != 0;
	m_obstacleIsTransparent = ( saved & SAVED_GROUND_TRANSPARENT ) != 0;
	m_obstacleID = obstacle;
}

/// put self on "open" list in ascending cost order, return new list
/* EA walked this list from the head on every insert and stopped only past the last cell of equal
	 cost, so a search with a wide frontier paid O(open list) per cell it expanded.  Measured with the
	 `openwalk` counter on a 1-human / 7-AI skirmish: 62,490,219 walk steps over 108 slow frames, with
	 8,871,712 of them in a single frame - about 400 steps per insert.  Walking in from whichever end
	 of the doubly linked list was nearer took that to ~80 steps per expanded cell, which was still
	 the largest single cost in the search: 434,496 walk steps against 5,463 expansions on one slow
	 frame.

	 So index the list instead of walking it.  A* keys on m_totalCost and that is an UnsignedShort,
	 so the whole key space fits in an array - this is Dial's bucket queue laid over the list EA
	 already had.  theOpenBucketTail[c] is the last cell of cost c currently on the list, so an
	 insert is "link in after theOpenBucketTail[c]" and touches nothing else.  The only search left
	 is finding the nearest occupied bucket below c the first time a cost appears, and that is a
	 three level bit index - 65536 bits, 2048 bits of summary over those, 64 bits over those - not a
	 scan.

	 The list itself is untouched: same cells, same order, still inserted after every cell of equal
	 cost.  The search therefore expands exactly the cells it expanded before, which is what lockstep
	 depends on - a different expansion order is a different path on one machine and a mismatch.

	 The `openwalk` counter in the pathfinder profile line is gone with the walk it counted; the slot
	 is now `newbucket` and counts inserts that were the first at their cost, which is the only work
	 the index still does per insert. */
static PathfindCellInfo *theOpenListTail = NULL;

enum { OPEN_BUCKET_COUNT = 65536 };								// m_totalCost is an UnsignedShort

static PathfindCellInfo *theOpenBucketTail[OPEN_BUCKET_COUNT];		// last cell of each cost, or NULL
static UnsignedInt theOpenBucketBits0[OPEN_BUCKET_COUNT/32];		// bit c: bucket c is not empty
static UnsignedInt theOpenBucketBits1[OPEN_BUCKET_COUNT/1024];		// bit w: bits0[w] is not zero
static UnsignedInt theOpenBucketBits2[OPEN_BUCKET_COUNT/32768];		// bit w: bits1[w] is not zero

/// index of the most significant set bit; the word must not be zero
static Int openBucketHighestBit( UnsignedInt word )
{
	Int bit = 0;
	if (word & 0xFFFF0000) { bit += 16; word >>= 16; }
	if (word & 0x0000FF00) { bit += 8; word >>= 8; }
	if (word & 0x000000F0) { bit += 4; word >>= 4; }
	if (word & 0x0000000C) { bit += 2; word >>= 2; }
	if (word & 0x00000002) { bit += 1; }
	return bit;
}

static void openBucketMark( UnsignedInt cost )
{
	theOpenBucketBits0[cost>>5] |= 1U << (cost & 31);
	theOpenBucketBits1[cost>>10] |= 1U << ((cost>>5) & 31);
	theOpenBucketBits2[cost>>15] |= 1U << ((cost>>10) & 31);
}

static void openBucketClear( UnsignedInt cost )
{
	UnsignedInt w0 = cost >> 5;
	theOpenBucketBits0[w0] &= ~(1U << (cost & 31));
	if (theOpenBucketBits0[w0] == 0) {
		UnsignedInt w1 = w0 >> 5;
		theOpenBucketBits1[w1] &= ~(1U << (w0 & 31));
		if (theOpenBucketBits1[w1] == 0) {
			theOpenBucketBits2[w1>>5] &= ~(1U << (w1 & 31));
		}
	}
}

/// the highest occupied bucket strictly below cost, or -1 when there is none
static Int openBucketBelow( UnsignedInt cost )
{
	UnsignedInt w0 = cost >> 5;
	UnsignedInt mask = (cost & 31) ? ((1U << (cost & 31)) - 1) : 0;
	UnsignedInt bits = theOpenBucketBits0[w0] & mask;
	if (bits)
		return (Int)((w0 << 5) | openBucketHighestBit(bits));

	// nothing lower in our own word - find the last non-empty word below it, through the summaries
	UnsignedInt w1 = w0 >> 5;
	mask = (w0 & 31) ? ((1U << (w0 & 31)) - 1) : 0;
	bits = theOpenBucketBits1[w1] & mask;
	if (bits == 0) {
		UnsignedInt w2 = w1 >> 5;
		mask = (w1 & 31) ? ((1U << (w1 & 31)) - 1) : 0;
		UnsignedInt top = theOpenBucketBits2[w2] & mask;
		while (top == 0) {
			if (w2 == 0)
				return -1;								// nothing anywhere below us
			--w2;
			top = theOpenBucketBits2[w2];
		}
		w1 = (w2 << 5) | openBucketHighestBit(top);
		bits = theOpenBucketBits1[w1];
	}
	w0 = (w1 << 5) | openBucketHighestBit(bits);
	return (Int)((w0 << 5) | openBucketHighestBit(theOpenBucketBits0[w0]));
}

/// empty the index; walks the occupied buckets, not the 65536 the array can hold
static void openBucketReset( void )
{
	UnsignedInt w2;
	for (w2 = 0; w2 < OPEN_BUCKET_COUNT/32768; w2++) {
		UnsignedInt top = theOpenBucketBits2[w2];
		while (top) {
			Int b2 = openBucketHighestBit(top);
			top &= ~(1U << b2);
			UnsignedInt w1 = (w2 << 5) | b2;
			UnsignedInt mid = theOpenBucketBits1[w1];
			while (mid) {
				Int b1 = openBucketHighestBit(mid);
				mid &= ~(1U << b1);
				UnsignedInt w0 = (w1 << 5) | b1;
				UnsignedInt low = theOpenBucketBits0[w0];
				while (low) {
					Int b0 = openBucketHighestBit(low);
					low &= ~(1U << b0);
					theOpenBucketTail[(w0 << 5) | b0] = NULL;
				}
				theOpenBucketBits0[w0] = 0;
			}
			theOpenBucketBits1[w1] = 0;
		}
		theOpenBucketBits2[w2] = 0;
	}
}

void PathfindCell::setOpenListSeed( PathfindCell *cell )
{
	// a search starts by assigning its start cell to m_openList by hand rather than inserting it,
	// so the index has to be told about that cell here - otherwise the first real insert files
	// itself against an index that does not know the list has anything in it
	openBucketReset();
	theOpenListTail = cell ? cell->m_info : NULL;
	if (theOpenListTail) {
		theOpenListTail->m_openBucket = theOpenListTail->m_totalCost;
		theOpenBucketTail[theOpenListTail->m_openBucket] = theOpenListTail;
		openBucketMark( theOpenListTail->m_openBucket );
	}
}

PathfindCell *PathfindCell::putOnSortedOpenList( PathfindCell *list )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	DEBUG_ASSERTCRASH(m_info->m_closed==FALSE && m_info->m_open==FALSE, ("Serious error - Invalid flags. jba"));
	const UnsignedInt cost = m_info->m_totalCost;
	m_info->m_openBucket = cost;

	if (list == NULL)
	{
		// an empty list means an empty index - nothing can still be holding a bucket
		openBucketReset();
		list = this;
		m_info->m_prevOpen = NULL;
		m_info->m_nextOpen = NULL;
		theOpenListTail = m_info;
	}
	else
	{
		DEBUG_ASSERTCRASH(theOpenListTail && theOpenListTail->m_nextOpen==NULL, ("Open list tail is stale."));
		PathfindCellInfo *before = theOpenBucketTail[cost];		// after the last cell of our own cost
		if (before == NULL)
		{
			// first cell at this cost - go in after the dearest cell that is still cheaper than us
			pfBump( PF_NEWBUCKET );
			Int below = openBucketBelow( cost );
			before = (below < 0) ? NULL : theOpenBucketTail[below];
		}

		if (before)
		{
			m_info->m_nextOpen = before->m_nextOpen;
			m_info->m_prevOpen = before;
			if (before->m_nextOpen)
				before->m_nextOpen->m_prevOpen = m_info;
			else
				theOpenListTail = m_info;
			before->m_nextOpen = m_info;
		}
		else
		{
			m_info->m_prevOpen = NULL;
			m_info->m_nextOpen = list->m_info;
			list->m_info->m_prevOpen = m_info;
			list = this;
		}
	}

	// we went in after every other cell of our cost, so we are that bucket's tail now
	theOpenBucketTail[cost] = m_info;
	openBucketMark( cost );

	// mark newCell as being on open list
	m_info->m_open = true;
	m_info->m_closed = false;

	return list;
}


/// remove self from "open" list
PathfindCell *PathfindCell::removeFromOpenList( PathfindCell *list )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	DEBUG_ASSERTCRASH(m_info->m_closed==FALSE && m_info->m_open==TRUE, ("Serious error - Invalid flags. jba"));
	/* By the bucket we were filed under, not by m_totalCost: callers raise a cell's cost while it
		 is still linked and only then take it off, and filing the removal by the new cost would
		 leave the old bucket pointing at a cell that is no longer on the list. */
	const UnsignedInt bucket = m_info->m_openBucket;
	if (theOpenBucketTail[bucket] == m_info)
	{
		if (m_info->m_prevOpen && m_info->m_prevOpen->m_openBucket == bucket) {
			theOpenBucketTail[bucket] = m_info->m_prevOpen;		// the cell in front of us holds it now
		} else {
			theOpenBucketTail[bucket] = NULL;					// we were the only one at this cost
			openBucketClear( bucket );
		}
	}

	if (theOpenListTail == m_info)
		theOpenListTail = m_info->m_prevOpen;
	if (m_info->m_nextOpen)
		m_info->m_nextOpen->m_prevOpen = m_info->m_prevOpen;
	
	if (m_info->m_prevOpen)
		m_info->m_prevOpen->m_nextOpen = m_info->m_nextOpen;
	else
		list = getNextOpen();

	m_info->m_open = false;
	m_info->m_nextOpen = NULL;
	m_info->m_prevOpen = NULL;

	return list;
}

/// remove all cells from "open" list
Int PathfindCell::releaseOpenList( PathfindCell *list )
{
	// the cells are about to hand their infos back, so nothing may still be filed against them
	openBucketReset();
	theOpenListTail = NULL;
	Int count = 0;
	PathfindCellInfo *curInfo = list ? list->m_info : NULL;
	while (curInfo) {
		count++;
		DEBUG_ASSERTCRASH(curInfo->m_closed==FALSE && curInfo->m_open==TRUE, ("Serious error - Invalid flags. jba"));
		PathfindCellInfo *nextInfo = curInfo->m_nextOpen;
		PathfindCell *cur = curInfo->m_cell;
		DEBUG_ASSERTCRASH(cur->m_info == curInfo, ("Bad backpointer in PathfindCellInfo"));
		curInfo->m_nextOpen = NULL;
		curInfo->m_prevOpen = NULL;
		curInfo->m_open = FALSE;
		cur->releaseInfo();
		curInfo = nextInfo;
	}
	return count;
}

/// remove all cells from "closed" list
Int PathfindCell::releaseClosedList( PathfindCell *list )
{
	/* Both lists are walked info to info. Going through each info's cell to reach the next info put
		 the cell, a miss of its own in a 16 MB map late in a large match, on the chain every step
		 waited for; off the chain, the cell's read overlaps the next info's. Same cells, same order,
		 same free list: GitHub #272 measured this walk at 4.5% of a 32-player match's logic. */
	Int count = 0;
	PathfindCellInfo *curInfo = list ? list->m_info : NULL;
	while (curInfo) {
		count++;
		DEBUG_ASSERTCRASH(curInfo->m_closed==TRUE && curInfo->m_open==FALSE, ("Serious error - Invalid flags. jba"));
		PathfindCellInfo *nextInfo = curInfo->m_nextOpen;
		PathfindCell *cur = curInfo->m_cell;
		DEBUG_ASSERTCRASH(cur->m_info == curInfo, ("Bad backpointer in PathfindCellInfo"));
		curInfo->m_nextOpen = NULL;
		curInfo->m_prevOpen = NULL;
		curInfo->m_closed = FALSE;
		cur->releaseInfo();
		curInfo = nextInfo;
	}
	return count;
}

/// put self on "closed" list, return new list
PathfindCell *PathfindCell::putOnClosedList( PathfindCell *list )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	DEBUG_ASSERTCRASH(m_info->m_closed==FALSE && m_info->m_open==FALSE, ("Serious error - Invalid flags. jba"));
	// only put on list if not already on it
	if (m_info->m_closed == FALSE)
	{
		m_info->m_closed = FALSE;
		m_info->m_closed = TRUE;

		m_info->m_prevOpen = NULL;
		m_info->m_nextOpen = list?list->m_info:NULL;
		if (list)
			list->m_info->m_prevOpen = this->m_info;
		
		list = this;
	}

	return list;
}

/// remove self from "closed" list
PathfindCell *PathfindCell::removeFromClosedList( PathfindCell *list )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	DEBUG_ASSERTCRASH(m_info->m_closed==TRUE && m_info->m_open==FALSE, ("Serious error - Invalid flags. jba"));
	if (m_info->m_nextOpen)
		m_info->m_nextOpen->m_prevOpen = m_info->m_prevOpen;
	
	if (m_info->m_prevOpen)
		m_info->m_prevOpen->m_nextOpen = m_info->m_nextOpen;
	else
		list = getNextOpen();

	m_info->m_closed = false;
	m_info->m_nextOpen = NULL;
	m_info->m_prevOpen = NULL;

	return list;
}

void PathfindCell::setLoadedSearchCosts( UnsignedShort costSoFar, UnsignedShort totalCost, UnsignedShort travelSoFar, UnsignedShort openBucket )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	m_info->m_costSoFar = costSoFar;
	m_info->m_totalCost = totalCost;
	m_info->m_travelSoFar = travelSoFar;
	m_info->m_openBucket = openBucket;
}

void PathfindCell::releaseInfoNotInSave( void )
{
	if (m_info == NULL || m_info->m_prevOpen || m_info->m_nextOpen || m_info->m_open || m_info->m_closed)
		return;
	if (m_flags != NO_UNITS || m_aircraftGoal)
		return;
	PathfindCellInfo::releaseACellInfo(m_info);
	m_info = NULL;
}

/* The cells come in the order the saved list had them, each holding its info already.  The open list
	 is kept in bucket order (putOnSortedOpenList), so walking it front to back and taking each cell as
	 its bucket's tail rebuilds the index exactly as the game that was saved held it. */
PathfindCell *PathfindCell::linkLoadedList( PathfindCell *const *cells, Int count, Bool open )
{
	if (open) {
		openBucketReset();
		theOpenListTail = NULL;
	}
	PathfindCellInfo *prev = NULL;
	for (Int i = 0; i < count; ++i) {
		PathfindCellInfo *info = cells[i]->m_info;
		info->m_prevOpen = prev;
		info->m_nextOpen = NULL;
		if (prev)
			prev->m_nextOpen = info;
		info->m_open = open ? TRUE : FALSE;
		info->m_closed = open ? FALSE : TRUE;
		if (open) {
			theOpenBucketTail[info->m_openBucket] = info;
			openBucketMark( info->m_openBucket );
			theOpenListTail = info;
		}
		prev = info;
	}
	return count > 0 ? cells[0] : NULL;
}

const Int COST_ORTHOGONAL = 10;
const Int COST_DIAGONAL = 14;

/* How far the A* estimate is scaled up over plain octile distance.  See costToGoal below for why
	 it is scaled at all and Pathfinder::beginFlowSearch for who sets it.  Retail's own searches run
	 at 3/2; it is only raised while the flow charge is on. */
Int thePathHeuristicNum = 3;
Int thePathHeuristicDen = 2;

/* Momentum, one search's worth.  Set by Pathfinder::beginFlowSearch and read by
	 PathfindCell::costSoFar, which has no object and no locomotor of its own to ask.  Both are
	 functions of state every machine in a network game already agrees on - the unit's facing and
	 its locomotor's own numbers - so two machines charge the same turns. */
Int thePathTurnChassis = 0;						///< cost of one radian for the unit being pathed; 0 = charge nothing
Real thePathStartDirX = 0.0f;					///< which way it is pointing right now, as a unit vector
Real thePathStartDirY = 0.0f;
Bool thePathStartDirValid = FALSE;

/* Ground vehicles prefer a road. Set for a search that has a hull, and again by the hierarchical
	 pre-search when that search asked for it. A search with no object leaves it clear, so a vehicle
	 search cannot leak into the next one. Infantry and aircraft never set it. */
Bool thePathPrefersRoads = FALSE;

static Bool objectPrefersRoads(const Object *obj)
{
	if (obj == NULL || obj->isKindOf(KINDOF_AIRCRAFT))
		return FALSE;
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const Locomotor *loco = ai ? ai->getCurLocomotor() : NULL;
	return loco != NULL && loco->isGroundDrive();
}

/* A road cell costs two thirds of the open-ground step, the same 1.5 times the unit drives once
	 it is on the road. Turns stay at full price. Never zero, so a road cell is still a step. */
static Int roadAdjustedStep(Int step, const PathfindCell *dest)
{
	if (!thePathPrefersRoads || dest == NULL || !dest->isRoad() || step <= 0)
		return step;
	const Int scaled = (step * 2) / 3;
	return scaled < 1 ? 1 : scaled;
}
const Real COST_TO_DISTANCE_FACTOR = 1.0f/10.0f;
const Real COST_TO_DISTANCE_FACTOR_SQR = COST_TO_DISTANCE_FACTOR*COST_TO_DISTANCE_FACTOR;

UnsignedInt PathfindCell::costToGoal( PathfindCell *goal )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	Int dx = m_info->m_pos.x - goal->getXIndex();
	Int dy = m_info->m_pos.y - goal->getYIndex();
#define NO_REAL_DIST
#ifdef REAL_DIST
	Int cost = COST_ORTHOGONAL*sqrt(dx*dx + dy*dy);
#else
	if (dx<0) dx = -dx;
	if (dy<0) dy = -dy;
	Int cost;
	if (dx>dy) {
		cost= COST_ORTHOGONAL*dx + (COST_ORTHOGONAL*dy)/2;
	}	else {
		cost= COST_ORTHOGONAL*dy + (COST_ORTHOGONAL*dx)/2;
	}

#endif

	/* The estimate above prices a step at COST_ORTHOGONAL, but costSoFar charges a real step far
		 more than that: COST_DIAGONAL for a diagonal, +4/+8/+16 for a 45/90/135 degree turn, another
		 COST_DIAGONAL for a pinched cell, and whatever the terrain adds. So the estimate is a long
		 way under the truth, and an A* whose estimate is too low stops steering: it fans out and
		 expands nearly every cell it is allowed to touch instead of walking towards the goal. That
		 is what the measurements showed - a 315-cell route expanding 17578 cells, essentially the
		 entire corridor, at 229 ms.

		 HEURISTIC_WEIGHT_NUM/DEN brings the estimate up towards what a step really costs. The search
		 is no longer guaranteed to find the *cheapest* route, only one within the weight factor of
		 it, which for a unit walking across a map is a trade worth making many times over: the
		 route is a few cells longer, the search is several times cheaper, and the frame does not
		 stall. It stays integer arithmetic and a fixed ratio, so every machine and every replay
		 expands the same cells in the same order. */
	/* The weight is not a constant any more, because the gap it is closing is not.  With the flow
		 model on, a step also pays for hugging terrain, for standing traffic and for wanting a cell
		 somebody else wants at the same moment, and the estimate can see none of the three - so the
		 same estimate that steers a retail search stops steering a flow one.  Measured, on twenty
		 four-player matches: cell expansions 57,596 a match at 3/2 against 225,419 with the flow
		 charge on and the weight left alone, which is the search giving up on the goal and walking
		 the corridor.  Pathfinder::beginFlowSearch sets the pair, and it is the same pair on every
		 machine for the whole of one search. */
	cost = (cost * thePathHeuristicNum) / thePathHeuristicDen;

	return cost;
}

UnsignedInt PathfindCell::costToHierGoal( PathfindCell *goal )
{
	if( !m_info )
	{
		DEBUG_CRASH( ("Has to have info.") );
		return 100000; //...patch hack 1.01
	}
	Int dx = m_info->m_pos.x - goal->getXIndex();
	Int dy = m_info->m_pos.y - goal->getYIndex();
	Int cost = REAL_TO_INT_FLOOR(COST_ORTHOGONAL*sqrt(dx*dx + dy*dy) + 0.5f);
	return cost;
}

UnsignedInt PathfindCell::costSoFar( PathfindCell *parent )
{
	DEBUG_ASSERTCRASH(m_info, ("Has to have info."));
	// very first node in path - no turns, no cost
	if (parent == NULL)
		return 0;

	// add in number of turns in path so far
	ICoord2D prevDir;
	Int cost;

	prevDir.x = parent->getXIndex() - m_info->m_pos.x;
	prevDir.y = parent->getYIndex() - m_info->m_pos.y;

	// diagonal moves cost a bit more than orthogonal ones
	Int step;
	if (prevDir.x == 0 || prevDir.y == 0)
		step = COST_ORTHOGONAL;
	else
		step = COST_DIAGONAL;
	if (getPinched()) {
		step += COST_DIAGONAL;
	}
	// a road is two thirds for a ground vehicle; the turn below stays at full price
	step = roadAdjustedStep(step, this);
	cost = parent->getCostSoFar() + step;

#if 1
	// Increase cost of turns.
	Int numTurns = 0;
	PathfindCell *prevCell = parent->getParentCell();
	if (prevCell) {
		ICoord2D dir;
		dir.x = prevCell->getXIndex() - parent->getXIndex();
		dir.y = prevCell->getYIndex() - parent->getYIndex();

		// count number of direction changes
		if (dir.x != prevDir.x || dir.y != prevDir.y)
		{
			Int dot = dir.x * prevDir.x + dir.y * prevDir.y;
			Real radians;
			if (dot > 0)
			{
				numTurns=4;				// 45 degree turn
				radians = PI/4;
			}
			else if (dot == 0)
			{
				numTurns = 8;		// 90 degree turn
				radians = PI/2;
			}
			else
			{
				numTurns = 16;		// 135 degree turn
				radians = 3*PI/4;
			}

			/* And what it costs this particular hull, which is the momentum part: retail's three
				 numbers are the same for a bike and a battleship.  A floor rather than a replacement,
				 so a unit that turns on the spot still pays retail's price and nothing gets cheaper
				 than it was. */
			const Int swing = Pathfinder_turnCost( radians, thePathTurnChassis, PF_TURN_CAP_STEP );
			if (swing > numTurns)
				numTurns = swing;
		}
	}
	else if (thePathStartDirValid)
	{
		/* The first step out of the start cell, charged against where the hull is actually pointing.
			 Nothing used to charge it at all, so a route that began by reversing out from under the
			 unit's own tracks cost exactly the same as one that began by driving straight on, and the
			 search picked between them on length - which is how a column ordered forward sets off by
			 turning round.  The angle is the real one here, not one of three: the facing is a
			 continuous number and this runs eight times a search, not millions. */
		const Real len = (Real)sqrt( (Real)(prevDir.x*prevDir.x + prevDir.y*prevDir.y) );
		if (len > 0.0f)
		{
			// prevDir points back at the parent, so the way we are travelling is the other way
			Real dot = -((Real)prevDir.x * thePathStartDirX + (Real)prevDir.y * thePathStartDirY) / len;
			if (dot < -1.0f) dot = -1.0f;
			else if (dot > 1.0f) dot = 1.0f;
			numTurns = Pathfinder_turnCost( ACos( dot ), thePathTurnChassis, PF_TURN_CAP_START );
		}
	}

	return cost + numTurns;
#else
	return cost;
#endif

}


inline Bool typesMatch(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	PathfindCell::CellType targetType = targetCell.getType();
	PathfindCell::CellType srcType = sourceCell.getType();
	if (targetType == srcType) return true;
	
	return false;
}

inline Bool waterGround(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	PathfindCell::CellType targetType = targetCell.getType();
	PathfindCell::CellType srcType = sourceCell.getType();
	if ( (targetType==PathfindCell::CELL_CLEAR && 
		(srcType&PathfindCell::CELL_WATER ))) {
			return true;
	}
	if ( (srcType==PathfindCell::CELL_CLEAR && 
		(targetType&PathfindCell::CELL_WATER ))) {
			return true;
	}

	return false;
}

inline Bool groundRubble(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	PathfindCell::CellType targetType = targetCell.getType();
	PathfindCell::CellType srcType = sourceCell.getType();
	if ( (targetType==PathfindCell::CELL_CLEAR && 
		(srcType==PathfindCell::CELL_RUBBLE ))) {
			return true;
	}
	if ( (srcType==PathfindCell::CELL_CLEAR && 
		(targetType==PathfindCell::CELL_RUBBLE ))) {
			return true;
	}

	return false;
}

inline Bool terrain(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	Int targetType = targetCell.getType();
	Int srcType = sourceCell.getType();
	if (targetType == PathfindCell::CELL_OBSTACLE) targetType = PathfindCell::CELL_CLEAR;
	if (srcType == PathfindCell::CELL_OBSTACLE) srcType = PathfindCell::CELL_CLEAR;
	if (targetType==srcType) {
		return true;
	}
	return false;
}

inline Bool crusherGround(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	Int targetType = targetCell.getType();
	Int srcType = sourceCell.getType();
	if (targetType==PathfindCell::CELL_OBSTACLE) {
		if (targetCell.isObstacleFence()) {
			if (srcType == PathfindCell::CELL_CLEAR) {
				return true;
			}
		}
	}
	if (srcType==PathfindCell::CELL_OBSTACLE) {
		if (sourceCell.isObstacleFence()) {
			if (targetType == PathfindCell::CELL_CLEAR) {
				return true;
			}
		}
	}
	return false;
}

inline Bool groundCliff(const PathfindCell &targetCell, const PathfindCell &sourceCell) {
	PathfindCell::CellType targetType = targetCell.getType();
	PathfindCell::CellType srcType = sourceCell.getType();
	
	if ( (targetType==PathfindCell::CELL_CLIFF ) && 
			 (srcType==PathfindCell::CELL_CLEAR) ) {
			return true;
	}
	if ( (targetType==PathfindCell::CELL_CLEAR ) && 
			 (srcType==PathfindCell::CELL_CLIFF) ) {
			return true;
	}
	return false;
}

static void __fastcall resolveBlockZones(Int srcZone, Int targetZone, zoneStorageType *zoneEquivalency, Int sizeOfZE)
{
	Int i;
	// We have two zones being combined now. Keep the lower zone.
	DEBUG_ASSERTCRASH(srcZone!=0 && targetZone!=0,  ("Bad resolve zones	."));
	if (targetZone<srcZone) {
		for (i=0; i<sizeOfZE; i++) {
			if (zoneEquivalency[i] == srcZone) {
				zoneEquivalency[i] = targetZone;
			}
		}
	} else {
		for (i=0; i<sizeOfZE; i++) {
			if (zoneEquivalency[i] == targetZone) {
				zoneEquivalency[i] = srcZone;
			}
		}
	}
}

// Merge two zone sets.  This used to relabel the whole array (see the union-find comment in
// AIPathfind.h); the array is now the union-find's parent forest and the merge is O(1) amortized.
// The set representative is still the smallest id in it, so the flattened result is unchanged.
static void __fastcall resolveZones(Int srcZone, Int targetZone, zoneStorageType *zoneEquivalency, Int sizeOfZE)
{
	// We have two zones being combined now. Keep the lower zone.
	DEBUG_ASSERTCRASH(srcZone!=0 && targetZone!=0,  ("Bad resolve zones	."));
	DEBUG_ASSERTCRASH(srcZone<sizeOfZE && targetZone<sizeOfZE,  ("Bad resolve zones	."));
	pfBump( PF_ZONEMERGE );
	pathfindZoneUnion( zoneEquivalency, srcZone, targetZone );
}

// Both arrays must be flat on entry.  The merge loop below turns zoneArray back into a union-find
// forest, so its reads go through pathfindZoneFind and it flattens the array again on the way out
// - callers past this point index it directly.
static void flattenZones(zoneStorageType *zoneArray, zoneStorageType *zoneHierarchical, Int sizeOfZones)
{
	Int i;
	for (i=0; i<sizeOfZones; i++) {
		Int zone1 = zoneArray[i];
		Int zone2 = zoneHierarchical[zone1];
		zone1 = zoneArray[zone2];
		zone2 = zoneHierarchical[zone1];
		zoneArray[i] = zone2;
	}
#if 1

	for (i=0; i<sizeOfZones; i++) {
		Int zone1 = pathfindZoneFind(zoneArray, i);
		Int zone2 = zoneHierarchical[i];
		if (zone1!=zone2) {
			resolveZones(zone1, zone2, zoneArray, sizeOfZones);
		}
	}
	pathfindZoneFlatten(zoneArray, sizeOfZones);
#endif
}

// on the cells' zones in slot, the one the zone pass is writing
inline void applyZone(PathfindCell &targetCell, const PathfindCell &sourceCell, zoneStorageType *zoneEquivalency, Int sizeOfZE, Int slot)
{
	DEBUG_ASSERTCRASH(sourceCell.getZoneIn(slot)!=0, ("Unset source zone."));
	Int srcZone = pathfindZoneFind(zoneEquivalency, sourceCell.getZoneIn(slot));
	//DEBUG_ASSERTCRASH(srcZone!=0, ("Bad zone equivalency zone."));
	Int targetZone = pathfindZoneFind(zoneEquivalency, targetCell.getZoneIn(slot));

	if (targetZone == 0) {
		targetCell.setZoneIn(slot, srcZone);
		return;
	}
	if (targetZone == srcZone) {
		return; // already match.
	}
	resolveZones(srcZone, targetZone, zoneEquivalency, sizeOfZE);

}

inline void applyBlockZone(PathfindCell &targetCell, const PathfindCell &sourceCell,
													 zoneStorageType *zoneEquivalency, Int firstZone, Int sizeOfZE, Int slot)
{
	DEBUG_ASSERTCRASH(sourceCell.getZoneIn(slot)>=firstZone && sourceCell.getZoneIn(slot)<firstZone+sizeOfZE, ("Memory overrun - FATAL ERROR."));
	Int srcZone = zoneEquivalency[sourceCell.getZoneIn(slot)-firstZone];
	DEBUG_ASSERTCRASH(targetCell.getZoneIn(slot)>=firstZone && sourceCell.getZoneIn(slot)<firstZone+sizeOfZE, ("Memory overrun - FATAL ERROR."));
	Int targetZone = zoneEquivalency[targetCell.getZoneIn(slot)-firstZone];
	if (targetZone == srcZone) {
		return; // already match.
	}
	resolveBlockZones(srcZone, targetZone, zoneEquivalency, sizeOfZE);

}

//------------------------  ZoneBlock  -------------------------------
ZoneBlock::ZoneBlock() : m_firstZone(0), 
m_numZones(0), 
m_groundCliffZones(NULL), 
m_groundWaterZones(NULL), 
m_groundRubbleZones(NULL), 
m_crusherZones(NULL), 
m_zonesAllocated(0),
m_interactsWithBridge(FALSE)
{		
	m_cellOrigin.x = 0;
	m_cellOrigin.y = 0;
	//Added By Sadullah Nader
	//Initialization(s) inserted
	m_firstZone = 0;
	m_markedPassable = TRUE;
	//
}

ZoneBlock::~ZoneBlock()  
{
	freeZones();
}

void ZoneBlock::freeZones(void) 
{
	if (m_groundCliffZones) {
		delete [] m_groundCliffZones;
		m_groundCliffZones = NULL;
	}
	if (m_groundWaterZones) {
		delete [] m_groundWaterZones;
		m_groundWaterZones = NULL;
	}
	if (m_groundRubbleZones) {
		delete [] m_groundRubbleZones;
		m_groundRubbleZones = NULL;
	}
	if (m_crusherZones) {
		delete [] m_crusherZones;
		m_crusherZones = NULL;
	}
}

/* Allocate zone equivalency arrays large enough to hold required entries.  If the arrays are already
large enough, reuse.  Then calculate terrain equivalencies.  On the cells' zones in slot, where a
zone 0 is a cell a structure changed after the zone pass read it: it is left out here, and the pass
fills it when it swaps. */
void ZoneBlock::blockCalculateZones(PathfindCell **map, PathfindLayer layers[], const IRegion2D &bounds, Int slot)
{
	Int i, j;
	m_cellOrigin = bounds.lo;
	UnsignedInt minZone = 0xffff;
	UnsignedInt maxZone = 0;

	// both walks go down the columns, as the cells lie in memory; a merge keeps the smaller id
	// whichever pair comes first, so the tables are the same as a walk along the rows gave
	for( i=bounds.lo.x; i<=bounds.hi.x; i++ )	{
		for( j=bounds.lo.y; j<=bounds.hi.y; j++ )	{
			PathfindCell *cell = &map[i][j];
			zoneStorageType zone = cell->getZoneIn(slot);
			if (zone == PathfindZoneManager::UNINITIALIZED_ZONE) continue;
			if (minZone>zone) minZone=zone;
			if (maxZone<zone) maxZone=zone;
		}
	}
	if (maxZone == 0) {
		minZone = 0;	// every cell changed under the pass
	}
	m_firstZone = minZone;
	m_numZones = 1 + maxZone - minZone;

	allocateZones();

	if (m_numZones==1) return; // all zones are equivalent.

	// Determine water/ground equivalent zones, and ground/cliff equivalent zones.
	for (i=0; i<m_zonesAllocated; i++) {
		m_groundCliffZones[i] = i+m_firstZone;
		m_groundWaterZones[i] = i+m_firstZone;
		m_groundRubbleZones[i] = i+m_firstZone;
		m_crusherZones[i] = i+m_firstZone;
	}

	for( i=bounds.lo.x; i<=bounds.hi.x; i++ )	{
		for( j=bounds.lo.y; j<=bounds.hi.y; j++ )	{
			const zoneStorageType zone = map[i][j].getZoneIn(slot);
			if (zone == PathfindZoneManager::UNINITIALIZED_ZONE) continue;
			const zoneStorageType left = i>bounds.lo.x ? map[i-1][j].getZoneIn(slot) : zone;
			if (left != PathfindZoneManager::UNINITIALIZED_ZONE && zone != left) {

				if (waterGround(map[i][j], map[i-1][j])) {
					applyBlockZone(map[i][j], map[i-1][j], m_groundWaterZones, m_firstZone, m_numZones, slot);
				}
				if (groundRubble(map[i][j], map[i-1][j])) {
					applyBlockZone(map[i][j], map[i-1][j], m_groundRubbleZones, m_firstZone, m_numZones, slot);
				}
				if (groundCliff(map[i][j], map[i-1][j])) {
					applyBlockZone(map[i][j], map[i-1][j], m_groundCliffZones, m_firstZone, m_numZones, slot);
				}
				if (crusherGround(map[i][j], map[i-1][j])) {
					applyBlockZone(map[i][j], map[i-1][j], m_crusherZones, m_firstZone, m_numZones, slot);
				}
			}
			const zoneStorageType top = j>bounds.lo.y ? map[i][j-1].getZoneIn(slot) : zone;
			if (top != PathfindZoneManager::UNINITIALIZED_ZONE && zone != top) {
				if (waterGround(map[i][j],map[i][j-1])) {
					applyBlockZone(map[i][j], map[i][j-1], m_groundWaterZones, m_firstZone, m_numZones, slot);
				}
				if (groundRubble(map[i][j], map[i][j-1])) {
					applyBlockZone(map[i][j], map[i][j-1], m_groundRubbleZones, m_firstZone, m_numZones, slot);
				}
				if (groundCliff(map[i][j],map[i][j-1])) {
					applyBlockZone(map[i][j], map[i][j-1], m_groundCliffZones, m_firstZone, m_numZones, slot);
				}
				if (crusherGround(map[i][j], map[i][j-1])) {
					applyBlockZone(map[i][j], map[i][j-1], m_crusherZones, m_firstZone, m_numZones, slot);
				}
			}
		}
	}
	
}

//
// Return the zone at this location.
//
zoneStorageType ZoneBlock::getEffectiveZone( LocomotorSurfaceTypeMask acceptableSurfaces, 
																					 Bool crusher, zoneStorageType zone) const
{
	if (zone==PathfindZoneManager::UNINITIALIZED_ZONE) {
		return zone;
	}

	if (acceptableSurfaces&LOCOMOTORSURFACE_AIR) return 1; // air is all zone 1.

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground, water & cliff, so all is zone 1.
		return 1; 
	}
	if (m_numZones<2) {
		return m_firstZone; // if we only got 1 zone, it's all the same zone.
	}
	DEBUG_ASSERTCRASH(zone >=m_firstZone && zone < m_firstZone+m_numZones, ("Invalid range."));
	if (zone<m_firstZone || zone >= m_firstZone+m_numZones) {
		return m_firstZone;
	}
	zone -= m_firstZone;
	if (crusher) {
		zone = m_crusherZones[zone];
		DEBUG_ASSERTCRASH(zone >=m_firstZone && zone < m_firstZone+m_numZones, ("Invalid range."));
		zone -= m_firstZone;
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		zone = m_groundCliffZones[zone];
		DEBUG_ASSERTCRASH(zone >=m_firstZone && zone < m_firstZone+m_numZones, ("Invalid range."));
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & water, so use the ground water combiner.
		zone = m_groundWaterZones[zone];
		DEBUG_ASSERTCRASH(zone >=m_firstZone && zone < m_firstZone+m_numZones, ("Invalid range."));
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_RUBBLE)) {
		// Locomotors can go on ground & rubble, so use the ground rubble combiner.
		zone = m_groundRubbleZones[zone];
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_CLIFF) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		DEBUG_CRASH(("Cliff water only locomotor sets not supported yet.")); 
	}

	return zone+m_firstZone;
}


/* Allocate zone equivalency arrays large enough to hold m_maxZone entries.  If the arrays are already
large enough, just return. */
void ZoneBlock::allocateZones(void) 
{
	if (m_zonesAllocated>m_numZones && m_groundCliffZones!=NULL) {
		return;
	}
	freeZones();

	if (m_numZones==1) {
		return; // we don't need any zone equivalency tables.
	}
	
	if (m_zonesAllocated == 0) {
		m_zonesAllocated = 4;
	}
	while (m_zonesAllocated <= m_numZones) {
		m_zonesAllocated *= 2;
	}
	// pool[]ify
	m_groundCliffZones = MSGNEW("PathfindZoneInfo") zoneStorageType [m_zonesAllocated];
	m_groundWaterZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_groundRubbleZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_crusherZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
}


/* A damaged save is refused here rather than read past the end of a table: getEffectiveZone takes
	 an entry below m_numZones back down by m_firstZone and indexes the next table with it. */
void ZoneBlock::xfer( Xfer *xfer )
{
	xfer->xferICoord2D( &m_cellOrigin );
	xfer->xferUnsignedShort( &m_firstZone );
	xfer->xferUnsignedShort( &m_numZones );
	xfer->xferBool( &m_interactsWithBridge );
	xfer->xferBool( &m_markedPassable );
	UnsignedShort allocated = m_zonesAllocated;
	Bool tables = m_groundCliffZones != NULL;
	xfer->xferUnsignedShort( &allocated );
	xfer->xferBool( &tables );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if ((m_numZones >= 2 && (!tables || allocated <= m_numZones)) || (tables && allocated == 0))
			throw SC_INVALID_DATA;
		freeZones();
		m_zonesAllocated = allocated;
		if (tables)
		{
			m_groundCliffZones = MSGNEW("PathfindZoneInfo") zoneStorageType[allocated];
			m_groundWaterZones = MSGNEW("PathfindZoneInfo") zoneStorageType[allocated];
			m_groundRubbleZones = MSGNEW("PathfindZoneInfo") zoneStorageType[allocated];
			m_crusherZones = MSGNEW("PathfindZoneInfo") zoneStorageType[allocated];
		}
	}
	if (!tables)
		return;
	zoneStorageType *t[4] = { m_groundCliffZones, m_groundWaterZones, m_groundRubbleZones, m_crusherZones };
	for (Int k = 0; k < 4; ++k)
	{
		xfer->xferUser( t[k], allocated * sizeof(zoneStorageType) );
		if (xfer->getXferMode() == XFER_LOAD && m_numZones >= 2)
			for (Int i = 0; i < m_numZones; ++i)
				if (t[k][i] < m_firstZone || t[k][i] >= m_firstZone + m_numZones)
					throw SC_INVALID_DATA;
	}
}

//------------------------  PathfindZoneManager  -------------------------------
PathfindZoneManager::PathfindZoneManager() : m_maxZone(0),
m_nextFrameToCalculateZones(0),
m_loadedNextFrameToCalculateZones(0),
m_nextFrameFromSave(FALSE),
m_loadedNumChanged(0),
m_groundCliffZones(NULL), 
m_groundWaterZones(NULL), 
m_groundRubbleZones(NULL), 
m_terrainZones(NULL), 
m_crusherZones(NULL), 
m_hierarchicalZones(NULL), 
m_blockOfZoneBlocks(NULL),
m_zoneBlocks(NULL),
m_zonesAllocated(0)
{
	m_zoneBlockExtent.x = 0;
	m_zoneBlockExtent.y = 0;
	m_build.phase = BUILD_IDLE;
	m_build.slot = 1;
	m_build.map = NULL;
	m_build.layers = NULL;
	m_build.zonesAllocated = 0;
	m_build.groundCliffZones = NULL;
	m_build.groundWaterZones = NULL;
	m_build.groundRubbleZones = NULL;
	m_build.terrainZones = NULL;
	m_build.crusherZones = NULL;
	m_build.hierarchicalZones = NULL;
	m_build.blockOfZoneBlocks = NULL;
	m_build.zoneBlocks = NULL;
	m_build.numChanged = 0;
}

PathfindZoneManager::~PathfindZoneManager()
{
	freeZones();
	freeBuildZones();
	freeBlocks();
}

void PathfindZoneManager::freeZones() 
{
	if (m_groundCliffZones) {
		delete [] m_groundCliffZones;
		m_groundCliffZones = NULL;
	}
	if (m_groundWaterZones) {
		delete [] m_groundWaterZones;
		m_groundWaterZones = NULL;
	}
	if (m_groundRubbleZones) {
		delete [] m_groundRubbleZones;
		m_groundRubbleZones = NULL;
	}
	if (m_terrainZones) {
		delete [] m_terrainZones;
		m_terrainZones = NULL;
	}
	if (m_crusherZones) {
		delete [] m_crusherZones;
		m_crusherZones = NULL;
	}
	if (m_hierarchicalZones) {
		delete [] m_hierarchicalZones;
		m_hierarchicalZones = NULL;
	}
	m_zonesAllocated = 0;
}

void PathfindZoneManager::freeBuildZones()
{
	Rebuild &b = m_build;
	delete [] b.groundCliffZones;
	delete [] b.groundWaterZones;
	delete [] b.groundRubbleZones;
	delete [] b.terrainZones;
	delete [] b.crusherZones;
	delete [] b.hierarchicalZones;
	b.groundCliffZones = b.groundWaterZones = b.groundRubbleZones = NULL;
	b.terrainZones = b.crusherZones = b.hierarchicalZones = NULL;
	b.zonesAllocated = 0;
}

void PathfindZoneManager::freeBlocks()
{
	m_build.phase = BUILD_IDLE;		// the pass in progress writes into the blocks going away
	if (m_blockOfZoneBlocks) {
		delete [] m_blockOfZoneBlocks;
		m_blockOfZoneBlocks = NULL;
	}
	if (m_zoneBlocks) {
		delete [] m_zoneBlocks;
		m_zoneBlocks = NULL;
	}
	delete [] m_build.blockOfZoneBlocks;
	m_build.blockOfZoneBlocks = NULL;
	delete [] m_build.zoneBlocks;
	m_build.zoneBlocks = NULL;
	m_zoneBlockExtent.x = 0;
	m_zoneBlockExtent.y = 0;
}

/* Allocate the pass's zone equivalency arrays large enough to hold its maxZone entries.  If the
arrays are already large enough, just return. */
void PathfindZoneManager::allocateBuildZones(void)
{
	Rebuild &b = m_build;
	if (b.zonesAllocated>b.maxZone && b.groundCliffZones!=NULL) {
		return;
	}
	freeBuildZones();

	b.zonesAllocated = INITIAL_ZONES;
	while (b.zonesAllocated <= b.maxZone) {
		b.zonesAllocated *= 2;
	}
	DEBUG_LOG(("Allocating zone tables of size %d\n", b.zonesAllocated));
	// pool[]ify
	b.groundCliffZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
	b.groundWaterZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
	b.groundRubbleZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
	b.terrainZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
	b.crusherZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
	b.hierarchicalZones = MSGNEW("PathfindZoneInfo") zoneStorageType[b.zonesAllocated];
}

/* Allocate zone blocks for hierarchical pathfinding, twice: the set in use and the set a zone pass
	 builds into. */
void PathfindZoneManager::allocateBlocks(const IRegion2D &globalBounds)
{
	freeBlocks();

	m_zoneBlockExtent.x = (globalBounds.hi.x-globalBounds.lo.x+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;
	m_zoneBlockExtent.y = (globalBounds.hi.y-globalBounds.lo.y+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;

	m_blockOfZoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlock[(m_zoneBlockExtent.x)*(m_zoneBlockExtent.y)];
	m_zoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlockP[m_zoneBlockExtent.x];
	m_build.blockOfZoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlock[(m_zoneBlockExtent.x)*(m_zoneBlockExtent.y)];
	m_build.zoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlockP[m_zoneBlockExtent.x];
	Int i;
	for (i=0; i<m_zoneBlockExtent.x; i++) {
		m_zoneBlocks[i] = &m_blockOfZoneBlocks[i*(m_zoneBlockExtent.y)];
		m_build.zoneBlocks[i] = &m_build.blockOfZoneBlocks[i*(m_zoneBlockExtent.y)];
	}
}

void PathfindZoneManager::reset(void)  ///< Called when the map is reset.
{
	m_nextFrameFromSave = FALSE;
	freeZones();
	freeBuildZones();
	freeBlocks();
}


void PathfindZoneManager::markZonesDirty( Bool insert )  ///< Called when the zones need to be recalculated.
{

	if (TheGameLogic->getFrame()<2) {
		m_nextFrameToCalculateZones = 2;
		return;
	}
//  if ( insert )
//  	m_nextFrameToCalculateZones = TheGameLogic->getFrame();
//  else
    m_nextFrameToCalculateZones = MIN( m_nextFrameToCalculateZones, TheGameLogic->getFrame() + ZONE_UPDATE_FREQUENCY );
} 

/**
 * Calculate zones.  A zone is an area of the same terrain - clear, water or cliff.
 * The utility of zones is that if current location and destiontion are in the same zone, 
 * you can successfully pathfind.
 * If you are a multiple terrain vehicle, like amphibious transport, the lookup is a little more
 * complicated.
 *
 * The whole pass at once, the way a map is set up and reclassified.
 */
void PathfindZoneManager::calculateZones( PathfindCell **map, PathfindLayer layers[], const IRegion2D &globalBounds )
{
	beginRebuild( map, layers, globalBounds );
	stepRebuild( 0x7fffffff );
}

/* The full pass used to run in one frame, and on an 832x832 map that frame took 11-13 ms every time
	 the structures had changed, at most every ten seconds (ZONE_UPDATE_FREQUENCY).  It is the same
	 pass now, in the same order, cut into pieces of whole columns, about cellBudget cells of work a
	 call.  It writes the cells' other zone slot and its own tables and zone blocks, so every query
	 until the last piece reads the zones from before it began, and the last piece swaps the two
	 sets in one go.  The budget counts cells, so every machine swaps on the same frame. */
void PathfindZoneManager::beginRebuild( PathfindCell **map, PathfindLayer layers[], const IRegion2D &globalBounds )
{
	Rebuild &b = m_build;
	b.phase = BUILD_RAW;
	b.slot = 1 - PathfindCell::s_zoneSlot;
	b.map = map;
	b.layers = layers;
	b.bounds = globalBounds;
	b.xCount = (globalBounds.hi.x-globalBounds.lo.x+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;
	b.yCount = (globalBounds.hi.y-globalBounds.lo.y+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;
	b.cursor = 0;
	b.maxZone = 1;	// we start using zone 0 as a flag.
	b.numChanged = 0;
	b.frames = 0;
	b.ticks = 0;
	b.worstTicks = 0;
	/* One entry per id a zone can have: EA's 24000 sat on the stack with the overflow check commented
		 out, so a map past it wrote over the frame.  A raw zone is a run of one terrain type inside a
		 ZONE_BLOCK_SIZE block, so the count grows with the blocks; the layers take up to LAYER_LAST+1
		 more after the collapse. */
	static_assert( MAX_RAW_ZONES == 1 << ( 8 * sizeof( zoneStorageType ) ), "one entry per zone id" );
	b.equivalency.resize( MAX_RAW_ZONES );
	b.collapsed.resize( MAX_RAW_ZONES );
	for (Int i=0; i<MAX_RAW_ZONES; i++) {
		b.equivalency[i] = (zoneStorageType)i;
	}
	// a structure that changes from here on asks for another pass after this one
	m_nextFrameToCalculateZones = 0xffffffff;
}

static IRegion2D zoneBlockBounds( const IRegion2D &globalBounds, Int xBlock, Int yBlock )
{
	IRegion2D bounds;
	bounds.lo.x = globalBounds.lo.x + xBlock*PathfindZoneManager::ZONE_BLOCK_SIZE;
	bounds.lo.y = globalBounds.lo.y + yBlock*PathfindZoneManager::ZONE_BLOCK_SIZE;
	bounds.hi.x = bounds.lo.x + PathfindZoneManager::ZONE_BLOCK_SIZE - 1; // bounds are inclusive.
	bounds.hi.y = bounds.lo.y + PathfindZoneManager::ZONE_BLOCK_SIZE - 1; // bounds are inclusive.
	if (bounds.hi.x > globalBounds.hi.x) {
		bounds.hi.x = globalBounds.hi.x;
	}
	if (bounds.hi.y > globalBounds.hi.y) {
		bounds.hi.y = globalBounds.hi.y;
	}
	return bounds;
}

/* Raw zones for one column of zone blocks: runs of one terrain type inside each block.  A map that
	 runs out of zone ids stops here, the same way on every machine, rather than pathing on wrapped
	 zone numbers.

	 The raw pass only merges cells of one block, so once a block is done its sets never change
	 again.  Each block's ids are taken back right there: its sets are numbered first, first+1, ...
	 in the order of their smallest raw id, the cells rewritten to them, and the ids after them
	 handed out again to the next block.  That is the numbering collapseRawZones gave the whole map
	 (blocks own ascending ranges, a set's root is its smallest id), so it collapses to the same
	 zones; the cap now counts real zones, not raw runs, and a 1999x1999 map that needed about 74000
	 raw ids fits. */
Int PathfindZoneManager::rawZonesForBlockColumn( Int xBlock )
{
	Rebuild &b = m_build;
	const Int s = b.slot;
	PathfindCell **map = b.map;
	zoneStorageType *zoneEquivalency = &b.equivalency[0];
	Int *compact = &b.collapsed[0];	// scratch: collapseRawZones writes it over before it is read
	const UnsignedInt lastRawZone = MAX_RAW_ZONES - 1 - (LAYER_LAST + 1);
	Int cells = 0;
	for (Int yBlock=0; yBlock<b.yCount; yBlock++) {
		const IRegion2D bounds = zoneBlockBounds( b.bounds, xBlock, yBlock );
		ZoneBlock &block = b.zoneBlocks[xBlock][yBlock];
		block.setInteractsWithBridge(false);
		const UnsignedInt firstZone = b.maxZone;
		for( Int j=bounds.lo.y; j<=bounds.hi.y; j++ )	{
			for( Int i=bounds.lo.x; i<=bounds.hi.x; i++ )	{
				PathfindCell *cell = &map[i][j];
				cell->setZoneIn(s, 0);

				if (i>bounds.lo.x) {
					if (map[i][j].getType() == map[i-1][j].getType()) {
						applyZone(map[i][j], map[i-1][j], zoneEquivalency, b.maxZone, s);
					}
				}
				if (j>bounds.lo.y) {
					if (map[i][j].getType() == map[i][j-1].getType()) {
						applyZone(map[i][j], map[i][j-1], zoneEquivalency, b.maxZone, s);
					}
				}
				if (cell->getZoneIn(s)==0) {
					if (b.maxZone > lastRawZone) {
						DEBUG_LOG(("calculateZones: out of pathfind zones at cell %d,%d of %d,%d\n", i, j, b.bounds.hi.x, b.bounds.hi.y));
						RELEASE_CRASH("Ran out of pathfind zones: the map has more separate patches of terrain than the pathfinder can number.");
					}
					cell->setZoneIn(s, (zoneStorageType)b.maxZone);
					b.maxZone++;
				}
				if (cell->getConnectLayer() > LAYER_GROUND) {
 					block.setInteractsWithBridge(true);
				}
			}
		}
		// take this block's merged ids back (see above); a root is below every id in its set
		UnsignedInt nextZone = firstZone;
		for (UnsignedInt z = firstZone; z < b.maxZone; ++z) {
			const Int root = pathfindZoneFind(zoneEquivalency, z);
			compact[z] = (root == (Int)z) ? (Int)nextZone++ : compact[root];
		}
		if (nextZone != b.maxZone) {
			for( Int j=bounds.lo.y; j<=bounds.hi.y; j++ )	{
				for( Int i=bounds.lo.x; i<=bounds.hi.x; i++ )	{
					map[i][j].setZoneIn(s, (zoneStorageType)compact[map[i][j].getZoneIn(s)]);
				}
			}
		}
		for (UnsignedInt z = firstZone; z < b.maxZone; ++z) {
			zoneEquivalency[z] = (zoneStorageType)z;
		}
		b.maxZone = nextZone;
		cells += (bounds.hi.x-bounds.lo.x+1) * (bounds.hi.y-bounds.lo.y+1);
	}
	return cells;
}

/* Collapse the raw zones into a 1,2,3... sequence, give each layer a zone of its own after them,
	 and lay out the tables the rest of the pass fills. */
void PathfindZoneManager::collapseRawZones( void )
{
	Rebuild &b = m_build;
	const Int totalZones = b.maxZone;
	zoneStorageType *zoneEquivalency = &b.equivalency[0];
	Int *collapsedZones = &b.collapsed[0];
	// The merges left a union-find forest; the collapse indexes the array directly.
	pathfindZoneFlatten(zoneEquivalency, totalZones);

	b.maxZone = 1;
	collapsedZones[0] = 0;
	for (Int i = 1; i < totalZones; ++i) {
		Int zone = zoneEquivalency[ i ];
		if (zone == i) {
			collapsedZones[ i ] = b.maxZone;
			++b.maxZone;
		} else {
			collapsedZones[ i ] = collapsedZones[zone];
		}
	}

	for (Int i = 0; i <= LAYER_LAST; ++i) {
		b.layerZone[i] = b.maxZone;
		b.maxZone++;
		PathfindLayer &layer = b.layers[i];
		if (!layer.isUnused() && !layer.isDestroyed()) {
			ICoord2D ends[2];
			layer.getStartCellIndex(&ends[0]);
			layer.getEndCellIndex(&ends[1]);
			for (Int e = 0; e < 2; ++e) {
				// Bridges can be off the playable grid, so don't crash. jba.
				const Int blockX = ends[e].x/ZONE_BLOCK_SIZE;
				const Int blockY = ends[e].y/ZONE_BLOCK_SIZE;
				if (blockX>=0 && blockX<m_zoneBlockExtent.x && blockY>=0 && blockY<m_zoneBlockExtent.y) {
					b.zoneBlocks[blockX][blockY].setInteractsWithBridge(true);
				}
			}
		}
	}

	allocateBuildZones();
	for (UnsignedInt i = 0; i < b.zonesAllocated; ++i) {
		b.groundCliffZones[i] = b.groundWaterZones[i] = b.groundRubbleZones[i] = b.terrainZones[i] =
			b.crusherZones[i] = b.hierarchicalZones[i] = (zoneStorageType)i;
	}
	b.phase = BUILD_COLLAPSE;
	b.cursor = b.bounds.lo.x;
}

/* Join the zones across the block edges, column by column: same terrain into the hierarchical
	 table, and each pair a locomotor can cross into its own.  A cell holding zone 0 changed after the
	 pass read it and is left out of every pair. */
void PathfindZoneManager::hierarchyForColumn( Int i )
{
	Rebuild &b = m_build;
	const Int s = b.slot;
	PathfindCell **map = b.map;
	const IRegion2D &gb = b.bounds;
	const UnsignedInt maxZone = b.maxZone;
	for (Int j=gb.lo.y; j<=gb.hi.y; ++j)
	{
		PathfindCell &r_thisCell = map[i][j];
		const zoneStorageType zone = r_thisCell.getZoneIn(s);
		if (zone == UNINITIALIZED_ZONE)
			continue;

		if ( (r_thisCell.getConnectLayer() > LAYER_GROUND) &&
			(r_thisCell.getType() == PathfindCell::CELL_CLEAR) )
		{
			resolveZones(zone, b.layerZone[r_thisCell.getConnectLayer()], b.hierarchicalZones, maxZone);
		}

		const zoneStorageType leftZone = i > gb.lo.x ? map[i-1][j].getZoneIn(s) : zone;
		if ( leftZone != UNINITIALIZED_ZONE && zone != leftZone )
		{
			const PathfindCell &r_leftCell = map[i-1][j];

			if (r_thisCell.getType() == r_leftCell.getType())
				applyZone(r_thisCell, r_leftCell, b.hierarchicalZones, maxZone, s);//if this is true, skip all the ones below
			else
			{
				Bool notTerrainOrCrusher = TRUE; // if this is false, skip the if-else-ladder below

				if (terrain(r_thisCell, r_leftCell))
				{
					applyZone(r_thisCell, r_leftCell, b.terrainZones, maxZone, s);
					notTerrainOrCrusher = FALSE;
				}

				if (crusherGround(r_thisCell, r_leftCell))
				{
					applyZone(r_thisCell, r_leftCell, b.crusherZones, maxZone, s);
					notTerrainOrCrusher = FALSE;
				}

				if ( notTerrainOrCrusher )
				{
					if (waterGround(r_thisCell, r_leftCell))
						applyZone(r_thisCell, r_leftCell, b.groundWaterZones, maxZone, s);
					else if (groundRubble(r_thisCell, r_leftCell))
						applyZone(r_thisCell, r_leftCell, b.groundRubbleZones, maxZone, s);
					else if (groundCliff(r_thisCell, r_leftCell))
						applyZone(r_thisCell, r_leftCell, b.groundCliffZones, maxZone, s);
				}
			}
		}

		const zoneStorageType topZone = j > gb.lo.y ? map[i][j-1].getZoneIn(s) : zone;
		if ( topZone != UNINITIALIZED_ZONE && zone != topZone )
		{
			const PathfindCell &r_topCell = map[i][j-1];

			if (r_thisCell.getType() == r_topCell.getType())
				applyZone(r_thisCell, r_topCell, b.hierarchicalZones, maxZone, s);
			else
			{
				// EA's ladder for this side does not skip the three below after terrain or crusher
				if (terrain(r_thisCell, r_topCell))
					applyZone(r_thisCell, r_topCell, b.terrainZones, maxZone, s);

				if (crusherGround(r_thisCell, r_topCell))
					applyZone(r_thisCell, r_topCell, b.crusherZones, maxZone, s);

				if (waterGround(r_thisCell,r_topCell))
					applyZone(r_thisCell, r_topCell, b.groundWaterZones, maxZone, s);
				else if (groundRubble(r_thisCell, r_topCell))
					applyZone(r_thisCell, r_topCell, b.groundRubbleZones, maxZone, s);
				else if (groundCliff(r_thisCell,r_topCell))
					applyZone(r_thisCell, r_topCell, b.groundCliffZones, maxZone, s);
			}
		}
	}
}

/* Flatten the tables, then put the new zones in place of the old all at once. */
void PathfindZoneManager::finishRebuild( void )
{
	Rebuild &b = m_build;
	Int i;
	//FLATTEN HIERARCHICAL ZONES
	for (i = 1; i < (Int)b.maxZone; ++i) {
		Int zone = b.hierarchicalZones[i];
		b.hierarchicalZones[i] = b.hierarchicalZones[ zone ];
	}
	// Same again for the arrays the hierarchy pass merged into: flattenZones wants them flat on entry.
	pathfindZoneFlatten(b.groundCliffZones, b.maxZone);
	pathfindZoneFlatten(b.groundWaterZones, b.maxZone);
	pathfindZoneFlatten(b.groundRubbleZones, b.maxZone);
	pathfindZoneFlatten(b.terrainZones, b.maxZone);
	pathfindZoneFlatten(b.crusherZones, b.maxZone);
	flattenZones(b.groundCliffZones, b.hierarchicalZones, b.maxZone);
	flattenZones(b.groundWaterZones, b.hierarchicalZones, b.maxZone);
	flattenZones(b.groundRubbleZones, b.hierarchicalZones, b.maxZone);
	flattenZones(b.terrainZones, b.hierarchicalZones, b.maxZone);
	flattenZones(b.crusherZones, b.hierarchicalZones, b.maxZone);

	// The passable marks belong to the last search, not to the zones, and carry over as they always did.
	Int x, y;
	for (x = 0; x < m_zoneBlockExtent.x; x++) {
		for (y = 0; y < m_zoneBlockExtent.y; y++) {
			b.zoneBlocks[x][y].setPassable(m_zoneBlocks[x][y].isPassable());
		}
	}
	std::swap(m_blockOfZoneBlocks, b.blockOfZoneBlocks);
	std::swap(m_zoneBlocks, b.zoneBlocks);
	std::swap(m_maxZone, b.maxZone);
	std::swap(m_zonesAllocated, b.zonesAllocated);
	std::swap(m_groundCliffZones, b.groundCliffZones);
	std::swap(m_groundWaterZones, b.groundWaterZones);
	std::swap(m_groundRubbleZones, b.groundRubbleZones);
	std::swap(m_terrainZones, b.terrainZones);
	std::swap(m_crusherZones, b.crusherZones);
	std::swap(m_hierarchicalZones, b.hierarchicalZones);
	PathfindCell::s_zoneSlot = b.slot;
	for (i = 0; i <= LAYER_LAST; ++i) {
		b.layers[i].setZone(b.layerZone[i]);
		b.layers[i].applyZone();
	}
	b.phase = BUILD_IDLE;

	// the structures that changed while the pass ran get what a change gets between passes
	for (i = 0; i < b.numChanged; ++i) {
		updateZonesForModify(b.map, b.layers, b.changed[i], b.bounds);
	}

#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI == AI_DEBUG_ZONES)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
		RGBColor color;
		memset(&color, 0, sizeof(Color));
		addIcon(NULL, 0, 0, color);
		PathfindCell **map = b.map;
		Int j;
		for( j=0; j<b.bounds.hi.y; j++ )	{
			for( i=0; i<b.bounds.hi.x; i++ )	{
				Int zone = map[i][j].getZone();
				zone = m_hierarchicalZones[zone];

				color.blue = (zone%3) * 0.5f;
				zone = zone/3;
				color.green = (zone%3) * 0.5f;
				zone = zone/3;
				color.red = (zone%3) * 0.5;
				Coord3D pos;
				pos.x = ((Real)i + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.y = ((Real)j + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, map[i][j].getLayer() ) + 0.5f;
				addIcon(&pos, PATHFIND_CELL_SIZE_F*0.8f, 500, color);
			}
		}
	}
#endif
}

Bool PathfindZoneManager::stepRebuild( Int cellBudget )
{
	Rebuild &b = m_build;
	if (b.phase == BUILD_IDLE) {
		return TRUE;
	}
	PathProfileInner pfProfile( PF_ZONES );
	const Int64 start = Clock_Ticks();
	const IRegion2D &gb = b.bounds;
	const Int height = gb.hi.y - gb.lo.y + 1;
	Int spent = 0;
	Bool swapped = FALSE;
	while (!swapped && spent < cellBudget)
	{
		switch (b.phase)
		{
			case BUILD_RAW:
				spent += rawZonesForBlockColumn( b.cursor );
				if (++b.cursor == b.xCount) {
					collapseRawZones();
				}
				break;

			case BUILD_COLLAPSE:
			{
				// Map the cells' raw zones to the collapsed ones, each cell on its own and down a column,
				// the way the cells lie in memory: across a row every cell was a cache line of its own.
				PathfindCell *column = b.map[b.cursor];
				for (Int j=gb.lo.y; j<=gb.hi.y; ++j) {
					column[j].setZoneIn(b.slot, (zoneStorageType)b.collapsed[column[j].getZoneIn(b.slot)]);
				}
				spent += height;
				if (++b.cursor > gb.hi.x) {
					b.phase = BUILD_BLOCKS;
					b.cursor = 0;
				}
				break;
			}

			case BUILD_BLOCKS:
			{
				for (Int yBlock=0; yBlock<b.yCount; yBlock++) {
					b.zoneBlocks[b.cursor][yBlock].blockCalculateZones(b.map, b.layers, zoneBlockBounds(gb, b.cursor, yBlock), b.slot);
				}
				const IRegion2D columnBounds = zoneBlockBounds(gb, b.cursor, 0);
				spent += (columnBounds.hi.x - columnBounds.lo.x + 1) * height;
				if (++b.cursor == b.xCount) {
					b.phase = BUILD_HIERARCHY;
					b.cursor = gb.lo.x;
				}
				break;
			}

			case BUILD_HIERARCHY:
				hierarchyForColumn( b.cursor );
				spent += height;
				if (++b.cursor > gb.hi.x) {
					finishRebuild();
					swapped = TRUE;
				}
				break;

			default:
				b.phase = BUILD_IDLE;
				return TRUE;
		}
	}

	const Int64 took = Clock_Ticks() - start;
	b.frames++;
	b.ticks += took;
	if (took > b.worstTicks) {
		b.worstTicks = took;
	}
	if (swapped) {
		const Real SLOW_ZONES_MS = 10.0f;
		const Real ticksPerMS = (Real)Clock_Ticks_Per_Second() / 1000.0f;
		const Real totalMS = (Real)b.ticks / ticksPerMS;
		if (totalMS > SLOW_ZONES_MS) {
			DEBUG_LOG(("SLOW ZONES frame %d: %.1fms over %d frames, the longest %.1fms | %d zones, %d allocated\n",
								 TheGameLogic ? (Int)TheGameLogic->getFrame() : 0, totalMS, b.frames,
								 (Real)b.worstTicks / ticksPerMS, (Int)m_maxZone, (Int)m_zonesAllocated));
		}
	}
	return swapped;
}

/* One zone table: count entries, each an index into a table of the same length. */
static void xferZoneTable( Xfer *xfer, zoneStorageType *&table, UnsignedInt count )
{
	if (xfer->getXferMode() == XFER_LOAD)
	{
		delete [] table;
		table = MSGNEW("PathfindZoneInfo") zoneStorageType[count];
	}
	xfer->xferUser( table, count * sizeof(zoneStorageType) );
	if (xfer->getXferMode() == XFER_LOAD)
		for (UnsignedInt i = 0; i < count; ++i)
			if (table[i] >= count)
				throw SC_INVALID_DATA;
}

/* The cells' zones in one slot, ground only (the layers keep theirs, PathfindLayer::xferZones), down
	 the columns as they lie in memory. */
static void xferCellZones( Xfer *xfer, PathfindCell **map, const IRegion2D &bounds, Int slot )
{
	const Int height = bounds.hi.y - bounds.lo.y + 1;
	std::vector<zoneStorageType> zones( (size_t)( bounds.hi.x - bounds.lo.x + 1 ) * height );
	size_t n = 0;
	if (xfer->getXferMode() == XFER_SAVE)
		for (Int i = bounds.lo.x; i <= bounds.hi.x; ++i)
			for (Int j = bounds.lo.y; j <= bounds.hi.y; ++j)
				zones[n++] = map[i][j].getZoneIn(slot);
	xfer->xferUser( &zones[0], (Int)( zones.size() * sizeof(zoneStorageType) ) );
	if (xfer->getXferMode() == XFER_LOAD)
		for (Int i = bounds.lo.x; i <= bounds.hi.x; ++i)
			for (Int j = bounds.lo.y; j <= bounds.hi.y; ++j)
				map[i][j].setZoneIn(slot, zones[n++]);
}

void PathfindZoneManager::xfer( Xfer *xfer, PathfindCell **map, PathfindLayer layers[], const IRegion2D &bounds )
{
	const Bool load = xfer->getXferMode() == XFER_LOAD;

	ICoord2D extent = m_zoneBlockExtent;
	xfer->xferICoord2D( &extent );
	if (map == NULL || extent.x != m_zoneBlockExtent.x || extent.y != m_zoneBlockExtent.y)
		throw SC_INVALID_DATA;

	xfer->xferUnsignedInt( &m_nextFrameToCalculateZones );
	if (load)
	{
		m_loadedNextFrameToCalculateZones = m_nextFrameToCalculateZones;
		m_nextFrameFromSave = TRUE;
	}
	Int slot = PathfindCell::s_zoneSlot;
	xfer->xferInt( &slot );
	if (slot != 0 && slot != 1)
		throw SC_INVALID_DATA;
	PathfindCell::s_zoneSlot = slot;

	// the zones in use
	xfer->xferUnsignedInt( &m_maxZone );
	UnsignedInt allocated = m_zonesAllocated;
	xfer->xferUnsignedInt( &allocated );
	if (load)
	{
		if (allocated > MAX_RAW_ZONES || m_maxZone >= allocated)
			throw SC_INVALID_DATA;
		m_zonesAllocated = allocated;
	}
	xferZoneTable( xfer, m_groundCliffZones, allocated );
	xferZoneTable( xfer, m_groundWaterZones, allocated );
	xferZoneTable( xfer, m_groundRubbleZones, allocated );
	xferZoneTable( xfer, m_terrainZones, allocated );
	xferZoneTable( xfer, m_crusherZones, allocated );
	xferZoneTable( xfer, m_hierarchicalZones, allocated );
	Int x, y;
	for (x = 0; x < m_zoneBlockExtent.x; ++x)
		for (y = 0; y < m_zoneBlockExtent.y; ++y)
			m_zoneBlocks[x][y].xfer( xfer );
	xferCellZones( xfer, map, bounds, slot );
	for (Int i = 0; i <= LAYER_LAST; ++i)
		layers[i].xferZones( xfer );

	// the pass in progress, if one is: it carries on from the column it had reached
	Rebuild &b = m_build;
	Int phase = b.phase;
	xfer->xferInt( &phase );
	if (phase < BUILD_IDLE || phase > BUILD_HIERARCHY)
		throw SC_INVALID_DATA;
	if (load)
		b.phase = (BuildPhase)phase;
	if (phase == BUILD_IDLE)
		return;

	if (load)
	{
		b.slot = 1 - slot;
		b.map = map;
		b.layers = layers;
		b.bounds = bounds;
		b.xCount = m_zoneBlockExtent.x;
		b.yCount = m_zoneBlockExtent.y;
		b.frames = 0;
		b.ticks = 0;
		b.worstTicks = 0;
	}
	xfer->xferInt( &b.cursor );
	xfer->xferUnsignedInt( &b.maxZone );
	for (Int i = 0; i <= LAYER_LAST; ++i)
		xfer->xferInt( &b.layerZone[i] );
	xfer->xferInt( &b.numChanged );
	if (load)
	{
		const Bool byBlock = phase == BUILD_RAW || phase == BUILD_BLOCKS;
		const Int lo = byBlock ? 0 : bounds.lo.x;
		const Int hi = byBlock ? b.xCount - 1 : bounds.hi.x;
		if (b.cursor < lo || b.cursor > hi || b.maxZone > MAX_RAW_ZONES ||
				b.numChanged < 0 || b.numChanged > Rebuild::MAX_CHANGED)
			throw SC_INVALID_DATA;
		m_loadedNumChanged = b.numChanged;
	}
	for (Int i = 0; i < b.numChanged; ++i)
	{
		xfer->xferInt( &b.changed[i].lo.x );
		xfer->xferInt( &b.changed[i].lo.y );
		xfer->xferInt( &b.changed[i].hi.x );
		xfer->xferInt( &b.changed[i].hi.y );
	}
	xferCellZones( xfer, map, bounds, 1 - slot );
	for (x = 0; x < m_zoneBlockExtent.x; ++x)
		for (y = 0; y < m_zoneBlockExtent.y; ++y)
			b.zoneBlocks[x][y].xfer( xfer );

	if (load)
	{
		b.equivalency.resize( MAX_RAW_ZONES );
		b.collapsed.resize( MAX_RAW_ZONES );
	}
	if (phase == BUILD_RAW)
	{
		// the merges so far; the ids past maxZone are still their own, as beginRebuild left them
		if (load)
			for (Int i = 0; i < MAX_RAW_ZONES; ++i)
				b.equivalency[i] = (zoneStorageType)i;
		if (b.maxZone > 0)
			xfer->xferUser( &b.equivalency[0], (Int)( b.maxZone * sizeof(zoneStorageType) ) );
	}
	else
	{
		if (phase == BUILD_COLLAPSE)
			xfer->xferUser( &b.collapsed[0], (Int)( MAX_RAW_ZONES * sizeof(Int) ) );
		UnsignedInt buildAllocated = b.zonesAllocated;
		xfer->xferUnsignedInt( &buildAllocated );
		if (load)
		{
			if (buildAllocated > MAX_RAW_ZONES || b.maxZone >= buildAllocated)
				throw SC_INVALID_DATA;
			b.zonesAllocated = buildAllocated;
		}
		xferZoneTable( xfer, b.groundCliffZones, buildAllocated );
		xferZoneTable( xfer, b.groundWaterZones, buildAllocated );
		xferZoneTable( xfer, b.groundRubbleZones, buildAllocated );
		xferZoneTable( xfer, b.terrainZones, buildAllocated );
		xferZoneTable( xfer, b.crusherZones, buildAllocated );
		xferZoneTable( xfer, b.hierarchicalZones, buildAllocated );
	}
}

void PathfindZoneManager::loadPostProcess( void )
{
	if (!m_nextFrameFromSave)
		return;
	m_nextFrameFromSave = FALSE;
	m_nextFrameToCalculateZones = m_loadedNextFrameToCalculateZones;
	// a footprint an object's post-process touched joined the pass's list; the saved game had no such entry
	if (m_build.phase != BUILD_IDLE)
		m_build.numChanged = m_loadedNumChanged;
}



/**
 * Update zones where a structure has been added or removed.
 * This can be done by just updating the equivalency arrays, without rezoning the map..
 */
void PathfindZoneManager::updateZonesForModify(PathfindCell **map, PathfindLayer layers[], const IRegion2D &structureBounds, const IRegion2D &globalBounds )
{
	PathProfileInner pfProfile( PF_ZONEMOD );

	// a pass in progress may already have read these cells: it does this again over them at its swap
	if (m_build.phase != BUILD_IDLE) {
		Rebuild &b = m_build;
		if (b.numChanged < Rebuild::MAX_CHANGED) {
			b.changed[b.numChanged++] = structureBounds;
		} else {
			IRegion2D &all = b.changed[Rebuild::MAX_CHANGED-1];
			all.lo.x = MIN(all.lo.x, structureBounds.lo.x);
			all.lo.y = MIN(all.lo.y, structureBounds.lo.y);
			all.hi.x = MAX(all.hi.x, structureBounds.hi.x);
			all.hi.y = MAX(all.hi.y, structureBounds.hi.y);
		}
	}

#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING) 
	Int64 startTime64;
	double timeToUpdate=0.0f;
	Int64 endTime64,freq64;
	freq64 = Clock_Ticks_Per_Second();
	startTime64 = Clock_Ticks();
#endif
#endif
	IRegion2D bounds = structureBounds;
	bounds.hi.x++;
	bounds.hi.y++;
	if (bounds.hi.x > globalBounds.hi.x) {
		bounds.hi.x = globalBounds.hi.x;
	}
	if (bounds.hi.y > globalBounds.hi.y) {
		bounds.hi.y = globalBounds.hi.y;
	}

	Int xBlock, yBlock;
	for (xBlock = 0; xBlock<m_zoneBlockExtent.x; xBlock++) {
		for (yBlock=0; yBlock<m_zoneBlockExtent.y; yBlock++) {
			IRegion2D blockBounds;
			blockBounds.lo.x = globalBounds.lo.x + xBlock*ZONE_BLOCK_SIZE;
			blockBounds.lo.y = globalBounds.lo.y + yBlock*ZONE_BLOCK_SIZE;
			blockBounds.hi.x = blockBounds.lo.x + ZONE_BLOCK_SIZE - 1; // blockBounds are inclusive.
			blockBounds.hi.y = blockBounds.lo.y + ZONE_BLOCK_SIZE - 1; // blockBounds are inclusive.
			if (blockBounds.hi.x > bounds.hi.x) {
				blockBounds.hi.x = bounds.hi.x;
			}
			if (blockBounds.hi.y > bounds.hi.y) {
				blockBounds.hi.y = bounds.hi.y;
			}
			if (blockBounds.lo.x < bounds.lo.x) {
				blockBounds.lo.x = bounds.lo.x;
			}
			if (blockBounds.lo.y < bounds.lo.y) {
				blockBounds.lo.y = bounds.lo.y;
			}
			if (blockBounds.lo.x>blockBounds.hi.x || blockBounds.lo.y>blockBounds.hi.y) {
				continue;
			}
			m_zoneBlocks[xBlock][yBlock].setInteractsWithBridge(false);
			Int i, j;
			for( j=blockBounds.lo.y; j<=blockBounds.hi.y; j++ )	{
				for( i=blockBounds.lo.x; i<=blockBounds.hi.x; i++ )	{
					PathfindCell *cell = &map[i][j];
					if (cell->getZone()!=UNINITIALIZED_ZONE) continue;

					if (i>blockBounds.lo.x) {
						if (map[i][j].getType() == map[i-1][j].getType()) {
							cell->setZone(map[i-1][j].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
					}
					if (j>blockBounds.lo.y) {
						if (cell->getType() == map[i][j-1].getType()) {
							cell->setZone(map[i][j-1].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
						if (i<blockBounds.hi.x) {
							if (typesMatch(*cell, map[i+1][j-1]) &&
									typesMatch(*cell, map[i+1][j])) {
								cell->setZone(map[i+1][j-1].getZone());
								if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
							}
						}
					}
				}
			}
			for( j=blockBounds.hi.y; j>=blockBounds.lo.y; j-- )	{
				for( i=blockBounds.hi.x; i>=blockBounds.lo.x; i-- )	{
					PathfindCell *cell = &map[i][j];
					if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
					if (i<blockBounds.hi.x) {
						if (map[i][j].getType() == map[i+1][j].getType()) {
							cell->setZone(map[i+1][j].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
					}
					if (j<blockBounds.hi.y) {
						if (cell->getType() == map[i][j+1].getType()) {
							cell->setZone(map[i][j+1].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
						if (i<blockBounds.hi.x) {
							if (typesMatch(*cell, map[i+1][j+1]) &&
									typesMatch(*cell, map[i+1][j])) {
								cell->setZone(map[i+1][j+1].getZone());
								if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
							}
						}
					}
				}
			}
			//DEBUG_LOG(("Collapsed zones %d\n", m_maxZone));
 		}
	}
#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING) 
	endTime64 = Clock_Ticks();
	timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));
	//DEBUG_LOG(("Time to update zones %f, cells %d\n", timeToUpdate, (globalBounds.hi.x-globalBounds.lo.x)*(globalBounds.hi.y-globalBounds.lo.y)));
#endif
#endif
#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI==AI_DEBUG_ZONES) 
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
		RGBColor color;
		memset(&color, 0, sizeof(Color));
		addIcon(NULL, 0, 0, color);
		Int i, j;
		for( j=0; j<globalBounds.hi.y; j++ )	{
			for( i=0; i<globalBounds.hi.x; i++ )	{
				Int zone = map[i][j].getZone();
				//zone = m_terrainZones[zone];
				zone = m_hierarchicalZones[zone];

				color.blue = (zone%3) * 0.5f;
				zone = zone/3;
				color.green = (zone%3) * 0.5f;
				zone = zone/3;
				color.red = (zone%3) * 0.5;
				Coord3D pos;
				pos.x = ((Real)i + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.y = ((Real)j + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, map[i][j].getLayer() ) + 0.5f;
				addIcon(&pos, PATHFIND_CELL_SIZE_F*0.8f, 200, color);
			}
		}
	}
#endif

}










//
// Clear the passable flags.
//
void PathfindZoneManager::clearPassableFlags( ) 
{	Int blockX;
	Int blockY;
	for (blockX = 0; blockX<m_zoneBlockExtent.x; blockX++) {
		for (blockY = 0; blockY<m_zoneBlockExtent.y; blockY++) {
			m_zoneBlocks[blockX][blockY].setPassable(false);
		}
	}
}

//
// Set the passable flags.
//
void PathfindZoneManager::setAllPassable( ) 
{	Int blockX;
	Int blockY;
	for (blockX = 0; blockX<m_zoneBlockExtent.x; blockX++) {
		for (blockY = 0; blockY<m_zoneBlockExtent.y; blockY++) {
			m_zoneBlocks[blockX][blockY].setPassable(true);
		}
	}
}

//
// Set the passable flag for the block at this location.
//
void PathfindZoneManager::setPassable(Int cellX, Int cellY, Bool passable) 
{
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	if (blockX<0 || blockX>=m_zoneBlockExtent.x) {
		DEBUG_CRASH(("Invalid block."));
		return;
	}
	if (blockY<0 || blockY>=m_zoneBlockExtent.y) {
		DEBUG_CRASH(("Invalid block."));
		return;
	}
	m_zoneBlocks[blockX][blockY].setPassable(passable);
}

//
// Set the passable flag for the block at this location and the eight blocks around it.
//
void PathfindZoneManager::setPassableWithNeighbors(Int cellX, Int cellY)
{
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	Int i, j;
	for (i = blockX-1; i <= blockX+1; i++) {
		if (i<0 || i>=m_zoneBlockExtent.x) continue;
		for (j = blockY-1; j <= blockY+1; j++) {
			if (j<0 || j>=m_zoneBlockExtent.y) continue;
			m_zoneBlocks[i][j].setPassable(true);
		}
	}
}

//
// Get the passable flag for the block at this location.
//
Bool PathfindZoneManager::isPassable(Int cellX, Int cellY) const
{
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	if (blockX<0 || blockX>=m_zoneBlockExtent.x) {
		DEBUG_CRASH(("Invalid block."));
		return false;
	}
	if (blockY<0 || blockY>=m_zoneBlockExtent.y) {
		DEBUG_CRASH(("Invalid block."));
		return false;
	}
	return m_zoneBlocks[blockX][blockY].isPassable();
}

//
// Get the passable flag for the block at this location.
//
Bool PathfindZoneManager::clipIsPassable(Int cellX, Int cellY) const
{
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	if (blockX<0 || blockX>=m_zoneBlockExtent.x) {
		return false;
	}
	if (blockY<0 || blockY>=m_zoneBlockExtent.y) {
		return false;
	}
	return m_zoneBlocks[blockX][blockY].isPassable();
}

//
// Set the bridge flag for the block at this location.
//
Bool PathfindZoneManager::interactsWithBridge(Int cellX, Int cellY) const
{
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	if (blockX<0 || blockX>=m_zoneBlockExtent.x) {
		DEBUG_CRASH(("Invalid block."));
		return false;
	}
	if (blockY<0 || blockY>=m_zoneBlockExtent.y) {
		DEBUG_CRASH(("Invalid block."));
		return false;
	}
	return m_zoneBlocks[blockX][blockY].getInteractsWithBridge();
}


//
// Return the zone at this location.
//
zoneStorageType PathfindZoneManager::getBlockZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher,Int cellX, Int cellY, PathfindCell **map) const
{
	PathfindCell *cell = &(map[cellX][cellY]); 
	Int blockX = cellX/ZONE_BLOCK_SIZE;
	Int blockY = cellY/ZONE_BLOCK_SIZE;

	if (blockX<0 || blockX>=m_zoneBlockExtent.x) {
		DEBUG_CRASH(("Invalid block."));
		return 0;
	}
	if (blockY<0 || blockY>=m_zoneBlockExtent.y) {
		DEBUG_CRASH(("Invalid block."));
		return 0;
	}
	zoneStorageType zone =  m_zoneBlocks[blockX][blockY].getEffectiveZone(acceptableSurfaces, crusher, cell->getZone());
	if (zone >= m_maxZone) {
		DEBUG_CRASH(("Invalid zone."));
		return UNINITIALIZED_ZONE;
	}
	return zone;
}

//
// Return the zone at this location.
//
zoneStorageType PathfindZoneManager::getEffectiveTerrainZone(zoneStorageType zone) const
{
	return m_hierarchicalZones[m_terrainZones[zone]];
}

//
// Return the zone at this location.
//
zoneStorageType PathfindZoneManager::getEffectiveZone( LocomotorSurfaceTypeMask acceptableSurfaces, 
																										Bool crusher, zoneStorageType zone) const
{
	//DEBUG_ASSERTCRASH(zone, ("Zone not set"));
	if (zone>m_maxZone) {
		DEBUG_CRASH(("Invalid zone"));
		return (0);
	}
	if (zone>m_maxZone) {
		DEBUG_CRASH(("Invalid zone"));
		return (0);
	}
	if (acceptableSurfaces&LOCOMOTORSURFACE_AIR) return 1; // air is all zone 1.

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground, water & cliff, so all is zone 1.
		return 1; 
	}

	if (crusher) {
		zone = m_crusherZones[zone];
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		zone = m_groundCliffZones[zone];
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & water, so use the ground water combiner.
		zone = m_groundWaterZones[zone];
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_RUBBLE)) {
		// Locomotors can go on ground & rubble, so use the ground rubble combiner.
		zone = m_groundRubbleZones[zone];
		return zone; 
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_CLIFF) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		DEBUG_CRASH(("Cliff water only locomotor sets not supported yet.")); 
	}
	zone = m_hierarchicalZones[zone];

	return zone;
}
//-------------------- PathfindLayer ----------------------------------------
PathfindLayer::PathfindLayer() : m_blockOfMapCells(NULL), m_layerCells(NULL), m_bridge(NULL),
// Added By Sadullah Nader
// Initializations inserted
m_destroyed(FALSE),
m_height(0),
m_width(0),
m_xOrigin(0),
m_yOrigin(0),
m_zone(0)
//
{
	m_startCell.x = -1;
	m_startCell.y = -1;
	m_endCell.x = -1;
	m_endCell.y = -1;
}

PathfindLayer::~PathfindLayer()  
{
	reset();
}

/**
 * Returns true if the layer is avaialble for use.
 */
void PathfindLayer::reset(void) 
{
	m_bridge = NULL;
	if (m_layerCells) {
		Int i, j;
		for (i=0; i<m_width; i++) {
			for (j=0; j<m_height; j++) {
				PathfindCell *cell = &m_layerCells[i][j];
				cell->reset();
			}
		}
		delete [] m_layerCells;
		m_layerCells = NULL;
	}
	if (m_blockOfMapCells) {
		delete [] m_blockOfMapCells;
		m_blockOfMapCells = NULL;
	}
	m_width = 0;
	m_height = 0;
	m_xOrigin = 0;
	m_yOrigin = 0;	 
	m_startCell.x = -1;
	m_startCell.y = -1;
	m_endCell.x = -1;
	m_endCell.y = -1;
	m_layer = LAYER_GROUND;
}

/**
 * Returns true if the layer is avaialble for use.
 */
Bool PathfindLayer::isUnused(void) 
{
	// Special case - wall layer is built from not a bridge.  jba.
	if (m_layer == LAYER_WALL && m_width>0) return false;

	if (m_bridge==NULL) return true;
	return false;
}



/**
 * Draws debug cell info.
 */
#if defined _DEBUG || defined _INTERNAL
void PathfindLayer::doDebugIcons(void) {
	if (isUnused()) return;
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	// render AI debug information
	{
		Coord3D topLeftCorner;
		RGBColor color;
		color.red = color.green = color.blue = 0;	
		Coord3D center;
		center.x = (m_xOrigin+m_width/2)*PATHFIND_CELL_SIZE_F;
		center.y = (m_yOrigin+m_height/2)*PATHFIND_CELL_SIZE_F;
		center.z = 0;
		Real bridgeHeight = TheTerrainLogic->getLayerHeight(center.x , center.y, m_layer);
		if (m_layer == LAYER_WALL) {
			bridgeHeight = TheAI->pathfinder()->getWallHeight();
		}
		static Int flash = 0;
		flash--;
		if (flash<1) flash = 20;
		if (flash < 10) return;
		Bool showCells = TheGlobalData->m_debugAI==AI_DEBUG_CELLS;
		// show the pathfind grid
		for( int j=0; j<m_height; j++ )
		{
			topLeftCorner.y = (Real)(j+m_yOrigin) * PATHFIND_CELL_SIZE_F;

			for( int i=0; i<m_width; i++ )
			{
				topLeftCorner.x = (Real)(i+m_xOrigin) * PATHFIND_CELL_SIZE_F;
				
				color.red = color.green = color.blue = 0;	
				Bool empty = false;
				Real size = 0.4f;
				const PathfindCell *cell = &m_layerCells[i][j];
				if (cell)
				{
					if (cell->getConnectLayer()==LAYER_GROUND) {
							color.green = 1;
							color.blue = 1;
							empty = false;
					}	else if (cell->getType() == PathfindCell::CELL_IMPASSABLE) {
							color.red = color.green = color.blue = 1;
							size = 0.2f;
							empty = false;
					}	else if (cell->getType() == PathfindCell::CELL_BRIDGE_IMPASSABLE) {
							color.blue = color.red = 1;
							empty = false;
					}	else if (cell->getType() == PathfindCell::CELL_CLIFF) {
							color.red = 1;
							empty = false;
					}	else {
							size = 0.2f;
					}
				}
				if (showCells) {
					empty = true;
					color.red = color.green = color.blue = 0;	
					if (empty && cell) {
						if (cell->getFlags()!=PathfindCell::NO_UNITS) {
							empty = false;
							if (cell->getFlags() == PathfindCell::UNIT_GOAL) {
								color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED) {
								color.green = color.blue = color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_MOVING) {
								color.green = 1; 
							}	else {
								color.green = color.red = 1;
							}
						}
					}
				}
				if (!empty) {
					Coord3D loc;
					loc.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F/2.0f;
					loc.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F/2.0f;
					loc.z = bridgeHeight;
					addIcon(&loc, PATHFIND_CELL_SIZE_F*size, 99, color);
				}
			}
		}

	}
}
#endif

/**
 * Sets the bridge & layer number for a layer.
 */
Bool PathfindLayer::init(Bridge *theBridge, PathfindLayerEnum layer)  
{
	if (m_bridge!=NULL) return false;
	m_bridge = theBridge;
	m_layer = layer;
	m_destroyed = false;
	return true;
}

/**
 * Allocates the pathfind cells for the bridge layer.
 */
void PathfindLayer::allocateCells(const IRegion2D *extent)
{
	if (m_bridge == NULL) return;
	Region2D bridgeBounds = *m_bridge->getBounds();
	Int maxX, maxY;
	m_xOrigin = REAL_TO_INT_FLOOR((bridgeBounds.lo.x-PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	m_yOrigin = REAL_TO_INT_FLOOR((bridgeBounds.lo.y-PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	m_width = 0;
	m_height = 0;
	maxX = REAL_TO_INT_CEIL((bridgeBounds.hi.x+PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	maxY = REAL_TO_INT_CEIL((bridgeBounds.hi.y+PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	// Pad with 1 extra;
	m_xOrigin--;
	m_yOrigin--;
	maxX++;
	maxY++;

	if (m_xOrigin < extent->lo.x) m_xOrigin = extent->lo.x;
	if (m_yOrigin < extent->lo.y) m_yOrigin = extent->lo.y;
	if (maxX > extent->hi.x) maxX = extent->hi.x;
	if (maxY > extent->hi.y) maxY = extent->hi.y;
	if (maxX <= m_xOrigin) return;
	if (maxY <= m_yOrigin) return;
	m_width = maxX - m_xOrigin;
	m_height = maxY - m_yOrigin;

	// Allocate cells.
	// pool[]ify
	m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[m_width*m_height];
	m_layerCells = MSGNEW("PathfindMapCells") PathfindCellP[m_width];
	Int i;
	for (i=0; i<m_width; i++) {
		m_layerCells[i] = &m_blockOfMapCells[i*m_height];
	}
}

/**
 * Allocates the pathfind cells for the wall bridge layer.
 */
void PathfindLayer::allocateCellsForWallLayer(const IRegion2D *extent, ObjectID *wallPieces, Int numPieces)
{
	DEBUG_ASSERTCRASH(m_layer==LAYER_WALL, ("Wrong layer for wall."));
	if (m_layer != LAYER_WALL) return;
	Region2D bridgeBounds;

	Int i; 
	Bool first = true;
	for (i=0; i<numPieces; i++) {
		Object *obj = TheGameLogic->findObjectByID(wallPieces[i]);
		Region2D objBounds;
		if (obj==NULL) continue;
		obj->getGeometryInfo().get2DBounds(*obj->getPosition(), obj->getOrientation(), objBounds);
		if (first) {
			bridgeBounds = objBounds;
			first = false;
		} else {
			if (bridgeBounds.lo.x>objBounds.lo.x) bridgeBounds.lo.x = objBounds.lo.x;
			if (bridgeBounds.lo.y>objBounds.lo.y) bridgeBounds.lo.y = objBounds.lo.y;
			if (bridgeBounds.hi.x<objBounds.hi.x) bridgeBounds.hi.x = objBounds.hi.x;
			if (bridgeBounds.hi.y<objBounds.hi.y) bridgeBounds.hi.y = objBounds.hi.y;
		}
	}

	Int maxX, maxY;
	m_xOrigin = REAL_TO_INT_FLOOR((bridgeBounds.lo.x-PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	m_yOrigin = REAL_TO_INT_FLOOR((bridgeBounds.lo.y-PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	m_width = 0;
	m_height = 0;
	maxX = REAL_TO_INT_CEIL((bridgeBounds.hi.x+PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	maxY = REAL_TO_INT_CEIL((bridgeBounds.hi.y+PATHFIND_CELL_SIZE/100)/PATHFIND_CELL_SIZE);
	// Pad with 1 extra;
	m_xOrigin--;
	m_yOrigin--;
	maxX++;
	maxY++;

	if (m_xOrigin < extent->lo.x) m_xOrigin = extent->lo.x;
	if (m_yOrigin < extent->lo.y) m_yOrigin = extent->lo.y;
	if (maxX > extent->hi.x) maxX = extent->hi.x;
	if (maxY > extent->hi.y) maxY = extent->hi.y;
	if (maxX <= m_xOrigin) return;
	if (maxY <= m_yOrigin) return;
	m_width = maxX - m_xOrigin;
	m_height = maxY - m_yOrigin;

	// Allocate cells.
	m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[m_width*m_height];
	m_layerCells = MSGNEW("PathfindMapCells") PathfindCellP[m_width];

	for (i=0; i<m_width; i++) {
		m_layerCells[i] = &m_blockOfMapCells[i*m_height];
	}
}

/**
 * Checks to see if a broken bridge connects 2 zones.
 */
Bool PathfindLayer::connectsZones(PathfindZoneManager *zm, const LocomotorSet& locoSet,
																	Int zone1, Int zone2)
{
	if (!m_destroyed) {
		return false;
	}
	Bool found1 = false;
	Bool found2 = false;
	Int i, j;
	for (i=0; i<m_width; i++) {
		for (j=0; j<m_height; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			if (cell->getConnectLayer()==LAYER_GROUND) {
					PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND, i+m_xOrigin, j+m_yOrigin);
					DEBUG_ASSERTCRASH(groundCell, ("Should have cell."));
					if (groundCell) {
						zoneStorageType zone = zm->getEffectiveZone(locoSet.getValidSurfaces(),
							true, groundCell->getZone());
						zone = zm->getEffectiveTerrainZone(zone);
						if (zone == zone1) found1 = true;
						if (zone == zone2) found2 = true;
					}
			}
		}
	}
	return found1 && found2;
}

/**
 * Classifies the pathfind cells for the bridge layer.
 */
void PathfindLayer::classifyCells()
{
	m_startCell.x = -1;
	m_startCell.y = -1;
	m_endCell.x = -1;
	m_endCell.y = -1;
	Int i, j;
	for (i=0; i<m_width; i++) {
		for (j=0; j<m_height; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			cell->setConnectLayer(LAYER_INVALID);
			cell->setLayer(m_layer);
			classifyLayerMapCell(i+m_xOrigin, j+m_yOrigin, cell, m_bridge);	
		}
		BridgeInfo info;
		m_bridge->getBridgeInfo(&info);
		Coord3D bridgeDir = info.to;
		bridgeDir.x -= info.from.x;
		bridgeDir.y -= info.from.y;
		bridgeDir.z -= info.from.z;
		bridgeDir.normalize();
		bridgeDir.x *= PATHFIND_CELL_SIZE_F*0.7f;
		bridgeDir.y *= PATHFIND_CELL_SIZE_F*0.7f;

		m_startCell.x = REAL_TO_INT_FLOOR((info.from.x-bridgeDir.x) / PATHFIND_CELL_SIZE_F);
		m_startCell.y = REAL_TO_INT_FLOOR((info.from.y-bridgeDir.y) / PATHFIND_CELL_SIZE_F);
		m_endCell.x = REAL_TO_INT_FLOOR((info.to.x+bridgeDir.x) / PATHFIND_CELL_SIZE_F);
		m_endCell.y = REAL_TO_INT_FLOOR((info.to.y+bridgeDir.y) / PATHFIND_CELL_SIZE_F);
	}	
	if (m_destroyed) {
		Int i, j;
		for (i=0; i<m_width; i++) {
			for (j=0; j<m_height; j++) {
				PathfindCell *cell = &m_layerCells[i][j];
				if (cell->getConnectLayer() == LAYER_GROUND) {
					PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND, i+m_xOrigin, j+m_yOrigin);
					DEBUG_ASSERTCRASH(groundCell, ("Should have cell."));
					if (groundCell) {
						DEBUG_ASSERTCRASH(groundCell->getConnectLayer()==m_layer, ("Should connect to this layer.jba."));
						groundCell->setConnectLayer(LAYER_INVALID); // disconnect it.
					}
				}
				cell->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE);
			}
		}
	}
}

/**
 * Classifies the pathfind cells for the wall bridge layer.
 */
void PathfindLayer::classifyWallCells(ObjectID *wallPieces, Int numPieces)
{
	DEBUG_ASSERTCRASH(m_layer==LAYER_WALL, ("Wrong layer for wall."));
	if (m_layer != LAYER_WALL) return;
	if (m_layerCells == NULL) return;

	Int i, j;
	for (i=0; i<m_width; i++) {
		for (j=0; j<m_height; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			cell->setConnectLayer(LAYER_INVALID);
			cell->setLayer(m_layer);
			classifyWallMapCell(i+m_xOrigin, j+m_yOrigin, cell, wallPieces, numPieces);	
			cell->setPinched(false);
		}
	}
	if (m_destroyed) {
		Int i, j;
		for (i=0; i<m_width; i++) {
			for (j=0; j<m_height; j++) {
				PathfindCell *cell = &m_layerCells[i][j];
				if (cell->getConnectLayer() == LAYER_GROUND) {
					PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND, i+m_xOrigin, j+m_yOrigin);
					DEBUG_ASSERTCRASH(groundCell, ("Should have cell."));
					if (groundCell) {
						DEBUG_ASSERTCRASH(groundCell->getConnectLayer()==m_layer, ("Should connect to this layer.jba."));
						groundCell->setConnectLayer(LAYER_INVALID); // disconnect it.
					}
				}
				cell->setType(PathfindCell::CELL_IMPASSABLE);
			}
		}
	}

	// Tighten up 1 cell.
	for (i=1; i<m_width-1; i++) {
		for (j=1; j<m_height-1; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			Int k, l;
			for (k=i-1; k<i+2; k++) {
				for (l=j-1; l<j+2; l++) {
					PathfindCell *adjacentCell = &m_layerCells[k][l];
					if (adjacentCell->getType() != PathfindCell::CELL_CLEAR) {
						cell->setPinched(true);
					}
				}
			}
		}
	}
	for (i=0; i<m_width; i++) {
		for (j=0; j<m_height; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			if (cell->getPinched() && cell->getType() == PathfindCell::CELL_CLEAR) {
				cell->setType(PathfindCell::CELL_CLIFF);
			}
			cell->setPinched(false);
		}
	}
}

/**
 * Relassifies the pathfind cells for the destroyed bridge layer.
 */
Bool PathfindLayer::setDestroyed(Bool destroyed)
{
	if (destroyed == m_destroyed) return false;
	
	m_destroyed = destroyed;
	classifyCells();

	return true;
}

/**
 * Copies m_zone into the zone for all the member cells.
 */
void PathfindLayer::applyZone( void )
{
	Int i, j;
	for (i=0; i<m_width; i++) {
		for (j=0; j<m_height; j++) {
			PathfindCell *cell = &m_layerCells[i][j];
			cell->setZone(m_zone);
		}
	}
}

/**
 * m_zone and the zone every cell reads, impassable ones included.  The layer is laid out by the map
 * and its bridges, so a load has the same cells.
 */
void PathfindLayer::xferZones( Xfer *xfer )
{
	xfer->xferInt( &m_zone );
	const Int count = m_layerCells ? m_width * m_height : 0;
	Int saved = count;
	xfer->xferInt( &saved );
	if (saved != count)
		throw SC_INVALID_DATA;
	if (count == 0)
		return;
	std::vector<zoneStorageType> zones( count );
	Int i, j, n = 0;
	if (xfer->getXferMode() == XFER_SAVE)
		for (i = 0; i < m_width; i++)
			for (j = 0; j < m_height; j++)
				zones[n++] = m_layerCells[i][j].getZone();
	xfer->xferUser( &zones[0], count * (Int)sizeof(zoneStorageType) );
	if (xfer->getXferMode() == XFER_LOAD)
		for (i = 0; i < m_width; i++)
			for (j = 0; j < m_height; j++)
				m_layerCells[i][j].setZone( zones[n++] );
}

void PathfindLayer::collectCells( std::vector<PathfindCell *> &cells )
{
	if (m_layerCells == NULL)
		return;
	for (Int i = 0; i < m_width; i++)
		for (Int j = 0; j < m_height; j++)
			cells.push_back( &m_layerCells[i][j] );
}


/**
 * Return the bridge's object id.
 */
ObjectID PathfindLayer::getBridgeID(void)
{
	return m_bridge->peekBridgeInfo()->bridgeObjectID;
}

/**
 * Return the cell at the index location.
 */
PathfindCell *PathfindLayer::getCell(Int x, Int y)
{
	DEBUG_ASSERTCRASH(m_layerCells, ("no data in layer, why get cells?"));
	if (m_layerCells==NULL) {
		return NULL;
	}
	x -= m_xOrigin;
	y -= m_yOrigin;
	if (x<0 || x>=m_width) return NULL;
	if (y<0 || y>=m_height) return NULL;
	PathfindCell *cell = &m_layerCells[x][y];
	if (cell->getType() == PathfindCell::CELL_IMPASSABLE) {
		return NULL; // Impassable cells are ignored.
	}
	return cell;
}



/**
 * Classify the given map cell as clear, or not, etc.
 */
void PathfindLayer::classifyLayerMapCell( Int i, Int j , PathfindCell *cell, Bridge *theBridge)
{
	Coord3D topLeftCorner, bottomRightCorner;

	topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F;

	topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F;


	Int bridgeCount = 0;
	Coord3D pt;
	if (theBridge->isPointOnBridge(&topLeftCorner) ) {
		bridgeCount++;
	}
	pt = topLeftCorner;
	pt.y = bottomRightCorner.y;
	if (theBridge->isPointOnBridge(&pt) ) {
		bridgeCount++;
	}
	if (theBridge->isPointOnBridge(&bottomRightCorner) ) {
		bridgeCount++;
	}
	pt = topLeftCorner;
	pt.x = bottomRightCorner.x;
	if (theBridge->isPointOnBridge(&pt) ) {
		bridgeCount++;
	}
	cell->reset( );
	cell->setLayer(m_layer);
	cell->setType(PathfindCell::CELL_IMPASSABLE);
	if (bridgeCount == 4) {
		cell->setType(PathfindCell::CELL_CLEAR);
	} else {
		if (bridgeCount!=0) {
			cell->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE); // it's off the bridge.
		}
		
		// check against the end lines.

		Region2D cellBounds;
		cellBounds.lo.x = topLeftCorner.x;
		cellBounds.lo.y = topLeftCorner.y;
		cellBounds.hi.x = bottomRightCorner.x;
		cellBounds.hi.y = bottomRightCorner.y;

		if (m_bridge->isCellOnSide(&cellBounds)) {
			cell->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE);
		} else {
			if (m_bridge->isCellOnEnd(&cellBounds)) {
				cell->setType(PathfindCell::CELL_CLEAR);
			}
			if (m_bridge->isCellEntryPoint(&cellBounds)) {
				cell->setType(PathfindCell::CELL_CLEAR);
				cell->setConnectLayer(LAYER_GROUND);
				PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND, i, j );
				groundCell->setConnectLayer(cell->getLayer());
			}
		}
	}
	Coord3D center = topLeftCorner;
	center.x += PATHFIND_CELL_SIZE/2;
	center.y += PATHFIND_CELL_SIZE/2;
	if (cell->getType()!=PathfindCell::CELL_IMPASSABLE) {
		if (!(cell->getConnectLayer()==LAYER_GROUND) ) {
			// Check for bridge clearance.  If the ground isn't 1 pathfind cells below, mark impassable.
			Real groundHeight = TheTerrainLogic->getLayerHeight( center.x, center.y, LAYER_GROUND );
			Real bridgeHeight = theBridge->getBridgeHeight( &center, NULL );
			if (groundHeight+LAYER_Z_CLOSE_ENOUGH_F > bridgeHeight) {
				PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND,i, j);
				if (!(groundCell->getType()==PathfindCell::CELL_OBSTACLE)) {
					groundCell->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE);
				}
			}
		}
	}
	return;
}


Bool PathfindLayer::isPointOnWall(ObjectID *wallPieces, Int numPieces, const Coord3D *pt)
{
	Int i; 
	for (i=0; i<numPieces; i++) {
		Object *obj = TheGameLogic->findObjectByID(wallPieces[i]);
		if (obj==NULL) continue;
		Real major = obj->getGeometryInfo().getMajorRadius();
		Real minor = (obj->getGeometryInfo().getGeomType() == GEOMETRY_SPHERE) ? obj->getGeometryInfo().getMajorRadius() : obj->getGeometryInfo().getMinorRadius();

		Real c = (Real)Cos(-obj->getOrientation());
		Real s = (Real)Sin(-obj->getOrientation());

		// convert to a delta relative to rect ctr
		Real ptx = pt->x - obj->getPosition()->x;
		Real pty = pt->y - obj->getPosition()->y;

		// inverse-rotate it to the right coord system
		Real ptx_new = (Real)fabs(ptx*c - pty*s);
		Real pty_new = (Real)fabs(ptx*s + pty*c);

		if (ptx_new <= major && pty_new <= minor)
		{
			return true;
		}
	}
	return false;
}


/**
 * Classify the given map cell as clear, or not, etc.
 */
void PathfindLayer::classifyWallMapCell( Int i, Int j , PathfindCell *cell, ObjectID *wallPieces, Int numPieces)
{
	Coord3D topLeftCorner, bottomRightCorner;

	topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F;

	topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F;


	Int bridgeCount = 0;
	Coord3D pt;
	if (isPointOnWall(wallPieces, numPieces, &topLeftCorner) ) {
		bridgeCount++;
	}
	pt = topLeftCorner;
	pt.y = bottomRightCorner.y;
	if (isPointOnWall(wallPieces, numPieces, &pt) ) {
		bridgeCount++;
	}
	if (isPointOnWall(wallPieces, numPieces, &bottomRightCorner) ) {
		bridgeCount++;
	}
	pt = topLeftCorner;
	pt.x = bottomRightCorner.x;
	if (isPointOnWall(wallPieces, numPieces, &pt) ) {
		bridgeCount++;
	}
	cell->reset( );
	cell->setLayer(m_layer);
	cell->setType(PathfindCell::CELL_IMPASSABLE);
	if (bridgeCount == 4) {
		cell->setType(PathfindCell::CELL_CLEAR);
	} else {
		if (bridgeCount!=0) {
			cell->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE); // it's off the bridge.
		}
		
	}
}

//----------------------- Pathfinder ---------------------------------------

/** One search for the nearest place a unit can shoot its target from.  It reads the map and the units
	* and writes only itself, so a batch of them runs on the job pool; that is also why it keeps its cells
	* here and not in the map's PathfindCellInfos, where one search at a time has to clear up after itself.
	* It takes the cells in the order the shared lists would: cheapest first, and of equal cost the one put
	* there first, which is the one with the lower node number. */
struct Pathfinder::AttackSearch
{
	enum
	{
		CELL_LIMIT = 2500,						///< past this it only tests the cells it has: a rather expensive operation, so limited
		NEIGHBOR_COUNT = 8,
		/// every cell taken as a neighbour can bring in the one it connects to on another layer (a bridge's end)
		NODE_CAPACITY = 2 * (CELL_LIMIT + NEIGHBOR_COUNT),
		NO_NODE = 0xFFFF
	};
	struct Node
	{
		PathfindCell	*cell;
		ICoord2D			at;
		UnsignedShort	parent;					///< the node it was reached from, NO_NODE for the start
		UnsignedShort	costSoFar;
		Bool					isBlockedByAlly;
	};

	AttackPathRequest request;
	ObjectID	owner;								///< whose turn it waits for, INVALID_ID once that has come

	Bool			isStraight;						///< a step or two towards the target does: straightGoal, no cells
	Coord3D		straightGoal;
	Int				goalNode;							///< the cell to shoot from, NO_NODE when nothing was found
	Node			nodes[ NODE_CAPACITY ];
	Int				nodeCount;
	Int				expansions;						///< for the match report, which a job may not write
	Int				movementChecks;

	void run( Pathfinder *searched );
	void lookFurther( void );
	Bool stillStands( void ) const;	///< nobody served meanwhile took the spot
	Bool hasRoute( void ) const { return isStraight || goalNode != NO_NODE; }

private:
	/* Which node a cell has, by its place in a window of 128 x 128 cells that wraps round the map: no
		 search reaches across one, so two cells rarely share a slot and neighbours lie side by side. */
	enum
	{
		WINDOW_BITS = 7,
		WINDOW_MASK = (1 << WINDOW_BITS) - 1,
		WINDOW_SLOTS = 1 << (2 * WINDOW_BITS),
		WINDOW_STEP = 5449						///< odd, so a cell whose slot is taken tries them all
	};
	struct WindowSlot
	{
		UnsignedShort run;						///< the search that filled it; any other one's is free
		UnsignedShort node;
	};
	WindowSlot		window[ WINDOW_SLOTS ];
	UnsignedShort	runNumber;
	UnsignedInt		open[ NODE_CAPACITY ];	///< a heap of total cost << 16 | node, the smallest on top
	Int						openCount;

	Pathfinder	*pathfinder;
	Bool				isCrusher, isHuman, isCenteredInCell, canPathThroughUnits, needsClearView;
	Int					radius;
	Int					attackDistance;
	Coord3D			startPos;
	ICoord2D		victimCell;
	Int					cellCount;

	Bool findStraightStep( void );
	void addStart( void );
	void searchCells( void );
	Bool canShootFrom( const Node &node ) const;
	Int slotOf( const PathfindCell *cell, Int x, Int y ) const;
	void addNode( PathfindCell *cell, const ICoord2D &at, Int parent, UnsignedInt costSoFar, UnsignedInt totalCost, Bool isBlockedByAlly );
	void addConnectedLayer( Int nodeIndex, UnsignedInt totalCost );
	void addNeighbors( Int nodeIndex );
	UnsignedInt stepCost( const Node &from, const PathfindCell *to, const ICoord2D &step ) const;
};

Pathfinder::Pathfinder( void ) :m_map(NULL),
	m_roadBlockCount(NULL), m_roadBlockCols(0), m_roadBlockRows(0),
	m_clearance(NULL), m_clearanceDirty(true), m_clearanceFrame(0),
	m_traffic(NULL), m_trafficCells(NULL), m_numTrafficCells(0), m_trafficDecayFrame(0),
	m_claims(NULL), m_claimTouch(NULL),
	m_flowCosts(false), m_flowSpeed(0), m_flowNow(0), m_flowNowBucket(0),
	m_queueOwnerID(INVALID_ID), m_infoCellsFromSave(FALSE), m_cellGroundFromSave(FALSE), m_unitMapFromSave(FALSE),
	m_queueRequestsLeft(0), m_attackSearchCount(0), m_attackSearchesUnserved(0),
	m_flowField(NULL)
{
	m_flowField = new FlowFieldEngine();
	debugPath = NULL;
	m_search.owner = INVALID_ID;
	m_search.done = FALSE;
	m_search.claimed = FALSE;
	m_search.result = NULL;
	m_loadedSearch.pending = FALSE;
	m_loadedSearch.s.result = NULL;
	PathfindCellInfo::allocateCellInfos();
	reset();
}

Pathfinder::~Pathfinder( void )
{
	delete m_flowField;
	m_flowField = NULL;
	PathfindCellInfo::releaseCellInfos();
	freeFlowMaps();
	freeRoadBlocks();
}

//----------------------------------------------------------------------------------------------------------
//                                       The flow model
//
// See the block comment in AIPathfind.h for what the three maps are and why.  Everything below is
// integer arithmetic over inputs both machines in a network game already agree on - the classified
// map, which unit was blocked on which frame, and the paths the pathfinder itself handed out - so
// it costs the same cells in the same order everywhere.
//----------------------------------------------------------------------------------------------------------

/* The wall-hug charge.  `slack` is how much room the body has past what it needs; at zero the cell
	 is exactly as tight as the body and the step costs PF_WALLHUG_NUM/DEN extra, and the charge
	 falls away as the square of the remaining band so open ground is free and merely-narrow ground
	 is nearly free.  A linear falloff was the first version and it taxed half the map. */
Int Pathfinder_wallHugCost( Int baseCost, Int clearance, Int needClearance )
{
	Int slack = clearance - needClearance;
	if (slack >= PF_CLEARANCE_SOFT) return 0;
	if (slack < 0) slack = 0;
	Int nearness = ((PF_CLEARANCE_SOFT - slack) * 256) / PF_CLEARANCE_SOFT;		// 256 at the wall
	Int squared = (nearness * nearness) >> 8;																	// still in 256ths
	return (baseCost * PF_WALLHUG_NUM * squared) / (PF_WALLHUG_DEN * 256);
}

/* The traffic charge, capped.  An uncapped one is what makes a search balloon: the heuristic knows
	 nothing about it, so every cost it cannot see costs cells expanded, and a queue that prices at
	 ten times a step sends the search round the whole map looking for the road that is not there. */
Int Pathfinder_trafficCost( Int baseCost, Int traffic )
{
	if (traffic <= 0) return 0;
	if (traffic > PF_TRAFFIC_FULL) traffic = PF_TRAFFIC_FULL;
	return (baseCost * PF_TRAFFIC_NUM * traffic) / (PF_TRAFFIC_DEN * PF_TRAFFIC_FULL);
}

/* The crossing charge.  Weight arrives in halves because a claim spills either side of its own
	 bucket at half strength; four whole units wanting one cell at one moment is as bad as it gets. */
Int Pathfinder_crossingCost( Int baseCost, Int claimHalves )
{
	Int units = claimHalves / 2;
	if (units <= 0) return 0;
	if (units > PF_CLAIM_UNITS_MAX) units = PF_CLAIM_UNITS_MAX;
	return (baseCost * PF_CROSSING_NUM * units) / PF_CROSSING_DEN;
}

/* The turn charge.  See PF_TURN_CAP_STEP for why this is a per-chassis number and not the flat
	 4/8/16 retail pays, and why the two caps differ. */
Int Pathfinder_turnCost( Real radians, Int chassis, Int cap )
{
	if (chassis <= 0 || radians <= 0.0f)
		return 0;
	Int cost = REAL_TO_INT_FLOOR( radians * (Real)chassis );
	if (cost > cap) cost = cap;
	return cost;
}

/* Lanes across the band.  Both of these are the whole of the lane arithmetic and neither of them
	 touches the map, so the tests can check the edges - a band with no width, a body already outside
	 it, a lane hard against a wall - without standing a Pathfinder up. */

/// The 5% at either end is kept clear: a lane exactly on the edge is a lane in the terrain.
static const Real LANE_MIN = 0.05f;
static const Real LANE_MAX = 0.95f;

/* Half is the route's centre line, not the middle of whatever room was found.

	 Stretching one straight line from the left wall to the right wall makes half of a lopsided band
	 mean "the middle of the free ground", which walks a unit with no opinion sideways every time the
	 terrain is uneven on one side.  With the probe reaching sixteen cells that is up to seventy-five
	 feet off its own route for a unit that was never given a lane at all, and it cost 10% more time
	 spent blocked over twelve matches - measured, and the reason the two sides are now scaled
	 separately.  Each half of the band is its own scale and they meet at the centre. */
Real Pathfinder_laneFraction( Real lateral, Real leftExtent, Real rightExtent )
{
	Real u = 0.5f;
	if (lateral > 0.0f && leftExtent > 0.001f)
		u = 0.5f + 0.5f * (lateral / leftExtent);
	else if (lateral < 0.0f && rightExtent > 0.001f)
		u = 0.5f + 0.5f * (lateral / rightExtent);

	if (u < LANE_MIN) u = LANE_MIN;
	if (u > LANE_MAX) u = LANE_MAX;
	return u;
}

Real Pathfinder_laneOffset( Real u, Real leftExtent, Real rightExtent )
{
	return (u >= 0.5f) ? (u - 0.5f) * 2.0f * leftExtent
										 : (u - 0.5f) * 2.0f * rightExtent;
}

/**
 * The widest half-band laneExtent can ever report: it probes PF_LANE_PROBE_CELLS cells sideways and
 * stops there whatever the ground does.  A lane handed down from outside is measured against this,
 * so it can be stated in feet without knowing which piece of road the unit will be standing on.
 */
Real Pathfinder_laneReference( void )
{
	return PATHFIND_CELL_SIZE_F * (Real)PF_LANE_PROBE_CELLS;
}

/**
 * Where a member of a group sits across the band, given how far left of the centre line it wants to
 * ride in world units.
 *
 * The previous version divided by the group's own width, which made the answer say nothing about
 * distance: twenty-five tanks parked in a tight blob have a half width of thirty feet, so the whole
 * selection mapped into thirty feet of band and every one of them was on top of every other.  A
 * fixed reference means the caller can space members by their own size and have it survive.
 */
Real Pathfinder_groupLane( Real lateral )
{
	Real u = 0.5f + 0.5f * (lateral / Pathfinder_laneReference());
	if (u < LANE_MIN) u = LANE_MIN;
	if (u > LANE_MAX) u = LANE_MAX;
	return u;
}

/**
 * How much of the lane survives this far from the end of the route.
 *
 * The band has to be shut before the goal rather than at it.  A ramp reaching zero exactly at the
 * end leaves a unit riding seventy feet out still twenty feet out when it stops, so a group sent
 * to one point arrives as a line across it instead of a huddle on it.
 */
Real Pathfinder_laneTaper( Real remaining )
{
	const Real taper = PATHFIND_CELL_SIZE_F * (Real)PF_LANE_TAPER_CELLS;
	const Real close = PATHFIND_CELL_SIZE_F * (Real)PF_LANE_CLOSE_CELLS;

	if (remaining <= close) return 0.0f;
	if (remaining >= taper) return 1.0f;
	return (remaining - close) / (taper - close);
}

/// Is this cell one no ground unit can stand in?  Rubble counts as ground: crushers drive over it.
static Bool clearanceBlocks( const PathfindCell *cell )
{
	if (cell == NULL) return true;
	PathfindCell::CellType t = cell->getType();
	return (t != PathfindCell::CELL_CLEAR && t != PathfindCell::CELL_RUBBLE);
}

void Pathfinder::allocateFlowMaps( void )
{
	freeFlowMaps();
	Int cells = (m_extent.hi.x+1) * (m_extent.hi.y+1);
	if (cells <= 0) return;
	m_clearance = MSGNEW("PathfindFlowMaps") UnsignedByte[cells];
	m_traffic = MSGNEW("PathfindFlowMaps") UnsignedByte[cells];
	m_claimTouch = MSGNEW("PathfindFlowMaps") UnsignedShort[cells];
	m_trafficCells = MSGNEW("PathfindFlowMaps") Int[PF_TRAFFIC_CELLS];
	m_claims = MSGNEW("PathfindFlowMaps") PathClaim[PF_CLAIM_TABLE_SIZE];
	memset(m_clearance, 0, cells*sizeof(UnsignedByte));
	memset(m_traffic, 0, cells*sizeof(UnsignedByte));
	memset(m_claimTouch, 0, cells*sizeof(UnsignedShort));
	m_numTrafficCells = 0;
	m_trafficDecayFrame = 0;
	m_clearanceFrame = 0;
	m_clearanceDirty = true;
	resetClaims();
}

void Pathfinder::freeFlowMaps( void )
{
	if (m_clearance) { delete [] m_clearance; m_clearance = NULL; }
	if (m_traffic) { delete [] m_traffic; m_traffic = NULL; }
	if (m_claimTouch) { delete [] m_claimTouch; m_claimTouch = NULL; }
	if (m_trafficCells) { delete [] m_trafficCells; m_trafficCells = NULL; }
	if (m_claims) { delete [] m_claims; m_claims = NULL; }
	m_numTrafficCells = 0;
}

void Pathfinder::freeRoadBlocks( void )
{
	if (m_roadBlockCount) {
		delete [] m_roadBlockCount;
		m_roadBlockCount = NULL;
	}
	m_roadBlockCols = 0;
	m_roadBlockRows = 0;
}

Int Pathfinder::roadCellsInBlock( Int cellX, Int cellY ) const
{
	if (m_roadBlockCount == NULL || cellX < 0 || cellY < 0)
		return 0;
	const Int bx = cellX / PathfindZoneManager::ZONE_BLOCK_SIZE;
	const Int by = cellY / PathfindZoneManager::ZONE_BLOCK_SIZE;
	if (bx >= m_roadBlockCols || by >= m_roadBlockRows)
		return 0;
	return m_roadBlockCount[bx * m_roadBlockRows + by];
}

Int Pathfinder::roadAdjustedBlockCost( Int cost, Int cellX, Int cellY ) const
{
	if (!thePathPrefersRoads || cost <= 0)
		return cost;
	Int cover = roadCellsInBlock(cellX, cellY);
	if (cover <= 0)
		return cost;
	const Int span = PathfindZoneManager::ZONE_BLOCK_SIZE;
	if (cover > span)
		cover = span;
	// One crossing of the block is two thirds. A corner clip stays near full price, and nothing is cheaper.
	const Int denom = span * 3;
	Int scaled = (cost * (denom - cover)) / denom;
	return scaled < 1 ? 1 : scaled;
}

Bool Pathfinder::isOnRoad( const Coord3D *pos )
{
	if (pos == NULL || m_map == NULL)
		return false;
	PathfindCell *cell = getCell(LAYER_GROUND, pos);
	return cell != NULL && cell->isRoad();
}

// Half of the renderer's default road scale, used when the type names no usable width.
static const Real ROAD_STAMP_HALF_WIDTH = 4.0f;

/**
 * Mark the ground cells a vehicle is actually driving on.
 *
 * The picture bends, joins and runs a skirt off the map edge. None of that is in the map objects,
 * so the driven strip is the straight segment between each pair of road points. A bridge deck is
 * another layer and is left unmarked.
 */
void Pathfinder::stampRoads( void )
{
	if (m_map == NULL)
		return;

	const Int xLo = m_extent.lo.x > 0 ? m_extent.lo.x : 0;
	const Int yLo = m_extent.lo.y > 0 ? m_extent.lo.y : 0;
	const Int xHi = m_extent.hi.x;
	const Int yHi = m_extent.hi.y;
	Int x, y;

	if (xHi >= xLo && yHi >= yLo) {
		for (y = yLo; y <= yHi; ++y) {
			for (x = xLo; x <= xHi; ++x)
				m_map[x][y].setRoad(false);
		}
	}

	Int cols = 0;
	Int rows = 0;
	if (xHi >= 0 && yHi >= 0) {
		cols = xHi / PathfindZoneManager::ZONE_BLOCK_SIZE + 1;
		rows = yHi / PathfindZoneManager::ZONE_BLOCK_SIZE + 1;
	}
	if (cols != m_roadBlockCols || rows != m_roadBlockRows) {
		freeRoadBlocks();
		if (cols > 0 && rows > 0) {
			m_roadBlockCount = MSGNEW("PathfindRoadBlocks") UnsignedShort[cols * rows];
			m_roadBlockCols = cols;
			m_roadBlockRows = rows;
		}
	}
	if (m_roadBlockCount)
		memset(m_roadBlockCount, 0, (size_t)m_roadBlockCols * (size_t)m_roadBlockRows * sizeof(UnsignedShort));

	for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
		if (!obj->getFlag(FLAG_ROAD_POINT1))
			continue;
		MapObject *next = obj->getNext();
		if (next == NULL || !next->getFlag(FLAG_ROAD_POINT2))
			continue;

		Real halfWidth = ROAD_STAMP_HALF_WIDTH;
		if (TheTerrainRoads) {
			TerrainRoadType *road = TheTerrainRoads->findRoad(obj->getName());
			if (road && road->isBridge()) {
				obj = next;
				continue;
			}
			if (road) {
				const Real width = road->getRoadWidth();
				const Real inTex = road->getRoadWidthInTexture();
				if (width > 0.0f && inTex > 0.0f)
					halfWidth = 0.5f * width * inTex;
			}
		}

		const Coord3D *a = obj->getLocation();
		const Coord3D *b = next->getLocation();
		Real ax = a->x;
		Real ay = a->y;
		Real bx = b->x;
		Real by = b->y;
		// The renderer nudges a zero-length segment the same way, or the normal is undefined.
		if (ax == bx && ay == by)
			bx += 0.25f;
		const Real abx = bx - ax;
		const Real aby = by - ay;
		const Real len2 = abx * abx + aby * aby;
		if (len2 <= 0.0f) {
			obj = next;
			continue;
		}

		const Real minX = (ax < bx ? ax : bx) - halfWidth;
		const Real maxX = (ax > bx ? ax : bx) + halfWidth;
		const Real minY = (ay < by ? ay : by) - halfWidth;
		const Real maxY = (ay > by ? ay : by) + halfWidth;
		Int x0 = REAL_TO_INT_FLOOR(minX / PATHFIND_CELL_SIZE_F);
		Int y0 = REAL_TO_INT_FLOOR(minY / PATHFIND_CELL_SIZE_F);
		Int x1 = REAL_TO_INT_FLOOR(maxX / PATHFIND_CELL_SIZE_F);
		Int y1 = REAL_TO_INT_FLOOR(maxY / PATHFIND_CELL_SIZE_F);
		if (x0 < xLo) x0 = xLo;
		if (y0 < yLo) y0 = yLo;
		if (x1 > xHi) x1 = xHi;
		if (y1 > yHi) y1 = yHi;

		const Real reach2 = halfWidth * halfWidth;
		for (y = y0; y <= y1; ++y) {
			for (x = x0; x <= x1; ++x) {
				const Real px = (x + 0.5f) * PATHFIND_CELL_SIZE_F;
				const Real py = (y + 0.5f) * PATHFIND_CELL_SIZE_F;
				Real t = ((px - ax) * abx + (py - ay) * aby) / len2;
				if (t < 0.0f)
					t = 0.0f;
				else if (t > 1.0f)
					t = 1.0f;
				const Real dx = px - (ax + t * abx);
				const Real dy = py - (ay + t * aby);
				if (dx * dx + dy * dy <= reach2)
					m_map[x][y].setRoad(true);
			}
		}
		obj = next;
	}

	if (m_roadBlockCount == NULL || xHi < xLo || yHi < yLo)
		return;
	const Int span = PathfindZoneManager::ZONE_BLOCK_SIZE;
	for (y = yLo; y <= yHi; ++y) {
		for (x = xLo; x <= xHi; ++x) {
			if (!m_map[x][y].isRoad())
				continue;
			const Int bx = x / span;
			const Int by = y / span;
			if (bx >= m_roadBlockCols || by >= m_roadBlockRows)
				continue;
			UnsignedShort &count = m_roadBlockCount[bx * m_roadBlockRows + by];
			if (count < 0xFFFF)
				++count;
		}
	}
}

/**
 * Rebuild the clearance field.
 *
 * A chamfer distance transform, which is two linear passes over the map and no queue at all: the
 * forward pass carries the distance down and right, the backward pass carries it up and left, and
 * 5/7 is the integer stand-in for 1 and sqrt(2) that keeps the whole thing in bytes.  A breadth
 * first search would give the same answer for several times the work.
 */
void Pathfinder::buildClearance( void )
{
	if (m_clearance == NULL || m_map == NULL) return;
	const Int h = m_extent.hi.y + 1;
	const Int w = m_extent.hi.x + 1;
	Int x, y;

	// seed: an impassable cell has no room at all, everything else starts at the ceiling
	for (x = 0; x < w; x++) {
		UnsignedByte *col = &m_clearance[x*h];
		for (y = 0; y < h; y++) {
			col[y] = clearanceBlocks(&m_map[x][y]) ? 0 : (UnsignedByte)PF_CLEARANCE_MAX;
		}
	}

	// the map edge is a wall as far as a body is concerned
	for (x = 0; x < w; x++) { m_clearance[x*h] = 0; m_clearance[x*h + h-1] = 0; }
	for (y = 0; y < h; y++) { m_clearance[y] = 0; m_clearance[(w-1)*h + y] = 0; }

	#define CLEAR_RELAX(dst, src, add) \
		do { Int cand = (Int)(src) + (add); if (cand < (Int)(dst)) (dst) = (UnsignedByte)cand; } while(0)

	for (x = 1; x < w-1; x++) {
		UnsignedByte *col = &m_clearance[x*h];
		const UnsignedByte *west = &m_clearance[(x-1)*h];
		for (y = 1; y < h-1; y++) {
			if (col[y] == 0) continue;
			CLEAR_RELAX(col[y], col[y-1], PF_CLEARANCE_ORTHO);
			CLEAR_RELAX(col[y], west[y], PF_CLEARANCE_ORTHO);
			CLEAR_RELAX(col[y], west[y-1], PF_CLEARANCE_DIAG);
			CLEAR_RELAX(col[y], west[y+1], PF_CLEARANCE_DIAG);
		}
	}
	for (x = w-2; x >= 1; x--) {
		UnsignedByte *col = &m_clearance[x*h];
		const UnsignedByte *east = &m_clearance[(x+1)*h];
		for (y = h-2; y >= 1; y--) {
			if (col[y] == 0) continue;
			CLEAR_RELAX(col[y], col[y+1], PF_CLEARANCE_ORTHO);
			CLEAR_RELAX(col[y], east[y], PF_CLEARANCE_ORTHO);
			CLEAR_RELAX(col[y], east[y+1], PF_CLEARANCE_DIAG);
			CLEAR_RELAX(col[y], east[y-1], PF_CLEARANCE_DIAG);
		}
	}
	#undef CLEAR_RELAX

	m_clearanceDirty = false;
	m_clearanceFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
}

void Pathfinder::updateClearanceIfDirty( void )
{
	if (!m_clearanceDirty || m_clearance == NULL) return;
	UnsignedInt now = TheGameLogic->getFrame();
	if (now - m_clearanceFrame < PF_CLEARANCE_REBUILD_FRAMES) return;
	buildClearance();
}

//----------------------------------------------------------------------------------------------------------

void Pathfinder::noteTraffic( const Coord3D *pos, Int radiusInCells )
{
	if (m_traffic == NULL || pos == NULL) return;
	ICoord2D c;
	worldToCell(pos, &c);							// clamps to the map
	Int r = radiusInCells;
	if (r < 0) r = 0;
	if (r > 2) r = 2;
	const Int h = m_extent.hi.y + 1;
	for (Int dx = -r; dx <= r; dx++) {
		Int x = c.x + dx;
		if (x < m_extent.lo.x || x > m_extent.hi.x) continue;
		for (Int dy = -r; dy <= r; dy++) {
			Int y = c.y + dy;
			if (y < m_extent.lo.y || y > m_extent.hi.y) continue;
			Int i = x*h + y;
			if (m_traffic[i] == 0) {
				// full: the map already knows about four thousand jammed cells, one more says nothing
				if (m_numTrafficCells >= PF_TRAFFIC_CELLS) continue;
				m_trafficCells[m_numTrafficCells++] = i;
			}
			Int v = (Int)m_traffic[i] + PF_TRAFFIC_DEPOSIT;
			m_traffic[i] = (UnsignedByte)(v > PF_TRAFFIC_MAX ? PF_TRAFFIC_MAX : v);
		}
	}
}

void Pathfinder::decayTraffic( void )
{
	if (m_traffic == NULL || m_numTrafficCells == 0) return;
	UnsignedInt now = TheGameLogic->getFrame();
	if (now - m_trafficDecayFrame < PF_TRAFFIC_DECAY_FRAMES) return;
	m_trafficDecayFrame = now;
	Int keep = 0;
	for (Int k = 0; k < m_numTrafficCells; k++) {
		Int i = m_trafficCells[k];
		Int v = ((Int)m_traffic[i] * PF_TRAFFIC_DECAY_NUM) / PF_TRAFFIC_DECAY_DEN;
		m_traffic[i] = (UnsignedByte)v;
		if (v > 0) m_trafficCells[keep++] = i;		// order preserved: the list stays deterministic
	}
	m_numTrafficCells = keep;
}

//----------------------------------------------------------------------------------------------------------

/// Knuth multiplicative on the cell, mixed with the bucket, masked to the table.
static inline Int claimSlotOf( Int cell, UnsignedInt bucket )
{
	UnsignedInt hash = (UnsignedInt)cell * 2654435761u + bucket * 40503u;
	return (Int)((hash >> 11) & (PF_CLAIM_TABLE_SIZE - 1));
}

void Pathfinder::resetClaims( void )
{
	if (m_claims == NULL) return;
	for (Int i = 0; i < PF_CLAIM_TABLE_SIZE; i++) {
		m_claims[i].m_cell = -1;
		m_claims[i].m_bucket = 0;
		m_claims[i].m_weight = 0;
	}
	if (m_claimTouch) {
		memset(m_claimTouch, 0, (m_extent.hi.x+1)*(m_extent.hi.y+1)*sizeof(UnsignedShort));
	}
}

/* The dead slot is only remembered during the walk and written after it.  Reusing the first dead
	 slot as soon as one turns up would let the same (cell, bucket) exist twice - the live copy further
	 along the window would never be found again - and the weight the search reads would then depend
	 on which of the two the probe happened to reach first.  Walking once and writing at the end gives
	 exactly what the old two passes gave: a live match anywhere wins, else the first dead slot. */
static inline void claimInto( PathClaim *claims, Int cell, UnsignedInt bucket, Int weight, UnsignedInt nowBucket )
{
	const Int base = claimSlotOf(cell, bucket);
	PathClaim *dead = NULL;
	for (Int p = 0; p < PF_CLAIM_PROBES; p++) {
		PathClaim& e = claims[(base + p) & (PF_CLAIM_TABLE_SIZE - 1)];
		if (e.m_cell == cell && e.m_bucket == bucket && e.m_weight > 0) {
			Int w = (Int)e.m_weight + weight;
			e.m_weight = (UnsignedShort)(w > 0xFFFF ? 0xFFFF : w);
			return;
		}
		if (dead == NULL && !(e.m_cell >= 0 && e.m_weight > 0 && e.m_bucket >= nowBucket))		// not still live
			dead = &e;
	}
	// the window is full of live claims: this one is simply not recorded.  Dropping it costs the
	// search a penalty it will not see, which is the harmless direction to fail in.
	if (dead == NULL) return;
	dead->m_cell = cell;
	dead->m_bucket = bucket;
	dead->m_weight = (UnsignedShort)weight;
}

void Pathfinder::addClaim( Int cell, UnsignedInt bucket, Int weight )
{
	if (m_claims == NULL || weight <= 0) return;
	claimInto(m_claims, cell, bucket, weight, TheGameLogic->getFrame() / PF_CLAIM_BUCKET_FRAMES);
}

Int Pathfinder::getClaims( Int x, Int y, UnsignedInt frame ) const
{
	if (m_claims == NULL || m_claimTouch == NULL) return 0;
	if (x < m_extent.lo.x || y < m_extent.lo.y || x > m_extent.hi.x || y > m_extent.hi.y) return 0;
	const Int cell = x*(m_extent.hi.y+1) + y;
	const UnsignedInt bucket = frame / PF_CLAIM_BUCKET_FRAMES;
	// the cheap screen: nobody has ever claimed this cell for a moment this late
	if ((UnsignedInt)m_claimTouch[cell] < bucket) return 0;
	const Int base = claimSlotOf(cell, bucket);
	for (Int p = 0; p < PF_CLAIM_PROBES; p++) {
		const PathClaim& e = m_claims[(base + p) & (PF_CLAIM_TABLE_SIZE - 1)];
		if (e.m_cell == cell && e.m_bucket == bucket) return e.m_weight;
	}
	return 0;
}

/* One sample of a plan: the cell the unit expects to be in, dilated over the body's own footprint,
	 in the bucket it expects to be there and at half strength in the two either side.  The spill is
	 not decoration - an arrival time estimated from a straight-line speed is only ever right to
	 about a bucket, and a claim with no spill prices nothing at all half the time. */
void Pathfinder::stampClaimAt( const Coord3D *pos, UnsignedInt frame, Int dilation )
{
	if (m_claims == NULL || m_claimTouch == NULL) return;
	ICoord2D c;
	worldToCell(pos, &c);
	const UnsignedInt bucket = frame / PF_CLAIM_BUCKET_FRAMES;
	const UnsignedInt nowBucket = TheGameLogic->getFrame() / PF_CLAIM_BUCKET_FRAMES;
	const Int h = m_extent.hi.y + 1;
	// the probe windows sit all over a 384 KB table: ask for every one first, so the misses overlap
	for (Int dx = -dilation; dx <= dilation; dx++) {
		Int x = c.x + dx;
		if (x < m_extent.lo.x || x > m_extent.hi.x) continue;
		for (Int dy = -dilation; dy <= dilation; dy++) {
			Int y = c.y + dy;
			if (y < m_extent.lo.y || y > m_extent.hi.y) continue;
			Int cell = x*h + y;
			prefetchLine(&m_claims[claimSlotOf(cell, bucket)]);
			if (bucket > 0) prefetchLine(&m_claims[claimSlotOf(cell, bucket-1)]);
			prefetchLine(&m_claims[claimSlotOf(cell, bucket+1)]);
		}
	}
	for (Int dx = -dilation; dx <= dilation; dx++) {
		Int x = c.x + dx;
		if (x < m_extent.lo.x || x > m_extent.hi.x) continue;
		for (Int dy = -dilation; dy <= dilation; dy++) {
			Int y = c.y + dy;
			if (y < m_extent.lo.y || y > m_extent.hi.y) continue;
			Int cell = x*h + y;
			claimInto(m_claims, cell, bucket, 2, nowBucket);
			if (bucket > 0) claimInto(m_claims, cell, bucket-1, 1, nowBucket);
			claimInto(m_claims, cell, bucket+1, 1, nowBucket);
			UnsignedShort touch = (UnsignedShort)(bucket + 1);
			if (m_claimTouch[cell] < touch) m_claimTouch[cell] = touch;
		}
	}
}

/**
 * Stamp where this unit expects to be over the next few seconds.
 *
 * Called from the unit itself, about once a second, and it always starts from where the unit
 * actually is rather than from where the path says it should be by now.  That is the whole reason
 * nothing has to be released: a claim carries the absolute bucket it was made for, so it expires
 * by being in the past, and a unit that got held up simply re-stamps later times next second.
 */
void Pathfinder::claimPathTiming( const Object *obj, Path *path )
{
	if (m_claims == NULL || obj == NULL || path == NULL) return;

	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL) return;
	const Locomotor *loco = ai->getCurLocomotor();
	if (loco == NULL) return;
	Real speed = loco->getMaxSpeedForCondition(obj->getBodyModule()->getDamageState());
	if (speed < 0.01f) return;										// world units per logic frame

	Int radius = 0;
	Bool center = true;
	getRadiusAndCenter(obj, radius, center);
	/* Capped at one cell either side, not two. A claim is read by a search deciding whether a crossing
		 is busy, and three cells of a tank's width answer that as well as five; five cost 25 table
		 writes per sample against 9, three times a sample, for every vehicle once a second, and in a
		 530-unit battle the stamping was a twentieth of the game. */
	Int dilation = radius;
	if (dilation > 1) dilation = 1;
	if (dilation < 0) dilation = 0;
	// one sample per body width: a tank stamping every cell would claim the same ground five times
	const Int stride = dilation > 0 ? dilation : 1;

	const Coord3D *myPos = obj->getPosition();
	// where on the path we actually are.  The path is a line-of-sight skeleton after optimize(),
	// so this is a handful of nodes, not a cell walk.
	PathNode *from = path->getFirstNode();
	PathNode *node;
	Real bestSqr = FLT_MAX;
	for (node = path->getFirstNode(); node; node = node->getNext()) {
		const Coord3D *p = node->getPosition();
		Real dx = p->x - myPos->x, dy = p->y - myPos->y;
		Real d = dx*dx + dy*dy;
		if (d < bestSqr) { bestSqr = d; from = node; }
	}
	if (from == NULL) return;

	const UnsignedInt now = TheGameLogic->getFrame();
	const Real horizon = speed * (Real)(PF_CLAIM_BUCKETS * PF_CLAIM_BUCKET_FRAMES);
	Coord3D cur = *myPos;
	Real travelled = 0.0f;
	Int sample = 0, stamped = 0;

	for (node = from; node; node = node->getNext()) {
		const Coord3D *to = node->getPosition();
		Real dx = to->x - cur.x, dy = to->y - cur.y;
		Real segLen = (Real)sqrt(dx*dx + dy*dy);
		if (segLen < 0.01f) { cur = *to; continue; }
		Int steps = (Int)(segLen / PATHFIND_CELL_SIZE_F) + 1;
		for (Int s = 1; s <= steps; s++) {
			Real t = (Real)s / (Real)steps;
			travelled += segLen / (Real)steps;
			if (travelled > horizon) return;
			if ((sample++ % stride) != 0) continue;
			if (++stamped > PF_CLAIM_SAMPLES_MAX) return;
			Coord3D p;
			p.x = cur.x + dx*t;
			p.y = cur.y + dy*t;
			p.z = cur.z;
			stampClaimAt(&p, now + (UnsignedInt)(travelled / speed), dilation);
		}
		cur = *to;
	}
}

/**
 * The travel speed the search now running should convert distance into time with, x256 so the
 * division in the inner loop stays integer.  Cost units per logic frame: a step of one cell is
 * COST_ORTHOGONAL, and a cell is PATHFIND_CELL_SIZE_F wide.
 */
Int Pathfinder::flowSpeedOf( const Object *obj )
{
	if (obj == NULL) return 0;
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL) return 0;
	const Locomotor *loco = ai->getCurLocomotor();
	if (loco == NULL) return 0;
	Real speed = loco->getMaxSpeedForCondition(obj->getBodyModule()->getDamageState());
	if (speed < 0.01f) return 0;
	// the sandbox plans at four fifths of top speed, because nothing ever holds top speed
	Real costPerFrame = speed * 0.8f * (Real)COST_ORTHOGONAL / PATHFIND_CELL_SIZE_F;
	Int scaled = (Int)(costPerFrame * 256.0f);
	return scaled > 0 ? scaled : 0;
}

/**
 * The whole of the flow charge for one step, so both places that expand a cell price it the same
 * way and a test can hold the three parts against each other.
 *
 * This runs once per neighbour per expansion - low millions of times in a busy frame - so the
 * common case has to be cheap.  It is: one bounds check for all three maps, then a screen in
 * front of each of them that the overwhelming majority of cells fail.  Open ground reads one byte
 * and returns.  In particular the crossing charge's division is behind the claim screen, not in
 * front of it, because nearly every cell on the map has never been claimed by anybody.
 */
Int Pathfinder::flowStepCost( Int baseCost, Int cellX, Int cellY, Int radius, UnsignedInt travelSoFar )
{
	if (cellX < m_extent.lo.x || cellY < m_extent.lo.y || cellX > m_extent.hi.x || cellY > m_extent.hi.y)
		return 0;
	const Int cell = cellX*(m_extent.hi.y+1) + cellY;
	Int extra = 0;

	/* Exempting infantry from this charge was tried and is not in: over twenty four-player matches
		 it changed not one cell of one route, so it is a branch that buys nothing.  Every class
		 pays, which is also what the sandbox does. */
	// a body of radius r needs r+0.5 cells of room; clearance counts five to the cell
	const Int need = PF_CLEARANCE_ORTHO*radius + PF_CLEARANCE_ORTHO/2;
	const Int clearance = m_clearance[cell];
	if (clearance - need < PF_CLEARANCE_SOFT)
		extra += Pathfinder_wallHugCost(baseCost, clearance, need);

	if (m_numTrafficCells > 0) {
		const Int jam = m_traffic[cell];
		if (jam > 0)
			extra += Pathfinder_trafficCost(baseCost, jam);
	}

	if (m_flowSpeed > 0 && (UnsignedInt)m_claimTouch[cell] >= m_flowNowBucket) {
		const UnsignedInt eta = m_flowNow + ((UnsignedInt)travelSoFar * 256) / (UnsignedInt)m_flowSpeed;
		const UnsignedInt bucket = eta / PF_CLAIM_BUCKET_FRAMES;
		if ((UnsignedInt)m_claimTouch[cell] >= bucket) {
			const Int base = claimSlotOf(cell, bucket);
			for (Int p = 0; p < PF_CLAIM_PROBES; p++) {
				const PathClaim& e = m_claims[(base + p) & (PF_CLAIM_TABLE_SIZE - 1)];
				if (e.m_cell == cell && e.m_bucket == bucket) {
					extra += Pathfinder_crossingCost(baseCost, e.m_weight);
					break;
				}
			}
		}
	}
	return extra;
}

void Pathfinder::beginFlowSearch( const Object *obj )
{
	m_flowNow = TheGameLogic ? TheGameLogic->getFrame() : 0;
	m_flowNowBucket = m_flowNow / PF_CLAIM_BUCKET_FRAMES;
	m_flowCosts = obj != NULL &&
								m_clearance != NULL && m_traffic != NULL && m_claims != NULL && m_claimTouch != NULL;
	m_flowSpeed = m_flowCosts ? flowSpeedOf(obj) : 0;
	// and the estimate is raised to match what the charge adds, or the search stops steering
	thePathHeuristicNum = m_flowCosts ? PF_HEURISTIC_FLOW_NUM : 3;
	thePathHeuristicDen = m_flowCosts ? PF_HEURISTIC_FLOW_DEN : 2;

	/* Momentum is a separate question from the three maps and is switched separately: it is about
		 the hull, not about the ground or the traffic on it.  A search with no object behind it - is
		 there a way at all, how far apart are these two points, where can I shoot from - has no hull
		 and charges nothing. */
	thePathTurnChassis = 0;
	thePathStartDirValid = FALSE;
	if (obj != NULL)
	{
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const Locomotor *loco = ai ? ai->getCurLocomotor() : NULL;
		if (loco != NULL)
		{
			const BodyDamageType damage = obj->getBodyModule()->getDamageState();
			const Real speed = loco->getMaxSpeedForCondition( damage );
			const Real turn = loco->getMaxTurnRate( damage, obj );
			// per frame over per frame: world units of driving in the time it takes to turn a radian,
			// which is one cost unit per world unit here
			if (speed > 0.01f && turn > 0.0001f)
				thePathTurnChassis = REAL_TO_INT_FLOOR( speed / turn );
		}

		const Real facing = obj->getOrientation();
		thePathStartDirX = (Real)Cos( facing );
		thePathStartDirY = (Real)Sin( facing );
		thePathStartDirValid = (thePathTurnChassis > 0);
	}
	// NULL, infantry and aircraft clear it, so the previous search cannot leak
	thePathPrefersRoads = objectPrefersRoads(obj);
}

/* How wide the ground is beside a point, on one side.  Half-cell steps, stopping at the first
	 position the body could not stand in.  Deliberately not the clearance map: that is a chamfer
	 distance to the nearest obstacle in any direction, so a route running along a wall reads as
	 narrow even when the whole field is open on the other side, and it is exactly that asymmetry
	 the band has to see.  Sixteen cell lookups, on a path recompute rather than every frame. */
Real Pathfinder::laneExtent( const Object *obj, const LocomotorSet& locomotorSet, PathfindLayerEnum layer,
														 const Coord3D *from, const Coord2D *dir )
{
	const Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	const Real step = PATHFIND_CELL_SIZE_F * 0.5f;
	const Real maxDist = PATHFIND_CELL_SIZE_F * (Real)PF_LANE_PROBE_CELLS;

	Real room = 0.0f;
	for (Real s = step; s <= maxDist; s += step)
	{
		Coord3D probe;
		probe.x = from->x + dir->x * s;
		probe.y = from->y + dir->y * s;
		probe.z = from->z;
		if (!validMovementPosition(isCrusher, layer, locomotorSet, &probe))
			break;
		room = s;
	}

	// the body has to fit in whatever room was found, so it only owns the part past its own radius
	if (obj)
		room -= obj->getGeometryInfo().getBoundingCircleRadius();

	return room > 0.0f ? room : 0.0f;
}


void Pathfinder::resetProfile( void )
{
	static Int64 freq = 0;
	if( freq == 0 )
		freq = Clock_Ticks_Per_Second();
	const Int64 queue = thePFTicks[ PF_QUEUE ] - thePFTicks[ PF_ZONES ];
	if( queue * 1000 > freq * 3 )
		thePFQueueOver3++;
	if( queue * 1000 > freq * 5 )
		thePFQueueOver5++;
	for( Int i = 0; i < PF_SLOTS; i++ )
	{
		// the frame that is ending is the only place the match totals can pick this up
		thePFMatchTicks[ i ] += thePFTicks[ i ];
		thePFMatchCalls[ i ] += thePFCalls[ i ];
		thePFTicks[ i ] = 0;
		thePFCalls[ i ] = 0;
	}
	thePFDepth = 0;
}

void Pathfinder::resetMatchProfile( void )
{
	for( Int i = 0; i < PF_SLOTS; i++ )
	{
		thePFMatchTicks[ i ] = 0;
		thePFMatchCalls[ i ] = 0;
	}
	thePFOutOfCells = 0;
	thePFNoPath = 0;
	thePFBlockedFrames = 0;
	thePFStuckFrames = 0;
	thePFWedgeFrames = 0;
	thePFWedgeWorst = 0;
	thePFEscapes = 0;
	thePFCrowdRepaths = 0;
	thePFDithers = 0;
	thePFQueueOver3 = 0;
	thePFQueueOver5 = 0;
	thePFQServed = 0;
	thePFQWaitSum = 0;
	thePFQWaitMax = 0;
	thePFQLate = 0;
	thePFQPeak = 0;
	thePFQFull = 0;
	thePFQCapFrames = 0;
	thePFQCellFrames = 0;
	thePFAttackSearches = 0;
	thePFAttackRepeats = 0;
}

void Pathfinder::bumpNoPath( void )
{
	thePFNoPath++;
}

void Pathfinder::bumpBlockedFrame( Bool stuck )
{
	thePFBlockedFrames++;
	if( stuck )
		thePFStuckFrames++;
}

void Pathfinder::bumpWedgeFrame( Int consecutive )
{
	thePFWedgeFrames++;
	/* And the longest any one unit was left like that, which is the number the rescue ladder is
		 promising something about: if nothing is ever ignored for longer than the ladder's own cycle,
		 this stays inside it, and if it does not, the promise is broken and the run says so. */
	Int worst = thePFWedgeWorst;
	while( consecutive > worst && !thePFWedgeWorst.compare_exchange_weak( worst, consecutive ) )
	{
		// worst now holds what another job wrote meanwhile
	}
}

void Pathfinder::bumpEscape( void )
{
	thePFEscapes++;
}

void Pathfinder::bumpCrowdRepath( void )
{
	thePFCrowdRepaths++;
}

void Pathfinder::bumpDither( void )
{
	thePFDithers++;
}

const char *Pathfinder::getMatchProfileReport( void )
{
	Int64 freq = 0;
	freq = Clock_Ticks_Per_Second();
	thePFMatchReport[ 0 ] = 0;
	Int len = 0;
	for( Int i = 0; i < PF_SLOTS; i++ )
	{
		if( thePFMatchCalls[ i ] == 0 )
			continue;
		const Real ms = freq ? (Real)(thePFMatchTicks[ i ] * 1000.0 / (double)freq) : 0.0f;
		char one[ 64 ];
		if( i >= PF_MOVECHECK )		// the count-only group starts here
			sprintf( one, "%s %dx ", thePFSlotName[ i ], thePFMatchCalls[ i ] );
		else
			sprintf( one, "%s %dx/%.0f ", thePFSlotName[ i ], thePFMatchCalls[ i ], ms );
		Int oneLen = strlen( one );
		if( len + oneLen >= (Int)sizeof( thePFMatchReport ) - 1 )
			break;
		strcpy( thePFMatchReport + len, one );
		len += oneLen;
	}
	if( len < (Int)sizeof( thePFMatchReport ) - 192 )
		sprintf( thePFMatchReport + len,
						 "| nopath %d outofcells %d blocked %d stuck %d wedge %d worst %d escape %d repath %d dither %d queueover3ms %d queueover5ms %d",
						 thePFNoPath, thePFOutOfCells, thePFBlockedFrames.load(), thePFStuckFrames.load(),
						 thePFWedgeFrames.load(), thePFWedgeWorst.load(), thePFEscapes, thePFCrowdRepaths.load(), thePFDithers.load(),
						 thePFQueueOver3, thePFQueueOver5 );
	len = strlen( thePFMatchReport );
	if( len < (Int)sizeof( thePFMatchReport ) - 160 )
		sprintf( thePFMatchReport + len,
						 " | queued %d wait %.1f longest %d late %d peak %d full %d capped %d cellcapped %d",
						 thePFQServed, thePFQServed ? (double)thePFQWaitSum / thePFQServed : 0.0, thePFQWaitMax,
						 thePFQLate, thePFQPeak, thePFQFull, thePFQCapFrames, thePFQCellFrames );
	len = strlen( thePFMatchReport );
	if( thePFQHumanServed > 0 && len < (Int)sizeof( thePFMatchReport ) - 48 )
		sprintf( thePFMatchReport + len, " human %d humanlongest %d", thePFQHumanServed, thePFQHumanWaitMax );
	len = strlen( thePFMatchReport );
	if( thePFAttackSearches > 0 && len < (Int)sizeof( thePFMatchReport ) - 48 )
		sprintf( thePFMatchReport + len, " attacksearch %d again %d", thePFAttackSearches, thePFAttackRepeats );
	len = strlen( thePFMatchReport );
	const FlowFieldEngine *flow = ( TheAI && TheAI->pathfinder() ) ? TheAI->pathfinder()->m_flowField : NULL;
	if( flow && flow->isReady() && len < (Int)sizeof( thePFMatchReport ) - 128 )
		sprintf( thePFMatchReport + len, " | flow hits %u misses %u expansions %u refreshes %u fullmap %u clusters %u",
						 flow->getCacheHits(), flow->getCacheMisses(), flow->getFieldExpansions(), flow->getFieldRefreshes(),
						 flow->getFullMapBuilds(), flow->getTotalWork() );
	return thePFMatchReport;
}

const char *Pathfinder::getProfileReport( void )
{
	Int64 freq = 0;
	freq = Clock_Ticks_Per_Second();
	thePFReport[ 0 ] = 0;
	Int len = 0;
	for( Int i = 0; i < PF_SLOTS; i++ )
	{
		if( thePFCalls[ i ] == 0 )
			continue;
		const Real ms = freq ? (Real)(thePFTicks[ i ] * 1000.0 / (double)freq) : 0.0f;
		char one[ 64 ];
		if( i >= PF_MOVECHECK )		// the count-only group starts here
			sprintf( one, "%s %dx ", thePFSlotName[ i ], thePFCalls[ i ] );
		else
			sprintf( one, "%s %dx/%.1f ", thePFSlotName[ i ], thePFCalls[ i ], ms );
		Int oneLen = strlen( one );
		if( len + oneLen >= (Int)sizeof( thePFReport ) - 1 )
			break;
		strcpy( thePFReport + len, one );
		len += oneLen;
	}
	return thePFReport;
}


void Pathfinder::reset( void )
{
	dropSuspendedSearch();		// while its cells still exist
	m_shutInGoals.clear();
	clearLoadedSearch();
	m_loadedQueueLine.clear();
	m_loadedInfoCells.clear();
	m_infoCellsFromSave = FALSE;
	m_loadedCellGround.clear();
	m_loadedCellObstacles.clear();
	m_loadedCellLayers.clear();
	m_cellGroundFromSave = FALSE;
	m_queueOwnerID = INVALID_ID;
	m_unitCells.clear();
	m_unitMapFromSave = FALSE;
	for (TakenCells& kept : m_takenCells)
		kept = TakenCells();
	m_oldestTakenCells = 0;
	m_probeBestDistSqr = 0x7FFFFFFF;
	frameToShowObstacles = 0;
	DEBUG_LOG(("Pathfind cell is %d bytes, PathfindCellInfo is %d bytes\n", sizeof(PathfindCell), sizeof(PathfindCellInfo)));

	if (m_blockOfMapCells) {
		delete []m_blockOfMapCells;
		m_blockOfMapCells = NULL;
	}
	if (m_map) {
		delete [] m_map;
		m_map = NULL;
	}
	freeFlowMaps();
	freeRoadBlocks();
	if (m_flowField)
		m_flowField->reset();
	m_flowCosts = false;
	m_flowSpeed = 0;

	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		m_layers[i].reset();
	}

	// reset the pathfind grid
	m_extent.lo.x=m_extent.lo.y=m_extent.hi.x=m_extent.hi.y=0;
	m_logicalExtent.lo.x=m_logicalExtent.lo.y=m_logicalExtent.hi.x=m_logicalExtent.hi.y=0;
	m_openList = NULL;
	m_closedList = NULL;

	m_ignoreObstacleID = INVALID_ID;
	m_ignoreUnderConstruction = false;
	m_isTunneling = false;

	m_moveAlliesDepth = 0;
	for (i=0; i<MOVE_ALLIES_MAX_DEPTH; i++) {
		m_moveAlliesObjects[i] = INVALID_ID;
	}

	// pathfind grid cells have not been classified yet
	m_isMapReady = false;
	m_cumulativeCellsAllocated = 0;
	m_queueCellBudget = PATHFIND_CELLS_PER_FRAME;
	m_lastSearchRestricted = false;

	debugPathPos.x = 0.0f;
	debugPathPos.y = 0.0f;
	debugPathPos.z = 0.0f;

	if (debugPath)
		debugPath->deleteInstance();

	debugPath = NULL;
	m_frameToShowObstacles = 0;

	m_humanQueue.clear();
	m_computerQueue.clear();
	m_isQueuedForPath.clear();

	m_numWallPieces = 0;
	for (i=0; i<MAX_WALL_PIECES; ++i)
	{
		m_wallPieces[i] = INVALID_ID;
	}

	if (TheAI && TheAI->getAiData()) {
		m_wallHeight = TheAI->getAiData()->m_wallHeight;
	}
	else
	{
		m_wallHeight = 0.0f;
	}
	m_zoneManager.reset();
}

/** 
 * Adds a piece of a wall. 
 */
void Pathfinder::addWallPiece(Object *wallPiece)
{
	if (m_numWallPieces<MAX_WALL_PIECES-1) {
		m_wallPieces[m_numWallPieces] = wallPiece->getID();
		m_numWallPieces++;
	}
}

/**
 * Removes a piece of a wall
 */
void Pathfinder::removeWallPiece(Object *wallPiece)
{

	// sanity
  if( wallPiece == NULL )
		return;

	// find entry
	for( Int i = 0; i < m_numWallPieces; ++i )
	{

		// match by id
		if( m_wallPieces[ i ] == wallPiece->getID() )
		{

			// put the last id in the wall piece array here
			m_wallPieces[ i ] = m_wallPieces[ m_numWallPieces - 1 ];

			// we now have one less entry
			m_numWallPieces--;

			// all done
			return;

		}  // end if

	}  // end for, i

}  // end removeWallPiece

/** 
 * Checks if a point is on the wall. 
 */
Bool Pathfinder::isPointOnWall(const Coord3D *pos)
{
	if (m_numWallPieces==0) return false;
	if (m_layers[LAYER_WALL].isUnused()) return false;
	PathfindLayerEnum layer = (PathfindLayerEnum)LAYER_WALL;
	PathfindCell *cell = getCell(layer, pos);
	// make sure the layer matches, since getCell can return ground layer cells if the pos is 'off' the bridge/wall
	if (cell && cell->getLayer() == layer) {
		if (cell->getType() == PathfindCell::CELL_CLEAR) {
			return true;
		}
	}
	return false;
}

/** 
 * Adds a bridge & returns the layer. 
 */
PathfindLayerEnum Pathfinder::addBridge(Bridge *theBridge)
{
	Int layer = LAYER_GROUND+1;
	while (layer<=LAYER_WALL) {
		if (m_layers[layer].isUnused()) {
			if (m_layers[layer].init(theBridge, (PathfindLayerEnum)layer) ) {
				return (PathfindLayerEnum)layer;
			}
			DEBUG_LOG(("WARNING: Bridge failed to init in pathfinder\n"));
			return LAYER_GROUND; // failed to init, usually cause off of the map.  jba.
		}
		layer++;
	}
	DEBUG_CRASH(("Ran out of bridge layers."));
	return LAYER_GROUND;
}

/** 
 * Updates an object's layer, making sure the object is actually on the bridge first. 
 */
void Pathfinder::updateLayer(Object *obj, PathfindLayerEnum layer)
{
	if (layer != LAYER_GROUND) {
		if (!TheTerrainLogic->objectInteractsWithBridgeLayer(obj, layer)) {
			layer = LAYER_GROUND;
		}
	}
	//DEBUG_LOG(("Object layer is %d\n", layer));
	obj->setLayer(layer);
}

/** 
 * Classify the cells under the given object
 * If 'insert' is true, object is being added 
 * If 'insert' is false, object is being removed 
 */
void Pathfinder::classifyFence( Object *obj, Bool insert )
{	
	const Coord3D *pos = obj->getPosition();
  Real angle = obj->getOrientation();
 
 	Real halfsizeX = obj->getTemplate()->getFenceWidth()/2;
 	Real halfsizeY = PATHFIND_CELL_SIZE_F/10.0f;
 	Real fenceOffset = obj->getTemplate()->getFenceXOffset();

 	Real c = (Real)Cos(angle);
 	Real s = (Real)Sin(angle);
 		
 	const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
 	Real ydx = s * STEP_SIZE;
 	Real ydy = -c * STEP_SIZE;
 	Real xdx = c * STEP_SIZE;
 	Real xdy = s * STEP_SIZE;

 	Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
 	Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

 	Real tl_x = pos->x - fenceOffset*c - halfsizeY*s;
 	Real tl_y = pos->y + halfsizeY*c - fenceOffset*s;

	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	// hi was left holding whatever was on the stack, and the loop below only ever raises
	// it - so the zone update below covered a random rectangle
	cellBounds.hi.x = REAL_TO_INT_CEIL((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi.y = REAL_TO_INT_CEIL((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	Bool didAnything = false;

 	for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
 	{
 		Real x = tl_x;
 		Real y = tl_y;
 		for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
 		{
 			Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
 			Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);
 			if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
 			{
 				if (insert) {
 					ICoord2D pos;
 					pos.x = cx;
 					pos.y = cy;
					if (m_map[cx][cy].setTypeAsObstacle( obj, true, pos )) {
						didAnything = true;
 						m_map[cx][cy].clearZone();
					}
 				}
				else {
					if (m_map[cx][cy].removeObstacle(obj)) {
						didAnything = true;
 						m_map[cx][cy].clearZone();
					}
				}
				if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 				if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 				if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 				if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
 			} 			
 		}
 	}
	if (didAnything) {
		m_zoneManager.markZonesDirty( insert );
		m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);
		markClearanceDirty();
		if (TheApocalypseDirector->isActive())
			TheApocalypseDirector->noteGroundChange(cellBounds);		// the Apocalypse dead's flow field
	}
#if 0 
	// Perhaps it would make more sense to use the iteratecellsalongpath() provided in this class,
	// but this way works well and is very traceable
	// neither one is true Bresenham
	// this one assumes zero fence thickness

	const Coord3D *fencePos = obj->getPosition();
	Coord3D fenceNorm;
	obj->getUnitDirectionVector2D( fenceNorm );
	Coord3D halfLength = fenceNorm;
	halfLength.scale( obj->getGeometryInfo().getMajorRadius() );

	Coord3D head = *fencePos;
	head.add( &halfLength );
	Coord3D tail = *fencePos;
	tail.sub( &halfLength );

	Real stepLength = 1.0f / ((halfLength.length()*2.0f) / PATHFIND_CELL_SIZE_F);
	IRegion2D fenceBounds;
	fenceBounds.lo.x = m_extent.hi.x;
	fenceBounds.lo.y = m_extent.hi.y;
	fenceBounds.hi.x = m_extent.lo.x;
	fenceBounds.hi.y = m_extent.lo.y;
	Bool touchedFence = FALSE;

	for ( Real t = 0.0f; t <= 1.0f; t += stepLength )
	{
		Real lengthWalk_x = (head.x * t) + (tail.x * (1.0f-t));
		Real lengthWalk_y = (head.y * t) + (tail.y * (1.0f-t));

		Int cx = REAL_TO_INT_FLOOR( lengthWalk_x / PATHFIND_CELL_SIZE_F );
		Int cy = REAL_TO_INT_FLOOR( lengthWalk_y / PATHFIND_CELL_SIZE_F );
		if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
		{
			if (insert) {
				ICoord2D pos = { cx, cy };
				m_map[cx][cy].setTypeAsObstacle( obj, true, pos );
			}
			else
				m_map[cx][cy].removeObstacle(obj);
			if (cx < fenceBounds.lo.x) fenceBounds.lo.x = cx;
			if (cy < fenceBounds.lo.y) fenceBounds.lo.y = cy;
			if (cx > fenceBounds.hi.x) fenceBounds.hi.x = cx;
			if (cy > fenceBounds.hi.y) fenceBounds.hi.y = cy;
			touchedFence = TRUE;
		}
	}
	if (touchedFence && m_flowField)
		m_flowField->onDirtyRegion(m_map, m_layers, fenceBounds, m_clearance);
#endif

}

void Pathfinder::reclassifyObjectFootprint( Object *obj )
{
	if (m_flowField)
		m_flowField->beginDirtyBatch();
	removeObjectFromPathfindMap( obj );
	addObjectToPathfindMap( obj );
	if (m_flowField)
		m_flowField->endDirtyBatch();
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void Pathfinder::classifyObjectFootprint( Object *obj, Bool insert )
{
	PathProfile pfProfile( PF_FOOTPRINT );
	if (obj->isKindOf(KINDOF_MINE)) {
		return;  // don't pathfind around mines.
	}

	if (obj->isKindOf(KINDOF_PROJECTILE)) {
		return;  // don't care about projectiles.
	}

	if (obj->isKindOf(KINDOF_BRIDGE_TOWER)) {
		return;  // It is important to not abuse bridge towers.
	}

	if (obj->getTemplate()->getFenceWidth() > 0.0f) 
	{
		if (!obj->isKindOf(KINDOF_DEFENSIVE_WALL))
		{
			classifyFence(obj, insert);
			return;
		}
	}

	if (!insert) {
		// Just in case, remove the object.  Remove checks that the object has been added before
		// removing, so it's safer to just remove it, as by the time some units "die", they've become
		// lifeless immobile husks of debris, but we still need to remove them.  jba.

    if ( obj->isKindOf( KINDOF_BLAST_CRATER ) ) // since these footprints are permanent, never remove them
      return;


		removeUnitFromPathfindMap(obj);
		if (obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL)) { 
			if (!m_layers[LAYER_WALL].isUnused()) {
				Int i;
				ObjectID curID = obj->getID();
				for (i=0; i<m_numWallPieces; i++) {
					if (curID == m_wallPieces[i]) {
						m_wallPieces[i]=INVALID_ID;
					}
				}
				// Kill anybody on the wall.
				Object *obj;
				for (obj = TheGameLogic->getFirstObject(); obj; obj=obj->getNextObject()) {
					if (obj->getLayer() == LAYER_WALL) {
						if (m_layers[LAYER_WALL].isPointOnWall(&curID, 1, obj->getPosition())) 
						{
							// The object fell off the wall.
							// Destroy it.
							DamageInfo extraDamageInfo;
							extraDamageInfo.in.m_damageType = DAMAGE_FALLING;
							extraDamageInfo.in.m_deathType = DEATH_SPLATTED;
							extraDamageInfo.in.m_sourceID = obj->getID();
							extraDamageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
							obj->attemptDamage(&extraDamageInfo);
						}
					}
				}
				// recalc the wall.
				dropSuspendedSearch();		// its cells are reset, infos and all
				m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
			}
		}
	}
	if (!obj->isKindOf(KINDOF_STRUCTURE)) {
		return;  // Only path around structures.
	}
	if (obj->isMobile()) {
		return; // mobile aren't obstacles.
	}
	/// For now, all small objects will not be obstacles
	if (obj->getGeometryInfo().getIsSmall()) {
		return;
	}

	if (obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F && ( ! obj->isKindOf( KINDOF_BLAST_CRATER ) ) ) 
  {
		return; // Don't add bounds that are up in the air.... unless a blast crater wants to do just that
	}
	internal_classifyObjectFootprint(obj, insert);
}

void Pathfinder::internal_classifyObjectFootprint( Object *obj, Bool insert )
{
	IRegion2D cellBounds;
	const Coord3D *pos = obj->getPosition();
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi = cellBounds.lo;

	switch(obj->getGeometryInfo().getGeomType())
	{
		case GEOMETRY_BOX:
		{
			m_zoneManager.markZonesDirty( insert );
      
			Real angle = obj->getOrientation();

			Real halfsizeX = obj->getGeometryInfo().getMajorRadius();
			Real halfsizeY = obj->getGeometryInfo().getMinorRadius();

			Real c = (Real)Cos(angle);
			Real s = (Real)Sin(angle);
				
			const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
			Real ydx = s * STEP_SIZE;
			Real ydy = -c * STEP_SIZE;
			Real xdx = c * STEP_SIZE;
			Real xdy = s * STEP_SIZE;

			Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
			Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

			Real tl_x = pos->x - halfsizeX*c - halfsizeY*s;
			Real tl_y = pos->y + halfsizeY*c - halfsizeX*s;

			for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
			{
				Real x = tl_x;
				Real y = tl_y;
				for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
				{
					Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
					Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);

					if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
					{
						if (insert) {
							ICoord2D pos;
							pos.x = cx;
							pos.y = cy;
							if (m_map[cx][cy].setTypeAsObstacle( obj, false, pos )) {
 								m_map[cx][cy].clearZone();
							}
						}
						else {
							if (m_map[cx][cy].removeObstacle(obj)) {
 								m_map[cx][cy].clearZone();
							}
						}
 						if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 						if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 						if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 						if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
					}
				}
			}
		}
		break;

		case GEOMETRY_SPHERE:	// not quite right, but close enough
		case GEOMETRY_CYLINDER:
		{
			m_zoneManager.markZonesDirty( insert );
			// fill in all cells that overlap as obstacle cells
			/// @todo This is a very inefficient circle-rasterizer
			ICoord2D topLeft, bottomRight;
			Coord2D center, delta;
			Real radius = obj->getGeometryInfo().getMajorRadius();
			Real r2, size;

			topLeft.x = REAL_TO_INT_FLOOR(0.5f + (pos->x - radius)/PATHFIND_CELL_SIZE_F)-1;
			topLeft.y = REAL_TO_INT_FLOOR(0.5f + (pos->y - radius)/PATHFIND_CELL_SIZE_F)-1;
			size = (radius/PATHFIND_CELL_SIZE_F);
			center.x = (pos->x/PATHFIND_CELL_SIZE_F);
			center.y = (pos->y/PATHFIND_CELL_SIZE_F);

			size += 0.4f;
			r2 = size*size;

			bottomRight.x = topLeft.x + 2*size + 2;
			bottomRight.y = topLeft.y + 2*size + 2;

			for( int j = topLeft.y; j < bottomRight.y; j++ )
			{
				for( int i = topLeft.x; i < bottomRight.x; i++ )
				{
					delta.x = i+0.5f - center.x;
					delta.y = j+0.5f - center.y;

					if (delta.x*delta.x + delta.y*delta.y <= r2)
					{
						if (i >= 0 && j >= 0 && i < m_extent.hi.x && j < m_extent.hi.y)
						{
							if (insert) {
								ICoord2D pos;
								pos.x = i;
								pos.y = j;
								if (m_map[i][j].setTypeAsObstacle( obj, false, pos )) {
 									m_map[i][j].clearZone();
								}
							}
							else {
								if (m_map[i][j].removeObstacle(obj)) {
 									m_map[i][j].clearZone();
								}
							}
 							if (cellBounds.lo.x>i) cellBounds.lo.x = i;
 							if (cellBounds.lo.y>j) cellBounds.lo.y = j;
 							if (cellBounds.hi.x<i) cellBounds.hi.x = i;
 							if (cellBounds.hi.y<j) cellBounds.hi.y = j;
						}
					}
				} // for i
			} // for j
		} // cylinder
		break;
	} // switch
	m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);
	markClearanceDirty();
	if (m_flowField)
		m_flowField->onDirtyRegion(m_map, m_layers, cellBounds, m_clearance);
	// the Apocalypse dead walk a field laid over this ground; the pinched marks below reach two cells out
	if (TheApocalypseDirector->isActive()) {
		IRegion2D changed = cellBounds;
		changed.lo.x -= 2;
		changed.lo.y -= 2;
		changed.hi.x += 2;
		changed.hi.y += 2;
		TheApocalypseDirector->noteGroundChange(changed);
	}

	Int i, j;
	cellBounds.lo.x -= 2;
	cellBounds.lo.y -= 2;
	cellBounds.hi.x += 2;
	cellBounds.hi.y += 2;
	if (cellBounds.lo.x < m_extent.lo.x) {
		cellBounds.lo.x = m_extent.lo.x;
	}
	if (cellBounds.lo.y < m_extent.lo.y) {
		cellBounds.lo.y = m_extent.lo.y;
	}
	if (cellBounds.lo.y < m_extent.lo.y) {
		cellBounds.lo.y = m_extent.lo.y;
	}
	if (cellBounds.hi.x > m_extent.hi.x) {
		cellBounds.hi.x = m_extent.hi.x;
	}
	if (cellBounds.hi.y > m_extent.hi.y) {
		cellBounds.hi.y = m_extent.hi.y;
	}



	// Expand building bounds 1 cell.
#define no_EXPAND_ONE_CELL
#ifdef EXPAND_ONE_CELL
	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			if (!insert) {
				if (m_map[i][j].getType() == PathfindCell::CELL_IMPASSABLE) {
					m_map[i][j].setType(PathfindCell::CELL_CLEAR);
				}
				m_map[i][j].setPinched(false);
			}
			if (!insert) {
				if (m_map[i][j].isObstaclePresent(obj->getID())) {
					m_map[i][j].removeObstacle( obj );
				}
				continue;
			}
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Bool obstacleAdjacent = false;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (l==j)) continue;
						if ((k!=i) && (l!=j)) continue;
						if (m_map[k][l].getType()!=PathfindCell::CELL_CLEAR)) {	
							objectAdjacent = true;
							break;
						}

					}
				}
				if (obstacleAdjacent) {
					m_map[i][j].setPinched(true);
				}
				// If the total open cells are < 2
			}
		}
	}	 

	if (insert) {
		for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
		{
			for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
			{
				if (m_map[i][j].getPinched() && m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
					ICoord2D pos;
					pos.x = i;
					pos.y = j;
					m_map[i][j].setTypeAsObstacle( obj, false, pos );
					//m_map[i][j].setType(PathfindCell::CELL_CLIFF);
					m_map[i][j].setPinched(false);
				}
			}
		}
	}
#endif



	if (!insert) {
		for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
		{
			for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
			{
				if (m_map[i][j].getType()==PathfindCell::CELL_IMPASSABLE) {
					m_map[i][j].setType(PathfindCell::CELL_CLEAR);
				}
			}
		}
	}
	// Check for pinched cells, and close them off.

	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			m_map[i][j].setPinched(false);
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Int totalCount = 0;
				Int orthogonalCount = 0;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (j==l)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							totalCount++;
							if ((k==i) || (l==j)) {
								orthogonalCount++;
							}
						}

					}
				}
				// If the total open cells are < 2 or total cells < 4, we are pinched.
				if (orthogonalCount<2 || totalCount<4) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}

	//
	// A pass here used to promote every pinched-but-clear cell to CELL_IMPASSABLE.  Pinched
	// cells already cannot be pathed through, so the promotion bought nothing - but it is
	// permanent, and it also blocks building, so a footprint change could quietly wall off
	// the ground around a structure for the rest of the match.
	//

	// Expand building bounds 1 cell.
#define MARK_BORDER_PINCHED
#ifdef MARK_BORDER_PINCHED
	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Bool objectAdjacent = false;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (l==j)) continue;
						if ((k!=i) && (l!=j)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_OBSTACLE) {	
							objectAdjacent = true;
							break;
						}

					}
				}
				if (objectAdjacent) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}	
#endif



}

/**
 * Classify the given map cell as WATER, CLIFF, etc.
 * Note that this does NOT classify cells as OBSTACLES. 
 * OBSTACLE cells are classified only via objects.
 * @todo optimize this - lots of redundant computation
 */
void Pathfinder::classifyMapCell( Int i, Int j , PathfindCell *cell)
{
	Coord3D topLeftCorner, bottomRightCorner;


	Bool hasObstacle =  (cell->getType() == PathfindCell::CELL_OBSTACLE) ;

	topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F;

	topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F;

	cell->setPinched(false);

	PathfindCell::CellType type = PathfindCell::CELL_CLEAR;
	if (TheTerrainLogic->isCliffCell(topLeftCorner.x, topLeftCorner.y))
	{
		type = PathfindCell::CELL_CLIFF;
	}

	//
	// If any corners are underwater, deeper than the map lets units wade, this is a water cell
	//
	if (TheTerrainLogic->isTooDeepToWade( topLeftCorner.x, topLeftCorner.y ) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isTooDeepToWade( topLeftCorner.x, bottomRightCorner.y) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isTooDeepToWade( bottomRightCorner.x, bottomRightCorner.y ) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isTooDeepToWade( bottomRightCorner.x, topLeftCorner.y ) ) type = PathfindCell::CELL_WATER;

	if (hasObstacle) {
		type =  PathfindCell::CELL_OBSTACLE;
	}
	cell->setType( type );
	cell->releaseInfo();
}

/**
 * Set up for a new map.
 */
void Pathfinder::newMap( void )
{
	dropSuspendedSearch();
	m_wallHeight = TheAI->getAiData()->m_wallHeight; // may be updated by map.ini.
	Region3D terrainExtent;
	TheTerrainLogic->getMaximumPathfindExtent( &terrainExtent );
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(terrainExtent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(terrainExtent.hi.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(terrainExtent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.y = REAL_TO_INT_FLOOR(terrainExtent.hi.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x--;
	bounds.hi.y--;
	Bool dataAllocated = false;
	if (m_extent.hi.x==bounds.hi.x && m_extent.hi.y==bounds.hi.y) {
		if (m_blockOfMapCells != NULL && m_map!=NULL) {
			dataAllocated = true;
		}
	}
	// For map load from file, we have to call newMap twice to do sequencing issues.
	// so the second time through, dataAllocated==TRUE, so we skip the allocate.
	if (!dataAllocated) {
		m_extent = bounds;
		DEBUG_ASSERTCRASH(m_map == NULL, ("Can't reallocate pathfind cells."));
 		m_zoneManager.allocateBlocks(m_extent);
		// Allocate cells.
		m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[(bounds.hi.x+1)*(bounds.hi.y+1)];
		m_map = MSGNEW("PathfindMapCells") PathfindCellP[bounds.hi.x+1];
		Int i;
		for (i=0; i<=bounds.hi.x; i++) {
			m_map[i] = &m_blockOfMapCells[i*(bounds.hi.y+1)];
		}
		for (i=0; i<LAYER_LAST; i++) {
			if (!m_layers[i].isUnused()) {
				m_layers[i].allocateCells(&m_extent);
			}
		}
		if (m_numWallPieces>0) {
			m_layers[LAYER_WALL].init(NULL, LAYER_WALL);
			m_layers[LAYER_WALL].allocateCellsForWallLayer(&m_extent, m_wallPieces, m_numWallPieces);
		}
	}
	allocateFlowMaps();
	classifyMap();
	// Add existing objects.  Not a plan still waiting for its builder: it goes down with the first
	// percent of work (Object::setConstructionPercent), and a loaded game, which comes through here,
	// walled its builder out of a site the game that was saved still walked across.
	Object *obj;
	for( obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if( Object_isAwaitingBuilder( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ), obj->getConstructionPercent() ) )
			continue;
		classifyObjectFootprint(obj, true);
	}

	// only now does the map hold the buildings, and clearance is a measure of the buildings
	buildClearance();
	if (m_flowField)
		m_flowField->initFromMap(m_map, m_layers, m_extent, m_clearance);

	m_isMapReady = true;
}

/**
 * Classify all cells in grid as obstacles, etc.
 */
void Pathfinder::classifyMap(void)
{
	dropSuspendedSearch();		// cell->reset() below takes the infos out from under its lists

	Int i, j;
	// for now, sample cell corners and classify cell accordingly
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			classifyMapCell( i, j, &m_map[i][j]);
		}
	}
#if 1
	// Expand all cliff cells one step (mark pinched)
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() & PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);	
						}

					}
				}
			}
		}
	}
	// Convert pinched to cliff.
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getPinched()) {
				if (m_map[i][j].getType()==PathfindCell::CELL_CLEAR) {
					m_map[i][j].setType(PathfindCell::CELL_CLIFF);
				}
			}
		}
	}
	// Add a border of pinched cells to cliffs.
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() & PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);	
						}

					}
				}
			}
		}
	}
#endif
	for (i=0; i<LAYER_LAST; i++) {
		if (!m_layers[i].isUnused()) {
			m_layers[i].classifyCells();
		}
	}
	if (!m_layers[LAYER_WALL].isUnused()) {
		m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
	}
	m_zoneManager.calculateZones(m_map, m_layers, m_extent);
	stampRoads();
}


/**
 * Force pathfind map recomputation.
 */
void Pathfinder::forceMapRecalculation( void )
{
	classifyMap( );
	buildClearance( );
}

/**
 * Show all cells touched in the last search
 */
void Pathfinder::debugShowSearch(  Bool pathFound  )
{
	if (!TheGlobalData->m_debugAI) {
		return;
	}
#if defined _DEBUG || defined _INTERNAL
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);

	// show all explored cells for debugging
	PathfindCell *s;

		
	RGBColor color;
	color.red = color.blue = color.green = 1;
	if (!pathFound) {
		addIcon(NULL, 0, 0, color);	 // erase.
	}

	for( s = m_openList; s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.green = 0;
		color.blue = 1;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer() ) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, 200, color);
	}

	for( s = m_closedList; s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.blue = 1;
		color.green = 0;
		if (!pathFound)	color.blue = 0;

		Int length=200;
		if (!pathFound) 
			length *= 2;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer()) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, length, color);
	}
#endif
}

Locomotor* Pathfinder::chooseBestLocomotorForPosition(PathfindLayerEnum layer, LocomotorSet* locomotorSet, const Coord3D* pos )
{
	Int x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);
	PathfindCell* cell = getCell(layer, x, y );
	// off the map? call it CELL_CLEAR...
	PathfindCell::CellType celltype = cell ? cell->getType() : PathfindCell::CELL_CLEAR;

	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(celltype);
	return locomotorSet->findLocomotor(acceptableSurfaces);
}

/*static*/ LocomotorSurfaceTypeMask Pathfinder::validLocomotorSurfacesForCellType(PathfindCell::CellType t)
{
	if (t == PathfindCell::CELL_OBSTACLE) {
		return LOCOMOTORSURFACE_AIR;
	}
	if (t == PathfindCell::CELL_IMPASSABLE) {
		return LOCOMOTORSURFACE_AIR;
	}
	if (t == PathfindCell::CELL_BRIDGE_IMPASSABLE) {
		return LOCOMOTORSURFACE_AIR;
	}
	if (t==PathfindCell::CELL_CLEAR) {
		return LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR;
	}
	if (t == PathfindCell::CELL_WATER) {
		return LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_AIR;
	}
	if (t == PathfindCell::CELL_RUBBLE) {
		return LOCOMOTORSURFACE_RUBBLE | LOCOMOTORSURFACE_AIR;
	}
	if ( (t == PathfindCell::CELL_CLIFF) ) {
		return LOCOMOTORSURFACE_CLIFF | LOCOMOTORSURFACE_AIR;
	}
	return NO_SURFACES;
}

//
// Return true if we can move onto this position
//
Bool Pathfinder::validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos)
{
	Int x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);

	PathfindCell *toCell = NULL;
	toCell = getCell( layer, x, y );

	if (toCell == NULL)
		return false;
	if (toCell->getType()==PathfindCell::CELL_OBSTACLE) return true;
	if (toCell->getType()==PathfindCell::CELL_IMPASSABLE) return true;
	if (toCell->getLayer()!=LAYER_GROUND && toCell->getLayer() == PathfindCell::CELL_CLEAR) {
		return true; 
	}
	// check validity of destination cell
	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(toCell->getType());
	if ((locomotor->getLegalSurfaces() & acceptableSurfaces) == 0)
		return false;
	return true;
}

//
// Releases the cells on the open & closed lists.
//
void Pathfinder::cleanOpenAndClosedLists(void) {
	m_probeBestDistSqr = 0x7FFFFFFF;	// a new search gets a fresh probe budget
	PathfindCell::setOpenListSeed( NULL );
	Int count = 0;
	if (m_openList) {
		count += PathfindCell::releaseOpenList(m_openList);
		m_openList = NULL;
	}		 
	if (m_closedList) {
		count += PathfindCell::releaseClosedList(m_closedList);
		m_closedList = NULL;
	}		 
	m_cumulativeCellsAllocated += count;
//#ifdef _DEBUG
#if 0
	// Check for dangling cells.
	for( int j=0; j<=m_extent.hi.y; j++ )
		for( int i=0; i<=m_extent.hi.x; i++ )
			if (m_map[ i ][ j ].hasInfo()) {
				DEBUG_ASSERTCRASH((m_map[i][j].getXIndex()==i && m_map[i][j].getYIndex()==j), ("Wrong cell coordinates"));
				Bool needInfo = (m_map[ i ][ j ].getType() == PathfindCell::CELL_OBSTACLE);
				if (m_map[i][j].isAircraftGoal()) {
					needInfo = true;
				}
				if (m_map[i][j].getFlags() != PathfindCell::NO_UNITS)  {
					needInfo = true;
				}				
				if (!needInfo) {
					DEBUG_LOG(("leaked cell %d, %d\n", m_map[i][j].getXIndex(), m_map[i][j].getYIndex()));
					m_map[i][j].releaseInfo();
				}
				DEBUG_ASSERTCRASH((needInfo), ("Minor temporary memory leak - Extra cell allocated.  Tell JBA steps if repeatable."));
			};
	//DEBUG_LOG(("Pathfind used %d cells.\n", count));
#endif
//#endif

}

/// the main search ended: its lists go back, and the cells it charged to earlier frames are not
/// charged again to this one
void Pathfinder::closeSearch( void )
{
	cleanOpenAndClosedLists();
	m_cumulativeCellsAllocated -= m_search.credited;
	m_search.credited = 0;
	m_search.owner = INVALID_ID;
}

/// a stopped search nobody is going to want, or one whose cells are about to be reclassified
void Pathfinder::dropSuspendedSearch( void )
{
	if (m_search.owner == INVALID_ID)
		return;
	if (m_search.done) {
		if (m_search.result)
			m_search.result->deleteInstance();
		m_search.result = NULL;
		m_search.done = FALSE;
		m_search.owner = INVALID_ID;
		return;
	}
	m_isTunneling = false;
	closeSearch();
	m_search.goalCell->releaseInfo();
}

/** Another search is about to use the open and closed lists while a stopped one still has its
	* cells on them.  So the stopped one is finished now, past the frame's budget by another frame's
	* cells at most, and the answer, a part of the route when those did not do, is kept for its unit's
	* next turn in the queue.  With ten thousand units fighting, finishing whatever was left of a long
	* one cost 14 ms of a single tick.  A unit that no longer wants that answer - gone, asking for
	* somewhere else, or itself the one asking now - just loses the search. */
void Pathfinder::settleSuspendedSearch( void )
{
	if (m_search.owner == INVALID_ID || m_search.done)
		return;
	Object *obj = TheGameLogic->findObjectByID( m_search.owner );
	AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : NULL;
	const Coord3D *wanted = ai ? ai->friend_getRequestedDestination() : NULL;
	if (ai == NULL || !ai->isWaitingForPath() || m_search.owner == m_queueOwnerID ||
			wanted->x != m_search.rawTo.x || wanted->y != m_search.rawTo.y) {
		dropSuspendedSearch();
		return;
	}
	const ObjectID owner = m_search.owner;
	const ObjectID ignoreID = m_ignoreObstacleID;
	const Bool ignoreSites = m_ignoreUnderConstruction;
	const Bool restricted = m_lastSearchRestricted;
	const Int cellCap = std::min<Int>( MAX_INTERNAL_CELL_COUNT, m_search.cellCount + PATHFIND_CELLS_PER_FRAME );
	Path *path = continueFindPath( obj, ai->getLocomotorSet(), FALSE, cellCap );
	m_ignoreObstacleID = ignoreID;
	m_ignoreUnderConstruction = ignoreSites;
	m_lastSearchRestricted = restricted;
	m_search.owner = owner;
	m_search.done = TRUE;
	m_search.result = path;
}


//-------------------------------------------------------------------------------------------------
/** Is this obstacle cell one the builder now searching is allowed to walk over - a structure that
	* is still going up?  It is the one unit that has to be able to leave a site it has just filled
	* in: a row of structures laid across the only way out of a base used to shut the dozer in behind
	* its own work, and it can hardly demolish its way back out.  Only builders get this,
	* setIgnoreUnderConstruction is off for everyone else.
	*
	* Asked in two places that have to agree - whether the cell may be entered at all, and what
	* entering it costs.  If only the first said yes the search would open the cell and then price it
	* like a wall, and "allowed through" comes out as "walks all the way around it". */
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::builderMayCross( const PathfindCell *cell ) const
{
	if (!m_ignoreUnderConstruction || cell == NULL || cell->getType() != PathfindCell::CELL_OBSTACLE)
		return false;

	Object *obstacle = TheGameLogic->findObjectByID( cell->getObstacleID() );
	return obstacle != NULL && obstacle->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION );
}

//-------------------------------------------------------------------------------------------------
/** A footprint pinches the ring of clear cells around itself (MARK_BORDER_PINCHED in
	* internal_classifyObjectFootprint), and a pinched cell is where Path::optimize stops
	* straightening.  That ring is what a building leans on to keep straightened lines out of itself -
	* the line test has no cell-type check of its own - so it has to be lifted, and only lifted, where
	* the building is one this builder may walk over.  Left in place, the crossing came out of the
	* search as the raw cell staircase, and a turn every cell is the stall the player sees. */
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::builderMayCrossPinch( Int cellX, Int cellY, PathfindLayerEnum layer )
{
	if (!m_ignoreUnderConstruction)
		return false;

	// the orthogonal neighbours, which are the ones that set the border pinch
	if (builderMayCross( getCell( layer, cellX - 1, cellY ) )) return true;
	if (builderMayCross( getCell( layer, cellX + 1, cellY ) )) return true;
	if (builderMayCross( getCell( layer, cellX, cellY - 1 ) )) return true;
	if (builderMayCross( getCell( layer, cellX, cellY + 1 ) )) return true;

	return false;
}

/** Whether the ground of a cell, or what is built on it, lets a mover onto it: the obstacle it is told to
	* ignore does, and so does a fence it can crush. */
Bool Pathfinder::isCellPassable( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, const PathfindCell *cell, ObjectID ignoredObstacle )
{
	if (cell == NULL)
		return false;
	if (cell->isObstaclePresent( ignoredObstacle ) || (isCrusher && cell->isObstacleFence()))
		return true;
	return (validLocomotorSurfacesForCellType( cell->getType() ) & acceptableSurfaces) != 0;
}

//
// Return true if we can move onto this position
//
Bool Pathfinder::validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces,
																			 PathfindCell *toCell, PathfindCell *fromCell )
{
	// a builder walks through anything that is still going up
	if (!isCellPassable( isCrusher, acceptableSurfaces, toCell, m_ignoreObstacleID ) && !builderMayCross( toCell ))
		return false;

#if 0
	//
	// For diagonal moves, check neighboring vertical and horizontal
	// steps as well to avoid "squeezing through a crack".
	//
	if (fromCell)
	{
		ICoord2D delta;

		delta.x = toCell->getXIndex() - fromCell->getXIndex();
		delta.y = toCell->getYIndex() - fromCell->getYIndex();

		if (delta.x != 0 && delta.y != 0)
		{
			// test vertical movement
			PathfindCell *otherCell = getCell( toCell->getXIndex(), fromCell->getYIndex() );
			Bool open = true;

			// check if cell is on the map
			if (otherCell == NULL)
				open = false;

			// check if we can move onto this new cell
			if (validMovementPosition( locomotorSet, otherCell, fromCell ) == false)
				open = false;

			// test horizontal movement
			if (open == false)
			{
				otherCell = getCell( fromCell->getXIndex(), toCell->getYIndex() );

				// check if cell is on the map
				if (otherCell == NULL)
					return false;

				// check if we can move onto this new cell
				if (validMovementPosition( locomotorSet, otherCell, fromCell ) == false)
					return false;
			}
		}
	}
#endif

	return true;
}

/** An Art of Defense wave walks through its own (AodDirector::passesThrough): a cell that only fellow wave units stand
	* on or head for is empty to it, for its route and its goal alike.  Anybody else on the cell counts as ever. */
static Bool heldOnlyByFellowWave( const PathfindCell *cell, const Object *obj )
{
	const ObjectID me = obj->getID();
	const ObjectID pos = cell->getPosUnit();
	const ObjectID goal = cell->getGoalUnit();
	if (pos != INVALID_ID && pos != me && !TheAodDirector->passesThrough( obj, TheGameLogic->findObjectByID( pos ) ))
		return false;
	if (goal != INVALID_ID && goal != me && !TheAodDirector->passesThrough( obj, TheGameLogic->findObjectByID( goal ) ))
		return false;
	return true;
}

/// the mover is a wave walker, so heldOnlyByFellowWave may clear its cells; one ask a check
static Bool movesAsWave( const Object *obj )
{
	return obj != NULL && TheAodDirector != NULL && TheAodDirector->passesThrough( obj, obj );
}

/**
 * Checks to see if obj can occupy the pathfind cell at x,y.
 * Returns false if there is another unit's goal already there.
 * Assumes your locomotor already said you can go there.
 */
Bool Pathfinder::checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell)
{
	// If obj==NULL, means we are checking for any ground units present.  jba.
	Int numCellsAbove = iRadius;
	if (centerInCell) numCellsAbove++;
	Bool checkForAircraft = false;
	Int i, j;
	ObjectID ignoreId = INVALID_ID;
	ObjectID objID = INVALID_ID;
	if (obj && obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
		checkForAircraft = obj->getAI()->isAircraftThatAdjustsDestination();
		objID = obj->getID();
	}
	const Bool wave = movesAsWave(obj);
	for (i=cellX-iRadius; i<cellX+numCellsAbove; i++) {
		for (j=cellY-iRadius; j<cellY+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(layer, i, j);
			if (cell) {
				if (checkForAircraft) {
					if (!cell->isAircraftGoal()) continue;
					if (cell->getGoalAircraft()==objID) continue;
					return false;
				}
				if (cell->getType()==PathfindCell::CELL_OBSTACLE) {
					if (cell->isObstaclePresent( ignoreId ))
						continue;
					return false;
				}
				if (IS_IMPASSABLE(cell->getType())) {
					return false;
				}
				if (cell->getFlags() == PathfindCell::NO_UNITS) {
					continue;  // Nobody is here, so it's ok.
				}
				if (wave && heldOnlyByFellowWave(cell, obj)) {
					continue;
				}
				// a unit a disable holds stays where it stands, whatever goal its cells still carry
				const ObjectID posUnitID = cell->getPosUnit();
				if (posUnitID != INVALID_ID && posUnitID != objID && posUnitID != ignoreId) {
					Object *held = TheGameLogic->findObjectByID(posUnitID);
					if (held && held->isAIHaltedByDisable()) {
						if (obj == NULL || obj->getRelationship(held) == ALLIES ||
								!obj->canCrushOrSquish(held, TEST_CRUSH_OR_SQUISH)) {
							return false;
						}
					}
				}
				ObjectID goalUnitID = cell->getGoalUnit();
				if (goalUnitID==objID) {
					continue; // we got it.
				} else if (ignoreId==goalUnitID) {
					continue; // we are ignoring it.
				} else if (goalUnitID!=INVALID_ID) {
					if (obj==NULL) {
						return false;
					}
					Object *unit = TheGameLogic->findObjectByID(goalUnitID);
					if (unit) {
						// order matters: we want to know if I consider it to be an ally, not vice versa
						if (obj->getRelationship(unit) == ALLIES) {
							return false; 	// Don't usurp your allies goals.  jba.
						}	
						if (cell->getFlags()==PathfindCell::UNIT_PRESENT_FIXED) {
							Bool canCrush = obj->canCrushOrSquish(unit, TEST_CRUSH_OR_SQUISH);
							if (!canCrush) {
								return false; // Don't move to an occupied cell.
							}							
						}
					}
				}
			} else {
				return false; // off the map, so can't place here.
			}
		}
	}	

	return true;
}

/**
 * Checks to see if obj can move through the pathfind cell at x,y.
 * Returns false if there are other units already there.
 * Assumes your locomotor already said you can go there.
 */
Bool Pathfinder::checkForMovement(const Object *obj, TCheckMovementInfo &info)
{
	pfBump( PF_MOVECHECK );		// counted, never timed: see the count-only group in the enum
	return findMovementBlockers(obj, info);
}

Bool Pathfinder::findMovementBlockers(const Object *obj, TCheckMovementInfo &info)
{
	info.allyFixedCount = 0;
	info.allyMoving = false;
	info.allyGoal = false;
	info.enemyFixed = false;

	const Int		maxAlly = 5;
	ObjectID		allies[maxAlly];
	Int					numAlly = 0;

	if (!obj) return true; // not object can move there.
	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}

	/* An occupancy summary was built here and taken out again: one counter per four-by-four block of
		 cells, maintained on every transition between "nobody here" and "somebody here", so that this
		 function could answer for open ground with one read instead of twenty-five. It works - four
		 matches came back bit-identical, which is the proof the counters never drift - and it buys
		 nothing: the pathfinder's own time fell 2.5% and the mean logic frame did not move at all.

		 The reason is worth keeping. The twenty-five reads it skips are a contiguous walk of a small
		 array, which is the cheap case; what costs money in this function is the cells that DO hold a
		 unit, where it looks the object up, asks the relationship and asks whether it can be crushed.
		 Optimising the empty case optimised the half that was already free. */
	Int numCellsAbove = info.radius;
	if (info.centerInCell) numCellsAbove++;
	const ObjectID myId = obj->getID();
	const Bool wave = movesAsWave(obj);
	/* A four-entry memo of the units already met in this window (object, relationship, crush answer)
		 was tried here on 2026-10-27 and taken out: on the 530-unit crowd it halved the time spent in
		 those three calls and added the same back in its own lookups, so the function cost what it did
		 before.  Each cell asks once instead, and a moving unit's relationship is not asked twice. */
	Int i, j;
//	Bool isInfantry = obj->isKindOf(KINDOF_INFANTRY);
	for (i=info.cell.x-info.radius; i<info.cell.x+numCellsAbove; i++) {
		for (j=info.cell.y-info.radius; j<info.cell.y+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(info.layer,i, j);
			if (cell) {
				enum PathfindCell::CellFlags flags = cell->getFlags();
				// fellow wave units neither block a wave's route nor make it pay for theirs
				if (wave && flags != PathfindCell::NO_UNITS && heldOnlyByFellowWave(cell, obj)) {
					continue;
				}
				if ((flags == PathfindCell::UNIT_GOAL) || (flags == PathfindCell::UNIT_GOAL_OTHER_MOVING)) {
					info.allyGoal = true;
				}
				if (flags == PathfindCell::NO_UNITS) {
					continue;  // Nobody is here, so it's ok.
				}
				// read only past the empty test: it goes through the cell's info, which every cell the running
				// search has visited carries, and an empty cell never needed it
				ObjectID posUnit = cell->getPosUnit();
				if (posUnit==myId) {
					continue; // we got it.
				} else if (posUnit==ignoreId) {
					// we are ignoring this one.  EA asked again further down whether the unit's own id was
					// the ignored obstacle; that id is posUnit, so the second ask never fired and is gone.
					continue;
				}	else {
					Bool check = false;
					Object *unit = NULL;
					Int rel = -1;		// asked at most once a cell
					if (flags==PathfindCell::UNIT_PRESENT_MOVING || flags==PathfindCell::UNIT_GOAL_OTHER_MOVING) {
						unit = TheGameLogic->findObjectByID(posUnit);
						// order matters: we want to know if I consider it to be an ally, not vice versa
						if (unit) {
							rel = obj->getRelationship(unit);
							if (rel == ALLIES) {
								info.allyMoving = true;
							}
						}
						if (info.considerTransient) {
							check = true;
						}
					}
					if (flags == PathfindCell::UNIT_PRESENT_FIXED) {
						check = true;
						unit = TheGameLogic->findObjectByID(posUnit);
					}
					/* A unit a disable holds (EMP, sniped crew, no power, hacked, subdued) runs no AI, so it
						 neither drives on nor makes way, though its cells still say it is passing through when the
						 disable caught it mid-move.  It blocks like a parked enemy, ally or not. */
					const Bool heldByDisable = unit && unit->isAIHaltedByDisable();
					if (heldByDisable) {
						check = true;
					}
					if (check && unit) {
#ifdef INFANTRY_MOVES_THROUGH_INFANTRY
						if (obj->isKindOf(KINDOF_INFANTRY) && unit->isKindOf(KINDOF_INFANTRY)) {
							// Infantry can run through infantry.
							continue; //
						}
#endif
						// See if it is an ally.
						// order matters: we want to know if I consider it to be an ally, not vice versa
						if (rel < 0) rel = obj->getRelationship(unit);
						if (rel == ALLIES) {
							if (!unit->getAIUpdateInterface()) {
								return false; // can't path through not-idle units.
							}
							if (heldByDisable) {
								info.enemyFixed = true;	// will not step aside
								continue;
							}
#if 0
							if (!unit->getAIUpdateInterface()->isIdle()) {
								return false; // can't path through not-idle units.
							}
#endif
							Bool found = false;
							Int k;
							for (k=0; k<numAlly; k++) {
								if (allies[k] == unit->getID()) {
									found = true;
								}
							}
							if (!found) {
								info.allyFixedCount++;
								if (numAlly < maxAlly) {
									allies[numAlly] = unit->getID();
									numAlly++;
								}
							}
						}	else {
							Bool canCrush = obj->canCrushOrSquish( unit, TEST_CRUSH_OR_SQUISH );
							if (!canCrush) {
								info.enemyFixed = true;
							}
						}
					}
				}
			} else {
				return false; // off the map, so can't place here.
			}
		}
	}
	return true;
}

/**
 * Adjusts a coordinate to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center, TRUE);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
}

/**
 * Adjusts a goal position to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center, TRUE);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
	if (checkDestination(obj, cell.x, cell.y , layer, iRadius, center)) {
		return;
	}

	// Try adjusting by 1.
	Int i,j;
	for (i=cell.x-1; i<cell.x+2; i++) {
		for (j=cell.y-1; j<cell.y+2; j++) {
			if (checkDestination(obj, i, j, layer, iRadius, center)) {
				adjustCoordToCell(i, j,  center, *pos, layer);
				return;
			}
		}
	}
	if (iRadius==0) {
		// Try to find an unoccupied cell.
		for (i=cell.x-1; i<cell.x+2; i++) {
			for (j=cell.y-1; j<cell.y+2; j++) {
				PathfindCell	*newCell = getCell(layer,i, j);
				if (newCell) {
					if (newCell->getGoalUnit()==INVALID_ID || newCell->getGoalUnit()==obj->getID()) {
						adjustCoordToCell(i, j,  center, *pos, layer);
						return;
					}
				}
			}
		}
		// Try to find an unoccupied cell.
		for (i=cell.x-1; i<cell.x+2; i++) {
			for (j=cell.y-1; j<cell.y+2; j++) {
				PathfindCell	*newCell = getCell(layer,i, j);
				if (newCell) {
					if (newCell->getFlags()!=PathfindCell::UNIT_PRESENT_FIXED) {
						adjustCoordToCell(i, j,  center, *pos, layer);
						return;
					}
				}
			}
		}
	}
	//DEBUG_LOG(("Couldn't find goal.\n"));
}

/** 
 * Returns coordinates of goal.
 *
 */
Bool Pathfinder::goalPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return false; // only consider ai objects.
	getRadiusAndCenter(obj, iRadius, center, TRUE);
	ICoord2D cell = *ai->getPathfindGoalCell();
	pos->zero();
	if (cell.x<0 || cell.y<0) return false;
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
	return true;
}

 
/* Set when checkForAdjust turns a cell down only because of groupDest (the cell is free and
	 reachable, but a long way round from the group's goal). adjustDestination reads it to tell a
	 group spiral that would pass without groupDest from one that would fail again cell for cell. */
static Bool theAdjustRejectedForGroup = false;

/// Set when checkForAdjust finds the cell free: what turns it down after that is this unit's way there, not the cell.
static Bool theAdjustCellWasFree = false;

Bool Pathfinder::checkForAdjust(Object *obj, const LocomotorSet& locomotorSet, Bool isHuman,
																Int cellX, Int cellY, PathfindLayerEnum layer, 
																Int iRadius, Bool center, Coord3D *dest, const Coord3D *groupDest) 
{
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==NULL) return false;
	if (cellP && cellP->getType() == PathfindCell::CELL_CLIFF) {
		return false;  // no final destinations on cliffs.
	}
	if (isHuman) {
		// check if new cell is in logical map.	(computer can move off logical map)
		if (cellX < m_logicalExtent.lo.x ||
				cellY < m_logicalExtent.lo.y || 
				cellX > m_logicalExtent.hi.x || 
				cellY > m_logicalExtent.hi.y) return false; 
	}
	Bool isFree = checkDestination(obj, cellX, cellY, layer, iRadius, center);
	/* An ally parked with no goal of its own (spawned there, or stopped short of a goal it gave up)
		 marks its cells as somebody passing through, and checkDestination hands those out: an order into
		 a standing crowd got a cell under a parked tank and the arrival drove into it and kept pushing.
		 Such a stander keeps its cells here, unless it is in this unit's own group and leaving with it. */
	const Int numCellsAbove = center ? iRadius + 1 : iRadius;
	const Bool wave = movesAsWave(obj);
	for (Int i = cellX - iRadius; isFree && i < cellX + numCellsAbove; i++) {
		for (Int j = cellY - iRadius; isFree && j < cellY + numCellsAbove; j++) {
			const PathfindCell *cell = getCell(layer, i, j);
			const ObjectID posID = cell ? cell->getPosUnit() : INVALID_ID;
			if (posID == INVALID_ID || posID == obj->getID() || cell->getGoalUnit() != INVALID_ID)
				continue;
			Object *parked = TheGameLogic->findObjectByID(posID);
			if (parked == NULL || parked->getAI() == NULL || parked->getAI()->isMoving())
				continue;
			if (parked->getGroup() != NULL && parked->getGroup() == obj->getGroup())
				continue;
			if (wave && TheAodDirector->passesThrough(obj, parked))
				continue;
			if (obj->getRelationship(parked) == ALLIES)
				isFree = false;
		}
	}
	if (isFree) {
		theAdjustCellWasFree = true;
		adjustCoordToCell(cellX, cellY,  center, adjustDest, cellP->getLayer());
		Bool adjustedPathExists;
		if (obj->isKindOf(KINDOF_AIRCRAFT)) {
			adjustedPathExists = true;
		}	else {
			// The old form always ran both of the first two queries and then a third when the direct
			// path was blocked.  The answer is (from->adjusted) OR (direct blocked AND dest->adjusted),
			// so when the second term already decides it the first query is never needed - two zone
			// walks instead of three on exactly the case this function exists to handle.
			Bool pathExists = clientSafeQuickDoesPathExist( locomotorSet, obj->getPosition(), dest);
			if (!pathExists && clientSafeQuickDoesPathExist( locomotorSet, dest, &adjustDest)) {
				adjustedPathExists = true;
			} else {
				adjustedPathExists = clientSafeQuickDoesPathExist( locomotorSet, obj->getPosition(), &adjustDest);
			}
		}
		if ( adjustedPathExists	) {
			if (groupDest) {
				tightenPath(obj, locomotorSet, &adjustDest, groupDest);
				// Check to see if it is a long way to get to the adjusted destination.
				Int cost = checkPathCost(obj, locomotorSet, groupDest, &adjustDest);
				Int dx = IABS(groupDest->x-adjustDest.x);
				Int dy = IABS(groupDest->y-adjustDest.y);
				if (1.4f*(dx+dy)<cost) {
					theAdjustRejectedForGroup = true;
					return false;
				}
			}			
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

Bool Pathfinder::checkForLanding(Int cellX, Int cellY, PathfindLayerEnum layer, 
																Int iRadius, Bool center, Coord3D *dest) 
{
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==NULL) return false;
	switch (cellP->getType())
	{
		case PathfindCell::CELL_CLIFF:
		case PathfindCell::CELL_WATER:
		case PathfindCell::CELL_IMPASSABLE:
			return false;  // no final destinations on cliffs, water, etc.
	}
	if (checkDestination(NULL, cellX, cellY, layer, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, cellP->getLayer());
		*dest = adjustDest;
		return true;
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to land at.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToLandingDestination(Object *obj, Coord3D *dest)
{
	PathProfile pfProfile( PF_ADJUST );
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *dest;

	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	// If the object is off the map & the goal is off the map, it is a scripted setup, so just
	// go to the dest.
	if (!extent.isInRegionNoZ(dest)) {
		if (!extent.isInRegionNoZ(obj->getPosition())) {
			return true;
		}
	}

	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );

	enum {MAX_CELLS_TO_TRY=400};
	Int limit = MAX_CELLS_TO_TRY; 
	Int i, j;
	i = cell.x;
	j = cell.y;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (checkForLanding(i,j, layer, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}	




/** This tick's record of the cells a unit like this one, in its group, found taken; an empty one, in the oldest's
	* place, for the first to ask. NULL for a unit alone or in a small group, which is quicker without. */
Pathfinder::TakenCells *Pathfinder::takenCellsFor(Object *obj, PathfindLayerEnum layer, Int iRadius, Bool center)
{
	enum { SMALL_GROUP = 32 };
	AIGroup *group = obj->getGroup();
	if (group == NULL || group->getCount() <= SMALL_GROUP) {
		return NULL;
	}
	const ThingTemplate *thing = obj->getTemplate();
	const Player *player = obj->getControllingPlayer();
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (TakenCells& kept : m_takenCells) {
		if (kept.thing == thing && kept.player == player && kept.groupID == group->getID() && kept.frame == frame
				&& kept.layer == layer && kept.iRadius == iRadius && kept.center == center) {
			return &kept;
		}
	}
	TakenCells& oldest = m_takenCells[m_oldestTakenCells];
	m_oldestTakenCells = (m_oldestTakenCells + 1) % TAKEN_CELLS_KEPT;
	oldest.thing = thing;
	oldest.player = player;
	oldest.groupID = group->getID();
	oldest.frame = frame;
	oldest.layer = layer;
	oldest.iRadius = iRadius;
	oldest.center = center;
	oldest.isTaken.assign( (m_extent.hi.x - m_extent.lo.x + 1) * (m_extent.hi.y - m_extent.lo.y + 1), false );
	return &oldest;
}

/**
 * Find an unoccupied spot for a unit to move to.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustDestination(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	PathProfile pfProfile( PF_ADJUST );
	if( obj->isKindOf(KINDOF_PROJECTILE) )
	{
		return true; // missiles can go wherever they want to. jba.
	}

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center, TRUE);
	ICoord2D cell;
	Coord3D cellDest = *dest;
	if (!center) {
		cellDest.x += PATHFIND_CELL_SIZE_F/2;
		cellDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &cellDest, &cell );
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (groupDest) {
		layer = TheTerrainLogic->getLayerForDestination(groupDest);
	}

	enum {MAX_CELLS_TO_TRY=400};
	Int limit = MAX_CELLS_TO_TRY; 
	Int i, j;
	i = cell.x;
	j = cell.y;
	//
	// The centre cell is checked first, and it snapped the order to the middle of that cell
	// even when nothing was in the way - which is why a lone Chinook never landed where you
	// clicked.  Keep the click for a single unit; a group still gets the tidy grid, because
	// without it the formation smears.
	//
	Coord3D adjustDest = *dest;
	theAdjustRejectedForGroup = false;

	TakenCells *taken = takenCellsFor(obj, layer, iRadius, center);
	auto takesCell = [&]( Coord3D *cellDest ) -> Bool {
		if (!taken) {
			return checkForAdjust(obj, locomotorSet, isHuman, i,j, layer, iRadius, center, cellDest, groupDest);
		}
		if (i < m_extent.lo.x || i > m_extent.hi.x || j < m_extent.lo.y || j > m_extent.hi.y) {
			return false;
		}
		const Int cellIndex = (i - m_extent.lo.x) + (j - m_extent.lo.y) * (m_extent.hi.x - m_extent.lo.x + 1);
		if (taken->isTaken[cellIndex]) {
			return false;
		}
		theAdjustCellWasFree = false;
		const Bool takes = checkForAdjust(obj, locomotorSet, isHuman, i,j, layer, iRadius, center, cellDest, groupDest);
		taken->isTaken[cellIndex] = !theAdjustCellWasFree;
		return takes;
	};

	if (takesCell(&adjustDest)) {
		const Bool singleUnit = obj->getGroup() && obj->getGroup()->getCount() == 1;
		if (!(isHuman && singleUnit)) {
			*dest = adjustDest;
		}
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (takesCell(dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (takesCell(dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (takesCell(dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (takesCell(dest)) {
				return true;
			}
		}
		delta++;
	}
	if (groupDest) {
		/* The simple adjust walks the same 400 cells round the same cell, and without groupDest a
			 cell passes on exactly the tests that already failed here, unless one was turned down only
			 for groupDest or the simple adjust reads another layer. Neither: it would fail again, and
			 in a big group order every member that found no slot paid for that second spiral. */
		if (!theAdjustRejectedForGroup && TheTerrainLogic->getLayerForDestination(dest) == layer) {
			return false;
		}
		// Didn't work, so just do simple adjust.
		return(adjustDestination(obj, locomotorSet, dest, NULL));
	}
	//DEBUG_LOG(("adjustDestination failed, dest (%f, %f), adj dest (%f,%f), %x %s\n", dest->x, dest->y, adjustDest.x, adjustDest.y,
		//obj, obj->getTemplate()->getName().str()));
	return false;
}

/** A member of a flooded group: how soon it gets somewhere, and which way it is coming from. */
struct FloodMember
{
	Object*	obj;
	Int			index;				///< its place in the members handed to floodGroupGoals
	Real		speed;
	Real		arrival;			///< seconds to the click, or to the cell being handed out
	Real		approachX;		///< unit vector from the click toward the member
	Real		approachY;
	Real		approachLength;
};

/** Soonest first. The member's place in the group breaks a tie, so every machine in a network game
		queues two members at the same distance in the same order. */
static Bool floodMemberArrivesFirst( const FloodMember& a, const FloodMember& b )
{
	if (a.arrival != b.arrival)
		return a.arrival < b.arrival;
	return a.index < b.index;
}

/**
 * Hand a whole group its goals from one flood out of the clicked cell.
 *
 * The spiral above runs once per unit and accepts any free cell a path reaches, so a click on the lip
 * of a cliff put half a group at its foot and sent it round by the ramp. Here the clicked cell opens
 * its eight neighbours, the cells opened hand themselves out and open theirs, until nobody is left
 * without a goal. Only ground a unit could stand on opens anything: a cliff, water or a structure ends
 * the flood where it is, so the group stays on the side that was clicked. The clicked cell always
 * opens its neighbours, which is why a click on the face of a cliff reaches both sides.
 *
 * Members queue by how soon they reach the click, straight distance over speed, and each cell goes to
 * whichever of the first few in that queue would reach the cell itself soonest. The click and the
 * cells round it therefore fill with the first to arrive and the slow ones take the edge.
 *
 * A member is never handed a cell on the far side of the click from where it is coming. That cell is
 * ground it would reach only by driving through everybody who got there first, and on a bridge it was
 * the last tank of a column forcing its way down the whole column to stand at the other end. A group
 * arriving from one side piles up on that side of the click; one arriving from all round fills all
 * round it.
 *
 * Every goal is reserved as it is handed out, so the move state's own adjustDestination finds the cell
 * already its own and keeps it. A member still without a goal when the flood runs dry keeps the click
 * and gets the spiral there, as before.
 *
 * This is one flood, out of origin's cell on layer; floodGroupGoals below says where origin is.
 * isPlaced[k] says whether members[k] was handed a cell, and the count of those is returned.
 */
Int Pathfinder::floodGroupGoalsFrom(const Coord3D *origin, PathfindLayerEnum layer, const std::vector<Object *>& members,
	std::vector<Coord3D>& goals, std::vector<bool>& isPlaced)
{
	PathProfile pfProfile( PF_ADJUST );
	enum { MIN_FLOOD_CELLS = 400, FLOOD_CELLS_PER_MEMBER = 32 };
	// ponytail: a cell is offered to the few soonest members only, so a mixed group whose soonest
	// members all fail on one cell leaves it empty; offer it to everyone if that shows up as gaps.
	enum { MAX_MEMBERS_TRIED_PER_CELL = 8 };
	// A cell behind the vehicles' block turns away nearly every soldier, each after a walk back along his
	// way in (floodSoldierBlocked): past this many the rest are not asked, and the flood goes on.
	enum { MAX_MEMBERS_ASKED_PER_CELL = 32 };
	const Real PAST_CLICK_ALLOWANCE = PATHFIND_CELL_SIZE_F;		// how far past the click a member may still stop
	const Real MIN_MEMBER_SPEED = 1.0f;			// a member with no speed yet still queues, behind everybody

	const Int memberCount = (Int)members.size();
	goals.assign( memberCount, *origin );
	isPlaced.assign( memberCount, false );
	if (memberCount == 0)
		return 0;		// a selection with nothing on the ground, all aircraft

	ICoord2D start;
	worldToCell( origin, &start );
	if (getCell( layer, start.x, start.y ) == NULL)
		return 0;

	const Player *owner = members[0]->getControllingPlayer();
	const Bool isHuman = !(owner && owner->getPlayerType() == PLAYER_COMPUTER);

	std::vector<FloodMember> arrivals( memberCount );
	// the box round every approach vector: a cell past the click for all of it is past the click for everybody
	Real minApproachX = 1.0f, maxApproachX = -1.0f, minApproachY = 1.0f, maxApproachY = -1.0f;
	Bool allApproach = m_floodBlockArrival.empty();		// nobody may stand past the click, nor is on it already
	for (Int k = 0; k < memberCount; k++)
	{
		FloodMember& arrival = arrivals[k];
		arrival.obj = members[k];
		arrival.index = k;
		arrival.speed = MAX( members[k]->getAIUpdateInterface()->getCurLocomotorSpeed(), MIN_MEMBER_SPEED );
		arrival.approachX = members[k]->getPosition()->x - origin->x;
		arrival.approachY = members[k]->getPosition()->y - origin->y;
		arrival.approachLength = sqrt( arrival.approachX*arrival.approachX + arrival.approachY*arrival.approachY );
		arrival.arrival = arrival.approachLength / arrival.speed;
		if (arrival.approachLength > PAST_CLICK_ALLOWANCE)
		{
			arrival.approachX /= arrival.approachLength;
			arrival.approachY /= arrival.approachLength;
			minApproachX = MIN( minApproachX, arrival.approachX );
			maxApproachX = MAX( maxApproachX, arrival.approachX );
			minApproachY = MIN( minApproachY, arrival.approachY );
			maxApproachY = MAX( maxApproachY, arrival.approachY );
		}
		else
			allApproach = false;
	}
	std::sort( arrivals.begin(), arrivals.end(), floodMemberArrivesFirst );

	const Int extentWidth = m_extent.hi.x - m_extent.lo.x + 1;
	const Int extentHeight = m_extent.hi.y - m_extent.lo.y + 1;
	std::vector<bool> isOpened( extentWidth * extentHeight, false );
	std::vector<bool> isTaken( extentWidth * extentHeight, false );		// under the goal of a member already placed
	Int firstUnplaced = 0;		// into arrivals: everybody before it has a goal
	std::vector<FloodMember> candidates;
	std::vector<ICoord2D> wave;
	wave.push_back( start );
	isOpened[ (start.x - m_extent.lo.x) + (start.y - m_extent.lo.y) * extentWidth ] = true;

	Int unplacedCount = memberCount;
	// a mixed group's soldiers flood out through the vehicles' block before they find a cell of their own
	const Int cellLimit = MIN_FLOOD_CELLS + FLOOD_CELLS_PER_MEMBER * memberCount + (m_floodBlockArrival.empty() ? 0 : m_floodBlockCells);

	for (Int head = 0; head < (Int)wave.size() && head < cellLimit && unplacedCount > 0; head++)
	{
		const ICoord2D cell = wave[head];
		const PathfindCell::CellType type = getCell( layer, cell.x, cell.y )->getType();
		const Bool isStandable = type == PathfindCell::CELL_CLEAR || type == PathfindCell::CELL_RUBBLE;

		const Real cellX = ((Real)cell.x + 0.5f) * PATHFIND_CELL_SIZE_F;
		const Real cellY = ((Real)cell.y + 0.5f) * PATHFIND_CELL_SIZE_F;
		const Real offsetX = cellX - origin->x;
		const Real offsetY = cellY - origin->y;

		/* A cell that refuses everybody still opens its neighbours, but asks nobody: one under a goal handed out,
			 one on the vehicles' block in the soldiers' own flood, one past the click for the whole approach. */
		const Int cellIndex = (cell.x - m_extent.lo.x) + (cell.y - m_extent.lo.y) * extentWidth;
		const Bool isOnBlock = !m_floodBlockArrival.empty() && m_floodBlockArrival[cellIndex] < FLT_MAX;
		const Bool isPastClickForAll = allApproach
			&& MAX( offsetX*minApproachX, offsetX*maxApproachX ) + MAX( offsetY*minApproachY, offsetY*maxApproachY ) < -PAST_CLICK_ALLOWANCE;

		if (isStandable && !isTaken[cellIndex] && !isOnBlock && !isPastClickForAll)
		{
			candidates.clear();
			while (isPlaced[arrivals[firstUnplaced].index])
				firstUnplaced++;
			Int askedCount = 0;
			for (Int a = firstUnplaced; a < memberCount && (Int)candidates.size() < MAX_MEMBERS_TRIED_PER_CELL
				&& askedCount < MAX_MEMBERS_ASKED_PER_CELL; a++)
			{
				if (isPlaced[arrivals[a].index])
					continue;
				FloodMember candidate = arrivals[a];
				// a mixed group's soldiers may stand past the click: floodSoldierBlocked keeps them off parked vehicles
				if (candidate.approachLength > PAST_CLICK_ALLOWANCE && m_floodBlockArrival.empty())
				{
					const Real depthPastClick = -(offsetX*candidate.approachX + offsetY*candidate.approachY);
					if (depthPastClick > PAST_CLICK_ALLOWANCE)
						continue;
				}
				const Real dx = candidate.obj->getPosition()->x - cellX;
				const Real dy = candidate.obj->getPosition()->y - cellY;
				candidate.arrival = sqrt( dx*dx + dy*dy ) / candidate.speed;
				askedCount++;
				if (floodSoldierBlocked( candidate.obj, cell.x, cell.y ))
					continue;		// a mixed group's soldier, on the vehicles' block or in their way
				candidates.push_back( candidate );
			}
			std::sort( candidates.begin(), candidates.end(), floodMemberArrivesFirst );

			for (size_t c = 0; c < candidates.size(); c++)
			{
				Object *member = candidates[c].obj;
				Int iRadius;
				Bool center;
				getRadiusAndCenter( member, iRadius, center, TRUE );
				Coord3D goal = *origin;
				if (!checkForAdjust( member, member->getAIUpdateInterface()->getLocomotorSet(), isHuman,
						cell.x, cell.y, layer, iRadius, center, &goal, NULL ))
					continue;

				if (memberCount == 1 && head == 0)
					goal = *origin;		// a lone unit stands where it was clicked, as adjustDestination lets it
				updateGoal( member, &goal, layer );
				goals[candidates[c].index] = goal;
				isPlaced[candidates[c].index] = true;
				unplacedCount--;
				const Int cellsAbove = center ? iRadius + 1 : iRadius;
				for (Int y = cell.y - iRadius; y < cell.y + cellsAbove; y++)
					for (Int x = cell.x - iRadius; x < cell.x + cellsAbove; x++)
						isTaken[ (x - m_extent.lo.x) + (y - m_extent.lo.y) * extentWidth ] = true;
				break;
			}
		}

		/* Until somebody has a cell the flood goes through anything, because a click on a building
			 or into a lake has no standable neighbour and used to hand the whole group nothing: every
			 member was sent at the building itself. Once the first goal is out, a cliff stops it. */
		if (!isStandable && unplacedCount < memberCount)
			continue;
		for (Int dy = -1; dy <= 1; dy++)
		{
			for (Int dx = -1; dx <= 1; dx++)
			{
				ICoord2D next;
				next.x = cell.x + dx;
				next.y = cell.y + dy;
				if (getCell( layer, next.x, next.y ) == NULL)
					continue;
				const Int openedIndex = (next.x - m_extent.lo.x) + (next.y - m_extent.lo.y) * extentWidth;
				if (isOpened[openedIndex])
					continue;
				isOpened[openedIndex] = true;
				wave.push_back( next );
			}
		}
	}
	return memberCount - unplacedCount;
}

/** iterateCellsAlongLine: nonzero, and the walk stops, on the first cell nobody could stand on. */
static Int floodLineStandableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const PathfindCell::CellType type = to->getType();
	return (type == PathfindCell::CELL_CLEAR || type == PathfindCell::CELL_RUBBLE) ? 0 : 1;
}

/**
 * Hand a whole group its goals, centred on the click.
 *
 * One flood out of the clicked cell lets nobody stop past the click, so a group arriving from one side
 * piles up short of it: 27 to 33 units short in PathLab, and from the camera the group is going
 * somewhere other than where it was sent. So a group of two or more is flooded a second time, from the
 * click pushed on by half of how far the first pile's middle fell short of it. Nobody stops past that
 * point either, so nobody drives through the ones who got there first, and the pile sits on the click.
 *
 * The push falls back to a quarter, then to none, when the straight cell line from the click to the
 * new start crosses a cell nobody can stand on, so the pile never jumps a cliff or a wall, and when the
 * new start is off the map or off the clicked deck. A second flood that hands out fewer cells than the
 * first is thrown away and the first pile kept. The whole shortfall centred a little better and
 * blocked 15% more.
 */
void Pathfinder::floodGroupGoals(const Coord3D *dest, const std::vector<Object *>& members, std::vector<Coord3D>& goals)
{
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( dest );

	/* Soldiers stop a cell apart (getRadiusAndCenter).  In a group with vehicles the vehicles' block
		 is laid first exactly as it always was, every soldier holding his 2x2 in it, and only then are
		 the soldiers moved onto one cell each round that block (floodMixedSoldiers). */
	Bool hasVehicle = false;
	Bool hasSoldier = false;
	for (size_t k = 0; k < members.size(); k++) {
		if (members[k]->isKindOf(KINDOF_INFANTRY))
			hasSoldier = true;
		else
			hasVehicle = true;
	}
	for (size_t k = 0; k < members.size(); k++) {
		AIUpdateInterface *ai = members[k]->getAIUpdateInterface();
		const Bool compact = !hasVehicle;
		if (ai && members[k]->isKindOf(KINDOF_INFANTRY) && (ai->isCompactGoal() ? TRUE : FALSE) != compact) {
			removeGoal( members[k] );		// cleared on the footprint it was reserved with
			ai->setCompactGoal( compact );
		}
	}

	std::vector<bool> isPlaced;
	Coord3D pileOrigin = *dest;
	floodGroupPile( dest, layer, members, goals, isPlaced, &pileOrigin );
	if (hasVehicle && hasSoldier)
		floodMixedSoldiers( &pileOrigin, layer, members, goals, isPlaced );
}

/**
 * floodGroupGoals' flood out of the click and, for a group of two or more, the second one pushed on to
 * centre the pile on it.  isPlaced and pileOrigin come back for the flood that stood.
 */
void Pathfinder::floodGroupPile(const Coord3D *dest, PathfindLayerEnum layer, const std::vector<Object *>& members,
	std::vector<Coord3D>& goals, std::vector<bool>& isPlaced, Coord3D *pileOrigin)
{
	const Real CENTRE_SHARES[] = { 0.5f, 0.25f };	// of the first pile's shortfall, tried in order

	*pileOrigin = *dest;
	const Int placedCount = floodGroupGoalsFrom( dest, layer, members, goals, isPlaced );

	const Int memberCount = (Int)members.size();
	if (memberCount < 2)
		return;

	Real meanX = 0.0f, meanY = 0.0f;
	for (Int k = 0; k < memberCount; k++)
	{
		meanX += goals[k].x;
		meanY += goals[k].y;
	}
	meanX /= (Real)memberCount;
	meanY /= (Real)memberCount;

	ICoord2D start;
	worldToCell( dest, &start );
	for (Int s = 0; s < (Int)(sizeof(CENTRE_SHARES) / sizeof(CENTRE_SHARES[0])); s++)
	{
		Coord3D origin = *dest;
		origin.x += (dest->x - meanX) * CENTRE_SHARES[s];
		origin.y += (dest->y - meanY) * CENTRE_SHARES[s];
		ICoord2D end;
		if (worldToCell( &origin, &end ))
			continue;		// off the map
		if (end.x == start.x && end.y == start.y)
			return;		// the first pile is already round the click

		/* On a deck the start has to be on the deck too: getCell answers the ground for a cell past
			 the deck's edge, and a flood on the bridge's layer from there is a flood of the riverbank. */
		if (layer != LAYER_GROUND && m_layers[layer].getCell( end.x, end.y ) == NULL)
			continue;
		if (iterateCellsAlongLine( start, end, layer, floodLineStandableCallback, NULL ) != 0)
			continue;

		origin.z = TheTerrainLogic->getLayerHeight( origin.x, origin.y, layer );
		for (Int k = 0; k < memberCount; k++)
			removeGoal( members[k] );
		std::vector<Coord3D> centred;
		std::vector<bool> isCentredPlaced;
		if (floodGroupGoalsFrom( &origin, layer, members, centred, isCentredPlaced ) >= placedCount)
		{
			goals.swap( centred );
			isPlaced.swap( isCentredPlaced );
			*pileOrigin = origin;
			return;
		}

		/* The new start is in a pocket, or the flood ran out of cells before everybody had one: a
			 member it left out would drive to the start itself. The first pile stands, reserved again. */
		for (Int k = 0; k < memberCount; k++)
			removeGoal( members[k] );
		for (Int k = 0; k < memberCount; k++)
		{
			if (isPlaced[k])
				updateGoal( members[k], &goals[k], layer );
		}
		return;
	}
}

/* Logic frames for a member to cover a distance at its locomotor's top speed: a unit standing still
	 when the order comes has no current speed yet, and floodGroupGoalsFrom's ordering speed is that. */
static Real floodTravelFrames( const Object *obj, Real distance )
{
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const Locomotor *loco = ai ? ai->getCurLocomotor() : NULL;
	Real speed = loco ? loco->getMaxSpeedForCondition( obj->getBodyModule()->getDamageState() ) : 0.0f;
	if (speed < 0.01f)
		speed = 0.01f;
	return distance / speed;
}

/**
 * A mixed group's soldiers onto one cell each.  The vehicles keep the goals the pile gave them.  The
 * soldiers give up their 2x2 and flood again from the pile's origin, never on a vehicle's goal or the
 * cell round it, and never on a cell their own walk reaches through a vehicle already parked there
 * (floodSoldierBlocked); past the click is allowed, since that walk test is what keeps them from
 * driving through anybody.  One-cell goals in the old flood let a soldier into the gaps between parked
 * tanks, and a squad arriving after the tanks shouldered them aside to get there: squad30's Crusaders
 * came in 24% later.  Keeping soldiers off the last stretch of each vehicle's way in as well cost
 * massmove's Rangers 16% and won nothing.  If the flood leaves any soldier out, every soldier goes back
 * to the 2x2 the pile gave him.  Arrivals are distance over top speed (floodTravelFrames), the same on every machine.
 */
void Pathfinder::floodMixedSoldiers(const Coord3D *origin, PathfindLayerEnum layer, const std::vector<Object *>& members,
	std::vector<Coord3D>& goals, const std::vector<bool>& isPlaced)
{
	const Int w = m_extent.hi.x - m_extent.lo.x + 1;
	const Int h = m_extent.hi.y - m_extent.lo.y + 1;
	m_floodBlockArrival.assign( w*h, FLT_MAX );

	std::vector<Object *> soldiers;
	std::vector<Int> soldierIndex;
	for (size_t k = 0; k < members.size(); k++)
	{
		Object *member = members[k];
		AIUpdateInterface *ai = member->getAIUpdateInterface();
		if (ai == NULL)
			continue;
		if (member->isKindOf(KINDOF_INFANTRY))
		{
			soldiers.push_back( member );
			soldierIndex.push_back( (Int)k );
			continue;
		}
		if (!isPlaced[k])
			continue;
		const ICoord2D goalCell = *ai->getPathfindGoalCell();
		if (goalCell.x < 0 || goalCell.y < 0)
			continue;
		const Real dx = member->getPosition()->x - goals[k].x;
		const Real dy = member->getPosition()->y - goals[k].y;
		const Real length = sqrt( dx*dx + dy*dy );
		const Real arrival = floodTravelFrames( member, length );
		Int radius;
		Bool center;
		getRadiusAndCenter( member, radius, center, TRUE );
		const Int above = center ? radius+1 : radius;
		for (Int i = goalCell.x-radius-1; i <= goalCell.x+above; i++)
			for (Int j = goalCell.y-radius-1; j <= goalCell.y+above; j++)
				if (i >= m_extent.lo.x && j >= m_extent.lo.y && i <= m_extent.hi.x && j <= m_extent.hi.y) {
					Real &cellArrival = m_floodBlockArrival[ (i - m_extent.lo.x) + (j - m_extent.lo.y)*w ];
					if (arrival < cellArrival)
						cellArrival = arrival;
				}
	}

	m_floodBlockCells = 0;
	for (Int c = 0; c < w*h; c++)
	{
		if (m_floodBlockArrival[c] < FLT_MAX)
			m_floodBlockCells++;
	}
	for (size_t s = 0; s < soldiers.size(); s++)
	{
		removeGoal( soldiers[s] );
		soldiers[s]->getAIUpdateInterface()->setCompactGoal( TRUE );
	}
	std::vector<Coord3D> soldierGoals;
	std::vector<bool> soldierPlaced;
	floodGroupGoalsFrom( origin, layer, soldiers, soldierGoals, soldierPlaced );
	m_floodBlockArrival.clear();

	Bool allPlaced = true;
	for (size_t s = 0; s < soldiers.size(); s++)
	{
		if (!soldierPlaced[s])
			allPlaced = false;
	}
	if (allPlaced)
	{
		for (size_t s = 0; s < soldiers.size(); s++)
			goals[soldierIndex[s]] = soldierGoals[s];
		return;
	}
	/* Somebody was left out.  His old 2x2 was free during this flood and may now hold a placed
		 soldier's cell, so giving it back to him would leave two goals on one cell, which a loaded game
		 re-reserves in another order.  Undo the whole soldier flood: every soldier back on the 2x2 the
		 pile gave him, which overlapped nothing. */
	for (size_t s = 0; s < soldiers.size(); s++)
		removeGoal( soldiers[s] );
	for (size_t s = 0; s < soldiers.size(); s++)
	{
		const Int k = soldierIndex[s];
		soldiers[s]->getAIUpdateInterface()->setCompactGoal( FALSE );
		if (isPlaced[k])
			updateGoal( soldiers[s], &goals[k], layer );
	}
}

/**
 * floodMixedSoldiers' test for a soldier's candidate cell: on a vehicle's goal or the cell round it,
 * or reached by a straight walk whose last stretch crosses a vehicle that has parked by then (the
 * stretch beside the soldier himself excepted, since he may be standing in it).
 */
Bool Pathfinder::floodSoldierBlocked(const Object *soldier, Int cellX, Int cellY) const
{
	if (m_floodBlockArrival.empty() || !soldier->isKindOf(KINDOF_INFANTRY))
		return false;
	const Real WALK_CHECKED = 15.0f * PATHFIND_CELL_SIZE_F;
	const Real STEP = PATHFIND_CELL_SIZE_F * 0.5f;
	const Real NEAR_SELF = 2.0f * PATHFIND_CELL_SIZE_F;
	const Int w = m_extent.hi.x - m_extent.lo.x + 1;
	const Int h = m_extent.hi.y - m_extent.lo.y + 1;
	Int i = cellX - m_extent.lo.x;
	Int j = cellY - m_extent.lo.y;
	if (i < 0 || j < 0 || i >= w || j >= h)
		return false;
	if (m_floodBlockArrival[ i + j*w ] < FLT_MAX)
		return true;
	const Real x0 = ((Real)cellX + 0.5f) * PATHFIND_CELL_SIZE_F;
	const Real y0 = ((Real)cellY + 0.5f) * PATHFIND_CELL_SIZE_F;
	const Real dx = soldier->getPosition()->x - x0;
	const Real dy = soldier->getPosition()->y - y0;
	const Real length = sqrt( dx*dx + dy*dy );
	const Real soldierArrival = floodTravelFrames( soldier, length );
	const Real reach = MIN( WALK_CHECKED, length - NEAR_SELF );
	for (Real d = STEP; d <= reach; d += STEP)
	{
		i = REAL_TO_INT_FLOOR( (x0 + dx*d/length) / PATHFIND_CELL_SIZE_F ) - m_extent.lo.x;
		j = REAL_TO_INT_FLOOR( (y0 + dy*d/length) / PATHFIND_CELL_SIZE_F ) - m_extent.lo.y;
		if (i >= 0 && j >= 0 && i < w && j < h && m_floodBlockArrival[ i + j*w ] < soldierArrival)
			return true;
	}
	return false;
}

Bool Pathfinder::checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
																const Object *victim, const Coord3D *victimPos,
																Int iRadius, Bool center,Coord3D *dest) 
{
	Coord3D adjustDest;
	if (checkDestination(obj, cellX, cellY, LAYER_GROUND, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, LAYER_GROUND);
		if (weapon->isGoalPosWithinAttackRange( obj, &adjustDest, victim, victimPos ))	{
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to move to that can fire at victim.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos, 
																				 const Weapon *weapon, Coord3D *dest)
{
	PathProfile pfProfile( PF_ADJUST );
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center, TRUE);
	ICoord2D cell;
	Coord3D adjustDest = *dest;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &cell )) {
		return false; // outside of bounds.
	}
	enum {MAX_CELLS_TO_TRY=400};
	Int limit = MAX_CELLS_TO_TRY; 
	Int i, j;
	i = cell.x;
	j = cell.y;
	if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}

Bool Pathfinder::checkForPossible(Bool isCrusher, Int fromZone,  Bool center, const LocomotorSet& locomotorSet, 
																	Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle) 
{
	PathfindCell *goalCell = getCell(layer, cellX, cellY);
	if (!goalCell) return false;
	if (IS_IMPASSABLE(goalCell->getType())) return false;
	Int zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());
	if (startingInObstacle) {
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	if (fromZone==zone2) {
		adjustCoordToCell(cellX, cellY,  center, *dest, layer);
		return true;
	}
	return false;
}

/**
 * Find a pathable spot near the destination.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToPossibleDestination(Object *obj, const LocomotorSet& locomotorSet, 
																						 Coord3D *dest)
{
	PathProfile pfProfile( PF_ADJUST );
	Int radius;
	Bool center;
	getRadiusAndCenter(obj, radius, center, TRUE);
	ICoord2D goalCellNdx;
	Coord3D adjustDest = *dest;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &goalCellNdx )) {
		return false; // outside of bounds.
	}

	// determine goal cell
	PathfindCell *goalCell;
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(dest);
	
	goalCell = getCell(destinationLayer, goalCellNdx.x, goalCellNdx.y);


	Coord3D from = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&from, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer, &from );
	if (parentCell == NULL) {
		return false;
	}

	//
	Int zone1, zone2;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone()); 
	Bool isObstacle = false;
	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE)	{
		isObstacle = true;
	}
	if (isObstacle) {
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1);
	}

	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());

	if (zone1 == zone2) {
		if (checkDestination(obj, goalCellNdx.x, goalCellNdx.y, destinationLayer, radius, center)) {
			return true;
		}
	}

	enum {MAX_CELLS_TO_TRY=400};
	Int limit = MAX_CELLS_TO_TRY; 
	Int i, j;
	i = goalCellNdx.x;
	j = goalCellNdx.y;

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForPossible(isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForPossible(isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForPossible(isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForPossible(isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
	}
	return false;
}


/// which line a request waits in: a human player's unit is answered before any computer player's.
/// The player type is game setup, the same on every machine and in the replay.
static Bool pathRequestIsHuman( const Object *obj )
{
	const Player *player = obj ? obj->getControllingPlayer() : NULL;
	return player != NULL && player->getPlayerType() == PLAYER_HUMAN;
}

/**
 * Queues an object to do a pathfind.
 * It will call the object's ai update->doPathfind() during processPathfindQueue().
 */
Bool Pathfinder::queueForPath(ObjectID id)
{
#if defined(_DEBUG) || defined(_INTERNAL)
	{
		Object *tmpObj = TheGameLogic->findObjectByID(id);
		if (tmpObj) {
			AIUpdateInterface *tmpAI = tmpObj->getAIUpdateInterface();
			if (tmpAI) {
				const Coord3D* pos = tmpAI->friend_getRequestedDestination();
				DEBUG_ASSERTLOG(pos->x != 0.0 && pos->y != 0.0, ("Queueing pathfind to (0, 0), usually a bug. (Unit Name: '%s', Type: '%s' \n", tmpObj->getName().str(), tmpObj->getTemplate()->getName().str()));
			}
		}
	}
#endif
	
	/* Check & see if we are already queued. */
	if ((size_t)id < m_isQueuedForPath.size() && m_isQueuedForPath[id]) {
		return true;
	}

	PathRequestRing &ring = pathRequestIsHuman( TheGameLogic->findObjectByID( id ) ) ? m_humanQueue : m_computerQueue;
	if (!ring.push( id, TheGameLogic->getFrame() )) {
		// a full queue refuses hundreds a frame; the match total is on the HEADLESS PATHFIND line
		if (thePFQFull == 0)
			DEBUG_LOG(("PATHFIND QUEUE FULL: object %d asks again shortly\n", id));
		thePFQFull++;
		return false;
	}
	const Int depth = m_humanQueue.depth() + m_computerQueue.depth();
	if (depth > thePFQPeak)
		thePFQPeak = depth;
	if ((size_t)id >= m_isQueuedForPath.size()) {
		m_isQueuedForPath.resize( (size_t)id + 1024, false );
	}
	m_isQueuedForPath[id] = true;
	return true;
}

#if defined _DEBUG || defined _INTERNAL
void Pathfinder::doDebugIcons(void) {
	const Int FRAMES_TO_SHOW_OBSTACLES = 100;
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	// render AI debug information
	if (TheGlobalData->m_debugAI!=AI_DEBUG_CELLS && TheGlobalData->m_debugAI!=AI_DEBUG_TERRAIN) {
		return;
	}

		RGBColor color;
		color.red = color.green = color.blue = 0;	
		addIcon(NULL, 0, 0, color);	 // clear.
		Coord3D topLeftCorner;
		Bool showCells = TheGlobalData->m_debugAI==AI_DEBUG_CELLS;
		Int i;
		for (i=0; i<=LAYER_LAST; i++) {
			m_layers[i].doDebugIcons();
		}
		if (!showCells)	{
			frameToShowObstacles = TheGameLogic->getFrame()+FRAMES_TO_SHOW_OBSTACLES;
			//return;
		}	
		// show the pathfind grid
		for( int j=0; j<getExtent()->y; j++ )
		{
			topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;

			for( int i=0; i<getExtent()->x; i++ )
			{
				topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
				
				color.red = color.green = color.blue = 0;	
				Bool empty = true;
				
				const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, i, j );
				if (cell)
				{
					switch (cell->getType())
					{
						case PathfindCell::CELL_CLIFF:
							color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_BRIDGE_IMPASSABLE:
							color.blue = color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_IMPASSABLE:
							color.green = 1;
							empty = false;
							break;

						case PathfindCell::CELL_WATER:
							color.blue = 1;
							empty = false;
							break;

						case PathfindCell::CELL_RUBBLE:
							color.red = 1;
							color.green = 0.5;
							empty = false;
							break;

						case PathfindCell::CELL_OBSTACLE:
							color.red = color.green = 1;
							empty = false;
							break;
						default:
							if (cell->getPinched()) {
								color.blue = color.green = 0.7f;
								empty = false;
							}
							break;
					}
				}
				if (showCells) {
					empty = true;
					color.red = color.green = color.blue = 0;	
					if (empty && cell) {
						if (cell->getFlags()!=PathfindCell::NO_UNITS) {
							empty = false;
							if (cell->getFlags() == PathfindCell::UNIT_GOAL) {
								color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED) {
								color.green = color.blue = color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_MOVING) {
								color.green = 1;
							}	else {
								color.green = color.red = 1;
							}
						}
						if (cell->isAircraftGoal()) {
							empty = false;
							color.red = 0;
							color.green = color.blue = 1;
						}
					}
				}
				if (!empty) {
					Coord3D loc;
					loc.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F/2.0f;
					loc.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F/2.0f;
					loc.z = TheTerrainLogic->getGroundHeight(loc.x , loc.y);
					addIcon(&loc, PATHFIND_CELL_SIZE_F*0.8f, FRAMES_TO_SHOW_OBSTACLES-1, color);
				}
			}

	}
}
#endif


//-------------------------------------------------------------------------------------------------
/**
 * Create an aircraft path.  Just jogs around tall buildings marked with KINDOF_AIRCRAFT_PATH_AROUND.
 */
Path *Pathfinder::getAircraftPath( const Object *obj, const Coord3D *to )
{
	PathProfile pfProfile( PF_FIND );
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination, then avoid buildings.
	

	Path *thePath = newInstance(Path);
	const AIUpdateInterface *ai = obj->getAI();
	ObjectID avoidObject = INVALID_ID;
	if (ai) {
		avoidObject = ai->getBuildingToNotPathAround();
	}

	// If it is an aircraft that circles (like raptors & migs) we need to adjust the destination
	// to one that doesn't clip buildings.
	Bool checkClips = false;
	if (ai && ai->getCurLocomotor()) {
		if (ai->getCurLocomotor()->getAppearance() == LOCO_WINGS) {
			checkClips = true;
		}
	}

	Real radius = 100;
	Coord3D adjDest = *to;
	if (checkClips) {
		circleClipsTallBuilding(obj->getPosition(), to, radius, avoidObject, &adjDest);
	}
	thePath->prependNode(&adjDest, LAYER_GROUND);
	Coord3D pos = *obj->getPosition();
	pos.z = to->z;
	thePath->prependNode( &pos, LAYER_GROUND );
	Int limit = 20;
	PathNode *curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		Coord3D newPos1, newPos2, newPos3;
		if (segmentIntersectsTallBuilding(curNode, curNode->getNext(), avoidObject, &newPos1, &newPos2, &newPos3)) {
			PathNode *newNode3 = newInstance(PathNode);
			newNode3->setPosition( &newPos3 );
			newNode3->setLayer(LAYER_GROUND);	
			curNode->append(newNode3);
			PathNode *newNode2 = newInstance(PathNode);
			newNode2->setPosition( &newPos2 );
			newNode2->setLayer(LAYER_GROUND);	
			curNode->append(newNode2);
			PathNode *newNode1 = newInstance(PathNode);
			newNode1->setPosition( &newPos1 );
			newNode1->setLayer(LAYER_GROUND);	
			curNode->append(newNode1);
			curNode = newNode2;
		}
		curNode = curNode->getNext();
		limit--;
		if (limit<0) break;
	}

	curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		curNode->setNextOptimized(curNode->getNext());
		curNode = curNode->getNext();
	}
	thePath->markOptimized();
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
		TheAI->pathfinder()->setDebugPath(thePath);
	}

	return thePath;
}





struct Pathfinder::QueueServer
{
	Pathfinder *pathfinder;
	UnsignedInt now;
	/* A flow field build is its own kind of work: a cross-map corridor is about a hundred and fifty
		 clusters, and a 180-unit order lays out a field for every 8x8 block its formation's goals fall
		 in, which all landed on the order's frame (90 ms). The frame stops starting requests once its
		 clusters are spent, and the rest find their fields on the next one. */
	Bool hasBudget( void ) const
	{
		if( pathfinder->m_flowField && pathfinder->m_flowField->getFrameWork() >= FlowFieldEngine::kQueueWorkPerFrame )
			return FALSE;
		return pathfinder->m_attackSearchesUnserved > 0 ||
			pathfinder->m_cumulativeCellsAllocated < pathfinder->m_queueCellBudget;
	}
	Bool serve( PathRequestRing &ring ) { return pathfinder->serveQueuedRequest( ring, now ); }
};

/** One unit's turn in the queue: the unit at the head of ring asks for its path.  FALSE when the
	* frame's cells ran out inside its search, which leaves it at the head to carry on next frame. */
Bool Pathfinder::serveQueuedRequest( PathRequestRing &ring, UnsignedInt now )
{
	const ObjectID id = ring.front();
	const Int waited = (Int)(now - ring.queuedFrame[ring.head]);
	Object *obj = TheGameLogic->findObjectByID(id);
	m_isQueuedForPath[id] = false;
	ring.ids[ring.head] = INVALID_ID;
	--m_queueRequestsLeft;
	m_search.claimed = FALSE;
	if (obj) {
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (ai) {
			m_queueOwnerID = id;
			ai->doPathfind(this);
			m_queueOwnerID = INVALID_ID;
		}
	}
	// its turn has come, whether it took the search made for it or found it no longer needed one
	for (Int i = 0; i < m_attackSearchCount; ++i) {
		if (m_attackSearches[i].owner == id) {
			m_attackSearches[i].owner = INVALID_ID;
			--m_attackSearchesUnserved;
			break;
		}
	}
	/* A stopped search its unit did not come back for: gone, or asking something else now.  Only this
		 unit's: with two lines, an answer settleSuspendedSearch kept for a computer player's unit can
		 still be held while a human player's unit has its turn. */
	if (m_search.owner == id && !m_search.claimed) {
		dropSuspendedSearch();
	}
	if (m_search.owner == id) {
		// the frame's cells ran out inside this unit's search: it keeps the head of its line and
		// carries on from the same cell next frame, so nobody behind it is answered first
		ring.ids[ring.head] = id;
		m_isQueuedForPath[id] = true;
		return FALSE;
	}
	// counted as it leaves the queue: a search carried over frames is one request, waiting until it ends
	thePFQServed++;
	thePFQWaitSum += waited;
	if (waited > thePFQWaitMax)
		thePFQWaitMax = waited;
	if (waited > LOGICFRAMES_PER_SECOND)
		thePFQLate++;
	if (&ring == &m_humanQueue) {
		thePFQHumanServed++;
		if (waited > thePFQHumanWaitMax)
			thePFQHumanWaitMax = waited;
	}
	return TRUE;
}

/**
 * Process some path requests in the pathfind queue.
 */
//DECLARE_PERF_TIMER(processPathfindQueue)
void Pathfinder::processPathfindQueue(void)
{
	PathProfile pfProfile( PF_QUEUE );
	//USE_PERF_TIMER(processPathfindQueue)
	if (!m_isMapReady) {
		return;
	}
	if (m_flowField && TheGameLogic)
		m_flowField->updateCongestion(TheGameLogic->getFrame());
#ifdef DEBUG_QPF
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
	Int64 startTime64;
	double timeToUpdate=0.0f;
	Int64 endTime64,freq64;
	freq64 = Clock_Ticks_Per_Second();
	startTime64 = Clock_Ticks();
#endif
#endif



	/* The full zone pass, a slice a frame (PathfindZoneManager::stepRebuild).  The searches below
		 read the zones from before it until the frame it swaps.  A map of up to 65536 cells does the
		 whole pass in the frame it starts, and that frame searches nothing, as every zone frame used
		 to: on those maps the game plays as it did. */
	if (m_zoneManager.isRebuilding() || m_zoneManager.needToCalculateZones())
	{
		const Bool starting = !m_zoneManager.isRebuilding();
		if (starting) {
			m_zoneManager.beginRebuild(m_map, m_layers, m_extent);
		}
		if (m_zoneManager.stepRebuild(PathfindZoneManager::REBUILD_CELLS_PER_FRAME)) {
			dropSuspendedSearch();		// its corridor is in the old zone numbers; the unit starts over
			if (starting) {
				return;
			}
		}
	}

	// Get the current logical extent.
	Region3D terrainExtent;
	TheTerrainLogic->getExtent( &terrainExtent );
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(terrainExtent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(terrainExtent.hi.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(terrainExtent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.y = REAL_TO_INT_FLOOR(terrainExtent.hi.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x--;
	bounds.hi.y--;
	m_logicalExtent = bounds;

	m_cumulativeCellsAllocated = 0;	// Number of pathfind cells examined.
	/* The cell budget bounds how much *searching* a frame does and says nothing about how many
		 requests it starts, which is where the bursts come from: a match averages under two path
		 requests a logic frame, and the frames that run long are the ones where a group order or a
		 wave of repaths puts ten of them in the queue at once and the frame answers all ten. A cap on
		 requests never bites the average - the queue drains at this rate every frame, which is many
		 times the demand - and clips the burst onto the next frame or two. */
	/* Three, fitted. Against no cap at all it is faster and drives better at the same time: mean
		 logic frame 1.37ms to 1.24, p99 5.13 to 4.69, blocked unit-frames 7,673 a match to 7,191, and
		 the searches themselves 25,202 to 21,995 - a unit whose request waits a frame often no longer
		 needs the second, third and fourth repath it used to make while jammed. Two is a shade faster
		 still and the movement gives way: blocked back up to 8,531, units left stuck 12 to 21. */
	/* Tried against an 841-unit order, 2026-09-19: one extra request a frame for every sixteen
		 waiting answered the backlog sooner and made the army leave later, the last unit 23.2 s after
		 the order against 19.1 s, with one of them never arriving. The back of a packed army waits for
		 the front to clear, not for its path, and more paths at once is more units shoving. */
	/* Kept at three per frame when logic runs at twice the retail rate rather than halved: one and a half is not a
		 count, two was measured worse, and the cap is there to clip a burst within a frame, which a
		 frame half as long needs no less. */
	/* "Many times the demand" stops being true twenty minutes into a 4v4 between Hard computers: a
		 match then asks for close to three paths a frame, the cap holds 60% of all frames, the queue
		 stands 300 to 600 deep, and a unit given an order waits up to 239 frames (4 s) for its path.
		 So past 180 waiting, a second of draining at three, the cap rises by one for every 60 more,
		 to six at most, and the cell budget still bounds the frame. Iron Dragon, four seeds of 90000
		 frames on Hard: longest wait 239, 104, 164, 109 frames to 109, 88, 102, 97, blocked unit-frames
		 per 1000 frames 3,696 to 3,355, wedged 933 to 925, p99.9 35.9 to 36.6 ms with four matches on
		 the box (a one-frame control moved it to 34.6). Medium likewise, Easy never gets that deep.
		 Up to twelve a frame cut the wait further and drove worse (blocked 3,814 to 5,402). The
		 841-unit order is held by the cell budget, not by this, and leaves as it did. */
	enum { PATHFIND_REQUESTS_PER_FRAME = 3, PATHFIND_REQUESTS_PER_FRAME_DEEP = 6, FLOWFIELD_REQUESTS_PER_FRAME = 128 };
	Int requestCap = (m_flowField && m_flowField->isReady()) ? FLOWFIELD_REQUESTS_PER_FRAME : PATHFIND_REQUESTS_PER_FRAME;
	/* Both lines count towards the depth and share the cap.  With no human player's unit waiting it
		 is the one queue it always was, in the same order. */
	const Int depth = m_humanQueue.depth() + m_computerQueue.depth();
	if (!(m_flowField && m_flowField->isReady()))
	{
		if (depth > PATHFIND_DEEP_QUEUE)
			requestCap += (depth - PATHFIND_DEEP_QUEUE) / PATHFIND_DEEP_STEP;
		if (requestCap > PATHFIND_REQUESTS_PER_FRAME_DEEP)
			requestCap = PATHFIND_REQUESTS_PER_FRAME_DEEP;
	}

	const ObjectID stoppedOwner = (m_search.owner != INVALID_ID && !m_search.done) ? m_search.owner : INVALID_ID;
	/* Since searches stop on the frame's cells and carry on next frame, the cells are what drains a
		 backlog, and they stayed at 2500 a frame however deep it got while the request cap above
		 grew: 60 Rangers ordered behind 240 Red Guards sent across Twilight Flame moved in a mean of
		 270 frames, 261 with no stopping at all, 81 with nobody ahead of them.  The cells now grow
		 with the depth the way the cap does, to four times (Pathfinder_queueCellBudget): 240 frames,
		 and 487.9 to 340.9 with 480 Red Guards across Death Valley.  The cost is about 1.3 ms for
		 10000 cells: there the order's frame went 6.3-6.8 ms to 7.7-8.5 and p99.9 4.25-4.50 to
		 4.25-5.50 over three runs each, and no frame's queue took over 3 ms in either build. */
	const Bool humanWaitsOnComputer = stoppedOwner != INVALID_ID && !m_humanQueue.isEmpty() &&
		!m_computerQueue.isEmpty() && m_computerQueue.front() == stoppedOwner;
	m_queueCellBudget = Pathfinder_queueCellBudget( PATHFIND_CELLS_PER_FRAME, depth, humanWaitsOnComputer );

	QueueServer server;
	server.pathfinder = this;
	server.now = TheGameLogic->getFrame();
	m_queueRequestsLeft = requestCap;
	const Int pathsFound = Pathfinder_servePathQueues( m_humanQueue, m_computerQueue, stoppedOwner, requestCap, server );
	m_attackSearchCount = 0;
	m_attackSearchesUnserved = 0;
	if (m_flowField)
		m_flowField->refreshStaleFields(server.now);
	if (!m_humanQueue.isEmpty() || !m_computerQueue.isEmpty()) {
		if (m_cumulativeCellsAllocated >= m_queueCellBudget)
			thePFQCellFrames++;
		else
			thePFQCapFrames++;
	}
	if (pathsFound>0) {
#ifdef DEBUG_QPF
#if defined _DEBUG || defined _INTERNAL
		endTime64 = Clock_Ticks();
		timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));
		if (timeToUpdate>0.01f) 
		{
			DEBUG_LOG(("%d Pathfind queue: %d paths, %d cells", TheGameLogic->getFrame(), pathsFound, m_cumulativeCellsAllocated));
			DEBUG_LOG(("Time %f (%f)", timeToUpdate, (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
			DEBUG_LOG(("\n"));
		}
#endif
#endif
	}
#if defined _DEBUG || defined _INTERNAL
	doDebugIcons();
#endif

}


void Pathfinder::checkChangeLayers(PathfindCell *parentCell)
{
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		if (parentCell->getConnectLayer() != LAYER_INVALID) {
			newCellCoord.x = parentCell->getXIndex();
			newCellCoord.y = parentCell->getYIndex();

			if (parentCell->getConnectLayer() == LAYER_GROUND) {
				newCell = getCell(LAYER_GROUND, newCellCoord.x, newCellCoord.y );
			}	else {
				newCell = getCell(parentCell->getConnectLayer(), newCellCoord.x, newCellCoord.y);
			}
			DEBUG_ASSERTCRASH(newCell, ("Couldn't find cell."));
			if (newCell) {
				Bool onList = false;
				if (newCell->hasInfo()) {
					if (newCell->getOpen() || newCell->getClosed())
					{
						// already on one of the lists 
						onList = true;
					}
				}
				if (!onList) {
					if (!newCell->allocateInfo(newCellCoord)) {
						// Out of cells for pathing...
						return;
					}
					// compute cost of path thus far
					// keep track of path we're building - point back to cell we moved here from
					newCell->setParentCell(parentCell) ;
					// store cost of this path
					newCell->setCostSoFar(parentCell->getCostSoFar()); // same as parent cost
					newCell->setTotalCost(parentCell->getTotalCost()) ;
					// insert newCell in open list such that open list is sorted, smallest total path cost first
					m_openList = newCell->putOnSortedOpenList( m_openList );

				}
			}
		}
}


struct ExamineCellsStruct
{
	Pathfinder					*thePathfinder;
	const LocomotorSet	*theLoco;
	Bool								centerInCell;
	Bool								isHuman;
	Bool								isCrusher;		///< worked out once per probe, not once per cell along it
	Int									radius;
	const Object				*obj;
	PathfindCell				*goalCell;
};

/*static*/ Int Pathfinder::examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ExamineCellsStruct* d = (ExamineCellsStruct*)userData;
	if (d->thePathfinder->m_isTunneling) return 1; // abort.
	if (from && to) {
			if (!d->thePathfinder->validMovementPosition( d->isCrusher, d->theLoco->getValidSurfaces(), to, from )) {
				return 1;
			}
			if ( (to->getLayer() == LAYER_GROUND) && !d->thePathfinder->m_zoneManager.isPassable(to_x, to_y) ) {
				return 1;
			}
			Bool onList = false;
			if (to->hasInfo()) {
				if (to->getOpen() || to->getClosed())
				{
					// already on one of the lists 
					onList = true;
				}
			}
			if (to->getPinched()) {
				return 1; // abort.
			}
			if (d->isHuman) {
				// check if new cell is in logical map.	(computer can move off logical map)
				if (to_x < d->thePathfinder->m_logicalExtent.lo.x) return 1; // abort
				if (to_y < d->thePathfinder->m_logicalExtent.lo.y) return 1; // abort 
				if (to_x > d->thePathfinder->m_logicalExtent.hi.x) return 1; // abort 
				if (to_y > d->thePathfinder->m_logicalExtent.hi.y) return 1; // abort 
			}
			TCheckMovementInfo info;
			info.cell.x = to_x;
			info.cell.y = to_y;
			info.layer = from->getLayer();
			info.centerInCell = d->centerInCell;
			info.radius = d->radius;
			info.considerTransient = false;
			info.acceptableSurfaces = d->theLoco->getValidSurfaces();
			pfBump( PF_MC_LINE );
			if (!d->thePathfinder->checkForMovement(d->obj, info) || info.enemyFixed) {
				return 1; //abort.
			}	
			if (info.enemyFixed) {
				return 1; //abort.
			}
			ICoord2D newCellCoord;
			newCellCoord.x = to_x;
			newCellCoord.y = to_y;

			Int travelStep = COST_ORTHOGONAL;
			UnsignedInt newCostSoFar;
			if (thePathPrefersRoads) {
				// a half-price straight line undercuts every road detour, so price it like a real step
				const Int dx = to_x - from->getXIndex();
				const Int dy = to_y - from->getYIndex();
				Int step = (dx != 0 && dy != 0) ? COST_DIAGONAL : COST_ORTHOGONAL;
				step = roadAdjustedStep(step, to);
				newCostSoFar = from->getCostSoFar() + step;
				travelStep = step;
			} else {
				newCostSoFar = from->getCostSoFar( ) + 0.5f*COST_ORTHOGONAL;
			}
			if (to->getType() == PathfindCell::CELL_CLIFF ) {
				return 1;
			}
			if (info.allyFixedCount) {
				return 1;
			} else if (info.enemyFixed) {
				return 1;
			}

			if (!to->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
 				return 1;
			}								
			to->setBlockedByAlly(false);
			/* The shortcut probe has to be priced the same way the ordinary expansion is, or it
				 undercuts it: a straight run at the goal that pays nothing for traffic would beat
				 every route the flow model just spent its cost steering units onto. */
			{
				const UnsignedInt travel = from->getTravelSoFar() + travelStep;
				to->setTravelSoFar(travel);
				if (d->thePathfinder->flowCostsOn() && to->getLayer()==LAYER_GROUND) {
					newCostSoFar += d->thePathfinder->flowStepCost(travelStep, to_x, to_y, d->radius, travel);
				}
			}
			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );
			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less, 
				// the new cell is on a longer path, so skip it
				if (to->getCostSoFar() <= newCostSoFar)
					return 0; // keep going.
			}
			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			//DEBUG_LOG(("Cell (%d,%d), Parent cost %d, newCostSoFar %d, cost rem %d, tot %d\n", 
			//	to->getXIndex(), to->getYIndex(), 
			//	to->costSoFar(from), newCostSoFar, costRemaining, to->getCostSoFar() + costRemaining));

			// if to was on closed list, remove it from the list
			if (to->getClosed())
				d->thePathfinder->m_closedList = to->removeFromClosedList( d->thePathfinder->m_closedList );

			// if the to was already on the open list, remove it so it can be re-inserted in order
			if (to->getOpen())
				d->thePathfinder->m_openList = to->removeFromOpenList( d->thePathfinder->m_openList );

			// insert to in open list such that open list is sorted, smallest total path cost first
			d->thePathfinder->m_openList = to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}




Int Pathfinder::examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell, const LocomotorSet& locomotorSet, 
																				 Bool isHuman, Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
																				 const Object *obj)
{
	pfBump( PF_EXPAND );
		Bool canPathThroughUnits = false;
		if (obj && obj->getAIUpdateInterface()) {
			canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
		}
		Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
		/* The straight-line-to-goal probe below walks every cell between this cell and the goal and
			 runs a full checkForMovement on each of them.  EA fired it from *every* cell the search
			 expanded, so an open map cost O(cells expanded * distance to goal) movement checks - a
			 single 5000-cell search was measured at 1.4 million of them, and that was the whole of the
			 pathfinder's frame time.  The probe only ever adds shortcut cells to the open list, so
			 skipping one costs nothing but a little more exploring; fire it only when this cell is
			 strictly closer to the goal than any cell we have probed from in this search, which is
			 exactly when the shortcut has a new chance of getting through.  Deterministic: the state
			 is a plain function of the search's own cell order and is cleared with the lists. */
		Bool probeToGoal = false;
		if (goalCell) {
			Int pdx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
			Int pdy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
			Int pdSqr = pdx*pdx + pdy*pdy;
			if (pdSqr < m_probeBestDistSqr) {
				m_probeBestDistSqr = pdSqr;
				probeToGoal = true;
			}
		}
		if (probeToGoal && !m_isTunneling && !locomotorSet.isDownhillOnly() && goalCell) {
			ExamineCellsStruct info;
			info.thePathfinder = this;
			info.theLoco = &locomotorSet;
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.obj = obj;
			info.isHuman = isHuman;
			info.isCrusher = isCrusher;
			info.goalCell = goalCell;
			ICoord2D start, end;
			start.x = parentCell->getXIndex();
			start.y = parentCell->getYIndex();
			end.x = goalCell->getXIndex();
			end.y = goalCell->getYIndex();
			iterateCellsAlongLine(start, end, parentCell->getLayer(), examineCellsCallback, &info);
		}

		Int cellCount = 0;
		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] = 
		{ 
			{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, 
			{ 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } 
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = {false, false, false, false, false, false, false};

		UnsignedInt newCostSoFar;

		/* The parent's ground height is the same for all eight neighbours, so the downhill and cliff
			 checks below read it once per expansion rather than once per neighbour. Fetched only when
			 one of them first asks, because most expansions never need it. */
		Bool hasParentHeight = false;
		Real parentHeight = 0.0f;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// a diagonal needs one of its two orthogonal sides open; that is known before any lookup
			// (the orthogonals all ran first), so a closed corner costs nothing
			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			if (isHuman) {
				// check if new cell is in logical map.	(computer can move off logical map)
				if (newCellCoord.x < m_logicalExtent.lo.x) continue;
				if (newCellCoord.y < m_logicalExtent.lo.y) continue;
				if (newCellCoord.x > m_logicalExtent.hi.x) continue;
				if (newCellCoord.y > m_logicalExtent.hi.y) continue;
			}

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == NULL)
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists
					onList = true;
				}
			}
			if (onList) {
				// we have already examined this one, so continue.
				continue;
			}

			Bool notZonePassable = false;
			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				notZonePassable = true;
			}

			// do the gravity check here
			if ( locomotorSet.isDownhillOnly() )
			{
				if (!hasParentHeight) {
					parentHeight = TheTerrainLogic->getGroundHeight(parentCell->getXIndex() * PATHFIND_CELL_SIZE_F, parentCell->getYIndex() * PATHFIND_CELL_SIZE_F);
					hasParentHeight = true;
				}
				const Real toHeight = TheTerrainLogic->getGroundHeight(newCellCoord.x * PATHFIND_CELL_SIZE_F, newCellCoord.y * PATHFIND_CELL_SIZE_F);

				if ( parentHeight < toHeight )
					continue;
			}



			Bool movementValid = true;
			Bool dozerHack = false;
			if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
			}	else {
				movementValid = false;
				if (obj->isKindOf(KINDOF_DOZER)) {
					if (newCell->getType()==PathfindCell::CELL_OBSTACLE) {
						Object *obstacle = TheGameLogic->findObjectByID(newCell->getObstacleID());
						if (obstacle && !(obj->getRelationship(obstacle)==ENEMIES)) {
							movementValid = true;
							dozerHack = true;
						}
					}
				}
				if (!movementValid && !m_isTunneling) {
					continue;
				}
			}	
			if (!dozerHack) 
				neighborFlags[i] = true;

			TCheckMovementInfo info;
			info.cell = newCellCoord;
			info.layer = parentCell->getLayer();
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.considerTransient = false;
			info.acceptableSurfaces = locomotorSet.getValidSurfaces();
			Int dx = newCellCoord.x-startCellNdx.x;
			Int dy = newCellCoord.y-startCellNdx.y;
			if (dx<0) dx = -dx;
			if (dy<0) dy = -dy;
			if (dx>1+radius) info.considerTransient = false;
			if (dy>1+radius) info.considerTransient = false;
			pfBump( PF_MC_EXPAND );
			if (!checkForMovement(obj, info) || info.enemyFixed) {
				if (!m_isTunneling) {
					continue;
				}
				movementValid = false;
			}	
			if (movementValid && !newCell->getPinched()) {
				//Note to self - only turn off tunneling after check for movement.jba. 
				m_isTunneling = false;
			}
			if (!newCell->hasInfo() && !newCell->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
				return cellCount;
			}
			/* Every cell the search takes, not only one that needed its info allocated, as EA counted: a
				 cell somebody stands on has its info already, so across a battlefield a search went by every
				 limit its caller set.  Ten thousand units: attack searches of 11,844 cells against 2500. */
			cellCount++;

			newCostSoFar = newCell->costSoFar( parentCell );

			/* The flow charge.  Ground covered is tracked separately from cost paid, because the
				 crossing charge asks "when will we be standing here" and a detour taken to dodge
				 somebody does not slow the unit down - charging the penalties into the clock as well
				 would have the search believe it arrives whole seconds later than it does. */
			{
				Int stepBase = (i>=firstDiagonal) ? COST_DIAGONAL : COST_ORTHOGONAL;
				stepBase = roadAdjustedStep(stepBase, newCell);
				const UnsignedInt travel = parentCell->getTravelSoFar() + stepBase;
				newCell->setTravelSoFar(travel);
				if (m_flowCosts && newCell->getLayer()==LAYER_GROUND) {
					newCostSoFar += flowStepCost(stepBase, newCellCoord.x, newCellCoord.y, radius, travel);
				}
			}

			if (info.allyMoving && dx<10 && dy<10) {
				newCostSoFar += 3*COST_DIAGONAL;
			}
			if (newCell->getType() == PathfindCell::CELL_CLIFF && !newCell->getPinched() ) {
				if (!hasParentHeight) {
					parentHeight = TheTerrainLogic->getGroundHeight(parentCell->getXIndex() * PATHFIND_CELL_SIZE_F, parentCell->getYIndex() * PATHFIND_CELL_SIZE_F);
					hasParentHeight = true;
				}
				const Real toHeight = TheTerrainLogic->getGroundHeight(newCellCoord.x * PATHFIND_CELL_SIZE_F, newCellCoord.y * PATHFIND_CELL_SIZE_F);

				if ( fabs(parentHeight - toHeight)<PATHFIND_CELL_SIZE_F) {
					newCostSoFar += 7*COST_DIAGONAL;
				}
			} else if (newCell->getPinched()) {
				// (a footprint-scaled penalty here was tried and reverted: along cliff and building
				// edges it inflated vehicle path costs the heuristic knows nothing about, so long
				// searches ballooned, exhausted the cell pool and hitched - retail flat cost)
				newCostSoFar += COST_ORTHOGONAL;
			}
			newCell->setBlockedByAlly(false);
			if (info.allyFixedCount>0) {
				newCell->setBlockedByAlly(!canPathThroughUnits);
				newCostSoFar += 3*COST_DIAGONAL;
			}
			Int costRemaining = goalCell ? newCell->costToGoal( goalCell ) : 0;
			if (notZonePassable) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}
			//
			// A hundred cells of detour per obstacle cell - it buys "go round unless there is no
			// way round at all", which is right for a wall and wrong for a site the builder is
			// entitled to cross: a footprint is many cells, so the builder was walking the length
			// of the base to avoid its own half-built barracks.  It crosses at plain ground cost.
			//
			if (newCell->getType()==PathfindCell::CELL_OBSTACLE && !builderMayCross(newCell)) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}
			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less, 
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}
			if (m_isTunneling) {
				if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
					newCostSoFar += 10*COST_ORTHOGONAL;
				}
			}
			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			if (m_isTunneling) {
				costRemaining = 0; // find the closest valid cell.
			}
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			//DEBUG_LOG(("Cell (%d,%d), Parent cost %d, newCostSoFar %d, cost rem %d, tot %d\n", 
			//	newCell->getXIndex(), newCell->getYIndex(), 
			//	newCell->costSoFar(parentCell), newCostSoFar, costRemaining, newCell->getCostSoFar() + costRemaining));

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				m_closedList = newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				m_openList = newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = newCell->putOnSortedOpenList( m_openList );
		}
	return cellCount;
}


void ShutInGoals::clear( void )
{
	for (Entry &entry : m_entries) {
		entry.goal.x = entry.goal.y = 0;
		entry.locoClass = 0;
		entry.entered = INVALID_ID;
		entry.nearest.zero();
		entry.until = 0;
	}
	m_oldest = 0;
}

/// Whole cells, so a unit that stands anywhere in the spot's own cell is no nearer than the spot.
static Int cellDistanceSqr( const ICoord2D &cell, const Coord3D &pos )
{
	const Int dx = REAL_TO_INT_FLOOR(pos.x / PATHFIND_CELL_SIZE_F) - cell.x;
	const Int dy = REAL_TO_INT_FLOOR(pos.y / PATHFIND_CELL_SIZE_F) - cell.y;
	return dx*dx + dy*dy;
}

Bool ShutInGoals::isSameSpot( const Coord3D &one, const Coord3D &other )
{
	const Real reach = SPOT_CELLS * PATHFIND_CELL_SIZE_F;
	return fabs(one.x - other.x) <= reach && fabs(one.y - other.y) <= reach;
}

Bool ShutInGoals::Entry::answers( const ICoord2D &wanted, Int unitClass, ObjectID unitEnters, const Coord3D &from ) const
{
	if (goal.x != wanted.x || goal.y != wanted.y || locoClass != unitClass || entered != unitEnters)
		return FALSE;
	return entered == INVALID_ID || isSameSpot(nearest, from);
}

void ShutInGoals::note( const ICoord2D &goal, Int locoClass, ObjectID entered, const Coord3D &nearest, UnsignedInt frame )
{
	Entry *kept = NULL;
	for (Entry &entry : m_entries) {
		if (entry.until != 0 && entry.answers(goal, locoClass, entered, nearest))
			kept = &entry;
	}
	if (kept == NULL) {
		kept = &m_entries[m_oldest];
		m_oldest = (m_oldest + 1) % GOALS_KEPT;
	}
	kept->goal = goal;
	kept->locoClass = locoClass;
	kept->entered = entered;
	kept->nearest = nearest;
	const Int secondsKept = entered == INVALID_ID ? SECONDS_KEPT : ENTERED_SECONDS_KEPT;
	kept->until = frame + (UnsignedInt)( secondsKept * LOGICFRAMES_PER_GAME_SECOND );
}

const Coord3D *ShutInGoals::find( const ICoord2D &goal, Int locoClass, ObjectID entered, const Coord3D &from, UnsignedInt frame ) const
{
	for (const Entry &entry : m_entries) {
		if (frame >= entry.until || !entry.answers(goal, locoClass, entered, from))
			continue;
		// nearer than that search ever got: the wall is behind this unit, and its own search may get in
		if (entered != INVALID_ID && cellDistanceSqr(goal, from) < cellDistanceSqr(goal, entry.nearest))
			continue;
		return &entry.nearest;
	}
	return NULL;
}

void ShutInGoals::xfer( Xfer *xfer, XferVersion pathfinderVersion )
{
	for (Entry &entry : m_entries) {
		xfer->xferICoord2D( &entry.goal );
		xfer->xferInt( &entry.locoClass );
		if (pathfinderVersion >= 8)
			xfer->xferObjectID( &entry.entered );
		xfer->xferCoord3D( &entry.nearest );
		xfer->xferUnsignedInt( &entry.until );
	}
	xfer->xferInt( &m_oldest );
	if (m_oldest < 0 || m_oldest >= GOALS_KEPT)
		throw SC_INVALID_DATA;
}

void Pathfinder::noteShutInGoal( const Object *obj, const LocomotorSet& locomotorSet, Bool tookEveryCell )
{
	// a goal on a bridge or a wall is on another ground
	if (obj == NULL || m_flowField == NULL ||
			m_search.goalCell->getLayer() != LAYER_GROUND || m_search.closestCell->getLayer() != LAYER_GROUND)
		return;
	ICoord2D goal;
	worldToCell(&m_search.rawTo, &goal);
	Coord3D nearest;
	nearest.x = (m_search.closestCell->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
	nearest.y = (m_search.closestCell->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
	nearest.z = TheTerrainLogic->getGroundHeight(nearest.x, nearest.y);
	/* A structure's cells are never in the zone of the ground round it, so the block search finds no way in to
		 one that stands in the open either.  Only a whole search that ends where it began says nothing gets in:
		 one that got nearer goes on from there the next time it is asked. */
	if (m_ignoreObstacleID != INVALID_ID && !(tookEveryCell && ShutInGoals::isSameSpot(m_search.from, nearest)))
		return;
	m_shutInGoals.note(goal, FlowFieldEngine::classifyUnit(obj, locomotorSet), m_ignoreObstacleID, nearest, TheGameLogic->getFrame());
}

Path *Pathfinder::pathTowardShutInGoal( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *rawTo )
{
	if (obj == NULL || m_flowField == NULL)
		return NULL;
	ICoord2D goal;
	worldToCell(rawTo, &goal);
	const ObjectID entered = m_ignoreObstacleID;
	const Coord3D *known = m_shutInGoals.find(goal, FlowFieldEngine::classifyUnit(obj, locomotorSet), entered, *from, TheGameLogic->getFrame());
	if (known == NULL)
		return NULL;
	// the ones before it stand there already
	Coord3D nearest = *known;
	Path *path = NULL;
	// the spot is short of the structure, so the way to it is an ordinary one
	m_ignoreObstacleID = INVALID_ID;
	if (adjustDestination(obj, locomotorSet, &nearest))
		path = createFlowFieldPath(obj, locomotorSet, from, &nearest, FALSE, NULL);
	m_ignoreObstacleID = entered;
	return path;
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
void Pathfinder::noteFlowCongestion( const Coord3D &pos )
{
	if (m_flowField)
		m_flowField->noteCongestion(pos);
}

Path *Pathfinder::createFlowFieldPath(
	const Object *obj,
	const LocomotorSet &locomotorSet,
	const Coord3D *from,
	const Coord3D *to,
	Bool snapToClosest,
	Coord3D *adjustedTo
)
{
	if (!m_isMapReady || !m_flowField || !m_flowField->isReady() || !from || !to)
		return NULL;
	/* A mission's scripts were timed against EA's own paths.  In the second Zero Hour GLA mission the
		 intro's Humvee patrol ran its corner wide on a flow route and crushed the three rocket soldiers the
		 cutscene waits on, so it never ended.  A unit moving on a script's order in a mission takes
		 classic A* as EA's game did; the player's own orders keep the flow field.  A unit on a waypoint path
		 the maker of a skirmish map drew takes A* too: over open ground a flow route bows off the line between
		 two points, 62 off a leg 400 long, and the convoy left its road (SUPZH's report). */
	const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : NULL;
	if (ai && TheGameLogic
		&& (ai->isFollowingDrawnPath() || (TheGameLogic->isMissionGame() && ai->getLastCommandSource() == CMD_FROM_SCRIPT)))
		return NULL;
	/* A path into a building (enter, garrison, dock, a tunnel mouth, a dozer to its site) is classic
		 A*'s, which walks into the ignored footprint.  The flow grid holds every footprint shut, so the
		 goal was moved out of it, and the unit circled the building and barely got in. */
	if (m_ignoreObstacleID != INVALID_ID)
		return NULL;

	const LocomotorSurfaceTypeMask surfaces = locomotorSet.getValidSurfaces();
	if ((surfaces & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER)) == 0)
		return NULL;
	if ((surfaces & LOCOMOTORSURFACE_AIR) && !(surfaces & LOCOMOTORSURFACE_GROUND))
		return NULL;

	Coord3D clippedFrom = *from;
	Coord3D clippedTo = *to;
	clip(&clippedFrom, &clippedTo);

	PathfindLayerEnum startLayer = obj ? obj->getLayer() : LAYER_GROUND;
	PathfindLayerEnum goalLayer = TheTerrainLogic ? TheTerrainLogic->getLayerForDestination(&clippedTo) : LAYER_GROUND;
	if (startLayer == LAYER_WALL || goalLayer == LAYER_WALL)
		return NULL;

	ICoord2D startCell, goalCell;
	worldToCell(&clippedFrom, &startCell);
	worldToCell(&clippedTo, &goalCell);
	// and so is a builder's way onto or off a site still going up (builderMayCross)
	if (builderMayCross(getCell(startLayer, startCell.x, startCell.y)) || builderMayCross(getCell(goalLayer, goalCell.x, goalCell.y)))
		return NULL;

	const FlowLocoClass locoClass = FlowFieldEngine::classifyUnit(obj, locomotorSet);
	const UnsignedInt currentFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;

	ICoord2D nearStart;
	if (m_flowField->findNearestPassableCell(startCell.x, startCell.y, startLayer, locoClass, 2, nearStart))
	{
		// a deck cell when the start is on a bridge: a unit at its rail was routed from the ground under it
		startCell = nearStart;
	}

	const Bool allowSnap = snapToClosest || m_ignoreUnderConstruction;
	ICoord2D nearGoal = goalCell;
	if (allowSnap)
	{
		if (!m_flowField->findNearestPassableCell(goalCell.x, goalCell.y, goalLayer, locoClass, 8, nearGoal, &startCell))
			return NULL;
		// on the deck when the goal is: a point by a bridge's rail used to send the unit under the bridge
		if (nearGoal.x != goalCell.x || nearGoal.y != goalCell.y)
		{
			goalCell = nearGoal;
			clippedTo.x = (static_cast<Real>(goalCell.x) + 0.5f) * PATHFIND_CELL_SIZE_F;
			clippedTo.y = (static_cast<Real>(goalCell.y) + 0.5f) * PATHFIND_CELL_SIZE_F;
			if (TheTerrainLogic)
				clippedTo.z = TheTerrainLogic->getLayerHeight(clippedTo.x, clippedTo.y, goalLayer);
			if (adjustedTo)
				*adjustedTo = clippedTo;
		}
	}

	ICoord2D anchorGoal = goalCell;
	if (!m_flowField->ensureReachable(
		startCell.x,
		startCell.y,
		startLayer,
		goalCell.x,
		goalCell.y,
		goalLayer,
		locoClass,
		currentFrame,
		&anchorGoal))
	{
		return NULL;
	}

	Path *path = newInstance(Path);
	path->prependNode(&clippedTo, goalLayer);
	path->prependNode(&clippedFrom, startLayer);
	if (path->getFirstNode() && path->getLastNode() && path->getFirstNode() != path->getLastNode())
		path->getFirstNode()->setNextOptimized(path->getLastNode());
	path->setFlowFieldInfo(anchorGoal, goalLayer, static_cast<UnsignedByte>(locoClass));
	path->markOptimized();
	return path;
}

Bool Pathfinder::sampleFlowField(
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	const ICoord2D &anchorGoal,
	PathfindLayerEnum goalLayer,
	UnsignedByte locoClass,
	FlowSampleAhead &ahead,
	ClosestPointOnPathInfo &out,
	Bool &deferred
)
{
	deferred = FALSE;
	if (!m_flowField || !m_flowField->isReady())
		return FALSE;

	const UnsignedInt currentFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	FlowSampleResult sample;
	if (!m_flowField->takeSampleAhead(ahead, unitPos, unitLayer, exactGoalPos, currentFrame, sample))
	{
		sample = m_flowField->sampleDirection(
			unitPos,
			unitLayer,
			exactGoalPos,
			anchorGoal.x,
			anchorGoal.y,
			goalLayer,
			static_cast<FlowLocoClass>(locoClass),
			currentFrame
		);
	}
	deferred = sample.deferred;
	if (!sample.valid)
		return FALSE;

	out.posOnPath = sample.steerPos;
	out.distAlongPath = sample.distRemaining;
	out.layer = sample.layer;
	out.bendDist = sample.bendDist;
	out.bendCos = sample.bendCos;
	return TRUE;
}

void Pathfinder::sampleFlowFieldAhead(
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	const ICoord2D &anchorGoal,
	PathfindLayerEnum goalLayer,
	UnsignedByte locoClass,
	FlowSampleAhead &ahead
) const
{
	if (m_flowField && m_flowField->isReady())
		m_flowField->sampleAhead(unitPos, unitLayer, exactGoalPos, anchorGoal.x, anchorGoal.y, goalLayer, static_cast<FlowLocoClass>(locoClass), ahead);
}

Path *Pathfinder::findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo)
{
	PathProfile pfProfile( PF_FIND );
	// the unit whose search the budget stopped, at the head of the queue again for the same goal:
	// carry on from the cell it stopped on, in the corridor it was laid in, or take the answer
	// another search finished for it in the meantime
	if (obj && obj->getID() == m_search.owner && m_search.owner == m_queueOwnerID &&
			rawTo->x == m_search.rawTo.x && rawTo->y == m_search.rawTo.y) {
		m_search.claimed = TRUE;
		if (m_search.done) {
			Path *path = m_search.result;
			m_search.result = NULL;
			m_search.done = FALSE;
			m_search.owner = INVALID_ID;
			return path;
		}
		return continueFindPath(obj, locomotorSet, TRUE, MAX_INTERNAL_CELL_COUNT);
	}
	/* One of the Apocalypse dead going where the director sent it: the route is a walk down its flow
		 field and no search, so nothing held is touched (ApocalypseDirector::fieldPath).  NULL when the
		 field has no such route, and the search below answers as it always did. */
	if (obj && TheApocalypseDirector->isActive()) {
		Path *field = TheApocalypseDirector->fieldPath(obj, from, rawTo);
		if (field) {
			return field;
		}
	}
	// the main search's state is about to be laid out again; only the queue asks for it, so whatever
	// is held is the head unit's and it has just asked for something else (or an answer another
	// search finished for a computer player's unit, which then asks again at its turn)
	dropSuspendedSearch();
	Path *flowPath = createFlowFieldPath(obj, locomotorSet, from, rawTo, FALSE, NULL);
	if (flowPath != NULL) {
		return flowPath;
	}
	if (!clientSafeQuickDoesPathExist(locomotorSet, from, rawTo)) {
		return NULL;
	}
	Path *towardIt = pathTowardShutInGoal(obj, locomotorSet, from, rawTo);
	if (towardIt != NULL) {
		return towardIt;
	}

	/* the corridor the hierarchical search laid out used to get a second, unrestricted retry
		 when the cell search failed inside it - on the grounds that the corridor can be too
		 tight for the unit's footprint.  That retry searches the whole map, and the whole map
		 is what makes a logic frame take seconds: measured searches ran to 140513 cells / 285ms
		 against a 5000-cell-per-frame budget.  A corridor that is too tight is a corridor to
		 widen, not a reason to drop the corridor, so the retry is gone. */
	Path *pat = internalFindPath(obj, locomotorSet, from, rawTo);
	if (pat!=NULL) {
		return pat;
	}

/* hierarchical build path code.
	if (pat) {

		Path *path = newInstance(Path);
		PathNode *prior = NULL;
		for (PathNode *node = pat->getLastNode(); node; node=node->getPrevious()) {
			Bool unobstructed = true;
			if (prior!=NULL) {
				unobstructed = isLinePassable( obj, locomotorSet.getValidSurfaces(), 
				prior->getLayer(), *prior->getPosition(), *node->getPosition(), false, true);
			}
			if (unobstructed) {
				path->prependNode( node->getPosition(), node->getLayer() );
				path->getFirstNode()->setCanOptimize(node->getCanOptimize());	
				path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
			} else {
				Path *linkPath = findClosestPath(obj, locomotorSet, node->getPosition(), 
					prior->getPosition(), false, 0, true);
				if (linkPath==NULL) {
					DEBUG_LOG(("Couldn't find path - unexpected. jba.\n"));
					continue;
				}
				PathNode *linkNode = linkPath->getLastNode();
				if (linkNode==NULL) {
					DEBUG_LOG(("Empty path - unexpected. jba.\n"));
					continue;
				}
				for (linkNode=linkNode->getPrevious(); linkNode; linkNode=linkNode->getPrevious()) {
					path->prependNode( linkNode->getPosition(), linkNode->getLayer() );
					path->getFirstNode()->setCanOptimize(linkNode->getCanOptimize());
					path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
				}
				linkPath->deleteInstance();
			}
			prior = node;
		}
		pat->deleteInstance();
		path->optimize(obj, locomotorSet.getValidSurfaces(), false);
		if (TheGlobalData->m_debugAI) {
			setDebugPath(path);
		}
		return path;
	}
*/
	return NULL; 
}
/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internalFindPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, 
													 const Coord3D *rawTo)
{
	//CRCDEBUG_LOG(("Pathfinder::findPath()\n"));
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path...\n"));
#endif

	Bool centerInCell = true;
	Int radius = 0;
	if (obj) {
		getRadiusAndCenter(obj, radius, centerInCell);
	}
	// the goal is found and checked with the footprint the unit reserves there, the search with its body
	Bool goalCenter;
	Int goalRadius;
	getRadiusAndCenter(obj, goalRadius, goalCenter, TRUE);
	beginFlowSearch(obj);

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug.\n"));
		return NULL;
	}
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	if (m_isMapReady == false) {
		return NULL;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	if (!goalCenter) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, to );
	if (goalCell == NULL) {
		return NULL;
	}

	ICoord2D cell;
	worldToCell( to, &cell );

	if (!checkDestination(obj, cell.x, cell.y, destinationLayer, goalRadius, goalCenter)) {
		return NULL;
	}
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&clipFrom, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == NULL) {
		return NULL;
	}

	//
	// Determine if this pathfind is "tunneling" or not.
	// A tunneling pathfind starts from within an obstacle, and is allowed
	// to ignore obstacle cells until it reaches a cell that is no longer
	// classified as an obstacle.  At that point, the pathfind behaves normally.
	//
	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE)	{
		m_isTunneling = true;
	}
	else {
		m_isTunneling = false;
	}

	Int zone1, zone2;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone()); 
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());

	if (layer==LAYER_WALL && zone1 == 0) {
		return NULL;
	}

	if (destinationLayer==LAYER_WALL && zone2 == 0) {
		return NULL;
	}

	// the same screen again, inside the search: a builder crossing its own site is the third way of
	// "moving into or out of a building" that this test already knows about
	if (goalCell->isObstaclePresent(m_ignoreObstacleID) || m_isTunneling || m_ignoreUnderConstruction) {
		// Use terrain zones instead of building zones, since we are moving into or out of a building.
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone2);
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1); 
	}																																 

	//DEBUG_LOG(("Zones %d to %d\n", zone1, zone2));

	if ( zone1 != zone2) {
		//DEBUG_LOG(("Intense Debug Info - Pathfind Zone screen failed-cannot reach desired location.\n"));
		return NULL;
	}

	// sanity check - if destination is invalid, can't path there
	if (validMovementPosition( isCrusher, destinationLayer, locomotorSet, to ) == false)	{
		m_isTunneling = false;
		return NULL;
	}

	/* The hierarchical pre-search lays the corridor the cell search keeps to, and it used to run in
		 findPath before any of the screens above. A request one of them refuses needs no corridor, and
		 its pre-search was the frame's dearest work: on the minute-20 window of Twilight Flame with
		 eight Hard AIs a refused request's pre-search ran to 2.9 ms ahead of the closest-path fallback
		 that answered it instead. Run here, it is asked only for a search that will happen. The
		 screens read no corridor, the pre-search asks without a unit, and it clears the tunneling
		 flag, so both are put back for the cell search. */
	{
		const Bool tunneling = m_isTunneling;
		m_zoneManager.clearPassableFlags();
		Path *hPat = findHierarchicalPath(isHuman, locomotorSet, from, rawTo, false, objectPrefersRoads(obj));
		if (hPat) {
			hPat->deleteInstance();
		}	else {
			m_zoneManager.setAllPassable();
		}
		m_lastSearchRestricted = (hPat != NULL);
		m_isTunneling = tunneling;
		beginFlowSearch(obj);
	}

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		m_isTunneling = false;
		return NULL;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			goalCell->releaseInfo();
			m_isTunneling = false;
			return NULL;
		}
	}

	// sanity check - if source is invalid, we have to cheat
	if (validMovementPosition( isCrusher, layer, locomotorSet, from ) == false)	{
		// somehow we got to an impassable location.
		m_isTunneling = true;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	// what the cell search needs from here on, kept where it can be picked up again next frame
	ResumableSearch &s = m_search;
	s.from = *from;
	s.rawTo = *rawTo;
	s.to = adjustTo;
	s.goalCell = goalCell;
	s.parentCell = parentCell;
	s.closestCell = NULL;
	s.closestDistanceSqr = FLT_MAX;
	s.startCellNdx = startCellNdx;
	s.goalCellNdx = cell;
	s.radius = radius;
	s.centerInCell = centerInCell;
	s.isHuman = isHuman;
	s.cellCount = 0;
	s.credited = 0;
	// only the request at the head of the queue has a budget to run out of
	return continueFindPath(obj, locomotorSet, obj != NULL && obj->getID() == m_queueOwnerID, MAX_INTERNAL_CELL_COUNT);
}

/**
 * The A* loop of internalFindPath, from wherever the search last stopped.  With mayStop it stops
 * again once the queue's cells for this frame are spent: the lists stay as they are, the answer is
 * NULL and isSearchSuspended() says why.  The budget is a count of cells, so every machine stops
 * on the same one.  Past cellCap cells in all, the search ends with the part of the route it has.
 */
Path *Pathfinder::continueFindPath( Object *obj, const LocomotorSet& locomotorSet, Bool mayStop, Int cellCap )
{
	ResumableSearch &s = m_search;
	if (s.owner != INVALID_ID) {
		// a search stopped on an earlier frame: put back what it was searching with
		beginFlowSearch(obj);
		m_flowNow = s.flowNow;
		m_flowNowBucket = s.flowNowBucket;
		thePathStartDirX = s.startDirX;
		thePathStartDirY = s.startDirY;
		thePathStartDirValid = s.startDirValid;
		m_isTunneling = s.isTunneling;
		m_ignoreObstacleID = s.ignoreObstacleID;
		m_ignoreUnderConstruction = s.ignoreUnderConstruction;
		m_lastSearchRestricted = s.restricted;
		/* Every cell the search owns is on its lists, which releaseInfo leaves alone - except the
			 goal, which holds an info from the start and joins a list only once it is reached.  A unit
			 clearing its goal or position there in between hands that info back, so it is fetched
			 again; nothing points at it, since the goal is nobody's parent yet. */
		if (!s.goalCell->allocateInfo(s.goalCellNdx)) {
			dropSuspendedSearch();
			return NULL;
		}
	}
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
	// release-visible timing (DebugLogFile.txt) for searches that cost a visible frame: how
	// much was the A* itself and how much the path build/optimize after it
	Int64 fpFreq64 = 0, fpT0 = 0;
	fpFreq64 = Clock_Ticks_Per_Second();
	fpT0 = Clock_Ticks();
	const Coord3D *from = &s.from;
	const Coord3D *rawTo = &s.rawTo;
	const Coord3D *to = &s.to;
	PathfindCell *goalCell = s.goalCell;
	PathfindCell *parentCell = s.parentCell;
	const Bool isHuman = s.isHuman;
	const Bool centerInCell = s.centerInCell;
	const Int radius = s.radius;
	const ICoord2D startCellNdx = s.startCellNdx;
	Int cellCount = s.cellCount;
	const Int cellsBefore = cellCount;

	/* Every other search in this file caps the cells it will look at - findClosestPath has
		 MAX_CELL_COUNT, patchPath has CELL_LIMIT, findAttackPath has ATTACK_CELL_LIMIT - and this
		 one, the main one, had none: it ran until the open list emptied, which on a failed search
		 means every reachable cell on the map.  The per-frame budget does not catch it either,
		 because PATHFIND_CELLS_PER_FRAME is only tested between queued requests and
		 m_cumulativeCellsAllocated is only credited once a search has already finished.  So one
		 request could spend the whole frame: 140513 cells / 285 ms measured, against a budget of
		 5000.  The cap is a fixed count, not a timer, so every machine and every replay stops the
		 search at the same cell. */
	/* Lowering this was tried twice, to bound the tail rather than the throughput: a search that
		 hits the cap hands back the partial route it has and the unit asks again later, so most
		 searches never notice. Both times it pulls in two directions and the movement one loses.

		 At 5000: 4v4 p99 7.08ms to 6.67 and stuck 149 to 87, but four players go blocked unit-frames
		 7,673 to 9,595, stuck 9.8 to 86.8, and a frame over 16.7ms where there had been none. At
		 10000, with the request cap below already in place: the worst frame of four matches 16.0ms
		 to 11.4, and blocked 7,191 to 9,908 with the mean and p99 both worse.

		 A truncated route is a unit walking at a wall it cannot see round, and it pays for that with
		 another search a second later. Three separate attempts to buy the tail with search capacity
		 (this, twice, and the queue's cell budget) all bought it with movement instead. */
	/* Since the search stops at the queue's cell budget and carries on next frame, this no longer
		 bounds a frame, so it is no longer the 20000 it was for that.  What is left for it to bound is
		 how long one request holds the head of the queue - 40000 cells is 16 frames at 2500 a frame,
		 four when the queue is deep (Pathfinder_queueCellBudget) -
		 and the cell-info pool, so a goal that cannot be reached still ends.  The bound is
		 MAX_INTERNAL_CELL_COUNT, except for a stopped search finished early (settleSuspendedSearch). */
	Bool hitCellCap = false;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( m_openList != NULL )
	{
		if (cellCount > cellCap) {
			hitCellCap = true;
			break;
		}

		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
#ifdef INTENSE_DEBUG
			DEBUG_LOG(("internal find path SUCCESS...\n"));
			Int count = 0;
			if (cellCount>1000 && obj) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x from (%f,%f) to(%f, %f)\n", count, obj->getTemplate()->getName().str(), obj, from->x, from->y, to->x, to->y));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s\n",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path", false);
			}
#endif
			if (show)
				debugShowSearch(true);

			m_isTunneling = false;
			// construct and return path
			Int64 fpT1 = 0, fpT2 = 0;
			fpT1 = Clock_Ticks();
			Path *path =  buildActualPath( obj, locomotorSet.getValidSurfaces(), from, goalCell, centerInCell, false );
			fpT2 = Clock_Ticks();
			if (fpFreq64 > 0) {
				Real searchMs = 1000.0f * (Real)(fpT1 - fpT0) / (Real)fpFreq64;
				Real buildMs = 1000.0f * (Real)(fpT2 - fpT1) / (Real)fpFreq64;
				if (searchMs + buildMs > 2.0f) {
					Int nodes = 0;
					if (path)
						for (const PathNode *n = path->getFirstNode(); n; n = n->getNext())
							nodes++;
					DEBUG_LOG(("Pathfind frame %d '%s' [%s]: %d cells, search %.1f ms, build+optimize %.1f ms, %d nodes, (%.0f,%.0f)->(%.0f,%.0f)\n",
										 TheGameLogic->getFrame(), obj ? obj->getTemplate()->getName().str() : "?",
										 m_lastSearchRestricted ? "corridor" : "openmap",
										 cellCount, searchMs, buildMs, nodes, from->x, from->y, rawTo->x, rawTo->y));
				}
			}
			closeSearch();
			parentCell->releaseInfo();
			return path;
		}	

		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		/* remember the cell that got nearest the goal, so a search stopped by the cap can still
			 hand back the part of the route it did work out.  Reporting no path at all would leave
			 the unit standing there refusing the order. */
		{
			Int dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
			Int dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
			Real distSqr = (Real)(dx*dx+dy*dy);
			if (distSqr < s.closestDistanceSqr) {
				s.closestDistanceSqr = distSqr;
				s.closestCell = parentCell;
			}
		}

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		cellCount += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj);

		if (mayStop && m_openList != NULL &&
				m_cumulativeCellsAllocated + (cellCount - cellsBefore) >= m_queueCellBudget) {
			// the frame's cells are spent: keep the lists and carry on from here next frame, charging
			// this frame for the part it did
			m_cumulativeCellsAllocated += cellCount - cellsBefore;
			s.credited += cellCount - cellsBefore;
			s.cellCount = cellCount;
			s.parentCell = parentCell;
			s.owner = obj->getID();
			s.done = FALSE;
			s.claimed = TRUE;
			s.flowNow = m_flowNow;
			s.flowNowBucket = m_flowNowBucket;
			s.startDirX = thePathStartDirX;
			s.startDirY = thePathStartDirY;
			s.startDirValid = thePathStartDirValid;
			s.isTunneling = m_isTunneling;
			s.ignoreObstacleID = m_ignoreObstacleID;
			s.ignoreUnderConstruction = m_ignoreUnderConstruction;
			s.restricted = m_lastSearchRestricted;
			m_isTunneling = false;
			return NULL;
		}
	}

	/* the cap stopped the search - return the best partial route rather than nothing, so the unit
		 closes on the goal and the next request picks up from there.  The partial path is built the
		 same way a complete one is, so the caller cannot tell the difference and nothing downstream
		 needs to learn about capped searches. */
	if (hitCellCap && s.closestCell && s.closestCell != parentCell) {
		// the block search found no way in either, or the cells would have kept to its corridor
		if (!m_lastSearchRestricted)
			noteShutInGoal(obj, locomotorSet, cellCap == MAX_INTERNAL_CELL_COUNT);
		Path *partial = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, s.closestCell, centerInCell, false );
		if (partial) {
			if (fpFreq64 > 0) {
				Int64 fpTCap = 0;
				fpTCap = Clock_Ticks();
				DEBUG_LOG(("Pathfind CAPPED frame %d unit '%s' [%s]: %d cells, %.1f ms, partial to %d cells short of goal, (%.0f,%.0f)->(%.0f,%.0f)\n",
									 TheGameLogic->getFrame(), obj ? obj->getTemplate()->getName().str() : "?",
									 m_lastSearchRestricted ? "corridor" : "openmap",
									 cellCount, 1000.0f * (Real)(fpTCap - fpT0) / (Real)fpFreq64,
									 (Int)sqrt(s.closestDistanceSqr), from->x, from->y, rawTo->x, rawTo->y));
			}
			m_isTunneling = false;
			closeSearch();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
			return partial;
		}
	}

	// failure - goal cannot be reached
#if defined _DEBUG || defined _INTERNAL
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path FAILURE...\n"));
#endif
	if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(NULL, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);	
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}	

	if (obj) {
		Bool valid;
		const Bool isCrusher = obj->getCrusherLevel() > 0;
		valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

		DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
		DEBUG_LOG(("Pathfind failed from (%f,%f) to (%f,%f), OV %d\n", from->x, from->y, to->x, to->y, valid));
		DEBUG_LOG(("Unit '%s', time %f, cells %d\n", obj->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f,cellCount));
#ifdef DUMP_PERF_STATS
		TheGameLogic->incrementOverallFailedPathfinds();
#endif
#ifdef STATE_MACHINE_DEBUG
		if( obj->getAIUpdateInterface() )
		{
			DEBUG_LOG(("state %s\n", obj->getAIUpdateInterface()->getCurrentStateName().str()));
		}
#endif
	}
#endif
	// release-visible trace (DebugLogFile.txt): a failed search is otherwise invisible outside
	// debug builds, and "no path" reports need the cell count to tell a dry pool from a real
	// dead end
	{
		Int64 fpTFail = 0;
		fpTFail = Clock_Ticks();
		const Real failMs = (fpFreq64 > 0) ? 1000.0f * (Real)(fpTFail - fpT0) / (Real)fpFreq64 : 0.0f;
		DEBUG_LOG(("Pathfind FAILED frame %d unit '%s' [%s] from (%.0f,%.0f) to (%.0f,%.0f), %d cells, %.1f ms\n",
							 TheGameLogic->getFrame(), obj ? obj->getTemplate()->getName().str() : "?",
							 m_lastSearchRestricted ? "corridor" : "openmap",
							 from->x, from->y, to->x, to->y, cellCount, failMs));
	}
	m_isTunneling = false;
	closeSearch();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return NULL;
}

/**
 * Checks to see if there is enough path width at this cell for ground
 * movement.  Returns the width available.
 */
Int Pathfinder::clearCellForDiameter(Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter)	  
{
	Int radius = pathDiameter/2;
	Int numCellsAbove = radius;
	if (radius==0) numCellsAbove++;
	Int i, j;
	Bool clear = true;
	Bool cutCorners = false;
	if (radius>1) {
		cutCorners = true;
		// We remove the outside corner cells from the check.
	}
	for (i=cellX-radius; i<cellX+numCellsAbove; i++) {
		Bool xMinOrMax = (i==cellX-radius) || (i==cellX+numCellsAbove-1);
		for (j=cellY-radius; j<cellY+numCellsAbove; j++) {
			Bool yMinOrMax = (j==cellY-radius) || (j==cellY+numCellsAbove-1);
			if (xMinOrMax && yMinOrMax && cutCorners) {
				continue; // this is an outside corner cell, and we are cutting corners. jba. :)
			}
			PathfindCell	*cell = getCell(layer, i, j);
			if (cell) {
				if (cell->getType() != PathfindCell::CELL_CLEAR) {
					if (cell->getType() == PathfindCell::CELL_OBSTACLE) {
						if (cell->isObstacleFence()) {
							if (!crusher) {
								clear = false;
							}
						} else if (!builderMayCross(cell)) {
							//
							// This width test is what Path::optimizeGroundPath asks before it straightens
							// a leg (buildGroundPath -> isGroundPathPassable -> here), so a site the
							// builder is allowed to walk over has to read as clear here too.  Left as an
							// obstacle, no leg across it could ever be straightened and the builder was
							// handed the raw cell-by-cell staircase the search came up with - a turn
							// every cell, which is the stall at each crossing.
							//
							clear = false;
						}
					} else {
						clear = false;
					}
				}
				if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED && pathDiameter>=2) {
					Object *obj = TheGameLogic->findObjectByID(cell->getPosUnit());
					if (obj) {
						if (crusher) {
							if (obj->getCrushableLevel()>1) {
								clear = false;
							}
						} else {
							if (obj->getCrushableLevel()>0) {
								clear = false;
							}
						}
					}
				}
			} else {
				return false; // off the map.
			}
			if (!clear) break;
		}
	}
	if (clear) {
		if (radius==0) return 1;
		return 2*radius;
	}
	if (pathDiameter < 2) return 0;
	return clearCellForDiameter(crusher, cellX, cellY, layer, pathDiameter-2);
}

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildGroundPath(Bool isCrusher, const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Int pathDiameter )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == NULL") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, center);

	// cleanup the path by checking line of sight
	path->optimizeGroundPath( isCrusher, pathDiameter );


#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( PathNode *node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}			 

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildHierachicalPath( const Coord3D *fromPos, PathfindCell *goalCell )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildHierachicalPath: goalCell == NULL") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, true);

	/* Widen the corridor by one zone block on every side, along its whole length.
		 EA did this around the starting point only - jba [8/24/2003], "This allows the unit to get
		 around friendly units that may be near it" - and the rest of the corridor stayed one block
		 wide.  A block is ZONE_BLOCK_SIZE cells, so a wide unit whose footprint does not fit that
		 ribbon failed the cell search, and findPath used to answer that by searching the whole map
		 instead (measured at 140513 cells / 285 ms against a 5000-cell-per-frame budget).  Widening
		 is the same rescue at the right level: the search stays bounded by the length of the path
		 rather than by the area of the map. */
	for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
	{
		ICoord2D cellNdx;
		worldToCell(node->getPosition(), &cellNdx);
		m_zoneManager.setPassableWithNeighbors(cellNdx.x, cellNdx.y);
	}

#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		Int i;
		for (i=0; i<3; i++)
		for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = 1;
			color.green = 0.4f;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}			 


struct MADStruct
{
	Pathfinder					*thePathfinder;
	Object							*obj;
	ObjectID						ignoreID;
};

/*static*/ Int Pathfinder::moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	MADStruct* d = (MADStruct*)userData;
	if (to) {
		if (to->getPosUnit()==INVALID_ID) {
			return 0;
		}
		if (to->getPosUnit()==d->obj->getID()) { 
			return 0;	// It's us.
		}
		if (to->getPosUnit()==d->ignoreID) { 
			return 0;	 // It's the one we are ignoring.
		}
		Object *otherObj = TheGameLogic->findObjectByID(to->getPosUnit());
		if (otherObj==NULL) return 0;
		if (d->obj->getRelationship(otherObj)!=ALLIES) {
			return 0;  // Only move allies.
		}
		// a unit a disable holds cannot make way; the order would only wait for it to come back
		if( otherObj && otherObj->getAI() && !otherObj->getAI()->isMoving() && !otherObj->isAIHaltedByDisable() )
		{
			//Kris: Patch 1.01 November 3, 2003
			//Black Lotus exploit fix -- moving while hacking.
			if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() )
			{
				return 0; // Packing or unpacking objects for example 
			}
			//DEBUG_LOG(("Moving ally\n"));
			otherObj->getAI()->aiMoveAwayFromUnit(d->obj, CMD_FROM_AI);
		}
	}

	return 0;	// keep going
}

void Pathfinder::moveAlliesAwayFromDestination(Object *obj,const Coord3D& destination)
{
	MADStruct info;
	info.obj = obj;
	info.ignoreID = obj->getAI()->getIgnoredObstacleID();
	info.thePathfinder = this;
	PathfindLayerEnum layer = obj->getLayer();
	if (layer==LAYER_GROUND) {
		layer = TheTerrainLogic->getLayerForDestination(&destination);
	}
	iterateCellsAlongLine(*obj->getPosition(), destination, layer, moveAlliesDestinationCallback, &info);

}


struct GroundCellsStruct
{
	Pathfinder					*thePathfinder;
	Bool								centerInCell;
	Int									pathDiameter;
	PathfindCell				*goalCell;
	Bool								crusher;
};

/*static*/ Int Pathfinder::groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	GroundCellsStruct* d = (GroundCellsStruct*)userData;
	if (from && to) {
			if (to->hasInfo()) {
				if (to->getOpen() || to->getClosed())
				{
					// already on one of the lists 
					return 1; // abort.
				}
			}
			// See how wide the cell is.
			Int clearDiameter = d->thePathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->pathDiameter); 
			if (clearDiameter != d->pathDiameter) {
				return 1;
			}
			ICoord2D newCellCoord;
			newCellCoord.x = to_x;
			newCellCoord.y = to_y;
			if (!to->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
 				return 1;
			}								

			UnsignedInt newCostSoFar;
			if (thePathPrefersRoads) {
				const Int dx = to_x - from->getXIndex();
				const Int dy = to_y - from->getYIndex();
				Int step = (dx != 0 && dy != 0) ? COST_DIAGONAL : COST_ORTHOGONAL;
				step = roadAdjustedStep(step, to);
				newCostSoFar = from->getCostSoFar() + step;
			} else {
				newCostSoFar = from->getCostSoFar( ) + 0.5f*COST_ORTHOGONAL;
			}
			to->setBlockedByAlly(false);

			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );
			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// insert to in open list such that open list is sorted, smallest total path cost first
			d->thePathfinder->m_openList = to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findGroundPath( const Coord3D *from, 
													 const Coord3D *rawTo, Int pathDiameter, Bool crusher, Bool preferRoads)
{
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()\n"));
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("Find ground path..."));
#endif	
	Bool centerInCell = false;
	settleSuspendedSearch();
	beginFlowSearch(NULL);		// the group corridor is terrain, and every member rides it

	m_zoneManager.clearPassableFlags();
	Bool isHuman = true;

	Path *hPat = internal_findHierarchicalPath(isHuman, LOCOMOTORSURFACE_GROUND, from, rawTo, false, false, 0, preferRoads);
	if (hPat) {
		hPat->deleteInstance();
	}	else {
		m_zoneManager.setAllPassable();
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug.\n"));
		return NULL;
	}
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	if (m_isMapReady == false) {
		return NULL;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	
	ICoord2D cell;
	worldToCell( to, &cell );

	if (pathDiameter!=clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)) {
		Int offset=1;
		ICoord2D newCell;
		const Int MAX_OFFSET = 8;
		while (offset<MAX_OFFSET) {
			newCell = cell;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			offset++;
			cell = newCell;
		}
		if (offset >= MAX_OFFSET) {
			return NULL;
		}
	}

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (goalCell == NULL) {
		return NULL;
	}
	if (!goalCell->allocateInfo(cell)) {
		return NULL;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == NULL) {
		goalCell->releaseInfo();
		return NULL;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return NULL;
		}
	}


	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, parentCell->getZone()); 
	zone2 =  m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, goalCell->getZone());

	//DEBUG_LOG(("Zones %d to %d\n", zone1, zone2));

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return NULL;
	}
	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	/* The group corridor was the last search in this file with no ceiling on it, and it is the most
		 expensive one per cell: every neighbour it looks at runs clearCellForDiameter, which reads a
		 six-by-six block. A three-unit team crossing Twilight Flame cost 40.5ms in one logic frame,
		 measured, and that was the worst frame of a four-player match.

		 The cap is a fixed cell count, so it stops at the same cell on every machine and in every
		 replay. Hitting it means the group gets no corridor at that width: AIGroup then tries 4 and
		 3 cells wide, and if none of them answers, every member paths for itself, which is what
		 retail did whenever the ground was too tight. */
	enum { MAX_GROUND_PATH_CELLS = 3000 };

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Int cellCount = 0;
	while( m_openList != NULL )
	{
		if (cellCount > MAX_GROUND_PATH_CELLS) {
			DEBUG_LOG(("GROUNDPATH probe: gave up at %d cells, diameter %d\n", cellCount, pathDiameter));
			break;
		}

		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal	 
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" time %d msec %d cells", (Clock_Milliseconds_Coarse()-startTimeMS), cellCount));
	DEBUG_LOG((" SUCCESS\n"));
#endif	
#if defined _DEBUG || defined _INTERNAL
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS;
			if (show)
				debugShowSearch(true);
#endif
			m_isTunneling = false;
			// construct and return path
			Path *path =  buildGroundPath(crusher, from, goalCell, centerInCell, pathDiameter );
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			return path;
		}	

		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		GroundCellsStruct info;
		info.thePathfinder = this;
		info.centerInCell = centerInCell;
		info.pathDiameter = pathDiameter;
		info.goalCell = goalCell;
		info.crusher = crusher;
		ICoord2D start, end;
		start.x = parentCell->getXIndex();
		start.y = parentCell->getYIndex();
		end.x = goalCell->getXIndex();
		end.y = goalCell->getYIndex();
		iterateCellsAlongLine(start, end, parentCell->getLayer(), groundCellsCallback, &info);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] = 
		{ 
			{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, 
			{ 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } 
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = {false, false, false, false, false, false, false};

		UnsignedInt newCostSoFar;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == NULL)
				continue;

			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				// check if we are within 3.
				Bool passable = false;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y-3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y-3)) passable = true;
				if (!passable) continue;
			}

			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists 
					onList = true;
				}
			}
			Int clearDiameter = 0;
			if (newCell!=goalCell) {

				if (i>=firstDiagonal) {
					// make sure one of the adjacent sides is open.
					if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
						continue;
					}
				}

				// See how wide the cell is.
				clearDiameter = clearCellForDiameter(crusher, newCellCoord.x, newCellCoord.y, newCell->getLayer(), pathDiameter); 
				if (newCell->getType() != PathfindCell::CELL_CLEAR) {
					continue;
				}
				if (newCell->getPinched()) {
					continue;
				}
				neighborFlags[i] = true;

				if (!newCell->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					continue;
				}								
				cellCount++;

				newCostSoFar = newCell->costSoFar( parentCell );
				if (clearDiameter<pathDiameter) {
					int delta = pathDiameter-clearDiameter;
					newCostSoFar += 0.6f*(delta*COST_ORTHOGONAL);
				}
				newCell->setBlockedByAlly(false);
			} else {
				// EA left the goal the cost of whichever neighbor was priced before it, and stack garbage
				// when it was the first one looked at: the same match could route a group two ways
				newCostSoFar = newCell->costSoFar( parentCell );
			}
			Int costRemaining = 0;
			costRemaining = newCell->costToGoal( goalCell );

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}
			//DEBUG_LOG(("CELL(%d,%d)L%d CD%d CSF %d, CR%d // ",newCell->getXIndex(), newCell->getYIndex(),
			//	newCell->getLayer(), clearDiameter, newCostSoFar, costRemaining));
			//if ((cellCount&7)==0) DEBUG_LOG(("\n"));
			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			//DEBUG_LOG(("Cell (%d,%d), Parent cost %d, newCostSoFar %d, cost rem %d, tot %d\n", 
			//	newCell->getXIndex(), newCell->getYIndex(), 
			//	newCell->costSoFar(parentCell), newCostSoFar, costRemaining, newCell->getCostSoFar() + costRemaining));

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				m_closedList = newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				m_openList = newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = newCell->putOnSortedOpenList( m_openList );
		}


	}
	// failure - goal cannot be reached
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" FAILURE\n"));
#endif	
#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(NULL, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);	
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}	

	DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
	DEBUG_LOG(("FindGroundPath failed from (%f,%f) to (%f,%f)\n", from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f\n", (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return NULL;
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
void Pathfinder::processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &delta, PathfindCell *parentCell, 
																				 PathfindCell *goalCell, zoneStorageType parentZone, 
																				 zoneStorageType *examinedZones, Int &numExZones,
																				 Bool crusher, Int &cellCount)
{
	if (scanCell.x<m_extent.lo.x || scanCell.x>m_extent.hi.x ||
		scanCell.y<m_extent.lo.y || scanCell.y>m_extent.hi.y) {
		return;
	}
	if (parentZone == PathfindZoneManager::UNINITIALIZED_ZONE) {
		return;
	}
	if (parentZone == m_zoneManager.getBlockZone(LOCOMOTORSURFACE_GROUND,
		crusher, scanCell.x, scanCell.y, m_map)) {
		PathfindCell *newCell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
		if( newCell == NULL )
			return;

		//
		// The shipped code returned here unless the cell ALREADY had an info record - which
		// only a cell with a unit standing on it has - so the block-level search could never
		// step out of a block and every long path fell back to a full-map A* (a goal 23 cells
		// away across a ridge cost 55,000 cells).  Allocate the record as the rest of this
		// function does; release it again on the early-outs below so the pool does not bleed.
		//
		Bool allocatedHere = FALSE;
		if( !newCell->hasInfo() )
		{
			if( !newCell->allocateInfo(scanCell) )
				return;
			allocatedHere = TRUE;
		}

		if( newCell->getOpen() || newCell->getClosed() )
			return; // already looked at this one.

		ICoord2D adjacentCell = scanCell;
		//DEBUG_ASSERTCRASH(parentZone==newCell->getZone(), ("Different zones?"));
		if (parentZone!=newCell->getZone()) {
			if (allocatedHere) newCell->releaseInfo();
			return;
		}
		adjacentCell.x += delta.x;
		adjacentCell.y += delta.y;
		if (adjacentCell.x<m_extent.lo.x || adjacentCell.x>m_extent.hi.x ||
			adjacentCell.y<m_extent.lo.y || adjacentCell.y>m_extent.hi.y) {
			if (allocatedHere) newCell->releaseInfo();
			return;
		}
		PathfindCell *adjNewCell = getCell(LAYER_GROUND, adjacentCell.x, adjacentCell.y);
		if (adjNewCell->hasInfo() && (adjNewCell->getOpen() || adjNewCell->getClosed())) {
			if (allocatedHere) newCell->releaseInfo();
			return; // already looked at this one.
		}
		zoneStorageType parentGlobalZone = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, parentZone);

		/// @todo - somehow out of bounds or bogus newZone.
		zoneStorageType newZone = m_zoneManager.getBlockZone(LOCOMOTORSURFACE_GROUND,
							crusher, adjacentCell.x, adjacentCell.y, m_map);
		zoneStorageType newGlobalZone = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, newZone);
		if (newGlobalZone != parentGlobalZone) {
			if (allocatedHere) newCell->releaseInfo();
			return; // can't step over. jba.
		}
		Int j;
		Bool found=false;
		for (j=0; j<numExZones; j++) {
			if (examinedZones[j] == newZone) {
				found = true;
				break;
			}
		}
		if (found) {
			if (allocatedHere) newCell->releaseInfo();
			return;
		}

		newCell->allocateInfo(scanCell);
		if (!newCell->getClosed() && !newCell->getOpen()) {
			m_closedList = newCell->putOnClosedList(m_closedList);
		}

		adjNewCell->allocateInfo(adjacentCell);
		if( adjNewCell->hasInfo() )
		{

			cellCount++;
			Int curCost = adjNewCell->costToHierGoal(parentCell);
			Int remCost = adjNewCell->costToHierGoal(goalCell);
			if (adjNewCell->getPinched() || newCell->getPinched()) {
				curCost += 2*COST_ORTHOGONAL;
			}	else {
				examinedZones[numExZones] = newZone;
				numExZones++;
			}

			/* The cell search can only cheapen roads inside this corridor. A road is about one cell
				 wide, so cover is clamped to one crossing of the block and scaled to the same two
				 thirds a road cell costs. Nothing is cheaper than that, and a block with no road is
				 unchanged. Off the road the cell search still pays full price. */
			curCost = roadAdjustedBlockCost(curCost, adjacentCell.x, adjacentCell.y);
			adjNewCell->setCostSoFar(parentCell->getCostSoFar() + curCost);
			adjNewCell->setTotalCost(adjNewCell->getCostSoFar()+remCost);
			adjNewCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = adjNewCell->putOnSortedOpenList( m_openList );
		}

	}
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, 
													 const Coord3D *to, Bool crusher, Bool preferRoads)
{
	PathProfile pfProfile( PF_HIER );
	/* findPath's pre-search runs ahead of the queue's cell budget and cannot stop for it, so it gets
		 a cap of its own. Each count is a scan cell and its neighbour across the block edge, two cells
		 on the lists, so this stops at about 5000. On Twilight Flame with eight Hard AIs, three seeds
		 to frame 42000, no pre-search that found its corridor listed 5000 cells (the largest of the 680
		 logged past 2500 was 4502), and every one that failed and listed more than 100 walked the whole
		 map, 9798 to 10853, for 4 to 7 ms; most were a builder a cell from its site, whose
		 under-construction footprint splits the block zones the search walks. A failed pre-search is a
		 cell search on the open map, so a capped one answers the same. */
	enum { MAX_HIERARCHICAL_CELL_COUNT = 2500 };
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, FALSE,
		MAX_HIERARCHICAL_CELL_COUNT, preferRoads);
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, 
													 const Coord3D *to, Bool crusher, Bool preferRoads)
{
	PathProfile pfProfile( PF_HIER );
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, TRUE, 0, preferRoads);
}



/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from,
													 const Coord3D *rawTo, Bool crusher, Bool closestOK, Int cellCap, Bool preferRoads)
{
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()\n"));
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
	settleSuspendedSearch();
	beginFlowSearch(NULL);		// "is there a way at all" must not be talked out of it by traffic
	// beginFlowSearch(NULL) just cleared this; the caller asked, so put it back before any early return
	thePathPrefersRoads = preferRoads;

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug.\n"));
		return NULL;
	}
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	if (m_isMapReady == false) {
		return NULL;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	
	ICoord2D cell;
	worldToCell( to, &cell );

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (goalCell == NULL) {
		return NULL;
	}
	if (!goalCell->allocateInfo(cell)) {
		return NULL;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == NULL) {
		return NULL;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return NULL;
		}
	}

	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSurface, false, parentCell->getZone()); 
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSurface, false, goalCell->getZone());

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return NULL;
	}

	parentCell->startPathfind(goalCell);

	// "closed" list is initially empty
	m_closedList = NULL;

	Int cellCount = 0;

	zoneStorageType goalBlockZone;
	ICoord2D goalBlockNdx;
	if (goalCell->getLayer()==LAYER_GROUND) {
		goalBlockZone = m_zoneManager.getBlockZone(locomotorSurface,
			crusher, goalCell->getXIndex(), goalCell->getYIndex(), m_map);
		
		goalBlockNdx.x = goalCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		goalBlockNdx.y = goalCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
	}	else {
		goalBlockZone = goalCell->getZone();
		goalBlockNdx.x = -1;
		goalBlockNdx.y = -1;
	}

	if (parentCell->getLayer()==LAYER_GROUND) {
		// initialize "open" list to contain start cell
		m_openList = parentCell;
		PathfindCell::setOpenListSeed( parentCell );
	}	else {
		m_openList = parentCell;
		PathfindCell::setOpenListSeed( parentCell );
		PathfindLayerEnum layer = parentCell->getLayer();
		// We're starting on a bridge, so link to land at the bridge end points.
		ICoord2D ndx;
		ICoord2D toNdx;
		m_layers[layer].getStartCellIndex(&ndx);
		m_layers[layer].getEndCellIndex(&toNdx);
 		PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
		PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y);
		if (cell && startCell) {
			// Close parent cell;
			m_openList = parentCell->removeFromOpenList(m_openList);
			m_closedList = parentCell->putOnClosedList(m_closedList);
			if (!startCell->allocateInfo(ndx)) {
				// out of cell infos - anything already linked into the lists has to come off
				// them before the start and goal cells hand their own records back
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
				return NULL;
			}
			startCell->setParentCellHierarchical(parentCell);
			cellCount++;
			Int curCost = startCell->costToHierGoal(parentCell);
			Int remCost = startCell->costToHierGoal(goalCell);
			startCell->setCostSoFar(curCost);
			startCell->setTotalCost(remCost);
			startCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = startCell->putOnSortedOpenList( m_openList );

			cellCount++;
			if (!cell->allocateInfo(toNdx)) {
				// out of cell infos - anything already linked into the lists has to come off
				// them before the start and goal cells hand their own records back
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
				return NULL;
			}
			curCost = cell->costToHierGoal(parentCell);
			remCost = cell->costToHierGoal(goalCell);
			cell->setCostSoFar(curCost);
			cell->setTotalCost(remCost);
			cell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = cell->putOnSortedOpenList( m_openList );
		}
	}

	PathfindCell *closestCell = NULL;
	Real closestDistSqr = sqr(HUGE_DIST);

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( m_openList != NULL )
	{
		if (cellCap > 0 && cellCount > cellCap) {
			break;	// the lists come off in the failure path below, open list and all
		}
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		zoneStorageType parentZone;
		if (parentCell->getLayer()==LAYER_GROUND) {
			parentZone = m_zoneManager.getBlockZone(locomotorSurface,
				crusher, parentCell->getXIndex(), parentCell->getYIndex(), m_map);
		}	else {
			parentZone = parentCell->getZone();
		}

		Bool reachedGoal = false;
		
		Int blockX = parentCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		Int blockY = parentCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		if (parentZone == goalBlockZone) {
			if (goalBlockNdx.x == -1 || (blockX==goalBlockNdx.x && blockY == goalBlockNdx.y)) {
				reachedGoal = true;
			} else {
				DEBUG_LOG(("Hmm, got match before correct cell."));
			}
		}

		ICoord2D zoneBlockExtent;
		m_zoneManager.getExtent(zoneBlockExtent);
		
		if (!reachedGoal && m_zoneManager.interactsWithBridge(parentCell->getXIndex(), parentCell->getYIndex())) {
			Int i;
			for (i=0; i<=LAYER_LAST; i++) {
				if (m_layers[i].isUnused() || m_layers[i].isDestroyed()) {
					continue;
				}
				ICoord2D ndx;
				ICoord2D toNdx;
				m_layers[i].getStartCellIndex(&ndx);
				m_layers[i].getEndCellIndex(&toNdx);
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE != blockX ||
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE != blockY) {
					m_layers[i].getStartCellIndex(&toNdx);
					m_layers[i].getEndCellIndex(&ndx);
				}
				if (ndx.x<0 || ndx.y<0) continue;
				if (toNdx.x<0 || toNdx.y<0) continue;
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE == blockX &&
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE == blockY) {
					// Bridge connects to this block.
					Int bridgeZone = m_zoneManager.getBlockZone(locomotorSurface, crusher, ndx.x, ndx.y, m_map);
					if (bridgeZone != parentZone) {
						continue;
					}
					// We have a winner.
					if (m_layers[i].getZone() == goalBlockZone) {
						reachedGoal = true;
						break;
					}
 					PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
					if (cell==NULL) continue;
					if (cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
						continue;
					}
					PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y); 
					if (startCell==NULL) continue;
					if (startCell != parentCell) {
						if (!startCell->allocateInfo(ndx)) {
							cleanOpenAndClosedLists();
							parentCell->releaseInfo();
							goalCell->releaseInfo();
							return NULL;
						}
						startCell->setParentCellHierarchical(parentCell);
						if (!startCell->getClosed() && !startCell->getOpen()) {
							m_closedList = startCell->putOnClosedList(m_closedList);
						}
					}
					if (!cell->allocateInfo(toNdx)) {
						cleanOpenAndClosedLists();
						parentCell->releaseInfo();
						goalCell->releaseInfo();
						return NULL;
					}
					cell->setParentCellHierarchical(startCell);

					cellCount++;
					Int curCost = cell->costToHierGoal(startCell);
					Int remCost = cell->costToHierGoal(goalCell);

					cell->setCostSoFar(startCell->getCostSoFar() + curCost);
					cell->setTotalCost(cell->getCostSoFar()+remCost);
					cell->setParentCellHierarchical(startCell);
					// insert newCell in open list such that open list is sorted, smallest total path cost first
					m_openList = cell->putOnSortedOpenList( m_openList );

				}
			}
		}

		if (reachedGoal)
		{
			if (parentCell != goalCell) {
				goalCell->setParentCellHierarchical(parentCell);
			}
			// success - found a path to the goal	 

			m_isTunneling = false;
			// construct and return path
			Path *path =  buildHierachicalPath( from, goalCell );
#if defined _DEBUG || defined _INTERNAL
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
			show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
			if (show)	{
				debugShowSearch(true);
#if 0 // Show hierarchical blocks (big blue ones.)
				Int i, j;
				ICoord2D extent;
				m_zoneManager.getExtent(extent);
				for (i=0; i<extent.x; i++) {
					for (j=0; j<extent.y; j++) {
						extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 						RGBColor color;
						color.blue = 1;
						color.red = color.green = 0;
						Coord3D pos;
						pos.x = ((i+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
						pos.y = ((j+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
						pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
						if (m_zoneManager.isPassable(i*PathfindZoneManager::ZONE_BLOCK_SIZE, j*PathfindZoneManager::ZONE_BLOCK_SIZE)) {
							addIcon(&pos, 5*PATHFIND_CELL_SIZE_F, 300, color);
						}
					}
				}
#endif
			}
#endif
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
			return path;
		}	

#if defined _DEBUG || defined _INTERNAL
#if 0 
		Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
		show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
		if (show)	{
			extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 			RGBColor color;
			color.blue = 1;
			color.red = 1;
			color.green = 0;
			Coord3D pos;
			pos.x = ((blockX+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.y = ((blockY+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, 5*PATHFIND_CELL_SIZE_F, 300, color);
		}
#endif
#endif
		Real dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		Real dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		Real distSqr = dx*dx+dy*dy;
		if (distSqr < closestDistSqr) {
			closestCell = parentCell;
			closestDistSqr = distSqr;
		}

		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		Int i;
		zoneStorageType examinedZones[PathfindZoneManager::ZONE_BLOCK_SIZE];
		Int numExZones = 0;
		// Left side.
		if (blockX>0) {
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;	
				ICoord2D delta;
				delta.x = -1; // left side moves -1.
				delta.y = 0;
				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (cell==NULL) continue;
				if (cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface,
						crusher, scanCell.x, scanCell.y, m_map)) { 
						break;
					}
				}
				if (isHuman) {
					if (scanCell.x < m_logicalExtent.lo.x || scanCell.x > m_logicalExtent.hi.x ||
							scanCell.y < m_logicalExtent.lo.y || scanCell.y > m_logicalExtent.hi.y) {
						continue;
					}
				}
				processHierarchicalCell(scanCell, delta, parentCell, 
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Right side.
		if (blockX<zoneBlockExtent.x-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;	
				ICoord2D delta;
				delta.x = 1; // right side moves +1.
				delta.y = 0;
				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (cell==NULL) continue;
				if (cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface,
						crusher, scanCell.x, scanCell.y, m_map)) { 
						break;
					}
				}
				if (isHuman) {
					if (scanCell.x < m_logicalExtent.lo.x || scanCell.x > m_logicalExtent.hi.x ||
							scanCell.y < m_logicalExtent.lo.y || scanCell.y > m_logicalExtent.hi.y) {
						continue;
					}
				}
				processHierarchicalCell(scanCell, delta, parentCell, 
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Top side.
		if (blockY>0) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;	
				ICoord2D delta;
				delta.x = 0; 
				delta.y = -1;	// Top side moves -1.
				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (cell==NULL) continue;
				if (cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface,
						crusher, scanCell.x, scanCell.y, m_map)) { 
						break;
					}
				}
				if (isHuman) {
					if (scanCell.x < m_logicalExtent.lo.x || scanCell.x > m_logicalExtent.hi.x ||
							scanCell.y < m_logicalExtent.lo.y || scanCell.y > m_logicalExtent.hi.y) {
						continue;
					}
				}
				processHierarchicalCell(scanCell, delta, parentCell, 
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Bottom side.
		if (blockY<zoneBlockExtent.y-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;	
				ICoord2D delta;
				delta.x = 0; 
				delta.y = 1; // Top side moves +1.
				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (cell==NULL) continue;
				if (cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface,
						crusher, scanCell.x, scanCell.y, m_map)) { 
						break;
					}
				}
				if (isHuman) {
					if (scanCell.x < m_logicalExtent.lo.x || scanCell.x > m_logicalExtent.hi.x ||
							scanCell.y < m_logicalExtent.lo.y || scanCell.y > m_logicalExtent.hi.y) {
						continue;
					}
				}
				processHierarchicalCell(scanCell, delta, parentCell, 
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
	}

	if (closestOK && closestCell) {
		m_isTunneling = false;
		// construct and return path
		Path *path =  buildHierachicalPath( from, closestCell );
#if defined _DEBUG || defined _INTERNAL
#if 0
		if (TheGlobalData->m_debugAI)
		{
			debugShowSearch(true);
			Int i, j;
			ICoord2D extent;
			m_zoneManager.getExtent(extent);
			for (i=0; i<extent.x; i++) {
				for (j=0; j<extent.y; j++) {
					extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 					RGBColor color;
					color.blue = 1;
					color.red = color.green = 0;
					Coord3D pos;
					pos.x = ((i+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
					pos.y = ((j+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
					pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
					if (m_zoneManager.isPassable(i*PathfindZoneManager::ZONE_BLOCK_SIZE, j*PathfindZoneManager::ZONE_BLOCK_SIZE)) {
						addIcon(&pos, 5*PATHFIND_CELL_SIZE_F, 300, color);
					}
				}
			}
		}
#endif
#endif
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return path;
	}

	// failure - goal cannot be reached
#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(NULL, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);	
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}	

	DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
	DEBUG_LOG(("FindHierarchicalPath failed from (%f,%f) to (%f,%f)\n", from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f\n", (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return NULL;
}


/**
 * Does any broken bridge join from and to?  
 * True means that if bridge BridgeID is repaired, there is a land path from to to..
 */
Bool Pathfinder::findBrokenBridge(const LocomotorSet& locoSet, 
																	const Coord3D *from, const Coord3D *to, ObjectID *bridgeID) 
{
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);

	Int zone1, zone2;
	*bridgeID = INVALID_ID;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, parentCell->getZone()); 
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, goalCell->getZone());
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone1); 
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone2);

	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return false;
	}

	// Check broken bridges.
	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		if (m_layers[i].isDestroyed()) {
			if (m_layers[i].connectsZones(&m_zoneManager, locoSet, zone1, zone2)) {
				*bridgeID = m_layers[i].getBridgeID();
				return true;
			}
		}
	}
	return false;
}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExist( const LocomotorSet& locomotorSet, 
																const Coord3D *from, 
																const Coord3D *to ) 
{
	PathProfile pfProfile( PF_EXIST );
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	if (!validMovementPosition(false, destinationLayer, locomotorSet, to)) {
		return false;
	}
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}
	//
	// This zone screen is the front door of findPath and it runs before a single cell is looked at,
	// so for a builder it has to be asked in terrain zones - the ones that merge straight across a
	// structure.  Otherwise the row of half-built structures the builder is allowed to walk through
	// still cuts the base into two zones here, and the search it would have won is refused before
	// it starts.  Terrain zones ignore finished structures too, so this only makes the screen
	// optimistic: the cell search still turns those away, one A* later.
	//
	Bool doingTerrainZone = m_ignoreUnderConstruction;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone());

	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
		if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
			// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
			// It is better to return a false positive than a false negative. jba.
			return true;
		}
	}
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());
	if (goalCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
	}
	if (doingTerrainZone) {
		zone1 = parentCell->getZone();
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1); 
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone2 = goalCell->getZone();
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2); 
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return true;
	}
	return FALSE;  // no path exists

}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExistForUI( const LocomotorSet& locomotorSet, 
																const Coord3D *from, 
																const Coord3D *to ) 
{
	PathProfile pfProfile( PF_EXIST );
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}

	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone()); 
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE ||
			zone2 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	/* Do the effective terrain zone.  This feedback is for the ui, so we won't take structures into account, 
		beacuse if they are visible it will be obvious, and if they are stealthed they should be invisible to the 
		pathing as well. jba. */
	zone1 = parentCell->getZone();
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1); 
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = goalCell->getZone();
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2); 
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return true;
	}
	return FALSE;  // no path exists

}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the careful check, looks at whether the terrain, buindings and units are possible or
 * impossible to path over.  Takes other units into account.
 * False means it is impossible to path.
 * True means it is possible to path.
 */
Bool Pathfinder::slowDoesPathExist( Object *obj, 
																const Coord3D *from, 
																const Coord3D *to,
																ObjectID ignoreObject)
{
	PathProfile pfProfile( PF_EXIST );
	AIUpdateInterface *ai = obj->getAI();
	if (ai==NULL) {
		return false;
	}
	const LocomotorSet &locoSet = ai->getLocomotorSet();
	m_ignoreObstacleID = ignoreObject;
	Path *path = findPath(obj, locoSet, from, to);
	m_ignoreObstacleID = INVALID_ID;
	Bool found = (path!=NULL);
	if (path) {
		path->deleteInstance();
		path = NULL;
	}
	return found;
}

void Pathfinder::clip( Coord3D *from, Coord3D *to )
{
	ICoord2D fromCell, toCell;
	ICoord2D clipFromCell, clipToCell;
	fromCell.x = REAL_TO_INT_FLOOR(from->x/PATHFIND_CELL_SIZE);
	fromCell.y = REAL_TO_INT_FLOOR(from->y/PATHFIND_CELL_SIZE);
	toCell.x = REAL_TO_INT_FLOOR(to->x/PATHFIND_CELL_SIZE);
	toCell.y = REAL_TO_INT_FLOOR(to->y/PATHFIND_CELL_SIZE);
	if (ClipLine2D(&fromCell, &toCell, &clipFromCell, &clipToCell,&m_extent)) {
		if (fromCell.x!=clipFromCell.x || fromCell.y != clipFromCell.y) {
			from->x = clipFromCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			from->y = clipFromCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
		if (toCell.x!=clipToCell.x || toCell.y != clipToCell.y) {
			to->x = clipToCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			to->y = clipToCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
	}

}

Bool Pathfinder::pathDestination( 	Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest, 
		PathfindLayerEnum layer, const Coord3D *groupDest)
{
	//CRCDEBUG_LOG(("Pathfinder::pathDestination()\n"));
	if (m_isMapReady == false) return NULL;
	settleSuspendedSearch();
	beginFlowSearch(NULL);

	if (!obj) return false;

	Int cellCount = 0;
#define MAX_CELL_COUNT 500

	Coord3D adjustTo = *groupDest;
	Coord3D *to = &adjustTo;
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	PathfindLayerEnum desiredLayer = TheTerrainLogic->getLayerForDestination(dest);
	// determine desired
	PathfindCell *desiredCell = getClippedCell( desiredLayer,  dest );
	if (desiredCell == NULL)
		return FALSE;

	PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( goalLayer,  to );
	if (goalCell == NULL)
		return FALSE;


	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Bool center;
	Int radius;
	getRadiusAndCenter(obj, radius, center, TRUE);

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(dest, &startCellNdx);
	PathfindCell *parentCell = getCell( layer, startCellNdx.x, startCellNdx.y );
	if (parentCell == NULL)
		return FALSE;
	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return FALSE;
	}

	if (parentCell!=goalCell) {
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return FALSE;
		}
	}

	PathfindCell *closestCell = NULL;
	Real closestDistanceSqr = FLT_MAX;
	Coord3D closestPos;

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return FALSE;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( m_openList != NULL )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		Coord3D pos;
		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );
		if (checkForAdjust(obj, locomotorSet, isHuman, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), 
			radius, center, &pos, groupDest)) { 
			Int dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
			Int dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
			Real distSqr = dx*dx+dy*dy;
			//Real cost = (parentCell->getCostSoFar()*(parentCell->getCostSoFar()*COST_TO_DISTANCE_FACTOR))*0.5f;
			//distSqr += sqr(cost);
			if (distSqr < closestDistanceSqr) {
				closestCell = parentCell;
				closestDistanceSqr = distSqr;
				closestPos = pos;
			} else {
				continue;
			}
		} else {
			continue;
		}

		if (cellCount > MAX_CELL_COUNT) {
			continue;
		}
		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] = 
		{ 
			{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, 
			{ 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } 
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = {false, false, false, false, false, false, false};

		UnsignedInt newCostSoFar;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == NULL)
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists 
					onList = true;
				}
			}
			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
				continue;
			}	

			neighborFlags[i] = true;

			if (!newCell->allocateInfo(newCellCoord)) {
				// Out of cells for pathing - unwind the lists before walking out, or every
				// cell already linked into them keeps its record for good
				cleanOpenAndClosedLists();
				goalCell->releaseInfo();
 				return cellCount;
			}								
			cellCount++;

			newCostSoFar = newCell->costSoFar( parentCell );
			newCell->setBlockedByAlly(false);

			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less, 
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}

			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;

			// store cost of this path
			newCell->setCostSoFar(newCostSoFar);
			
			Int costRemaining = 0;
			if (goalCell) {
				costRemaining = newCell->costToGoal( goalCell );
			}

			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			//DEBUG_LOG(("Cell (%d,%d), Parent cost %d, newCostSoFar %d, cost rem %d, tot %d\n", 
			//	newCell->getXIndex(), newCell->getYIndex(), 
			//	newCell->costSoFar(parentCell), newCostSoFar, costRemaining, newCell->getCostSoFar() + costRemaining));

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				m_closedList = newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				m_openList = newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = newCell->putOnSortedOpenList( m_openList );
		}
	}

#if defined _DEBUG || defined _INTERNAL
	if (closestCell) {
		debugShowSearch(true);
		*dest = closestPos;
	} else {
		debugShowSearch(true);
	}
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return false;
}

struct TightenPathStruct
{
	Object *obj;
	const LocomotorSet *locomotorSet;
	PathfindLayerEnum layer;
	Int		radius;
	Bool	center;
	Bool	foundNewDest;
	Coord3D orgDestPos;
	Coord3D newDestPos;
};


/*static*/ Int Pathfinder::tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	TightenPathStruct* d = (TightenPathStruct*)userData;
	if (from == NULL || to==NULL) return 0;
	if (d->layer != to->getLayer()) {
		return 0; // abort.
	}
	// checkForAdjust reads pos as well as writing it, so it has to start from the
	// destination we are tightening towards rather than from stack litter
	Coord3D pos = d->orgDestPos;
	if (!TheAI->pathfinder()->checkForAdjust(d->obj, *d->locomotorSet, true, to_x, to_y, to->getLayer(), d->radius, d->center, &pos, NULL)) 
	{
		return 0;	// bail early
	}
	d->foundNewDest = true; 
	d->newDestPos = pos;

	return 0;	// keep going
}

/* Returns the cost, which is in the same units as coord3d distance. */
void Pathfinder::tightenPath(Object *obj, const LocomotorSet& locomotorSet, Coord3D *from, 
		const Coord3D *to)
{
	TightenPathStruct info;

	getRadiusAndCenter(obj, info.radius, info.center, TRUE);
	info.layer = TheTerrainLogic->getLayerForDestination(from);
	info.obj = obj;
	info.locomotorSet = &locomotorSet;
	info.foundNewDest = false;
	info.orgDestPos = *to;
	iterateCellsAlongLine(*from, *to, info.layer, tightenPathCallback, &info);
	if (info.foundNewDest) {
		*from = info.newDestPos;
	}
}


/* Returns the cost, which is in the same units as coord3d distance. */
Int Pathfinder::checkPathCost(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, 
		const Coord3D *rawTo)
{
	//CRCDEBUG_LOG(("Pathfinder::checkPathCost()\n"));
	if (m_isMapReady == false) return NULL;
	settleSuspendedSearch();
	beginFlowSearch(NULL);		// this is a yardstick between two points, not a route anybody drives
	enum {MAX_COST = 0x7fff0000};
	if (!obj) return MAX_COST;

	Int cellCount = 0;
#define MAX_CELL_COUNT 500

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( goalLayer,  to );
	if (goalCell == NULL)
		return MAX_COST;


	Bool center;
	Int radius;
	getRadiusAndCenter(obj, radius, center);

	// determine start cell
	ICoord2D startCellNdx; 
	worldToCell(from, &startCellNdx);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getCell( fromLayer, from );
	if (parentCell == NULL)
		return MAX_COST;
	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return MAX_COST;
	}

	if (parentCell!=goalCell) {
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return MAX_COST;
		}
	}

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return MAX_COST;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( m_openList != NULL )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		if (parentCell==goalCell) {	 
			Int cost = parentCell->getTotalCost();
			m_isTunneling = false;
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			return cost;
		}

		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		if (cellCount > MAX_CELL_COUNT) {
			continue;
		}
		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] = 
		{ 
			{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, 
			{ 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } 
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = {false, false, false, false, false, false, false};

		UnsignedInt newCostSoFar;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == NULL)
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists 
					onList = true;
				}
			}
			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
				continue;
			}	

			neighborFlags[i] = true;

			if (!newCell->allocateInfo(newCellCoord)) {
				// Out of cells for pathing - unwind the lists before walking out
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
 				return cellCount;
			}								
			cellCount++;

			newCostSoFar = newCell->costSoFar( parentCell );
			newCell->setBlockedByAlly(false);

			// check if this neighbor cell is already on the open (waiting to be tried) 
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less, 
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}

			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;

			// store cost of this path
			newCell->setCostSoFar(newCostSoFar);
			
			Int costRemaining = 0;
			if (goalCell) {
				costRemaining = newCell->costToGoal( goalCell );
			}

			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			//DEBUG_LOG(("Cell (%d,%d), Parent cost %d, newCostSoFar %d, cost rem %d, tot %d\n", 
			//	newCell->getXIndex(), newCell->getYIndex(), 
			//	newCell->costSoFar(parentCell), newCostSoFar, costRemaining, newCell->getCostSoFar() + costRemaining));

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				m_closedList = newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				m_openList = newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			m_openList = newCell->putOnSortedOpenList( m_openList );
		}
	}

	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return MAX_COST;
}




/**
 * Find a short, valid path between the FROM location and a location NEAR the to location.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, 
																	Coord3D *rawTo, Bool blocked, Real pathCostMultiplier, Bool moveAllies)
{
	PathProfile pfProfile( PF_CLOSEST );
	settleSuspendedSearch();
	beginFlowSearch(obj);
	//CRCDEBUG_LOG(("Pathfinder::findClosestPath()\n"));
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
		return NULL;
	}

	if (m_isMapReady == false) return NULL;

	m_isTunneling = false;

	if (!obj) return NULL;

	Path *flowClosest = createFlowFieldPath(obj, locomotorSet, from, rawTo, TRUE, rawTo);
	if (flowClosest != NULL) {
		return flowClosest;
	}

	Bool canPathThroughUnits = false;
	if (obj && obj->getAIUpdateInterface()) {
		canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
	}
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	// where it may stop is checked with the footprint it reserves there, the search with its body
	Bool goalCenter;
	Int goalRadius;
	getRadiusAndCenter(obj, goalRadius, goalCenter, TRUE);

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	if (!goalCenter) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}
	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;


	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( destinationLayer,  to );
	if (goalCell == NULL)
		return NULL;

	if (goalCell->getZone()==0 && destinationLayer==LAYER_WALL) {
		return NULL;
	}

	Bool goalOnObstacle = false;
	if (m_ignoreObstacleID != INVALID_ID) {
		// Check for object on structure.
		// srj sez: check for obstacle on AIRFIELD... only want to do this for things
		// that are "parked" on the airfield, but not for things hovering over an obstacle
		// (eg, a chinook over a supply dock).
		Object *goalObj = TheGameLogic->findObjectByID(m_ignoreObstacleID);
		if (goalObj) {
			PathfindCell *ignoreCell = getClippedCell(goalObj->getLayer(), goalObj->getPosition());
			if ( (goalCell->getObstacleID()==ignoreCell->getObstacleID()) && (goalCell->getObstacleID() != INVALID_ID) ) {
				Object* newObstacle = TheGameLogic->findObjectByID(goalCell->getObstacleID());
				if (newObstacle != NULL && newObstacle->isKindOf(KINDOF_FS_AIRFIELD))
				{
					m_ignoreObstacleID = goalCell->getObstacleID();
					goalOnObstacle = true;
				}	
				else 
				{
					if (m_ignoreObstacleID == goalCell->getObstacleID()) {
						goalOnObstacle = true;
					}
				}
			}
		}
	}

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(from, &startCellNdx);
 	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &clipFrom );
	if (parentCell == NULL)
		return NULL;

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}
	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = blocked;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	Bool gotHierarchicalPath = false;
	if (m_isTunneling) {
		m_zoneManager.setAllPassable(); // can't optimize.
	}	else {
		m_zoneManager.clearPassableFlags();
		// The block corridor is used only by findPath (which falls back to a full search when
		// the corridor fails).  Here a misleading corridor would make "closest" land on the wrong
		// side of an obstacle with no way to tell, so this stays on the full map - which is what
		// it always was: the shipped hierarchical search never succeeded (processHierarchicalCell).
		Path *hPat = NULL;	// was findClosestHierarchicalPath(isHuman, locomotorSet, from, rawTo, false)
		if (hPat) {
			hPat->deleteInstance();
			gotHierarchicalPath = true;
		}	else {
			m_zoneManager.setAllPassable();
		}
	}
	const Bool startedStuck = m_isTunneling;

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return NULL;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			goalCell->releaseInfo();
			return NULL;
		}
	}
	parentCell->startPathfind(goalCell);

	PathfindCell *closesetCell = NULL;
	Real closestDistanceSqr = FLT_MAX;
	Real closestDistScreenSqr = FLT_MAX;

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;
	Int count = 0;
	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Bool foundGoal = false;
	while( m_openList != NULL )
	{
		Real dx;
		Real dy;
		Real distSqr;
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			if (!goalOnObstacle) {
				// See if the goal is a valid destination.  If not, accept closest cell.
				if (closesetCell!=NULL && !canPathThroughUnits && !checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), goalRadius, goalCenter)) {
					foundGoal = true;
					// Continue processing the open list to find a possibly closer cell. jba. [8/25/2003]
					continue;
				}
			}

			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList; cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>1000) {
				show = true;
				DEBUG_LOG(("FCP - cells %d obj %s %x\n", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s\n",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path FCP", false);
			}
#endif
			if (show)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, goalCell, centerInCell, blocked);
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
			return path;
		}	
		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );
		if (!m_isTunneling && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), goalRadius, goalCenter)) {
			if (!startedStuck || validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell )) {
				dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
				dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
				distSqr = dx*dx+dy*dy;		
				if (distSqr<closestDistScreenSqr) {
					closestDistScreenSqr = distSqr;
				}
				distSqr += (parentCell->getCostSoFar()*(parentCell->getCostSoFar()*COST_TO_DISTANCE_FACTOR_SQR))*pathCostMultiplier;
				if (distSqr < closestDistanceSqr) {
					closesetCell = parentCell;
					closestDistanceSqr = distSqr;
				}
			}
		}

		dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		distSqr = dx*dx+dy*dy;
		// If we are 2x farther than the closest location already found, don't continue.
		if (distSqr > closestDistScreenSqr*4) {
			Bool skip = false;
			if (!gotHierarchicalPath) {
				skip = true;
			}
			if (count>2000) {
				skip = true;
			}
			if (closestDistScreenSqr < 10*10*PATHFIND_CELL_SIZE_F) {
				skip = true;
			}
			if (skip) {
				continue;
			}
		}
		// If we haven't already found the goal cell, continue examining. [8/25/2003]
		if (!foundGoal) {
			// Check to see if we can change layers in this cell.
			checkChangeLayers(parentCell);
			count += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj);
		}
	}

	if (closesetCell) {
		// success - found a path to near the goal

		Bool show = TheGlobalData->m_debugAI;

#ifdef INTENSE_DEBUG
		if (count>5000) {
			show = true;
			DEBUG_LOG(("FCP CC cells %d obj %s %x\n", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
			if( obj->getAIUpdateInterface() )
			{
				DEBUG_LOG(("State %s\n",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
			}
#endif

			DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
			DEBUG_LOG(("Pathfind(findClosestPath) chugged from (%f,%f) to (%f,%f), --", from->x, from->y, to->x, to->y));
			DEBUG_LOG(("Unit '%s', time %f\n", obj->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
#ifdef INTENSE_DEBUG
			TheScriptEngine->AppendDebugMessage("Big path FCP CC", false);
#endif
		}
#endif
		if (show)
			debugShowSearch(true);

		m_isTunneling = false;
		rawTo->x = closesetCell->getXIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		rawTo->y = closesetCell->getYIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		// construct and return path
		Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, closesetCell, centerInCell, blocked );
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return path;
	}

	// failure - goal cannot be reached
#if defined _DEBUG || defined _INTERNAL
	Bool valid;
	valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

	DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
	DEBUG_LOG(("Pathfind(findClosestPath) failed from (%f,%f) to (%f,%f), original valid %d --", from->x, from->y, to->x, to->y, valid));
	DEBUG_LOG(("Unit '%s', time %f\n", obj->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
	if (TheGlobalData->m_debugAI) 
		debugShowSearch(false);
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	goalCell->releaseInfo();
	return NULL;
}


void Pathfinder::adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer)
{
	if (centerInCell) {
		pos.x = ((Real)cellX + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY + 0.5f) * PATHFIND_CELL_SIZE_F;
	} else {
		pos.x = ((Real)cellX+0.05) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY+0.05) * PATHFIND_CELL_SIZE_F;
	}
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer );
}




/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, const Coord3D *fromPos, 
																	PathfindCell *goalCell, Bool center, Bool blocked )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == NULL") );

	Path *path = newInstance(Path);

	// a compact soldier's goal is one cell (getRadiusAndCenter), so the cell before a pinched goal is
	// often a squad mate's: step back only onto one he may stop on, or he takes it and the mate's path fails
	Int goalRadius;
	Bool goalCenter;
	getRadiusAndCenter(obj, goalRadius, goalCenter, TRUE);
	const Bool soldierGoal = goalCenter && !center;
	if (goalCell->getPinched() && goalCell->getParentCell() && !goalCell->getParentCell()->getPinched()) {
		PathfindCell *parent = goalCell->getParentCell();
		if (!soldierGoal ||
				checkDestination(obj, parent->getXIndex(), parent->getYIndex(), parent->getLayer(), goalRadius, goalCenter)) {
			goalCell = parent;
		}
	}

	if (!prependCells(path, fromPos, goalCell, center)) {
		// no path rather than a broken one: the unit's move fails and asks again
		DEBUG_LOG(("Pathfinder::buildActualPath - frame %d unit '%s' (%d): the search's cells lost their chain, no path\n",
			TheGameLogic->getFrame(), obj ? obj->getTemplate()->getName().str() : "?", obj ? (Int)obj->getID() : 0));
		path->deleteInstance();
		return NULL;
	}
	// the route ends where the unit reserves its goal: for a compact soldier the middle of his cell,
	// not the corner his 2x2 body walks the cells by
	if (soldierGoal && path->getLastNode()) {
		Coord3D goalPos;
		adjustCoordToCell(goalCell->getXIndex(), goalCell->getYIndex(), TRUE, goalPos, goalCell->getLayer());
		path->getLastNode()->setPosition(&goalPos);
	}

	// cleanup the path by checking line of sight
	path->optimize(obj, acceptableSurfaces, blocked);

#if defined _DEBUG || defined _INTERNAL
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( PathNode *node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}			 

/**
 * Work backwards from goal cell to construct final path.
 */
Bool Pathfinder::prependCells( Path *path, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center )
{
	// traverse path cells in REVERSE order, creating path in desired order
	// skip the LAST node, as that will be in the same cell as the unit itself - so use the unit's position
	Coord3D pos;
	PathfindCell *cell, *prevCell = NULL;
	Bool goalCellNull = (goalCell->getParentCell()==NULL);
	for( cell = goalCell; cell->getParentCell(); cell = cell->getParentCell() )
	{
		m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
		if (prevCell && cell->getXIndex()==prevCell->getXIndex() && cell->getYIndex()==prevCell->getYIndex()) {
			// transitioning layers.
			PathfindLayerEnum layer = cell->getLayer();
			if (layer==LAYER_GROUND) {
				layer = prevCell->getLayer();
			}
			DEBUG_ASSERTCRASH(layer!=LAYER_GROUND, ("Should have at 1 non-ground layer. jba"));
			path->getFirstNode()->setLayer(layer);
			continue;
		}
		
		Bool canOptimize = true;
		if (cell->getType() == PathfindCell::CELL_CLIFF) {
			if (prevCell && prevCell->getType() != PathfindCell::CELL_CLIFF) {
				if (path->getFirstNode()) {
					path->getFirstNode()->setCanOptimize(false);
				}
			}
		}	else {
			if (prevCell && prevCell->getType() == PathfindCell::CELL_CLIFF) {
				canOptimize = false;
			}
		}

		path->prependNode( &pos, cell->getLayer() );
		path->getFirstNode()->setCanOptimize(canOptimize);
		if (cell->isBlockedByAlly()) {
			path->setBlockedByAlly(true);
		}
		if (prevCell) {
			prevCell->clearParentCell();
		}
		prevCell = cell;
	}
	// The walk stops on a cell with no parent, and getParentCell answers NULL for a cell whose info
	// is gone as well: v4.0.0 reports then faulted in getXIndex just below. Every cell the search
	// touched should still hold its info here, so which search released one is still open (TODO).
	const Bool complete = cell->hasInfo();
	if (complete) {
		m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
		if (goalCellNull) {
			// Very short path.
			adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
			path->prependNode( &pos, cell->getLayer() );
		}
	}
	if (path->getFirstNode() == NULL) {
		return FALSE;
	}
	// put actual start position as first node on the path, so it begins right at the unit's feet
	if (fromPos->x != path->getFirstNode()->getPosition()->x || fromPos->y != path->getFirstNode()->getPosition()->y) {
		path->prependNode( fromPos, cell->getLayer() );
	}
	return complete;
}

void Pathfinder::setDebugPath(Path *newDebugpath) 
{
	if (TheGlobalData->m_debugAI)
	{
		// copy the path for debugging
		if (debugPath)
			debugPath->deleteInstance();

		debugPath = newInstance(Path);
					
		for( PathNode *copyNode = newDebugpath->getFirstNode(); copyNode; copyNode = copyNode->getNextOptimized() )
			debugPath->appendNode( copyNode->getPosition(), copyNode->getLayer() );
	}

}

/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const Coord3D& startWorld, const Coord3D& endWorld, 
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	ICoord2D start, end;
	worldToCell( &startWorld, &start );
	worldToCell( &endWorld, &end );
	return iterateCellsAlongLine(start, end, layer, proc, userData);
}
/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const ICoord2D &start, const ICoord2D &end, 
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	Int delta_x = abs(end.x - start.x);			// The difference between the x's
	Int delta_y = abs(end.y - start.y);			// The difference between the y's
	Int x = start.x;												// Start x off at the first pixel
	Int y = start.y;												// Start y off at the first pixel

	Int xinc1, xinc2;
	if (end.x >= start.x)								// The x-values are increasing
	{
		xinc1 = 1;
		xinc2 = 1;
	}
	else																// The x-values are decreasing
	{
		xinc1 = -1;
		xinc2 = -1;
	}

	Int yinc1, yinc2;
	if (end.y >= start.y)               // The y-values are increasing
	{
		yinc1 = 1;
		yinc2 = 1;
	}
	else																// The y-values are decreasing
	{
		yinc1 = -1;
		yinc2 = -1;
	}

	Bool checkY = true;
	Int den, num, numadd, numpixels;
	if (delta_x >= delta_y)							// There is at least one x-value for every y-value
	{
		xinc1 = 0;												// Don't change the x when numerator >= denominator
		yinc2 = 0;												// Don't change the y for every iteration
		den = delta_x;
		num = delta_x / 2;
		numadd = delta_y;
		numpixels = delta_x;							// There are more x-values than y-values
	}
	else																// There is at least one y-value for every x-value
	{
		checkY = false;
		xinc2 = 0;												// Don't change the x for every iteration
		yinc1 = 0;												// Don't change the y when numerator >= denominator
		den = delta_y;
		num = delta_y / 2;
		numadd = delta_x;
		numpixels = delta_y;							// There are more y-values than x-values
	}

	PathfindCell* from = NULL;
	for (Int curpixel = 0; curpixel <= numpixels; curpixel++)
	{
		PathfindCell* to = getCell( layer, x, y );
		if (to==NULL) return 0;
		
		Int ret = (*proc)(this, from, to, x, y, userData);
		if (ret != 0)
			return ret;

		num += numadd;										// Increase the numerator by the top of the fraction
		if (num >= den)										// Check if numerator >= denominator
		{
			num -= den;											// Calculate the new numerator value
			x += xinc1;											// Change the x as appropriate
			y += yinc1;											// Change the y as appropriate
			from = to;
			to = getCell( layer, x, y );
			if (to==NULL) return 0;
			Int ret = (*proc)(this, from, to, x, y, userData);
			if (ret != 0)
				return ret;
		}
		x += xinc2;												// Change the x as appropriate
		y += yinc2;												// Change the y as appropriate

		from = to;
	}

	return 0;
}

//-----------------------------------------------------------------------------

static ObjectID getSlaverID(const Object* o)
{
	const SlavedUpdateInterface* sdu = o->getSlavedUpdateInterface();
	return sdu != NULL ? sdu->getSlaverID() : INVALID_ID;
}

static ObjectID getContainerID(const Object* o)
{
	const Object* container = o ? o->getContainedBy() : NULL;
	return container ? container->getID() : INVALID_ID;
}

struct segmentIntersectsStruct
{
	Object *theTallBuilding;
	ObjectID ignoreBuilding;
};

/*static*/ Int Pathfinder::segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	segmentIntersectsStruct* d = (segmentIntersectsStruct*)userData;

	if (to != NULL && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		Object *obj = TheGameLogic->findObjectByID(to->getObstacleID());
		if (obj && obj->isKindOf(KINDOF_AIRCRAFT_PATH_AROUND)) {
			if (obj->getID() == d->ignoreBuilding) {
				return 0;
			}
			d->theTallBuilding = obj;
			return 1;
		}
	}

	return 0;	// keep going
}



struct ViewBlockedStruct
{
	const Object *obj;
	const Object *objOther;
};


/*static*/ Int Pathfinder::lineBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const ViewBlockedStruct* d = (const ViewBlockedStruct*)userData;

	if (to != NULL && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{

		// we never block our own view!
		if (to->isObstaclePresent(d->obj->getID()))
			return 0;

		// nor does the object we're trying to see!
		if (to->isObstaclePresent(d->objOther->getID()))
			return 0;

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isObstaclePresent(getContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(getSlaverID(d->obj)))
			return 0;

		// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.				
		if (to->isObstaclePresent(getSlaverID(d->objOther)))
			return 0;

		// if the obstacle is transparent, ignore it, since this callback is only used for line-of-sight. (srj)
		if (to->isObstacleTransparent())
			return 0;

		return 1;	// bail early
	}

	return 0;	// keep going
}

struct ViewAttackBlockedStruct
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	Int		skipCount;
	ObjectID standingIn;	///< with no obj: a building whose cells the shooter would stand in, not in its way
	Bool slaversKnown;		///< the two below are looked up on the first cell that needs them
	ObjectID victimSlaver;
	ObjectID objSlaver;
};

/*static*/ Int Pathfinder::attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ViewAttackBlockedStruct* d = (ViewAttackBlockedStruct*)userData;

	if (d->skipCount>0) {
		d->skipCount--;
		return 0;
	}
	if (to != NULL && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		// Every test below excuses the cell, so their order is free. The slaver lookups, a walk of both
		// objects' modules, go last and happen once a line: they used to run on every obstacle cell that
		// was not the shooter's or the target's own, 6% of a 32-player match's unit AI.

		// we never block our own view!  No obj is a shooter not standing yet (isGroundViewBlockedByObstacle),
		// which has no cells, container or slaver of its own.
		if (d->obj && to->isObstaclePresent(d->obj->getID()))
			return 0;
		if (!d->obj && d->standingIn != INVALID_ID && to->isObstaclePresent(d->standingIn))
			return 0;

		// nor does the object we're trying to attack!
		if (d->victim && to->isObstaclePresent(d->victim->getID()))
			return 0;

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isObstaclePresent(getContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		if (to->isObstacleTransparent())
			return 0;
		//Kris: Added the check for victimCell because in China01 -- after the intro, NW of your
		//base is a cream colored building that lies in a negative coord. When you order units to
		//force attack it, it crashes.
		if( d->victimCell && to->isObstaclePresent( d->victimCell->getObstacleID() ) )
		{
			// Victim is inside the bounds of another object.  We don't let this block us,
			// as usually it is on the edge and it looks like we should be able to shoot it. jba.
			return 0;
		}

		if (!d->slaversKnown)
		{
			d->victimSlaver = d->victim ? getSlaverID(d->victim) : INVALID_ID;
			d->objSlaver = d->obj ? getSlaverID(d->obj) : INVALID_ID;
			d->slaversKnown = TRUE;
		}
		// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(d->victimSlaver))
			return 0;
		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(d->objSlaver))
			return 0;

		return 1;	// bail early
	}

	return 0;	// keep going
}

// srj sez: this is a good start at taking terrain into account for attacks, but findAttackPath needs to be smartened also
#define LOS_TERRAIN

//-----------------------------------------------------------------------------
/** The weapon isAttackViewBlockedByObstacle looks across the terrain with, NULL for none. */
static const Weapon* terrainSightWeapon(const Object* attacker)
{
#ifdef LOS_TERRAIN
	// Don't take terrain blockage into account for an immobile shooter, since we can't move around it. jba.
	return attacker->isKindOf(KINDOF_IMMOBILE) ? NULL : attacker->getCurrentWeapon();
#else
	return NULL;
#endif
}

//-----------------------------------------------------------------------------
/** Whether isViewBlockedByObstacle(obj, objOther) walks the terrain from obj's eyes to objOther's centre.
	* PartitionFilterLineOfSight walks from the same eyes to objOther's top first, through the same cells.
	* Where the centre is no higher than the top, every step of the walk to the centre is no higher than
	* the same step to the top, so wherever the lower line is clear the upper one is too, and the filter
	* leaves its own walk to this one. */
Bool Pathfinder::isViewTerrainWalked(const Object* obj, const Object* objOther) const
{
	if (!TheAI->getAiData()->m_attackUsesLineOfSight || !obj->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT) ||
			objOther->isSignificantlyAboveTerrain())
		return false;

	const Weapon* w = terrainSightWeapon(obj);
	if (w == NULL || w->isContactWeapon())
		return false;

	const GeometryInfo& geom = objOther->getGeometryInfo();
	return geom.getZDeltaToCenterPosition() <= geom.getMaxHeightAbovePosition();
}

//-----------------------------------------------------------------------------
Bool Pathfinder::isViewBlockedByObstacle(const Object* obj, const Object* objOther)
{
	ViewBlockedStruct info;
	info.obj = obj;
	info.objOther = objOther;
	if (objOther && objOther->isSignificantlyAboveTerrain()) {
		return false; // We don't check los to flying objects.  jba.
	}
#if 1
	return isAttackViewBlockedByObstacle(obj, *obj->getPosition(), objOther, *objOther->getPosition());
#else 
	PathfindLayerEnum layer = objOther->getLayer();
	if (layer==LAYER_GROUND) {
		layer = obj->getLayer();
	}
	Int ret = iterateCellsAlongLine(*obj->getPosition(), *objOther->getPosition(), 
		layer, lineBlockedByObstacleCallback, &info);
	return ret != 0;
#endif 
}


//-----------------------------------------------------------------------------
Bool Pathfinder::isAttackViewBlockedByObstacle(const Object* attacker, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos)
{
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - attackerPos is (%g,%g,%g) (%X,%X,%X)\n",
	//	attackerPos.x, attackerPos.y, attackerPos.z,
	//	AS_INT(attackerPos.x),AS_INT(attackerPos.y),AS_INT(attackerPos.z)));
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - victimPos is (%g,%g,%g) (%X,%X,%X)\n",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	// Global switch to turn this off in case it doesn't work.
	if (!TheAI->getAiData()->m_attackUsesLineOfSight) 
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 1\n"));
		return false;
	}

	// If the attacker doesn't need line of sight, isn't blocked.
	if (!attacker->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT)) 
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 2\n"));
		return false;
	}

	// An aircraft needs no line of sight and shoots down over the hill or the roof it hides behind, so
	// whatever it shoots at may shoot back the same way. isViewBlockedByObstacle let flyers through
	// already; the attack states call this directly and stood behind the hill instead of firing.
	if (victim && victim->isSignificantlyAboveTerrain())
		return false;

	// A howitzer lobs its shell over whatever stands between. A Fire Base with its own Patriot in front
	// never took an enemy behind it, and turned to a further one off that line instead.
	const Weapon* currentWeapon = attacker->getCurrentWeapon();
	if (currentWeapon && currentWeapon->getTemplate()->firesOverObstacles())
		return false;

#ifdef LOS_TERRAIN
	const Weapon* w = terrainSightWeapon(attacker);
	if (w)
	{
		// A contact weapon needs no line of sight: a suicide bomber pressed against a building's
		// geometry was told its view was blocked, went looking for a clear spot, and never went off.
		if (w->isContactWeapon())
			return false;

		Bool viewBlocked;
		if (victim)
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, victim);
		else
		{
			// A point on open ground lies on the terrain itself, and the line test takes the highest
			// corner of every cell it crosses, so on any slope the cells just short of the point stood
			// above it and the shot read as blocked. A tank told to shell the ground in range then drove
			// off looking for a clear spot, turning its hull under its turret, before it fired. Look at
			// the point the way an object target is looked at: something standing there, as tall as the
			// shooter.
			Coord3D aimPos = victimPos;
			aimPos.z += attacker->getGeometryInfo().getMaxHeightAbovePosition();
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, aimPos);
		}

		if (viewBlocked)
		{
			//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 3\n"));
			return true;
		}
	}
#endif

	ViewAttackBlockedStruct info;
	info.obj = attacker;
	info.victim = victim;
	PathfindLayerEnum layer = LAYER_GROUND;
	if (victim) {
		layer = victim->getLayer();
	}
	info.victimCell = getCell(layer, &victimPos);
	info.standingIn = INVALID_ID;
	info.slaversKnown = FALSE;

	info.skipCount = 0;
	if (attacker->getLayer() != LAYER_GROUND)
	{
		info.skipCount = 3;	/// srj -- someone wanna tell me what this magic number means?
												/// jba - Yes, it means that if someone is on a bridge, or rooftop, they can see 
												///      3 pathfind cells out of whatever they are standing on.  
												/// srj -- awesome! thank you very much :-)
		if (layer==LAYER_GROUND) {
			layer = attacker->getLayer();
		}
	}

	Int ret = iterateCellsAlongLine(attackerPos, victimPos, layer, attackBlockedByObstacleCallback, &info);
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 4\n"));
	return ret != 0;
}

//-----------------------------------------------------------------------------
/** The structure walk of isAttackViewBlockedByObstacle for a ground shooter that does not stand yet
	* (a defence on the placement cursor) and a ground target with no Object: the same cells, the same
	* callback.  standingIn is a building the shooter would stand in, whose cells are no more in its way
	* than a standing defence's own are (the reach proof puts the cursor's twin on a built defence).
	* The client's reach overlay asks it, and so does an artillery shell choosing its low or high arc
	* (WeaponTemplate::getBallisticPeakHeight), with the gun as standingIn. It reads and writes nothing
	* but the pathfinder's cells, so the logic may call it. */
Bool Pathfinder::isGroundViewBlockedByObstacle(const Coord3D& attackerPos, const Coord3D& victimPos, ObjectID standingIn)
{
	ViewAttackBlockedStruct info;
	info.obj = NULL;
	info.victim = NULL;
	info.victimCell = getCell(LAYER_GROUND, &victimPos);
	info.skipCount = 0;
	info.standingIn = standingIn;
	info.slaversKnown = FALSE;
	return iterateCellsAlongLine(attackerPos, victimPos, LAYER_GROUND, attackBlockedByObstacleCallback, &info) != 0;
}

static void computeNormalRadialOffset(const Coord3D& from,	Coord3D& insert, const Coord3D& to, 
																			Object *obj, Real radius)
{
	Real crossProduct;
	Real dx = to.x - from.x;
	Real dy = to.y -from.y;
	Coord3D objPos = *obj->getPosition();


	Real objDx = objPos.x - from.x;
	Real objDy = objPos.y - from.y;

	crossProduct = dx*objDy - dy*objDx;

	Coord3D fromToNormal;
	fromToNormal.z = 0;
	if (crossProduct>0) {
		fromToNormal.x = dy;
		fromToNormal.y = -dx;
	}	else {
		fromToNormal.x = -dy;
		fromToNormal.y = dx;
	}
	fromToNormal.normalize();
	Real length = radius;
	insert = *obj->getPosition();
	insert.x += fromToNormal.x*length;
	insert.y += fromToNormal.y*length;

}

//-----------------------------------------------------------------------------
Bool Pathfinder::segmentIntersectsTallBuilding(const PathNode *curNode, 
										PathNode *nextNode,  ObjectID ignoreBuilding, Coord3D *insertPos1,  Coord3D *insertPos2,  Coord3D *insertPos3 )
{
	segmentIntersectsStruct info;
	info.theTallBuilding = NULL;
	info.ignoreBuilding = ignoreBuilding;

	Coord3D fromPos = *curNode->getPosition();
	Coord3D toPos = *nextNode->getPosition();

	Int i;
	for (i=0; i<2; i++) {
		Int ret = iterateCellsAlongLine(fromPos, toPos, LAYER_GROUND, segmentIntersectsBuildingCallback, &info);
		if (ret!=0 && info.theTallBuilding) {
			// see if toPos is inside the radius of the tall building.
			Coord3D bldgPos = *info.theTallBuilding->getPosition();
			Coord2D delta;
			Real radius = info.theTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F; 
			delta.x = toPos.x - bldgPos.x;
			delta.y = toPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				toPos.x = bldgPos.x+delta.x;
				toPos.y = bldgPos.y+delta.y;
				nextNode->setPosition(&toPos);
				continue;
			}
			delta.x = fromPos.x - bldgPos.x;
			delta.y = fromPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				fromPos.x = bldgPos.x+delta.x;
				fromPos.y = bldgPos.y+delta.y;
			}


			computeNormalRadialOffset(fromPos, *insertPos2, toPos, info.theTallBuilding, radius);
			computeNormalRadialOffset(fromPos, *insertPos1, *insertPos2, info.theTallBuilding, radius);
			computeNormalRadialOffset(*insertPos2, *insertPos3, toPos, info.theTallBuilding, radius);

			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
Bool Pathfinder::circleClipsTallBuilding(	const Coord3D *from, const Coord3D *to, Real circleRadius, ObjectID ignoreBuilding, Coord3D *adjustTo)
{
	PartitionFilterAcceptByKindOf filterKindof(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE);
	PartitionFilter *filters[] = { &filterKindof, NULL };
	Object* tallBuilding = ThePartitionManager->getClosestObject(to, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
	if (tallBuilding) {
		Real radius = tallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F; 
		computeNormalRadialOffset(*from, *adjustTo, *to, tallBuilding, circleRadius+radius);
		Object* otherTallBuilding = ThePartitionManager->getClosestObject(adjustTo, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
		if (otherTallBuilding && otherTallBuilding!=tallBuilding) {
			radius = otherTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F; 
			Coord3D tmpTo = *adjustTo;
			computeNormalRadialOffset(*from, *adjustTo, tmpTo, otherTallBuilding, circleRadius+radius);
		}
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------

struct LinePassableStruct
{
	const Object *obj;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	Int radius;
	Bool centerInCell;
	Bool blocked;
	Bool allowPinched;
};

/*static*/ Int Pathfinder::linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const LinePassableStruct* d = (const LinePassableStruct*)userData;

	Bool isCrusher = d->obj ? d->obj->getCrusherLevel() > 0 : false;
	TCheckMovementInfo info;
	info.cell.x = to_x;
	info.cell.y = to_y;
	info.layer = to->getLayer();
	info.centerInCell = d->centerInCell;
	info.radius = d->radius;
	info.considerTransient = d->blocked;
	info.acceptableSurfaces = d->acceptableSurfaces;
	pfBump( PF_MC_LINEPASS );
	if (!pathfinder->checkForMovement(d->obj, info))
	{
		return 1;	// bail out
	}

	if (info.allyFixedCount || info.enemyFixed) 
	{
		return 1;	// bail out
	}

	if (!d->allowPinched && to->getPinched() &&
			!pathfinder->builderMayCrossPinch( to_x, to_y, to->getLayer() )) {
		return 1; // bail out.
	}

	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		if (to->getType() == PathfindCell::CELL_CLEAR) {
			return 0;
		}
	}

	if (pathfinder->validMovementPosition( isCrusher, d->acceptableSurfaces, to, from ) == false)
	{
		return 1;	// bail out
	}

	return 0;	// keep going
}

//-----------------------------------------------------------------------------

struct GroundPathPassableStruct
{
	Int		diameter;
	Bool	crusher;
};

/*static*/ Int Pathfinder::groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const GroundPathPassableStruct* d = (const GroundPathPassableStruct*)userData;

	Int curDiameter = pathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->diameter);
	if (curDiameter==d->diameter) return 0;	//  good to go.
	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		return 0;
	}

	return 1;	// failed.
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, 
																PathfindLayerEnum layer, const Coord3D& startWorld, 
																const Coord3D& endWorld, Bool blocked, 
																Bool allowPinched)
{
	LinePassableStruct info;
	//CRCDEBUG_LOG(("Pathfinder::isLinePassable(): %d %d %d \n", m_ignoreObstacleID, m_isMapReady, m_isTunneling));

	info.obj = obj;
	info.acceptableSurfaces = acceptableSurfaces;
	getRadiusAndCenter(obj, info.radius, info.centerInCell);
	info.blocked = blocked;
	info.allowPinched = allowPinched;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, layer, linePassableCallback, (void*)&info);
	return ret == 0;
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer, 
		const Coord3D& endWorld, Int pathDiameter)
{
	GroundPathPassableStruct info;

	info.diameter = pathDiameter;
	info.crusher = isCrusher;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, startLayer, groundPathPassableCallback, (void*)&info);
	return ret == 0;
}

/** 
 * Classify the cells under the bridge
 * If 'repaired' is true, bridge is repaired 
 * If 'repaired' is false, bridge has been damaged to be impassable 
 */
void Pathfinder::changeBridgeState( PathfindLayerEnum layer, Bool repaired)
{
	if (m_layers[layer].isUnused()) return;
	dropSuspendedSearch();		// the bridge's cells are reset, infos and all
	if (m_layers[layer].setDestroyed(!repaired)) {
		m_zoneManager.markZonesDirty( repaired );
		if (m_flowField)
			m_flowField->onBridgeStateChanged(layer, repaired, m_layers);
	}
}

void Pathfinder::getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center, Bool forGoal)
{
	enum {MAX_RADIUS = 2};
	/* A soldier's 7-unit body goes up to two cells below, so a squad stopped on a 2x2 goal each, 20
		 apart, twice what their bodies need.  A soldier last ordered in a group with no vehicle
		 (floodGroupGoals) reserves only the cell he stands in the middle of, and the squad settles a
		 cell apart.  What he moves with is unchanged: the search, its unit window, his position cells
		 and moveAllies still see the 2x2 body.  In a mixed group soldiers keep the 2x2: one-cell goals
		 there let tanks and soldiers stop half a cell into each other, and squad30's Crusaders came
		 in 20-30% later. */
	if (!obj || (forGoal && obj->isKindOf(KINDOF_INFANTRY) && obj->getAIUpdateInterface() &&
			obj->getAIUpdateInterface()->isCompactGoal()))
	{
		center = true;
		iRadius = 0;
		return;
	}
	Real diameter = 2*obj->getGeometryInfo().getBoundingCircleRadius();
	if (diameter>PATHFIND_CELL_SIZE_F && diameter<2.0f*PATHFIND_CELL_SIZE_F) {
		diameter = 2.0f*PATHFIND_CELL_SIZE_F;
	}
	iRadius = REAL_TO_INT_FLOOR(diameter/PATHFIND_CELL_SIZE_F+0.3f);
	center = false;	
	if (iRadius==0) iRadius++;
	if (iRadius&1) 
	{
		center = true;
	}
	iRadius /= 2;
	if (iRadius > MAX_RADIUS) 
	{
		iRadius = MAX_RADIUS;
		center = true;
	}
}

/** 
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer)
{
	PathProfile pfProfile( PF_GOAL );
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.



  if (!ai->isDoingGroundMovement()) // exception:sniped choppers are on ground  
  {

    Bool isUnmannedHelicopter = ( obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && obj->isDisabledByType( DISABLED_UNMANNED  ) ) ;
    if ( ! isUnmannedHelicopter )
    {
		  updateAircraftGoal(obj, newGoalPos);
		  return;
    }
	}

	PathfindLayerEnum originalLayer = obj->getDestinationLayer();

	//DEBUG_LOG(("Object Goal layer is %d\n", layer));
	Bool layerChanged = originalLayer != layer;

	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;
	} else {
		doLayer = true;
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true;
		}
	}

	ICoord2D goalCell = *ai->getPathfindGoalCell();

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell, TRUE);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	if (centerInCell) {
		newCell.x = REAL_TO_INT_FLOOR(newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newGoalPos->y/PATHFIND_CELL_SIZE_F);
	} else {
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newGoalPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (!layerChanged && newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}
	removeGoal(obj);

	obj->setDestinationLayer(layer);
	ai->setPathfindGoalCell(newCell);
	Int i,j;
	ICoord2D cellNdx;

	Bool warn = true;
	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			if (doLayer) {
				cell = getCell(layer, i, j);
				if (cell) {
					if (warn && cell->getGoalUnit()!=INVALID_ID && cell->getGoalUnit() != obj->getID()) {
						warn = false;
						// jba intense debug
						//DEBUG_LOG(, ("Units got stuck close to each other.  jba\n"));
					}	
					cellNdx.x = i;
					cellNdx.y = j;
					cell->setGoalUnit(obj->getID(), cellNdx);
				}
			}
			if (doGround) {
				cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					if (warn && cell->getGoalUnit()!=INVALID_ID && cell->getGoalUnit() != obj->getID()) {
						warn = false;
						// jba intense debug
						//DEBUG_LOG(, ("Units got stuck close to each other.  jba\n"));
					}
					cellNdx.x = i;
					cellNdx.y = j;
					cell->setGoalUnit(obj->getID(), cellNdx);
				}
			}
		}
	}

}

/** 
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateAircraftGoal( Object *obj, const Coord3D *newGoalPos)
{
	PathProfile pfProfile( PF_GOAL );
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	removeGoal(obj);
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	if (ai->isDoingGroundMovement()) {
		return;  // shouldn't really happen, but just in case.
	}

	// For now, we are only doing HOVER, and WINGS.
	if (!ai->isAircraftThatAdjustsDestination()) return;

	ICoord2D goalCell = *ai->getPathfindGoalCell();

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	if (centerInCell) {
		newCell.x = REAL_TO_INT_FLOOR(newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newGoalPos->y/PATHFIND_CELL_SIZE_F);
	} else {
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newGoalPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}

	ai->setPathfindGoalCell(newCell);
	Int i,j;
	ICoord2D cellNdx;

	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			cell = getCell(LAYER_GROUND, i, j);
			if (cell) {
				cellNdx.x = i;
				cellNdx.y = j;
				cell->setGoalAircraft(obj->getID(), cellNdx);
			}
		}
	}

}

/** 
 * Removes the goal cell for an ai unit.
 * Used for a unit that is going to be moving several times, like following a waypoint path, 
 * or intentionally collides with other units (like a car bomb). jba
 */
void Pathfinder::removeGoal( Object *obj)
{
	PathProfile pfProfile( PF_GOAL );
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D goalCell = *ai->getPathfindGoalCell();

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	/* the 2x2 a soldier's goal had before his last order, or the one cell after: one cell more each
		 way covers both, and only his own reservation is cleared */
	getRadiusAndCenter(obj, radius, centerInCell, TRUE);
	if (radius==0) {
		radius++;
	}
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	newCell.x = newCell.y = -1;
	if (newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}
	ICoord2D cellNdx;
	ai->setPathfindGoalCell(newCell);
	Int i,j;
	if (goalCell.x>=0 && goalCell.y>=0) {
		for (i=goalCell.x-radius; i<goalCell.x+numCellsAbove; i++) {
			for (j=goalCell.y-radius; j<goalCell.y+numCellsAbove; j++) {
				PathfindCell	*cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					if (cell->getGoalUnit()==obj->getID()) {
						cellNdx.x = i;
						cellNdx.y = j;
						cell->setGoalUnit(INVALID_ID, cellNdx);
					}
					if (cell->getGoalAircraft()==obj->getID()) {
						cellNdx.x = i;
						cellNdx.y = j;
						cell->setGoalAircraft(INVALID_ID, cellNdx);
					}
				}
				if (obj->getDestinationLayer()!=LAYER_GROUND) {
					cell = getCell( obj->getDestinationLayer(), i, j);
					if (cell) {
						if (cell->getGoalUnit()==obj->getID()) {
							cellNdx.x = i;
							cellNdx.y = j;
							cell->setGoalUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
}

/** 
 * Updates the position cell for an ai unit.
 */
void Pathfinder::updatePos( Object *obj, const Coord3D *newPos)
{
	PathProfile pfProfile( PF_POS );
	if (obj->isKindOf(KINDOF_IMMOBILE)) 
	{
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady) 
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) 
		return; // only consider ai objects.

	ICoord2D curCell = *ai->getCurPathfindCell();
	if (!ai->isDoingGroundMovement()) 
	{
		if (curCell.x>=0 && curCell.y>=0) 
		{
			removePos(obj);
		}
		return;
	}

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) 
		numCellsAbove++;
	if (centerInCell) 
	{
		newCell.x = REAL_TO_INT_FLOOR(newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newPos->y/PATHFIND_CELL_SIZE_F);
	} 
	else 
	{
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (newCell.x==curCell.x && newCell.y == curCell.y) 
	{
		return;
	}

	PathfindLayerEnum layer = obj->getLayer();
	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;	// just have to do ground
	} else {
		doLayer = true; // have to do the layer
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true; // In this case, have to both layer & ground, as they overlap here.
		}
	}

	ai->setCurPathfindCell(newCell);
	Int i,j;
	ICoord2D cellNdx;
	//DEBUG_LOG(("Updating unit pos at cell %d, %d\n", newCell.x, newCell.y));
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				// a cell it stays on is only written below: left and entered again, it gave up its info and took another
				const Bool staysOn = i>=newCell.x-radius && i<newCell.x+numCellsAbove
					&& j>=newCell.y-radius && j<newCell.y+numCellsAbove;
				PathfindCell	*cell = staysOn ? NULL : getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND && !(staysOn && doGround)) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			cellNdx.x = i;
			cellNdx.y = j;
			if (doLayer) {
				cell = getCell(layer, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
			if (doGround) {
				cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
		}
	}
}

/** 
 * Removes the position cell flags for an ai unit.
 */
void Pathfinder::removePos( Object *obj)
{
	PathProfile pfProfile( PF_POS );
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady) return;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D curCell = *ai->getCurPathfindCell();
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathfindLayerEnum layer = obj->getLayer();

	ICoord2D newCell;
	newCell.x = newCell.y = -1;
	ai->setCurPathfindCell(newCell);

	Int i,j;
	ICoord2D cellNdx;
	//DEBUG_LOG(("Updating unit pos at cell %d, %d\n", newCell.x, newCell.y));
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				PathfindCell	*cell = getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
}

/** 
 * Removes a mobile unit from the pathfind grid.
 */
void Pathfinder::removeUnitFromPathfindMap(  Object *obj )
{
	// Inside a load whose save holds the unit map (xfer, version 2), loadPostProcess puts every cell's
	// units back as saved, so taking a unit off here changes nothing on the map.  What it did change
	// was the unit's own idea of its cells: a passenger the container's post-process takes out of the
	// world again came back with both set to -1, where the game that was saved still had them.
	if (m_unitMapFromSave && TheGameState->isInLoadGame())
		return;
	removePos(obj);
	removeGoal(obj);
}

Bool Pathfinder::moveAllies(Object *obj, Path *path)
{
	PathProfile pfProfile( PF_MOVEAWAY );
								 
#ifdef DO_UNIT_TIMINGS
#pragma MESSAGE("*** WARNING *** DOING DO_UNIT_TIMINGS!!!!")
extern Bool g_UT_startTiming;
if (g_UT_startTiming) return false;
#endif
	if (!obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER)) {
		// Harvesters & dozers want a clear path.
		if (!path->getBlockedByAlly()) return FALSE; // Only move units if it is required.
	}
	LatchRestore<Int> recursiveDepth(m_moveAlliesDepth, m_moveAlliesDepth+1);	
	if (m_moveAlliesDepth > MOVE_ALLIES_MAX_DEPTH) return false;
	m_moveAlliesObjects[m_moveAlliesDepth - 1] = obj->getID();

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathNode *node;
	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId = obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}
	/* Collect first, move afterwards.  aiMoveAwayFromUnit can recurse into moveAllies and on into
		 a move that destroys this very path, and the walk used to carry on through the freed nodes
		 (upstream #3323): a crash, or a walk that reads whatever the allocator put there next, which
		 is not the same on two machines.  The allies are moved in the order the walk met them. */
	std::vector<ObjectID> alliesToMove;
	for( node = path->getLastNode(); node && node != path->getFirstNode(); node = node->getPrevious() )	{
		ICoord2D curCell;
		worldToCell(node->getPosition(), &curCell);
		Int i, j;
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				PathfindCell	*cell = getCell(node->getLayer(), i, j);
				if (cell) {
					if (cell->getPosUnit()==INVALID_ID) {
						continue;
					}
					if (cell->getPosUnit()==obj->getID()) { 
						continue;	// It's us.
					}
					if (cell->getPosUnit()==ignoreId) { 
						continue;	 // It's the one we are ignoring.
					}
					Object *otherObj = TheGameLogic->findObjectByID(cell->getPosUnit());
					if (obj->getRelationship(otherObj)!=ALLIES) {
						continue;  // Only move allies.
					}
					if (otherObj==NULL) continue;
					if (obj->isKindOf(KINDOF_INFANTRY) && otherObj->isKindOf(KINDOF_INFANTRY)) {
						continue;  // infantry can walk through other infantry, so just let them.
					}
					if (obj->isKindOf(KINDOF_INFANTRY) && !otherObj->isKindOf(KINDOF_INFANTRY)) {
						// If this is a general clear operation, don't let infantry push vehicles.
						if (!path->getBlockedByAlly()) continue;
					}
					if (std::find(alliesToMove.begin(), alliesToMove.end(), otherObj->getID()) == alliesToMove.end()) {
						alliesToMove.push_back(otherObj->getID());
					}
				}
			}
		}
	}
	for (std::vector<ObjectID>::const_iterator it = alliesToMove.begin(); it != alliesToMove.end(); ++it) {
		Object *otherObj = TheGameLogic->findObjectByID(*it);
		if( otherObj && otherObj->getAI() && !otherObj->getAI()->isMoving() && !otherObj->isAIHaltedByDisable() )
		{
			if( otherObj->getAI()->isAttacking() )
			{
				continue; // Don't move units that are attacking. [8/14/2003]
			}

			//Kris: Patch 1.01 November 3, 2003
			//Black Lotus exploit fix -- moving while hacking.
			if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() )
			{
				continue; // Packing or unpacking objects for example
			}

			/* Upstream #3332: a unit whose own moveAllies call is still running further out is walking
				 the path this order would destroy, and its caller in AIUpdate goes on using that path. */
			Bool isOuterCaller = false;
			for (Int k = 0; k < m_moveAlliesDepth - 1; ++k) {
				if (m_moveAlliesObjects[k] == *it) {
					isOuterCaller = true;
					break;
				}
			}
			if (isOuterCaller) {
				continue;
			}

			//DEBUG_LOG(("Moving ally\n"));
			otherObj->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
		}
	}
	return true;
}


//-----------------------------------------------------------------------------
/** In a packed battle everybody asks everybody to step aside: up to 385 searches in one tick, 28 ms of it.
	* So they share the cells of one more frame's queue, counted on from the queue's own. */
Bool Pathfinder::hasStepAsideBudget( void ) const
{
	return m_cumulativeCellsAllocated < m_queueCellBudget + PATHFIND_CELLS_PER_FRAME;
}

/**
 * Moves an allied unit out of the path of another unit.
 * Uses A* algorithm.
 */
Path *Pathfinder::getMoveAwayFromPath(Object* obj, Object *otherObj,
											Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2)
{
	PathProfile pfProfile( PF_MOVEAWAY );
	settleSuspendedSearch();
	beginFlowSearch(NULL);
	if (m_isMapReady == false) return NULL; // Should always be ok.
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Bool otherCenter;
	Int otherRadius;
	getRadiusAndCenter(otherObj, otherRadius, otherCenter);

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	m_zoneManager.setAllPassable();

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);

	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!centerInCell) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() ); 
	if (parentCell == NULL)
		return NULL;
	if (!obj->getAIUpdateInterface()) {
		return NULL; // shouldn't happen, but can't move it without an ai.
	}
	const LocomotorSet& locomotorSet = obj->getAIUpdateInterface()->getLocomotorSet();

	m_isTunneling = false;
	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}
	
	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = false;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	if (!parentCell->allocateInfo(startCellNdx)) {
		return NULL;
	}
	parentCell->startPathfind(NULL);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Real boxHalfWidth = radius*PATHFIND_CELL_SIZE_F - (PATHFIND_CELL_SIZE_F/4.0f);
	if (centerInCell) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;
	boxHalfWidth += otherRadius*PATHFIND_CELL_SIZE_F;
	if (otherCenter) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;

	/* A step aside is wanted near at hand or not at all. EA's search had no limit, and in a packed
		 crowd the nearest cell off the other unit's route can be a long way out: on gxcompare's tank
		 fight 27% of these searches took over 400 cells, most of the searches' time, and one in six
		 sent the unit more than 24 cells away for ten seconds, where it asked others to move in turn.
		 Past the limit the search fails as if walled in, and the unit stays put; the one that asked
		 has the rest of its rescue ladder. 400 is the count adjustToLandingDestination tries. */
	enum { MOVE_AWAY_MAX_CELLS = 400 };
	Int cellsExpanded = 0;
	while( m_openList != NULL && cellsExpanded++ < MOVE_AWAY_MAX_CELLS )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		Region2D bounds;
		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());
		bounds.lo.x = cellCenter.x-boxHalfWidth;
		bounds.lo.y = cellCenter.y-boxHalfWidth;
		bounds.hi.x = cellCenter.x+boxHalfWidth;
		bounds.hi.y = cellCenter.y+boxHalfWidth;
		PathNode *node;
		Bool overlap = false;
		if (obj) {
			if (bounds.lo.x<obj->getPosition()->x && bounds.hi.x>obj->getPosition()->x &&
				bounds.lo.y<obj->getPosition()->y && bounds.hi.y>obj->getPosition()->y)	{
					//overlap = true;
				}
		}
		for( node = pathToAvoid->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
			Coord2D start, end;
			start.x = node->getPosition()->x;
			start.y = node->getPosition()->y;
			end.x = node->getNextOptimized()->getPosition()->x;
			end.y = node->getNextOptimized()->getPosition()->y;
			if (LineInRegion(&start, &end, &bounds)) {
				overlap = true;
				break;
			}
		}
		if (otherObj) {
			if (bounds.lo.x<otherObj->getPosition()->x && bounds.hi.x>otherObj->getPosition()->x &&
				bounds.lo.y<otherObj->getPosition()->y && bounds.hi.y>otherObj->getPosition()->y)	{
					//overlap = true;
				}
		}
		if (!overlap && pathToAvoid2) {
			for( node = pathToAvoid2->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
				Coord2D start, end;
				start.x = node->getPosition()->x;
				start.y = node->getPosition()->y;
				end.x = node->getNextOptimized()->getPosition()->x;
				end.y = node->getNextOptimized()->getPosition()->y;
				if (LineInRegion(&start, &end, &bounds)) {
					overlap = true;
					break;
				}
			}
		}
		if (!overlap) {
			if (startCellNdx.x == parentCell->getXIndex() && startCellNdx.y == parentCell->getYIndex()) {
				// we didn't move. Always move at least 1 cell. jba.
				overlap = true;
			}
		}
		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		if (!overlap && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), 
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			if (false && TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *newPath = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			return newPath;
		}
		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		examineNeighboringCells(parentCell, NULL, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj);

	}

#if defined _DEBUG || defined _INTERNAL
	debugShowSearch(true);
	DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
	DEBUG_LOG(("getMoveAwayFromPath pathfind failed  -- "));
	DEBUG_LOG(("Unit '%s', time %f\n", obj->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	return NULL;
}



/** Patch to the exiting path from the current position, either because we became blocked, 
  or because we had to move off the path to avoid other units. */
Path *Pathfinder::patchPath( const Object *obj, const LocomotorSet& locomotorSet, 
		Path *originalPath, Bool blocked )
{
	PathProfile pfProfile( PF_PATCH );
	settleSuspendedSearch();
	beginFlowSearch(obj);
	//CRCDEBUG_LOG(("Pathfinder::patchPath()\n"));
#if defined _DEBUG || defined _INTERNAL
	Int startTimeMS = Clock_Milliseconds_Coarse();
#endif
	if (originalPath==NULL) return NULL;
	if (obj && originalPath->getLastNode()) {
		Path *flowPatch = createFlowFieldPath(
			obj,
			locomotorSet,
			obj->getPosition(),
			originalPath->getLastNode()->getPosition(),
			TRUE,
			NULL
		);
		if (flowPatch != NULL) {
			return flowPatch;
		}
	}
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	m_zoneManager.setAllPassable();

	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));

	enum {CELL_LIMIT = 2000}; // max cells to examine.
	Int cellCount = 0;
		 
	Coord3D currentPosition = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!centerInCell) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	//worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &currentPosition); 
	if (parentCell == NULL)
		return NULL;
	if (!obj->getAIUpdateInterface()) {
		return NULL; // shouldn't happen, but can't move it without an ai.
	}

	m_isTunneling = false;
	
	if (!parentCell->allocateInfo(startCellNdx)) {
		return NULL;
	}
	parentCell->startPathfind( NULL);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

#if defined _DEBUG || defined _INTERNAL
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	if (TheGlobalData->m_debugAI) 
	{
		RGBColor color;
		color.setFromInt(0);
		addIcon(NULL, 0,0,color);
	}
#endif

	PathNode *startNode;
	Coord3D goalPos = *originalPath->getLastNode()->getPosition();
	Real goalDeltaSqr = sqr(goalPos.x-currentPosition.x) + sqr(goalPos.y - currentPosition.y);
	for( startNode = originalPath->getLastNode(); startNode != originalPath->getFirstNode(); startNode = startNode->getPrevious() )	{
		ICoord2D cellCoord;
		worldToCell(startNode->getPosition(), &cellCoord);
		TCheckMovementInfo info;
		info.cell = cellCoord;
		info.layer = startNode->getLayer();
		info.centerInCell = centerInCell;
		info.radius = radius;
		info.considerTransient = blocked;
		info.acceptableSurfaces = locomotorSet.getValidSurfaces();
#if defined _DEBUG || defined _INTERNAL
		if (TheGlobalData->m_debugAI) {
			RGBColor color;
			color.setFromInt(0);
			color.green = 1;
			addIcon(startNode->getPosition(), PATHFIND_CELL_SIZE_F*0.5f, 100, color);
		}
#endif
		Int dx = cellCoord.x-startCellNdx.x;
		Int dy = cellCoord.y-startCellNdx.y;
		if (dx<-2 || dx>2) info.considerTransient = false;
		if (dy<-2 || dy>2) info.considerTransient = false;
		if (!checkForMovement(obj, info)) {
			break;
		}
		if (info.allyFixedCount || info.enemyFixed) {
			break;	// Don't patch through cells that are occupied.
		}	
		Real curSqr = sqr(startNode->getPosition()->x-currentPosition.x) + sqr(startNode->getPosition()->y - currentPosition.y);
		if (curSqr < goalDeltaSqr) {
			goalPos = *startNode->getPosition();
			goalDeltaSqr = curSqr;
		}

	}	
	if (startNode == originalPath->getLastNode()) {
		parentCell->releaseInfo();
		return NULL; // no open nodes.
	}
	PathfindCell *candidateGoal;
	candidateGoal = getCell(LAYER_GROUND, &goalPos); // just using for cost estimates.
	ICoord2D goalCellNdx;
	worldToCell(&goalPos, &goalCellNdx);
	if (!candidateGoal->allocateInfo(goalCellNdx)) {
		parentCell->releaseInfo();
		return NULL;
	}

	while( m_openList != NULL )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());
		PathNode *matchNode;
		Bool found = false;
		for( matchNode = originalPath->getLastNode(); matchNode != startNode; matchNode = matchNode->getPrevious() )	{
			if (cellCenter.x == matchNode->getPosition()->x && cellCenter.y == matchNode->getPosition()->y)	{
				found = true;
				break;
			}
		}
		if (found ) {
			// success - found a path to the goal
			if ( TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *path = newInstance(Path);
			PathNode *node;
			for( node = originalPath->getLastNode(); node != matchNode; node = node->getPrevious() )	{	
				path->prependNode(node->getPosition(), node->getLayer());
			}
			prependCells(path, obj->getPosition(), parentCell, centerInCell);

			// cleanup the path by checking line of sight
			path->optimize(obj, locomotorSet.getValidSurfaces(), blocked);
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			candidateGoal->releaseInfo();

			return path;
		}	
		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		if (cellCount < CELL_LIMIT) {
			// Check to see if we can change layers in this cell.
			checkChangeLayers(parentCell); 
			cellCount += examineNeighboringCells(parentCell, NULL, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj);
		}
	}

#if defined _DEBUG || defined _INTERNAL
	DEBUG_LOG(("%d ", TheGameLogic->getFrame()));
	DEBUG_LOG(("patchPath Pathfind failed  -- "));
	DEBUG_LOG(("Unit '%s', time %f\n", obj->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
	if (TheGlobalData->m_debugAI) {
		debugShowSearch(true);
	}
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	candidateGoal->releaseInfo();
	return NULL;
}


void Pathfinder::AttackSearch::run( Pathfinder *searched )
{
	pathfinder = searched;
	const Object *obj = request.attacker;
	const Player *player = obj->getControllingPlayer();
	isCrusher = obj->getCrusherLevel() > 0;
	isHuman = !player || player->getPlayerType() != PLAYER_COMPUTER;		// computer gets to cheat.
	canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
	needsClearView = !request.victim || !request.victim->isSignificantlyAboveTerrain();
	pathfinder->getRadiusAndCenter( obj, radius, isCenteredInCell );
	startPos = *obj->getPosition();
	attackDistance = request.weapon->getAttackDistance( obj, request.victim, &request.victimPos );
	attackDistance += 3*PATHFIND_CELL_SIZE;

	nodeCount = 0;
	openCount = 0;
	cellCount = 0;
	expansions = 0;
	movementChecks = 0;
	goalNode = NO_NODE;
	if (++runNumber == 0) {
		memset( window, 0, sizeof( window ) );
		runNumber = 1;
	}

	isStraight = findStraightStep();
	if (!isStraight) {
		addStart();
		searchCells();
	}
}

/// A unit served meanwhile took the spot found: on from there, as if it had been taken when the search came by.
void Pathfinder::AttackSearch::lookFurther( void )
{
	goalNode = NO_NODE;
	expansions = 0;
	movementChecks = 0;
	if (isStraight) {
		isStraight = FALSE;
		addStart();
	}
	searchCells();
}

/// Quick check:  See if moving couple of cells towards the victim will work.
Bool Pathfinder::AttackSearch::findStraightStep( void )
{
	const Int HALF_CELL_STEPS = 9;
	const Object *obj = request.attacker;
	const PathfindLayerEnum layer = obj->getLayer();
	const Coord3D target = request.victim ? *request.victim->getPosition() : request.victimPos;
	Coord3D delta;
	delta.set( target.x - startPos.x, target.y - startPos.y, 0 );
	delta.normalize();
	delta.x *= PATHFIND_CELL_SIZE_F;
	delta.y *= PATHFIND_CELL_SIZE_F;
	for (Int i = 1; i <= HALF_CELL_STEPS; ++i) {
		straightGoal = startPos;
		straightGoal.x += delta.x*i*0.5f;
		straightGoal.y += delta.y*i*0.5f;
		// the range from here depends on the height here (isGoalPosWithinAttackRange)
		straightGoal.z = TheTerrainLogic->getLayerHeight( straightGoal.x, straightGoal.y, layer );

		ICoord2D at;
		pathfinder->worldToCell( &straightGoal, &at );
		if (!isCellPassable( isCrusher, request.locomotorSet->getValidSurfaces(), pathfinder->getCell( layer, at.x, at.y ), request.ignoredObstacle ) ||
				!pathfinder->checkDestination( obj, at.x, at.y, layer, radius, isCenteredInCell ))
			return FALSE;
		if (request.weapon->isGoalPosWithinAttackRange( obj, &straightGoal, request.victim, &request.victimPos ) &&
				!pathfinder->isAttackViewBlockedByObstacle( obj, straightGoal, request.victim, request.victimPos ))
			return TRUE;
	}
	return FALSE;
}

void Pathfinder::AttackSearch::addStart( void )
{
	// since worldtocell truncates, add.
	if (isCenteredInCell) {
		startPos.x += PATHFIND_CELL_SIZE_F/2.0f;
		startPos.y += PATHFIND_CELL_SIZE_F/2.0f;
	}
	ICoord2D startCell;
	pathfinder->worldToCell( &startPos, &startCell );
	pathfinder->worldToCell( request.victim ? request.victim->getPosition() : &request.victimPos, &victimCell );
	PathfindCell *start = pathfinder->getCell( request.attacker->getLayer(), startCell.x, startCell.y );
	if (start && pathfinder->getCell( LAYER_GROUND, victimCell.x, victimCell.y ))
		addNode( start, startCell, NO_NODE, 0, 0, FALSE );
}

void Pathfinder::AttackSearch::searchCells( void )
{
	while (openCount > 0) {
		const UnsignedInt cheapest = open[ 0 ];
		const Int nodeIndex = cheapest & 0xFFFF;
		// Never the cell it stands in: could it shoot from there it would not be looking.  Usually the cell is
		// good for an attack, but a point near its center isn't, and that is where the attacker is standing.
		if (nodeIndex != 0 && canShootFrom( nodes[ nodeIndex ] )) {
			goalNode = nodeIndex;		// still on the heap, for lookFurther to come by again
			return;
		}
		std::pop_heap( open, open + openCount, std::greater<UnsignedInt>() );
		--openCount;
		if (cellCount < CELL_LIMIT) {
			addConnectedLayer( nodeIndex, cheapest >> 16 );
			addNeighbors( nodeIndex );
		}
	}
}

Bool Pathfinder::AttackSearch::canShootFrom( const Node &node ) const
{
	const Object *obj = request.attacker;
	const PathfindLayerEnum layer = node.cell->getLayer();
	Coord3D goal;
	pathfinder->adjustCoordToCell( node.at.x, node.at.y, isCenteredInCell, goal, layer );
	// If through some unfortunate rounding, we end up moving near ourselves, don't want it.
	if (sqr( goal.x - startPos.x ) + sqr( goal.y - startPos.y ) < sqr( PATHFIND_CELL_SIZE_F*0.5f ))
		return FALSE;
	return request.weapon->isGoalPosWithinAttackRange( obj, &goal, request.victim, &request.victimPos ) &&
		pathfinder->checkDestination( obj, node.at.x, node.at.y, layer, radius, isCenteredInCell ) &&
		!(needsClearView && pathfinder->isAttackViewBlockedByObstacle( obj, goal, request.victim, request.victimPos ));
}

Bool Pathfinder::AttackSearch::stillStands( void ) const
{
	if (!hasRoute())
		return TRUE;
	const Object *obj = request.attacker;
	if (isStraight) {
		ICoord2D at;
		pathfinder->worldToCell( &straightGoal, &at );
		return pathfinder->checkDestination( obj, at.x, at.y, obj->getLayer(), radius, isCenteredInCell );
	}
	const Node &goal = nodes[ goalNode ];
	return pathfinder->checkDestination( obj, goal.at.x, goal.at.y, goal.cell->getLayer(), radius, isCenteredInCell );
}

/// where cell's node is named, or the free place for a new one
Int Pathfinder::AttackSearch::slotOf( const PathfindCell *cell, Int x, Int y ) const
{
	Int slot = ((y & WINDOW_MASK) << WINDOW_BITS) | (x & WINDOW_MASK);
	while (window[ slot ].run == runNumber && nodes[ window[ slot ].node ].cell != cell)
		slot = (slot + WINDOW_STEP) & (WINDOW_SLOTS - 1);
	return slot;
}

void Pathfinder::AttackSearch::addNode( PathfindCell *cell, const ICoord2D &at, Int parent, UnsignedInt costSoFar, UnsignedInt totalCost, Bool isBlockedByAlly )
{
	DEBUG_ASSERTCRASH( nodeCount < NODE_CAPACITY, ("An attack search took more cells than its limit allows") );
	Node &node = nodes[ nodeCount ];
	node.cell = cell;
	node.at = at;
	node.parent = (UnsignedShort)parent;
	node.costSoFar = PathfindCell::clampCost( costSoFar );
	node.isBlockedByAlly = isBlockedByAlly;
	WindowSlot &slot = window[ slotOf( cell, at.x, at.y ) ];
	slot.run = runNumber;
	slot.node = (UnsignedShort)nodeCount;
	open[ openCount++ ] = ((UnsignedInt)PathfindCell::clampCost( totalCost ) << 16) | nodeCount;
	std::push_heap( open, open + openCount, std::greater<UnsignedInt>() );
	++nodeCount;
}

/// checkChangeLayers for this search: the cell above or below a bridge's end costs what this one does
void Pathfinder::AttackSearch::addConnectedLayer( Int nodeIndex, UnsignedInt totalCost )
{
	const Node &node = nodes[ nodeIndex ];
	if (node.cell->getConnectLayer() == LAYER_INVALID)
		return;
	PathfindCell *connected = pathfinder->getCell( node.cell->getConnectLayer(), node.at.x, node.at.y );
	if (connected && window[ slotOf( connected, node.at.x, node.at.y ) ].run != runNumber)
		addNode( connected, node.at, nodeIndex, node.costSoFar, totalCost, FALSE );
}

/// one step onto `to`, and the turn into it; costSoFar with no hull and no roads behind it
UnsignedInt Pathfinder::AttackSearch::stepCost( const Node &from, const PathfindCell *to, const ICoord2D &step ) const
{
	enum { TURN_45_COST = 4, TURN_90_COST = 8, TURN_135_COST = 16 };
	UnsignedInt cost = (step.x != 0 && step.y != 0) ? COST_DIAGONAL : COST_ORTHOGONAL;
	if (to->getPinched())
		cost += COST_DIAGONAL;
	if (from.parent == NO_NODE)
		return cost;
	ICoord2D last;
	last.x = from.at.x - nodes[ from.parent ].at.x;
	last.y = from.at.y - nodes[ from.parent ].at.y;
	if (last.x == step.x && last.y == step.y)
		return cost;
	const Int dot = last.x*step.x + last.y*step.y;
	return cost + (dot > 0 ? TURN_45_COST : dot == 0 ? TURN_90_COST : TURN_135_COST);
}

/// examineNeighboringCells for this search
void Pathfinder::AttackSearch::addNeighbors( Int nodeIndex )
{
	static const ICoord2D NEIGHBOR_STEPS[ NEIGHBOR_COUNT ] =
	{
		{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 },
		{ 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 }
	};
	enum { FIRST_DIAGONAL = 4, CROWD_REACH = 10 };
	++expansions;
	const Object *obj = request.attacker;
	const LocomotorSurfaceTypeMask surfaces = request.locomotorSet->getValidSurfaces();
	const Node &from = nodes[ nodeIndex ];
	const PathfindLayerEnum layer = from.cell->getLayer();
	const IRegion2D &bounds = pathfinder->m_logicalExtent;
	const Bool isDozer = obj->isKindOf( KINDOF_DOZER );
	const auto groundHeight = []( const ICoord2D &at )
	{
		return TheTerrainLogic->getGroundHeight( at.x * PATHFIND_CELL_SIZE_F, at.y * PATHFIND_CELL_SIZE_F );
	};
	Bool isOpen[ NEIGHBOR_COUNT ] = { FALSE };

	for (Int i = 0; i < NEIGHBOR_COUNT; ++i) {
		// a diagonal needs one of its two orthogonal sides open
		if (i >= FIRST_DIAGONAL && !isOpen[ i - FIRST_DIAGONAL ] && !isOpen[ (i - FIRST_DIAGONAL + 1) % FIRST_DIAGONAL ])
			continue;
		const ICoord2D &step = NEIGHBOR_STEPS[ i ];
		ICoord2D at;
		at.x = from.at.x + step.x;
		at.y = from.at.y + step.y;
		// (computer can move off logical map)
		if (isHuman && (at.x < bounds.lo.x || at.y < bounds.lo.y || at.x > bounds.hi.x || at.y > bounds.hi.y))
			continue;
		PathfindCell *cell = pathfinder->getCell( layer, at.x, at.y );
		if (cell == NULL || window[ slotOf( cell, at.x, at.y ) ].run == runNumber)
			continue;
		if (request.locomotorSet->isDownhillOnly() && groundHeight( from.at ) < groundHeight( at ))
			continue;

		if (isCellPassable( isCrusher, surfaces, cell, request.ignoredObstacle )) {
			isOpen[ i ] = TRUE;
		} else {
			// a dozer goes through what is not the enemy's, but opens no corner by it
			const Object *obstacle = isDozer && cell->getType() == PathfindCell::CELL_OBSTACLE ?
				TheGameLogic->findObjectByID( cell->getObstacleID() ) : NULL;
			if (obstacle == NULL || obj->getRelationship( obstacle ) == ENEMIES)
				continue;
		}

		TCheckMovementInfo info;
		info.cell = at;
		info.layer = layer;
		info.centerInCell = isCenteredInCell;
		info.radius = radius;
		info.considerTransient = FALSE;
		info.acceptableSurfaces = surfaces;
		++movementChecks;
		if (!pathfinder->findMovementBlockers( obj, info ) || info.enemyFixed)
			continue;
		++cellCount;

		UnsignedInt cost = from.costSoFar + stepCost( from, cell, step );
		if (info.allyMoving && IABS( at.x - nodes[ 0 ].at.x ) < CROWD_REACH && IABS( at.y - nodes[ 0 ].at.y ) < CROWD_REACH)
			cost += 3*COST_DIAGONAL;
		if (cell->getPinched())
			cost += COST_ORTHOGONAL;
		else if (cell->getType() == PathfindCell::CELL_CLIFF && fabs( groundHeight( from.at ) - groundHeight( at ) ) < PATHFIND_CELL_SIZE_F)
			cost += 7*COST_DIAGONAL;
		if (info.allyFixedCount > 0)
			cost += 3*COST_DIAGONAL;
		if (info.allyGoal)		// Infantry can pass through infantry.
			cost += obj->isKindOf( KINDOF_VEHICLE ) ? 3*COST_ORTHOGONAL : COST_ORTHOGONAL;
		if (cell->getType() == PathfindCell::CELL_OBSTACLE)
			cost += 100*COST_ORTHOGONAL;

		const Int dx = at.x - victimCell.x;
		const Int dy = at.y - victimCell.y;
		Int costRemaining = COST_ORTHOGONAL*sqrt( dx*dx + dy*dy );
		costRemaining = std::max( 0, costRemaining - attackDistance/2 );
		addNode( cell, at, nodeIndex, cost, PathfindCell::clampCost( cost ) + costRemaining,
						 info.allyFixedCount > 0 && !canPathThroughUnits );
	}
}

/// One search of the batch, on the job pool.
void Pathfinder::attackSearchJob( Int index, void *pathfinder )
{
	Thing::CachePeek cachePeek;
	Pathfinder *searched = static_cast<Pathfinder *>( pathfinder );
	searched->m_attackSearches[ index ].run( searched );
}

void Pathfinder::noteAttackSearches( const AttackSearch *searches, Int count )
{
	for (Int i = 0; i < count; ++i) {
		thePFCalls[ PF_EXPAND ] += searches[ i ].expansions;
		thePFCalls[ PF_MC_EXPAND ] += searches[ i ].movementChecks;
		thePFCalls[ PF_MOVECHECK ] += searches[ i ].movementChecks;
	}
	thePFAttackSearches += count;
}

void Pathfinder::runAttackSearches( const AttackPathRequest &first )
{
	/* As many as the job pool finishes about as fast as the longest of them, and never read from the
		 worker count: which searches share a batch decides which spots they see taken, on every machine
		 alike. */
	const Int BATCH = 32;
	if (m_attackSearches.empty())
		m_attackSearches.resize( BATCH );
	m_attackSearches[ 0 ].request = first;
	m_attackSearchCount = 1;
	Int left = m_queueRequestsLeft;
	for (const PathRequestRing *ring : { &m_humanQueue, &m_computerQueue }) {
		for (Int slot = ring->head; slot != ring->tail && left > 0 && m_attackSearchCount < BATCH; slot = (slot + 1) % PATHFIND_QUEUE_LEN) {
			const Object *obj = TheGameLogic->findObjectByID( ring->ids[ slot ] );
			const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : NULL;
			if (ai == NULL)
				continue;
			--left;
			if (ai->describeAttackPath( m_attackSearches[ m_attackSearchCount ].request ))
				++m_attackSearchCount;
		}
	}
	for (Int i = 0; i < m_attackSearchCount; ++i)
		m_attackSearches[ i ].owner = m_attackSearches[ i ].request.attacker->getID();
	m_attackSearchesUnserved = m_attackSearchCount;
	JobSystem::parallel_for( m_attackSearchCount, 1, attackSearchJob, this );
	noteAttackSearches( &m_attackSearches[ 0 ], m_attackSearchCount );
}

Pathfinder::AttackSearch &Pathfinder::attackSearchFor( const AttackPathRequest &request )
{
	for (Int i = 0; i < m_attackSearchCount; ++i) {
		AttackSearch &search = m_attackSearches[ i ];
		if (search.owner != request.attacker->getID())
			continue;
		if (!search.request.isSameAs( request )) {
			search.request = request;
			search.run( this );
			noteAttackSearches( &search, 1 );
		} else if (!search.stillStands()) {
			search.lookFurther();
			noteAttackSearches( &search, 1 );
			++thePFAttackRepeats;
		}
		return search;
	}
	runAttackSearches( request );
	return m_attackSearches[ 0 ];
}

/** Find a short, valid path to a location that obj can attack victim from.  */
Path *Pathfinder::findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )
{
	PathProfile pfProfile( PF_ATTACK );
	settleSuspendedSearch();		// the route found is laid on the map's cells, which that one holds
	if (!m_isMapReady || !obj->getAIUpdateInterface())
		return NULL;
	AttackPathRequest request;
	request.attacker = obj;
	request.locomotorSet = &locomotorSet;
	request.victim = victim;
	request.victimPos = *victimPos;
	request.weapon = weapon;
	request.ignoredObstacle = m_ignoreObstacleID;
	const AttackSearch &search = attackSearchFor( request );
	m_cumulativeCellsAllocated += search.nodeCount;
	if (!search.hasRoute()) {
#ifdef DUMP_PERF_STATS
		TheGameLogic->incrementOverallFailedPathfinds();
#endif
		return NULL;
	}
	return buildAttackPath( search );
}

/** The path a search found: its cells get the infos and parents buildActualPath walks for as long as that takes. */
Path *Pathfinder::buildAttackPath( const AttackSearch &search )
{
	const Object *obj = search.request.attacker;
	if (search.isStraight) {
		Path *path = newInstance(Path);
		path->prependNode( &search.straightGoal, obj->getLayer() );
		path->prependNode( obj->getPosition(), obj->getLayer() );
		path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
			setDebugPath(path);
		return path;
	}

	Bool isLaid = TRUE;
	PathfindCell *child = NULL;
	for (Int i = search.goalNode; i != AttackSearch::NO_NODE && isLaid; i = search.nodes[ i ].parent) {
		const AttackSearch::Node &node = search.nodes[ i ];
		isLaid = node.cell->allocateInfo( node.at );
		if (isLaid) {
			node.cell->clearParentCell();
			node.cell->setBlockedByAlly( node.isBlockedByAlly );
			if (child)
				child->setParentCell( node.cell );
			child = node.cell;
		}
	}
	Path *path = NULL;
	if (isLaid) {
		Int radius;
		Bool centerInCell;
		getRadiusAndCenter( obj, radius, centerInCell );
		const LocomotorSurfaceTypeMask surfaces = search.request.locomotorSet->getValidSurfaces();
		PathfindCell *goalCell = search.nodes[ search.goalNode ].cell;
		if (obj->isKindOf(KINDOF_VEHICLE))
			goalCell = stripBlockedCells( obj, surfaces, goalCell, radius, centerInCell );
		path = buildActualPath( obj, surfaces, obj->getPosition(), goalCell, centerInCell, false );
	}
	for (Int i = search.goalNode; i != AttackSearch::NO_NODE; i = search.nodes[ i ].parent)
		search.nodes[ i ].cell->releaseInfo();
	return path;
}

/** Strip backwards: a vehicle's route to its firing spot ends before the last cells other units block, if
	* any do within twelve of it. */
PathfindCell *Pathfinder::stripBlockedCells( const Object *obj, LocomotorSurfaceTypeMask surfaces, PathfindCell *goalCell, Int radius, Bool centerInCell )
{
	PathfindCell *lastBlocked = NULL;
	Bool useLargeRadius = false;
	Int cellLimit = 12; // Magic number, yes I know - jba.   It is about 4 * size of an average vehicle width (3 cells) [8/15/2003]
	for (PathfindCell *cur = goalCell; cur && cellLimit > 0; cur = cur->getParentCell(), --cellLimit) {
		TCheckMovementInfo info;
		info.cell.x = cur->getXIndex();
		info.cell.y = cur->getYIndex();
		info.layer = cur->getLayer();
		info.centerInCell = useLargeRadius ? centerInCell : TRUE;
		info.radius = useLargeRadius ? radius : 0;
		info.considerTransient = false;
		info.acceptableSurfaces = surfaces;
		const Object *unit = TheGameLogic->findObjectByID( cur->getPosUnit() );
		// If the unit present is idle, it doesn't block allies. [8/18/2003]
		const Bool unitIdle = unit && unit->getAI() && unit->getAI()->isIdle();
		const Bool canMove = checkForMovement(obj, info);
		useLargeRadius = !canMove || info.enemyFixed || (!unitIdle && (info.allyFixedCount || info.allyGoal));
		if (useLargeRadius)
			lastBlocked = cur;
	}
	if (lastBlocked == NULL)
		return goalCell;
	return lastBlocked->getParentCell() ? lastBlocked->getParentCell() : lastBlocked;
}

/** Find a short, valid path to a location that is safe from the repulsors.  */
Path *Pathfinder::findSafePath( const Object *obj, const LocomotorSet& locomotorSet, 
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius) 
{
	PathProfile pfProfile( PF_SAFE );
	settleSuspendedSearch();
	beginFlowSearch(NULL);		// running away prices danger, not traffic
	//CRCDEBUG_LOG(("Pathfinder::findSafePath()\n"));
	if (m_isMapReady == false) return NULL; // Should always be ok.
#if defined _DEBUG || defined _INTERNAL
//	Int startTimeMS = ::GetTickCount();
#endif

	const Int MAX_CELLS = 2000; // this is a rather expensive operation, so limit the search.

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Real repulsorDistSqr = repulsorRadius*repulsorRadius;
	Int cellCount = 0;
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	DEBUG_ASSERTCRASH(m_openList==NULL && m_closedList == NULL, ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	m_zoneManager.setAllPassable();
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() ); 
	if (parentCell == NULL)
		return NULL;
	if (!obj->getAIUpdateInterface()) {
		return NULL; // shouldn't happen, but can't move it without an ai.
	}
	if (!parentCell->allocateInfo(startCellNdx)) {
		return NULL;
	}
	parentCell->startPathfind( NULL);

	// initialize "open" list to contain start cell
	m_openList = parentCell;
	PathfindCell::setOpenListSeed( parentCell );

	// "closed" list is initially empty
	m_closedList = NULL;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Real farthestDistanceSqr = 0;

	while( m_openList != NULL )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList;
		m_openList = parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());

		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		Real dx = cellCenter.x-repulsorPos1->x;
		Real dy = cellCenter.y-repulsorPos1->y;
		Bool ok = false;
		Real distSqr = dx*dx+dy*dy;
		dx = cellCenter.x-repulsorPos2->x;
		dy = cellCenter.y-repulsorPos2->y;
		Real distSqr2 = dx*dx+dy*dy;
		if (distSqr2<distSqr) {
			distSqr = distSqr2;
		}
		if (distSqr>repulsorDistSqr) {
			ok = true;
		}
		if (m_openList == NULL && cellCount>0) {
			ok = true; // exhausted the search space, just take the last cell.
		}
		if (distSqr > farthestDistanceSqr) {
			farthestDistanceSqr = distSqr;
			if (cellCount > MAX_CELLS) {
#ifdef INTENSE_DEBUG
				DEBUG_LOG(("Took intermediate path, dist %f, goal dist %f\n", sqrt(farthestDistanceSqr), repulsorRadius));
#endif
				ok = true; // Already a big search, just take this one.
			}
		}
		if ( ok && 
			checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), 
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList; cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>2000) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x\n", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s\n",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big Safe path", false);
			}
#endif
			if (show)
				debugShowSearch(true);
#if defined _DEBUG || defined _INTERNAL
			//DEBUG_LOG(("Attack path took %d cells, %f sec\n", cellCount, (::GetTickCount()-startTimeMS)/1000.0f));
#endif
			// construct and return path
			Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			return path;
		}	

		// put parent cell onto closed list - its evaluation is finished
		m_closedList = parentCell->putOnClosedList( m_closedList );

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		cellCount += examineNeighboringCells(parentCell, NULL, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj);

	}

#ifdef INTENSE_DEBUG
	DEBUG_LOG(("obj %s %x count %d\n", obj->getTemplate()->getName().str(), obj, cellCount));
#ifdef STATE_MACHINE_DEBUG
	if( obj->getAIUpdateInterface() )
	{
		DEBUG_LOG(("State %s\n",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
	}
#endif
	TheScriptEngine->AppendDebugMessage("Overflowed Safe path", false);
#endif
#if 0
#if defined _DEBUG || defined _INTERNAL
	DEBUG_LOG(("%d (%d cells)", TheGameLogic->getFrame(), cellCount));
	DEBUG_LOG(("Attack Pathfind failed from (%f,%f) to (%f,%f) -- \n", from->x, from->y, victim->getPosition()->x, victim->getPosition()->y));
	DEBUG_LOG(("Unit '%s', attacking '%s' time %f\n", obj->getTemplate()->getName().str(),  victim->getTemplate()->getName().str(), (Clock_Milliseconds_Coarse()-startTimeMS)/1000.0f));
#endif
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	cleanOpenAndClosedLists();
	parentCell->releaseInfo();
	return NULL;
}

//-----------------------------------------------------------------------------
void Pathfinder::crc( Xfer *xfer )
{
	CRCDEBUG_LOG(("Pathfinder::crc() on frame %d\n", TheGameLogic->getFrame()));
	CRCDEBUG_LOG(("beginning CRC: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	xfer->xferUser( &m_extent, sizeof(IRegion2D) );
	CRCDEBUG_LOG(("m_extent: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	xfer->xferBool( &m_isMapReady );
	CRCDEBUG_LOG(("m_isMapReady: %8.8X\n", ((XferCRC *)xfer)->getCRC()));
	xfer->xferBool( &m_isTunneling );
	CRCDEBUG_LOG(("m_isTunneling: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	Int obsolete1 = 0;
	xfer->xferInt( &obsolete1 );

	xfer->xferUser(&m_ignoreObstacleID, sizeof(ObjectID));
	CRCDEBUG_LOG(("m_ignoreObstacleID: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	/* Who waits, in order, and not where in the ring they sit: a load lays the saved queue out from
		 slot 0 (xferFlowState), so the slots of the game that was saved and the loaded one differ while
		 every answer they give is the same. */
	PathRequestRing *rings[ 2 ] = { &m_computerQueue, &m_humanQueue };
	for( Int r = 0; r < 2; ++r )
	{
		Int depth = rings[ r ]->depth();
		xfer->xferInt( &depth );
		for( Int slot = rings[ r ]->head; slot != rings[ r ]->tail; slot = ( slot + 1 ) % PATHFIND_QUEUE_LEN )
			xfer->xferUser( &rings[ r ]->ids[ slot ], sizeof( ObjectID ) );
	}
	CRCDEBUG_LOG(("path queues: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	xfer->xferInt(&m_numWallPieces);
	CRCDEBUG_LOG(("m_numWallPieces: %8.8X\n", ((XferCRC *)xfer)->getCRC()));
	// this used to loop MAX_WALL_PIECES times over &m_wallPieces[MAX_WALL_PIECES], which is one past
	// the end of the array and lands on m_numWallPieces - so the crc covered that member 128 times
	// and the wall pieces not at all.
	xfer->xferUser(m_wallPieces, sizeof(m_wallPieces));
	CRCDEBUG_LOG(("m_wallPieces: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

	xfer->xferReal(&m_wallHeight);
	CRCDEBUG_LOG(("m_wallHeight: %8.8X\n", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_cumulativeCellsAllocated);
	CRCDEBUG_LOG(("m_cumulativeCellsAllocated: %8.8X\n", ((XferCRC *)xfer)->getCRC()));

}  // end crc

//-----------------------------------------------------------------------------
PathfindCell *Pathfinder::getUnitCell( Int layer, Int x, Int y )
{
	if (layer == LAYER_GROUND)
		return &m_map[x][y];
	return m_layers[layer].hasCells() ? m_layers[layer].getCell(x, y) : NULL;
}

//-----------------------------------------------------------------------------
/// one cell as a sortable key: layer, then row, then column, the order the map walks below go in
static Int64 loadedSearchKey( Int layer, const ICoord2D &cell )
{
	return ( (Int64)layer << 40 ) | ( (Int64)(UnsignedInt)cell.y << 20 ) | (Int64)(UnsignedInt)cell.x;
}

//-----------------------------------------------------------------------------
/** The save's CHUNK_Pathfinder, after GameLogic's, so a save without it loads as it always did.
	* Version Info:
	* 1: Initial version, nothing
	* 2: Who stands in each cell and who is headed for it (fork).  A load used to have every unit put
	*		 itself back in the cells under it, and that is not the map the game had: a unit held on a plot
	*		 keeps the cells it stood in when it was taken, a unit that drove through another's cells leaves
	*		 the last one in, a sniped hull keeps the goal its AI last set.  The loaded game pathed round
	*		 another crowd from its first frame and played a different match.
	* 3: The zones, a zone pass in progress and the frame the next one is due (PathfindZoneManager::xfer).
	*		 A load zoned the bare map and patched each structure in, and answered every "is there a path"
	*		 from those for up to ten seconds, where the game that was saved still had its own.
	* 4: Which of the two request lines each queued unit waits in, and the main search the queue's cell
	*		 budget stopped mid-way (or the answer another search finished for its unit).  The load used to
	*		 put a queued unit in the line of the player that owns it now, so one whose owner changed or that
	*		 died since it asked was answered in the other line's turn, and it threw the stopped search away,
	*		 so its unit searched again from the first cell and spent the frame's cells elsewhere.  Then
	*		 every cell that holds an info: a search pays its budget only for a cell it has to give one to,
	*		 and a structure's cell keeps the one it was once given, so the loaded game's searches stopped a
	*		 cell or two from where the saved game's did.
	* 5: Every cell's structure ground (xferCellGround).  A load had each structure classify itself onto
	*		 the bare map, and a GLA hole that went down while the building it replaces still stood had marked
	*		 nothing in the game that was saved: the building's cells were taken, and its going cleared them.
	* 6: The last frame's cells for the queue, which the units asked to step aside before the next queue
	*		 runs are measured against (hasStepAsideBudget).
	* 7: The goals nothing gets into and how near the last search got to each (ShutInGoals): the loaded game
	*		 would flood the map for them again where the saved one sends its units straight there.
	* 8: The structure each of those goals was to be entered through. */
void Pathfinder::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 8;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version < 2)
		return;

	if (xfer->getXferMode() == XFER_SAVE)
	{
		m_unitCells.clear();
		for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
		{
			if (layer != LAYER_GROUND && !m_layers[layer].hasCells())
				continue;
			for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
				for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
				{
					PathfindCell *cell = getUnitCell(layer, x, y);
					if (cell == NULL || !cell->hasInfo())
						continue;
					UnitCell unit;
					unit.layer = layer;
					unit.cell.x = x;
					unit.cell.y = y;
					unit.goalUnit = cell->getGoalUnit();
					unit.posUnit = cell->getPosUnit();
					unit.goalAircraft = cell->getGoalAircraft();
					if (unit.goalUnit != INVALID_ID || unit.posUnit != INVALID_ID || unit.goalAircraft != INVALID_ID)
						m_unitCells.push_back(unit);
				}
		}
	}

	UnsignedInt count = (UnsignedInt)m_unitCells.size();
	xfer->xferUnsignedInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		// one entry a cell, and only a cell getUnitCell hands out (impassable layer cells are NULL), so a
		// damaged count is refused before it sizes the vector
		UnsignedInt unitCells = 0;
		for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
		{
			if (layer != LAYER_GROUND && !m_layers[layer].hasCells())
				continue;
			for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
				for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
					if (getUnitCell(layer, x, y) != NULL)
						++unitCells;
		}
		if (count > unitCells)
			throw SC_INVALID_DATA;
		m_unitCells.resize( count );
	}
	for (UnsignedInt i = 0; i < count; ++i)
	{
		UnitCell &unit = m_unitCells[ i ];
		xfer->xferInt( &unit.layer );
		xfer->xferICoord2D( &unit.cell );
		xfer->xferObjectID( &unit.goalUnit );
		xfer->xferObjectID( &unit.posUnit );
		xfer->xferObjectID( &unit.goalAircraft );
		if (xfer->getXferMode() == XFER_LOAD &&
				(unit.layer < LAYER_GROUND || unit.layer > LAYER_LAST ||
				 unit.cell.x < m_extent.lo.x || unit.cell.x > m_extent.hi.x ||
				 unit.cell.y < m_extent.lo.y || unit.cell.y > m_extent.hi.y ||
				 getUnitCell(unit.layer, unit.cell.x, unit.cell.y) == NULL))
			throw SC_INVALID_DATA;
	}

	if (version >= 3)
		m_zoneManager.xfer( xfer, m_map, m_layers, m_extent );

	if (version >= 4)
	{
		/* xferFlowState wrote one line, the human players' line first; this is where it splits.  The
			 load there split it by who owns each unit now, which is right for a save older than this. */
		Int humanCount = 0;
		if (xfer->getXferMode() == XFER_SAVE)
			humanCount = m_humanQueue.depth() < PATHFIND_QUEUE_LEN - 1 ? m_humanQueue.depth() : PATHFIND_QUEUE_LEN - 1;
		xfer->xferInt( &humanCount );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			if (humanCount < 0 || humanCount > (Int)m_loadedQueueLine.size())
				throw SC_INVALID_DATA;
			m_humanQueue.clear();
			m_computerQueue.clear();
			const UnsignedInt now = TheGameLogic->getFrame();
			for (Int i = 0; i < (Int)m_loadedQueueLine.size(); ++i)
				( i < humanCount ? m_humanQueue : m_computerQueue ).push( m_loadedQueueLine[ i ], now );
		}
		xferHeldSearch( xfer );

		// every cell holding an info, in the walk's order
		std::vector<Int64> &keys = m_loadedInfoCells;
		keys.clear();
		if (xfer->getXferMode() == XFER_SAVE)
		{
			for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
			{
				if (layer != LAYER_GROUND && !m_layers[layer].hasCells())
					continue;
				for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
					for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
					{
						PathfindCell *cell = getUnitCell(layer, x, y);
						if (cell != NULL && cell->hasInfo())
						{
							ICoord2D c;
							c.x = x;
							c.y = y;
							keys.push_back( loadedSearchKey( layer, c ) );
						}
					}
			}
		}
		UnsignedInt infoCount = (UnsignedInt)keys.size();
		xfer->xferUnsignedInt( &infoCount );
		if (xfer->getXferMode() == XFER_LOAD && infoCount > (UnsignedInt)CELL_INFOS_TO_ALLOCATE)
			throw SC_INVALID_DATA;
		for (UnsignedInt i = 0; i < infoCount; ++i)
		{
			Int layer = 0;
			ICoord2D c;
			c.x = c.y = 0;
			if (xfer->getXferMode() == XFER_SAVE)
			{
				layer = (Int)( keys[ i ] >> 40 );
				c.y = (Int)( ( keys[ i ] >> 20 ) & 0xFFFFF );
				c.x = (Int)( keys[ i ] & 0xFFFFF );
			}
			xfer->xferInt( &layer );
			xfer->xferICoord2D( &c );
			if (xfer->getXferMode() == XFER_LOAD)
			{
				if (layer < LAYER_GROUND || layer > LAYER_LAST ||
						c.x < m_extent.lo.x || c.x > m_extent.hi.x || c.y < m_extent.lo.y || c.y > m_extent.hi.y)
					throw SC_INVALID_DATA;
				const Int64 key = loadedSearchKey( layer, c );
				if (!keys.empty() && key <= keys.back())
					throw SC_INVALID_DATA;
				keys.push_back( key );
			}
		}
		if (xfer->getXferMode() == XFER_LOAD)
			m_infoCellsFromSave = TRUE;
		else
			keys.clear();
	}
	if (version >= 5)
		xferCellGround( xfer );
	if (version >= 6)
		xfer->xferInt( &m_queueCellBudget );
	if (version >= 7)
		m_shutInGoals.xfer( xfer, version );
	if (xfer->getXferMode() == XFER_LOAD)
		m_loadedQueueLine.clear();

	if (xfer->getXferMode() == XFER_LOAD)
		m_unitMapFromSave = TRUE;
	else
		m_unitCells.clear();

}  // end xfer

//-----------------------------------------------------------------------------
/** Every cell of one layer whatever its type: the ground's over the extent, a bridge's or the wall's block.
	* getUnitCell hands back no cell for an impassable one of a layer, and a wall piece's going or a bridge's
	* fall makes cells impassable between the save, its load and the post-process, so it cannot count them. */
void Pathfinder::collectLayerCells( Int layer, std::vector<PathfindCell *> &cells )
{
	cells.clear();
	if (layer != LAYER_GROUND)
	{
		m_layers[layer].collectCells( cells );
		return;
	}
	for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
		for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
			cells.push_back( &m_map[x][y] );
}

//-----------------------------------------------------------------------------
/** For each layer: how many cells it has, each cell's PathfindCell::savedGround in collectLayerCells'
	* order as runs of one value, and the obstacle of every cell that names one.  A layer whose grid the
	* load lays out at another size is read and left alone: a loaded game builds its wall layer only from
	* the wall pieces the map placed, not the ones the save brings back. */
void Pathfinder::xferCellGround( Xfer *xfer )
{
	const Bool load = xfer->getXferMode() == XFER_LOAD;
	m_loadedCellGround.clear();
	m_loadedCellObstacles.clear();
	m_loadedCellLayers.clear();
	std::vector<PathfindCell *> cells;
	std::vector<UnsignedByte> ground;
	std::vector<ObjectID> obstacles;
	for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
	{
		collectLayerCells( layer, cells );
		const UnsignedInt cellCount = (UnsignedInt)cells.size();
		UnsignedInt savedCount = cellCount;
		xfer->xferUnsignedInt( &savedCount );
		if (load && savedCount > (UnsignedInt)( ( m_extent.hi.x + 1 ) * ( m_extent.hi.y + 1 ) ))
			throw SC_INVALID_DATA;
		ground.clear();
		obstacles.clear();
		if (!load)
			for (UnsignedInt i = 0; i < cellCount; ++i)
			{
				ground.push_back( cells[ i ]->savedGround() );
				if (cells[ i ]->getObstacleID() != INVALID_ID)
					obstacles.push_back( cells[ i ]->getObstacleID() );
			}

		std::vector< std::pair<UnsignedInt, UnsignedByte> > runs;
		for (size_t at = 0; at < ground.size(); )
		{
			size_t end = at + 1;
			while (end < ground.size() && ground[ end ] == ground[ at ])
				++end;
			runs.push_back( std::make_pair( (UnsignedInt)( end - at ), ground[ at ] ) );
			at = end;
		}
		UnsignedInt runCount = (UnsignedInt)runs.size();
		xfer->xferUnsignedInt( &runCount );
		if (load && runCount > savedCount)
			throw SC_INVALID_DATA;
		for (UnsignedInt r = 0; r < runCount; ++r)
		{
			UnsignedInt length = load ? 0 : runs[ r ].first;
			UnsignedByte value = load ? 0 : runs[ r ].second;
			xfer->xferUnsignedInt( &length );
			xfer->xferUnsignedByte( &value );
			if (load)
			{
				if (length == 0 || length > savedCount - (UnsignedInt)ground.size())
					throw SC_INVALID_DATA;
				ground.insert( ground.end(), length, value );
			}
		}
		if (load && ground.size() != savedCount)
			throw SC_INVALID_DATA;

		UnsignedInt obstacleCount = (UnsignedInt)obstacles.size();
		xfer->xferUnsignedInt( &obstacleCount );
		if (load)
		{
			UnsignedInt named = 0;
			for (size_t i = 0; i < ground.size(); ++i)
				if (ground[ i ] & SAVED_GROUND_OBSTACLE)
					++named;
			if (named != obstacleCount)
				throw SC_INVALID_DATA;
			obstacles.resize( obstacleCount );
		}
		for (UnsignedInt i = 0; i < obstacleCount; ++i)
			xfer->xferObjectID( &obstacles[ i ] );

		if (load && savedCount != cellCount)
			DEBUG_LOG(( "Pathfinder::xferCellGround - layer %d held %u cells when saved, the load has %u: left as the load built it\n",
				layer, savedCount, cellCount ));
		if (load && savedCount > 0 && savedCount == cellCount)
		{
			m_loadedCellLayers.push_back( std::make_pair( layer, savedCount ) );
			m_loadedCellGround.insert( m_loadedCellGround.end(), ground.begin(), ground.end() );
			m_loadedCellObstacles.insert( m_loadedCellObstacles.end(), obstacles.begin(), obstacles.end() );
		}
	}
	if (load)
		m_cellGroundFromSave = TRUE;
}

//-----------------------------------------------------------------------------
/** First of the pathfinder's post-process: the cells as the save holds them, over whatever the objects
	* classified onto the map as they loaded.  Their infos are restoreInfoCells' business, after this. */
void Pathfinder::restoreCellGround( void )
{
	if (!m_cellGroundFromSave)
		return;
	m_cellGroundFromSave = FALSE;
	std::vector<PathfindCell *> cells;
	size_t at = 0;
	size_t obstacleAt = 0;
	for (size_t l = 0; l < m_loadedCellLayers.size(); ++l)
	{
		collectLayerCells( m_loadedCellLayers[ l ].first, cells );
		const size_t count = m_loadedCellLayers[ l ].second;
		const Bool sameGrid = cells.size() == count;
		DEBUG_ASSERTCRASH( sameGrid, ("Pathfinder layer %d changed size during the load", m_loadedCellLayers[ l ].first) );
		for (size_t i = 0; i < count; ++i, ++at)
		{
			const UnsignedByte saved = m_loadedCellGround[ at ];
			const ObjectID obstacle = ( saved & SAVED_GROUND_OBSTACLE ) ? m_loadedCellObstacles[ obstacleAt++ ] : INVALID_ID;
			if (sameGrid)
				cells[ i ]->restoreSavedGround( saved, obstacle );
		}
	}
	m_loadedCellGround.clear();
	m_loadedCellObstacles.clear();
	m_loadedCellLayers.clear();
}

//-----------------------------------------------------------------------------
/** After every object's own post-processing, which puts each unit where it stands (AIUpdate): off
	* with all of that, and the save's cells back in. */
void Pathfinder::loadPostProcess( void )
{
	restoreCellGround();
	if (m_flowField && m_map)
		m_flowField->initFromMap(m_map, m_layers, m_extent, m_clearance);
	m_zoneManager.loadPostProcess();
	m_loadedQueueLine.clear();

	if (!m_unitMapFromSave)
	{
		restoreLoadedSearch();
		restoreInfoCells();
		return;
	}
	m_unitMapFromSave = FALSE;

	for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
	{
		if (layer != LAYER_GROUND && !m_layers[layer].hasCells())
			continue;
		for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
			for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
			{
				PathfindCell *cell = getUnitCell(layer, x, y);
				if (cell == NULL || !cell->hasInfo())
					continue;
				ICoord2D index;
				index.x = x;
				index.y = y;
				if (cell->getGoalAircraft() != INVALID_ID)
					cell->setGoalAircraft(INVALID_ID, index);
				if (cell->getGoalUnit() != INVALID_ID)
					cell->setGoalUnit(INVALID_ID, index);
				if (cell->getPosUnit() != INVALID_ID)
					cell->setPosUnit(INVALID_ID, index);
			}
	}

	for (std::vector<UnitCell>::const_iterator it = m_unitCells.begin(); it != m_unitCells.end(); ++it)
	{
		// a wall piece's own post-process can have made its cell impassable since the save was read
		PathfindCell *cell = getUnitCell(it->layer, it->cell.x, it->cell.y);
		if (cell == NULL)
			continue;
		if (it->goalUnit != INVALID_ID)
			cell->setGoalUnit(it->goalUnit, it->cell);
		if (it->posUnit != INVALID_ID)
			cell->setPosUnit(it->posUnit, it->cell);
		if (it->goalAircraft != INVALID_ID)
			cell->setGoalAircraft(it->goalAircraft, it->cell);
	}
	m_unitCells.clear();

	// on the map as it now stands, units and all, as the search found it between the two frames
	restoreLoadedSearch();
	restoreInfoCells();

}  // end loadPostProcess

//-----------------------------------------------------------------------------
/** Last of the load: the cells holding an info are the save's, no more and no fewer.  Units and the
	* stopped search have theirs by now; the rest are structure cells a search or a unit once gave one,
	* and cells the load's own post-processing gave one the saved game did not have. */
void Pathfinder::restoreInfoCells( void )
{
	if (!m_infoCellsFromSave)
		return;
	m_infoCellsFromSave = FALSE;
	const std::vector<Int64> &keys = m_loadedInfoCells;
	size_t next = 0;
	for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
	{
		if (layer != LAYER_GROUND && !m_layers[layer].hasCells())
			continue;
		for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
			for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
			{
				PathfindCell *cell = getUnitCell(layer, x, y);
				if (cell == NULL)
					continue;
				ICoord2D c;
				c.x = x;
				c.y = y;
				const Int64 key = loadedSearchKey( layer, c );
				while (next < keys.size() && keys[ next ] < key)
					++next;		// a cell the load took away
				if (next < keys.size() && keys[ next ] == key)
				{
					cell->allocateInfo( c );
					++next;
				}
				else
					cell->releaseInfoNotInSave();
			}
	}
	m_loadedInfoCells.clear();
}

//-----------------------------------------------------------------------------
void Pathfinder::clearLoadedSearch( void )
{
	if (m_loadedSearch.s.result)
		m_loadedSearch.s.result->deleteInstance();
	// zeroed whole: a finished search's load reads only a few fields and copies the rest into m_search
	m_loadedSearch.s = ResumableSearch();
	m_loadedSearch.s.owner = INVALID_ID;
	m_loadedSearch.pending = FALSE;
	m_loadedSearch.open.clear();
	m_loadedSearch.closed.clear();
}


//-----------------------------------------------------------------------------
/** The main search the queue's budget stopped, or the answer another search finished for its unit
	* (ResumableSearch).  Its cells go by layer and index, each with its numbers and its parent, in list
	* order, since the order is what the next frame's expansion follows. */
void Pathfinder::xferHeldSearch( Xfer *xfer )
{
	const Bool load = xfer->getXferMode() == XFER_LOAD;
	LoadedSearch saving;
	LoadedSearch &l = load ? m_loadedSearch : saving;
	if (load)
		clearLoadedSearch();
	else
	{
		l.s = m_search;
		l.goalLayer = l.parentLayer = l.closestLayer = LAYER_INVALID;
		l.parentNdx.x = l.parentNdx.y = l.closestNdx.x = l.closestNdx.y = 0;
		l.goalHadInfo = FALSE;
		l.probeBestDistSqr = m_probeBestDistSqr;
		if (m_search.owner != INVALID_ID && !m_search.done)
		{
			l.goalLayer = m_search.goalCell->getLayer();
			l.goalHadInfo = m_search.goalCell->hasInfo();
			l.parentLayer = m_search.parentCell->getLayer();
			l.parentNdx.x = m_search.parentCell->getXIndex();
			l.parentNdx.y = m_search.parentCell->getYIndex();
			if (m_search.closestCell)
			{
				l.closestLayer = m_search.closestCell->getLayer();
				l.closestNdx.x = m_search.closestCell->getXIndex();
				l.closestNdx.y = m_search.closestCell->getYIndex();
			}
			for (Int list = 0; list < 2; ++list)
			{
				std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
				for (PathfindCell *cell = list == 0 ? m_openList : m_closedList; cell; cell = cell->getNextOpen())
				{
					LoadedSearchCell c;
					c.layer = cell->getLayer();
					c.cell.x = cell->getXIndex();
					c.cell.y = cell->getYIndex();
					const PathfindCell *parent = cell->getParentCell();
					c.parentLayer = parent ? parent->getLayer() : LAYER_INVALID;
					c.parent.x = parent ? parent->getXIndex() : 0;
					c.parent.y = parent ? parent->getYIndex() : 0;
					c.costSoFar = (UnsignedShort)cell->getCostSoFar();
					c.totalCost = (UnsignedShort)cell->getTotalCost();
					c.travelSoFar = (UnsignedShort)cell->getTravelSoFar();
					c.openBucket = list == 0 ? cell->getOpenBucket() : 0;
					c.blockedByAlly = cell->isBlockedByAlly();
					cells.push_back( c );
				}
			}
		}
	}

	Bool held = l.s.owner != INVALID_ID;
	xfer->xferBool( &held );
	if (!held)
		return;

	ResumableSearch &s = l.s;
	xfer->xferObjectID( &s.owner );
	xfer->xferBool( &s.done );
	xfer->xferBool( &s.claimed );
	xfer->xferCoord3D( &s.rawTo );
	if (s.done)
	{
		Bool hasResult = s.result != NULL;
		xfer->xferBool( &hasResult );
		if (load)
			s.result = hasResult ? newInstance(Path) : NULL;
		if (hasResult)
			xfer->xferSnapshot( s.result );
	}
	else
	{
		if (load)
			s.result = NULL;
		xfer->xferCoord3D( &s.from );
		xfer->xferCoord3D( &s.to );
		xfer->xferInt( &l.goalLayer );
		xfer->xferICoord2D( &s.goalCellNdx );
		xfer->xferBool( &l.goalHadInfo );
		xfer->xferInt( &l.parentLayer );
		xfer->xferICoord2D( &l.parentNdx );
		xfer->xferInt( &l.closestLayer );
		xfer->xferICoord2D( &l.closestNdx );
		xfer->xferReal( &s.closestDistanceSqr );
		xfer->xferICoord2D( &s.startCellNdx );
		xfer->xferInt( &s.radius );
		xfer->xferBool( &s.centerInCell );
		xfer->xferBool( &s.isHuman );
		xfer->xferInt( &s.cellCount );
		xfer->xferInt( &s.credited );
		xfer->xferBool( &s.isTunneling );
		xfer->xferBool( &s.ignoreUnderConstruction );
		xfer->xferBool( &s.restricted );
		xfer->xferObjectID( &s.ignoreObstacleID );
		xfer->xferUnsignedInt( &s.flowNow );
		xfer->xferUnsignedInt( &s.flowNowBucket );
		xfer->xferReal( &s.startDirX );
		xfer->xferReal( &s.startDirY );
		xfer->xferBool( &s.startDirValid );
		xfer->xferInt( &l.probeBestDistSqr );
		for (Int list = 0; list < 2; ++list)
		{
			std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
			UnsignedInt count = (UnsignedInt)cells.size();
			xfer->xferUnsignedInt( &count );
			if (load)
			{
				if (count > (UnsignedInt)CELL_INFOS_TO_ALLOCATE)
					throw SC_INVALID_DATA;
				cells.resize( count );
			}
			for (UnsignedInt i = 0; i < count; ++i)
			{
				LoadedSearchCell &c = cells[ i ];
				xfer->xferInt( &c.layer );
				xfer->xferICoord2D( &c.cell );
				xfer->xferInt( &c.parentLayer );
				xfer->xferICoord2D( &c.parent );
				xfer->xferUnsignedShort( &c.costSoFar );
				xfer->xferUnsignedShort( &c.totalCost );
				xfer->xferUnsignedShort( &c.travelSoFar );
				xfer->xferUnsignedShort( &c.openBucket );
				xfer->xferBool( &c.blockedByAlly );
			}
		}
	}
	if (!load)
		return;

	// everything the restore will look up has to be on the map, once, with every parent among them
	if (s.owner == INVALID_ID)
		throw SC_INVALID_DATA;
	if (!s.done)
	{
		if (l.open.size() + l.closed.size() > (size_t)CELL_INFOS_TO_ALLOCATE)
			throw SC_INVALID_DATA;
		std::vector<Int64> keys;
		keys.reserve( l.open.size() + l.closed.size() );
		for (Int list = 0; list < 2; ++list)
		{
			const std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
			for (size_t i = 0; i < cells.size(); ++i)
				keys.push_back( loadedSearchKey( cells[ i ].layer, cells[ i ].cell ) );
		}
		std::sort( keys.begin(), keys.end() );
		if (std::adjacent_find( keys.begin(), keys.end() ) != keys.end())
			throw SC_INVALID_DATA;
		struct Check
		{
			static Bool onMap( const IRegion2D &extent, Int layer, const ICoord2D &c )
			{
				return layer >= LAYER_GROUND && layer <= LAYER_LAST &&
					c.x >= extent.lo.x && c.x <= extent.hi.x && c.y >= extent.lo.y && c.y <= extent.hi.y;
			}
			static Bool listed( const std::vector<Int64> &keys, Int layer, const ICoord2D &c )
			{
				return std::binary_search( keys.begin(), keys.end(), loadedSearchKey( layer, c ) );
			}
		};
		for (Int list = 0; list < 2; ++list)
		{
			const std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
			for (size_t i = 0; i < cells.size(); ++i)
			{
				const LoadedSearchCell &c = cells[ i ];
				if (!Check::onMap( m_extent, c.layer, c.cell ))
					throw SC_INVALID_DATA;
				if (c.parentLayer != LAYER_INVALID && !Check::listed( keys, c.parentLayer, c.parent ))
					throw SC_INVALID_DATA;
			}
		}
		if (l.open.empty() || !Check::onMap( m_extent, l.goalLayer, s.goalCellNdx ) ||
				!Check::listed( keys, l.parentLayer, l.parentNdx ) ||
				(l.closestLayer != LAYER_INVALID && !Check::listed( keys, l.closestLayer, l.closestNdx )))
			throw SC_INVALID_DATA;
	}
	l.pending = TRUE;
}

//-----------------------------------------------------------------------------
/** Lay the saved stopped search back on the lists, as the game that was saved held it between its
	* two frames.  A cell that is no longer there (a wall piece's post-process can take a layer cell
	* away) or a pool that has run dry loses the search, and its unit starts over at its turn, which is
	* what every load did before version 4. */
void Pathfinder::restoreLoadedSearch( void )
{
	LoadedSearch &l = m_loadedSearch;
	if (!l.pending)
		return;
	l.pending = FALSE;
	dropSuspendedSearch();
	if (l.s.done)
	{
		m_search = l.s;
		l.s.result = NULL;
		return;
	}

	std::vector<PathfindCell *> open( l.open.size() ), closed( l.closed.size() );
	PathfindCell *goalCell = getUnitCell( l.goalLayer, l.s.goalCellNdx.x, l.s.goalCellNdx.y );
	PathfindCell *parentCell = getUnitCell( l.parentLayer, l.parentNdx.x, l.parentNdx.y );
	PathfindCell *closestCell = l.closestLayer == LAYER_INVALID ? NULL : getUnitCell( l.closestLayer, l.closestNdx.x, l.closestNdx.y );
	Bool ok = goalCell != NULL && parentCell != NULL && (closestCell != NULL || l.closestLayer == LAYER_INVALID);
	for (Int list = 0; list < 2 && ok; ++list)
	{
		const std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
		std::vector<PathfindCell *> &out = list == 0 ? open : closed;
		for (size_t i = 0; i < cells.size() && ok; ++i)
		{
			out[ i ] = getUnitCell( cells[ i ].layer, cells[ i ].cell.x, cells[ i ].cell.y );
			ok = out[ i ] != NULL;
		}
	}
	// every cell first gets its info (a unit's cell keeps the one it has), then its numbers and parent
	size_t allocated[ 2 ] = { 0, 0 };
	for (Int list = 0; list < 2 && ok; ++list)
	{
		const std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
		std::vector<PathfindCell *> &out = list == 0 ? open : closed;
		for (size_t i = 0; i < cells.size() && ok; ++i)
		{
			ok = out[ i ]->allocateInfo( cells[ i ].cell );
			if (ok)
				allocated[ list ] = i + 1;
		}
	}
	if (ok && l.goalHadInfo)
		ok = goalCell->allocateInfo( l.s.goalCellNdx );
	if (!ok)
	{
		for (Int list = 0; list < 2; ++list)
		{
			std::vector<PathfindCell *> &out = list == 0 ? open : closed;
			for (size_t i = 0; i < allocated[ list ]; ++i)
				out[ i ]->releaseInfo();
		}
		clearLoadedSearch();
		return;
	}
	for (Int list = 0; list < 2; ++list)
	{
		const std::vector<LoadedSearchCell> &cells = list == 0 ? l.open : l.closed;
		std::vector<PathfindCell *> &out = list == 0 ? open : closed;
		for (size_t i = 0; i < cells.size(); ++i)
		{
			const LoadedSearchCell &c = cells[ i ];
			out[ i ]->setLoadedSearchCosts( c.costSoFar, c.totalCost, c.travelSoFar, c.openBucket );
			out[ i ]->setBlockedByAlly( c.blockedByAlly );
			if (c.parentLayer == LAYER_INVALID)
				out[ i ]->clearParentCell();
			else
				out[ i ]->setParentCellHierarchical( getUnitCell( c.parentLayer, c.parent.x, c.parent.y ) );
		}
	}
	m_openList = PathfindCell::linkLoadedList( open.empty() ? NULL : &open[ 0 ], (Int)open.size(), TRUE );
	m_closedList = PathfindCell::linkLoadedList( closed.empty() ? NULL : &closed[ 0 ], (Int)closed.size(), FALSE );
	m_probeBestDistSqr = l.probeBestDistSqr;

	m_search = l.s;
	m_search.goalCell = goalCell;
	m_search.parentCell = parentCell;
	m_search.closestCell = closestCell;
	m_search.result = NULL;
	DEBUG_LOG(("Pathfinder load: the stopped search of unit %d carries on, %d open and %d closed cells\n", m_search.owner, (Int)open.size(), (Int)closed.size()));
	l.open.clear();
	l.closed.clear();
}

//-----------------------------------------------------------------------------
/** What the pathfinder carries from one frame to the next beyond the map itself: the queue of
	* units waiting for a path, and the three flow maps.  The map loads with the save and the objects
	* put themselves back on it, but these are history, and a loaded game that rebuilt them from
	* nothing chose other routes for the first seconds than the game that was saved.  GameLogic
	* writes this after the objects, since loading them touches the same maps. */
void Pathfinder::xferFlowState( Xfer *xfer )
{
	/* One line on disk, the layout saves have always had: human players' requests first, then the
		 computer players'.  A load splits it by player type again, which reads a save from before there
		 were two lines the same way; from Pathfinder xfer 4 on, xfer splits it again where the human
		 line ended, since a unit's owner can change while it waits.  Past one line's length the rest are left out; a unit still waiting
		 for its path asks again when it loads (AIUpdateInterface::loadPostProcess). */
	static ObjectID line[ PATHFIND_QUEUE_LEN ];
	Int head = 0, tail = 0;
	if( xfer->getXferMode() == XFER_SAVE )
	{
		const PathRequestRing *rings[ 2 ] = { &m_humanQueue, &m_computerQueue };
		for( Int r = 0; r < 2; ++r )
			for( Int slot = rings[ r ]->head; slot != rings[ r ]->tail && tail < PATHFIND_QUEUE_LEN - 1; slot = ( slot + 1 ) % PATHFIND_QUEUE_LEN )
				line[ tail++ ] = rings[ r ]->ids[ slot ];
		for( Int i = tail; i < PATHFIND_QUEUE_LEN; ++i )
			line[ i ] = INVALID_ID;
	}
	xfer->xferUser( line, sizeof( ObjectID ) * PATHFIND_QUEUE_LEN );
	xfer->xferInt( &head );
	xfer->xferInt( &tail );
	xfer->xferInt( &m_cumulativeCellsAllocated );
	if( xfer->getXferMode() == XFER_LOAD )
	{
		if( head < 0 || head >= PATHFIND_QUEUE_LEN || tail < 0 || tail >= PATHFIND_QUEUE_LEN )
			throw SC_INVALID_DATA;
		m_humanQueue.clear();
		m_computerQueue.clear();
		// queueForPath turns away a unit already waiting by this, so it has to say who is
		m_isQueuedForPath.assign( m_isQueuedForPath.size(), false );
		const UnsignedInt now = TheGameLogic->getFrame();
		m_loadedQueueLine.clear();		// kept for xfer, which from version 4 knows where the human line ends
		for( Int slot = head; slot != tail; slot = ( slot + 1 ) % PATHFIND_QUEUE_LEN )
		{
			const ObjectID id = line[ slot ];
			m_loadedQueueLine.push_back( id );
			PathRequestRing &ring = pathRequestIsHuman( TheGameLogic->findObjectByID( id ) ) ? m_humanQueue : m_computerQueue;
			ring.push( id, now );
			const size_t index = (size_t)id;
			if( index >= m_isQueuedForPath.size() )
				m_isQueuedForPath.resize( index + 1024, false );
			m_isQueuedForPath[ index ] = true;
		}
	}

	const Int cells = (m_extent.hi.x+1) * (m_extent.hi.y+1);
	Int savedCells = cells;
	xfer->xferInt( &savedCells );
	if( savedCells != cells )
		throw SC_INVALID_DATA;

	xfer->xferUser( m_clearance, cells * sizeof( UnsignedByte ) );
	xfer->xferBool( &m_clearanceDirty );
	xfer->xferUnsignedInt( &m_clearanceFrame );

	xfer->xferUser( m_traffic, cells * sizeof( UnsignedByte ) );
	xfer->xferInt( &m_numTrafficCells );
	if( m_numTrafficCells < 0 || m_numTrafficCells > PF_TRAFFIC_CELLS )
		throw SC_INVALID_DATA;
	if( m_numTrafficCells > 0 )
		xfer->xferUser( m_trafficCells, m_numTrafficCells * sizeof( Int ) );
	xfer->xferUnsignedInt( &m_trafficDecayFrame );

	for( Int i = 0; i < PF_CLAIM_TABLE_SIZE; ++i )
	{
		xfer->xferInt( &m_claims[ i ].m_cell );
		xfer->xferUnsignedInt( &m_claims[ i ].m_bucket );
		xfer->xferUnsignedShort( &m_claims[ i ].m_weight );
	}
	xfer->xferUser( m_claimTouch, cells * sizeof( UnsignedShort ) );
}
