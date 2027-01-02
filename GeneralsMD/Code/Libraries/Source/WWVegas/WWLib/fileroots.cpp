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

// fileroots.cpp: see fileroots.h.

#include "fileroots.h"
#include "wwdebug.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <mutex>
#include <set>

#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#include <io.h>
#else
#include "posixpath.h"
#include <unistd.h>
#endif

namespace {

// Built on first use, under the lock: zh_fopen runs before main (GameMemory.h's pool-size file), and
// a file-scope object there could still be unconstructed (posixpath.cpp says more).
std::mutex & lock()
{
	static std::mutex s_lock;
	return s_lock;
}

std::vector<std::string> & roots()		// empty: the working directory alone
{
	static std::vector<std::string> s_roots;
	return s_roots;
}

std::set<std::string> & refused()		// the paths already said
{
	static std::set<std::string> s_refused;
	return s_refused;
}

bool is_separator(char c)
{
	return c == '\\' || c == '/';
}

#if defined(_WIN32)

// A file or folder at `path`.  A name past MAX_PATH - a root deep in a player's folders - is asked
// again through the wide call behind "\\?\", as LocalFile's openFile opens one (crash report 1199).
bool exists(const std::string & path)
{
	if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
		return true;
	}
	if (path.size() < MAX_PATH - 12) {
		return false;
	}
	const int wideLength = MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, NULL, 0);
	std::wstring wide(wideLength, L'\0');
	MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, &wide[0], wideLength);
	const DWORD fullLength = GetFullPathNameW(wide.c_str(), 0, NULL, NULL);
	std::wstring full(fullLength, L'\0');
	full.resize(GetFullPathNameW(wide.c_str(), fullLength, &full[0], NULL));
	const std::wstring prefixed = (full.compare(0, 2, L"\\\\") == 0) ? L"\\\\?\\UNC\\" + full.substr(2) : L"\\\\?\\" + full;
	return GetFileAttributesW(prefixed.c_str()) != INVALID_FILE_ATTRIBUTES;
}

#endif

} // namespace

void FileRoots_Set_Roots(const std::vector<std::string> & folders)
{
	std::lock_guard<std::mutex> guard(lock());
	roots() = folders;
}

std::vector<std::string> FileRoots_Roots()
{
	std::lock_guard<std::mutex> guard(lock());
	return roots().empty() ? std::vector<std::string>(1, std::string()) : roots();
}

std::string FileRoots_Install_Folder()
{
	const std::vector<std::string> all = FileRoots_Roots();
	if (!all.back().empty()) {
		return all.back();
	}
	char here[4096];
#if defined(_WIN32)
	return _getcwd(here, sizeof(here)) != NULL ? std::string(here) : std::string(".");
#else
	return getcwd(here, sizeof(here)) != NULL ? std::string(here) : std::string(".");
#endif
}

bool FileRoots_Is_Relative(const char * path)
{
	if (path == NULL) {
		return false;
	}
	if (is_separator(path[0])) {
		return false;
	}
	// a drive: "C:\..." and "C:..." alike
	if (path[0] != '\0' && path[1] == ':') {
		return false;
	}
	return true;
}

std::string FileRoots_Join(const std::string & folder, const std::string & name)
{
	if (folder.empty()) {
		return name;
	}
	if (name.empty()) {
		return folder;
	}
	if (is_separator(folder[folder.size() - 1])) {
		return folder + name;
	}
#if defined(_WIN32)
	return folder + '\\' + name;
#else
	return folder + '/' + name;
#endif
}

bool FileRoots_Refuses_Write(const char * path, const char * what)
{
	if (path == NULL || path[0] == '\0' || !FileRoots_Is_Relative(path)) {
		return false;
	}
	bool first;
	{
		std::lock_guard<std::mutex> guard(lock());
		first = refused().insert(path).second;
	}
	if (first) {
		// stderr as well as the debug log: WWDEBUG_WARNING is compiled out of a release build, and a
		// refusal is what the harness (root-readonly-check.sh) and a bug report need to see
		fprintf(stderr, "generals: refused to %s \"%s\": the install root is read-only (P1)\n", what, path);
		WWDEBUG_WARNING(("FileRoots: refused to %s \"%s\": the install root is read-only (P1)\n", what, path));
	}
#if defined(_WIN32)
	SetLastError(ERROR_WRITE_PROTECT);
#endif
	errno = EROFS;
	return true;
}

std::string FileRoots_Read_Path(const char * path)
{
	if (path == NULL) {
		return std::string();
	}
#if defined(_WIN32)
	if (path[0] == '\0' || !FileRoots_Is_Relative(path)) {
		return path;
	}
	const std::vector<std::string> all = FileRoots_Roots();
	for (size_t i = 0; i < all.size(); ++i) {
		const std::string candidate = FileRoots_Join(all[i], path);
		if (exists(candidate)) {
			return candidate;
		}
	}
	return FileRoots_Join(all.back(), path);
#else
	// the roots in order and the case of each component: both posixpath's
	std::string real;
	if (PosixPath_Resolve(path, POSIX_PATH_EXISTING, real)) {
		return real;
	}
	return FileRoots_Is_Relative(path) ? FileRoots_Join(FileRoots_Roots().back(), path) : std::string(path);
#endif
}
