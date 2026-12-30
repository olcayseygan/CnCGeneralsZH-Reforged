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

// installfallback.cpp: see installfallback.h.

#include "installfallback.h"

#include "zhio.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

#ifndef F_OK
#define F_OK 0
#endif

namespace {

std::string theRoot;

#if defined(_WIN32)
const char SEPARATOR = '\\';
#else
const char SEPARATOR = '/';
#endif

bool exists(const std::string & path)
{
	return !path.empty() && zh_access(path.c_str(), F_OK) == 0;
}

}  // namespace

void InstallFallback_Set_Root(const std::string & folder)
{
	theRoot = folder;
}

const std::string & InstallFallback_Root()
{
	return theRoot;
}

bool InstallFallback_Is_Relative(const char * path)
{
	if (path == NULL) {
		return false;
	}
	if (path[0] == '\\' || path[0] == '/') {
		return false;
	}
	// a drive: "C:\..." and "C:..." alike
	if (path[0] != 0 && path[1] == ':') {
		return false;
	}
	return true;
}

std::string InstallFallback_Join(const std::string & folder, const std::string & name)
{
	if (folder.empty()) {
		return name;
	}
	if (name.empty()) {
		return folder;
	}
	const char last = folder[folder.size() - 1];
	if (last == '\\' || last == '/') {
		return folder + name;
	}
	return folder + SEPARATOR + name;
}

std::string InstallFallback_Resolve(const char * path)
{
	if (path == NULL) {
		return std::string();
	}
	if (theRoot.empty() || path[0] == 0 || !InstallFallback_Is_Relative(path) || exists(path)) {
		return path;
	}
	const std::string under_root = InstallFallback_Join(theRoot, path);
	return exists(under_root) ? under_root : std::string(path);
}
