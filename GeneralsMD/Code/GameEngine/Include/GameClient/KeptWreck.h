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

// FILE: KeptWreck.h
// The Wrecks Stay option (KeepWrecks).  A destroyed vehicle's hulk and a fallen building's ruin lie
// where they came to rest until a vehicle drives through them or something is built on them.  Client
// only: the objects die and go on their own frames as ever, and nothing in the simulation asks about
// a wreck, so two machines with the option set differently play the same match.

#pragma once

#include <memory>

#include "Common/GameCommon.h"
#include "GameClient/AircraftCrash.h"
#include "Lib/BaseType.h"

struct Coord3D;
class GeometryInfo;

class KeptWreck
{
public:
	enum Fate
	{
		STAYS,
		BURNS,		///< taken in the player's sight: it burns away
		GONE			///< taken where he could not see it: dropped once he looks, or at once if he never saw it or it was cleared
	};

	/// How often a wreck asks the partition what is on it.  A bike at full speed is over a hulk for longer.
	enum { PROBE_FRAMES = LOGICFRAMES_PER_SECOND / 10 };
	/// Past this many the oldest goes: a wreck is a model drawn every frame it is in view.
	enum { MOST_HULKS = 150, MOST_RUINS = 40 };

	KeptWreck( void ) : m_viewer( 0 ), m_probedFrame( 0 ), m_seen( FALSE ), m_trafficLeft( FALSE ), m_taken( FALSE ),
		m_cleared( FALSE ), m_missed( FALSE ), m_alone( FALSE ) { }

	/// The option, outside Classic graphics.  Read every time, so unticking it clears the field.
	static Bool areKept( void );

	/** How this player sees the ground a wreck lies on.  As a prop is seen, but where the fog meets the
		* black, which a prop calls partly clear, it is fogged: nobody is looking there.  Main thread. */
	static ObjectShroudStatus getSight( Int viewer, const Coord3D &ground );

	/** Whether this is the frame to probe on, told once however many passes draw the frame.  Wrecks of
		* different phases take different frames. */
	Bool takeProbe( UnsignedInt frame, UnsignedInt phase );

	/** Asks the partition what stands on it that this machine's player may know of.  Main thread,
		* outside the tick's window. */
	void probe( const Coord3D &position, Real angle, const GeometryInfo &footprint );

	/** What a probe found.  A vehicle that was over it from the start (the tank that crushed it, the one
		* beside it in the column) has to leave before one driving over counts. */
	void touch( Bool drivenOver, Bool builtOn );

	/// Taken by nothing on the ground: the option went off, or there are too many.  It leaves the fog too.
	void clearAway( void ) { m_taken = TRUE; m_cleared = TRUE; }
	Bool isTaken( void ) const { return m_taken; }

	/** Whether a building this player has seen stands on that ground: a body stopping short in the fog
		* would tell him of any other.  Main thread, outside the tick's window. */
	static Bool isBuiltOn( Int viewer, const Coord3D &position, Real angle, const GeometryInfo &footprint );

	/// TRUE the first time it is asked after its object went.
	Bool leaveObject( void ) { const Bool first = !m_alone; m_alone = TRUE; return first; }

	/// A plane that is still ploughing on or burning, until endSlide; NULL for every other wreck.
	CrashSlide *getSlide( void ) const { return m_slide.get(); }
	void beginSlide( const CrashSlide::Touchdown &touchdown ) { m_slide.reset( new CrashSlide( touchdown ) ); }
	void endSlide( void ) { m_slide.reset(); }

	/// The player saw it die, before it came to rest.
	void noteSeen( Int viewer ) { m_viewer = viewer; m_seen = TRUE; }

	/// What becomes of it, asked every pass with how this player sees the ground under it.
	Fate look( Int viewer, ObjectShroudStatus sight );

	/// Drawn: in sight, or in the fog where he saw it.
	Bool isShown( ObjectShroudStatus sight ) const { return isInSight( sight ) || ( m_seen && sight == OBJECTSHROUD_FOGGED ); }

	static Bool isInSight( ObjectShroudStatus sight ) { return sight <= OBJECTSHROUD_PARTIAL_CLEAR; }

private:
	Int m_viewer;					///< whose eyes m_seen speaks for; an observer changes them
	UnsignedInt m_probedFrame;
	Bool m_seen;
	Bool m_trafficLeft;		///< nothing has been over it at one probe at least
	Bool m_taken;
	Bool m_cleared;				///< by clearAway, so not kept from him until he looks
	Bool m_missed;				///< taken out of his sight
	Bool m_alone;					///< its object has gone
	std::unique_ptr<CrashSlide> m_slide;
};
