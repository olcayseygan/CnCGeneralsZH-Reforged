/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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

// InstallRoot.cpp: see InstallRoot.h.  No engine state and no SDL: its own small library (installroot),
// so test_install_root links it alone.

#include "InstallRoot.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <windows.h>
#include <io.h>
#else
#include <glob.h>
#include <unistd.h>
#endif

#include "Common/EarlyOptions.h"	// findEarlyOptionValueIn: Registry.ini's reader; strcasecmp on MSVC
#include "zhio.h"

#ifndef F_OK
#define F_OK 0
#endif

namespace {

#if defined(_WIN32)
const char SEPARATOR = '\\';
#else
const char SEPARATOR = '/';
#endif

// The archive each game's folder is known by (Win32BIGFileSystem's BASE_GAME_ARCHIVE is Textures.big).
const char ZERO_HOUR_ARCHIVE[] = "INIZH.big";
const char BASE_GAME_ARCHIVE[] = "Textures.big";

// Win32BIGFileSystem::init's places for the base game, relative to the Zero Hour folder.
const char *const BASE_GAME_FOLDERS[] = { "", "ZH_Generals", "../Command & Conquer Generals",
	"../Command & Conquer(tm) Generals", "../Command and Conquer Generals" };
const char FIRST_DECADE_GENERALS_FOLDER[] = "Command & Conquer(tm) Generals";

// The Zero Hour folder's names on the installs players have (retail, First Decade, Steam, EA App).
const char *const ZERO_HOUR_FOLDER_NAMES[] = {
	"Command & Conquer Generals Zero Hour",
	"Command and Conquer Generals Zero Hour",
	"Command & Conquer Generals - Zero Hour",
	"Command & Conquer(tm) Generals Zero Hour",
	"Zero Hour" };
const size_t ZERO_HOUR_NAMES = sizeof( ZERO_HOUR_FOLDER_NAMES ) / sizeof( ZERO_HOUR_FOLDER_NAMES[0] );

bool isSeparator( char c )
{
	return c == '/' || c == '\\';
}

bool isFolder( const std::string &path )
{
	struct stat status;
	return !path.empty() && stat( path.c_str(), &status ) == 0 && (status.st_mode & S_IFMT) == S_IFDIR;
}

std::string join( const std::string &folder, const std::string &name )
{
	if (name.empty())
		return folder;
	return folder.empty() || isSeparator( folder[folder.size() - 1] ) ? folder + name : folder + SEPARATOR + name;
}

// A file directly in `folder`, in any case: zh_access resolves each component without regard to case
bool holds( const std::string &folder, const char *name )
{
	return zh_access( join( folder, name ).c_str(), F_OK ) == 0;
}

/// The folder's absolute path, links resolved off Windows; "" when it is not there.
std::string realOf( const std::string &path )
{
	if (path.empty())
		return std::string();
#if defined(_WIN32)
	char real[ MAX_PATH * 2 ];
	if (_fullpath( real, path.c_str(), sizeof( real ) ) == NULL)
		return std::string();
	std::string result( real );
	while (result.size() > 3 && isSeparator( result[result.size() - 1] ))		// keep "C:\"
		result.erase( result.size() - 1 );
	struct stat status;
	return stat( result.c_str(), &status ) == 0 ? result : std::string();
#else
	char real[ PATH_MAX ];
	return realpath( path.c_str(), real ) != NULL ? std::string( real ) : std::string();
#endif
}

bool samePath( const std::string &a, const std::string &b )
{
#if defined(_WIN32)
	return _stricmp( a.c_str(), b.c_str() ) == 0;
#else
	return a == b;
#endif
}

bool isInside( const std::string &path, const std::string &folder )
{
	if (folder.empty() || path.size() < folder.size())
		return false;
	if (!samePath( path.substr( 0, folder.size() ), folder ))
		return false;
	return path.size() == folder.size() || isSeparator( path[folder.size()] ) || isSeparator( folder[folder.size() - 1] );
}

#if defined(_WIN32)
const char ZERO_HOUR_KEY[] = "SOFTWARE\\Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour";
const char GENERALS_KEY[] = "SOFTWARE\\Electronic Arts\\EA Games\\Generals";

std::string registryString( HKEY hive, const char *key, const char *value, REGSAM view )
{
	HKEY handle = NULL;
	if (RegOpenKeyExA( hive, key, 0, KEY_READ | view, &handle ) != ERROR_SUCCESS)
		return std::string();
	char buffer[ MAX_PATH * 2 ];
	DWORD size = sizeof( buffer ) - 1;
	DWORD type = 0;
	std::string result;
	if (RegQueryValueExA( handle, value, NULL, &type, reinterpret_cast<BYTE *>( buffer ), &size ) == ERROR_SUCCESS
		&& (type == REG_SZ || type == REG_EXPAND_SZ))
	{
		buffer[size < sizeof( buffer ) ? size : sizeof( buffer ) - 1] = 0;
		result = buffer;
	}
	RegCloseKey( handle );
	return result;
}

void addOnce( std::vector<std::string> &list, const std::string &item )
{
	if (item.empty())
		return;
	for (size_t i = 0; i < list.size(); ++i)
		if (samePath( list[i], item ))
			return;
	list.push_back( item );
}

// Both views: EA's installers were 32-bit and wrote under WOW6432Node, which a 64-bit process does not
// see unless it asks.
void addRegistryString( std::vector<std::string> &list, HKEY hive, const char *key, const char *value )
{
	addOnce( list, registryString( hive, key, value, KEY_WOW64_32KEY ) );
	addOnce( list, registryString( hive, key, value, KEY_WOW64_64KEY ) );
}

std::string environment( const char *name )
{
	char buffer[ MAX_PATH ];
	const DWORD length = GetEnvironmentVariableA( name, buffer, sizeof( buffer ) );
	return (length > 0 && length < sizeof( buffer )) ? std::string( buffer ) : std::string();
}
#endif

/// The remembered value of `key` ("InstallPath" for Zero Hour, "Generals\\InstallPath" for the base game):
/// from Registry.ini when `file` names it, else on Windows from the registry, as GetStringFromRegistry and
/// GetStringFromGeneralsRegistry read it (the player's own first, then the machine's).
bool readRegistryValue( const std::string &file, const char *key, std::string &value )
{
	if (file.empty())
	{
#if defined(_WIN32)
		const bool generals = strncmp( key, "Generals\\", 9 ) == 0;
		const char *name = generals ? key + 9 : key;
		std::vector<std::string> found;
		addRegistryString( found, HKEY_CURRENT_USER, generals ? GENERALS_KEY : ZERO_HOUR_KEY, name );
		addRegistryString( found, HKEY_LOCAL_MACHINE, generals ? GENERALS_KEY : ZERO_HOUR_KEY, name );
		if (found.empty())
			return false;
		value = found[0];
		return true;
#else
		return false;
#endif
	}
	FILE *fp = zh_fopen( file.c_str(), "r" );
	if (fp == NULL)
		return false;
	char buffer[ 1024 ];
	const bool found = findEarlyOptionValueIn( fp, key, buffer, sizeof( buffer ) );
	fclose( fp );
	if (found)
		value = buffer;
	return found && !value.empty();
}

/// A folder the original Generals is installed in: its Textures.big at the top, or in First Decade's subfolder.
bool isGeneralsFolder( const std::string &generals )
{
	return holds( generals, BASE_GAME_ARCHIVE ) || holds( join( generals, FIRST_DECADE_GENERALS_FOLDER ), BASE_GAME_ARCHIVE );
}

bool holdsBaseGame( const std::string &zeroHour, const std::string &registryFile )
{
	for (size_t i = 0; i < sizeof( BASE_GAME_FOLDERS ) / sizeof( BASE_GAME_FOLDERS[0] ); ++i)
		if (holds( join( zeroHour, BASE_GAME_FOLDERS[i] ), BASE_GAME_ARCHIVE ))
			return true;
	// Generals' InstallPath, as GetStringFromGeneralsRegistry("", "InstallPath") reads it
	std::string generals;
	if (readRegistryValue( registryFile, "Generals\\InstallPath", generals ))
		return isGeneralsFolder( generals );
	return false;
}

std::string argumentValue( const std::vector<std::string> &arguments, const char *name )
{
	for (size_t i = 0; i + 1 < arguments.size(); ++i)
		if (strcasecmp( arguments[i].c_str(), name ) == 0)
			return arguments[i + 1];
	return std::string();
}

}  // namespace

