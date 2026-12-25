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

// FILE: MissionsPage.h ///////////////////////////////////////////////////////////////////////////
//
// The missions page (MissionsPage.cpp): the campaigns and the Challenge's generals at the left, the picked one's
// missions in rows, and the picked mission at the right with its difficulty and the two seats it is played from.
//
// It knows the data and nothing of a server.  How far the player has come, who sits in the seats and what stands
// under them are the screen's, which hands them over as facts and actions; the key that starts the mission is the
// screen's own too, over homePlayBox().
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MISSIONS_PAGE_H_
#define _MISSIONS_PAGE_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/GUIUtil.h"

class Campaign;
class GameInfo;
class GameWindow;
class Image;
class Mission;
struct OnlineBoard;

struct MissionSeat
{
	Bool isTaken, isMine, isReady;
	AsciiString nick;
	const Image *face;			///< NULL for the picture of the account id
	Int id;
	Int ping;								///< to the server, -1 for unknown

	MissionSeat() : isTaken( FALSE ), isMine( FALSE ), isReady( FALSE ), face( NULL ), id( 0 ), ping( -1 ) {}
};

/// what the screen knows this pass
struct MissionsFacts
{
	Bool mayPick;						///< FALSE for a guest: the pick is his host's
	Int rowsFoot;						///< where the rows end at 1080
	UnicodeString server;		///< where the two meet, shown once both sit there
	Int serverPing;
	MissionSeat seats[ COOP_SEATS ];		///< the host's first
};

struct MissionsActions
{
	/// the campaign's missions won in order, and the hardest win of each as OnlineGetMissionsBest writes them, where a
	/// mission past that order may be won too
	Int (*won)( const AsciiString &campaign, AsciiString &best );
	/// how many of its missions may be picked, from the first on
	Int (*open)( const AsciiString &campaign, Int count );
	void (*picked)( const CoopPick &pick );		///< he picked another mission or difficulty
	void (*lookAt)( Int seat );
	/// what the screen has between the seats and the key: from x 0 to right, top to foot
	void (*drawUnderSeats)( const OnlineBoard &board, Real right, Real top, Real foot );
};

/// on the next mission of the campaign he had open last
void missionsPageOpen( const MissionsActions &actions );
const CoopPick &missionsPagePick( void );
/// the pick is another's: his host's, or the mission after the one the two have won
void missionsPageFollow( const CoopPick &pick );
void missionsPageDraw( GameWindow *pane, const MissionsFacts &facts );
/// the wheel over the page.  FALSE when nothing of it scrolls under the pointer
Bool missionsPageTurn( Int lines );
/// the picked mission, for one player
void missionsPageStart( void );

/// a mission the data names, NULL past the last, and how many there are
Mission *missionAt( Campaign *campaign, Int index );
Int missionCount( Campaign *campaign );
/// the first map of a campaign is there: the original Generals ones need their own game installed
Bool missionsInstalled( const char *campaign );
/// the player template both play in a co-op room: the general's, or the one of the campaign's side; -1 where the data has none
Int coopArmy( const GameInfo &game );

/// the title and the picture the page gives a mission.  FALSE, with neither touched, for one whose title nobody knows:
/// some of the mods' own
Bool missionFace( Campaign *campaign, Int index, UnicodeString &title, const Image *&art );
/// the title of the campaign's mission a map is, by the map's path; empty for any other map
UnicodeString missionTitleOfMap( const AsciiString &path );
const Image *missionPictureOfMap( const AsciiString &path );		///< the wide one drawn for it, NULL where there is none

/// the lines a map opens on: its place and then its title, or a title alone
void missionOpening( const UnicodeString &opening, UnicodeString &place, UnicodeString &title );
/// a map's first objective in one line, without the heading over it
UnicodeString missionGoal( const UnicodeString &objective );
/// the words' lines without the characters that stand round them, the empty ones left out
std::vector<UnicodeString> missionLines( const UnicodeString &words, const char *around );

/** The words a mission's map says of itself, by the map's name: the lines it opens on and its first objective.  The
	* maps' scripts name them, and no file lists them. */
struct MissionLabels
{
	const char *map, *opening, *objective;		///< objective NULL for a map that says none
};
/// the retail mission a map opens as when its scripts show that caption, whatever the map is called now; NULL for none
const MissionLabels *missionOpenedBy( const AsciiString &caption );

#endif // _MISSIONS_PAGE_H_
