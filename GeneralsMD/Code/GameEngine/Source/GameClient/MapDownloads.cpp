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

// FILE: MapDownloads.cpp /////////////////////////////////////////////////////////////////////////
//
// The site's maps in the game.  See MapDownloads.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>

#include "zhio.h"
#include "Common/GlobalData.h"
#include "Common/version.h"
#include "GameClient/MapDownloads.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/Online/MapSite.h"
#include "Lib/WideCharFns.h"

static std::unique_ptr<MapSite> s_site;
static Bool s_began = FALSE;
static unsigned s_revision = 0;							///< of the site's word that s_listed holds
static std::vector<MapDownload> s_listed;		///< the smallest first, then by name
static Int s_shelf = 0;

/// the engine's spelling of a path for the disk, and back
static std::filesystem::path onDisk( const AsciiString &path )
{
	std::string plain = path.str();
#if !defined(_WIN32)
	std::replace( plain.begin(), plain.end(), '\\', '/' );
#endif
	return std::filesystem::path( plain );
}

static AsciiString fromDisk( const std::filesystem::path &path )
{
	std::string plain = path.string();
	std::replace( plain.begin(), plain.end(), '/', '\\' );
	return plain.c_str();
}

static std::string readAll( const AsciiString &path )
{
	std::string bytes;
	FILE *file = path.isEmpty() ? NULL : zh_fopen( path.str(), "rb" );
	if (file == NULL)
		return bytes;
	char block[ 4096 ];
	for (size_t count; ( count = fread( block, 1, sizeof( block ), file ) ) > 0; )
		bytes.append( block, count );
	fclose( file );
	return bytes;
}

static void begin( void )
{
	s_began = TRUE;
	if (TheGlobalData->m_mapSite.isEmpty() || TheGlobalData->m_mapSiteKey.isEmpty())
		return;
	AsciiString kept = TheGlobalData->getPath_UserData();
	kept.concat( "ReforgedMapsCache" );
	MapSite::Settings settings;
	settings.address = TheGlobalData->m_mapSite.str();
	settings.key = TheGlobalData->m_mapSiteKey.str();
	settings.caPem = readAll( TheGlobalData->m_onlineCAFile );
	settings.maps = onDisk( TheMapCache->getReforgedMapDir() );
	settings.kept = onDisk( kept );
	if (TheVersion)
		settings.game = TheVersion->getReleaseVersion().str();
	s_site.reset( new MapSite );
	if (s_site->start( settings ))
		return;
	DEBUG_LOG(("MAPSITE does not start: %s\n", s_site->error().c_str()));
	s_site.reset();
}

static MapDownloadState stateOf( MapSite::State state )
{
	switch (state)
	{
		case MapSite::OUTDATED:	return MAP_OLD;
		case MapSite::WAITING:
		case MapSite::COMING:		return MAP_COMING;
		case MapSite::FAILED:		return MAP_FAILED;
		case MapSite::HERE:			return MAP_HERE;
		default:								return MAP_ABSENT;
	}
}

static MapDownload downloadOf( const MapSite::Map &map )
{
	static const Real MEGABYTE = 1024.0f * 1024.0f;
	const long long travels = map.entry.travels();
	MapDownload out;
	out.path.format( "%s\\%s\\%s.map", TheMapCache->getReforgedMapDir().str(), map.entry.slug.c_str(), map.entry.slug.c_str() );
	out.path.toLower();
	WideChar name[ 128 ];
	WideCharFromUtf8( map.entry.name.c_str(), name, ARRAY_SIZE( name ) );
	out.name = name;
	out.players = map.entry.players;
	out.megabytes = travels / MEGABYTE;
	out.state = stateOf( map.state );
	out.percent = travels > 0 ? (Int)min( 100LL, map.arrived * 100 / travels ) : 0;
	if (!map.picture.empty() && map.entry.picture())
	{
		out.picture = fromDisk( map.picture );
		out.pictureName.format( "reforged_%s", map.entry.picture()->sha256.c_str() );
	}
	return out;
}

/// the maps that make up the lists and where each stands; a percent more is no other list
static Bool isSameShelf( const std::vector<MapDownload> &a, const std::vector<MapDownload> &b )
{
	return std::equal( a.begin(), a.end(), b.begin(), b.end(), []( const MapDownload &one, const MapDownload &other )
	{
		return one.path == other.path && one.name == other.name && one.players == other.players;
	} );
}

static void readList( void )
{
	s_revision = s_site->revision();		// first: what changes meanwhile is read again
	const std::vector<MapSite::Map> maps = s_site->maps();
	std::vector<MapDownload> listed;
	for (size_t i = 0; i < maps.size(); ++i)
		if (maps[ i ].entry.reforged)
			listed.push_back( downloadOf( maps[ i ] ) );
	std::sort( listed.begin(), listed.end(), []( const MapDownload &a, const MapDownload &b )
	{
		return a.players != b.players ? a.players < b.players : a.name.compareNoCase( b.name ) < 0;
	} );
	if (!isSameShelf( listed, s_listed ))
	{
		++s_shelf;
		DEBUG_LOG(("MAPSITE lists %d maps, online=%d\n", (Int)listed.size(), (Int)s_site->reached()));
	}
	s_listed.swap( listed );
}

void MapDownloadsTick( void )
{
	if (!s_began)
		begin();
	if (!s_site)
		return;
	const int arrived = s_site->settle();
	if (arrived > 0)
	{
		TheMapCache->updateCache();
		++s_shelf;
		DEBUG_LOG(("MAPSITE %d maps arrived\n", arrived));
	}
	if (s_revision != s_site->revision())
		readList();
}

void MapDownloadsStop( void )
{
	s_site.reset();
	s_listed.clear();
	s_revision = 0;
	s_began = FALSE;
}

void MapDownloadsRefresh( void )
{
	if (s_site)
		s_site->refresh();
}

const MapDownload *MapDownloadOf( const AsciiString &path )
{
	for (size_t i = 0; i < s_listed.size(); ++i)
		if (s_listed[ i ].path.compareNoCase( path ) == 0)
			return &s_listed[ i ];
	return NULL;
}

void MapDownloadWant( const AsciiString &path )
{
	const MapDownload *map = MapDownloadOf( path );
	if (!s_site || map == NULL)
		return;
	const std::string stem = std::filesystem::path( onDisk( map->path ) ).stem().string();
	DEBUG_LOG(("MAPSITE wants %s\n", stem.c_str()));
	s_site->want( stem );
	readList();
}

std::vector<AsciiString> MapsToDownload( Int minPlayers )
{
	std::vector<AsciiString> maps;
	for (size_t i = 0; i < s_listed.size(); ++i)
		if (s_listed[ i ].players >= minPlayers && s_listed[ i ].state != MAP_HERE && TheMapCache->find( s_listed[ i ].path ) == TheMapCache->end())
			maps.push_back( s_listed[ i ].path );
	return maps;
}

Bool MapDownloadsOnline( void )
{
	return s_site && ( s_site->reached() || !s_site->asked() );
}

Int MapDownloadsShelf( void )
{
	return s_shelf;
}
