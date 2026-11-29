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

// FILE: ExportCaravanUpdate.h ////////////////////////////////////////////////////////////////////
//
// Turkiye's export caravan: a truck that drives itself between trade posts and is paid on arrival.
// A leg starts where the truck is; it heads for the farthest TradeObjects building its player owns
// (or a mutual ally owns, with AlliedPosts) at least MinimumDistance away.  Reaching it pays
// BaseAmount + AmountPerDistance x the straight distance driven, capped at MaximumAmount, through
// Player::earnIncome; then the next leg starts from there, usually straight back.  A truck killed
// on the road carries nothing home.  TripsBeforeRemoval > 0 removes the truck after that many paid
// legs (1 = a one-way export).  An order from its player takes over; the truck resumes its leg once
// it has stood idle for IdleResumeDelay.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __EXPORT_CARAVAN_UPDATE_H_
#define __EXPORT_CARAVAN_UPDATE_H_

#include "GameLogic/Module/UpdateModule.h"

class FXList;
class Player;

//-------------------------------------------------------------------------------------------------
class ExportCaravanUpdateModuleData : public UpdateModuleData
{
public:

	std::vector<AsciiString> m_tradeObjects;	///< templates (and their build variations) that are trade posts
	Bool m_alliedPosts;												///< a mutual ally's posts count as destinations too
	Int m_baseAmount;													///< paid on every arrival
	Real m_amountPerDistance;									///< and this much for every unit of straight distance driven
	Int m_maximumAmount;											///< cap on one arrival, 0 for none
	Real m_minimumDistance;										///< nearer posts are no destination, and a shorter leg pays nothing
	Real m_deliveryRadius;										///< arrived within the post's bounding radius plus this
	Int m_tripsBeforeRemoval;									///< paid legs before the truck is removed, 0 for never
	DurationFrames m_scanDelay;								///< game time between looks
	DurationFrames m_idleResumeDelay;					///< game time idle off its route before it heads out again
	const FXList *m_arrivalFX;								///< played on the truck when it is paid

	ExportCaravanUpdateModuleData();

	static void buildFieldParse( MultiIniFieldParse& p );
};

//-------------------------------------------------------------------------------------------------
class ExportCaravanUpdate : public UpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ExportCaravanUpdate, "ExportCaravanUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( ExportCaravanUpdate, ExportCaravanUpdateModuleData )

public:

	ExportCaravanUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update( void );

private:

	Bool isPostFor( const Object *post, const Player *player ) const;
	Object *pickDestination( const Player *player ) const;
	void startLeg( const Player *player );
	void driveTo( const Object *post );

	ObjectID m_destinationID;				///< the post this leg heads for, INVALID_ID between legs
	Coord3D m_legStart;							///< where the leg began, what the pay is measured from
	UnsignedInt m_idleSinceFrame;		///< first frame seen idle short of the post, 0 while not
	Int m_trips;										///< paid legs so far
};

#endif	// __EXPORT_CARAVAN_UPDATE_H_
