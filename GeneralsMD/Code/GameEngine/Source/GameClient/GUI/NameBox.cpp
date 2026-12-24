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

// FILE: NameBox.cpp //////////////////////////////////////////////////////////////////////////////
//
// The box a player changes his name in (NameBox.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/NameBox.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/TouchUI.h"

enum { BOX_WIDE = 560, BOX_TALL = 300, BOX_PAD = 32, FIELD_TOP = 112, FIELD_FOOT = 160, NAME_TEXT = 26 };

static NameBox s_box;
static GameWindow *s_pane = NULL;			///< over everything, while he types
static GameWindow *s_entry = NULL;
static AsciiString s_refusal;					///< the string for the last answer, empty for none
static GameWinInputFunc s_paneInput = NULL;

static IRegion2D boxOnScreen( void )
{
	enum { LEFT = 680, TOP = 390, TOUCH_TOP = 24 };
	if (!TouchUI_enabled())
		return homeRect( LEFT, TOP, LEFT + BOX_WIDE, TOP + BOX_TALL );
	IRegion2D box = homeRect( 0, TOUCH_TOP, 0, 0 );		// over the keyboard
	box.lo.x = ( TheDisplay->getWidth() - homePx( (Real)BOX_WIDE ) ) / 2;
	return homeIn( box, 0, 0, BOX_WIDE, BOX_TALL );
}

static UnicodeString typedName( void )
{
	UnicodeString name = GadgetTextEntryGetText( s_entry );
	name.trim();
	return name;
}

static void pressClose( Int )
{
	nameBoxClose();
}

static Bool canSave( void )
{
	return !( s_box.isWaiting && s_box.isWaiting() ) && typedName().getLength() >= s_box.least;
}

static void pressSave( Int )
{
	if (!canSave())
		return;
	s_refusal.clear();
	s_box.save( typedName() );
}

/// where the typed words go between the two that stay, both drawn in quiet
static IRegion2D fieldIn( const IRegion2D &box )
{
	enum { INSET = 16, GAP = 8, TEXT_AT = 7 };		// TEXT_AT: pixels, where W3DTextEntry.cpp starts the text at every size
	GameFont *font = homeFont( NAME_TEXT );
	IRegion2D field = homeIn( box, BOX_PAD, FIELD_TOP, BOX_WIDE - BOX_PAD, FIELD_FOOT );
	field.lo.x += homePx( INSET ) - TEXT_AT;
	if (!s_box.before.isEmpty())
		field.lo.x += homeWidth( s_box.before, font ) + homePx( GAP );
	field.hi.x -= homePx( INSET + GAP ) + homeWidth( s_box.after, font );
	return field;
}

static void drawBox( GameWindow *pane, WinInstanceData * )
{
	enum { KEYS = 84, KEY_TOP = 234, KEY_FOOT = 282, KEY_MIDDLE = 280, KEY_GAP = 12, UNDER_FIELD = 182, INSET = 16 };
	homePaneBegin( pane );
	homeStandOn( TRUE );
	const IRegion2D box = boxOnScreen();
	homeBoxGround( pane, box, TheGameText->fetch( "GUI:OnlineNameChange" ), KEYS, pressClose );

	const IRegion2D field = homeIn( box, BOX_PAD, FIELD_TOP, BOX_WIDE - BOX_PAD, FIELD_FOOT );
	const Int middle = ( field.lo.y + field.hi.y ) / 2;
	homeFill( field, GameMakeColor( 0, 0, 0, 200 ) );
	homeEdge( field, UIStyle::EDGE_LIT );
	homeWords( s_box.before, homeFont( NAME_TEXT ), field.lo.x + homePx( INSET ), middle, UIStyle::MUTED );
	homeWords( s_box.after, homeFont( NAME_TEXT ), field.hi.x - homePx( INSET ), middle, UIStyle::MUTED, HOME_RIGHT );

	const Int under = homeIn( box, 0, UNDER_FIELD, 0, 0 ).lo.y;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	UnicodeString count;
	count.format( u"%d / %d", typedName().getLength(), s_box.most );
	const Int countWide = homeWords( count, hint, field.hi.x, under, UIStyle::INK, HOME_RIGHT );
	const Bool isRefused = s_refusal.isNotEmpty();
	homeWords( isRefused ? TheGameText->fetch( s_refusal ) : s_box.hint, hint, field.lo.x, under, isRefused ? HOME_RED : UIStyle::MUTED, HOME_LEFT,
		field.hi.x - field.lo.x - countWide - homePx( INSET ) );

	homeKey( pane, homeIn( box, BOX_PAD, KEY_TOP, KEY_MIDDLE - KEY_GAP / 2, KEY_FOOT ), UIStyle::capitals( TheGameText->fetch( "GUI:Cancel" ) ), pressClose, 0,
		TRUE, HOME_TAB_TEXT );
	homeMainKey( pane, homeIn( box, KEY_MIDDLE + KEY_GAP / 2, KEY_TOP, BOX_WIDE - BOX_PAD, KEY_FOOT ),
		UIStyle::capitals( TheGameText->fetch( "GUI:OnlineSkinsSave" ) ), UnicodeString::TheEmptyString, pressSave, canSave(), TRUE, HOME_TAB_TEXT );
	homeStandOn( FALSE );
}

static WindowMsgHandledType boxSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	switch (msg)
	{
		case GEM_EDIT_DONE:
			pressSave( 0 );
			return MSG_HANDLED;
		case GEM_UPDATE_TEXT:
			s_refusal.clear();
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard
		case GWM_DESTROY:
			if (window == s_pane)
				s_pane = s_entry = NULL;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

/// what the field makes nothing of ends here: Escape closes the box as it is let go
static WindowMsgHandledType boxInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR)
		return s_paneInput( window, msg, mData1, mData2 );
	if (mData1 == KEY_ESC && BitTest( mData2, KEY_STATE_UP ))
		nameBoxClose();
	return MSG_HANDLED;
}

void nameBoxOpen( const NameBox &box )
{
	if (s_pane)
		return;
	s_box = box;
	s_refusal.clear();
	s_pane = homeMakePane( NULL, "NameBox.wnd:Box", boxSystem, drawBox );
	s_paneInput = s_pane->winGetInputFunc();
	s_pane->winSetInputFunc( boxInput );
	s_pane->winSetPosition( 0, 0 );
	s_pane->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );

	s_entry = homeMakeEntry( s_pane, "NameBox.wnd:Entry", s_pane );
	homeStandOn( TRUE );
	homeEntry( s_entry, fieldIn( boxOnScreen() ), UnicodeString::TheEmptyString, s_box.most );
	s_entry->winSetFont( homeFont( NAME_TEXT ) );
	homeStandOn( FALSE );
	// the box draws the field, with what stands beside the name in it
	GadgetTextEntrySetEnabledColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetEnabledBorderColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteBorderColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetText( s_entry, s_box.name );
	TheWindowManager->winSetModal( s_pane );
	TheWindowManager->winSetFocus( s_entry );
}

void nameBoxClose( void )
{
	if (s_pane == NULL)
		return;
	TheWindowManager->winDestroy( s_pane );
	s_pane = s_entry = NULL;
	TheWindowManager->winSetFocus( s_box.page );
}

void nameBoxRefuse( const char *label )
{
	s_refusal = label;
}
