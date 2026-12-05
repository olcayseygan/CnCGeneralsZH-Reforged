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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GadgetComboBox.cpp ///////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: ListBox.cpp
//
// Created:   Dean Iverson, March 1998
//						Colin Day, June 2001
//
// Desc:      ListBox GUI control
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/Language.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Debug.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GameWindowGlobal.h"
#include "GameClient/Display.h"
#include "GameClient/TouchBox.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"

// DEFINES ////////////////////////////////////////////////////////////////////

// PRIVATE TYPES //////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

// PUBLIC DATA ////////////////////////////////////////////////////////////////

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////

// The open list's height for this many lines.  A list row is a line of text and one pixel
// (GadgetListBox's computeTotalHeight); EA allowed two, so a list that scrolls showed the top of one
// more row under its last, cut in half.  A list that fits keeps EA's slack.
static Int rowsHeight( WinInstanceData *listInstData, Int lines, Bool scrolls )
{
	const Int fontHeight = TheWindowManager->winFontHeight( listInstData->getFont() );
	return (fontHeight + (scrolls ? 1 : 2)) * lines + (scrolls ? 6 : 4);
}

// Whether the open list shows every entry, with no scroll bar.  A box given a pitch does so whenever
// they all fit its room, maxDisplay or not: a scrolling list grown to a row's foot would show the
// next entry cut in half in the strip it gained.
static Bool showsAll( const ComboBoxData *comboData, WinInstanceData *listInstData )
{
	if( comboData->entryCount <= comboData->maxDisplay )
		return TRUE;
	return comboData->dropDownPitch > 0
		&& rowsHeight( listInstData, comboData->entryCount, FALSE ) <= comboData->dropDownRoom;
}

// A box given a pitch (a lobby's rules rows) grows a list that shows every entry to a whole number of
// pitches, so it ends on the foot of a row below instead of halfway down one, as long as that stays
// within its room; a list that already fills the room stops at the room's foot.  One that does not
// fit below opens upwards when it fits above, its top on the top of a row there, and *up says so.
// A list that scrolls keeps its own height, whole rows only, and opens down unless only the room
// above holds it (the skirmish room's lowest seats, whose lists ran off the screen's foot).
static Int dropDownHeight( const ComboBoxData *comboData, WinInstanceData *listInstData, Int lines, Bool scrolls,
													 Bool *up = NULL )
{
	if( up )
		*up = FALSE;
	Int height = rowsHeight( listInstData, lines, scrolls );
	const Int pitch = comboData->dropDownPitch;
	if( pitch > 0 && !scrolls )
	{
		const Int snapped = (height + pitch - 1) / pitch * pitch;
		if( snapped <= comboData->dropDownRoom )
			height = snapped;
		else if( height <= comboData->dropDownRoom )
			height = comboData->dropDownRoom;
		else if( snapped <= comboData->dropDownRoomAbove )
		{
			height = snapped;
			if( up )
				*up = TRUE;
		}
	}
	else if( pitch > 0 && height > comboData->dropDownRoom && height <= comboData->dropDownRoomAbove && up )
		*up = TRUE;
	return height;
}

// Lay the combo box out round its open list: below the box as EA did, or above it, the box's
// window moved up by the list's height so the list sits inside it, and moved back by HideListBox.
static void placeOpenList( GameWindow *window, ComboBoxData *comboData, GameWindow *listBox,
													 const ICoord2D &winSize, Int listX, Int listHeight, Bool up )
{
	window->winSetSize( winSize.x, winSize.y + listHeight );
	listBox->winSetSize( listX, listHeight );
	if( !up )
	{
		listBox->winSetPosition( 0, winSize.y );
		return;
	}
	Int x, y;
	window->winGetPosition( &x, &y );
	window->winSetPosition( x, y - listHeight );
	comboData->dropUpShift = listHeight;
	listBox->winSetPosition( 0, 0 );
	if( comboData->editBox )
		comboData->editBox->winSetPosition( 0, listHeight );
	if( comboData->dropDownButton )
	{
		ICoord2D button;
		comboData->dropDownButton->winGetSize( &button.x, &button.y );
		comboData->dropDownButton->winSetPosition( winSize.x - button.x, listHeight );
	}
}

static void bringComboToFront(GameWindow *window);

// The phone UI's combo: its list opens as a full-screen sheet (TouchBox::Sheet) of TouchUI_listRow
// rows, instead of a dropdown under a box a finger can barely hit.  The combo window itself grows to
// the whole screen while the sheet is up, so the window manager asks it first for every press (it is
// the lone window): a press on a row picks it, a press anywhere else (BACK among it) is the box's own
// release and closes the sheet.  Its field and caret hide and its draw is the sheet's frame; all of
// it comes back as it was when the list hides.  One sheet at a time, as one combo at a time is the
// lone window.
static GameWindow *theSheetCombo = NULL;
static GameWinDrawFunc theSheetComboDraw = NULL;
static ICoord2D theSheetComboPosition;
static ICoord2D theSheetComboSize;
static Bool theSheetEditHidden = FALSE;
static Bool theSheetButtonHidden = FALSE;
static GameWinDrawFunc theSheetListDraw = NULL;		///< the list's own draw, back when the sheet closes
static DisplayString *theSheetTitle = NULL;				///< the sheet's title: the box's own text, when it has one

/// a sheet row's words stand this far in from the row's left
static const Real SHEET_ROW_TEXT_INSET_DP = 12.0f;
static const Int SHEET_PICKED_FILL_ALPHA = 110;
static const Int SHEET_ROW_RULE_ALPHA = 90;
static const Int SHEET_TEXT_SHADOW_ALPHA = 160;
/// a long list's thumb: this wide at the rows' right edge, never shorter than the least
static const Real SHEET_THUMB_DP = 3.0f;
static const Real SHEET_THUMB_LEAST_DP = 24.0f;

static void drawComboSheet( GameWindow *window, WinInstanceData *instData )
{
	// opaque to the screen's edges: a box opened from another sheet (a room seat's) hides that sheet whole
	TheDisplay->drawFillRect( 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), UIStyle::GROUND );
	const TouchBox::Sheet sheet = TouchBox::sheet( FALSE );
	// a box that carries words of its own (a room seat's, its field's label) names the sheet with them
	const UnicodeString words = window->winGetText();
	DisplayString *title = NULL;
	if( theSheetTitle && !words.isEmpty() )
	{
		GameFont *font = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
		const UnicodeString fitted = UIStyle::fitText( UIStyle::capitals( words ), font, sheet.title.hi.x - sheet.title.lo.x );
		if( theSheetTitle->getFont() != font )
			theSheetTitle->setFont( font );
		if( theSheetTitle->getText().compare( fitted ) != 0 )
			theSheetTitle->setText( fitted );
		title = theSheetTitle;
	}
	TouchBox::drawSheet( sheet, title, UIStyle::KEY_NORMAL, FALSE );
}

