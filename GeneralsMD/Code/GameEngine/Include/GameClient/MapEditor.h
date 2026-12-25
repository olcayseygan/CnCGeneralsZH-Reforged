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

// FILE: MapEditor.h //////////////////////////////////////////////////////////////////////////////
//
// The in-game map editor.  The map stands in the game itself, paused, under the freecam; the panel at
// the left sets its size and its starts and saves it into the player's own maps.  What is edited is a
// MapEditDocument; the game shows a working copy of it, loaded again after the size changed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __MAPEDITOR_H_
#define __MAPEDITOR_H_

#include "Common/AsciiString.h"
#include "Common/MessageStream.h"

/// Leave whatever is running and open a map ("Maps\X\X.map"), or a new flat one where the name is
/// empty.  FALSE, and nothing left, when the file cannot be edited.
Bool MapEditor_open( const AsciiString &mapName );
/// -mapedit: the map to open once the engine is up, "new" for a flat one
void MapEditor_setStartup( const AsciiString &mapName );
void MapEditor_openStartup( void );

/// the editor's map is the one on screen
Bool MapEditor_isOpen( void );
/// once a pass, after the logic: takes hold of the map when it has loaded
void MapEditor_update( void );
/// the outline, the starts and the panel, over the world
void MapEditor_draw( void );
/// every raw key and mouse message while the editor is open; all but F12 are its own
GameMessageDisposition MapEditor_translate( const GameMessage *msg );

#endif // __MAPEDITOR_H_
