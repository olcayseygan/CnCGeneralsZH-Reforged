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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: WindowXlat.h ///////////////////////////////////////////////////////////
// Author: Steven Johnson, Dec 2001

#pragma once

#ifndef _H_WindowXlat
#define _H_WindowXlat

#include "GameClient/InGameUI.h"

//-----------------------------------------------------------------------------
class WindowTranslator : public GameMessageTranslator                          
{
private:
	Bool m_rightClickTaken;	///< a GUI right press owns its drag/release even outside the window
	Bool m_pressTaken;	///< a press that closed the promotion screen or told the allies of the HUD owns its drags and release
public:
	WindowTranslator();
	~WindowTranslator();
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg);
};	

#endif