/* The sheet's rows, flat on the sheet: a faint rule under each, the picked one lit as a sheet's picked key is,
	 the words a finger's width in from the row's left and on its middle.  The list's own draw put EA's glossy
	 bar under the pick, its words 5 to 9 pixels from a border that doubled the sheet's rule under its bar. */
static void drawComboSheetList( GameWindow *window, WinInstanceData *instData )
{
	ListboxData *list = (ListboxData *)window->winGetUserData();
	if( list == NULL || list->listData == NULL )
		return;
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	IRegion2D clip;
	clip.lo.x = x;
	clip.lo.y = y;
	clip.hi.x = x + width;
	clip.hi.y = y + height;
	const Int inset = TouchUI_dp( SHEET_ROW_TEXT_INSET_DP );
	const Color shadow = GameMakeColor( 0, 0, 0, SHEET_TEXT_SHADOW_ALPHA );
	Int drawY = y - list->displayPos;
	for( Int i = 0; i < list->endPos; drawY += list->listData[ i ].height + 1, i++ )
	{
		const Int rowHeight = list->listData[ i ].height + 1;
		if( drawY + rowHeight <= clip.lo.y )
			continue;
		if( drawY >= clip.hi.y )
			break;
		const Int top = max( drawY, clip.lo.y ), bottom = min( drawY + rowHeight, clip.hi.y );
		Bool picked = !list->multiSelect && i == list->selectPos;
		for( Int s = 0; list->multiSelect && list->selections && list->selections[ s ] >= 0 && !picked; s++ )
			picked = list->selections[ s ] == i;
		if( picked )
		{
			TheDisplay->drawFillRect( x, top, width, bottom - top, UIStyle::withAlpha( UIStyle::EDGE, SHEET_PICKED_FILL_ALPHA ) );
			TheDisplay->drawOpenRect( x, top, width, bottom - top, 1.0f, UIStyle::EDGE_LIT );
		}
		else if( drawY + rowHeight - 1 < clip.hi.y )
			TheDisplay->drawFillRect( x, drawY + rowHeight - 1, width, 1, UIStyle::withAlpha( UIStyle::FRAME, SHEET_ROW_RULE_ALPHA ) );
		ListEntryCell *cells = list->listData[ i ].cell;
		Int columnX = x;
		for( Int c = 0; cells && c < list->columns; c++ )
		{
			const Int columnWidth = list->columns == 1 ? width : list->columnWidth[ c ];
			IRegion2D cell;
			cell.lo.x = columnX;
			cell.lo.y = top;
			cell.hi.x = min( columnX + columnWidth, clip.hi.x );
			cell.hi.y = bottom;
			if( cells[ c ].cellType == LISTBOX_TEXT && cells[ c ].data )
			{
				DisplayString *words = (DisplayString *)cells[ c ].data;
				if( words->getFont() != window->winGetFont() )
					words->setFont( window->winGetFont() );
				Int textWidth, textHeight;
				words->getSize( &textWidth, &textHeight );
				words->setClipRegion( &cell );
				words->draw( columnX + inset, drawY + ( rowHeight - textHeight ) / 2, cells[ c ].color, shadow );
			}
			else if( cells[ c ].cellType == LISTBOX_IMAGE && cells[ c ].data )
			{
				const Int side = min( rowHeight - 2, cells[ c ].height > 0 ? cells[ c ].height : rowHeight - 2 );
				const Int imageTop = drawY + ( rowHeight - side ) / 2;
				if( imageTop >= clip.lo.y && imageTop + side <= clip.hi.y )
					TheDisplay->drawImage( (const Image *)cells[ c ].data, columnX + inset, imageTop, columnX + inset + side, imageTop + side );
			}
			columnX += columnWidth;
		}
	}
	// a list longer than the sheet: a thin thumb at its right edge says how much there is and where the finger is
	const Int total = list->totalHeight + 4;
	if( total > height )
	{
		const Int bar = max( 2, TouchUI_dp( SHEET_THUMB_DP ) );
		const Int thumb = max( TouchUI_dp( SHEET_THUMB_LEAST_DP ), height * height / total );
		const Int travel = max( 1, total - height );
		const Int thumbTop = y + ( height - thumb ) * min( max( 0, list->displayPos ), travel ) / travel;
		TheDisplay->drawFillRect( x + width - bar, y, bar, height, UIStyle::withAlpha( UIStyle::FRAME, SHEET_ROW_RULE_ALPHA ) );
		TheDisplay->drawFillRect( x + width - bar, thumbTop, bar, thumb, UIStyle::EDGE_LIT );
	}
}

static void openComboSheet( GameWindow *window, GameWindow *listBox )
{
	ListboxData *listData = (ListboxData *)listBox->winGetUserData();
	ComboBoxData *comboData = (ComboBoxData *)window->winGetUserData();
	if( listData == NULL || comboData == NULL )
		return;

	theSheetCombo = window;
	theSheetComboDraw = window->winGetDrawFunc();
	window->winGetPosition( &theSheetComboPosition.x, &theSheetComboPosition.y );
	window->winGetSize( &theSheetComboSize.x, &theSheetComboSize.y );
	theSheetEditHidden = comboData->editBox && comboData->editBox->winIsHidden();
	theSheetButtonHidden = comboData->dropDownButton && comboData->dropDownButton->winIsHidden();

	bringComboToFront( window );
	listBox->winHide( FALSE );
	if( comboData->editBox )
		comboData->editBox->winHide( TRUE );
	if( comboData->dropDownButton )
		comboData->dropDownButton->winHide( TRUE );
	// the finger drags the rows; the bar and its arrows would only narrow them
	if( listData->upButton )
		listData->upButton->winHide( TRUE );
	if( listData->downButton )
		listData->downButton->winHide( TRUE );
	if( listData->slider )
		listData->slider->winHide( TRUE );

	// the whole screen, wherever the combo's parent stands
	const Int screenWidth = (Int)TheDisplay->getWidth();
	const Int screenHeight = (Int)TheDisplay->getHeight();
	ICoord2D parentAt = { 0, 0 };
	if( window->winGetParent() )
		window->winGetParent()->winGetScreenPosition( &parentAt.x, &parentAt.y );
	window->winSetPosition( -parentAt.x, -parentAt.y );
	window->winSetSize( screenWidth, screenHeight );
	window->winSetDrawFunc( drawComboSheet );
	if( theSheetTitle == NULL )
		theSheetTitle = TheDisplayStringManager->newDisplayString();
	theSheetListDraw = listBox->winGetDrawFunc();
	listBox->winSetDrawFunc( drawComboSheetList );

	/* the rows fill the sheet's body from its top, whole rows; a list longer than the body ends on half a row, so
		 the cut row says more lie under it (17 teams showed None to 5 as whole rows, a list that looked complete) */
	const TouchBox::Sheet sheet = TouchBox::sheet( FALSE );
	const Int roomHeight = sheet.body.hi.y - sheet.body.lo.y;
	const Int row = max( 1, listData->minRowHeight ) + 1;
	Int height = listData->totalHeight + 4;
	if( height > roomHeight )
		height = max( row, ( roomHeight - 4 ) / row * row - row / 2 ) + 4;
	listBox->winSetSize( sheet.body.hi.x - sheet.body.lo.x, height );
	listBox->winSetPosition( sheet.body.lo.x, sheet.body.lo.y );

	// the picked row in sight
	Int picked = -1;
	GadgetListBoxGetSelected( listBox, &picked );
	if( picked > 0 && listData->totalHeight + 4 > height )
		GadgetListBoxSetTopVisibleEntry( listBox, max( 0, picked - 1 ) );
}

