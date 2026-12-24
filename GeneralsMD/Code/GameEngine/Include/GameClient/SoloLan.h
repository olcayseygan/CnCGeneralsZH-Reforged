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

// FILE: SoloLan.h ////////////////////////////////////////////////////////////////////////////////
//
// What others ask of the offline game's LAN page (SoloLan.cpp): the network layer, the Missions page and -control's
// lan verbs.  A phone has none of it (LanLobbyMenu.cpp, LanGameOptionsMenu.cpp).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _SOLO_LAN_H_
#define _SOLO_LAN_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

/// the page stands in front, with the list of games or with the room he hosts or joined over it
Bool soloLanListUp( void );
Bool soloLanInRoom( void );

/// a room of that HostGameMode, seen by everybody on the network
void soloLanHost( Int mode );
/// the page opens with a room on the mission picked on the Missions page, whose second seat is somebody's on the network
void soloLanMission( Int );
/// his name on the network, as he typed it, and kept but for one from -lanname
void soloLanSetName( const UnicodeString &name );
/// he gives his room up
void soloLanLeaveRoom( void );
/// LANAPI's word that the room is over for him: he left, his host did, or he was removed
void soloLanLeft( void );

#endif // _SOLO_LAN_H_
