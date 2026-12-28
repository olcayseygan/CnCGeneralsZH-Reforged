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

// FILE: MapSite.h ////////////////////////////////////////////////////////////////////////////////
// Desc:   The site's map list and the downloads out of it.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MAP_SITE_H_
#define _MAP_SITE_H_

#include <filesystem>
#include <string>
#include <vector>

/* What GET <list address> answers: every published map with its files' sizes and sha256s, signed as a whole.
	 Nothing in this file or its .cpp knows the engine; the game's side of it is MapDownloads. */

struct MapSiteFile
{
	std::string name;
	long long size;					///< on disk
	long long packed;				///< what travels when the site keeps a zlib copy, 0 when it does not
	std::string sha256;			///< of the file on disk, lower case hex

	MapSiteFile() : size( 0 ), packed( 0 ) {}
};

struct MapSiteEntry
{
	std::string slug;				///< the site's name for it, and the folder's and the .map's here
	std::string name;				///< what a player reads
	std::string version;
	std::string author;
	std::string game;				///< the oldest release it plays on, "6.1.0"; empty for any
	int players;
	bool reforged;					///< one of the fork's own, beside whatever else the site comes to list
	std::vector<MapSiteFile> files;		///< the ones the game reads: a .png or .jpg is the site's page's

	MapSiteEntry() : players( 0 ), reforged( false ) {}
	long long travels() const;		///< bytes a download of every file moves
	const MapSiteFile *picture() const;		///< its preview among the files, NULL without one
};

/* The list's bytes into entries.  False when it is not the site's JSON at all.  A map this build must not
	 touch is left out and the rest kept: a folder or file name that is not a plain one, a kind of file no map
	 has, no <slug>.map, a size past the limit a room's transfer puts on that kind, two maps of one name. */
bool MapSiteParse( const std::string &body, std::vector<MapSiteEntry> &out );

/* whether that release, "v6.0.1", is the needed one or later; one that says nothing plays on any */
bool MapSiteFits( const std::string &needed, const std::string &game );

/* key and signature in base64, as the site prints them */
bool MapSiteSigned( const std::string &body, const std::string &signature, const std::string &key );

/* A name that is one plain folder or file on every platform: printable ASCII, none of \ / : * ? " < > |, no
	 dot or space at either end, not a Windows device. */
bool MapSitePlainName( const std::string &name );

/* https://host[:port]/path; false for anything else, plain http included */
bool MapSiteAddress( const std::string &address, std::string &host, unsigned short &port, std::string &path );

/* The list, the pictures and the maps, fetched on a thread of its own.  The game calls the rest from its own
	 thread, and none of it waits for the network or a file bigger than the list.

	 Disk: <maps>/<slug>/ holds a map as the game reads it and nothing else.  <kept>/ holds the last list with
	 its signature, the pictures of maps not downloaded, and the downloads under way.  A map appears in <maps>
	 whole or not at all: its files are checked against the list in <kept>/incoming/<slug>, and settle() renames
	 the folder into place. */
class MapSite
{
public:
	enum State
	{
		ABSENT,					///< not on this machine
		OUTDATED,				///< here, in another version than the list's
		WAITING,				///< asked for, others go first
		COMING,
		FAILED,					///< asked for and did not arrive; asking again tries again
		HERE						///< here, and exactly the list's files
	};

	struct Settings
	{
		std::string address;		///< the list's, https
		std::string key;				///< the site's catalog key, base64
		std::string caPem;			///< empty: OnlineConnection::defaultRoots()
		std::filesystem::path maps;
		std::filesystem::path kept;
		std::string game;				///< this release, "v6.0.1": a map that needs a later one is not listed.  Empty: every map is
	};

	struct Map
	{
		MapSiteEntry entry;
		State state;
		long long arrived;									///< of entry.travels(), while COMING
		std::filesystem::path picture;			///< its .tga on this disk, empty while there is none
	};

	MapSite();
	~MapSite();										///< stops; at most tens of milliseconds, or what is left of a name lookup

	/* Reads the kept list, looks at what is on disk, then asks the site.  False, with nothing started, when the
		 address or the key is not one. */
	bool start( const Settings &settings );
	void stop();

	void refresh();								///< asks the site again, unless it answered within the last minute or failed to within five seconds
	bool want( const std::string &slug );		///< fetches it, ahead of the ones waiting; false when the list has no such map
	void look();									///< the maps folder changed under it: compare again

	/* Puts the maps that have arrived where the game reads them and returns how many.  On the caller's thread, so
		 a folder never changes while the game is reading it; not to be called during a match. */
	int settle();

	std::vector<Map> maps() const;
	bool find( const std::string &slug, Map &out ) const;		///< by slug, whatever its case
	unsigned revision() const;		///< changes whenever maps() or reached() would answer otherwise
	bool asked() const;						///< the site has been asked at least once and answered or not
	bool reached() const;					///< the last time the site was asked, it answered with a list the key fits
	std::string error() const;		///< why not, for the log

private:
	MapSite( const MapSite & );
	MapSite &operator=( const MapSite & );

	struct Impl;
	Impl *m_impl;
};

#endif // _MAP_SITE_H_