static Bool closeComboSheet( GameWindow *window )
{
	if( window == NULL || window != theSheetCombo )
		return FALSE;
	theSheetCombo = NULL;
	ComboBoxData *comboData = (ComboBoxData *)window->winGetUserData();
	GameWindow *listBox = GadgetComboBoxGetListBox( window );
	if( listBox )
	{
		listBox->winHide( TRUE );
		listBox->winSetDrawFunc( theSheetListDraw );
	}
	theSheetListDraw = NULL;
	if( theSheetTitle )
	{
		TheDisplayStringManager->freeDisplayString( theSheetTitle );
		theSheetTitle = NULL;
	}
	window->winSetDrawFunc( theSheetComboDraw );
	window->winSetPosition( theSheetComboPosition.x, theSheetComboPosition.y );
	// GGM_RESIZED, with the list hidden, puts the list, the field and the caret back on the box
	window->winSetSize( theSheetComboSize.x, theSheetComboSize.y );
	if( comboData && comboData->editBox )
		comboData->editBox->winHide( theSheetEditHidden );
	if( comboData && comboData->dropDownButton )
		comboData->dropDownButton->winHide( theSheetButtonHidden );
	if( TheWindowManager && TheWindowManager->winGetLoneWindow() == window )
		TheWindowManager->winSetLoneWindow( NULL );
	return TRUE;
}

/// no window, or one whose user data is no ComboBoxData (a text entry standing where a box stands, as
/// a skirmish room's first seat does): every public call below leaves it alone instead of reading
/// that data as a combo's
static Bool notCombo( GameWindow *window )
{
	return window == NULL || BitTest( window->winGetStyle(), GWS_COMBO_BOX ) == FALSE;
}

///////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
void HideListBox(GameWindow * window);

// bringComboToFront ==========================================================
/** An open drop-down list grows downwards over whatever the .wnd file put
	* underneath it, and children are drawn last-in-list-first, so a label
	* declared before the combo box paints on top of the open list.  Move the
	* combo box, and every ancestor up to but not including the parentless top
	* level window (whose order is the window manager's modal business), to the
	* front of its own parent's child list. */
//=============================================================================
static void bringComboToFront(GameWindow *window)
{
	for( GameWindow *onTop = window; onTop && onTop->winGetParent(); onTop = onTop->winGetParent() )
		onTop->winBringToTop();
}

// GadgetComboBoxInput =========================================================
/** Handle input for Combo box */
//=============================================================================
WindowMsgHandledType GadgetComboBoxInput( GameWindow *window, UnsignedInt msg,
												 WindowMsgData mData1, WindowMsgData mData2 )
{
//	ComboBoxData *combo = (ComboBoxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();
	GameWindow *editBox = GadgetComboBoxGetEditBox(window);
	switch (msg)
	{

		// ------------------------------------------------------------------------
		case GWM_CHAR:
		{

			switch (mData1)
			{
				
				// --------------------------------------------------------------------
				case KEY_DOWN:
				case KEY_RIGHT:
				case KEY_TAB:

					if( BitTest( mData2, KEY_STATE_DOWN ) )
					{
						if( mData1 == KEY_TAB && BitTest( mData2, KEY_STATE_SHIFT ) )	// Shift+Tab goes back
							TheWindowManager->winPrevTab(window);
						else
							TheWindowManager->winNextTab(window);
					}
					break;

				// --------------------------------------------------------------------
				case KEY_UP:
				case KEY_LEFT:

					if( BitTest( mData2, KEY_STATE_DOWN ) )
						TheWindowManager->winPrevTab(window);
					break;

				// --------------------------------------------------------------------
				default:
					return TheWindowManager->winSendInputMsg( editBox, GWM_CHAR, mData1, mData2 );

			}  // end switch( mData1 )

			break;

		}  // end case char

		// ------------------------------------------------------------------------
		// A closed box does nothing with the wheel, and EA's code still called it handled, so a wheel over
		// any box died there: a staging room's seats, which are mostly boxes, would not scroll under the
		// pointer.  The wheel goes on to the box's parents now; an open list scrolls itself, its own window.
		case GWM_WHEEL_DOWN:
		case GWM_WHEEL_UP:
			return MSG_IGNORED;

		// ------------------------------------------------------------------------
		case GWM_LEFT_UP:
		{
			ComboBoxData *comboData = (ComboBoxData *)window->winGetUserData();
				ICoord2D winSize;
				//ICoord2D winPosition;
				ICoord2D newSize;
				Int listX =0;
				Int multiplier;
				comboData->dontHide = FALSE;
				AudioEventRTS buttonClick("GUIClick");

				if( TheAudio )
				{
					TheAudio->addAudioEvent( &buttonClick );
				}  // end if

				GameWindow *listBox = GadgetComboBoxGetListBox(window);
				if (listBox)
				{
					TheWindowManager->winSetLoneWindow(window);
					// If the Listbox isn't showing, Show it: the phone UI's sheet, or EA's dropdown
					if(listBox->winIsHidden() && TouchUI_enabled())
						openComboSheet( window, listBox );
					else if(listBox->winIsHidden())
					{
						bringComboToFront(window);
						listBox->winHide(FALSE);
						window->winGetSize(&winSize.x, &winSize.y);
						WinInstanceData *listInstData = listBox->winGetInstanceData();
						ListboxData *listData = (ListboxData *)listBox->winGetUserData();
						// If we have less entries then our max display is set to, only show
						// those entries and not additional blank lines.  Also, just so it looks
						// pretty, hide the list box's sliders if we don't need to scroll.
						if(showsAll( comboData, listInstData ))
						{
							multiplier = comboData->entryCount;
							listX = winSize.x;// + 16;
							// a pitched list past its maxDisplay may have been scrolled; it shows all now
							if( comboData->dropDownPitch > 0 )
								GadgetListBoxSetTopVisibleEntry( listBox, 0 );
							
							if(listData->upButton)
								listData->upButton->winHide(TRUE);
							if(listData->downButton)
								listData->downButton->winHide(TRUE);
							if(listData->slider)
								listData->slider->winHide(TRUE);
						}
						else
						{
							multiplier = comboData->maxDisplay;
							listX = winSize.x;
							if(listData->upButton)
								listData->upButton->winHide(FALSE);
							if(listData->downButton)
								listData->downButton->winHide(FALSE);
							if(listData->slider)
								listData->slider->winHide(FALSE);
							
						}
						
						Bool up;
						newSize.y = dropDownHeight( comboData, listInstData, multiplier, !showsAll( comboData, listInstData ), &up );
						placeOpenList( window, comboData, listBox, winSize, listX, newSize.y, up );
					}
					// if the Listbox was showing, hide it.
					else
					{
						HideListBox(window);
					}
				}			break;

		}  // end left click, left up

		// ------------------------------------------------------------------------
		case GWM_RIGHT_UP:
		{
			break;

		}  // end right up, right click

/*
		// ------------------------------------------------------------------------
		case GWM_MOUSE_ENTERING:
		{

			if( BitTest( instData->getStyle(), GWS_MOUSE_TRACK ) ) 
			{

				BitSet( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																						GBM_MOUSE_ENTERING,
																						(WindowMsgData)window, 
																						0 );
				TheWindowManager->winSetFocus( window );

			}  // end if

			break;

		}  //  end mouse entering

		// ------------------------------------------------------------------------
		case GWM_MOUSE_LEAVING:
		{

			if( BitTest( instData->getStyle(), GWS_MOUSE_TRACK )) 
			{

				BitClear( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																						GBM_MOUSE_LEAVING,
																						(WindowMsgData)window, 
																						0 );
			}  // end if

			break;

		}  // end mouse leaving
*/

		// ------------------------------------------------------------------------
		case GWM_LEFT_DRAG:

			if (BitTest( instData->getStyle(), GWS_MOUSE_TRACK ) )
				TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																						GGM_LEFT_DRAG,
																						(WindowMsgData)window, 
																						0 );
			break;

		// ------------------------------------------------------------------------
//		case GWM_LEFT_DOWN:

			// we want to eat the down... so we may receive the up.
//			return MSG_HANDLED;

		//-------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch msg

	return MSG_HANDLED;

}  // end GadgetComboBoxInput

