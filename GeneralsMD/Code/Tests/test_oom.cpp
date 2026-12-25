/*
**	Copyright 2026 Olcay Seygan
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

#include "test_harness.h"

#include "PreRTS.h"
#include "Common/Debug.h"
#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/StackDump.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#if defined(_WIN32)
#include <direct.h>
#include <process.h>
#include <windows.h>
#endif

TEST(format_system_memory_status_handles_invalid_and_small_buffers)
{
	char buf[ 16 ];
	CHECK_EQ(FormatSystemMemoryStatus(NULL, 64), 0);
	CHECK_EQ(FormatSystemMemoryStatus(buf, 0), 0);
	CHECK_EQ(FormatSystemMemoryStatus(buf, -4), 0);

	memset(buf, 'X', sizeof(buf));
	const int written = FormatSystemMemoryStatus(buf, 12);
#if defined(_WIN32)
	CHECK(written > 0);
	CHECK(written < 12);
	CHECK_EQ(buf[written], '\0');
	CHECK_EQ(buf[12], 'X');
#else
	CHECK_EQ(written, 0);
	CHECK_EQ(buf[0], '\0');
#endif
}

TEST(format_system_memory_status_reports_windows_memory)
{
	char buf[ 256 ];
	const int written = FormatSystemMemoryStatus(buf, (int)sizeof(buf));
#if defined(_WIN32)
	CHECK(written > 0);
	CHECK(written < (int)sizeof(buf));
	const std::string text(buf);
	CHECK(text.find("memory load ") != std::string::npos);
	CHECK(text.find("avail phys ") != std::string::npos);
	CHECK(text.find("avail page file ") != std::string::npos);
	const size_t own = text.find("the game ");
	CHECK(own != std::string::npos);
	CHECK(own != std::string::npos && atoi(text.c_str() + own + strlen("the game ")) > 0);
	CHECK(text.find(" MB") != std::string::npos);
#else
	CHECK_EQ(written, 0);
#endif
}

#if defined(_WIN32)
static std::string read_whole_file(const std::string &path)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return std::string();
	std::string out;
	char chunk[ 512 ];
	size_t n;
	while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0)
		out.append(chunk, n);
	fclose(f);
	return out;
}

static int *const FAULT_ADDRESS = (int *)0x1234;

static void fault_and_recover()
{
	__try
	{
		*(volatile int *)FAULT_ADDRESS = 1;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
	}
}

TEST(a_fault_is_in_the_log_before_any_handler_runs)
{
	const std::string path = "fault_record_probe.txt";
	const HANDLE log = ::CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
	CHECK(log != INVALID_HANDLE_VALUE);
	SetCrashRecordHandle(log);
	InstallFaultRecorder();
	fault_and_recover();
	SetCrashRecordHandle(NULL);
	::CloseHandle(log);

	const std::string text = read_whole_file(path);
	CHECK(text.find("FIRST CHANCE FAULT code 0x00000000C0000005 access 1 of 0x0000000000001234 stack 0x") != std::string::npos);
	CHECK(text.find("EXCEPTION RECORD code 0x00000000C0000005") != std::string::npos);
	remove(path.c_str());
}

TEST(release_crash_out_of_memory_child)
{
	const char *childDir = getenv("ZHR_OOM_CHILD_DIR");
	if (!childDir || !childDir[0])
		return;

	initMemoryManager();
	TheWritableGlobalData = NEW GlobalData;
	ReleaseCrashOutOfMemory("oom_unit_test");
}

TEST(release_crash_out_of_memory_writes_report_and_exits)
{
	// Skip when invoked as the child process.
	if (getenv("ZHR_OOM_CHILD_DIR") != NULL)
		return;

	char exePath[ MAX_PATH ];
	const DWORD exeLen = ::GetModuleFileNameA(NULL, exePath, MAX_PATH);
	CHECK(exeLen > 0 && exeLen < MAX_PATH);

	char tempRoot[ MAX_PATH ];
	const DWORD tempLen = ::GetTempPathA(MAX_PATH, tempRoot);
	CHECK(tempLen > 0 && tempLen < MAX_PATH);

	char dirBuf[ MAX_PATH ];
	snprintf(dirBuf, sizeof(dirBuf), "%szhr_test_oom_%lu\\", tempRoot, (unsigned long)::GetCurrentProcessId());
	::CreateDirectoryA(dirBuf, NULL);

	const std::string crashFile = std::string(dirBuf) + "ReleaseCrashInfo.txt";
	const std::string prevFile = std::string(dirBuf) + "ReleaseCrashInfoPrev.txt";
	::DeleteFileA(crashFile.c_str());
	::DeleteFileA(prevFile.c_str());

	::SetEnvironmentVariableA("ZH_UNATTENDED", "1");
	::SetEnvironmentVariableA("ZH_USER_DATA_DIR", dirBuf);
	::SetEnvironmentVariableA("ZHR_OOM_CHILD_DIR", dirBuf);

	char cmdLine[ MAX_PATH + 128 ];
	snprintf(cmdLine, sizeof(cmdLine), "\"%s\" release_crash_out_of_memory_child", exePath);

	STARTUPINFOA si;
	PROCESS_INFORMATION pi;
	memset(&si, 0, sizeof(si));
	memset(&pi, 0, sizeof(pi));
	si.cb = sizeof(si);

	const BOOL started = ::CreateProcessA(
		exePath, cmdLine, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
	::SetEnvironmentVariableA("ZHR_OOM_CHILD_DIR", NULL);
	::SetEnvironmentVariableA("ZH_USER_DATA_DIR", NULL);
	CHECK(started != FALSE);

	if (started)
	{
		const DWORD waited = ::WaitForSingleObject(pi.hProcess, 15000);
		CHECK_EQ(waited, (DWORD)WAIT_OBJECT_0);
		DWORD exitCode = 0;
		::GetExitCodeProcess(pi.hProcess, &exitCode);
		if (waited != WAIT_OBJECT_0)
			::TerminateProcess(pi.hProcess, 99);
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		CHECK_EQ(exitCode, (DWORD)1);
	}

	const std::string report = read_whole_file(crashFile);
	CHECK(report.find("0xdead0002") != std::string::npos);
	CHECK(report.find("oom_unit_test") != std::string::npos);
	CHECK(report.find("memory load ") != std::string::npos);
	CHECK(report.find("avail phys ") != std::string::npos);
	CHECK(report.find("avail page file ") != std::string::npos);
	CHECK(report.find("page file") != std::string::npos);

	::DeleteFileA(crashFile.c_str());
	::DeleteFileA(prevFile.c_str());
	::RemoveDirectoryA(dirBuf);
}
#endif