InstallCheck CheckInstallFolder( const std::string &folder, const std::vector<std::string> &forbidden )
{
	return CheckInstallFolderWith( folder, forbidden, std::string() );
}

InstallCheck CheckInstallFolderWith( const std::string &folder, const std::vector<std::string> &forbidden,
	const std::string &registryFile )
{
	const std::string real = realOf( folder );
	if (real.empty() || !isFolder( real ))
		return INSTALL_NOT_A_FOLDER;
	for (size_t i = 0; i < forbidden.size(); ++i)
	{
		const std::string inside = realOf( forbidden[i] );
		if (isInside( real, inside ))
			return INSTALL_INSIDE_THE_APP;
	}
	if (!holds( real, ZERO_HOUR_ARCHIVE ))
		return INSTALL_NO_ZERO_HOUR;
	if (!holdsBaseGame( real, registryFile ))
		return INSTALL_NO_BASE_GAME;
	return INSTALL_OK;
}

std::string InstallCheckMessage( InstallCheck check, const std::string &folder )
{
	switch (check)
	{
		case INSTALL_OK:
			return std::string();
		case INSTALL_NOT_A_FOLDER:
			return "\"" + folder + "\" is not a folder.";
		case INSTALL_NO_ZERO_HOUR:
			return "\"" + folder + "\" is not a Command & Conquer Generals Zero Hour folder: it has no INIZH.big.\n\n"
				"Choose the folder Zero Hour is installed in, the one with INIZH.big in it.";
		case INSTALL_NO_BASE_GAME:
			return "\"" + folder + "\" holds Zero Hour, but not the original Command & Conquer Generals it needs: "
				"its Textures.big is not there, in a ZH_Generals folder inside it, or in a \"Command & Conquer "
				"Generals\" folder beside it.\n\n"
				"Copy Generals' .big files into a folder named ZH_Generals inside the Zero Hour folder, then choose "
				"the Zero Hour folder again.";
		case INSTALL_INSIDE_THE_APP:
			return "\"" + folder + "\" is inside the game's own app. Choose the folder your copy of Zero Hour is "
				"installed in.";
	}
	return std::string();
}

