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

// FILE: ScreenFilm.cpp ///////////////////////////////////////////////////////////////////////////
//
// A film over a whole screen and a scene's sounds (ScreenFilm.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "GameClient/Display.h"
#include "GameClient/ScreenFilm.h"
#include "GameClient/VideoPlayer.h"

static const Real FILM_WIDE = 1920.0f, FILM_TALL = 1080.0f;
static const Real FRAMES_A_SECOND = 60.0f;

Real ScreenFilm_pixel( void )
{
	return max( TheDisplay->getWidth() / FILM_WIDE, TheDisplay->getHeight() / FILM_TALL );
}

void ScreenFilm::closeStream( void )
{
	if (m_stream)
		m_stream->close();
	m_stream = NULL;
}

void ScreenFilm::close( void )
{
	closeStream();
	delete m_picture;
	m_picture = NULL;
	m_isFramed = FALSE;
}

Bool ScreenFilm::open( const AsciiString &name )
{
	closeStream();
	m_stream = TheVideoPlayer->open( name );
	if (m_stream == NULL)
		return FALSE;
	if (m_picture == NULL)
	{
		m_picture = TheDisplay->createVideoBuffer();
		if (m_picture == NULL || !m_picture->allocate( m_stream->width(), m_stream->height() ))
		{
			close();
			return FALSE;
		}
	}
	return TRUE;
}

void ScreenFilm::turn( void )
{
	enum { MOST_AT_ONCE = 3 };		// frames made up for in one pass, so that a slow machine still draws
	for (Int turned = 0; m_stream && turned < MOST_AT_ONCE && m_stream->isFrameReady(); ++turned)
	{
		m_stream->frameDecompress();
		m_stream->frameRender( m_picture );
		m_isFramed = TRUE;
		if (m_stream->frameIndex() + 1 >= m_stream->frameCount())
			closeStream();
		else
			m_stream->frameNext();
	}
}

void ScreenFilm::goTo( Real seconds )
{
	if (m_stream)
		m_stream->frameGoto( min( REAL_TO_INT( seconds * FRAMES_A_SECOND + 0.5f ) + 1, m_stream->frameCount() ) );		// the player counts its frames from 1
}

Real ScreenFilm::seconds( void ) const
{
	return m_stream ? m_stream->frameIndex() / FRAMES_A_SECOND : 0.0f;
}

void ScreenFilm::draw( void ) const
{
	const Int wide = TheDisplay->getWidth(), tall = TheDisplay->getHeight();
	TheDisplay->drawFillRect( 0, 0, wide, tall, GameMakeColor( 0, 0, 0, 255 ) );
	if (!m_isFramed)
		return;
	const Int across = REAL_TO_INT( FILM_WIDE * ScreenFilm_pixel() ), down = REAL_TO_INT( FILM_TALL * ScreenFilm_pixel() );
	const Int left = ( wide - across ) / 2, top = ( tall - down ) / 2;
	TheDisplay->drawVideoBuffer( m_picture, left, top, left + across, top + down );
}

void ScreenSounds::silence( void )
{
	for (size_t i = 0; i < m_started.size(); ++i)
		TheAudio->removeAudioEvent( m_started[ i ] );
	m_started.clear();
}

void ScreenSounds::start( const std::vector<ScreenCue> &cues )
{
	silence();
	m_cues = cues;
	m_next = 0;
}

void ScreenSounds::play( Real seconds )
{
	static const Real LATEST = 0.25f;
	for (; m_next < m_cues.size() && m_cues[ m_next ].at <= seconds; ++m_next)
	{
		if (seconds - m_cues[ m_next ].at > LATEST)
			continue;
		AudioEventRTS sound( m_cues[ m_next ].event );
		m_started.push_back( TheAudio->addAudioEvent( &sound ) );
	}
}
