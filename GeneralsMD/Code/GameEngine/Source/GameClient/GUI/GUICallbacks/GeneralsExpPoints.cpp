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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GeneralsExpPoints.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Oct 2002
//
//	Filename: 	GeneralsExpPoints.cpp
//
//	author:		Chris Huybregts
//	
//	purpose:	File used to populate/update/show/hide the generals exp screen
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "GameClient/ControlBar.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBarSidebar.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchBox.h"
#include "Common/GlobalData.h"
//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

/// under touch a point is bought in two taps on the same cameo, as the number keys buy in two presses:
/// this is the cameo the first one marked, NULL for none
static GameWindow *theArmedCameo = NULL;

/// under touch the screen stands on the menus' sheet (TouchBox): its title, BACK held down, and the
/// window's own draw, called after the sheet's glass
static DisplayString *theSheetTitle = NULL;
static Bool theBackDown = FALSE;
static GameWinDrawFunc theOwnDraw = NULL;

static void sheetDraw( GameWindow *window, WinInstanceData *instData )
{
	const TouchBox::Sheet s = TouchBox::sheet( FALSE );
	TouchBox::drawSheet( s, theSheetTitle, theBackDown ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, FALSE );
	if( theOwnDraw )
		theOwnDraw( window, instData );
}
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GeneralsExpPointsInput( GameWindow *window, UnsignedInt msg,
																			WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_MOUSE_ENTERING:
			//Get rid of any building placement mode!
			if( TheInGameUI )
			{
				TheInGameUI->placeBuildAvailable( NULL, NULL );
			}
			break;
	
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
//			UnsignedByte state = mData2;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					TheControlBar->hidePurchaseScience();
					return MSG_HANDLED;
					//return MSG_IGNORED;
				}  // end escape

			}  // end switch( key )

			return MSG_HANDLED;

		}  // end char


	}

	return MSG_HANDLED;

}  // end DiplomacyInput



//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
WindowMsgHandledType GeneralsExpPointsSystem( GameWindow *window, UnsignedInt msg, 
																			 WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg ) 
	{
		//---------------------------------------------------------------------------------------------
		case GGM_FOCUS_CHANGE:
		{
			//			Bool focus = (Bool) mData1;
			//if (focus)
				//TheWindowManager->winSetGrabWindow( chatTextEntry );
			break;
		} // end focus change

		//---------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{	
			// if we're given the opportunity to take the keyboard focus we must say we don't want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = FALSE;

			return MSG_HANDLED;
		}//case GWM_INPUT_FOCUS:

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			NameKeyType controlID = (NameKeyType)control->winGetWindowId();
			static NameKeyType buttonExitID = NAMEKEY( "GeneralsExpPoints.wnd:ButtonExit" );
			if (controlID == buttonExitID)
			{
				theArmedCameo = NULL;
				TheControlBar->hidePurchaseScience();
				break;
			}
			if (TheGlobalData->m_touchControls && control != theArmedCameo)
			{
				// a finger has no hover to read a cameo by and slips more than a mouse: the first tap
				// marks it, lit under the resting pointer, and the same cameo again buys it
				theArmedCameo = control;
				break;
			}
			theArmedCameo = NULL;
			if (TheControlBar->purchaseTalent( control ))
				break;
			TheControlBar->processContextSensitiveButtonClick( control, (GadgetGameMessage)msg );
			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end GeneralsExpPointsSystem

//-----------------------------------------------------------------------------
/** Under touch, once a frame while a match shows: the promotion screen on the menus' sheet over the
	* whole safe area, BACK at its bar's left as on every touch sheet (TouchBox), the window's own panels
	* as large as the sheet's body lets them stand at their shape, centred in it.  The window's close key
	* goes: BACK and the phone's Back close it.  Nothing while it is already there. */
//-----------------------------------------------------------------------------
void GeneralsExpPoints_touchLayout( const IRegion2D &, Real )
{
	static const NameKeyType screenID = NAMEKEY( "GeneralsExpPoints.wnd:GenExpParent" );
	static const NameKeyType exitID = NAMEKEY( "GeneralsExpPoints.wnd:ButtonExit" );
	GameWindow *screen = TheWindowManager->winGetWindowFromId( NULL, screenID );
	if (screen == NULL || TheControlBar == NULL || !TheControlBar->isPurchaseScienceVisible())
	{
		theArmedCameo = NULL;
		theBackDown = FALSE;
		return;
	}

	const TouchBox::Sheet s = TouchBox::sheet( FALSE );
	ICoord2D size, at;
	screen->winGetSize( &size.x, &size.y );
	screen->winGetScreenPosition( &at.x, &at.y );
	if (size.x <= 0 || size.y <= 0)
		return;
	const Real scale = MIN( (Real)s.body.width() / size.x, (Real)s.body.height() / size.y );
	const ICoord2D fitted = { REAL_TO_INT_FLOOR( size.x * scale ), REAL_TO_INT_FLOOR( size.y * scale ) };
	IRegion2D to;
	to.lo.x = s.body.lo.x + (s.body.width() - fitted.x) / 2;
	to.lo.y = s.body.lo.y + (s.body.height() - fitted.y) / 2;
	to.hi.x = to.lo.x + fitted.x;
	to.hi.y = to.lo.y + fitted.y;
	if (at.x == to.lo.x && at.y == to.lo.y && size.x == fitted.x && size.y == fitted.y)
		return;
	ControlBar_fitWindowTree( TheControlBar, screen, to );

	GameWindow *exit = TheWindowManager->winGetWindowFromId( screen, exitID );
	if (exit != NULL)
		exit->winHide( TRUE );
	if (screen->winGetDrawFunc() != sheetDraw)
	{
		theOwnDraw = screen->winGetDrawFunc();
		screen->winSetDrawFunc( sheetDraw );
	}
	if (theSheetTitle == NULL)
		theSheetTitle = TheDisplayStringManager->newDisplayString();
	GameFont *font = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
	theSheetTitle->setFont( font );
	theSheetTitle->setText( UIStyle::fitText( UIStyle::capitals( TheGameText->fetch( "GUI:TouchPromote" ) ), font, s.title.width() ) );
}

//-----------------------------------------------------------------------------
/** A phone's BACK, the sheet's and no window's (it stands outside the fitted window, so the touch
	* layer hands its fingers here): pressed and lifted on it, the screen closes as Escape does. */
//-----------------------------------------------------------------------------
Bool GeneralsExpPoints_touchBack( Int x, Int y, Bool down )
{
	if (TheControlBar == NULL || !TheControlBar->isPurchaseScienceVisible())
		return FALSE;
	const Bool onBack = TouchBox::holds( TouchBox::sheet( FALSE ).back, x, y );
	if (down)
	{
		theBackDown = onBack;
		return onBack;
	}
	const Bool close = theBackDown && onBack;
	const Bool was = theBackDown;
	theBackDown = FALSE;
	if (close)
	{
		theArmedCameo = NULL;
		TheControlBar->hidePurchaseScience();
	}
	return was;
}

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

