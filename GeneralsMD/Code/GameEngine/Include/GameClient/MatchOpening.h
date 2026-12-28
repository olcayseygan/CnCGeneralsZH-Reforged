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
// FILE: MatchOpening.h ///////////////////////////////////////////////////////////////////////////
//
// The first seconds of a match: the load board's doors open on it, the camera comes down to the player's base and a
// figure counts from five while the simulation is held (GameLogic::isOpeningHeld).  Drawing only: the count is read off
// the held frames, and nothing here reaches the logic.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MATCH_OPENING_H_
#define _MATCH_OPENING_H_

#include <memory>

#include "GameClient/MatchBoard.h"

/// takes the board, its doors shut, and opens them on the match
void MatchOpening_begin( std::unique_ptr< MatchBoard > board );
/// once a picture, before the view is drawn
void MatchOpening_update( void );
/// the count still runs: the command bar is away, and every other panel of the match with it
Bool MatchOpening_hidesPanels( void );
/// the match is left, or another one starts
void MatchOpening_end( void );

#endif // _MATCH_OPENING_H_
