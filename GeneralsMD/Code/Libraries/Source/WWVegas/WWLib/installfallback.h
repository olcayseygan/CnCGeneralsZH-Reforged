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

// installfallback.h: the Zero Hour folder a generals.exe started outside it reads the game from.

/* On Windows the game is rooted at the executable's own folder, and a launcher's install puts the exe
	 into the player's Zero Hour folder, beside INIZH.big.  A build is not there: build.bat leaves it in
	 GeneralsMD\Run with the fork's own data (Data\INI, Data\Cursors, the Reforged art) and none of the
	 player's.  Rather than have every developer copy a gigabyte of .big files beside it, WinMain finds the
	 player's Zero Hour (ChooseInstallRoot, Main/InstallRoot.h, as the POSIX start-up does) and sets it
	 here, and every relative read the working directory cannot answer is answered from there.  The
	 working directory stays the exe's: every write, the Data\INI\INIZH.big deletion in GameEngine::init
	 included, lands in the build's folder, never in the player's install.  What the exe's folder holds
	 wins, exactly as it does where a launcher copied the same files over the install, so the two layouts
	 read the same files.

	 Off Windows the root stays empty and InstallFallback_Resolve hands every path back unchanged: the
	 POSIX start-up changes to the install root and searches its overlays first (posixpath.h).  Tested on
	 every platform (test_install_fallback). */

#ifndef INSTALLFALLBACK_H
#define INSTALLFALLBACK_H

#include <string>
#include <vector>

/// The folder relative reads fall back to, "" for none.  Set once by WinMain, before the engine exists.
void InstallFallback_Set_Root(const std::string & folder);
const std::string & InstallFallback_Root();

/// FALSE for "C:\...", "\\server\..." and "\..." and anything else not under the working directory.
bool InstallFallback_Is_Relative(const char * path);

/// folder and name with one separator between them.
std::string InstallFallback_Join(const std::string & folder, const std::string & name);

/** The path to read `path` from: unchanged when there is no root, when it is not relative or when the
	* working directory has it; the root's copy when only the root has it; unchanged when neither does, so
	* the caller's own failure is what it always was. */
std::string InstallFallback_Resolve(const char * path);

#endif // INSTALLFALLBACK_H
