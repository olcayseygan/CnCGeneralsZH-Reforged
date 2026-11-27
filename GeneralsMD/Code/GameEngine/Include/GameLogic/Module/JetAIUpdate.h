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

// JetAIUpdate.h //////////
// Author: Steven Johnson, June 2002
 
#pragma once

#ifndef _JET_AI_UPDATE_H_
#define _JET_AI_UPDATE_H_

#include "Common/STLTypedefs.h"
#include "Common/GameMemory.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Module/AIUpdate.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------


//-------------------------------------------------------------------------------------------------
class JetAIUpdateModuleData : public AIUpdateModuleData
{
public:
	Real										m_outOfAmmoDamagePerSecond;				/**< amount of damage to take per SEC (not per frame) when out of ammo
																																	note that it's expressed as a percent of max health, not an absolute */
	Real										m_takeoffDistForMaxLift;					///< percent of distance from start (100%) to end (0%) that gives us max lift. Higher value lifts off sooner.
	Real										m_minHeight;											///< how far off the ground to lift the drawable when taxiing
	Real										m_parkingOffset;									///< tweaking the park loc
	Real										m_sneakyOffsetWhenAttacking;			///< our sneaky offset when attacking (or zero)
	Bool										m_keepsParkingSpaceWhenAirborne;	///< if t, keeps its parking space reservation even when airborne
	Bool										m_needsRunway;										///< if t, needs runways to takeoff/land
	DurationFrames							m_takeoffPause;										///< pre-takeoff pause
	LocomotorSetType				m_attackingLoco;									///< custom attacking loco
	LocomotorSetType				m_returningLoco;									///< custom return-for-ammo loco
	DurationFrames							m_attackLocoPersistTime;					///< if we have a custom attack loco, it persists for this long after attack is done
	DurationFrames							m_attackersMissPersistTime;				///< how long after our attack we continue immunity
	DurationFrames							m_lockonTime;											///< time it takes for someone to lock-on to us.
	AsciiString							m_lockonCursor;										///< template used for lockon.
	Real										m_lockonInitialDist;							///< how far away the lockon cursor starts.
	RetailPerFrame										m_lockonFreq;											
	Real										m_lockonAngleSpin;								///< how many times to spin around it
	Real										m_lockonBlinky;								
	DurationFrames							m_returnToBaseIdleTime;						///< if we're idle for this long, return to base
	Real										m_kamikazeRange;									///< if nonzero, its one shot is itself, and with its target gone it takes the dearest enemy this near where it was sent

	JetAIUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
class JetAIUpdate : public AIUpdateInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( JetAIUpdate, "JetAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( JetAIUpdate, JetAIUpdateModuleData )

	virtual UpdateSleepTime update();

public:

	JetAIUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated();
	virtual void onDelete();

	virtual JetAIUpdate* getJetAIUpdate() { return this; }
	virtual const JetAIUpdate* getJetAIUpdate() const { return this; }

 	virtual void aiDoCommand(const AICommandParms* parms);
	virtual Bool chooseLocomotorSet(LocomotorSetType wst);
	virtual void setLocomotorGoalNone();
	virtual Bool isIdle() const;
	virtual Bool isTaxiingToParking() const; //only applies to jets interacting with runways.
	virtual Bool isReloading() const;

	virtual Bool isAllowedToMoveAwayFromUnit() const;
	virtual Bool getSneakyTargetingOffset(Coord3D* offset) const;
	virtual void addTargeter(ObjectID id, Bool add);
	virtual Bool isTemporarilyPreventingAimSuccess() const;
	virtual Bool isDoingGroundMovement() const;
	virtual void notifyVictimIsDead();
	virtual Bool isOutOfSpecialReloadAmmo() const;
	Bool isReturningForLanding() const;	///< flying back to its airfield on its own, empty or idle too long
	Bool isFlyingHome() const;					///< that, or flying back to where its dead airfield was
	Bool isGoingHomeOnItsOwn() const;		///< that, or flying to or circling the spot its airfield stood on

	const Coord3D* friend_getProducerLocation() const { return &m_producerLocation; }
	Real friend_getOutOfAmmoDamagePerSecond() const { return getJetAIUpdateModuleData()->m_outOfAmmoDamagePerSecond; }
	Bool friend_hadAirfield() const { return getFlag(HAD_AIRFIELD); }
	Bool friend_keepsParkingSpaceWhenAirborne() const { return getJetAIUpdateModuleData()->m_keepsParkingSpaceWhenAirborne; }
	Bool friend_needsRunway() const { return getJetAIUpdateModuleData()->m_needsRunway; }
	Real friend_getTakeoffDistForMaxLift() const { return getJetAIUpdateModuleData()->m_takeoffDistForMaxLift; }
	Real friend_getMinHeight() const { return getJetAIUpdateModuleData()->m_minHeight; }
	Real friend_getParkingOffset() const { return getJetAIUpdateModuleData()->m_parkingOffset; }
	UnsignedInt friend_getTakeoffPause() const { return getJetAIUpdateModuleData()->m_takeoffPause; }
	void friend_setGoalPath( std::vector<Coord3D>* path ) { getStateMachine()->setGoalPath(path); }
	void friend_setTakeoffInProgress(Bool v) { setFlag(TAKEOFF_IN_PROGRESS, v); }
	void friend_setLandingInProgress(Bool v) { setFlag(LANDING_IN_PROGRESS, v); }
	void friend_setTaxiInProgress(Bool v) { setFlag(TAXI_IN_PROGRESS, v); }
	void friend_setUseSpecialReturnLoco(Bool v) { setFlag(USE_SPECIAL_RETURN_LOCO, v); }
	void friend_setAllowCircling(Bool v) { setFlag(ALLOW_CIRCLING, v); }
	Bool friend_isOnFinal() const { return getFlag(ON_FINAL); }
	void friend_setOnFinal(Bool v) { setFlag(ON_FINAL, v); }
	/// on the final nose away from the runway: which way it turns round, once picked (0 none, 1 left, -1 right)
	Int friend_getTurnRoundSide() const { return getFlag(TURN_ROUND_PICKED) ? (getFlag(TURN_ROUND_LEFT) ? 1 : -1) : 0; }
	void friend_setTurnRoundSide(Int side) { setFlag(TURN_ROUND_PICKED, side != 0); setFlag(TURN_ROUND_LEFT, side > 0); }
	Bool friend_isTurningFromReverse() const { return getFlag(TURNING_FROM_REVERSE); }
	void friend_setTurningFromReverse(Bool v) { setFlag(TURNING_FROM_REVERSE, v); }
	const Coord3D& friend_getLandingPosForHelipadStuff() const { return m_landingPosForHelipadStuff; }
	void friend_enableAfterburners(Bool v);
	void friend_setAllowAirLoco(Bool a);
	Bool friend_isTakeoffOrLandingInProgress() const
	{
		return (getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS));
	}
	void friend_addWaypointToGoalPath( const Coord3D &pos );
	AICommandType friend_getPendingCommandType() const;
	AICommandType friend_getHeldOrder( ObjectID& targetID, Coord3D& targetPos ) const;
	Bool friend_isRearming() const;
	void friend_purgePendingCommand();
	/// a kamikaze whose target dies on the way looks for another here, and dives here when there is none
	void friend_setKamikazeArea( const Coord3D *pos ) { m_kamikazeArea = *pos; }
	/// what a kamikaze was last sent at, held on the runway or flown: its most recent order's target
	ObjectID friend_getKamikazeTargetID() const { return m_mostRecentCommand.getTargetObjectID(); }
	/// put on its runway's threshold with its space reserved, it starts the takeoff roll now
	void friend_takeOffNow();

protected:

