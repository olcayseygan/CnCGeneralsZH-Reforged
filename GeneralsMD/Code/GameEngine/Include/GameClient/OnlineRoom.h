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

// FILE: OnlineRoom.h /////////////////////////////////////////////////////////////////////////////
//
// The custom game's room the player hosts or sits in (OnlineRoom.cpp).  It is his and not a page's: it opens as a
// side bar (RoomPanel.h) over whichever online page is up, folded it goes on while he walks the tabs, and PLAY's key
// then reads ROOM.  A co-op mission's room has the missions page in the bar's place.
//
// The page that hosted or joined marks TheGameSpyInfo's staging room as before and calls onlineRoomEnter; it stays
// where it is.  From there the room reads its own messages off the peer queue (onlinePlayNext) until it is left,
// lost or started.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_ROOM_H_
#define _ONLINE_ROOM_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

class GameWindow;
class PeerResponse;
struct CoopPick;
struct MissionsFacts;
struct OnlinePartyMember;

/// the staging room just marked is his: its rules and his wishes go out, and it opens.  coop: a mission's, which a
/// joiner's own copy says only once the host's options are in, and which the missions page shows
void onlineRoomEnter( Bool coop );
/// he hosts or sits in a room that has not started
Bool onlineRoomLive( void );
/// it stands open over the page
Bool onlineRoomOpen( void );
void onlineRoomShow( void );
/// out of it, without a question.  Nothing without a room
void onlineRoomLeave( void );
/// its name and seats, for the key that opens it
UnicodeString onlineRoomLine( void );
/// the people in it, for the chat
void onlineRoomPeople( std::vector<OnlinePartyMember> &people );

/// the missions page's part: a mission's room, its seats and its server, and START or a guest's READY
Bool onlineRoomIsCoop( void );
void onlineRoomMission( MissionsFacts &facts );
/// the host's other mission or difficulty, for which his guest has to be ready anew.  Nothing without such a room of his
void onlineRoomPickMission( const CoopPick &pick );
Bool onlineRoomGoLive( void );
void onlineRoomGo( void );

/// the agent's part (OnlineControl.h): one of the bar's picks by name, side | color | team | spot | ready | map | option |
/// start | leave, under the bar's own rules.  FALSE and why when the room refuses it
Bool onlineRoomCommand( const AsciiString &verb, const AsciiString &words, UnicodeString *why );

/// the PLAY module's calls
void onlineRoomAttach( GameWindow *parent );
void onlineRoomTick( void );
Bool onlineRoomTake( const PeerResponse &resp );		///< TRUE: it was the room's
Bool onlineRoomEscape( void );
void onlineRoomCutOff( void );				///< the connection went, and the room with it
void onlineRoomDetach( void );

#endif // _ONLINE_ROOM_H_
