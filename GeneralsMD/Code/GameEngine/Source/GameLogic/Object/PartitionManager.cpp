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

// FILE: PartitionManager.cpp ////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: PartitionManager.cpp
//
// Created:   Steven Johnson, September 2001
//
// Desc:      Partition management, this system will allow us to partition the
//					  objects in space, iterate objects in specified volumes, 
//					  regions, by types and other properties.
//
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//         Includes                                                      
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ActionManager.h"
#include "Common/DiscreteCircle.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/JobSystem.h"
#include "Common/LogicThread.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Prefetch.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"	// for bullet type hack
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/AI.h"					// aiIsIncomeNotATarget - a derrick is money, not a target
#include "GameLogic/AodDirector.h"		// an Art of Defense map's ground hides nothing
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/Squad.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Weapon.h"

#include "GameClient/Line2D.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ObserverCamera.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <float.h>

#ifdef _DEBUG
//#include "GameClient/InGameUI.h"	// for debugHints
#include "Common/PlayerList.h"
#endif

#ifdef PM_CACHE_TERRAIN_HEIGHT
#include "Common/MapObject.h"
#endif

/* Range queries this logic frame, and objects looked at inside them. Zeroed by
	 PartitionManager::update, read by the slow-frame log; counts only, no clock, because this sits
	 in the innermost loop of the most called function in the game. */
static Int thePartitionQueries = 0;
static Int thePartitionGathers = 0;
static Int thePartitionQueryObjects = 0;

/* A walk told onlyPlayers has filters that turn down every Object of the other players (getClosestObject's
	 note), which is why it passes over a cell none of them touch. Inside a cell it walks, a module counted
	 under one of the other players can be passed over the same way, before its Object is read: around a unit
	 most of what stands in its cells is its own side's. A module counted under nobody is looked at as before. */
inline Bool partitionModuleOutside( const PartitionData *mod, PlayerMaskType onlyPlayers )
{
	const Int counted = mod->friend_getCountedPlayer();
	return onlyPlayers != PLAYERMASK_ALL && counted >= 0 && ( playerIndexToMask( counted ) & onlyPlayers ) == 0;
}

Int PartitionManager::getQueryCountThisFrame( void ) { return thePartitionQueries; }
Int PartitionManager::getGatherCountThisFrame( void ) { return thePartitionGathers; }
Int PartitionManager::getQueryObjectCountThisFrame( void ) { return thePartitionQueryObjects; }
void PartitionManager::resetQueryCounts( void ) { thePartitionQueries = 0; thePartitionGathers = 0; thePartitionQueryObjects = 0; }
void PartitionManager::noteJobGathers( Int gathers, Int objectsLookedAt ) { thePartitionQueries += gathers; thePartitionGathers += gathers; thePartitionQueryObjects += objectsLookedAt; }

#ifdef DUMP_PERF_STATS
	long s_countInClosestObjects = 0;
	long s_countInClosestObjectsThisFrame = 0;
	Int64 s_timeInClosestObjects = 0;
	Int64 s_timeInClosestObjectsThisFrame = 0;
	UnsignedInt s_gcoPerfFrame = 0xffffffff;
#endif 

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);

const Real HUGE_DIST_SQR = (HUGE_DIST*HUGE_DIST);

#define DISABLE_INVALID_PREVENTION	//Steven, I had to turn this off because it was causing problem with map border resizing (USA04). -MW

//------------------------------------------------------------------------------ Performance Timers 
//#include "Common/PerfMetrics.h"
//#include "Common/PerfTimer.h"

//-------------------------------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//         Defines                                                         
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
static PartitionContactList* TheContactList = NULL;		///< set only while PartitionManager::update runs
static PartitionContactList* thePairStore = NULL;			///< the list update reuses every frame

//-----------------------------------------------------------------------------
//         Local Types                                                      
//-----------------------------------------------------------------------------
struct ThreatValueParms
{
	Int playerIndex;
	Real xCenter;
	Real yCenter;
	Real radius;
	UnsignedInt threatOrValue;
};

struct CollideInfo
{
	Coord3D position;
	GeometryInfo geom;
	Real angle;

	CollideInfo(const Coord3D* p, const GeometryInfo& g, Real a) : position(*p), geom(g), angle(a) { }
};

struct CellValueProcParms
{
	Int valueRequired;
	Bool greaterThan;
	ValueOrThreat valueType;
	PlayerMaskType allPlayersMask[MAX_PLAYER_COUNT];
	PlayerMaskType allowedPlayersMasks;
};

static int cellValueProc(PartitionCell* cell, void* userData);

/*
	Notes:
	-- collideLoc and collideNormal will only be filled in if result is true;
			they are undefined if result is false.
	-- either collideLoc or collideNormal may be null if you don't need 'em.
	-- collideLoc is not guaranteed to lie precisely on either 'a' or 'b'! 
			(this matters iff the objects are overlapping and thus have multiple/ambiguous 
			collision points; we pick an 'in-between' spot to simplify matters, such that
			the same spot will be used for the collision in both directions)
	-- collideNormal is the normal the collision surface at 'a' at collideLoc.
			(thus the normal for b is exactly opposite in direction)
	-- collideNormal is guaranteed to be a unit vector
*/
typedef Bool (*CollideTestProc)(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);

// if the dist is greater than maxDist, return false, and the output stuff is undefined.
typedef Bool (*DistCalcProc)
(
	const Coord3D *posA, 
	const Object *objA, 
	const Coord3D *posB, 
	const Object *objB, 
	Real& abDistSqr, 
	Coord3D& abVec,
	Real maxDistSqr
); 

//-----------------------------------------------------------------------------
//         Inline Functions                                                      
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
#define NO_FILTER_PROFILING

#ifdef FILTER_PROFILING
Bool DoFilterProfiling = false;
#endif

//DECLARE_PERF_TIMER(filtersAllow)
inline Bool filtersAllow(PartitionFilter **filters, Object *objOther)
{
	//USE_PERF_TIMER(filtersAllow)
#ifdef FILTER_PROFILING
	const Int MAXR = 32;
	static const char* names[MAXR];
	static Int rejections[MAXR];
	static Int usefulRejections[MAXR];
	static Int calls = 0;
	static Int maxEver = 0;

	Int idx;
	Bool allow = true;

	if (DoFilterProfiling)
	{
		if (calls == 0)
		{
			for (idx = 0; idx < MAXR; ++idx)
			{
				names[idx] = NULL;
				rejections[idx] = 0;
				usefulRejections[idx] = 0;
			}
			maxEver = 0;
		}
		++calls;
	}

	for (PartitionFilter **fp = filters; fp && *fp; fp++)
	{
		if (!(*fp)->allow(objOther))
		{
			if (DoFilterProfiling)
			{
				const char** namesarr = names;
				for (idx = 0; idx < maxEver; ++idx)
					if (namesarr[idx] == (*fp)->debugGetName())
						break;
				if (idx == maxEver)
				{
					namesarr[maxEver++] = (*fp)->debugGetName();
					DEBUG_ASSERTCRASH(maxEver<MAXR,("hmm, enlarge this array"));
				}
				++rejections[idx];
				if (allow)
					++usefulRejections[idx];
				allow = false;
				if (maxEver < idx)
					maxEver = idx;
			}
			else
			{
				return false;
			}
		}
	}

	if (DoFilterProfiling && calls > 0 && calls % 1000==0)
	{
		DEBUG_LOG(("\n\n"));
		for (idx = 0; idx < maxEver; idx++)
		{
			DEBUG_LOG(("rejections[%s] = %d (useful = %d)\n",names[idx],rejections[idx],usefulRejections[idx]));
		}
	}

	return allow;
#else
	for (PartitionFilter **fp = filters; fp && *fp; fp++)
	{
		if (!(*fp)->allow(objOther))
		{
			return false;
		}
	}
	// assume true if no filters rejected it
	return true;
#endif
}

//-----------------------------------------------------------------------------
inline void vecDiff_2D(const Coord3D *posA, const Coord3D *posB, Coord3D *resultVec)
{
	DEBUG_ASSERTCRASH(posA && posB && resultVec, ("null parm"));
	resultVec->x = posA->x - posB->x;
	resultVec->y = posA->y - posB->y;
	resultVec->z = 0.0f;
}

//-----------------------------------------------------------------------------
inline void vecDiff_3D(const Coord3D *posA, const Coord3D *posB, Coord3D *resultVec)
{
	DEBUG_ASSERTCRASH(posA && posB && resultVec, ("null parm"));
	resultVec->x = posA->x - posB->x;
	resultVec->y = posA->y - posB->y;
	resultVec->z = posA->z - posB->z;
}

//-----------------------------------------------------------------------------
inline Real calcSqrDist_2D(const Coord3D *dist)
{
	return sqr(dist->x) + sqr(dist->y);
}

//-----------------------------------------------------------------------------
inline Real calcSqrDist_3D(const Coord3D *dist)
{
	return sqr(dist->x) + sqr(dist->y) + sqr(dist->z);
}

//-----------------------------------------------------------------------------
inline Int absInt(Int a)
{
	if (a < 0) return -a; else return a;
}

//-----------------------------------------------------------------------------
inline Int minInt(Int a, Int b)
{
	if (a < b) return a; else return b;
}

//-----------------------------------------------------------------------------
inline Int maxInt(Int a, Int b)
{
	if (a > b) return a; else return b;
}

//-----------------------------------------------------------------------------
inline Real minReal(Real a, Real b)
{
	if (a < b) return a; else return b;
}

//-----------------------------------------------------------------------------
inline Real maxReal(Real a, Real b)
{
	if (a > b) return a; else return b;
}

//-----------------------------------------------------------------------------
//         Local Functions                                                      
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------

static void projectCoord3D(Coord3D *coord, const Coord3D *unitDir, Real dist);
static void flipCoord3D(Coord3D *coord);

static void rectToFourPoints(
	const CollideInfo *a,		// z is ignored
	Coord2D pts[]
);
static void testRotatedPointsAgainstRect(
	const Coord2D *pts,				// an array of 4
	const CollideInfo *a,
	Coord2D *avg,
	Int *avgTot
);

