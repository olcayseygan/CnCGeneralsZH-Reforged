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

// FILE: RoomPicks.h //////////////////////////////////////////////////////////////////////////////
//
// What a pick for one seat does to a room's game, the same in an online room, a LAN room and a skirmish.  Each
// answers TRUE when the pick stands: a host then tells everybody, a guest asks his host for it.  A guest's own copy
// shows his colour, team, army and start at once; his handicap and a Direct Strike seat wait for the host's word.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ROOM_PICKS_H_
#define _ROOM_PICKS_H_

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class GameInfo;
class GameSlot;

/// a guest's pick for his own seat as it goes to his host, "Color=3"; an army by its slot field
AsciiString RoomWish( const char *field, Int value );

/// the mode the room plays, a HostGameMode
Int RoomModeOf( const GameInfo *game );

/** A network room but a mission's: every seat nobody plays in stands open for an observer (GameSlot::isWatching), so
	* the room has all its MAX_SLOTS seats whatever its map or mode plays with. */
Bool RoomMayBeWatched( const GameInfo *game );
/// the first empty seat to play in, -1 for none
Int RoomOpenSeat( const GameInfo *game );
/// where the next one in sits: a seat to play in, else one to watch from; -1 in a full room
Int RoomSeatForJoiner( const GameInfo *game );
/// emptied for the next observer
void RoomKeepForObserver( GameSlot *slot );
/// emptied by whoever left it: in the team it was in, or for the next observer after one who watched
void RoomFreeSeat( GameSlot *slot );

/// no other seat has it; any number of seats may go without (-1)
Bool RoomColorIsFree( const GameInfo *game, Int seat, Int color );
Bool RoomSpotIsFree( const GameInfo *game, Int seat, Int spot );

Bool RoomPickColor( GameInfo *game, Int seat, Int color );
Bool RoomPickTeam( GameInfo *game, Int seat, Int team );
/** One who starts to watch, or stops, has no colour or start.  One who plays again in a room that may be watched takes
	* an empty seat's place and team, and that seat is an observer's then; with none empty he goes on watching. */
Bool RoomPickArmy( GameInfo *game, Int seat, Int playerTemplate );
Bool RoomPickStart( GameInfo *game, Int seat, Int spot );
Bool RoomPickHandicap( GameInfo *game, Int seat, Int percent );
Bool RoomPickPersona( GameInfo *game, Int seat, Int persona );
/// SlotApplyPick's.  An empty seat stays in the team it was in, so a room's teams keep their sizes; a computer never watches
Bool RoomPickOccupant( GameInfo *game, Int seat, Int pick );

/// the start a Direct Strike room's seat stands on, -1 for a seat off the lane
Int RoomLaneOf( const GameInfo *game, Int seat );

/// a room with more seats to play in than MAX_MATCH_PLAYERS, off a large map or an older version's room, at that many
void RoomFitPlayers( GameInfo *game );

/** The generated map made again for the seats taken, and those seats put under the mode's rules.  TRUE when that
	* changed the room.  The host's alone. */
Bool RoomFitMode( GameInfo *game );

/// one who lacks the room's map gets it from the host as the match starts
Bool RoomMapTravels( const GameInfo *game );
/// the room's map from the site, for a guest whose disk has none or another version: call it once a pass.  TRUE when the
/// map on this disk is another one since, which a guest's host, or a host's guests, have to hear
Bool RoomFetchMap( GameInfo *game );
/// how much of it is here in percent, -1 while none is on its way
Int RoomMapPercent( const GameInfo *game );
/// the site has the map this player lacks, and his download has not failed: his host need not send it
Bool RoomMapIsOnSite( const GameInfo *game );

/** The army was picked in a room that had that many seats to play in: one who watches now leaves his to somebody else,
	* and one who plays again takes an empty one.  The host's alone.  Direct Strike seats its lane itself, and so does a
	* mode in a room nobody may watch. */
void RoomKeepSeats( GameInfo *game, Int seats );

/// a new room on its map: a seat open for each of its starts, under the mode's rules
void RoomSettle( GameInfo *game );

enum { SIDES_OF_A_FIGHT = 2 };

/** Why a network room as it stands cannot start, empty when it can; sides: how many would play against each other.
	* Fewer than SIDES_OF_A_FIGHT is a sandbox, which every mode but Direct Strike allows. */
UnicodeString RoomStartRefusal( const GameInfo *game, Int &sides );

#endif // _ROOM_PICKS_H_
