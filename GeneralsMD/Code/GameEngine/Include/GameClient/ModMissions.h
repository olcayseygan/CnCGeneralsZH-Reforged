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

// FILE: ModMissions.h ////////////////////////////////////////////////////////////////////////////
//
// What a mod's own campaigns say of themselves.  No file of a mod lists its missions' titles: a mission says its
// title and its goal in the captions its map's scripts show, so they are read out of the map.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MOD_MISSIONS_H_
#define _MOD_MISSIONS_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class Campaign;
class Image;
struct MissionLabels;

/// one caption a map's scripts show
struct MapCaption
{
	AsciiString label;
	UnicodeString text;
};

struct MissionWords
{
	UnicodeString title, place, goal;		///< each empty when the map says none
	const MissionLabels *retail;				///< the retail mission it opens as, NULL for one of the mod's own making
	Bool isNumbered;										///< the title is its place in the campaign, "Mission 3", for want of one

	MissionWords() : retail( NULL ), isNumbered( FALSE ) {}
};

/// the labels of the captions the scripts of an unpacked map show, each once, in the file's order.  A cut or foreign
/// file gives what could be read
std::vector<AsciiString> mapCaptionLabels( const char *map, Int size );
MissionWords missionWordsOf( const std::vector<MapCaption> &captions );

/// what the map of a mod's own story mission says, never without a title.  A map is read once, and one of them a pass:
/// NULL until its turn, and for every other map
const MissionWords *modMissionWords( const AsciiString &map );

/// the mod's story campaigns with a mission to play, America's, China's and the GLA's first.  One whose every mission is
/// in a larger one of them, a demo's, is left out
const std::vector<Campaign *> &modCampaigns( Int mod );

/// the campaign's own words, its side's, or its first mission's title
UnicodeString modCampaignName( Campaign *campaign );
UnicodeString modCampaignFullName( Campaign *campaign );		///< with its mod's before it: "ShockWave USA"

/// the picture a side's missions load on, a mod's own where it brings one; NULL for a campaign of no side
const Image *missionLoadPicture( const Campaign &campaign );

#endif // _MOD_MISSIONS_H_