std::vector<std::string> InstallSteamLibraries( const std::vector<std::string> &steamFolders )
{
	std::vector<std::string> libraries;
	std::vector<std::string> seen;		// real paths, so ~/.steam/steam -> ~/.local/share/Steam is one library
	const auto add = [&]( const std::string &library )
	{
		const std::string real = realOf( library );
		const std::string key = real.empty() ? library : real;
		for (size_t i = 0; i < seen.size(); ++i)
			if (samePath( seen[i], key ))
				return;
		seen.push_back( key );
		libraries.push_back( library );
	};
	for (size_t f = 0; f < steamFolders.size(); ++f)
	{
		const std::string &steam = steamFolders[f];
		if (!isFolder( steam ))
			continue;
		add( steam );
		FILE *vdf = zh_fopen( join( join( steam, "steamapps" ), "libraryfolders.vdf" ).c_str(), "rb" );
		if (vdf == NULL)
			continue;
		char line[ 4096 ];
		while (fgets( line, sizeof( line ), vdf ) != NULL)
		{
			// "path"		"/run/media/deck/SD/SteamLibrary" or "D:\\SteamLibrary", the backslashes escaped
			const char *key = strstr( line, "\"path\"" );
			if (key == NULL)
				continue;
			const char *open = strchr( key + 6, '"' );
			if (open == NULL)
				continue;
			std::string value;
			const char *c = open + 1;
			for (; *c != 0 && *c != '"'; ++c)
				value += (*c == '\\' && c[1] != 0) ? *++c : *c;
			if (*c == '"' && !value.empty())
				add( value );
		}
		fclose( vdf );
	}
	return libraries;
}