// HideListBox ================================================================
/** Called to close the listbox if it is opened */
//=============================================================================
void HideListBox(GameWindow * window)
{
	ICoord2D winSize;
	ICoord2D newSize;
	if( notCombo( window ) )
		return;
	GameWindow *listBox = GadgetComboBoxGetListBox(window);
	if (!listBox)
		return;

	// the phone UI's sheet puts the box back as it found it
	if( closeComboSheet( window ) )
		return;

	if(!listBox->winIsHidden())
	{
		listBox->winHide(TRUE);
		GameWindow *editBox = GadgetComboBoxGetEditBox(window);
		editBox->winGetSize(&winSize.x, &winSize.y);
		window->winGetSize(&newSize.x, &newSize.y);
		window->winSetSize(newSize.x, winSize.y );	// GGM_RESIZED puts the edit box and button back at the top
		// a list that opened upwards moved the box up over it (placeOpenList)
		ComboBoxData *comboData = (ComboBoxData *)window->winGetUserData();
		if( comboData && comboData->dropUpShift )
		{
			Int x, y;
			window->winGetPosition( &x, &y );
			window->winSetPosition( x, y + comboData->dropUpShift );
			comboData->dropUpShift = 0;
		}
		/* A closed box is no longer the window manager's lone window.  Retail left it lone after a pick
			 until a press landed elsewhere, and a lone box that has nothing open did harm: asked for the
			 point before the windows over it, and on the release that opened it again let go with a
			 GGM_CLOSE that shut the list it had just opened (the UI walker's "snaps shut", which came
			 back on a screen reached through another one).  The GGM_CLOSE that letting go sends lands
			 here again with the list already hidden, so this runs once. */
		if( TheWindowManager && TheWindowManager->winGetLoneWindow() == window )
			TheWindowManager->winSetLoneWindow( NULL );
	}
}

