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

// DeviceInsets.h: what of the screen a phone keeps for itself, in game pixels (the display's
// resolution, not the window's).  The SDL device writes it (SdlGameEngine.cpp, under __ANDROID__) and
// the touch UI reads it (docs/plans/ANDROID-TOUCH-MENUS.md, "Units").
//
//   left, top, right, bottom	the safe area's margins: a camera hole, rounded corners, the gesture bar
//   keyboardTop							the first row the soft keyboard covers, -1 while it is hidden
//   pixelsPerDpCap						the most game pixels a touch dp may take (TouchUI_pixelsPerDpOn), 0 for no cap:
//														the size a dp has on a 412 dp tall phone, so a tablet keeps a phone's clusters
//
// Everywhere else (Windows, a desktop SDL build, a desktop -touch run) it stays all zero with no
// keyboard, so a reader needs no platform test of its own.

#pragma once

#ifndef __DEVICEINSETS_H
#define __DEVICEINSETS_H

#include "Lib/BaseType.h"

struct DeviceInsets
{
	Int left, top, right, bottom;
	Int keyboardTop;
	Real pixelsPerDpCap;
};

/** The one copy.  Main thread only, as the window's events are. */
inline DeviceInsets &TheDeviceInsets()
{
	static DeviceInsets insets = { 0, 0, 0, 0, -1, 0.0f };
	return insets;
}

#endif // __DEVICEINSETS_H
