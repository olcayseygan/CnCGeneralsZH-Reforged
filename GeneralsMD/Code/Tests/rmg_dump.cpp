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

// rmg_dump.cpp
// Writes generated maps to disk for Tools/RandomMapLab/rmg_sheet.py, which draws and measures them.
//
//   rmg_dump <folder> <players> <tiny|small|normal|large|huge>[:style] <seed> [seed ...]
//
// A style of @file.map makes the maps from that shipped map as their template (RandomMapTemplate.cpp).
// RMG_TEMPLATE_CIVILIANS names a file of town building names, one a line, as in test_gameengine.cpp;
// without it a template map has no towns.
// A tool, not a test: it checks nothing and ctest does not run it. Each map lands in
// <folder>/<seed>_<players>p_<size>.map, the bytes the game itself would load.

#include "PreRTS.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fstream>
#include <string>
#include <vector>

#include "Common/GameMemory.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomMapGenerator.h"
#include "Common/RandomMapTemplate.h"

static const char *const theSizeNames[RANDOM_MAP_SIZE_COUNT] = { "tiny", "small", "normal", "large", "huge" };
static const int FIRST_SEED_ARGUMENT = 4;
static const char TEMPLATE_MARK = '@';

static int sizeNamed( const std::string& name )
{
	for( int size = 0; size < RANDOM_MAP_SIZE_COUNT; size++ )
		if( name == theSizeNames[size] )
			return size;
	return -1;
}

static bool writeMap( const std::string& path, const std::vector<char>& bytes )
{
	FILE *file = fopen( path.c_str(), "wb" );
	if( file == NULL )
		return false;
	const size_t written = fwrite( &bytes[0], 1, bytes.size(), file );
	return fclose( file ) == 0 && written == bytes.size();
}

static bool readMap( const std::string& path, std::vector<char>& bytes )
{
	FILE *file = fopen( path.c_str(), "rb" );
	if( file == NULL )
		return false;
	fseek( file, 0, SEEK_END );
	bytes.resize( ftell( file ) );
	fseek( file, 0, SEEK_SET );
	const size_t readBytes = bytes.empty() ? 0 : fread( &bytes[0], 1, bytes.size(), file );
	fclose( file );
	return readBytes > 0 && readBytes == bytes.size();
}

static std::vector<AsciiString> theCivilians;

static Bool isListedCivilian( const char *name )
{
	for( size_t i = 0; i < theCivilians.size(); i++ )
		if( theCivilians[i].compareNoCase( name ) == 0 )
			return TRUE;
	return FALSE;
}

static void readCivilians( const char *path )
{
	std::ifstream list( path );
	for( std::string name; std::getline( list, name ); )
		theCivilians.push_back( AsciiString( name.substr( 0, name.find( '\r' ) ).c_str() ) );
}

int main( int argc, char **argv )
{
	const std::string kind = argc > FIRST_SEED_ARGUMENT ? argv[3] : "";
	const size_t colon = kind.find( ':' );
	const std::string style = colon == std::string::npos ? "" : kind.substr( colon + 1 );
	const int size = sizeNamed( kind.substr( 0, colon ) );
	if( size < 0 )
	{
		fprintf( stderr, "usage: rmg_dump <folder> <players> <tiny|small|normal|large|huge>[:style] <seed> [seed ...]\n" );
		return 2;
	}

	std::vector<char> exemplar;
	if( style.size() > 1 && style[0] == TEMPLATE_MARK && !readMap( style.substr( 1 ), exemplar ) )
	{
		fprintf( stderr, "rmg_dump: could not read %s\n", style.c_str() + 1 );
		return 1;
	}

	initMemoryManager();
	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();
	const char *civilians = getenv( "RMG_TEMPLATE_CIVILIANS" );
	if( civilians )
		readCivilians( civilians );

	for( int argument = FIRST_SEED_ARGUMENT; argument < argc; argument++ )
	{
		RandomMapSettings settings;
		settings.m_seed = atoi( argv[argument] );
		settings.m_numPlayers = atoi( argv[2] );
		settings.m_style = RandomMapGenerator::styleNamed( style.c_str() );
		settings.m_playableCells = RandomMapGenerator::cellsFor( (RandomMapSize)size, settings.m_numPlayers );

		std::vector<char> bytes;
		RMGTemplateReport report;
		if( exemplar.empty() )
			RandomMapGenerator::generate( settings, bytes );
		else if( !rmgSynthesise( settings, exemplar, isListedCivilian, bytes, NULL, &report ) )
		{
			fprintf( stderr, "rmg_dump: no map from %s\n", style.c_str() );
			return 1;
		}
		else
			printf( "%s: %d towns, %d roads, %d bridges, cut off %d starts %d sites %d tech\n%s", argv[argument], report.m_towns,
				report.m_roads, report.m_bridges, report.m_cutOffStarts, report.m_cutOffSites, report.m_cutOffTech, report.m_notes.str() );

		const std::string path = std::string( argv[1] ) + "/" + argv[argument] + "_" + argv[2] + "p_"
			+ kind.substr( 0, colon ) + ( exemplar.empty() ? style : "template" ) + ".map";
		if( !writeMap( path, bytes ) )
		{
			fprintf( stderr, "rmg_dump: could not write %s\n", path.c_str() );
			return 1;
		}
	}
	return 0;
}
