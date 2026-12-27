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

// FILE: OnlineSelfLayout.h ///////////////////////////////////////////////////////////////////////
// The ladder's rows on the 1920x1080 board (docs/plans/MENU-REDESIGN.md, package 11; the design is
// experiments/proofs/2026-11-24/screens/online-self/README-online-self.md in the wrapper).  Pure, so
// test_gameengine checks them; WOLLadderScreen.cpp places its windows by them.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINESELFLAYOUT_H_
#define _ONLINESELFLAYOUT_H_

/// its boxes begin where every online page's do
const Real ONLINE_BOXES_TOP = 130.0f;

/// the ladder's table: 20 rows of 34 from 208 and the player's own row pinned under them after an 8 high
/// dotted gap, 34 high too; the table's box ends at 946
const Real ONLINE_LADDER_ROWS_TOP = 208.0f;
const Real ONLINE_LADDER_ROW_HEIGHT = 34.0f;
const Real ONLINE_LADDER_BOX_BOTTOM = 946.0f;
const Real ONLINE_LADDER_PINNED_GAP = 8.0f;
const Real ONLINE_LADDER_PINNED_HEIGHT = 34.0f;

#endif // _ONLINESELFLAYOUT_H_
