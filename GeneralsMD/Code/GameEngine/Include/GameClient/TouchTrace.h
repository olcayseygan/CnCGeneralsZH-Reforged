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

// TouchTrace.h -- Reforged Mobile Classic @port 14/12/2026
//
// One short trace for the whole touch lifecycle, from the SDL coordinate to the command a
// button runs: the same [gxtouch] lines MYSOREZ writes, but on Android they go to logcat
// (tag gxtouch), because an app's stderr is discarded there and the engine log is compiled
// out of parts of a release build.  Filter a device log with:
//
//   adb logcat -d | Select-String gxtouch
//
// Watch a tap's whole chain by the first field:
//   map, px        SDL window coordinate -> game pixel coordinate (SdlInput)
//   down, hit      finger down, and the window the hit test found
//   ui_down        a real UI press (window identity, enabled state in the trace)
//   pending_up     the tap was not on a button; the release decides (held ms, anchor)
//   wm             the window manager's answer to the deferred tap (down, up, held ms)
//   tap            native battlefield resolution
//   wmi            every input message a window received, and whether it used it
//   gbm            a push button sent GBM_SELECTED (or ignored the up: -1)
//   cb             the control bar callback received it (window, control id, message)
//   ui_up          UI press release (deferred press, description held, canceled)
//
// Remove this instrumentation, and its call sites, when the touch work is done.

#pragma once

#ifndef TOUCH_TRACE_H
#define TOUCH_TRACE_H

#include "Lib/BaseType.h"

#include <stdint.h>
#include <stdio.h>

#ifdef __ANDROID__
#include <android/log.h>
#endif

inline void touchTrace( const char *what, Int a = 0, Int b = 0, Int c = 0 )
{
#ifdef __ANDROID__
	__android_log_print( ANDROID_LOG_INFO, "gxtouch", "%s %d %d %d", what, a, b, c );
#else
	fprintf( stderr, "[gxtouch] %s %d %d %d\n", what, a, b, c );
	fflush( stderr );
#endif
}

/// A window pointer as one Int, for a trace line: readable only to tell two windows apart.
inline Int touchPtr( const void *p )
{
	return (Int)(uintptr_t)p;
}

#endif // TOUCH_TRACE_H
