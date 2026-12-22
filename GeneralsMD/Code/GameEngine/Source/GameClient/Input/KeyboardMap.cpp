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

// KeyboardMap.cpp: see KeyboardMap.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/KeyboardMap.h"
#include "GameClient/HotKey.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"

namespace
{

enum { ROW_F = 0, ROW_DIGITS = 5, ROW_Q = 9, ROW_A = 13, ROW_Z = 17, ROW_SPACE = 21 };
enum { KEY = 4 };	///< a letter key's width and height
enum { EDIT_BLOCK = 61, NUMBER_BLOCK = 74 };

// what differs between the two boards comes first, so each is one run of the table with the shared keys
const KeyboardMapKey ISO_THEN_SHARED_THEN_ANSI[] =
{
	{ KEY_LSHIFT, 0, ROW_Z, 5, KEY }, { KEY_102, 5, ROW_Z, KEY, KEY },
	{ KEY_BACKSLASH, 51, ROW_A, KEY, KEY }, { KEY_ENTER, 55, ROW_Q, 5, 2 * KEY },

	{ KEY_ESC, 0, ROW_F, KEY, KEY },
	{ KEY_F1, 8, ROW_F, KEY, KEY }, { KEY_F2, 12, ROW_F, KEY, KEY }, { KEY_F3, 16, ROW_F, KEY, KEY }, { KEY_F4, 20, ROW_F, KEY, KEY },
	{ KEY_F5, 26, ROW_F, KEY, KEY }, { KEY_F6, 30, ROW_F, KEY, KEY }, { KEY_F7, 34, ROW_F, KEY, KEY }, { KEY_F8, 38, ROW_F, KEY, KEY },
	{ KEY_F9, 44, ROW_F, KEY, KEY }, { KEY_F10, 48, ROW_F, KEY, KEY }, { KEY_F11, 52, ROW_F, KEY, KEY }, { KEY_F12, 56, ROW_F, KEY, KEY },

	{ KEY_TICK, 0, ROW_DIGITS, KEY, KEY }, { KEY_1, 4, ROW_DIGITS, KEY, KEY }, { KEY_2, 8, ROW_DIGITS, KEY, KEY },
	{ KEY_3, 12, ROW_DIGITS, KEY, KEY }, { KEY_4, 16, ROW_DIGITS, KEY, KEY }, { KEY_5, 20, ROW_DIGITS, KEY, KEY },
	{ KEY_6, 24, ROW_DIGITS, KEY, KEY }, { KEY_7, 28, ROW_DIGITS, KEY, KEY }, { KEY_8, 32, ROW_DIGITS, KEY, KEY },
	{ KEY_9, 36, ROW_DIGITS, KEY, KEY }, { KEY_0, 40, ROW_DIGITS, KEY, KEY }, { KEY_MINUS, 44, ROW_DIGITS, KEY, KEY },
	{ KEY_EQUAL, 48, ROW_DIGITS, KEY, KEY }, { KEY_BACKSPACE, 52, ROW_DIGITS, 8, KEY },

	{ KEY_TAB, 0, ROW_Q, 6, KEY }, { KEY_Q, 6, ROW_Q, KEY, KEY }, { KEY_W, 10, ROW_Q, KEY, KEY }, { KEY_E, 14, ROW_Q, KEY, KEY },
	{ KEY_R, 18, ROW_Q, KEY, KEY }, { KEY_T, 22, ROW_Q, KEY, KEY }, { KEY_Y, 26, ROW_Q, KEY, KEY }, { KEY_U, 30, ROW_Q, KEY, KEY },
	{ KEY_I, 34, ROW_Q, KEY, KEY }, { KEY_O, 38, ROW_Q, KEY, KEY }, { KEY_P, 42, ROW_Q, KEY, KEY },
	{ KEY_LBRACKET, 46, ROW_Q, KEY, KEY }, { KEY_RBRACKET, 50, ROW_Q, KEY, KEY },

	{ KEY_CAPS, 0, ROW_A, 7, KEY }, { KEY_A, 7, ROW_A, KEY, KEY }, { KEY_S, 11, ROW_A, KEY, KEY }, { KEY_D, 15, ROW_A, KEY, KEY },
	{ KEY_F, 19, ROW_A, KEY, KEY }, { KEY_G, 23, ROW_A, KEY, KEY }, { KEY_H, 27, ROW_A, KEY, KEY }, { KEY_J, 31, ROW_A, KEY, KEY },
	{ KEY_K, 35, ROW_A, KEY, KEY }, { KEY_L, 39, ROW_A, KEY, KEY }, { KEY_SEMICOLON, 43, ROW_A, KEY, KEY },
	{ KEY_APOSTROPHE, 47, ROW_A, KEY, KEY },

	{ KEY_Z, 9, ROW_Z, KEY, KEY }, { KEY_X, 13, ROW_Z, KEY, KEY }, { KEY_C, 17, ROW_Z, KEY, KEY }, { KEY_V, 21, ROW_Z, KEY, KEY },
	{ KEY_B, 25, ROW_Z, KEY, KEY }, { KEY_N, 29, ROW_Z, KEY, KEY }, { KEY_M, 33, ROW_Z, KEY, KEY }, { KEY_COMMA, 37, ROW_Z, KEY, KEY },
	{ KEY_PERIOD, 41, ROW_Z, KEY, KEY }, { KEY_SLASH, 45, ROW_Z, KEY, KEY }, { KEY_RSHIFT, 49, ROW_Z, 11, KEY },

	{ KEY_LCTRL, 0, ROW_SPACE, 5, KEY }, { KEY_NONE, 5, ROW_SPACE, 5, KEY }, { KEY_LALT, 10, ROW_SPACE, 5, KEY },
	{ KEY_SPACE, 15, ROW_SPACE, 25, KEY }, { KEY_RALT, 40, ROW_SPACE, 5, KEY }, { KEY_NONE, 45, ROW_SPACE, 5, KEY },
	{ KEY_NONE, 50, ROW_SPACE, 5, KEY }, { KEY_RCTRL, 55, ROW_SPACE, 5, KEY },

	{ KEY_INS, EDIT_BLOCK, ROW_DIGITS, KEY, KEY }, { KEY_HOME, EDIT_BLOCK + 4, ROW_DIGITS, KEY, KEY },
	{ KEY_PGUP, EDIT_BLOCK + 8, ROW_DIGITS, KEY, KEY }, { KEY_DEL, EDIT_BLOCK, ROW_Q, KEY, KEY },
	{ KEY_END, EDIT_BLOCK + 4, ROW_Q, KEY, KEY }, { KEY_PGDN, EDIT_BLOCK + 8, ROW_Q, KEY, KEY },
	{ KEY_UP, EDIT_BLOCK + 4, ROW_Z, KEY, KEY }, { KEY_LEFT, EDIT_BLOCK, ROW_SPACE, KEY, KEY },
	{ KEY_DOWN, EDIT_BLOCK + 4, ROW_SPACE, KEY, KEY }, { KEY_RIGHT, EDIT_BLOCK + 8, ROW_SPACE, KEY, KEY },

	{ KEY_NUM, NUMBER_BLOCK, ROW_DIGITS, KEY, KEY }, { KEY_KPSLASH, NUMBER_BLOCK + 4, ROW_DIGITS, KEY, KEY },
	{ KEY_KPSTAR, NUMBER_BLOCK + 8, ROW_DIGITS, KEY, KEY }, { KEY_KPMINUS, NUMBER_BLOCK + 12, ROW_DIGITS, KEY, KEY },
	{ KEY_KP7, NUMBER_BLOCK, ROW_Q, KEY, KEY }, { KEY_KP8, NUMBER_BLOCK + 4, ROW_Q, KEY, KEY },
	{ KEY_KP9, NUMBER_BLOCK + 8, ROW_Q, KEY, KEY }, { KEY_KPPLUS, NUMBER_BLOCK + 12, ROW_Q, KEY, 2 * KEY },
	{ KEY_KP4, NUMBER_BLOCK, ROW_A, KEY, KEY }, { KEY_KP5, NUMBER_BLOCK + 4, ROW_A, KEY, KEY },
	{ KEY_KP6, NUMBER_BLOCK + 8, ROW_A, KEY, KEY },
	{ KEY_KP1, NUMBER_BLOCK, ROW_Z, KEY, KEY }, { KEY_KP2, NUMBER_BLOCK + 4, ROW_Z, KEY, KEY },
	{ KEY_KP3, NUMBER_BLOCK + 8, ROW_Z, KEY, KEY }, { KEY_KPENTER, NUMBER_BLOCK + 12, ROW_Z, KEY, 2 * KEY },
	{ KEY_KP0, NUMBER_BLOCK, ROW_SPACE, 2 * KEY, KEY }, { KEY_KPDEL, NUMBER_BLOCK + 8, ROW_SPACE, KEY, KEY },

	{ KEY_LSHIFT, 0, ROW_Z, 9, KEY }, { KEY_BACKSLASH, 54, ROW_Q, 6, KEY }, { KEY_ENTER, 51, ROW_A, 9, KEY },
};
enum { ISO_ONLY = 4, ANSI_ONLY = 3 };

/// The keys that print what the layout says; the number block's print the same everywhere.
Bool layoutPrints( UnsignedByte scanCode )
{
	return ( scanCode >= KEY_1 && scanCode <= KEY_EQUAL ) || ( scanCode >= KEY_Q && scanCode <= KEY_RBRACKET )
		|| ( scanCode >= KEY_A && scanCode <= KEY_TICK ) || ( scanCode >= KEY_BACKSLASH && scanCode <= KEY_SLASH )
		|| scanCode == KEY_102;
}

#if defined(_WIN32)
/// The character a key types bare or with shift, a dead key's own mark included; 0 for none.
WideChar layoutCharacter( UnsignedByte scanCode, Bool shifted )
{
	const HKL layout = GetKeyboardLayout( 0 );
	const UINT virtualKey = MapVirtualKeyExW( scanCode, MAPVK_VSC_TO_VK, layout );
	BYTE held[ 256 ] = { 0 };
	const BYTE DOWN_BIT = 0x80;
	held[ VK_SHIFT ] = shifted ? DOWN_BIT : 0;
	const UINT LEAVE_DEAD_KEYS_ALONE = 0x4;
	WCHAR typed[ 4 ] = { 0 };
	const Int count = virtualKey ? ToUnicodeEx( virtualKey, scanCode, held, typed, ARRAY_SIZE( typed ), LEAVE_DEAD_KEYS_ALONE, layout ) : 0;
	return count != 0 ? (WideChar)typed[ 0 ] : 0;
}
#endif

}	// namespace

