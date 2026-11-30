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

// FILE: SwarmStrikeSpecialPower.h ///////////////////////////////////////////////////////////////
//
// Turkiye's loitering munitions: within Radius of the click, the TargetCount most expensive enemies
// on the ground each take one Weapon shot, and TargetFX plays on each of them.  With RepeatTargets
// all TargetCount shots go: round the targets again, dearest first, or at the click with none.
// With a Drone, each shot is one of those jets instead, scrambled from the building's airfield
// (ParkingPlaceBehavior::scramble) and sent at its target.
// With a SwarmStrikeUpdate beside it the drones go up with no target: the swarm circles the click and
// the update sends them down a few at a time on the dearest enemies there (SwarmStrikeUpdate below).
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __SWARM_STRIKE_SPECIAL_POWER_H_
#define __SWARM_STRIKE_SPECIAL_POWER_H_

#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/Module/UpdateModule.h"

class FXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class SwarmStrikeSpecialPowerModuleData : public SpecialPowerModuleData
{
public:

	SwarmStrikeSpecialPowerModuleData( void );

	static void buildFieldParse( MultiIniFieldParse& p );

	/// UpgradeTargetCount = <science> [<science> ...] <count>: the first whose sciences the player all
	/// owns replaces TargetCount (parseSciencesThenValue)
	struct UpgradeTargetCount
	{
		ScienceVec m_sciences;
		Int m_count;
	};

	Real m_radius;
	Int m_targetCount;
	std::vector<UpgradeTargetCount> m_upgradeTargetCount;
	Bool m_repeatTargets;
	const WeaponTemplate *m_weapon;
	const FXList *m_targetFX;
	AsciiString m_droneName;
};

//-------------------------------------------------------------------------------------------------
class SwarmStrikeSpecialPower : public SpecialPowerModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SwarmStrikeSpecialPower, "SwarmStrikeSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SwarmStrikeSpecialPower, SwarmStrikeSpecialPowerModuleData )

public:

	SwarmStrikeSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor provided by memory pool object

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions );
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
};

//-------------------------------------------------------------------------------------------------
/** The swarm over its target.  Once the first drone is over the aim the swarm circles it for
	* LoiterTime, and every DiveInterval sends a wave down, each drone on the dearest enemy within the
	* power's Radius of the aim (a base defence counts double) that no drone of the swarm has struck yet,
	* else one no live drone is on; the waves grow so that the last drone has
	* gone when LoiterTime ends.  With nothing there a drone keeps circling, and at the end dives into the
	* aim.  A player with OverrideScience moves the aim with a right click while drones still circle
	* (the Particle Cannon's override, SpecialPowerUpdateInterface). */
//-------------------------------------------------------------------------------------------------
class SwarmStrikeUpdateModuleData : public ModuleData
{
public:

	DurationFrames m_loiterTime;
	DurationFrames m_diveInterval;
	Real m_loiterRadius;
	ScienceType m_overrideScience;

	SwarmStrikeUpdateModuleData( void );

	static void buildFieldParse( MultiIniFieldParse& p );
};

//-------------------------------------------------------------------------------------------------
class SwarmStrikeUpdate : public SpecialPowerUpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SwarmStrikeUpdate, "SwarmStrikeUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SwarmStrikeUpdate, SwarmStrikeUpdateModuleData )

public:

	SwarmStrikeUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor provided by memory pool object

	virtual SpecialPowerUpdateInterface* getSpecialPowerUpdateInterface() { return this; }
	virtual UpdateSleepTime update();
	// the drones fly on their own; the building being off or jammed holds nothing up
	virtual DisabledMaskType getDisabledTypesToProcess() const { return DISABLEDMASK_ALL; }

	/// SwarmStrikeSpecialPower's launch: count drones are on their way to loc, dives within radius of it
	void startSwarm( const Coord3D *loc, Int count, Real radius );

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) { return FALSE; }
	virtual Bool isSpecialAbility() const { return FALSE; }
	virtual Bool isSpecialPower() const { return TRUE; }
	virtual Bool isActive() const;
	virtual CommandOption getCommandOption() const { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const;
	virtual Bool doesSpecialPowerHaveOverridableDestination() const;
	virtual void setSpecialPowerOverridableDestination( const Coord3D *loc );
	virtual Bool isPowerCurrentlyInUse( const CommandButton *command = NULL ) const { return FALSE; }

private:

	void findDrones( void );
	void circle( Object *drone );
	void rankTargets( std::vector<Object*> &ranked ) const;
	Bool dive( Object *drone, const std::vector<Object*> &ranked, std::vector<ObjectID> &headings );

	struct Drone
	{
		ObjectID m_id;
		Int m_state;				///< SwarmDroneState (SwarmStrikeSpecialPower.cpp)
	};

	std::vector<Drone> m_drones;		///< in ObjectID order, which is launch order
	std::vector<ObjectID> m_struck;	///< every target a drone of this swarm was sent at, so later waves spread
	Coord3D m_aim;
	Real m_radius;							///< the power's Radius, where dives look for targets
	Int m_expected;							///< drones the launch scrambled, 0 when no swarm is up
	Int m_found;								///< of those, how many have joined m_drones
	UnsignedInt m_findUntil;		///< the last frame a scrambled drone may still be looked for
	UnsignedInt m_loiterEnd;		///< 0 until the first drone is over the aim
	UnsignedInt m_nextDive;
};

#endif  // end __SWARM_STRIKE_SPECIAL_POWER_H_