	virtual AIStateMachine* makeStateMachine();

	virtual void privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction );///< follow the path defined by the given array of points
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource );
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource );							///< enter the given object
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource );///< get repaired at repair depot

	void pruneDeadTargeters();
	void positionLockon();
	
	virtual Bool getTreatAsAircraftForLocoDistToGoal() const;
	Bool isParkedAt(const Object* obj) const;

private:

	enum FlagType
	{
		HAS_PENDING_COMMAND,
		ALLOW_AIR_LOCO,
		HAS_PRODUCER_LOCATION,
		TAKEOFF_IN_PROGRESS,
		LANDING_IN_PROGRESS,
		USE_SPECIAL_RETURN_LOCO,
		ALLOW_CIRCLING,
		ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD,
		TAXI_IN_PROGRESS,
		HAD_AIRFIELD,			///< it has belonged to an airfield at some point, so it was not placed on the map without one
		ON_FINAL,					///< landing, it has started its turn in or lined up, and stays on the final unless it goes round
		TURN_ROUND_PICKED,		///< on the final nose away from the runway, the side it turns round on is picked
		TURN_ROUND_LEFT,			///< and that side is left of the runway's centre line (seen landing)
		TURNING_FROM_REVERSE		///< nose was straight back on the centre line; that turn finishes before the join
	};

	Coord3D									m_producerLocation;		///< remember this, so that if our producer dies, we have a place to circle aimlessly
	AICommandParmsStorage		m_mostRecentCommand;
	AudioEventRTS						m_afterburnerSound;		///< Sound when afterburners on
	UnsignedInt							m_attackLocoExpireFrame;
	UnsignedInt							m_attackersMissExpireFrame;
	UnsignedInt							m_returnToBaseFrame;	///< if nonzero, return to base at this frame when we are idle, even if not out of ammo
	std::list<ObjectID>			m_targetedBy;					///< object(s) currently targeting us, if any
	UnsignedInt							m_untargetableExpireFrame;
	Drawable*								m_lockonDrawable;
	Int											m_flags;
	Coord3D									m_landingPosForHelipadStuff;
	Bool										m_enginesOn;					///<
	Coord3D									m_kamikazeArea;				///< where a kamikaze was sent (friend_setKamikazeArea)

	void getProducerLocation();
	void buildLockonDrawableIfNecessary();
	void doLandingCommand(Object *airfield, CommandSourceType cmdSource);
	Bool getFlag(FlagType f) const;
	void setFlag(FlagType f, Bool v);
};

#endif

