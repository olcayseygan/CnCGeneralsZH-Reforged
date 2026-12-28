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


// FILE: MatchDrop.h //////////////////////////////////////////////////////////////////////////////
//
// The skin a match dropped, over the whole end screen: the player's army brings a crate, it shakes its way up
// through the grades and bursts at the skin's own, and the skin's card lands beside its name with the key to wear it.
// The army and the crate are films (Data/Movies); the words, the card and the keys are drawn here.  Without a film
// the card comes at once.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MATCH_DROP_H_
#define _MATCH_DROP_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "GameClient/ScreenFilm.h"
#include "GameClient/TankSkin.h"

class GameWindow;

/// what stands at a time of the crate's opening
struct MatchDropMoment
{
	Bool isClimbing;							///< before the burst: the heading and the grades, then the card
	TankSkinRarity reached;				///< the grade the shakes have come to
	Bool isShaken;								///< the first shake has been
	Real heading;									///< 0 to 1
	Real glare;										///< the grade's light as a shake lands, 1 to 0
	Real flash;										///< the white over the new card, 1 to 0
	Real turn;										///< the card's, in radians, 0 facing the player
	Real across, up;							///< its middle from the screen's, in the film's units
	Real size;										///< 1 once it has come
	Real words;										///< on the card, 0 to 1
	Real landed;									///< seconds since it came to rest, negative before
};

/// seconds from the opening's start to the burst: the rarer the later
Real MatchDrop_burst( TankSkinRarity grade );
MatchDropMoment MatchDrop_at( TankSkinRarity grade, Real seconds );

/// the opening's sounds in their order
std::vector<ScreenCue> MatchDrop_cues( TankSkinRarity grade );
/// those of an army bringing the crate: its vehicle, and its crew's words.  None for a base side without a film
std::vector<ScreenCue> MatchDrop_arrivalCues( const AsciiString &side );

/// over the end screen, for skin `id` and an army's base side.  FALSE, with nothing opened, for an id the table lacks
Bool MatchDrop_open( GameWindow *screen, Int id, const AsciiString &side );
void MatchDrop_update( void );
/// the card has come to rest, its keys beside it
Bool MatchDrop_isResting( void );
/// Escape: on to the burst, and out once the keys stand there.  FALSE when nothing is open
Bool MatchDrop_skip( void );
void MatchDrop_close( void );

#endif // _MATCH_DROP_H_
