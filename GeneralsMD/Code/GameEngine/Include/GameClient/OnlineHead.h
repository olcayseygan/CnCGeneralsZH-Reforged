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

// FILE: OnlineHead.h /////////////////////////////////////////////////////////////////////////////
//
// The head of every online page (OnlineHead.cpp): the tabs beside the title, the settings key and the power menu.  It
// stands over a side bar too, so they are always in reach.  OnlinePlay.cpp attaches, ticks and detaches it with the
// page's PLAY; the masters' own tabs stay as hidden windows, whose enabled state says which tab may be pressed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_HEAD_H_
#define _ONLINE_HEAD_H_

#include "Lib/BaseType.h"
#include "GameClient/OnlineHome.h"

struct OnlinePlayPage;

void onlineHeadAttach( const OnlinePlayPage &page );
void onlineHeadTick( Bool isOverBar );
void onlineHeadDetach( void );
Bool onlineHeadEscape( void );									///< closes the power menu; FALSE when it was not open
/// a tab pressed from a page's own part, one with no place in the row too: nothing while a match is asked for.  FALSE
/// where no page is up
Bool onlineHeadPress( UIStyle::OnlineTab tab );
/// signed out: every tab but the home's asks for the sign-in, until the next page
void onlineHeadSignIn( HomePress press );

#endif // _ONLINE_HEAD_H_
