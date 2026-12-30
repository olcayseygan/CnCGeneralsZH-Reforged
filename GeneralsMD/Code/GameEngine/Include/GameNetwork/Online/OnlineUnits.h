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
//         this computer, a file an account.  Its profile shows the counts of three of them to others
//         (getUnitsToTell); no server and no other player learns the name.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_UNITS_H_
#define _ONLINE_UNITS_H_

#include "Common/UserPreferences.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/Online/OnlineProfile.h"

enum { ONLINE_UNIT_NAME_MOST = 18 };		///< characters in the name a player gives his unit

struct OnlineUnitRecord
{
	OnlineUnitRecord( void ) : built( 0 ), lost( 0 ), games( 0 ), wins( 0 ), lastBuilt( 0 ), lastLost( 0 ), lastAt( 0 ) {}
	Int built;
	Int lost;
	Int games;		///< matches at least one was built in
	Int wins;
	Int lastBuilt, lastLost;		///< in the last of those matches
	UnsignedInt lastAt;					///< when that one was counted, in time()'s seconds; 0 before any, or in an older file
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

class PlayerTemplate;
/** Every unit the army trains, from what it starts a match with through whatever that builds, in the order of its
	* command bars and by the names the store keeps: a general's version of a unit is the unit.  isBuildings, every
	* building it puts up in the units' place. */
void OnlineUnitsOfArmy( const PlayerTemplate *army, std::vector<AsciiString> &units, Bool isBuildings = FALSE );
/// what any army a player can pick trains, each once: no mission's unit, no mode's
void OnlineUnitsOfEveryArmy( std::vector<AsciiString> &units, Bool isBuildings = FALSE );

/// a general's own template of a unit or a building, which the store keeps under the base's name
struct OnlineUnitVersion
{
	AsciiString unit, base;		///< AirF_AmericaJetRaptor and AmericaJetRaptor
	AsciiString army;					///< the first that makes it
};
/// what any army a player can pick makes under a template of its own, units and buildings, each once
void OnlineVersionsOfEveryArmy( std::vector<OnlineUnitVersion> &versions );

class OnlineUnits : public UserPreferences
{
public:
	OnlineUnits( void );		///< the signed-in account's
	explicit OnlineUnits( const AsciiString &filename );		///< under the user data folder

	OnlineUnitRecord getRecord( const AsciiString &unit ) const;		///< zeros for a unit never built, or a line that does not read
	AsciiString getPicked( void ) const;														///< empty until he picks one
	UnicodeString getPickedName( void ) const;
	void setPicked( const AsciiString &unit, const UnicodeString &name );		///< the name trimmed, cut and without control characters

	/** One match's units (built and lost read, the rest not) onto the record at time now, a game each and a win if
		* it was won.  FALSE, with nothing changed, for no match or the one counted last. */
	Bool countMatch( const AsciiString &matchId, const AsciiString &armySide, Bool won, const OnlineUnitRecords &units, UnsignedInt now );

	/// the picked one, else the fighter built most; empty before either
	AsciiString getOwnUnit( OnlineUnitKind (*kindOf)( const AsciiString & ) = OnlineUnitKindOf ) const;

	/** The unit to show: his own (getOwnUnit); else the main tank of armySide, a base side, where empty (a
		* random army) is the side played last, or America's before the first match. */
	AsciiString getUnitToShow( const AsciiString &armySide, OnlineUnitKind (*kindOf)( const AsciiString & ) = OnlineUnitKindOf ) const;

	/** What other players see of him, the most built first: his most built fighters and the unit to show, which
		* takes the last one's place where it is none of them.  The name he gave it stays here. */
	void getUnitsToTell( const AsciiString &armySide, std::vector<OnlineProfileUnit> &units, OnlineUnitKind (*kindOf)( const AsciiString & ) = OnlineUnitKindOf ) const;

private:
	void getMostBuilt( size_t most, OnlineUnitKind (*kindOf)( const AsciiString & ), std::vector<OnlineProfileUnit> &units ) const;
};

/** getOwnUnit of this computer's player: the signed-in account's or, signed out, the one's whose units
	* changed here last. */
AsciiString OnlineLocalUnit( void );

/** The local player's online match onto his record, once a match: called where the match is decided and
	* again as its score screen opens, for one left undecided.  Quick Match, custom rooms and the computer's
	* matches count; a replay, an observer and a co-op mission do not. */
void OnlineCountMatchUnits( void );

#endif // _ONLINE_UNITS_H_