// GadgetListBoxSystem ========================================================
/** Handle system messages for list box */
//=============================================================================
WindowMsgHandledType GadgetComboBoxSystem( GameWindow *window, UnsignedInt msg,
													WindowMsgData mData1, WindowMsgData mData2 )
{
//	ListboxData *list = (ListboxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();
	ComboBoxData *comboData = (ComboBoxData *)window->winGetUserData();
	switch( msg )
	{
		// ------------------------------------------------------------------------
		case GGM_SET_LABEL:
		{
			instData->setText(*(UnicodeString*)mData1);
			break;

		}  // end set lavel

		// ------------------------------------------------------------------------
		case GCM_GET_TEXT:
		{
			if(comboData->editBox)
				*(UnicodeString*)mData2 = GadgetTextEntryGetText(comboData->editBox);
			break;
		} // end Get text

		// ------------------------------------------------------------------------
		case GCM_SET_TEXT:
		{
			if (comboData->editBox)
				GadgetTextEntrySetText(comboData->editBox,*(const UnicodeString*)mData1);
			break;

		}  // end set text

		case GEM_UPDATE_TEXT:
		{
			TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																	GCM_UPDATE_TEXT,
																	(WindowMsgData)window, 
																	0 );
			if (comboData->listBox)
			{
				GadgetListBoxSetSelected(comboData->listBox, -1);
				HideListBox(window);
			}
			break;
		}

		// ------------------------------------------------------------------------
		// if we get sent an edit done message from the text box, lets notify the parent
		case GEM_EDIT_DONE:
		{
			if ((GameWindow *)mData1 == comboData->editBox)
			{
				HideListBox(window);
				// mData2 1: Enter in the edit box, where a pick from the list sends 0
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																		GCM_SELECTED,
																		(WindowMsgData)window,
																		1 );
			}
			break;
		}
		// ------------------------------------------------------------------------
		// Set the selection in the listbox, this will trigger the listbox selected message 
		// which will set the edit box.
		case GCM_SET_SELECTION:
		{		
			GameWindow *listBox = GadgetComboBoxGetListBox(window);					
			if(listBox)
			{
				if( !listBox->winIsHidden() && mData2 == TRUE )
					comboData->dontHide = TRUE;

				GadgetListBoxSetSelected(listBox, (Int)mData1);
			}
			break;
		}
		// ------------------------------------------------------------------------
		// Get what the listbox has selected.
		case GCM_GET_SELECTION:
		{
			if(comboData->listBox)
				GadgetListBoxGetSelected(comboData->listBox, (Int *)mData2);
			else
			{
				DEBUG_ASSERTCRASH(0,("We don't have a listbox as part of the combo box"));
				*(Int *)mData2 = -1;
			}
			break;
		} //case GCM_GET_SELECTION:
		// ------------------------------------------------------------------------
		// Set the User Data for the specified listbox element
		case GCM_SET_ITEM_DATA:
		{
			if(comboData->listBox)
			{
				GadgetListBoxSetItemData(comboData->listBox, (void *)mData2, (Int)mData1 );
			}

			break;
		}
		// ------------------------------------------------------------------------
		// Get the user Data for the specified listbox element
		case GCM_GET_ITEM_DATA:
		{
			if(comboData->listBox)
			{
				*(void **)mData2 = GadgetListBoxGetItemData(comboData->listBox, (Int) mData1, 0);
			}
			break;
		}
		// ------------------------------------------------------------------------
		// Pass onto the parent window the selection the listbox just made
		case GLM_SELECTED:
		{
				if((GameWindow *) mData1 == comboData->listBox)
				{
					if( comboData->dontHide == TRUE )
					{
						comboData->dontHide = FALSE;
					}
					else
						HideListBox(window);
					
					// Nothing was actually selected, so we just want to 
					if( mData2 == -1)
					{
						break;
					}

					//Grab the text that was selected
					UnicodeString tempUString;
					Color color;
					tempUString = GadgetListBoxGetTextAndColor( comboData->listBox, &color, mData2, 0 );
									
					GadgetTextEntrySetTextColor(comboData->editBox, color);

					GadgetTextEntrySetText(comboData->editBox, tempUString);

					TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																		GCM_SELECTED,
																		(WindowMsgData)window, 
																		0 );
				}
			break;
		}
		
		// ------------------------------------------------------------------------
		case GGM_LEFT_DRAG:
		{

			break;

		}  // end left drag

		// ------------------------------------------------------------------------
		case GCM_DEL_ALL:
		{
			if ( comboData->listBox )
				GadgetListBoxReset(comboData->listBox);
			if ( comboData->editBox )
				GadgetTextEntrySetText(comboData->editBox, UnicodeString::TheEmptyString );
			comboData->entryCount = 0;
			//HideListBox(window);	
			break;

		}  // end delete all

		// ------------------------------------------------------------------------
		case GCM_DEL_ENTRY:
		{
			
			break;

		}  // end delete entry
		// ------------------------------------------------------------------------
		case GGM_CLOSE:
		{
			HideListBox(window);
			break;

		}  // end delete entry

		// ------------------------------------------------------------------------
		case GCM_ADD_ENTRY:
		{
			GameWindow *listBox = GadgetComboBoxGetListBox(window);
			ListboxData *listData = (ListboxData *)listBox->winGetUserData();
			
			Int addedIndex = -1;
			if( listBox )
			{
				//Increase our internal entry count
				comboData->entryCount++;
				//If we've exceeded the set listlength, resize it to twice the size
				if(comboData->entryCount >= listData->listLength)
					GadgetListBoxSetListLength(listBox,listData->listLength * 2);
				//Add the entry to the Listbox
				addedIndex = GadgetListBoxAddEntryText( listBox, *(UnicodeString*)mData1, mData2, -1, 0 );
				// an open sheet keeps its place; the box's own list is laid out when the sheet closes
				if( window == theSheetCombo )
					return( (WindowMsgHandledType) addedIndex );

				// Now resize the list box
				ICoord2D winSize;
				ICoord2D newSize;
				ICoord2D editBoxSize;
				Int listX;
				Int multiplier;
				WinInstanceData *listInstData = listBox->winGetInstanceData();
				GameWindow *editBox = GadgetComboBoxGetEditBox(window);
				window->winGetSize(&winSize.x, &winSize.y);
				editBox->winGetSize(&editBoxSize.x, &editBoxSize.y);
				// If the listbox has less entries then the MaxDisplay, size it smaller
				if(showsAll( comboData, listInstData ))
				{							
					multiplier = comboData->entryCount;
					listX = winSize.x + 16;
					if(listData->upButton)
						listData->upButton->winHide(TRUE);
					if(listData->downButton)
						listData->downButton->winHide(TRUE);
					if(listData->slider)
						listData->slider->winHide(TRUE);
				}
				else
				{
					//Else size it to the MaxDisplay Size
					multiplier = comboData->maxDisplay;
					listX = winSize.x;
					if(listData->upButton)
						listData->upButton->winHide(FALSE);
					if(listData->downButton)
						listData->downButton->winHide(FALSE);
					if(listData->slider)
						listData->slider->winHide(FALSE);
				}
				newSize.y = dropDownHeight( comboData, listInstData, multiplier, !showsAll( comboData, listInstData ) );
				if( comboData->dropUpShift == 0 )	// a list open upwards keeps its place over the box
					listBox->winSetPosition(0, editBoxSize.y);
				listBox->winSetSize(listX , newSize.y);
			}

			return( (WindowMsgHandledType) addedIndex );
		}  // end add entry
	
		
		// ------------------------------------------------------------------------
		case GWM_CREATE:
			break;

		// ------------------------------------------------------------------------
		case GGM_RESIZED:
		{
			Int width = (Int)mData1;
			Int height = (Int)mData2;
			ICoord2D dropDownSize;

			// get needed window sizes
			
			comboData->dropDownButton->winGetSize( &dropDownSize.x, &dropDownSize.y );
		
			GameWindow *listBox = GadgetComboBoxGetListBox(window);
			if (listBox->winIsHidden())
			{
				if (listBox)
					listBox->winSetSize(width,height);
					
				if( comboData->dropDownButton )
				{
					comboData->dropDownButton->winSetPosition( width - dropDownSize.x, 0 );
				}

				if( comboData->editBox )
				{
					comboData->editBox->winSetPosition(  0,  0 );
					comboData->editBox->winSetSize( width - dropDownSize.x, height );
				}
			}
			break;

		}  // end resized

		// ------------------------------------------------------------------------

		// ------------------------------------------------------------------------
		case GWM_DESTROY:
		{
			TheWindowManager->winSetLoneWindow(NULL); // if we are transitioning screens, close all combo boxes
			if( theSheetCombo == window )
				theSheetCombo = NULL;
			if (comboData)
			{
				delete(comboData);
				comboData = NULL;
			}
			break;
		}  // end destroy

		// ------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// If we're losing focus
			if( mData1 == FALSE )
			{
				BitClear( instData->m_state, WIN_STATE_HILITED );
			}
			else
			{
				BitSet( instData->m_state, WIN_STATE_HILITED );
			}

			TheWindowManager->winSendSystemMsg( window->winGetOwner(), 
																					GGM_FOCUS_CHANGE,
																					mData1, 
																					window->winGetWindowId() );

			Bool wantsFocus = FALSE;
			GameWindow *editBox = GadgetComboBoxGetEditBox(window);
			// we need to tell the text entry box to take the focus.
			TheWindowManager->winSendSystemMsg( editBox, GWM_INPUT_FOCUS, mData1, (WindowMsgData)&wantsFocus );
			
			*(Bool*)mData2 = TRUE;
			break;

		}  // end input focus


		case GBM_SELECTED:
		{
			// See if the drop down button was selected
			if( (GameWindow *)mData1 == comboData->dropDownButton )
			{
				ICoord2D winSize;
				//ICoord2D winPosition;
				ICoord2D newSize;
				Int listX =0;
				Int multiplier;
				comboData->dontHide = FALSE;
				GameWindow *listBox = GadgetComboBoxGetListBox(window);
				if (listBox)
				{
					TheWindowManager->winSetLoneWindow(window);
					// If the Listbox isn't showing, Show it: the phone UI's sheet, or EA's dropdown
					if(listBox->winIsHidden() && TouchUI_enabled())
						openComboSheet( window, listBox );
					else if(listBox->winIsHidden())
					{
						bringComboToFront(window);
						listBox->winHide(FALSE);
						window->winGetSize(&winSize.x, &winSize.y);
						WinInstanceData *listInstData = listBox->winGetInstanceData();
						ListboxData *listData = (ListboxData *)listBox->winGetUserData();
						// If we have less entries then our max display is set to, only show
						// those entries and not additional blank lines.  Also, just so it looks
						// pretty, hide the list box's sliders if we don't need to scroll.
						if(showsAll( comboData, listInstData ))
						{
							multiplier = comboData->entryCount;
							listX = winSize.x;// + 16;
							// a pitched list past its maxDisplay may have been scrolled; it shows all now
							if( comboData->dropDownPitch > 0 )
								GadgetListBoxSetTopVisibleEntry( listBox, 0 );
							
							if(listData->upButton)
								listData->upButton->winHide(TRUE);
							if(listData->downButton)
								listData->downButton->winHide(TRUE);
							if(listData->slider)
								listData->slider->winHide(TRUE);
						}
						else
						{
							multiplier = comboData->maxDisplay;
							listX = winSize.x;
							if(listData->upButton)
								listData->upButton->winHide(FALSE);
							if(listData->downButton)
								listData->downButton->winHide(FALSE);
							if(listData->slider)
								listData->slider->winHide(FALSE);
							
						}
						
						Bool up;
						newSize.y = dropDownHeight( comboData, listInstData, multiplier, !showsAll( comboData, listInstData ), &up );
						placeOpenList( window, comboData, listBox, winSize, listX, newSize.y, up );
					}
					// if the Listbox was showing, hide it.
					else
					{
						HideListBox(window);
					}
				}
			}
			break;
		}
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end GadgetListBoxSystem

