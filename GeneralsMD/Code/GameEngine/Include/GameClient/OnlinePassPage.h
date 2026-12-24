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

// FILE: OnlinePassPage.h /////////////////////////////////////////////////////////////////////////
//
// The battle pass's page (OnlinePassPage.cpp), drawn for WOLProfileScreen.cpp in the place of a player's: the season and
// my level, the skin to come, how XP is earned, the levels in a row with what each gives, all hundred of them at the
// foot, and the skin picked there on the live stage.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_PASS_PAGE_H_
#define _ONLINE_PASS_PAGE_H_

#include "Lib/BaseType.h"

struct OnlineBoard;

void onlinePassPageOpen( void );									///< on my level, the next skin on the stage
void onlinePassPageTick( void );									///< the server's answers as they come
void onlinePassPageDraw( const OnlineBoard &board );
void onlinePassPageTurn( Int levels );						///< the row of levels, by the wheel or a finger

#endif // _ONLINE_PASS_PAGE_H_
