/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 Olcay Seygan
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

// The player's keyboard as a picture needs it: where each key stands, and what the layout in use
// (Turkish Q, US, French) prints on it.  The options menu's Hotkeys page draws it.
#pragma once

#ifndef __KEYBOARDMAP_H__
#define __KEYBOARDMAP_H__

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

/** A key's place, in quarters of a letter key from the board's top left. */
struct KeyboardMapKey
{
	UnsignedByte scanCode;	///< KEY_*; KEY_NONE for a key the game never hears (Windows, Menu)
	Int left, top, width, height;
};

enum { KEYBOARD_MAP_WIDTH = 90, KEYBOARD_MAP_HEIGHT = 25 };

/** The keys of a full board; `iso` for one with a key between the left shift and Z and a tall Enter,
	* as sold across Europe, FALSE for the American board. */
const KeyboardMapKey *KeyboardMap_keys( Bool iso, Int *count );

/** Whether the layout in use is one of an ISO board: its key beside the left shift types something of
	* its own.  Windows does not say which board is plugged in. */
Bool KeyboardMap_isIso( void );

/** What the layout in use prints on a key: a letter's capital, a digit where the key has one shifted
	* (the French number row), else the character it types.  0 for a key that prints nothing. */
WideChar KeyboardMap_cap( UnsignedByte scanCode );

/** Changes when the player switches layouts (Win+Space), so a drawn board knows to read it again. */
UnsignedInt KeyboardMap_layoutId( void );

/** The layout's name as Windows lists it, "Turkish Q"; empty where the system gives none. */
UnicodeString KeyboardMap_layoutName( void );

#endif // __KEYBOARDMAP_H__