// GadgetComboBoxSetColors ====================================================
/** Set the colors for a Combo box, note that this will also automatically
	* change the colors of any attached slider, slider thumb, and slider 
	* buttons */
//=============================================================================
void GadgetComboBoxSetColors( GameWindow *comboBox,
														 Color enabledColor, 
														 Color enabledBorderColor,
														 Color enabledSelectedItemColor, 
														 Color enabledSelectedItemBorderColor,
														 Color disabledColor, 
														 Color disabledBorderColor,
														 Color disabledSelectedItemColor, 
														 Color disabledSelectedItemBorderColor,
														 Color hiliteColor, 
														 Color hiliteBorderColor,
														 Color hiliteSelectedItemColor, 
														 Color hiliteSelectedItemBorderColor )
{
	if( notCombo( comboBox ) )
		return;

// enabled
		GadgetComboBoxSetEnabledColor( comboBox, enabledColor);
		GadgetComboBoxSetEnabledBorderColor( comboBox, enabledBorderColor );
		GadgetComboBoxSetEnabledSelectedItemColor( comboBox, enabledSelectedItemColor );
		GadgetComboBoxSetEnabledSelectedItemBorderColor( comboBox, enabledSelectedItemBorderColor );
		// disabled
		GadgetComboBoxSetDisabledColor( comboBox, disabledColor );
		GadgetComboBoxSetDisabledBorderColor( comboBox, disabledBorderColor );
		GadgetComboBoxSetDisabledSelectedItemColor( comboBox, disabledSelectedItemColor );
		GadgetComboBoxSetDisabledSelectedItemBorderColor( comboBox, disabledSelectedItemBorderColor );
		// hilite
		GadgetComboBoxSetHiliteColor( comboBox, hiliteColor );
		GadgetComboBoxSetHiliteBorderColor( comboBox,hiliteBorderColor );
		GadgetComboBoxSetHiliteSelectedItemColor( comboBox, hiliteSelectedItemColor );
		GadgetComboBoxSetHiliteSelectedItemBorderColor( comboBox, hiliteSelectedItemBorderColor );
	
	GameWindow *editBox = GadgetComboBoxGetEditBox(comboBox);
	if (editBox)
	{
		// enabled
		GadgetButtonSetEnabledColor( editBox, enabledColor );
		GadgetButtonSetEnabledBorderColor( editBox, enabledBorderColor );
		GadgetButtonSetEnabledSelectedColor( editBox, enabledSelectedItemColor );
		GadgetButtonSetEnabledSelectedBorderColor( editBox, enabledSelectedItemBorderColor );
		// disabled
		GadgetButtonSetDisabledColor( editBox, disabledColor );
		GadgetButtonSetDisabledBorderColor( editBox, disabledBorderColor );
		GadgetButtonSetDisabledSelectedColor( editBox, disabledSelectedItemColor );
		GadgetButtonSetDisabledSelectedBorderColor( editBox, disabledSelectedItemBorderColor );
		// hilite
		GadgetButtonSetHiliteColor( editBox,hiliteColor );
		GadgetButtonSetHiliteBorderColor( editBox, hiliteBorderColor );
		GadgetButtonSetHiliteSelectedColor( editBox, hiliteSelectedItemColor );
		GadgetButtonSetHiliteSelectedBorderColor( editBox, hiliteSelectedItemBorderColor );
	}	

	GameWindow *dropDownButton = GadgetComboBoxGetDropDownButton(comboBox);
	if (dropDownButton)
	{
		// enabled
		GadgetButtonSetEnabledColor( dropDownButton, enabledColor );
		GadgetButtonSetEnabledBorderColor( dropDownButton, enabledBorderColor );
		GadgetButtonSetEnabledSelectedColor( dropDownButton, enabledSelectedItemColor );
		GadgetButtonSetEnabledSelectedBorderColor( dropDownButton, enabledSelectedItemBorderColor );
		// disabled
		GadgetButtonSetDisabledColor( dropDownButton, disabledColor );
		GadgetButtonSetDisabledBorderColor( dropDownButton, disabledBorderColor );
		GadgetButtonSetDisabledSelectedColor( dropDownButton, disabledSelectedItemColor );
		GadgetButtonSetDisabledSelectedBorderColor( dropDownButton, disabledSelectedItemBorderColor );
		// hilite
		GadgetButtonSetHiliteColor( dropDownButton,hiliteColor );
		GadgetButtonSetHiliteBorderColor( dropDownButton, hiliteBorderColor );
		GadgetButtonSetHiliteSelectedColor( dropDownButton, hiliteSelectedItemColor );
		GadgetButtonSetHiliteSelectedBorderColor( dropDownButton, hiliteSelectedItemBorderColor );
	}	

	GameWindow * listBox = GadgetComboBoxGetListBox( comboBox );
	if ( listBox )
	{
		GadgetListBoxSetColors(listBox,
													enabledColor, 
													enabledBorderColor,
													enabledSelectedItemColor, 
													enabledSelectedItemBorderColor,
													disabledColor, 
													disabledBorderColor,
													disabledSelectedItemColor, 
													disabledSelectedItemBorderColor,
													hiliteColor, 
													hiliteBorderColor,
													hiliteSelectedItemColor, 
													hiliteSelectedItemBorderColor );
	}
}  // end GadgetComboBoxSetColors

