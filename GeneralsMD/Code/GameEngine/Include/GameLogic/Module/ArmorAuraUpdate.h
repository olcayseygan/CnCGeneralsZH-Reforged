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

// FILE: ArmorAuraUpdate.h ////////////////////////////////////////////////////////////////////////
//
// Turkiye's Altay covers the infantry around it: every allied unit of AffectsKindOf (INFANTRY by
// default) within Radius takes DamageScalar of the damage it would have taken, through
// BodyModule::applyDamageScalar, undone with the reciprocal when it leaves.  Auras do not stack:
// a unit is held by one aura at a time (the first to scan it), and when that one lets go another
// that reaches it picks it up on its own next scan.  An aura lets go of everything while its tank
// is dead, sold, disabled (held aside), shut inside a container or short of RequiredUpgrade.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __ARMOR_AURA_UPDATE_H_
#define __ARMOR_AURA_UPDATE_H_

#include "GameLogic/Module/UpdateModule.h"

class UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class ArmorAuraUpdateModuleData : public UpdateModuleData
{
public:

	Real m_radius;										///< from the tank's centre, 2D
	Real m_damageScalar;							///< share of incoming damage a covered unit takes (80% = a fifth off)
	DurationFrames m_scanDelay;				///< game time between scans
	KindOfMaskType m_kindOf;					///< any of these is covered (INFANTRY by default)
	KindOfMaskType m_forbiddenKindOf;	///< none of these is
	AsciiString m_requiredUpgrade;		///< empty: always on

	ArmorAuraUpdateModuleData();

	static void buildFieldParse( MultiIniFieldParse& p );
};

//-------------------------------------------------------------------------------------------------
class ArmorAuraUpdate : public UpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ArmorAuraUpdate, "ArmorAuraUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( ArmorAuraUpdate, ArmorAuraUpdateModuleData )

public:

	ArmorAuraUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDelete( void );
	virtual UpdateSleepTime update( void );

	// runs while disabled, so that an EMP'd or unpowered tank lets go of the units it covers
	virtual DisabledMaskType getDisabledTypesToProcess() const { return DISABLEDMASK_ALL; }

private:

	Bool isActive( void ) const;
	Bool holds( ObjectID id ) const;
	static Bool heldByAnother( const ArmorAuraUpdate *self, ObjectID id );
	void release( ObjectID id );
	void releaseAll( void );

	const UpgradeTemplate *m_upgrade;		///< RequiredUpgrade resolved, NULL for none; from the template, not saved
	std::vector<ObjectID> m_held;				///< units this aura has put its scalar on, saved

	/* Every aura in the game, kept by the constructor and destructor, so a load rebuilds it and there
		 is nothing to save.  It only answers "does another aura hold this unit", which no order changes. */
	static ArmorAuraUpdate *s_first;
	ArmorAuraUpdate *m_next;
};

#endif	// __ARMOR_AURA_UPDATE_H_
