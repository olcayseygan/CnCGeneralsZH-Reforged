// The match clock (MatchClock.cpp): Apocalypse's gauge plate on the command bar's rail, right of the money
// tab, with the day or night under way, the match's running time, the time left in the phase, the cycle in a
// channel with the sun or the moon riding it, a lamp a seat, and a well for the next wave's gate and the Blood
// Moon's boss.  Client only: it reads a state handed to it and writes nothing back.  MatchClock_gather fills
// that state from whichever clock the match keeps.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef MATCHCLOCK_H
#define MATCHCLOCK_H

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

enum { MATCHCLOCK_PHASES = 4 };		///< day, dusk, night and dawn, in that order, as both clocks number them
enum { MATCHCLOCK_SEATS = 8 };		///< seat lamps the gauge has room for

struct MatchClockState
{
	UnsignedInt matchFrames;										///< logic frames since the match began
	UnsignedInt framesPerSecond;								///< what a second of the shown times is in frames
	Bool hasCycle;															///< FALSE: the clock alone, no bar
	Int phase;																	///< 0 day to 3 dawn
	Real night;																	///< 0 full day to 1 full night
	UnsignedInt intoPhase;											///< frames into the phase
	UnsignedInt phaseFrames[ MATCHCLOCK_PHASES ];		///< each phase's length, the bar's segments
	Int nightCount;															///< the day or night under way, from 1; -1 shows none
	Bool bloodMoon;															///< this night's moon is a Blood Moon

	// Apocalypse's next wave (ApocalypseDirector::getOutlook); waveFrames 0 and wave -1 when there is none
	Int wave;																		///< the next wave's number, from 1
	UnsignedInt waveFrames;											///< frames before it comes
	Int gate;																		///< the lowest gate it gathers at, from 0; -1 until they glow
	Int moreGates;															///< gates past that one
	Int gateStep;																///< the gate's bearing from the middle, 0 north to 7 north west
	Int bosses;																	///< bosses it brings
	UnicodeString bossName;											///< the first one's, empty while the night's pair is undrawn

	Int seats;																	///< seats in the match, MATCHCLOCK_SEATS at most
	UnsignedInt seatColor[ MATCHCLOCK_SEATS ];	///< each seat's colour, as the client draws the player
	Bool seatAlive[ MATCHCLOCK_SEATS ];					///< FALSE once the seat has nothing left
};

/// whether the clock is drawn in this match at all
extern Bool MatchClock_wanted( void );

/// fill the state for that logic frame: the day and night box's cycle, else the Apocalypse director's, else the clock alone
extern void MatchClock_gather( UnsignedInt frame, MatchClockState &state );

/// draw it on the bar of the local player's side, wherever the HUD layout stands the bar's rail; `top` is unused
extern void MatchClock_draw( const MatchClockState &state, Int top );

/// the same gauge as large as fits, centred in `area` (screen pixels): the touch HUD's open window, where no bar stands
extern void MatchClock_drawIn( const MatchClockState &state, const IRegion2D &area );

/// a press of either button on the gauge's plate: TRUE, eaten, so the world under it is not clicked
extern Bool MatchClock_press( const ICoord2D *mouse );

#endif
