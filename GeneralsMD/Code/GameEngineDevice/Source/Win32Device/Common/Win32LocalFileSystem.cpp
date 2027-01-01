/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////// Win32LocalFileSystem.cpp /////////////////////////
// Bryan Cleveland, August 2002
////////////////////////////////////////////////////////////

#include <windows.h>
#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/PerfTimer.h"
#include "Win32Device/Common/Win32LocalFileSystem.h"
#include "Win32Device/Common/Win32LocalFile.h"
#include <io.h>
#include "fileroots.h"	// the roots a relative path is read from, none of them ever written

Win32LocalFileSystem::Win32LocalFileSystem() : LocalFileSystem() 
{
}

Win32LocalFileSystem::~Win32LocalFileSystem() {
}

//DECLARE_PERF_TIMER(Win32LocalFileSystem_openFile)
File * Win32LocalFileSystem::openFile(const Char *filename, Int access /* = 0 */) 
{
	//USE_PERF_TIMER(Win32LocalFileSystem_openFile)

	// sanity check
	if (strlen(filename) <= 0) {
		return NULL;
	}
	// A relative write would write one of the roots (fileroots.h).
	if ((access & File::WRITE) && FileRoots_Refuses_Write(filename, "write")) {
		return NULL;
	}

	Win32LocalFile *file = newInstance( Win32LocalFile );

	if (access & File::WRITE) {
		// if opening the file for writing, we need to make sure the directory is there
		// before we try to create the file.
		AsciiString string;
		string = filename;
		AsciiString token;
		AsciiString dirName;
		string.nextToken(&token, "\\/");
		dirName = token;
		while ((token.find('.') == NULL) || (string.find('.') != NULL)) {
			createDirectory(dirName);
			string.nextToken(&token, "\\/");
			dirName.concat('\\');
			dirName.concat(token);
		}
	}

	// A read comes from the first root that has the file, the exe's folder before the install
	// (fileroots.h).  A write is absolute by now, and goes where it names.
	const std::string resolved = (access & File::WRITE) ? std::string(filename) : FileRoots_Read_Path(filename);
	if (file->open(resolved.c_str(), access) == FALSE) {
		file->close();
		file->deleteInstance();
		file = NULL;
	} else {
		file->deleteOnClose();
	}

// this will also need to play nice with the STREAMING type that I added, if we ever enable this

// srj sez: this speeds up INI loading, but makes BIG files unusable. 
// don't enable it without further tweaking.
//
// unless you like running really slowly.
//	if (!(access&File::WRITE)) {
//		// Return a ramfile.
//		RAMFile *ramFile = newInstance( RAMFile );
//		if (ramFile->open(file)) {
//			file->close(); // is deleteonclose, so should delete.
//			ramFile->deleteOnClose();
//			return ramFile;
//		}	else {
//			ramFile->close();
//			ramFile->deleteInstance();
//		}
//	}

	return file;
}

void Win32LocalFileSystem::update() 
{
}

void Win32LocalFileSystem::init() 
{
}

void Win32LocalFileSystem::reset() 
{
}

//DECLARE_PERF_TIMER(Win32LocalFileSystem_doesFileExist)
Bool Win32LocalFileSystem::doesFileExist(const Char *filename) const
{
	//USE_PERF_TIMER(Win32LocalFileSystem_doesFileExist)
	if (access(FileRoots_Read_Path(filename).c_str(), 0) == 0) {
		return TRUE;
	}
	return FALSE;
}

// The files under `disk` + originalDirectory + currentDirectory, listed by originalDirectory +
// currentDirectory + their name: `disk` is a root's folder, or "" for the working directory, and the
// names are the same for every root, so each resolves as openFile does.
static void collectFileList(const AsciiString& disk, const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList & filenameList, Bool searchSubdirectories)
{
	HANDLE fileHandle = NULL;
	WIN32_FIND_DATA findData;

	AsciiString asciisearch;
	asciisearch = disk;
	asciisearch.concat(originalDirectory);
	asciisearch.concat(currentDirectory);
	asciisearch.concat(searchName);

	Bool done = FALSE;

	fileHandle = FindFirstFile(asciisearch.str(), &findData);
	done = (fileHandle == INVALID_HANDLE_VALUE);

	while (!done)	{
		if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
				(strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))) {
			// if we haven't already, add this filename to the list.
				// a stl set should only allow one copy of each filename
				AsciiString newFilename;
				newFilename = originalDirectory;
				newFilename.concat(currentDirectory);
				newFilename.concat(findData.cFileName);
				if (filenameList.find(newFilename) == filenameList.end()) {
					filenameList.insert(newFilename);
				}
		}

		done = (FindNextFile(fileHandle, &findData) == 0);
	}
	if (fileHandle != INVALID_HANDLE_VALUE) {
		FindClose(fileHandle);
	}

	if (searchSubdirectories) {
		AsciiString subdirsearch;
		subdirsearch = disk;
		subdirsearch.concat(originalDirectory);
		subdirsearch.concat(currentDirectory);
		subdirsearch.concat("*.");
		fileHandle = FindFirstFile(subdirsearch.str(), &findData);
		done = fileHandle == INVALID_HANDLE_VALUE;

		while (!done) {
			if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
					(strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))) {

					AsciiString tempsearchstr;
					tempsearchstr.concat(currentDirectory);
					tempsearchstr.concat(findData.cFileName);
					tempsearchstr.concat('\\');
					
					// recursively add files in subdirectories if required.
					collectFileList(disk, tempsearchstr, originalDirectory, searchName, filenameList, searchSubdirectories);
			}

			done = (FindNextFile(fileHandle, &findData) == 0);
		}

		if (fileHandle != INVALID_HANDLE_VALUE) {
			FindClose(fileHandle);
		}
	}
}

