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
// FILE: OpeningTable.h ///////////////////////////////////////////////////////////////////////////
//
// The picture the game loads under: the world on a table that fills tile by tile.  It has a window right over the
// game's and a thread of its own, so the load pays it one number a step (StartupProgress.h).  Whatever goes wrong with
// it, the game starts under Install_Final.bmp as it always has.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENING_TABLE_H_
#define _OPENING_TABLE_H_

#include <windows.h>

/// over that window, or over the whole of its screen; loadName tells one load's step times from another's
void OpeningTable_open( HINSTANCE instance, HWND game, bool isWholeScreen, const char *language, const char *loadName );

#endif // _OPENING_TABLE_H_
