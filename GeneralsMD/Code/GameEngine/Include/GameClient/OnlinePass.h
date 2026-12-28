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

// FILE: OnlinePass.h /////////////////////////////////////////////////////////////////////////////
//
// The battle pass as the online pages draw it (OnlinePass.cpp): the skins it gives, with their pictures, the diamond
// its level stands in, the bars XP fills, the strip over PLAY on the home and the end screen's of what a match brought.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_PASS_H_
#define _ONLINE_PASS_H_

#include "Lib/BaseType.h"
#include "GameClient/Color.h"

class GameWindow;
struct OnlinePass;
struct OnlineXp;

struct OnlinePassSkin
{
	Int id;															///< the account's number for it, as the server sends it
	const char *unit;										///< the object it dresses
	const char *unitLabel, *label;			///< string table labels
};
const OnlinePassSkin *onlinePassSkin( Int id );		///< NULL for one this build has not heard of
/// which of the pass's skins opens next, the last one once all are open; -1 for a pass without any
Int onlinePassNextSkin( const OnlinePass &pass );
/// the season's name in the player's language, of the two the server sends
UnicodeString onlinePassSeasonName( const AsciiString name[ 2 ] );
/// its picture on the blue ground all of them stand on, nothing but the ground for an unknown one
void onlinePassPicture( const IRegion2D &at, Int skin );
/// a skin of any kind, the pass's or not, goes on in the place of whatever its unit wore there
void onlineWearSkin( Int id );

/// a player's level on the small plate over his picture's corner: never the pass's diamond
void onlineLevelPlate( const IRegion2D &at, Int level, Int text1080 );
void onlineDiamond( Int centre, Int middle, Int reach, Color fill, Color edge, Real stroke );
/// XP toward the next level; full when none is left
void onlineXpBar( const IRegion2D &at, Int into, Int need );

/// the season, my level in it and the skin to come, at the foot of the home's right column; a click opens the page.
/// FALSE, and nothing drawn, until the server has said how the pass stands
enum { ONLINE_PASS_STRIP_TALL = 100 };
Bool onlinePassStrip( GameWindow *pane, const IRegion2D &at );

/// the skin a match opened, else the next one with the levels to it; -1 for a pass without any
struct OnlineMatchSkin
{
	Int id;
	Bool isNew;
	Int toGo;
};
OnlineMatchSkin onlineMatchSkin( const OnlineXp &xp );

/// what a match brought, on the end screen: the XP and what for, the two levels it filled and the skin it opened, a line
/// of them where the pane is low
void onlineXpStrip( GameWindow *pane );

#endif // _ONLINE_PASS_H_
