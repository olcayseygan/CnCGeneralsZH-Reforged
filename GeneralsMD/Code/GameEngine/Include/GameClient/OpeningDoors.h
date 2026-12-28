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
// The end of the game's own opening: the main menu and its map load under the table (Main/OpeningTable.cpp), then two
// doors carry the emblem's halves together over it and open on the menu.  Drawing only.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENING_DOORS_H_
#define _OPENING_DOORS_H_

#include "Lib/BaseType.h"

/// isShort: the table gives way to the menu without doors (Skip Intro)
void OpeningDoors_begin( Bool isShort );
/// once a picture; again on top of whatever has come up since
void OpeningDoors_update( void );
/// the same while a map loads, percent of it done
void OpeningDoors_updateLoad( Int percent );
/// from the engine's start until the doors have opened: what comes up behind them does not show
Bool OpeningDoors_areUp( void );
/// the player's key or click, which the menu does not get while they stand
Bool OpeningDoors_takePress( void );

#endif // _OPENING_DOORS_H_
