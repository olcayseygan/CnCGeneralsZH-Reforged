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

// FILE: NameBox.h ////////////////////////////////////////////////////////////////////////////////
//
// The box a player changes his name in (NameBox.cpp), over whatever page he stands on: the account's from his
// profile, the offline game's and the LAN's from theirs.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _NAME_BOX_H_
#define _NAME_BOX_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

class GameWindow;

struct NameBox
{
	GameWindow *page;								///< has the keyboard back once the box closes
	UnicodeString before, after;		///< stay as they are round what he types, an account's clan and tag
	UnicodeString name;
	UnicodeString hint;							///< under the field
	Int least, most;								///< letters
	/// SAVE: the box stays up for nameBoxClose or nameBoxRefuse
	void (*save)( const UnicodeString &name );
	Bool (*isWaiting)( void );			///< for the answer to the last SAVE, or NULL

	NameBox() : page( NULL ), least( 1 ), most( 0 ), save( NULL ), isWaiting( NULL ) {}
};

void nameBoxOpen( const NameBox &box );
void nameBoxClose( void );
/// said in red under the field until he types again
void nameBoxRefuse( const char *label );

#endif // _NAME_BOX_H_
