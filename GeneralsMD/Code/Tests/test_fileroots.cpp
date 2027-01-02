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
 * fileroots.h: which root a relative read is answered from, and that no relative path is written.
 *
 * Built in a temporary folder: an overlay with its own copy of one file (a build's folder on Windows, the
 * package's overlay off it), a Zero Hour folder and a folder that is neither.  The roots are the two, the
 * overlay first, as both start-ups set them; the working directory is the neither folder, so a read that
 * used it instead of the roots would be seen.  Where the Zero Hour folder is found is test_install_root's;
 * the case of each component off Windows is test_posixpath's.
 *
 * What it cannot see: the engine's readers that go through FileRoots_Read_Path themselves (the local
 * file systems, RawFileClass, the Bink player, the cursors, the splash, local fonts).
 */

#include "test_harness.h"

#include "fileroots.h"
#include "zhio.h"

#include <errno.h>
#include <fcntl.h>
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
#include <limits.h>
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

bool present(const std::string & path)
{
	FILE * f = fopen(path.c_str(), "rb");
	if (f == NULL) {
		return false;
	}
	fclose(f);
	return true;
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
#if !defined(_WIN32)
	// the overlays are real folders (PosixMain takes realpath of each): $TMPDIR is a link on macOS
	char real[PATH_MAX];
	if (realpath(s_base.c_str(), real) != NULL) {
		s_base = real;
	}
#endif
	char unique[64];
	snprintf(unique, sizeof(unique), "%ctest_fileroots_%d", SEP, (int)process_id());
	s_base += unique;
	folder(s_base);

	file(at("overlay/generals.exe"));
	file(at("overlay/Shared.ini"), "overlay");				// both roots have it: the overlay's wins
	file(at("overlay/Data/Cursors/Own.ani"), "cursor");		// only the overlay has it
	file(at("zh/INIZH.big"), "zh");
	file(at("zh/Shared.ini"), "zh");
	file(at("zh/Data/Movies/Intro.bik"), "movie");			// only the install has it
	file(at("elsewhere/readme.txt"), "readme");
}

// The roots, the overlay first when there is one, and the working directory in neither; back out after.
void enter_install(bool with_overlay)
{
	build();
	char previous[4096];
#if defined(_WIN32)
	s_previous_folder = _getcwd(previous, sizeof(previous)) != NULL ? previous : "";
#else
	s_previous_folder = getcwd(previous, sizeof(previous)) != NULL ? previous : "";
#endif
	change_folder(at("elsewhere").c_str());
	std::vector<std::string> roots;
	if (with_overlay) {
		roots.push_back(at("overlay"));
	}
	roots.push_back(at("zh"));
	FileRoots_Set_Roots(roots);
}

void leave_install()
{
	FileRoots_Set_Roots(std::vector<std::string>());
	if (!s_previous_folder.empty()) {
		change_folder(s_previous_folder.c_str());
	}
}

std::string sub(const char * a, const char * b)
{
	return std::string(a) + SEP + b;
}

}  // namespace

TEST(file_roots_tell_a_relative_path_from_one_that_names_its_place)
{
	CHECK(FileRoots_Is_Relative("INIZH.big"));
	CHECK(FileRoots_Is_Relative("Data\\INI\\GameData.ini"));
	CHECK(FileRoots_Is_Relative("ZH_Generals\\Textures.big"));
	CHECK(FileRoots_Is_Relative("..\\Command & Conquer Generals\\Textures.big"));
	CHECK(FileRoots_Is_Relative(""));
	CHECK(!FileRoots_Is_Relative("C:\\Games\\INIZH.big"));
	CHECK(!FileRoots_Is_Relative("c:INIZH.big"));
	CHECK(!FileRoots_Is_Relative("\\\\server\\share\\INIZH.big"));
	CHECK(!FileRoots_Is_Relative("\\INIZH.big"));
	CHECK(!FileRoots_Is_Relative("/Users/me/INIZH.big"));
	CHECK(!FileRoots_Is_Relative(NULL));
}

TEST(file_roots_join_with_one_separator)
{
	CHECK_STR(FileRoots_Join("a", "b").c_str(), sub("a", "b").c_str());
	CHECK_STR(FileRoots_Join("a\\", "b").c_str(), "a\\b");
	CHECK_STR(FileRoots_Join("a/", "b").c_str(), "a/b");
	CHECK_STR(FileRoots_Join("", "b").c_str(), "b");
	CHECK_STR(FileRoots_Join("a", "").c_str(), "a");
}

TEST(file_roots_unset_are_the_working_directory)
{
	FileRoots_Set_Roots(std::vector<std::string>());
	CHECK_EQ((int)FileRoots_Roots().size(), 1);
	CHECK(FileRoots_Roots()[0].empty());
	CHECK_STR(FileRoots_Read_Path("Missing.big").c_str(), "Missing.big");
	CHECK(!FileRoots_Install_Folder().empty());
}

TEST(file_roots_without_an_overlay_read_the_install)
{
	enter_install(false);
	CHECK_EQ((int)FileRoots_Roots().size(), 1);
	CHECK_STR(FileRoots_Install_Folder().c_str(), at("zh").c_str());
	CHECK_STR(FileRoots_Read_Path("INIZH.big").c_str(), FileRoots_Join(at("zh"), "INIZH.big").c_str());
	CHECK_STR(read(FileRoots_Read_Path("Shared.ini")).c_str(), "zh");
	CHECK_STR(FileRoots_Read_Path("Missing.big").c_str(), FileRoots_Join(at("zh"), "Missing.big").c_str());
	// the working directory is no root: what only it holds is not found
	CHECK(present(at("elsewhere/readme.txt")));
	CHECK_STR(read(FileRoots_Read_Path("readme.txt")).c_str(), "");
	CHECK(zh_access("readme.txt", 0) != 0);
	leave_install();
}

