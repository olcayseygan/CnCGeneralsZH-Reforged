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

// FILE: OnlineUnits.h ////////////////////////////////////////////////////////////////////////////
// Desc:   The signed-in account's own units: what it built and lost of each in its online matches,
//         and the one it picked to stand on the online screens with the name it gave it.  Kept on
//         this computer alone, a file an account; no server and no other player sees any of it.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_UNITS_H_
#define _ONLINE_UNITS_H_

#include "Common/UserPreferences.h"
#include "Common/UnicodeString.h"

enum { ONLINE_UNIT_NAME_MOST = 18 };		///< characters in the name a player gives his unit

struct OnlineUnitRecord
{
	OnlineUnitRecord( void ) : built( 0 ), lost( 0 ), games( 0 ), wins( 0 ) {}
	Int built;
	Int lost;
	Int games;		///< matches at least one was built in
	Int wins;
};
typedef std::map< AsciiString, OnlineUnitRecord > OnlineUnitRecords;

/// what a template name in the store stands for in the game that runs now
enum OnlineUnitKind
{
	ONLINE_UNIT_NONE,				///< no template of that name any more, or a building
	ONLINE_UNIT_WORKER,			///< a dozer, worker or supply truck: shown when picked, never for being built most
	ONLINE_UNIT_FIGHTER
};
OnlineUnitKind OnlineUnitKindOf( const AsciiString &unit );

class OnlineUnits : public UserPreferences
{
public:
	OnlineUnits( void );		///< the signed-in account's
	explicit OnlineUnits( const AsciiString &filename );		///< under the user data folder

	OnlineUnitRecord getRecord( const AsciiString &unit ) const;		///< zeros for a unit never built, or a line that does not read
	AsciiString getPicked( void ) const;														///< empty until he picks one
	UnicodeString getPickedName( void ) const;
	void setPicked( const AsciiString &unit, const UnicodeString &name );		///< the name trimmed, cut and without control characters

	/** One match's units (built and lost read, games and wins not) onto the record, a game each and a win if
		* it was won.  FALSE, with nothing changed, for no match or the one counted last. */
	Bool countMatch( const AsciiString &matchId, const AsciiString &armySide, Bool won, const OnlineUnitRecords &units );

	/** The unit to show: the picked one; else the fighter built most; else the main tank of armySide, a base
		* side, where empty (a random army) is the side played last, or America's before the first match. */
	AsciiString getUnitToShow( const AsciiString &armySide, OnlineUnitKind (*kindOf)( const AsciiString & ) = OnlineUnitKindOf ) const;
};

/** The local player's online match onto his record, once a match: called where the match is decided and
	* again as its score screen opens, for one left undecided.  Quick Match, custom rooms and the computer's
	* matches count; a replay, an observer and a co-op mission do not. */
void OnlineCountMatchUnits( void );

#endif // _ONLINE_UNITS_H_
