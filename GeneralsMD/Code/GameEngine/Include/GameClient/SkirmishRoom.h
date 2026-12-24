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

// FILE: SkirmishRoom.h ///////////////////////////////////////////////////////////////////////////
//
// A skirmish being set up (SkirmishGameOptionsMenu.cpp): TheSkirmishGameInfo as the player left it, his own presets,
// and its start.  The phone's screen and the desktop's page (SoloSkirmish.cpp) both stand on it.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _SKIRMISH_ROOM_H_
#define _SKIRMISH_ROOM_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

struct LobbyPreset;

/// the HostGameMode the next room opens in (the one he played last where nobody sets it), or this one is
void SkirmishRoomSetMode( Int mode );
Int SkirmishRoomMode( void );

/// a new game for that mode, with the seats, the map and the rules he had in it last
void SkirmishRoomOpen( void );
/// what he picked is kept in Skirmish.ini
void SkirmishRoomKeep( void );
/// the game is gone
void SkirmishRoomLeave( void );
/// the match, on a new map where the mode makes one.  A box says why it cannot begin
void SkirmishRoomStart( void );

/// his own presets: how many players one holds, 0 for an empty one, and its line in a list
enum { SKIRMISH_OWN_PRESETS = 4 };
Int SkirmishPresetPlayers( Int slot );
UnicodeString SkirmishPresetWords( Int slot );
void SkirmishPresetSave( Int slot );
void SkirmishPresetClear( Int slot );
/// one of his, or one of the game's (LobbyPresetAt), on a map with a start for every seat.  FALSE for an empty slot
Bool SkirmishPresetLoad( Int slot );
Bool SkirmishPresetApply( const LobbyPreset &preset );

#endif // _SKIRMISH_ROOM_H_
