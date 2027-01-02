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
// FILE: StartupProgress.h ////////////////////////////////////////////////////////////////////////
//
// How far the engine's start is, for the picture that stands meanwhile (Main/OpeningTable.cpp).  That picture has a
// thread and a window of its own, so all that passes between the two is here: the load writes, the picture reads.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _STARTUP_PROGRESS_H_
#define _STARTUP_PROGRESS_H_

#include <atomic>

namespace StartupProgress
{
	enum Stage
	{
		LOADING,
		LOADED,				///< the main menu stands under the picture, which ends its own way
		COVERED,			///< the game has drawn the same picture under it: the window goes
		UNWANTED			///< this start has no main menu: the window goes as it is
	};
	inline std::atomic<int> steps( 0 );						///< of the load, begun
	inline std::atomic<int> stage( LOADING );
	inline std::atomic<bool> isEnded( true );			///< the picture has come to its end, or there is none
	inline std::atomic<bool> isHurried( false );	///< a key or a click on it
	/// off Windows, what the load calls at each of its steps, on the main thread: the window's events and the
	/// splash (SdlDevice/Common/SdlSplash.h).  Windows asks for its messages in the same place itself.
	inline void (*onStep)( void ) = nullptr;
}

#endif // _STARTUP_PROGRESS_H_
