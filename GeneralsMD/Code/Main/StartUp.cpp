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

// Taken out of WinMain.cpp and PosixMain.cpp in 2026, so both entry points share it; see the git history.

// StartUp.cpp: see StartUp.h.

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "PreRTS.h"

#include "StartUp.h"

#include "Common/CriticalSection.h"
#include "Common/Debug.h"
#include "Common/EarlyCommandLine.h"
#include "Common/EarlyOptions.h"
#include "Common/Errors.h"
#include "Common/GameCommon.h"
#include "Common/GameMemory.h"
#include "Common/INIException.h"
#include "Common/version.h"
#include "Common/WindowMode.h"
#include "BuildVersion.h"
#include "GeneratedVersion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CriticalSection critSec2, critSec3, critSec4, critSec5;

void StartUp_GameSpeed( void )
{
	GameSpeed_markMainStarted();
#if defined(_DEBUG) || defined(_INTERNAL)
	/* -initspeed <percent>: the process starts at that game speed instead of the native one.  A match
		 played at that speed then shows, by its CRC against a native start, whether anything built before
		 the match kept the numbers of the speed it was built at.  Never in a shipping build, which always
		 starts native. */
	char initSpeed[ 16 ];
	if (findEarlyCommandLineValue( L"-initspeed", initSpeed, sizeof( initSpeed ) ))
		GameSpeed_set( ClampPlayerGameSpeedPercent( atoi( initSpeed ) ) );
#endif
}

void StartUp_SetCriticalSections( void )
{
	TheUnicodeStringCriticalSection = &critSec2;
	TheDmaCriticalSection = &critSec3;
	TheMemoryPoolCriticalSection = &critSec4;
	TheDebugLogCriticalSection = &critSec5;
}

void StartUp_ClearCriticalSections( void )
{
	TheUnicodeStringCriticalSection = NULL;
	TheDmaCriticalSection = NULL;
	TheMemoryPoolCriticalSection = NULL;
	TheDebugLogCriticalSection = NULL;	// critSec5 is a static: gone after main returns, while exit can still log
}

static Bool environmentSays( const char *name )
{
	const char *value = getenv( name );
	return value != NULL && value[0] != '\0' && strcmp( value, "0" ) != 0;
}

StartUpWindow StartUp_WindowMode( int argc, char *argv[] )
{
	/* The window style is settled before the engine and therefore before anything has read a preferences
		 file, so the saved window mode is read straight out of Options.ini here.  The command line is
		 parsed after it and overrides it. */
	StartUpWindow window = { FALSE, FALSE, FALSE, FALSE, FALSE };
	const int savedMode = getEarlyOptionInt( "WindowMode", WINDOW_MODE_FULLSCREEN, 0, WINDOW_MODE_COUNT - 1 );
	window.borderless = (savedMode == WINDOW_MODE_BORDERLESS);
	window.windowed = (savedMode != WINDOW_MODE_FULLSCREEN);
	for (int i = 1; i < argc; ++i)
	{
		if (argv[i] == NULL)
			continue;
		if (strcasecmp( argv[i], "-win" ) == 0)
		{
			window.windowed = TRUE;
			window.borderless = FALSE;	// an explicit -win beats a borderless Options.ini
		}
		if (strcasecmp( argv[i], "-fullscreen" ) == 0)
		{
			window.windowed = FALSE;
			window.borderless = FALSE;
		}
		// -borderless is borderless fullscreen: a windowed device with no caption or frame, covering the
		// display at the desktop resolution, so it implies -win
		if (strcasecmp( argv[i], "-borderless" ) == 0)
		{
			window.windowed = TRUE;
			window.borderless = TRUE;
		}
		// -headless draws nothing, so it has no business owning the display mode: the device is created
		// windowed and the window is never shown, so a batch of matches puts no windows on the desktop
		if (strcasecmp( argv[i], "-headless" ) == 0)
		{
			window.windowed = TRUE;
			window.headless = TRUE;
		}
		if (strcasecmp( argv[i], "-hiddenwindow" ) == 0)
		{
			window.windowed = TRUE;
			window.hidden = TRUE;
		}
		if (strcasecmp( argv[i], "-offscreen" ) == 0)
		{
			window.windowed = TRUE;
			window.offscreen = TRUE;
		}
	}
	/* -hiddenwindow, or ZH_HIDDEN_WINDOW=1: the game draws exactly as it does in a window - the device
		 renders into its own back buffer, which -screenshot, -video and the frame dumps read - but the
		 window is never shown, so harnesses put no windows in front of the person using the machine.
		 -offscreen, or ZH_OFFSCREEN=1: no window at all, for a host with no window server (a worker
		 reached over ssh, CI); every frame is still drawn, into the device's own target.  Both are SDL's
		 (SdlGameEngine); WinMain has neither. */
	if (environmentSays( "ZH_HIDDEN_WINDOW" ))
	{
		window.windowed = TRUE;
		window.hidden = TRUE;
	}
	if (environmentSays( "ZH_OFFSCREEN" ))
	{
		window.windowed = TRUE;
		window.offscreen = TRUE;
	}
	return window;
}

