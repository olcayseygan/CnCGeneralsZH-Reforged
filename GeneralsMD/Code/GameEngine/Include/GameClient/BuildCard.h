// The card over a button of the command bar: its picture, name and kind, what it is for, its figures, and its
// price, time and key.  ControlBar::populateBuildTooltipLayout says what is on it and where it stands
// (ControlBarPopupDescription.cpp); BuildCard.cpp lays that out and draws it.  Main thread.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __BUILDCARD_H__
#define __BUILDCARD_H__

#include "Common/UnicodeString.h"

#include <vector>

class CommandButton;
class GameWindow;
class Image;
class ThingTemplate;

struct BuildCard
{
	enum Kind { KIND_NONE, KIND_UNIT, KIND_BUILDING, KIND_UPGRADE, KIND_POWER, KIND_COUNT };	///< the chip under the name
	enum Ink { INK_PLAIN, INK_GOOD, INK_BAD };

	/// words under the head; a label ("Strong vs.") takes the ink and the words hang after it
	struct Words
	{
		UnicodeString label, text;
		Ink ink;
	};
	struct Figure
	{
		Int icon;																///< ControlBarTooltipImages::ICON_*
		UnicodeString label, value, better;			///< better: with the upgrades not yet bought, empty for the same
	};
	/// a unit an upgrade changes, or an upgrade that changes the unit
	struct Row
	{
		const CommandButton *button = NULL;			///< what sells that upgrade, NULL for a general's talent
		const Image *picture;
		UnicodeString name, label, value, better;
	};

	const Image *picture = NULL;							///< a card without one has a low head, and no chip
	Kind kind = KIND_NONE;
	UnicodeString name;
	std::vector< Words > words;
	std::vector< Figure > body, weapon;				///< the left column and the right; with one empty the other fills both
	std::vector< Row > rows;
	UnicodeString cost;												///< empty when there is nothing to pay
	Bool costIsMoney = FALSE;									///< a science's price is points, in words of its own
	UnicodeString time;
	Bool timeIsReload = FALSE;
	UnicodeString key;
};

/// put a description's lines on the card, without those it has a figure for (ControlBarPopupDescription.cpp)
void BuildCard_describe( BuildCard &card, const UnicodeString &text, Int power, Bool hasReload );
/// a unit's card out of any match, for no player (ControlBarPopupDescription.cpp): button is one that trains it, and its
/// rows are every upgrade that changes one of its figures
void BuildCard_putUnit( BuildCard &card, const CommandButton *button );
/// what a build button puts on the field: a Technical's names a shell with no name, picture or weapon, built as one of
/// its variations, which share their figures
const ThingTemplate *BuildCard_builtAs( const ThingTemplate *thing );
/// lay the card out at the command bar's scale; its size on the screen, without its shadow and point
ICoord2D BuildCard_fill( const BuildCard &card );
/// how far over the foot of the bar's painting a card stands, and where: the row of its foot on the screen
Int BuildCard_footOverBar( void );
/// the point under the card's foot, x from the card's left side; without this call after a fill there is none
void BuildCard_pointAt( Int x );
/// the room the point takes under the foot
Int BuildCard_pointHeight( void );
void BuildCard_draw( GameWindow *window );

#endif // __BUILDCARD_H__