TEST(file_roots_read_the_overlay_first_and_the_install_for_the_rest)
{
	enter_install(true);
	CHECK_EQ((int)FileRoots_Roots().size(), 2);
	CHECK_STR(FileRoots_Install_Folder().c_str(), at("zh").c_str());

	// both have it: the overlay's, as where the fork's files were copied over the install
	CHECK_STR(read(FileRoots_Read_Path("Shared.ini")).c_str(), "overlay");
	// only the overlay has it
	const std::string cursor = sub(sub("Data", "Cursors").c_str(), "Own.ani");
	CHECK_STR(FileRoots_Read_Path(cursor.c_str()).c_str(), FileRoots_Join(at("overlay"), cursor).c_str());
	CHECK_STR(read(FileRoots_Read_Path("Data\\Cursors\\Own.ani")).c_str(), "cursor");
	// only the install has it
	CHECK_STR(FileRoots_Read_Path("INIZH.big").c_str(), FileRoots_Join(at("zh"), "INIZH.big").c_str());
	CHECK_STR(read(FileRoots_Read_Path("Data\\Movies\\Intro.bik")).c_str(), "movie");
	// neither: the install's, so the caller fails there
	CHECK_STR(FileRoots_Read_Path("Missing.big").c_str(), FileRoots_Join(at("zh"), "Missing.big").c_str());
	// a path that names its own place sees no overlay
	const std::string absolute = at("elsewhere/readme.txt");
	CHECK_STR(FileRoots_Read_Path(absolute.c_str()).c_str(), absolute.c_str());

	// the zh_* reads see the same roots
	CHECK_EQ(zh_access("Data\\Cursors\\Own.ani", 0), 0);
	struct stat status;
	CHECK_EQ(zh_stat("Shared.ini", &status), 0);
	CHECK_EQ((int)status.st_size, 7);						// "overlay", not "zh"
	FILE * f = zh_fopen("Shared.ini", "rb");
	CHECK(f != NULL);
	if (f != NULL) {
		char buffer[16] = { 0 };
		CHECK_EQ((int)fread(buffer, 1, sizeof(buffer) - 1, f), 7);
		CHECK_STR(buffer, "overlay");
		fclose(f);
	}
	leave_install();
}

TEST(file_roots_never_write_a_relative_path)
{
	enter_install(true);

	CHECK(!FileRoots_Refuses_Write(at("elsewhere/out.txt").c_str(), "write"));
	CHECK(!FileRoots_Refuses_Write("C:\\Games\\x.txt", "write"));
	CHECK(!FileRoots_Refuses_Write(NULL, "write"));
	errno = 0;
	CHECK(FileRoots_Refuses_Write("Shared.ini", "write"));
	CHECK_EQ(errno, EROFS);

	// every relative write through zh_*, into a file only the install has, one both have, and a new one
	errno = 0;
	CHECK(zh_fopen("New.txt", "wb") == NULL);
	CHECK_EQ(errno, EROFS);
	CHECK(zh_fopen("Shared.ini", "r+b") == NULL);
	CHECK(zh_fopen("Shared.ini", "ab") == NULL);
	CHECK(zh_open("INIZH.big", O_WRONLY | O_TRUNC, 0) < 0);
	CHECK(zh_open("PatchAccessTest.txt", O_CREAT | O_RDWR, 0600) < 0);	// the patch check's probe
	CHECK(zh_remove("Shared.ini") != 0);
	CHECK(zh_unlink("Data\\INI\\INIZH.big") != 0);						// GameEngine::init's deletion
	CHECK(zh_unlink("INIZH.big") != 0);
	CHECK(zh_rename("Shared.ini", "Moved.ini") != 0);
	CHECK(zh_rename(at("elsewhere/readme.txt").c_str(), "Moved.txt") != 0);	// onto a relative path
	CHECK(zh_mkdir("Stats") != 0);
	CHECK_STR(read(at("zh/Shared.ini")).c_str(), "zh");
	CHECK_STR(read(at("overlay/Shared.ini")).c_str(), "overlay");
	CHECK_STR(read(at("zh/INIZH.big")).c_str(), "zh");
	CHECK_STR(read(at("elsewhere/readme.txt")).c_str(), "readme");
	CHECK(!present(at("zh/New.txt")) && !present(at("overlay/New.txt")));
	CHECK(!present(at("zh/PatchAccessTest.txt")) && !present(at("overlay/PatchAccessTest.txt")));
	CHECK(!present(at("zh/Moved.ini")) && !present(at("zh/Moved.txt")));
	CHECK(!present(at("elsewhere/New.txt")) && !present(at("elsewhere/Moved.txt")));	// nor the working directory

	// an absolute path - the user data folder - is the engine's deliberate destination
	const std::string out = at("elsewhere/out.txt");
	FILE * f = zh_fopen(out.c_str(), "wb");
	CHECK(f != NULL);
	if (f != NULL) {
		fputs("out", f);
		fclose(f);
	}
	CHECK_STR(read(out).c_str(), "out");
	CHECK_EQ(zh_mkdir(at("elsewhere/Replays").c_str()), 0);
	CHECK_EQ(zh_unlink(out.c_str()), 0);
	CHECK(!present(out));
	leave_install();
}