static Bool xy_collideTest_Rect_Rect(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool xy_collideTest_Rect_Circle(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool xy_collideTest_Circle_Rect(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool xy_collideTest_Circle_Circle(const Coord3D *a_pos, const Coord3D *b_pos, const Real a_radius, const Real b_radius, CollideLocAndNormal *cinfo);

static Bool collideTest_Sphere_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Sphere_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Sphere_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Cylinder_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Cylinder_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Cylinder_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Box_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Box_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);
static Bool collideTest_Box_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo);

static Bool distCalcProc_CenterAndCenter_2D(const Coord3D *posA, const Object *objA, const Coord3D *posB, const Object *objB, Real& abDistSqr, Coord3D& abVec, Real maxDistSqr); 
static Bool distCalcProc_BoundaryAndBoundary_2D(const Coord3D *posA, const Object *objA, const Coord3D *posB, const Object *objB, Real& abDistSqr, Coord3D& abVec, Real maxDistSqr); 
static Bool distCalcProc_CenterAndCenter_3D(const Coord3D *posA, const Object *objA, const Coord3D *posB, const Object *objB, Real& abDistSqr, Coord3D& abVec, Real maxDistSqr); 
static Bool distCalcProc_BoundaryAndBoundary_3D(const Coord3D *posA, const Object *objA, const Coord3D *posB, const Object *objB, Real& abDistSqr, Coord3D& abVec, Real maxDistSqr); 

//-----------------------------------------------------------------------------
inline void projectCoord3D(Coord3D *coord, const Coord3D *unitDir, Real dist)
{
	coord->x += unitDir->x * dist;
	coord->y += unitDir->y * dist;
	coord->z += unitDir->z * dist;
}

//-----------------------------------------------------------------------------
inline void flipCoord3D(Coord3D *coord)
{
	coord->x = -coord->x;
	coord->y = -coord->y;
	coord->z = -coord->z;
}

//-----------------------------------------------------------------------------
static void testRotatedPointsAgainstRect(
	const Coord2D *pts,				// an array of 4
	const CollideInfo *a,
	Coord2D *avg,
	Int *avgTot
)
{
	//DEBUG_ASSERTCRASH(a->geom.getGeomType() == GEOMETRY_BOX, ("only boxes are ok here"));
	Real major = a->geom.getMajorRadius();
	Real minor = (a->geom.getGeomType() == GEOMETRY_SPHERE) ? a->geom.getMajorRadius() : a->geom.getMinorRadius();

	Real c = (Real)Cos(-a->angle);
	Real s = (Real)Sin(-a->angle);

	for (Int i = 0; i < 4; ++i, ++pts)
	{
		// convert to a delta relative to rect ctr
		Real ptx = pts->x - a->position.x;
		Real pty = pts->y - a->position.y;

		// inverse-rotate it to the right coord system
		Real ptx_new = (Real)fabs(ptx*c - pty*s);
		Real pty_new = (Real)fabs(ptx*s + pty*c);

		#ifdef INTENSE_DEBUG
		Real mag_a = sqr(ptx)+sqr(pty);
		Real mag_b = sqr(ptx_new)+sqr(pty_new);
		DEBUG_ASSERTCRASH(fabs(mag_a - mag_b) <= 1.0, ("hmm, unlikely")); 
		#endif

		if (ptx_new <= major && pty_new <= minor)
		{
			avg->x += pts->x;
			avg->y += pts->y;
			*avgTot += 1;
		}
	}
}

//-----------------------------------------------------------------------------
static void rectToFourPoints(
	const CollideInfo *a,		// z is ignored
	Coord2D pts[]
)
{
	Real c = (Real)Cos(a->angle);
	Real s = (Real)Sin(a->angle);

	Real exc = a->geom.getMajorRadius()*c;
	Real eyc = a->geom.getMinorRadius()*c;
	Real exs = a->geom.getMajorRadius()*s;
	Real eys = a->geom.getMinorRadius()*s;

	// tl
	pts[0].x = a->position.x - exc - eys;
	pts[0].y = a->position.y + eyc - exs;

	// tr
	pts[1].x = a->position.x + exc - eys;
	pts[1].y = a->position.y + eyc + exs;

	// bl
	pts[2].x = a->position.x - exc + eys;
	pts[2].y = a->position.y - eyc - exs;

	// br
	pts[3].x = a->position.x + exc + eys;
	pts[3].y = a->position.y - eyc + exs;
}

//-----------------------------------------------------------------------------
/**
	2d utility routine for rect/cyl & rect/sphere collisions testing.
*/
static Bool xy_collideTest_Circle_Rect(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	Bool result = xy_collideTest_Rect_Circle(b, a, cinfo);
	if (cinfo)
		flipCoord3D(&cinfo->normal);
	return result;
}

//-----------------------------------------------------------------------------
/**
	2d utility routine for rect/cyl & rect/sphere collisions testing.
*/
static Bool xy_collideTest_Rect_Circle(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	// The circle's centre in the rect's own frame, against the rect's nearest point.  EA tested a
	// square of the circle's radius turned to the circle's facing, which reached 41% too far on its
	// diagonal and touched or not as an infantryman turned on the spot.
	const Real c = (Real)Cos(a->angle);
	const Real s = (Real)Sin(a->angle);
	const Real major = a->geom.getMajorRadius();
	const Real minor = a->geom.getMinorRadius();
	const Real dx = b->position.x - a->position.x;
	const Real dy = b->position.y - a->position.y;
	const Real alongMajor = dx*c + dy*s;
	const Real alongMinor = dy*c - dx*s;
	const Real nearMajor = minReal(maxReal(alongMajor, -major), major);
	const Real nearMinor = minReal(maxReal(alongMinor, -minor), minor);
	const Real radius = b->geom.getMajorRadius();
	if (sqr(alongMajor - nearMajor) + sqr(alongMinor - nearMinor) > sqr(radius))
		return false;

	if (cinfo)
	{
		// the rect's point nearest the circle's centre, and srj's centre-to-centre normal
		cinfo->loc.x = a->position.x + nearMajor*c - nearMinor*s;
		cinfo->loc.y = a->position.y + nearMajor*s + nearMinor*c;
		cinfo->loc.z = (a->position.z + b->position.z) * 0.5f;
		vecDiff_2D(&b->position, &a->position, &cinfo->normal);
		cinfo->normal.normalize();
	}
	return true;
}

//-----------------------------------------------------------------------------
/**
	2d utility routine for cyl & sphere collisions testing.
*/
static Bool xy_collideTest_Circle_Circle(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	Coord3D diff;
	vecDiff_2D(&b->position, &a->position, &diff);
	Real distSqr = calcSqrDist_2D(&diff);
	Real touchingDistSqr = sqr(a->geom.getMajorRadius() + b->geom.getMajorRadius());
	if (distSqr <= touchingDistSqr)
	{
		// calc the approximate location and normal.
		if (cinfo)
		{
			cinfo->normal = diff;
			cinfo->normal.normalize();
			cinfo->loc = a->position;
			projectCoord3D(&cinfo->loc, &cinfo->normal, a->geom.getMajorRadius());
		}
		
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
/**
	2d utility routine for rect collisions testing.
*/
static Bool xy_collideTest_Rect_Rect(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	// Separating axes: two rects are apart exactly when their shadows are apart on one of their four
	// edge directions.  EA only asked whether a corner of one lay inside the other, which misses a
	// thin box crossing a wider one with no corner inside (a wall or a clothes line across a hull).
	const Real ca = (Real)Cos(a->angle);
	const Real sa = (Real)Sin(a->angle);
	const Real cb = (Real)Cos(b->angle);
	const Real sb = (Real)Sin(b->angle);
	const Real aMajor = a->geom.getMajorRadius();
	const Real aMinor = a->geom.getMinorRadius();
	const Real bMajor = b->geom.getMajorRadius();
	const Real bMinor = b->geom.getMinorRadius();
	const Real dx = b->position.x - a->position.x;
	const Real dy = b->position.y - a->position.y;
	// |cos| and |sin| of the angle between the two
	const Real cosAB = (Real)fabs(ca*cb + sa*sb);
	const Real sinAB = (Real)fabs(ca*sb - sa*cb);
	if ((Real)fabs(dx*ca + dy*sa) > aMajor + bMajor*cosAB + bMinor*sinAB)
		return false;
	if ((Real)fabs(dy*ca - dx*sa) > aMinor + bMajor*sinAB + bMinor*cosAB)
		return false;
	if ((Real)fabs(dx*cb + dy*sb) > bMajor + aMajor*cosAB + aMinor*sinAB)
		return false;
	if ((Real)fabs(dy*cb - dx*sb) > bMinor + aMajor*sinAB + aMinor*cosAB)
		return false;

	if (cinfo)
	{
		// the corners inside the other rect, as EA had it; a crossing with none takes the midpoint
		Coord2D pts[4];
		Coord2D avg; avg.x = avg.y = 0.0f;
		Int avgTot = 0;
		rectToFourPoints(a, pts);
		testRotatedPointsAgainstRect(pts, b, &avg, &avgTot);
		rectToFourPoints(b, pts);
		testRotatedPointsAgainstRect(pts, a, &avg, &avgTot);
		if (avgTot > 0)
		{
			cinfo->loc.x = avg.x / avgTot;
			cinfo->loc.y = avg.y / avgTot;
		}
		else
		{
			cinfo->loc.x = (a->position.x + b->position.x) * 0.5f;
			cinfo->loc.y = (a->position.y + b->position.y) * 0.5f;
		}
		cinfo->loc.z = (a->position.z + b->position.z) * 0.5f;

		// yow, what exactly does it mean to find the normal to two *intersecting*
		// rects? with "true" physics we could project ahead and determine
		// what the collision point would be, which would of course always
		// give a perfect, symmetrical normal. however, we almost always determine
		// collisions "after the fact" and thus the rects already intersect, meaning
		// that it's tricky to find the normal. we could do it the "right" way, which
		// would be to back up the objects to find the perfect point (see above), but
		// we don't have velocity information at this point, so we can't really
		// do that. so, naturally, we provide a (poor) guess by just doing the center-to-center
		// normal. this is rarely the correct surface normal for a box-box collision,
		// but until I either (a) rewrite everything to have predictive collisions,
		// or (b) come up with a better definition of a useful normal in this case,
		// I'm not sure we can do a whole lot better... (srj)
		vecDiff_2D(&b->position, &a->position, &cinfo->normal);
		cinfo->normal.normalize();
	}
	return true;
}

//-----------------------------------------------------------------------------
/** The z test every shape test starts from.  A sphere's position is its centre, so its range
	reaches below the position; leaving that out missed a sphere at or under the other's base, and
	only when it was the first argument. */
inline Bool zRangesOverlap(const Coord3D *posA, const GeometryInfo& geomA, const Coord3D *posB, const GeometryInfo& geomB)
{
	return posA->z + geomA.getMaxHeightAbovePosition() >= posB->z - geomB.getMaxHeightBelowPosition() &&
		posA->z - geomA.getMaxHeightBelowPosition() <= posB->z + geomB.getMaxHeightAbovePosition();
}

//-----------------------------------------------------------------------------
inline Bool z_collideTest_Sphere_Nonsphere(CollideTestProc xyproc, const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	// case 1: center of sphere is within the nonsphere z-space.
	if (a->position.z >= b->position.z && a->position.z <= b->position.z + b->geom.getMaxHeightAbovePosition())
	{
		if (xyproc(a, b, cinfo))
		{
			// a side-to-side collision; just need to adjust the z-coord of collideLoc
			if (cinfo)
			{
				cinfo->loc.z = a->position.z;
			}
			return true;
		}
		return false;
	}

	// case 2: center of sphere is above or below nonsphere, but within
	// major-radius of top or bottom.

	// 2a: sphere is below the nonsphere
	Real b_bot = b->position.z;
	if (a->position.z < b_bot && a->position.z + a->geom.getMajorRadius() >= b_bot)
	{
		// find the radius of the slice of the sphere that is at b_bot
		CollideInfo amod = *a;
		amod.position.z = b_bot;
		amod.geom.setMajorRadius((Real)sqrtf(sqr(a->geom.getMajorRadius()) - sqr(b_bot - a->position.z)));
		if (xyproc(&amod, b, cinfo))
		{
			// if you want to have 'end' collisions, you should add something like:
			//		if (circle a is contained by circle b) normal points straight up;
			// but since that's currently never possible (and even if it was, wouldn't matter)
			// we don't bother with the calculation.
			return true;
		}
		return false;
	}

	// 2b: sphere is above the nonsphere
	Real b_top = b->position.z + b->geom.getMaxHeightAbovePosition();
	if (a->position.z > b_top && a->position.z - a->geom.getMajorRadius() <= b_top)
	{
		CollideInfo amod = *a;
		amod.position.z = b_top;
		amod.geom.setMajorRadius((Real)sqrtf(sqr(a->geom.getMajorRadius()) - sqr(a->position.z - b_top)));
		if (xyproc(&amod, b, cinfo))
		{
			// if you want to have 'end' collisions, you should add something like:
			//		if (circle a is contained by circle b) normal points straight down;
			// but since that's currently never possible (and even if it was, wouldn't matter)
			// we don't bother with the calculation.
			return true;
		}
		return false;
	}

	return false;
}

//-----------------------------------------------------------------------------
inline Bool z_collideTest_Nonsphere_Nonsphere(CollideTestProc xyproc, const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	// note: we already know that there is a z-intersection (our caller filters that out)
	// so we need not recheck that here.

	// Preflight for close objects.
	Real dSqr = sqr(a->position.x-b->position.x) + sqr(a->position.y-b->position.y);
	Real minRadius = a->geom.getMajorRadius();
	Real r = a->geom.getMinorRadius();
	if (minRadius>r) minRadius = r;
	r = b->geom.getMajorRadius();
	if (minRadius>r) minRadius = r;
	r = b->geom.getMinorRadius();
	if (minRadius>r) minRadius = r;
	
	Bool closeEnough = sqr(minRadius) > dSqr;

	// the preflight skips xyproc, which is what fills loc and normal: without this onCollide got
	// whatever the caller's stack held
	if (closeEnough && cinfo)
	{
		cinfo->loc.x = (a->position.x + b->position.x) * 0.5f;
		cinfo->loc.y = (a->position.y + b->position.y) * 0.5f;
		vecDiff_2D(&b->position, &a->position, &cinfo->normal);
		cinfo->normal.normalize();
	}

	if (closeEnough || xyproc(a, b, cinfo))
	{
		// since we allow objects to overlap at times, how do we distinguish
		// between a "top-to-bottom" vs "side-to-side" collision?
		// currently, we don't: cylindrical shapes currently never collide
		// top-to-bottom, so we just declare everything to be side-to-side.
		// if this changes, need to smarten this.

		// case 1: side-to-side collision
		// just need to adjust the z-coord of collideLoc
		if (cinfo)
		{
			if (b->position.z > a->position.z)
				cinfo->loc.z = (b->position.z + a->position.z + a->geom.getMaxHeightAbovePosition()) * 0.5f;
			else
				cinfo->loc.z = (a->position.z + b->position.z + b->geom.getMaxHeightAbovePosition()) * 0.5f;
		}
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
static Bool collideTest_Sphere_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	Coord3D diff;
	vecDiff_3D(&b->position, &a->position, &diff);
	Real distSqr = calcSqrDist_3D(&diff);
	Real touchingDistSqr = sqr(a->geom.getMajorRadius() + b->geom.getMajorRadius());
	if (distSqr <= touchingDistSqr)
	{
		if (cinfo)
		{
			cinfo->normal = diff;
			cinfo->normal.normalize();
			cinfo->loc = a->position;
			projectCoord3D(&cinfo->loc, &cinfo->normal, a->geom.getMajorRadius());
		}

		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
static Bool collideTest_Sphere_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Sphere_Nonsphere(xy_collideTest_Circle_Circle, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool collideTest_Sphere_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Sphere_Nonsphere(xy_collideTest_Circle_Rect, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool collideTest_Cylinder_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	Bool result = z_collideTest_Sphere_Nonsphere(xy_collideTest_Circle_Circle, b, a, cinfo);
	if (cinfo)
		flipCoord3D(&cinfo->normal);
	return result;
}

//-----------------------------------------------------------------------------
static Bool collideTest_Cylinder_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Nonsphere_Nonsphere(xy_collideTest_Circle_Circle, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool collideTest_Cylinder_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Nonsphere_Nonsphere(xy_collideTest_Circle_Rect, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool collideTest_Box_Sphere(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	Bool result = z_collideTest_Sphere_Nonsphere(xy_collideTest_Circle_Rect, b, a, cinfo);
	if (cinfo)
		flipCoord3D(&cinfo->normal);
	return result;
}

//-----------------------------------------------------------------------------
static Bool collideTest_Box_Cylinder(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Nonsphere_Nonsphere(xy_collideTest_Rect_Circle, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool collideTest_Box_Box(const CollideInfo *a, const CollideInfo *b, CollideLocAndNormal *cinfo)
{
	return z_collideTest_Nonsphere_Nonsphere(xy_collideTest_Rect_Rect, a, b, cinfo);
}

//-----------------------------------------------------------------------------
static Bool distCalcProc_CenterAndCenter_2D(
	const Coord3D *posA, 
	const Object *objA, 
	const Coord3D *posB, 
	const Object *objB, 
	Real& abDistSqr, 
	Coord3D& abVec,
	Real maxDistSqr
)
{
	// note that object positions are defined as the bottom center of the geometry,
	// thus we must add the radius to the z coord to get the proper center of the bounding sphere.
	Coord3D diff;
	diff.x = posB->x - posA->x;
	diff.y = posB->y - posA->y;
	diff.z = 0.0f;
	
	//if (abDistSqr)
	{
		abDistSqr = sqr(diff.x) + sqr(diff.y);
	}

	//if (abVec)
	{
		abVec = diff;
	}

	return abDistSqr < maxDistSqr;
}

//-----------------------------------------------------------------------------
static Bool distCalcProc_BoundaryAndBoundary_2D(
	const Coord3D *posA, 
	const Object *objA, 
	const Coord3D *posB, 
	const Object *objB, 
	Real& abDistSqr, 
	Coord3D& abVec,
	Real maxDistSqr
)
{
	Coord3D diff;
	diff.x = posB->x - posA->x;
	diff.y = posB->y - posA->y;
	diff.z = 0.0f;
	
	Real actualDistSqr = sqr(diff.x) + sqr(diff.y);

	Real shrinkFactor = 1.0f;
	Real shrunkenDistSqr = actualDistSqr;
	Real totalRad = (objA ? objA->getGeometryInfo().getBoundingCircleRadius() : 0.0f) + 
							(objB ? objB->getGeometryInfo().getBoundingCircleRadius() : 0.0f);

	if (totalRad > 0.0f)
	{
		Real actualDist = sqrtf(actualDistSqr);
		Real shrunkenDist = actualDist - totalRad;
		if (shrunkenDist <= 0.0f) 
		{
			shrinkFactor = 0.0f;
			shrunkenDistSqr = 0.0f;	// sorry, distances can't be negative
		}
		else 
		{
			shrinkFactor = shrunkenDist / actualDist;
			shrunkenDistSqr = sqr(shrunkenDist);
		}
	}

	//if (abDistSqr)
	{
		abDistSqr = shrunkenDistSqr;
	}

	//if (abVec)
	{
		DEBUG_ASSERTCRASH(shrinkFactor >= 0.0f && shrinkFactor <= 1.0f, ("Hmm, this should not be possible."));
		diff.x *= shrinkFactor;
		diff.y *= shrinkFactor;
		abVec = diff;
	}
	return abDistSqr < maxDistSqr;
}

//-----------------------------------------------------------------------------
static Bool distCalcProc_CenterAndCenter_3D(
	const Coord3D *posA, 
	const Object *objA, 
	const Coord3D *posB, 
	const Object *objB, 
	Real& abDistSqr, 
	Coord3D& abVec,
	Real maxDistSqr
)
{
	// note that object positions are defined as the bottom center of the geometry,
	// thus we must add the radius to the z coord to get the proper center of the bounding sphere.
	Coord3D diff;
	diff.x = posB->x - posA->x;
	diff.y = posB->y - posA->y;
	diff.z = posB->z - posA->z;
	
	//if (abDistSqr)
	{
		abDistSqr = sqr(diff.x) + sqr(diff.y) + sqr(diff.z);
	}

	//if (abVec)
	{
		abVec = diff;
	}
	return abDistSqr < maxDistSqr;
}

//-----------------------------------------------------------------------------
static Bool distCalcProc_BoundaryAndBoundary_3D(
	const Coord3D *posA, 
	const Object *objA, 
	const Coord3D *posB, 
	const Object *objB, 
	Real& abDistSqr, 
	Coord3D& abVec,
	Real maxDistSqr
)
{
	const GeometryInfo* geomA = objA ? &objA->getGeometryInfo() : NULL;
	const GeometryInfo* geomB = objB ? &objB->getGeometryInfo() : NULL;

	// note that object positions are defined as the bottom center of the geometry,
	// thus we must add the radius to the z coord to get the proper center of the bounding sphere.
	Coord3D diff;
	diff.x = posB->x - posA->x;
	diff.y = posB->y - posA->y;
	diff.z = ((posB->z + (geomB ? geomB->getZDeltaToCenterPosition() : 0.0f)) 
						- (posA->z + (geomA ? geomA->getZDeltaToCenterPosition() : 0.0f)));
	
	Real actualDistSqr = sqr(diff.x) + sqr(diff.y) + sqr(diff.z);

	Real shrinkFactor = 1.0f;
	Real shrunkenDistSqr = actualDistSqr;
	Real totalRad = (geomA?geomA->getBoundingSphereRadius():0) + (geomB?geomB->getBoundingSphereRadius():0);
	if (totalRad > 0.0f)
	{
		Real actualDist = sqrtf(actualDistSqr);
		Real shrunkenDist = actualDist - totalRad;
		if (shrunkenDist <= 0.0f) 
		{
			shrinkFactor = 0.0f;
			shrunkenDistSqr = 0.0f;	// sorry, distances can't be negative
		}
		else 
		{
			shrinkFactor = shrunkenDist / actualDist;
			shrunkenDistSqr = sqr(shrunkenDist);
		}
	}

	//if (abDistSqr)
	{
		abDistSqr = shrunkenDistSqr;
	}

	//if (abVec)
	{
		DEBUG_ASSERTCRASH(shrinkFactor >= 0.0f && shrinkFactor <= 1.0f, ("Hmm, this should not be possible."));
		diff.x *= shrinkFactor;
		diff.y *= shrinkFactor;
		diff.z *= shrinkFactor;
		abVec = diff;
	}
	return abDistSqr < maxDistSqr;
}

//-----------------------------------------------------------------------------
//         Private Types                                                     
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//         Private Data                                                     
//-----------------------------------------------------------------------------

static DistCalcProc theDistCalcProcs[] = 
{ 
	distCalcProc_CenterAndCenter_2D, 
	distCalcProc_CenterAndCenter_3D,
	distCalcProc_BoundaryAndBoundary_2D, 
	distCalcProc_BoundaryAndBoundary_3D, 
};

// NOTE: This *DEPENDS* on the order of the geometry enum defines
static CollideTestProc theCollideTestProcs[] = 
{
	collideTest_Sphere_Sphere,
	collideTest_Sphere_Cylinder,
	collideTest_Sphere_Box,
	collideTest_Cylinder_Sphere,
	collideTest_Cylinder_Cylinder,
	collideTest_Cylinder_Box,
	collideTest_Box_Sphere,
	collideTest_Box_Cylinder,
	collideTest_Box_Box
};

//-----------------------------------------------------------------------------
//         Public Data                                                      
//-----------------------------------------------------------------------------
PartitionManager *ThePartitionManager = NULL;  ///< the object manager singleton

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

/*
	The pairs one PartitionManager::update finds, kept from frame to frame so that nothing is
	allocated per pair.  EA listed the pairs sharing a cell while the modules were still being put in
	their cells, and tested their geometry one by one afterwards, all on one thread: 27 ms of a tick
	with ten thousand units.  Now every dirty module takes its cells first, then the job pool walks
	the cells, COLLIDERS_PER_CHUNK modules to a chunk, and each chunk writes the pairs that touch into
	its own stretch of m_contacts, so the order is the order the modules were updated in at any thread
	count.  EA's list was walked newest first, and so is this one.

	Forty thousand pairs touch in that crowd every tick, and to most of them it is nothing: soldiers
	walk through soldiers.  A pair whose collide actions would change nothing is not listed, only
	remembered, so that both are looked at again next tick.  Of the seven thousand left two in three
	only make somebody step aside from a vehicle; the job works out which way, and the logic thread
	adds it up.

	Once the armies have closed the pairs are 145 thousand and nine in ten of them are still nothing.
	Those are told by a CrowdBody each, without a look at either Object, and once both are down to be
	looked at again it does not matter whether they touch.
*/
class PartitionContactList
{
private:

	/// two Objects that touch, and where: the first one's module was updated before the second's
	struct Contact
	{
		PartitionData				*m_obj;
		PartitionData				*m_other;
		CollideLocAndNormal	m_where;
	};

	/// a touch that does no more to a unit than turn it aside or hold it up
	struct NotedTouch
	{
		AIUpdateInterface								*m_ai;
		AIUpdateInterface::LightTouch		m_touch;
	};

	/// what a module's Object is doing this tick, as far as most touches need to know, half a cache line of it
	struct CrowdBody
	{
		Real				m_x, m_y, m_radius;
		Int					m_turn;						///< its place among the modules that go looking this tick, NO_TURN for the rest
		const Team	*m_team;
		Bool				m_isOrdinary;			///< Object::isOrdinaryInCrowd; FALSE leaves everything below it unset
		Bool				m_isMoving;
		Bool				m_isAtRest;
		Bool				m_isVehicle;
		Bool				m_isSoldier;			///< infantry and no vehicle
		Bool				m_canCrush;				///< somebody or other
	};

	enum
	{
		COLLIDERS_PER_CHUNK = 64,
		BODIES_PER_JOB = 128,
		FIRST_CONTACTS_PER_CHUNK = 512,		///< doubled, for good, by the first chunk that finds more
		NOTED_TOUCHES_PER_CONTACT = 2,		///< one for each of a pair
		NO_TURN = INT_MAX
	};

	std::vector<PartitionData *>	m_colliders;		///< the dirty modules that go looking, in the order they were updated
	std::vector<Contact>					m_contacts;			///< m_contactsPerChunk to a chunk
	std::vector<Int>							m_chunkCounts;	///< contacts each chunk found, -1 when it had no room for them
	std::vector<NotedTouch>				m_notedTouches;	///< NOTED_TOUCHES_PER_CONTACT times m_contactsPerChunk to a chunk
	std::vector<Int>							m_chunkNotedTouches;	///< touches each chunk noted
	Int														m_contactsPerChunk;
	UnsignedInt64									m_firstTurn;		///< this tick's modules have PartitionData::m_colliderTurn from here up
	UnsignedInt64									m_nextTurn;

	std::vector<CrowdBody>				m_crowdBodies;	///< one for each place in PartitionManager's module array
	/** TRUE for a module some job found touching with nothing to do about it, by its place in the same array.
		Every job sets the same ones and skips a pair that has both already: a job that reads one too early
		only looks at a pair again. */
	std::vector< std::atomic<Bool> >	m_touchesAgain;

	static void describeBodyJob( Int index, void *context );
	static Bool wouldCrush( const CrowdBody &driver, const CrowdBody &other );
	static Bool passUntouched( const CrowdBody &one, const CrowdBody &other );
	static void findChunk( Int chunk, void *context );
	Bool findContactsOf( PartitionData *collider, Contact *contacts, Int &contactCount,
		NotedTouch *notedTouches, Int &notedCount, Int capacity );
	void noteTouchesAgain( Int moduleIndex );
	void takeNotedTouches();
	void lookAgainNextTick( Int moduleCount );
	void prefetchContact( const Contact *chunkContacts, Int next ) const;
	void processContact( Contact &contact );

public:

	PartitionContactList() : m_contactsPerChunk(FIRST_CONTACTS_PER_CHUNK), m_firstTurn(1), m_nextTurn(1)
	{
	}

	/**
		discard last tick's contacts and keep a turn free for each module this tick took.
	*/
	void startTick(Int moduleCount);

	/// the PartitionData::m_colliderTurn of the index-th module this tick took
	UnsignedInt64 getTurn(Int index) const { return m_firstTurn + index; }

	/**
		module looks for contacts this tick.
	*/
	void addCollider(PartitionData *module) { m_colliders.push_back(module); }

	/**
		fill the list with every pair that touches and has a collider in it, each pair once.
	*/
	void findContacts();

	/**
		call the collide actions for each object of every pair in the list.
	*/
	void processContactList();

	/**
		remove any contacts that refer to the given data.
	*/
	void removeSpecificPartitionData(PartitionData* data);

};

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

#ifdef FASTER_GCO
// nothing
#else
//-----------------------------------------------------------------------------
CellOutwardIterator::CellOutwardIterator(PartitionManager *mgr, Int x, Int y)
{
	m_mgr = mgr;
	m_cellCenterX = x;
	m_cellCenterY = y;
	m_cellRadius = 0;
	m_maxRadius = maxInt(maxInt(x, mgr->getCellCountX() - x), maxInt(y, mgr->getCellCountY() - y));
	m_delta[0] = m_delta[1] = 0;
	m_inc = -1;
	m_cnt = 0;
	m_axis = 1;
	m_iter = 1;
	m_delta[m_axis] -= m_inc;
}

//-----------------------------------------------------------------------------
CellOutwardIterator::~CellOutwardIterator()
{
}

//-----------------------------------------------------------------------------
PartitionCell *CellOutwardIterator::nextCell(Bool skipEmpties)
{

try_again:

	if (m_cellRadius <= m_maxRadius)
	{

		if (m_iter > 0)
		{
			m_delta[m_axis] += m_inc;
			--m_iter;
			PartitionCell *cell = m_mgr->getCellAt(m_cellCenterX + m_delta[0], m_cellCenterY + m_delta[1]);
			if (!cell)
				goto try_again;
			if (skipEmpties && !cell->getFirstCoiInCell())
				goto try_again;
			return cell;
		}

		m_axis += 1;
		if (m_axis >= 2)
		{
			m_axis = 0;
			m_inc = -m_inc;
			m_cnt += 1;
			m_cellRadius = maxInt(absInt(m_delta[0]), absInt(m_delta[1]));
		}

		m_iter = m_cnt;
		goto try_again;
	}

	return NULL;
}
#endif

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
CellAndObjectIntersection::CellAndObjectIntersection()
{
	m_cell = NULL;
	m_module = NULL;
	m_prevCoi = NULL;
	m_nextCoi = NULL;
	m_bodyX = m_bodyY = m_bodyRadius = 0.0f;
	m_moduleIndex = -1;
}

//-----------------------------------------------------------------------------
CellAndObjectIntersection::~CellAndObjectIntersection()
{
	DEBUG_ASSERTCRASH(m_prevCoi == NULL && m_nextCoi == NULL, ("destroying a linked COI"));
	DEBUG_ASSERTCRASH(!getModule(), ("destroying an in-use COI"));
}

//-----------------------------------------------------------------------------
void CellAndObjectIntersection::friend_addToCellList(CellAndObjectIntersection **pListHead)
{
	DEBUG_ASSERTCRASH(m_prevCoi == NULL && m_nextCoi == NULL && *pListHead != this, ("trying to add a cell to list, but it appears to already be in a list"));
	
	this->m_nextCoi = *pListHead;
	if (*pListHead)
		(*pListHead)->m_prevCoi = this;
	*pListHead = this;
}

//-----------------------------------------------------------------------------
void CellAndObjectIntersection::friend_removeFromCellList(CellAndObjectIntersection **pListHead)
{
#define DEBUG_ASSERTINLIST(c) \
	DEBUG_ASSERTCRASH((c)->m_prevCoi != NULL || (c)->m_nextCoi != NULL || *pListHead == (c), ("cell is not in list"));

	DEBUG_ASSERTINLIST(this);

	if (this->m_prevCoi)
	{
		DEBUG_ASSERTINLIST(this->m_prevCoi);
		DEBUG_ASSERTCRASH(*pListHead != this, ("bad linkage"));
		this->m_prevCoi->m_nextCoi = this->m_nextCoi;
	}
	else
	{
		DEBUG_ASSERTCRASH(*pListHead == this, ("bad linkage"));
		*pListHead = this->m_nextCoi;
	}

	if (this->m_nextCoi)
	{
		DEBUG_ASSERTINLIST(this->m_nextCoi);
		this->m_nextCoi->m_prevCoi = this->m_prevCoi;
	}

	this->m_prevCoi = NULL;
	this->m_nextCoi = NULL;

#undef DEBUG_ASSERTINLIST
}

//-----------------------------------------------------------------------------
void CellAndObjectIntersection::addCoverage(PartitionCell *cell, PartitionData *module)
{
	DEBUG_ASSERTCRASH(m_cell == NULL || m_cell == cell, ("mismatch"));
	DEBUG_ASSERTCRASH(m_module == NULL || m_module == module, ("mismatch"));

	if (m_module != NULL && m_module != module)
	{
		DEBUG_CRASH(("COI already in use by another module!"));
		return;
	}

	if (m_cell == NULL)
	{
		cell->friend_addToCellList(this);
		cell->addPlayerCoi(module->friend_getCountedPlayer());
		if (module->friend_isSightBlocker())
			cell->addSightBlockerCoi();
	}

	m_cell = cell;
	m_module = module;
	m_moduleIndex = module->friend_getModuleIndex();
}

//-----------------------------------------------------------------------------
void CellAndObjectIntersection::removeAllCoverage()
{
	if (m_module == NULL)
	{
		DEBUG_CRASH(("COI not in use"));
		return;
	}

	m_cell->friend_removeFromCellList(this);
	m_cell->removePlayerCoi(m_module->friend_getCountedPlayer());
	if (m_module->friend_isSightBlocker())
		m_cell->removeSightBlockerCoi();
	m_cell = NULL;
	m_module = NULL;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionCell::PartitionCell()
{
	//Added By Sadullah Nader
	//Initializations inserted
	m_cellX = m_cellY = 0;
	//
	m_firstCoiInCell = NULL;
	m_coiCount = 0;
	m_playerCoiMask = PLAYERMASK_NONE;
	m_sightBlockerCoiCount = 0;
	m_alwaysShrouded = FALSE;
#ifdef PM_CACHE_TERRAIN_HEIGHT
	m_loTerrainZ = HUGE_DIST;		// huge positive
	m_hiTerrainZ = -HUGE_DIST;	// huge negative
#endif
	/*
		You may be asking yourself: why do we model the shroud for all players,
		rather than just the local player? And the answer is: because this allows
		us to checksum these values for net games, to help prevent "shroud cheaters"
		(who use a trainer to disable the shroud on their system).
	*/
	for (int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		// Default is "passive shroud".  1,0.
		m_shroudLevel[i].m_currentShroud = 1;
		m_shroudLevel[i].m_activeShroudLevel = 0;
		m_airLookers[i] = 0;
		m_playerCoiCount[i] = 0;

		// default cash value is 0
		m_cashValue[i] = 0;

		// default threat value is 0
		m_threatValue[i] = 0;
	}
}

//-----------------------------------------------------------------------------
PartitionCell::~PartitionCell()
{
	DEBUG_ASSERTCRASH(m_firstCoiInCell == NULL && m_coiCount == 0, ("destroying a nonempty PartitionCell"));
	// but don't destroy the Cois; they don't belong to us
}

//-----------------------------------------------------------------------------
void PartitionCell::invalidateShroudedStatusForAllCois(Int playerIndex)
{
	for (CellAndObjectIntersection* coi = m_firstCoiInCell; coi; coi = coi->getNextCoi())
	{
		coi->getModule()->invalidateShroudedStatusForPlayer(playerIndex);
	}
}

//-----------------------------------------------------------------------------
/** Called only from the logic's own look and shroud edges, never from the local player's display
	* refresh, so every machine keeps the same memories on the same frame.  Only a cell leaving sight
	* can take the last of a structure out of view, so that is the one edge that remembers; shroud
	* laid over a cell nobody was looking at never makes a player remember a building they did not
	* see.  Shroud laid over all of it wipes the memory, as it wipes the ghost. */
//-----------------------------------------------------------------------------
void PartitionCell::updateSeenStructures(Int playerIndex, Bool wentOutOfSight)
{
	const Bool inSight = getShroudStatusForPlayer(playerIndex) == CELLSHROUD_CLEAR;
	for (CellAndObjectIntersection* coi = m_firstCoiInCell; coi; coi = coi->getNextCoi())
	{
		PartitionData *module = coi->getModule();
		Object *object = module->getObject();

		// a module holding only a ghost has no object left to remember
		if (object == NULL || !object->isKindOf(KINDOF_STRUCTURE) || object->isKindOf(KINDOF_ALWAYS_VISIBLE))
			continue;

		if (inSight || module->isFullyShroudedFor(playerIndex))
			object->forgetAsSeenBy(playerIndex);
		else if (wentOutOfSight && !module->isInSightOf(playerIndex))
			object->rememberAsSeenBy(playerIndex);
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::onShroudEdge(Int playerIndex, Bool wentOutOfSight)
{
	// On an edge trigger, tell all objects to think about their shroudedness
	invalidateShroudedStatusForAllCois( playerIndex );
	updateSeenStructures( playerIndex, wentOutOfSight );

	if( playerIndex == TheObserverCamera.getShroudPlayerIndex() )
	{
		// and if this is the local player, do the Client update.
		const CellShroudStatus shroud = getShroudStatusForPlayer( playerIndex );
		TheDisplay->setShroudLevel(m_cellX, m_cellY, shroud);
		TheRadar->setShroudLevel(m_cellX, m_cellY, shroud);
	}
}

//-----------------------------------------------------------------------------
Bool PartitionCell::countLooker(Int playerIndex)
{
	const CellShroudStatus oldShroud = getShroudStatusForPlayer( playerIndex );
	// The decreasing Algorithm: A 1 will go straight to -1, otherwise it just gets decremented
	m_shroudLevel[playerIndex].m_currentShroud = min( m_shroudLevel[playerIndex].m_currentShroud - 1, -1 );
	return oldShroud != getShroudStatusForPlayer( playerIndex );
}

//-----------------------------------------------------------------------------
void PartitionCell::addLooker(Int playerIndex)
{
	if( countLooker( playerIndex ) )
		onShroudEdge( playerIndex, FALSE );
}

//-----------------------------------------------------------------------------
Bool PartitionCell::uncountLooker(Int playerIndex)
{
	const CellShroudStatus oldShroud = getShroudStatusForPlayer( playerIndex );
	// the increasing Algorithm: a -1 goes up to min(1,activeLevel), otherwise it just gets incremented
	if( m_shroudLevel[playerIndex].m_currentShroud == -1 )
		m_shroudLevel[playerIndex].m_currentShroud = min( m_shroudLevel[playerIndex].m_activeShroudLevel, (Short)1 );
	else
	{
		DEBUG_ASSERTCRASH( m_shroudLevel[playerIndex].m_currentShroud < 0, ("Someone is RemoveLooker-ing on a cell that is not looked at.  This will make a permanent shroud blob.") );
		m_shroudLevel[playerIndex].m_currentShroud++;
	}
	return oldShroud != getShroudStatusForPlayer( playerIndex );
}

//-----------------------------------------------------------------------------
void PartitionCell::removeLooker(Int playerIndex)
{
	if( uncountLooker( playerIndex ) )
		onShroudEdge( playerIndex, TRUE );
}

//-----------------------------------------------------------------------------
void PartitionCell::addShrouder( Int playerIndex )
{
	const CellShroudStatus oldShroud = getShroudStatusForPlayer( playerIndex );
	// Increasing active shroud: activeLevel gets incremented, and CS is set to 1 if at zero
	// do the algorithm
	m_shroudLevel[playerIndex].m_activeShroudLevel++;
	if( m_shroudLevel[playerIndex].m_currentShroud == 0 )
	{
		m_shroudLevel[playerIndex].m_currentShroud = 1;
	}
	// a cell somebody looks at stays in sight, so this only ever turns fog to shroud
	if( oldShroud != getShroudStatusForPlayer( playerIndex ) )
		onShroudEdge( playerIndex, FALSE );
}

//-----------------------------------------------------------------------------
void PartitionCell::removeShrouder( Int playerIndex )
{
	// Decreasing active shroud: just decrement activeLevel.  This will never result in a client change.
	// Either it was passive shroud and is now active, or it was being looked at and still is.
	m_shroudLevel[playerIndex].m_activeShroudLevel--;
	DEBUG_ASSERTCRASH( m_shroudLevel[playerIndex].m_activeShroudLevel >= 0, ("Shroud generation has gone negative.  This can't happen.") );
}

//-----------------------------------------------------------------------------
/** Only an aircraft reads the air count, and only where the ground is not in sight; the objects here
	think again whenever the air over a cell comes into sight or goes out of it. */
Bool PartitionCell::countAirLooker( Int playerIndex )
{
	return m_airLookers[playerIndex]++ == 0;
}

//-----------------------------------------------------------------------------
Bool PartitionCell::uncountAirLooker( Int playerIndex )
{
	DEBUG_ASSERTCRASH( m_airLookers[playerIndex] > 0, ("uncountAirLooker on a cell nobody looks over") );
	return --m_airLookers[playerIndex] == 0;
}

//-----------------------------------------------------------------------------
//Bool PartitionCell::isShroudedForPlayer( Int playerIndex ) const
//{
	// There isn't an absolute answer.  This cell is only shrouded in regards to a person
//	return (m_shroudLevel[playerIndex].m_currentShroud == 1);
//}

//-----------------------------------------------------------------------------
CellShroudStatus PartitionCell::getShroudStatusForPlayer( Int playerIndex ) const
{
	// There are now three answers, but the question still requires "to whom"

	if( m_alwaysShrouded || m_shroudLevel[playerIndex].m_currentShroud == 1 )
		return CELLSHROUD_SHROUDED;
	else if( m_shroudLevel[playerIndex].m_currentShroud == 0 )
		return CELLSHROUD_FOGGED;// ie Nobody actively looking
	else
		return CELLSHROUD_CLEAR;
}

//-----------------------------------------------------------------------------
UnsignedInt PartitionCell::getThreatValue( Int playerIndex )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
		return m_threatValue[playerIndex];
	}
	return 0;
}

//-----------------------------------------------------------------------------
void PartitionCell::addThreatValue( Int playerIndex, UnsignedInt threatValue )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
#if defined(_DEBUG) && defined(DEBUG_CRASHING)	// only the assert reads it
		UnsignedInt oldThreatVal = m_threatValue[playerIndex];
		DEBUG_ASSERTCRASH(oldThreatVal <= oldThreatVal + threatValue, ("adding new threat value overflowed allotted storage."));
#endif
		m_threatValue[playerIndex] += threatValue;
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::removeThreatValue( Int playerIndex, UnsignedInt threatValue )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
#if defined(_DEBUG) && defined(DEBUG_CRASHING)	// only the assert reads it
		UnsignedInt oldThreatVal = m_threatValue[playerIndex];
		DEBUG_ASSERTCRASH(oldThreatVal >= oldThreatVal - threatValue, ("removing new threat value underflowed allotted storage."));
#endif
		m_threatValue[playerIndex] -= threatValue;
	}
}

//-----------------------------------------------------------------------------
UnsignedInt PartitionCell::getCashValue( Int playerIndex )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
		return m_cashValue[playerIndex];
	}
	return 0;
}

//-----------------------------------------------------------------------------
void PartitionCell::addCashValue( Int playerIndex, UnsignedInt cashValue )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
#if defined(_DEBUG) && defined(DEBUG_CRASHING)	// only the assert reads it
		UnsignedInt oldCashVal = m_cashValue[playerIndex];
		DEBUG_ASSERTCRASH(oldCashVal <= oldCashVal + cashValue, ("adding new cash value overflowed allotted storage."));
#endif
		m_cashValue[playerIndex] += cashValue;
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::removeCashValue( Int playerIndex, UnsignedInt cashValue )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT) {
#if defined(_DEBUG) && defined(DEBUG_CRASHING)	// only the assert reads it
		UnsignedInt oldCashVal = m_cashValue[playerIndex];
		DEBUG_ASSERTCRASH(oldCashVal >= oldCashVal - cashValue, ("removing new cash value underflowed allotted storage."));
#endif
		m_cashValue[playerIndex] -= cashValue;
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::friend_addToCellList(CellAndObjectIntersection *coi)
{
	if (coi)
	{
		coi->friend_addToCellList(&m_firstCoiInCell);
		++m_coiCount;
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::friend_removeFromCellList(CellAndObjectIntersection *coi)
{
	if (coi)
	{
		coi->friend_removeFromCellList(&m_firstCoiInCell);
		--m_coiCount;
	}
}

//-----------------------------------------------------------------------------
void PartitionCell::addPlayerCoi(Int playerIndex)
{
	if (playerIndex < 0)
		return;
	if (m_playerCoiCount[playerIndex]++ == 0)
		m_playerCoiMask |= playerIndexToMask( playerIndex );
}

//-----------------------------------------------------------------------------
void PartitionCell::removePlayerCoi(Int playerIndex)
{
	if (playerIndex < 0)
		return;
	DEBUG_ASSERTCRASH(m_playerCoiCount[playerIndex] > 0, ("player coi count underflow"));
	if (--m_playerCoiCount[playerIndex] == 0)
		m_playerCoiMask &= ~playerIndexToMask( playerIndex );
}

//-----------------------------------------------------------------------------
void PartitionCell::getCellCenterPos(Real& x, Real& y)
{
	ThePartitionManager->getCellCenterPos(m_cellX, m_cellY, x, y);
}

//-----------------------------------------------------------------------------
#ifdef _DEBUG
void PartitionCell::validateCoiList()
{
	CellAndObjectIntersection *nextCoi = 0, *prevCoi = 0;
	for (CellAndObjectIntersection *coi = getFirstCoiInCell(); coi; prevCoi = coi, coi = nextCoi)
	{
		nextCoi = coi->getNextCoi();
		DEBUG_ASSERTCRASH(coi->getPrevCoi() == prevCoi, ("coi link mismatch"));
		DEBUG_ASSERTCRASH(prevCoi == NULL || prevCoi->getNextCoi() == coi, ("coi link mismatch"));
		DEBUG_ASSERTCRASH((coi == getFirstCoiInCell()) == (prevCoi == NULL) , ("coi link mismatch"));
		DEBUG_ASSERTCRASH(nextCoi == NULL || nextCoi->getPrevCoi() == coi, ("coi link mismatch"));
	}
}
#endif

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void PartitionCell::crc( Xfer *xfer )
{

	xfer->xferUser(&m_shroudLevel, sizeof(ShroudLevel) * MAX_PLAYER_COUNT);
	xfer->xferUser(&m_cellX, sizeof(m_cellX));
	xfer->xferUser(&m_cellY, sizeof(m_cellY));

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void PartitionCell::xfer( Xfer *xfer )
{

	// version
	// 2: m_airLookers
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// xfer shroud data
	xfer->xferUser( &m_shroudLevel, sizeof( ShroudLevel ) * MAX_PLAYER_COUNT );

	if( version >= 2 )
		xfer->xferUser( &m_airLookers, sizeof( m_airLookers ) );

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void PartitionCell::loadPostProcess( void )
{

}  // end loadPostProcess

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionData::PartitionData()
{
	//DEBUG_LOG(("create pd %08lx\n",this));
	m_next = NULL;
	m_prev = NULL;
	m_moduleIndex = -1;
	m_dirtyPlace = -1;
	m_object = NULL;
	m_ghostObject = NULL;
	m_coiArrayCount = 0;
	m_coiArray = NULL;
	m_coiInUseCount = 0;
	m_doneFlag = 0;
	m_countedPlayer = -1;
	m_colliderTurn = 0;
	m_sightBlocker = FALSE;
	m_noCollide = FALSE;
	m_immobile = FALSE;
	m_wasInTheAir = FALSE;
	m_dirtyStatus = NOT_DIRTY;
	m_centerNext = NULL;
	m_centerPrev = NULL;
	m_centerCell = CENTER_NONE;
	m_lastCell = NULL;
	for (int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		m_everSeenByPlayer[i] = false;
		m_shroudedness[i] = OBJECTSHROUD_INVALID;
		m_shroudednessPrevious[i] = OBJECTSHROUD_INVALID;
	}
}

//-----------------------------------------------------------------------------
PartitionData::~PartitionData()
{
	//DEBUG_LOG(("toss pd for pd %08lx obj %08lx\n",this,m_object));
	removeAllTouchedCells();
	freeCoiArray();
	DEBUG_ASSERTCRASH(ThePartitionManager, ("ThePartitionManager is null"));
	if (ThePartitionManager)
	{
		if (isDirty())
			ThePartitionManager->removeFromDirtyModules(this);
		ThePartitionManager->unlinkCenter(this);
	}
}

//-----------------------------------------------------------------------------
Int PartitionData::getControllingPlayerIndex() const
{
	const Player* p = getObject()->getControllingPlayer();
	if (p)
	{
		Int playerIndex = p->getPlayerIndex();
		DEBUG_ASSERTCRASH(playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT, ("bad playerIndex"));
		return playerIndex;
	}

	DEBUG_CRASH(("this should never happen"));
	throw ERROR_BUG;
	return 0;
}

//-----------------------------------------------------------------------------
Bool PartitionData::isInSightOf(Int playerIndex)
{
	CellAndObjectIntersection* coi = m_coiArray;
	for (Int i = m_coiInUseCount; i; --i, ++coi)
	{
		if (coi->getCell()->getShroudStatusForPlayer(playerIndex) == CELLSHROUD_CLEAR)
			return TRUE;
	}
	return FALSE;
}

//-----------------------------------------------------------------------------
Bool PartitionData::isFullyShroudedFor(Int playerIndex)
{
	CellAndObjectIntersection* coi = m_coiArray;
	for (Int i = m_coiInUseCount; i; --i, ++coi)
	{
		if (coi->getCell()->getShroudStatusForPlayer(playerIndex) != CELLSHROUD_SHROUDED)
			return FALSE;
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
// only used to restore state after map border resizing and/or xfer!
void PartitionData::friend_setShroudednessPrevious(Int playerIndex, ObjectShroudStatus status) 
{
	m_shroudednessPrevious[playerIndex] = status;

	// if our status is anything but shrouded, assume we've never been seen by the player.
	m_everSeenByPlayer[playerIndex] = (status == OBJECTSHROUD_SHROUDED) ? false : true;

	// if we're already invalid, mark us as special-invalid.
#ifndef DISABLE_INVALID_PREVENTION
	if (m_shroudedness[playerIndex] == OBJECTSHROUD_INVALID)
		m_shroudedness[playerIndex] = OBJECTSHROUD_INVALID_BUT_PREVIOUS_VALID;
#endif
} 

//-----------------------------------------------------------------------------
ObjectShroudStatus PartitionData::getShroudedStatus(Int playerIndex)
{
	LOGIC_WINDOW_READ( WINDOW_SHROUD );
	// sanity
	DEBUG_ASSERTCRASH( playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT, 
										 ("PartitionData::getShroudedStatus - Invalid player index '%d'\n", playerIndex) );

	if (!ThePartitionManager->getUpdatedSinceLastReset()) 
	{
		// The shroud should be invalid until update has been called.
		// I'll set myself as invalid so the next time you ask I'll recompute.  (If I just return Invalid, then the old state will persist unfairly over a reset)
		invalidateShroudedStatusForPlayer(playerIndex);
		return m_shroudedness[playerIndex];
	}

	// answered before the cache, so no snapshot is taken and the site is not marked as seen: the
	// building that goes up there later is news to this player like any other. Only a plan nobody
	// has started can be hidden, so the relationship lookup waits until the Object is one. The
	// status bit goes first: Object_isAwaitingBuilder is false without it, and lives in another file.
	if (m_object && m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && Object_isAwaitingBuilder(m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION),
																					 m_object->getConstructionPercent()) &&
			Object_isPlanHiddenFrom(m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION),
															m_object->getConstructionPercent(),
															ThePlayerList->getNthPlayer(playerIndex)->getRelationship(m_object->getTeam())))
		return OBJECTSHROUD_SHROUDED;

#ifndef DISABLE_INVALID_PREVENTION
	if (m_shroudedness[playerIndex] == OBJECTSHROUD_INVALID || m_shroudedness[playerIndex] == OBJECTSHROUD_INVALID_BUT_PREVIOUS_VALID)
	{
		Bool updateShroudednessPrevious = (m_shroudedness[playerIndex] != OBJECTSHROUD_INVALID_BUT_PREVIOUS_VALID);
#else
	if (m_shroudedness[playerIndex] == OBJECTSHROUD_INVALID)
	{
#endif
		Int shroudedCells = 0;
		Int foggedCells = 0;
		// a hill or a roof hides the ground behind it, not the aircraft flying over it: whoever it can
		// see and shoot at sees it back
		const Bool inTheAir = m_object && m_object->isAirborneTarget();
		CellAndObjectIntersection* coi = m_coiArray;
		for (Int i = m_coiInUseCount; i; --i, ++coi)
		{
			if( inTheAir && coi->getCell()->isAirSeenByPlayer(playerIndex) )
				continue;
			const CellShroudStatus cellStatus = coi->getCell()->getShroudStatusForPlayer(playerIndex);
			if( cellStatus == CELLSHROUD_SHROUDED )
				++shroudedCells;
			else if( cellStatus == CELLSHROUD_FOGGED )
				++foggedCells;
		}

		if( m_coiInUseCount == 0 )
		{	m_shroudedness[playerIndex] = OBJECTSHROUD_SHROUDED;				// Stuff off the map have no COIs since they aren't in the PartitionCell range
			m_everSeenByPlayer[playerIndex] = false;	//force object as never seen by the player
		}
		else if( shroudedCells == m_coiInUseCount )
		{	m_shroudedness[playerIndex] = OBJECTSHROUD_SHROUDED;				// every cell I use is shrouded
			m_everSeenByPlayer[playerIndex] = false; //force object as never seen by the player
			if (m_ghostObject && m_shroudednessPrevious[playerIndex] == OBJECTSHROUD_FOGGED)
			{	//we are shrouding an area that used to be fogged so release our memory of what was there.
				m_ghostObject->freeSnapShot(playerIndex);
			}
		}
		else if( shroudedCells + foggedCells == m_coiInUseCount )
		{	
			m_shroudedness[playerIndex] = OBJECTSHROUD_FOGGED;	//object is visible but fogged.
			if (m_object && m_ghostObject)	//object does not exist for modules holding only GhostObjects
			{
				//fogged but may not be visible if faction unit or faction building that has not been seen before
				Player *player=ThePlayerList->getNthPlayer(playerIndex);
				if (player->getRelationship(m_object->getTeam()) == NEUTRAL)
				{	//anything neutral that moves around will not be rendered inside fog.
					if (!m_object->isKindOf(KINDOF_IMMOBILE))
						m_shroudedness[playerIndex] = OBJECTSHROUD_SHROUDED;
				}
				else	//Not neutral
				{	//enemy unit will always be shrouded unless it's a building that's already been seen by the player.  Fogged Mines are also always
					//shroued no matter what.
					if (!(m_object->isKindOf(KINDOF_IMMOBILE) && m_everSeenByPlayer[playerIndex]) || m_object->isKindOf(KINDOF_MINE))
						m_shroudedness[playerIndex] = OBJECTSHROUD_SHROUDED;
				}
				if (m_shroudedness[playerIndex] == OBJECTSHROUD_FOGGED)
				{	//successfully applied fog to object so check if we need to freeze it's state
					if (m_shroudednessPrevious[playerIndex] < OBJECTSHROUD_FOGGED)
					{	//object was not previously fogged but now is fogged.
						//need to record its current state so that it doesn't change
						//while fogged.
						m_ghostObject->snapShot(playerIndex);
					}
				}
			}
		}
		else if( shroudedCells == 0  &&  foggedCells == 0 )
		{	//Record that this object was seen by the player.  This info will be used to show fogged enemy faction buildings.
			m_everSeenByPlayer[playerIndex] = true;
			m_shroudedness[playerIndex] = OBJECTSHROUD_CLEAR;
			if (m_ghostObject && m_shroudednessPrevious[playerIndex] == OBJECTSHROUD_FOGGED)
			{	//object was previously fogged but now is visible so we no longer
				//need a ghost object.
				m_ghostObject->freeSnapShot(playerIndex);
			}
		}	// no cell I use has anything
		else
		{	//Record that this object was seen by the player.  This info will be used to show fogged enemy faction buildings.
			m_everSeenByPlayer[playerIndex] = true;
			m_shroudedness[playerIndex] = OBJECTSHROUD_PARTIAL_CLEAR;		// I am at least partially clear otherwise
			if (m_ghostObject && m_shroudednessPrevious[playerIndex] == OBJECTSHROUD_FOGGED)
			{	//object was previously fogged but now is visible so we no longer
				//need a ghost object.
				m_ghostObject->freeSnapShot(playerIndex);
			}
		}
#ifndef DISABLE_INVALID_PREVENTION
 		if (m_coiInUseCount && updateShroudednessPrevious) 
		{	
#else
 		if (m_coiInUseCount) 
		{	
#endif
			//only remember the previous state of objects actually on the map.
 			m_shroudednessPrevious[playerIndex] = m_shroudedness[playerIndex];
		}
	}

	return m_shroudedness[playerIndex];
}

//-----------------------------------------------------------------------------
#ifndef DISABLE_INVALID_PREVENTION
#error peekShroudedStatus follows getShroudedStatus with DISABLE_INVALID_PREVENTION; follow the other path too before turning it off
#endif
/* getShroudedStatus's answer, branch for branch, with every write left out: what it stores in the
	 cache is what it returns, so the peek returns that and stores nothing. */
ObjectShroudStatus PartitionData::peekShroudedStatus(Int playerIndex) const
{
	if (!ThePartitionManager->getUpdatedSinceLastReset())
		return OBJECTSHROUD_INVALID;

	if (m_object && m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && Object_isAwaitingBuilder(m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION),
																					 m_object->getConstructionPercent()) &&
			Object_isPlanHiddenFrom(m_object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION),
															m_object->getConstructionPercent(),
															ThePlayerList->getNthPlayer(playerIndex)->getRelationship(m_object->getTeam())))
		return OBJECTSHROUD_SHROUDED;

	// INVALID_BUT_PREVIOUS_VALID is no answer either: getShroudedStatus works it out again, and a load
	// leaves it on whatever partition data the client's ghosts give their previous status to
	if (m_shroudedness[playerIndex] != OBJECTSHROUD_INVALID && m_shroudedness[playerIndex] != OBJECTSHROUD_INVALID_BUT_PREVIOUS_VALID)
		return m_shroudedness[playerIndex];

	Int shroudedCells = 0;
	Int foggedCells = 0;
	const Bool inTheAir = m_object && m_object->isAirborneTarget();
	const CellAndObjectIntersection *coi = m_coiArray;
	for (Int i = m_coiInUseCount; i; --i, ++coi)
	{
		PartitionCell *cell = const_cast<CellAndObjectIntersection *>(coi)->getCell();
		if( inTheAir && cell->isAirSeenByPlayer(playerIndex) )
			continue;
		const CellShroudStatus cellStatus = cell->getShroudStatusForPlayer(playerIndex);
		if( cellStatus == CELLSHROUD_SHROUDED )
			++shroudedCells;
		else if( cellStatus == CELLSHROUD_FOGGED )
			++foggedCells;
	}

	if( m_coiInUseCount == 0 || shroudedCells == m_coiInUseCount )
		return OBJECTSHROUD_SHROUDED;
	if( shroudedCells + foggedCells == m_coiInUseCount )
	{
		if (m_object && m_ghostObject)
		{
			Player *player = ThePlayerList->getNthPlayer(playerIndex);
			if (player->getRelationship(m_object->getTeam()) == NEUTRAL)
			{
				if (!m_object->isKindOf(KINDOF_IMMOBILE))
					return OBJECTSHROUD_SHROUDED;
			}
			else if (!(m_object->isKindOf(KINDOF_IMMOBILE) && m_everSeenByPlayer[playerIndex]) || m_object->isKindOf(KINDOF_MINE))
				return OBJECTSHROUD_SHROUDED;
		}
		return OBJECTSHROUD_FOGGED;
	}
	if( shroudedCells == 0 && foggedCells == 0 )
		return OBJECTSHROUD_CLEAR;
	return OBJECTSHROUD_PARTIAL_CLEAR;
}

//-----------------------------------------------------------------------------
void PartitionData::removeAllTouchedCells()
{
	CellAndObjectIntersection *coi = m_coiArray;
	for (Int i = m_coiArrayCount; i > 0; --i, ++coi)
	{
		if (coi->getModule())
		{
			DEBUG_ASSERTCRASH(coi->getModule() == this, ("coi uses wrong module"));
			coi->removeAllCoverage();
			DEBUG_ASSERTCRASH(!coi->getModule(), ("coi should no longer be in use"));
			--m_coiInUseCount;
		}
	}
	DEBUG_ASSERTCRASH(m_coiInUseCount == 0, ("hmm, coi count mismatch"));
}

// -----------------------------------------------------------------------------
template <class Visit>
static void visitCellsOfRect(Real centerX, Real centerY, Real halfsizeX, Real halfsizeY, Real angle, Visit visit)
{
	// Every cell the turned rect overlaps, edges and corners included: a cell of the rect's bounding
	// box is kept unless one of the rect's own two axes separates them (the bounding box settles the
	// world axes).  EA sampled every half cell from one corner and stopped short of the far major
	// and minor edges, so a strip up to half a cell wide on two sides shared no cell with what stood
	// there and the pair was never tested.  calcMaxCoiForShape's box count covers the bounding box,
	// since it is never wider than the diagonal.
	const Real c = (Real)Cos(angle);
	const Real s = (Real)Sin(angle);
	const Real absC = (Real)fabs(c);
	const Real absS = (Real)fabs(s);
	const Real boundX = halfsizeX*absC + halfsizeY*absS;
	const Real boundY = halfsizeX*absS + halfsizeY*absC;
	// a cell's half size projected on either of the rect's axes
	const Real cellReach = ThePartitionManager->getCellSize() * 0.5f * (absC + absS);

	Int minCellX, minCellY, maxCellX, maxCellY;
	ThePartitionManager->worldToCell(centerX - boundX, centerY - boundY, &minCellX, &minCellY);
	ThePartitionManager->worldToCell(centerX + boundX, centerY + boundY, &maxCellX, &maxCellY);

	for (Int y = minCellY; y <= maxCellY; ++y)
	{
		for (Int x = minCellX; x <= maxCellX; ++x)
		{
			PartitionCell *cell = ThePartitionManager->getCellAt(x, y);	// might be null if off the edge
			if (cell == NULL)
				continue;

			Real cellCenterX, cellCenterY;
			ThePartitionManager->getCellCenterPos(x, y, cellCenterX, cellCenterY);
			const Real dx = cellCenterX - centerX;
			const Real dy = cellCenterY - centerY;
			if ((Real)fabs(dx*c + dy*s) > halfsizeX + cellReach || (Real)fabs(dy*c - dx*s) > halfsizeY + cellReach)
				continue;
			visit(cell);
		}
	}
}

// -----------------------------------------------------------------------------
// EA drew a midpoint-circle outline and filled its spans, in whole cells: it claimed cells the object
// does not reach and missed cells it does, most visibly for radii of about 20 to 40 (one to two
// cells).  This keeps a cell if the circle overlaps the cell's square at all.
template <class Visit>
static void visitCellsOfCircle(Real centerX, Real centerY, Real radius, Visit visit)
{
	Int minCellX, minCellY, maxCellX, maxCellY;
	ThePartitionManager->worldToCell(centerX - radius, centerY - radius, &minCellX, &minCellY);
	ThePartitionManager->worldToCell(centerX + radius, centerY + radius, &maxCellX, &maxCellY);

	const Real halfCell = ThePartitionManager->getCellSize() * 0.5f;

	for (Int x = minCellX; x <= maxCellX; ++x)
	{
		for (Int y = minCellY; y <= maxCellY; ++y)
		{
			PartitionCell *cell = ThePartitionManager->getCellAt(x, y);
			if (cell == NULL)
				continue;

			Real cellCenterX, cellCenterY;
			ThePartitionManager->getCellCenterPos(x, y, cellCenterX, cellCenterY);

			// distance from the circle's center to the closest point of the cell's square
			Real dx = (Real)fabs(centerX - cellCenterX) - halfCell;
			Real dy = (Real)fabs(centerY - cellCenterY) - halfCell;
			if (dx < 0.0f)
				dx = 0.0f;
			if (dy < 0.0f)
				dy = 0.0f;

			// touching counts, so a circle of radius 0 still keeps its own cell, as EA's fill did
			if (sqr(dx) + sqr(dy) <= sqr(radius))
				visit(cell);
		}
	}
}

// -----------------------------------------------------------------------------
/** At most four cells, so no question which of them the shape reaches. */
template <class Visit>
static void visitCellsOfSmall(Real centerX, Real centerY, Real radius, Visit visit)
{
	Real halfCellSize = ThePartitionManager->getCellSize() * 0.5f;
	if (radius > halfCellSize)
	{
		DEBUG_CRASH(("object is too large to use a 'small' geometry, truncating size to cellsize\n"));
		radius = halfCellSize;
	}

	Int cx1, cy1, cx2, cy2;
	ThePartitionManager->worldToCell(centerX - radius, centerY - radius, &cx1, &cy1);
	ThePartitionManager->worldToCell(centerX + radius, centerY + radius, &cx2, &cy2);

	DEBUG_ASSERTCRASH(absInt(cx2-cx1)<=1,("bad cx"));
	DEBUG_ASSERTCRASH(absInt(cy2-cy1)<=1,("bad cy"));

	for (Int x = cx1; x <= cx2; x++)
	{
		for (Int y = cy1; y <= cy2; y++)
		{
			PartitionCell *cell = ThePartitionManager->getCellAt(x, y);
			if (cell)
				visit(cell);
		}
	}
}

// -----------------------------------------------------------------------------
template <class Visit>
void PartitionData::visitCells(const Footprint &footprint, Visit visit)
{
	const Coord3D &pos = footprint.m_pos;
	if (footprint.m_isSmall)
		visitCellsOfSmall(pos.x, pos.y, footprint.m_majorRadius, visit);
	else if (footprint.m_geom == GEOMETRY_BOX)
		visitCellsOfRect(pos.x, pos.y, footprint.m_majorRadius, footprint.m_minorRadius, footprint.m_angle, visit);
	else
		visitCellsOfCircle(pos.x, pos.y, footprint.m_majorRadius, visit);
}

// -----------------------------------------------------------------------------
PartitionData::Footprint PartitionData::getFootprint() const
{
	DEBUG_ASSERTCRASH(m_object != NULL || m_ghostObject != NULL, ("must be attached to an Object here 1"));

	Footprint footprint;
	if (m_object)
	{
		const GeometryInfo &geometry = m_object->getGeometryInfo();
		footprint.m_geom = geometry.getGeomType();
		footprint.m_isSmall = geometry.getIsSmall();
		footprint.m_pos = *m_object->getPosition();
		footprint.m_angle = m_object->getOrientation();
		footprint.m_majorRadius = geometry.getMajorRadius();
		footprint.m_minorRadius = geometry.getMinorRadius();
	}
	else
	{
		footprint.m_geom = m_ghostObject->getGeometryType();
		footprint.m_isSmall = m_ghostObject->getGeometrySmall();
		footprint.m_pos = *m_ghostObject->getParentPosition();
		footprint.m_angle = m_ghostObject->getParentAngle();
		footprint.m_majorRadius = m_ghostObject->getGeometryMajorRadius();
		footprint.m_minorRadius = m_ghostObject->getGeometryMinorRadius();
	}
	return footprint;
}

// -----------------------------------------------------------------------------
static const PartitionCell *cellUnder(const Coord3D &pos)
{
	Int cellX, cellY;
	ThePartitionManager->worldToCell(pos.x, pos.y, &cellX, &cellY);
	return ThePartitionManager->getCellAt(cellX, cellY);
}

// -----------------------------------------------------------------------------
static Int controllingPlayerIndexOf(const Object *obj)
{
	const Player *player = obj ? obj->getControllingPlayer() : NULL;
	return player ? player->getPlayerIndex() : -1;
}

// -----------------------------------------------------------------------------
Bool PartitionData::isInItsCells() const
{
	if (m_object == NULL || controllingPlayerIndexOf(m_object) != m_countedPlayer)
		return FALSE;
	const Footprint footprint = getFootprint();
	if (cellUnder(footprint.m_pos) != m_lastCell)
		return FALSE;

	Int met = 0;
	Bool same = TRUE;
	visitCells(footprint, [&](PartitionCell *cell)
	{
		same = same && met < m_coiInUseCount && m_coiArray[met].getCell() == cell;
		++met;
	});
	return same && met == m_coiInUseCount;
}

//-----------------------------------------------------------------------------
void PartitionData::noteBodyInCells()
{
	// a ghost touches nobody
	if (m_object == NULL)
		return;
	const Coord3D *pos = m_object->getPosition();
	const Real radius = m_object->getGeometryInfo().getBoundingCircleRadius();
	for (Int i = 0; i < m_coiInUseCount; ++i)
		m_coiArray[i].noteBody(pos->x, pos->y, radius);
}

//-----------------------------------------------------------------------------
Bool PartitionData::collidesWith(const PartitionData *that, CollideLocAndNormal *cinfo) const
{
	const Object *thisObj = this->getObject();
	const Object *thatObj = that->getObject();

	// the kind, read once in attachToObject, since the template never changes
	if( this->m_noCollide  ||  that->m_noCollide )
		return FALSE; // A collision extent of zero size is still a point and can collide, but we don't always want to.

	// invariant for all geometries: first do z collision check.  Most pairs a crowd makes end here,
	// so the two CollideInfo copies wait until they are needed.
	// No swept test: a pair is tested where both stand this tick, so a mover stepping further than a
	// thin box is wide passes it (at speed 150 a tick is 1.5 retail steps).  Ground units are kept
	// off walls by the pathfinder; this reaches thrown things.  A fix needs the last position here.
	const GeometryInfo& thisGeomInfo = thisObj->getGeometryInfo();
	const GeometryInfo& thatGeomInfo = thatObj->getGeometryInfo();
	if (zRangesOverlap(thisObj->getPosition(), thisGeomInfo, thatObj->getPosition(), thatGeomInfo))
	{
		CollideInfo thisInfo(thisObj->getPosition(), thisGeomInfo, thisObj->getOrientation());
		CollideInfo thatInfo(thatObj->getPosition(), thatGeomInfo, thatObj->getOrientation());

		GeometryType thisGeom = thisGeomInfo.getGeomType();
		GeometryType thatGeom = thatGeomInfo.getGeomType();

		//
		// NOTE: This assumes geometry enumerations that start at GEOMETRY_FIRST AND depends on the
		// order in which they appear in the enum list
		//
		CollideTestProc collideProc = theCollideTestProcs[ (thisGeom - GEOMETRY_FIRST) * GEOMETRY_NUM_TYPES + (thatGeom - GEOMETRY_FIRST) ];
		return (*collideProc)(&thisInfo, &thatInfo, cinfo);
	}
	else
	{
		// no z-intersection -> no collision.
		return false;
	}
}

//-----------------------------------------------------------------------------
/* See if thisObj collides with geom at pos & angle. */
Bool PartitionManager::geomCollidesWithGeom(const Coord3D* pos1, 
		const GeometryInfo& geom1,
		Real angle1,
		const Coord3D* pos2, 
		const GeometryInfo& geom2,
		Real angle2) const
{
	CollideInfo thisInfo(pos1, geom1, angle1);
	CollideInfo thatInfo(pos2, geom2, angle2);

	// invariant for all geometries: first do z collision check.
	if (zRangesOverlap(pos1, geom1, pos2, geom2))
	{
		GeometryType thisGeom = geom1.getGeomType();
		GeometryType thatGeom = geom2.getGeomType();

		//
		// NOTE: This assumes geometry enumerations that start at GEOMETRY_FIRST AND depends on the
		// order in which they appear in the enum list
		//
		CollideTestProc collideProc = theCollideTestProcs[ (thisGeom - GEOMETRY_FIRST) * GEOMETRY_NUM_TYPES + (thatGeom - GEOMETRY_FIRST) ];
		CollideLocAndNormal cloc;
		return (*collideProc)(&thisInfo, &thatInfo, &cloc);
	}
	else
	{
		// no z-intersection -> no collision.
		return false;
	}
}

//-----------------------------------------------------------------------------
void PartitionData::updateCellsTouched()
{
	Object *obj = getObject();
	const Footprint footprint = getFootprint();

	removeAllTouchedCells();
	refreshCountedPlayer();
	visitCells(footprint, [this](PartitionCell *cell)
	{
		DEBUG_ASSERTCRASH(m_coiInUseCount < m_coiArrayCount, ("not enough cois allocated for this object"));
		if (m_coiInUseCount < m_coiArrayCount)
			m_coiArray[m_coiInUseCount++].addCoverage(cell, this);
	});
	noteBodyInCells();

	const PartitionCell *currentCell = cellUnder( footprint.m_pos );
	if(obj && currentCell != m_lastCell )
	{
		// To not expose PartitionCells, he will think in terms of points.  He will
		// unlook at a point and look at the new point.  We do the rounding and the
		// changing into PartitionCells
		if( !ThePartitionManager->isKeepingCellsFromSave() )
			obj->onPartitionCellChange();
		m_lastCell = currentCell;
	}

	// if we have moved, our shroudedness status might be different for all players,
	// so it must all be invalidated.
	invalidateShroudedStatusForAllPlayers();
	m_wasInTheAir = obj && obj->isAirborneTarget();

#ifdef INTENSE_DEBUG
	for (Int i = 0; i < m_coiInUseCount; i++)
	{
		for (Int j = 0; j < i; j++)
		{
			if (m_coiArray[i].getCell() == m_coiArray[j].getCell())
			{
				DEBUG_CRASH(("dup cells in COI array, this is bad"));
			}
		}
	}
#endif

}

//-----------------------------------------------------------------------------
/** Each cell counts the COIs of every player's Objects so a search for one side's units can pass
	over cells holding none of them. The count follows this module's m_countedPlayer, never the
	Object directly, so taking a COI out always undoes what putting it in did; a capture, a defection
	or a team handed to another player moves the counts here before anything can search. */
void PartitionData::refreshCountedPlayer()
{
	const Int newPlayer = controllingPlayerIndexOf(m_object);
	if (newPlayer == m_countedPlayer)
		return;

	CellAndObjectIntersection *coi = m_coiArray;
	for (Int i = m_coiArrayCount; i > 0; --i, ++coi)
	{
		if (coi->getModule())
		{
			coi->getCell()->removePlayerCoi(m_countedPlayer);
			coi->getCell()->addPlayerCoi(newPlayer);
		}
	}
	m_countedPlayer = newPlayer;
}

//-----------------------------------------------------------------------------
void PartitionData::invalidateShroudedStatusForPlayer(Int playerIndex)
{ 
#ifndef DISABLE_INVALID_PREVENTION
	if (m_shroudedness[playerIndex] != OBJECTSHROUD_INVALID && m_shroudedness[playerIndex] != OBJECTSHROUD_INVALID_BUT_PREVIOUS_VALID)
#endif
		m_shroudedness[playerIndex] = OBJECTSHROUD_INVALID;
}

//-----------------------------------------------------------------------------
void PartitionData::invalidateShroudedStatusForAllPlayers() 
{ 
	for (Int i = 0; i < MAX_PLAYER_COUNT; i++) 
	{
		invalidateShroudedStatusForPlayer(i);
	}
}

#if defined(_DEBUG) || defined(_INTERNAL)
static AsciiString theObjName;
#endif

//-----------------------------------------------------------------------------
Int PartitionData::calcMaxCoiForShape(GeometryType geom, Real majorRadius, Real minorRadius, Bool isSmall)
{
	Int result;


  // THis is commented out, since some cases od big extets labeled small seem to be escaping.
  //M Lorenzen 8/26/03
//	if (isSmall)
//	{
//		#if defined(_DEBUG) || defined(_INTERNAL)
//		Int chk = calcMaxCoiForShape(geom, majorRadius, minorRadius, false);
//		DEBUG_ASSERTCRASH(chk <= 4, ("Small objects should be <= 4 cells, but I calced %s as %d\n",theObjName.str(),chk));
//		#endif
//		result = 4;
//	}
//	else
	{
		switch(geom)
		{
			case GEOMETRY_SPHERE:
			case GEOMETRY_CYLINDER:
			{
				// note that majorRadius is a radius, not a diameter.
				// this actually allocates a few too many, but that's ok.
				// (a span of 2r touches at most ceil(2r / cell) + 1 cells a side, so this covers
				// doCircleFillPrecise; EA fell through to the box count here and over-allocated)
				Int cells = ThePartitionManager->worldToCellDist(majorRadius*2) + 1;
				result = cells * cells;
				break;
			}
			case GEOMETRY_BOX:
			default:
			{
				Real diagonal = (Real)(sqrtf(majorRadius*majorRadius + minorRadius*minorRadius));
				Int cells = ThePartitionManager->worldToCellDist(diagonal*2) + 1;
				result = cells * cells;
				break;
			}
		};
	}
	if (result < 4)
		result = 4;
	return result;
}

//-----------------------------------------------------------------------------
Int PartitionData::calcMaxCoiForObject()
{
	Object *obj = getObject();
	DEBUG_ASSERTCRASH(obj != NULL, ("must be attached to an Object here 2"));
	
	GeometryType geom = obj->getGeometryInfo().getGeomType();
	Real majorRadius = obj->getGeometryInfo().getMajorRadius();
	Real minorRadius = obj->getGeometryInfo().getMinorRadius();
	Bool isSmall = obj->getGeometryInfo().getIsSmall();
#if defined(_DEBUG) || defined(_INTERNAL)
theObjName = obj->getTemplate()->getName();
#endif
	return calcMaxCoiForShape(geom, majorRadius, minorRadius, isSmall);
}

//-----------------------------------------------------------------------------
void PartitionData::prefetchHotFields() const
{
	prefetchSpan(this, &m_centerCell);
	prefetchLine(&m_lastCell);
}

//-----------------------------------------------------------------------------
void PartitionData::makeDirty(Bool needToUpdateCells)
{
	//DEBUG_LOG(("makeDirty for pd %08lx obj %08lx\n",this,m_object));
	if (!isDirty())
	{
		m_dirtyStatus = NEED_COLLISION_CHECK;
		ThePartitionManager->addToDirtyModules(this);
	}
	// a module already in the list may be in there for a half update
	if (needToUpdateCells)
		m_dirtyStatus = NEED_CELL_UPDATE_AND_COLLISION_CHECK;
}

//-----------------------------------------------------------------------------
void PartitionData::allocCoiArray()
{
	DEBUG_ASSERTCRASH(m_coiArrayCount == 0 && m_coiArray == NULL, ("hmm, coi should probably be null here"));
	DEBUG_ASSERTCRASH(m_coiInUseCount == 0, ("hmm, coi count mismatch"));
	m_coiArrayCount = calcMaxCoiForObject();
	m_coiArray = MSGNEW("PartitionManager_COI") CellAndObjectIntersection[m_coiArrayCount];	// may throw!
	m_coiInUseCount = 0;
	makeDirty(true);
}

//-----------------------------------------------------------------------------
void PartitionData::freeCoiArray()
{
	delete [] m_coiArray;	// yes, it's OK to call this on null...
	m_coiArray = NULL;
	m_coiArrayCount = 0;
	m_coiInUseCount = 0;
	makeDirty(true);
}

//-----------------------------------------------------------------------------
/** The intersections are counted from the geometry an object registers with.  A load registers every
	* object with its template's and reads its own after: a GLA rebuild hole, which takes the size of the
	* building it replaces, came back able to stand in only as many cells as the bare hole, kept no record
	* of the rest, and a sighting saw over it there. */
void PartitionData::resizeCoisForGeometry( void )
{
	if( m_object == NULL || calcMaxCoiForObject() == m_coiArrayCount )
		return;
	removeAllTouchedCells();
	freeCoiArray();
	allocCoiArray();	// may throw!
}

//-----------------------------------------------------------------------------
void PartitionData::attachToObject(Object* object)
{

	// remember who contains us
	m_object = object;

	// what sightBlockingHeight looks for; an Object's template, and so its kinds, never changes
	m_sightBlocker = object->isKindOf(KINDOF_STRUCTURE) || object->isKindOf(KINDOF_SHRUBBERY);
	m_noCollide = object->isKindOf(KINDOF_NO_COLLIDE);
	m_immobile = object->isKindOf(KINDOF_IMMOBILE);

	// we only snapshot things that are immobile and have something to draw.  Don't need ghostobjects for others.
	if (object->isKindOf(KINDOF_IMMOBILE))
	{	const ThingTemplate *tmplate=object->getTemplate();
		const ModuleInfo &drawMod=tmplate->getDrawModuleInfo();
		//Objects with default draw modules usually don't need ghostobjects so skip them to save memory.
		Bool makeGhostObject=TRUE;
		for (Int i=0; i<drawMod.getCount(); i++)
		{
			if (strcmp(drawMod.getNthName(i).str(),"W3DDefaultDraw") == 0)
			{	makeGhostObject=FALSE;
				break;
			}
		}
		if (makeGhostObject)
			m_ghostObject = TheGhostObjectManager->addGhostObject(object, this);
	}

	//DEBUG_LOG(("attach pd for pd %08lx obj %08lx\n",this,m_object));

	// (re)calc maxCoi and (re)alloc cois
	DEBUG_ASSERTCRASH(m_coiArrayCount == 0 && m_coiArray == NULL, ("hmm, coi should probably be null here"));
	DEBUG_ASSERTCRASH(m_coiInUseCount == 0, ("hmm, coi count mismatch"));
	freeCoiArray();
	allocCoiArray();	// may throw!

	if (object)
		object->friend_setPartitionData(this);
	makeDirty(true);
}

//-----------------------------------------------------------------------------
void PartitionData::detachFromObject()
{
	// this is a little hokey... if we are in the midst of processing the contact
	// list, we have to ensure that any potential collisions get removed from that
	// list, since we are about to go bye-bye. ugly, but effective. (srj)
	//
	// note 2: we used to do this in our dtor, but it's too late then, since we require
	// our Object to still be present in order to figure out what to remove.
	// so do it here, since detaching it should nuke it from the obj list anyway. (srj)
	if (TheContactList)
		TheContactList->removeSpecificPartitionData(this);

	if (m_object)
		m_object->friend_setPartitionData(NULL);
	removeAllTouchedCells();
	freeCoiArray();

	//DEBUG_LOG(("detach pd for pd %08lx obj %08lx\n",this,m_object));

	// no longer attached to object
	m_object = NULL;
	TheGhostObjectManager->removeGhostObject(m_ghostObject);
	m_ghostObject = NULL;
}

//-----------------------------------------------------------------------------
void PartitionData::attachToGhostObject(GhostObject* object)
{

	// remember who contains us
	m_object = NULL;	//it's only attached to a ghost object, no parent object.
	m_ghostObject = object;

	// (re)calc maxCoi and (re)alloc cois
	DEBUG_ASSERTCRASH(m_coiArrayCount == 0 && m_coiArray == NULL, ("hmm, coi should probably be null here"));
	DEBUG_ASSERTCRASH(m_coiInUseCount == 0, ("hmm, coi count mismatch"));
	freeCoiArray();

	m_coiArrayCount = calcMaxCoiForShape(object->getGeometryType(), object->getGeometryMajorRadius(), object->getGeometryMinorRadius(),object->getGeometrySmall());
	m_coiArray = MSGNEW("PartitionManager_COI") CellAndObjectIntersection[m_coiArrayCount];	// may throw!
	m_coiInUseCount = 0;
	makeDirty(true);

	if (m_ghostObject)
		m_ghostObject->updateParentObject(NULL,this);
}

//-----------------------------------------------------------------------------
void PartitionData::detachFromGhostObject(void)
{
	// this is a little hokey... if we are in the midst of processing the contact
	// list, we have to ensure that any potential collisions get removed from that
	// list, since we are about to go bye-bye. ugly, but effective. (srj)
	//
	// note 2: we used to do this in our dtor, but it's too late then, since we require
	// our Object to still be present in order to figure out what to remove.
	// so do it here, since detaching it should nuke it from the obj list anyway. (srj)
	if (TheContactList)
		TheContactList->removeSpecificPartitionData(this);

	removeAllTouchedCells();
	freeCoiArray();

	//DEBUG_LOG(("detach pd for pd %08lx obj %08lx\n",this,m_object));

	// no longer attached to object
	m_object = NULL;
	m_ghostObject = NULL;
}



//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
void PartitionContactList::startTick( Int moduleCount )
{
	m_colliders.clear();
	m_chunkCounts.clear();
	m_firstTurn = m_nextTurn;
	m_nextTurn += moduleCount;
}

//-----------------------------------------------------------------------------
/** A structure, or a unit whose AI is not moving and whose body has no velocity.  A wreck is not at
	* rest: physics bounces it off what it meets. */
static Bool isAtRest( const Object *obj )
{
	if( obj->isKindOf( KINDOF_IMMOBILE ) )
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	const PhysicsBehavior *physics = obj->getPhysics();
	if( ai == NULL || physics == NULL || ai->isMoving() || ai->isWaitingForPath() || obj->isEffectivelyDead() )
		return FALSE;
	const Coord3D *velocity = physics->getVelocity();
	return velocity->x == 0.0f && velocity->y == 0.0f && velocity->z == 0.0f;
}

//-----------------------------------------------------------------------------
/** Two units standing on top of each other: processCollision moves one aside, but not while it is
	* busy or using an ability, so the pair has to keep coming back until it can. */
static Bool isStackedOn( const Object *obj, const Object *other )
{
	const Real dx = obj->getPosition()->x - other->getPosition()->x;
	const Real dy = obj->getPosition()->y - other->getPosition()->y;
	return dx*dx + dy*dy < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.25f;
}

//-----------------------------------------------------------------------------
/** Two at rest against each other, of a pair nothing but physics answers for.  Physics hands it to the
	* AI, which pushes nobody who is not moving (AIUpdateInterface::processCollision), so touching again
	* next tick does nothing at all.  Re-dirtied, a parked pair came back every tick for the rest of the
	* match to be told so, 0.7 ms of gxcompare's idle tick.  The pair is seen again the moment either is
	* dirtied by anything else, and a unit that bumps into it is dirty because it moves, so a parked tank
	* is still pushed when something hits it. */
static Bool isSettledContact( const Object *obj, const Object *other )
{
	return isAtRest(obj) && isAtRest(other) && !isStackedOn(obj, other);
}

//-----------------------------------------------------------------------------
/** No touch is reported between the two, however they stand. */
static Bool passThroughEachOther( const Object *obj, const Object *other )
{
	return obj->testStatus( OBJECT_STATUS_NO_COLLISIONS ) || other->testStatus( OBJECT_STATUS_NO_COLLISIONS )
		// an Art of Defense wave walks through its own: nothing pushed, nothing blocked
		|| (TheAodDirector != NULL && TheAodDirector->passesThrough( obj, other ));
}


//-----------------------------------------------------------------------------
/** For a job: fills in the CrowdBody of one place in the module array. */
void PartitionContactList::describeBodyJob( Int index, void *context )
{
	const Int MODULES_AHEAD = 12;
	const Int OBJECTS_AHEAD = 8;
	const Int AI_AHEAD = 4;
	const std::vector<PartitionData *> &modules = ThePartitionManager->m_moduleArray;
	const auto objectAhead = [&modules, index](Int ahead)
	{
		const PartitionData *module = index + ahead < (Int)modules.size() ? modules[index + ahead] : NULL;
		return module ? module->m_object : NULL;
	};
	if (index + MODULES_AHEAD < (Int)modules.size())
		prefetchSpan(&modules[index + MODULES_AHEAD]->m_object, &modules[index + MODULES_AHEAD]->m_colliderTurn);
	if (const Object *obj = objectAhead(OBJECTS_AHEAD))
		obj->prefetchHotFields();
	if (const Object *obj = objectAhead(AI_AHEAD); obj != NULL && obj->getAI() != NULL)
		obj->getAI()->prefetchCrowdFields();

	PartitionContactList &list = *static_cast<PartitionContactList *>(context);
	CrowdBody &body = list.m_crowdBodies[index];
	body.m_isOrdinary = FALSE;
	body.m_turn = NO_TURN;
	const PartitionData *module = modules[index];
	if (module == NULL)
		return;
	if (module->m_colliderTurn >= list.m_firstTurn)
		body.m_turn = (Int)(module->m_colliderTurn - list.m_firstTurn);
	const Object *obj = module->m_object;
	// an Art of Defense wave has rules of its own (passThroughEachOther)
	if (obj == NULL || TheAodDirector->isActive() || !obj->isOrdinaryInCrowd())
		return;

	body.m_isOrdinary = TRUE;
	body.m_x = obj->getPosition()->x;
	body.m_y = obj->getPosition()->y;
	body.m_radius = obj->getGeometryInfo().getBoundingCircleRadius();
	body.m_team = obj->getTeam();
	body.m_isMoving = obj->getAI()->isMoving();
	body.m_isAtRest = isAtRest(obj);
	body.m_isVehicle = obj->isKindOf(KINDOF_VEHICLE);
	body.m_isSoldier = obj->isKindOf(KINDOF_INFANTRY) && !body.m_isVehicle;
	body.m_canCrush = obj->getCrusherLevel() != 0;
}

//-----------------------------------------------------------------------------
/** TRUE too where nothing but the other's armour stops it: such a pair is for Object::getTouchEffect. */
Bool PartitionContactList::wouldCrush( const CrowdBody &driver, const CrowdBody &other )
{
	return driver.m_canCrush && driver.m_team->getRelationship(other.m_team) != ALLIES;
}

//-----------------------------------------------------------------------------
/** TRUE when Object::getTouchEffect is TOUCH_DOES_NOTHING both ways, told without reading either Object.
	* FALSE says nothing. */
Bool PartitionContactList::passUntouched( const CrowdBody &one, const CrowdBody &other )
{
	if (!one.m_isOrdinary || !other.m_isOrdinary || wouldCrush(one, other) || wouldCrush(other, one))
		return FALSE;
	// soldiers walk through one another, whoever of them moves; a vehicle among them takes a closer look
	if (one.m_isMoving || other.m_isMoving)
		return one.m_isSoldier && other.m_isSoldier;
	return AIUpdateInterface::standApart(one.m_x - other.m_x, one.m_y - other.m_y, one.m_isVehicle && other.m_isVehicle,
		one.m_radius + other.m_radius);
}

//-----------------------------------------------------------------------------
/** For a job. It reads the byte first, so that the jobs do not fight over a cache line whose bytes are all set. */
void PartitionContactList::noteTouchesAgain( Int moduleIndex )
{
	if (!m_touchesAgain[moduleIndex].load(std::memory_order_relaxed))
		m_touchesAgain[moduleIndex].store(TRUE, std::memory_order_relaxed);
}

//-----------------------------------------------------------------------------
/** For a job: what collider touches where everything stands now, in the order its cells list them,
	* without the colliders whose turn came before its own, which list the pair themselves.  It reads the
	* world and writes this thread's own stamps, as PartitionManager::gatherFromJob does.  FALSE when there
	* were more than capacity pairs of either sort.  A dead collider looks too: a dead technical flying
	* through the air has to meet the structures it would otherwise pass through. */
Bool PartitionContactList::findContactsOf( PartitionData *collider, Contact *contacts, Int &contactCount,
	NotedTouch *notedTouches, Int &notedCount, Int capacity )
{
	const Int slot = JobSystem::threadSlot();
	Int *stamps = &ThePartitionManager->m_jobStamps[slot][0];
	const Int epoch = ++ThePartitionManager->m_jobEpoch[slot].m_count;
	const Int ownIndex = collider->m_moduleIndex;
	const CrowdBody &ownBody = m_crowdBodies[ownIndex];
	stamps[ownIndex] = epoch;

	Object *obj = collider->m_object;
	const Coord3D *pos = obj->getPosition();
	const Real UNNOTED_MOVE = 0.5f;		// more than anybody creeps before Object::reactToMove dirties his module
	const Real reach = obj->getGeometryInfo().getBoundingCircleRadius() + UNNOTED_MOVE;
	CellAndObjectIntersection *myCoi = collider->m_coiArray;
	for (Int i = collider->m_coiInUseCount; i > 0; --i, ++myCoi)
	{
		PartitionCell *cell = myCoi->getCell();
		if (cell->getCoiCount() < 2)
			continue;

		for (CellAndObjectIntersection *coi = cell->getFirstCoiInCell(); coi; coi = coi->getNextCoi())
		{
			if (coi->isBodyBeyond(pos->x, pos->y, reach))
				continue;
			const Int thatIndex = coi->getModuleIndex();
			if (stamps[thatIndex] == epoch)
				continue;
			stamps[thatIndex] = epoch;

			const CrowdBody &thatBody = m_crowdBodies[thatIndex];
			const Bool hadItsTurn = thatBody.m_turn < ownBody.m_turn;
			if (hadItsTurn)
				continue;
			const Bool untouched = passUntouched(ownBody, thatBody);
			if (untouched)
			{
				const Bool bothNoted = m_touchesAgain[ownIndex].load(std::memory_order_relaxed)
					&& m_touchesAgain[thatIndex].load(std::memory_order_relaxed);
				// two at rest that stand apart are a settled contact
				if (bothNoted || (ownBody.m_isAtRest && thatBody.m_isAtRest))
					continue;
			}

			PartitionData *that = coi->getModule();
			Object *other = that->m_object;
			CollideLocAndNormal where;
			if (other == NULL || !collider->collidesWith(that, &where))
				continue;
			if (untouched)
			{
				noteTouchesAgain(ownIndex);
				noteTouchesAgain(thatIndex);
				continue;
			}
			if (passThroughEachOther(obj, other))
				continue;
			if (contactCount == capacity || notedCount + NOTED_TOUCHES_PER_CONTACT > capacity * NOTED_TOUCHES_PER_CONTACT)
				return FALSE;

			const TouchEffect effect = obj->getTouchEffect(other);
			const TouchEffect otherEffect = effect == TOUCH_ACTS ? TOUCH_ACTS : other->getTouchEffect(obj);
			if (otherEffect == TOUCH_ACTS)
			{
				Contact &contact = contacts[contactCount++];
				contact.m_obj = collider;
				contact.m_other = that;
				contact.m_where = where;
				continue;
			}

			if (effect != TOUCH_DOES_NOTHING)
			{
				const NotedTouch noted = { obj->getAI(), obj->getAI()->describeLightTouch(effect, other) };
				notedTouches[notedCount++] = noted;
			}
			if (otherEffect != TOUCH_DOES_NOTHING)
			{
				const NotedTouch noted = { other->getAI(), other->getAI()->describeLightTouch(otherEffect, obj) };
				notedTouches[notedCount++] = noted;
			}
			if (!isSettledContact(obj, other))
			{
				noteTouchesAgain(ownIndex);
				noteTouchesAgain(thatIndex);
			}
		}
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
void PartitionContactList::findChunk( Int chunk, void *context )
{
	Thing::CachePeek cachePeek;
	PartitionContactList &list = *(PartitionContactList *)context;
	Contact *contacts = &list.m_contacts[chunk * list.m_contactsPerChunk];
	NotedTouch *notedTouches = &list.m_notedTouches[chunk * list.m_contactsPerChunk * NOTED_TOUCHES_PER_CONTACT];
	const Int end = minInt((chunk + 1) * COLLIDERS_PER_CHUNK, (Int)list.m_colliders.size());

	Int contactCount = 0;
	Int notedCount = 0;
	Bool roomForAll = TRUE;
	for (Int i = chunk * COLLIDERS_PER_CHUNK; i < end && roomForAll; ++i)
	{
		if (list.m_colliders[i] != NULL)
			roomForAll = list.findContactsOf(list.m_colliders[i], contacts, contactCount, notedTouches, notedCount, list.m_contactsPerChunk);
	}
	list.m_chunkCounts[chunk] = roomForAll ? contactCount : -1;
	list.m_chunkNotedTouches[chunk] = notedCount;
}

//-----------------------------------------------------------------------------
void PartitionContactList::takeNotedTouches()
{
	for (size_t chunk = 0; chunk < m_chunkNotedTouches.size(); ++chunk)
	{
		const NotedTouch *noted = &m_notedTouches[chunk * m_contactsPerChunk * NOTED_TOUCHES_PER_CONTACT];
		for (Int i = 0; i < m_chunkNotedTouches[chunk]; ++i)
			noted[i].m_ai->takeLightTouch(noted[i].m_touch);
	}
}

//-----------------------------------------------------------------------------
void PartitionContactList::findContacts()
{
	const Int chunks = ((Int)m_colliders.size() + COLLIDERS_PER_CHUNK - 1) / COLLIDERS_PER_CHUNK;
	const Int moduleCount = (Int)ThePartitionManager->m_moduleArray.size();
	m_chunkCounts.assign(chunks, 0);
	m_chunkNotedTouches.assign(chunks, 0);
	if (m_touchesAgain.size() < (size_t)moduleCount)
		m_touchesAgain = std::vector< std::atomic<Bool> >(moduleCount * 2);
	for (Int i = 0; i < moduleCount; ++i)
		m_touchesAgain[i].store(FALSE, std::memory_order_relaxed);
	ThePartitionManager->prepareJobGathers();
	m_crowdBodies.resize(moduleCount);
	JobSystem::parallel_for(moduleCount, BODIES_PER_JOB, describeBodyJob, this);

	Bool complete = FALSE;
	while (!complete)
	{
		if (m_contacts.size() < (size_t)chunks * m_contactsPerChunk)
		{
			m_contacts.resize((size_t)chunks * m_contactsPerChunk);
			m_notedTouches.resize((size_t)chunks * m_contactsPerChunk * NOTED_TOUCHES_PER_CONTACT);
		}
		JobSystem::parallel_for(chunks, 1, findChunk, this);
		complete = std::find(m_chunkCounts.begin(), m_chunkCounts.end(), -1) == m_chunkCounts.end();
		if (!complete)
			m_contactsPerChunk *= 2;
	}

	m_colliders.clear();
	takeNotedTouches();
	lookAgainNextTick(moduleCount);
}

//-----------------------------------------------------------------------------
/** Dirties, in the module array's order, every module m_touchesAgain marks. */
void PartitionContactList::lookAgainNextTick( Int moduleCount )
{
	const Int MODULES_AHEAD = 8;
	const std::vector<PartitionData *> &modules = ThePartitionManager->m_moduleArray;
	for (Int i = 0; i < moduleCount; ++i)
	{
		if (i + MODULES_AHEAD < moduleCount && m_touchesAgain[i + MODULES_AHEAD].load(std::memory_order_relaxed))
			prefetchSpan(&modules[i + MODULES_AHEAD]->m_dirtyPlace, &modules[i + MODULES_AHEAD]->m_dirtyStatus);
		if (m_touchesAgain[i].load(std::memory_order_relaxed))
			modules[i]->makeDirty(false);
	}
}

//-----------------------------------------------------------------------------
void PartitionContactList::removeSpecificPartitionData(PartitionData* data)
{
	std::replace(m_colliders.begin(), m_colliders.end(), data, (PartitionData *)NULL);
	for (size_t chunk = 0; chunk < m_chunkCounts.size(); ++chunk)
	{
		Contact *contacts = &m_contacts[chunk * m_contactsPerChunk];
		for (Int i = 0; i < m_chunkCounts[chunk]; ++i)
		{
			if (contacts[i].m_obj == data || contacts[i].m_other == data)
			{
				contacts[i].m_obj = NULL;
				contacts[i].m_other = NULL;
			}
		}
	}
}

//-----------------------------------------------------------------------------
/** Asks for what the contacts after chunkContacts[next] will read, the pointers of the furthest first. */
inline void PartitionContactList::prefetchContact( const Contact *chunkContacts, Int next ) const
{
	const Int CONTACTS_TO_MODULES = 6;
	const Int CONTACTS_TO_OBJECTS = 4;
	const Int CONTACTS_TO_AI = 2;

	if (next >= CONTACTS_TO_MODULES)
	{
		prefetchLine(chunkContacts[next - CONTACTS_TO_MODULES].m_obj);
		prefetchLine(chunkContacts[next - CONTACTS_TO_MODULES].m_other);
	}
	if (next >= CONTACTS_TO_OBJECTS && chunkContacts[next - CONTACTS_TO_OBJECTS].m_obj != NULL)
	{
		chunkContacts[next - CONTACTS_TO_OBJECTS].m_obj->m_object->prefetchHotFields();
		chunkContacts[next - CONTACTS_TO_OBJECTS].m_other->m_object->prefetchHotFields();
	}
	if (next >= CONTACTS_TO_AI && chunkContacts[next - CONTACTS_TO_AI].m_obj != NULL)
	{
		if (const AIUpdateInterface *ai = chunkContacts[next - CONTACTS_TO_AI].m_obj->m_object->getAI())
			ai->prefetchUpdate(0);
		if (const AIUpdateInterface *ai = chunkContacts[next - CONTACTS_TO_AI].m_other->m_object->getAI())
			ai->prefetchUpdate(0);
	}
}

//-----------------------------------------------------------------------------
void PartitionContactList::processContactList()
{
	// newest first, the order EA's linked list was walked in.  Nothing below adds a pair, so the
	// array does not move under the reference.
	for (Int chunk = (Int)m_chunkCounts.size() - 1; chunk >= 0; --chunk)
	{
		Contact *contacts = &m_contacts[chunk * m_contactsPerChunk];
		for (Int i = m_chunkCounts[chunk] - 1; i >= 0; --i)
		{
			prefetchContact(contacts, i);
			processContact(contacts[i]);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionContactList::processContact( Contact &contact )
{
	// taken out of the partition by an earlier contact
	if (contact.m_obj == NULL || contact.m_other == NULL)
		return;

	Object* obj = contact.m_obj->getObject();
	Object* other = contact.m_other->getObject();

	// an earlier contact moved one of the two since the jobs saw them touch
	if ((contact.m_obj->isInNeedOfUpdatingCells() || contact.m_other->isInNeedOfUpdatingCells())
			&& !contact.m_obj->friend_collidesWith(contact.m_other, &contact.m_where))
		return;

	if (passThroughEachOther(obj, other))
		return;

	DEBUG_ASSERTCRASH(!(obj->isKindOf(KINDOF_IMMOBILE) && other->isKindOf(KINDOF_IMMOBILE)), 
		("we should never have collisions between two immobile things reported"));

	// the onCollide() calls can remove the object(s) from the partition mgr,
	// thus destroying the partitiondata for 'em. go ahead and null these out here
	// so we won't be tempted to use 'em (since they might be bogus).
	contact.m_obj = NULL;
	contact.m_other = NULL;

	obj->onCollide(other, &contact.m_where.loc, &contact.m_where.normal);
	flipCoord3D(&contact.m_where.normal);

	//Before checking the "other" case, make sure that the previous collision didn't
	//absorb him. This becomes a conflict for pilots giving veterancy to transports
	//and pilots entering transports. Both would occur if these isDestroyed checks 
	//were missing.
	if( !obj->isDestroyed() && !other->isDestroyed() )
	{
		other->onCollide(obj, &contact.m_where.loc, &contact.m_where.normal);
	}

	//
	// NOTE: it is VERY IMPORTANT (for performance reasons) to not re-dirty immobile things.
	//
	// NOTE also that we re-get partitiondata from the object, since it might have been
	// removed from the partition system by the onCollide call...
	//
	if (!obj->isDestroyed() && !other->isDestroyed()
			&& obj->isTouchedOnlyByPhysics() && other->isTouchedOnlyByPhysics() && isSettledContact(obj, other))
		return;
	if (!obj->isDestroyed() && obj->friend_getPartitionData() != NULL && !obj->isKindOf(KINDOF_IMMOBILE))
		obj->friend_getPartitionData()->makeDirty(false);
	if (!other->isDestroyed() && other->friend_getPartitionData() != NULL && !other->isKindOf(KINDOF_IMMOBILE))
		other->friend_getPartitionData()->makeDirty(false);
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionManager::PartitionManager()
{
	m_moduleList = NULL;
	m_moduleArrayHoles = 0;
	m_cellSize = m_cellSizeInv = 0.0f;
	m_cellCountX = 0;
	m_cellCountY = 0;
	m_totalCellCount = 0;
	m_cells = NULL;
	m_worldExtents.lo.zero();
	m_worldExtents.hi.zero();
	m_updatedSinceLastReset = false;
	m_cellsFromSave = FALSE;
	m_queueingLooks = FALSE;
	m_centerBig = NULL;
	m_centerGridValid = FALSE;
#ifdef FASTER_GCO
	m_maxGcoRadius = 0;
#endif
}

//-----------------------------------------------------------------------------
PartitionManager::~PartitionManager()
{

	shutdown();

	delete thePairStore;
	thePairStore = NULL;

}  // end ~PartitionManager

//-----------------------------------------------------------------------------
#ifdef PM_CACHE_TERRAIN_HEIGHT
static void calcHeights(const Region3D& world, Real cellSize, Int x, Int y, Real& loZ, Real& hiZ)
{
	DEBUG_ASSERTCRASH(TheTerrainLogic, ("no TheTerrainLogic"));
	Real xbase = world.lo.x + (x * cellSize);
	Real ybase = world.lo.y + (y * cellSize);
	const Real ROUGH_STEP_SIZE = MAP_XY_FACTOR;	// no point in stepping smaller than grid scale
	Real numSteps = ceilf(cellSize / ROUGH_STEP_SIZE);
	Real step = cellSize / numSteps;
	loZ = HUGE_DIST;		// huge positive
	hiZ = -HUGE_DIST;		// huge negative
	for (Real yy = 0; yy <= cellSize; yy += step) 
	{
		for (Real xx = 0; xx <= cellSize; xx += step) 
		{
			Real h = TheTerrainLogic->getGroundHeight( xbase + xx, ybase + yy );
			if (h < loZ) loZ = h;
			if (h > hiZ) hiZ = h;
		}
	}
}
#endif

//-----------------------------------------------------------------------------
void PartitionManager::init()
{
	m_cellSize = TheGlobalData->m_partitionCellSize;
	if (m_cellSize < 1.0)
		m_cellSize = 1.0;

	m_cellSizeInv = (Real)(1.0 / m_cellSize);

	DEBUG_ASSERTCRASH(m_cells == NULL, ("double init"));
	m_centerGridValid = FALSE;

	if (TheTerrainLogic)
	{
		TheTerrainLogic->getExtent(&m_worldExtents);
		//DEBUG_ASSERTLOG(m_worldExtents.width() > 0 && m_worldExtents.height() > 0, ("TheTerrainLogic must be loaded before ThePartitionManager"));
		// you'd think it wouldn't be legal for terrainlogic to have zero area, but apparently
		// that's what it resets itself to. let's just make the world a simple place and pretend
		// it's nonzero in area, so that we can proceed without crashing.
		if (m_worldExtents.width() < 1.0f)
			m_worldExtents.hi.x = m_worldExtents.lo.x + 1.0f;
		if (m_worldExtents.height() < 1.0f)
			m_worldExtents.hi.y = m_worldExtents.lo.y + 1.0f;
		m_cellCountX = REAL_TO_INT_CEIL(m_worldExtents.width() * m_cellSizeInv);
		m_cellCountY = REAL_TO_INT_CEIL(m_worldExtents.height() * m_cellSizeInv);
		m_totalCellCount = m_cellCountX * m_cellCountY;
		m_cells = MSGNEW("PartitionManager_Cells") PartitionCell[m_totalCellCount];
		for (Int x = 0; x < m_cellCountX; x++)
		{
			for (Int y = 0; y < m_cellCountY; y++)
			{
#ifdef PM_CACHE_TERRAIN_HEIGHT
				Real loZ, hiZ;
				calcHeights(m_worldExtents, m_cellSize, x, y, loZ, hiZ);
				getCellAt(x, y)->init(x, y, loZ, hiZ);
#else
				getCellAt(x, y)->init(x, y);
#endif
			}
		}

#ifdef FASTER_GCO
		calcRadiusVec();
#endif

	}
	else
	{
		m_cellSize = m_cellSizeInv = 0.0f;
		m_cellCountX = 0;
		m_cellCountY = 0;
		m_totalCellCount = 0;
		m_cells = NULL;
		m_worldExtents.lo.zero();
		m_worldExtents.hi.zero();
	}
}

//-----------------------------------------------------------------------------
#ifdef DUMP_PERF_STATS
void PartitionManager::getPMStats(double& gcoTimeThisFrameTotal, double& gcoTimeThisFrameAvg)
{
	Int64 freq64;
	GetPrecisionTimerTicksPerSec(&freq64);

	double gcoTimeInMSecs = (double)s_timeInClosestObjectsThisFrame * 1000.0f / (double)freq64;

	gcoTimeThisFrameTotal = gcoTimeInMSecs;
	gcoTimeThisFrameAvg = gcoTimeInMSecs / (double)s_countInClosestObjectsThisFrame;
}
#endif

//-----------------------------------------------------------------------------
void PartitionManager::reset()
{
#ifdef DUMP_PERF_STATS
	s_countInClosestObjects = 0;
	s_timeInClosestObjects = 0;
	s_countInClosestObjectsThisFrame = 0;
	s_timeInClosestObjectsThisFrame = 0;
	s_gcoPerfFrame = 0xffffffff;
#endif

	resetPendingUndoShroudRevealQueue();

	shutdown();
	//init();
}

//-----------------------------------------------------------------------------
void PartitionManager::shutdown()
{
	m_updatedSinceLastReset = false;
	m_cellsFromSave = FALSE;
	m_loadedDirty.clear();
	m_loadedCellOrder.clear();
	m_loadedModuleOrder.clear();
	ThePartitionManager->removeAllDirtyModules();

	// modules still alive keep stale links, which unlinkCenter never follows while the grid is down
	m_centerGridValid = FALSE;
	m_centerCells.clear();
	m_centerBig = NULL;

#ifdef _DEBUG
	// the above *should* remove all the touched cells (via unRegisterObject), but let's check:
	DEBUG_ASSERTCRASH( m_moduleList == NULL, ("hmm, modules left over"));
	PartitionData *mod, *nextMod;
	for( mod = m_moduleList; mod; mod = nextMod )
	{
		nextMod = mod->getNext();
		DEBUG_ASSERTCRASH(mod->friend_getCoiInUseCount() == 0, ("hmm, coi count mismatch"));
		mod->friend_removeAllTouchedCells();
	}
#endif

#ifdef FASTER_GCO
	m_radiusVec.clear();
	m_ringOffsets.clear();
	m_ringStart.clear();
#endif

	resetPendingUndoShroudRevealQueue();
	
	delete [] m_cells;
	m_cells = NULL;

	m_cellSize = m_cellSizeInv = 0.0f;
	m_cellCountX = 0;
	m_cellCountY = 0;
	m_totalCellCount = 0;
	m_worldExtents.lo.zero();
	m_worldExtents.hi.zero();
}

//-----------------------------------------------------------------------------
void PartitionManager::addToDirtyModules( PartitionData *module )
{
	module->m_dirtyPlace = (Int)m_dirtyModules.size();
	m_dirtyModules.push_back(module);
}

//-----------------------------------------------------------------------------
void PartitionManager::removeFromDirtyModules( PartitionData *module )
{
	m_dirtyModules[module->m_dirtyPlace] = NULL;
	module->m_dirtyStatus = PartitionData::NOT_DIRTY;
}

//-----------------------------------------------------------------------------
void PartitionManager::removeAllDirtyModules()
{
	for (size_t i = 0; i < m_dirtyModules.size(); ++i)
	{
		if (m_dirtyModules[i])
			m_dirtyModules[i]->m_dirtyStatus = PartitionData::NOT_DIRTY;
	}
	m_dirtyModules.clear();
}

//-----------------------------------------------------------------------------
/** For a job, which writes its own module alone.  Nearly every unit of a marching crowd is dirty and
	* hardly one in twenty has left a cell or entered one since, so whoever still stands in the cells he is
	* listed in stays listed, his place in their lists included. */
void PartitionManager::takeDirtyModuleJob( Int index, void *manager )
{
	Thing::CachePeek cachePeek;
	PartitionManager &partition = *static_cast<PartitionManager *>(manager);
	PartitionData *module = partition.m_takenOrder[partition.m_takenOrder.size() - 1 - index];
	DirtyModule &taken = partition.m_takenModules[index];
	taken.m_module = module;
	taken.m_changesCells = FALSE;
	taken.m_goesLooking = FALSE;
	if (module == NULL)
		return;

	const Bool hasMoved = module->isInNeedOfUpdatingCells();
	module->m_dirtyStatus = PartitionData::NOT_DIRTY;
	if (hasMoved && !module->isInItsCells())
	{
		taken.m_changesCells = TRUE;
	}
	else if (hasMoved)
	{
		module->noteBodyInCells();
		const Bool isInTheAir = module->m_object->isAirborneTarget();
		if (isInTheAir || module->m_wasInTheAir)
			module->invalidateShroudedStatusForAllPlayers();
		module->m_wasInTheAir = isInTheAir;
	}
	if (module->m_object != NULL && !module->m_noCollide && !module->m_immobile)
	{
		taken.m_goesLooking = TRUE;
		module->m_colliderTurn = thePairStore->getTurn(index);
	}
}

//-----------------------------------------------------------------------------
//DECLARE_PERF_TIMER(PartitionManager_update)
void PartitionManager::update()
{
	//USE_PERF_TIMER(PartitionManager_update)
	{
		if (!m_updatedSinceLastReset)
		{
			m_updatedSinceLastReset = true;
		}

		if (!m_centerGridValid)
			buildCenterGrid();

		if (thePairStore == NULL)
			thePairStore = MSGNEW("PartitionContactList") PartitionContactList;
		PartitionContactList& ctList = *thePairStore;

		const Int MODULES_PER_JOB = 64;
		m_takenOrder.clear();
		m_takenOrder.swap(m_dirtyModules);
		m_takenModules.resize(m_takenOrder.size());
		ctList.startTick((Int)m_takenOrder.size());
		JobSystem::parallel_for((Int)m_takenOrder.size(), MODULES_PER_JOB, takeDirtyModuleJob, this);

		TheContactList = &ctList;
		{
			LookBatch looks;
			for (size_t i = 0; i < m_takenModules.size(); ++i)
			{
				const DirtyModule &taken = m_takenModules[i];
				if (taken.m_changesCells)
					taken.m_module->friend_updateCellsTouched();

				// the update a load ends with only puts every object back in its cells: the collisions
				// and the queued unlooks were the saved frame's, and the next frame does its own
				if (taken.m_goesLooking && !m_cellsFromSave)
					ctList.addCollider(taken.m_module);
			}
		}

		ctList.findContacts();
		ctList.processContactList();
		TheContactList = NULL;

		if (!m_cellsFromSave)
			processPendingUndoShroudRevealQueue();
	}

#if defined(_DEBUG) || defined(_INTERNAL)
	if (TheGlobalData->m_debugThreatMap) 
	{
		if (TheGameLogic->getFrame() % TheGlobalData->m_debugThreatMapTileDuration)
		{
			Int cellCount = m_cellCountX * m_cellCountY;
			for (int i = 0; i < cellCount; ++i) 
			{
				UnsignedInt threat = m_cells[i].getThreatValue(ThePlayerList->getLocalPlayer()->getPlayerIndex());
				if (threat > 0) 
				{
					Real threatMul = INT_TO_REAL(threat) / TheGlobalData->m_maxDebugThreat;
					if (threatMul > 1.0f)
						threatMul = 1.0f;

					Real size = TheGlobalData->m_partitionCellSize;
					Coord3D pos = { m_cells[i].getCellX() * size, 
													m_cells[i].getCellY() * size, 
													0 };
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					RGBColor color;
					color.red = threatMul;
					color.blue = 0.0f;
					color.green = 0.0f;

					addIcon(&pos, size, TheGlobalData->m_debugThreatMapTileDuration, color);
				}
			}
		}
	}

	if (TheGlobalData->m_debugCashValueMap)
	{
		if (TheGameLogic->getFrame() % TheGlobalData->m_debugCashValueMapTileDuration)
		{
			Int cellCount = m_cellCountX * m_cellCountY;
			for (int i = 0; i < cellCount; ++i) 
			{
				UnsignedInt value = m_cells[i].getCashValue(ThePlayerList->getLocalPlayer()->getPlayerIndex());
				if (value > 0) 
				{
					Real valueMul = INT_TO_REAL(value) / TheGlobalData->m_maxDebugValue;
					if (valueMul > 1.0f)
						valueMul = 1.0f;

					Real size = TheGlobalData->m_partitionCellSize;
					Coord3D pos = { m_cells[i].getCellX() * size, 
													m_cells[i].getCellY() * size, 
													0 };
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					RGBColor color;
					color.red = 0.0f;
					color.blue = 0.0f;
					color.green = valueMul;

					addIcon(&pos, size, TheGlobalData->m_debugCashValueMapTileDuration, color);
				}
			}			
		}
	}
#endif // defined(_DEBUG) || defined(_INTERNAL)
}  // end update

//------------------------------------------------------------------------------
void PartitionManager::registerObject( Object* object )
{
	// sanity
	if( object == NULL )
		return;

	// if object is already part of this system get out of here
	if( object->friend_getPartitionData() != NULL )
	{
		DEBUG_LOG(( "Object '%s' already registered with partition manager\n",
								object->getTemplate()->getName().str() ));
		return;
	}  // end if

	// allocate a new module of partition data
	PartitionData *mod = newInstance( PartitionData );

	// link the module to the list in the partition manager
	mod->setPrev( NULL );
	mod->setNext( m_moduleList );
	if( m_moduleList )
		m_moduleList->setPrev( mod );
	m_moduleList = mod;
	addToModuleArray( mod );

	// add module to object
	mod->attachToObject( object );
	linkCenter( mod );

}

//------------------------------------------------------------------------------
void PartitionManager::addToModuleArray( PartitionData *mod )
{
	// the list takes a new module at its head, so the array takes it at its back
	mod->friend_setModuleIndex( (Int)m_moduleArray.size() );
	m_moduleArray.push_back( mod );
}

//------------------------------------------------------------------------------
void PartitionManager::removeFromModuleArray( PartitionData *mod )
{
	const Int index = mod->friend_getModuleIndex();
	DEBUG_ASSERTCRASH( index >= 0 && index < (Int)m_moduleArray.size() && m_moduleArray[ index ] == mod, ("module array out of step with the list") );
	m_moduleArray[ index ] = NULL;
	mod->friend_setModuleIndex( -1 );
	++m_moduleArrayHoles;

	// close the holes once they are half of it, or all of it, keeping the order: the walk's order is the list's
	const Int size = (Int)m_moduleArray.size();
	if( m_moduleArrayHoles < size && ( size < 256 || m_moduleArrayHoles * 2 < size ) )
		return;
	Int kept = 0;
	for( Int i = 0; i < size; ++i )
	{
		PartitionData *m = m_moduleArray[ i ];
		if( m == NULL )
			continue;
		m->friend_setModuleIndex( kept );
		m_moduleArray[ kept++ ] = m;
	}
	m_moduleArray.resize( kept );
	m_moduleArrayHoles = 0;
}

//------------------------------------------------------------------------------
/* The distance FROM_BOUNDINGSPHERE_2D measures is the centers' less both bounding circles, so with every
	 Object in a cell no wider than this, the cell's own distance bounds them all. The few wider ones go in
	 m_centerBig and are asked every time. */
static const Real CENTER_GRID_MAX_RADIUS = 100.0f;

//------------------------------------------------------------------------------
Int PartitionManager::centerCellOf( const Object *obj ) const
{
	if (obj->getGeometryInfo().getBoundingCircleRadius() > CENTER_GRID_MAX_RADIUS)
		return PartitionData::CENTER_BIG;
	return centerIndexOf( obj->getPosition() );
}

//------------------------------------------------------------------------------
void PartitionManager::linkCenter( PartitionData *mod )
{
	DEBUG_ASSERTCRASH( mod->m_centerCell == PartitionData::CENTER_NONE, ("center grid link twice") );
	if (!m_centerGridValid || mod->getObject() == NULL)
		return;
	const Int cell = centerCellOf( mod->getObject() );
	PartitionData **head = cell == PartitionData::CENTER_BIG ? &m_centerBig : &m_centerCells[ cell ];
	mod->m_centerCell = cell;
	mod->m_centerPrev = NULL;
	mod->m_centerNext = *head;
	if (*head)
		(*head)->m_centerPrev = mod;
	*head = mod;
}

//------------------------------------------------------------------------------
void PartitionManager::unlinkCenter( PartitionData *mod )
{
	if (mod->m_centerCell == PartitionData::CENTER_NONE)
		return;
	// a grid taken down left its lists behind; buildCenterGrid starts every module afresh
	if (m_centerGridValid)
	{
		PartitionData **head = mod->m_centerCell == PartitionData::CENTER_BIG ? &m_centerBig : &m_centerCells[ mod->m_centerCell ];
		if (mod->m_centerNext)
			mod->m_centerNext->m_centerPrev = mod->m_centerPrev;
		if (mod->m_centerPrev)
			mod->m_centerPrev->m_centerNext = mod->m_centerNext;
		else
			*head = mod->m_centerNext;
	}
	mod->m_centerCell = PartitionData::CENTER_NONE;
	mod->m_centerNext = NULL;
	mod->m_centerPrev = NULL;
}

//------------------------------------------------------------------------------
void PartitionManager::noteObjectMovedOrResized( PartitionData *mod )
{
	if (!m_centerGridValid || mod->m_centerCell == PartitionData::CENTER_NONE)
		return;
	if (centerCellOf( mod->getObject() ) == mod->m_centerCell)
		return;
	unlinkCenter( mod );
	linkCenter( mod );
}

//------------------------------------------------------------------------------
void PartitionManager::buildCenterGrid( void )
{
	if (m_cells == NULL || m_totalCellCount <= 0)
		return;
	m_centerCells.assign( m_totalCellCount, NULL );
	m_centerBig = NULL;
	m_centerGridValid = TRUE;
	for (size_t i = 0; i < m_moduleArray.size(); ++i)
	{
		PartitionData *mod = m_moduleArray[ i ];
		if (mod == NULL)
			continue;
		mod->m_centerCell = PartitionData::CENTER_NONE;
		mod->m_centerNext = NULL;
		mod->m_centerPrev = NULL;
		linkCenter( mod );
	}
}

//------------------------------------------------------------------------------
void PartitionManager::unRegisterObject( Object* object )
{
	// sanity
	if( object == NULL )
		return;

	// get the partition module
	PartitionData *mod = object->friend_getPartitionData();
	if( mod == NULL )
		return;

	// before a ghost may keep the module without its Object
	unlinkCenter( mod );

	GhostObject *ghost;

	// need to figure out if any players have a fogged memory of this object.
	// if so, we can't remove it from the shroud system just yet.
	if ((ghost=mod->getGhostObject()) != NULL && mod->wasSeenByAnyPlayers() < MAX_PLAYER_COUNT)
	{
		if (TheContactList)
			TheContactList->removeSpecificPartitionData(mod);
		object->friend_setPartitionData(NULL);
		mod->friend_setObject(NULL);
		//Tell the ghost object that its parent is dead.
		ghost->updateParentObject(NULL, mod);
		return;
	}

	// detach the module from the object
	mod->detachFromObject();

	// remove module from master list
	PartitionData *next = mod->getNext();
	PartitionData *prev = mod->getPrev();
	if( next )
		next->setPrev( prev );
	if( prev )
		prev->setNext( next );
	else
		m_moduleList = next;
	removeFromModuleArray( mod );

	// delete module
	mod->deleteInstance();

}

//------------------------------------------------------------------------------
void PartitionManager::registerGhostObject( GhostObject* object)
{
	// sanity
	if( object == NULL )
		return;

	// if object is already part of this system get out of here
	if( object->friend_getPartitionData() != NULL )
	{
		DEBUG_LOG(( "GhostObject already registered with partition manager\n"));
		return;
	}  // end if

	// allocate a new module of partition data
	PartitionData *mod = newInstance( PartitionData );

	// link the module to the list in the partition manager
	mod->setPrev( NULL );
	mod->setNext( m_moduleList );
	if( m_moduleList )
		m_moduleList->setPrev( mod );
	m_moduleList = mod;
	addToModuleArray( mod );

	// add module to object
	mod->attachToGhostObject( object);
}

//------------------------------------------------------------------------------
void PartitionManager::unRegisterGhostObject( GhostObject* object )
{
	// sanity
	if( object == NULL )
		return;

	// get the partition module
	PartitionData *mod = object->friend_getPartitionData();
	if( mod == NULL )
		return;

	// detach the module from the object
	mod->detachFromGhostObject();

	// remove module from master list
	PartitionData *next = mod->getNext();
	PartitionData *prev = mod->getPrev();
	if( next )
		next->setPrev( prev );
	if( prev )
		prev->setNext( next );
	else
		m_moduleList = next;
	removeFromModuleArray( mod );

	// delete module
	mod->deleteInstance();
}

/** 
	Reveals the map for the given player, but does not override Shroud generation.  (Script)
*/
void PartitionManager::revealMapForPlayer( Int playerIndex )
{
	// By looking and then stopping on every cell, I clear all Passive Shroud
	// By adding a looker directly I don't hit the Ally logic of the normal look/doShroudReveal
	for (int i = 0; i < m_totalCellCount; ++i) 
	{
		m_cells[i].addLooker( playerIndex );
		m_cells[i].removeLooker( playerIndex );
	}
}

/** 
	Reveals the map for the given player, AND permanently disables all Shroud generation (Observer Mode).
	*/
void PartitionManager::revealMapForPlayerPermanently( Int playerIndex )
{
	// By skipping the removeLooker, I consider myself as actively looking at everything, 
	// so Shroud generation will no longer function
	// By adding a looker directly I don't hit the Ally logic of the normal look/doShroudReveal
	for (int i = 0; i < m_totalCellCount; ++i) 
	{
		m_cells[i].addLooker( playerIndex );
	}
}

Int PartitionManager::revealAreaForPlayerPermanently( Int playerIndex, const Coord2D &lo, const Coord2D &hi )
{
	Int revealed = 0;
	for (Int y = 0; y < m_cellCountY; ++y)
	{
		const Real middleY = m_worldExtents.lo.y + ((Real)y + 0.5f) * m_cellSize;
		if (middleY < lo.y || middleY >= hi.y)
			continue;
		for (Int x = 0; x < m_cellCountX; ++x)
		{
			const Real middleX = m_worldExtents.lo.x + ((Real)x + 0.5f) * m_cellSize;
			if (middleX >= lo.x && middleX < hi.x)
			{
				m_cells[y * m_cellCountX + x].addLooker( playerIndex );
				++revealed;
			}
		}
	}
	return revealed;
}

/**
		Adds a layer of permanent blindness.  Used solely to undo the permanent reveal for debugging
	*/
void PartitionManager::undoRevealMapForPlayerPermanently( Int playerIndex )
{
	//First make sure no lingering looks will leave holes when they aren't wanted.
	processEntirePendingUndoShroudRevealQueue();

	// This will have amusing consequences if done without a preceding revealMapForPlayerPermanently.
	// Everything you own can become shrouded.
	for (int i = 0; i < m_totalCellCount; ++i) 
	{
		m_cells[i].removeLooker( playerIndex );
	}
}

/** 
	Resets the shroud for the given player with passive shroud (can re-explore).
	*/
void PartitionManager::shroudMapForPlayer( Int playerIndex )
{
	//First make sure no lingering looks will leave holes when they aren't wanted.
	processEntirePendingUndoShroudRevealQueue();

	// By pulsing a blast of shroud like this, we will set everything not actively looked at as Passive Shroud
	for (int i = 0; i < m_totalCellCount; ++i) 
	{
		m_cells[i].addShrouder( playerIndex );
		m_cells[i].removeShrouder( playerIndex );
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::refreshShroudForLocalPlayer()
{
	// This is a drawing refresh only, and so is allowed to use the Local Player, or the player a
	// watcher is looking through.
	TheDisplay->clearShroud();
	TheRadar->clearShroud();

	Int playerIndex = TheObserverCamera.getShroudPlayerIndex();
	for (int i = 0; i < m_totalCellCount; ++i)
	{
		Int x = m_cells[i].getCellX();
		Int y = m_cells[i].getCellY();
		CellShroudStatus status = m_cells[i].getShroudStatusForPlayer(playerIndex);
		TheDisplay->setShroudLevel(x, y, status);
		TheRadar->setShroudLevel(x, y, status);
		m_cells[i].invalidateShroudedStatusForAllCois(playerIndex);
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::redrawShroudForLocalPlayer()
{
	// the display's copy only: what the shroud looks like changed, not what it hides
	if (TheDisplay == NULL)
		return;
	Int playerIndex = TheObserverCamera.getShroudPlayerIndex();
	for (int i = 0; i < m_totalCellCount; ++i)
		TheDisplay->setShroudLevel(m_cells[i].getCellX(), m_cells[i].getCellY(), m_cells[i].getShroudStatusForPlayer(playerIndex));
}

//-----------------------------------------------------------------------------
Int PartitionManager::setAlwaysShroudedOutside( const PolygonTrigger *clear )
{
	Int marked = 0;
	for (Int i = 0; i < m_totalCellCount; ++i)
	{
		PartitionCell &cell = m_cells[i];
		// the cell's centre in whole world units, so the integer polygon test answers alike on every machine
		ICoord3D centre;
		centre.x = (Int)floorf( m_worldExtents.lo.x + ((Real)cell.getCellX() + 0.5f) * m_cellSize );
		centre.y = (Int)floorf( m_worldExtents.lo.y + ((Real)cell.getCellY() + 0.5f) * m_cellSize );
		centre.z = 0;
		const Bool outside = !clear->pointInTrigger( centre );
		if (outside == cell.isAlwaysShrouded())
			continue;
		cell.setAlwaysShrouded(outside);
		if (outside)
			++marked;
		// what stands there is shrouded now, whatever it was a moment ago
		for (Int p = 0; p < MAX_PLAYER_COUNT; ++p)
			cell.invalidateShroudedStatusForAllCois(p);
	}
	redrawShroudForLocalPlayer();
	return marked;
}

//-----------------------------------------------------------------------------
Bool PartitionManager::isCellAlwaysShrouded( Int x, Int y ) const
{
	const PartitionCell *cell = getCellAt(x, y);
	return cell != NULL && cell->isAlwaysShrouded();
}

//-----------------------------------------------------------------------------
CellShroudStatus PartitionManager::getShroudStatusForPlayer(Int playerIndex, Int x, Int y) const
{
	LOGIC_WINDOW_READ( WINDOW_PARTITION );
	if( playerIndex < 0 )
		return CELLSHROUD_SHROUDED;// Safety.  There are no Negative players, but PlayerIndex is typedef'd to Int, not UnsignedInt

	const PartitionCell* cell = getCellAt(x, y);
	return cell ? cell->getShroudStatusForPlayer(playerIndex) : CELLSHROUD_SHROUDED;
}

//-----------------------------------------------------------------------------
CellShroudStatus PartitionManager::getShroudStatusForPlayer(Int playerIndex, const Coord3D *loc ) const
{
	Int x, y;

	ThePartitionManager->worldToCell( loc->x, loc->y, &x, &y );

	return getShroudStatusForPlayer( playerIndex, x, y );
}


//-----------------------------------------------------------------------------
ObjectShroudStatus PartitionManager::getPropShroudStatusForPlayer(Int playerIndex, const Coord3D *loc ) const
{
	Int x, y;

	ThePartitionManager->worldToCell( loc->x - m_cellSize*0.5f, loc->y - m_cellSize*0.5f, &x, &y );

	CellShroudStatus cellStat = getShroudStatusForPlayer( playerIndex, x, y );
	if (cellStat != getShroudStatusForPlayer( playerIndex, x+1, y )) {
		return OBJECTSHROUD_PARTIAL_CLEAR;
	}
	if (cellStat != getShroudStatusForPlayer( playerIndex, x+1, y+1 )) {
		return OBJECTSHROUD_PARTIAL_CLEAR;
	}
	if (cellStat != getShroudStatusForPlayer( playerIndex, x, y+1 )) {
		return OBJECTSHROUD_PARTIAL_CLEAR;
	}
	if (cellStat == CELLSHROUD_SHROUDED) {
		return OBJECTSHROUD_SHROUDED;
	}
	if (cellStat == CELLSHROUD_CLEAR) {
		return OBJECTSHROUD_CLEAR;
	}
	return OBJECTSHROUD_FOGGED;
}



#ifdef FASTER_GCO
//-----------------------------------------------------------------------------
Int PartitionManager::calcMinRadius(const ICoord2D& cur)
{
	/*
		ok, so if obj "A" is in cell (0,0), and obj "B"
		is in cell (cur.x, cur.y), calc the smallest distance they could be
		from each other, in integral multiples of cellSize. Note that
		each object can be anywhere within a given cell (not just in the center!)
		so even objects in the same cell can still be cellSize*1.414 apart,
		and objects in adjacent cells can be nearly-zero distance apart!
	*/
	Real halfCell = m_cellSize * 0.5;
	Coord3D centerPos[4] = 
	{ 
		{ -halfCell, -halfCell }, 
		{ halfCell, -halfCell }, 
		{ -halfCell, halfCell }, 
		{ halfCell, halfCell } 
	};

	Real x = cur.x * m_cellSize;
	Real y = cur.y * m_cellSize;
	Coord3D otherPos[4] = 
	{ 
		{ x - halfCell, y - halfCell }, 
		{ x + halfCell, y - halfCell }, 
		{ x - halfCell, y + halfCell }, 
		{ x + halfCell, y + halfCell } 
	};

	/*
		this is ugly and there's probably a faster way, but we only do this once per PM reset,
		so it really shouldn't matter... (I hope)
	*/

	double minDistSqr = 1e12;				// double, not real
	for (int i = 0; i < 4; ++i)
	{
		for (int j = 0; j < 4; ++j)
		{
			// double, not real
			double dx = centerPos[i].x - otherPos[j].x;
			double dy = centerPos[i].y - otherPos[j].y;
			double curDistSqr = dx*dx + dy*dy;
			if (minDistSqr > curDistSqr)
				minDistSqr = curDistSqr;
		}
	}

	// double, not real
	double dist = sqrtf(minDistSqr);
	Int minRadius = REAL_TO_INT_CEIL( dist / m_cellSize );

	return minRadius;
}
#endif

#ifdef FASTER_GCO
//-----------------------------------------------------------------------------
void PartitionManager::calcRadiusVec()
{
	Real cellSize = getCellSize();
	Int cx = getCellCountX();
	Int cy = getCellCountY();

	// double, not real
	double dx = (double)cx * (double)cellSize;
	double dy = (double)cy * (double)cellSize;
	double maxPossibleDist = sqrt(dx*dx + dy*dy);
	
	m_maxGcoRadius = REAL_TO_INT_CEIL(maxPossibleDist / cellSize);
	
	m_radiusVec.clear();
	m_radiusVec.resize(m_maxGcoRadius+1, OffsetVec());

	ICoord2D cur;
	for (cur.y = -cy+1; cur.y < cy; ++cur.y)
	{
		for (cur.x = -cx+1; cur.x < cx; ++cur.x)
		{
			/*
				m_radiusVec[curRadius] contains a list of the cells (foo) that could
				contain objects that are <= (curRadius * cellSize) distance away from cell (0,0).
			*/
			Int curRadius = calcMinRadius(cur);
			DEBUG_ASSERTCRASH(curRadius <= m_maxGcoRadius, ("expected max of %d but got %d\n",m_maxGcoRadius,curRadius));
			if (curRadius <= m_maxGcoRadius)
				m_radiusVec[curRadius].push_back(cur);
		}
	}

#if defined(_DEBUG) || defined(_INTERNAL)
	Int total = 0;
	for (Int i = 0; i <= m_maxGcoRadius; ++i)
	{
		total += m_radiusVec[i].size();
		//DEBUG_LOG(("radius %d has %d entries\n",i,m_radiusVec[i].size()));
	}
	DEBUG_ASSERTCRASH(total == (cx*2-1)*(cy*2-1),("expected %d, got %d\n",(cx*2-1)*(cy*2-1),total));
#endif

	m_ringOffsets.clear();
	m_ringStart.clear();
	m_ringStart.reserve(m_maxGcoRadius+2);
	for (Int i = 0; i <= m_maxGcoRadius; ++i)
	{
		m_ringStart.push_back((Int)m_ringOffsets.size());
		m_ringOffsets.insert(m_ringOffsets.end(), m_radiusVec[i].begin(), m_radiusVec[i].end());
	}
	m_ringStart.push_back((Int)m_ringOffsets.size());
}
#endif

//-----------------------------------------------------------------------------
/* LOGIC-PARALLEL.md, the first parallel pass: a gathering range query split across the logic
	 thread's job pool, giving the answer it gives on one thread.

	 The walk, ring offsets or the master module list, is cut into chunks in its own order. Each chunk
	 measures and filters its share on whatever thread takes it and keeps what passes, in order, in a
	 block of its own; it writes nothing else, not even a module's done flag. Then the calling thread
	 goes through the chunks in order and inserts. An Object that touches several cells can pass in
	 several chunks; the first of those in walk order is the cell the serial walk met it in first,
	 because whether it passes does not depend on which of its cells it was met in, and the done flag,
	 set here on one thread, drops the others. The iterator ends up with the same Objects, the same
	 distances and the same order as the serial walk, at any number of threads. A chunk that fills its
	 block stops at the cell or module that did not fit, and the calling thread walks the rest of that
	 chunk itself the serial way. */
namespace
{
	enum
	{
		GATHER_CHUNKS = 64,					///< items of one fork, four a thread at sixteen threads
		GATHER_CHUNK_HITS = 1024,		///< what one chunk keeps before it hands the rest back
		GATHER_MIN_CHUNK = 256,			///< ring offsets or modules a chunk takes at least
		GATHER_MIN_RINGS = 4096,		///< ring offsets below which the fork costs more than it saves
		GATHER_MIN_MODULES = 1024		///< likewise for the master list
	};

	struct GatherHit
	{
		PartitionData *mod;
		Real distSqr;
	};

	struct GatherJob
	{
		// the query
		const Coord3D *objPos;
		const Object *objToUse;
		const Object *self;
		DistCalcProc distProc;
		Real maxDistSqr;
		PartitionFilter **filters;
		PlayerMaskType onlyPlayers;
		// the walk: ring offsets around a cell, or the master list flattened
		PartitionManager *mgr;
		Int cellCenterX, cellCenterY;
		const ICoord2D *offsets;
		PartitionData *const *modules;
		Int itemCount;
		Int chunkCount;
		Int chunkSize;
		// each chunk's own; nothing else is written inside the fork
		GatherHit *hits;
		Int hitCount[ GATHER_CHUNKS ];
		Int stoppedAt[ GATHER_CHUNKS ];		///< the item the chunk had no room for, or its end
		Int visited[ GATHER_CHUNKS ];
	};

	// sized on the logic thread before a fork, never inside one (JobSystem.h rule 1)
	std::vector<GatherHit> s_gatherHits;

	// PartitionManager::JobQueryGuard's state: guards alive on this thread, and whether a whole query was refused under them
	thread_local Int		s_jobQueryGuards = 0;
	thread_local Bool		s_jobQueryRefused = FALSE;

	// since the process started, for HEADLESS JOBS: gathers split, chunks that handed a tail back, and
	// the wall time in the fork and in the merge after it (a log line only; nothing decides on it)
	Int s_gathersSplit = 0;
	Int s_gatherTailsHandedBack = 0;
	Real s_gatherForkMS = 0.0f;
	Real s_gatherMergeMS = 0.0f;

	Bool filtersAreReadOnly( PartitionFilter **filters )
	{
		for (PartitionFilter **fp = filters; fp && *fp; ++fp)
		{
			if (!(*fp)->isReadOnly())
				return FALSE;
		}
		return TRUE;
	}

	Int gatherChunkEnd( const GatherJob &job, Int chunk )
	{
		return minInt( (chunk + 1) * job.chunkSize, job.itemCount );
	}

	void gatherRingChunk( Int chunk, void *context )
	{
		GatherJob &job = *(GatherJob *)context;
		const Int end = gatherChunkEnd( job, chunk );
		GatherHit *hits = &job.hits[ chunk * GATHER_CHUNK_HITS ];
		Int kept = 0;
		Int visited = 0;
		Int i = chunk * job.chunkSize;
		for ( ; i < end; ++i )
		{
			PartitionCell *cell = job.mgr->getCellAt( job.cellCenterX + job.offsets[ i ].x, job.cellCenterY + job.offsets[ i ].y );
			if (cell == NULL)
				continue;
			if (job.onlyPlayers != PLAYERMASK_ALL && !cell->hasCoiOfPlayers( job.onlyPlayers ))
				continue;

			const Int keptBefore = kept;
			const Int visitedBefore = visited;
			Bool full = FALSE;
			for (CellAndObjectIntersection *coi = cell->getFirstCoiInCell(); coi; coi = coi->getNextCoi())
			{
				PartitionData *mod = coi->getModule();
				Object *obj = mod->getObject();
				++visited;
				if (obj == job.self || obj == NULL || partitionModuleOutside( mod, job.onlyPlayers ))
					continue;

				Real distSqr;
				Coord3D distVec;
				if (!(*job.distProc)( job.objPos, job.objToUse, obj->getPosition(), obj, distSqr, distVec, job.maxDistSqr ))
					continue;
				if (!filtersAllow( job.filters, obj ))
					continue;

				if (kept == GATHER_CHUNK_HITS)
				{
					full = TRUE;
					break;
				}
				hits[ kept ].mod = mod;
				hits[ kept ].distSqr = distSqr;
				++kept;
			}
			if (full)
			{
				// the cell goes back whole, so the serial walk of the rest meets it as it would have
				kept = keptBefore;
				visited = visitedBefore;
				break;
			}
		}
		job.hitCount[ chunk ] = kept;
		job.stoppedAt[ chunk ] = i;
		job.visited[ chunk ] = visited;
	}

	/** Item i of the master-list walk: the module array from the back, the list's order. NULL for a hole. */
	inline PartitionData *gatherModuleAt( const GatherJob &job, Int i )
	{
		return job.modules[ job.itemCount - 1 - i ];
	}

	void gatherModuleChunk( Int chunk, void *context )
	{
		GatherJob &job = *(GatherJob *)context;
		const Int end = gatherChunkEnd( job, chunk );
		GatherHit *hits = &job.hits[ chunk * GATHER_CHUNK_HITS ];
		Int kept = 0;
		Int visited = 0;
		Int i = chunk * job.chunkSize;
		for ( ; i < end; ++i )
		{
			// the serial walk's two cursors (getClosestObjects): the module further on, then its Object
			if (i + 16 < end && gatherModuleAt( job, i + 16 ))
				prefetchLine( gatherModuleAt( job, i + 16 ) );
			if (i + 8 < end && gatherModuleAt( job, i + 8 ))
			{
				const Object *aheadObj = gatherModuleAt( job, i + 8 )->getObject();
				if (aheadObj)
				{
					prefetchLine( aheadObj->getPosition() );
					prefetchLine( &aheadObj->getGeometryInfo() );
				}
			}

			PartitionData *mod = gatherModuleAt( job, i );
			if (mod == NULL || mod->friend_getCoiInUseCount() == 0)
				continue;

			Object *obj = mod->getObject();
			if (obj != job.self && obj != NULL && !partitionModuleOutside( mod, job.onlyPlayers ))
			{
				Real distSqr;
				Coord3D distVec;
				if ((*job.distProc)( job.objPos, job.objToUse, obj->getPosition(), obj, distSqr, distVec, job.maxDistSqr )
						&& filtersAllow( job.filters, obj ))
				{
					if (kept == GATHER_CHUNK_HITS)
						break;		// this module goes back with the rest
					hits[ kept ].mod = mod;
					hits[ kept ].distSqr = distSqr;
					++kept;
				}
			}
			++visited;
		}
		job.hitCount[ chunk ] = kept;
		job.stoppedAt[ chunk ] = i;
		job.visited[ chunk ] = visited;
	}

	/** The serial ring walk's body for one offset, for what a full chunk handed back. */
	Int gatherRingSerially( const GatherJob &job, Int i, Int iterFlag, SimpleObjectIterator *iter )
	{
		PartitionCell *cell = job.mgr->getCellAt( job.cellCenterX + job.offsets[ i ].x, job.cellCenterY + job.offsets[ i ].y );
		if (cell == NULL)
			return 0;
		if (job.onlyPlayers != PLAYERMASK_ALL && !cell->hasCoiOfPlayers( job.onlyPlayers ))
			return 0;

		Int visited = 0;
		for (CellAndObjectIntersection *coi = cell->getFirstCoiInCell(); coi; coi = coi->getNextCoi())
		{
			PartitionData *mod = coi->getModule();
			Object *obj = mod->getObject();
			++visited;
			if (obj == job.self || obj == NULL || partitionModuleOutside( mod, job.onlyPlayers ))
				continue;
			if (mod->friend_getDoneFlag() == iterFlag)
				continue;
			mod->friend_setDoneFlag( iterFlag );

			Real distSqr;
			Coord3D distVec;
			if (!(*job.distProc)( job.objPos, job.objToUse, obj->getPosition(), obj, distSqr, distVec, job.maxDistSqr ))
				continue;
			if (!filtersAllow( job.filters, obj ))
				continue;
			iter->insert( obj, distSqr );
		}
		return visited;
	}

	/** Likewise for one module of the master list. */
	Int gatherModuleSerially( const GatherJob &job, Int i, SimpleObjectIterator *iter )
	{
		PartitionData *mod = gatherModuleAt( job, i );
		if (mod == NULL || mod->friend_getCoiInUseCount() == 0)
			return 0;
		Object *obj = mod->getObject();
		if (obj == job.self || obj == NULL || partitionModuleOutside( mod, job.onlyPlayers ))
			return 1;

		Real distSqr;
		Coord3D distVec;
		if (!(*job.distProc)( job.objPos, job.objToUse, obj->getPosition(), obj, distSqr, distVec, job.maxDistSqr ))
			return 1;
		if (filtersAllow( job.filters, obj ))
			iter->insert( obj, distSqr );
		return 1;
	}

	/** Fork the chunks, then insert their hits in walk order on this thread. Returns the coi visits,
		* for the query counter. */
	Int runGather( GatherJob &job, Bool ring, Int iterFlag, SimpleObjectIterator *iter )
	{
		if (s_gatherHits.empty())
			s_gatherHits.resize( GATHER_CHUNKS * GATHER_CHUNK_HITS );
		job.hits = &s_gatherHits[ 0 ];
		job.chunkCount = minInt( (Int)GATHER_CHUNKS, (job.itemCount + GATHER_MIN_CHUNK - 1) / GATHER_MIN_CHUNK );
		job.chunkSize = (job.itemCount + job.chunkCount - 1) / job.chunkCount;

		const std::chrono::steady_clock::time_point forkStart = std::chrono::steady_clock::now();
		JobSystem::parallel_for( job.chunkCount, 1, ring ? gatherRingChunk : gatherModuleChunk, &job );
		const std::chrono::steady_clock::time_point mergeStart = std::chrono::steady_clock::now();
		++s_gathersSplit;

		Int visited = 0;
		for (Int c = 0; c < job.chunkCount; ++c)
		{
			const GatherHit *hits = &job.hits[ c * GATHER_CHUNK_HITS ];
			for (Int k = 0; k < job.hitCount[ c ]; ++k)
			{
				PartitionData *mod = hits[ k ].mod;
				if (ring)
				{
					if (mod->friend_getDoneFlag() == iterFlag)
						continue;
					mod->friend_setDoneFlag( iterFlag );
				}
				iter->insert( mod->getObject(), hits[ k ].distSqr );
			}
			visited += job.visited[ c ];

			const Int end = gatherChunkEnd( job, c );
			if (job.stoppedAt[ c ] < end)
				++s_gatherTailsHandedBack;
			for (Int i = job.stoppedAt[ c ]; i < end; ++i)
				visited += ring ? gatherRingSerially( job, i, iterFlag, iter ) : gatherModuleSerially( job, i, iter );
		}

		const std::chrono::steady_clock::time_point mergeEnd = std::chrono::steady_clock::now();
		s_gatherForkMS += std::chrono::duration<Real, std::milli>( mergeStart - forkStart ).count();
		s_gatherMergeMS += std::chrono::duration<Real, std::milli>( mergeEnd - mergeStart ).count();
		return visited;
	}

	/** Whether this gather may fork: on the tick's own thread (or the main thread in a map's load tick),
		* never from the render's window, whose reads must not touch these buffers, never from inside a
		* job, and only with filters that only read. */
	Bool mayGatherInParallel( PartitionFilter **filters )
	{
		return !LogicThread::isInsideWindow() && !JobSystem::isInsideJob() && filtersAreReadOnly( filters );
	}
}

/** For the HEADLESS JOBS line (GameEngine.cpp): how many gathers were split, how many chunks handed a
	* tail back, and the milliseconds spent forking them and merging what they found. */
void PartitionManager_splitGatherCounts( Int &split, Int &tailsHandedBack, Real &forkMS, Real &mergeMS )
{
	split = s_gathersSplit;
	tailsHandedBack = s_gatherTailsHandedBack;
	forkMS = s_gatherForkMS;
	mergeMS = s_gatherMergeMS;
}

//-----------------------------------------------------------------------------
void PartitionManager::prepareJobGathers( void )
{
	const Int slots = minInt( JobSystem::workerCount() + 1, (Int)JOB_GATHER_SLOTS );
	for (Int s = 0; s < slots; ++s)
	{
		if (m_jobStamps[s].size() < m_moduleArray.size())
			m_jobStamps[s].resize( m_moduleArray.size(), 0 );
	}
}

//-----------------------------------------------------------------------------
/* getClosestObjects' gathering walk, both forms, kept step for step: the master list from the back when
	 the range covers the map, otherwise the rings out to the same limit, cells skipped on onlyPlayers the
	 same way, an Object met twice dropped at the second meeting. Only the visited mark differs: this
	 thread's stamp array, indexed by the module's place in m_moduleArray, against an epoch counted per
	 thread, where the serial walk writes a done flag every query shares. */
Bool PartitionManager::gatherFromJob( const Object *obj, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
																			PlayerMaskType onlyPlayers, JobGather &out )
{
	out.count = 0;
	out.overflowed = FALSE;
	out.objectsLookedAt = 0;

	const Int slot = JobSystem::threadSlot();
	if (slot >= JOB_GATHER_SLOTS || m_jobStamps[slot].size() < m_moduleArray.size() || !filtersAreReadOnly( filters ))
		return FALSE;
	Int *stamps = m_moduleArray.empty() ? NULL : &m_jobStamps[slot][0];
	// ponytail: an Int epoch a thread wraps after two billion gathers, days of play; clear the stamps there if it ever matters
	const Int epoch = ++m_jobEpoch[slot].m_count;

	DistCalcProc distProc = theDistCalcProcs[dc];
	const Coord3D *objPos = obj->getPosition();
	const Real maxDistSqr = maxDist * maxDist;
	Int cellCenterX, cellCenterY;
	worldToCell( objPos->x, objPos->y, &cellCenterX, &cellCenterY );

	Int maxRadius = m_maxGcoRadius;
	if (maxDist < HUGE_DIST)
		maxRadius = minInt( m_maxGcoRadius, worldToCellDist( maxDist ) );

	if (maxRadius >= m_maxGcoRadius)
	{
		for (Int i = (Int)m_moduleArray.size() - 1; i >= 0; --i)
		{
			PartitionData *mod = m_moduleArray[ i ];
			if (mod == NULL || mod->friend_getCoiInUseCount() == 0)
				continue;
			Object *other = mod->getObject();
			++out.objectsLookedAt;
			if (other == obj || other == NULL)
				continue;

			Real distSqr;
			Coord3D distVec;
			if (!(*distProc)( objPos, obj, other->getPosition(), other, distSqr, distVec, maxDistSqr ))
				continue;
			if (!filtersAllow( filters, other ))
				continue;
			if (out.count == out.capacity)
			{
				out.overflowed = TRUE;
				return TRUE;
			}
			out.objects[ out.count ] = other;
			out.distSqr[ out.count ] = distSqr;
			++out.count;
		}
		return TRUE;
	}

	Int maxRadiusLimit = maxRadius;
	ICoord2D farthestOnMap;
	farthestOnMap.x = maxInt( cellCenterX, m_cellCountX - 1 - cellCenterX );
	farthestOnMap.y = maxInt( cellCenterY, m_cellCountY - 1 - cellCenterY );
	if (maxRadiusLimit >= maxInt( farthestOnMap.x, farthestOnMap.y ))
		maxRadiusLimit = minInt( maxRadiusLimit, calcMinRadius( farthestOnMap ) );
	if (maxRadiusLimit < 0 || maxRadiusLimit + 1 >= (Int)m_ringStart.size())
		return TRUE;

	const Int offsetCount = m_ringStart[ maxRadiusLimit + 1 ];
	for (Int o = 0; o < offsetCount; ++o)
	{
		PartitionCell *cell = getCellAt( cellCenterX + m_ringOffsets[ o ].x, cellCenterY + m_ringOffsets[ o ].y );
		if (cell == NULL)
			continue;
		if (onlyPlayers != PLAYERMASK_ALL && !cell->hasCoiOfPlayers( onlyPlayers ))
			continue;

		for (CellAndObjectIntersection *coi = cell->getFirstCoiInCell(); coi; coi = coi->getNextCoi())
		{
			PartitionData *mod = coi->getModule();
			Object *other = mod->getObject();
			++out.objectsLookedAt;
			if (other == obj || other == NULL)
				continue;
			Int &stamp = stamps[ mod->friend_getModuleIndex() ];
			if (stamp == epoch)
				continue;
			stamp = epoch;

			Real distSqr;
			Coord3D distVec;
			if (!(*distProc)( objPos, obj, other->getPosition(), other, distSqr, distVec, maxDistSqr ))
				continue;
			if (!filtersAllow( filters, other ))
				continue;
			if (out.count == out.capacity)
			{
				out.overflowed = TRUE;
				return TRUE;
			}
			out.objects[ out.count ] = other;
			out.distSqr[ out.count ] = distSqr;
			++out.count;
		}
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
//DECLARE_PERF_TIMER(getClosestObjects)
Object *PartitionManager::getClosestObjects(
	const Object *obj, 
	const Coord3D *pos, 
	Real maxDist, 
	DistanceCalculationType dc, 
	PartitionFilter **filters, 
	SimpleObjectIterator *iterArg,	// if nonnull, append ALL satisfactory objects to the iterator (not just the single closest)
	Real *closestDistArg,
	Coord3D *closestVecArg,
	PlayerMaskType onlyPlayers,
	Bool anyWillDo,
	Bool walkAsGather
)
{
	//USE_PERF_TIMER(getClosestObjects)
	// theIterFlag and each module's done flag below are shared by every scan; one from the render
	// beside a tick lets the tick's own scan skip an object, so a different target and a desync
	LOGIC_WINDOW_READ( WINDOW_PARTITION_ITERATE );

	// ... and a logic job's search under a JobQueryGuard may not touch them either (see the guard)
	if (s_jobQueryGuards > 0)
	{
		s_jobQueryRefused = TRUE;
		if (closestDistArg)
			*closestDistArg = maxDist;
		return NULL;
	}

#ifdef DUMP_PERF_STATS
	if (TheGameLogic->getFrame() != s_gcoPerfFrame)
	{
		s_gcoPerfFrame = TheGameLogic->getFrame();
		s_countInClosestObjectsThisFrame = 0;
		s_timeInClosestObjectsThisFrame = 0;
	}
	++s_countInClosestObjects;
	++s_countInClosestObjectsThisFrame;

	Int64 startTime64;
	GetPrecisionTimer(&startTime64);
#endif
	
#ifdef _DEBUG
	static Int theEntrancyCount = 0;
	DEBUG_ASSERTCRASH(theEntrancyCount == 0, ("sorry, this routine is not reentrant"));
	++theEntrancyCount;
#endif

	DEBUG_ASSERTCRASH((obj==NULL) != (pos == NULL), ("either obj or pos must be null"));

	DistCalcProc distProc = theDistCalcProcs[dc];

	const Coord3D *objPos;
	const Object *objToUse;
	if (pos) 
	{
		objPos = pos;
		objToUse = NULL;
	}
	else
	{
		objPos = obj->getPosition();
		objToUse = obj;
	}
	/* This is the single most expensive function in an eight-player match - 9.6% of the whole game
		 in a sampling profile - and nothing said whether that was a few enormous queries or a great
		 many small ones. Two counters, read by the slow-frame log, which is the difference between
		 knowing and guessing. */
	++thePartitionQueries;
	// the gathering form is the dear one: it keeps every survivor, sorted, in a pooled iterator
	if (iterArg)
		++thePartitionGathers;

	Int cellCenterX, cellCenterY;
	worldToCell(objPos->x, objPos->y, &cellCenterX, &cellCenterY);

	Object* closestObj = NULL;
	Real closestDistSqr = maxDist * maxDist;	// if it's not closer than this, we shouldn't consider it anyway...
	Coord3D closestVec;

#ifdef FASTER_GCO

	Int maxRadius = m_maxGcoRadius;
	if (maxDist < HUGE_DIST)
	{
		// don't go outwards any farther than necessary.
		maxRadius = minInt(m_maxGcoRadius, worldToCellDist(maxDist));
	}
#if defined(INTENSE_DEBUG)
	/*
		Note, if you ever enable this code, be forewarned that it can give
		you "false positives" for objects that are located just off the map... (srj)
	*/
	Int maxRadiusLimit = maxRadius + 3;
	if (maxRadiusLimit > m_maxGcoRadius) maxRadiusLimit = m_maxGcoRadius;
#else
	Int maxRadiusLimit = maxRadius;
#endif

	Bool foundAny = false;

	static Int theIterFlag = 1;	// nonzero, thanks
	++theIterFlag;

	/* A gathering query keeps everything in range in whatever order it finds it, and the caller sorts
		 afterwards. When the range covers the whole map the ring walk below still steps through every
		 cell offset either side of the centre, four times the map's cells and most of them off it: a
		 hunting unit's whole-map search spent 15-33ms there to find 3,600 objects. The master module
		 list holds exactly the objects that sit in cells, so walking it gathers the same set. */
	GatherJob gather;
	if (iterArg)
	{
		gather.objPos = objPos;
		gather.objToUse = objToUse;
		gather.self = obj;
		gather.distProc = distProc;
		gather.maxDistSqr = closestDistSqr;
		gather.filters = filters;
		gather.onlyPlayers = onlyPlayers;
		gather.mgr = this;
		gather.cellCenterX = cellCenterX;
		gather.cellCenterY = cellCenterY;
		gather.offsets = NULL;
		gather.modules = NULL;
		gather.itemCount = 0;
	}

	// The array's size counts holes, and the client's ghosts come and go per machine, so one machine may
	// split a gather another walks whole; both give the same Objects in the same order.
	if (iterArg && maxRadius >= m_maxGcoRadius && (Int)m_moduleArray.size() >= GATHER_MIN_MODULES && mayGatherInParallel(filters))
	{
		gather.modules = &m_moduleArray[0];
		gather.itemCount = (Int)m_moduleArray.size();
		thePartitionQueryObjects += runGather(gather, FALSE, theIterFlag, iterArg);
		maxRadiusLimit = -1;	// nothing left for the ring walk to find
	}

	if ((iterArg || (anyWillDo && walkAsGather)) && maxRadius >= m_maxGcoRadius && maxRadiusLimit >= 0)
	{
		/* Every module's Object lies somewhere else in memory, and the distance test waited on a miss for
			 its position and geometry, one object after the next. The walk used to wait on each module's
			 m_next too, most of a hunt scan's time; the module array has them side by side, so the module a
			 few places on and its Object's lines are asked for early, two cursors deep. It is walked from the
			 back, which is the list's order, so the walk, its order and what it finds are unchanged. */
		const Int WALK_PREFETCH_MODULE = 16;
		const Int WALK_PREFETCH_OBJECT = 8;
		PartitionData *const *modules = m_moduleArray.empty() ? NULL : &m_moduleArray[0];
		for (Int i = (Int)m_moduleArray.size() - 1; i >= 0; --i)
		{
			if (i >= WALK_PREFETCH_MODULE && modules[i - WALK_PREFETCH_MODULE])
				prefetchLine(modules[i - WALK_PREFETCH_MODULE]);
			if (i >= WALK_PREFETCH_OBJECT && modules[i - WALK_PREFETCH_OBJECT])
			{
				const Object *aheadObj = modules[i - WALK_PREFETCH_OBJECT]->getObject();
				if (aheadObj)
				{
					prefetchLine(aheadObj->getPosition());
					prefetchLine(&aheadObj->getGeometryInfo());
				}
			}

			PartitionData *thisMod = modules[i];
			if (thisMod == NULL || thisMod->friend_getCoiInUseCount() == 0)
				continue;

			Object *thisObj = thisMod->getObject();
			++thePartitionQueryObjects;
			if (thisObj == obj || thisObj == NULL)
				continue;
			if (partitionModuleOutside(thisMod, onlyPlayers))
				continue;

			Real thisDistSqr;
			Coord3D distVec;
			if (!(*distProc)(objPos, objToUse, thisObj->getPosition(), thisObj, thisDistSqr, distVec, closestDistSqr))
				continue;

			if (!filtersAllow(filters, thisObj))
				continue;

			if (anyWillDo)
			{
				closestObj = thisObj;
				closestDistSqr = thisDistSqr;
				closestVec = distVec;
				break;
			}

			iterArg->insert(thisObj, thisDistSqr);
		}
		maxRadiusLimit = -1;	// nothing left for the ring walk to find
	}

	/* Every offset past the on-map cell farthest from the centre lands off the map, where getCellAt
		 returns NULL, yet a REALLY_FAR search that found nothing stepped through all of them. A ring's
		 radius never shrinks as the offset grows on either axis, so the farthest corner cell bounds
		 every on-map one. Its radius is at least its longer side less one, so a nearer limit, which is
		 every small search, skips the lookup. */
	ICoord2D farthestOnMap;
	farthestOnMap.x = maxInt(cellCenterX, m_cellCountX - 1 - cellCenterX);
	farthestOnMap.y = maxInt(cellCenterY, m_cellCountY - 1 - cellCenterY);
	if (maxRadiusLimit >= maxInt(farthestOnMap.x, farthestOnMap.y))
		maxRadiusLimit = minInt(maxRadiusLimit, calcMinRadius(farthestOnMap));

	// a gather walks every ring to the limit whatever it finds, so the rings can be split
	if (iterArg && maxRadiusLimit >= 0 && maxRadiusLimit + 1 < (Int)m_ringStart.size()
			&& m_ringStart[maxRadiusLimit + 1] >= GATHER_MIN_RINGS && mayGatherInParallel(filters))
	{
		gather.offsets = &m_ringOffsets[0];
		gather.itemCount = m_ringStart[maxRadiusLimit + 1];
		thePartitionQueryObjects += runGather(gather, TRUE, theIterFlag, iterArg);
		maxRadiusLimit = -1;
	}

	/*
		m_radiusVec[curRadius] contains a list of the cells (foo) that could
		contain objects that are <= (curRadius * cellSize) distance away from cell (0,0).
	*/
	/* The cells of a ring lie scattered through a grid of cells some 300 bytes apiece, so nearly every
		 one is a cache miss, and the empty-or-not test on each keeps the processor from running ahead to
		 the next. So each step asks for the cell a few places further on, and its line is in by the time
		 the walk gets there. The walk itself, its order and what it finds are unchanged. */
	const Int GCO_PREFETCH_AHEAD = 8;
  for (Int curRadius = 0; curRadius <= maxRadiusLimit; ++curRadius)
  {
    const OffsetVec& offsets = m_radiusVec[curRadius];
		if (offsets.empty())
			continue;
    for (OffsetVec::const_iterator it = offsets.begin(); it != offsets.end(); ++it)
		{
			if (offsets.end() - it > GCO_PREFETCH_AHEAD)
			{
				const ICoord2D& ahead = *(it + GCO_PREFETCH_AHEAD);
				const PartitionCell *aheadCell = getCellAt(cellCenterX + ahead.x, cellCenterY + ahead.y);
				if (aheadCell)
					prefetchLine(aheadCell->getHotFieldsAddress());
			}

			PartitionCell* thisCell = getCellAt(cellCenterX + it->x, cellCenterY + it->y);
			if (thisCell == NULL)
				continue;

			// An idle guard asks this for enemies only, and most cells around it hold its own base
			// or nothing; every Object there would fail the filters anyway, so the answer is the same.
			if (onlyPlayers != PLAYERMASK_ALL && !thisCell->hasCoiOfPlayers(onlyPlayers))
				continue;

			for (CellAndObjectIntersection *thisCoi = thisCell->getFirstCoiInCell(); thisCoi; thisCoi = thisCoi->getNextCoi())
			{
				PartitionData *thisMod = thisCoi->getModule();
				Object *thisObj = thisMod->getObject();
				++thePartitionQueryObjects;

				// never compare against ourself.
				if (thisObj == obj || thisObj == NULL)
					continue;
				if (partitionModuleOutside(thisMod, onlyPlayers))
					continue;

				// since an object can exist in multiple COIs, we use this to avoid processing
				// the same one more than once.
				if (thisMod->friend_getDoneFlag() == theIterFlag)
					continue;
				thisMod->friend_setDoneFlag(theIterFlag);
			
				Real thisDistSqr;
				Coord3D distVec;
				if (!(*distProc)(objPos, objToUse, thisObj->getPosition(), thisObj, thisDistSqr, distVec, closestDistSqr))
					continue;

				if (!filtersAllow(filters, thisObj))
					continue;

				// ok, this is within the range, and the filters allow it.
				// add it to the iter, if we have one....
				if (iterArg)
				{
					iterArg->insert(thisObj, thisDistSqr);
				}
				else
				{
					// hey, this is the new closest object! cool.
					// (note that we can't break out now 'cuz we have to finish examining the
					// rest of curRadius)
					closestObj = thisObj;
					closestDistSqr = thisDistSqr;
					closestVec = distVec;

					if (!foundAny)
					{
						// if not adding to iterArg, we want to stop once we have the closest object. 
						maxRadiusLimit = curRadius;
					}
					foundAny = true;
					if (anyWillDo)
						break;
				}

			} // next coi
			if (anyWillDo && foundAny)
				break;
		}	// next cell in this radius
  } // next radius

#else // not FASTER_GCO

	CellOutwardIterator iter(this, cellCenterX, cellCenterY);
	if (maxDist < HUGE_DIST)
	{
		// don't go outwards any farther than necessary.
		Int max = worldToCellDist(maxDist) + 1;
		// default value for "max" is largest possible, based on map size, so we should
		// never make it any larger than that
		if (max < iter.getMaxRadius())
			iter.setMaxRadius(max);
	}

	Bool foundAny = false;

	static Int theIterFlag = 1;	// nonzero, thanks
	++theIterFlag;

	PartitionCell *thisCell;
	while ((thisCell = iter.nextNonEmpty()) != NULL)
	{
		CellAndObjectIntersection *nextCoi;
		for (CellAndObjectIntersection *thisCoi = thisCell->getFirstCoiInCell(); thisCoi; thisCoi = nextCoi)
		{
			nextCoi = thisCoi->getNextCoi();
		
			PartitionData *thisMod = thisCoi->getModule();

			Object *thisObj = thisMod->getObject();

			// never compare against ourself.
			if (thisObj == obj) 
				continue;

			if (thisMod->friend_getDoneFlag() == theIterFlag)
				continue;

			thisMod->friend_setDoneFlag(theIterFlag);
		
			// hmm, ok, calc the distance.
			Real thisDistSqr;
			Coord3D distVec;
			if (!(*distProc)(objPos, objToUse, thisObj->getPosition(), thisObj, &thisDistSqr, &distVec, closestDistSqr))
				continue;

			// check the filters now
			if (!filtersAllow(filters, thisObj))
				continue;

			// ok, guess this is a winner!
			if (iterArg)
			{
				iterArg->insert(thisObj, thisDistSqr);
			}
			else
			{
				closestObj = thisObj;
				closestDistSqr = thisDistSqr;
				closestVec = distVec;

				if (!foundAny)
				{
					// if not adding to iterArg, we want to stop once we have the closest object. 
					// since all objects in this radius (and the next radius, due to slop) might
					// be slightly closer, we still have to check all of them. so set the termination
					// radius to be our-current-radius-plus-1. (if we ARE adding to the iterArg, we skip
					// this, cuz we want to go all the way out to the original max we specified as an arg.)
					iter.setMaxRadius(iter.getCurCellRadius() + 2);
				}
				foundAny = true;
			}
		}
	}
	
#endif  // not FASTER_GCO

	if (closestVecArg)
	{
		*closestVecArg = closestVec;
	}
	if (closestDistArg)
	{
		*closestDistArg = (Real)sqrtf(closestDistSqr);
	}

#ifdef _DEBUG
	--theEntrancyCount;
#endif
#ifdef DUMP_PERF_STATS
	Int64 endTime64;
	GetPrecisionTimer(&endTime64);
	Int64 delta = (endTime64 - startTime64);
	s_timeInClosestObjects += delta;
	s_timeInClosestObjectsThisFrame += delta;
#endif

	return closestObj;	// might be null...
}


//-----------------------------------------------------------------------------
Object *PartitionManager::getClosestObject(
	const Object *obj, 
	Real maxDist, 
	DistanceCalculationType dc, 
	PartitionFilter **filters, 
	Real *closestDist,
	Coord3D *closestDistVec,
	PlayerMaskType onlyPlayers
)
{
	return getClosestObjects(obj, NULL, maxDist, dc, filters, NULL, closestDist, closestDistVec, onlyPlayers);
}

//-----------------------------------------------------------------------------
Object *PartitionManager::getClosestObject(
	const Coord3D *pos, 
	Real maxDist, 
	DistanceCalculationType dc, 
	PartitionFilter **filters, 
	Real *closestDist,
	Coord3D *closestDistVec,
	PlayerMaskType onlyPlayers
)
{
	return getClosestObjects(NULL, pos, maxDist, dc, filters, NULL, closestDist, closestDistVec, onlyPlayers);
}

//-----------------------------------------------------------------------------
Object *PartitionManager::getAnyObject(
	const Object *obj,
	Real maxDist,
	DistanceCalculationType dc,
	PartitionFilter **filters,
	PlayerMaskType onlyPlayers,
	Bool asGathered
)
{
	return getClosestObjects(obj, NULL, maxDist, dc, filters, NULL, NULL, NULL, onlyPlayers, true, asGathered);
}

//-----------------------------------------------------------------------------
/* A hunter's whole-map search walked every module to pick one enemy, most often one close by: 80% of all the
	 objects range queries looked at in a 32-player match. This walks the center grid in square rings out from
	 the asker, the wide Objects first, and before each ring tells the visitor how near anything still unseen
	 could be. Every Object not yet seen has its center in a cell of that ring or beyond, so outside the square
	 of the rings walked, and stands at least the center's distance to that square's edge less both bounding
	 circles away. It goes through the same tests the master-list walk puts each module to. */
Bool PartitionManager::visitNearestFirst( const Object *obj, Real maxDist, PartitionFilter **filters, PlayerMaskType onlyPlayers,
	PartitionNearestFirstVisitor *visitor )
{
	// the lists move on every transform change; the render reading them beside a tick would see one half moved
	LOGIC_WINDOW_READ( WINDOW_PARTITION_ITERATE );

	if (!m_centerGridValid)
		return FALSE;

	// the walk getClosestObjects would take: the master list when the range reaches every cell, else the rings
	PartitionGatherOrder order;
	order.m_manager = this;
#ifdef FASTER_GCO
	order.m_ringLimit = m_maxGcoRadius;
	if (maxDist < HUGE_DIST)
		order.m_ringLimit = minInt( m_maxGcoRadius, worldToCellDist( maxDist ) );
	order.m_rings = order.m_ringLimit < m_maxGcoRadius;
#else
	return FALSE;
#endif
	worldToCell( obj->getPosition()->x, obj->getPosition()->y, &order.m_cellX, &order.m_cellY );
	order.m_players = onlyPlayers;

	++thePartitionQueries;

	const Coord3D *pos = obj->getPosition();
	const Real myRadius = obj->getGeometryInfo().getBoundingCircleRadius();
	const Real maxDistSqr = maxDist * maxDist;
	DistCalcProc distProc = theDistCalcProcs[ FROM_BOUNDINGSPHERE_2D ];
	Int visited = 0;

	auto visitList = [&]( PartitionData *mod )
	{
		for ( ; mod; mod = mod->m_centerNext)
		{
			if (mod->m_coiInUseCount == 0)
				continue;
			Object *other = mod->getObject();
			++visited;
			if (other == obj || other == NULL)
				continue;
			if (partitionModuleOutside( mod, onlyPlayers ))
				continue;
			Real distSqr;
			Coord3D distVec;
			if (!(*distProc)( pos, obj, other->getPosition(), other, distSqr, distVec, maxDistSqr ))
				continue;
			if (!filtersAllow( filters, other ))
				continue;
			visitor->visit( other, distSqr, order );
		}
	};

	visitList( m_centerBig );

	Int cx, cy;
	{
		const Real fx = (pos->x - m_worldExtents.lo.x) * m_cellSizeInv;
		const Real fy = (pos->y - m_worldExtents.lo.y) * m_cellSizeInv;
		cx = fx >= 0.0f ? (fx < (Real)m_cellCountX ? (Int)fx : m_cellCountX - 1) : 0;
		cy = fy >= 0.0f ? (fy < (Real)m_cellCountY ? (Int)fy : m_cellCountY - 1) : 0;
	}
	const Int lastRing = maxInt( maxInt( cx, m_cellCountX - 1 - cx ), maxInt( cy, m_cellCountY - 1 - cy ) );
	// a world unit for the float sums on both sides: cell edges, the cell a center rounds into, the shrunken distance
	const Real SLACK = 1.0f;

	visitList( m_centerCells[ cy * m_cellCountX + cx ] );
	for (Int ring = 1; ring <= lastRing; ++ring)
	{
		// the nearest edge of the square of rings walked that still has cells past it
		Real edge = HUGE_DIST;
		Real d;
		if (cx - ring + 1 > 0 && (d = pos->x - (m_worldExtents.lo.x + (cx - ring + 1) * m_cellSize)) < edge)
			edge = d;
		if (cx + ring - 1 < m_cellCountX - 1 && (d = (m_worldExtents.lo.x + (cx + ring) * m_cellSize) - pos->x) < edge)
			edge = d;
		if (cy - ring + 1 > 0 && (d = pos->y - (m_worldExtents.lo.y + (cy - ring + 1) * m_cellSize)) < edge)
			edge = d;
		if (cy + ring - 1 < m_cellCountY - 1 && (d = (m_worldExtents.lo.y + (cy + ring) * m_cellSize) - pos->y) < edge)
			edge = d;
		const Real minDist = edge - myRadius - CENTER_GRID_MAX_RADIUS - SLACK;
		if (minDist > 0.0f && visitor->isSettled( minDist ))
			break;

		// the ring's top and bottom rows whole, then its two sides between them
		const Int x0 = maxInt( cx - ring, 0 ), x1 = minInt( cx + ring, m_cellCountX - 1 );
		if (cy - ring >= 0)
			for (Int x = x0; x <= x1; ++x)
				visitList( m_centerCells[ (cy - ring) * m_cellCountX + x ] );
		if (cy + ring < m_cellCountY)
			for (Int x = x0; x <= x1; ++x)
				visitList( m_centerCells[ (cy + ring) * m_cellCountX + x ] );
		const Int sideY0 = maxInt( cy - ring + 1, 0 ), sideY1 = minInt( cy + ring - 1, m_cellCountY - 1 );
		if (cx - ring >= 0)
			for (Int y = sideY0; y <= sideY1; ++y)
				visitList( m_centerCells[ y * m_cellCountX + (cx - ring) ] );
		if (cx + ring < m_cellCountX)
			for (Int y = sideY0; y <= sideY1; ++y)
				visitList( m_centerCells[ y * m_cellCountX + (cx + ring) ] );
	}

	thePartitionQueryObjects += visited;
	return TRUE;
}

//-----------------------------------------------------------------------------
/* The ring walk goes ring by ring, a ring's cells in m_radiusVec's order and a cell's COIs in list order, and
	 keeps an object where it first meets it: in a cell of a ring within the limit that a player of the mask
	 touches. Only the walk's own numbers decide this, the cells the object stood in at the last update included. */
Bool PartitionManager::ringMeeting( const PartitionGatherOrder &order, const Object *obj, Bool firstOnly, Int &ring, Int &slot, Int &place )
{
	const PartitionData *mod = obj->friend_getPartitionData();
	if (mod == NULL)
		return FALSE;
	Bool met = FALSE;
	const Int used = minInt( mod->m_coiInUseCount, mod->m_coiArrayCount );
	for (Int i = 0; i < used; ++i)
	{
		CellAndObjectIntersection *coi = &mod->m_coiArray[ i ];
		PartitionCell *cell = coi->getCell();
		if (cell == NULL || coi->getModule() == NULL)
			continue;
		ICoord2D offset;
		offset.x = cell->getCellX() - order.m_cellX;
		offset.y = cell->getCellY() - order.m_cellY;
		// the rings hold the offsets between two cells on the map; a center off it reaches no further
		if (offset.x <= -m_cellCountX || offset.x >= m_cellCountX || offset.y <= -m_cellCountY || offset.y >= m_cellCountY)
			continue;
		const Int r = calcMinRadius( offset );
		if (r > order.m_ringLimit)
			continue;
		if (order.m_players != PLAYERMASK_ALL && !cell->hasCoiOfPlayers( order.m_players ))
			continue;
		if (firstOnly)
			return TRUE;
		if (met && r > ring)
			continue;
		const OffsetVec &offsets = m_radiusVec[ r ];
		Int s = 0;
		while (s < (Int)offsets.size() && (offsets[ s ].x != offset.x || offsets[ s ].y != offset.y))
			++s;
		// one COI to a cell, so an equal ring and slot is never a second one
		if (met && r == ring && s > slot)
			continue;
		Int p = 0;
		for (CellAndObjectIntersection *c = cell->getFirstCoiInCell(); c && c != coi; c = c->getNextCoi())
			++p;
		ring = r;
		slot = s;
		place = p;
		met = TRUE;
	}
	return met;
}

//-----------------------------------------------------------------------------
Bool PartitionGatherOrder::holds( const Object *obj ) const
{
	Int ring, slot, place;
	return !m_rings || m_manager->ringMeeting( *this, obj, TRUE, ring, slot, place );
}

//-----------------------------------------------------------------------------
Bool PartitionGatherOrder::listsBefore( const Object *a, const Object *b ) const
{
	// either walk inserts at the head as it goes, so the list hands out last what it met first
	if (!m_rings)
		return a->friend_getPartitionData()->friend_getModuleIndex() < b->friend_getPartitionData()->friend_getModuleIndex();
	Int ringA = 0, slotA = 0, placeA = 0, ringB = 0, slotB = 0, placeB = 0;
	m_manager->ringMeeting( *this, a, FALSE, ringA, slotA, placeA );
	m_manager->ringMeeting( *this, b, FALSE, ringB, slotB, placeB );
	if (ringA != ringB)
		return ringA > ringB;
	if (slotA != slotB)
		return slotA > slotB;
	return placeA > placeB;
}

//-----------------------------------------------------------------------------
void PartitionManager::getVectorTo(const Object *obj, const Object *otherObj, DistanceCalculationType dc, Coord3D& vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real distSqr;
	(*distProc)(obj->getPosition(), obj, otherObj->getPosition(), otherObj, distSqr, vec, HUGE_DIST_SQR);
}

//-----------------------------------------------------------------------------
void PartitionManager::getVectorTo(const Object *obj, const Coord3D *pos, DistanceCalculationType dc, Coord3D& vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real distSqr;
	(*distProc)(obj->getPosition(), obj, pos, NULL, distSqr, vec, HUGE_DIST_SQR);
}

//-----------------------------------------------------------------------------
Real PartitionManager::getDistanceSquared(const Object *obj, const Object *otherObj, DistanceCalculationType dc, Coord3D *vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real thisDistSqr;
	Coord3D thisVec;
	(*distProc)(obj->getPosition(), obj, otherObj->getPosition(), otherObj, thisDistSqr, thisVec, HUGE_DIST_SQR);
	if (vec)
		*vec = thisVec;
	return thisDistSqr;
}

//-----------------------------------------------------------------------------
Real PartitionManager::getDistanceSquared(const Object *obj, const Coord3D *pos, DistanceCalculationType dc, Coord3D *vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real thisDistSqr;
	Coord3D thisVec;
	(*distProc)(obj->getPosition(), obj, pos, NULL, thisDistSqr, thisVec, HUGE_DIST_SQR);
	if (vec)
		*vec = thisVec;
	return thisDistSqr;
}

//-----------------------------------------------------------------------------
// Gets the distance if obj were at goalPos.  Used to calculate attack position paths.
Real PartitionManager::getGoalDistanceSquared(const Object *obj, const Coord3D *goalPos, const Object *otherObj, DistanceCalculationType dc, Coord3D *vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real thisDistSqr;
	Coord3D thisVec;
	(*distProc)(goalPos, obj, otherObj->getPosition(), otherObj, thisDistSqr, thisVec, HUGE_DIST_SQR);
	if (vec)
		*vec = thisVec;
	return thisDistSqr;
}

//-----------------------------------------------------------------------------
// Gets the distance if obj were at goalPos.  Used to calculate attack position paths.
Real PartitionManager::getGoalDistanceSquared(const Object *obj, const Coord3D *goalPos, const Coord3D *otherPos, DistanceCalculationType dc, Coord3D *vec)
{
	DistCalcProc distProc = theDistCalcProcs[dc];
	Real thisDistSqr;
	Coord3D thisVec;
	(*distProc)(goalPos, obj, otherPos, NULL, thisDistSqr, thisVec, HUGE_DIST_SQR);
	if (vec)
		*vec = thisVec;
	return thisDistSqr;
}

//-----------------------------------------------------------------------------
Real PartitionManager::getRelativeAngle2D( const Object *obj, const Object *otherObj )
{
	return getRelativeAngle2D(obj, otherObj->getPosition());
}

//-----------------------------------------------------------------------------
Real PartitionManager::getRelativeAngle2D( const Object *obj, const Coord3D *pos )
{
	Coord3D v;
	
	// compute vector to given position
	Coord3D objPos = *obj->getPosition();
	v.x = pos->x - objPos.x;
	v.y = pos->y - objPos.y;
	v.z = 0.0f;

	Real dist = (Real)sqrtf(sqr(v.x) + sqr(v.y));

	// normalize
	if (dist == 0.0f)
		return 0.0f;


	const Coord3D *dir = obj->getUnitDirectionVector2D();

	Real distInv = 1.0f / dist;
	v.x *= distInv;
	v.y *= distInv;
	v.z *= distInv;

	// dot of two unit vectors is cos of angle
	Real c = dir->x*v.x + dir->y*v.y; // + dir->z*v.z;

	// bound it in case of numerical error
	if (c < -1.0)
		c = -1.0;
	else if (c > 1.0)
		c = 1.0;

	Real value = (Real)ACos( c );

	// Determine sign by checking Z component of dir cross v
	// Note this is assumes 2D, and is identical to dotting the perpendicular of v with dir
	Real perpZ = dir->x * v.y - dir->y * v.x;
	if (perpZ < 0.0f)
		value = -value;

	// note: to make this 3D, 'dir' and 'v' can be normalized and dotted just as they are
	// to test sign, compute N = dir X v, then P = N x dir, then S = P . v, where sign of
	// S is sign of angle - MSB

	return value;
}

//-----------------------------------------------------------------------------
SimpleObjectIterator *PartitionManager::iterateObjectsInRange(
	const Object *obj,
	Real maxDist,
	DistanceCalculationType dc,
	PartitionFilter **filters,
	IterOrderType order,
	PlayerMaskType onlyPlayers
)
{
	MemoryPoolObjectHolder iterHolder;
	SimpleObjectIterator *iter = newInstance(SimpleObjectIterator);
	iterHolder.hold(iter);

	getClosestObjects(obj, NULL, maxDist, dc, filters, iter, NULL, NULL, onlyPlayers);

	iter->sort(order);
	iterHolder.release();
	return iter;
}

//-----------------------------------------------------------------------------
SimpleObjectIterator *PartitionManager::iterateObjectsInRange(
	const Coord3D *pos, 
	Real maxDist, 
	DistanceCalculationType dc, 
	PartitionFilter **filters,
	IterOrderType order,
	PlayerMaskType onlyPlayers
)
{
	MemoryPoolObjectHolder iterHolder;
	SimpleObjectIterator *iter = newInstance(SimpleObjectIterator);
	iterHolder.hold(iter);

	getClosestObjects(NULL, pos, maxDist, dc, filters, iter, NULL, NULL, onlyPlayers);

	iter->sort(order);
	iterHolder.release();
	return iter;
}

//-----------------------------------------------------------------------------
SimpleObjectIterator* PartitionManager::iteratePotentialCollisions(
	const Coord3D* pos, 
	const GeometryInfo& geom,
	Real angle,
	Bool use2D
)
{	
	Real maxDist = geom.getBoundingSphereRadius();
	maxDist *= 1.1f;	// just a little slop

	MemoryPoolObjectHolder iterHolder;
	SimpleObjectIterator *iter = newInstance(SimpleObjectIterator);
	iterHolder.hold(iter);

	PartitionFilterWouldCollide filter(*pos, geom, angle, true);
	PartitionFilter *filters[] = { &filter, NULL };

	getClosestObjects(NULL, pos, maxDist, use2D ? FROM_BOUNDINGSPHERE_2D : FROM_BOUNDINGSPHERE_3D, filters, iter, NULL, NULL);

	iterHolder.release();
	return iter;
}

//-----------------------------------------------------------------------------
Bool PartitionManager::isColliding( const Object *a, const Object *b ) const
{
	//Make sure we have objects
  if( !a || !b )
	{
    return false;
	}

	//Get both object's partition data
  const PartitionData* ad = a->friend_getConstPartitionData();
  const PartitionData* bd = b->friend_getConstPartitionData();

	//Make sure we got it
  if( !ad || !bd )
	{
    return false;
	}

	//See if the partition data collides.
	return ad->friend_collidesWith( bd, NULL );
}

//-----------------------------------------------------------------------------
SimpleObjectIterator *PartitionManager::iterateAllObjects(PartitionFilter **filters)
{
	MemoryPoolObjectHolder iterHolder;
	SimpleObjectIterator *iter = newInstance(SimpleObjectIterator);
	iterHolder.hold(iter);

	// no distance constraints; we're gonna have to process 'em all anyway,
	// so go thru in the fastest way we know how.
	PartitionData *mod, *nextMod;
	for( mod = m_moduleList; mod; mod = nextMod )
	{
		nextMod = mod->getNext();
		Object *obj = mod->getObject();
		if (obj && filtersAllow(filters, obj))
		{
			iter->insert( obj );
		}
	}

	iterHolder.release();
	return iter;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool PartitionManager::tryPosition( const Coord3D *center,
																		Real dist,
																		Real angle,
																		const FindPositionOptions *options,
																		Coord3D *result )
{

	// compute the spot on the terrain we've picked
	Coord3D pos;
	pos.x = dist * Cos( angle ) + center->x;
	pos.y = dist * Sin( angle ) + center->y;

	PathfindLayerEnum layer = LAYER_GROUND;
	if ((options->flags & FPF_USE_HIGHEST_LAYER) != 0)
	{
		pos.z = 99999.0f;
		layer = TheTerrainLogic->getHighestLayerForDestination(&pos);
		pos.z = TheTerrainLogic->getLayerHeight(pos.x, pos.y, layer);
		// ensure we are slightly above the bridge, to account for fudge & sloppy art
		if (layer != LAYER_GROUND)
			pos.z += 1.0f;
	}
	else
	{
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
	}

	if (fabs(pos.z - center->z) > options->maxZDelta)
		return FALSE;

	//
	// we don't usually find positions on cliffs.
	// someday, add bit options for this, like for water.
	//
	if (TheTerrainLogic->isCliffCell(pos.x, pos.y) && layer == LAYER_GROUND)
		return FALSE;

	//
	// srj sez:
	// we don't usually find positions on impassable areas.
	// someday, add bit options for this, like for water.
	//
	{
		Int cellX = REAL_TO_INT_FLOOR(pos.x / PATHFIND_CELL_SIZE);
		Int cellY = REAL_TO_INT_FLOOR(pos.y / PATHFIND_CELL_SIZE);
		PathfindCell* cell = TheAI->pathfinder()->getCell(layer, cellX, cellY);
		if (!cell || cell->getType() == PathfindCell::CELL_IMPASSABLE)
		{
			return FALSE;
		}
		if( BitTest(options->flags, FPF_CLEAR_CELLS_ONLY) && cell->getType() != PathfindCell::CELL_CLEAR )
			return FALSE;

	}

	//
	// we don't usually find positions in the water unless we explicitly say that's OK,
	// or if the option is set we can only pick position underwater
	//
	if( BitTest( options->flags, FPF_IGNORE_WATER ) == FALSE )
	{
		Bool isUnderwater = TheTerrainLogic->isUnderwater( pos.x, pos.y );

		//
		// if we want water spots only and this is underwater it's no good, otherwise we want
		// the default behavior where underwater spots are invalid
		//
		if( BitTest( options->flags, FPF_WATER_ONLY ) && (isUnderwater == FALSE || layer != LAYER_GROUND) )
			return FALSE;
		else if( isUnderwater == TRUE && layer == LAYER_GROUND && TheTerrainLogic->isTooDeepToWade( pos.x, pos.y ) )
			return FALSE;

	}  // end if

	// object checks
	if( BitTest( options->flags, FPF_IGNORE_ALL_OBJECTS ) == FALSE )
	{

		//
		// iterate the potential collisions at this location using a 
		// very small sphere geometry around the point
		//
		GeometryInfo geometry( GEOMETRY_SPHERE, TRUE, 5.0f, 5.0f, 5.0f );
		ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions( &pos, geometry, angle, true );
		MemoryPoolObjectHolder hold( iter );
//	Bool overlap = FALSE;

		for( Object *them = iter->first(); them; them = iter->next() )
		{

			// if this is the ignore object, ignore it
			if( them == options->ignoreObject )
				continue;  // continue in the object iterator for loop

			// relationship checks
			if( options->relationshipObject )
			{

				// if this is an ally/neutral unit and we ignore those, do so
				if( BitTest( options->flags, FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS ) == TRUE &&
						options->relationshipObject->getRelationship( them ) != ENEMIES &&
						(them->isKindOf( KINDOF_INFANTRY ) || them->isKindOf( KINDOF_VEHICLE )) )
					continue;

				// if this is an ally/neutral structure and we ignore those, do so
				if( BitTest( options->flags, FPF_IGNORE_ALLY_OR_NEUTRAL_STRUCTURES ) == TRUE &&
						options->relationshipObject->getRelationship( them ) != ENEMIES &&
						them->isKindOf( KINDOF_STRUCTURE ) )
					continue;

				// if this is an enemy unit and we ignore those, do so
				if( BitTest( options->flags, FPF_IGNORE_ENEMY_UNITS ) == TRUE &&
						options->relationshipObject->getRelationship( them ) == ENEMIES &&
						(them->isKindOf( KINDOF_INFANTRY ) || them->isKindOf( KINDOF_VEHICLE )) )
					continue;

				// if this is an enemy structure and we ignore those, do so
				if( BitTest( options->flags, FPF_IGNORE_ENEMY_STRUCTURES ) == TRUE &&
						options->relationshipObject->getRelationship( them ) == ENEMIES &&
						them->isKindOf( KINDOF_STRUCTURE ) )
					continue;

				// A friendly mine is no obstacle: nothing walks around it and it never goes off under us.
				// Its geometry is the 30-unit trigger circle, though, so a supply center with the mine
				// upgrade ringed itself with rejected spots and sent its trucks to dock beyond them.
				if( them->isKindOf( KINDOF_MINE ) &&
						options->relationshipObject->getRelationship( them ) == ALLIES )
					continue;

			}  // end if, relationship checks

			//
			// if we have a source that must path to the destination we will ignore that too
			// NOTE: If needed, we can reorganize the meaning of this method to be
			// more explicit on when to pay attention to any 'source' objects and when not too
			// but for now we're keeping the API very simple for the kinds of queries
			// that we're likely to do for an RTS (CBD)
			//
			if( them == options->sourceToPathToDest )
				continue;  // continue in the object iterator for loop

			// oops, we have overlapped something
			return FALSE;

		}  // end for, them

	}  // end if

	//
	// finally ... if sourceToPathDest is valid ... the source object must be able to
	// find a path the the position we have selected.  We want to do this last because
	// a pathfind can sometimes be an relatively expensive operation
	//
	if( options->sourceToPathToDest )
	{
		const AIUpdateInterface *ai = options->sourceToPathToDest->getAIUpdateInterface();

		// check for path existence
		if( ai && TheAI->pathfinder()->clientSafeQuickDoesPathExist( ai->getLocomotorSet(),
																									options->sourceToPathToDest->getPosition(),
																									&pos ) == FALSE )
				return FALSE;

	}  // end if

	// save result and return TRUE for position found
	*result = pos;
	return TRUE;

}  // end tryPosition

//
// the following determines how fast we expand our concentric ring search for the
// find position methods
//
static Real ringSpacing = 5.0f;

//-------------------------------------------------------------------------------------------------
/** This method will attempt to find a legal postion from the center position specified,
	* at least minRadis away from it, but no more than maxRadius away.
	*
	* Return TRUE if position is found and that position is returned in 'result'
	* return FALSE no legal position exists or invalid params 
	*/
//-------------------------------------------------------------------------------------------------
Bool PartitionManager::findPositionAround( const Coord3D *center, 
																					 const FindPositionOptions *options, 
																					 Coord3D *result )
{

	// sanity
	if( center == NULL || result == NULL || options == NULL )
		return FALSE;

	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	// If the goal is off the map, it is a scripted setup, so just
	// use the center.
	if (!extent.isInRegionNoZ(center)) {
		*result = *center;
		return true;
	}
	// sanity, FPF_IGNORE_WATER and FPF_WATER_ONLY are mutually exclusive
	DEBUG_ASSERTCRASH( !(BitTest( options->flags, FPF_IGNORE_WATER ) == TRUE &&
										   BitTest( options->flags, FPF_WATER_ONLY ) == TRUE),
										 ("PartitionManager::findPositionAround - The options FPF_WATER_ONLY and FPF_IGNORE_WATER are mutually exclusive.  You cannot use them together\n") );

	// pick a random angle from the center location to start at
	Real startAngle;
	if( options->startAngle == RANDOM_START_ANGLE )
		startAngle = GameLogicRandomValueReal( 0.0f, TWO_PI );
	else
		startAngle = options->startAngle;

	// start the search at the most inner ring (minRadius) and expand to outer most ring (maxRadius)
	for( Real dist = options->minRadius; dist <= options->maxRadius; dist += ringSpacing )
	{

		//
		// given the spacing that we've been using for the angles on the 'idea' inner circle,
		// we will need more points on larger circles to cover more ground
		//
		Real angleSpacing;
		if( dist == options->minRadius )
			angleSpacing = TWO_PI;
		else
			angleSpacing = (ringSpacing / (dist + 1.0f)) * (TWO_PI / 6.0f);  // larger float = more samples

		//
		// on this "ring", try all the angles available to us in a circle ... we'll start at
		// the 'startAngle', then try 'angleSpacing' to the left, then 'angleSpacing' to the
		// right, then '2 angleSpacings' to the left etc., ping ponging around the start angle
		// until we've done them all the way around the circle
		//

		// how many samples will we test
		Int samples = REAL_TO_INT_CEIL( (TWO_PI / angleSpacing) / 2.0f);
		for( Int i = 0; i < samples; ++i )
		{

			// try one "side"
			if( tryPosition( center, dist, startAngle + angleSpacing * i, options, result ) == TRUE )
				return TRUE;

			//
			// try the other "side" ... note for the first point at minRadius this position is
			// the same so we won't test it again in that case
			//
			if( i != 0 )
				if( tryPosition( center, dist, startAngle - angleSpacing * i, options, result ) == TRUE )
					return TRUE;	

		}  // end if

	}  // end for, dist

	// no position was able to be found
	return FALSE;

}  // end findPositionAround

//-----------------------------------------------------------------------------
// This is the main accessor of the shroud system.  At this level, allies are taken
// into consideration as specified by the caller.  Look/Unlook are the ones sending Ally info, as that
// is in Object where Allies make sense.  AddLooker literally just adds a looker for the player you specify.
// This way, Full map reveals and Observer mode active look will not carry over to all 
// allies.  They'll use the RevealWholeDamnMap series, which call addLooker directly.
void PartitionManager::doShroudReveal(Real centerX, Real centerY, Real radius, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		// Object's Look is the one who knows about allies.  Anyone can pask a player mask to me and all
		// of those players will have an active looker applied to a bunch of cells
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			circle.drawCircle(hLineAddLooker, (void*)(intptr_t)currentIndex);
		}
	}
}
	
//-----------------------------------------------------------------------------
void PartitionManager::processPendingUndoShroudRevealQueue( Bool considerTimestamp )
{
	//Keep going until the front one is in the future.  UndoShroudReveal on each one you process.
	//Again, you know these are in order, because we control the adding of the Constant in-the-queue time.
	UnsignedInt compareTime;
	if(considerTimestamp)
		compareTime = TheGameLogic->getFrame();
	else
		compareTime = UINT_MAX;

	static std::vector<const SightingInfo *> recorded;
	recorded.clear();
	std::deque<SightingInfo *>::iterator due = m_pendingUndoShroudReveals.begin();
	for( ; due != m_pendingUndoShroudReveals.end() && (*due)->m_data < compareTime; ++due )
	{
		const SightingInfo *info = *due;
		if( !info->m_revealedCells.empty() )
			recorded.push_back( info );
		else
			undoShroudReveal( info->m_where.x, info->m_where.y, info->m_howFar, info->m_forWhom );
	}
	if( !recorded.empty() )
		applyRecordedReveals( &recorded[0], (Int)recorded.size(), FALSE );

	for( std::deque<SightingInfo *>::iterator done = m_pendingUndoShroudReveals.begin(); done != due; ++done )
		(*done)->deleteInstance();
	m_pendingUndoShroudReveals.erase( m_pendingUndoShroudReveals.begin(), due );
}

//-----------------------------------------------------------------------------
void PartitionManager::processEntirePendingUndoShroudRevealQueue()
{
	// Something major is about to happen, so we need to rush through our queue and get everything in order.
	// Examples are map resize, full map undo-reveal, stuff like that.

	// Don't like duplicating code, so route to original function.
	processPendingUndoShroudRevealQueue(FALSE);
}

//-----------------------------------------------------------------------------
void PartitionManager::resetPendingUndoShroudRevealQueue()
{
	while( !m_pendingUndoShroudReveals.empty() )
	{
		SightingInfo *thisInfo = m_pendingUndoShroudReveals.front();
		thisInfo->deleteInstance();
		m_pendingUndoShroudReveals.pop_front();
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::undoShroudReveal(Real centerX, Real centerY, Real radius, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			circle.drawCircle(hLineRemoveLooker, (void*)(intptr_t)currentIndex);
		}
	}
}
	
//-----------------------------------------------------------------------------
static Bool undoFrameBefore( UnsignedInt frame, const SightingInfo *info )
{
	return frame < info->m_data;
}

//-----------------------------------------------------------------------------
/** The queue is drained from the front while the front is due, so it has to stay sorted by undo
	frame: an unlook and a timed reveal wait different times. An entry goes behind every one due on
	the same frame, so the order is the same on every machine. */
static void insertByUndoFrame( std::deque<SightingInfo *> &pending, SightingInfo *info )
{
	pending.insert( std::upper_bound( pending.begin(), pending.end(), info->m_data, undoFrameBefore ), info );
}

//-----------------------------------------------------------------------------
void PartitionManager::queueUndoShroudReveal( SightingInfo *sighting )
{
	UnsignedInt now = TheGameLogic->getFrame();
	SightingInfo *newInfo = newInstance(SightingInfo);

	newInfo->m_where = sighting->m_where;
	newInfo->m_howFar = sighting->m_howFar;
	newInfo->m_forWhom = sighting->m_forWhom;
	newInfo->m_revealedCells.swap( sighting->m_revealedCells );
	newInfo->m_data = now + TheGlobalData->m_unlookPersistDuration;

	insertByUndoFrame( m_pendingUndoShroudReveals, newInfo );
}

//-----------------------------------------------------------------------------
void PartitionManager::doTimedShroudReveal( const Coord3D *center, Real radius, PlayerMaskType playerMask, UnsignedInt frames )
{
	doShroudReveal( center->x, center->y, radius, playerMask );

	SightingInfo *newInfo = newInstance(SightingInfo);
	newInfo->m_where = *center;
	newInfo->m_howFar = radius;
	newInfo->m_forWhom = playerMask;
	newInfo->m_data = TheGameLogic->getFrame() + frames;

	insertByUndoFrame( m_pendingUndoShroudReveals, newInfo );
}

//-----------------------------------------------------------------------------
static Real slopeFromEye( Real height, Int cellOffsetX, Int cellOffsetY, Real cellSize, Real eyeZ )
{
	return ( height - eyeZ ) / ( sqrtf( (Real)( cellOffsetX * cellOffsetX + cellOffsetY * cellOffsetY ) ) * cellSize );
}

//-----------------------------------------------------------------------------
/** minor * (major - 1) / major, rounded half away from zero: where a line from the middle through
	(major, minor) crosses the ring one step further in. */
static Int scaleOneRingIn( Int minor, Int major )
{
	const Int halfStep = minor < 0 ? -major : major;
	return ( 2 * minor * ( major - 1 ) + halfStep ) / ( 2 * major );
}

//-----------------------------------------------------------------------------
/** One pass, ring by ring outwards. Each cell takes the steepest slope met on the way in from its
	neighbour one step closer to the middle, together with that neighbour's own slope, so a ridge
	keeps hiding everything behind it however far the circle reaches. The middle cell is where the
	eye stands and hides nothing. */
/** What working out one sighting writes on the way, an array a cell of its square. One set a thread, sized
	on the logic thread before a fork so that no job allocates. */
struct SightScratch
{
	std::vector<Real>					m_heights;
	std::vector<Real>					m_margins;
	std::vector<Real>					m_steepestOnTheWay;
	std::vector<UnsignedByte>	m_before;

	void reserve( Int cells )
	{
		m_heights.reserve( cells );
		m_margins.reserve( cells );
		m_steepestOnTheWay.reserve( cells );
		m_before.reserve( cells );
	}
};

static const Int SIGHT_SCRATCH_SLOTS = 32;		///< JobSystem::threadSlot 0 to 31
static SightScratch s_sightScratch[ SIGHT_SCRATCH_SLOTS ];

//-----------------------------------------------------------------------------
void PartitionManager_findSightMargins( const Real *heights, Int cellRadius, Real cellSize, Real eyeZ,
																				Real *sightMargin )
{
	const Int side = 2 * cellRadius + 1;
	const Int middle = cellRadius * side + cellRadius;
	std::vector<Real> &steepestOnTheWay = s_sightScratch[ JobSystem::threadSlot() ].m_steepestOnTheWay;
	steepestOnTheWay.resize( side * side );

	steepestOnTheWay[ middle ] = -FLT_MAX;
	sightMargin[ middle ] = 0.0f;

	for( Int ring = 1; ring <= cellRadius; ++ring )
	{
		for( Int offsetY = -ring; offsetY <= ring; ++offsetY )
		{
			const Int stepX = ( abs( offsetY ) == ring ) ? 1 : 2 * ring;
			for( Int offsetX = -ring; offsetX <= ring; offsetX += stepX )
			{
				Int innerX, innerY;
				if( abs( offsetX ) >= abs( offsetY ) )
				{
					innerX = offsetX - ( offsetX < 0 ? -1 : 1 );
					innerY = scaleOneRingIn( offsetY, abs( offsetX ) );
				}
				else
				{
					innerY = offsetY - ( offsetY < 0 ? -1 : 1 );
					innerX = scaleOneRingIn( offsetX, abs( offsetY ) );
				}

				const Int inner = ( innerY + cellRadius ) * side + innerX + cellRadius;
				const Int here = ( offsetY + cellRadius ) * side + offsetX + cellRadius;

				Real steepest = steepestOnTheWay[ inner ];
				if( inner != middle )
					steepest = max( steepest, slopeFromEye( heights[ inner ], innerX, innerY, cellSize, eyeZ ) );

				steepestOnTheWay[ here ] = steepest;
				sightMargin[ here ] = slopeFromEye( heights[ here ], offsetX, offsetY, cellSize, eyeZ ) - steepest;
			}
		}
	}
}

//-----------------------------------------------------------------------------
struct RecordedLookers
{
	Int m_cornerX;		///< cell coordinates of the first entry of m_revealedCells
	Int m_cornerY;
	Int m_side;
	const UnsignedByte *m_revealedCells;
	const Int *m_rowReach;	///< per row, how many cells either side of the middle are applied
	Int m_playerIndices[ MAX_PLAYER_COUNT ];
	Int m_playerCount;
};

//-----------------------------------------------------------------------------
/** The players a cell came into sight of, or went out of sight of, under the reveals being applied. */
struct SightEdges
{
	PlayerMaskType m_ground;
	PlayerMaskType m_air;
};

//-----------------------------------------------------------------------------
/** One fork of applyRecordedReveals: every sighting's lookers, applied a band of cell rows a job. */
struct RevealBatch
{
	const RecordedLookers *m_lookers;
	Int m_lookerCount;
	Int m_firstRow;
	Int m_lastRow;
	SightEdges *m_edges;	///< by cell index
	Bool m_reveal;				///< add the lookers, or take them away again
};

static const Int REVEAL_ROWS_PER_JOB = 4;
static const Int REVEALS_WORTH_A_FORK = 16;
static const Int LOOKS_PER_JOB = 4;

static std::vector<SightEdges> s_sightEdges;		///< all clear between two uses

//-----------------------------------------------------------------------------
static void applyRevealRow( const RevealBatch &batch, const RecordedLookers &lookers, Int y )
{
	const Int cellRadius = lookers.m_side / 2;
	const Int row = y - lookers.m_cornerY;
	const Int reach = lookers.m_rowReach[ row ];
	const Int cellCountX = ThePartitionManager->getCellCountX();
	const UnsignedByte *revealed = lookers.m_revealedCells + row * lookers.m_side - lookers.m_cornerX;
	const Int lastX = min( lookers.m_cornerX + cellRadius + reach, cellCountX - 1 );
	for( Int x = max( lookers.m_cornerX + cellRadius - reach, 0 ); x <= lastX; ++x )
	{
		const UnsignedByte flags = revealed[ x ];
		if( !flags )
			continue;

		PartitionCell *cell = ThePartitionManager->getCellAt( x, y );
		SightEdges &edges = batch.m_edges[ y * cellCountX + x ];
		for( Int player = 0; player < lookers.m_playerCount; ++player )
		{
			const Int playerIndex = lookers.m_playerIndices[ player ];
			if( ( flags & SIGHT_CELL_GROUND ) && ( batch.m_reveal ? cell->countLooker( playerIndex ) : cell->uncountLooker( playerIndex ) ) )
				edges.m_ground |= playerIndexToMask( playerIndex );
			if( ( flags & SIGHT_CELL_AIR ) && ( batch.m_reveal ? cell->countAirLooker( playerIndex ) : cell->uncountAirLooker( playerIndex ) ) )
				edges.m_air |= playerIndexToMask( playerIndex );
		}
	}
}

//-----------------------------------------------------------------------------
static void applyRevealBand( Int band, void *batchVoid )
{
	const RevealBatch &batch = *(const RevealBatch *)batchVoid;
	const Int firstRow = batch.m_firstRow + band * REVEAL_ROWS_PER_JOB;
	const Int lastRow = min( firstRow + REVEAL_ROWS_PER_JOB - 1, batch.m_lastRow );
	for( Int looker = 0; looker < batch.m_lookerCount; ++looker )
	{
		const RecordedLookers &lookers = batch.m_lookers[ looker ];
		const Int lastLookerRow = min( lastRow, lookers.m_cornerY + lookers.m_side - 1 );
		for( Int y = max( firstRow, lookers.m_cornerY ); y <= lastLookerRow; ++y )
			applyRevealRow( batch, lookers, y );
	}
}

//-----------------------------------------------------------------------------
UnsignedByte PartitionManager_sightCellFlags( Bool groundRevealed, Int offsetX, Int offsetY, Int flatCellRadius )
{
	// r * ( r + 1 ) rather than r squared, as for the ground: the Bresenham circle keeps every cell of it
	UnsignedByte flags = groundRevealed ? SIGHT_CELL_GROUND : 0;
	if( offsetX * offsetX + offsetY * offsetY <= flatCellRadius * ( flatCellRadius + 1 ) )
		flags |= SIGHT_CELL_AIR;
	return flags;
}

//-----------------------------------------------------------------------------
void PartitionManager_closeSightGaps( UnsignedByte *revealedCells, Int side )
{
	std::vector<UnsignedByte> &before = s_sightScratch[ JobSystem::threadSlot() ].m_before;
	before.assign( revealedCells, revealedCells + side * side );

	for( Int y = 1; y < side - 1; ++y )
	{
		for( Int x = 1; x < side - 1; ++x )
		{
			if( before[ y * side + x ] & SIGHT_CELL_GROUND )
				continue;

			Int seen = 0;
			for( Int neighbourY = y - 1; neighbourY <= y + 1; ++neighbourY )
				for( Int neighbourX = x - 1; neighbourX <= x + 1; ++neighbourX )
					if( before[ neighbourY * side + neighbourX ] & SIGHT_CELL_GROUND )
						++seen;

			if( seen >= SIGHT_GAP_SEEN_NEIGHBOURS )
				revealedCells[ y * side + x ] |= SIGHT_CELL_GROUND;
		}
	}
}

//-----------------------------------------------------------------------------
static Int sightCellRadius( Real radius )
{
	return max( ThePartitionManager->worldToCellDist( radius ), 1 );
}

//-----------------------------------------------------------------------------
struct RowReach
{
	Int m_centerRow;
	Int *m_reach;			///< per row, how many cells either side of the middle the circle takes in
};

//-----------------------------------------------------------------------------
static void hLineRowReach( Int /*x1*/, Int x2, Int y, void *rowsVoid )
{
	RowReach *rows = (RowReach *)rowsVoid;
	Int &reach = rows->m_reach[ y + rows->m_centerRow ];
	reach = max( reach, x2 );
}

//-----------------------------------------------------------------------------
/** The rows of the circle a sighting is drawn with, by radius. Kept, since a crowd's sightings share a few
	radii; a radius is filled in the first time the logic thread asks, so ask before forking jobs that read it. */
static const Int *circleRowReach( Int cellRadius )
{
	static std::vector< std::vector<Int> > reachByRadius;
	if( cellRadius >= (Int)reachByRadius.size() )
		reachByRadius.resize( cellRadius + 1 );
	std::vector<Int> &reach = reachByRadius[ cellRadius ];
	if( reach.empty() )
	{
		reach.assign( 2 * cellRadius + 1, -1 );
		RowReach rows = { cellRadius, &reach[0] };
		DiscreteCircle circle( 0, 0, cellRadius );
		circle.drawCircle( hLineRowReach, &rows );
	}
	return &reach[0];
}

//-----------------------------------------------------------------------------
/** Adds the sightings' lookers to every cell they recorded as revealed, or takes them away again. A crowd on
	the move hands over a few hundred sightings a tick, each some eighty cells for a team of players.

	The counts are what the jobs work out, each its own rows of cells. A cell that is only added to, or only
	taken from, crosses into or out of sight of a player once at most and ends on the same count in any order,
	so the crossings are marked and acted on after the join, in cell order. */
void PartitionManager::applyRecordedReveals( const SightingInfo *const *sightings, Int count, Bool reveal )
{
	static std::vector<RecordedLookers> lookers;
	lookers.clear();
	RevealBatch batch;
	batch.m_firstRow = m_cellCountY;
	batch.m_lastRow = -1;
	for( Int i = 0; i < count; ++i )
	{
		const SightingInfo *sighting = sightings[ i ];
		Int cellCenterX, cellCenterY;
		worldToCell( sighting->m_where.x, sighting->m_where.y, &cellCenterX, &cellCenterY );
		const Int cellRadius = sightCellRadius( sighting->m_howFar );

		RecordedLookers looker;
		looker.m_cornerX = cellCenterX - cellRadius;
		looker.m_cornerY = cellCenterY - cellRadius;
		looker.m_side = 2 * cellRadius + 1;
		looker.m_revealedCells = &sighting->m_revealedCells[0];
		looker.m_rowReach = circleRowReach( cellRadius );
		looker.m_playerCount = 0;
		for( Int playerIndex = 0; playerIndex < ThePlayerList->getPlayerCount(); ++playerIndex )
		{
			if( BitTest( sighting->m_forWhom, playerIndexToMask( playerIndex ) ) )
				looker.m_playerIndices[ looker.m_playerCount++ ] = playerIndex;
		}
		if( looker.m_playerCount == 0 )
			continue;
		lookers.push_back( looker );
		batch.m_firstRow = min( batch.m_firstRow, max( looker.m_cornerY, 0 ) );
		batch.m_lastRow = max( batch.m_lastRow, min( looker.m_cornerY + looker.m_side, m_cellCountY ) - 1 );
	}
	if( batch.m_firstRow > batch.m_lastRow )
		return;

	if( (Int)s_sightEdges.size() != m_totalCellCount )
		s_sightEdges.assign( m_totalCellCount, SightEdges() );
	batch.m_lookers = &lookers[0];
	batch.m_lookerCount = (Int)lookers.size();
	batch.m_edges = &s_sightEdges[0];
	batch.m_reveal = reveal;
	const Int bands = ( batch.m_lastRow - batch.m_firstRow ) / REVEAL_ROWS_PER_JOB + 1;
	JobSystem::parallel_for( bands, batch.m_lookerCount < REVEALS_WORTH_A_FORK ? bands : 1, applyRevealBand, &batch );

	const Int lastCell = ( batch.m_lastRow + 1 ) * m_cellCountX;
	for( Int cellIndex = batch.m_firstRow * m_cellCountX; cellIndex < lastCell; ++cellIndex )
	{
		SightEdges &edges = s_sightEdges[ cellIndex ];
		if( ( edges.m_ground | edges.m_air ) == 0 )
			continue;
		for( Int playerIndex = 0; playerIndex < ThePlayerList->getPlayerCount(); ++playerIndex )
		{
			if( BitTest( edges.m_ground, playerIndexToMask( playerIndex ) ) )
				m_cells[ cellIndex ].onShroudEdge( playerIndex, !reveal );
			if( BitTest( edges.m_air, playerIndexToMask( playerIndex ) ) )
				m_cells[ cellIndex ].invalidateShroudedStatusForAllCois( playerIndex );
		}
		edges = SightEdges();
	}
}

//-----------------------------------------------------------------------------
/** The highest standing bridge deck over a cell, or the cell's ground where no deck crosses it. The
	deck is ground to walk on and to see: judged by the valley floor under it, a bridge over a gorge
	hid behind the gorge's own edge. Sampled on a 3x3 grid, since a deck is not much wider than a
	cell and can miss the middle of one it crosses. */
static Real sightGroundHeight( PartitionCell *cell )
{
	Real height = cell->getHiTerrain();
	Real centerX, centerY;
	cell->getCellCenterPos( centerX, centerY );
	const Real halfCell = 0.5f * ThePartitionManager->getCellSize();

	for( Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext() )
	{
		if( bridge->peekBridgeInfo()->curDamageState == BODY_RUBBLE )
			continue;

		// isPointOnBridge turns away any point outside the deck's bounds before anything else, and the
		// nine samples lie between these four edges, so a grid the bounds miss can skip all nine
		const Region2D *bounds = bridge->getBounds();
		if( centerX + halfCell < bounds->lo.x || centerX - halfCell > bounds->hi.x ||
				centerY + halfCell < bounds->lo.y || centerY - halfCell > bounds->hi.y )
			continue;

		for( Int sampleY = -1; sampleY <= 1; ++sampleY )
		{
			for( Int sampleX = -1; sampleX <= 1; ++sampleX )
			{
				Coord3D sample;
				sample.set( centerX + sampleX * halfCell, centerY + sampleY * halfCell, 0.0f );
				if( bridge->isPointOnBridge( &sample ) )
					height = max( height, bridge->getBridgeHeight( &sample, NULL ) );
			}
		}
	}
	return height;
}

//-----------------------------------------------------------------------------
/** The top of whatever stands in a cell: the highest ground or bridge deck in it, or the roof of a
	building on it if that is higher. Trees and bushes that are objects count; the bridge object
	itself does not, its deck is the ground. A planned building nobody has started is not there yet. */
static Real sightBlockingHeight( PartitionCell *cell, const Object *looker, const Object *lookerContainer )
{
	Real height = sightGroundHeight( cell );

	// the walk below takes only structures and shrubbery, and a cell under a swarm of aircraft can hold
	// a hundred COIs of neither (issue 144)
	if( !cell->hasSightBlockerCoi() )
		return height;

	for( CellAndObjectIntersection *coi = cell->getFirstCoiInCell(); coi; coi = coi->getNextCoi() )
	{
		// a ghost object has no Object behind it
		const Object *obj = coi->getModule()->getObject();
		if( obj == NULL || obj == looker || obj == lookerContainer )
			continue;

		// one template lookup for the three questions; Object::isKindOf is this same lookup each time
		const ThingTemplate *tmpl = obj->getTemplate();
		if( !tmpl->isKindOf( KINDOF_STRUCTURE ) && !tmpl->isKindOf( KINDOF_SHRUBBERY ) )
			continue;

		if( tmpl->isKindOf( KINDOF_BRIDGE ) )
			continue;

		if( Object_isAwaitingBuilder( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ), obj->getConstructionPercent() ) )
			continue;

		height = max( height, obj->getPosition()->z + obj->getGeometryInfo().getMaxHeightAbovePosition() );
	}
	return height;
}

//-----------------------------------------------------------------------------
void PartitionManager::doBlockedShroudReveal( SightingInfo *sighting, const Object *looker, Real flatRange )
{
	const QueuedLook look = { sighting, looker, flatRange };
	m_queuedLooks.push_back( look );
	if( !m_queueingLooks )
		runQueuedLooks();
}

//-----------------------------------------------------------------------------
PartitionManager::LookBatch::LookBatch( void ) : m_insideAnother( ThePartitionManager->m_queueingLooks )
{
	ThePartitionManager->m_queueingLooks = TRUE;
}

//-----------------------------------------------------------------------------
PartitionManager::LookBatch::~LookBatch( void )
{
	if( m_insideAnother )
		return;
	ThePartitionManager->m_queueingLooks = FALSE;
	ThePartitionManager->runQueuedLooks();
}

//-----------------------------------------------------------------------------
void PartitionManager::findRevealedCellsJob( Int index, void *managerVoid )
{
	Thing::CachePeek cachePeek;
	PartitionManager *manager = (PartitionManager *)managerVoid;
	const QueuedLook &look = manager->m_queuedLooks[ index ];
	manager->findRevealedCells( look.m_sighting, look.m_looker, look.m_flatRange );
}

//-----------------------------------------------------------------------------
/** Works out what every queued look reveals, on the job pool, and applies them all. */
void PartitionManager::runQueuedLooks()
{
	const Int lookCount = (Int)m_queuedLooks.size();
	if( lookCount == 0 )
		return;

	static std::vector<const SightingInfo *> sightings;
	sightings.clear();
	Int mostCells = 0;
	for( Int i = 0; i < lookCount; ++i )
	{
		SightingInfo *sighting = m_queuedLooks[ i ].m_sighting;
		const Int cellRadius = sightCellRadius( sighting->m_howFar );
		const Int side = 2 * cellRadius + 1;
		circleRowReach( cellRadius );
		sighting->m_revealedCells.resize( side * side );
		mostCells = max( mostCells, side * side );
		sightings.push_back( sighting );
	}
	const Int slots = min( JobSystem::workerCount() + 1, SIGHT_SCRATCH_SLOTS );
	for( Int slot = 0; slot < slots; ++slot )
		s_sightScratch[ slot ].reserve( mostCells );

	JobSystem::parallel_for( lookCount, LOOKS_PER_JOB, findRevealedCellsJob, this );
	applyRecordedReveals( &sightings[0], lookCount, TRUE );
	m_queuedLooks.clear();
}

//-----------------------------------------------------------------------------
/** Fills in the sighting's m_revealedCells, sized by the caller. It reads the cells and the objects standing
	in them and writes nothing else, so any number of looks can be worked out at once. */
void PartitionManager::findRevealedCells( SightingInfo *sighting, const Object *looker, Real flatRange )
{
	Int cellCenterX, cellCenterY;
	worldToCell( sighting->m_where.x, sighting->m_where.y, &cellCenterX, &cellCenterY );
	const Int cellRadius = sightCellRadius( sighting->m_howFar );
	const Object *lookerContainer = looker->getContainedBy();

	const Int side = 2 * cellRadius + 1;
	std::vector<Real> &heights = s_sightScratch[ JobSystem::threadSlot() ].m_heights;
	std::vector<Real> &sightMargin = s_sightScratch[ JobSystem::threadSlot() ].m_margins;
	heights.resize( side * side );
	sightMargin.resize( side * side );

	/* Only the cells of the reveal's circle are ever applied: applyRecordedReveals draws this same circle
		 over the recording, now and again at the undo. Each of them takes its sight line only from cells
		 nearer the middle that the circle holds too (its rows narrow outwards, and the inner neighbour
		 findSightMargins reads is no further out on either axis), so the corners of the square outside it,
		 a fifth of the square, need no height, and each would have been a walk over every Object standing
		 there. They are recorded as revealing nothing. */
	const Int *rowReach = circleRowReach( cellRadius );

	for( Int offsetY = -cellRadius; offsetY <= cellRadius; ++offsetY )
	{
		const Int reach = rowReach[ offsetY + cellRadius ];
		const Int cellY = min( max( cellCenterY + offsetY, 0 ), m_cellCountY - 1 );
		for( Int offsetX = -cellRadius; offsetX <= cellRadius; ++offsetX )
		{
			Real &height = heights[ ( offsetY + cellRadius ) * side + offsetX + cellRadius ];
			if( abs( offsetX ) > reach )
			{
				height = 0.0f;
				continue;
			}
			const Int cellX = min( max( cellCenterX + offsetX, 0 ), m_cellCountX - 1 );
			height = sightBlockingHeight( getCellAt( cellX, cellY ), looker, lookerContainer );
		}
	}

	PartitionManager_findSightMargins( &heights[0], cellRadius, m_cellSize, sighting->m_where.z, &sightMargin[0] );

	// r * ( r + 1 ) rather than r squared: the circle the reveal is drawn with is a Bresenham one,
	// and on flat ground this has to keep every cell of it
	const Bool stretched = sighting->m_howFar > flatRange;
	const Int flatCellRadius = sightCellRadius( flatRange );
	// as for a shot (isClearLineOfSightTerrain): on an Art of Defense map no rim hides a lane's floor
	const Bool groundHides = TheAodDirector == NULL || !TheAodDirector->isActive();
	for( Int cell = 0; cell < side * side; ++cell )
	{
		const Int offsetX = cell % side - cellRadius;
		const Int offsetY = cell / side - cellRadius;
		if( abs( offsetX ) > rowReach[ offsetY + cellRadius ] )
		{
			sighting->m_revealedCells[ cell ] = 0;
			continue;
		}
		Bool revealed = sightMargin[ cell ] >= 0.0f || !groundHides;
		if( revealed && stretched )
		{
			// a hill lengthens a look but looking up one shortens nothing: the hill hides what it hides
			const Int reachCells = sightCellRadius( max( flatRange, Weapon_elevatedRange( looker, flatRange, heights[ cell ] ) ) );
			revealed = offsetX * offsetX + offsetY * offsetY <= reachCells * ( reachCells + 1 );
		}
		sighting->m_revealedCells[ cell ] = PartitionManager_sightCellFlags( revealed, offsetX, offsetY, flatCellRadius );
	}

	// the cells outside the circle are recorded hidden and never applied, so the circle's edge stays put
	PartitionManager_closeSightGaps( &sighting->m_revealedCells[0], side );
}
	
//-----------------------------------------------------------------------------
void PartitionManager::doShroudCover(Real centerX, Real centerY, Real radius, PlayerMaskType playerMask) 
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		// Object's Shroud is the one who knows about allies.  Anyone can pask a player mask to me and all
		// of those players will have an active shrouder applied to a bunch of cells
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			circle.drawCircle(hLineAddShrouder, (void*)(intptr_t)currentIndex);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::undoShroudCover(Real centerX, Real centerY, Real radius, PlayerMaskType playerMask) 
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			circle.drawCircle(hLineRemoveShrouder, (void*)(intptr_t)currentIndex);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::doThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);
	Real fCellCenterX = INT_TO_REAL(cellCenterX);
	Real fCellCenterY = INT_TO_REAL(cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	Real fCellRadius = INT_TO_REAL(cellRadius + 1);

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	ThreatValueParms parms;
	parms.radius = fCellRadius;
	parms.threatOrValue = threatVal;
	parms.xCenter = fCellCenterX;
	parms.yCenter = fCellCenterY;

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			parms.playerIndex = currentIndex;
			circle.drawCircle(hLineAddThreat, &parms);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::undoThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);
	Real fCellCenterX = INT_TO_REAL(cellCenterX);
	Real fCellCenterY = INT_TO_REAL(cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	Real fCellRadius = INT_TO_REAL(cellRadius + 1);

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	ThreatValueParms parms;
	parms.radius = fCellRadius;
	parms.threatOrValue = threatVal;
	parms.xCenter = fCellCenterX;
	parms.yCenter = fCellCenterY;

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			parms.playerIndex = currentIndex;
			circle.drawCircle(hLineRemoveThreat, &parms);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::doValueAffect( Real centerX, Real centerY, Real radius, UnsignedInt valueVal, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);
	Real fCellCenterX = INT_TO_REAL(cellCenterX);
	Real fCellCenterY = INT_TO_REAL(cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	Real fCellRadius = INT_TO_REAL(cellRadius + 1);

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	ThreatValueParms parms;
	parms.radius = fCellRadius;
	parms.threatOrValue = valueVal;
	parms.xCenter = fCellCenterX;
	parms.yCenter = fCellCenterY;

	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			parms.playerIndex = currentIndex;
			circle.drawCircle(hLineAddValue, &parms);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::undoValueAffect( Real centerX, Real centerY, Real radius, UnsignedInt valueVal, PlayerMaskType playerMask)
{
	Int cellCenterX, cellCenterY;
	ThePartitionManager->worldToCell(centerX, centerY, &cellCenterX, &cellCenterY);
	Real fCellCenterX = INT_TO_REAL(cellCenterX);
	Real fCellCenterY = INT_TO_REAL(cellCenterY);

	Int cellRadius = ThePartitionManager->worldToCellDist(radius);
	if (cellRadius < 1) 
		cellRadius = 1;

	Real fCellRadius = INT_TO_REAL(cellRadius + 1);

	DiscreteCircle circle(cellCenterX, cellCenterY, cellRadius);

	ThreatValueParms parms;
	parms.radius = fCellRadius;
	parms.threatOrValue = valueVal;
	parms.xCenter = fCellCenterX;
	parms.yCenter = fCellCenterY;
	
	for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
	{
		const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
		if( BitTest( playerMask, currentPlayer->getPlayerMask() ) )
		{
			parms.playerIndex = currentIndex;
			circle.drawCircle(hLineRemoveValue, &parms);
		}
	}
}

//-----------------------------------------------------------------------------
void PartitionManager::getCellCenterPos(Int x, Int y, Real& xx, Real& yy)
{
	DEBUG_ASSERTCRASH(x >= 0 && y >= 0, ("hmm, invalid cell"));
	Real half = m_cellSize*0.5f;
	xx = m_worldExtents.lo.x + (x * m_cellSize) + half;
	yy = m_worldExtents.lo.y + (y * m_cellSize) + half;
}

//-----------------------------------------------------------------------------
#ifdef PM_CACHE_TERRAIN_HEIGHT

	struct TerrainExtremeData
	{
		Real* minZ;
		Real* maxZ;
		Coord2D* minZPos;
		Coord2D* maxZPos;
		Bool isValid;
	};

static Int checkTerrainExtreme(PartitionCell* cell, void* userData)
{
	TerrainExtremeData* data = (TerrainExtremeData*)userData;
	
	data->isValid = true;

	Real tmp;

	if (data->minZ)
	{
		tmp = cell->getLoTerrain();
		if (tmp < *data->minZ ) 
		{
			*data->minZ = tmp;
			if (data->minZPos)
			{
				cell->getCellCenterPos(data->minZPos->x, data->minZPos->y);
			}
		}
	}

	if (data->maxZ)
	{
		tmp = cell->getHiTerrain();
		if (tmp > *data->maxZ ) 
		{
			*data->maxZ = tmp;
			if (data->maxZPos)
			{
				cell->getCellCenterPos(data->maxZPos->x, data->maxZPos->y);
			}
		}
	}

	return 0;	// zero to continue
}
#endif

//-----------------------------------------------------------------------------
#ifdef PM_CACHE_TERRAIN_HEIGHT
Bool PartitionManager::estimateTerrainExtremesAlongLine(const Coord3D& pos, const Coord3D& posOther, Real* minZ, Real* maxZ, Coord2D* minZPos, Coord2D* maxZPos)
{
	TerrainExtremeData data;
	data.minZ = minZ;
	data.maxZ = maxZ;
	data.minZPos = minZPos;
	data.maxZPos = maxZPos;
	data.isValid = false;
	if (minZ) *minZ = HUGE_DIST;
	if (maxZ) *maxZ = -HUGE_DIST;
	iterateCellsAlongLine(pos, posOther, checkTerrainExtreme, &data);
	return data.isValid;
}
#endif

//-----------------------------------------------------------------------------
// Uses Bresenham line algorithm from www.gamedev.net.
Int PartitionManager::iterateCellsAlongLine(const Coord3D& pos, const Coord3D& posOther, CellAlongLineProc proc, void* userData)
{
	ICoord2D start, end, delta;
	Int x, y;
	Int xinc1, xinc2;
	Int yinc1, yinc2;
	Int den, num, numadd;
	Int numpixels;

	worldToCell(pos.x, pos.y, &start.x, &start.y);
	worldToCell(posOther.x, posOther.y, &end.x, &end.y);

	delta.x = abs(end.x - start.x);			// The difference between the x's
	delta.y = abs(end.y - start.y);			// The difference between the y's
	x = start.x;												// Start x off at the first pixel
	y = start.y;												// Start y off at the first pixel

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
	if (delta.x >= delta.y)							// There is at least one x-value for every y-value
	{
		xinc1 = 0;												// Don't change the x when numerator >= denominator
		yinc2 = 0;												// Don't change the y for every iteration
		den = delta.x;
		num = delta.x / 2;
		numadd = delta.y;
		numpixels = delta.x;							// There are more x-values than y-values
	}
	else																// There is at least one y-value for every x-value
	{
		checkY = false;
		xinc2 = 0;												// Don't change the x for every iteration
		yinc1 = 0;												// Don't change the y when numerator >= denominator
		den = delta.y;
		num = delta.y / 2;
		numadd = delta.x;
		numpixels = delta.y;							// There are more y-values than x-values
	}

	for (Int curpixel = 0; curpixel <= numpixels; curpixel++)
	{
		PartitionCell* cell = ThePartitionManager->getCellAt(x, y);	// might be null if off the edge
		DEBUG_ASSERTCRASH(cell != NULL, ("off the map"));
		if (cell)
		{
			Int ret = (*proc)(cell, userData);
			if (ret != 0)
				return ret;	// bail early
		}

		num += numadd;										// Increase the numerator by the top of the fraction
		if (num >= den)										// Check if numerator >= denominator
		{
			num -= den;											// Calculate the new numerator value
			x += xinc1;											// Change the x as appropriate
			y += yinc1;											// Change the y as appropriate
		}
		x += xinc2;												// Change the x as appropriate
		y += yinc2;												// Change the y as appropriate
	}
	
	return 0;
}

//-----------------------------------------------------------------------------
Int PartitionManager::iterateCellsBreadthFirst(const Coord3D *pos, CellBreadthFirstProc proc, void *userData)
{
	// starting at pos, iterate the cells in the following manner:
	// left, up, right, down
	// using Breadth-first search.
	// Call proc on each cell, and if it returns non-zero, then return the cell index
	// -1 means error, but we should add a define later for this.

	Int cellX, cellY;
	ThePartitionManager->worldToCell(pos->x, pos->y, &cellX, &cellY);
	if (getCellAt(cellX, cellY) == NULL)
		return -1;	// off the grid: EA indexed the cell array with it

	// Note, bool. not Bool, cause bool will cause this to be a bitfield.
	std::vector<bool> bitField;
	Int cellCount = m_cellCountX * m_cellCountY;
	bitField.resize(cellCount);
	// 0 means not done, 1 means done.

	for (Int i = 0; i < cellCount; ++i) {
		bitField[i] = false;
	}

	std::queue<PartitionCell *> cellQ;

	// mark the starting cell done
	bitField[cellY * m_cellCountX + cellX] = true;
	cellQ.push(&m_cells[cellY * m_cellCountX + cellX]);

	Int curX = cellX;
	Int curY = cellY;
	while (!cellQ.empty()) {
		// first, add the neighbors
		// left
		if (curX - 1 >= 0) {
			if (!bitField[curY * m_cellCountX + curX - 1]) {
				bitField[curY * m_cellCountX + curX - 1] = true;
				cellQ.push(&m_cells[curY * m_cellCountX + curX - 1]);
			}
		}

		// top
		if (curY - 1 >= 0) {
			if (!bitField[(curY - 1) * m_cellCountX + curX]) {
				bitField[(curY - 1) * m_cellCountX + curX] = true;
				cellQ.push(&m_cells[(curY - 1) * m_cellCountX + curX]);
			}
		}

		// right
		if (curX + 1 < m_cellCountX) {
			if (!bitField[curY * m_cellCountX + curX + 1]) {
				bitField[curY * m_cellCountX + curX + 1] = true;
				cellQ.push(&m_cells[curY * m_cellCountX + curX + 1]);
			}
		}

		// bottom
		if (curY + 1 < m_cellCountY) {	// EA tested > 0 and read past the top row
			if (!bitField[(curY + 1) * m_cellCountX + curX]) {
				bitField[(curY + 1) * m_cellCountX + curX] = true;
				cellQ.push(&m_cells[(curY + 1) * m_cellCountX + curX]);
			}
		}

		// now process the current top.
		PartitionCell *curCell = cellQ.front();
		cellQ.pop();
		curX = curCell->getCellX();
		curY = curCell->getCellY();

		if ((proc)(curCell, userData) != 0)
			return (curCell->getCellY() * m_cellCountX + curCell->getCellX());
	}

	return -1;
}

//-----------------------------------------------------------------------------
static Real calcDist2D(Real x1, Real y1, Real x2, Real y2)
{
	return sqrtf(sqr(x1-x2) + sqr(y1-y2));
}

//-----------------------------------------------------------------------------
Bool PartitionManager::isClearLineOfSightTerrain(const Object* obj, const Coord3D& objPos, const Object* other, const Coord3D& otherPos)
{
	/* An Art of Defense map is a flat plateau with the lanes cut 24 units into it, and a trench wall hid its
		 floor from every gun more than about 100 units from the lane's middle (a rim 68 out, a 9-unit-high
		 Stinger Site to a Technical's middle; 18% of the lane in reach seen from 110 out, 7% from 130): only the
		 rim duelled the waves. The shallowest trench whose wall stays a cliff (12.5 units) sees to about 140,
		 where the guns reach 225, so on that map the ground blocks no shot (test_gameengine
		 aod_lane_floor_hides_behind_its_rim_but_build_ground_is_in_reach). */
	if (TheAodDirector != NULL && TheAodDirector->isActive())
		return true;

	Coord3D pos, posOther;

	if (obj)
	{
		pos = *obj->getPosition();
		// note that we want to measure from the top of the collision
		// shape, not the bottom! (most objects have eyes a lot closer
		// to their head than their feet. if we have really odd critters
		// with eye-feet, we'll need to change this assumption.)
		pos.z += obj->getGeometryInfo().getMaxHeightAbovePosition();
	}
	else
	{
		pos = objPos;
	}

	if (other)
	{
		posOther = *other->getPosition();
		// note that we want to measure from the top of the collision
		// shape, not the bottom! (most objects have eyes a lot closer
		// to their head than their feet. if we have really odd critters
		// with eye-feet, we'll need to change this assumption.)
		posOther.z += other->getGeometryInfo().getMaxHeightAbovePosition();
	}
	else
	{
		posOther = otherPos;
	}

#ifdef NO_BAD_AND_INACCURATE
/*
	This looks tempting, and in theory would be better than the below code; however, it
	is not (yet) accurate enough for our targeting needs. what we really need to do is add a Bresenham
	line iterator to the TerrainLogic itself, which would probably suffice. Until then, this code is
	left in as an example of what NOT to do. (srj)
*/
	Real maxZ;
	Coord2D maxZPos;
	Bool valid = estimateTerrainExtremesAlongLine(pos, posOther, NULL, &maxZ, NULL, &maxZPos);
	DEBUG_ASSERTCRASH(valid, ("this should never happen unless both positions are off-map"));
	if (!valid)
		return true;

	Real terrainAtHighPoint = maxZ;

	Real totalDist2D = calcDist2D(pos.x, pos.y, posOther.x, posOther.y);
	Real terrainDist2D = calcDist2D(pos.x, pos.y, maxZPos.x, maxZPos.y);
	
	const Real TINY_DIST = 0.01f;
	Real percent = (totalDist2D > TINY_DIST) ? (terrainDist2D / totalDist2D) : 0.0f;
	if (percent < 0.0f) percent = 0.0f;
	if (percent > 1.0f) percent = 1.0f;

	Real lineOfSightAtHighPoint = pos.z + (posOther.z - pos.z) * percent;

	// if terrainAtHighPoint > lineOfSightAtHighPoint, we can't see.
	// add a little fudge to account for slop.
	const Real LOS_FUDGE = 0.5f;
	if (terrainAtHighPoint > lineOfSightAtHighPoint + LOS_FUDGE)
	{
		//DEBUG_LOG(("isClearLineOfSightTerrain fails\n"));
		return false;
	}

	return true;

#else
	return TheTerrainLogic->isClearLineOfSight(pos, posOther);
#endif
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void PartitionManager::crc( Xfer *xfer )
{

	for (Int i=0; i<m_totalCellCount; ++i)
	{
		m_cells[i].crc(xfer);
	}

}  // end crc

// ------------------------------------------------------------------------------------------------
void PartitionManager::getShroudBandCRCs( Int playerCount, Int bandCount, Int rowsPerBand, UnsignedInt *bandCRCs ) const
{
	playerCount = min( playerCount, (Int)MAX_PLAYER_COUNT );
	for (Int i = 0; i < playerCount * bandCount; ++i)
		bandCRCs[i] = 2166136261u;
	if (m_cells == NULL || rowsPerBand <= 0 || bandCount <= 0)
		return;

	// m_cells is row after row, the order crc() walks
	for (Int y = 0; y < m_cellCountY; ++y)
	{
		const Int band = min( y / rowsPerBand, bandCount - 1 );
		for (Int x = 0; x < m_cellCountX; ++x)
		{
			const PartitionCell &cell = m_cells[y * m_cellCountX + x];
			for (Int p = 0; p < playerCount; ++p)
			{
				const ShroudLevel &level = cell.getShroudLevel( p );
				const UnsignedInt value = ((UnsignedInt)(UnsignedShort)level.m_currentShroud << 16) | (UnsignedShort)level.m_activeShroudLevel;
				UnsignedInt &hash = bandCRCs[p * bandCount + band];
				hash = (hash ^ value) * 16777619u;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info:
	* 1: Initial version
	* 2: m_pendingUndoShroudReveals stores Unlooks waiting to happen.
	* 3: the cells are kept as saved through the update that ends the load
	* 4: the dirty list, which carries collisions from one frame's update into the next
	* 5: the order of each cell's objects (m_loadedCellOrder)
	* 6: the order of the module array (m_loadedModuleOrder)
	*/
// ------------------------------------------------------------------------------------------------
void PartitionManager::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// version 3 writes nothing new: it says the objects carry their threat and value (Object 12)
	if( xfer->getXferMode() == XFER_LOAD )
	{
		m_cellsFromSave = version >= 3;
		// a load sets sizes and places without the reports the center grid is kept by; update builds it again
		m_centerGridValid = FALSE;
	}

	// cell size information
	Real cellSize = m_cellSize;
	xfer->xferReal( &cellSize );

	//
	// cell size should match what we have allocated in the partition manager, if it doesn't
	// we need to increment the version here and edit this code to be able to load
	// the old cell size if changed after we release
	//
	if( cellSize != m_cellSize )
	{

		DEBUG_CRASH(( "Partition cell size has changed, this save game file is invalid\n" ));
		throw SC_INVALID_DATA;

	}  // end if

	// cell count
	Int totalCellCount = m_totalCellCount;
	xfer->xferInt( &totalCellCount );
	
	// total cell count better match what we have allocated for cells in the partition manager
	if( totalCellCount != m_totalCellCount )
	{

		DEBUG_CRASH(( "Partition total cell count mismatch %d, should be %d\n",
									totalCellCount, m_totalCellCount ));
		throw SC_INVALID_DATA;

	}  // end if

	// xfer each cell information
	PartitionCell *cell;
	for( Int i = 0; i < totalCellCount; ++i )
	{

		// get this partition cell
		cell = &m_cells[ i ];

		// xfer the data for this cell
		xfer->xferSnapshot( cell );

	}  // end for i

	// when loading tell the partition manager to rethink and refresh all shroud information
	if( xfer->getXferMode() == XFER_LOAD )
	{

		// tell partition manager to re-evaluate shroud things when next asked
		m_updatedSinceLastReset = FALSE;

		// refresh the shroud for the local player which will update the radar and everything
		refreshShroudForLocalPlayer();

	}  // end if

	if( version >= 2 )
	{
		Int queueSize = m_pendingUndoShroudReveals.size();
		xfer->xferInt(&queueSize);
		// This xfer thing is still cool.  On save, I just wrote the number of elements.  On load, the first line 
		// above was a decoy, and the second found out the size.

		if(xfer->getXferMode() == XFER_LOAD)
		{
			// have to remove this assert, because during load there is a setTeam call for each guy on a sub-team, and that results 
			// in a queued unlook, so we actually have stuff in here at the start.  I am fairly certain that setTeam should wait
			// until loadPostProcess, but I ain't gonna change it now.
//			DEBUG_ASSERTCRASH(m_pendingUndoShroudReveals.size() == 0, ("At load, we appear to not be in a reset state.") );

			// I have to split this up though, since on Load I need to make new instances.
			for( Int infoIndex = 0; infoIndex < queueSize; infoIndex++ )
			{
				SightingInfo *newInfo = newInstance(SightingInfo);
				xfer->xferSnapshot(newInfo);
				insertByUndoFrame( m_pendingUndoShroudReveals, newInfo );
			}
		}
		else
		{
			for( Int infoIndex = 0; infoIndex < queueSize; infoIndex++ )
				xfer->xferSnapshot(m_pendingUndoShroudReveals[infoIndex]);
		}

	}
	else
	{
		// Version 1 save games will just not have any SightingInfos in the queue to be undone.
	}

	// no list of objects below can be longer than the objects this save holds
	UnsignedInt objects = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		++objects;

	if( version >= 4 )
	{
		// the dirty list, head first: the objects the next frame's update tests for collisions
		m_loadedDirty.clear();
		if( xfer->getXferMode() == XFER_SAVE )
		{
			for( size_t i = m_dirtyModules.size(); i > 0; --i )
			{
				const PartitionData *d = m_dirtyModules[ i - 1 ];
				if( d && d->getObject() )
					m_loadedDirty.push_back( std::make_pair( d->getObject()->getID(), d->isInNeedOfUpdatingCells() ) );
			}
		}
		UnsignedInt count = (UnsignedInt)m_loadedDirty.size();
		xfer->xferUnsignedInt( &count );
		if( xfer->getXferMode() == XFER_LOAD )
		{
			if( count > objects )
				throw SC_INVALID_DATA;
			m_loadedDirty.resize( count );
		}
		for( UnsignedInt i = 0; i < count; ++i )
		{
			xfer->xferObjectID( &m_loadedDirty[ i ].first );
			xfer->xferBool( &m_loadedDirty[ i ].second );
		}
		if( xfer->getXferMode() != XFER_LOAD )
			m_loadedDirty.clear();
	}

	if( version >= 5 )
	{
		m_loadedCellOrder.clear();
		if( xfer->getXferMode() != XFER_LOAD )
		{
			std::vector< ObjectID > ids;
			for( Int i = 0; i < m_totalCellCount; ++i )
			{
				if( m_cells[ i ].getCoiCount() < 2 )
					continue;
				ids.clear();
				for( CellAndObjectIntersection *coi = m_cells[ i ].getFirstCoiInCell(); coi; coi = coi->getNextCoi() )
					if( coi->getModule() && coi->getModule()->getObject() )
						ids.push_back( coi->getModule()->getObject()->getID() );
				if( ids.size() < 2 )
					continue;
				m_loadedCellOrder.push_back( i );
				m_loadedCellOrder.push_back( (Int)ids.size() );
				for( size_t k = 0; k < ids.size(); ++k )
					m_loadedCellOrder.push_back( (Int)ids[ k ] );
			}
		}
		UnsignedInt count = (UnsignedInt)m_loadedCellOrder.size();
		xfer->xferUnsignedInt( &count );
		if( xfer->getXferMode() == XFER_LOAD )
		{
			// every entry is a cell index and count, or one of the IDs an object's cells can hold
			if( count > (UnsignedInt)m_totalCellCount * 2 + 16 * 1024 * 1024 )
				throw SC_INVALID_DATA;
			m_loadedCellOrder.resize( count );
		}
		if( count > 0 )
			xfer->xferUser( &m_loadedCellOrder[ 0 ], count * sizeof( Int ) );
		if( xfer->getXferMode() != XFER_LOAD )
			m_loadedCellOrder.clear();
	}

	if( version >= 6 )
	{
		m_loadedModuleOrder.clear();
		if( xfer->getXferMode() != XFER_LOAD )
		{
			for( size_t i = 0; i < m_moduleArray.size(); ++i )
				if( m_moduleArray[ i ] && m_moduleArray[ i ]->getObject() )
					m_loadedModuleOrder.push_back( m_moduleArray[ i ]->getObject()->getID() );
		}
		UnsignedInt count = (UnsignedInt)m_loadedModuleOrder.size();
		xfer->xferUnsignedInt( &count );
		if( xfer->getXferMode() == XFER_LOAD )
		{
			if( count > objects )
				throw SC_INVALID_DATA;
			m_loadedModuleOrder.resize( count );
		}
		for( UnsignedInt i = 0; i < count; ++i )
			xfer->xferObjectID( &m_loadedModuleOrder[ i ] );
		if( xfer->getXferMode() != XFER_LOAD )
			m_loadedModuleOrder.clear();
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
void PartitionManager::stopKeepingCellsFromSave( void )
{
	m_cellsFromSave = FALSE;

	// each cell's objects back in their saved order (xfer 5); anything the save did not name, a ghost
	// say, goes after them in the order it is in now
	std::vector< CellAndObjectIntersection * > listed;
	const size_t size = m_loadedCellOrder.size();
	for( size_t at = 0; at + 2 <= size; )
	{
		const Int cellIndex = m_loadedCellOrder[ at ];
		const Int named = m_loadedCellOrder[ at + 1 ];
		at += 2;
		if( cellIndex < 0 || cellIndex >= m_totalCellCount || named < 0 || (size_t)named > size - at )
			break;
		PartitionCell &cell = m_cells[ cellIndex ];
		listed.clear();
		for( Int k = 0; k < named; ++k )
		{
			const ObjectID id = (ObjectID)m_loadedCellOrder[ at + k ];
			for( CellAndObjectIntersection *coi = cell.getFirstCoiInCell(); coi; coi = coi->getNextCoi() )
			{
				const Object *obj = coi->getModule() ? coi->getModule()->getObject() : NULL;
				if( obj && obj->getID() == id )
				{
					if( std::find( listed.begin(), listed.end(), coi ) == listed.end() )
						listed.push_back( coi );
					break;
				}
			}
		}
		at += named;
		for( CellAndObjectIntersection *coi = cell.getFirstCoiInCell(); coi; coi = coi->getNextCoi() )
			if( std::find( listed.begin(), listed.end(), coi ) == listed.end() )
				listed.push_back( coi );
		// out, then in at the head from the back, so the list reads in the order of 'listed'
		for( size_t k = 0; k < listed.size(); ++k )
			cell.friend_removeFromCellList( listed[ k ] );
		for( size_t k = listed.size(); k > 0; --k )
			cell.friend_addToCellList( listed[ k - 1 ] );
	}
	m_loadedCellOrder.clear();

	// the module array in its saved order (xfer 6), and behind it whatever the save did not name
	std::vector< PartitionData * > unnamed;
	unnamed.swap( m_moduleArray );
	m_moduleArrayHoles = 0;
	for( size_t i = 0; i < m_loadedModuleOrder.size(); ++i )
	{
		Object *obj = TheGameLogic->findObjectByID( m_loadedModuleOrder[ i ] );
		PartitionData *mod = obj ? obj->friend_getPartitionData() : NULL;
		const Int held = mod ? mod->friend_getModuleIndex() : -1;
		if( held < 0 || held >= (Int)unnamed.size() || unnamed[ held ] != mod )
			continue;
		unnamed[ held ] = NULL;
		addToModuleArray( mod );
	}
	for( size_t i = 0; i < unnamed.size(); ++i )
		if( unnamed[ i ] )
			addToModuleArray( unnamed[ i ] );
	m_loadedModuleOrder.clear();

	// back to front, each in front, so the list comes out in the saved order
	for( size_t i = m_loadedDirty.size(); i > 0; --i )
	{
		Object *obj = TheGameLogic->findObjectByID( m_loadedDirty[ i - 1 ].first );
		PartitionData *d = obj ? obj->friend_getPartitionData() : NULL;
		if( d )
			d->makeDirty( m_loadedDirty[ i - 1 ].second );
	}
	m_loadedDirty.clear();
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void PartitionManager::loadPostProcess( void )
{
	m_centerGridValid = FALSE;	// as in xfer, for whatever loaded after it
}  // end loadPostProcess

//-----------------------------------------------------------------------------
Real PartitionManager::getGroundOrStructureHeight(Real posx, Real posy)
{
	// get the terrain height
	Real terrainHeightHere = TheTerrainLogic->getGroundHeight( posx, posy );

	// scan all objects in the radius of our extent and find the tallest height among them
	PartitionFilterAcceptByKindOf filter1( MAKE_KINDOF_MASK( KINDOF_STRUCTURE ), KINDOFMASK_NONE );
	PartitionFilter *filters[] = { &filter1, NULL };
  Coord3D pos;
  pos.x = posx;
  pos.y = posy;
  pos.z = terrainHeightHere;
	const Real RANGE = 1.0f;
	ObjectIterator *iter = iterateObjectsInRange( &pos, RANGE, FROM_BOUNDINGSPHERE_2D, filters );
	MemoryPoolObjectHolder hold( iter );

	Real tallestHeight = 0.0f;
	Real thisHeight;
	for( Object* obj = iter->first(); obj; obj = iter->next() )
	{
		// store the height of the tallest object under us
		thisHeight = obj->getGeometryInfo().getMaxHeightAbovePosition();
		if( thisHeight > tallestHeight )
			tallestHeight = thisHeight;

	}
		
  return terrainHeightHere + tallestHeight;
}

//-------------------------------------------------------------------------------------------------
void PartitionManager::getMostValuableLocation( Int playerIndex, UnsignedInt whichPlayerTypes, ValueOrThreat valType, Coord3D *outLocation )
{
	if (!outLocation)
		return;

	PlayerMaskType playerMask = ThePlayerList->getPlayersWithRelationship(playerIndex, whichPlayerTypes);
	if (playerMask == 0)
		return;

	Int cellCount = m_cellCountX * m_cellCountY;
	
	PlayerMaskType allPlayerMasks[MAX_PLAYER_COUNT] = { 0 };
	Int totalPlayerCount = ThePlayerList->getPlayerCount();
	
	Int i;
	for (i = 0; i < totalPlayerCount; ++i) {
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player) {
			continue;
		}

		allPlayerMasks[i] = player->getPlayerMask();
	}

	Int greatestValueCell = -1;
	Int maxCellValue = -1;
	for (i = 0; i < cellCount; ++i) {
		Int cellValue = 0;

		for (Int player = 0; player < MAX_PLAYER_COUNT; ++player) {
			if (BitTest(allPlayerMasks[player], playerMask)) {
				if (valType == VOT_CashValue) {
					cellValue += m_cells[i].getCashValue(player);
				} else {
					cellValue += m_cells[i].getThreatValue(player);
				}
			}
		}

		if (cellValue > maxCellValue) {
			maxCellValue = cellValue;
			greatestValueCell = i;
		}
	}

	if (greatestValueCell == -1 || maxCellValue == -1) {
		DEBUG_CRASH(("PartitionManager::getMostValuableLocation: jkmcd"));
		return;
	}

	outLocation->set(m_cells[greatestValueCell].getCellX() * TheGlobalData->m_partitionCellSize,
									 m_cells[greatestValueCell].getCellY() * TheGlobalData->m_partitionCellSize,
									 0
									);
}

//-------------------------------------------------------------------------------------------------
Bool PartitionManager::getMostValuableVisibleLocation( Int playerIndex, UnsignedInt whichPlayerTypes,
																											 ValueOrThreat valType, Coord3D *outLocation )
{
	if (!outLocation)
		return FALSE;

	PlayerMaskType playerMask = ThePlayerList->getPlayersWithRelationship(playerIndex, whichPlayerTypes);
	if (playerMask == 0)
		return FALSE;

	PlayerMaskType allPlayerMasks[MAX_PLAYER_COUNT] = { 0 };
	Int totalPlayerCount = ThePlayerList->getPlayerCount();
	Int i;
	for (i = 0; i < totalPlayerCount; ++i) {
		Player *player = ThePlayerList->getNthPlayer(i);
		if (player)
			allPlayerMasks[i] = player->getPlayerMask();
	}

	const Int cellCount = m_cellCountX * m_cellCountY;
	Int greatestValueCell = -1;
	Int maxCellValue = 0;			// zero, not -1: a cell worth nothing is not an answer

	for (i = 0; i < cellCount; ++i) {
		Int cellValue = 0;
		for (Int player = 0; player < MAX_PLAYER_COUNT; ++player) {
			if (BitTest(allPlayerMasks[player], playerMask)) {
				if (valType == VOT_CashValue) {
					cellValue += m_cells[i].getCashValue(player);
				} else {
					cellValue += m_cells[i].getThreatValue(player);
				}
			}
		}

		if (cellValue <= maxCellValue)
			continue;

		// ... and only if this player has seen the ground it is standing on
		Coord3D where;
		where.set(m_cells[i].getCellX() * TheGlobalData->m_partitionCellSize,
							m_cells[i].getCellY() * TheGlobalData->m_partitionCellSize, 0);
		if (getPropShroudStatusForPlayer(playerIndex, &where) == OBJECTSHROUD_SHROUDED)
			continue;

		maxCellValue = cellValue;
		greatestValueCell = i;
	}

	if (greatestValueCell == -1)
		return FALSE;

	outLocation->set(m_cells[greatestValueCell].getCellX() * TheGlobalData->m_partitionCellSize,
									 m_cells[greatestValueCell].getCellY() * TheGlobalData->m_partitionCellSize,
									 0);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void PartitionManager::getNearestGroupWithValue( Int playerIndex, UnsignedInt whichPlayerTypes, ValueOrThreat valType,
															 const Coord3D *sourceLocation, Int valueRequired, Bool greaterThan, Coord3D *outLocation )
{
	if (!(sourceLocation && outLocation))
		return;

	PlayerMaskType playerMask = ThePlayerList->getPlayersWithRelationship(playerIndex, whichPlayerTypes);
	if (playerMask == 0)
		return;
	
	PlayerMaskType allPlayerMasks[MAX_PLAYER_COUNT] = { 0 };
	Int totalPlayerCount = ThePlayerList->getPlayerCount();
	
	Int i;
	for (i = 0; i < totalPlayerCount; ++i) {
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player) {
			continue;
		}

		allPlayerMasks[i] = player->getPlayerMask();
	}

	CellValueProcParms parms;
	parms.valueRequired = valueRequired;
	parms.greaterThan = valueRequired;
	parms.valueType = valType;
	parms.allowedPlayersMasks = playerMask;
	for (i = 0; i < MAX_PLAYER_COUNT; ++i) 
		parms.allPlayersMask[i] = allPlayerMasks[i];
	
	Int nearestGreat = iterateCellsBreadthFirst(sourceLocation, cellValueProc, &parms);
	if (nearestGreat != -1) {
		(*outLocation).x = m_cells[nearestGreat].getCellX() * TheGlobalData->m_partitionCellSize;
		(*outLocation).y = m_cells[nearestGreat].getCellY() * TheGlobalData->m_partitionCellSize;
		(*outLocation).z = 0;
	}

	// all done
}

//-------------------------------------------------------------------------------------------------
void PartitionManager::storeFoggedCells(ShroudStatusStoreRestore &outPartitionStore, Bool storeToFog) const
{
	Int i, j, p;

	if (storeToFog) {
		// This is the first pass
		outPartitionStore.m_cellsWide = m_cellCountX;
		
		// Resize all of our arrays.
		for (p = 0; p < MAX_PLAYER_COUNT; ++p) {
			outPartitionStore.m_foggedOrRevealed[p].resize(m_totalCellCount);
			for (i = 0; i < m_totalCellCount; ++i) {
				outPartitionStore.m_foggedOrRevealed[p][i] = STORE_DONTTOUCH;
			}
		}
	}

	for (p = 0; p < MAX_PLAYER_COUNT; ++p) {
		if (outPartitionStore.m_foggedOrRevealed[p].size() != m_totalCellCount) {
			DEBUG_CRASH(("PartitionManager::storeFoggedCells: jkmcd - x36872"));
			continue;
		}

		for (j = 0; j < m_cellCountY; ++j) {
			for (i = 0; i < m_cellCountX; ++i) {
				UnsignedByte &byteToWrite = outPartitionStore.m_foggedOrRevealed[p][j * m_cellCountX + i]; 

				if (storeToFog && m_cells[j * m_cellCountX + i].getShroudStatusForPlayer(p) == CELLSHROUD_FOGGED) {
					byteToWrite = STORE_FOG;
				}
					
				if (!storeToFog && m_cells[j * m_cellCountX + i].getShroudStatusForPlayer(p) == CELLSHROUD_CLEAR) {
					byteToWrite = STORE_PERMANENTLY_REVEALED;
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void PartitionManager::restoreFoggedCells(const ShroudStatusStoreRestore &inPartitionStore, Bool restoreToFog)
{
	Int i, j, p;

	Int storeWidth = inPartitionStore.m_cellsWide;
	Int storeHeight = inPartitionStore.m_foggedOrRevealed[0].size() / storeWidth;

	for (p = 0; p < MAX_PLAYER_COUNT; ++p) {
		for (j = 0; j < storeHeight; ++j) {
			if (j >= m_cellCountY) {
				// All done.
				return;
			}

			for (i = 0; i < storeWidth; ++i) {
				if (i >= m_cellCountX) {
					// Skip to the next line. This info will be thrown away.
					break;
				}

				UnsignedByte byteToRestore = inPartitionStore.m_foggedOrRevealed[p][j * storeWidth + i];
				if (byteToRestore == STORE_DONTTOUCH) {
					continue;
				}

				if (byteToRestore == STORE_FOG && restoreToFog) {
					// restore the fog status of this cell
					m_cells[j * m_cellCountX + i].addLooker(p);
					m_cells[j * m_cellCountX + i].removeLooker(p);
				}

				if (byteToRestore == STORE_PERMANENTLY_REVEALED && !restoreToFog) {
					// Add an extra looker.
					m_cells[j * m_cellCountX + i].addLooker(p);
				}
			}
		}
	}
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionFilterRejectBuildings::PartitionFilterRejectBuildings(const Object *o) : 
	m_self(o),
	m_acquireEnemies(false)
{ 
	// if I am a computer-controlled opponent, auto-aquire enemy buildings
	if (m_self->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER)
	{
		m_acquireEnemies = true;
	}
}

//-----------------------------------------------------------------------------
Bool PartitionFilterRejectBuildings::allow( Object *other )
{
	// this filter allows all non-buildings
	// um, no, it clearly doesn't any more.
	// didn't the person adding the code below read the comment?
	if (!other->isKindOf( KINDOF_STRUCTURE ))
		return true;

	const Player* myPlayer = m_self->getControllingPlayer();
	if (!myPlayer)
		return false;

	// Get the controlling team of other.
	ContainModuleInterface* contain = other->getContain();
	const Player* otherPlayer = contain ? contain->getApparentControllingPlayer(myPlayer) : NULL;

	if (!otherPlayer)
		otherPlayer = other->getControllingPlayer();

	if (!otherPlayer)
		return false;

	Relationship relationship = myPlayer->getRelationship(otherPlayer->getDefaultTeam());
	if (relationship != ENEMIES)
		return false;

	// if I am a computer-controlled opponent, auto-aquire enemy buildings (if we can see them!)
	if (m_acquireEnemies)
		return true;

	if (other->isKindOf( KINDOF_FS_BASE_DEFENSE))
	{
		// Don't reject base defenses.
		return true;
	}

	if (other->getContain() != NULL && other->isAbleToAttack())
	{
		// Don't reject garrisoned buildings that can attack
		return true;
  }

	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
/** Partly in sight counts. Since hills and buildings block sight, a building hides its own back
	cells from anyone lower than its roof and is never wholly clear, so taking only CLEAR here left
	every unit the AI controls standing in front of an enemy base without firing a shot. */
static inline Bool shroudLetsThrough( ObjectShroudStatus status )
{
	return status == OBJECTSHROUD_CLEAR || status == OBJECTSHROUD_PARTIAL_CLEAR;
}

/** A beyond-vision shooter passes its player as radar and also takes what that player's radar
	tracks moving in the fog. */
Bool PartitionFilterFreeOfFog::allow( Object *other )
{
	ObjectShroudStatus status;
	if (m_peeks)
	{
		// a logic job's search: Object::getShroudedStatus's answer without its writes, kept for the replay
		if (other->getTemplate()->isKindOf(KINDOF_ALWAYS_VISIBLE))
			status = OBJECTSHROUD_CLEAR;
		else if (other->friend_getConstPartitionData())
			status = other->friend_getConstPartitionData()->peekShroudedStatus(m_comparisonIndex);
		else
			status = OBJECTSHROUD_CLEAR;
		if (m_peeks->count == ShroudPeekRecord::CAPACITY)
			m_peeks->overflowed = TRUE;
		else
		{
			m_peeks->objects[m_peeks->count] = other;
			m_peeks->inSight[m_peeks->count] = shroudLetsThrough(status);
			++m_peeks->count;
		}
		m_peeks->playerIndex = m_comparisonIndex;
	}
	else
		status = other->getShroudedStatus(m_comparisonIndex);
	return shroudLetsThrough(status);
}

//-----------------------------------------------------------------------------
/** The logic thread's half of a job's shroud questions: asked again for real, in the job's order, so the
	* caches and ghost snapshots move as the serial search would have moved them. FALSE at the first answer
	* the fog filter would judge otherwise than the job's peek, or when the job ran out of room to record.
	* Fogged and shrouded count as one, both turned away: which of the two an immobile object gets depends
	* on whether its player ever saw it, and that each machine's client notes differently. */
Bool replayShroudPeeks( const ShroudPeekRecord &record )
{
	if (record.overflowed)
		return FALSE;
	for (Int i = 0; i < record.count; ++i)
	{
		if (shroudLetsThrough(record.objects[i]->getShroudedStatus(record.playerIndex)) != record.inSight[i])
			return FALSE;
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
PartitionManager::JobQueryGuard::JobQueryGuard( void )
{
	if (s_jobQueryGuards++ == 0)
		s_jobQueryRefused = FALSE;
}

PartitionManager::JobQueryGuard::~JobQueryGuard( void )
{
	--s_jobQueryGuards;
}

Bool PartitionManager::JobQueryGuard::refused( void ) const
{
	return s_jobQueryRefused;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
Bool PartitionFilterInsignificantBuildings::allow( Object *other )
{
	if (other->isStructure()) {
		if (other->isNonFactionStructure() && !m_allowInsignificant) {
			ContainModuleInterface *cmi = other->getContain();
			if (cmi) {
				if (!cmi->isGarrisonable() || cmi->getContainCount() == 0) {
					return false;
				}
			}
		}
		return true;
		
	} else {
		if (m_allowNonBuildings) {
			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------

Bool PartitionFilterRepulsor::allow( Object *other )
{
	if (other == m_self) 
	{
		// don't repulse yourself. :)
		return false;
	}

	// If it's flagged, it's a repulsor.
	if (other->testStatus(OBJECT_STATUS_REPULSOR)) 
	{
		return	true;
	}

	if (other->isEffectivelyDead()) 
		return false; // no dead enemies.

	Relationship r = m_self->getRelationship(other);
	if (r != ENEMIES) 
	{
		return false; // only enemies auto repulse.
	}

	if (other->isKindOf( KINDOF_STRUCTURE ))
	{
		// always pay attention to buildings that can attack
		if (other->isAbleToAttack())
			return true;
		return false;
	}
	
	if ( other->isKindOf( KINDOF_INERT ))
		return false;


	if ( ! other->isAbleToAttack() )
	{
		return false;
	}

	return true;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------

Bool PartitionFilterIrregularArea::allow( Object *other )
{

	return PointInsideArea2D(other->getPosition(), m_area, m_numPointsInArea);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterPolygonTrigger::allow( Object *other )
{
	ICoord3D iPos;
	iPos.x = other->getPosition()->x;
	iPos.y = other->getPosition()->y;
	iPos.z = 0; // Trigger areas compare on xy only.
	return m_trigger->pointInTrigger(iPos);
}

//-----------------------------------------------------------------------------

Bool PartitionFilterPlayer::allow( Object *other )
{
	return ((m_player == other->getControllingPlayer()) == m_match);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterPlayerAffiliation::allow( Object *other )
{
	Relationship rel = m_player->getRelationship(other->getTeam());
	switch (rel)
	{
		case ENEMIES:	
			if (m_affiliation & ALLOW_ENEMIES) {
				return m_match;
			}
			break;

		case NEUTRAL:
			if (m_affiliation & ALLOW_NEUTRAL) {
				return m_match;
			}
			break;

		case ALLIES:
			if (m_affiliation & ALLOW_ALLIES) {
				return m_match;
			}
			break;
	}

	if (other->getControllingPlayer() == m_player) {
		return m_match;		
	}

	return !m_match;
}

//-----------------------------------------------------------------------------
Bool PartitionFilterThing::allow( Object *other )
{
	return (m_tThing->isEquivalentTo(other->getTemplate()) == m_match);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterGarrisonable::allow( Object *other )
{
	ContainModuleInterface *cmi = other->getContain();
	if (!cmi) {
		return !m_match;
	}

	return (cmi->isGarrisonable() == m_match);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterGarrisonableByPlayer::allow( Object *other )
{
	return TheActionManager->canPlayerGarrison(m_player, other, m_commandSource) == m_match;
}

//-----------------------------------------------------------------------------
Bool PartitionFilterUnmannedObject::allow( Object *other )
{
	return (other->isDisabledByType( DISABLED_UNMANNED ) == m_match);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterValidCommandButtonTarget::allow( Object *other )
{
	return (m_commandButton->isValidToUseOn(m_source, other, NULL, m_commandSource) == m_match);
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterIsFlying::allow(Object *objOther)
{
	return objOther->isUsingAirborneLocomotor();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionFilterWouldCollide::PartitionFilterWouldCollide(const Coord3D& pos, const GeometryInfo& geom, Real angle, Bool desired) :
  m_position(pos),
	m_geom(geom),
  m_angle(angle),
  m_desiredCollisionResult(desired)
{
}

//-----------------------------------------------------------------------------

Bool PartitionFilterWouldCollide::allow(Object *objOther)
{
	CollideInfo thisInfo(&m_position, m_geom, m_angle);
	CollideInfo thatInfo(objOther->getPosition(), objOther->getGeometryInfo(), objOther->getOrientation());

  Bool doesCollide;

	// invariant for all geometries: first do z collision check.
	if (zRangesOverlap(&m_position, m_geom, objOther->getPosition(), objOther->getGeometryInfo()))
	{
		GeometryType thisGeom = m_geom.getGeomType();
		GeometryType thatGeom = objOther->getGeometryInfo().getGeomType();

		//
		// NOTE: This assumes geometry enumerations that start at GEOMETRY_FIRST AND depends on the
		// order in which they appear in the enum list
		//
		CollideTestProc collideProc = theCollideTestProcs[ (thisGeom - GEOMETRY_FIRST) * GEOMETRY_NUM_TYPES + (thatGeom - GEOMETRY_FIRST) ];
		CollideLocAndNormal cinfo;
		doesCollide = (*collideProc)(&thisInfo, &thatInfo, &cinfo);
	}
	else
	{
		// no z-intersection -> no collision.
		doesCollide = false;
	}

  return doesCollide == m_desiredCollisionResult;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterSamePlayer::allow(Object *objOther)
{
	if (m_player == objOther->getControllingPlayer())
		return true;

	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterRelationship::allow(Object *objOther)
{
	Relationship r = m_obj->getRelationship(objOther);

	if ((m_flags & (1<<r)) != 0)
		return true;

	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
PartitionFilterAcceptOnTeam::PartitionFilterAcceptOnTeam(const Team *team) : m_team(team)
{
}

//-----------------------------------------------------------------------------
Bool PartitionFilterAcceptOnTeam::allow(Object *objOther) 
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)
	return (objOther->getTeam() == m_team);
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
PartitionFilterAcceptOnSquad::PartitionFilterAcceptOnSquad(const Squad *squad) : m_squad(squad)
{
}

//-----------------------------------------------------------------------------

Bool PartitionFilterAcceptOnSquad::allow(Object *objOther)
{
	return (m_squad && m_squad->isOnSquad(objOther) && !objOther->isEffectivelyDead());
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
Bool PartitionFilterSameMapStatus::allow(Object* objOther)
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)
	return objOther->isOffMap() == m_obj->isOffMap();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
Bool PartitionFilterOnMap::allow(Object* objOther)
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)
	return !objOther->isOffMap();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
Bool PartitionFilterAlive::allow( Object *objOther )
{
	return !objOther->isEffectivelyDead();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
PartitionFilterRejectBehind::PartitionFilterRejectBehind( Object *obj )
{
	m_obj = obj;
}

//-----------------------------------------------------------------------------

Bool PartitionFilterRejectBehind::allow( Object *other )
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)

//const Coord3D *pos = m_obj->getPosition();
//const Coord3D *dir = m_obj->getUnitDirectionVector2D();
	Vector3 dir = m_obj->getTransformMatrix()->Get_X_Vector();
	dir.Normalize();
//const Coord3D *otherPos = other->getPosition();

	Coord3D v;
	ThePartitionManager->getVectorTo( m_obj, other, FROM_CENTER_3D, v );

	Real dot = dir.X * v.x + dir.Y * v.y + dir.Z * v.z;

	if (dot > 0.0f)
		return true;

	return false;
}



//-----------------------------------------------------------------------------
PartitionFilterLineOfSight::PartitionFilterLineOfSight(const Object *obj)
{
	m_obj = obj;
}

//-----------------------------------------------------------------------------
Bool PartitionFilterLineOfSight::allow(Object *objOther)
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)

	// a hill or a roof does not hide what flies over it (see Pathfinder::isAttackViewBlockedByObstacle)
	if (objOther->isSignificantlyAboveTerrain())
		return true;

	// nor does it hide what a lobbed shell flies over (Pathfinder::isAttackViewBlockedByObstacle)
	const Weapon* currentWeapon = m_obj->getCurrentWeapon();
	if (currentWeapon && currentWeapon->getTemplate()->firesOverObstacles())
		return true;

	// the obstacle test below walks the terrain to objOther's centre from the same eyes when it walks it at
	// all, and that line is clear only where this one to the top is (Pathfinder::isViewTerrainWalked)
	const Bool terrainWalkedBelow = TheAI && TheAI->pathfinder()->isViewTerrainWalked(m_obj, objOther);
	if (!terrainWalkedBelow && !ThePartitionManager->isClearLineOfSightTerrain(m_obj, *m_obj->getPosition(), objOther, *objOther->getPosition()))
		return false;

	if (TheAI && TheAI->pathfinder()->isViewBlockedByObstacle(m_obj, objOther))
		return false;

	return true;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionFilterPossibleToAttack::PartitionFilterPossibleToAttack(AbleToAttackType t, const Object *obj, CommandSourceType commandSource) :
	m_attackType(t),
	m_obj(obj),
	m_commandSource(commandSource)
{
}

//-----------------------------------------------------------------------------
Bool PartitionFilterPossibleToAttack::allow(Object *objOther)
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)
	
	// we should have already filtered out isAbleToAttack!
#ifdef _DEBUG
	// disable this assert for INTERNAL builds (srj)
	DEBUG_ASSERTCRASH(m_obj && m_obj->isAbleToAttack(), ("if the object is unable to attack at all, you should filter that out ahead of time!"));
#endif
	//
	// A capturable tech building is income, not a target.  The computer razed the enemy's oil derricks
	// on sight - the one thing you can do with a derrick that earns nobody anything - when it could
	// have walked an infantryman in and owned it.  As above, this filter only ever runs when a unit is
	// picking its own target, so an explicit order to level one still goes through, and a tech
	// building that shoots back is still shot back at.  Only a playable side captures: the civilians,
	// Apocalypse's dead among them, have no one to walk in, so a derrick a seat holds is theirs to raze.
	//
	if (m_obj->getControllingPlayer() && m_obj->getControllingPlayer()->isForkMapComputer() &&
			m_obj->getControllingPlayer()->isPlayableSide() &&
			aiIsIncomeNotATarget(objOther->isKindOf(KINDOF_TECH_BUILDING),
													 objOther->isKindOf(KINDOF_CAPTURABLE),
													 objOther->isKindOf(KINDOF_TECH_BASE_DEFENSE)))
		return FALSE;

	// Attack Move / auto-acquire should ignore capturable Oil Derricks when they will not respawn (#334);
	// explicit player attack orders bypass this filter and still destroy them.  Retail's derrick carries no
	// CASH_GENERATOR, so what pays is told by its deposit module.  Playable sides only, as above.
	static const NameKeyType autoDepositKey = NAMEKEY( "AutoDepositUpdate" );
	if (TheGameLogic != NULL && TheGameLogic->getTechRespawnDelay() == 0 &&
			m_obj->getControllingPlayer() && m_obj->getControllingPlayer()->isPlayableSide() &&
			objOther->isKindOf(KINDOF_TECH_BUILDING) && objOther->isKindOf(KINDOF_CAPTURABLE) &&
			objOther->findUpdateModule( autoDepositKey ) != NULL)
		return FALSE;

	CanAttackResult result = m_obj->getAbleToAttackSpecificObject( m_attackType, objOther, m_commandSource );
	if( result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
	{
		return TRUE;
	}
	return FALSE;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
PartitionFilterPossibleToEnter::PartitionFilterPossibleToEnter(const Object *obj, CommandSourceType commandSource) :
	m_obj(obj),
	m_commandSource(commandSource)
{
}

//-----------------------------------------------------------------------------
Bool PartitionFilterPossibleToEnter::allow(Object *objOther)
{
	if (!objOther || !m_obj) 
		return FALSE;

	if( TheActionManager->canEnterObject( m_obj, objOther, m_commandSource, DONT_CHECK_CAPACITY ) )
		return TRUE;
	else
		return FALSE;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
PartitionFilterPossibleToHijack::PartitionFilterPossibleToHijack(const Object *obj, CommandSourceType commandSource) :
	m_obj(obj),
	m_commandSource(commandSource)
{
}

//-----------------------------------------------------------------------------
Bool PartitionFilterPossibleToHijack::allow(Object *objOther)
{
	if (!objOther || !m_obj) 
		return FALSE;

	if( TheActionManager->canHijackVehicle(m_obj, objOther, m_commandSource) )
		return TRUE;
	else
		return FALSE;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
PartitionFilterLastAttackedBy::PartitionFilterLastAttackedBy(Object *obj) 
{
	if (obj && obj->getBodyModule()) {
		m_lastAttackedBy = obj->getBodyModule()->getLastDamageInfo()->in.m_sourceID;
	} else {
		m_lastAttackedBy = INVALID_ID;
	}
}


//-----------------------------------------------------------------------------

Bool PartitionFilterLastAttackedBy::allow(Object *other)
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)
	if (other->getID() == m_lastAttackedBy)
		return true;

	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterAcceptByObjectStatus::allow(Object *objOther)
{ 
	ObjectStatusMaskType status = objOther->getStatusBits();
	return status.testForAll( m_mustBeSet ) && status.testForNone( m_mustBeClear );
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterRejectByObjectStatus::allow(Object *objOther)
{ 
	ObjectStatusMaskType status = objOther->getStatusBits();

	return !( status.testForAll( m_mustBeSet ) && status.testForNone( m_mustBeClear ) );
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterAcceptByKindOf::allow(Object *objOther)
{
	return objOther->isKindOfMulti(m_mustBeSet, m_mustBeClear);
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterRejectByKindOf::allow(Object *objOther)
{
	return !objOther->isKindOfMulti(m_mustBeSet, m_mustBeClear); 
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
Bool PartitionFilterStealthedAndUndetected::allow( Object *objOther )
{
	// objOther is guaranteed to be non-null, so we don't need to check (srj)

	Bool stealthed = objOther->testStatus( OBJECT_STATUS_STEALTHED );
	Bool detected = objOther->testStatus( OBJECT_STATUS_DETECTED );
	Bool disguised = objOther->testStatus( OBJECT_STATUS_DISGUISED );

	if( stealthed && !detected )
	{
		if( !objOther->isKindOf( KINDOF_DISGUISER ) )
		{
			//We have a stealthed & undetected object.
			return m_allow;
		}
		else if( disguised )
		{
			//Exception case -- bomb trucks can't be considered stealthed units when they are disguised as the enemy.
      
      StealthUpdate *update = objOther->getStealth();

			if( update && update->isDisguised() )
			{
				Player *ourPlayer = m_obj->getControllingPlayer();
				Player *otherPlayer = ThePlayerList->getNthPlayer( update->getDisguisedPlayerIndex() );
				if( ourPlayer && otherPlayer )
				{
					if( ourPlayer->getRelationship( otherPlayer->getDefaultTeam() ) == ENEMIES )
					{
						//Our stealthed & undetected object is disguised as a unit perceived to be our enemy,
						//therefore it's not considered to be stealthed!
						return !m_allow;
					}
					//Our object is disguised as a "friendly" object, therefore it's considered to be stealthed.
					return m_allow;
				}
			}
			//Our bomb truck is not disguised therefore it's not stealthed.
			return !m_allow;
		}
	}
	else
	{
		//This handles neutral containers that hold stealth units. This specifically fixes a bug where hunt scripts would ignore
		//this case -- units would acquire the building Jarmen Kell occupied even though it was not stealth detected.
		const ContainModuleInterface* contain = objOther->getContain();
		if( contain )
		{
			const Player* victimApparentController = contain->getApparentControllingPlayer( m_obj->getControllingPlayer() );
			//Check if it's stealthed!  An empty container is 0 == 0, and has no first object to look at.
			if( contain->getContainCount() > 0 && contain->getStealthUnitsContained() == contain->getContainCount() )
			{
				//Check if the first object inside is detected (if one is detected, all are detected).
				ContainedItemsList::const_iterator it = contain->getContainedItemsList()->begin();
				Object *member = (*it);
				if( member && !(*it)->getStatusBits().test( OBJECT_STATUS_DETECTED ) )
				{
					//Finally check the relationship!
					if( victimApparentController && m_obj->getTeam()->getRelationship( victimApparentController->getDefaultTeam() ) == ENEMIES )
					{
						//Our object is a neutral building garrisoned by enemy units we can't see, therefore it is stealthed.
						return m_allow;
					}
				}
			}
		}
	}

	//The unit is not stealthed!
	return !m_allow;
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static int cellValueProc(PartitionCell* cell, void* userData)
{
	CellValueProcParms *parms = (CellValueProcParms*) userData;

	UnsignedInt val = 0;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i) {
		if (BitTest(parms->allowedPlayersMasks, parms->allPlayersMask[i])) {
			if (parms->valueType == VOT_CashValue) {
				val += cell->getCashValue(i);
			} else {
				val += cell->getThreatValue(i);
			}
		}
	}

	if ((val > parms->valueRequired && parms->greaterThan) || 
			(val < parms->valueRequired && !parms->greaterThan)) {
		return 1;
	}

	return 0;
}

// -----------------------------------------------------------------------------
void hLineAddLooker(Int x1, Int x2, Int y, void *playerIndexVoid)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	Int playerIndex = (Int)(intptr_t)(playerIndexVoid);

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;
		cell->addLooker(playerIndex);
	}
}

// -----------------------------------------------------------------------------
void hLineRemoveLooker(Int x1, Int x2, Int y, void *playerIndexVoid)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	Int playerIndex = (Int)(intptr_t)(playerIndexVoid);

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;
		cell->removeLooker(playerIndex);
	}
}

// -----------------------------------------------------------------------------
void hLineAddShrouder(Int x1, Int x2, Int y, void *playerIndexVoid)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	Int playerIndex = (Int)(intptr_t)(playerIndexVoid);

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;
		cell->addShrouder( playerIndex );
	}
}

// -----------------------------------------------------------------------------
void hLineRemoveShrouder(Int x1, Int x2, Int y, void *playerIndexVoid)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	Int playerIndex = (Int)(intptr_t)(playerIndexVoid);

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;
		cell->removeShrouder( playerIndex );
	}
}

// -----------------------------------------------------------------------------
void hLineAddThreat(Int x1, Int x2, Int y, void *threatValueParms)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	ThreatValueParms *parms = (ThreatValueParms*)threatValueParms;

	Real distance;
	Real mulVal = 1.0f;

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;

		distance = sqrt( sqr(x - parms->xCenter) + sqr(y - parms->yCenter) );
		mulVal = 1 - distance / parms->radius;
		if (mulVal < 0.0f) 
			mulVal = 0.0f;
		else if (mulVal > 1.0f)
			mulVal = 1.0f;

		cell->addThreatValue( parms->playerIndex, REAL_TO_UNSIGNEDINT(parms->threatOrValue * mulVal) );
	}
}

// -----------------------------------------------------------------------------
void hLineRemoveThreat(Int x1, Int x2, Int y, void *threatValueParms)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	ThreatValueParms *parms = (ThreatValueParms*)threatValueParms;

	Real distance;
	Real mulVal = 1.0f;

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;

		distance = sqrt( sqr(x - parms->xCenter) + sqr(y - parms->yCenter) );
		mulVal = 1 - distance / parms->radius;
		if (mulVal < 0.0f) 
			mulVal = 0.0f;
		else if (mulVal > 1.0f)
			mulVal = 1.0f;
		
		cell->removeThreatValue( parms->playerIndex, REAL_TO_UNSIGNEDINT(parms->threatOrValue * mulVal) );
	}
}

// -----------------------------------------------------------------------------
void hLineAddValue(Int x1, Int x2, Int y, void *threatValueParms)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	ThreatValueParms *parms = (ThreatValueParms*)threatValueParms;

	Real distance;
	Real mulVal = 1.0f;

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;

		distance = sqrt( sqr(x - parms->xCenter) + sqr(y - parms->yCenter) );
		mulVal = 1 - distance / parms->radius;
		if (mulVal < 0.0f) 
			mulVal = 0.0f;
		else if (mulVal > 1.0f)
			mulVal = 1.0f;
		
		cell->addCashValue( parms->playerIndex, REAL_TO_UNSIGNEDINT(parms->threatOrValue * mulVal) );
	}
}

// -----------------------------------------------------------------------------
void hLineRemoveValue(Int x1, Int x2, Int y, void *threatValueParms)
{
	if (y < 0 || y >= ThePartitionManager->m_cellCountY || x1 >= ThePartitionManager->m_cellCountX || x2 < 0)
		return;

	ThreatValueParms *parms = (ThreatValueParms*)threatValueParms;

	Real distance;
	Real mulVal = 1.0f;

	PartitionCell* cell = &ThePartitionManager->m_cells[y * ThePartitionManager->m_cellCountX + x1];	// yes, this could be invalid. we'll skip the bad ones.
	for (Int x = x1; x <= x2; ++x, ++cell)
	{
		if (x < 0 || x >= ThePartitionManager->m_cellCountX)
			continue;

		distance = sqrt( sqr(x - parms->xCenter) + sqr(y - parms->yCenter) );
		mulVal = 1 - distance / parms->radius;
		if (mulVal < 0.0f) 
			mulVal = 0.0f;
		else if (mulVal > 1.0f)
			mulVal = 1.0f;

		cell->removeCashValue( parms->playerIndex, REAL_TO_UNSIGNEDINT(parms->threatOrValue * mulVal) );
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SightingInfo::SightingInfo() 
{
	reset();
}

// ------------------------------------------------------------------------------------------------
/** Resetting sighting info */
// ------------------------------------------------------------------------------------------------
void SightingInfo::reset()
{
	m_where.zero();
	m_howFar = 0.0f;
	m_forWhom = 0;
	m_data = 0;
	m_revealedCells.clear();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool SightingInfo::isInvalid() const
{
	return m_howFar == 0.0f;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SightingInfo::crc( Xfer *xfer )
{

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info:
	* 1: Initial version
	* 2: m_revealedCells; a version 1 sighting was a whole circle and is undone as one */
// ------------------------------------------------------------------------------------------------
void SightingInfo::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// where
	xfer->xferCoord3D( &m_where );

	// how far
	xfer->xferReal( &m_howFar );

	// for whom
	xfer->xferUser( &m_forWhom, sizeof( PlayerMaskType ) );

	// how much
	xfer->xferUnsignedInt( &m_data );

	if( version >= 2 )
	{
		Int revealedCellCount = m_revealedCells.size();
		xfer->xferInt( &revealedCellCount );
		m_revealedCells.resize( revealedCellCount );
		if( revealedCellCount > 0 )
			xfer->xferUser( &m_revealedCells[0], revealedCellCount );
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SightingInfo::loadPostProcess()
{

}  // end loadPostProcess

// ------------------------------------------------------------------------------------------------
SightingInfo::~SightingInfo()
{

}  // end loadPostProcess

