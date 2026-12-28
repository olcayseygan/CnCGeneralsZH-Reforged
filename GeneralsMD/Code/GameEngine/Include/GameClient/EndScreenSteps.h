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

// FILE: EndScreenSteps.h /////////////////////////////////////////////////////////////////////////
//
// The end of a match told in steps over the end screen: how long it was held where nobody wins, the MVP, the score as
// it fills, the XP the match brought and the skin it dropped, then the full panel.  A press ends a step's motion and
// the next one moves on; Escape goes to the panel.  Whose end screen it is gathers the facts, draws the score, runs the
// clock and hands in the XP once the server has said it: ScoreScreenGraphs.cpp with ScoreScreen.cpp, and
// DirectStrikeEndScreen.cpp over its running match.  MatchDrop.cpp draws the skin.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _END_SCREEN_STEPS_H_
#define _END_SCREEN_STEPS_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/UIStyle.h"

class GameWindow;
class Image;
struct OnlineBoard;
struct OnlineXp;

enum EndStep
{
	END_STEP_RESULT,
	END_STEP_MVP,
	END_STEP_SCORE,
	END_STEP_XP,
	END_STEP_DROP
};

//-------------------------------------------------------------------------------------------------
// What the steps say, worked out without a window.
//-------------------------------------------------------------------------------------------------
/// what a player did in the match, in the players' order
struct EndSeat
{
	Int foughtFor;												///< what the match was about: enemy value destroyed, a hill's points, kills
	Int held;															///< enemy buildings destroyed; the time held where nobody wins
	Int earned, army;											///< money, the army's value at its peak
	Int score, number;										///< his number in the match, which settles what everything else leaves even
	Bool isWinner;												///< or one of those who stood together where nobody wins
};

/// each one's part of what everybody did, in thousandths: half of it what they fought for, a fifth the buildings, a
/// fifth the money, a tenth the army.  In integers, so every machine names the same MVP
std::vector<Int> EndSteps_merits( const std::vector<EndSeat> &seats );
/// the winner of the most merit, then score, then what he fought for, then the lower number.  -1 without a winner, or
/// where the best of them did nothing
Int EndSteps_mvp( const std::vector<EndSeat> &seats );

struct EndNote
{
	Int seat;
	Int heading;
};
/// whom the MVP's page also names, for the headings' holders (-1 for none; the first three headings are the value
/// destroyed, the money and the army): two players but one of a duel, never the MVP, and one of those beaten among them
std::vector<EndNote> EndSteps_notes( const std::vector<EndSeat> &seats, Int mvp, const std::vector<Int> &holders );

struct EndLevel
{
	Int level, into, need;
};
/// the XP a profile's level asks before the next
Int EndSteps_profileNeed( Int level );
/// where XP stands gained past a level: needs says what that level and each after it asks, 0 for one without a next
EndLevel EndSteps_levelAfter( Int level, Int into, Int gained, const std::vector<Int> &needs );

/// when the nth night or wave of a held match is reached, counted from 0: the nights evenly, the waves ever faster
Real EndSteps_heldAt( Bool hasNights, Int count, Int step );
/// how many of them are by then
Int EndSteps_heldBy( Bool hasNights, Int count, Real seconds );
/// the last of the running figure lands
const Real END_HELD_LANDS = 4.25f;

/// how far a row of the Summary has come in the Score step
struct EndRowMoment
{
	Real aside;			///< of the way it comes from outside, 1 to 0
	Real shown;			///< 0 to 1
	Real chart;			///< the part of its army's line that is drawn
};
EndRowMoment EndSteps_rowAt( Real seconds, Int row, Bool isRight, Bool isCrowded );
/// the part of its figures it shows, and how lit a column's best is
Real EndSteps_figuresAt( Real seconds );
Real EndSteps_bestAt( Real seconds, Int column );
/// the MVP's ribbon as it is stamped on: its size (0 before), and the light it lands with
struct EndStampMoment
{
	Real size, flash;
};
EndStampMoment EndSteps_ribbonAt( Real seconds );
/// when a step's motion is over, and how long it stands before it moves on by itself, 0 for never
Real EndSteps_settled( EndStep step );
Real EndSteps_stands( EndStep step, Bool isCrowded );

//-------------------------------------------------------------------------------------------------
// The steps over the end screen.
//-------------------------------------------------------------------------------------------------
enum EndFigureKind
{
	END_FIGURE_NUMBER,
	END_FIGURE_MONEY,
	END_FIGURE_TIME
};
struct EndFigure
{
	const char *label;
	Int value;												///< seconds for a time
	EndFigureKind kind;
};

/// a match that nobody wins: how long it was held
struct EndHeld
{
	UnicodeString mode;
	Bool isAlone;
	Bool hasNights;										///< the figure is the time and the track its nights, else both are the waves
	Int count, seconds;								///< the nights or the waves, and the time
	std::vector<EndFigure> figures;
	const Image *painting;
};

struct EndNoteCard
{
	UnicodeString name, why, what;
	const Image *picture;
	Color color;
	Bool isLocal;
};

struct EndMvp
{
	UnicodeString name, army;
	AsciiString general;							///< the army his general's picture is named by, empty for a mod's
	UIStyle::ArmyPicture picture;			///< then this one stands
	Bool isLocal;
	std::vector<EndFigure> figures;
	const Image *favourite;						///< the unit he built most, NULL for none
	Bool isDeadliest;									///< or the one that killed most, with its kills
	UnicodeString favouriteName;
	Int favouriteCount;
	AsciiString favouriteVoice;
	std::vector<EndNoteCard> notes;
};

struct EndStepFacts
{
	Bool isHeld;
	EndHeld held;
	Bool hasMvp;
	EndMvp mvp;
	Bool isCrowded;										///< more players than cards
	Bool isWon;												///< by the player here
	const Image *photograph;
	AsciiString film;									///< the MVP's own of that photograph, which begins as the verdict leaves; else empty
	void (*layScore)( Bool isStep );	///< lays the score for its step, or the full panel again
	void (*drawScore)( Real seconds );
};

/// from the end screen's opening on; the steps wait for the verdict to leave
void EndScreenSteps_open( GameWindow *screen, const EndStepFacts &facts );
/// the server's word on the match, which adds the steps for it.  FALSE once the panel stands: the drop is the caller's
Bool EndScreenSteps_bringXp( const OnlineXp &xp, const AsciiString &carrier );
/// TRUE while the steps stand, the wait for the verdict with them
Bool EndScreenSteps_update( void );
Bool EndScreenSteps_isOpen( void );
/// a step covers whatever is drawn under it
Bool EndScreenSteps_isCovering( void );
/// Space, Enter or a click: the step's motion ends, or the next one comes.  FALSE when none stands
Bool EndScreenSteps_press( void );
/// Escape: to the full panel.  FALSE when none stands
Bool EndScreenSteps_leave( void );
/// over a page of its own window, MatchDrop's: the steps' bar, the key, and the light between two steps
void EndScreenSteps_drawOver( const OnlineBoard &board );
void EndScreenSteps_close( void );

#endif // _END_SCREEN_STEPS_H_
