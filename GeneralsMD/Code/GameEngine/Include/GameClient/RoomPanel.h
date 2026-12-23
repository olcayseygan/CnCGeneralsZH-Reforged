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

// FILE: RoomPanel.h //////////////////////////////////////////////////////////////////////////////
//
// A game's room drawn as a side bar (RoomPanel.cpp): the map's and the rules' cells, every seat in one list that
// scrolls, LEAVE and START or READY at the foot, and what opens to the bar's left, hanging on its edge: a seat's
// card, or the page with its tabs Players, Map and Rules.  One thing is open at a time; a click beside it or Escape
// closes it, and the next one folds the bar.
//
// The panel reads a GameInfo and RoomPanelFacts, what the GameInfo cannot say, and knows nothing of who runs the
// room.  A pick for one seat goes out through RoomPanelActions; a rule, the map or a new division of the seats the
// panel sets on the GameInfo itself and then calls changed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ROOM_PANEL_H_
#define _ROOM_PANEL_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/GameInfo.h"

class GameWindow;

struct RoomPanelFacts
{
	GameInfo *game;
	UnicodeString name;							///< the room's own, empty on a LAN
	UnicodeString mode;							///< the mode's name
	Int hostMode;										///< and its HostGameMode, for the painting
	UnicodeString server;						///< the server's city, empty without one
	Int serverPing;									///< -1 unknown
	Int seatPing[ MAX_SLOTS ];			///< a seat's round trip, -1 without one
	Bool locked;										///< a password
	Bool hosting;
	Bool mayWatch;									///< a player may sit as an observer
	Bool rulesFixed;								///< it counts for the record: of the rules only the cash is the host's
	Bool seatOpen;									///< the local seat may still be changed: not ready yet, and the map is here or comes
	Bool keyLive;										///< START or READY answers

	RoomPanelFacts();
};

struct RoomPanelActions
{
	void (*changed)( void );
	void (*army)( Int seat, Int playerTemplate );
	void (*color)( Int seat, Int color );
	void (*team)( Int seat, Int team );
	void (*start)( Int seat, Int spot );
	void (*handicap)( Int seat, Int percent );
	void (*persona)( Int seat, Int persona );
	void (*occupant)( Int seat, Int pick );			///< SlotApplyPick's: a computer, open or closed.  A human there is out
	void (*sit)( Int seat );										///< the local player onto an empty seat
	void (*go)( void );													///< START or READY
	void (*leave)( void );
	void (*folded)( void );											///< the player folded the bar
	// NULL where nobody has an account
	void (*invite)( void );
	void (*profile)( Int seat );
	void (*message)( Int seat );
	void (*befriend)( Int seat );
};

/// the bar slides in under that window (NULL: over everything); actions live as long as it
void roomPanelOpen( GameWindow *parent, const RoomPanelActions *actions );
void roomPanelClose( void );
Bool roomPanelIsOpen( void );
/// once a pass while it is open, before anything is drawn
void roomPanelTick( const RoomPanelFacts &facts );
/// what stands open beside the bar closes: TRUE.  FALSE with nothing open, when the bar is the next to go
Bool roomPanelEscape( void );
/// something is open beside the bar, for what stands under it
Bool roomPanelBusy( void );

/// what a click on a map's start spot does for the seats a player has a say over (the local one, a host's computers):
/// the seat there gives it up and the next takes it, or an empty one goes to the first who has none.  The picks to
/// make, in order, as seat and spot
struct RoomStartPick
{
	Int seat, spot;
};
std::vector<RoomStartPick> RoomStartPicks( const GameInfo *game, Int spot );

/// the host's map, as everybody in the room will have it, with the start spots cleared.  FALSE when it is the map
/// already or none we have; TRUE leaves the sending to the caller
Bool RoomSetMap( GameInfo *game, const AsciiString &path );

#endif // _ROOM_PANEL_H_
