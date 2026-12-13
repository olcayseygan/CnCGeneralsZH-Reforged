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

// ClassicTouch.h: the native touch gesture machine, ported from MYSOREZ's GeneralsZH Android
// port (SDL3GameEngine.cpp's TouchState) onto Reforged's SDL dispatch.
//
// Reforged Mobile Classic @port 2026-12-13 One finger on the battlefield is classified once --
// tap, pan, selection box, building placement, ability aiming, UI press, list scroll -- and the
// camera is driven directly (TheTacticalView), never through a synthesized pointer.  What a
// committed gesture MEANS is resolved by TouchInput (TouchInput.h), which asks the engine's own
// rules instead of reimplementing them.
//
// This is the TOUCH_LAYOUT_PC model only.  Every other layout keeps the twin-thumb controls
// (TouchControls.h); SdlInput.cpp routes each finger to one or the other.

#pragma once

#ifndef CLASSIC_TOUCH_H
#define CLASSIC_TOUCH_H

#include "Common/MessageStream.h"
#include "Lib/BaseType.h"

/// One SDL finger event, already mapped into the game's own pixels by SdlInput.
enum ClassicTouchFingerEvent
{
	CLASSIC_TOUCH_FINGER_DOWN,
	CLASSIC_TOUCH_FINGER_MOTION,
	CLASSIC_TOUCH_FINGER_UP,
	CLASSIC_TOUCH_FINGER_CANCELED
};

/// TRUE while this model owns the fingers: the PC touch layout (TOUCH_LAYOUT_PC).
Bool ClassicTouch_enabled( void );

/// A finger event.  fingerID is SDL's finger id, x/y are game pixels, timestampMs is the SDL
/// event timestamp in milliseconds (used only for release velocity).
void ClassicTouch_handleFinger( Int64 fingerID, ClassicTouchFingerEvent event, Int x, Int y, UnsignedInt timestampMs );

/// Once a frame, after the drained events: applies the camera motion they left pending (pan,
/// pinch, twist, momentum) and advances the coast.
void ClassicTouch_perFrame( void );

/// Drives ClassicTouch_perFrame from MSG_FRAME_TICK, beside the other client translators.
class ClassicTouchTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage( const GameMessage *msg );
	virtual ~ClassicTouchTranslator() { }
};

#endif // CLASSIC_TOUCH_H
