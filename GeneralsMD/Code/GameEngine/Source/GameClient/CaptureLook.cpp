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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// FILE: CaptureLook.cpp
// See CaptureLook.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <vector>

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "GameClient/CaptureLook.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

namespace
{

const Real SECONDS_PER_FRAME = 1.0f / (Real)LOGICFRAMES_PER_SECOND;

const Real WON_SECONDS = 1.4f;				///< the plates fall away over this long
const Real LET_GO_SECONDS = 0.6f;			///< a capture broken off runs back to nothing

/// A capture not noted for this many ticks has been broken off.
const UnsignedInt BROKEN_OFF_FRAMES = 3;

struct Note
{
	DrawableID	building;
	Color				captor;
	Int					captorIndex;
	Real				progress;
	Bool				isWon;
};

struct Capture
{
	DrawableID		building;
	Color					captor;
	Int						captorIndex;
	Real					held;
	Real					heldBefore;		///< a tick earlier, for the pictures between the two
	UnsignedInt		notedFrame;
	UnsignedInt		wonFrame;
	Bool					isWon;
};

// The tick writes these beside the draw; only CaptureLook_update, where no tick runs, reads them.
std::vector<Note> s_notes;
// The client's own, written at the sync point only.
std::vector<Capture> s_captures;
UnsignedInt s_updatedFrame = 0;

void leaveNote( const Object *building, const Object *captor, Real progress, Bool isWon )
{
	const Drawable *draw = building->getDrawable();
	if( draw == NULL || !CaptureLook_replacesFlash() )
		return;

	Note note;
	note.building = draw->getID();
	note.captor = captor->getIndicatorColor();
	note.captorIndex = captor->getControllingPlayer()->getPlayerIndex();
	note.progress = progress;
	note.isWon = isWon;
	s_notes.push_back( note );
}

Capture *findCapture( DrawableID building )
{
	for( size_t i = 0; i < s_captures.size(); ++i )
		if( s_captures[ i ].building == building )
			return &s_captures[ i ];
	return NULL;
}

Capture *startCapture( DrawableID building )
{
	Capture fresh;
	fresh.building = building;
	fresh.captor = 0;
	fresh.captorIndex = -1;
	fresh.held = 0.0f;
	fresh.heldBefore = 0.0f;
	fresh.notedFrame = 0;
	fresh.wonFrame = 0;
	fresh.isWon = FALSE;
	s_captures.push_back( fresh );
	return &s_captures.back();
}

void takeNotes( UnsignedInt frame )
{
	for( size_t i = 0; i < s_notes.size(); ++i )
	{
		const Note &note = s_notes[ i ];
		Capture *capture = findCapture( note.building );
		if( capture == NULL )
			capture = startCapture( note.building );

		// two men at one door: the one further along is the one who will have it
		if( capture->notedFrame == frame && !note.isWon && note.progress < capture->held )
			continue;
		capture->captor = clientColor( note.captor );
		capture->captorIndex = note.captorIndex;
		capture->held = note.progress;
		capture->notedFrame = frame;
		capture->isWon = note.isWon;
		capture->wonFrame = frame;
	}
	s_notes.clear();
}

Real wonSeconds( const Capture &capture, Real frame )
{
	return capture.isWon ? max( 0.0f, frame - (Real)capture.wonFrame ) * SECONDS_PER_FRAME : 0.0f;
}

/// FALSE once there is nothing left of it to draw.
Bool advance( Capture &capture, UnsignedInt frame )
{
	if( capture.isWon )
		return wonSeconds( capture, (Real)frame ) < WON_SECONDS;
	if( frame - capture.notedFrame > BROKEN_OFF_FRAMES )
		capture.held -= SECONDS_PER_FRAME / LET_GO_SECONDS;
	return capture.held >= 0.0f;
}

void takeLook( const Capture &capture, CaptureLookForDraw &look )
{
	const Real tickShare = clamp( 0.0f, GameEngine_logicTickFraction(), 1.0f );
	const Real held = capture.heldBefore + ( capture.held - capture.heldBefore ) * tickShare;
	look.held = clamp( 0.0f, held, 1.0f );
	look.won = min( 1.0f, wonSeconds( capture, (Real)s_updatedFrame - 1.0f + tickShare ) / WON_SECONDS );
	look.captor = capture.captor;
	look.captorIndex = capture.captorIndex;
}

}  // namespace

//-------------------------------------------------------------------------------------------------
void CaptureLook_note( const Object *building, const Object *captor, Real progress )
{
	leaveNote( building, captor, progress, FALSE );
}

//-------------------------------------------------------------------------------------------------
void CaptureLook_noteWon( const Object *building, const Object *captor )
{
	leaveNote( building, captor, 1.0f, TRUE );
}

//-------------------------------------------------------------------------------------------------
void CaptureLook_update( void )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if( frame == s_updatedFrame )
		return;
	s_updatedFrame = frame;

	for( size_t i = 0; i < s_captures.size(); ++i )
		s_captures[ i ].heldBefore = s_captures[ i ].held;
	takeNotes( frame );
	for( size_t i = 0; i < s_captures.size(); )
	{
		if( advance( s_captures[ i ], frame ) )
			++i;
		else
			s_captures.erase( s_captures.begin() + i );
	}
}

//-------------------------------------------------------------------------------------------------
void CaptureLook_reset( void )
{
	s_captures.clear();
	s_notes.clear();
	s_updatedFrame = 0;
}

//-------------------------------------------------------------------------------------------------
Bool CaptureLook_getForDraw( const Drawable *draw, CaptureLookForDraw &look )
{
	if( s_captures.empty() || !CaptureLook_replacesFlash() )
		return FALSE;
	const Capture *capture = findCapture( draw->getID() );
	if( capture == NULL )
		return FALSE;
	takeLook( *capture, look );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int CaptureLook_count( void )
{
	return (Int)s_captures.size();
}

//-------------------------------------------------------------------------------------------------
const Drawable *CaptureLook_nth( Int index, CaptureLookForDraw &look )
{
	takeLook( s_captures[ index ], look );
	return TheGameClient->findDrawableByID( s_captures[ index ].building );
}

//-------------------------------------------------------------------------------------------------
Bool CaptureLook_replacesFlash( void )
{
#if defined(_WIN32)
	return TheGlobalData->m_direct3D11 && !TheGlobalData->m_classicGraphics;
#else
	return FALSE;	// the SDL device takes no look past the cloak's shadow (Takes_Model_Effect)
#endif
}
