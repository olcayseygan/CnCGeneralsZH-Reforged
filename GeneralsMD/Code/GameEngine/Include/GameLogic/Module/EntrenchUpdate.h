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

// FILE: EntrenchUpdate.h /////////////////////////////////////////////////////////////////////////
//
// Turkiye's Mehmetcik digs in: a soldier that has stood within MoveTolerance of one spot for
// DigInDelay takes DamageScalar of the damage it would have taken (BodyModule::applyDamageScalar,
// undone with the reciprocal) and carries BonusCondition (DUG_IN unless named), which its weapons
// turn into range through a WeaponBonus line.  Moving, riding in anything, or losing
// RequiredUpgrade clears both, and the wait starts again.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __ENTRENCH_UPDATE_H_
#define __ENTRENCH_UPDATE_H_

#include "GameLogic/Module/UpdateModule.h"

enum WeaponBonusConditionType : int;
class UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class EntrenchUpdateModuleData : public UpdateModuleData
{
public:

	DurationFrames m_digInDelay;								///< game time standing still before the soldier is dug in
	Real m_damageScalar;												///< share of incoming damage a dug-in soldier takes (75% = a quarter off)
	Real m_moveTolerance;												///< drift from the spot that still counts as standing still
	WeaponBonusConditionType m_bonusCondition;	///< set while dug in, DUG_IN by default
	AsciiString m_requiredUpgrade;							///< empty: always digs in

	EntrenchUpdateModuleData();

	static void buildFieldParse( MultiIniFieldParse& p );
};

//-------------------------------------------------------------------------------------------------
class EntrenchUpdate : public UpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( EntrenchUpdate, "EntrenchUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( EntrenchUpdate, EntrenchUpdateModuleData )

public:

	EntrenchUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update( void );

	Bool isDugIn( void ) const { return m_dugIn; }

private:

	Bool isAllowed( void ) const;
	void digIn( void );
	void climbOut( void );

	const UpgradeTemplate *m_upgrade;		///< RequiredUpgrade resolved, NULL for none; from the template, not saved

	Coord3D m_anchor;										///< where the soldier last stopped
	UnsignedInt m_stillSinceFrame;			///< frame it stopped there (or became allowed to dig)
	Bool m_anchorSet;
	Bool m_dugIn;												///< the damage scalar and bonus condition are on
};

#endif	// __ENTRENCH_UPDATE_H_
