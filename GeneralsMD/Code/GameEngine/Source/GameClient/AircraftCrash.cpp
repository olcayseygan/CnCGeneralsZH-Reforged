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

// FILE: AircraftCrash.cpp
// See AircraftCrash.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/AircraftCrash.h"
#include "WWMath/matrix3d.h"

namespace
{
	// the fall, in radians and retail frames
	const Real STEEPEST_NOSE_DOWN = 0.9f;
	const Real STEEPEST_NOSE_UP = 0.35f;	///< what a jet in one piece is drawn at (calcPhysicsXformHoverOrWings)
	const Real PLANE_EASE_FRAMES = 10.0f;
	const Real PLANE_ROLL_RATE = 0.035f;	///< sixty degrees a second
	const Real PLANE_ROLL_EASE_FRAMES = 20.0f;
	const Real PLANE_FURTHEST_ROLL = 1.3f;
	const Real HELICOPTER_EASE_FRAMES = 8.0f;
	const Real HELICOPTER_NOSE_DOWN = 0.3f;
	const Real HELICOPTER_NOSE_DOWN_FALLING = 0.35f;	///< on top of it at full fall
	const Real HELICOPTER_LEAN = 0.2f;
	const Real HELICOPTER_LEAN_FALLING = 0.6f;
	const Real HELICOPTER_SWING = 0.1f;
	const Real HELICOPTER_SWING_PER_FRAME = 0.3f;
	const Real DOWN_EASE_FRAMES = 4.0f;
	const Real DOWN_ON_ITS_SIDE = 0.6f;

	// the slide, in logic ticks
	const Real SPEED_KEPT = 0.955f;				///< a retail frame: a cargo plane at 76 a second goes about its own length
	const Real STOPPED = 0.05f;						///< units a tick
	const Real RESTING_WING = 0.12f;			///< seven degrees
	const Real TURN_PER_UNIT = 0.005f;		///< 80 units of ground turn it 23 degrees
	const Real LIFT_EASE_TICKS = 5.0f;
	/// The body rocking as it slaps down, a spring that overshoots once.
	const Real SETTLE_PULL = 0.08f;
	const Real SETTLE_DAMPING = 0.3f;
	const Real SETTLED = 0.001f;
	const Int MOST_TICKS = 4;							///< a longer gap is a pause or a hitch, not to be caught up on

	void ease( Real &angle, Real target, Real frames )
	{
		angle += ( target - angle ) / frames;
	}

	void settle( Real &angle, Real &rate, Real resting )
	{
		rate += ( resting - angle ) * SETTLE_PULL - rate * SETTLE_DAMPING;
		angle += rate;
	}
}

//-------------------------------------------------------------------------------------------------
void FallLean::stepPlane( Real pathDown, Real side, Bool isRolledByLogic )
{
	ease( noseDown, clamp( -STEEPEST_NOSE_UP, pathDown, STEEPEST_NOSE_DOWN ), PLANE_EASE_FRAMES );
	ease( rollRate, isRolledByLogic ? 0.0f : side * PLANE_ROLL_RATE, PLANE_ROLL_EASE_FRAMES );
	leftWingDown = clamp( -PLANE_FURTHEST_ROLL, leftWingDown + rollRate, PLANE_FURTHEST_ROLL );
}

//-------------------------------------------------------------------------------------------------
void FallLean::stepHelicopter( Real fallShare, Real side, UnsignedInt frame )
{
	const Real swing = HELICOPTER_SWING * WWMath::Sin( (Real)frame * HELICOPTER_SWING_PER_FRAME );
	ease( noseDown, HELICOPTER_NOSE_DOWN + HELICOPTER_NOSE_DOWN_FALLING * fallShare, HELICOPTER_EASE_FRAMES );
	ease( leftWingDown, side * ( HELICOPTER_LEAN + HELICOPTER_LEAN_FALLING * fallShare ) + swing, HELICOPTER_EASE_FRAMES );
}

//-------------------------------------------------------------------------------------------------
void FallLean::stepDown( Real side )
{
	ease( noseDown, 0.0f, DOWN_EASE_FRAMES );
	ease( leftWingDown, getRestingLean( side ), DOWN_EASE_FRAMES );
}

//-------------------------------------------------------------------------------------------------
Real FallLean::getRestingLean( Real side )
{
	return side * DOWN_ON_ITS_SIDE;
}

//-------------------------------------------------------------------------------------------------
CrashSlide::CrashSlide( const Touchdown &touchdown ) :
	m_position( touchdown.position ), m_directionX( 0.0f ), m_directionY( 0.0f ),
	m_speed( WWMath::Sqrt( touchdown.velocity.x * touchdown.velocity.x + touchdown.velocity.y * touchdown.velocity.y ) ),
	m_heading( touchdown.heading ), m_noseDown( touchdown.noseDown ), m_noseRate( 0.0f ),
	m_leftWingDown( touchdown.leftWingDown ), m_wingRate( 0.0f ),
	m_restingWing( touchdown.leftWingDown < 0.0f ? -RESTING_WING : RESTING_WING ),
	m_turnPerUnit( touchdown.leftWingDown < 0.0f ? -TURN_PER_UNIT : TURN_PER_UNIT ),
	m_belly( touchdown.belly ), m_lift( 0.0f ), m_frame( 0 ), m_age( 0 ), m_isMoving( TRUE )
{
	if( m_speed > 0.0f )
	{
		m_directionX = touchdown.velocity.x / m_speed;
		m_directionY = touchdown.velocity.y / m_speed;
	}
}

//-------------------------------------------------------------------------------------------------
Coord3D CrashSlide::getAhead( void ) const
{
	Coord3D ahead = m_position;
	ahead.x += m_directionX * m_speed;
	ahead.y += m_directionY * m_speed;
	return ahead;
}

//-------------------------------------------------------------------------------------------------
void CrashSlide::step( const Coord3D &ground, Bool isBlocked )
{
	++m_age;
	if( !m_isMoving )
		return;
	settle( m_noseDown, m_noseRate, 0.0f );
	settle( m_leftWingDown, m_wingRate, m_restingWing );
	ease( m_lift, m_belly, LIFT_EASE_TICKS );
	if( isBlocked )
		m_speed = 0.0f;
	else
	{
		m_position = ground;
		m_heading += m_turnPerUnit * m_speed;
		m_speed *= ConvertRetailPerFrameFactor( SPEED_KEPT );
	}
	const Bool isRocking = fabs( m_noseRate ) + fabs( m_wingRate ) > SETTLED;
	m_isMoving = m_speed > STOPPED || isRocking;
}

//-------------------------------------------------------------------------------------------------
Matrix3D CrashSlide::getTransform( void ) const
{
	Matrix3D transform( true );
	transform.Translate( m_position.x, m_position.y, m_position.z + m_lift );
	transform.Rotate_Z( m_heading );
	transform.Rotate_Y( m_noseDown );
	transform.Rotate_X( -m_leftWingDown );
	return transform;
}

//-------------------------------------------------------------------------------------------------
Int CrashSlide::takeTicks( UnsignedInt frame )
{
	const Int ticks = m_frame == 0 ? 1 : (Int)( frame - m_frame );
	m_frame = frame;
	return min( ticks, MOST_TICKS );
}

//-------------------------------------------------------------------------------------------------
Bool CrashSlide::isBurntOut( Real seconds ) const
{
	return m_age > (Int)( seconds * LOGICFRAMES_PER_GAME_SECOND );
}
