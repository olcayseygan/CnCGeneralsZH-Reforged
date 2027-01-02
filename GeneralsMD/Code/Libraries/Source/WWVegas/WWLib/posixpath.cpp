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

// The engine's paths, resolved against a POSIX file system.  posixpath.h says what and why; the zh_*
// calls built on it are zhio.cpp's, and the roots and the write rule fileroots.cpp's.

#include "posixpath.h"
#include "fileroots.h"
#include "wwdebug.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {

// One directory's entries, keyed by their ASCII-folded names, each key's spellings in byte order.
struct Listing
{
	struct timespec modified;
	std::map<std::string, std::vector<std::string> > by_folded;
};

// Every lookup takes this: Miles opens streams from its service thread through the file system, so
// lookups arrive from more than one thread.
std::mutex g_lock;

// The caches are built on first use rather than at file scope.  Files are opened before main: a
// static constructor that allocates starts the engine's memory manager (GameMemory.h), which looks
// for its pool-size file through zh_fopen, and that can happen before this file's own statics are
// constructed - a file-scope map there was used unconstructed, and then emptied when its constructor
// did run.  (g_lock is a std::mutex, whose constructor is constexpr: it is ready before any code runs.)
std::map<std::string, Listing> & listings()	// by real directory; "" is the current directory
{
	static std::map<std::string, Listing> s_listings;
	return s_listings;
}

std::set<std::string> & reported()			// ambiguities already logged, by directory and folded name
{
	static std::set<std::string> s_reported;
	return s_reported;
}

bool is_separator(char c)
{
	return c == '\\' || c == '/';
}

// ASCII only, as the engine's own nocase comparisons are.  A byte above 0x7F compares as itself.
std::string fold(const std::string & name)
{
	std::string folded(name);
	for (size_t i = 0; i < folded.size(); ++i) {
		if (folded[i] >= 'A' && folded[i] <= 'Z') folded[i] = (char)(folded[i] - 'A' + 'a');
	}
	return folded;
}

std::string join(const std::string & directory, const std::string & name)
{
	if (directory.empty()) return name;
	if (directory == "/") return "/" + name;
	return directory + "/" + name;
}

bool modification_time(const std::string & directory, struct timespec & modified)
{
	struct stat status;
	if (stat(directory.empty() ? "." : directory.c_str(), &status) != 0 || !S_ISDIR(status.st_mode)) {
		return false;
	}
#if defined(__APPLE__)
	modified = status.st_mtimespec;
#else
	modified = status.st_mtim;
#endif
	return true;
}

// The listing of a directory, read again only when its modification time has moved.  Called with
// g_lock held.  NULL when the directory cannot be read.
const Listing * listing_of(const std::string & directory)
{
	struct timespec now;
	if (!modification_time(directory, now)) {
		return NULL;
	}
	std::map<std::string, Listing>::iterator cached = listings().find(directory);
	if (cached != listings().end() && cached->second.modified.tv_sec == now.tv_sec
		&& cached->second.modified.tv_nsec == now.tv_nsec) {
		return &cached->second;
	}

	DIR * handle = opendir(directory.empty() ? "." : directory.c_str());
	if (handle == NULL) {
		return NULL;
	}
	Listing fresh;
	fresh.modified = now;
	while (struct dirent * entry = readdir(handle)) {
		const std::string name = entry->d_name;
		if (name == "." || name == "..") continue;
		fresh.by_folded[fold(name)].push_back(name);
	}
	closedir(handle);
	for (std::map<std::string, std::vector<std::string> >::iterator it = fresh.by_folded.begin(); it != fresh.by_folded.end(); ++it) {
		std::sort(it->second.begin(), it->second.end());
	}
	Listing & stored = listings()[directory];
	stored = fresh;
	return &stored;
}

// The spelling on disk of one component, matched without regard to case.  Empty when there is none.
std::string match_in(const std::string & directory, const std::string & component)
{
	std::lock_guard<std::mutex> guard(g_lock);
	const Listing * listing = listing_of(directory);
	if (listing == NULL) {
		return std::string();
	}
	const std::string folded = fold(component);
	std::map<std::string, std::vector<std::string> >::const_iterator found = listing->by_folded.find(folded);
	if (found == listing->by_folded.end()) {
		return std::string();
	}
	// D2: an exact spelling would have been found by the caller's own stat, so this is the case where
	// none exists; byte order decides, and it is said once.
	if (found->second.size() > 1 && reported().insert(directory + "/" + folded).second) {
		WWDEBUG_WARNING(("PosixPath: \"%s\" matches %u names in \"%s\" that differ only in case; using \"%s\"\n",
			component.c_str(), (unsigned)found->second.size(), directory.empty() ? "." : directory.c_str(),
			found->second[0].c_str()));
	}
	return found->second[0];
}

} // namespace

