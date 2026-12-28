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

// FILE: ScreenFilm.h /////////////////////////////////////////////////////////////////////////////
//
// A film over a whole screen, whose last frame stays when it has run out, and the sounds that go with a scene, each
// at its time.  MatchDrop and the end screen's steps play theirs with these.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _SCREEN_FILM_H_
#define _SCREEN_FILM_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/GameAudio.h"

class VideoBuffer;
class VideoStreamInterface;

/// closed by its owner: a static one outlives the video player
class ScreenFilm
{
public:
	/// the last film's picture stays until this one's first frame.  FALSE for one that is not installed or cannot be shown here
	Bool open( const AsciiString &name );
	/// on to the frame that is due; at the last one the film closes and its picture stays
	void turn( void );
	void goTo( Real seconds );
	Bool isPlaying( void ) const { return m_stream != NULL; }
	Real seconds( void ) const;
	/// over the whole screen, black round it and before the first frame
	void draw( void ) const;
	void close( void );

private:
	void closeStream( void );

	VideoStreamInterface *m_stream = NULL;
	VideoBuffer *m_picture = NULL;
	Bool m_isFramed = FALSE;						///< a frame is in it
};

/// a film pixel on this screen, which a film of 1920 by 1080 covers
Real ScreenFilm_pixel( void );

struct ScreenCue
{
	Real at;
	AsciiString event;
};

class ScreenSounds
{
public:
	/// in the order of their times; the last ones go silent
	void start( const std::vector<ScreenCue> &cues );
	/// those that are due.  One a skip has passed stays silent
	void play( Real seconds );
	void silence( void );

private:
	std::vector<ScreenCue> m_cues;
	size_t m_next = 0;
	std::vector<AudioHandle> m_started;
};

#endif // _SCREEN_FILM_H_
