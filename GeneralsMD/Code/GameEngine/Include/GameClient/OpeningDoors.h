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
// FILE: OpeningDoors.h ///////////////////////////////////////////////////////////////////////////
//
// The end of the game's own opening: two doors carry the emblem's halves together over the table the game loaded under
// (Main/OpeningTable.cpp), the main menu is built behind them, and they open on it.  Drawing only.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENING_DOORS_H_
#define _OPENING_DOORS_H_

#include "Lib/BaseType.h"

void OpeningDoors_begin( void );
/// once a picture; again on top of whatever has come up since
void OpeningDoors_update( void );
Bool OpeningDoors_areUp( void );
/// nothing of what comes up behind them shows: the main menu may
Bool OpeningDoors_hideMenu( void );
/// the player's key or click, which the menu does not get while they stand
Bool OpeningDoors_takePress( void );

#endif // _OPENING_DOORS_H_
