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

// FILE: CaptureLook.h
// A building being taken: plates in the captor's colour turn over on its skin (captureshader.h).  The tick
// only leaves notes of who takes it and how far he is; between ticks the client turns them into the
// shader's numbers.  Nothing here is read back by the simulation.

#pragma once

#include "Common/GameCommon.h"
#include "GameClient/Color.h"
#include "Lib/BaseType.h"

class Drawable;
class Object;

/// What the scene asks for one building's draws.
struct CaptureLookForDraw
{
	Real		held;			///< how far the capture has gone, 0 to 1
	Real		won;			///< how far the moment after it has gone, 0 to 1
	Color		captor;		///< as this screen draws him
	Int			captorIndex;	///< the player's
};

/// The tick's half: @a captor is taking @a building and is @a progress (0 to 1) of the way through.
void CaptureLook_note( const Object *building, const Object *captor, Real progress );
/// The tick's half: @a building has just changed hands to @a captor.
void CaptureLook_noteWon( const Object *building, const Object *captor );

/// Once a client pass where no tick runs.
void CaptureLook_update( void );
void CaptureLook_reset( void );

/// FALSE when @a draw is not being taken.
Bool CaptureLook_getForDraw( const Drawable *draw, CaptureLookForDraw &look );

/// The buildings being taken, one after the other; NULL for one that is gone.
Int CaptureLook_count( void );
const Drawable *CaptureLook_nth( Int index, CaptureLookForDraw &look );

/// The 2003 blink stays on Direct3D 9, in Classic graphics and on the SDL device.
Bool CaptureLook_replacesFlash( void );
