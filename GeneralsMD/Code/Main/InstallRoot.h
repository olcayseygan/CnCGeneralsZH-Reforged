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

// InstallRoot.h: where the player's Zero Hour is, on every platform (P1 step 4).

/* The game's data is the player's own install (Steam, CD, First Decade, the EA app, a copy from a PC),
	 anywhere on disk.  Both entry points ask here, before the engine exists, and get the same answer the
	 same way:

	   1. "-root <dir>": used as given, never validated (harnesses root at farms and test folders);
	   2. the executable's own folder, when it is a Zero Hour folder: a launcher's or Steam's install;
	   3. the remembered InstallPath, if it still validates (an install can move): Registry.ini off
	      Windows, the registry (the player's own, then the machine's) on Windows;
	   4. unpackaged off Windows only: the executable's directory, as always (an unpacked build);
	   5. the known places, the first that validates: on Windows the folders the registry and Steam name
	      and the EA, Origin and GOG folders; elsewhere ~/Games, /Applications, the Steam libraries,
	      CrossOver's and Whisky's bottles;
	   6. the player's own choice, through the chooser the caller passes (the system's folder dialog; none
	      when unattended or in the Steam Deck's Game Mode, which is told to use -root instead).  An
	      invalid choice is said why and asked again; cancelling ends the start.  The chosen folder is the
	      one thing written, as the remembered InstallPath, so the chooser runs once.  Zero Hour whose base
	      game is nowhere the game looks is followed by a second question, for the original Generals
	      folder, written as Generals' InstallPath.

	 Validation: Zero Hour's INIZH.big at the folder's top level, and the base game's Textures.big found
	 where Win32BIGFileSystem::init will look for it (the folder itself, ZH_Generals, the sibling folder
	 names, or Generals' InstallPath and its First Decade subfolder); and not a folder inside the app
	 bundle or an overlay.  Everything but the dialogs and the registry is plain logic over the file
	 system (test_install_root). */

#pragma once

#include <string>
#include <vector>

enum InstallCheck
{
	INSTALL_OK,
	INSTALL_NOT_A_FOLDER,
	INSTALL_NO_ZERO_HOUR,		///< no INIZH.big at its top level
	INSTALL_NO_BASE_GAME,		///< Zero Hour, but Generals' Textures.big nowhere the game looks
	INSTALL_INSIDE_THE_APP		///< a folder inside the app bundle or an overlay
};

/// Validates `folder`.  `forbidden` holds folders the install may not be in or under.  The base game is
/// also looked for through Generals' remembered InstallPath: in `registryFile` when it names one, and on
/// Windows in the registry when it is "".
InstallCheck CheckInstallFolder( const std::string &folder, const std::vector<std::string> &forbidden );
InstallCheck CheckInstallFolderWith( const std::string &folder, const std::vector<std::string> &forbidden,
	const std::string &registryFile );

/// The sentence a player reads for a check that failed, naming the folder.
std::string InstallCheckMessage( InstallCheck check, const std::string &folder );

/// The Steam libraries of these Steam folders: each folder itself, then every "path" its
/// steamapps/libraryfolders.vdf lists (an SD card's among them), in file order, each library once.
std::vector<std::string> InstallSteamLibraries( const std::vector<std::string> &steamFolders );

/// The known places, in the order they are tried: below `home` off Windows, from the registry and the
/// Program Files folders on Windows (where `home` is not used).  Candidates only: nothing checked.
std::vector<std::string> KnownInstallPlaces( const std::string &home );

enum InstallSource { ROOT_FROM_ARGUMENT, ROOT_FROM_REGISTRY, ROOT_FROM_KNOWN_PLACE, ROOT_FROM_CHOOSER,
	ROOT_FROM_EXECUTABLE };

/// What the chooser asks for: the Zero Hour folder, or, for a Zero Hour without its base game, the folder the
/// original Generals is installed in.
enum InstallQuestion { CHOOSE_ZERO_HOUR, CHOOSE_GENERALS };

/** The player's choice: TRUE with a real folder, FALSE when they cancelled.  `why` is empty the first
	* time Zero Hour is asked for, and otherwise the reason for the question (the last choice refused, or
	* why Generals is asked for). */
typedef bool (*InstallChooser)( InstallQuestion question, const std::string &why, std::string &chosen,
	void *context );

struct InstallRequest
{
	std::vector<std::string> arguments;		///< argv[1..]
	bool packaged;							///< a macOS app bundle, a Linux package (P3), or Windows: steps 5 and 6
	std::string executableDirectory;
	std::string home;						///< for the known places off Windows
	std::vector<std::string> forbidden;		///< the bundle and the overlays
	std::string registryFile;				///< Registry.ini's path; "" for none, or on Windows the registry
	InstallChooser chooser;					///< NULL: no chooser (unattended, tests of the other paths)
	void *chooserContext;
};

struct InstallChoice
{
	std::string root;
	InstallSource source;
	bool writeInstallPath;		///< the player chose it: the caller remembers it as InstallPath
	std::string generals;		///< the original Generals folder the player chose, when it was asked for
	bool writeGeneralsInstallPath;	///< the caller remembers `generals` as Generals' InstallPath
	std::string problem;		///< why there is no root, when the answer is FALSE
};

/// Steps 1-6 above.  FALSE when there is no root to use (a cancelled chooser, or none to ask).
bool ChooseInstallRoot( const InstallRequest &request, InstallChoice &choice );

/** The chooser's stand-in for tests (no test run may need a human at any machine).
	* ZH_TEST_CHOOSER_ANSWERS names a file of answers, one folder a line; each time the chooser is asked it
	* takes the next line, and "cancel" or the end of the file cancels.  Nothing is shown: the reason the last
	* answer was refused goes to stderr, as each answer does.  A start with it set is a packaged first launch. */
struct ScriptedInstallAnswers
{
	std::vector<std::string> answers;
	size_t next;
};
bool ReadScriptedInstallAnswers( const char *file, ScriptedInstallAnswers &script );
bool ChooseInstallFolderFromScript( InstallQuestion question, const std::string &why, std::string &chosen, void *context );
