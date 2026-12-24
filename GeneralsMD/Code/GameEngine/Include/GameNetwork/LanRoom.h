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

// FILE: LanRoom.h ////////////////////////////////////////////////////////////////////////////////
//
// The LAN room the player hosts or sits in (TheLAN->GetMyGame()), without a screen: the page of the offline shell
// (SoloLan.cpp), the phone's own room (LanGameOptionsMenu.cpp) and -control's lan verbs all work it through here.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _LAN_ROOM_H_
#define _LAN_ROOM_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

/// the room just made plays TheHostGameMode under the rules I hosted by last, goes out and is announced
void LanRoomHosted( void );
/// a guest looks whether the map is here and tells his host
void LanRoomJoined( void );

/// the host's change: everybody has the room as it is and, anew, is ready for it again
void LanRoomSend( Bool isAnew = TRUE );
/// a guest's pick for his own seat, the host's to grant
void LanRoomAsk( const char *field, Int value );
/// the room under its mode's rules, which everybody then has.  TRUE when that changed it; a guest's never does
Bool LanRoomFit( void );
/// the host's START: the countdown, the word to those who are not ready, or in the chat why neither
void LanRoomStart( void );

/// a grey line in the room's or the lobby's chat, this machine's alone
void LanRoomTell( const UnicodeString &line );

/// a typed name as the network takes it: no longer than its field, and without the signs that part the game's options
UnicodeString LanNameTyped( const UnicodeString &typed );
/// the machine at a typed "1.2.3.4", whatever follows it.  FALSE for anything else
Bool LanAddressTyped( const UnicodeString &typed, UnsignedInt &ip );
UnicodeString LanAddressWords( UnsignedInt ip );

#endif // _LAN_ROOM_H_
