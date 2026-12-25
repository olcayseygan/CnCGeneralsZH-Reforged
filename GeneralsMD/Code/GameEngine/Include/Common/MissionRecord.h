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

// FILE: MissionRecord.h //////////////////////////////////////////////////////////////////////////
//
// The campaign and Challenge missions won on this computer, and at which difficulty (Missions.ini).  It is what the
// menus show and nothing a match reads.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MISSION_RECORD_H_
#define _MISSION_RECORD_H_

#include "Common/UserPreferences.h"

class MissionRecord : public UserPreferences
{
public:
	MissionRecord();

	/// the hardest win of each mission of a campaign, a letter each: the GameDifficulty's digit or '-' for not won,
	/// and nothing past the last won
	AsciiString getBest( const AsciiString &campaign ) const;
	AsciiString getLastCampaign( void ) const;		///< its CampaignManager::trackOf, empty before the first mission he starts or wins
	Int getLastPlayed( void ) const;							///< time() of that, 0 for never

	/// a mission he starts, and one he wins; index from 0
	static void notePlayed( const AsciiString &campaign );
	static void noteWon( const AsciiString &campaign, Int index, Int difficulty );

	/// a campaign's letters after another win: an easier one leaves the harder as it is
	static AsciiString bestAfter( const AsciiString &best, Int index, Int difficulty );
	static Bool isWon( const AsciiString &best, Int index );
	static Int countWon( const AsciiString &best );
	/// the first he has not won, count when there is none
	static Int firstToWin( const AsciiString &best, Int count );

private:
	void setPlayed( const AsciiString &campaign );
};

#endif // _MISSION_RECORD_H_