// GadgetComboBoxSetIsEditable ================================================
/** Sets up the Text Entry gadget as editable or not */
//=============================================================================
void GadgetComboBoxSetIsEditable(GameWindow *comboBox, Bool isEditable  )
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();	
	GameWindow *editBox = GadgetComboBoxGetEditBox(comboBox);
	UnsignedInt status ;
	if(!editBox)
	 return;

	comboData->isEditable = isEditable;
	if (isEditable)
	{
		status = editBox->winGetStatus();
		
		BitClear(status, WIN_STATUS_NO_INPUT);
//		BitClear(status, WIN_STATUS_NO_FOCUS);
		editBox->winSetStatus(status);
	}
	else
	{
		status = editBox->winGetStatus();
		
		BitSet(status, WIN_STATUS_NO_INPUT);
//		BitSet(status, WIN_STATUS_NO_FOCUS);
		editBox->winSetStatus(status);
	}
}//void GadgetComboBoxSetIsEditable(GameWindow *comboBox, Int maxChars )

// GadgetComboBoxSetIsAsciiOnly ==================================================
/** Get the text the Combo Box */
//=============================================================================
void GadgetComboBoxSetLettersAndNumbersOnly(GameWindow *comboBox, Bool isLettersAndNumbersOnly)
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();

	comboData->lettersAndNumbersOnly = isLettersAndNumbersOnly;
	if(comboData->entryData)
		comboData->entryData->alphaNumericalOnly = isLettersAndNumbersOnly;

}

// GadgetComboBoxSetAsciiOnly ==================================================
/** Get the text the Combo Box */
//=============================================================================
void GadgetComboBoxSetAsciiOnly(GameWindow *comboBox, Bool isAsciiOnly  )
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();

	comboData->asciiOnly = isAsciiOnly;
	if(comboData->entryData)
		comboData->entryData->aSCIIOnly = isAsciiOnly;

}

// GadgetComboBoxSetMaxChars ==================================================
/** Get the text the Combo Box */
//=============================================================================
void GadgetComboBoxSetMaxChars( GameWindow *comboBox, Int maxChars )
{
	if( notCombo( comboBox ) )
		return;

	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();
	comboData->maxChars = maxChars;
	comboData->entryData->maxTextLen = maxChars;

}//void GadgetComboBoxSetMaxChars( GameWindow *comboBox, Int maxChars )

// GadgetComboBoxSetMaxDisplay ================================================
/** Sets the MaxDisplay variable to the new Max Display */
//=============================================================================
void GadgetComboBoxSetMaxDisplay( GameWindow *comboBox, Int maxDisplay )
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();
	comboData->maxDisplay = maxDisplay;

}//void GadgetComboBoxSetMaxDisplay( GameWindow *comboBox, Int maxDisplay );

// GadgetComboBoxSetDropDownPitch =============================================
/** The open list grows to a whole number of pitches (dropDownHeight), so it ends on the edge of a
	* row below rather than halfway down one; the rows stay their size and the rest is the list's own
	* fill.  Room is how far below the box the list may go for that, room above how far up it may
	* open instead when it does not fit below.  Read when the list opens, so it holds whatever
	* entries are added later. */
//=============================================================================
void GadgetComboBoxSetDropDownPitch( GameWindow *comboBox, Int pitch, Int room, Int roomAbove )
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboData = (ComboBoxData *)comboBox->winGetUserData();
	comboData->dropDownPitch = pitch;
	comboData->dropDownRoom = room;
	comboData->dropDownRoomAbove = roomAbove;
}

// GadgetComboBoxGetText =======================================================
/** Get the text the Combo Box */
//=============================================================================
UnicodeString GadgetComboBoxGetText( GameWindow *comboBox )
{

	if( notCombo( comboBox ) )
		return UnicodeString::TheEmptyString;
	
	return GadgetTextEntryGetText( GadgetComboBoxGetEditBox(comboBox) );
}

// GadgetComboBoxSetText =======================================================
/** Set the text the Combo Box */
//=============================================================================
void GadgetComboBoxSetText( GameWindow *comboBox, UnicodeString text )
{
	if( notCombo( comboBox ) )
		return;

	GadgetTextEntrySetText(GadgetComboBoxGetEditBox(comboBox), text);
}