#if defined(_WIN32)

std::vector<std::string> KnownInstallPlaces( const std::string & )
{
	std::vector<std::string> places;

	// The folder retail, the First Decade and the EA app registered for Zero Hour, and the folder Steam
	// recorded for each of the two Steam apps (2229870 and 2732960; the check keeps only Zero Hour's).
	addRegistryString( places, HKEY_CURRENT_USER, ZERO_HOUR_KEY, "InstallPath" );
	addRegistryString( places, HKEY_LOCAL_MACHINE, ZERO_HOUR_KEY, "InstallPath" );
	addRegistryString( places, HKEY_LOCAL_MACHINE,
		"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 2229870", "InstallLocation" );
	addRegistryString( places, HKEY_LOCAL_MACHINE,
		"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 2732960", "InstallLocation" );

	// Steam itself, for its libraries: the user's SteamPath, then the machine's InstallPath
	std::vector<std::string> steam;
	addOnce( steam, registryString( HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", 0 ) );
	addRegistryString( steam, HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath" );
	const std::vector<std::string> libraries = InstallSteamLibraries( steam );
	for (size_t l = 0; l < libraries.size(); ++l)
		for (size_t n = 0; n < ZERO_HOUR_NAMES; ++n)
			addOnce( places, join( join( join( libraries[l], "steamapps" ), "common" ), ZERO_HOUR_FOLDER_NAMES[n] ) );

	std::vector<std::string> program;
	const char *const programVariables[] = { "ProgramFiles(x86)", "ProgramFiles" };
	const char *const inside[] = { "EA Games", "Origin Games", "GOG Games", "Command & Conquer The First Decade", "" };
	for (size_t v = 0; v < sizeof( programVariables ) / sizeof( programVariables[0] ); ++v)
	{
		const std::string folder = environment( programVariables[v] );
		if (folder.empty())
			continue;
		for (size_t i = 0; i < sizeof( inside ) / sizeof( inside[0] ); ++i)
			addOnce( program, join( folder, inside[i] ) );
	}
	const std::string drive = environment( "SystemDrive" );
	if (!drive.empty())
	{
		addOnce( program, drive + "\\GOG Games" );
		addOnce( program, drive + "\\Games" );
	}
	for (size_t p = 0; p < program.size(); ++p)
		for (size_t n = 0; n < ZERO_HOUR_NAMES; ++n)
			addOnce( places, join( program[p], ZERO_HOUR_FOLDER_NAMES[n] ) );
	return places;
}

#else

std::vector<std::string> KnownInstallPlaces( const std::string &home )
{
	std::vector<std::string> places;
	for (size_t i = 0; i < ZERO_HOUR_NAMES; ++i)
		places.push_back( join( join( home, "Games" ), ZERO_HOUR_FOLDER_NAMES[i] ) );
	for (size_t i = 0; i < ZERO_HOUR_NAMES; ++i)
		places.push_back( join( "/Applications", ZERO_HOUR_FOLDER_NAMES[i] ) );

	// Steam's own libraries (Linux, the Steam Deck): Zero Hour as Steam installs it for Proton, its base game
	// in a "Command & Conquer Generals" folder beside it, where the check looks
	static const char *const steamFolders[] = { ".local/share/Steam", ".steam/steam", ".steam/root",
		".var/app/com.valvesoftware.Steam/.local/share/Steam", "Library/Application Support/Steam" };
	std::vector<std::string> steam;
	for (size_t f = 0; f < sizeof( steamFolders ) / sizeof( steamFolders[0] ); ++f)
		steam.push_back( join( home, steamFolders[f] ) );
	const std::vector<std::string> libraries = InstallSteamLibraries( steam );
	for (size_t l = 0; l < libraries.size(); ++l)
		for (size_t i = 0; i < ZERO_HOUR_NAMES; ++i)
			places.push_back( join( join( libraries[l], "steamapps/common" ), ZERO_HOUR_FOLDER_NAMES[i] ) );

	// Wine prefixes the players on Macs use: CrossOver's and Whisky's bottles, each a Windows drive
	static const char *const bottles[] = {
		"Library/Application Support/CrossOver/Bottles/*/drive_c",
		"Library/Containers/com.isaacmarovitz.Whisky/Bottles/*/drive_c" };
	static const char *const inside[] = {
		"Program Files*/EA Games",
		"Program Files*/Origin Games",
		"Program Files*/Steam/steamapps/common",
		"GOG Games",
		"Program Files*/GOG Games",
		"Program Files*/Command & Conquer The First Decade",
		"Program Files*" };
	for (size_t b = 0; b < sizeof( bottles ) / sizeof( bottles[0] ); ++b)
		for (size_t f = 0; f < sizeof( inside ) / sizeof( inside[0] ); ++f)
			for (size_t n = 0; n < ZERO_HOUR_NAMES; ++n)
			{
				const std::string pattern = join( join( join( home, bottles[b] ), inside[f] ), ZERO_HOUR_FOLDER_NAMES[n] );
				glob_t found;
				if (glob( pattern.c_str(), 0, NULL, &found ) == 0)
					for (size_t k = 0; k < found.gl_pathc; ++k)
						places.push_back( found.gl_pathv[k] );
				globfree( &found );
			}
	return places;
}

#endif

bool ChooseInstallRoot( const InstallRequest &request, InstallChoice &choice )
{
	choice = InstallChoice();
	choice.writeInstallPath = false;
	choice.writeGeneralsInstallPath = false;

	// 1. -root: as given, as harnesses and development runs have always used it
	const std::string argument = argumentValue( request.arguments, "-root" );
	if (!argument.empty())
	{
		choice.root = argument;
		choice.source = ROOT_FROM_ARGUMENT;
		return true;
	}

	// 2. a launcher's or Steam's install: the executable beside INIZH.big
	if (!request.executableDirectory.empty()
		&& CheckInstallFolderWith( request.executableDirectory, request.forbidden, request.registryFile ) == INSTALL_OK)
	{
		choice.root = request.executableDirectory;
		choice.source = ROOT_FROM_EXECUTABLE;
		return true;
	}

	// 3. the remembered InstallPath, while it still holds the game
	std::string registered;
	if (readRegistryValue( request.registryFile, "InstallPath", registered )
		&& CheckInstallFolderWith( registered, request.forbidden, request.registryFile ) == INSTALL_OK)
	{
		choice.root = realOf( registered );
		choice.source = ROOT_FROM_REGISTRY;
		return true;
	}

	if (!request.packaged)
	{
		// 4. an unpacked build off Windows: the executable's directory, as always
		choice.root = request.executableDirectory;
		choice.source = ROOT_FROM_EXECUTABLE;
		return !choice.root.empty();
	}

	// 5. the known places, silently: nothing is written for a folder the player did not choose
	const std::vector<std::string> places = KnownInstallPlaces( request.home );
	for (size_t i = 0; i < places.size(); ++i)
		if (CheckInstallFolderWith( places[i], request.forbidden, request.registryFile ) == INSTALL_OK)
		{
			choice.root = realOf( places[i] );
			choice.source = ROOT_FROM_KNOWN_PLACE;
			return true;
		}

	// 6. the player's choice, asked again with the reason until it validates or they cancel
	if (request.chooser == NULL)
	{
		choice.problem = "Command & Conquer Generals Zero Hour was not found, and there is no way to ask for its "
			"folder here: start the game with -root followed by the folder Zero Hour is installed in, in quotes.";
		return false;
	}
	std::string why;
	for (;;)
	{
		std::string chosen;
		if (!request.chooser( CHOOSE_ZERO_HOUR, why, chosen, request.chooserContext ))
		{
			choice.problem = "No Zero Hour folder was chosen, so the game will close.\n\nStart it again to choose the "
				"folder where Command & Conquer Generals Zero Hour is installed.";
			return false;
		}
		const InstallCheck check = CheckInstallFolderWith( chosen, request.forbidden, request.registryFile );
		if (check == INSTALL_OK)
		{
			choice.root = realOf( chosen );
			choice.source = ROOT_FROM_CHOOSER;
			choice.writeInstallPath = true;
			return true;
		}
		if (check == INSTALL_NO_BASE_GAME)
		{
			// Zero Hour, with its base game somewhere the game does not look: ask for that folder too
			std::string generalsWhy = "\"" + chosen + "\" holds Zero Hour. It also needs the original Command & Conquer "
				"Generals, which is not inside it or beside it.\n\nChoose the folder Generals is installed in, the one "
				"with Textures.big in it.";
			for (;;)
			{
				std::string generals;
				if (!request.chooser( CHOOSE_GENERALS, generalsWhy, generals, request.chooserContext ))
				{
					choice.problem = "No Command & Conquer Generals folder was chosen, so the game will close.\n\nStart "
						"it again to choose the Zero Hour folder and then the Generals folder.";
					return false;
				}
				bool forbidden = false;
				for (size_t i = 0; i < request.forbidden.size(); ++i)
					forbidden = forbidden || isInside( realOf( generals ), realOf( request.forbidden[i] ) );
				if (!forbidden && isFolder( realOf( generals ) ) && isGeneralsFolder( realOf( generals ) ))
				{
					choice.root = realOf( chosen );
					choice.generals = realOf( generals );
					choice.source = ROOT_FROM_CHOOSER;
					choice.writeInstallPath = true;
					choice.writeGeneralsInstallPath = true;
					return true;
				}
				generalsWhy = forbidden ? InstallCheckMessage( INSTALL_INSIDE_THE_APP, generals )
					: "\"" + generals + "\" is not the original Command & Conquer Generals folder: it has no "
					"Textures.big.\n\nChoose the folder Generals is installed in, the one with Textures.big in it.";
			}
		}
		why = InstallCheckMessage( check, chosen );
	}
}

bool ReadScriptedInstallAnswers( const char *file, ScriptedInstallAnswers &script )
{
	FILE *f = fopen( file, "r" );
	if (f == NULL)
		return false;
	char line[ 4096 ];
	while (fgets( line, sizeof( line ), f ) != NULL)
	{
		size_t n = strlen( line );
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = 0;
		script.answers.push_back( line );
	}
	fclose( f );
	script.next = 0;
	return true;
}

bool ChooseInstallFolderFromScript( InstallQuestion question, const std::string &why, std::string &chosen, void *context )
{
	ScriptedInstallAnswers &script = *(ScriptedInstallAnswers *)context;
	if (question == CHOOSE_GENERALS)
		fprintf( stderr, "generals: chooser (test answers): asked for the Generals folder: %s\n", why.c_str() );
	else if (!why.empty())
		fprintf( stderr, "generals: chooser (test answers): refused, asking again: %s\n", why.c_str() );
	if (script.next >= script.answers.size() || strcasecmp( script.answers[script.next].c_str(), "cancel" ) == 0)
	{
		fprintf( stderr, "generals: chooser (test answers): cancel\n" );
		return false;
	}
	chosen = script.answers[script.next++];
	fprintf( stderr, "generals: chooser (test answers): answer %s\n", chosen.c_str() );
	return true;
}
