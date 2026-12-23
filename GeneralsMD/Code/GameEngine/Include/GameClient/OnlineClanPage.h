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

// FILE: OnlineClanPage.h /////////////////////////////////////////////////////////////////////////
//
// The clan section of a player's profile (OnlineClanPage.cpp), which WOLProfileScreen.cpp opens, ticks and draws with
// its other sections.  On my own page everything about a clan is done here: founding one or answering an invitation
// without one; else the members, and what my role lets me do to them, to the clan and to those it asks in.  What takes
// something away asks first, in a box over the page.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_CLAN_PAGE_H_
#define _ONLINE_CLAN_PAGE_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/Online/OnlineProfile.h"

struct OnlineProfileView;

/// once a pass, whichever section is open: the server's answers, and the text fields while the clan section has them
void onlineClanPageTick( OnlineProfileView &view, Bool isOpen );
void onlineClanPageDraw( OnlineProfileView &view );
Int onlineClanPageMostTurned( const OnlineProfileView &view );
void onlineClanPageClose( void );							///< the page goes: its fields and its box with it

/// those here now by role and then ELO, the rest by who was here last
void onlineClanOrder( std::vector<OnlineClanMember> &members );
/// what a tag may hold of what was typed: capitals and digits, four at most
UnicodeString onlineClanTagOf( const UnicodeString &typed );
/// a member's role may do that to another
Bool onlineClanMayRemove( Int role, Int other );
/// what the server's code says, wait being the seconds a "toosoon" stands for
UnicodeString onlineClanRefusal( const AsciiString &code, Int wait );

#endif // _ONLINE_CLAN_PAGE_H_