// GadgetComboBoxAddEntry =======================================================
/** Convenience wrapper function for adding an entry */
//=============================================================================
Int GadgetComboBoxAddEntry( GameWindow *comboBox, UnicodeString text, Color color )
{
	if( notCombo( comboBox ) )
		return -1;
	return (Int)TheWindowManager->winSendSystemMsg( comboBox, GCM_ADD_ENTRY, (WindowMsgData)&text, color );
}
// GadgetComboBoxReset =======================================================
/** Convenience wrapper function for resetting the Combo Box entries */
//=============================================================================
void GadgetComboBoxReset( GameWindow *comboBox )
{
	if( notCombo( comboBox ) )
		return;
	// reset via system message
	TheWindowManager->winSendSystemMsg( comboBox, GCM_DEL_ALL, 0, 0 );
}
// GadgetComboBoxHideList =======================================================
/** Convenience wrapper function hiding the list */
//=============================================================================
void GadgetComboBoxHideList( GameWindow *comboBox )
{
	if( notCombo( comboBox ) )
		return;
	// reset via system message
	TheWindowManager->winSendSystemMsg( comboBox, GGM_CLOSE, 0, 0 );
}
// GadgetComboBoxSetFont =======================================================
/** Function used to set the Font of the combo box and all sub gadgets */
//=============================================================================
void GadgetComboBoxSetFont( GameWindow *comboBox, GameFont *font )
{
	if( notCombo( comboBox ) )
		return;

	// set the ListBox gadget's font
	GameWindow *listBox = GadgetComboBoxGetListBox(comboBox);
	if(listBox)
		listBox->winSetFont( font);

	// set the Text Entry gadget's font
	GameWindow *editBox = GadgetComboBoxGetEditBox(comboBox);
	if(editBox)
		editBox->winSetFont(font);

	//Need to setup the default window font
	DisplayString *dString;

		// set the font for the display strings all windows have
	dString = comboBox->winGetInstanceData()->getTextDisplayString();
	if( dString )
		dString->setFont( font );
	dString = comboBox->winGetInstanceData()->getTooltipDisplayString();
	if( dString )
		dString->setFont( font );
}

// GadgetComboBoxSetEnabledTextColors =========================================
/** Set the Enabled Text Colors for the Sub Gadgets*/
//=============================================================================
void GadgetComboBoxSetEnabledTextColors(GameWindow *comboBox, Color color, Color borderColor )
{
	if( notCombo( comboBox ) )
		return;
	
	ComboBoxData *comboBoxData = (ComboBoxData *)comboBox->winGetUserData();
	if(comboBoxData->listBox)
		comboBoxData->listBox->winSetEnabledTextColors( color,borderColor);
	if(comboBoxData->editBox)
		comboBoxData->editBox->winSetEnabledTextColors(color,borderColor);
}
// GadgetComboBoxSetDisabledTextColors ========================================
/** Set the Disabled Text Colors for the Sub Gadgets */
//=============================================================================
void GadgetComboBoxSetDisabledTextColors(GameWindow *comboBox, Color color, Color borderColor )
{
	if( notCombo( comboBox ) )
		return;
	ComboBoxData *comboBoxData = (ComboBoxData *)comboBox->winGetUserData();

	if(comboBoxData->listBox)
		comboBoxData->listBox->winSetDisabledTextColors( color,borderColor);
	if(comboBoxData->editBox)
		comboBoxData->editBox->winSetDisabledTextColors(color,borderColor);
}
// GadgetComboBoxSetHiliteTextColors ==========================================
/** Set the Hilite Text Colors for the Sub Gadgets */
//=============================================================================
void GadgetComboBoxSetHiliteTextColors( GameWindow *comboBox,Color color, Color borderColor )
{
	if( notCombo( comboBox ) )
		return;
	
	ComboBoxData *comboBoxData = (ComboBoxData *)comboBox->winGetUserData();
	
	if(comboBoxData->listBox)
		comboBoxData->listBox->winSetHiliteTextColors( color,borderColor);
	if(comboBoxData->editBox)
		comboBoxData->editBox->winSetHiliteTextColors(color,borderColor);
}
// GadgetComboBoxSetIMECompositeTextColors ====================================
/** Set the IME Composite Text Colors Text Colors for the Sub Gadgets */
//=============================================================================
void GadgetComboBoxSetIMECompositeTextColors(GameWindow *comboBox, Color color, Color borderColor )
{
	if( notCombo( comboBox ) )
		return;
	
	ComboBoxData *comboBoxData = (ComboBoxData *)comboBox->winGetUserData();

	if(comboBoxData->listBox)
		comboBoxData->listBox->winSetIMECompositeTextColors( color,borderColor);
	if(comboBoxData->editBox)
		comboBoxData->editBox->winSetIMECompositeTextColors(color,borderColor);
}

// GadgetComboBoxGetSelectedPos ===============================================
/** Convenience wrapper function for getting the selected Position */
//=============================================================================
void GadgetComboBoxGetSelectedPos( GameWindow *comboBox, Int *selectedIndex )
{
	// a seat row the layout does not have, or a text entry in a box's place, reads as nothing selected
	if( notCombo( comboBox ) )
	{
		if( selectedIndex )
			*selectedIndex = -1;
		return;
	}

	// get selected indeces via system message
	TheWindowManager->winSendSystemMsg( comboBox, GCM_GET_SELECTION, 0, (WindowMsgData)selectedIndex );
}

// GadgetComboBoxSetSelectedPos ===============================================
/** Convenience wrapper function for setting the selected Position, if don't hide
		is set to true, the listbox won't be forced to hide when the Selected call is
		passed back */
//=============================================================================
void GadgetComboBoxSetSelectedPos( GameWindow *comboBox, Int selectedIndex, Bool dontHide )
{
	if( notCombo( comboBox ) )
		return;

	// get selected indeces via system message
	TheWindowManager->winSendSystemMsg( comboBox, GCM_SET_SELECTION, selectedIndex, dontHide );
}
// GadgetComboBoxSetItemData ==================================================
/** Convenience wrapper function for setting the Item data for the listbox under the combo box */
//=============================================================================
void GadgetComboBoxSetItemData( GameWindow *comboBox, Int index, void *data )
{
	if( !notCombo( comboBox ) )
		TheWindowManager->winSendSystemMsg( comboBox, GCM_SET_ITEM_DATA, index, (WindowMsgData)data);
}
// GadgetComboBoxGetItemData ==================================================
/** Convenience wrapper function for getting the Item data from the listbox under the combo Box */
//=============================================================================
void *GadgetComboBoxGetItemData( GameWindow *comboBox, Int index )
{
	void *data = NULL;
	
	if( !notCombo( comboBox ) )
	{
		TheWindowManager->winSendSystemMsg( comboBox, GCM_GET_ITEM_DATA, index, (WindowMsgData)&data);
	}
	return (data);
}

// GadgetComboBoxGetLength =================================================
/** Get the list length data contained in the listboxData
	* parameter. */
//=============================================================================
Int GadgetComboBoxGetLength( GameWindow *combobox )
{
	ComboBoxData *comboboxData = notCombo( combobox ) ? NULL : (ComboBoxData *)combobox->winGetUserData();
	if (comboboxData)
		return comboboxData->entryCount;

	return 0;
}  // end GadgetListBoxGetListLength