namespace {

// One resolution from `start` ("" the current directory, "/" for an absolute path, or a root).
bool resolve_from(const std::string & start, const std::vector<std::string> & components, PosixPathIntent intent,
	std::string & real_path)
{
	std::string current = start;
	bool missing = false;	// once one component is missing, none after it can exist
	for (size_t i = 0; i < components.size(); ++i) {
		const std::string & name = components[i];
		const bool last = i + 1 == components.size();
		if (name == ".") {
			continue;
		}
		if (missing || name == "..") {
			current = join(current, name);
			continue;
		}
		const std::string exact = join(current, name);
		struct stat status;
		if (lstat(exact.c_str(), &status) == 0) {
			current = exact;
			continue;
		}
		const std::string on_disk = match_in(current, name);
		if (!on_disk.empty()) {
			current = join(current, on_disk);
			continue;
		}
		if (intent == POSIX_PATH_EXISTING || (intent == POSIX_PATH_CREATE_LEAF && !last)) {
			return false;
		}
		missing = true;
		current = exact;
	}
	real_path = current.empty() ? "." : current;
	return true;
}

bool split_components(const char * engine_path, std::vector<std::string> & components)
{
	if (engine_path == NULL || engine_path[0] == '\0') {
		return false;
	}
	// A UNC path, and a drive letter: Windows spellings no POSIX file system has.
	if (is_separator(engine_path[0]) && is_separator(engine_path[1])) {
		return false;
	}
	if (((engine_path[0] >= 'A' && engine_path[0] <= 'Z') || (engine_path[0] >= 'a' && engine_path[0] <= 'z'))
		&& engine_path[1] == ':') {
		return false;
	}
	std::string component;
	for (const char * at = engine_path; ; ++at) {
		if (*at == '\0' || is_separator(*at)) {
			if (!component.empty()) components.push_back(component);
			component.clear();
			if (*at == '\0') break;
		}
		else {
			component += *at;
		}
	}
	return true;
}

} // namespace

bool PosixPath_Resolve(const char * engine_path, PosixPathIntent intent, std::string & real_path)
{
	real_path.clear();
	std::vector<std::string> components;
	if (!split_components(engine_path, components)) {
		return false;
	}
	if (is_separator(engine_path[0])) {
		return resolve_from("/", components, intent, real_path);
	}
	// P1: a relative path that is only read is looked for in each root in order (fileroots.h)
	const std::vector<std::string> roots = FileRoots_Roots();
	if (intent == POSIX_PATH_EXISTING) {
		for (size_t i = 0; i < roots.size(); ++i) {
			if (resolve_from(roots[i], components, POSIX_PATH_EXISTING, real_path)) {
				return true;
			}
		}
		return false;
	}
	// One to create, in the last root, the install.  The zh_* calls let no relative write get this far.
	return resolve_from(roots.back(), components, intent, real_path);
}

void PosixPath_Forget_Directory(const char * real_directory)
{
	std::lock_guard<std::mutex> guard(g_lock);
	listings().erase(real_directory != NULL && strcmp(real_directory, ".") != 0 ? real_directory : "");
}

void PosixPath_Forget_All()
{
	std::lock_guard<std::mutex> guard(g_lock);
	listings().clear();
	reported().clear();
}

// ---- listing, as Win32LocalFileSystem lists ------------------------------------------------------

