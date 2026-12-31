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

// AIUpdate.cpp //
// Implementation of generic AI mechanisms
// Author: Michael S. Booth, 2001-2002
// Subsequently : John Ahlquist 2002 and a cast of thousands.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#define DEFINE_LOCOMOTORSET_NAMES					// for TheLocomotorSetNames[]
#define DEFINE_AUTOACQUIRE_NAMES

#include "Common/ActionManager.h"
#include "Common/GameState.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Prefetch.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/TunnelTracker.h"
#include "Common/Upgrade.h"
#include "Common/PerfTimer.h"
#include "Common/StackDump.h"	// g_LastErrorDump
#include "Common/UnitTimings.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "Lib/Trig.h"

#include <atomic>
#include <typeinfo>

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"  // useful for printing quick debug strings when we need to

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/CrowdModel.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProneUpdate.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/Weapon.h"
#include "Common/Radar.h"									// For TheRadar

#define SLEEPY_AI

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::AIUpdateModuleData()
{
	//m_locomotorTemplates	-- nothing to do
	for (int i = 0; i < MAX_TURRETS; i++)
		m_turretData[i] = NULL;
	m_autoAcquireEnemiesWhenIdle = 0;
	// EA's 2000 let an idle unit watch an enemy inside its reach for up to two game seconds, three on
	// the first check with its random half-rate offset (amovefield's STATUE stops, TODO 68); the idle
	// state sleeps no longer than this clock, so it alone sets the wait. Twice the idle scans for every
	// unit whose INI names no rate; they run as the frame's mood search jobs.
	m_moodAttackCheckRate.setRaw( 1000 );
#ifdef ALLOW_SURRENDER
	m_surrenderDuration.setRaw( 120000 );
#endif

  m_forbidPlayerCommands = FALSE;
	m_turretsLinked = FALSE;
}

//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::~AIUpdateModuleData()
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretData[i])
		{
			TurretAIData* td = const_cast<TurretAIData*>(m_turretData[i]);
			if (td)
				td->deleteInstance();
		}
	}
}

//-------------------------------------------------------------------------------------------------
const LocomotorTemplateVector* AIUpdateModuleData::findLocomotorTemplateVector(LocomotorSetType t) const
{
	if (m_locomotorTemplates.empty())
		return NULL;

  LocomotorTemplateMap::const_iterator it = m_locomotorTemplates.find(t);
  if (it == m_locomotorTemplates.end()) 
	{
		return NULL;
	}
	else
	{
		return &(*it).second;
	}
}

//
// -tracemove [id]: one line a frame for one unit.  A jam is an argument between the speed the unit
// wants, the ceiling its last collision put on it, the decaying bump limit and the frames it has
// spent blocked, and from outside the object none of those is visible - the run-level counters
// can say 40000 blocked frames and still not say which of them zeroed the tank.  The columns are
// in the order the code applies them, so the first one that goes to zero is the culprit.
//
// With no id the trace latches onto the first unit that gets blocked and follows it for the rest of
// the run: in a batch nobody knows an object id in advance, and the interesting unit is by
// definition one that is stuck.  Output only - nothing here is read back by any logic.
//
static ObjectID theTracedObjectID = INVALID_ID;

void AIUpdate_resetMoveTrace( void )
{
	theTracedObjectID = INVALID_ID;
}

static void AIUpdate_traceMove( const Object *obj, const Coord3D& framePos, Bool blocked, Int blockedFrames,
																Real desiredSpeed, Real maxSpeed, Real maxBlockedSpeed,
																Real bumpSpeedLimit, Bool waitingForPath, Bool hasPath,
																Bool stuck )
{
	const Int wanted = TheGlobalData ? TheGlobalData->m_traceMoveID : 0;
	if (wanted == 0)
		return;

	if (wanted > 0)
	{
		if (obj->getID() != (ObjectID)wanted)
			return;
	}
	else
	{
		// no id given: the first unit to get blocked is the one we follow from then on
		if (theTracedObjectID == INVALID_ID)
		{
			if (!blocked)
				return;
			theTracedObjectID = obj->getID();
		}
		else if (obj->getID() != theTracedObjectID)
		{
			return;
		}
	}

	/* The position is where the previous frame ended, physics included. Read after the locomotor, a
		 frame that began a slide onto the goal showed that slide on top of the physics step before it. */
	const Coord3D *pos = &framePos;
	const PhysicsBehavior *physics = obj->getPhysics();
	const Real actualSpeed = physics ? physics->getVelocityMagnitude() : 0.0f;
	// the last two columns, heading in degrees and the signed speed along the nose, say whether it
	// is pivoting, turning on the move or backing up
	DEBUG_LOG(("MOVETRACE %d,%d,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%.1f,%.3f\n",
		TheGameLogic->getFrame(), (Int)obj->getID(), pos->x, pos->y,
		actualSpeed, desiredSpeed, maxSpeed, maxBlockedSpeed, bumpSpeedLimit,
		blocked ? 1 : 0, blockedFrames, waitingForPath ? 1 : 0,
		hasPath ? 1 : 0, obj->getOrientation() * 180.0f / PI,
		physics ? physics->getForwardSpeed2D() : 0.0f));
	if (stuck)
	{
		DEBUG_LOG(("MOVETRACE %d,%d,stuck\n", TheGameLogic->getFrame(), (Int)obj->getID()));
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] = 
	{
		{ "Turret",											AIUpdateModuleData::parseTurret,	NULL, offsetof(AIUpdateModuleData, m_turretData[0]) },
		{ "AltTurret",									AIUpdateModuleData::parseTurret,	NULL, offsetof(AIUpdateModuleData, m_turretData[1]) },
		{ "AutoAcquireEnemiesWhenIdle", INI::parseBitString32, TheAutoAcquireEnemiesNames, offsetof(AIUpdateModuleData, m_autoAcquireEnemiesWhenIdle) },
		{ "MoodAttackCheckRate",				SPEED_FIELD( AIUpdateModuleData, m_moodAttackCheckRate ) },
#ifdef ALLOW_SURRENDER
		{ "SurrenderDuration",					SPEED_FIELD( AIUpdateModuleData, m_surrenderDuration ) },
#endif
    { "ForbidPlayerCommands",				INI::parseBool,										NULL, offsetof(AIUpdateModuleData, m_forbidPlayerCommands) },
    { "TurretsLinked",							INI::parseBool,										NULL, offsetof( AIUpdateModuleData, m_turretsLinked ) },
		{ 0, 0, 0, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseTurret(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	if (*(TurretAIData**)store)
	{
		DEBUG_CRASH(("Only one turret to a customer, for now"));
		throw INI_INVALID_DATA;
	}

	TurretAIData* td = newInstance(TurretAIData);
	ini->initFromINIMultiProc(td, td->buildFieldParse);
	*(TurretAIData**)store = td;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseLocomotorSet(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	ThingTemplate *tt = (ThingTemplate *)instance;
	AIUpdateModuleData *self = tt->friend_getAIModuleInfo();
	if (!self && ini->getLoadType() == INI_LOAD_MULTIFILE)
	{
		/* A patch file's Locomotor line (TalentsReforged.ini) on an object another mod's files built
			 without an AI module, or on the scratch template ThingFactory parses a patch of a missing
			 object into, has no set to change.  v4.1.0 report 4205 stopped at start on one; the line is
			 skipped like the rest of such a patch.  Our own patch files load this way too, so a Debug
			 build still stops on it: a Locomotor line ahead of a new unit's AIUpdateInterface is ours. */
		DEBUG_LOG(("[LINE: %d in '%s'] %s has no AI module, its Locomotor line is skipped\n",
			ini->getLineNum(), ini->getFilename().str(), tt->getName().str()));
		DEBUG_CRASH(("[LINE: %d in '%s'] %s names a locomotor before any AI module\n",
			ini->getLineNum(), ini->getFilename().str(), tt->getName().str()));
		return;
	}
	if (!self)
	{
		g_LastErrorDump.format("[LINE: %d in '%s'] %s names a locomotor before any AI module\n",
			ini->getLineNum(), ini->getFilename().str(), tt->getName().str());
		DEBUG_LOG(("%s", g_LastErrorDump.str()));
		throw INI_INVALID_DATA;
	}

	LocomotorSetType set = (LocomotorSetType)INI::scanIndexList(ini->getNextToken(), TheLocomotorSetNames);
	if (!self->m_locomotorTemplates[set].empty())
	{
		if (ini->getLoadType() == INI_LOAD_MULTIFILE)
		{
			/* TalentsReforged.ini adds SET_NORMAL_UPGRADED to objects retail leaves without one (the
				 Rocket Buggy, the Demolitions Bomb Truck, the Inferno Cannon).  Base files from a repack or
				 another mod that already give the object that set stopped v4.1.0 and v4.2.0 at start; the
				 line is skipped and the object keeps the set its own files gave it.  On EA's files the set
				 is empty here, so nothing changes there.  A Debug build still stops: one of our own patch
				 lines naming a set twice (an ObjectReskin sharing its source's AI data) is ours to fix. */
			DEBUG_LOG(("[LINE: %d in '%s'] %s already has locomotor set %s; the line is skipped\n",
				ini->getLineNum(), ini->getFilename().str(), tt->getName().str(), TheLocomotorSetNames[set]));
			DEBUG_CRASH(("[LINE: %d in '%s'] %s states locomotor set %s twice\n",
				ini->getLineNum(), ini->getFilename().str(), tt->getName().str(), TheLocomotorSetNames[set]));
			return;
		}
		if (ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES)
		{
			g_LastErrorDump.format("[LINE: %d in '%s'] %s states locomotor set %s twice\n",
				ini->getLineNum(), ini->getFilename().str(), tt->getName().str(), TheLocomotorSetNames[set]);
			DEBUG_LOG(("%s", g_LastErrorDump.str()));
			throw INI_INVALID_DATA;
		}
	}

	self->m_locomotorTemplates[set].clear();
	for (const char* locoName = ini->getNextToken(); locoName; locoName = ini->getNextTokenOrNull())
	{
		if (!*locoName || !strcasecmp(locoName, "None"))
			continue;

		NameKeyType locoKey = NAMEKEY(locoName);
		const LocomotorTemplate* lt = TheLocomotorStore->findLocomotorTemplate(locoKey);
		if (!lt && ini->getLoadType() == INI_LOAD_MULTIFILE)
		{
			// a patch INI loaded over a mod can name a locomotor the mod renamed or removed
			DEBUG_LOG(("[LINE: %d in '%s'] locomotor '%s' does not exist; the reference is skipped.\n", ini->getLineNum(), ini->getFilename().str(), locoName));
			continue;
		}
		if (!lt)
		{
			// as retail, a stop; the crash report names the locomotor, which the INI error line does not
			g_LastErrorDump.format("[LINE: %d in '%s'] %s names locomotor '%s', which no Locomotor block defines\n",
				ini->getLineNum(), ini->getFilename().str(), tt->getName().str(), locoName);
			DEBUG_LOG(("%s", g_LastErrorDump.str()));
			throw INI_INVALID_DATA;
		}
		self->m_locomotorTemplates[set].push_back(lt);
	}
}

//-------------------------------------------------------------------------------------------------
// subclasses may want to override this, to use a subclass of AIStateMachine.
AIStateMachine* AIUpdateInterface::makeStateMachine()
{
	return newInstance(AIStateMachine)( getObject(), "AIUpdateInterfaceMachine");
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
AIUpdateInterface::AIUpdateInterface( Thing *thing, const ModuleData* moduleData ) : 
	UpdateModule( thing, moduleData )
{
	int i;

	m_priorWaypointID = 0xfacade;
	m_currentWaypointID	= 0xfacade;
	m_stateMachine = NULL;
	m_nextEnemyScanTime = 0;
	m_currentVictimID = INVALID_ID;
	m_withdrawTargetID = INVALID_ID;
	m_withdrawFrame = 0;
	m_desiredSpeed = FAST_AS_POSSIBLE;
	m_lastCommandSource = CMD_FROM_AI;
	m_guardMode = GUARDMODE_NORMAL;
	m_guardRadius = 0.0f;
	m_aggressiveStance = FALSE;
	m_guardTargetType[0] = m_guardTargetType[1] = GUARDTARGET_NONE;
	m_locationToGuard.zero();
	m_objectToGuard = INVALID_ID;
	m_areaToGuard = NULL;
	m_attackInfo = NULL;
	m_waypointCount = 0;
	m_waypointIndex = 0;
	m_completedWaypoint = NULL;
	m_path = NULL;
	m_requestedVictimID = INVALID_ID;
	m_requestedDestination.zero();
	m_requestedDestination2.zero();
	m_pathTimestamp = 0;
	m_ignoreObstacleID = INVALID_ID;
	m_pathExtraDistance = 0;
	m_pathfindGoalCell.x = m_pathfindGoalCell.y = -1;
	m_pathfindCurCell.x = m_pathfindCurCell.y = -1;
	m_blockedFrames = 0;
	m_curMaxBlockedSpeed = 0;
	m_laneFraction = 0.5f;
	m_laneFractionValid = FALSE;
	m_laneHoldFrame = 0;
	m_pendingLane = 0.5f;
	m_hasPendingLane = FALSE;
	m_corridor = NULL;
	m_crowdLat = 0.0f;
	m_pendingCrowdLat = 0.0f;
	m_hasPendingCrowdLat = FALSE;
	m_crowdLaneIdx = 0;
	m_crowdLaneOf = 0;
	m_crowdLaneSpace = 0.0f;
	m_crowdFit = 0;
	m_crowdLatValid = FALSE;
	m_crowdHoldFrame = 0;
	m_crowdSample = 0;
	m_crowdQueued = 0;
	m_crowdSide = 1;
	m_crowdSepSmooth = 0.0f;
	m_crowdCap = 0.0f;
	m_crowdCapValid = FALSE;
	m_crowdAim = 0.0f;
	m_crowdAimValid = FALSE;
	m_crowdScan.valid = FALSE;
	m_crowdScanFrame = FOREVER;
	m_noProgress = 0;
	m_headOnFrames = 0;
	m_heldFrames = 0;
	m_headOnSeen = FALSE;
	m_sideStep.x = m_sideStep.y = 0.0f;
	m_sideStepSeen = FALSE;
	m_lastProgressPos.zero();
	m_lastProgressAngle = 0.0f;
	m_lastProgressTurn = 0.0f;
	m_ditherFrom.zero();
	m_ditherFrame = 0;
	m_ditherTravel = 0.0f;
	m_rescueStage = 0;
	m_rescueTo.zero();
	m_rescueUntil = 0;
	m_rescueCool = 0;
	m_repathAsked = FALSE;
	m_heldDrive.frame = FOREVER;
	m_addsToCongestion = FALSE;
	m_bumpSpeedLimit = FAST_AS_POSSIBLE;
	m_ignoreCollisionsUntil = 0;
	m_queueForPathFrame = 0;
	m_finalPosition.zero();
	m_repulsor1 = INVALID_ID;
	m_repulsor2 = INVALID_ID;
	m_nextGoalPathIndex = -1;
	m_moveOutOfWay1 = INVALID_ID;
	m_moveOutOfWay2 = INVALID_ID;
	m_exitProductionRallyPoint.zero();
	m_hasExitProductionRallyPoint = FALSE;
	m_exitProductionRallyTarget = INVALID_ID;
	m_exitProductionRallyEntered = FALSE;
	m_salvageReturnPosition.zero();
	m_hasSalvageReturnPosition = FALSE;
	m_leashPost.zero();
	m_hasLeashPost = FALSE;
	m_tunnelTripGoal.zero();
	m_hasTunnelTrip = FALSE;
	m_tunnelTripEnd = TUNNEL_TRIP_MOVE;
	m_tunnelTripTarget = INVALID_ID;
	m_tunnelTripEntrance = INVALID_ID;
	m_isSeekingGarrison = FALSE;
	m_garrisonSearchCenter.zero();
	m_locomotorSet.clear();
	m_curLocomotor = NULL;
	m_curLocomotorSet = LOCOMOTORSET_INVALID;
	m_locomotorGoalType = NONE;
	m_locomotorGoalData.zero();
	for (i = 0; i < MAX_TURRETS; i++)
		m_turretAI[i] = NULL;
	m_turretSyncFlag = TURRET_INVALID;
	m_attitude = AI_NORMAL;
	m_nextMoodCheckTime = 0;
	m_moodBatchFrame = 0xFFFFFFFF;
	m_moodBatchIndex = -1;
#ifdef ALLOW_DEMORALIZE
	m_demoralizedFramesLeft = 0;
#endif
#ifdef ALLOW_SURRENDER
	m_surrenderedFramesLeft = 0;
	m_surrenderedPlayerIndex = -1;
#endif
	m_crateCreated = INVALID_ID;
	m_tmpInt = 0;
	m_doFinalPosition = FALSE;
	m_waitingForPath = FALSE;
	m_isAttackPath = FALSE;
	m_isFinalGoal = FALSE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_movementComplete = FALSE;
	m_isMoving = FALSE;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	m_upgradedLocomotors = FALSE;
	m_canPathThroughUnits = FALSE;
	m_randomlyOffsetMoodCheck = FALSE;
	m_isAiDead = FALSE;
	m_isRecruitable = TRUE; // Things default to being recruitable.
	m_executingWaypointQueue = FALSE;
	// Never initialised at all before: a human player's unit read whatever was in the heap to
	// decide whether it chases something it auto-acquired, so the same order gave two answers on
	// two machines. FALSE is the rule the approach state is written around; a deploy-and-attack
	// state or an attack move turns it on for as long as it lasts.
	m_allowedToChase = FALSE;
	m_retryPath = FALSE;
	m_pathfindFoundNothing = FALSE;
	m_isInUpdate = FALSE;
	m_fixLocoInPostProcess = FALSE;

	// ---------------------------------------------

	for (i = 0; i < MAX_TURRETS; i++)
	{
		if (getAIUpdateModuleData()->m_turretData[i])
		{
			m_turretAI[i] = newInstance(TurretAI)(getObject(), getAIUpdateModuleData()->m_turretData[i], (WhichTurretType)i);
		}
	}

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);

#ifdef SLEEPY_AI
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

#ifdef ALLOW_SURRENDER
//=============================================================================
// Object::setSurrendered, and related methods ================================
//=============================================================================
void AIUpdateInterface::setSurrendered( const Object *objWeSurrenderedTo, Bool surrendered )
{
	if (surrendered)
	{
		Bool wasSurrendered = isSurrendered();

		const AIUpdateModuleData* d = getAIUpdateModuleData();

		if (m_surrenderedFramesLeft < d->m_surrenderDuration)
			m_surrenderedFramesLeft = d->m_surrenderDuration;
		
		const Player* playerWeSurrenderedTo = objWeSurrenderedTo ? objWeSurrenderedTo->getControllingPlayer() : NULL;
		m_surrenderedPlayerIndex = playerWeSurrenderedTo ? playerWeSurrenderedTo->getPlayerIndex() : -1;

		if (!wasSurrendered)
		{
			//aiIdle(CMD_FROM_AI);
			// srj sez: calling aiIdle() won't work, since we are probably "effectivelyDead"...
			// meaning we won't respong to aiDoCommand! so go straight to the metal here:
			getStateMachine()->clear();
			getStateMachine()->setState( AI_IDLE );
			setLastCommandSource(CMD_FROM_AI);

			// Play our sound surrendered
			AudioEventRTS surrenderSound = *getObject()->getTemplate()->getVoiceSurrender();
			surrenderSound.setObjectID(getObject()->getID());
			TheAudio->addAudioEvent(&surrenderSound);		
		}
	}
	else
	{
		// GS During the act of surrendering, we dipped to 0 and then were manually set to have hit points.  
		// That made us alive but marked as Dead.  Gotta undo that.

		getObject()->setEffectivelyDead( FALSE );

		m_surrenderedFramesLeft = 0;
		m_surrenderedPlayerIndex = -1;
	}

}
#endif

//=============================================================================
void AIUpdateInterface::setGoalPositionClipped(const Coord3D* in, CommandSourceType cmdSource)
{
	if (in)
	{
		Coord3D tmp  = *in;
		if (cmdSource == CMD_FROM_PLAYER)
		{
			Real fudge = TheGlobalData->m_partitionCellSize * 0.5f;
			if (getObject()->isKindOf(KINDOF_AIRCRAFT) && getObject()->isSignificantlyAboveTerrain() && m_curLocomotor != NULL)
			{
				// aircraft must stay further away from the map edges, to prevent getting "lost"
				fudge = max(fudge, m_curLocomotor->getPreferredHeight());
			}
			Region3D mapRegion;
			TheTerrainLogic->getExtent( &mapRegion );
			if (tmp.x < mapRegion.lo.x + fudge)
			{
				tmp.x = mapRegion.lo.x + fudge;
			}
			if (tmp.x > mapRegion.hi.x - fudge)
			{
				tmp.x = mapRegion.hi.x - fudge;
			}
			if (tmp.y < mapRegion.lo.y + fudge)
			{
				tmp.y = mapRegion.lo.y + fudge;
			}
			if (tmp.y > mapRegion.hi.y - fudge)
			{
				tmp.y = mapRegion.hi.y - fudge;
			}
		}
		getStateMachine()->setGoalPosition(&tmp);
	}
	else
	{
		getStateMachine()->setGoalPosition(NULL);
	}
}

/* Called by the pathfinder when it processes the pathfind queue.  Basically, it's our turn
to call use the PathfindServicesInterface to do a pathfind operation.  This shouldn't be called
(and in fact is very hard to do because PathfindServicesInterace is private to the pathfinder)
except by the pathfinder during pathfind queue processing.  jba */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::doPathfind( PathfindServicesInterface *pathfinder )
{
	if (!m_waitingForPath) {
		return;
	}
	//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() for object %d\n", getObject()->getID()));
	m_waitingForPath = FALSE;
	if (m_isSafePath) {
		destroyPath();
		Coord3D pos1, pos2;
		pos1.set(-1000,-1000,0);
		Object *repulsor = TheGameLogic->findObjectByID(m_repulsor1);
		if (repulsor) {
			pos1 = *repulsor->getPosition();
		}
		pos2 = pos1;
		repulsor = TheGameLogic->findObjectByID(m_repulsor2);
		if (repulsor) {
			pos2 = *repulsor->getPosition();
		}
		m_path = pathfinder->findSafePath(getObject(), m_locomotorSet, 
			getObject()->getPosition(), 
			&pos1, 	&pos2, 
			getObject()->getVisionRange() + TheAI->getAiData()->m_repulsedDistance);
		m_pathfindFoundNothing = (m_path == NULL);
		return;
	}
	if (m_isApproachPath & !isDoingGroundMovement()) {
		m_isApproachPath = false;
	}
	if (m_isApproachPath) {
		destroyPath();
		m_path = pathfinder->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(), 
			&m_requestedDestination, m_isBlockedAndStuck, 0.2f, FALSE );
		m_pathfindFoundNothing = (m_path == NULL);
		if (isDoingGroundMovement() && getPath()) {
			TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
				getPath()->getLastNode()->getLayer());
		}
		return;
	}
	if (m_isAttackPath) {
		Object *victim = NULL;
		if (m_requestedVictimID != INVALID_ID) { 
			victim = TheGameLogic->findObjectByID(m_requestedVictimID);
		}
		if (computeAttackPath(pathfinder, victim, &m_requestedDestination))	{
			// in range already comes back with no path, and the approach state still ends on that
			m_pathfindFoundNothing = (m_path == NULL);
			if (getPath()) {
				TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
					getPath()->getLastNode()->getLayer());
			}
			//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = TRUE after computeAttackPath\n"));
			m_isAttackPath = TRUE;
			return;
		}
		/* A contact weapon's search (computeAttackPath plain-paths to the victim) that ran out of the
			 queue's cells for this frame comes back FALSE with the search held.  Falling through asked
			 for a plain path to an adjusted spot instead and threw the held search away; stay an attack
			 path and let the queue resume it next frame. */
		if (m_waitingForPath)
			return;
		//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = FALSE after computeAttackPath()\n"));
		m_isAttackPath = FALSE;
		if (victim) {
			m_requestedDestination = *victim->getPosition();
			/* find a pathable destination near the victim.*/
			TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &m_requestedDestination);
			ignoreObstacle(victim); 
		}
	} 
	computePath(pathfinder, &m_requestedDestination);
	if (m_isFinalGoal && isDoingGroundMovement() && getPath()) {
		TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
			getPath()->getLastNode()->getLayer());
	}
	if (m_queueForPathFrame > TheGameLogic->getFrame()) {
		m_waitingForPath = TRUE;
	}
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	if (!m_waitingForPath)
	{
		wakeUpNow();
	}
#endif
}

/* Requests a path to be found.  Note that if it is possible to do it without having to use the 
pathfinder (air units just move point to point) it generates the path immediately.  Otherwise the path
will be processed when we get to the front of the pathfind queue. jba */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestPath( Coord3D *destination, Bool isFinalGoal )
{

	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}

	//DEBUG_LOG(("Request Frame %d, obj %s %x\n", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), getObject()));
	m_requestedDestination = *destination;
	m_isFinalGoal = isFinalGoal;
	CRCDEBUG_LOG(("AIUpdateInterface::requestPath() - m_isAttackPath = FALSE for object %d\n", getObject()->getID()));
	m_isAttackPath = FALSE;	
	m_requestedVictimID = INVALID_ID;	
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	if (canComputeQuickPath()) {
		computeQuickPath(destination);
		return;
	}
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-ConvertRetailFrames(3)) {
		/* Requesting path very quickly.  Can cause a spin. The spin needs a gap between two
			 paths, not the one or two seconds EA waited here, which left a unit that had just been
			 given a second order standing still or walking the old path until the timer ran out. So
			 the request waits out the rest of the tenth of a second and no longer. */
		setQueueForPathTime(repathDebounceFrames());
		// See if it has been too soon.
		// jba intense debug
		//DEBUG_LOG(("Info - RePathing very quickly %d, %d.\n", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck) {
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_GAME_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
		return;
	}
	/* One of the Apocalypse dead going where the director sent it walks down the director's flow
		 field: the route costs a walk of its cells, so it is answered now rather than from the back
		 of the queue, and set up as computePath sets up a path the search found. */
	if (TheApocalypseDirector->isActive() && !m_isBlockedAndStuck) {
		Path *fieldPath = TheApocalypseDirector->fieldPath(getObject(), getObject()->getPosition(), destination);
		if (fieldPath) {
			m_waitingForPath = FALSE;
			m_retryPath = false;
			m_pathfindFoundNothing = FALSE;
			destroyPath();
			m_path = fieldPath;
			setLocomotorGoalPositionOnPath();
			if (!getObject()->isKindOf(KINDOF_NO_COLLIDE))
				TheAI->pathfinder()->moveAllies(getObject(), fieldPath);
			m_pathTimestamp = TheGameLogic->getFrame();
			m_blockedFrames = 0;
			m_isBlockedAndStuck = FALSE;
			if (m_isFinalGoal && isDoingGroundMovement())
				TheAI->pathfinder()->updateGoal(getObject(), m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer());
#ifdef SLEEPY_AI
			wakeUpNow();		// as doPathfind does once a path is in
#endif
			return;
		}
	}
	queueForPathOrRetry();

}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestAttackPath( ObjectID victimID, const Coord3D* victimPos ) 
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	CRCDEBUG_LOG(("AIUpdateInterface::requestAttackPath() - m_isAttackPath = TRUE for object %d\n", getObject()->getID()));
	m_requestedDestination = *victimPos;
	m_requestedVictimID = victimID;	
	m_isAttackPath = TRUE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-ConvertRetailFrames(3)) {
		/* Requesting path very quickly.  Can cause a spin. */
		setQueueForPathTime(repathDebounceFrames());
		setLocomotorGoalNone();
		return;
	}
	queueForPathOrRetry();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestApproachPath( Coord3D *destination )
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	m_requestedDestination = *destination;
	m_isFinalGoal = TRUE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestApproachPath() - m_isAttackPath = FALSE for object %d\n", getObject()->getID()));
	m_isAttackPath = FALSE;	
	m_requestedVictimID = INVALID_ID;	
	m_isApproachPath = TRUE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-ConvertRetailFrames(3)) {
		/* Requesting path very quickly.  Can cause a spin. */
		setQueueForPathTime(repathDebounceFrames());
		return;
	}
	queueForPathOrRetry();
}

//-------------------------------------------------------------------------------------------------
// Requests a safe path away from the repulsor.
void AIUpdateInterface::requestSafePath( ObjectID repulsor ) 
{
	if (repulsor != m_repulsor1) {
		m_repulsor2 = m_repulsor1; // save the prior repulsor.
	}
	m_repulsor1 = repulsor;	
	m_isFinalGoal = FALSE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestSafePath() - m_isAttackPath = FALSE for object %d\n", getObject()->getID()));
	m_isAttackPath = FALSE;	
	m_requestedVictimID = INVALID_ID;	
	m_isApproachPath = FALSE;
	m_isSafePath = TRUE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-ConvertRetailFrames(3)) {
		/* Requesting path very quickly.  Can cause a spin. */
		setQueueForPathTime(repathDebounceFrames());
		return;
	}
	queueForPathOrRetry();
}

enum {WAYPOINT_PATH_LIMIT=1024};
//-------------------------------------------------------------------------------------------------
// 
void AIUpdateInterface::setPathFromWaypoint(const Waypoint *way, const Coord2D *offset) 
{
	destroyPath();
	m_path = newInstance(Path);
	Coord3D pos = *getObject()->getPosition();
	m_path->prependNode( &pos, LAYER_GROUND );
	m_path->markOptimized();
	int count = 0;
	while (way) {
		Coord3D wayPos = *way->getLocation();
		wayPos.x += offset->x;
		wayPos.y += offset->y;
		if (way->getLink(0) == NULL) {
			TheAI->pathfinder()->snapPosition(getObject(), &wayPos);
		}
		m_path->appendNode( &wayPos, LAYER_GROUND );
		way = way->getLink(0);
		count++;
		if (count>WAYPOINT_PATH_LIMIT) break;
	}
	m_waitingForPath = FALSE;	 
	TheAI->pathfinder()->setDebugPath(m_path);
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	wakeUpNow();
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::onObjectCreated()
{
	// create the behavior state machine.
	// can't do this in the ctor because makeStateMachine is a protected virtual func,
	// and overrides to virtual funcs don't exist in our ctor. (look it up.)
	if (m_stateMachine == NULL)
	{
		m_stateMachine = makeStateMachine();
		m_stateMachine->initDefaultState();
	}
}

//-------------------------------------------------------------------------------------------------
AIUpdateInterface::~AIUpdateInterface( void )
{
	m_locomotorSet.clear();
	m_curLocomotor = NULL;

	if( m_stateMachine ) {
		m_stateMachine->halt();
		m_stateMachine->deleteInstance();
	}

	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretAI[i])
			m_turretAI[i]->deleteInstance();
		m_turretAI[i] = NULL;
	}
	m_stateMachine = NULL;

	// destroy the current path. (destroyPath is NULL savvy)
	destroyPath();

}

//=============================================================================
void AIUpdateInterface::setTurretTargetObject(WhichTurretType tur, Object* o, Bool forceAttacking)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetObject(o, forceAttacking);
	}
}

//=============================================================================
Object* AIUpdateInterface::getTurretTargetObject( WhichTurretType tur, Bool clearDeadTargets )
{
	if( m_turretAI[ tur ] )
	{
		Object *obj;
		Coord3D pos;
		if( m_turretAI[ tur ]->friend_getTurretTarget( obj, pos, clearDeadTargets ) == TARGET_OBJECT )
		{
			return obj;
		}
	}
	return NULL;
}

//=============================================================================
void AIUpdateInterface::setTurretTargetPosition(WhichTurretType tur, const Coord3D* pos)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetPosition(pos);
	}
}

//=============================================================================
void AIUpdateInterface::setTurretEnabled(WhichTurretType tur, Bool enabled)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretEnabled( enabled );
	}
}

//=============================================================================
void AIUpdateInterface::recenterTurret(WhichTurretType tur)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->recenterTurret();
	}
}

//=============================================================================
void AIUpdateInterface::stopTurretsTurning()
{
	for (Int i = 0; i < MAX_TURRETS; ++i)
	{
		if (m_turretAI[i])
		{
			m_turretAI[i]->stopTurning();
		}
	}
}

//=============================================================================
Bool AIUpdateInterface::isTurretEnabled( WhichTurretType tur ) const
{
	if( m_turretAI[ tur ] )
	{
		return m_turretAI[ tur ]->isTurretEnabled();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isTurretInNaturalPosition(WhichTurretType tur) const
{
	if (m_turretAI[tur])
	{
		return m_turretAI[tur]->isTurretInNaturalPosition();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isWeaponSlotOnTurretAndAimingAtTarget(WeaponSlotType wslot, const Object* victim) const
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			return m_turretAI[i]->isTryingToAimAtTarget(victim);
		}
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::getTurretRotAndPitch(WhichTurretType tur, Real* turretAngle, Real* turretPitch) const
{
	if (m_turretAI[tur])
	{
		if (turretAngle)
			*turretAngle = m_turretAI[tur]->getTurretAngle();
		if (turretPitch)
			*turretPitch = m_turretAI[tur]->getTurretPitch();
		return TRUE;
	}
	return FALSE;
}

//=============================================================================
Real AIUpdateInterface::getTurretTurnRate(WhichTurretType tur) const
{
	return (tur != TURRET_INVALID && m_turretAI[tur] != NULL) ?
					m_turretAI[tur]->getTurnRate() :
					0.0f;
}

//=============================================================================
/**
	Which turret the current attack aims with, and whether that leaves the nose to do it. A gun with no
	turret, or on one that cannot turn, aims with the nose; but while its clip reloads it cannot fire,
	so a turret that turns does the aiming instead and the nose is free. That is the Comanche between
	missile volleys, its pod reloading for fifteen seconds while the chin gun keeps firing.
*/
WhichTurretType AIUpdateInterface::getAimingTurret(Bool *noseAims) const
{
	WhichTurretType tur = getWhichTurretForCurWeapon();
	if (getTurretTurnRate(tur) != 0.0f)
	{
		*noseAims = FALSE;
		return tur;
	}

	// the turret is found first: Weapon::getStatus refreshes the weapon's saved status, so it is asked
	// only of a unit that has somewhere else to aim from
	for (Int i = 0; i < MAX_TURRETS; ++i)
	{
		if (getTurretTurnRate((WhichTurretType)i) != 0.0f)
		{
			const Weapon *weapon = getObject()->getCurrentWeapon();
			if (weapon && weapon->getStatus() == RELOADING_CLIP)
			{
				*noseAims = FALSE;
				return (WhichTurretType)i;
			}
			break;
		}
	}

	*noseAims = TRUE;
	return tur;
}

//=============================================================================
/// how far the body has to turn to bring a target at relAngle into turret tur's arc (TurretAI::getArcShortfall)
Real AIUpdateInterface::getTurretArcShortfall(WhichTurretType tur, Real relAngle) const
{
	return (tur != TURRET_INVALID && m_turretAI[tur] != NULL) ?
					m_turretAI[tur]->getArcShortfall(relAngle) :
					0.0f;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForCurWeapon() const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] && m_turretAI[i]->isOwnersCurWeaponOnTurret())
			return (WhichTurretType)i;

	return TURRET_INVALID;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForWeaponSlot(WeaponSlotType wslot, Real* turretAngle, Real* turretPitch) const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			if (turretAngle)
				*turretAngle = m_turretAI[i]->getTurretAngle();
			if (turretPitch)
				*turretPitch = m_turretAI[i]->getTurretPitch();

			return (WhichTurretType)i;
		}
	}
	return TURRET_INVALID;
}

//=============================================================================
Real AIUpdateInterface::getCurLocomotorSpeed() const
{
	if (m_curLocomotor != NULL)
		return m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());

	DEBUG_LOG(("no current locomotor!"));
	return 0.0f;
}

//=============================================================================
void AIUpdateInterface::setLocomotorUpgrade(Bool set)
{
	m_upgradedLocomotors = set;
	if (m_curLocomotorSet == LOCOMOTORSET_NORMAL || m_curLocomotorSet == LOCOMOTORSET_NORMAL_UPGRADED)
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
}

//=============================================================================
Bool AIUpdateInterface::chooseLocomotorSet(LocomotorSetType wst)
{
	DEBUG_ASSERTCRASH(wst != LOCOMOTORSET_NORMAL_UPGRADED, ("never pass LOCOMOTORSET_NORMAL_UPGRADED here"));
	if (wst == LOCOMOTORSET_NORMAL && m_upgradedLocomotors)
		wst = LOCOMOTORSET_NORMAL_UPGRADED;

	if (wst == m_curLocomotorSet)
		return TRUE;

	if (chooseLocomotorSetExplicit(wst))
	{
		chooseGoodLocomotorFromCurrentSet();
		return TRUE;
	}

	return FALSE;
}

//=============================================================================
// this should only be called by load/save, or by chooseLocomotorSet.
// it does no sanity checking; it just jams it in.
Bool AIUpdateInterface::chooseLocomotorSetExplicit(LocomotorSetType wst)
{
	const LocomotorTemplateVector* set = getAIUpdateModuleData()->findLocomotorTemplateVector(wst);
	if (set)
	{
		// A dying aircraft keeps the locomotor it has. JetSlowDeathBehavior grounds a wreck by taking the
		// lift and the turn rate off the current Locomotor instance, and a rebuild from the templates
		// (the jet's attack or return set timing out, say) hands the wreck full lift back and it flies
		// on. LOCOMOTORSET_INVALID is a set not built yet, which loadPostProcess still has to build.
		const Object* obj = getObject();
		if (m_curLocomotorSet != LOCOMOTORSET_INVALID && obj->isEffectivelyDead() && obj->isKindOf(KINDOF_AIRCRAFT))
			return FALSE;

		m_locomotorSet.clear();
		m_curLocomotor = NULL;
		for (Int i = 0; i < set->size(); ++i)
		{
			const LocomotorTemplate* lt = set->at(i);
			if (lt)
				m_locomotorSet.addLocomotor(lt);
		}
		refreshOwnerSpeed();
		m_curLocomotorSet = wst;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::refreshOwnerSpeed( void )
{
	const Object *obj = getObject();
	const Player *owner = obj->getControllingPlayer();
	m_locomotorSet.setOwnerSpeedFactor( owner && obj->takesUnitBonuses() ? owner->getAIStatFactor( AISTAT_MOVE_SPEED ) : 1.0f );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::chooseGoodLocomotorFromCurrentSet( void )
{
	Locomotor* prevLoco = m_curLocomotor;

	Locomotor* newLoco = TheAI->pathfinder()->chooseBestLocomotorForPosition(getObject()->getLayer(), &m_locomotorSet, getObject()->getPosition());

	if (newLoco == NULL)
	{
		if (prevLoco != NULL)
		{
		/* due to physics, we might slight into a cell for which we have no loco
			(eg, cliff) and get stuck. this is bad. as a solution, we do this.
			this may look a little funny, but as a practical matter, it works well, 
			since the pathfinder will prevent us from doing any significant "wrong" terrain. */
			newLoco = prevLoco;
		}
		else
		{
			/* this can happen for a newly-created object, which might come into being in 
				the middle of an obstacle. for now, we just fake it and choose a ground locomotor. */
			newLoco = m_locomotorSet.findLocomotor(LOCOMOTORSURFACE_GROUND);
		}
	}

	m_curLocomotor = newLoco;

	if (prevLoco != m_curLocomotor)
	{
		// make sure the group's speed will be recalculated
		if (getGroup())
			getGroup()->recomputeGroupSpeed();

		// turn off precision-z-pos anytime the loco changes, just in case,
		// since it should only be enabled in very special cases
		m_curLocomotor->setUsePreciseZPos(FALSE);
		// ditto for no-slow-down.
		m_curLocomotor->setNoSlowDownAsApproachingDest(FALSE);
		// ditto for ultra-accuracy.
		m_curLocomotor->setUltraAccurate(FALSE);
	}
}

//----------------------------------------------------------------------------------------------------------
Object* AIUpdateInterface::checkForCrateToPickup()
{
	if (m_crateCreated != INVALID_ID) 
	{
		Object* crate = TheGameLogic->findObjectByID(m_crateCreated);
		m_crateCreated = INVALID_ID; // we have processed it, so clear it.
		// The crate the victim dropped is the killer's to take only while it lies within sight: the
		// notice waits until the killer's machine next looks, which for a unit busy with something
		// else can be long after, and an artillery piece that killed at range would otherwise drive
		// out across the front for it.  Never under the 150 that salvageCrateTick (GameLogic.cpp)
		// calls a busy computer unit from, or a short-sighted rebel would drop the notice it was given.
		const Real reach = max( getObject()->getVisionRange(), 150.0f );
		if (crate && ThePartitionManager->getDistanceSquared( getObject(), crate, FROM_CENTER_2D ) > reach * reach)
			crate = NULL;
		if (crate)
		{
			for (BehaviorModule** m = crate->getBehaviorModules(); *m; ++m)
			{
				CollideModuleInterface* collide = (*m)->getCollide();
				if (!collide)
					continue;

				if( collide->wouldLikeToCollideWith(getObject()))
				{
					return crate;
				}
			}
		}
	}
	return NULL;
}

#ifdef ALLOW_SURRENDER
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::doSurrenderUpdateStuff()
{
	RELEASE_CRASH(("Read the comment in doSurrenderUpdateStuff"));

	/*
		If you ever re-enable this code, you must convert it to be 
		properly sleepy. It is crucial that we avoid requiring a call
		to AIUpdate every frame just to support this. (srj)
	*/

	UnsignedInt prevSurrenderedFrames = m_surrenderedFramesLeft;

	if (m_surrenderedFramesLeft > 0)
		--m_surrenderedFramesLeft;

	if (m_surrenderedFramesLeft > 0)
		getObject()->setModelConditionState( MODELCONDITION_SURRENDER );
	else
		getObject()->clearModelConditionState( MODELCONDITION_SURRENDER );

	//
	// when we leave a surrendered state we give ourselves an idle command ... why you ask? Well
	// during the surrender sequence we might have started moving towards a POW truck come
	// to pick us up, but now we should stop and be all normal again
	//
	if( prevSurrenderedFrames > 0 && m_surrenderedFramesLeft == 0 )
	{
		m_surrenderedPlayerIndex = -1;
		aiIdle( CMD_FROM_AI );
	}
}
#endif

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setQueueForPathTime(Int frames)
{
#ifdef SLEEPY_AI
	if (frames >= UPDATE_SLEEP_NONE && getWakeFrame() > UPDATE_SLEEP(frames))
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP(frames));
		}
	}
#endif
	m_queueForPathFrame = frames ? (TheGameLogic->getFrame() + frames) : 0;
}

//-------------------------------------------------------------------------------------------------
/* A full pathfind queue refuses the request, and every caller used to carry on waiting for a path
	 nobody was going to find: the unit stood there for the rest of the match. Refused, it asks
	 again half a second later through the same timer a too-quick repath uses. */
void AIUpdateInterface::queueForPathOrRetry()
{
	if (!TheAI->pathfinder()->queueForPath(getObject()->getID()))
		setQueueForPathTime(LOGICFRAMES_PER_GAME_SECOND / 2);
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::wakeUpNow()
{
#ifdef SLEEPY_AI
	if (getWakeFrame() > UPDATE_SLEEP_NONE)
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		}
	}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::friend_notifyStateMachineChanged()
{
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
static Bool hasFightingWeapon( const Object *obj )
{
	for (Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)slot );
		if (weapon == NULL)
			continue;
		const DamageType damageType = weapon->getDamageType();
		if (damageType != DAMAGE_DISARM && damageType != DAMAGE_HAZARD_CLEANUP)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::prepareUpdate()
{
	if (m_path)
	{
		m_path->sampleFlowFieldAhead(getObject());
		if (m_locomotorGoalType == POSITION_ON_PATH && isDoingGroundMovement())
			m_path->findPointOnRouteAhead(getObject(), m_locomotorSet);
	}
	scanCrowdAhead();
	searchMoodAhead();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::prefetchUpdate(Int step) const
{
	const Int STATE_BYTES = 192;	// of a move or attack-move state, the ones a crowd is in

	if (hasRunAhead())
		return;
	UpdateModule::prefetchUpdate(step);
	if (step == 0)
	{
		prefetchSpan(this, &m_desiredSpeed);
		prefetchSpan(&m_path, &m_crowdLat);
		prefetchSpan(&m_noProgress, &m_ditherFrom);
		prefetchSpan(&m_locomotorSet, &m_nextMoodCheckTime);
	}
	else if (step == 1)
	{
		getObject()->prefetchHotParts();
		prefetchSpan(m_stateMachine, &m_stateMachine->getGoalPosition()->z);
		if (m_path)
			prefetchSpan(m_path, m_path + 1);
		if (m_curLocomotor)
			prefetchSpan(m_curLocomotor, m_curLocomotor + 1);
	}
	else
	{
		const char *const state = static_cast<const char *>(m_stateMachine->getCurrentStateAddress());
		prefetchSpan(state, state + STATE_BYTES);
	}
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::prefetchGroundMovement() const
{
	prefetchSpan(&m_pathfindCurCell.x, &m_pathfindCurCell.y);
	prefetchSpan(&m_locomotorSet, &m_curLocomotor);
}

//-------------------------------------------------------------------------------------------------
/**
 * The "main loop" of the AI subsystem
 */
DECLARE_PERF_TIMER(AIUpdateInterface_update)
UpdateSleepTime AIUpdateInterface::update( void )
{
	//DEBUG_LOG(("AIUpdateInterface frame %d: %08lx\n",TheGameLogic->getFrame(),getObject()));

	USE_PERF_TIMER(AIUpdateInterface_update)

	const Bool ranAhead = hasRunAhead();
	UpdateSleepTime sleep = UPDATE_SLEEP_NONE;		// what a march asks for

	m_isInUpdate = TRUE;
	if (!ranAhead)
		sleep = decide();
	sleep = min(sleep, updateTurrets());
	if (!ranAhead)
		sleep = min(sleep, act());
	m_isInUpdate = FALSE;

	if (m_addsToCongestion)
	{
		m_addsToCongestion = FALSE;
		TheAI->pathfinder()->noteFlowCongestion(*getObject()->getPosition());
	}

	if (m_completedWaypoint != NULL)
	{
		// sleep NONE here so that it will get reset next frame.
		// this happen infrequently, so it shouldn't be an issue.
		return UPDATE_SLEEP_NONE;
	}
#ifdef SLEEPY_AI
	return sleep;
#else
	return UPDATE_SLEEP_NONE;
#endif
}

//-------------------------------------------------------------------------------------------------
/// the state machine, and what the unit had waiting for the machine to come to rest
UpdateSleepTime AIUpdateInterface::decide()
{
	m_completedWaypoint = NULL; // Reset so state machine update can set it if we just completed the path.

	// assume we can sleep forever, unless the state machine (or turret, etc) demand otherwise
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;

	StateReturnType stRet = getStateMachine()->updateStateMachine();

	// Orders the player gave while the unit was still on its exit path (isAllowedToRespondToAiCommands
	// kept them), now that it is out: given in the order they came, as they would have been had it been
	// listening, and the first one drops the trip to the producer's rally point like any order does.
	// One that is now inside something was put there by somebody else, and an order whose target is
	// gone has nothing left to do.
	if (!m_ordersAfterExit.empty() && !isExitingProducer())
	{
		std::vector<AICommandParmsStorage> orders;
		orders.swap( m_ordersAfterExit );
		if (getObject()->getContainedBy() == NULL)
		{
			for (std::vector<AICommandParmsStorage>::const_iterator it = orders.begin(); it != orders.end(); ++it)
			{
				AICommandParms parms( AICMD_NO_COMMAND, CMD_FROM_PLAYER );
				it->reconstitute( parms );
				if (it->getTargetObjectID() != INVALID_ID && parms.m_obj == NULL)
					continue;
				aiDoCommand( &parms );
			}
			stRet = STATE_CONTINUE;
		}
	}

	// A unit that was just built walks a short exit path out of its producer and then, if the player
	// set a rally point, attack moves to it - so it stops and fights whatever it runs into on the way
	// instead of taking the shots and walking on.  This is checked right after the machine ran,
	// because finishing (or failing) the exit path is what drops us into idle in the first place.
	// Something with nothing to fight with - a dozer, a supply truck, an empty ambulance - has no
	// reason to stop for what it meets, so it takes the plain move instead.  isAbleToAttack alone
	// does not say that: a dozer or a GLA worker carries a mine disarming weapon and an ambulance a
	// hazard cleanup one, and both count as weapons there.
	//
	// A rally point set on a building or transport (issue #299) goes in instead, with a player's enter
	// and the checks it makes: the side, the seats, what the player last saw of it.  The point is held
	// after that enter, so a unit turned away at the door (full by then, taken, dead) still walks to
	// it, and one that got in drops it on its next idle.
	if (m_hasExitProductionRallyPoint && m_exitProductionRallyEntered && getAIStateType() == AI_IDLE)
	{
		m_exitProductionRallyEntered = FALSE;
		if (getObject()->getContainedBy() != NULL)
			m_hasExitProductionRallyPoint = FALSE;
	}
	if (m_hasExitProductionRallyPoint && getAIStateType() == AI_IDLE && m_exitProductionRallyTarget != INVALID_ID)
	{
		Object *rallyTarget = TheGameLogic->findObjectByID( m_exitProductionRallyTarget );
		m_exitProductionRallyTarget = INVALID_ID;
		if (rallyTarget != NULL && TheActionManager->canEnterObject( getObject(), rallyTarget, CMD_FROM_PLAYER, CHECK_CAPACITY ))
		{
			const Coord3D rallyPoint = m_exitProductionRallyPoint;
			aiEnter( rallyTarget, CMD_FROM_PLAYER );
			// the enter cleared it (aiDoCommand); a later order from anybody clears it again
			m_exitProductionRallyPoint = rallyPoint;
			m_hasExitProductionRallyPoint = TRUE;
			m_exitProductionRallyEntered = TRUE;
			stRet = STATE_CONTINUE;
		}
	}
	if (m_hasExitProductionRallyPoint && getAIStateType() == AI_IDLE)
	{
		Coord3D rallyPoint = m_exitProductionRallyPoint;
		m_hasExitProductionRallyPoint = FALSE;
		const Bool fights = getObject()->isAbleToAttack() && hasFightingWeapon(getObject());

		// a rally point across the map is reached through the tunnels when they are shorter
		const Real walkX = rallyPoint.x - getObject()->getPosition()->x;
		const Real walkY = rallyPoint.y - getObject()->getPosition()->y;
		Object *entrance = TunnelTracker::findTunnelShortcut( getObject(), getObject()->getPosition(),
			&rallyPoint, (Real)sqrt( walkX * walkX + walkY * walkY ) );
		const Bool tunnelled = entrance != NULL
			&& takeTunnelTrip( entrance, &rallyPoint, fights ? TUNNEL_TRIP_ATTACK_MOVE : TUNNEL_TRIP_MOVE, CMD_FROM_AI );
		if (!tunnelled)
		{
			if (fights)
				privateAttackMoveToPosition( &rallyPoint, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
			else
				privateMoveToPosition( &rallyPoint, CMD_FROM_AI );
		}
		stRet = STATE_CONTINUE;
	}

	// A unit that was sent to pick up a salvage crate walks back to the spot it was standing on, so
	// the line it was part of closes up again instead of drifting to wherever the wrecks fell.  The
	// crate is reached, and the trip ends, by dropping into idle, which is the same signal the rally
	// point above waits for.
	if (m_hasSalvageReturnPosition && getAIStateType() == AI_IDLE)
	{
		Coord3D returnPosition = m_salvageReturnPosition;
		m_hasSalvageReturnPosition = FALSE;
		privateMoveToPosition( &returnPosition, CMD_FROM_AI );
		stRet = STATE_CONTINUE;
	}

	// The aggressive stance's leash: a unit that went after something from idle walks back to where it
	// stood once the fight is over, the victim dead or out of the circle it was taken in (isPastLeash).
	// A unit that fired from where it stood, or sits in a building, has nowhere to go.
	if (m_hasLeashPost && getAIStateType() == AI_IDLE)
	{
		m_hasLeashPost = FALSE;
		const Real dx = m_leashPost.x - getObject()->getPosition()->x;
		const Real dy = m_leashPost.y - getObject()->getPosition()->y;
		if (getObject()->getContainedBy() == NULL && dx * dx + dy * dy > PATHFIND_CELL_SIZE_F * PATHFIND_CELL_SIZE_F)
		{
			Coord3D post = m_leashPost;
			privateMoveToPosition( &post, CMD_FROM_AI );
			stRet = STATE_CONTINUE;
		}
	}

	// A move order that a tunnel shortened: idle inside the network means the enter just finished, so
	// leave by the mouth nearest the goal that the goal can be walked to from, the one the shortcut was
	// chosen for; idle outside means the exit is done, or the enter gave up, and either way what is left
	// is the walk to the goal.  A reinforcement's squad may have moved since it was sent, and the mouth
	// and the last walk both have to see that before either is chosen.
	if (m_hasTunnelTrip && getAIStateType() == AI_IDLE)
	{
		Object *me = getObject();
		Player *owner = me->getControllingPlayer();
		if (owner != NULL)
			owner->refreshReinforcementTunnel( me );
		Object *tunnel = me->getContainedBy();
		// a fighting trip's walk to the near mouth is over; a mouth that died or changed hands on the way
		// leaves the walk to the goal
		Object *entrance = tunnel == NULL ? TheGameLogic->findObjectByID( m_tunnelTripEntrance ) : NULL;
		m_tunnelTripEntrance = INVALID_ID;
		if (entrance != NULL && !TheActionManager->canEnterObject( me, entrance, CMD_FROM_AI, DONT_CHECK_CAPACITY ))
			entrance = NULL;
		if (entrance != NULL)
			aiEnter( entrance, CMD_FROM_AI );
		// what holds it can have no contain module (v4.2.0, frame 30495); Object::onDestroy asks the same
		else if (tunnel != NULL && tunnel->getContain() != NULL && tunnel->getContain()->isTunnelContain())
		{
			// a transport the trip goes into may have driven off since
			const Object *target = m_tunnelTripEnd == TUNNEL_TRIP_ENTER ? TheGameLogic->findObjectByID( m_tunnelTripTarget ) : NULL;
			if (target != NULL)
				m_tunnelTripGoal = *target->getPosition();
			Object *exit =me->getControllingPlayer()->getTunnelSystem()->findTunnelNear( &m_tunnelTripGoal, me );
			privateExit( exit != NULL ? exit : tunnel, CMD_FROM_AI );
		}
		else
		{
			Coord3D goal = m_tunnelTripGoal;
			m_hasTunnelTrip = FALSE;
			if (m_tunnelTripEnd == TUNNEL_TRIP_ENTER)
			{
				// in, with the checks a player's enter makes; a building that died, filled or changed
				// hands on the way leaves the unit standing at the mouth
				Object *target = TheGameLogic->findObjectByID( m_tunnelTripTarget );
				if (target != NULL)
					privateEnter( target, CMD_FROM_PLAYER );
			}
			else if (m_tunnelTripEnd == TUNNEL_TRIP_ATTACK_MOVE && me->isAbleToAttack() && hasFightingWeapon(me))
				privateAttackMoveToPosition( &goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
			else
				privateMoveToPosition( &goal, CMD_FROM_AI );
		}
		stRet = STATE_CONTINUE;
	}

	// An auto garrison: idle inside means the seat is taken and the search is over; idle outside means
	// the building turned the unit away, full, gone, taken or out of reach, and the next one gets its turn.
	if (m_isSeekingGarrison && getAIStateType() == AI_IDLE)
	{
		const Object *building = getObject()->getContainedBy();
		if (building != NULL)
		{
			DEBUG_LOG(("AUTO GARRISON: frame %d '%s' %d is in '%s' %d\n", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(),
				getObject()->getID(), building->getTemplate()->getName().str(), building->getID()));
			m_isSeekingGarrison = FALSE;
		}
		else
			enterNextFreeGarrison();
		stRet = STATE_CONTINUE;
	}

	// A group panel reinforcement (Player::sendReinforcementToSquad) that went idle with no other trip
	// of its own still pending has reached the squad, or as near as it gets: the player re-sends it
	// once if the squad moved off meanwhile, and otherwise it is an ordinary member from here on.
	if (getObject()->getReinforcementSquad() >= 0 && getAIStateType() == AI_IDLE && !m_hasExitProductionRallyPoint
			&& !m_hasTunnelTrip && !m_hasSalvageReturnPosition && !m_isSeekingGarrison)
	{
		getObject()->getControllingPlayer()->onReinforcementIdle( getObject() );
		stRet = STATE_CONTINUE;
	}

	if (IS_STATE_SLEEP(stRet))
	{
		Int frames = GET_STATE_SLEEP_FRAMES(stRet);
		if (frames < subMachineSleep)
			subMachineSleep = UPDATE_SLEEP(frames);
	}
	else
	{
		// it's STATE_CONTINUE, STATE_SUCCESS, or STATE_FAILURE, 
		// any of which will probably require next frame
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// note that this is all OK with sleepiness, since m_movementComplete can
	// only be set via our statemachine (via friend_startingMove or friend_endMove),
	// which we just called. thus we should
	// never have worry about waking ourselves up when this changes, since
	// if it changes the code will always flow thru here anyway. (srj)
	if (m_movementComplete)
	{
		setQueueForPathTime(0);

		/* Arrived, so the march is over.  The slot deliberately outlives a route (see
			 crowdReleaseCorridor) and this is the other end of that: without it a unit that finished a
			 group move would still be carrying its place in a formation that has stopped existing, and
			 would ride the lane for that place the next time anything sent it anywhere. */
		clearCrowdLane();

		// destroy path
		destroyPath();
		setLocomotorGoalNone();

		getObject()->clearModelConditionState(MODELCONDITION_MOVING);

		Coord3D goalPos;
		if (TheAI->pathfinder()->goalPosition(getObject(), &goalPos)) 
		{
			// Pop to goal - This shouldn't happen (often), but make sure we got to where we're going.
			Real dx = goalPos.x-getObject()->getPosition()->x;
			Real dy = goalPos.y-getObject()->getPosition()->y;
			if (dx*dx+dy*dy>=PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F) 
			{
				// Too far, so just grid current pos.
				goalPos = *getObject()->getPosition();
				TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
			}
			setFinalPosition(&goalPos);
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
		m_movementComplete = FALSE;
		ignoreObstacle(NULL);
	}

	UnsignedInt now = TheGameLogic->getFrame();
	if (m_queueForPathFrame != 0)
	{
		if (now >= m_queueForPathFrame)
		{
			setQueueForPathTime(0);
			queueForPathOrRetry();
		}
		else
		{
			UnsignedInt sleepForPathDelta = m_queueForPathFrame - now;
			if (sleepForPathDelta < subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(sleepForPathDelta);
		}
	}

	return subMachineSleep;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime AIUpdateInterface::updateTurrets()
{
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();

	if (! obj->isEffectivelyDead() &&
			! obj->isDisabledByType( DISABLED_PARALYZED ) &&
			! obj->isDisabledByType( DISABLED_UNMANNED ) &&
			! obj->isDisabledByType( DISABLED_EMP ) &&
			! obj->isDisabledByType( DISABLED_SUBDUED ) &&
			! obj->isDisabledByType( DISABLED_HACKED ) )
	{
		// If we are dead, don't let the turrets do anything anymore, or else they will keep attacking
		for (int i = 0; i < MAX_TURRETS; ++i)
		{
			if (m_turretAI[i])
			{
				UpdateSleepTime tmp = m_turretAI[i]->updateTurretAI();
				if (tmp < subMachineSleep)
					subMachineSleep = tmp;
			}
		}
	}

	return subMachineSleep;
}

//-------------------------------------------------------------------------------------------------
/// what the machine and the turrets decided, carried out: dying, or driving on
UpdateSleepTime AIUpdateInterface::act()
{
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;

	// must do death check outside of the state machine update, to avoid corruption
	if (isAiInDeadState() && !(getStateMachine()->getCurrentStateID() == AI_DEAD) )
	{
		/// @todo Yikes! If we are not interruptable, and we die, what do we do? (MSB)
		getStateMachine()->clear();
		getStateMachine()->setState( AI_DEAD );
		getStateMachine()->lock("AIUpdateInterface::update");
		// strangely, dead things need to NOT sleep at all. (but they don't stay dead for long,
		// so this is not too bad.)
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// do this objects movement
	UpdateSleepTime tmp = doLocomotor();
	if (tmp < subMachineSleep)
		subMachineSleep = tmp;

#ifdef ALLOW_DEMORALIZE
	RELEASE_CRASH(("If ALLOW_DEMORALIZE is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	// update the demoralized frames if present
	if( m_demoralizedFramesLeft > 0 )
	{
		setDemoralized( m_demoralizedFramesLeft - 1 );
	}
#endif

#ifdef ALLOW_SURRENDER
	RELEASE_CRASH(("If ALLOW_SURRENDER is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	doSurrenderUpdateStuff();
#endif

	return subMachineSleep;
}



//-------------------------------------------------------------------------------------------------
/**
 * Append waypoint to queue for later movement
 */
Bool AIUpdateInterface::queueWaypoint( const Coord3D *pos )
{
	if (m_waypointCount < MAX_WAYPOINTS)
	{
		m_waypointQueue[ m_waypointCount++ ] = *pos;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Start moving along the waypoint path in the queue
 */
void AIUpdateInterface::executeWaypointQueue( void )
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

//	m_actionStack->clear();

	if (m_waypointCount > 0)
	{
		m_waypointIndex = 0;
		m_executingWaypointQueue = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::clearWaypointQueue( void )
{
	m_waypointCount = 0;
	m_executingWaypointQueue = FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::markAsDead()
{
	m_isAiDead = TRUE;
	getObject()->setEffectivelyDead(TRUE);
	wakeUpNow();	// wake us up immediately so that our anim plays promptly!
}

//-------------------------------------------------------------------------------------------------
/* Returns TRUE if this ai has a higher path priority than the other one.
The way to have a higher priority is:
1. If the paths were assigned when both units were in the same ai group, we use the path priority assigned.
2. If not, the unit that is in front has the higher priority.
3. If exactly tied (usually beacause both units got unfortunately snapped to the same location), ObjectID is used
to break the tie. 
*/
Bool AIUpdateInterface::hasHigherPathPriority(const AIUpdateInterface *otherAI) const
{
	const Object *other = otherAI->getObject();

	// Dozers have highest priority.
	if (getObject()->isKindOf(KINDOF_DOZER) && !other->isKindOf(KINDOF_DOZER)) {
		return TRUE;
	}
	if (!getObject()->isKindOf(KINDOF_DOZER) && other->isKindOf(KINDOF_DOZER)) {
		return FALSE;
	}

	// Vehicles always have higher priority than infantry.
	if (getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_INFANTRY)) {
		return TRUE;
	}
	if (getObject()->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_VEHICLE)) {
		return FALSE;
	}

	// The paths aren't of the same group, so see which unit is in front.
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	if (ourDir.x*otherDir.x + ourDir.y*otherDir.y <= 0) {
		return getObject()->getID() < other->getID();
	}
	Coord2D	combinedDir; 
	combinedDir.x = ourDir.x + otherDir.x;
	combinedDir.y = ourDir.y + otherDir.y;
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	// Dot product is our directions projected onto each other.
	Real dotProduct = combinedDir.x*vectorToOther.x	+ combinedDir.y*vectorToOther.y;
	if (dotProduct>0) return FALSE;  // other is ahead of us along our directional vector.
	if (dotProduct<0) return TRUE; // We are ahead of other.
	// Exactly equal.  Use object id's to break the tie.  
	return getObject()->getID() < other->getID();
}

//-------------------------------------------------------------------------------------------------
/* Returns max speed we can have and not run into unit that is blocking us.
*/
Real AIUpdateInterface::calculateMaxBlockedSpeed(Object *other) const
{
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	vectorToOther.normalize();
	Real dotProduct = vectorToOther.x*otherDir.x	+ vectorToOther.y*otherDir.y;
	if (dotProduct<0) return 0; // They are running into us.

	Real speedFactor = dotProduct;
	PhysicsBehavior *otherPhysics = other->getPhysics();
	if (!otherPhysics) {
		return m_curMaxBlockedSpeed;
	}	
	Coord3D otherVel = *otherPhysics->getVelocity();
	otherVel.z = 0;
	// Calculate how fast other is moving away from us...
	Real awaySpeed = otherVel.length() * speedFactor;				 

	// Now calculate the amount we are moving relative to towards them...
	dotProduct = vectorToOther.x*ourDir.x	+ vectorToOther.y*ourDir.y;
	if (dotProduct<=0) {
		// Unexpected - we are moving away.  Shouldn't be blocked...
		return m_curMaxBlockedSpeed;
	}
	Real maxSpeed = awaySpeed / dotProduct;
	if (other->getFormationID()!=NO_FORMATION_ID && getObject()->getFormationID()==other->getFormationID()) {
		maxSpeed *= 0.55f; // don't let formations crowd each other.
	}
	if (maxSpeed>m_curMaxBlockedSpeed) return m_curMaxBlockedSpeed;
	return maxSpeed;
}


//-------------------------------------------------------------------------------------------------
static const Real HEAD_ON_DOT = -0.5f;					///< facing more than 120 degrees apart is driving at each other
#define HEAD_ON_PASS_FRAMES ((Int)(ConvertRetailFrames(8)))			///< held up head-on this long: pass through
#define BUMP_RECOVERY ((Real)(ConvertRetailPerFrameFactor(1.05f)))	///< the bump speed limit grows by this every frame

Bool AIUpdateInterface::blockedBy(Object *other)
/* Returns TRUE if we are blocked from moving by the other object.*/
{
	Bool meetsHeadOn = FALSE;
	const Bool blocked = wouldBeBlockedBy(other, meetsHeadOn);
	if (meetsHeadOn)
		m_headOnSeen = TRUE;
	return blocked;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::wouldBeBlockedBy(const Object *other, Bool &meetsHeadOn) const
{
	Coord3D goalPos = *getStateMachine()->getGoalPosition();
	const Object *obj = getObject();
	Coord3D pos = *obj->getPosition();
	ICoord2D goalCell = *getPathfindGoalCell();

	Bool canCrush = obj->canCrushOrSquish(other, TEST_CRUSH_OR_SQUISH);
	if (canCrush) return FALSE; // just run over them.

	const AIUpdateInterface* aiOther = other->getAI();

	if (!aiOther) return FALSE; // Ignore it.
	if (!aiOther->isDoingGroundMovement()) {
		return FALSE; // Can't be blocked if the other is airborne.
	}

	if (getCurLocomotor() && getCurLocomotor()->isMovingBackwards()) {
		return false; // don't collide.
	}
	Bool otherMoving = ( aiOther->m_locomotorGoalType != NONE );

	/* If we are near our final goal, don't get stuck.  A unit steering by the flow field still stops
		 for one standing still there: nothing pushes two live units apart, so ignoring him drove it into
		 his hull and it sat inside him for good.  Stopped, it settles where it stands (doLocomotor). */
	if (goalCell.x>0 && goalCell.y>0 && (otherMoving || getPath() == NULL || !getPath()->isFlowFieldPath())) {
		Real dx = fabs(goalPos.x-pos.x);
		Real dy = fabs(goalPos.y-pos.y);
		if (dx<PATHFIND_CELL_SIZE_F && dy<PATHFIND_CELL_SIZE_F) {
			return FALSE; // If we're approaching our goal, ignore obstacles.
		}
	}
	Coord3D otherPos = *other->getPosition();
	Real dx = pos.x-otherPos.x;
	Real dy = pos.y-otherPos.y;
	Real curDSqr = dx*dx+dy*dy;

	/* A foot soldier marching our way is not in our way. A vehicle blocked by an ally on foot tells him
		 to step aside, and a soldier who steps aside loses his own route and stands for a second before
		 the repath guard lets him ask for another: in a 30-unit mixed squad every one of the 28 stops of
		 that kind was a Ranger shoved by a Crusader going the same way. The vehicle drives through him
		 instead, the way infantry already walks through infantry. One standing still, or crossing, is
		 still asked to move. */
	if (!obj->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_INFANTRY) && otherMoving) {
		const Coord3D *ourDir = obj->getUnitDirectionVector2D();
		const Coord3D *theirDir = other->getUnitDirectionVector2D();
		if (ourDir->x*theirDir->x + ourDir->y*theirDir->y > 0.5f)
			return FALSE;
	}

	if (obj->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_INFANTRY)) {
		// Infantry doesn't tend to impede other infantry...
#ifdef INFANTRY_MOVES_THROUGH_INFANTRY
		if (!otherMoving) {
			return FALSE;  // Infantry can run through other infantry.
		}
		return FALSE; 
#else
		// If we are crossing, just pass through.
		Coord3D ourDir = *obj->getUnitDirectionVector2D();
		Coord3D theirDir = *other->getUnitDirectionVector2D();
		// Dot product is our directions projected onto each other.
		Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
		if (dotProduct<=0.25) return FALSE;  // we are not moving in the same direction.
#endif
	}

	if (curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.0001f) {
		// Somehow 2 units ended up on the same grid.
		// Lowest path priority wins.
		return (hasHigherPathPriority(aiOther));
	}

	// we've been blocked for a while.  If we're crossing, just move through.
	Coord3D ourDir = *obj->getUnitDirectionVector2D();
	Coord3D theirDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
	if (getNumFramesBlocked()>LOGICFRAMES_PER_GAME_SECOND) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
	}
	/* The rule above is EA's way out of a head-on meeting and it never fires: doLocomotor puts
		 m_blockedFrames back to 1 on every frame the locomotor reports itself unblocked, which a tank
		 that has finished turning to face its blocker does, so two groups driving into each other
		 stood nose to nose until the rescue ladder or a step aside broke them up. Traced on 20 BattleMasters meeting 20 Crusaders in the open, the front
		 pair sat at a speed of 0 for over 200 frames while everybody behind queued on them. This one
		 counts on its own clock and lets the pair through each other after a quarter of a second. */
	if (otherMoving && dotProduct <= HEAD_ON_DOT)
	{
		meetsHeadOn = TRUE;
		if (m_headOnFrames > HEAD_ON_PASS_FRAMES)
			return FALSE;
	}

	Real collisionAngle = ThePartitionManager->getRelativeAngle2D( obj, &otherPos );
	Real otherAngle = ThePartitionManager->getRelativeAngle2D( other, &pos );
	//DEBUG_LOG(("Collision angle %.2f, %.2f, %s, %x %s\n", collisionAngle*180/PI, otherAngle*180/PI, obj->getTemplate()->getName().str(), obj, other->getTemplate()->getName().str()));
	Real angleLimit = PI/4; // 45 degrees.
	if (collisionAngle>PI/2 || collisionAngle<-PI/2) {
		return FALSE; // we're moving away.
	}
	if (!otherMoving) angleLimit *= 0.75f;
	if (collisionAngle>angleLimit || collisionAngle<-angleLimit) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
		if (otherMoving && (otherAngle>angleLimit || otherAngle<-angleLimit) ) {
			// See if we're running into each other.
			Coord3D ourDir = *obj->getUnitDirectionVector2D();
			Coord3D theirDir = *other->getUnitDirectionVector2D();
			dx += ourDir.x - theirDir.x;
			dy += ourDir.y - theirDir.y;
			if (curDSqr>dx*dx+dy*dy) {
				if (hasHigherPathPriority(aiOther)) {
					// Lowest path priority wins.
					return FALSE;
				}
			}	else {
				//DEBUG_LOG(("Moving Away From EachOther\n"));
				return FALSE;  // moving away, so no need for corrective action.
			}
		} else {
			return FALSE;	 // Off angle, and they're not moving, so we aren't moving into each other.
		}
	}


	if (!aiOther->isAiInDeadState())	
	{
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::needToRotate(void)
/* Returns TRUE if we need to rotate to point in our path's direcion.*/
{
	if (isWaitingForPath()) 
		return TRUE; // new path will probably require rotation.

	if (this->getCurLocomotor() && this->getCurLocomotor()->getWanderWidthFactor()>0.0f) 
		return FALSE; // wanderers don't need to rotate.

	Real deltaAngle = 0;
	if (getPath())
	{
		ClosestPointOnPathInfo info;
		CRCDEBUG_LOG(("AIUpdateInterface::needToRotate() - calling computePointOnPath() for object %d\n", getObject()->getID()));
		getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
		deltaAngle = ThePartitionManager->getRelativeAngle2D( getObject(), &info.posOnPath );
	}	

	if (fabs(deltaAngle)>PI/30) 
	{
		return TRUE;
	}

	return FALSE;
}


//-------------------------------------------------------------------------------------------------
// the crowd model: the constants the steering stack is made of, all in world units (a pathfind cell is 10).
//-------------------------------------------------------------------------------------------------
static const Real CROWD_AIR					= 4.0f;		///< air a body wants round it, on top of both radii
static const Real CROWD_SEP_STEP		= 1.5f;		///< most one retail frame of separation may move a lane
static const Real CROWD_PASS_CLEAR	= 6.0f;		///< room a passing lane leaves beside the blocker
static const Real CROWD_PASS_TIGHT	= 1.5f;		///< and the room it settles for rather than queue
#define CROWD_PASS_RETRY ((Int)(ConvertRetailFrames(10)))			///< queued this long: ask to pass again, hold or no hold
static const Real CROWD_TAPER_DIST	= PATHFIND_CELL_SIZE_F * 8.0f;	///< the band closes over the last of the route
#define CROWD_BRAKE_FRAMES ((Int)(ConvertRetailFrames(8)))		///< frames of closing time a brake is allowed to read
#define CROWD_FAN_FRAMES ((Int)(ConvertRetailFrames(12)))			///< held up this long before spreading out
#define CROWD_FAN_RATE ((Real)(ConvertRetailPerFrameRate(0.8f)))		///< and then sideways at this much a frame
#define CROWD_LANE_RATE_MIN ((Real)(ConvertRetailPerFrameRate(0.4f)))	///< the slowest a lane change is taken, per frame
// the filters below are lerp fractions per frame, written for 30 Hz
#define CROWD_SEP_FILTER ((Real)(1.0f - ConvertRetailPerFrameFactor(1.0f - 0.13f)))	///< how much of a frame's sideways push is believed (~4/sec)
#define CROWD_RELEASE_FILTER ((Real)(1.0f - ConvertRetailPerFrameFactor(1.0f - 0.15f)))	///< how fast the throttle comes back once a brake lifts (~half a second to full)
#define CROWD_AIM_CRUISE ((Real)(1.0f - ConvertRetailPerFrameFactor(1.0f - 0.23f)))	///< how fast the aim follows the route while driving (~7/sec)
#define CROWD_AIM_URGENT ((Real)(1.0f - ConvertRetailPerFrameFactor(1.0f - 0.67f)))	///< and while manoeuvring (~20/sec), where lag is worse than twitch
static const Real CROWD_AIM_DEAD		= 0.035f;	///< two degrees: hold the wheel still rather than chase the noise
//-------------------------------------------------------------------------------------------------
/* Being stuck.  These are not crowd constants: every unit trying to drive somewhere is measured
	 against them, whether or not the crowd model steers it.  The rungs of the ladder are spaced by continued lack of
	 progress rather than by wall clock, so a unit that starts moving again drops off it at once. */
//-------------------------------------------------------------------------------------------------
#define STUCK_TURN_EPSILON ((Real)(ConvertRetailPerFrameRate(0.004f)))	///< a quarter of a degree a retail frame: below this the hull is not turning
#define STUCK_PRESS_FRAMES ((Int)(ConvertRetailFrames(10)))		///< a third of a second of getting nowhere: stop being polite
#define STUCK_REPATH_FRAMES ((Int)(ConvertRetailFrames(45)))		///< a second and a half: the ladder's first rung, and the gap between rungs
#define STUCK_BACKOUT_FRAMES ((Int)(ConvertRetailFrames(66)))	///< how long a backing-out manoeuvre is given before the route is tried again
#define STUCK_COOL_FRAMES ((Int)(ConvertRetailFrames(90)))			///< no second drastic thing inside this, or a wedged pair rock forever
#define STUCK_CYCLE_FRAMES ((Int)(ConvertRetailFrames(150)))	///< five seconds past the last rung: run the whole ladder again
#define STUCK_DITHER_FRAMES ((Int)(ConvertRetailFrames(90)))		///< three seconds is long enough to tell a shuffle from a corner
static const Real STUCK_BRIDGE_NEAR	= PATHFIND_CELL_SIZE_F * 20.0f;	///< a unit shaking this close to a deck on its route is at the ramp
static const Real STUCK_DITHER_RATIO	= 0.3f;	///< gained less than this much of the ground it covered
#define CROWD_MERGE_FRAMES ((Int)(ConvertRetailFrames(45)))		///< a second and a half: how far ahead a merge is worth noticing
#define CROWD_TTC_FRAMES ((Int)(ConvertRetailFrames(21)))			///< closing this fast on somebody counts as being in our way, wherever it sits
#define CROWD_REPATH_QUEUE ((Int)(ConvertRetailFrames(24)))		///< queued behind traffic this long: stop steering round it and ask for a new route
#define CROWD_SCAN_FRAMES ((UnsignedInt)(ConvertRetailFrames(2)))		///< a vehicle asks who is round it once in this many frames (a fifteenth of a second), staggered by id

//-------------------------------------------------------------------------------------------------
static Real boundingRadii(const Object *obj, const Object *other)
{
	return obj->getGeometryInfo().getBoundingCircleRadius() + other->getGeometryInfo().getBoundingCircleRadius();
}

//-------------------------------------------------------------------------------------------------
/** Two idle vehicles standing closer than this, for bounding circles this wide together, are nudged apart. */
static Real nudgeApartDistance(Real radii)
{
	return radii * 0.72f;
}

//-------------------------------------------------------------------------------------------------
/* A soldier walks round a vehicle rather than waiting at its side. The blocked-speed rule stops him dead in
	 front of any tank facing his way or standing still, and a tank queueing in a street is both: on Alpine
	 Assault a Ranger stood 135 frames against the flank of a Crusader that was itself queued behind another.
	 Here he only notes which way is out, and doLocomotor takes the part of his step that points into the hull
	 away and adds a half step out from it. Asking blockedBy first made it flicker: turned along the hull, the
	 hull is off his nose and no longer blocks him, so he turned back, and stood turning on the spot. */
Bool AIUpdateInterface::walksRound(const Object *other) const
{
	return getObject()->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_VEHICLE)
		&& getStateMachine()->getCurrentStateID() != AI_PANIC;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::edgesAwayFrom(const Object *other) const
{
	return getPath() && getPath()->isFlowFieldPath()
		&& getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_VEHICLE);
}

//-------------------------------------------------------------------------------------------------
Coord2D AIUpdateInterface::sideStepFrom(const Object *other) const
{
	static const Real STANDS_ON_HIM = 0.01f;
	Coord2D away;
	away.x = getObject()->getPosition()->x - other->getPosition()->x;
	away.y = getObject()->getPosition()->y - other->getPosition()->y;
	const Real distance = sqrtf(away.x*away.x + away.y*away.y);
	const Real scale = distance > STANDS_ON_HIM ? 1.0f / distance : 0.0f;
	away.x *= scale;
	away.y *= scale;
	return away;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::addSideStep(const Coord2D &away)
{
	m_sideStep.x += away.x;
	m_sideStep.y += away.y;
	m_sideStepSeen = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The cases processCollision answers with an order, to him or to us, or with the rescue ladder are left
	 to it.  The clocks are asked before the rest of what each of those wants: they are near and rarely due. */
Bool AIUpdateInterface::onlyWaitsBehind(Object *other) const
{
	if (!getObject()->isKindOf(KINDOF_VEHICLE) || !other->isKindOf(KINDOF_VEHICLE) || other->isAIHaltedByDisable()
			|| getObject()->getID() == (ObjectID)TheGlobalData->m_traceMoveID)
		return FALSE;

	const AIUpdateInterface *aiOther = other->getAI();
	if (!aiOther->isMoving())
	{
		const Bool flowRouteAsks = m_noProgress > STUCK_PRESS_FRAMES && (m_noProgress - 1) % STUCK_PRESS_FRAMES == 0;
		const Bool queueAsks = m_crowdQueued > CROWD_FAN_FRAMES * 2 && !crowdOutranksMe(other);
		return !flowRouteAsks && !queueAsks;
	}

	Bool meetsHeadOn = FALSE;
	const Bool deadlocked = crowdOutranksMe(other) && aiOther->wouldBeBlockedBy(getObject(), meetsHeadOn);
	return !aiOther->isWaitingForPath() && !deadlocked;
}

//-------------------------------------------------------------------------------------------------
AIUpdateInterface::LightTouch AIUpdateInterface::describeLightTouch(TouchEffect effect, Object *other) const
{
	LightTouch touch;
	touch.m_heldUp = effect == TOUCH_HOLDS_UP;
	touch.m_stepsAside = !touch.m_heldUp || edgesAwayFrom(other);
	touch.m_away = sideStepFrom(other);
	touch.m_allowedSpeed = calculateMaxBlockedSpeed(other);
	touch.m_byParked = !other->getAI()->isMoving();
	return touch;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::takeLightTouch(const LightTouch &touch)
{
	if (touch.m_stepsAside)
		addSideStep(touch.m_away);
	if (touch.m_heldUp)
		holdUp(touch.m_allowedSpeed, touch.m_byParked);
}

//-------------------------------------------------------------------------------------------------
/** What processCollision does to a unit that onlyWaitsBehind.  Whether the unit still has to turn is
	 asked at its first such touch of the tick: it stands where it stood at every one of them. */
void AIUpdateInterface::holdUp(Real allowedSpeed, Bool byParked)
{
	const Bool heldAlready = m_isBlocked;
	m_isBlocked = TRUE;
	m_curMaxBlockedSpeed = std::min(m_curMaxBlockedSpeed, allowedSpeed);
	if (m_blockedFrames == 0)
		m_blockedFrames = 1;

	// not on a flow route: see processCollision
	const Bool mayBeStuck = byParked && !m_isBlockedAndStuck && (getPath() == NULL || !getPath()->isFlowFieldPath());
	if (!mayBeStuck && (heldAlready || m_blockedFrames == 1))
		return;
	if (needToRotate())
		m_blockedFrames = 1;
	else if (mayBeStuck)
		m_isBlockedAndStuck = TRUE;
}

//-------------------------------------------------------------------------------------------------
TouchEffect AIUpdateInterface::getTouchEffect(Object *other) const
{
	if (isAiInDeadState())
		return TOUCH_ACTS;
	if (m_ignoreCollisionsUntil > TheGameLogic->getFrame() || m_canPathThroughUnits)
		return TOUCH_DOES_NOTHING;

	const AIUpdateInterface *aiOther = other->getAI();
	if (aiOther == NULL || !isDoingGroundMovement() || !aiOther->isDoingGroundMovement())
		return TOUCH_DOES_NOTHING;

	const Object *obj = getObject();
	const Bool betweenVehicles = obj->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_VEHICLE);
	if (isMoving())
	{
		if (walksRound(other))
			return TOUCH_STEPS_ASIDE;
		Bool meetsHeadOn = FALSE;
		const Bool blocked = wouldBeBlockedBy(other, meetsHeadOn);
		if (meetsHeadOn)
			return TOUCH_ACTS;
		if (blocked)
			return onlyWaitsBehind(other) ? TOUCH_HOLDS_UP : TOUCH_ACTS;
		return edgesAwayFrom(other) ? TOUCH_STEPS_ASIDE : TOUCH_DOES_NOTHING;
	}

	if (aiOther->isMoving())
		return TOUCH_DOES_NOTHING;
	const Real dx = obj->getPosition()->x - other->getPosition()->x;
	const Real dy = obj->getPosition()->y - other->getPosition()->y;
	return standApart(dx, dy, betweenVehicles, boundingRadii(obj, other)) ? TOUCH_DOES_NOTHING : TOUCH_ACTS;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::standApart(Real dx, Real dy, Bool betweenVehicles, Real radii)
{
	const Real tooClose = betweenVehicles ? nudgeApartDistance(radii) : PATHFIND_CELL_SIZE_F*0.5f;
	return dx*dx + dy*dy >= std::max(sqr(tooClose), sqr(PATHFIND_CELL_SIZE_F*0.5f));
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isOrdinaryInCrowd() const
{
	return !isAiInDeadState() && m_ignoreCollisionsUntil <= TheGameLogic->getFrame() && !m_canPathThroughUnits
		&& getIgnoredObstacleID() == INVALID_ID && isDoingGroundMovement();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::prefetchCrowdFields() const
{
	prefetchLine(&m_ignoreObstacleID);
	prefetchLine(&m_ignoreCollisionsUntil);
	prefetchSpan(&m_locomotorSet, &m_locomotorGoalType);
	prefetchSpan(&m_waitingForPath, &m_isAiDead);
}

//-------------------------------------------------------------------------------------------------
/* Returns TRUE if the physics collide should apply the force.  Normally not.
Also determines whether objects are blocked, and if so, if they are stuck.  jba.*/
Bool AIUpdateInterface::processCollision(PhysicsBehavior *physics, Object *other)
{

#ifdef DO_UNIT_TIMINGS
	return false;
#endif

	if (m_ignoreCollisionsUntil > TheGameLogic->getFrame())
		return FALSE;

	if (m_canPathThroughUnits)
		return FALSE;

	AIUpdateInterface* aiOther = other->getAI();
	if (aiOther == NULL) 
		return FALSE;

	Bool selfMoving = isMoving();
	Bool otherMoving = ( aiOther && aiOther->isMoving() );
	if (!isDoingGroundMovement()) return FALSE;
	if (!aiOther->isDoingGroundMovement()) return FALSE;
	if (selfMoving) 
	{
		if (walksRound(other))
		{
			addSideStep(sideStepFrom(other));
			return FALSE;
		}
		if (edgesAwayFrom(other))
			addSideStep(sideStepFrom(other));
		Bool blocked = blockedBy(other);
		if (blocked) 
		{
			if (getObject()->isKindOf(KINDOF_INFANTRY)) 
			{
				// Panic bounces around.
				if (getStateMachine()->getCurrentStateID() == AI_PANIC) 
				{
					return TRUE; // just bounce off of other humans.
				}
			}
			m_isBlocked = TRUE; // we are blocked.
 			if (otherMoving && aiOther->isWaitingForPath()) 
			{
				return FALSE; // let them get their path;
			}

			Real maxSpeed = calculateMaxBlockedSpeed(other);
			/* A vehicle held up by a soldier on the march creeps at a third of its speed rather than stopping
				 or telling him to step aside. He is already walking round the hull (the top of this function),
				 and a soldier told to step aside lost his route and stood a second before the repath guard let
				 him ask for another: 13 of the 28 Ranger stops in infconvoy.txt. One who has stopped getting
				 anywhere is wedged, and is still told. */
			const Bool marchingSoldier = getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_INFANTRY)
				&& otherMoving && aiOther->m_noProgress < STUCK_PRESS_FRAMES;
			if (marchingSoldier && getCurLocomotor())
			{
				const Real crawl = getCurLocomotor()->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState()) * 0.33f;
				if (maxSpeed < crawl)
					maxSpeed = crawl;
			}
			// -tracemove <id>: who is in the way, which way he faces against us, and where he sits off our nose,
			// so a jam can be walked back to the pair at its front one unit at a time
			if (TheGlobalData->m_traceMoveID > 0 && getObject()->getID() == (ObjectID)TheGlobalData->m_traceMoveID)
			{
				const Coord3D *od = other->getUnitDirectionVector2D();
				const Coord3D *md = getObject()->getUnitDirectionVector2D();
				DEBUG_LOG(("MOVEBLOCK %d by %d %s at %.0f,%.0f facing %.2f moving %d waiting %d allowed %.3f bearing %.1f\n", TheGameLogic->getFrame(),
					other->getID(), other->getTemplate()->getName().str(), other->getPosition()->x, other->getPosition()->y,
					md->x * od->x + md->y * od->y, otherMoving, aiOther->isWaitingForPath(), maxSpeed,
					ThePartitionManager->getRelativeAngle2D( getObject(), other->getPosition() ) * 180.0f / PI));
			}
			if (maxSpeed < m_curMaxBlockedSpeed)
			{
				m_curMaxBlockedSpeed = maxSpeed;
			}

			// whether the route is wide enough to go round is decided every frame in crowdSteer, off the
			// band and the whole neighbourhood rather than off this one collision

			if (!aiOther->isMovingAwayFrom(getObject())) {

				if (other->isKindOf(KINDOF_INFANTRY) && !getObject()->isKindOf(KINDOF_INFANTRY)) 
				{
					//Kris: Patch 1.01 -- November 5, 2003
					//Prevent busy units from being told to move out of the way!
					if( other->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || other->getAI() && other->getAI()->isBusy() )
					{
						return FALSE;
					}
					if (marchingSoldier)
						return FALSE;	// he is walking round us
					aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
					return FALSE;
				}
#define dont_MOVE_AROUND // It just causes more problems than it fixes. jba.
#ifdef MOVE_AROUND 
				if (m_curLocomotor!=NULL && (other->isKindOf(KINDOF_INFANTRY)==getObject()->isKindOf(KINDOF_INFANTRY))) {
					Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
					Locomotor *hisLoco = aiOther->getCurLocomotor();
					if (hisLoco) {
						Real hisMaxSpeed = hisLoco->getMaxSpeedForCondition(other->getBodyModule()->getDamageState());
						if (hisMaxSpeed > 0.05 && hisMaxSpeed < 0.6f*myMaxSpeed)	{
							aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
							return FALSE;
						}
					}
				}
#endif
			}

			//DEBUG_LOG(("Blocked %s, %x, %s\n", getObject()->getTemplate()->getName().str(), getObject(), other->getTemplate()->getName().str()));
			if (m_blockedFrames==0) m_blockedFrames = 1;
			/* A unit a disable holds (EMP, sniped crew, no power) never makes way, whatever its last order
				 says, and a flow route runs straight through it.  Asking it to move does nothing, a second
				 flow route is the same ground, and the turning in front of it kept resetting the ladder's
				 clock: a Crusader nosed into a powerless Laser Crusader for 246 frames.  Skip to the last
				 rung and back out round it now. */
			if (other->isAIHaltedByDisable() && getPath() && getPath()->isFlowFieldPath())
			{
				if (m_rescueUntil == 0 && m_rescueStage < 2)
				{
					m_rescueStage = 2;
					if (m_noProgress < STUCK_REPATH_FRAMES)
						m_noProgress = STUCK_REPATH_FRAMES;
					stuckRescue();
				}
				return FALSE;
			}
			/* A flow route runs through whoever is parked on it: the field knows nothing of units and,
				 unlike a searched path, a flow route never tells the allies on it to move (moveAllies).  One
				 held up on the way by a parked ally asks him, every third of a second it gets nowhere.  Not
				 within the last six cells, where it stops short and takes the spot it has instead (doLocomotor). */
			if (!otherMoving && getPath() && getPath()->isFlowFieldPath()
				&& m_noProgress > STUCK_PRESS_FRAMES && (m_noProgress - 1) % STUCK_PRESS_FRAMES == 0
				&& getObject()->getRelationship(other) == ALLIES
				&& Crowd_remaining(getObject()) > PATHFIND_CELL_SIZE_F * 6.0f
				&& !aiOther->isBusy() && !aiOther->isAttacking()
				&& !other->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
			{
				aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
			}
			if (!needToRotate())
			{
				// If we are already pointing in the right direction, we may be stuck.
				if (!otherMoving)
				{
					// (asking the idle allied blocker to step aside was tried here and reverted:
					// at a group's destination every arriving unit shoved the parked ones, which
					// shoved others - the group milled about and repathed without end)
					//
					/* The crowd model asks again, under the three conditions that revert was missing.  We have
						 to have been held up for a while, so an arrival that clears on its own is left
						 alone; we have to still have somewhere to be, which is what stops the whole thing
						 at a destination where nobody does; and the parked unit has to be the smaller of
						 the two, so a mob of infantry cannot pass a tank around by taking turns to shove
						 it. */
					if (m_crowdQueued > CROWD_FAN_FRAMES * 2
								&& Crowd_remaining(getObject()) > PATHFIND_CELL_SIZE_F * 3.0f
								&& !crowdOutranksMe(other)
								&& !aiOther->isMovingAwayFrom(getObject())
								&& !aiOther->isBusy()
								&& !other->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
					{
						aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
						m_crowdQueued = 0;			// he has been asked; give him time to answer
						return FALSE;
					}
					// Intense logging jba
					// DEBUG_LOG(("Blocked&Stuck !otherMoving\n"));
					/* Not on a flow route: computePath has no patch for one and only clears the flag, so all it
						 did was put the unit in the path queue every other frame, and a unit waiting for a path
						 counts as getting somewhere (updateProgress).  A Microwave nose to nose with a parked
						 Crusader in crowdfill.txt stood 1057 frames that way and the rescue ladder never fired. */
					if (getPath() == NULL || !getPath()->isFlowFieldPath())
						m_isBlockedAndStuck = TRUE;
					return FALSE;
				}

				// See if other is blocked by us.
				if (aiOther->blockedBy(getObject())) 
				{
					if (!aiOther->needToRotate()) 
					{
						// Deadlocked: settled by size and by who is nearer the end of his route, which is
						// the same order the steering used all the way here
						if (crowdOutranksMe(other))
						{
							// get out of his way.
							aiMoveAwayFromUnit(aiOther->getObject(), CMD_FROM_AI);
							//m_isBlockedAndStuck = TRUE;
							// Intense logging jba.
							// DEBUG_LOG(("Blocked&Stuck other is blockedByUs, has higher priority\n"));
						}
					}
				}	
				else 
				{
					// Just wait.
				}
			}	
			else
			{
				// We are rotating, so don't accumulate blocked frames.
				m_blockedFrames = 1;
			}
		}
	}	
	else 
	{
		if (isAiInDeadState()) 
		{
			// Dead infantry get pushed around by crushers.
			if (getObject()->isKindOf(KINDOF_INFANTRY) && other->canCrushOrSquish(getObject(), TEST_SQUISH_ONLY)) 
			{
				return TRUE;
			}
		}

		Coord3D otherPos = *other->getPosition();
		Real dx = getObject()->getPosition()->x - otherPos.x;
		Real dy = getObject()->getPosition()->y - otherPos.y;
		Real curDSqr = dx*dx+dy*dy;
		if (!otherMoving && isIdle() && !getObject()->isKindOf(KINDOF_IMMOBILE) && !other->isKindOf(KINDOF_IMMOBILE) &&
			getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_VEHICLE))
		{
			const Real minSep = nudgeApartDistance(boundingRadii(getObject(), other));
			if (curDSqr < minSep * minSep && getObject()->getID() > other->getID())
			{
				Real nx = 1.0f;
				Real ny = 0.0f;
				const Real dist = sqrtf(curDSqr);
				if (dist > 0.01f)
				{
					nx = dx / dist;
					ny = dy / dist;
				}
				const Real push = std::min<Real>(1.0f, (minSep - dist) * 0.35f);
				Coord3D nudged = *getObject()->getPosition();
				nudged.x += nx * push;
				nudged.y += ny * push;
				if (TheAI->pathfinder()->validMovementPosition(getObject()->getCrusherLevel() > 0, getObject()->getLayer(), m_locomotorSet, &nudged))
				{
					if (TheTerrainLogic)
						nudged.z = TheTerrainLogic->getLayerHeight(nudged.x, nudged.y, getObject()->getLayer());
					getObject()->setPosition(&nudged);
				}
				return FALSE;
			}
		}
		// (a footprint-scaled threshold was tried here and reverted: tanks parked closer than
		// it by the group's own formation kept being pulled apart and never came to rest)
		if (!otherMoving && curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.25f)
		{
			if (this->getCurrentStateID() == AI_BUSY) {
				return false;
			}
			if (getObject()->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
				return false;  // we are doing a special ability.  Shouldn't move at this time.  jba.
			}
			// jba intense debug
			//DEBUG_LOG(("*****Units ended up on top of each other.  Shouldn't happen.\n"));
			// One order per collision at most, and none that leaves a unit where it stands: the
			// other unit's collision runs this too, so moving both from both sides gave each up to
			// two orders a tick, and a spot the pathfinder hands back unchanged repeated forever.
			Bool moved = FALSE;
			if (isIdle()) {
				Coord3D safePosition = *getObject()->getPosition();
				TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &safePosition);
				if (safePosition.x != getObject()->getPosition()->x || safePosition.y != getObject()->getPosition()->y) {
					aiMoveToPosition( &safePosition, CMD_FROM_AI );
					moved = TRUE;
				}
			}
			if (!moved && aiOther->isIdle()) {
				TheAI->pathfinder()->adjustToPossibleDestination(other, aiOther->getLocomotorSet(),
					&otherPos);
				if (otherPos.x != other->getPosition()->x || otherPos.y != other->getPosition()->y) {
					aiOther->aiMoveToPosition( &otherPos, CMD_FROM_AI);
				}
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * See if we can do a quick path without pathfinding.
 */
Bool AIUpdateInterface::canComputeQuickPath( void )
{
	/* Basically, if a unit is moving through the air, we can quick path.  jba. */
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Bool unitIsFlyingThroughTheAir = FALSE;
	if (landBound) {
		unitIsFlyingThroughTheAir = FALSE; // Land bound units never fly.
	}	else {
		if (!isDoingGroundMovement()) {
			// If it can fly, and it isn't moving on the ground, we're flying.
			unitIsFlyingThroughTheAir = TRUE;
		}
	}
	return unitIsFlyingThroughTheAir;
}

//-------------------------------------------------------------------------------------------------
/**
 * Create a quick path.  (Just places the start & end point as the path). jba.
 */
Bool AIUpdateInterface::computeQuickPath( const Coord3D *destination )
{
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination

	
	// First, see if our path already goes to the destination.
	if (m_path) {
		PathNode *closeNode = NULL;
		closeNode = m_path->getLastNode();
		if (closeNode && closeNode->getNextOptimized()==NULL) {
			Real dxSqr = destination->x - closeNode->getPosition()->x;
			dxSqr *= dxSqr;
			Real dySqr = destination->y - closeNode->getPosition()->y;
			dySqr *= dySqr;
			Real dzSqr = destination->z - closeNode->getPosition()->z;
			dzSqr *= dzSqr;
			if (dxSqr+dySqr+dzSqr<0.25f) {
				return TRUE;
			}
		}
	}
	// destroy previous path
	destroyPath();
	if (getObject()->isKindOf(KINDOF_AIRCRAFT) && !getObject()->isKindOf(KINDOF_PROJECTILE)) {	
		m_path = TheAI->pathfinder()->getAircraftPath(getObject(), destination);
	} else {
		m_path = newInstance(Path);
		m_path->prependNode( destination, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = destination->z;
		m_path->prependNode( &pos, getObject()->getLayer() );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());

		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) 
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}


	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to the desired location.
 */
Bool AIUpdateInterface::computePath( PathfindServicesInterface *pathServices, Coord3D *destination )
{

	if (m_isBlockedAndStuck && m_path && m_path->isFlowFieldPath())
	{
		m_isBlockedAndStuck = FALSE;
		setLocomotorGoalPositionOnPath();
		return TRUE;
	}
	if (!m_isBlockedAndStuck)	{
		destroyPath();
	}

	if (canComputeQuickPath())
	{
		return computeQuickPath(destination);
	}
	m_retryPath = false;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.isInRegionNoZ(destination)) {
		// We're going off the map.
		Coord3D pos = *getObject()->getPosition();
		if (!extent.isInRegionNoZ(&pos))	{
			// We're starting off the map.  Since we're off the map, we can't pathfind so just build a path.
			return computeQuickPath(destination);
		}
	}

	// Special case of exit factory. jba.
	if ((m_stateMachine->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH) && canPathThroughUnits()) {
		Bool ok = computeQuickPath(destination);
		if (ok) {
			TheAI->pathfinder()->moveAlliesAwayFromDestination(getObject(), *destination);
			setCanPathThroughUnits(false);
			setGoalPositionClipped(destination, CMD_FROM_AI);
			return ok;
		}
	}

	Path *theNewPath = NULL;
	TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );
	TheAI->pathfinder()->setIgnoreUnderConstruction( getDozerAIInterface() != NULL );

	Coord3D originalDestination = *destination;
	// sanity check - if destination cell is invalid, don't bother pathing

	LocomotorSurfaceTypeMask surfaces = m_locomotorSet.getValidSurfaces();
	if (!m_isFinalGoal && TheAI->pathfinder()->isLinePassable( getObject(), surfaces,
			getObject()->getLayer(), *getObject()->getPosition(), originalDestination, false, true)) {
		// this way out skips the reset at the bottom, and a flag left on would answer for whoever
		// asks the pathfinder next
		TheAI->pathfinder()->setIgnoreUnderConstruction( FALSE );
		TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
		return computeQuickPath(destination);
	}

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(destination);
	if (TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, destinationLayer, m_locomotorSet, destination ) == FALSE)
	{
		theNewPath = NULL;
	}
	else
	{
		// compute a ground-based path
		if (m_isBlockedAndStuck) {
			theNewPath = pathServices->patchPath( getObject(), m_locomotorSet, 
				getPath(), m_isBlockedAndStuck);
		}	else {
			theNewPath = pathServices->findPath( getObject(), m_locomotorSet, getObject()->getPosition(),
				destination);
			if (theNewPath == NULL && TheAI->pathfinder()->isSearchSuspended( getObject()->getID() )) {
				// the queue's cells for this frame ran out inside the search: still waiting, still at
				// the head of the queue, and the search carries on from where it stopped next frame
				TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
				TheAI->pathfinder()->setIgnoreUnderConstruction( FALSE );
				m_waitingForPath = TRUE;
				return FALSE;
			}
		}
	}
	if (theNewPath==NULL && m_path==NULL) {
		Real pathCostFactor = 0.0f;	
		theNewPath = pathServices->findClosestPath( getObject(), m_locomotorSet, getObject()->getPosition(), 
			destination, m_isBlockedAndStuck, pathCostFactor, FALSE );
		m_retryPath = true;
	}
	TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	TheAI->pathfinder()->setIgnoreUnderConstruction( FALSE );
	// after both the direct path and the closest-path fallback: nothing came back, so this unit
	// is not going anywhere this frame.  The count is what says whether a cost change made the
	// search fail rather than merely route differently.
	if (theNewPath == NULL)
		Pathfinder::bumpNoPath();
	m_pathfindFoundNothing = (theNewPath == NULL);
	if (theNewPath) {
		// destroy previous path
		destroyPath();
		m_path = theNewPath;
		if (getCurLocomotor() && getCurLocomotor()->isUltraAccurate()) {
			// Move exactly to the destination.  Normal ground pathfinding moves to a gridded location.
			theNewPath->updateLastNode(&originalDestination);
		}
		setLocomotorGoalPositionOnPath();
		if( !theNewPath->isFlowFieldPath() && !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
			TheAI->pathfinder()->moveAllies(getObject(), theNewPath);
	} else {
		// Keep using the old path.
 		if (m_path && m_isBlockedAndStuck) {
			destroyPath();
			// Stop and wait one second.

			setQueueForPathTime(LOGICFRAMES_PER_GAME_SECOND);
			Coord3D goalPos;
			Object *obj = getObject();
			goalPos = *obj->getPosition();
			TheAI->pathfinder()->snapPosition(obj, &goalPos);
			setFinalPosition(&goalPos);
			setLocomotorGoalNone();

			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
	}
	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	if (m_path)
		return TRUE;

	return FALSE;
}

/** Airborne, and able to fly on: the attack path is a straight line. A truck that happens to pop into the
	* air still needs to pathfind. */
Bool AIUpdateInterface::attackPathFlies( void ) const
{
	return getObject()->isAboveTerrain() && (m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
}

/// the point an attack path is searched towards: the victim, the nearer end of a bridge, or the ground at victimPos
Coord3D AIUpdateInterface::attackPathTarget( const Object *victim, const Coord3D *victimPos ) const
{
	Coord3D target = victim ? *victim->getPosition() : *victimPos;
	if (victim && victim->isKindOf(KINDOF_BRIDGE))
	{
		TBridgeAttackInfo info;
		TheTerrainLogic->getBridgeAttackPoints(victim, &info);
		const Real distSqr1 = ThePartitionManager->getDistanceSquared( getObject(), &info.attackPoint1, FROM_BOUNDINGSPHERE_3D );
		const Real distSqr2 = ThePartitionManager->getDistanceSquared( getObject(), &info.attackPoint2, FROM_BOUNDINGSPHERE_3D );
		target = distSqr2 < distSqr1 ? info.attackPoint2 : info.attackPoint1;
	}
	target.z = TheTerrainLogic->getLayerHeight( target.x, target.y, victim ? victim->getLayer() : LAYER_GROUND );
	return target;
}

/** What computeAttackPath will ask the pathfinder for at this unit's turn in the queue, so the search can
	* run ahead; FALSE when it will ask for something else.  A unit that comes to be in range by then answers
	* without one and the search is thrown away. */
Bool AIUpdateInterface::describeAttackPath( AttackPathRequest &request ) const
{
	if (!m_waitingForPath || !m_isAttackPath || m_isSafePath || m_isApproachPath)
		return FALSE;
	const Object *source = getObject();
	const Weapon *weapon = source->getCurrentWeapon();
	if (!weapon || weapon->isContactWeapon() || attackPathFlies())
		return FALSE;
	request.attacker = source;
	request.locomotorSet = &m_locomotorSet;
	request.victim = TheGameLogic->findObjectByID(m_requestedVictimID);
	request.victimPos = attackPathTarget(request.victim, &m_requestedDestination);
	request.weapon = weapon;
	request.ignoredObstacle = getIgnoredObstacleID();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to attack the current victim.
 */
Bool AIUpdateInterface::computeAttackPath( PathfindServicesInterface *pathServices, const Object *victim, const Coord3D* victimPos )
{
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() for object %d\n", getObject()->getID()));
	// See if it has been too soon.
	if (m_pathTimestamp >= TheGameLogic->getFrame()-(ConvertRetailFrames(2)+1))
	{
		// jba intense debug
		//CRCDEBUG_LOG(("Info - RePathing very quickly %d, %d.\n", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck) 
		{
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_GAME_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
			return TRUE;
		}
	}
	Object* source = getObject();
	if (!victim && !victimPos) 
	{
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - victim is NULL\n"));
		return FALSE;
	}

	Weapon *weapon = source->getCurrentWeapon();
	if (!weapon)
	{
		DEBUG_CRASH(("no weapon in AIUpdateInterface::computeAttackPath"));
		return FALSE;
	}

	// is our weapon within attack range?
	// if so, just return TRUE with no path.
	if (victim != NULL)
	{
		if (weapon->isWithinAttackRange(source, victim))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement() && !victim->isSignificantlyAboveTerrain()) 
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked) 
			{
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - target is in range and visible\n"));
				return TRUE;
			}
			
		}
	}
	else if (victimPos != NULL)
	{
		if (weapon->isWithinAttackRange(source, victimPos))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement()) 
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), NULL, *victimPos);
			}
			if (!viewBlocked) {
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() target pos is in range and visible\n"));
				return TRUE;
			}
		}
	}

	// Contact weapon
	if (weapon->isContactWeapon()) 
	{
		// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
		// has been modified to let it approach the object, so just approach the target position.	jba.
		Coord3D tmp = *victimPos;
		destroyPath();
		if (this->getCurLocomotor()) 
		{
			getCurLocomotor()->setNoSlowDownAsApproachingDest(TRUE);
		}
		Bool ok = computePath(pathServices, &tmp);
		if (m_path==NULL) return false;
		Real dx, dy;
		dx = victimPos->x - m_path->getLastNode()->getPosition()->x;
		dy = victimPos->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*3)) {
			if (m_path) 
			{
				m_path->updateLastNode(victimPos); // jam in the coordinates of the target.
			}
		}
		dx = source->getPosition()->x - m_path->getLastNode()->getPosition()->x;
		dy = source->getPosition()->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F)) {
			// Very short path - we can't get to the goal.
			destroyPath();
			return false;
		}
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() is contact weapon\n"));
		return ok;
	}


	Coord3D localVictimPos = attackPathTarget(victim, victimPos);

	if (attackPathFlies())
	{
		// for now, airborne objects don't pathfind
		// build a trivial one-node path containing destination

		weapon->computeApproachTarget(getObject(), victim, &localVictimPos, 0, localVictimPos);
		//DEBUG_ASSERTCRASH(weapon->isGoalPosWithinAttackRange(getObject(), &localVictimPos, victim, victimPos, NULL),
		//	("position we just calced is not acceptable\n"));
		
		// First, see if our path already goes to the destination.
		if (m_path) 
		{
			PathNode *startNode, *closeNode = NULL;
			startNode = m_path->getFirstNode();
			closeNode = startNode->getNextOptimized();
			if (closeNode && closeNode->getNextOptimized()==NULL) {
				Real dxSqr = localVictimPos.x - closeNode->getPosition()->x;
				dxSqr *= dxSqr;
				Real dySqr = localVictimPos.y - closeNode->getPosition()->y;
				dySqr *= dySqr;
				if (dxSqr+dySqr<0.25f) 
				{
					return TRUE;
				}
			}
		}
		// destroy previous path
		destroyPath();
		m_path = newInstance(Path);
		m_path->prependNode( &localVictimPos, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = localVictimPos.z;
		m_path->prependNode( &pos, LAYER_GROUND );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());
		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) 
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}
	else
	{
		// destroy previous path
		destroyPath();

		TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );

		// compute a ground-based path
		m_path = pathServices->findAttackPath( getObject(), m_locomotorSet, getObject()->getPosition(), 
			victim, &localVictimPos, weapon);
		if (m_path) {
			Coord3D goal = *m_path->getLastNode()->getPosition();
			if (!weapon->isGoalPosWithinAttackRange(getObject(), &goal, victim, &localVictimPos)) {
				// We didn't actually find a path we can attack from. [8/14/2003]
				// If the move is a short distance, just do a find closest path to our current
				// position.  This will unstack us if we are on top of another unit. jba.
				Coord3D objPos = *getObject()->getPosition();
				goal.sub(&objPos);
				if (goal.length()<3*PATHFIND_CELL_SIZE_F) {
					destroyPath();
					TheAI->pathfinder()->adjustDestination(getObject(), m_locomotorSet, &objPos);
					m_path = pathServices->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(), 
								&objPos, false, 0.2f, true );
				}
				if (m_path==NULL) {
					TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
					return false;
				}
			}
			goal = *m_path->getLastNode()->getPosition();
			TheAI->pathfinder()->updateGoal(getObject(), &goal, TheTerrainLogic->getLayerForDestination(&goal));
			if (m_path->getBlockedByAlly()) 
			{
	 			if( !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
					TheAI->pathfinder()->moveAllies(getObject(), m_path);
			}
		}
		TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	}

	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() done\n"));
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Destroy the current path, and set it to NULL
 */
void AIUpdateInterface::destroyPath( void )
{
	// destroy previous path
	if (m_path)
		m_path->deleteInstance();

	m_path = NULL;
	m_waitingForPath = FALSE; // we no longer need it.
	//CRCDEBUG_LOG(("AIUpdateInterface::destroyPath() - m_isAttackPath = FALSE for object %d\n", getObject()->getID()));
	m_isAttackPath = FALSE;
	// the lane belongs to the route, not to the unit: a new route gets a new one, seeded off
	// wherever the unit is standing when it is handed
	m_laneFractionValid = FALSE;
	crowdReleaseCorridor();
	setLocomotorGoalNone();
}

//-------------------------------------------------------------------------------------------------
/** The band was measured against one route and means nothing against another, so it dies with the
		path.  m_crowdSample going back to 0 also clears the "this route has no band" latch, which is
		what stops a unit on a two-cell path from re-probing every frame for the rest of its life. */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::crowdReleaseCorridor( void )
{
	if (m_corridor)
	{
		delete m_corridor;
		m_corridor = NULL;
	}
	m_crowdLatValid = FALSE;
	m_crowdSample = 0;
	m_crowdFit = 0;
	m_crowdQueued = 0;
	m_crowdHoldFrame = 0;
	m_crowdSepSmooth = 0.0f;
	m_crowdCap = 0.0f;
	m_crowdCapValid = FALSE;
	m_crowdAimValid = FALSE;
	m_crowdScan.valid = FALSE;			// a new route looks at its neighbours on its first frame
	/* The backing-out manoeuvre survives the route.  Being wedged is the one thing a new route does
		 not cure - the new one starts in the same hole - and a unit that repaths every second while
		 stuck would throw away the only rule that gets it out, once a second, forever. */

	/* And so does the march.  A route dies for all sorts of reasons that have nothing to do with the
		 group breaking up - the unit was blocked and repathed, an attack move stopped to shoot and
		 started again, the destination moved - and every one of them used to drop the unit out of the
		 crowd model for the rest of its life, because the lane was consumed with the old path and the
		 gate at the top of crowdSteer wants one.  So the slot re-arms itself: the offset is zero
		 because the new route starts under the unit's own tracks, and the per-frame fit takes it back
		 out to its own lane within a few frames.  Only the next order clears it (clearCrowdLane). */
	if (m_crowdLaneOf >= 1)
	{
		m_pendingCrowdLat = 0.0f;
		m_hasPendingCrowdLat = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * Pick where across the route's width this unit rides.
 *
 * The lane has to be handed down by whoever issued the order, and the first version of this
 * measured it here instead, which was worth nothing: a unit's route starts under its own tracks,
 * so its sideways distance from that route is zero and every member of a group came out at 0.5.
 * A group therefore has to say, at order time, where each member sat across the group - see
 * AIGroup::groupMoveToPosition.  A unit ordered on its own has no group to sit across and rides
 * the centre, which is what retail does anyway.
 */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::seedLaneFraction( void )
{
	Bool hadPending = m_hasPendingLane;

	m_laneFraction = m_hasPendingLane ? m_pendingLane : 0.5f;
	m_laneFractionValid = TRUE;
	m_laneHoldFrame = 0;
	m_hasPendingLane = FALSE;

	// the other end of the SHOWLANES trail: a lane handed out at order time is worth nothing if the
	// path arrives after something else has already seeded this unit at the centre.
	if (TheGlobalData->m_showLanes)
	{
		DEBUG_LOG(("SHOWLANES seed: unit %d pending=%d lane=%.2f\n", getObject()->getID(),
			hadPending ? 1 : 0, m_laneFraction));
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * Right of way between two units, decided the same way by both of them.
 *
 * Size first, because a bigger body has less room to be squeezed and shoving it is what wedges a
 * doorway.  Then how much route is left, so the unit nearly there is let out rather than made to
 * wait behind one that has half a map to cross.  The inside of a bend counts as being further along
 * than it is: it is the position with no room, and letting it out first is what lets the rest flow
 * round the corner instead of all four of them arriving at the apex together.  Id last, which
 * decides nothing on the ground but guarantees the two answers are opposites.
 */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::crowdOutranksMe( Object *other ) const
{
	const Object *self = getObject();
	if (other == NULL)
		return FALSE;

	if (Crowd_outranks( other, self ))
		return TRUE;
	if (Crowd_outranks( self, other ))
		return FALSE;

	Real mine = Crowd_remaining( self ) - Crowd_bendBonus( m_corridor, m_crowdSample, m_crowdLat );
	Real his = Crowd_remaining( other );
	const AIUpdateInterface *ai = other->getAIUpdateInterface();
	if (ai != NULL)
		his -= Crowd_bendBonus( ai->getCrowdCorridor(), ai->getCrowdSample(), ai->getCrowdLat() );

	if (fabs( mine - his ) > 1.0f)
		return his < mine;

	return other->getID() < self->getID();
}

//-------------------------------------------------------------------------------------------------
/**
 * Where across the route to drive this frame, and how fast.
 *
 * This is the whole crowd model, and it is one function on purpose: every rule in it reads the
 * same neighbour scan and writes the same two numbers, and the only two numbers the engine's
 * steering will accept are the point to aim at and the speed to aim at it with.  Retail has one
 * reactive rule (a collision, once it has already happened, caps the speed) and consequently a
 * group of twenty crosses a map in single file and stops dead in a doorway.
 *
 * Order matters and is the sandbox's: give way to something bigger coming up behind, then deal with
 * whatever is directly ahead - pass it if there is room, brake if there is not - then spread out,
 * but only while actually held up, then push apart from whoever is too close.  Separation last
 * because it is the smallest correction and has to win the tie; fanning out before it, because a
 * unit that has been stopped for a second wants a different lane and not a nudge.
 */
//-------------------------------------------------------------------------------------------------
/** Somewhere a wedged unit can back out to, or FALSE if it is walled in on every side.
		Sideways first and backwards second: the ground ahead is what it is already failing to drive
		through, and a unit that has been stationary for two seconds is in a hole its own route made.

		`backFirst` reverses that order, and the caller sets it wherever the road has no width - a
		bridge and the ground either side of it.  The riverbank next to an abutment is perfectly valid
		ground to stand on, so the sideways probe finds it, and a unit that backs out onto it has left
		the only queue that leads onto the bridge and has to fight its way back into the funnel.  That
		is the jam at the mouth of a bridge, and it is this function causing it.  Taking the sideways
		candidates away entirely rather than demoting them was measured and is worse: a unit that
		cannot back up either has nowhere left to go and stays wedged for the rest of the battle. */
//-------------------------------------------------------------------------------------------------
static Bool crowdFindEscape( Object *self, const LocomotorSet& locoSet, const Coord2D& tan,
														 Int firstSide, Bool backFirst, Coord3D *out )
{
	const Coord3D *pos = self->getPosition();
	const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
	const Real across = myR * 2.0f + PATHFIND_CELL_SIZE_F;
	const Real behind = myR + PATHFIND_CELL_SIZE_F * 0.5f;
	const Bool crusher = self->getCrusherLevel() > 0;
	const PathfindLayerEnum layer = self->getLayer();

	const Real sx = -tan.y, sy = tan.x;			// left of the route
	for (Int k = 0; k < 4; k++)
	{
		// out and back to the roomier side, out and back the other way, straight out, straight back;
		// on a bridge the last of those is tried first and the sideways three only if it fails
		const Int t = backFirst ? ((k == 0) ? 3 : k - 1) : k;
		const Real side = (t == 1) ? -(Real)firstSide : (Real)firstSide;
		const Real lat = (t < 3) ? across : 0.0f;
		const Real back = (t < 2) ? behind : ((t == 2) ? 0.0f : across);

		Coord3D p;
		p.x = pos->x + sx * lat * side - tan.x * back;
		p.y = pos->y + sy * lat * side - tan.y * back;
		p.z = TheTerrainLogic->getGroundHeight( p.x, p.y );
		if (TheAI->pathfinder()->validMovementPosition( crusher, layer, locoSet, &p ))
		{
			*out = p;
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Is this unit getting anywhere?
 *
 * One test, once a frame, for everything that is trying to drive somewhere - not only for units the
 * crowd model happens to be steering.  It used to live inside crowdSteer, which meant it was only
 * ever asked about a unit that had been handed a lane by a group order, so the computer's armies
 * and every single unit a player ever ordered anywhere were never asked at all.
 *
 * Ground covered against ground asked for, and turning counts as covering ground while the hull is
 * still swinging round towards where it wants to go.  See the comment on the alignment test: any
 * turn at all excuses a tank rocking against a wall, and no turn at all condemns a tank that is
 * simply slow to come about.
 */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::updateProgress( void )
{
	Object *self = getObject();
	const Coord3D *myPos = self->getPosition();
	const Real facing = self->getOrientation();

	const Real dx = myPos->x - m_lastProgressPos.x;
	const Real dy = myPos->y - m_lastProgressPos.y;
	const Real moved = (Real)sqrt( dx * dx + dy * dy );
	const Real turn = normalizeAngle( facing - m_lastProgressAngle );
	const Real turned = (Real)fabs( turn );
	const Bool reversedTurn = turn * m_lastProgressTurn < 0.0f;

	m_lastProgressPos = *myPos;
	m_lastProgressAngle = facing;
	m_lastProgressTurn = turn;

	/* Not trying to go anywhere: nothing to be stuck at.

		 Aircraft are outside this, and the attempt to bring them in is worth recording.  They sit
		 outside the whole movement stack - no pathfinding, no collisions, no crowd, no traffic - so
		 nothing in the game can say whether an aircraft that wants to move is moving.  Opening this
		 gate to them measured 234.4 blocked unit-frames per 1000 against the ground battle's 244.9,
		 with six of eight drill seeds bit-identical and the whole difference in the two where
		 aircraft stalled, and it stayed at 244.9 after every rung of the ladder was closed to them
		 again.  So merely counting them changes the match by a route not traced here.  An aircraft
		 question needs a harness that orders aircraft about, which the drill does not, and until that
		 exists this gate stays shut rather than paying 4.5% of the ground battle for a number nobody
		 can yet act on. */
	if (!isDoingGroundMovement() || getPath() == NULL || isWaitingForPath()
				|| m_curLocomotor == NULL || m_locomotorGoalType != POSITION_ON_PATH)
	{
		m_noProgress = 0;
		m_heldFrames = 0;
		/* Waiting for a route is not getting out: the ladder's own first rung asks for one, and wiping
			 the rung here sent every stuck unit back to it, so nothing past a new route was ever tried.
			 With every ground route a flow field the new route was the old one, and a Microwave wedged
			 in a parked crowd in crowdfill.txt asked for it every two seconds for 50 seconds. */
		if (!isWaitingForPath())
			m_rescueStage = 0;
		return;
	}

	const BodyDamageType damage = self->getBodyModule()->getDamageState();
	Real asked = m_curLocomotor->getMaxSpeedForCondition( damage );
	if (m_desiredSpeed < asked)
		asked = m_desiredSpeed;						// a unit told to go slowly is not a unit going nowhere
	if (asked < ConvertRetailPerFrameRate(0.01f))
	{
		m_noProgress = 0;
		m_heldFrames = 0;
		m_rescueStage = 0;
		return;
	}

	Real turnBar = STUCK_TURN_EPSILON;
	const Real rate = m_curLocomotor->getMaxTurnRate( damage, self );
	if (rate * 0.5f > turnBar)
		turnBar = rate * 0.5f;

	Bool comingAbout = FALSE;
	if (turned >= turnBar)
	{
		// which way the hull is pointing against where the locomotor is being sent
		const Coord3D *myDir = self->getUnitDirectionVector2D();
		const Real gx = m_locomotorGoalData.x - myPos->x;
		const Real gy = m_locomotorGoalData.y - myPos->y;
		const Real gl = (Real)sqrt( gx * gx + gy * gy );
		if (gl > 0.01f)
			comingAbout = ((myDir->x * gx + myDir->y * gy) / gl) < 0.87f;		// more than thirty degrees off
		else
			comingAbout = TRUE;
	}
	/* The soldier trap: a Ranger wedged between parked hulls narrower than his body swings his nose
		 to and fro on the spot, and every swing passed the test above, so the ladder never fired and he
		 stood there for the rest of the match (Tournament Desert).  A turn that reverses last frame's is
		 a swing, not coming about, and a soldier turns on the spot in a frame or two, so one turning
		 without moving is not coming about either.  PathLab --dither, source 6187fe7c.  Soldiers only:
		 a hull weaving in its lane reverses its turn all the time, and on tanks the rule moved
		 nothing measurable (squad30, six seeds), so it is left where the trap is.
		 A hull short of a fifth of its speed that swings back the way it came is in the same trap (a
		 hull weaving in its lane covers more ground than that and never gets here): a Microwave wedged
		 between two parked tanks in crowdfill.txt had its slide aim flip between them every frame,
		 swung 13 degrees to and fro, and stood 1067 frames with the ladder never asked. */
	if (reversedTurn || (self->isKindOf( KINDOF_INFANTRY ) && moved < ConvertRetailPerFrameRate(0.01f)))
		comingAbout = FALSE;
	/* A hull on a flow route held at a standstill by another (doLocomotor) turns with the crowd push
		 and the aim behind it, one way for several frames and then back, so it never reversed in a frame
		 and every swing counted as coming about.  The count never passed five, so neither the stop near
		 the goal nor the ladder further out ever fired: a Rocket Buggy in orbit5.txt turned 5571 degrees
		 on the spot over 885 frames, and a Quad Cannon in orbit2.txt the same just past the stop band. */
	if (m_heldFrames > STUCK_PRESS_FRAMES)
		comingAbout = FALSE;

	if (moved < asked * 0.2f && !comingAbout)
	{
		++m_noProgress;
		// counted from a third of a second on, so the odd frame lost to a collision is not a wedge
		if (m_noProgress > STUCK_PRESS_FRAMES)
			Pathfinder::bumpWedgeFrame( m_noProgress );
	}
	else
	{
		m_noProgress = 0;
		m_rescueStage = 0;
	}

	/* ---- and the other way of getting nowhere: going back and forth ----
		 The test above asks whether the unit moved.  A unit dithering beside a building moves on every
		 single frame, at full speed, and is exactly where it started three seconds later, so that test
		 passes it and no counter anywhere rises.

		 Ground covered against ground gained, over three seconds.  A unit driving somewhere has the
		 two nearly equal; one shuffling has covered several body lengths and gained nothing.  A first
		 attempt measured displacement against the speed asked for instead, which fired fifty times a
		 match on units that were merely slowing down to arrive and caught nothing: the ratio is the
		 discriminator, not the distance.

		 What it does about it is deliberately not "ask for a new route".  Repathing is what dithering
		 is made of - two routes of nearly equal cost round opposite sides of the same building, and a
		 unit that flips between them every time it is asked - so the answer is to get the body out to
		 open ground first and let the route be planned from there.  That is rung three, and this
		 hands the ladder straight to it. */
	const UnsignedInt now = TheGameLogic->getFrame();
	m_ditherTravel += moved;
	if (m_ditherFrame == 0 || now < m_ditherFrame)
	{
		m_ditherFrame = now;
		m_ditherFrom = *myPos;
		m_ditherTravel = 0.0f;
	}
	else if (now - m_ditherFrame >= (UnsignedInt)STUCK_DITHER_FRAMES)
	{
		const Real ddx = myPos->x - m_ditherFrom.x;
		const Real ddy = myPos->y - m_ditherFrom.y;
		const Real net = (Real)sqrt( ddx * ddx + ddy * ddy );
		const Real body = self->getGeometryInfo().getBoundingCircleRadius() * 2.0f;

		/* This counts and does nothing else, on purpose, and the three things it used to do are
			 worth writing down because each of them sounded right.

			 Back the body out to open ground, on the theory that the ground is the problem: fired
			 about fifteen times a match and took blocked unit-frames from 234 to 317 per 1000 and
			 stalled orders from 0.2% to 1.1%.  Reversing a unit that is already going back and forth
			 adds a third direction to the argument and pushes the reversal into whoever is behind it.

			 Then, since dithering is made of changing your mind, stop it being asked: no new route and
			 no lane change for three seconds.  255 per 1000.  Better than reversing and still worse
			 than nothing, because a unit forbidden to change lanes in traffic is a unit queueing.

			 Then the same without the lane half, holding only the route: 245.  Still worse than the 234
			 of leaving it alone.  Three attempts, one direction, so the rule is a counter until
			 somebody has a fourth idea.  What it is worth is knowing the number: about fifteen units a
			 match under the drill drive a long way and gain nothing, and nobody could see that at all
			 before. */
		if (AIUpdate_isDithering( net, m_ditherTravel, body ))
			Pathfinder::bumpDither();

		/* The one case that is acted on: a unit on the ground beside or underneath a bridge its route
			 goes over, shaking on the spot.  It came in beside the ramp rather than onto it and is
			 pressing against the side of the ramp at full throttle for a spot on the deck: it moves
			 every frame, so no count of stuck frames ever rises for it, and it covers too little ground
			 to read as dithering either.  Two of twenty Crusaders over the long bridge on Golden Oasis
			 never got across for that.  A route asked for from where it stands leads it round to the
			 ramp. */
		const Bool shaking = net < body * 0.25f && m_ditherTravel > body;
		if (shaking && self->getLayer() == LAYER_GROUND && m_path != NULL && now >= m_rescueCool)
		{
			for (const PathNode *node = m_path->getFirstNode(); node != NULL; node = node->getNextOptimized())
			{
				const Real dx = node->getPosition()->x - myPos->x;
				const Real dy = node->getPosition()->y - myPos->y;
				if (node->getLayer() > LAYER_GROUND && dx * dx + dy * dy < STUCK_BRIDGE_NEAR * STUCK_BRIDGE_NEAR)
				{
					crowdRepath();
					break;
				}
			}
		}

		m_ditherFrame = now;
		m_ditherFrom = *myPos;
		m_ditherTravel = 0.0f;
	}
}

Bool AIUpdate_crowdScanDue( Bool haveScan, UnsignedInt frame, UnsignedInt id )
{
	if (!haveScan)
		return TRUE;		// a new route or a new order: look now, whatever the frame
	return ((frame + id) % CROWD_SCAN_FRAMES) == 0;
}

Bool AIUpdate_isDithering( Real net, Real travelled, Real bodySize )
{
	if (travelled < bodySize * 2.0f)
		return FALSE;						// barely moved at all: that is the other test's business
	return net < travelled * STUCK_DITHER_RATIO;
}

//-------------------------------------------------------------------------------------------------
/** The rescue ladder.
 *
 * The property this is here to provide: a unit that wants to move and is not moving has something
 * tried on it within a second and a half, and something else every second and a half after that,
 * ending in a rung that always does something and then starting again.  It cannot guarantee that a
 * unit never gets stuck - a unit walled in on four sides by buildings has nowhere to be sent - but
 * it does guarantee that nothing is left sitting there with the game ignoring it.
 *
 * The rungs are in order of how much they disturb: ask for a different route, ask the neighbours to
 * move and stop bouncing off them, back out to open ground.  Each fires once per episode.
 */
//-------------------------------------------------------------------------------------------------
Int AIUpdate_stuckRung( Int noProgressFrames, Int stageDone )
{
	/* The whole of the ladder's timing, as one function with no state in it, so the property it is
		 here to provide can be checked rather than asserted: every rung is reached in order, none is
		 skipped, and past the last one the ladder starts again instead of going quiet. */
	if (stageDone >= 3)
		return (noProgressFrames > STUCK_CYCLE_FRAMES) ? -1 : 0;
	if (noProgressFrames < STUCK_REPATH_FRAMES)
		return 0;
	return stageDone + 1;
}

void AIUpdateInterface::stuckRescue( void )
{
	if (m_rescueUntil > 0)
		return;												// already backing out; rescueSteer is driving

	const Int rung = AIUpdate_stuckRung( m_noProgress, m_rescueStage );
	if (rung == -1)
	{
		// still stuck after the last rung: run the whole ladder again rather than give up on it
		m_noProgress = 0;
		m_rescueStage = 0;
		return;
	}
	if (rung == 0)
		return;

	Object *self = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_rescueCool)
		return;

	if (rung == 1)
	{
		/* Rung one: a different route, from where the unit actually is.  This is the cheapest thing
			 that can possibly help and it covers the two commonest causes at once - a route through
			 something that is never going to move, and a unit that has been shoved inside an obstacle,
			 which the search itself knows how to path out of. */
		m_rescueStage = 1;
		crowdRepath();
		return;
	}

	// nothing above the ground gets here at all: see the gate in updateProgress
	if (!isDoingGroundMovement())
		return;

	if (rung == 2)
	{
		/* Rung two: the neighbours.  Anything of ours standing within a body length is asked to move,
			 and collisions are ignored for a second so the unit can push through the gap that opens
			 instead of bouncing off the edge of it.  This is the engine's own pair of tools, used here
			 in the one place that knows the unit has got nowhere for three seconds. */
		m_rescueStage = 2;
		const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
		const Real range = myR * 3.0f + PATHFIND_CELL_SIZE_F;

		PartitionFilterRelationship		fRel( self, PartitionFilterRelationship::ALLOW_ALLIES );
		PartitionFilterAlive					fAlive;
		PartitionFilterSameMapStatus	fMap( self );
		PartitionFilter *filters[] = { &fRel, &fAlive, &fMap, NULL };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( self, range, FROM_CENTER_2D, filters );
		MemoryPoolObjectHolder hold( iter );

		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == self)
				continue;
			AIUpdateInterface *ai = o->getAI();
			if (ai == NULL || !ai->isDoingGroundMovement() || ai->isBusy())
				continue;
			if (o->testStatus( OBJECT_STATUS_IS_USING_ABILITY ))
				continue;
			ai->aiMoveAwayFromUnit( self, CMD_FROM_AI );
		}

		setIgnoreCollisionTime( LOGICFRAMES_PER_GAME_SECOND );
		m_rescueCool = now + LOGICFRAMES_PER_GAME_SECOND;
		return;
	}

	/* Rung three: get the body out.  Sideways first and backwards second, because the ground ahead
		 is what it is already failing to drive through.  The direction is the one the locomotor is
		 being sent in, which is the route when there is one and the goal when there is not. */
	m_rescueStage = 3;

	Coord2D tan;
	tan.x = m_locomotorGoalData.x - self->getPosition()->x;
	tan.y = m_locomotorGoalData.y - self->getPosition()->y;
	if (tan.length() < 0.01f)
	{
		const Coord3D *myDir = self->getUnitDirectionVector2D();
		tan.x = myDir->x;
		tan.y = myDir->y;
	}
	tan.normalize();

	const Int firstSide = (self->getID() & 1) ? 1 : -1;		// no band here to say which side has room
	if (crowdFindEscape( self, m_locomotorSet, tan, firstSide, FALSE, &m_rescueTo ))
	{
		// and the queue behind has to open up, or we are reversing into it
		crowdAskBehindToBackOff( tan );
		Pathfinder::bumpEscape();
		setIgnoreCollisionTime( LOGICFRAMES_PER_GAME_SECOND );
		m_rescueUntil = now + STUCK_BACKOUT_FRAMES;
		m_noProgress = 0;
	}
	else
	{
		// walled in on every side: the only thing left to change is where it is trying to go
		crowdRepath();
	}
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::rescueSteer( Coord3D& goalPos )
{
	if (m_rescueUntil == 0)
		return FALSE;

	Object *self = getObject();
	const Coord3D *myPos = self->getPosition();
	const Real dx = m_rescueTo.x - myPos->x;
	const Real dy = m_rescueTo.y - myPos->y;
	const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
	const Bool arrived = (Real)sqrt( dx * dx + dy * dy ) < myR + 2.0f;

	if (arrived || TheGameLogic->getFrame() >= m_rescueUntil)
	{
		m_rescueUntil = 0;
		m_rescueCool = TheGameLogic->getFrame() + STUCK_COOL_FRAMES;
		m_noProgress = 0;
		m_rescueStage = 0;
		/* Out of the hole, and standing beside a route that still leads back into it.  Without this
			 the backing out hands the unit straight back to whatever wedged it and the pair of them
			 take turns for the rest of the match. */
		crowdRepath();
		return FALSE;
	}

	goalPos = m_rescueTo;
	goalPos.z = TheTerrainLogic->getGroundHeight( goalPos.x, goalPos.y );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Give up on this route and ask for another one, to the same place, from where the unit actually
		is now.

		Every rule in crowdSteer steers along a route somebody else chose, and there is a case none of
		them can answer: the route leads through a unit that is never going to move.  Sliding sideways
		does not help, braking does not help, and backing out only puts the unit at the end of the
		same route.  The only answer is a different route, and the traffic map has by then been
		stamped with exactly where the jam is, so the new one goes round it.

		It is asked for rather than taken: setting the blocked count past the two seconds
		AIInternalMoveToState already repaths on is how the move state is told, and it is deliberately
		not m_isBlockedAndStuck - that flag patches the old route locally, which is the answer to
		"something is in the way here" and not to "this route is no good".  Plain findPath from the
		current position, which is what the player means by pathfinding again. */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::crowdRepath( void )
{
	Pathfinder::bumpCrowdRepath();
	m_blockedFrames = 2 * LOGICFRAMES_PER_GAME_SECOND + 1;
	m_repathAsked = TRUE;
	m_isBlockedAndStuck = FALSE;
	m_crowdQueued = 0;
	m_noProgress = 0;
	// one drastic thing at a time: the same cooldown that stops a wedged pair rocking forever
	m_rescueCool = TheGameLogic->getFrame() + STUCK_COOL_FRAMES;
}

//-------------------------------------------------------------------------------------------------
/** Ask whoever is queued directly behind us to back off.

		A unit at the head of a jam cannot reverse out of it: the queue behind it is what it would be
		reversing into, and that queue is the reason it has no room to turn either.  So before backing
		out it says so, and the engine's own "get out of my way" order does the rest.  Two bodies
		back, no further: the whole column peeling away for one wedged tank is how a jam turns into a
		rout.  This is the sandbox's jam protocol with the column arithmetic left out - the engine
		already has an order for making room, and it does not need a second one. */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::crowdAskBehindToBackOff( const Coord2D& tan )
{
	Object *self = getObject();
	const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
	const Real range = myR * 4.0f + PATHFIND_CELL_SIZE_F;

	PartitionFilterRelationship		fRel( self, PartitionFilterRelationship::ALLOW_ALLIES );
	PartitionFilterAlive					fAlive;
	PartitionFilterSameMapStatus	fMap( self );
	PartitionFilter *filters[] = { &fRel, &fAlive, &fMap, NULL };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( self, range, FROM_CENTER_2D, filters );
	MemoryPoolObjectHolder hold( iter );

	const Coord3D *myPos = self->getPosition();
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == self)
			continue;
		AIUpdateInterface *ai = o->getAI();
		if (ai == NULL || !ai->isDoingGroundMovement() || ai->isBusy())
			continue;
		if (o->testStatus( OBJECT_STATUS_IS_USING_ABILITY ))
			continue;

		const Coord3D *hp = o->getPosition();
		const Real dx = hp->x - myPos->x;
		const Real dy = hp->y - myPos->y;
		const Real fwd = dx * tan.x + dy * tan.y;
		if (fwd > -myR)
			continue;					// beside us or in front: not what is boxing us in
		const Real side = -dx * tan.y + dy * tan.x;
		const Real hisR = o->getGeometryInfo().getBoundingCircleRadius();
		if (fabs( side ) > myR + hisR)
			continue;					// in the next lane, not behind us

		ai->aiMoveAwayFromUnit( self, CMD_FROM_AI );
	}
}

//-------------------------------------------------------------------------------------------------
Int AIUpdateInterface::takeCrowdLane()
{
	Object *self = getObject();
	Path *path = getPath();
	if (path == NULL || m_curLocomotor == NULL)
		return -1;

	/* Only units that were sent somewhere as a group.  A group order hands every member a lane
		 before the paths exist, and that hand-out is the flag: no lane handed down, no band, and the
		 unit drives retail's centre line.  A unit crossing a map on its own has nobody to share the
		 road with, and the rules below then cost it real time - they are written to resolve traffic,
		 and a single vehicle repositioning inside a firefight is not traffic. */
	if (!m_hasPendingCrowdLat && !m_crowdLatValid)
		return -1;

	/* The band is measured once per route.  m_crowdSample = -1 is the latch for a route too short
		 to have one, without which a unit driving the last two cells of its path re-probes two
		 hundred cells every frame for the rest of its life. */
	if (m_corridor == NULL)
	{
		if (m_crowdSample < 0)
			return -1;
		CrowdCorridor *corr = new CrowdCorridor;
		if (!corr->build( self, m_locomotorSet, path ))
		{
			delete corr;
			m_crowdSample = -1;
			return -1;
		}
		m_corridor = corr;
		m_crowdSample = 0;
		// the lane is not cleared here: destroyPath already did that for a new route, and a save
		// reloaded mid-drive has to come back in the lane it was saved in rather than at the centre
	}

	const Coord3D *myPos = self->getPosition();
	const Int i = m_corridor->nearest( *myPos, m_crowdSample );
	m_crowdSample = i;

	const CrowdCorridor::Sample& here = m_corridor->at( i );

	/* The last cell of the route is arrival, and arrival is not a formation problem.  Only the last
		 cell: standing the rules down over the last four instead - on the theory that a short hop
		 inside a firefight is not a march - measures three times worse (298 blocked unit-frames per
		 1000 against 108).  Short hops are exactly where units are packed tightest. */
	if (m_corridor->length() - here.along < PATHFIND_CELL_SIZE_F)
		return -1;

	if (!m_crowdLatValid)
	{
		/* A unit ordered on its own rides wherever it is already standing, which for a route that
			 starts under its own tracks is the centre line - retail's answer, and the right one.  A
			 unit ordered as part of a group was told where to sit before the path existed. */
		m_crowdLat = m_hasPendingCrowdLat ? m_pendingCrowdLat : m_corridor->latOf( i, *myPos );
		if (!m_hasPendingCrowdLat)
			m_crowdLaneOf = 0;			// and it belongs to no rank, so nothing re-fits it to the road
		m_hasPendingCrowdLat = FALSE;
		m_crowdLatValid = TRUE;
		m_crowdSide = (here.left >= here.right) ? 1 : -1;
	}
	return i;
}

//-------------------------------------------------------------------------------------------------
/** Who is round us is asked every CROWD_SCAN_FRAMES frames, not every frame, offset by id so a
	* group does not all ask on the same one.  The scan was half of what a driving vehicle cost in an
	* 840-unit right click.  Everything the rules do with the answer still runs every frame, so
	* every filter and rate keeps its timing, and the one neighbour that can stop us, the blocker, is
	* re-read live each frame: only which unit it is may be a few frames old.  A new route or a new
	* order always looks on its first frame, so no order waits for the stagger, and a unit that is
	* getting nowhere looks every frame, because a jam is where a stale answer costs. */
Bool AIUpdateInterface::isCrowdScanDue() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_crowdScan.valid && m_crowdScanFrame == now)
		return FALSE;			// taken before the turns began (scanCrowdAhead)
	return m_noProgress > STUCK_PRESS_FRAMES || AIUpdate_crowdScanDue( m_crowdScan.valid, now, (UnsignedInt)getObject()->getID() );
}

//-------------------------------------------------------------------------------------------------
/** The neighbours are read and nothing but this unit's own scan is written, so everybody due looks at
	* once, on the job pool: one after another, the looks were a tenth of the tick of a battle of ten thousand. */
void AIUpdateInterface::scanCrowdAhead()
{
	const Object *self = getObject();
	if (m_corridor == NULL || !m_crowdLatValid || m_curLocomotor == NULL || m_locomotorGoalType != POSITION_ON_PATH
		|| m_path == NULL || m_path->isFlowFieldPath() || self->isKindOf( KINDOF_INFANTRY ))
		return;
	if (isCrowdScanDue())
		scanCrowd( m_corridor->nearest( *self->getPosition(), m_crowdSample ) );
}

//-------------------------------------------------------------------------------------------------
/// what the neighbours ask of us, seen from sample i of the band; into m_crowdScan
void AIUpdateInterface::scanCrowd( Int i )
{
	Object *self = getObject();
	const Coord3D *myPos = self->getPosition();
	const CrowdCorridor::Sample& here = m_corridor->at( i );
	const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
	const Real scanRange = PATHFIND_CELL_SIZE_F * 4.0f + myR;
	const Real lookAhead = PATHFIND_CELL_SIZE_F * (Real)CROWD_LOOKAHEAD_CELLS + myR;

	PartitionFilterRelationship		fRel( self, PartitionFilterRelationship::ALLOW_ALLIES );
	PartitionFilterAlive					fAlive;
	PartitionFilterSameMapStatus	fMap( self );
	// infantry is nobody's traffic (see crowdSteer)
	PartitionFilterRejectByKindOf	fFoot( MAKE_KINDOF_MASK( KINDOF_INFANTRY ), KINDOFMASK_NONE );
	PartitionFilter *filters[] = { &fRel, &fAlive, &fMap, &fFoot, NULL };

	// ponytail: past so many vehicles within four cells the farthest go unread; bodies that cannot share ground do not get there
	enum { CROWD_SCAN_MAX = 128 };
	Object *found[CROWD_SCAN_MAX];
	Real foundDistSqr[CROWD_SCAN_MAX];
	PartitionManager::JobGather gather;
	gather.objects = found;
	gather.distSqr = foundDistSqr;
	gather.capacity = CROWD_SCAN_MAX;
	ThePartitionManager->gatherFromJob( self, scanRange, FROM_CENTER_2D, filters, PLAYERMASK_ALL, gather );

	Real sep = 0.0f;					// how far sideways the crowd is pushing us
	Object *blocker = NULL;		// nearest thing directly in the way
	Real blockerFwd = 0.0f;
	Bool giveWay = FALSE;
	Real giveWayLat = 0.0f;
	Int rank = 0;							// how many held-up neighbours are ahead of us in the queue
	Bool touching = FALSE;		// somebody's body is inside ours right now
	Bool crossing = FALSE;		// somebody outside our lane will reach us if we both keep going
	Object *joiner = NULL;		// somebody coming in from the side who will cross our line
	Real joinerSide = 0.0f;
	Real joinerR = 0.0f;
	Real joinerWhen = 1.0e9f;

	/* Where the traffic in front of us sits across the road, which is the question a pass has to ask
		 and used to not.  A pass aimed a body and a half clear of the unit directly ahead is aimed at
		 whatever is standing beside that unit, and in a pack six wide every such slot is taken: the
		 unit picks one, gets shoved back out of it by the collision push, and queues in the middle of
		 its own group instead of going round the outside of it. */
	enum { CROWD_NEAR_MAX = CROWD_SCAN_NEAR_MAX };
	Real nearLat[CROWD_NEAR_MAX];		// each neighbour's line across the road
	Real nearR[CROWD_NEAR_MAX];
	Int nearCount = 0;
	Real packLo = 0.0f, packHi = 0.0f;		// the outside edges of the whole pack ahead
	Bool packAny = FALSE;

	PhysicsBehavior *myPhys = self->getPhysics();
	Coord3D myVel;
	myVel.zero();
	if (myPhys != NULL)
		myVel = *myPhys->getVelocity();

	// from the last found, the order an iterator hands them out in
	for (Int k = gather.count - 1; k >= 0; --k)
	{
		Object *o = found[k];
		AIUpdateInterface *ai = o->getAI();
		if (ai == NULL || !ai->isDoingGroundMovement())
			continue;

		const Coord3D *hp = o->getPosition();
		const Real dx = hp->x - myPos->x;
		const Real dy = hp->y - myPos->y;
		const Real fwd = dx * here.tan.x + dy * here.tan.y;			// along our route
		const Real side = -dx * here.tan.y + dy * here.tan.x;		// across it, left positive
		const Real hisR = o->getGeometryInfo().getBoundingCircleRadius();
		const Real gap = (Real)sqrt( dx * dx + dy * dy ) - myR - hisR;
		const Real comfort = myR + hisR + CROWD_AIR;

		PhysicsBehavior *hisPhys = o->getPhysics();
		const Bool hisMoving = ai->isMoving() && hisPhys != NULL && hisPhys->getVelocityMagnitude() > ConvertRetailPerFrameRate(0.05f);

		if (gap < 0.0f)
			touching = TRUE;

		/* Somebody joining our road from the side, which is the case braking handles worst: he is not
			 in front of us yet, so nothing slows down, and by the time he is, both of us are in the same
			 square.  Moving over for him costs nothing and turns a queue into a zipper.

			 The test is a real closest approach on the two current courses, not a cone.  Anything looser
			 and a column shuffles sideways for every unit driving vaguely alongside it, which costs more
			 speed than the braking it replaces. */
		if (hisMoving && fabs( side ) > (myR + hisR) * 0.5f && hisPhys != NULL)
		{
			const Coord3D *hv = hisPhys->getVelocity();
			const Real hs = (Real)sqrt( hv->x * hv->x + hv->y * hv->y );
			if (hs > ConvertRetailPerFrameRate(0.01f))
			{
				const Real align = (hv->x * here.tan.x + hv->y * here.tan.y) / hs;
				// a merge comes in at an angle: parallel traffic is the stream itself, head-on is not a merge
				if (align > 0.35f && align < 0.8f)
				{
					const Real rvx = hv->x - myVel.x;
					const Real rvy = hv->y - myVel.y;
					const Real rvv = rvx * rvx + rvy * rvy;
					if (rvv > ConvertRetailPerFrameSquared(1.0e-6f))		// a speed squared
					{
						const Real when = -(dx * rvx + dy * rvy) / rvv;			// frames to closest approach
						if (when >= 0.0f && when < (Real)CROWD_MERGE_FRAMES && when < joinerWhen)
						{
							const Real mx = dx + rvx * when;
							const Real my = dy + rvy * when;
							if ((Real)sqrt( mx * mx + my * my ) < myR + hisR + 0.8f && crowdOutranksMe( o ))
							{
								joiner = o;
								joinerSide = side;
								joinerR = hisR;
								joinerWhen = when;
							}
						}
					}
				}
			}
		}

		/* Push apart from anybody inside the comfort radius, not only from whoever is exactly
			 abreast.  The abreast test was the whole of the separation rule and it is the one case
			 the collision push already handles: two bodies side by side are touching, and physics
			 sorts that out.  What it missed is the case boids is actually for - a neighbour half a
			 body ahead and half a body over, converging - where nothing is touching yet and a foot
			 of lane now is worth a stop later.  Weighted by how far inside the radius it is, squared,
			 so a distant neighbour is nearly free and a close one dominates. */
		if (gap < comfort && comfort > 0.01f)
		{
			/* How much of "away from him" is sideways, which for a unit directly ahead is none of it.
				 That matters: the lane is the only thing this push can move, so a follower nose to tail
				 with the unit in front has nothing to say about which way to steer, and saying
				 something anyway is a column that snakes. */
			const Real dist = (Real)sqrt( dx * dx + dy * dy );
			Real dir;
			if (dist > 0.01f && fabs( side ) > 0.01f)
				dir = -side / dist;
			else if (fabs( fwd ) < myR + hisR)
				dir = (o->getID() < self->getID()) ? -1.0f : 1.0f;	// exactly abreast; somebody has to pick
			else
				dir = 0.0f;

			Real w = (comfort - ((gap > 0.0f) ? gap : 0.0f)) / comfort;
			sep += dir * w * w * comfort;
		}

		/* Something bigger coming up behind in our lane.  It cannot go round us in the room it has
			 and it will not stop, so the courtesy is ours to extend, and extending it costs us a lane
			 rather than a stop. */
		if (!giveWay && hisMoving && fwd < 0.0f && Crowd_outranks( o, self )
					&& fabs( side ) < myR + hisR + CROWD_AIR)
		{
			const Real away = myR + hisR + CROWD_AIR;
			Real dir;
			if (fabs( side ) > 0.01f)
				dir = (side > 0.0f) ? -1.0f : 1.0f;
			else
				dir = (Real)m_crowdSide;
			/* Clear of *his* line, not of wherever we happen to be.  Stepping aside from our own
				 current lane looks the same for one frame and is not the same thing at all: the lane it
				 produces is the input to the next frame's step, so a unit given way to for a second walks
				 itself out to the edge of the band a body width at a time. */
			giveWayLat = m_corridor->latOf( i, *hp ) + dir * away;
			giveWay = TRUE;
		}

		/* Anything abreast or in front, wherever it sits across the road.  This is the set the pass
			 below is aimed clear of, so it is deliberately wider than the "in our way" test under it:
			 the unit two lanes over is not blocking us and is exactly the one we must not aim at. */
		if (fwd > -myR && fwd < lookAhead + hisR)
		{
			const Real hisLatHere = m_corridor->latOf( i, *hp );
			if (nearCount < CROWD_NEAR_MAX)
			{
				nearLat[nearCount] = hisLatHere;
				nearR[nearCount] = hisR;
				++nearCount;
			}
			const Real lo = hisLatHere - hisR;
			const Real hi = hisLatHere + hisR;
			if (!packAny || lo < packLo) packLo = lo;
			if (!packAny || hi > packHi) packHi = hi;
			packAny = TRUE;
		}

		/* Somebody we are closing on who is not in our lane: a crossing, not a queue.  Time to
			 contact rather than distance, so the neighbour drifting across our nose two bodies away
			 counts and the one sitting at the same distance going the same way does not.

			 This eases us off and nothing more.  Letting a crossing unit become the blocker below was
			 tried on 2026-09-04 and is the reason units stopped dead for no visible reason: every rule
			 under `blocker` reads the blocker's speed *along our own route*, which for something
			 crossing us is about zero, so a car passing across our nose was priced exactly like a
			 wreck sitting in our lane and the brake took us to a standstill.  Crossing traffic is what
			 the merge rule above is for; all that is wanted here is a lift off the throttle. */
		if (hisPhys != NULL && fwd > 0.0f && fabs( side ) >= myR + hisR + 1.0f)
		{
			const Coord3D *hv = hisPhys->getVelocity();
			const Real dist = (Real)sqrt( dx * dx + dy * dy );
			if (dist > 0.01f)
			{
				const Real closing = ((myVel.x - hv->x) * dx + (myVel.y - hv->y) * dy) / dist;
				if (closing > ConvertRetailPerFrameRate(0.05f) && gap < closing * (Real)CROWD_TTC_FRAMES)
					crossing = TRUE;
			}
		}

		if (fwd > 0.0f && fwd < lookAhead + hisR && fabs( side ) < myR + hisR + 1.0f)
		{
			if (blocker == NULL || fwd < blockerFwd)
			{
				blocker = o;
				blockerFwd = fwd;		// the rest of what we know about him is read below, every frame
			}
		}

		// our place in the queue, which is how far out we fan when it stops moving
		if (gap < comfort * 2.0f && crowdOutranksMe( o ))
			++rank;
	}

	m_crowdScanFrame = TheGameLogic->getFrame();
	m_crowdScan.valid = TRUE;
	m_crowdScan.sep = sep;
	m_crowdScan.blocker = (blocker != NULL) ? blocker->getID() : INVALID_ID;
	m_crowdScan.joiner = (joiner != NULL) ? joiner->getID() : INVALID_ID;
	m_crowdScan.joinerSide = joinerSide;
	m_crowdScan.joinerR = joinerR;
	m_crowdScan.giveWay = giveWay;
	m_crowdScan.giveWayLat = giveWayLat;
	m_crowdScan.rank = rank;
	m_crowdScan.touching = touching;
	m_crowdScan.crossing = crossing;
	m_crowdScan.nearCount = nearCount;
	for (Int n = 0; n < nearCount; n++)
	{
		m_crowdScan.nearLat[n] = nearLat[n];
		m_crowdScan.nearR[n] = nearR[n];
	}
	m_crowdScan.packAny = packAny;
	m_crowdScan.packLo = packLo;
	m_crowdScan.packHi = packHi;
}

//-------------------------------------------------------------------------------------------------
/// the unit id names if it is still alive: one that has died since the scan is nobody's traffic
static Object *AIUpdate_livingObject( ObjectID id )
{
	Object *obj = (id != INVALID_ID) ? TheGameLogic->findObjectByID( id ) : NULL;
	return (obj != NULL && !obj->isEffectivelyDead()) ? obj : NULL;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::crowdSteer( Coord3D& goalPos, Real& speed )
{
	const Int i = takeCrowdLane();
	if (i < 0)
		return;

	Object *self = getObject();
	const Coord3D *myPos = self->getPosition();
	const CrowdCorridor::Sample& here = m_corridor->at( i );
	const Real myR = self->getGeometryInfo().getBoundingCircleRadius();
	const Real lookAhead = PATHFIND_CELL_SIZE_F * (Real)CROWD_LOOKAHEAD_CELLS + myR;
	const UnsignedInt now = TheGameLogic->getFrame();

	/* Foot soldiers get no band and no traffic rules, on either side of the question.  Infantry walks
		 through infantry - the bodies interpenetrate, retail lets them, and a squad sent across a map
		 is meant to arrive as a squad on one line rather than as a rank spread over sixty feet of
		 road.  Every rule below is written for bodies that cannot share ground: give way, queue,
		 brake, fan out.  Applied to a platoon they are a machine for pulling it apart, which is what a
		 group of riflemen ordered across open ground was visibly doing.  A vehicle does not get the
		 rules for them either (its scan skips them): it drives over them, and braking for a man
		 it is about to walk through is a stop for nothing.

		 What a foot soldier keeps is the wedge rescue.  Returning out of this function for infantry
		 was measured and it is not free: it takes the rescue away with everything else, and stuck
		 units went from 1.3 a match to 16.0.  So the ladder below still runs for him and only the
		 lane is held at nothing. */
	const Bool foot = self->isKindOf( KINDOF_INFANTRY );

	/* How long this unit has been asking to move and not moving is not counted here any more, and
		 neither is the backing out that answers it.  Both live in updateProgress and stuckRescue,
		 which run for every unit that is trying to drive somewhere rather than only for the ones a
		 group order happened to hand a lane to.  All that is left of it here is the courtesy switch:
		 a unit that has got nowhere for a third of a second has already given way, braked and queued,
		 and every one of those is now costing it the speed it needs to push through. */
	const Bool pressing = m_noProgress > STUCK_PRESS_FRAMES;

	//--- one scan, every rule reads it -------------------------------------------------------------
	// a foot soldier reads nobody: he has no lane to hold and nothing on the road is his traffic
	static const CrowdScan NOBODY = { TRUE };
	if (foot)
		m_crowdScan = NOBODY;
	else if (isCrowdScanDue())
	{
		ThePartitionManager->prepareJobGathers();
		scanCrowd( i );
	}

	Real sep = m_crowdScan.sep;
	const Real joinerSide = m_crowdScan.joinerSide;
	const Real joinerR = m_crowdScan.joinerR;
	const Bool giveWay = m_crowdScan.giveWay;
	const Real giveWayLat = m_crowdScan.giveWayLat;
	const Int rank = m_crowdScan.rank;
	const Bool touching = m_crowdScan.touching;
	const Bool crossing = m_crowdScan.crossing;
	const Int nearCount = m_crowdScan.nearCount;
	const Real *nearLat = m_crowdScan.nearLat;
	const Real *nearR = m_crowdScan.nearR;
	const Bool packAny = m_crowdScan.packAny;
	const Real packLo = m_crowdScan.packLo;
	const Real packHi = m_crowdScan.packHi;
	Object *blocker = AIUpdate_livingObject( m_crowdScan.blocker );
	Object *joiner = AIUpdate_livingObject( m_crowdScan.joiner );
	Real blockerFwd = 0.0f;
	Real blockerGap = 0.0f;
	Real blockerSpeed = 0.0f;
	Bool blockerMoving = FALSE;

	// the blocker as he is this frame, which is what the brake and the pass are priced against; one
	// that has left our lane since the scan is not in the way any more
	if (blocker != NULL)
	{
		const Coord3D *hp = blocker->getPosition();
		const Real dx = hp->x - myPos->x;
		const Real dy = hp->y - myPos->y;
		const Real hisR = blocker->getGeometryInfo().getBoundingCircleRadius();
		blockerFwd = dx * here.tan.x + dy * here.tan.y;
		const Real side = -dx * here.tan.y + dy * here.tan.x;
		blockerGap = (Real)sqrt( dx * dx + dy * dy ) - myR - hisR;
		if (!(blockerFwd > 0.0f && blockerFwd < lookAhead + hisR && fabs( side ) < myR + hisR + 1.0f))
			blocker = NULL;
	}
	if (blocker != NULL)
	{
		AIUpdateInterface *ai = blocker->getAI();
		PhysicsBehavior *hisPhys = blocker->getPhysics();
		blockerMoving = ai != NULL && ai->isMoving() && hisPhys != NULL && hisPhys->getVelocityMagnitude() > ConvertRetailPerFrameRate(0.05f);
		blockerSpeed = 0.0f;
		if (hisPhys != NULL)
		{
			const Coord3D *v = hisPhys->getVelocity();
			blockerSpeed = v->x * here.tan.x + v->y * here.tan.y;		// his speed our way, not his speed
			if (blockerSpeed < 0.0f)
				blockerSpeed = 0.0f;
		}
	}

	//--- the rules, in order -----------------------------------------------------------------------
	// nothing was scanned for a foot soldier, so every rule below stands down on its own; the lane is
	// the one thing that has to be said out loud, and it is the middle of the road
	Real lat = foot ? 0.0f : m_crowdLat;

	/* How wide the group is, decided here and not once at the group's feet.  The old answer came from
		 two probes taken where the group was standing when the order was given, and it was then the
		 group's width for the whole trip: a dozen tanks leaving a base through a gate were handed one
		 lane and drove the next thousand feet in single file across open ground, because nothing asked
		 the question a second time.  So what the group hands out is a place in a queue - idx out of of,
		 sorted across - and the number of lanes is worked out every frame from the band at this unit's
		 own sample.  The road decides, sample by sample: the ranks close up going into a doorway and
		 open out again on the far side, and neither of those is a decision anybody makes.

		 The blocking is the group's, unchanged: whoever was left of somebody stays left of them, and
		 the ones sharing a lane follow each other.  It has to be, or the ranks would renumber every
		 time the road changed width and the group would shuffle sideways for the whole drive.

		 A lane taken to pass somebody or to give way outranks the slot while its hold lasts, or the
		 unit would slide back into the blocker it just pulled out around: the hold is the one thing
		 that says "I am not where I belong on purpose". */
	Int laneFit = 0, laneMine = 0;
	if (!foot && now >= m_crowdHoldFrame && m_crowdLaneOf > 1 && m_crowdLaneSpace > 0.001f)
	{
		/* With a deadband, because the raw count is a floor of a measurement that moves sample to
			 sample.  A band a hair over five lanes wide reads five, four, five, four along a perfectly
			 ordinary stretch of road, and every flip renumbers the whole group: half the units are told
			 to move half a lane sideways, then back, for the length of the road.  Widening therefore
			 wants half a lane of room over the rank it is claiming; narrowing takes effect at once,
			 because when the ground is gone it is gone. */
		const Real span = here.left + here.right;
		Int want = Crowd_laneCount( span, m_crowdLaneSpace, m_crowdLaneOf );

		if (m_crowdFit <= 0)
			m_crowdFit = want;
		else if (want < m_crowdFit)
			m_crowdFit = want;
		else if (want > m_crowdFit && span >= ((Real)(want - 1) + 0.5f) * m_crowdLaneSpace)
			m_crowdFit = want;

		laneFit = m_crowdFit;
		laneMine = (m_crowdLaneIdx * laneFit) / m_crowdLaneOf;
		const Real bias = (here.left - here.right) * 0.5f;		// the middle of the ground, not of the route
		lat = bias + ((Real)laneMine - (Real)(laneFit - 1) * 0.5f) * m_crowdLaneSpace;
	}
	Real cap = speed;
	Bool queued = FALSE;
	Bool merged = FALSE;

	if (giveWay && !pressing)
	{
		lat = giveWayLat;
		m_crowdHoldFrame = now + CROWD_HOLD_FRAMES;
	}

	/* Make room for the joiner rather than braking for him, and only for one we would have had to
		 brake for anyway - crowdOutranksMe already asked that question.  A unit that is itself getting
		 nowhere extends no courtesies: it has none to spare. */
	if (joiner != NULL && !pressing)
	{
		const Real shift = myR + joinerR + 0.5f;
		const Real want = lat - ((joinerSide > 0.0f) ? shift : -shift);
		if (fabs( m_corridor->clampLat( i, want ) - want ) < 0.5f)
		{
			lat = want;
			m_crowdHoldFrame = now + CROWD_HOLD_FRAMES;
			merged = TRUE;
		}
	}

	/* Passing is tried whether or not this unit is getting anywhere; only the braking and the
		 courtesies stand down when it is not.  Standing the whole block down under `pressing` was
		 the reason a held-up unit drove into the back of whatever was in front of it and stayed
		 there: at ten frames of no progress it stopped looking for a way round, which is precisely
		 the moment it needs one.  Nothing here costs speed - a pass is a lane, not a stop. */
	if (blocker != NULL)
	{
		if (!crowdOutranksMe( blocker ))
		{
			// we have right of way; he is the one who has to move, and we only avoid rear-ending him
			if (blockerMoving && blockerGap < myR && blockerSpeed < cap && !pressing)
				cap = blockerSpeed;
		}
		else
		{
			const Real hisR = blocker->getGeometryInfo().getBoundingCircleRadius();
			const Real hisLat = m_corridor->latOf( i, *blocker->getPosition() );

			/* Pass on the outside of a bend.  The inside is where the road runs out, and a unit that
				 dives up the inside of a turn to get past somebody arrives at the apex with a wall on
				 one side and the unit it just passed on the other. */
			const Real curv = m_corridor->curvature( i );
			Int first = (fabs( curv ) > 0.08f) ? ((curv > 0.0f) ? -1 : 1) : m_crowdSide;

			/* Go round rather than sit behind, and mean it.  Two gates used to send a unit to the back
				 of a queue that a foot of road either side would have let it out of.

				 The first was the lane hold.  It is there so a lane cannot flap, and a unit that gave way
				 to somebody a second ago is exactly the unit now stuck behind the next one along - the
				 hold was answering "do not change your mind" to a question nobody asked twice.  Once a
				 unit has been queueing for a third of a second, the hold does not get a vote.

				 The second was the clearance.  Six units of air beside the blocker is what a comfortable
				 pass wants, and a road that has five is not a road you queue on: the tight figure is a
				 body and a half of air, which is still a pass and is still wider than the collision push
				 that would otherwise decide it.  Full clearance is tried on both sides before the tight
				 one is tried on either, so the comfortable pass still wins wherever there is room.

				 Between those two comes going round the outside of the whole pack, and the first pass
				 over the candidates takes one only if no neighbour is already sitting on it.  Without
				 that test the road is the only thing consulted, so in a group six abreast the clear slot
				 beside the blocker is another tank and the pass is a swap of positions inside the same
				 knot.  With one unit in front the outside of the pack and the tight pass beside him are
				 the same line, so nothing changes for the ordinary overtake; it is the pack that goes
				 wide.

				 Then the same candidates again with the occupancy test off: refusing every occupied line
				 sounds right and means a unit with nowhere clean to go queues instead of moving into a
				 gap that is about to open.

				 The whole of it - the pack candidates and the occupancy test together - was worth
				 nothing at all while the group was one lane wide, and measured on its own then it cost
				 stuck units.  It pays once the group is as wide as the road: taking it back out again
				 costs 5065.6 blocked unit-frames a match against 4963.8 with it in, over 38 seeds, and
				 twenty-three of those seeds do not notice either way.  It is the pack that goes wide. */
			Bool took = FALSE;
			const Bool retry = m_crowdQueued > CROWD_PASS_RETRY;
			if (now >= m_crowdHoldFrame || retry)
			{
				const Real clearShift = myR + hisR + CROWD_PASS_CLEAR;
				const Real tightShift = myR + hisR + CROWD_PASS_TIGHT;
				const Real outside = myR + CROWD_PASS_TIGHT;

				Real cands[6];
				Int nCand = 0;
				cands[nCand++] = hisLat + (Real)first * clearShift;
				cands[nCand++] = hisLat - (Real)first * clearShift;
				if (packAny)
				{
					cands[nCand++] = (first > 0) ? (packHi + outside) : (packLo - outside);
					cands[nCand++] = (first > 0) ? (packLo - outside) : (packHi + outside);
				}
				cands[nCand++] = hisLat + (Real)first * tightShift;
				cands[nCand++] = hisLat - (Real)first * tightShift;

				for (Int pass = 0; pass < 2 && !took; pass++)
				{
					for (Int c = 0; c < nCand && !took; c++)
					{
						const Real want = cands[c];
						if (fabs( m_corridor->clampLat( i, want ) - want ) >= 0.5f)
							continue;					// the road does not go there

						if (pass == 0)
						{
							Bool taken = FALSE;
							for (Int n = 0; n < nearCount && !taken; n++)
							{
								if ((Real)fabs( nearLat[n] - want ) < myR + nearR[n])
									taken = TRUE;	// somebody is already in it
							}
							if (taken)
								continue;
						}

						lat = want;
						m_crowdSide = (want >= hisLat) ? 1 : -1;
						m_crowdHoldFrame = now + CROWD_HOLD_FRAMES;
						took = TRUE;
					}
				}
			}

			if (!took)
			{
				queued = TRUE;

				/* Brake behind a unit that is going somewhere, and never behind one that is not.
					 A parked ally on the route is not traffic, it is an obstacle, and the engine already
					 knows what to do about obstacles: drive into it, count the blocked frames, repath.
					 Braking short of it instead means the collision never happens, m_blockedFrames never
					 rises, and every piece of retail's stuck machinery sits idle while the column dies
					 politely a metre behind a tank that is never going to move.  That one line was worth
					 16593 blocked unit-frames against a baseline of 507. */
				/* And then only when we are actually going to hit him.  Braking by distance slows the
					 whole march: a unit ten units behind traffic moving at its own speed is not catching
					 anybody up, and pricing that gap costs 60% of the column's speed for nothing.  Closing
					 speed and the time it leaves is the only thing worth reading. */
				/* Aimed at touching him, not at a gap short of him.  Twelve units of air behind the
					 blocker, with a vehicle's throttle then coming back over a second instead of half
					 (the release filter below), was tried once EA's treads and wheels were back, because
					 they stop in a frame and the tank behind nosed into the tail in front.  It did cut
					 the touching: blocked unit-frames over four towncross seeds 13218 with it, 20573
					 without.  But every queue that had to start again behind a stopped tank paid for it,
					 and a bridge is nothing but such a queue: at the same vehicle speed the last of twenty
					 Crusaders over the Kandahar bridge on Golden Oasis came in 7.3 s later on seed 1 (36.6
					 against 29.3 s), the last of the towncross column 9 s later, and the Forgotten Forest
					 trailer column's last Crusader 17 s later. */
				if (blockerMoving && !pressing)
				{
					const Real want = Crowd_brakeSpeed( speed, blockerSpeed, blockerGap, CROWD_BRAKE_FRAMES );
					if (want < cap)
						cap = want;
				}
			}
		}
	}

	if (queued)
		++m_crowdQueued;
	else if (m_crowdQueued > 0)
		--m_crowdQueued;

	/* Queued behind something that is not going anywhere, for the best part of a second, with no
		 way round it.  Everything above has already been tried by now - both sides of the blocker,
		 the outside of the whole pack, the tight pass - so the route itself is the problem, and the
		 sandbox's answer is the one taken here: ask for another one.  It is cheap because it is rare
		 (once every three seconds per unit at the very most) and it is the difference between a
		 column that goes round a wreck and a column that parks behind it. */
	if (m_crowdQueued > CROWD_REPATH_QUEUE && blocker != NULL && !blockerMoving
				&& now >= m_rescueCool && Crowd_remaining( self ) > PATHFIND_CELL_SIZE_F * 3.0f)
	{
		crowdRepath();
	}

	/* Fanning out is only worth anything while stopped.  Doing it all the time is a formation, and
		 a formation held across a map is what drives a group into every obstacle sideways-on; the
		 sandbox spreads out at the back of a jam and closes up again the moment it clears. */
	if (m_crowdQueued > CROWD_FAN_FRAMES && !pressing)
	{
		/* Two bodies off the line is a wide road.  Multiplying by the whole queue rank is how the
			 eighth unit in a jam ends up eighty units into the scenery, still politely queueing. */
		Int step = rank + 1;
		if (step > 2) step = 2;
		const Real target = (Real)m_crowdSide * (2.0f * myR + CROWD_PASS_CLEAR) * (Real)step;
		if (target > lat + 0.1f)
			lat += CROWD_FAN_RATE;
		else if (target < lat - 0.1f)
			lat -= CROWD_FAN_RATE;
	}

	/* Separation goes into the lane and stays there.  Steering with it frame by frame and leaving
		 the lane where it was reads better on paper - a shove is not a decision - and measures worse:
		 3312 blocked unit-frames against 1236 over the same eight seeds.  A shove that is forgotten
		 has to be paid again every frame, and two units abreast in a narrow band spend the whole
		 drive rediscovering each other. */
	/* Through a filter on the way in, though.  The raw push is the sum over whoever happens to be
		 inside the comfort radius this frame, and that set changes every frame: one neighbour drifting
		 in and out of range flips the push by a body width and back again, and the lane - and with it
		 the point the unit is aiming at - shimmers. */
	m_crowdSepSmooth += (sep - m_crowdSepSmooth) * CROWD_SEP_FILTER;
	sep = m_crowdSepSmooth;
	if (sep > CROWD_SEP_STEP) sep = CROWD_SEP_STEP;
	if (sep < -CROWD_SEP_STEP) sep = -CROWD_SEP_STEP;
	lat += ConvertRetailPerFrameRate(sep);		// it accumulates in the lane frame after frame

	/* Everything above chose a lane; this is the only place the unit is allowed to move into one,
		 and never faster than it drives.  Giving way and passing both name a lane a full body width
		 away, and taking it in one frame swings the aim point twenty-odd feet sideways two cells in
		 front of the tracks - which is a turn no tank can make, so the unit stops and rotates on the
		 spot, and by the time it is facing the new lane the rule that asked for it has moved on.  The
		 spinning and the rocking back and forth are both this.  A quarter of forward speed sideways
		 is about twenty degrees of steering, which a tank takes without stopping. */
	const Real laneRate = (speed * 0.25f > CROWD_LANE_RATE_MIN) ? speed * 0.25f : CROWD_LANE_RATE_MIN;
	Real move = m_corridor->clampLat( i, lat ) - m_crowdLat;
	if (move > laneRate) move = laneRate;
	if (move < -laneRate) move = -laneRate;
	m_crowdLat = m_corridor->clampLat( i, m_crowdLat + move );

	/* The gate rule is deliberately not here.  The sandbox holds a unit in the open in front of a
		 one-body-wide doorway whose far side is plugged, so the column jams outside the doorway
		 rather than in it, and that was ported on 2026-09-04 and taken straight back out on the same
		 day.  Two things were wrong with it in this engine and only the first is fixable.  It counted
		 a parked ally as a plug, and units that have arrived stand around near narrow ground all the
		 time, so ordinary traffic was being held for units that were never going to move.  Worse, the
		 hold is a stop, a stop makes m_crowdStuck climb, ten frames of that sets `pressing`, and
		 `pressing` turns the rule off - so the unit lurched forward, stopped, lurched forward, at
		 about three times a second.  A rule whose own failure mode is a stutter has to be measured
		 before it goes in, not after, and this one had never been measured on its own. */

	/* Somebody is going to cross in front of us: lift off, do not stop.  See the scan above for why
		 this is a cap of its own rather than another blocker. */
	if (crossing)
	{
		const Real ease = speed * 0.6f;
		if (ease < cap)
			cap = ease;
	}

	/* No easing off for a bend.  There was a rule here that cut the speed to as little as 55% wherever
		 the route turned within four samples, and the corners of a pathfinder route are everywhere: a
		 quarter of all crowd frames on the choke probe were under it, at an average of two thirds of
		 full speed, and a unit with the road to itself ran at 0.92.  The locomotor already slows for a
		 turn it cannot make.  Taking the rule out brought the last of 20 Crusaders in after 2136 frames
		 instead of 2581, with blocked unit-frames 3965 against 5815 and wedged 2439 against 3890. */

	//--- and finally, the two numbers the locomotor takes ------------------------------------------
	/* How far ahead to steer.  The distance is the old one, two cells and a body; what changed is
		 where it is measured from.  Taking the point at a sample index quantises it: the aim jumped a
		 whole cell forward every time the unit crossed a sample boundary, and on anything but a
		 straight the direction handed to the locomotor stepped with it.  It runs off the unit's own
		 unquantised distance along the route now, and the point is taken between samples, so it slides.

		 Making the distance itself a travel time was tried and reverted.  It cures the same wobble and
		 costs four times the stuck units: on forty maps, 4667 blocked unit-frames a match and 1.4 stuck
		 became 5159 and 5.4, and clamping the horizon where the route bends recovered none of it (29 of
		 39 seeds came back bit-identical).  A point fifty feet up the road is measured against ground
		 fifty feet up the road, and the narrow bit in between is not consulted by anybody.  The chassis
		 difference is dealt with in the aim filter below instead, where being wrong only costs lag. */
	const Real myAlong = m_corridor->alongOf( i, *myPos );
	const Real routeLen = m_corridor->length();

	Real wantAlong = myAlong + lookAhead;
	if (wantAlong > routeLen) wantAlong = routeLen;

	/* The point has to be in front of the unit, and being in front along the route is not the same
		 thing.  A unit shoved sideways out of a queue, or one carried past its own lookahead through a
		 corner, gets handed a point behind its own tracks, and the locomotor turns round and drives at
		 it: that is the rocking back and forth, and at a corner, where the route is already round the
		 bend, it is the rotating on the spot.  Walk forward until the point is ahead. */
	for (;;)
	{
		Real outLat = m_crowdLat;
		const Real leftToRun = routeLen - wantAlong;
		if (leftToRun < CROWD_TAPER_DIST)
			outLat *= leftToRun / CROWD_TAPER_DIST;	// the band closes on the destination, so the group arrives together

		/* Against the narrowest ground between here and there, not against the ground at either end.
			 The unit drives the straight line to this point, and a band that is wide where it is
			 standing and wide where it is aiming can be a body's width in the middle: that line is
			 then through the corner of the building the route went round, and the unit arrives at it
			 sideways and stops.  This is what "they get caught on obstacles" looked like from inside
			 the code. */
		m_corridor->pointAt( wantAlong, m_corridor->clampLatNarrowest( myAlong, wantAlong, outLat ), &goalPos );

		const Real ahead = (goalPos.x - myPos->x) * here.tan.x + (goalPos.y - myPos->y) * here.tan.y;
		if (ahead >= myR || wantAlong >= routeLen)
			break;

		/* A unit thrown fifty billion feet off the map got a route so long that a cell more was the same
			 float, and the match hung here. */
		const Real next = wantAlong + PATHFIND_CELL_SIZE_F;
		if (!(next > wantAlong))
			break;
		wantAlong = (next > routeLen) ? routeLen : next;
	}

	/* ---- and the aim goes through a filter of its own ----
		 Every rule above moves the point a little, the sample the point is taken from hops forward a
		 cell at a time, and the band's own width wobbles: the direction handed to the locomotor is
		 never still, and a locomotor steered at a direction that is never still is a metronome.  So
		 the direction is low-passed and small errors are ignored outright.

		 Only while cruising.  In a jam, behind somebody, giving way, moving over, or when the route
		 genuinely turns hard, the filter opens right up - lag costs more than twitch the moment the
		 unit is actually manoeuvring, and a smoothed answer to "there is a tank in front of you" is
		 the wrong kind of calm. */
	const Real aimDx = goalPos.x - myPos->x;
	const Real aimDy = goalPos.y - myPos->y;
	const Real aimDist = (Real)sqrt( aimDx * aimDx + aimDy * aimDy );
	if (aimDist > 0.01f)
	{
		const Real wantAim = ATan2( aimDy, aimDx );		// the table, not the runtime: this decides a position
		if (!m_crowdAimValid)
		{
			m_crowdAim = wantAim;
			m_crowdAimValid = TRUE;
		}

		const Real err = normalizeAngle( wantAim - m_crowdAim );
		const Bool urgent = pressing || touching || queued || giveWay || merged
												|| (blocker != NULL && blockerGap < myR)
												|| fabs( err ) > 1.0f;

		/* One gain for every chassis, which is not obviously right and is what measured best.  Damping
			 the cruising gain for fast vehicles - the same fraction of the aim distance they eat in half
			 a second - was tried against the sliding steering point below and cost 5172 blocked
			 unit-frames a match and 7.5 units left stuck, against 4918 and 2.0 without it.  Lag on the
			 wheel and a point further up the road fail the same way in the end: both answer where the
			 unit was a moment ago.  The sliding point cured the shake on its own. */
		m_crowdAim = normalizeAngle( m_crowdAim + err * (urgent ? CROWD_AIM_URGENT : CROWD_AIM_CRUISE) );

		if (!urgent && fabs( normalizeAngle( m_crowdAim - self->getOrientation() ) ) < CROWD_AIM_DEAD)
			m_crowdAim = self->getOrientation();		// two degrees is not worth a steering input

		goalPos.x = myPos->x + Cos( m_crowdAim ) * aimDist;
		goalPos.y = myPos->y + Sin( m_crowdAim ) * aimDist;
	}

	goalPos.z = TheTerrainLogic->getGroundHeight( goalPos.x, goalPos.y );

	/* Brake now, come off the brake slowly.  Everything above decides the cap from one frame's worth
		 of neighbours, and that answer is not steady: the blocker slips out of the lookahead cone for
		 a frame, or drifts a foot sideways past the lane test, and the cap goes from his speed to ours
		 and back.  The unit lunges and brakes several times a second, the unit behind reads that speed
		 and does the same harder, and the whole column shunts.  The lane, the sideways push and the
		 aim are all filtered for exactly this reason; the throttle was the one number still handed to
		 the locomotor raw. */
	if (!m_crowdCapValid)
	{
		m_crowdCap = cap;
		m_crowdCapValid = TRUE;
	}
	else
	{
		m_crowdCap = Crowd_releaseCap( m_crowdCap, cap, CROWD_RELEASE_FILTER );
	}

	if (m_crowdCap < speed)
		speed = m_crowdCap;

	if (TheGlobalData->m_showLanes && (now % LOGICFRAMES_PER_SECOND) == 0)	// a debug drawing, paced in wall time
	{
		const char *mode = pressing ? "press" : (giveWay ? "yield" : (merged ? "merge"
											 : (queued ? "brake" : (blocker != NULL ? "pass" : "free"))));
		DEBUG_LOG(("SHOWLANES crowd: unit %d %s sample %d lat %.1f band %.1f/%.1f lane %d/%d of %d queued %d stuck %d rank %d speed %.2f cross %d vel %.2f\n",
			self->getID(), mode, i, m_crowdLat, here.left, here.right, laneMine, laneFit, m_crowdLaneOf,
			m_crowdQueued, m_noProgress, rank, speed, crossing ? 1 : 0,
			self->getPhysics() != NULL ? self->getPhysics()->getVelocityMagnitude() : 0.0f));
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move started.
 */
void AIUpdateInterface::friend_startingMove(void) 
{
	m_movementComplete = FALSE; // we aren't finished moving.
	m_isMoving = TRUE;
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move completed.
 */
void AIUpdateInterface::friend_endingMove()
{
	m_movementComplete = TRUE;
	m_isMoving = FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the jetai to set a specific path.
 */
void AIUpdateInterface::friend_setPath(Path *path)
{
	destroyPath();
	m_path = path;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the guard tunnel network state to set a target object.
 */
void AIUpdateInterface::friend_setGoalObject(Object *obj)
{
	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();
	getStateMachine()->setGoalObject(obj);
	if (locked) {
		getStateMachine()->lock("Friend_setGlobalObject re-locking");
	}
}

//-------------------------------------------------------------------------------------------------
/** Is there a path at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isPathAvailable( const Coord3D *destination ) const
{
	
	// sanity
	if( destination == NULL )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

	return TheAI->pathfinder()->clientSafeQuickDoesPathExist( m_locomotorSet, myPos, destination );

}  // end isPathAvailable

//-------------------------------------------------------------------------------------------------
/** Is there a path (computed using the less accurate but quick method )
	* at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isQuickPathAvailable( const Coord3D *destination ) const
{
	
	// sanity
	if( destination == NULL )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

	return TheAI->pathfinder()->clientSafeQuickDoesPathExistForUI( m_locomotorSet, myPos, destination );

}  // end isQuickPathAvailable




//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isValidLocomotorPosition(const Coord3D* pos) const
{
	return TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, getObject()->getLayer(), m_locomotorSet, pos );
}

static const Real JET_TAXI_NODE_REACHED_DIST = 0.01f;	///< a taxiing jet this close short of a route node has passed it

//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(doLocomotor)
/**
 * Compute drive forces
 */
UpdateSleepTime AIUpdateInterface::doLocomotor( void )
{
	USE_PERF_TIMER(doLocomotor)

	if (getObject()->isKindOf(KINDOF_IMMOBILE))
		return UPDATE_SLEEP_FOREVER;

	chooseGoodLocomotorFromCurrentSet();

	if (m_headOnSeen)
		++m_headOnFrames;
	else
		m_headOnFrames = 0;
	m_headOnSeen = FALSE;

	if (m_isBlocked)
	{
		++m_blockedFrames;
		// this is the only place a blocked unit is counted once per frame rather than once per
		// collision pair, so it is where the traffic-jam number for the headless run comes from
		Pathfinder::bumpBlockedFrame( m_isBlockedAndStuck );

		if (getPath() == NULL || !getPath()->isFlowFieldPath())
		{
			Int trafficRadius = 0;
			Bool trafficCenter = true;
			TheAI->pathfinder()->getRadiusAndCenter(getObject(), trafficRadius, trafficCenter);
			TheAI->pathfinder()->noteTraffic(getObject()->getPosition(), trafficRadius);
		}
	}
	else
	{
		m_blockedFrames = 0;
	}

	if (getPath() != NULL && !getPath()->isFlowFieldPath())
	{
		UnsignedInt stagger = TheGameLogic->getFrame() + (UnsignedInt)getObject()->getID();
		if ((stagger % PF_CLAIM_REFRESH_FRAMES) == 0)
			TheAI->pathfinder()->claimPathTiming(getObject(), getPath());
	}

	/* The lane across the route is taken the first frame the unit drives on a new route, not when
		 the route is built: a path can be handed over several frames ahead of the move actually
		 starting, and the group that ordered it may still be handing out lanes.

		 There is no drift back to the middle.  The first version had one, on the theory that a lane
		 should be a response to traffic and not a permanent kink, and it was the whole reason a
		 group kept collapsing back into single file - it pulled every unit at 0.008 a frame towards
		 the same line.  The taper over the last PF_LANE_TAPER_CELLS closes the band on arrival,
		 which is the only place the spread actually has to go away. */
	if (!m_laneFractionValid && getPath() != NULL)
		seedLaneFraction();

	/* Is this unit getting anywhere, and if not, what is being done about it.  Both run for every
		 unit that is trying to drive somewhere, on every frame, before anything decides where to
		 steer: the answer is what the courtesy rules and the rescue ladder are both hung off. */
	updateProgress();
	stuckRescue();

	const Bool traceWasBlocked = m_isBlocked;	// -tracemove: the flag is cleared on the next line
	const Coord3D tracePos = *getObject()->getPosition();	// -tracemove: where the last whole frame left it
	m_isBlocked = FALSE;
	const Coord2D sideAway = m_sideStep;
	Bool sideStep = m_sideStepSeen;
	m_sideStepSeen = FALSE;
	m_sideStep.x = m_sideStep.y = 0.0f;
	/* A tank on a flow route keeps the hulls it touched for a few frames, fading.  Physics reports a
		 contact only while the unit moves, so one held against a hull touched it every other frame, and
		 between two hulls it touched each in turn: the slide along the hull came and went or changed
		 sides each frame and the tank swung 13 degrees to and fro (HEADLESS JITTER in crowdfill.txt,
		 3128 reversals).  Remembered, the hulls add up to one steady way out. */
	if (getObject()->isKindOf(KINDOF_VEHICLE) && getPath() && getPath()->isFlowFieldPath())
	{
		const Real SIDE_STEP_FADE = 0.8f;
		const Real SIDE_STEP_REMEMBERED = 0.25f;
		m_sideStep.x = sideAway.x * SIDE_STEP_FADE;
		m_sideStep.y = sideAway.y * SIDE_STEP_FADE;
		if (sideAway.x * sideAway.x + sideAway.y * sideAway.y > SIDE_STEP_REMEMBERED * SIDE_STEP_REMEMBERED)
			sideStep = TRUE;
	}

	Bool blocked = m_blockedFrames > 0;
	Bool requiresConstantCalling = TRUE;	// assume the worst.

	if (m_curLocomotor)
	{
		m_curLocomotor->setPhysicsOptions(getObject());

		if (isAiInDeadState() && !m_curLocomotor->getLocomotorWorksWhenDead())
		{
			// now it's over, I'm dead, and I haven't done anything that I want,
			// or, I'm still alive, and there's nothing I want to do
		}
		else
		{
			/* A helicopter flies with its nose on what it is shooting at.  That matters for a gun with
				 no turret of its own, or the Comanche's, which has a turn rate of 0 and only fires along
				 the nose: without this a Comanche passing a target never shot at it.  A weapon on a
				 turret that turns needs no help, and neither does a fixed gun whose target a carried
				 turret is already on: a Helix flies where it likes while its gattling cannon tracks. */
			Coord3D faceTargetPos;
			const Coord3D *faceTarget = NULL;
			Bool fighting = FALSE;	// shooting at something, whether or not the nose has to point at it
			updateWithdrawTarget();
			if (m_curLocomotor->isHelicopter(getObject()))
			{
				Object *target = NULL;
				Bool noseAims;
				WhichTurretType tur = getAimingTurret(&noseAims);
				if (noseAims && tur == TURRET_INVALID)
				{
					target = getCurrentVictim();
				}
				else if (noseAims)
				{
					target = getTurretTargetObject(tur, FALSE);
					if (target == NULL)
						target = getCurrentVictim();
				}
				if (target && !target->isEffectivelyDead())
				{
					fighting = TRUE;
					if (!isCarriedGunOn(target))
					{
						Weapon::aimPointOnBody(getObject(), target, faceTargetPos);
						faceTarget = &faceTargetPos;
					}
				}
				else if (!noseAims)
				{
					// a turret with a limited arc: turn the body only as far as brings its target into the arc
					const Real HEADING_POINT_DIST = 100.0f;	// any distance does; the nose is turned to its bearing
					Object *turretTarget = getTurretTargetObject(tur, FALSE);
					if (turretTarget == NULL)
						turretTarget = getCurrentVictim();
					if (turretTarget && !turretTarget->isEffectivelyDead())
					{
						fighting = TRUE;
						Coord3D aimPoint;
						Weapon::aimPointOnBody(getObject(), turretTarget, aimPoint);
						Real shortfall = getTurretArcShortfall(tur, ThePartitionManager->getRelativeAngle2D(getObject(), &aimPoint));
						if (shortfall != 0.0f)
						{
							Real heading = getObject()->getOrientation() + shortfall;
							faceTargetPos = *getObject()->getPosition();
							faceTargetPos.x += Cos(heading) * HEADING_POINT_DIST;
							faceTargetPos.y += Sin(heading) * HEADING_POINT_DIST;
							faceTarget = &faceTargetPos;
						}
					}
				}
			}

			switch (m_locomotorGoalType)
			{
				case POSITION_EXPLICIT:
					{
						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;
						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(),
							m_locomotorGoalData, 0.0f, speed, &blocked, faceTarget, fighting);
						m_doFinalPosition = FALSE;
					}
					break;

				case POSITION_ON_PATH:
					{	 
						if (!getPath())
						{
							if (m_waitingForPath) 
							{
								return UPDATE_SLEEP_FOREVER;  // Can't move till we get our path.
							}
							DEBUG_LOG(("Dead %d, obj %s %x\n", isAiInDeadState(), getObject()->getTemplate()->getName().str(), getObject()));
#ifdef STATE_MACHINE_DEBUG
							DEBUG_LOG(("Waiting %d, state %s\n", m_waitingForPath, getStateMachine()->getCurrentStateName().str()));
							m_stateMachine->setDebugOutput(1);
#endif
							DEBUG_CRASH(("must have a path here (doLocomotor)"));
							break;
						}
						Coord3D goalPos;
						Real onPathDistToGoal;
						Real bendDist = 0.0f;
						Real bendCos = 1.0f;
						if (!isDoingGroundMovement())
						{
							// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
							// A jet taxiing on its wheels passes a node it stands on, since its last-cell slide
							// (Locomotor::moveTowardsPositionVehicle) puts it exactly there and it would sit there for
							// good, and it plans its stop and its corners from what is left of the route. A tank
							// falling off a bridge or out of a plane keeps EA's flight path.
							Bool taxiingJet = getObject()->isKindOf(KINDOF_AIRCRAFT) && m_curLocomotor->isGroundVehicle(getObject());
							onPathDistToGoal = getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos, taxiingJet ? JET_TAXI_NODE_REACHED_DIST : 0.0f);
							if (taxiingJet)
								onPathDistToGoal = getPath()->computeFlightRouteLeft(getObject()->getPosition(), &bendDist, &bendCos);
						} 
						else 
						{
							// Compute the actual goal position along the path to move towards.  Consider
							// obstacles, and follow the intermediate path points.
							ClosestPointOnPathInfo info;
							CRCDEBUG_LOG(("AIUpdateInterface::doLocomotor() - calling computePointOnPath() for %s\n",
								DescribeObject(getObject()).str()));
							getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
							onPathDistToGoal = info.distAlongPath;
							goalPos = info.posOnPath;
							bendDist = info.bendDist;
							bendCos = info.bendCos;
							// layer is a possible bridge in the path.  Check & set the layer if applicable.
							TheAI->pathfinder()->updateLayer(getObject(), info.layer);
						}
						// updateProgress and the rescue ladder read this as "where the route sends us";
						// setLocomotorGoalPositionOnPath() zeroes it, so without this they measured
						// against the map's origin corner
						m_locomotorGoalData = goalPos;
				 
						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;

						if (getPath()->isFlowFieldPath())
						{
							// held at a standstill by a hull in the way, counted whether it turns or not (updateProgress)
							if (blocked && speed > m_curMaxBlockedSpeed && m_curMaxBlockedSpeed < 0.1f)
								++m_heldFrames;
							else
								m_heldFrames = 0;
							if (blocked && speed > m_curMaxBlockedSpeed)
							{
								speed = m_curMaxBlockedSpeed;
								/* Held up short of a goal somebody stands on or in front of: stop here and take this
									 spot.  The goal it gives up goes back to whoever can still reach it, and the next
									 arrival is handed another cell rather than this one (checkForAdjust).  Counted on
									 no progress as well, since the locomotor puts the blocked count back to 1 every
									 frame it has turned to face its blocker. */
								if (onPathDistToGoal <= PATHFIND_CELL_SIZE_F * 6.0f && m_curMaxBlockedSpeed < 0.1f
									&& (m_blockedFrames >= 12 || m_noProgress > STUCK_PRESS_FRAMES))
								{
									getPath()->updateLastNode(getObject()->getPosition());
									TheAI->pathfinder()->updateGoal(getObject(), getObject()->getPosition(), getObject()->getLayer());
									m_crowdAimValid = FALSE;
									m_crowdSepSmooth = 0.0f;
									speed = 0.0f;
								}
								/* Held up on the way: creep on at a quarter speed, but only along the hull in the
									 way (the slide below), never into it.  It used to creep straight on, and with
									 nothing pushing two live units apart a tank went through a parked one.  From
									 six cells out, where the stop above ends, so no band is left to stall in.  Not
									 with its nose into the hull: there the creep only pressed on it. */
								else if (sideStep && onPathDistToGoal > PATHFIND_CELL_SIZE_F * 6.0f && speed < myMaxSpeed * 0.25f
									&& (m_blockedFrames > 6 || m_noProgress > STUCK_PRESS_FRAMES)
									&& (getObject()->getUnitDirectionVector2D()->x * sideAway.x
										+ getObject()->getUnitDirectionVector2D()->y * sideAway.y >= 0.0f))
								{
									speed = myMaxSpeed * 0.25f;
								}
							}
							else
							{
								blocked = FALSE;
							}
							m_bumpSpeedLimit = FAST_AS_POSSIBLE;

							const Bool onBridge = (getObject()->getLayer() > LAYER_GROUND);
							if (!onBridge && TheGameLogic && (TheGameLogic->getFrame() % 10u) == 0u && onPathDistToGoal > PATHFIND_CELL_SIZE_F * 5.0f)
								m_addsToCongestion = TRUE;
							if (!onBridge && getObject()->isKindOf(KINDOF_VEHICLE) && onPathDistToGoal > PATHFIND_CELL_SIZE_F * 3.0f)
							{
								const Coord3D *here = getObject()->getPosition();
								Real vx = goalPos.x - here->x;
								Real vy = goalPos.y - here->y;
								Real vLen = sqrtf(vx * vx + vy * vy);
								if (vLen > 1.0f)
								{
									const Real fwdX = vx / vLen;
									const Real fwdY = vy / vLen;
									const Real perpX = -fwdY;
									const Real perpY = fwdX;

									m_crowdSepSmooth *= 0.88f;
									if (sideStep)
									{
										const Real sLen = sqrtf(sideAway.x * sideAway.x + sideAway.y * sideAway.y);
										if (sLen > 0.01f)
										{
											const Real snx = sideAway.x / sLen;
											const Real sny = sideAway.y / sLen;
											Real lat = snx * perpX + sny * perpY;
											if (blocked && fabsf(lat) < 0.20f)
												lat = (getObject()->getID() & 1) ? 0.50f : -0.50f;
											const Real addGain = blocked ? 0.25f : 0.08f;
											const Real maxLat = blocked ? 0.60f : 0.22f;
											m_crowdSepSmooth += lat * addGain;
											if (m_crowdSepSmooth > maxLat)
												m_crowdSepSmooth = maxLat;
											else if (m_crowdSepSmooth < -maxLat)
												m_crowdSepSmooth = -maxLat;
										}
									}

									if (fabsf(m_crowdSepSmooth) > 0.03f)
									{
										const Real pushScale = vLen * 0.95f;
										Coord3D cand;
										cand.x = here->x + vx + perpX * m_crowdSepSmooth * pushScale;
										cand.y = here->y + vy + perpY * m_crowdSepSmooth * pushScale;
										cand.z = goalPos.z;
										if (TheAI->pathfinder()->validMovementPosition(getObject()->getCrusherLevel() > 0, getObject()->getLayer(), m_locomotorSet, &cand))
										{
											vx = cand.x - here->x;
											vy = cand.y - here->y;
											vLen = sqrtf(vx * vx + vy * vy);
										}
										else
										{
											m_crowdSepSmooth *= -0.5f;
										}
									}

									const Real targetAngle = WWMath::Atan2(vy, vx);
									if (!m_crowdAimValid)
									{
										m_crowdAim = targetAngle;
										m_crowdAimValid = TRUE;
									}
									else
									{
										Real diff = normalizeAngle(targetAngle - m_crowdAim);
										const Real kMaxStep = 0.14f;
										Real step = diff * 0.30f;
										if (step > kMaxStep)
											step = kMaxStep;
										else if (step < -kMaxStep)
											step = -kMaxStep;
										m_crowdAim = normalizeAngle(m_crowdAim + step);
									}
									goalPos.x = here->x + Cos(m_crowdAim) * vLen;
									goalPos.y = here->y + Sin(m_crowdAim) * vLen;
								}
							}
							else
							{
								m_crowdAimValid = FALSE;
								m_crowdSepSmooth = 0.0f;
							}
						}
						else if (blocked && speed>m_curMaxBlockedSpeed) 
						{
							speed = m_curMaxBlockedSpeed;
							/* The bump limit used to shrink by 5% every frame of contact and never grow while
								 contact lasted, so once a blocker had stood still for a moment it sat at zero: the
								 tank in front drove off at full speed and the one touching it stayed parked until
								 the bodies came apart, then crept back up from a fifth of its speed. Traced on a
								 Crusader, 17 frames at a limit of 0.000 while the speed it was allowed rose from
								 0.02 to 0.55. It now recovers towards what the blocker allows, the same way it
								 recovers out of contact, and drives at 95% of it so the gap still opens. */
							if (m_bumpSpeedLimit>speed) {
								m_bumpSpeedLimit = speed;
							} else {
								if (m_bumpSpeedLimit<speed*0.2f) {
									m_bumpSpeedLimit = speed*0.2f;
								}
								m_bumpSpeedLimit *= BUMP_RECOVERY;
								if (m_bumpSpeedLimit>speed) {
									m_bumpSpeedLimit = speed;
								}
							}
							speed = m_bumpSpeedLimit * 0.95f;
						} 
						else 
						{
							blocked = FALSE;
							if (m_bumpSpeedLimit<FAST_AS_POSSIBLE) {
								if (m_bumpSpeedLimit<speed*0.2f) {
									m_bumpSpeedLimit = speed*0.2f;
								}
								m_bumpSpeedLimit *= BUMP_RECOVERY;
							}
							if (speed>m_bumpSpeedLimit) {
								speed = m_bumpSpeedLimit;
							}
						}

						/* A unit backing out of somewhere is not following its route this frame, and
							 nothing else may touch the point it is being sent to.  This is the one rung of
							 the rescue ladder that has to steer rather than ask, and it is here rather than
							 inside the crowd model because being wedged is not a crowd problem.  A flow route
							 backs out the same: skipped, the rung that sends it never ended and the ladder,
							 which waits on it, went quiet for the rest of the match. */
						if (!rescueSteer(goalPos) && !getPath()->isFlowFieldPath() && isDoingGroundMovement())
							crowdSteer(goalPos, speed);

						/* A soldier touching a vehicle (processCollision): walk along its side, never into it.  A
							 tank on a flow route does the same against another hull while it drives, short of the
							 stop band.  Held at a standstill it keeps its aim instead: sliding there only turned it
							 on the spot toward a side that changed with every contact, and in the stop band the
							 slide kept arrivals swinging so they never settled (HEADLESS JITTER, crowdfill.txt). */
						if (sideStep && (!getObject()->isKindOf(KINDOF_VEHICLE)
							|| (getPath()->isFlowFieldPath() && speed > 0.0f && onPathDistToGoal > PATHFIND_CELL_SIZE_F * 6.0f)))
						{
							const Real len = sqrtf(sideAway.x*sideAway.x + sideAway.y*sideAway.y);
							const Coord3D *here = getObject()->getPosition();
							Real gx = goalPos.x - here->x;
							Real gy = goalPos.y - here->y;
							const Real dist = sqrtf(gx*gx + gy*gy);
							if (len > 0.01f && dist > 0.01f)
							{
								const Real nx = sideAway.x / len;
								const Real ny = sideAway.y / len;
								const Real into = gx*nx + gy*ny;
								if (into < 0.0f)
								{
									gx -= into*nx;
									gy -= into*ny;
									Real t = sqrtf(gx*gx + gy*gy);
									if (t < 0.1f*dist)
									{
										// dead against the hull: pick a side by ID, the same one every frame
										const Real side = (getObject()->getID() & 1) ? 1.0f : -1.0f;
										gx = -ny*side;
										gy = nx*side;
										t = 1.0f;
									}
									goalPos.x = here->x + gx*dist/t;
									goalPos.y = here->y + gy*dist/t;
								}
								/* and half a step out from it, so a tank coming past moves him over rather than
									 driving through him: with the slide alone a soldier and a tank going the same way
									 overlapped 31% more often than before in squad30.txt, with this 22% less.  Not a
								 tank: half a step out aimed it back off the hull, against its route, every frame
								 it touched one, which doubled the swing */
								if (!getObject()->isKindOf(KINDOF_VEHICLE))
								{
									goalPos.x += nx*dist*0.5f;
									goalPos.y += ny*dist*0.5f;
								}
							}
						}

						m_doFinalPosition = FALSE;
						const Real distToGoal = onPathDistToGoal+getPathExtraDistance();
						if (mayHoldDrive())
						{
							const HeldDrive drive = { TheGameLogic->getFrame(), goalPos, distToGoal, speed, blocked, traceWasBlocked, tracePos };
							m_heldDrive = drive;
							return UPDATE_SLEEP_NONE;
						}
						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(), goalPos,
							distToGoal, speed, &blocked, faceTarget, fighting, bendDist, bendCos);
					}
					break;

				case ANGLE:
					{
						m_curLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
						m_doFinalPosition = FALSE;
					}
					break;

				case NONE:
					{
						if (m_doFinalPosition) 
						{
							Coord3D pos = *getObject()->getPosition();
							Bool onGround = !getObject()->isAboveTerrain() && getObject()->getLayer() == LAYER_GROUND;
							Real dx = m_finalPosition.x - pos.x;
							Real dy = m_finalPosition.y - pos.y;
							Real dSqr = dx*dx+dy*dy;
							const Real DARN_CLOSE = 0.25f;
							if (dSqr < DARN_CLOSE) 
							{
								m_doFinalPosition = FALSE; 
								if (onGround)
									m_finalPosition.z = TheTerrainLogic->getGroundHeight( m_finalPosition.x, m_finalPosition.y );
								else
									m_finalPosition.z = pos.z;
								getObject()->setPosition(&m_finalPosition);
							} 
							else 
							{
								Real dist = sqrtf(dSqr);
								if (dist<1) dist = 1;
								pos.x += 2*PATHFIND_CELL_SIZE_F*dx/(dist*LOGICFRAMES_PER_GAME_SECOND);
								pos.y += 2*PATHFIND_CELL_SIZE_F*dy/(dist*LOGICFRAMES_PER_GAME_SECOND);
								if (onGround)
									pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
								getObject()->setPosition(&pos);
							}
						}
						requiresConstantCalling = m_curLocomotor->locoUpdate_maintainCurrentPosition(getObject());
					}
					break;
			}
		}
		
		finishDrive(blocked, tracePos, traceWasBlocked);
	}

	if (m_curLocomotor != NULL
			&& m_locomotorGoalType == NONE
			&& m_doFinalPosition == FALSE
			&& m_isBlocked == FALSE
			&& requiresConstantCalling == FALSE)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	else
	{
		return UPDATE_SLEEP_NONE;
	}

}

//-------------------------------------------------------------------------------------------------
/// what a drive leaves behind for the next frame, once the locomotor has said whether the unit is still blocked
void AIUpdateInterface::finishDrive(Bool blocked, const Coord3D &posBefore, Bool wasBlocked)
{
	// a repath asked for this frame is carried in m_blockedFrames; clamping it here threw it away
	// before the move state could read it
	if (!blocked && m_blockedFrames>1 && !m_repathAsked)
	{
		m_blockedFrames = 1;
	}
	m_repathAsked = FALSE;

	// After our movement for the frame, update our AirborneTarget flag.
	if(getObject()->getHeightAboveTerrain() > m_curLocomotor->getAirborneTargetingHeight() )
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
	else
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );

	// before the ceiling is thrown away for the frame - it is the value the trace is about
	AIUpdate_traceMove( getObject(), posBefore, wasBlocked, m_blockedFrames,
		m_desiredSpeed,
		m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState()),
		m_curMaxBlockedSpeed, m_bumpSpeedLimit, isWaitingForPath(), getPath() != NULL,
		m_isBlockedAndStuck );

	m_curMaxBlockedSpeed = FAST_AS_POSSIBLE;
}

//-------------------------------------------------------------------------------------------------
/** The drive itself, the turn towards the goal and the push, asks nothing of the units around: a soldier or a
	* vehicle on the ground leaves it to his physics, which has its turn later in the same frame and runs on the
	* job pool (PhysicsBehavior::runAhead). Everybody has decided by then, so nobody sees half a crowd turned. */
Bool AIUpdateInterface::mayHoldDrive() const
{
	const PhysicsBehavior *physics = getObject()->getPhysics();
	return physics != NULL && !physics->isRailroad() && physics->isTurnToCome()
		&& isDoingGroundMovement() && mayRunHeldDriveInJob();
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::mayRunHeldDriveInJob() const
{
	const Object *obj = getObject();
	if (m_curLocomotor == NULL || obj->getLayer() != LAYER_GROUND || obj->getContainedBy() != NULL
		|| obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_PROJECTILE))
		return FALSE;
	return m_curLocomotor->getBehaviorZ() == Z_NO_Z_MOTIVE_FORCE
		&& (m_curLocomotor->getAppearance() == LOCO_LEGS_TWO || m_curLocomotor->isGroundDrive());
}

//-------------------------------------------------------------------------------------------------
/** A march on which nothing is about to happen: along a flow route with a good stretch of it still to go and
	* the points to steer by at hand, no target looked for this frame, no order, crate or rescue waiting.  All its
	* update touches is this unit, so a job may run it (runAhead). */
Bool AIUpdateInterface::isMarchUneventful()
{
	const Real STRETCH_AHEAD = PATHFIND_CELL_SIZE_F * 10.0f;	// past every rule of arrival, the first of them six cells out
	const Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();

	// ponytail: a subclass's update does more than this one's, so its march takes its turn; Humvees and their like can join once their classes are read through
	if (typeid(*this) != typeid(AIUpdateInterface))
		return FALSE;
	if (m_path == NULL || m_isAiDead || m_movementComplete || m_isBlockedAndStuck || m_queueForPathFrame != 0
		|| m_crateCreated != INVALID_ID || m_withdrawTargetID != INVALID_ID || !m_ordersAfterExit.empty())
		return FALSE;
	if (m_rescueUntil != 0 || m_rescueStage != 0 || m_noProgress + 1 >= STUCK_REPATH_FRAMES)
		return FALSE;
	if (obj->isEffectivelyDead() || obj->getDisabledFlags().any() || obj->isKindOf(KINDOF_IMMOBILE))
		return FALSE;

	const Coord3D *goal = m_path->getLastNode()->getPosition();
	if (sqr(goal->x - pos->x) + sqr(goal->y - pos->y) < sqr(STRETCH_AHEAD) || !m_path->hasFlowPointsAtHand(*pos, STRETCH_AHEAD))
		return FALSE;
	return mayHoldDrive()
		&& TheAI->pathfinder()->chooseBestLocomotorForPosition(obj->getLayer(), &m_locomotorSet, pos) == m_curLocomotor
		&& getStateMachine()->marchesOnThisFrame(TheGameLogic->getFrame());
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::runAhead()
{
	if (!isMarchUneventful())
		return;
	m_isInUpdate = TRUE;
	decide();
	act();
	m_isInUpdate = FALSE;
	noteRunAhead();
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasHeldDrive() const
{
	return m_heldDrive.frame == TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/// a unit carried off since it decided stays as its carrier put it; one whose locomotor changed drives on the new one
void AIUpdateInterface::runHeldDrive()
{
	m_heldDrive.frame = FOREVER;
	if (m_curLocomotor == NULL)
		return;
	Bool blocked = m_heldDrive.blocked;
	if (getObject()->getContainedBy() == NULL)
		m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(), m_heldDrive.goalPos, m_heldDrive.distToGoal, m_heldDrive.speed, &blocked);
	finishDrive(blocked, m_heldDrive.posBefore, m_heldDrive.wasBlocked);
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionOnPath()
{
	m_locomotorGoalType = POSITION_ON_PATH;
	m_locomotorGoalData.zero();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionExplicit(const Coord3D& newPos)
{
	m_locomotorGoalType = POSITION_EXPLICIT;
	m_locomotorGoalData = newPos;
#ifdef _DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalPositionExplicit"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalOrientation(Real angle)
{
	m_locomotorGoalType = ANGLE;
	m_locomotorGoalData.x = angle;
#ifdef _DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalOrientation"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalNone()
{
	m_locomotorGoalType = NONE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isDoingGroundMovement(void) const
{
  
  if (getObject()->isDisabledByType( DISABLED_UNMANNED ) 
   && getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
  {
    return TRUE; // an unmanned helicopter gets grounded, eventually.
  }

	if (m_locomotorSet.getValidSurfaces() == LOCOMOTORSURFACE_AIR) 
	{
		return FALSE;  // air only loco.
	}

	if (m_curLocomotor == NULL) 
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	// Cur loco is air, so not ground.
	if (m_curLocomotor->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) 
	{
		return FALSE; 
	}

	// We are held, so not moving on ground.
	if( getObject()->isDisabledByType( DISABLED_HELD ) ) 
	{
		return FALSE;
	}

	// if we're airborne and "allowed to fall", we are probably deliberately in midair
	// due to rappel or accident...
	const PhysicsBehavior* physics = getObject()->getPhysics();
	if (getObject()->isAboveTerrain() && physics != NULL && physics->getAllowToFall())
	{
		return FALSE;
	}

	// After all exceptions, we must be doing ground movement.
	//DEBUG_ASSERTLOG(getObject()->isSignificantlyAboveTerrain(), ("Object %s is significantly airborne but also doing ground movement. What?\n",getObject()->getTemplate()->getName().str()));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Some aircraft (comanche in particular, which hover) shouldn't stack destinations.
Others, like missles, should stack destinations.  AdjustDestination in pathfinder unstacks
destinations, and this routine identifies non-ground units that should unstack. */

Bool AIUpdateInterface::isAircraftThatAdjustsDestination(void) const
{
	if (m_curLocomotor == NULL) 
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	if (m_curLocomotor->getAppearance() == LOCO_HOVER) 
	{
		return TRUE;	// Hover adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_WINGS)
	{
		return TRUE; // wings adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_THRUST)
	{
		return FALSE; // thrust doesn't adjust.
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal() const
{
	Bool treatAsAircraft = !isDoingGroundMovement();
	if (getPathExtraDistance() > PATHFIND_CLOSE_ENOUGH) 
	{
		// We are following a waypoint or other multiple point path, so use the "easy" success criteria.
		treatAsAircraft = TRUE;
	}
	if (m_curLocomotor && m_curLocomotor->getAppearance() == LOCO_HOVER) 
	{
		// Hovercrafts are very sloppy.  So use aircraft tests for distance to goal.  jba.
		treatAsAircraft = TRUE;
	}
	return treatAsAircraft;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::getLocomotorDistanceToGoal() 
{
	switch (m_locomotorGoalType)
	{
		case POSITION_EXPLICIT:
			DEBUG_CRASH(("not yet implemented"));
			return 0.0f;

		case POSITION_ON_PATH:
			if (!getPath()) 
			{
				DEBUG_CRASH(("must have a path here (getLocomotorDistanceToGoal)"));
				return 0.0f;
			}
			else if (!m_curLocomotor) 
			{
				//DEBUG_LOG(("no locomotor here, so no dist. (this is ok.)\n"));
				return 0.0f;
			}	
			else if( m_curLocomotor->isCloseEnoughDist3D() || getObject()->isKindOf(KINDOF_PROJECTILE))
			{
				const Object *me = getObject();
				const Coord3D *dest = getGoalPosition();
				if (m_path->getLastNode()) {
					dest = m_path->getLastNode()->getPosition();
				}
				Real distance = ThePartitionManager->getDistanceSquared( me, dest, FROM_CENTER_3D );
				return sqrt( distance );// Other paths return dots of normalized vectors, so one sqrt ain't so bad
			}
			else 
			{
				Coord3D goalPos;
				Bool treatAsAircraft = getTreatAsAircraftForLocoDistToGoal();
				Real dist;
				if (treatAsAircraft) 
				{
					// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
					dist =  getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos);
				}	else {
					// Ground based locomotor.
					ClosestPointOnPathInfo info;
					CRCDEBUG_LOG(("AIUpdateInterface::getLocomotorDistanceToGoal() - calling computePointOnPath() for object %d\n", getObject()->getID()));
					getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
					goalPos = info.posOnPath;	 
					dist = info.distAlongPath;
				}
				if (m_path->getLastNode()) {
					goalPos = *m_path->getLastNode()->getPosition();
				}
				// We are trying to get to goal.  So, 
				// If the actual distance is farther, then use the actual distance so we get there.
				Real dx = goalPos.x - getObject()->getPosition()->x;
				Real dy = goalPos.y - getObject()->getPosition()->y;
				Real distSqr = dx*dx + dy*dy;
				
				if (treatAsAircraft) 
				{
					if (sqr(dist) > distSqr) 
					{
						return sqrt(distSqr);
					}
					else
					{
						return dist; 
					}
				}

				if (dist<PATHFIND_CELL_SIZE_F || sqr(dist) < distSqr)
					return sqrtf(distSqr);
				else
					return dist;			 

			}

		case ANGLE:
		case NONE:
			// If it isn't a positional goal, we are there already.
			return 0.0f;
	}

	return 0.0f;
}
 

/**
 * Catch up with the rest of the team.
 */
void AIUpdateInterface::joinTeam( void )
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(NULL);
	Object *obj = getObject();
	Object *other = NULL;
	Team *team = obj->getTeam();
	for (DLINK_ITERATOR<Object> iter = team->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *anObj = iter.cur();
		if (!anObj) 
		{
			continue;
		}
		if (obj == anObj) 
		{
			// it's us.
			continue;
		}	
		else if (anObj->getAI()) 
		{
			if( !anObj->isDisabledByType( DISABLED_HELD ) ) 
			{
				other = anObj;
				break;
			}
		}
	}
	if (other) {
		AIUpdateInterface* ai = other->getAI();
		if (ai->isIdle()) {
			aiMoveToPosition(other->getPosition(), CMD_FROM_AI);
			return;
		}
		if (ai->getGoalObject()) {
			getStateMachine()->setGoalObject(ai->getGoalObject());
		} else {
			getStateMachine()->setGoalPosition(ai->getGoalPosition());
		}
		// a team on a waypoint path is followed along the same path; without it the copied state has no
		// waypoint to start from
		if (ai->getStateMachine()->getGoalWaypoint())
			getStateMachine()->setGoalWaypoint(ai->getStateMachine()->getGoalWaypoint());
		StateID	state = ai->getCurrentStateID();
		setLastCommandSource( CMD_FROM_AI );
		// Match the state.
		getStateMachine()->setState( state );
	}

}  // end joinTeam

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAllowedToRespondToAiCommands(const AICommandParms* parms) const
{
	// the dead don't listen very well
	// (unless they are seeking to feed on the brains of the living)
	// [urrr, need brains]
	if (getObject()->isEffectivelyDead())
		return FALSE;

	// We're catching the sleep mood here. AI Units that are asleep actually ignore all commands.
	// (See the AI Mood matrix for more info)
	UnsignedInt moodParms = getMoodMatrixValue();
	if ((moodParms & MM_Controller_AI) && (moodParms & MM_Mood_Sleep) && (parms->m_cmd != AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING))
		return FALSE;

  const AIUpdateModuleData *data = getAIUpdateModuleData();

  Bool forbidden = data->m_forbidPlayerCommands;

  if ( parms->m_cmdSource == CMD_FROM_PLAYER && forbidden )
    return FALSE; 
  // THIS IS JUST FOR THE SPECTREGUNSHIP FOR NOW... 
  // IT LOCKS OUT USER INPUT, 
  // ALLOWING ONLY THE SPECTREUPDATE TO COMMAND IT VIA CMD_FROM_AI
  // AUTHOR, LORENZEN... 5/15/03

	//
	// A unit that is still walking the exit path out of the thing that produced it finishes that
	// step before it carries out a player's order.  Taking the order mid-doorway leaves it turning
	// around inside the building's footprint, which blocks the next unit off the line and, with
	// setCanPathThroughUnits on for the exit path, lets it cut back through the walls.  The order is
	// kept instead, and update() gives it once the unit is out, so it can be told what to do from the
	// moment it appears.  Every derived aiDoCommand asks here first, which is why the keeping is done
	// in this const query.  Aircraft are left alone: their "exit path" is the taxi and takeoff run
	// off a helipad or airfield, which the player is expected to be able to redirect.
	//
	if ( parms->m_cmdSource == CMD_FROM_PLAYER && isExitingProducer() )
	{
		AICommandParmsStorage order;
		order.store( *parms );
		m_ordersAfterExit.push_back( order );
		return FALSE;
	}

	// Anything else that takes the unit off its exit path - a script, the computer, a capture, which
	// idles it - is newer than the held orders and ends the wait for them.
	if ( parms->m_cmd != AICMD_FOLLOW_EXITPRODUCTION_PATH && isExitingProducer() )
		m_ordersAfterExit.clear();

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isExitingProducer() const
{
	return getStateMachine()->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH && isDoingGroundMovement();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::aiDoCommand(const AICommandParms* parms)
{
	if (!isAllowedToRespondToAiCommands(parms))
		return;
	AIActions_noteOrder(getObject(), parms->m_cmd);

	// the crowd scan is staggered, never the first look after an order: see crowdSteer
	m_crowdScan.valid = FALSE;

	// Any order at all replaces the trip to the producer's rally point - except the exit path itself,
	// which is the leg that precedes it.
	if (parms->m_cmd != AICMD_FOLLOW_EXITPRODUCTION_PATH)
		m_hasExitProductionRallyPoint = FALSE;

	// Likewise the walk back from a salvage crate: the player moving the unit somewhere means the
	// spot it left is no longer where it belongs.  The order that sends it to the crate is given
	// first and the return position recorded after, so this does not eat its own trip.
	m_hasSalvageReturnPosition = FALSE;

	// A tunnel trip drives itself with AI orders - the exit, the step out of the door - so only an
	// order from somebody else ends it.
	if (parms->m_cmdSource != CMD_FROM_AI)
		m_hasTunnelTrip = FALSE;

	// So does an auto garrison, which walks on player's enters of its own and sets itself again after each.
	if (parms->m_cmdSource != CMD_FROM_AI)
		m_isSeekingGarrison = FALSE;

	// And the aggressive stance's post: the unit belongs wherever the player sends it next.
	if (parms->m_cmdSource != CMD_FROM_AI)
		m_hasLeashPost = FALSE;

	// And a group panel reinforcement's walk to its squad: the player (or a script) has taken it over.
	if (parms->m_cmdSource != CMD_FROM_AI)
		getObject()->setReinforcement( -1, NULL, FALSE );

#ifdef ALLOW_SURRENDER
	// surrendered items have very limited options, and only via AI cmds
	if (isSurrendered())
	{
		if (parms->m_cmdSource != CMD_FROM_AI)
			return;

		switch (parms->m_cmd)
		{
			case AICMD_MOVE_TO_POSITION:
			case AICMD_MOVE_TO_OBJECT:
			case AICMD_IDLE:
			case AICMD_ENTER:
			case AICMD_EXIT:
				break;

			default:
				DEBUG_LOG(("ignoring ai cmd due to surrender condition"));
				return;
		}
	}
#endif

  
	switch (parms->m_cmd)
	{
		case AICMD_MOVE_TO_POSITION:
		case AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING:
			privateMoveToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_OBJECT:
			privateMoveToObject(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_TIGHTEN_TO_POSITION:
			privateTightenToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
			privateMoveToAndEvacuate(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT:
			privateMoveToAndEvacuateAndExit(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_IDLE:
			privateIdle(parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH:
			privateFollowWaypointPath(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateFollowWaypointPathAsTeam(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_EXACT:
			privateFollowWaypointPathExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:
			privateFollowWaypointPathAsTeamExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_PATH:
		{
			// The callee takes the path, so hand it a copy and leave the caller's parms intact.
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, FALSE);
			break;
		}
		case AICMD_FOLLOW_PATH_APPEND:
			privateFollowPathAppend(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_EXITPRODUCTION_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, TRUE);
			break;
		}
		case AICMD_ATTACK_OBJECT:
			privateAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_FORCE_ATTACK_OBJECT:
			privateForceAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_GUARD_RETALIATE:
			privateGuardRetaliate( parms->m_obj, &parms->m_pos, parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_ATTACK_TEAM:
			privateAttackTeam(parms->m_team, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACK_POSITION:
			privateAttackPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKMOVE_TO_POSITION:
			privateAttackMoveToPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, FALSE, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, TRUE, parms->m_cmdSource);
			break;
		case AICMD_HUNT:
			privateHunt(parms->m_cmdSource);
			break;
		case AICMD_ATTACK_AREA:
			privateAttackArea(parms->m_polygon, parms->m_cmdSource);
			break;
		case AICMD_REPAIR:
			privateRepair(parms->m_obj, parms->m_cmdSource);
			break;
#ifdef ALLOW_SURRENDER
		case AICMD_PICK_UP_PRISONER:
			privatePickUpPrisoner( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_RETURN_PRISONERS:
			privateReturnPrisoners( parms->m_obj, parms->m_cmdSource );
			break;
#endif
		case AICMD_RESUME_CONSTRUCTION:
			privateResumeConstruction(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_HEALED:
			privateGetHealed(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_REPAIRED:
			privateGetRepaired(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_ENTER://///////////////////////////////////////////////////////////////
			privateEnter(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_FETCH_PASSENGER:
			privateFetchPassenger(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_DOCK:
			privateDock(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT:////////////////////////////////////////////////////////////////////
			privateExit(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT_INSTANTLY://///////////////////////////////////////////////////////
			privateExitInstantly( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_EVACUATE://///////////////////////////////////////////////////////////
			privateEvacuate(parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_EVACUATE_INSTANTLY:////////////////////////////////////////////////////
			privateEvacuateInstantly( parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_EXECUTE_RAILED_TRANSPORT:
			privateExecuteRailedTransport( parms->m_cmdSource );
			break;
		case AICMD_GO_PRONE:
			privateGoProne(&parms->m_damage, parms->m_cmdSource);
			break;
		case AICMD_GUARD_POSITION:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode, 
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to 
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}
			//end

			privateGuardPosition(&parms->m_pos, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_OBJECT:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode, 
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to 
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}
			//end

			privateGuardObject(parms->m_obj, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_TUNNEL_NETWORK:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode, 
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to 
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}
			//end

			privateGuardTunnelNetwork((GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_AREA:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode, 
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to 
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}
			//end

			privateGuardArea(parms->m_polygon, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_HACK_INTERNET:
			privateHackInternet( parms->m_cmdSource );
			break;
		case AICMD_FACE_OBJECT:
			privateFaceObject( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_FACE_POSITION:
			privateFacePosition( &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_RAPPEL_INTO:
			privateRappelInto( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMBATDROP:
			privateCombatDrop( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON:
			privateCommandButton( parms->m_commandButton, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_OBJ:
			privateCommandButtonObject( parms->m_commandButton, parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_POS:
			privateCommandButtonPosition( parms->m_commandButton, &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_WANDER:
			privateWander( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_WANDER_IN_PLACE:
			privateWanderInPlace(parms->m_cmdSource);
			break;
		case AICMD_PANIC:
			privatePanic( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_BUSY:
			privateBusy( parms->m_cmdSource );
			break;
		case AICMD_MOVE_AWAY_FROM_UNIT:
			privateMoveAwayFromUnit( parms->m_obj, parms->m_cmdSource );
			break;
		default:
			DEBUG_CRASH(("unhandled AI command!"));
			break;
	}
}


//-------------------------------------------------------------------------------------------------
// AI Command Interface implementation for AIUpdateInterface
//

/**
 * Move to given position(s)
 */
void AIUpdateInterface::privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE) 
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if (!isIdle() && cmdSource == CMD_FROM_AI) {
		// This is an internally generated move to, and we are in a non-idle state. [8/19/2003]
		// Our state could be the source of this command, so 
		// Move for 20 seconds [8/19/2003]
		// Things like attack state don't take kindly to being booted out unceremoniously. jba. [8/19/2003]
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		getStateMachine()->setTemporaryState(AI_MOVE_TO, LOGICFRAMES_PER_GAME_SECOND * 20);
	} else {
		// Normal user or script command, just do it. [8/19/2003]
		getStateMachine()->clear();
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		setLastCommandSource( cmdSource );
		getStateMachine()->setState( AI_MOVE_TO );
	}

}

//-------------------------------------------------------------------------------------------------
/**
 * Move to given object
 */
void AIUpdateInterface::privateMoveToObject( Object *obj, CommandSourceType cmdSource ) 
{
	// the dead don't listen very well
	if (m_isAiDead)
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_TO );

}

//----------------------------------------------------------------------------------------
// Face a specified object -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFaceObject( Object *obj, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_OBJECT );
}

//----------------------------------------------------------------------------------------
// Face a specified position -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_POSITION );
}

//----------------------------------------------------------------------------------------
// Rappel into target and devastate contents (if not empty).
// If target is null, rappel to ground.
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateRappelInto( Object *target, const Coord3D& pos, CommandSourceType cmdSource )
{

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( target );
	setGoalPositionClipped(&pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_RAPPEL_INTO );
}


//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	m_stateMachine->setState( AI_MOVE_AND_EVACUATE );
}

//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	static NameKeyType key_DeliverPayloadAIUpdate = NAMEKEY("DeliverPayloadAIUpdate");
	DeliverPayloadAIUpdate *dp = (DeliverPayloadAIUpdate*)getObject()->findUpdateModule( key_DeliverPayloadAIUpdate );
	if( dp )
	{
		dp->deliverPayloadViaModuleData( pos );
	}
	else
	{
		getStateMachine()->setState( AI_MOVE_AND_EVACUATE_AND_EXIT);
	}

}

//----------------------------------------------------------------------------------------
/**
 * Enter idle state.
 */
void AIUpdateInterface::privateIdle(CommandSourceType cmdSource)
{
	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	getStateMachine()->clear();
	getStateMachine()->setState( AI_IDLE );
	setLastCommandSource( cmdSource );

	ContainModuleInterface *contain = getObject()->getContain();
	if (contain)
	{
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* obj = *it;
				AIUpdateInterface* ai = obj ? obj->getAI() : NULL;
				if (ai)
					ai->aiIdle(cmdSource);
			}
		}
	}

}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isIdle() const
{
	const AIStateMachine *state = getStateMachine();
	if( state->getCurrentStateID() == AI_IDLE )
	{
		return TRUE;
	}
	return state->isInIdleState();
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAttacking() const
{
	return getStateMachine()->isInAttackState();
}

//----------------------------------------------------------------------------------------
//Definition of busy -- when explicitly in the busy state. Moving or attacking is not considered busy!
//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isBusy() const
{
	return getStateMachine()->isInBusyState();
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isClearingMines() const
{
	// if we are attacking with an anti-mine weapon, we are clearing mines, regardless
	// of our target.

	if (!getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return FALSE;

	const Weapon* weapon = getObject()->getCurrentWeapon();
	if (!weapon)
		return FALSE;

	if ((weapon->getAntiMask() & WEAPON_ANTI_MINE) == 0)
		return FALSE;

	return TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * Take the shortest path towards pos in order to tighten up a formation
 */
void AIUpdateInterface::privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( NULL );
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_AND_TIGHTEN );
}
//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMovingAwayFrom(Object *obj)	 const
{
	ObjectID id = obj->getID();
	if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY) {
		if (m_moveOutOfWay1 == id) return TRUE;
		if (m_moveOutOfWay2 == id) return TRUE; 
	}
	return FALSE;
}
//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMoving() const
{
	if (isIdle()) {
		return false;
	}
	if (m_locomotorGoalType != NONE) {
		return TRUE;
	}
	if (m_isMoving) {
		return TRUE;
	}
	return FALSE;
}

//----------------------------------------------------------------------------------------
/**
 * Move out of the way of another unit.
 */
void AIUpdateInterface::privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource )
{
	// the dead don't listen very well
	if (isAiInDeadState() || (getObject()->isMobile() == FALSE) || !isAllowedToMoveAwayFromUnit()) 
	{
		return;
	}

	//
	// A queued AI command is re-issued a frame or more after it was made, and the object it names
	// can be gone by then - a hacker told to step aside while it is coming out of its hacking state
	// is the reproducible case.
	//
	if (unit == NULL)
		return;

	// an Art of Defense wave walks through its own, so none of it steps off its lane for another
	if (TheAodDirector != NULL && TheAodDirector->passesThrough( getObject(), unit ))
		return;

	ObjectID id = unit->getID();
	if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY) {
		if (m_moveOutOfWay1 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_GAME_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
		if (m_moveOutOfWay2 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_GAME_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
	}
	if (!TheAI->pathfinder()->hasStepAsideBudget())
		return;
	m_moveOutOfWay2 = m_moveOutOfWay1;
	m_moveOutOfWay1 = id;
	Object *obj2 = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *path2 = NULL;
	if (obj2 && obj2->getAI()) {
		path2 = obj2->getAI()->getPath();
	}

	Path* unitPath = NULL;
	if (unit && unit->getAI()) {
		unitPath = unit->getAI()->getPath();
	}
	if (unitPath == NULL) return;
	Path *newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2);
	/* Walled in, so it lets others through instead.  EA searched a second time after setting this, but it
		 only decides whether a route found is marked as needing allies moved: the same cells failed again. */
	if (newPath == NULL && !canPathThroughUnits())
		setCanPathThroughUnits(TRUE);

	if (newPath) {
		destroyPath();
		m_path = newPath;
		wakeUpNow();
		m_stateMachine->setTemporaryState(AI_MOVE_OUT_OF_THE_WAY, 10*LOGICFRAMES_PER_GAME_SECOND);
		if (m_path) 
		{
	 		if( !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
				TheAI->pathfinder()->moveAllies(getObject(), m_path);
		}
	}

}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT );
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	// We're adding a dynamic waypoint!
	Bool effectivelyMoving = isMoving() || isWaitingForPath();

	if (getAIStateType() == AI_FOLLOW_PATH && getStateMachine()->getGoalPathSize() > 0 && effectivelyMoving)
	{
		//We already have a path, so simply add the point to the end of it!
		getStateMachine()->addToGoalPath(pos);
	}
	else if (effectivelyMoving)
	{
		//Our unit is moving to a point already so simply add our waypoint after that point
		//and convert it to a waypoint command!
		std::vector<Coord3D> path;
		path.push_back( *getGoalPosition() );
		path.push_back( *pos );
		privateFollowPath( &path, NULL, cmdSource, false );
	}
	else
	{
		//Hopefully we're idle or doing something that doesn't require movement.
		std::vector<Coord3D> path;
		path.push_back( *pos );
		privateFollowPath( &path, NULL, cmdSource, false );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Remember the rally point of the producer that just built us.  The exit path is only the step out
 * of the door; update() turns this into an attack move once that step is done.
 */
void AIUpdateInterface::friend_setExitProductionRallyPoint( const Coord3D *pos, ObjectID enterTarget )
{
	m_exitProductionRallyPoint = *pos;
	m_hasExitProductionRallyPoint = TRUE;
	m_exitProductionRallyTarget = enterTarget;
	m_exitProductionRallyEntered = FALSE;
}

//----------------------------------------------------------------------------------------
/**
 * Remember the spot to come back to once the salvage crate we were just sent to is collected.
 */
void AIUpdateInterface::friend_setSalvageReturnPosition( const Coord3D *pos )
{
	m_salvageReturnPosition = *pos;
	m_hasSalvageReturnPosition = TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * An idle unit has just gone after something: on the aggressive stance a player's unit remembers the
 * spot, the first time only, so a second target taken mid-fight keeps the post the fight began from.
 */
void AIUpdateInterface::noteIdleChase()
{
	if (m_hasLeashPost || !m_aggressiveStance || getObject()->getContainedBy() != NULL)
		return;
	const Player *player = getObject()->getControllingPlayer();
	if (player == NULL || player->getPlayerType() != PLAYER_HUMAN)
		return;
	m_leashPost = *getObject()->getPosition();
	m_hasLeashPost = TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * The leash is the circle the unit looked for targets in from its post, the guard order's chase circle
 * (vision times GuardOuterModifierHuman), or its weapon's reach when that is longer.  A victim inside it
 * was one the unit could have taken from the post, so the chase never ends on the target it began with,
 * and a target that leaves it is dropped before the unit follows it off: a Ranger that sees 220 walks at
 * most about 120 from its post to shoot.
 */
Bool AIUpdateInterface::isPastLeash( const Object *victim ) const
{
	if (!m_hasLeashPost || victim == NULL)
		return FALSE;
	const Object *obj = getObject();
	Real reach = TheAI->getAdjustedVisionRangeForObject( obj, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD );
	reach = max( reach, obj->getLargestWeaponRange() );
	const Real dx = victim->getPosition()->x - m_leashPost.x;
	const Real dy = victim->getPosition()->y - m_leashPost.y;
	return dx * dx + dy * dy > reach * reach;
}

//----------------------------------------------------------------------------------------
/**
 * Turn an order to go to `goal` into an enter into `entrance`.  update() takes it from there: out of
 * the mouth nearest the goal, then the last leg to it.  A trip that fights walks to the near mouth as
 * an attack move and goes in once it is idle there, so a unit sent off by a rally point or an attack
 * move stops for what it meets on the way down as it does on the way up (issue #324: Quads out of an
 * Arms Dealer drove past the Rangers shooting at it).
 */
Bool AIUpdateInterface::takeTunnelTrip( Object *entrance, const Coord3D *goal, TunnelTripEnd end, CommandSourceType cmdSource, ObjectID target )
{
	if (!isDoingGroundMovement() || !TheActionManager->canEnterObject( getObject(), entrance, cmdSource, DONT_CHECK_CAPACITY ))
		return FALSE;

	// a player's order ends any trip (aiDoCommand), so the trip is set after it
	const Bool fights = end == TUNNEL_TRIP_ATTACK_MOVE && getObject()->isAbleToAttack() && hasFightingWeapon( getObject() );
	if (fights)
		aiAttackMoveToPosition( entrance->getPosition(), NO_MAX_SHOTS_LIMIT, cmdSource );
	else
		aiEnter( entrance, cmdSource );
	m_tunnelTripEntrance = fights ? entrance->getID() : INVALID_ID;
	m_tunnelTripGoal = *goal;
	m_tunnelTripEnd = end;
	m_tunnelTripTarget = target;
	m_hasTunnelTrip = TRUE;
	return TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * Point a trip that is already under way at a new goal.  The unit stays underground and comes out
 * toward that goal; nothing here enters, exits or clears the trip.  A player's order (and a script's)
 * also drops the reinforcement tag, or the idle retarget would send the unit on again after it
 * arrived where the player told it to go.
 */
void AIUpdateInterface::redirectTunnelTrip( const Coord3D *goal, TunnelTripEnd end, CommandSourceType cmdSource, ObjectID target )
{
	if (goal == NULL || !m_hasTunnelTrip)
		return;

	m_tunnelTripGoal = *goal;
	m_tunnelTripEnd = end;
	m_tunnelTripTarget = target;
	if (cmdSource != CMD_FROM_AI)
		getObject()->setReinforcement( -1, NULL, FALSE );
}

//----------------------------------------------------------------------------------------
/**
 * An AI order does not end a trip (aiDoCommand), so whoever idles a unit with one because the
 * reason for the trip is gone says so here, or the unit walks on to the old goal the moment it is
 * idle.  Underground the trip stays: it is what brings the unit back up.
 */
void AIUpdateInterface::endTunnelTrip()
{
	if (getObject()->getContainedBy() == NULL)
		m_hasTunnelTrip = FALSE;
}

/** How far from where a soldier stood when the auto garrison key was pressed he looks for a seat. */
static const Real AUTO_GARRISON_RADIUS = 300.0f;

//----------------------------------------------------------------------------------------
void AIUpdateInterface::startGarrisonSearch()
{
	m_garrisonSearchCenter = *getObject()->getPosition();
	m_garrisonSearchTried.clear();

	// A man still on his exit path, or a hacker at his gear, would only have the order held for later,
	// off everybody's seat count and with the search forgotten when it is carried out.  So he is got
	// ready, and the search starts from update()'s idle block once he stands there.
	const HackInternetAIInterface *hacker = getHackInternetAIInterface();
	if (hacker != NULL && hacker->isHackingPackingOrUnpacking())
		aiIdle( CMD_FROM_AI );
	else if (!isExitingProducer())
	{
		enterNextFreeGarrison();
		return;
	}
	friend_dropOrdersAfterExit();
	m_isSeekingGarrison = TRUE;
	DEBUG_LOG(("AUTO GARRISON: frame %d '%s' %d waits until it stands idle\n", TheGameLogic->getFrame(),
		getObject()->getTemplate()->getName().str(), getObject()->getID()));
}

//----------------------------------------------------------------------------------------
/**
 * Walk to the next building with a seat, or end the search.  Uses a player's order, so a fogged building
 * is judged as the player last saw it all the way to the door.  A building goes on the tried list whatever
 * becomes of the walk, so a door nobody can reach costs one try and the search always ends.
 */
void AIUpdateInterface::enterNextFreeGarrison()
{
	Object *me = getObject();
	Object *building = aiFindFreeGarrison( me, &m_garrisonSearchCenter, AUTO_GARRISON_RADIUS, m_garrisonSearchTried );
	if (building == NULL)
	{
		DEBUG_LOG(("AUTO GARRISON: frame %d '%s' %d finds no seat left after %d buildings\n", TheGameLogic->getFrame(),
			me->getTemplate()->getName().str(), me->getID(), (Int)m_garrisonSearchTried.size()));
		m_isSeekingGarrison = FALSE;
		return;
	}

	// a player's enter ends any search (aiDoCommand), so the search is set after it
	aiEnter( building, CMD_FROM_PLAYER );
	m_garrisonSearchTried.push_back( building->getID() );
	m_isSeekingGarrison = TRUE;
	DEBUG_LOG(("AUTO GARRISON: frame %d '%s' %d heads for '%s' %d, building %d of this search\n", TheGameLogic->getFrame(),
		me->getTemplate()->getName().str(), me->getID(), building->getTemplate()->getName().str(), building->getID(),
		(Int)m_garrisonSearchTried.size()));
}

//----------------------------------------------------------------------------------------
/**
 * Follow the path defined by the given array of points
 */
void AIUpdateInterface::privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	// clear current state machine
	getStateMachine()->clear();

	if (path->size()>0) {
		const Coord3D goal = (*path)[path->size()-1];
		getStateMachine()->setGoalPosition(&goal);
	}
	// set path info
	getStateMachine()->setGoalPath( path );


	// set the command source
	setLastCommandSource( cmdSource );

	ignoreObstacle(ignoreObject);

	// start us following
	getStateMachine()->setState( exitProduction ? AI_FOLLOW_EXITPRODUCTION_PATH : AI_FOLLOW_PATH );

}

//----------------------------------------------------------------------------------------
/**
 * Attack given object
 */
void AIUpdateInterface::privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if (!victim) 
	{
		// Hard to kill em if they're already dead.  jba
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_OBJECT );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//-----------------------------------------------------------------------------------------
void AIUpdateInterface::privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FORCE_ATTACK_OBJECT );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//-----------------------------------------------------------------------------------------
void AIUpdateInterface::privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setGoalPositionClipped( pos, cmdSource );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD_RETALIATE );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack the given team
 */
void AIUpdateInterface::privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalTeam( team );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_SQUAD );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack given spot
 */
void AIUpdateInterface::privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	Coord3D localPos = *pos;
	pos = NULL;

	// ick... rather grody hack for disarming stuff. if we attack a position,
	// but have a "continue range" for the weapon, try to find a suitable object
	// to attack first.
	Weapon* weapon = getObject()->getCurrentWeapon();
	Real continueRange = weapon ? weapon->getContinueAttackRange() : 0.0f;
	if (continueRange > 0.0f)
	{
		// ick. set this bit so we can find the mine to go target, even if stealthed. (srj)
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );
		PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, getObject(), cmdSource);
		PartitionFilterSameMapStatus filterMapStatus(getObject());
		PartitionFilter *filters[] = { &filterAttack, &filterMapStatus, NULL };
		Object* victim = ThePartitionManager->getClosestObject(&localPos, continueRange, FROM_CENTER_2D, filters);
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );

		if (victim)
		{
 			aiAttackObject(victim, maxShotsToFire, cmdSource);
			return;
		}
		else
		{
			// limit 'em to one shot, and fall thru.
			maxShotsToFire = 1;
		}
	}

	// if it's a contact weapon, we must be able to path to the target pos. if not, find a spot close by.
	// this fixes an obscure bug with mine-clearing: if you tell someone to clear mines and put the centerpoint
	// inside a building, the dozer/worker will just go thru the building to that spot. ick. so if you find that
	// this clause (below) is problematic, you'll probbaly have to find another way to fix this mine-clearing bug. (srj)
	// Already in range means there is nothing to walk to: the weapon goes off where it stands.
	if (weapon && weapon->isContactWeapon() && !weapon->isWithinAttackRange(getObject(), &localPos) && !isPathAvailable(&localPos))
	{
		FindPositionOptions fpOptions;
		fpOptions.minRadius = 0.0f;
		fpOptions.maxRadius = 100.0f;
		fpOptions.sourceToPathToDest = getObject();// This makes it find a place forWhom can get to.
		Coord3D tmp;
		if (ThePartitionManager->findPositionAround(&localPos, &fpOptions, &tmp))
			localPos = tmp;
	}

	getStateMachine()->clear();
	destroyPath();
	setGoalPositionClipped(&localPos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_POSITION );


	//Set the goal object to NULL because if we are attacking a location, we need to be able to move up to it properly.
	//When this isn't set, the move aborts before getting into firing range, thus deadlocks.
	getStateMachine()->setGoalObject( NULL );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move to the given location
 */
void AIUpdateInterface::privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_MOVE_TO );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move down a given waypoint path. If asTeam is TRUE, do so as a team.
 */
void AIUpdateInterface::privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( (asTeam ? AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM : AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS) );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}


//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateHunt( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_HUNT );
}

//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_areaToGuard = areaToGuard;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_AREA);
}

//----------------------------------------------------------------------------------------
/**
 * Repair the given object
 */
void AIUpdateInterface::privateRepair( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to repair each other
	return;
				
}

#ifdef ALLOW_SURRENDER
//----------------------------------------------------------------------------------------
/**
	* Pick up prisoner
	*/
void AIUpdateInterface::privatePickUpPrisoner( Object *prisoner, CommandSourceType cmdSource )
{

	// there is no "default" way for generic units to pick up prisoners
	return;

}
#endif

#ifdef ALLOW_SURRENDER
//----------------------------------------------------------------------------------------
/**
	* Return prisoners
	*/
void AIUpdateInterface::privateReturnPrisoners( Object *prison, CommandSourceType cmdSource )
{

	// there is no "default" way for generic units to return prisoners
	return;

}
#endif

//----------------------------------------------------------------------------------------
/**
	* Resume construction of object
	*/
void AIUpdateInterface::privateResumeConstruction( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to resume construction
	return;

}

//----------------------------------------------------------------------------------------
/**
 * Get healed at the heal depot
 */
void AIUpdateInterface::privateGetHealed( Object *healDepot, CommandSourceType cmdSource )
{

  // sanity, if we can't get healed from here get outta here
	if( TheActionManager->canGetHealedAt( getObject(), healDepot, cmdSource ) == FALSE )
		return;

	// enter the heal dest for healing
	aiEnter( healDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Get repaired at the repair depot
 */
void AIUpdateInterface::privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource )
{

	// sanity, if we can't get repaired from here get out of here
	if( TheActionManager->canGetRepairedAt( getObject(), repairDepot, cmdSource ) == FALSE )
		return;

	// dock with the repair depot
	aiDock( repairDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Enter the given object
 */
void AIUpdateInterface::privateEnter( Object *obj, CommandSourceType cmdSource )
{
	Object *me = getObject();
	if( me->isMobile() == FALSE )
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if( TheActionManager->canEnterObject( me, obj, cmdSource, DONT_CHECK_CAPACITY ) )
	{
		getStateMachine()->clear();
		getStateMachine()->setGoalObject( obj );
		setLastCommandSource( cmdSource );
		getStateMachine()->setState( AI_ENTER );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Go to one of our own units and take it in
 */
void AIUpdateInterface::privateFetchPassenger( Object *passenger, CommandSourceType cmdSource )
{
	if( getObject()->isMobile() == FALSE )
		return;

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( passenger );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FETCH_PASSENGER );
}

//----------------------------------------------------------------------------------------
/**
 * Dock with the given object
 */
void AIUpdateInterface::privateDock( Object *obj, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_DOCK );
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateCombatDrop( Object *target, const Coord3D& pos, CommandSourceType cmdSource )
{
	DEBUG_CRASH(("default implementation, should never be called"));
	if( getObject()->getContain() )
	{
		getObject()->getContain()->removeAllContained(FALSE);
	}
}

//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::privateExit( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// An object cannot get out of something it is not inside.  The order carries a container
		// with it, and a stale one - the transport it left last, a building it was told to leave
		// before somebody else pulled it out - used to be obeyed anyway.  Ask the container, not
		// the passenger: a tunnel network shares one list, so the mouth being unloaded is rarely
		// the mouth the passenger walked into.
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == NULL || !contain->isContained(us))
			return;
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) )
    return;


	// we must go thru this state (rather than calling exitObjectViaDoor directly!), 
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT );
}

//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of this frame
 */
void AIUpdateInterface::privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// An object cannot get out of something it is not inside.  The order carries a container
		// with it, and a stale one - the transport it left last, a building it was told to leave
		// before somebody else pulled it out - used to be obeyed anyway.  Ask the container, not
		// the passenger: a tunnel network shares one list, so the mouth being unloaded is rarely
		// the mouth the passenger walked into.
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == NULL || !contain->isContained(us))
			return;
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) )
    return;

	// we must go thru this state (rather than calling exitObjectViaDoor directly!), 
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT_INSTANTLY );
}


//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::doQuickExit( std::vector<Coord3D>* path )
{

	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();

	// set path info
	getStateMachine()->setGoalPath( path );

	getStateMachine()->setTemporaryState( AI_FOLLOW_EXITPRODUCTION_PATH, 10*LOGICFRAMES_PER_GAME_SECOND);
	if (locked) {
		getStateMachine()->lock("Relocking in doQuickExit.");
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents
 */
void AIUpdateInterface::privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) )
    return;


	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, FALSE );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents this frame
 */
void AIUpdateInterface::privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) )
    return;


	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, TRUE );
	}
}

// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateExecuteRailedTransport( CommandSourceType cmdSource )
{

	// there is no default implementation for this

}

//----------------------------------------------------------------------------------------
///< life altering state change, if this AI can do it
void AIUpdateInterface::privateGoProne( const DamageInfo *damageInfo, CommandSourceType )
{
	static NameKeyType proneModuleKey = TheNameKeyGenerator->nameToKey( "ProneUpdate" );
	ProneUpdate *proneModule = (ProneUpdate *)getObject()->findUpdateModule( proneModuleKey );

	if( proneModule )
		proneModule->goProne( damageInfo );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWander( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_WANDER );
	
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWanderInPlace( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_WANDER_IN_PLACE );
	
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Panic
 */
void AIUpdateInterface::privatePanic( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_PANIC);
	
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_PANIC );
	
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Busy
 */
void AIUpdateInterface::privateBusy( CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_BUSY );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_LOCATION;
	} else {
		m_guardTargetType[0] = GUARDTARGET_LOCATION;
	}
	Coord3D adjPos = *pos;
	if (cmdSource==CMD_FROM_PLAYER) {
		// Clip to playable area.
		Region3D r;
		TheTerrainLogic->getExtent(&r);
		if (!r.isInRegionNoZ(&adjPos))
			adjPos = TheTerrainLogic->findClosestEdgePoint(&adjPos);
	}
	m_locationToGuard = adjPos;
	m_guardMode = guardMode;
	// only a player's guard order carries a radius, set just before it arrives here
	if (cmdSource != CMD_FROM_PLAYER)
		m_guardRadius = 0.0f;

	getStateMachine()->clear();
	// The guard machine moves on its own goal, so the outer one kept whatever the last order left
	// in it, (0,0,0) on a fresh unit. An ALT-queued move appends after the goal position and so
	// started its path from the map's corner.
	setGoalPositionClipped( &adjPos, cmdSource );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_guardMode = guardMode;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD_TUNNEL_NETWORK );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_OBJECT;
	} else {
		m_guardTargetType[0] = GUARDTARGET_OBJECT;
	}
	m_guardMode = guardMode;
	m_objectToGuard = objectToGuard->getID();
	if (cmdSource != CMD_FROM_PLAYER)
		m_guardRadius = 0.0f;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_AREA;
	} else {
		m_guardTargetType[0] = GUARDTARGET_AREA;
	}
	m_areaToGuard = areaToGuard;
	m_guardMode = guardMode;
	m_guardRadius = 0.0f;		// the area is the radius

	Coord3D pos;
	m_areaToGuard->getCenterPoint(&pos);
	m_locationToGuard = pos;
	m_objectToGuard = INVALID_ID; //just in case.
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateHackInternet( CommandSourceType cmdSource )
{
	// We need to be able to hack in containers
//	if (getObject()->isMobile() == FALSE)
//		return;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );

	static NameKeyType key_HackInternetAIUpdate = NAMEKEY("HackInternetAIUpdate");
	HackInternetAIUpdate *ai = (HackInternetAIUpdate*)getObject()->findUpdateModule( key_HackInternetAIUpdate );
	if( ai )
	{
		ai->hackInternet();
	}
	else
	{
		DEBUG_CRASH(("Unit %s is expecting a 'Update = HackInternetAIUpdate' entry in FactionUnit.ini", getObject()->getTemplate()->getName().str() ) );
	}
}

/// if we are attacking "fromID", stop that and attack "toID" instead
void AIUpdateInterface::transferAttack(ObjectID fromID, ObjectID toID)
{
	Object *newTarget = TheGameLogic->findObjectByID( toID );

	if (m_currentVictimID == fromID)
		m_currentVictimID = toID;

	Object* goalObj = getStateMachine()->getGoalObject();
	if (goalObj && goalObj->getID() == fromID)
		getStateMachine()->setGoalObject( newTarget );

	//Transfer the turrets too this frame.
	for( Int i = 0; i < MAX_TURRETS; i++ )
	{
		goalObj = getTurretTargetObject( (WhichTurretType)i, FALSE );
		if( goalObj && goalObj->getID() == fromID )
		{
			setTurretTargetObject( (WhichTurretType)i, newTarget, TRUE );
		}
	}

}

//----------------------------------------------------------------------------------------------------------
/**
 * Indicate who we are attacking.
 */
void AIUpdateInterface::setCurrentVictim( const Object *victim )
{
	if (victim == NULL)
	{
		// be paranoid, in case we are called from dtors, etc.
		if (m_currentVictimID != INVALID_ID)
		{
			Object* self = getObject();
			Object* target = TheGameLogic->findObjectByID(m_currentVictimID);
			if (self != NULL && target != NULL)
			{
				AIUpdateInterface* targetAI = target->getAI();
				if (targetAI)
				{
					targetAI->addTargeter(self->getID(), FALSE);
				}
			}
		}

		m_currentVictimID = INVALID_ID;
	}
	else
	{
		// we don't add a targeter here, since we usually want to defer
		// that until we are actually aiming (as opposed to, say, approaching)
		// the victim.
		m_currentVictimID = victim->getID();
	}
}

/**
 * Who is our current victim?
 */
Object *AIUpdateInterface::getCurrentVictim( void ) const
{
	if (m_currentVictimID != INVALID_ID)
		return TheGameLogic->findObjectByID( m_currentVictimID );

	return NULL;
}

//-------------------------------------------------------------------------------------------------
/**
	Whether something in contain is already shooting at victim and can do it without its carrier
	turning: a rider whose gun is on a turret that turns (a Helix's gattling cannon), a passenger
	allowed to fire out (the infantry in a Helix's bunker), or the same inside the rider (the Infantry
	General's Helix bunker holds its infantry itself). No turret in this tree limits its arc, so such a
	gun reaches the victim from any heading.
*/
static Bool AIUpdate_containsGunOn( ContainModuleInterface *contain, const Object *victim )
{
	const Object *rider = contain->friend_getRider();
	if (rider)
	{
		const AIUpdateInterface *riderAI = rider->getAI();
		if (riderAI && riderAI->getCurrentVictim() == victim)
		{
			WhichTurretType tur = riderAI->getWhichTurretForCurWeapon();
			if (tur != TURRET_INVALID && riderAI->getTurretTurnRate(tur) != 0.0f)
				return TRUE;
		}
		if (rider->getContain() && AIUpdate_containsGunOn(rider->getContain(), victim))
			return TRUE;
	}

	const ContainedItemsList *passengers = contain->getContainedItemsList();
	for (ContainedItemsList::const_iterator it = passengers->begin(); it != passengers->end(); ++it)
	{
		const Object *passenger = *it;
		const AIUpdateInterface *passengerAI = passenger->getAI();
		if (passengerAI && passenger->isKindOf(KINDOF_INFANTRY) && contain->isPassengerAllowedToFire(passenger->getID())
				&& passengerAI->getCurrentVictim() == victim)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// whether something this unit carries is already shooting at victim from any heading (AIUpdate_containsGunOn)
Bool AIUpdateInterface::isCarriedGunOn( const Object *victim ) const
{
	ContainModuleInterface *contain = getObject()->getContain();
	return contain && AIUpdate_containsGunOn(contain, victim);
}

//-------------------------------------------------------------------------------------------------
/**
	A helicopter, or a vehicle whose gun is on a turret, told to move in the middle of a fight keeps
	shooting what it was attacking while it moves. The attack is ending (AIAttackState::onExit), so
	remember its victim; updateWithdrawTarget then holds the turret on it for as long as the unit is
	on a plain move. Only a unit that already had a victim: a move order never picks a new target.
*/
void AIUpdateInterface::noteWithdrawTarget( const Object *victim )
{
	if (victim && m_curLocomotor
			&& (m_curLocomotor->isHelicopter(getObject()) || getWhichTurretForCurWeapon() != TURRET_INVALID))
	{
		m_withdrawTargetID = victim->getID();
		m_withdrawFrame = TheGameLogic->getFrame();
	}
}

//-------------------------------------------------------------------------------------------------
/**
	Hold the turret the current weapon is on (the Comanche's does not turn, so its nose stays on the
	target and it backs or slides away) on the remembered target, every frame of a plain move, while
	the target is alive, attackable and in range. The first frame any of that fails, or a frame is
	missed, the turret lets go and the helicopter flies the move as it would have. The move itself is
	never touched.
*/
void AIUpdateInterface::updateWithdrawTarget()
{
	if (m_withdrawTargetID == INVALID_ID)
		return;

	Object *obj = getObject();
	UnsignedInt now = TheGameLogic->getFrame();
	Object *target = TheGameLogic->findObjectByID(m_withdrawTargetID);
	StateID state = getStateMachine()->getCurrentStateID();
	Bool hold = (state == AI_MOVE_TO || state == AI_FOLLOW_PATH) && now <= m_withdrawFrame + 1
		&& target && !target->isEffectivelyDead();
	// the attack state picked the weapon; with it gone, a pod reloading would hold the gun silent
	if (hold)
		obj->chooseBestWeaponForTarget(target, PREFER_MOST_DAMAGE, getLastCommandSource());
	WhichTurretType tur = getWhichTurretForCurWeapon();
	Weapon *weapon = obj->getCurrentWeapon();

	hold = hold && tur != TURRET_INVALID && weapon && weapon->isWithinAttackRange(obj, target);
	if (hold)
	{
		// the same test the turret applies to a target it already has: stealth, a changed side
		CanAttackResult result = obj->getAbleToAttackSpecificObject(ATTACK_CONTINUED_TARGET, target, getLastCommandSource());
		hold = result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
	}
	if (hold)
	{
		m_withdrawFrame = now;
		setTurretTargetObject(tur, target, FALSE);
		return;
	}

	// a new attack on the same target owns the turret now; letting go would drop its aim for a frame
	if (target && tur != TURRET_INVALID && getTurretTargetObject(tur, FALSE) == target && getCurrentVictim() != target)
		setTurretTargetObject(tur, NULL, FALSE);
	m_withdrawTargetID = INVALID_ID;
}

// if we are attacking a position (and NOT an object), return it. otherwise return null.
const Coord3D *AIUpdateInterface::getCurrentVictimPos( void ) const
{
	if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		if (m_currentVictimID == INVALID_ID)
		{
			return getStateMachine()->getGoalPosition();
		}
	}

	return NULL;
}


/**
 * Set the behavior modifier for this agent
 */
void AIUpdateInterface::setAttitude( AttitudeType tude )
{
	m_attitude = tude;
}

/**
 * Get the current behavior modifier state	
 */
AttitudeType AIUpdateInterface::getAttitude( void ) const
{
	return m_attitude;
}

/**
 * Return the current state the AI is in.
 */
AIStateType AIUpdateInterface::getAIStateType() const
{
	return (AIStateType)getStateMachine()->getCurrentStateID();
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdate_isDrawnPath( AIStateType state, const Waypoint *way )
{
	if (way == NULL)
		return FALSE;

	switch (state)
	{
		case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM:
		case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS:
		case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:
		case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT:
		case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:
		case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS:
			return !way->isOnSkirmishApproach();
		case AI_MOVE_TO:
		case AI_FOLLOW_PATH:
			return TRUE;		// headForScriptWaypoint's: no other move is given a waypoint
		default:
			return FALSE;
	}
}

Bool AIUpdateInterface::isFollowingDrawnPath() const
{
	return AIUpdate_isDrawnPath( getAIStateType(), getStateMachine()->getGoalWaypoint() );
}

/** The waypoint is what tells the pathfinder whose move this is.  The skirmish computer's scripts send their
		teams to an approach with the same command source, and those keep the crowd's routes.  The next order
		clears it with the rest of the state machine's goals; a step aside the unit takes on its own keeps it. */
void AIUpdateInterface::headForScriptWaypoint( const Waypoint *way )
{
	if (getAIStateType() == AI_MOVE_TO || getAIStateType() == AI_FOLLOW_PATH)
		getStateMachine()->setGoalWaypoint( way );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacle( const Object *obj )
{
	m_ignoreObstacleID = obj ? obj->getID() : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacleID( ObjectID id )
{
	m_ignoreObstacleID = id;
}

//-------------------------------------------------------------------------------------------------
ObjectID AIUpdateInterface::getIgnoredObstacleID( void ) const
{ 
	return m_ignoreObstacleID; 
}

//-------------------------------------------------------------------------------------------------
Object* AIUpdateInterface::getEnterTarget()
{
	AIStateType stateType = getAIStateType();

	if( stateType != AI_ENTER && 
			stateType != AI_GUARD_TUNNEL_NETWORK &&
			stateType != AI_GET_REPAIRED )
		return NULL;

	return getStateMachine()->getGoalObject();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLastCommandSource( CommandSourceType source )
{
	m_lastCommandSource = source; 
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixValue( void ) const
{
	UnsignedInt returnVal = 0;
	// seems like a weird way to get my controlling object, but I don't see another
	if (!getStateMachine()) 
	{
		return returnVal;
	}
	
	const Object *owner = getObject();
	Player *player = owner->getControllingPlayer();

	if (!player) 
	{
		return returnVal;
	}
	
	if (player->getPlayerType() == PLAYER_HUMAN) 
	{
		returnVal |= MM_Controller_Player;
		// Human units don't have a mood.

	} 
	else 
	{
		returnVal |= MM_Controller_AI;
		switch (getAttitude())
		{
			case AI_SLEEP:			returnVal |= MM_Mood_Sleep; break;
			case AI_PASSIVE:		returnVal |= MM_Mood_Passive; break;
			case AI_NORMAL:			returnVal |= MM_Mood_Normal; break;
			case AI_ALERT:			returnVal |= MM_Mood_Alert; break;
			case AI_AGGRESSIVE:	returnVal |= MM_Mood_Aggressive; break;
			default: 
				DEBUG_CRASH(("Unknown mood '%d' in getMoodMatrixValue. (Team '%s'). Using normal. (jkmcd)", getAttitude(), getObject()->getTeam()->getName().str() ));
				returnVal |= MM_Mood_Normal;
				break;
		}
	}

	if (getLocomotorSet().getValidSurfaces() & LOCOMOTORSURFACE_AIR) 
	{
		returnVal |= MM_UnitType_Air;
	} 
	else 
	{
		if (m_turretAI[0] != NULL) 
		{
			returnVal |= MM_UnitType_Turreted;
		} 
		else 
		{
			returnVal |= MM_UnitType_NonTurreted;
		}
	}

	return returnVal;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixActionAdjustment( MoodMatrixAction action ) const
{
	// Angry Mob Members (but not Nexi) are never subject to moods. In particular,
	// they must never, ever, ever convert a move into an attack move, or Bad Things
	// will happend, since MobMemberSlavedUpdate expects a moveto to remain a moveto.
	// Mark L sez that members do not, in fact, need any mood adjustment whatsoever,
	// since the mood of the nexus wants to control all this anyway. Unfortunately, there
	// is no KINDOF_MOB_MEMBER, and we don't want to add one at the eleventh hour...
	// this, however, is a unique and safe combination that applies only to mob members. (srj)
	if (getObject()->isKindOf(KINDOF_INFANTRY) && getObject()->isKindOf(KINDOF_IGNORED_IN_GUI))
	{
		return MAA_Action_Ok;
	}

	UnsignedInt moodMatrix = getMoodMatrixValue();
	UnsignedInt returnVal = 0;

	if (moodMatrix & MM_Controller_Player) 
	{
		// Player-controlled units can always do actions (from a mood perspective, at any rate)
		returnVal = MAA_Action_Ok;
		return returnVal;
	}

	returnVal = MAA_Action_Ok;
	switch (action)
	{
		case MM_Action_Idle: 
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_Ok | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Move:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Attack:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok; break;
			}
			break;
		}
		case MM_Action_AttackMove:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
	};

	return returnVal;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::wakeUpAndAttemptToTarget( void )
{
	if (!isIdle()) {
		return;
	}

	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
/**
 * Reset when we should next look for a target. Usually called by *Idle::onEnter
 */
void AIUpdateInterface::resetNextMoodCheckTime()
{
	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now + TheAI->getAiData()->m_forceIdleFramesCount;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::setNextMoodCheckTime( UnsignedInt frame )
{
	m_nextMoodCheckTime = frame;
	m_randomlyOffsetMoodCheck = false;
}

//----------------------------------------------------------------------------------------------
// The mood clock of a halted AI stood where the disable stopped it, long past by the time the power
// comes back, so every defence of the base searched on the restore frame: 15 Laser Defense turrets
// over a crowd of 600 were 9 ms of one tick (GitHub #216). The object's ID spreads them over one
// check, no later than any of them would have looked again had it never gone dark.
void AIUpdateInterface::spreadMoodCheckAfterDisable( void )
{
	const Int checkRate = getAIUpdateModuleData()->m_moodAttackCheckRate;
	if( checkRate <= 1 )
		return;
	m_nextMoodCheckTime = TheGameLogic->getFrame() + (UnsignedInt)getObject()->getID() % (UnsignedInt)checkRate;
}



Bool AIUpdateInterface::canAutoAcquireWhileStealthed() const 
{ 
  if ( getObject() && getObject()->getStealth() && getObject()->getStealth()->isGrantedBySpecialPower() )
    return TRUE;
  return getAIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Stealthed;
}


//----------------------------------------------------------------------------------------------
/**
 * Return the next object that our mood suggests we should attack.
 */
/** How far past its own reach a unit on attack move looks for something to stop for. */
static const Real ATTACK_MOVE_SEARCH_SCALE = 1.5f;

/** Cosine of half the forward arc an aircraft on attack move will turn for.  0.5 is sixty degrees
	* either side of the nose; written as the cosine because the test below is done squared, which is
	* what keeps a trig call out of the simulation - see Lib/Trig.h. */
static const Real AIRCRAFT_FORWARD_ARC_COS = 0.5f;

//-------------------------------------------------------------------------------------------------
/** An aircraft looks where it is going.
	*
	* It cannot stop, it turns in a wide circle, and a target off to one side or behind it is one it
	* has to come all the way round for - which is how a flight of bombers ends up orbiting a corner
	* of the map instead of arriving anywhere.  So the long look is forward only: inside the arc the
	* full attack-move distance, outside it no further than the aircraft can already shoot, which
	* still lets it take something it happens to be passing. */
//-------------------------------------------------------------------------------------------------
class PartitionFilterForwardArc : public PartitionFilter
{
private:
	const Object *m_self;
	Real m_sideRangeSqr;			///< how far it will look outside the arc

public:
	PartitionFilterForwardArc( const Object *self, Real sideRange )
		: m_self( self ), m_sideRangeSqr( sideRange * sideRange )
	{ }

	virtual Bool allow( Object *other )
	{
		if( other == NULL || m_self == NULL )
			return FALSE;

		const Coord3D *myPos = m_self->getPosition();
		const Coord3D *hisPos = other->getPosition();
		const Real dx = hisPos->x - myPos->x;
		const Real dy = hisPos->y - myPos->y;
		const Real distSqr = dx * dx + dy * dy;

		// close enough to shoot without turning at all: take it wherever it is
		if( distSqr <= m_sideRangeSqr )
			return TRUE;
		if( distSqr < 0.01f )
			return TRUE;

		//
		// dot / dist >= cos(arc), squared on both sides so there is no square root and no cosine in
		// here at all: the simulation has to give the same answer on every machine in the game, and
		// the runtime's own maths does not (Lib/Trig.h).  The sign test is what squaring costs.
		//
		const Coord3D *myDir = m_self->getUnitDirectionVector2D();
		const Real dot = myDir->x * dx + myDir->y * dy;
		if( dot <= 0.0f )
			return FALSE;			// behind us

		return ( dot * dot ) >= ( AIRCRAFT_FORWARD_ARC_COS * AIRCRAFT_FORWARD_ARC_COS * distSqr );
	}

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterForwardArc"; }
#endif
};

//-------------------------------------------------------------------------------------------------
/** A ground unit looks as far as the high ground lets it shoot: the scan runs out to the largest
	* reach any height could give, and this cuts each enemy back to the reach its own height gives. */
//-------------------------------------------------------------------------------------------------
class PartitionFilterElevatedReach : public PartitionFilter
{
private:
	const Object *m_self;
	Real m_range;			///< the search distance on flat ground

public:
	PartitionFilterElevatedReach( const Object *self, Real range )
		: m_self( self ), m_range( range )
	{ }

	virtual Bool allow( Object *other )
	{
		const Real reach = Weapon_elevatedRange( m_self, m_range, other );
		return ThePartitionManager->getDistanceSquared( m_self, other, FROM_BOUNDINGSPHERE_2D ) <= reach * reach;
	}

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterElevatedReach"; }
#endif
};

Bool AIUpdate_takeMoodSearch( AIUpdateInterface *ai, const AIUpdateInterface::MoodScan &scan, UnsignedInt now, Object **victim );

Object* AIUpdateInterface::getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Bool allowOutOfWeaponRangeTargets, Bool requireWithinWeaponRange )
{
	Object *obj = getObject();

	// if we're dead, we can't attack
	if (obj->isEffectivelyDead()) 
		return NULL;

	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
		return NULL;  // we are doing a special ability.  Shouldn't auto-acquire a target at this time.  jba.
	}

	const AIUpdateModuleData* d = getAIUpdateModuleData();
	
	if (calledDuringIdle)
	{
		if ((d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) == 0) 
		{
			return NULL;
		}
	}

// srj sez: this should ignore calledDuringIdle, despite what the name of the bit implies.
	if (isAttacking() && BitTest(d->m_autoAcquireEnemiesWhenIdle, AAS_Idle_Not_While_Attacking))
	{
		return NULL;
	}

	//Check if unit is stealthed... is so we won't acquire targets unless he has
	//AutoAcquireWhenIdle = Yes Stealthed.
	if ( calledDuringIdle )
	{
		if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) ) 
		{
			if( !canAutoAcquireWhileStealthed() ) 
			{
  			const Object *container = obj->getContainedBy();
  			if( ! (container && container->getContain()->isPassengerAllowedToFire()) )
  			{
					// Sorry, stealthed and not allowed to idle fire when stealthed.
					// Being in a firing container is an exception to this veto.
  				return NULL;
  			}
			}
		}
	}

	UnsignedInt now = TheGameLogic->getFrame();

	// Check if team auto targets same victim.
	Object *teamVictim = NULL;
	if (calledByAI && obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget) 
	{
		teamVictim = obj->getTeam()->getTeamTargetObject();
		if (teamVictim) {
			// Make sure we can attack the team victim.  Mixed teams can acquire aircraft, and units
			// like toxin tractors shouldn't acquire aircraft. jba. [8/27/2003]
			CanAttackResult result = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, teamVictim, CMD_FROM_AI );
			if( result != ATTACKRESULT_POSSIBLE && result != ATTACKRESULT_POSSIBLE_AFTER_MOVING ) {
				teamVictim = NULL; // Can't attack him. jba [8/27/2003]
			}
		}
		
		if (teamVictim && getAttitude()>=AI_NORMAL) 
			return teamVictim;
	}

	DEBUG_ASSERTCRASH(m_nextMoodCheckTime != 0, ("m_nextMoodCheckTime should never be zero here."));

	if (calledByAI)
	{
		// make sure it's time to check again.
		if (now < m_nextMoodCheckTime)
			return NULL;

		Int checkRate = d->m_moodAttackCheckRate;
		m_nextMoodCheckTime = now + checkRate;
		if (m_randomlyOffsetMoodCheck)
		{
			Int halfRate = checkRate >> 1;
			m_nextMoodCheckTime = (UnsignedInt)((Int)m_nextMoodCheckTime + GameLogicRandomValue(-halfRate, halfRate));
			m_randomlyOffsetMoodCheck = FALSE;
		}
	}

	MoodScan scan;
	Object *answer = NULL;
	if (!describeMoodScan(calledByAI, allowOutOfWeaponRangeTargets, requireWithinWeaponRange, scan, &answer))
		return answer;

	// a look by the mood clock or an attack move scan may have been run ahead with the rest of the
	// frame's (LOGIC-PARALLEL.md, P2)
	Object *newVictim = NULL;
	if (!(calledByAI && AIUpdate_takeMoodSearch(this, scan, now, &newVictim)))
		newVictim = runMoodScan(scan, NULL);

	if (newVictim)
	{
		CRCDEBUG_LOG(("AIUpdateInterface::getNextMoodTarget() - %d is attacking %d\n", obj->getID(), newVictim->getID()));
	}

	return newVictim;
}

//-------------------------------------------------------------------------------------------------
Object *AIUpdateInterface::runMoodScan( const MoodScan &scan, AI::ScanJob *job )
{
	const Object *obj = getObject();
	PartitionFilterForwardArc filterArc( obj, scan.arcRange );
	PartitionFilterElevatedReach filterHeight( obj, scan.arcRange );
	PartitionFilter *arc = NULL;
	if( scan.arc == 1 )
		arc = &filterArc;
	else if( scan.arc == 2 )
		arc = &filterHeight;
	return TheAI->findClosestEnemy( obj, scan.range, scan.flags, scan.info, arc, job );
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::wouldSearchForMoodTarget( Bool calledDuringIdle )
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;

	const AIUpdateModuleData* d = getAIUpdateModuleData();
	if (calledDuringIdle && (d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) == 0)
		return FALSE;
	if (isAttacking() && BitTest(d->m_autoAcquireEnemiesWhenIdle, AAS_Idle_Not_While_Attacking))
		return FALSE;
	if (calledDuringIdle && obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) && !canAutoAcquireWhileStealthed())
	{
		const Object *container = obj->getContainedBy();
		if (!(container && container->getContain()->isPassengerAllowedToFire()))
			return FALSE;
	}

	// the team's common target answers instead of a search; asked under a peek, so nothing is written
	if (obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget && getAttitude() >= AI_NORMAL)
	{
		Object *teamVictim = obj->getTeam()->getTeamTargetObject();
		if (teamVictim)
		{
			Weapon::StatusPeek peek;
			CanAttackResult result = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, teamVictim, CMD_FROM_AI );
			if (result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				return FALSE;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
AttackMoveScan AIUpdateInterface::getAttackMoveScan( UnsignedInt now )
{
	return getStateMachine()->getAttackMoveScan( now );
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::turretLooksForTargets( UnsignedInt now ) const
{
	for (Int i = 0; i < MAX_TURRETS; ++i)
	{
		if (m_turretAI[i] != NULL && m_turretAI[i]->looksForTargets( now ))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::looksForTurretTargetOnTheWay() const
{
	return m_stateMachine->isLookingForTurretTarget() && getWhichTurretForCurWeapon() != TURRET_INVALID;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::describeMoodScan( Bool calledByAI, Bool allowOutOfWeaponRangeTargets, Bool requireWithinWeaponRange,
																					MoodScan &scan, Object **answer )
{
	Object *obj = getObject();
	const AIUpdateModuleData* d = getAIUpdateModuleData();
	*answer = NULL;

	// Use Guard Outer, which typically corresponds to the total range
	Real rangeToFindWithin = TheAI->getAdjustedVisionRangeForObject(obj, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD);

	//
	// A caller that closes with what it finds (attack move) measures the search against its own
	// weapon rather than against its eyes.  The two have nothing to do with each other - artillery
	// outranges its vision, a scout sees far further than it can shoot - so a unit whose weapon
	// outranged its sight found nothing this way and walked past everything it was ordered to kill,
	// while a unit that sees a long way stopped for things it would spend a minute driving to.
	// Half as far again as it can shoot: far enough to turn and close, near enough that a column
	// does not scatter after everything on the horizon.
	//
	if (allowOutOfWeaponRangeTargets)
	{
		const Real weaponRange = obj->getLargestWeaponRange();
		if (weaponRange > 0.0f)
			rangeToFindWithin = weaponRange * (requireWithinWeaponRange ? 1.0f : ATTACK_MOVE_SEARCH_SCALE);
	}

	if (rangeToFindWithin <= 0.0f)
		return FALSE;

	//If we are contained by an object, add it's bounding radius so that large buildings can auto acquire everything in
	//outer ranges. Calculating this from the center is bad... although this code makes it possible to acquire a target
	//outside of range, but in that case, it'll just fail and continue.
	const Object *container = obj->getContainedBy();
	if( container )
	{
		rangeToFindWithin += container->getGeometryInfo().getBoundingCircleRadius();
	}

	UnsignedInt moodMatrixVal = getMoodMatrixValue();
	if ((moodMatrixVal & MM_Controller_AI) && (moodMatrixVal & MM_Mood_Passive)) 
	{
		BodyModuleInterface *bmi = obj->getBodyModule();
		if (!bmi)
			return FALSE;

		//Kris: August 26, 2003
		//Do not allow units that healed me to get acquired! They are our friends!!!
		if( bmi->getLastDamageInfo()->in.m_damageType != DAMAGE_HEALING )
		{
			*answer = TheGameLogic->findObjectByID(bmi->getLastDamageInfo()->in.m_sourceID);
			return FALSE;
		}
	}
	UnsignedInt flags = AI::CAN_ATTACK;
	if (TheAI->getAiData()->m_attackUsesLineOfSight) {
		if (obj->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT)) {
			flags |= AI::CAN_SEE;
		}
	}

	if (TheAI->getAiData()->m_attackIgnoreInsignificantBuildings) {
		flags |= AI::IGNORE_INSIGNIFICANT_BUILDINGS; 
	}
	
	//
	// Idle auto-acquire ignores buildings unless the unit is one of the few with AttackBuildings in
	// its AutoAcquireEnemiesWhenIdle, which is right for a unit standing around, and wrong for an
	// attack move: the player pointed at the enemy base and the group walked through it without
	// firing at a single structure.  A caller that closes with what it finds takes buildings too;
	// the CAN_ATTACK filter still rejects the ones this unit's weapons cannot hurt.
	//
	if( (d->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Attack_Buildings) || allowOutOfWeaponRangeTargets )
	{
		flags |= AI::ATTACK_BUILDINGS;
	}

	// if we're called by AI, and are human controlled, then our AI will not
	// allow us to pursue the target. therefore, we should ensure that we only
	// look for targets that are already within attack range (as opposed to vision range).
	// The caller can lift that restriction (attack move does) when it will actually close
	// with what it finds instead of driving past it, and so does a unit the player has put on the
	// aggressive stance, which goes after what it sees (AIAttackApproachTargetState lets it).
	if (calledByAI && !allowOutOfWeaponRangeTargets && !m_aggressiveStance
			&& obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
	{
		flags |= AI::WITHIN_ATTACK_RANGE;
	}

	// ... and a caller that has been told not to move at all right now takes only what it can shoot
	// from where it stands, whoever is playing.
	if (requireWithinWeaponRange)
	{
		flags |= AI::WITHIN_ATTACK_RANGE;
	}
	
	//
	// Instead of shroud affecting the ability to attack, it affects the ability to target.
	// The same checks apply as the old WeaponSet check (now commented out, search for getShroudedStatus)
	//
	// This used to carry "&& getPlayerType() == PLAYER_HUMAN", which is not a balance knob but a
	// hard if on who is playing: a computer player's units auto-acquired targets standing in fog it
	// could not see, and a human player's could not.  UNFOGGED is the only thing that engages
	// PartitionFilterFreeOfFog, and getNextMoodTarget is the shared path - attack states, guard, mob
	// members and base defence turrets all route through here - so the exemption covered every one
	// of them.  The AI now sees what a player sees, which is also what makes stealth work against it.
	//
	// A computer player in a mission, a Challenge or on a player's own map keeps EA's exemption:
	// those maps and their scripts were made for an opponent whose units see into the fog.  On an
	// official or random map every computer player, the civilians too, plays by the rule above.
	const Player *controller = obj->getControllingPlayer();
	if( controller && calledByAI && ( controller->getPlayerType() == PLAYER_HUMAN || controller->isForkMapComputer() ) )
	{
		flags |= AI::UNFOGGED;
	}

	//
	// Every caller picks what its weapons kill best for the time it takes rather than the nearest
	// thing (see aiTargetTier): a Humvee the Technical, a tank the tank, and whoever is shooting it
	// before anything it would have to drive to.
	//
	flags |= AI::PREFER_BEST_TARGET;

	//
	// ... and an aircraft only makes that long look forward - see PartitionFilterForwardArc.
	//
	scan.arc = 0;
	scan.arcRange = 0.0f;
	if( allowOutOfWeaponRangeTargets && obj->isKindOf( KINDOF_AIRCRAFT ) )
	{
		scan.arc = 1;
		scan.arcRange = obj->getLargestWeaponRange();
	}
	else if( !obj->isKindOf( KINDOF_AIRCRAFT ) )
	{
		scan.arc = 2;
		scan.arcRange = rangeToFindWithin;
		rangeToFindWithin += Weapon_elevationRangeBonus( rangeToFindWithin, FLT_MAX );
	}

	scan.range = rangeToFindWithin;
	scan.flags = flags;
	scan.info = getAttackInfo();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/* LOGIC-PARALLEL.md, P2: the frame's mood searches run ahead together, idle checks by the clock and
	 attack move scans.

	 Before the first update of a frame everybody awake looks ahead on the logic thread's job pool
	 (GameLogic::prepareAwakeRun), and a unit that will search this frame does it there: one that is idle,
	 has an idle turret or drives up to its target with one when its check by the clock is due, or an attack
	 move whose scan is. Each search keeps its answer and the fog questions it peeked. When a unit's own
	 update comes round, in the order the sleepy heap gives, it takes its answer only if its search is still
	 the same one, the target is still alive and every fog question asked again for real, in the job's
	 order, gives the job's answer; otherwise it searches itself as before. The answers see the world as it
	 stood before anybody's update, the same at any number of workers. The clocks and their random offset
	 stay where they were, on the logic thread, in heap order.

	 An attack move is searched ahead as the scan it would make at that moment: for anything it may close
	 with, or, shot at or held to its way, for what it can reach from where it stands. One shot at for the
	 first time in between asks the other search and leaves its answer unused; so does one whose fight ended
	 in this frame's update, which was busy when the searches ran. One that looked all round and met nobody
	 has its scan behind it (takeNobodyAhead) and marches on with the rest, on the job pool. */
namespace
{
	struct MoodSearch
	{
		AIUpdateInterface						*ai;
		AIUpdateInterface::MoodScan	scan;
		AttackMoveScan							attackMoveScan;
		Object											*victim;
		Bool												usable;
		ShroudPeekRecord						peeks;
	};

	enum
	{
		MOOD_SEARCH_SLOTS = 32,				///< scratch for JobSystem::threadSlot 0 to 31
		MOOD_SEARCH_CAPACITY = 16384	///< candidates one search may gather before it gives up to the logic thread
	};

	struct MoodSearchScratch
	{
		std::vector<Object *>	objects;
		std::vector<Real>			distSqr;
		SimpleObjectIterator	*iterator = NULL;
		Int										reserved = 0;		///< clumps the iterator holds blocks for, filled on the logic thread
	};

	/// a place for everybody awake; whoever searches takes the next free one, so which search is where means nothing
	std::vector<MoodSearch>	s_moodSearches;
	std::atomic<Int>				s_moodSearchCount( 0 );
	MoodSearchScratch				s_moodSearchScratch[ MOOD_SEARCH_SLOTS ];

	// what the searches running ahead looked at, for the slow frame log
	std::atomic<Int>				s_moodGathers( 0 );
	std::atomic<Int>				s_moodObjectsLookedAt( 0 );
	std::atomic<Int>				s_moodScans( 0 );

	// since the process started, for HEADLESS JOBS: searches run ahead and how many their units took,
	// all of them and the attack moves'
	Int											s_moodSearchesRun = 0;
	std::atomic<Int>				s_moodSearchesTaken( 0 );
	std::atomic<Int>				s_attackMoveSearchesRun( 0 );
	std::atomic<Int>				s_attackMoveSearchesTaken( 0 );

	void runMoodSearch( MoodSearch &s )
	{
		MoodSearchScratch &scratch = s_moodSearchScratch[ JobSystem::threadSlot() ];
		PartitionManager::JobQueryGuard guard;

		s.peeks.count = 0;
		s.peeks.overflowed = FALSE;
		s.peeks.playerIndex = 0;
		AI::ScanJob job;
		job.objects = &scratch.objects[ 0 ];
		job.distSqr = &scratch.distSqr[ 0 ];
		job.capacity = MOOD_SEARCH_CAPACITY;
		job.peeks = &s.peeks;
		job.iterator = scratch.iterator;
		job.aborted = FALSE;
		job.gathers = 0;
		job.objectsLookedAt = 0;
		job.scans = 0;

		s.victim = s.ai->runMoodScan( s.scan, &job );
		s.usable = !job.aborted && !guard.refused() && !s.peeks.overflowed;
		s_moodGathers += job.gathers;
		s_moodObjectsLookedAt += job.objectsLookedAt;
		s_moodScans += job.scans;
	}

	/** For a job, which only reads: whether the unit will search in its update this frame, and for what. */
	Bool willSearch( AIUpdateInterface *ai, UnsignedInt now, AIUpdateInterface::MoodScan &scan, AttackMoveScan &attackMoveScan )
	{
		// An AI a disable halts (a building out of power, anything EMPed or hacked) does not update, so it
		// never takes an answer, and its mood clock stands where it stopped: every frame of a brownout
		// searched for each dark Laser Defense turret all over again. 15 of them over a crowd of 600
		// were 6.4 ms of every frame (GitHub #216).
		if( ai->friend_getObject()->isAIHaltedByDisable() )
			return FALSE;
		// an attack move scans on its own clock (AIAttackMoveToState::update), everybody else on the mood clock
		attackMoveScan = ai->getAttackMoveScan( now );
		const Bool attackMove = attackMoveScan != ATTACK_MOVE_NO_SCAN;
		if( !attackMove && ai->getNextMoodCheckTime() > now )
			return FALSE;
		const Bool idleLook = !attackMove && ( ai->isIdle() || ai->turretLooksForTargets( now ) );
		if( !attackMove && !idleLook && !ai->looksForTurretTargetOnTheWay() )
			return FALSE;
		if( !ai->wouldSearchForMoodTarget( idleLook ) )
			return FALSE;
		Object *answer = NULL;
		return ai->describeMoodScan( TRUE, attackMove, attackMoveScan == ATTACK_MOVE_SCANS_IN_REACH, scan, &answer );
	}
}

/** For GameLogic::prepareAwakeRun, before up to modulesAwake units look ahead on the job pool. */
void AIUpdate_makeRoomForMoodSearches( Int modulesAwake )
{
	s_moodSearchCount = 0;
	if( (Int)s_moodSearches.size() < modulesAwake )
		s_moodSearches.resize( modulesAwake );

	/* A gather holds each object once and gives up past MOOD_SEARCH_CAPACITY, so no job's iterator
		 fills past the smaller of the two. Its pool blocks are taken here, on the logic thread, by one
		 throwaway fill that recycle() keeps as spares: a job then takes nothing from the pool (the
		 iterator's blocks were the last allocations from a job in HEADLESS JOBS, TODO 190). */
	const Int fill = min( ThePartitionManager->getModuleCount(), (Int)MOOD_SEARCH_CAPACITY );
	const Int slots = min( JobSystem::workerCount() + 1, (Int)MOOD_SEARCH_SLOTS );
	for( Int s = 0; s < slots; ++s )
	{
		MoodSearchScratch &scratch = s_moodSearchScratch[ s ];
		if( (Int)scratch.objects.size() < (Int)MOOD_SEARCH_CAPACITY )
		{
			scratch.objects.resize( MOOD_SEARCH_CAPACITY );
			scratch.distSqr.resize( MOOD_SEARCH_CAPACITY );
		}
		if( scratch.iterator == NULL )
		{
			scratch.iterator = newInstance( SimpleObjectIterator );
			scratch.reserved = 0;
		}
		if( scratch.reserved < fill )
		{
			// at least twice what it had: in a battle the count creeps up tick after tick, and each step
			// filled every slot from the start again
			const Int reserve = min( max( fill, 2 * scratch.reserved ), (Int)MOOD_SEARCH_CAPACITY );
			Object *any = TheGameLogic->getFirstObject();
			for( Int i = 0; i < reserve; ++i )
				scratch.iterator->insert( any, 0.0f );
			scratch.iterator->recycle();
			scratch.reserved = reserve;
		}
	}
}

/// ... and after it
void AIUpdate_countMoodSearches( void )
{
	s_moodSearchesRun += s_moodSearchCount;
	PartitionManager::noteJobGathers( s_moodGathers.exchange( 0 ), s_moodObjectsLookedAt.exchange( 0 ) );
	AI::noteJobEnemyScans( s_moodScans.exchange( 0 ) );
}

//-------------------------------------------------------------------------------------------------
/** For a job. */
void AIUpdateInterface::searchMoodAhead()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	MoodScan scan;
	AttackMoveScan attackMoveScan;
	{
		// a unit whose question needs a whole range query is left to ask it in its own update
		PartitionManager::JobQueryGuard guard;
		if( !willSearch( this, now, scan, attackMoveScan ) || guard.refused() )
			return;
	}
	m_moodBatchFrame = now;
	m_moodBatchIndex = s_moodSearchCount++;
	MoodSearch &search = s_moodSearches[ m_moodBatchIndex ];
	search.ai = this;
	search.scan = scan;
	search.attackMoveScan = attackMoveScan;
	if( attackMoveScan != ATTACK_MOVE_NO_SCAN )
		++s_attackMoveSearchesRun;
	runMoodSearch( search );
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::foundNobodyAhead() const
{
	if( m_moodBatchFrame != TheGameLogic->getFrame() )
		return FALSE;
	const MoodSearch &search = s_moodSearches[ m_moodBatchIndex ];
	return search.attackMoveScan == ATTACK_MOVE_SCANS_ROUND && search.usable && search.victim == NULL && search.peeks.count == 0;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::takeNobodyAhead()
{
	if( !foundNobodyAhead() )
		return FALSE;
	m_moodBatchFrame = 0xFFFFFFFF;		// one answer, one take
	setNextMoodCheckTime( TheGameLogic->getFrame() + getAIUpdateModuleData()->m_moodAttackCheckRate );
	++s_moodSearchesTaken;
	++s_attackMoveSearchesTaken;
	return TRUE;
}

/// AI::reset, before every match
void AIUpdate_resetMoodSearches( void )
{
	s_moodSearches.clear();
	for( Int s = 0; s < MOOD_SEARCH_SLOTS; ++s )
	{
		if( s_moodSearchScratch[ s ].iterator )
		{
			s_moodSearchScratch[ s ].iterator->deleteInstance();
			s_moodSearchScratch[ s ].iterator = NULL;
		}
		s_moodSearchScratch[ s ].reserved = 0;
	}
}

/** getNextMoodTarget's idle check by the clock or attack move scan: TRUE with *victim when this
	* unit's search was run ahead and still stands, FALSE to search as before. */
Bool AIUpdate_takeMoodSearch( AIUpdateInterface *ai, const AIUpdateInterface::MoodScan &scan, UnsignedInt now, Object **victim )
{
	if( ai->m_moodBatchFrame != now )
		return FALSE;
	ai->m_moodBatchFrame = 0xFFFFFFFF;		// one answer, one take
	const MoodSearch &s = s_moodSearches[ ai->m_moodBatchIndex ];
	if( s.ai != ai || !s.usable || !( s.scan == scan ) )
		return FALSE;
	if( s.victim != NULL && ( s.victim->isEffectivelyDead() || s.victim->isDestroyed() ) )
		return FALSE;
	if( !replayShroudPeeks( s.peeks ) )
		return FALSE;
	*victim = s.victim;
	++s_moodSearchesTaken;
	if( s.attackMoveScan != ATTACK_MOVE_NO_SCAN )
		++s_attackMoveSearchesTaken;
	return TRUE;
}

/** For the HEADLESS JOBS line (GameEngine.cpp). */
void AIUpdate_moodSearchCounts( Int &run, Int &taken, Int &attackMoveRun, Int &attackMoveTaken )
{
	run = s_moodSearchesRun;
	taken = s_moodSearchesTaken;
	attackMoveRun = s_attackMoveSearchesRun;
	attackMoveTaken = s_attackMoveSearchesTaken;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasNationalism() const
{
	const Player *player = getObject()->getControllingPlayer();
	if( player )
	{
		///@todo Find a better way to represent nationalism without hardcoding here (CBD)
		static const UpgradeTemplate *nationalismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Nationalism" );
		DEBUG_ASSERTCRASH( nationalismTemplate != NULL, ("AIUpdateInterface::hasNationalism - Nationalism upgrade not found\n") );
		if( nationalismTemplate )
			return player->hasUpgradeComplete( nationalismTemplate );
	}
	return FALSE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasFanaticism() const
{
	const Player *player = getObject()->getControllingPlayer();
	if( player )
	{
		///@todo Find a better way to represent fanaticism without hardcoding here (MAL)
		static const UpgradeTemplate *fanaticismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Fanaticism" );
		DEBUG_ASSERTCRASH( fanaticismTemplate != NULL, ("AIUpdateInterface::hasFanaticism - Fanaticism upgrade not found\n") );
		if( fanaticismTemplate )
			return player->hasUpgradeComplete( fanaticismTemplate );
	}
	return FALSE;
}

// ------------------------------------------------------------------------------------------------
// the horde module that owns the bonus tells us what it sees, instead of us walking every behavior
// module of the object to work it out again.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateMoraleBonus( Bool inHorde, Bool allowNationalism, HordeActionType type )
{
#ifdef ALLOW_DEMORALIZE
	if( isDemoralized() )
	{
		Object *us = getObject();

		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_DEMORALIZED );

		// a demoralized unit gets none of the three bonuses
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );

		Drawable *draw = us->getDrawable();
		if( draw && !us->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )
			draw->setTerrainDecal( TERRAIN_DECAL_DEMORALIZED );

		return;
	}

	getObject()->clearWeaponBonusCondition( WEAPONBONUSCONDITION_DEMORALIZED );
#endif

	//Lorenzen temporarily disabled, since it fights with the horde buff
	//Drawable *draw = getObject()->getDrawable();
	//if ( draw && !getObject()->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )
	//	draw->setTerrainDecal(TERRAIN_DECAL_NONE);

	switch( type )
	{
		case HORDEACTION_HORDE:
			evaluateNationalismBonusClassic( inHorde, allowNationalism );
			break;

		case HORDEACTION_HORDE_FIXED:
			evaluateNationalismBonus( inHorde, allowNationalism );
			break;
	}
}

// ------------------------------------------------------------------------------------------------
// the classic rule: nationalism and fanaticism are granted while the upgrades are owned and are
// never taken away again, even when the horde breaks up.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonusClassic( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
	else
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );

	if( allowNationalism && hasNationalism() )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );

		// FOR THE NEW GC INFANTRY GENERAL
		if( hasFanaticism() )
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		else
			us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
	}
	else
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
}

// ------------------------------------------------------------------------------------------------
// the fixed rule: all three bonuses follow the horde status, and fanaticism no longer needs
// nationalism to be owned as well.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonus( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );

		if( allowNationalism && hasNationalism() )
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		else
			us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );

		if( allowNationalism && hasFanaticism() )
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		else
			us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
	}
}

#ifdef ALLOW_DEMORALIZE
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::setDemoralized( UnsignedInt durationInFrames )
{
	UnsignedInt prevDemoralizedFrames = m_demoralizedFramesLeft;

	// overwrite the previous demoralized time left
	m_demoralizedFramesLeft = durationInFrames;

	// if we turned on or turned off we need to re-evaluate our bonus conditions
	if( (prevDemoralizedFrames == 0 && m_demoralizedFramesLeft > 0) ||
			(prevDemoralizedFrames > 0 && m_demoralizedFramesLeft == 0) )
	{

		// evaluate demoralization, nationalism, and horde effect as they are all intertwined
		Object *us = getObject();
		for( BehaviorModule** u = us->getBehaviorModules(); *u; ++u )
		{
			HordeUpdateInterface *hui = (*u)->getHordeUpdateInterface();
			if( hui )
				evaluateMoraleBonus( hui->isInHorde(), hui->isAllowedNationalism(), hui->getHordeActionType() );
		}

	}  // end if

}
#endif

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheCommandStore->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//ONLY NO TARGET VIA AI BUTTONS NEED BE IMPLEMENTED HERE!
							case GUI_COMMAND_STOP:
								ai->aiIdle( cmdSource );
								break;
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_ASSERTCRASH( 0, ("AIUpdate::privateCommandButton() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_ASSERTCRASH( 0, ("AIUpdate::privateCommandButton() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheCommandStore->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//LOCATION BASED COMMANDS ONLY VIA AI
							case GUI_COMMAND_NONE:
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_ASSERTCRASH( 0, ("AIUpdate::privateCommandButtonPosition() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_ASSERTCRASH( 0, ("AIUpdate::privateCommandButtonPosition() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
								break;
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		//Make sure the owner has the same command button.
		const CommandSet *commandSet = TheCommandStore->findCommandSet( owner->getCommandSetString() );
		if( commandSet )
		{
			for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
			{
				const CommandButton *aCommandButton = commandSet->getCommandButton(i);
				if( commandButton == aCommandButton )
				{
					//We found the matching command button so now order the unit to do what the button wants.
					switch( commandButton->getCommandType() )
					{
						//OBJECT BASED COMMANDS ONLY VIA AI
						case GUI_COMMAND_COMBATDROP:
							if( ai )
							{
								ai->aiCombatDrop( obj, *(obj->getPosition()), cmdSource );
							}
							break;
						default:
						{
							AsciiString myName = owner->getTemplate()->getName().str();
							AsciiString myNickname;
							AsciiString targetName = obj->getTemplate()->getName().str();
							AsciiString targetNickname;
							if( owner->getName().isNotEmpty() )
							{
								myNickname.format( "('%s')", owner->getName().str() );
							}
							if( obj->getName().isNotEmpty() )
							{
								targetNickname.format( "('%s')", obj->getName().str() );
							}

							DEBUG_ASSERTCRASH( 0, ("AIUpdate::privateCommandButtonPosition() -- unit %s %s, command %s at unit %s %s not implemented.",
								myName.str(), myNickname.str(), commandButton->getTextLabel().str(), targetName.str(), targetNickname.str() ) );
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
AIGroup *AIUpdateInterface::getGroup(void)
{
	return getObject()->getGroup();
}


///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::crc( Xfer *x )
{
	CRCGEN_LOG(("AIUpdateInterface::crc() begin - %8.8X\n", ((XferCRC *)x)->getCRC()));
	// extend base class
	UpdateModule::crc( x );

	xfer(x);

	CRCGEN_LOG(("AIUpdateInterface::crc() end - %8.8X\n", ((XferCRC *)x)->getCRC()));

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 5: the production rally point and its flag
	* 6: the out-of-bounds xfer of m_guardTargetType is fixed
	* 11: m_isMoving, which the duplicated m_isSafePath used to stand in place of
	* 12: m_allowedToChase
	* 13: m_pathfindFoundNothing
	* 14: the salvage return position and its flag
	* 16: the tunnel trip's goal and its flag
	* 17: how the tunnel trip's last leg is walked
	* 18: the target a helicopter keeps shooting while it moves away
	* 19: the radius a player's guard order set
	* 20: the aggressive stance
	* 21: the player's orders held until the exit path is done
	* 22: the auto garrison search
	* 23: the stuck ladder's state, the closest-path retry flag and the compact group goal
	* 24: the crowd scan kept between looks
	* 25: the last path's frame, the blocked state, the bump cap, the goal path index, the crowd
	*     filters and the route's band, none of them in the CRC (see the version line)
	* 26: the building or transport the production rally point sends the unit into, not in the CRC either
	* 27: the aggressive stance's post and its flag, not in the CRC either
	* 28: what an enter order's tunnel trip goes into, not in the CRC either
	* 29: how long a flow route has been held at a standstill, not in the CRC either */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::xfer( Xfer *xfer )
{
  // version
	/* crc() runs this same function, so every byte written here is also the object's CRC, and a new
		 field would split the CRC from every replay and pin recorded before it.  The CRC therefore sees
		 version 24 and none of what 25 adds, which is movement state the CRC'd positions already follow. */
  const XferVersion currentVersion = ( xfer->getXferMode() == XFER_CRC ) ? 24 : 30;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );
 
 // extend base class
  UpdateModule::xfer( xfer );
 
	xfer->xferUnsignedInt(&m_priorWaypointID);
	xfer->xferUnsignedInt(&m_currentWaypointID);
	xfer->xferSnapshot(m_stateMachine);
	xfer->xferBool(&m_isAiDead);
	xfer->xferBool(&m_isRecruitable);

	xfer->xferUnsignedInt(&m_nextEnemyScanTime);		
	xfer->xferObjectID(&m_currentVictimID);	
	xfer->xferReal(&m_desiredSpeed);
	xfer->xferUser(&m_lastCommandSource, sizeof(m_lastCommandSource));
	if (version < 6)
	{
		// the original wrote m_guardTargetType[0] and [1], then [1] and [2] - and [2] is one past the
		// end of a two-element array, landing on m_locationToGuard.  Read an old save exactly the way
		// it was written, so it still loads.
		xfer->xferUser(&m_guardTargetType[0], sizeof(m_guardTargetType));
		xfer->xferUser(&m_guardTargetType[1], sizeof(m_guardTargetType[1]));
		xfer->xferUser(&m_locationToGuard, sizeof(m_guardTargetType[1]));
	}
	else
	{
		xfer->xferUser(m_guardTargetType, sizeof(m_guardTargetType));
	}

	xfer->xferCoord3D(&m_locationToGuard);

	xfer->xferObjectID(&m_objectToGuard);

	AsciiString triggerName;
	if (m_areaToGuard) triggerName = m_areaToGuard->getTriggerName();
	xfer->xferAsciiString(&triggerName);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (triggerName.isNotEmpty()) {
			m_areaToGuard = TheTerrainLogic->getTriggerAreaByName(triggerName);
		}
	} 

	AsciiString attackName;
	if (m_attackInfo) attackName = m_attackInfo->getName();
	xfer->xferAsciiString(&attackName);
	if (xfer->getXferMode() == XFER_LOAD)
		m_attackInfoToLoad = attackName;	// looked up in loadPostProcess, once the script engine has its sets back

	xfer->xferInt(&m_waypointCount);
	if (m_waypointCount<0 || m_waypointCount>MAX_WAYPOINTS) {
		DEBUG_CRASH(("Invalid waypoint count %d, max = %d", m_waypointCount, MAX_WAYPOINTS));
		throw SC_INVALID_DATA;
	}
	Int i;
	for (i=0; i<m_waypointCount; i++) {
		xfer->xferCoord3D(&m_waypointQueue[i]);
	}
	xfer->xferInt(&m_waypointIndex);
	xfer->xferBool(&m_executingWaypointQueue);

	UnsignedInt id = INVALID_WAYPOINT_ID;
	if (m_completedWaypoint) {
		id = m_completedWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_completedWaypoint = TheTerrainLogic->getWaypointByID(id);
	}

	xfer->xferBool(&m_waitingForPath);
	Bool gotPath = (m_path != NULL);
	xfer->xferBool(&gotPath);
	if (xfer->getXferMode() == XFER_LOAD)	{
		if (gotPath) {
			m_path = newInstance(Path);
		}
	}
	if (gotPath) {
		xfer->xferSnapshot(m_path);
	}
	xfer->xferObjectID(&m_requestedVictimID);
	xfer->xferCoord3D(&m_requestedDestination);
	xfer->xferCoord3D(&m_requestedDestination2);

	// EA left it out ("we will recompute paths on load"), but the repath debounce reads it: a unit
	// ordered again within a tenth of a second of its last path waits on the retry timer, and a
	// loaded one queued at once.  Saved from version 25 on, at the end.
	//xfer->xferUnsignedInt(&m_pathTimestamp);
	
	xfer->xferObjectID(&m_ignoreObstacleID);
	xfer->xferReal(&m_pathExtraDistance);
	xfer->xferICoord2D(&m_pathfindGoalCell);
	xfer->xferICoord2D(&m_pathfindCurCell);

	// Not needed - jba.  (The first four are saved from version 25 on, at the end.)
	//Int					m_blockedFrames;						///< Number of frames we've been blocked.
	//Real				m_curMaxBlockedSpeed;				///< Max speed we can have and not run into blocking things.
	//Bool				m_isBlocked;
	//Bool				m_isBlockedAndStuck;				///< True if we are stuck & need to recompute path.
	//Bool				m_isInUpdate;
	//Bool				m_fixLocoInPostProcess;

	xfer->xferUnsignedInt(&m_ignoreCollisionsUntil);
	xfer->xferUnsignedInt(&m_queueForPathFrame);
	xfer->xferCoord3D(&m_finalPosition);
	xfer->xferBool(&m_doFinalPosition);
	xfer->xferBool(&m_isAttackPath);
	xfer->xferBool(&m_isFinalGoal);
	xfer->xferBool(&m_isApproachPath);
	xfer->xferBool(&m_isSafePath);
	xfer->xferBool(&m_movementComplete);
	if (version >= 11)
	{
		xfer->xferBool(&m_isMoving);
	}
	else
	{
		// Version 10 and earlier wrote m_isSafePath a second time in this slot, and m_isMoving
		// was never saved at all, so a loaded unit in an AIInternalMoveToState reported itself
		// as standing still.
		Bool safePathWrittenTwice = m_isSafePath;
		xfer->xferBool(&safePathWrittenTwice);
	}
	if (version >= 12)
	{
		// A unit saved while closing with something it picked out for itself keeps the permission
		// to close with it; before this it loaded as FALSE and turned back.
		xfer->xferBool(&m_allowedToChase);
	}
	xfer->xferBool(&m_upgradedLocomotors);
	xfer->xferBool(&m_canPathThroughUnits);
	xfer->xferBool(&m_randomlyOffsetMoodCheck);
	xfer->xferObjectID(&m_repulsor1);
	xfer->xferObjectID(&m_repulsor2);

	if (version < 3)
	{
		Int lastFrameMoved = 0;
		xfer->xferInt(&lastFrameMoved);
	}

	xfer->xferObjectID(&m_moveOutOfWay1);
	xfer->xferObjectID(&m_moveOutOfWay2);

	if (xfer->getXferMode() == XFER_LOAD && version < 4)
	{
		// Read in from .ini
		//LocomotorSet			m_locomotorSet;
		AsciiString setName;
		if (m_curLocomotorSet > LOCOMOTORSET_INVALID && m_curLocomotorSet < LOCOMOTORSET_COUNT) 
			setName = TheLocomotorSetNames[m_curLocomotorSet];

		xfer->xferAsciiString(&setName);

		if (setName.isNotEmpty()) 
			m_curLocomotorSet = (LocomotorSetType)INI::scanIndexList(setName.str(), TheLocomotorSetNames);

		m_fixLocoInPostProcess = TRUE;
	}
	else
	{
		if (xfer->getXferMode() == XFER_LOAD)
		{
			// our ctor choose a NORMAL set for us. it's simpler
			// to simply clear out whatever we have here and allow 
			// xferSelfAndCurLocoPtr() to continue to require a pristine,
			// empty set. (srj)
			m_locomotorSet.clear();
			m_curLocomotor = NULL;
		}
		m_locomotorSet.xferSelfAndCurLocoPtr(xfer, &m_curLocomotor);
		xfer->xferUser(&m_curLocomotorSet, sizeof(m_curLocomotorSet));
	}

	xfer->xferUser(&m_locomotorGoalType, sizeof(m_locomotorGoalType));
	xfer->xferCoord3D(&m_locomotorGoalData);

	for (i=0; i<MAX_TURRETS; i++) {
		if (m_turretAI[i]) {
			xfer->xferSnapshot(m_turretAI[i]);
		}
	}
	xfer->xferUser(&m_turretSyncFlag, sizeof(m_turretSyncFlag));
	xfer->xferUser(&m_attitude, sizeof(m_attitude));

	xfer->xferUnsignedInt(&m_nextMoodCheckTime);
	if (version == 1)	
	{
		// surrender + demoralize
#ifdef ALLOW_DEMORALIZE
		xfer->xferUnsignedInt(&m_demoralizedFramesLeft);
#else
		UnsignedInt demoralizedFramesLeft = 0;
		xfer->xferUnsignedInt(&demoralizedFramesLeft);
#endif
#ifdef ALLOW_SURRENDER
		xfer->xferUnsignedInt(&m_surrenderedFramesLeft);
		xfer->xferInt(&m_surrenderedPlayerIndex);
#else
		UnsignedInt surrenderedFramesLeft = 0;
		Int surrenderedPlayerIndex = 0;
		xfer->xferUnsignedInt(&surrenderedFramesLeft);
		xfer->xferInt(&surrenderedPlayerIndex);
#endif
	}
	else if (version == 2)
	{
#ifdef ALLOW_SURRENDER
		DEBUG_CRASH(("fix me ALLOW_SURRENDER"));	// should not happen
#endif
		// demoralize only
#ifdef ALLOW_DEMORALIZE
		xfer->xferUnsignedInt(&m_demoralizedFramesLeft);
#else
		UnsignedInt tmp0 = 0;
		xfer->xferUnsignedInt(&tmp0);
#endif
	}
	else
	{
		// else no surrender or demoralize
#ifdef ALLOW_SURRENDER
		DEBUG_CRASH(("fix me ALLOW_SURRENDER"));	// should not happen
#endif
#ifdef ALLOW_DEMORALIZE
		DEBUG_CRASH(("fix me ALLOW_DEMORALIZE"));	// should not happen
#endif
	}

	xfer->xferObjectID(&m_crateCreated);
	if (version < 3)
	{
		Int repulsorCountdown = 0;
		xfer->xferInt(&repulsorCountdown);
	}

	if (version >= 5)
	{
		xfer->xferCoord3D(&m_exitProductionRallyPoint);
		xfer->xferBool(&m_hasExitProductionRallyPoint);
	}

	if (version >= 7)
	{
		// the lane across the route.  An older save has none, and the ctor's 0.5 / not-valid means
		// every loaded unit re-seeds itself the first frame it drives, which is the right answer.
		xfer->xferReal(&m_laneFraction);
		xfer->xferBool(&m_laneFractionValid);
		xfer->xferUnsignedInt(&m_laneHoldFrame);
	}

	if (version >= 8)
	{
		// a lane handed down by the ordering group and not yet taken up.  Only a save made in the
		// few frames between the order and the path arriving carries one.
		xfer->xferReal(&m_pendingLane);
		xfer->xferBool(&m_hasPendingLane);
	}

	if (version >= 9)
	{
		/* The crowd model's lane, which is a distance and not a share, plus how long the unit has been held
			 up - a save made in the middle of a jam that came back with everybody patient again would
			 restart the jam from the beginning.  The band itself is not saved: it is derived from the
			 route and is rebuilt the first frame after the load. */
		xfer->xferReal(&m_crowdLat);
		xfer->xferBool(&m_crowdLatValid);
		xfer->xferReal(&m_pendingCrowdLat);
		xfer->xferBool(&m_hasPendingCrowdLat);
		xfer->xferUnsignedInt(&m_crowdHoldFrame);
		xfer->xferInt(&m_crowdQueued);
		xfer->xferInt(&m_crowdSide);
	}

	if (version >= 10)
	{
		// the slot across the group, which outlives the band and cannot be worked out again from
		// anything the unit can see on its own
		xfer->xferInt(&m_crowdLaneIdx);
		xfer->xferInt(&m_crowdLaneOf);
		xfer->xferReal(&m_crowdLaneSpace);
	}

	if (version >= 13)
	{
		// lives from one path search to the move state's next look at it, which a save can fall between
		xfer->xferBool(&m_pathfindFoundNothing);
	}

	if (version >= 14)
	{
		// a save made while the unit is on its way to a salvage crate owes it the walk back
		xfer->xferCoord3D(&m_salvageReturnPosition);
		xfer->xferBool(&m_hasSalvageReturnPosition);
	}

	if (version >= 15)
	{
		/* Where a group's planned lane was saved. Groups plan no lanes any more, so a save writes none
			 and a load reads an older save's corners and drops them: the unit searches for its own path. */
		UnsignedShort corners = 0;
		xfer->xferUnsignedShort(&corners);
		for (Int k = 0; k < (Int)corners; k++)
		{
			Coord3D pos;
			Int layer = 0;
			xfer->xferCoord3D(&pos);
			xfer->xferInt(&layer);
		}
	}

	if (version >= 16)
	{
		// a save made between a tunnel's enter and the walk out of the far mouth owes the rest of the trip
		xfer->xferCoord3D(&m_tunnelTripGoal);
		xfer->xferBool(&m_hasTunnelTrip);
	}

	if (version >= 17)
	{
		// a computer's wave comes out fighting, a move order does not
		Int end = (Int)m_tunnelTripEnd;
		xfer->xferInt(&end);
		m_tunnelTripEnd = (TunnelTripEnd)end;
	}

	if (version >= 18)
	{
		xfer->xferObjectID(&m_withdrawTargetID);
		xfer->xferUnsignedInt(&m_withdrawFrame);
	}

	if (version >= 19)
		xfer->xferReal(&m_guardRadius);

	if (version >= 20)
		xfer->xferBool(&m_aggressiveStance);

	if (version >= 21)
	{
		Int count = (Int)m_ordersAfterExit.size();
		xfer->xferInt(&count);
		m_ordersAfterExit.resize(count);
		for (Int i = 0; i < count; ++i)
			m_ordersAfterExit[i].doXfer(xfer);
	}

	if (version >= 22)
	{
		// a save made while a soldier is on his way to a building owes him the rest of the search
		xfer->xferBool(&m_isSeekingGarrison);
		xfer->xferCoord3D(&m_garrisonSearchCenter);
		xfer->xferSTLObjectIDVector(&m_garrisonSearchTried);
	}

	if (version >= 23)
	{
		// the stuck ladder: a save mid-episode resumes on the same rung and the same counts.  The
		// head-on and side-step pair is written by the collisions after doLocomotor and read by the
		// next one, so it crosses the frame a save is taken on too.
		xfer->xferInt(&m_noProgress);
		xfer->xferInt(&m_headOnFrames);
		xfer->xferBool(&m_headOnSeen);
		xfer->xferCoord2D(&m_sideStep);
		xfer->xferBool(&m_sideStepSeen);
		xfer->xferCoord3D(&m_lastProgressPos);
		xfer->xferReal(&m_lastProgressAngle);
		xfer->xferReal(&m_lastProgressTurn);
		xfer->xferCoord3D(&m_ditherFrom);
		xfer->xferUnsignedInt(&m_ditherFrame);
		xfer->xferReal(&m_ditherTravel);
		xfer->xferInt(&m_rescueStage);
		xfer->xferCoord3D(&m_rescueTo);
		xfer->xferUnsignedInt(&m_rescueUntil);
		xfer->xferUnsignedInt(&m_rescueCool);
		xfer->xferBool(&m_retryPath);
		xfer->xferBool(&m_compactGoal);
	}

	if (version >= 24)
	{
		// The neighbour scan crowdSteer reuses between its staggered looks.  Without it every loaded
		// unit looked on its first crowd frame, where the game that was saved read the copy.  An
		// invalid copy is never read (the next frame scans) and its fields were never set, so only a
		// valid one is written.
		CrowdScan &s = m_crowdScan;
		xfer->xferBool(&s.valid);
	}
	if (version >= 24 && m_crowdScan.valid)
	{
		CrowdScan &s = m_crowdScan;
		xfer->xferReal(&s.sep);
		xfer->xferObjectID(&s.blocker);
		xfer->xferObjectID(&s.joiner);
		xfer->xferReal(&s.joinerSide);
		xfer->xferReal(&s.joinerR);
		xfer->xferBool(&s.giveWay);
		xfer->xferReal(&s.giveWayLat);
		xfer->xferInt(&s.rank);
		xfer->xferBool(&s.touching);
		xfer->xferBool(&s.crossing);
		xfer->xferInt(&s.nearCount);
		if (s.nearCount < 0 || s.nearCount > CROWD_SCAN_NEAR_MAX)
			throw SC_INVALID_DATA;
		for (Int n = 0; n < s.nearCount; ++n)
		{
			xfer->xferReal(&s.nearLat[n]);
			xfer->xferReal(&s.nearR[n]);
		}
		xfer->xferBool(&s.packAny);
		xfer->xferReal(&s.packLo);
		xfer->xferReal(&s.packHi);
	}

	if (version >= 25)
	{
		/* What the movement carries from one frame to the next and a load used to start afresh: the
			 repath debounce's clock, the blocked state and its speed caps, the goal path's next index, the
			 crowd model's filters and the band measured along the route.  The band is not measured again
			 on load: it probes the ground beside the route as it stood when the route was handed out. */
		xfer->xferUnsignedInt(&m_pathTimestamp);
		xfer->xferInt(&m_blockedFrames);
		xfer->xferReal(&m_curMaxBlockedSpeed);
		xfer->xferBool(&m_isBlocked);
		xfer->xferBool(&m_isBlockedAndStuck);
		xfer->xferReal(&m_bumpSpeedLimit);
		xfer->xferInt(&m_nextGoalPathIndex);
		xfer->xferInt(&m_crowdFit);
		xfer->xferInt(&m_crowdSample);
		xfer->xferReal(&m_crowdSepSmooth);
		xfer->xferReal(&m_crowdCap);
		xfer->xferBool(&m_crowdCapValid);
		xfer->xferReal(&m_crowdAim);
		xfer->xferBool(&m_crowdAimValid);
		Bool hasCorridor = m_corridor != NULL;
		xfer->xferBool(&hasCorridor);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			if (m_corridor)
				delete m_corridor;
			m_corridor = hasCorridor ? new CrowdCorridor : NULL;
		}
		if (hasCorridor)
			m_corridor->xferSamples(xfer);
	}

	if (version >= 26)
	{
		// a save made on the exit path, or on the walk to the building, owes the unit its way in
		xfer->xferObjectID(&m_exitProductionRallyTarget);
		xfer->xferBool(&m_exitProductionRallyEntered);
	}

	if (version >= 27)
	{
		// a save made mid-chase on the aggressive stance owes the unit its walk home
		xfer->xferCoord3D(&m_leashPost);
		xfer->xferBool(&m_hasLeashPost);
	}

	if (version >= 28)
	{
		// a save made underground on the way to a building owes the unit its way in
		xfer->xferObjectID(&m_tunnelTripTarget);
	}

	if (version >= 29)
	{
		// a save made while a hull is held up owes it the count that stops its turning on the spot
		xfer->xferInt(&m_heldFrames);
	}

	if (version >= 30)
	{
		// a save made while a fighting trip walks to its near mouth owes it the way in
		xfer->xferObjectID(&m_tunnelTripEntrance);
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::loadPostProcess( void )
{
	UpdateModule::loadPostProcess();

	if (m_attackInfoToLoad.isNotEmpty())
	{
		m_attackInfo = TheScriptEngine->getAttackInfo(m_attackInfoToLoad);
		m_attackInfoToLoad.clear();
	}

	if (m_fixLocoInPostProcess && m_curLocomotorSet!=LOCOMOTORSET_INVALID)
	{
		m_fixLocoInPostProcess = FALSE;

		LocomotorSetType lst = m_curLocomotorSet;
		// Set the current to invalid, because chooseLocomotorSet aborts if it is already set to the desired value.
		m_curLocomotorSet = LOCOMOTORSET_INVALID;
		chooseLocomotorSet(lst);
	}
	refreshOwnerSpeed();

	// A save with the pathfinder's map in it puts every cell back as it was once every object has
	// loaded (Pathfinder::loadPostProcess), and this unit keeps the cells it saved.  From an older one
	// each unit puts itself back.
	const Bool mapFromSave = TheAI->pathfinder()->isUnitMapFromSave();

	// A unit waiting for its path is on its way as much as one driving: it keeps the goal it holds,
	// or another unit takes the spot it was ordered to.
	if (!mapFromSave && !isMoving() && !m_waitingForPath) {
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal(getObject(), getObject()->getPosition(), getObject()->getLayer());
		m_pathfindCurCell.x = -1;
		m_pathfindCurCell.y = -1;
		TheAI->pathfinder()->updatePos(getObject(), getObject()->getPosition());
	}	else if (!mapFromSave && m_pathfindGoalCell.x >= 0 && m_pathfindGoalCell.y >= 0) {
		// a quarter cell in: updateGoal floors the position for a unit that centres in a cell and
		// rounds it for one that does not, and from the middle of the cell rounding went one over
		Coord3D goalPos;
		goalPos.x = m_pathfindGoalCell.x * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.25f;
		goalPos.y = m_pathfindGoalCell.y * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.25f;
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
	}

	// A save before GameLogic 18 has no pathfinder queue, so a unit that was in it when the game was
	// saved comes back waiting for a path nobody is going to look for, and stands for the rest of the
	// match.  From 18 on it is still in the queue and queueForPath turns it away.  One waiting on the
	// retry timer is asked for again by update() and needs nothing here.
	if (m_waitingForPath && m_queueForPathFrame == 0)
		queueForPathOrRetry();

}  // end loadPostProcess

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int AIUpdateInterface::friend_getWaypointGoalPathSize() const 
{ 
			//
			// it is VERY IMPORTANT to check for the current state type as being follow-path, 
			// because "getGoalPath" and friends are used for other things (eg, jet takeoff and landing).
			// if you don't do this check, you will end up with really bizarre behavior in obscure jet-related
			// cases, and our users will all laugh at us.
			//
			// the goalpath should really be completely private, but at this point, this ugly scheme
			// has to be lived with. (srj)
			//
	if (getAIStateType() != AI_FOLLOW_PATH)
		return 0;

	return getStateMachine()->getGoalPathSize(); 
}

// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasLocomotorForSurface(LocomotorSurfaceType surfaceType)
{
	LocomotorSurfaceTypeMask surfaceMask = (LocomotorSurfaceTypeMask)surfaceType;
	if (m_locomotorSet.findLocomotor(surfaceMask))
		return TRUE;
	else
		return FALSE;
}

// ------------------------------------------------------------------------------------------------
