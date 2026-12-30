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
// A skirmish's bar stands at its page's right for good, on the menu board, and the map and the rules stand beside it:
// the page draws them into the panel's own pane, with the panel's pieces, so what opens covers them.
//
// The panel reads a GameInfo and RoomPanelFacts, what the GameInfo cannot say, and knows nothing of who runs the
// room.  It sets every pick on the GameInfo itself (RoomPicks.h) and tells its owner afterwards: a host's change
// through changed, a guest's wish through ask.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ROOM_PANEL_H_
#define _ROOM_PANEL_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"

class GameWindow;

struct RoomPanelFacts
{
	GameInfo *game;
	Bool isSkirmish;								///< nobody but the player: the bar that stands
	Bool isListed;									///< somebody else's game, not joined: its seats without a mark or a key (roomPanelListed)
	UnicodeString name;							///< the room's own, empty on a LAN; a skirmish's map or mode
	UnicodeString mode;							///< the mode's name
	Int hostMode;										///< and its HostGameMode, for the painting
	UnicodeString server;						///< the server's city, empty without one
	Int serverPing;									///< -1 unknown
	Int seatPing[ MAX_SLOTS ];			///< a seat's round trip, -1 without one
	Int seatFetch[ MAX_SLOTS ];			///< how much of the room's map a seat has downloaded in percent, -1 while it downloads none
	Bool locked;										///< a password
	Bool hosting;
	Bool mayWatch;									///< a player may sit as an observer
	Bool rulesFixed;								///< it counts for the record: of the rules only the cash is the host's
	Bool seatOpen;									///< the local seat may still be changed: not ready yet, and the map is here or comes
	Bool keyLive;										///< START or READY answers
	Bool hasPresets;								///< a skirmish of this mode has PRESETS where a room has LEAVE
	UnicodeString goLine;						///< under a skirmish's START

	RoomPanelFacts();
};

struct RoomPanelActions
{
	void (*changed)( Bool isAnew );							///< the host's game is another one; anew, everybody has to be ready again
	void (*ask)( const char *field, Int value );		///< a guest's pick for his own seat, the host's to grant
	void (*kick)( Int seat );										///< the player there is about to lose it
	void (*go)( void );													///< START or READY
	void (*leave)( void );											///< LEAVE ROOM; a skirmish's PRESETS
	void (*folded)( void );											///< the player folded the bar, NULL for one that stays open as long as its room
	// NULL where nobody has an account
	void (*invite)( void );
	void (*profile)( Int seat );
	void (*message)( Int seat );
	void (*befriend)( Int seat );
	void (*page)( GameWindow *pane );						///< a skirmish's: draws what stands beside the bar
};

/// the bar slides in under that window (NULL: over everything); actions live as long as it
void roomPanelOpen( GameWindow *parent, const RoomPanelActions *actions );
void roomPanelClose( void );
Bool roomPanelIsOpen( void );
Bool RoomOffersTakeover( Bool skirmish, Bool takesComputers, Bool directStrike );
Bool RoomShowsPersona( const GameSlot &slot, Bool directStrike );
/// once a pass while it is open, before anything is drawn
void roomPanelTick( const RoomPanelFacts &facts );
/// what stands open beside the bar closes: TRUE.  FALSE with nothing open, when the bar is the next to go
Bool roomPanelEscape( void );
/// the map its host picked that is still coming from the site, empty with none
const AsciiString &roomPanelAwaited( void );

/// what a list's picked game is and who sits in it, in the page's own standing bar; and the wheel over its seats
void roomPanelListed( GameWindow *pane, const RoomPanelFacts &facts );
void roomPanelTurnListed( Int lines );

/// for RoomPanelActions::page: the map card with its search field and list, the rules card in its groups, and rules
/// one under another from left and top in a box, pitch apart
void roomPanelMaps( const IRegion2D &box );
void roomPanelRules( const IRegion2D &box );
void roomPanelRuleRows( const IRegion2D &box, const std::vector<RoomRule> &rules, Real left, Real wide, Real top, Real pitch );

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
