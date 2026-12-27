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

// FILE: SoloShell.h //////////////////////////////////////////////////////////////////////////////
//
// The offline game's six pages (SoloShell.cpp): Home, Units, Skirmish, Missions, LAN and Saved, under the online pages' head
// (OnlineHead.h).  Home is the main menu's screen and stays at the shell stack's foot; every other page stands over it
// and gives its place to the next.  A master holds its parent window alone, and its page is one pane over the screen.
// Saved is the online game's Replays tab too, and Units its Units: opened with an online tab, a page carries what every
// online page does (OnlinePlay.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _SOLO_SHELL_H_
#define _SOLO_SHELL_H_

#include "Lib/BaseType.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/UIStyle.h"

struct AvailableGameInfo;
struct OnlineHeadRow;
class GameInfo;
class GameWindow;
class SaveGameInfo;
class WindowLayout;

struct SoloPage
{
	const char *master;							///< "SaveLoad.wnd"
	const char *parent;							///< its window's name in it, "SaveLoadParent"
	UIStyle::OnlineTab tab;
	GameWinDrawFunc draw;
	HomePress wheel;
	GameWinSystemFunc system;				///< the pane's, for a text entry it owns, or NULL
	Bool (*escape)( void );					///< closes the innermost thing open over the page, FALSE when nothing was
	Bool (*busy)( void );						///< the page waits for something: the tabs wait with it, or NULL
	Bool (*headRow)( OnlineHeadRow &row );		///< OnlinePlayPage's, or NULL
};

/// the page's pane, shown and with the keyboard on its parent
GameWindow *soloOpen( WindowLayout *layout, const SoloPage &page );
/// on every pass.  FALSE while the page is not the one in sight, and it has nothing to do then
Bool soloTick( WindowLayout *layout, Bool isOverBar = FALSE );
/// the page's shutdown, and the way to the tab he pressed
void soloClose( WindowLayout *layout );
/// another tab, as its own press takes it
void soloGo( UIStyle::OnlineTab tab );
/// the page's parent, for a box that gives the keyboard back; NULL without a page
GameWindow *soloParent( void );

// What more than one page says of the player or a match (SoloHome.cpp).
/// the army he played the computer with last, as homeArmyPicture takes it, and empty for none
AsciiString soloLastArmy( void );
/// "4 - 4", from each seat's team, -1 for a player alone
UnicodeString soloTeams( const std::vector<Int> &teamOfSeat );
UnicodeString soloTeamsOf( const GameInfo &game );
/// the level the computers against the local player share, Mixed for more than one, empty for none
UnicodeString soloOpponents( const GameInfo &game );
/// a save's picture: its mission's, or its map; NULL for a map without one
const Image *soloSavePicture( const AvailableGameInfo &save );
/// "Zero Hour USA · 3 / 5", or Skirmish
UnicodeString soloSaveLine( const SaveGameInfo &save );
/// the Saved page's next opening is on the replays (SoloSaved.cpp)
void soloShowReplays( void );

#endif // _SOLO_SHELL_H_
