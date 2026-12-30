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
 * installfallback.h: the Zero Hour folder a generals.exe outside it reads the game from.
 *
 * Built in a temporary folder: a build's folder with its own copy of one file, a Zero Hour folder and a
 * folder that is not Zero Hour.  The working directory is the build's, as WinMain leaves it.  Where the
 * Zero Hour folder is found is test_install_root's.
 *
 * What it cannot see: the engine's readers that go through InstallFallback_Resolve (Win32LocalFileSystem,
 * the Bink player, the cursors, the splash).
 */

#include "test_harness.h"

#include "installfallback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#include <process.h>
#define make_folder(path) _mkdir(path)
#define change_folder(path) _chdir(path)
#define process_id() _getpid()
static const char SEP = '\\';
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_folder(path) mkdir((path), 0777)
#define change_folder(path) chdir(path)
#define process_id() getpid()
static const char SEP = '/';
#endif

namespace {

std::string s_base;
std::string s_previous_folder;

std::string at(const std::string & relative)
{
	std::string path = s_base;
	path += SEP;
	for (size_t i = 0; i < relative.size(); ++i) {
		path += (relative[i] == '/') ? SEP : relative[i];
	}
	return path;
}

void folder(const std::string & path)
{
	std::string partial;
	for (size_t i = 0; i < path.size(); ++i) {
		partial += path[i];
		if ((path[i] == SEP && i > 0 && path[i - 1] != ':') || i + 1 == path.size()) {
			make_folder(partial.c_str());
		}
	}
}

void file(const std::string & path, const char * text = "x")
{
	folder(path.substr(0, path.rfind(SEP)));
	FILE * f = fopen(path.c_str(), "wb");
	if (f != NULL) {
		fputs(text, f);
		fclose(f);
	}
}

std::string read(const std::string & path)
{
	FILE * f = fopen(path.c_str(), "rb");
	if (f == NULL) {
		return std::string();
	}
	char buffer[64];
	const size_t got = fread(buffer, 1, sizeof(buffer), f);
	fclose(f);
	return std::string(buffer, got);
}

void build()
{
	if (!s_base.empty()) {
		return;
	}
	const char * temp = getenv("TEMP");
	if (temp == NULL || *temp == 0) {
		temp = getenv("TMPDIR");
	}
	if (temp == NULL || *temp == 0) {
		temp = "/tmp";
	}
	s_base = temp;
	while (!s_base.empty() && (s_base[s_base.size() - 1] == '/' || s_base[s_base.size() - 1] == '\\')) {
		s_base.erase(s_base.size() - 1);
	}
	char unique[64];
	snprintf(unique, sizeof(unique), "%ctest_install_fallback_%d", SEP, (int)process_id());
	s_base += unique;
	folder(s_base);

	file(at("build/generals.exe"));
	file(at("build/Shared.ini"), "build");					// both folders have it: the build's wins
	file(at("build/Data/Cursors/Own.ani"));
	file(at("zh/INIZH.big"), "zh");
	file(at("zh/Shared.ini"), "zh");
	file(at("zh/Data/Movies/Intro.bik"), "movie");			// only the install has it
	file(at("notzh/readme.txt"));

}

// Into the build's folder, as WinMain leaves the working directory, and back out after.
void enter_build()
{
	build();
	char previous[4096];
#if defined(_WIN32)
	s_previous_folder = _getcwd(previous, sizeof(previous)) != NULL ? previous : "";
#else
	s_previous_folder = getcwd(previous, sizeof(previous)) != NULL ? previous : "";
#endif
	change_folder(at("build").c_str());
}

void leave_build()
{
	InstallFallback_Set_Root(std::string());
	if (!s_previous_folder.empty()) {
		change_folder(s_previous_folder.c_str());
	}
}

std::string sub(const char * a, const char * b)
{
	return std::string(a) + SEP + b;
}

}  // namespace

TEST(install_fallback_tells_a_relative_path_from_one_that_names_its_place)
{
	CHECK(InstallFallback_Is_Relative("INIZH.big"));
	CHECK(InstallFallback_Is_Relative("Data\\INI\\GameData.ini"));
	CHECK(InstallFallback_Is_Relative("ZH_Generals\\Textures.big"));
	CHECK(InstallFallback_Is_Relative("..\\Command & Conquer Generals\\Textures.big"));
	CHECK(InstallFallback_Is_Relative(""));
	CHECK(!InstallFallback_Is_Relative("C:\\Games\\INIZH.big"));
	CHECK(!InstallFallback_Is_Relative("c:INIZH.big"));
	CHECK(!InstallFallback_Is_Relative("\\\\server\\share\\INIZH.big"));
	CHECK(!InstallFallback_Is_Relative("\\INIZH.big"));
	CHECK(!InstallFallback_Is_Relative("/Users/me/INIZH.big"));
	CHECK(!InstallFallback_Is_Relative(NULL));
}

TEST(install_fallback_joins_with_one_separator)
{
	CHECK_STR(InstallFallback_Join("a", "b").c_str(), sub("a", "b").c_str());
	CHECK_STR(InstallFallback_Join("a\\", "b").c_str(), "a\\b");
	CHECK_STR(InstallFallback_Join("a/", "b").c_str(), "a/b");
	CHECK_STR(InstallFallback_Join("", "b").c_str(), "b");
	CHECK_STR(InstallFallback_Join("a", "").c_str(), "a");
}

TEST(install_fallback_without_a_root_hands_every_path_back)
{
	enter_build();
	CHECK(InstallFallback_Root().empty());
	CHECK_STR(InstallFallback_Resolve("INIZH.big").c_str(), "INIZH.big");
	CHECK_STR(InstallFallback_Resolve("Shared.ini").c_str(), "Shared.ini");
	leave_build();
}

TEST(install_fallback_reads_what_only_the_install_has_from_the_install)
{
	enter_build();
	InstallFallback_Set_Root(at("zh"));

	// only the install has it: the install's
	CHECK_STR(InstallFallback_Resolve("INIZH.big").c_str(), (at("zh") + SEP + "INIZH.big").c_str());
	const std::string movie = sub(sub("Data", "Movies").c_str(), "Intro.bik");
	CHECK_STR(InstallFallback_Resolve(movie.c_str()).c_str(), (at("zh") + SEP + movie).c_str());
	CHECK_STR(read(InstallFallback_Resolve(movie.c_str())).c_str(), "movie");

	// both have it: the build's, as where a launcher copied the build's files over the install
	CHECK_STR(InstallFallback_Resolve("Shared.ini").c_str(), "Shared.ini");
	CHECK_STR(read(InstallFallback_Resolve("Shared.ini")).c_str(), "build");
	const std::string cursor = sub(sub("Data", "Cursors").c_str(), "Own.ani");
	CHECK_STR(InstallFallback_Resolve(cursor.c_str()).c_str(), cursor.c_str());

	// neither: unchanged, so the caller fails as it always did
	CHECK_STR(InstallFallback_Resolve("Missing.big").c_str(), "Missing.big");

	// a path that names its own place is never moved
	const std::string absolute = at("notzh") + SEP + "INIZH.big";
	CHECK_STR(InstallFallback_Resolve(absolute.c_str()).c_str(), absolute.c_str());
	leave_build();
}
