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

// FILE: MissionRecord.cpp ////////////////////////////////////////////////////////////////////////
//
// The missions won on this computer.  See MissionRecord.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/MissionRecord.h"

static const char NOT_WON = '-';
static const char *const LAST_CAMPAIGN = "LastCampaign", *const LAST_PLAYED = "LastPlayed";

/// the data and the menus write a campaign's name in either case
static AsciiString keyOf( const AsciiString &campaign )
{
	AsciiString key = campaign;
	key.toLower();
	return key;
}

MissionRecord::MissionRecord()
{
	load( "Missions.ini" );
}

AsciiString MissionRecord::getBest( const AsciiString &campaign ) const
{
	return getAsciiString( keyOf( campaign ), AsciiString::TheEmptyString );
}

AsciiString MissionRecord::getLastCampaign( void ) const
{
	return getAsciiString( LAST_CAMPAIGN, AsciiString::TheEmptyString );
}

Int MissionRecord::getLastPlayed( void ) const
{
	return getInt( LAST_PLAYED, 0 );
}

void MissionRecord::setPlayed( const AsciiString &campaign )
{
	setAsciiString( LAST_CAMPAIGN, keyOf( campaign ) );
	setInt( LAST_PLAYED, (Int)time( NULL ) );
}

void MissionRecord::notePlayed( const AsciiString &campaign )
{
	MissionRecord record;
	record.setPlayed( campaign );
	record.write();
}

void MissionRecord::noteWon( const AsciiString &campaign, Int index, Int difficulty )
{
	MissionRecord record;
	record.setPlayed( campaign );
	record.setAsciiString( keyOf( campaign ), bestAfter( record.getBest( campaign ), index, difficulty ) );
	record.write();
}

AsciiString MissionRecord::bestAfter( const AsciiString &best, Int index, Int difficulty )
{
	AsciiString after;
	for (Int mission = 0; mission < max( index + 1, best.getLength() ); ++mission)
	{
		const char known = isWon( best, mission ) ? best.getCharAt( mission ) : NOT_WON, now = (char)( '0' + difficulty );
		after.concat( mission != index ? known : known == NOT_WON ? now : max( known, now ) );
	}
	return after;
}

Bool MissionRecord::isWon( const AsciiString &best, Int index )
{
	return index < best.getLength() && best.getCharAt( index ) >= '0' && best.getCharAt( index ) < '0' + DIFFICULTY_COUNT;
}

Int MissionRecord::countWon( const AsciiString &best )
{
	Int won = 0;
	for (Int mission = 0; mission < best.getLength(); ++mission)
		won += isWon( best, mission );
	return won;
}

Int MissionRecord::firstToWin( const AsciiString &best, Int count )
{
	Int mission = 0;
	while (mission < count && isWon( best, mission ))
		++mission;
	return mission;
}
