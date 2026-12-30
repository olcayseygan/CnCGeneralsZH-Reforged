//
// What a unit wears (UnitCustomize.cpp), drawn for SoloUnits.cpp, which has the page, its stage's shutdown and the row
// under the tabs: the EQUIPPED panel on the unit's own page, and the Customize page behind it, where each slot of the
// unit (TankSkinSlot) has its skins as cards.  An owned card is worn at a press and shown on the stage; a locked one is
// only shown.  What he wears goes to zerohour.gg a moment after the last press, and at the latest as the page closes.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _UNIT_CUSTOMIZE_H_
#define _UNIT_CUSTOMIZE_H_

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/TankSkin.h"

class CommandButton;
class Image;
struct OnlineBoard;

/// what an engine's, an ability's or a building's skin burns like, on its card
const Image *skinEffectPicture( Int id );
/// a slot's name, or the ability's for the slot of one
UnicodeString skinSlotName( TankSkinSlot slot, const CommandButton *ability );

/// the Units page opens: what the account wears, asked for again
void unitCustomizeBegin( void );
void unitCustomizeEnd( void );
/// once a pass of the page
void unitCustomizeTick( void );

/** The unit whose page is up, and for a general's version of one the name of that one: what the account wears it wears on
	* both, and the page says so.  The Customize page stays open from one unit to the next, unless that has no skins. */
void unitCustomizeSetUnit( const AsciiString &templateName, const UnicodeString &name, const UnicodeString &baseName );
Bool unitCustomizeHasSkins( void );
Bool unitCustomizeIsOpen( void );
/// at its slot-th slot
void unitCustomizeOpen( Int slot );
void unitCustomizeClose( void );

/// all he wears, the last presses with it
SkinLoadout unitCustomizeLoadout( void );
/// the open page's own stage, its unit in the card he pressed last.  FALSE for a unit without art
Bool unitCustomizeOpenStage( void );

/// the panel with what the unit wears, a press on it open's with the slot's index; the next panel's top
Real unitCustomizePanel( const OnlineBoard &board, Real left, Real top, Real right, void (*open)( Int slot ) );
/// the page, its cross close's
void unitCustomizeDraw( const OnlineBoard &board, void (*close)( Int ) );

#endif // _UNIT_CUSTOMIZE_H_
