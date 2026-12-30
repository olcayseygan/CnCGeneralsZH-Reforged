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

// StartUp.h: what WinMain (Windows) and PosixMain (macOS, Linux) do alike around GameMain.

/* The two entry points differ in what only their platform has: the Win32 window class and its WndProc,
	 the splash bitmap, the named mutex and SEH there; SDL, the overlays, a lock file and the crash
	 handlers here.  Everything else is the same step in the same order, and lives here once: the start
	 speed, the critical sections, the window mode, the log, the memory manager and the version, the
	 -multiInstance rule, the teardown, and what is said about an exception that escaped the engine.
	 Where the Zero Hour folder is, the other shared step, is InstallRoot.h. */

#pragma once

#include "Lib/BaseType.h"

/// How the window starts, settled before the engine exists.
struct StartUpWindow
{
	Bool headless;		///< -headless: nothing drawn, and so never shown
	Bool windowed;
	Bool borderless;	///< windowed, with no caption or frame, covering the display
	Bool hidden;		///< -hiddenwindow or ZH_HIDDEN_WINDOW: drawn, never shown (SDL only)
	Bool offscreen;		///< -offscreen or ZH_OFFSCREEN: no window at all (SDL only)
};

/// First thing in main: the speed check's start mark, and -initspeed in a debug or internal build.
void StartUp_GameSpeed( void );

/// The engine's four critical sections, set before anything locks and cleared after GameMain.
void StartUp_SetCriticalSections( void );
void StartUp_ClearCriticalSections( void );

/// Options.ini's saved WindowMode, then the command line over it, as the engine orders every setting.
StartUpWindow StartUp_WindowMode( int argc, char *argv[] );

/// The log, the memory manager and TheVersion; StartUp_End undoes them, after GameMain or instead of it.
void StartUp_Begin( void );
void StartUp_End( void );

/// FALSE under -multiInstance: a second copy may start (a network game on one machine needs two).
Bool StartUp_OneCopyIsEnough( void );

/** In a catch (...) around the start-up: names what escaped the engine and leaves through ReleaseCrash,
	* so no static destructor runs while the engine's threads still do.  `where` names the entry point. */
void StartUp_CrashOnEscape( const char *where );
