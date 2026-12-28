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

// FILE: EndScreenPages.h /////////////////////////////////////////////////////////////////////////
//
// The pages of the end screen's steps (EndScreenSteps.h) drawn from nothing but their facts and a time: how long a match
// that nobody wins was held, the MVP over his film, and the XP of the match as it runs into the two levels.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _END_SCREEN_PAGES_H_
#define _END_SCREEN_PAGES_H_

#include <vector>

#include "Lib/BaseType.h"
#include "GameClient/ScreenFilm.h"

struct EndHeld;
struct EndStampMoment;
struct EndMvp;
struct OnlineBoard;
struct OnlineXp;

const Real END_LETTERS_AT = 1.62f;			///< the first of the MVP's three letters begins to fall

void EndScreenPages_drawHeld( const OnlineBoard &board, const EndHeld &held, Real seconds );
std::vector<ScreenCue> EndScreenPages_heldCues( const EndHeld &held );

void EndScreenPages_drawMvp( const OnlineBoard &board, const EndMvp &mvp, Real seconds );
std::vector<ScreenCue> EndScreenPages_mvpCues( const EndMvp &mvp, Bool isWon );

void EndScreenPages_drawXp( const OnlineBoard &board, const OnlineXp &xp, Real seconds );
std::vector<ScreenCue> EndScreenPages_xpCues( const OnlineXp &xp );

/// a picture of ReforgedMatchScreens.big, or nothing where it is not installed; a light is added to what stands there
void EndScreenPages_picture( const char *name, const IRegion2D &at, Color color );
void EndScreenPages_light( const char *name, const IRegion2D &at, Color color, Real share );
/// the MVP's ribbon over his row of the score, as it is stamped on
void EndScreenPages_ribbon( const IRegion2D &at, const EndStampMoment &now );

#endif // _END_SCREEN_PAGES_H_
