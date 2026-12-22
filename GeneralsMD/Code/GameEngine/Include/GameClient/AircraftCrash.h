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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// FILE: AircraftCrash.h
// How a shot-down aircraft looks on its way down and along the ground.  The simulation gives it the
// path it falls on; how the body hangs on that path is only drawn, and so is everything a cargo plane
// or a bomber does once it is down, since its object goes the tick it hits the ground.  Client only.

#pragma once

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Lib/BaseType.h"

class Matrix3D;

/// The way the body leans while it falls, stepped on the retail clock.  Angles in radians.
struct FallLean
{
	Real noseDown;
	Real leftWingDown;		///< less than nothing with the right one down
	Real rollRate;

	/// The nose follows the path, pathDown below level.  One whose roll the logic does not turn goes
	/// over on one wing, faster and faster: side is 1 for the left one and -1 for the right.
	void stepPlane( Real pathDown, Real side, Bool isRolledByLogic );

	/// Nose heavy without its tail rotor, and tipped over by the air it falls through: fallShare is 0
	/// in the hover it was shot in and 1 at full fall.
	void stepHelicopter( Real fallShare, Real side, UnsignedInt frame );

	/// A helicopter on the ground, which tips onto its side.
	void stepDown( Real side );

	/// The leftWingDown stepDown ends at, level fore and aft.
	static Real getRestingLean( Real side );
};

class CrashSlide
{
public:
	/// How it touched the ground.  Speeds in units a logic tick.
	struct Touchdown
	{
		Coord3D position;
		Coord3D velocity;
		Real heading;
		Real noseDown;
		Real leftWingDown;
		Real belly;					///< how far the bottom of its model hangs under its middle
	};

	explicit CrashSlide( const Touchdown &touchdown );

	Bool isMoving( void ) const { return m_isMoving; }
	const Coord3D &getPosition( void ) const { return m_position; }
	Real getHeading( void ) const { return m_heading; }

	/// Where the next tick takes it, over the ground it lies on now.
	Coord3D getAhead( void ) const;

	/// One tick: to that ground, or no further where something is in its way.
	void step( const Coord3D &ground, Bool isBlocked );

	Matrix3D getTransform( void ) const;

	/// The logic ticks since this was last asked: none twice on one tick, and few after a long gap.
	Int takeTicks( UnsignedInt frame );

	/// Whether the fire on it has had its time.
	Bool isBurntOut( Real seconds ) const;

private:
	Coord3D m_position;			///< on the ground
	Real m_directionX;			///< the way it slides, which its nose turns off
	Real m_directionY;
	Real m_speed;
	Real m_heading;
	Real m_noseDown;
	Real m_noseRate;
	Real m_leftWingDown;
	Real m_wingRate;
	Real m_restingWing;			///< it comes to rest on one wing
	Real m_turnPerUnit;			///< and that wing drags it round
	Real m_belly;
	Real m_lift;						///< how far its middle is over the ground, up to the belly
	UnsignedInt m_frame;
	Int m_age;							///< logic ticks
	Bool m_isMoving;
};
