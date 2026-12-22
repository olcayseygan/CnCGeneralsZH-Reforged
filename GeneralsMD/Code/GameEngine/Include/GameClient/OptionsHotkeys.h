// The options screen's Hotkeys page.  OptionsMenu.cpp lays the commands out as rows of a page, so the rail,
// the scrolling and the search take them like any setting; OptionsMenuHotkeys.cpp has their keys and draws
// the rest of the page.  The keys are written on Accept like every other setting.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include <vector>

#include "GameClient/GameWindow.h"

enum { HOTKEY_CELL_WIDTH = 164 };	///< a command row's key, the row's right end, at 1080

/// a command as the page lists it
struct HotkeyLine
{
	const char *section;				///< the head it stands under, Head<section> in the layout
	Int command;
	AsciiString id;							///< its CommandMap.ini name
	UnicodeString name;
};

void OptionsHotkeysInit( void );
void OptionsHotkeysUpdate( void );
Bool OptionsHotkeysSystem( UnsignedInt msg, GameWindow *control );
Bool OptionsHotkeysKey( UnsignedByte key, Int state );
void OptionsHotkeysSave( void );
void OptionsHotkeysClose( void );

/// every command of either key scheme, section by section
std::vector< HotkeyLine > OptionsHotkeysLines( void );
Bool OptionsHotkeysHas( Int command );							///< whether the scheme shown has the command
Bool OptionsHotkeysIsPicked( Int command );
UnicodeString OptionsHotkeysSays( Int command );		///< what the search's pane says of a command
/// the plate a row's name stands on, and a command's key beside it
void OptionsHotkeysDrawPlate( const IRegion2D &plate, Bool picked, Bool hovered );
void OptionsHotkeysDrawCell( Int command, const IRegion2D &cell );
/// the input of a command's row, whose user data is the command
WindowMsgHandledType OptionsHotkeysRowInput( GameWindow *row, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

void OptionsMenuShowCommand( Int command );					///< the open page scrolled to a command picked on the keyboard
void OptionsMenuCommandsChanged( void );						///< the other scheme is shown, which has other commands