void StartUp_Begin( void )
{
	DEBUG_INIT(DEBUG_FLAGS_DEFAULT);
#if defined(_WIN32)
	DEBUG_ASSERTCRASH( GameSpeed_readsBeforeMain() == 0, ( "%d reads of the game speed before main: a dynamic initialiser caches it, the first from %p (exe base %p, the map file names it)",
		GameSpeed_readsBeforeMain(), GameSpeed_firstReaderBeforeMain(), (void *)GetModuleHandle( NULL ) ) );
#else
	DEBUG_ASSERTCRASH( GameSpeed_readsBeforeMain() == 0, ( "%d reads of the game speed before main: a dynamic initialiser caches it", GameSpeed_readsBeforeMain() ) );
#endif
	initMemoryManager();

	TheVersion = NEW Version;
	TheVersion->setVersion(VERSION_MAJOR, VERSION_MINOR, VERSION_BUILDNUM, VERSION_LOCALBUILDNUM,
		AsciiString(VERSION_BUILDUSER), AsciiString(VERSION_BUILDLOC),
		AsciiString(__TIME__), AsciiString(__DATE__));
}

void StartUp_End( void )
{
	delete TheVersion;
	TheVersion = NULL;

#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugMemoryReport(REPORT_POOLINFO | REPORT_POOL_OVERFLOW | REPORT_SIMPLE_LEAKS, 0, 0);
#endif
#if defined(_DEBUG) || defined(_INTERNAL)
	TheMemoryPoolFactory->memoryPoolUsageReport("AAAMemStats");
#endif

	shutdownMemoryManager();
	DEBUG_SHUTDOWN();
}

Bool StartUp_OneCopyIsEnough( void )
{
	/* -multiInstance lets a second copy start.  One copy at a time is right for a player and wrong for
		 a test: a network game needs two machines, and on one machine that means two processes, each bound
		 to its own address out of 127.0.0.0/8. */
	return findEarlyCommandLineOption( L"-multiInstance" ) == NULL;
}

void StartUp_CrashOnEscape( const char *where )
{
	/* Whatever escaped the engine used to end in an empty catch, and the entry point returned as if the
		 player had quit.  The C runtime then ran the static destructors while WW3D's threads were still
		 running, and the mouse or texture loader thread faulted taking itself off the destroyed thread list,
		 which is all a player's report ever showed.  Name what was thrown, and leave through ReleaseCrash's
		 _exit so no destructor runs. */
	char why[ 128 ];
	try
	{
		throw;
	}
	catch (const INIException &e)
	{
		if (e.mFailureMessage != NULL)
			RELEASE_CRASH((e.mFailureMessage));
		snprintf( why, sizeof( why ), "Uncaught INI exception in %s", where );
		RELEASE_CRASH((why));
	}
	catch (ErrorCode ec)
	{
		if (ec == ERROR_OUT_OF_MEMORY)
			ReleaseCrashOutOfMemory( where );
		snprintf( why, sizeof( why ), "Uncaught ErrorCode 0x%08x in %s", (UnsignedInt)ec, where );
		RELEASE_CRASH((why));
	}
	catch (...)
	{
		snprintf( why, sizeof( why ), "Uncaught exception in %s", where );
		RELEASE_CRASH((why));
	}
}
