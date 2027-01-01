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

// zhio.cpp: the zh_* calls (zhio.h).  Each refuses a relative write (fileroots.h), finds where a read
// comes from, and then makes the C runtime call it names.

#include "zhio.h"
#include "fileroots.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include <string>

#if defined(_WIN32)

#include <direct.h>
#include <io.h>

FILE * zh_fopen(const char * path, const char * mode)
{
	const bool writes = mode != NULL && (mode[0] == 'w' || mode[0] == 'a' || strchr(mode, '+') != NULL);
	if (writes) {
		return FileRoots_Refuses_Write(path, "write") ? NULL : fopen(path, mode);
	}
	return fopen(FileRoots_Read_Path(path).c_str(), mode);
}

int zh_open(const char * path, int flags, int permissions)
{
	if ((flags & (_O_CREAT | _O_WRONLY | _O_RDWR | _O_TRUNC | _O_APPEND)) != 0) {
		return FileRoots_Refuses_Write(path, "write") ? -1 : _open(path, flags, permissions);
	}
	return _open(FileRoots_Read_Path(path).c_str(), flags, permissions);
}

int zh_access(const char * path, int mode)
{
	return _access(FileRoots_Read_Path(path).c_str(), mode);
}

int zh_remove(const char * path)
{
	return FileRoots_Refuses_Write(path, "remove") ? -1 : remove(path);
}

int zh_unlink(const char * path)
{
	return FileRoots_Refuses_Write(path, "delete") ? -1 : _unlink(path);
}

int zh_rename(const char * from, const char * to)
{
	if (FileRoots_Refuses_Write(from, "rename") || FileRoots_Refuses_Write(to, "rename onto")) {
		return -1;
	}
	return rename(from, to);
}

int zh_mkdir(const char * path)
{
	return FileRoots_Refuses_Write(path, "create the directory") ? -1 : _mkdir(path);
}

int zh_stat(const char * path, struct stat * status)
{
	return stat(FileRoots_Read_Path(path).c_str(), status);
}

#else

#include "posixpath.h"

#include <unistd.h>

namespace {

std::string parent_of(const std::string & real_path)
{
	const size_t slash = real_path.rfind('/');
	if (slash == std::string::npos) return "";
	if (slash == 0) return "/";
	return real_path.substr(0, slash);
}

bool resolve_or_fail(const char * path, PosixPathIntent intent, std::string & real)
{
	if (PosixPath_Resolve(path, intent, real)) {
		return true;
	}
	errno = ENOENT;
	return false;
}

void forget_parent(const std::string & real)
{
	PosixPath_Forget_Directory(parent_of(real).c_str());
}

} // namespace

FILE * zh_fopen(const char * path, const char * mode)
{
	const bool creates = mode != NULL && (mode[0] == 'w' || mode[0] == 'a');
	const bool writes = mode != NULL && strchr(mode, '+') != NULL;
	if ((creates || writes) && FileRoots_Refuses_Write(path, "write")) {
		return NULL;
	}
	std::string real;
	if (!resolve_or_fail(path, creates ? POSIX_PATH_CREATE_LEAF : POSIX_PATH_EXISTING, real)) {
		return NULL;
	}
	FILE * file = fopen(real.c_str(), mode);
	if (file != NULL && creates) {
		forget_parent(real);
	}
	return file;
}

int zh_open(const char * path, int flags, int permissions)
{
	const bool creates = (flags & O_CREAT) != 0;
	const bool writes = (flags & (O_WRONLY | O_RDWR | O_TRUNC | O_APPEND)) != 0;
	if ((creates || writes) && FileRoots_Refuses_Write(path, "write")) {
		return -1;
	}
	std::string real;
	if (!resolve_or_fail(path, creates ? POSIX_PATH_CREATE_LEAF : POSIX_PATH_EXISTING, real)) {
		return -1;
	}
	const int handle = open(real.c_str(), flags, permissions);
	if (handle >= 0 && creates) {
		forget_parent(real);
	}
	return handle;
}

int zh_access(const char * path, int mode)
{
	std::string real;
	if (!resolve_or_fail(path, POSIX_PATH_EXISTING, real)) {
		return -1;
	}
	return access(real.c_str(), mode);
}

int zh_remove(const char * path)
{
	if (FileRoots_Refuses_Write(path, "remove")) {
		return -1;
	}
	std::string real;
	if (!resolve_or_fail(path, POSIX_PATH_EXISTING, real)) {
		return -1;
	}
	const int result = remove(real.c_str());
	if (result == 0) {
		forget_parent(real);
	}
	return result;
}

int zh_unlink(const char * path)
{
	if (FileRoots_Refuses_Write(path, "delete")) {
		return -1;
	}
	std::string real;
	if (!resolve_or_fail(path, POSIX_PATH_EXISTING, real)) {
		return -1;
	}
	const int result = unlink(real.c_str());
	if (result == 0) {
		forget_parent(real);
	}
	return result;
}

int zh_rename(const char * from, const char * to)
{
	if (FileRoots_Refuses_Write(from, "rename") || FileRoots_Refuses_Write(to, "rename onto")) {
		return -1;
	}
	std::string real_from, real_to;
	if (!resolve_or_fail(from, POSIX_PATH_EXISTING, real_from) || !resolve_or_fail(to, POSIX_PATH_CREATE_LEAF, real_to)) {
		return -1;
	}
	const int result = rename(real_from.c_str(), real_to.c_str());
	if (result == 0) {
		forget_parent(real_from);
		forget_parent(real_to);
	}
	return result;
}

int zh_mkdir(const char * path)
{
	if (FileRoots_Refuses_Write(path, "create the directory")) {
		return -1;
	}
	std::string real;
	if (!resolve_or_fail(path, POSIX_PATH_CREATE_LEAF, real)) {
		return -1;
	}
	const int result = mkdir(real.c_str(), 0777);
	if (result == 0) {
		forget_parent(real);
	}
	return result;
}

int zh_stat(const char * path, struct stat * status)
{
	std::string real;
	if (!resolve_or_fail(path, POSIX_PATH_EXISTING, real)) {
		return -1;
	}
	return stat(real.c_str(), status);
}

int zh_read_text(int handle, void * buffer, unsigned bytes)
{
	const ssize_t got = read(handle, buffer, bytes);
	if (got <= 0) {
		return (int)got;
	}
	char * in = (char *)buffer;
	char * out = in;
	for (ssize_t i = 0; i < got; ++i) {
		if (in[i] != '\r') {
			*out++ = in[i];
		}
		else if (i + 1 < got) {
			if (in[i + 1] == '\n') ++i;
			*out++ = in[i];
		}
		else {
			char next;
			const ssize_t peeked = read(handle, &next, 1);
			if (peeked == 1 && next == '\n') {
				*out++ = '\n';
			}
			else {
				*out++ = '\r';
				if (peeked == 1) lseek(handle, -1, SEEK_CUR);
			}
		}
	}
	return (int)(out - in);
}

#endif