//-------------------------------------------------------------------------------------------------
const KeyboardMapKey *KeyboardMap_keys( Bool iso, Int *count )
{
	const Int shared = ARRAY_SIZE( ISO_THEN_SHARED_THEN_ANSI ) - ISO_ONLY - ANSI_ONLY;
	*count = shared + ( iso ? ISO_ONLY : ANSI_ONLY );
	return ISO_THEN_SHARED_THEN_ANSI + ( iso ? 0 : ISO_ONLY );
}

//-------------------------------------------------------------------------------------------------
Bool KeyboardMap_isIso( void )
{
#if defined(_WIN32)
	const WideChar extra = layoutCharacter( KEY_102, FALSE );
	return extra != 0 && extra != layoutCharacter( KEY_BACKSLASH, FALSE );
#else
	return FALSE;
#endif
}

//-------------------------------------------------------------------------------------------------
WideChar KeyboardMap_cap( UnsignedByte scanCode )
{
	if( !layoutPrints( scanCode ) )
		return 0;
#if defined(_WIN32)
	const WideChar bare = layoutCharacter( scanCode, FALSE ), shifted = layoutCharacter( scanCode, TRUE );
	const Bool digitShifted = shifted >= u'0' && shifted <= u'9';
	// a Cyrillic or other non-Latin key is its US letter to the game (HotKeyManager::typedLetter)
	const WideChar FIRST_PAST_LATIN = 0x0250;
	if( bare != 0 && bare < FIRST_PAST_LATIN )
		return digitShifted || ( shifted != 0 && IsCharAlphaW( (WCHAR)bare ) ) ? shifted : bare;
#endif
	const WideChar typed = HotKeyManager::typedLetter( scanCode );
	return typed >= u'a' && typed <= u'z' ? typed - ( u'a' - u'A' ) : typed;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt KeyboardMap_layoutId( void )
{
#if defined(_WIN32)
	return (UnsignedInt)(uintptr_t)GetKeyboardLayout( 0 );
#else
	return 0;
#endif
}

//-------------------------------------------------------------------------------------------------
UnicodeString KeyboardMap_layoutName( void )
{
	UnicodeString name;
#if defined(_WIN32)
	WCHAR id[ KL_NAMELENGTH ] = { 0 };
	if( !GetKeyboardLayoutNameW( id ) )
		return name;
	WCHAR path[ MAX_PATH ];
	_snwprintf_s( path, _TRUNCATE, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\%s", id );
	WCHAR text[ 128 ] = { 0 };
	DWORD bytes = sizeof( text );
	if( RegGetValueW( HKEY_LOCAL_MACHINE, path, L"Layout Text", RRF_RT_REG_SZ, NULL, text, &bytes ) == ERROR_SUCCESS )
		name.set( (const WideChar *)text );
#endif
	return name;
}
