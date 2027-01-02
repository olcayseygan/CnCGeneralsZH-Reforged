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

/*
** The roots the engine's relative paths are read from, and the rule that none of them is ever written
** (P1).  One set of rules on every platform.
**
** The roots are an ordered list of folders.  A relative path that is read is looked for in each, in
** order, and the first that has it answers; a directory listing is every root's, merged by name.  The
** fork's own files (Data\INI, Data\Cursors, the Reforged art...) sit in a root in front of the player's
** Zero Hour install, which is the last: the fork's copy of a file wins, and the install fills in
** everything the fork does not ship, as if the fork's files had been copied over it - without the install
** ever being touched.  Neither start-up changes the working directory for this; it matters only for a
** root spelled "", which is the working directory, and for code that bypasses these calls.
**
**   - Off Windows (PosixMain): the package's overlays (-overlay, or the bundle's Overlay folder), then
**     the install.  Each relative read is also matched without regard to case (posixpath.h).
**   - On Windows (WinMain): the exe's own folder - a build's GeneralsMD\Run, the release zip unpacked
**     anywhere - then the install; just the exe's folder when the exe is in the install.  The exe's
**     folder is the working directory EA's WinMain sets, spelled "", so its names stay relative and
**     short (a name past MAX_PATH with the folder in front is not listed by FindFirstFileA).
**   - Unset (the tests, the tools): the working directory alone, as {""}.
**
** Every relative write - create, truncate, append, update, remove, unlink, rename (either end), mkdir -
** is refused with EROFS (on Windows the Win32 calls see ERROR_WRITE_PROTECT), and said once a path on
** stderr and in the debug log.  So nothing the engine addresses relative to its roots can change any of
** them.  Absolute paths (the user data folder, a -mod folder, the logs) are the engine's deliberate
** destinations and pass.  Reads of absolute paths see no root.
**
** The zh_* calls (zhio.h) apply all of this; so do the local file systems, RawFileClass and the few
** Windows readers that open a file by name themselves (cursors, Bink, the splash, local fonts), through
** FileRoots_Read_Path.  Code that calls the C runtime or Win32 directly with a relative path bypasses it,
** and sees the working directory alone.
*/

#ifndef FILEROOTS_H
#define FILEROOTS_H

#include <string>
#include <vector>

/// The roots, searched in this order: real absolute folders, or "" for the working directory.  Set
/// once, before the engine starts (PosixMain, WinMain); an empty list means {""}.
void FileRoots_Set_Roots(const std::vector<std::string> & folders);
/// The roots in force, never empty.
std::vector<std::string> FileRoots_Roots();

/// The last root, the player's install, as an absolute folder (the working directory for ""): for what
/// names the install itself, as messages and paths relative to it do.
std::string FileRoots_Install_Folder();

/// FALSE for "C:\...", "C:...", "\\server\...", "\..." and "/...": a path that names its own place.
/// NULL is not relative either.
bool FileRoots_Is_Relative(const char * path);

/// folder and name with one separator between them (the platform's, unless folder already ends in one).
std::string FileRoots_Join(const std::string & folder, const std::string & name);

/// TRUE when `path` is relative, so writing it would write a root: errno is EROFS (and on Windows the
/// last error ERROR_WRITE_PROTECT), and the first refusal of each path is said, naming `what`
/// ("write", "delete", ...).  FALSE, changing nothing, for an absolute path.
bool FileRoots_Refuses_Write(const char * path, const char * what);

/** The path to read `path` from.  A relative path is looked for in each root in order; the first that
	* has it is returned, joined to that root (off Windows resolved to the spelling on disk).  When none
	* has it, it comes back joined to the last root, so the caller's open fails there, never finding a
	* file in the working directory that no root holds.  An absolute path comes back as it is (off
	* Windows resolved when it can be). */
std::string FileRoots_Read_Path(const char * path);

#endif
