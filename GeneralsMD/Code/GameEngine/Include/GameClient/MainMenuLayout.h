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

// FILE: MainMenuLayout.h /////////////////////////////////////////////////////////////////////////
//
// The board of the phone's main menu, with no window and no font, so a test can check it at any
// screen size.  Every number is at 1080 on the 1920 board, on one scale, the screen's height over
// 1080, anchored to the screen's right edge.  MainMenu.cpp places and draws by it.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MAINMENULAYOUT_H_
#define _MAINMENULAYOUT_H_

#include "Lib/BaseType.h"

namespace MainMenuLayout
{
	const Int BOARD_WIDTH = 1920;
	const Int BOARD_HEIGHT = 1080;

	const Int MODE_CARDS = 5;											///< Direct Strike, Apocalypse, Art of Defense, King of the Hill, Deathmatch

	struct Rect { Int left, top, right, bottom; };

	inline Rect rect( Int left, Int top, Int right, Int bottom )
	{
		Rect r = { left, top, right, bottom };
		return r;
	}

	/// a length at 1080 on a screen this many pixels tall
	inline Int length( Real at1080, Int screenHeight )
	{
		const Int n = (Int)( at1080 * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
		return n == 0 && at1080 > 0.0f ? 1 : n;
	}

	/// a board x at 1080 on a screen: measured from the right edge at the height's scale
	inline Int screenX( Int x1080, Int screenWidth, Int screenHeight )
	{
		return screenWidth - (Int)( ( BOARD_WIDTH - x1080 ) * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
	}

	inline Int screenY( Int y1080, Int screenHeight )
	{
		return (Int)( y1080 * screenHeight / (Real)BOARD_HEIGHT + 0.5f );
	}

	inline Rect onScreen( const Rect &r, Int screenWidth, Int screenHeight )
	{
		return rect( screenX( r.left, screenWidth, screenHeight ), screenY( r.top, screenHeight ),
			screenX( r.right, screenWidth, screenHeight ), screenY( r.bottom, screenHeight ) );
	}
}

#endif // _MAINMENULAYOUT_H_
