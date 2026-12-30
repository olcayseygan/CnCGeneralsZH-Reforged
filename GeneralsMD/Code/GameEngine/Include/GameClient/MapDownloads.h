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

// FILE: MapDownloads.h ///////////////////////////////////////////////////////////////////////////
//
// The site's maps in the game.  MapSite.h fetches them on a thread of its own; here is what its list
// offers, by the path a map has on this disk or will have, for the pages and the rooms.
//
// -mapsite and -mapkey say where the list is.  Without them there is none, and the maps downloaded
// before are played like any other of the player's (MapUtil.h's MAP_FOLDER_REFORGED).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MAP_DOWNLOADS_H_
#define _MAP_DOWNLOADS_H_

#include <vector>

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

enum MapDownloadState
{
	MAP_ABSENT,				///< not on this disk
	MAP_OLD,					///< here, in another version than the site's
	MAP_COMING,				///< on its way, or next
	MAP_FAILED,				///< asked for, and it did not arrive
	MAP_HERE
};

struct MapDownload
{
	AsciiString path;						///< its .map in lower case, as the map cache has it once it is here
	UnicodeString name;					///< the site's.  One that is here is called what its own files say
	Int players;
	Real megabytes;							///< that travel
	MapDownloadState state;
	Int percent;								///< while it is coming
	AsciiString picture;				///< its preview's file, empty while there is none
	AsciiString pictureName;		///< changes with what is in it
};

/// Once a pass while the menus are up and no match is about to start: a map that arrived goes where the game reads it, and
/// into the map cache.  The first one asks the site.
void MapDownloadsTick( void );
void MapDownloadsStop( void );

/// asks the site for its list again, at most once a minute
void MapDownloadsRefresh( void );

/// the site's word on that map, NULL for one it does not list
const MapDownload *MapDownloadOf( const AsciiString &path );
void MapDownloadWant( const AsciiString &path );

/// the listed maps that cannot be played yet, with at least that many starts, the smallest first
std::vector<AsciiString> MapsToDownload( Int minPlayers );

/// FALSE once the site was asked and did not answer
Bool MapDownloadsOnline( void );

/// another number whenever a map came, went or changed its place in the lists
Int MapDownloadsShelf( void );

#endif // _MAP_DOWNLOADS_H_