void Win32LocalFileSystem::getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList & filenameList, Bool searchSubdirectories) const
{
	// A relative folder is every root's, in order (fileroots.h), listed as one folder holding all of
	// their files: the set keeps one entry per name, and openFile reads the first root's copy of a name
	// more than one root has.  An absolute folder is its own.
	AsciiString relative = originalDirectory;
	relative.concat(currentDirectory);
	if (!FileRoots_Is_Relative(relative.str())) {
		collectFileList(AsciiString::TheEmptyString, currentDirectory, originalDirectory, searchName, filenameList, searchSubdirectories);
		return;
	}
	const std::vector<std::string> roots = FileRoots_Roots();
	for (size_t i = 0; i < roots.size(); ++i) {
		AsciiString disk = roots[i].c_str();
		if (!disk.isEmpty() && !disk.endsWith("\\") && !disk.endsWith("/")) {
			disk.concat('\\');
		}
		collectFileList(disk, currentDirectory, originalDirectory, searchName, filenameList, searchSubdirectories);
	}
}

Bool Win32LocalFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo) const 
{
	WIN32_FIND_DATA findData;
	HANDLE findHandle = NULL;
	findHandle = FindFirstFile(FileRoots_Read_Path(filename.str()).c_str(), &findData);

	if (findHandle == INVALID_HANDLE_VALUE) {
		return FALSE;
	}

	fileInfo->timestampHigh = findData.ftLastWriteTime.dwHighDateTime;
	fileInfo->timestampLow = findData.ftLastWriteTime.dwLowDateTime;
	fileInfo->sizeHigh = findData.nFileSizeHigh;
	fileInfo->sizeLow = findData.nFileSizeLow;

	FindClose(findHandle);

	return TRUE;
}

Bool Win32LocalFileSystem::createDirectory(AsciiString directory) 
{
	if ((directory.getLength() > 0) && (directory.getLength() < _MAX_DIR)) {
		if (FileRoots_Refuses_Write(directory.str(), "create the directory")) {
			return FALSE;
		}
		return (CreateDirectory(directory.str(), NULL) != 0);
	}
	return FALSE;
}

// The calls engine code made directly until C1 (decision D3), made here as the sites made them, but
// never to change a relative path (fileroots.h), and reading `from` where a read would.  Nothing runs
// between a call and the return, so GetLastError still holds its reason for the callers that show it:
// ERROR_WRITE_PROTECT for a refused write.

Bool Win32LocalFileSystem::copyFile(const Char *from, const Char *to, Bool failIfExists)
{
	if (FileRoots_Refuses_Write(to, "copy onto")) {
		return FALSE;
	}
	return CopyFileA(FileRoots_Read_Path(from).c_str(), to, failIfExists) != 0;
}

Bool Win32LocalFileSystem::deleteFile(const Char *path)
{
	if (FileRoots_Refuses_Write(path, "delete")) {
		return FALSE;
	}
	return DeleteFileA(path) != 0;
}

Bool Win32LocalFileSystem::moveFileReplacing(const Char *from, const Char *to)
{
	if (FileRoots_Refuses_Write(from, "rename") || FileRoots_Refuses_Write(to, "rename onto")) {
		return FALSE;
	}
	return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
}

// FindFirstFile on directory\searchName, where the sites changed into the directory and searched
// searchName: the same entries in the same order, and the current directory is left alone.
void Win32LocalFileSystem::getFilesInDirectory(const AsciiString& directory, const AsciiString& searchName, std::vector<AsciiString> &names) const
{
	AsciiString search = directory;
	if (!search.isEmpty() && !search.endsWith("\\") && !search.endsWith("/")) {
		search.concat('\\');
	}
	search.concat(searchName);

	WIN32_FIND_DATAA item;
	HANDLE handle = FindFirstFileA(search.str(), &item);
	if (handle == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
			names.push_back(AsciiString(item.cFileName));
		}
	} while (FindNextFileA(handle, &item) != 0);
	FindClose(handle);
}

AsciiString Win32LocalFileSystem::getCurrentDirectory() const
{
	Char directory[_MAX_PATH];
	GetCurrentDirectoryA(_MAX_PATH, directory);
	return AsciiString(directory);
}