namespace {

char fold_char(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// '*' and '?' over the whole name, ASCII case folded.  Iterative, with one backtrack point for the
// last '*', which is exact for patterns with only '*' and '?'.
bool glob_matches(const char * pattern, const char * name)
{
	const char * star = NULL;
	const char * resume = NULL;
	while (*name != '\0') {
		if (*pattern == '*') {
			star = pattern++;
			resume = name;
		}
		else if (*pattern == '?' || (*pattern != '\0' && fold_char(*pattern) == fold_char(*name))) {
			++pattern;
			++name;
		}
		else if (star != NULL) {
			pattern = star + 1;
			name = ++resume;
		}
		else {
			return false;
		}
	}
	while (*pattern == '*') ++pattern;
	return *pattern == '\0';
}

struct Entry
{
	std::string name;
	bool directory;
};

// A directory's entries, less "." and "..", in byte order.  Empty when it cannot be read.
std::vector<Entry> entries_of(const std::string & real_directory)
{
	std::vector<Entry> entries;
	DIR * handle = opendir(real_directory.empty() ? "." : real_directory.c_str());
	if (handle == NULL) {
		return entries;
	}
	while (struct dirent * found = readdir(handle)) {
		Entry entry;
		entry.name = found->d_name;
		if (entry.name == "." || entry.name == "..") continue;
		struct stat status;
		const std::string path = join(real_directory, entry.name);
		entry.directory = stat(path.c_str(), &status) == 0 && S_ISDIR(status.st_mode);
		entries.push_back(entry);
	}
	closedir(handle);
	std::sort(entries.begin(), entries.end(), [](const Entry & a, const Entry & b) { return a.name < b.name; });
	return entries;
}

// "a\b\*.ini" -> directory "a\b", pattern "*.ini".  With no separator, the directory is empty.
void split_search(const std::string & search, std::string & directory, std::string & pattern)
{
	size_t last = std::string::npos;
	for (size_t i = 0; i < search.size(); ++i) {
		if (is_separator(search[i])) last = i;
	}
	if (last == std::string::npos) {
		directory.clear();
		pattern = search;
	}
	else {
		directory = search.substr(0, last + 1);
		pattern = search.substr(last + 1);
	}
}

// A directory's entries in every root that has it (P1): an absolute directory in itself, a relative one
// in each root in order (fileroots.h), merged by name without regard to case across roots (a name an
// earlier root has is that root's), then byte order.  With one root it is entries_of, unchanged.
std::vector<Entry> merged_entries_of(const std::string & engine_directory)
{
	std::vector<std::string> components;
	if (!engine_directory.empty() && !split_components(engine_directory.c_str(), components)) {
		return std::vector<Entry>();
	}
	const bool absolute = !engine_directory.empty() && is_separator(engine_directory[0]);
	const std::vector<std::string> starts = absolute ? std::vector<std::string>(1, "/") : FileRoots_Roots();
	std::vector<Entry> merged;
	std::set<std::string> seen;
	for (size_t r = 0; r < starts.size(); ++r) {
		std::string real;
		if (engine_directory.empty()) {
			real = starts[r];
		}
		else if (!resolve_from(starts[r], components, POSIX_PATH_EXISTING, real)) {
			continue;		// this root has no such directory: FindFirstFile would find nothing in it
		}
		if (real == ".") real.clear();
		// A name an earlier root holds is that root's; within one root every entry stays, as with one
		// root (a case-sensitive volume can hold two names that differ only in case)
		const std::vector<Entry> entries = entries_of(real);
		std::set<std::string> here;
		for (size_t i = 0; i < entries.size(); ++i) {
			const std::string folded = fold(entries[i].name);
			if (seen.count(folded) == 0) {
				merged.push_back(entries[i]);
				here.insert(folded);
			}
		}
		seen.insert(here.begin(), here.end());
	}
	if (starts.size() > 1) {
		std::sort(merged.begin(), merged.end(), [](const Entry & a, const Entry & b) { return a.name < b.name; });
	}
	return merged;
}

} // namespace

bool PosixPath_Matches_Pattern(const char * pattern, const char * name)
{
	if (pattern == NULL || name == NULL || pattern[0] == '\0') {
		return false;
	}
	if (strcmp(pattern, "*.*") == 0) {
		return true;
	}
	if (strcmp(pattern, "*.") == 0) {
		return strchr(name, '.') == NULL;
	}
	return glob_matches(pattern, name);
}

void PosixPath_List_Like_Win32(const std::string & current_directory, const std::string & original_directory,
	const std::string & search_name, bool search_subdirectories, std::vector<std::string> & found)
{
	std::string directory, pattern;
	split_search(original_directory + current_directory + search_name, directory, pattern);
	{
		const std::vector<Entry> entries = merged_entries_of(directory);
		for (size_t i = 0; i < entries.size(); ++i) {
			if (!entries[i].directory && PosixPath_Matches_Pattern(pattern.c_str(), entries[i].name.c_str())) {
				found.push_back(original_directory + current_directory + entries[i].name);
			}
		}
	}

	if (!search_subdirectories) {
		return;
	}
	split_search(original_directory + current_directory + "*.", directory, pattern);
	const std::vector<Entry> entries = merged_entries_of(directory);
	for (size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].directory && PosixPath_Matches_Pattern(pattern.c_str(), entries[i].name.c_str())) {
			PosixPath_List_Like_Win32(current_directory + entries[i].name + '\\', original_directory, search_name,
				search_subdirectories, found);
		}
	}
}
