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

// RandomValue.h
// Random number generation system
// Author: Michael S. Booth, January 1998

#pragma once

#ifndef _RANDOM_VALUE_H_
#define _RANDOM_VALUE_H_

#include "Lib/BaseType.h"

extern void InitRandom( void );
extern void InitRandom( UnsignedInt seed );
/// the logic stream alone, inside a running match: a training episode starting over, never a match against people
extern void SeedGameLogicRandom( UnsignedInt seed );
extern UnsignedInt GetGameLogicRandomSeed( void );   ///< Get the seed (used for replays)
extern UnsignedInt GetGameLogicRandomSeedCRC( void );///< Get the seed (used for CRCs)

/// the whole logic stream, for a replay's rewind checkpoint
struct GameLogicRandomState
{
	UnsignedInt seed[ 6 ];
	UnsignedInt baseSeed;
};
extern GameLogicRandomState GetGameLogicRandomState( void );
extern void SetGameLogicRandomState( const GameLogicRandomState &state );

//--------------------------------------------------------------------------------------------------------------

#endif // _RANDOM_VALUE_H_
