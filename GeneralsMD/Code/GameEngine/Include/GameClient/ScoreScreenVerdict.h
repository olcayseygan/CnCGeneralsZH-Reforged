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

// FILE: ScoreScreenVerdict.h /////////////////////////////////////////////////////////////////////
//
// The end screen's opening: retail's battle picture over the whole screen and the match's verdict
// across it in large letters, for two seconds, before the match's steps (EndScreenSteps.h) or the summary.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _SCORESCREENVERDICT_H_
#define _SCORESCREENVERDICT_H_

#include "Lib/BaseType.h"

class GameWindow;
class Image;
class UnicodeString;

/// how far each part of the opening has come, 0 to 1
struct VerdictMoment
{
	Real picture;			///< out of the black
	Real frame;				///< the frame's lines, from the middle of each side to its corners
	Real word;				///< the band and its letters
	Real flash;				///< the light as the letters land
	Real shown;				///< the whole opening over the summary, 0 once it is over
};

VerdictMoment ScoreScreenVerdict_at( Real seconds );
/// the moment a press jumps to: the opening's own way out, or later if it is past that
Real ScoreScreenVerdict_skipped( Real seconds );

/// Retail's score screen picture covering a box in its own shape, the frame baked round it left out.
void ScoreScreenVerdict_drawPhotograph( const Image *photograph, const IRegion2D &box, Int alpha );

/** Lays the opening over the end screen, black until the first Update; photograph may be NULL. */
void ScoreScreenVerdict_open( GameWindow *screen, const UnicodeString &word, Bool won, const Image *photograph );
/// starts its clock the first time and takes it off the screen when it is over.  TRUE while it stands
Bool ScoreScreenVerdict_update( void );
/// a press during the opening: it leaves early.  FALSE when no opening stands
Bool ScoreScreenVerdict_skip( void );
/// what follows it closes it: until then it stands as it is when its time is up
void ScoreScreenVerdict_hold( void );
Bool ScoreScreenVerdict_isOver( void );
/// its frame, band and letters alone, for the film that follows a held one
void ScoreScreenVerdict_drawWord( Real shown );
void ScoreScreenVerdict_close( void );

#endif // _SCORESCREENVERDICT_H_
