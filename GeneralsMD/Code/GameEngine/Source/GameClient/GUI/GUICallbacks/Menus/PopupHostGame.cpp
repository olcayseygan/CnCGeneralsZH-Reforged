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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: PopupHostGame.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Jul 2002
//
//	Filename: 	PopupHostGame.cpp
//
//	author:		Chris Huybregts
//	
//	purpose:	Contains the Callbacks for the Host Game Popus
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/version.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameText.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpyOverlay.h"

#include "GameNetwork/GameSpy/LadderDefs.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameClient/UIStyle.h"
#include "GameClient/TouchBox.h"
#include "Common/CustomMatchPreferences.h"
#include "Common/LadderPreferences.h"

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

static NameKeyType parentPopupID = NAMEKEY_INVALID;
static NameKeyType textEntryGameNameID = NAMEKEY_INVALID;
static NameKeyType buttonCreateGameID = NAMEKEY_INVALID;
static NameKeyType checkBoxAllowObserversID = NAMEKEY_INVALID;
static NameKeyType textEntryGameDescriptionID = NAMEKEY_INVALID;
static NameKeyType buttonCancelID = NAMEKEY_INVALID;
static NameKeyType textEntryLadderPasswordID = NAMEKEY_INVALID;
static NameKeyType comboBoxLadderNameID = NAMEKEY_INVALID;
static NameKeyType textEntryGamePasswordID = NAMEKEY_INVALID;
static NameKeyType checkBoxLimitArmiesID = NAMEKEY_INVALID;
static NameKeyType checkBoxUseStatsID = NAMEKEY_INVALID;

static GameWindow *parentPopup = NULL;
static GameWindow *textEntryGameName = NULL;
static GameWindow *buttonCreateGame = NULL;
static GameWindow *checkBoxAllowObservers = NULL;
static GameWindow *textEntryGameDescription = NULL;
static GameWindow *buttonCancel = NULL;
static GameWindow *comboBoxLadderName = NULL;
static GameWindow *textEntryLadderPassword = NULL;
static GameWindow *textEntryGamePassword = NULL;
static GameWindow *checkBoxLimitArmies = NULL;
static GameWindow *checkBoxUseStats = NULL;

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

void createGame( void );

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

// Ladders --------------------------------------------------------------------------------

static bool isPopulatingLadderBox = false;

void CustomMatchHideHostPopup(Bool hide)
{
	if (!parentPopup)
		return;

	parentPopup->winHide( hide );
}

void HandleCustomLadderSelection(Int ladderID)
{
	if (!parentPopup)
		return;

	CustomMatchPreferences pref;

	if (ladderID == 0)
	{
		pref.setLastLadder(AsciiString::TheEmptyString, 0);
		pref.write();
		return;
	}

	const LadderInfo *info = TheLadderList->findLadderByIndex(ladderID);
	if (!info)
	{
		pref.setLastLadder(AsciiString::TheEmptyString, 0);
	}
	else
	{
		pref.setLastLadder(info->address, info->port);
	}

	pref.write();
}

void PopulateCustomLadderListBox( GameWindow *win )
{
	if (!parentPopup || !win)
		return;

	isPopulatingLadderBox = true;

	CustomMatchPreferences pref;

	Color specialColor = GameSpyColor[GSCOLOR_MAP_SELECTED];
	Color normalColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Color favoriteColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Color localColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Int index;
	GadgetListBoxReset( win );

	std::set<const LadderInfo *> usedLadders;

	// start with "No Ladder"
	index = GadgetListBoxAddEntryText( win, TheGameText->fetch("GUI:NoLadder"), normalColor, -1 );
	GadgetListBoxSetItemData( win, 0, index );

	// add the last ladder
	Int selectedPos = 0;
	AsciiString lastLadderAddr = pref.getLastLadderAddr();
	UnsignedShort lastLadderPort = pref.getLastLadderPort();
	const LadderInfo *info = TheLadderList->findLadder( lastLadderAddr, lastLadderPort );
	if (info && info->index > 0 && info->validCustom)
	{
		usedLadders.insert(info);
		index = GadgetListBoxAddEntryText( win, info->name, favoriteColor, -1 );
		GadgetListBoxSetItemData( win, (void *)(intptr_t)(info->index), index );
		selectedPos = index;
	}

	// our recent ladders
	LadderPreferences ladPref;
	ladPref.loadProfile( TheGameSpyInfo->getLocalProfileID() );
	const LadderPrefMap recentLadders = ladPref.getRecentLadders();
	for (LadderPrefMap::const_iterator cit = recentLadders.begin(); cit != recentLadders.end(); ++cit)
	{
		AsciiString addr = cit->second.address;
		UnsignedShort port = cit->second.port;
		if (addr == lastLadderAddr && port == lastLadderPort)
			continue;
		const LadderInfo *info = TheLadderList->findLadder( addr, port );
		if (info && info->index > 0 && info->validCustom && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetListBoxAddEntryText( win, info->name, favoriteColor, -1 );
			GadgetListBoxSetItemData( win, (void *)(intptr_t)(info->index), index );
		}
	}

	// local ladders
	const LadderInfoList *lil = TheLadderList->getLocalLadders();
	LadderInfoList::const_iterator lit;
	for (lit = lil->begin(); lit != lil->end(); ++lit)
	{
		const LadderInfo *info = *lit;
		if (info && info->index < 0 && info->validCustom && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetListBoxAddEntryText( win, info->name, localColor, -1 );
			GadgetListBoxSetItemData( win, (void *)(intptr_t)(info->index), index );
		}
	}

	// special ladders
	lil = TheLadderList->getSpecialLadders();
	for (lit = lil->begin(); lit != lil->end(); ++lit)
	{
		const LadderInfo *info = *lit;
		if (info && info->index > 0 && info->validCustom && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetListBoxAddEntryText( win, info->name, specialColor, -1 );
			GadgetListBoxSetItemData( win, (void *)(intptr_t)(info->index), index );
		}
	}

	// standard ladders
	lil = TheLadderList->getStandardLadders();
	for (lit = lil->begin(); lit != lil->end(); ++lit)
	{
		const LadderInfo *info = *lit;
		if (info && info->index > 0 && info->validCustom && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetListBoxAddEntryText( win, info->name, normalColor, -1 );
			GadgetListBoxSetItemData( win, (void *)(intptr_t)(info->index), index );
		}
	}

	GadgetListBoxSetSelected( win, selectedPos );
	isPopulatingLadderBox = false;
}

void PopulateCustomLadderComboBox( void )
{
	if (!parentPopup || !comboBoxLadderName)
		return;

	isPopulatingLadderBox = true;

	CustomMatchPreferences pref;
	AsciiString userPrefFilename;
	Int localProfile = TheGameSpyInfo->getLocalProfileID();
	userPrefFilename.format("GeneralsOnline\\CustomPref%d.ini", localProfile);
	pref.load(userPrefFilename);

	std::set<const LadderInfo *> usedLadders;

	Color specialColor = GameSpyColor[GSCOLOR_MAP_SELECTED];
	Color normalColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Int index;
	GadgetComboBoxReset( comboBoxLadderName );
	index = GadgetComboBoxAddEntry( comboBoxLadderName, TheGameText->fetch("GUI:NoLadder"), normalColor );
	GadgetComboBoxSetItemData( comboBoxLadderName, index, 0 );

	Int selectedPos = 0;
	AsciiString lastLadderAddr = pref.getLastLadderAddr();
	UnsignedShort lastLadderPort = pref.getLastLadderPort();
	const LadderInfo *info = TheLadderList->findLadder( lastLadderAddr, lastLadderPort );
	if (info && info->validCustom)
	{
		usedLadders.insert(info);
		index = GadgetComboBoxAddEntry( comboBoxLadderName, info->name, specialColor );
		GadgetComboBoxSetItemData( comboBoxLadderName, index, (void *)(intptr_t)(info->index) );
		selectedPos = index;
	}

	LadderPreferences ladPref;
	ladPref.loadProfile( localProfile );
	const LadderPrefMap recentLadders = ladPref.getRecentLadders();
	for (LadderPrefMap::const_iterator cit = recentLadders.begin(); cit != recentLadders.end(); ++cit)
	{
		AsciiString addr = cit->second.address;
		UnsignedShort port = cit->second.port;
		if (addr == lastLadderAddr && port == lastLadderPort)
			continue;
		const LadderInfo *info = TheLadderList->findLadder( addr, port );
		if (info && info->validCustom && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetComboBoxAddEntry( comboBoxLadderName, info->name, normalColor );
			GadgetComboBoxSetItemData( comboBoxLadderName, index, (void *)(intptr_t)(info->index) );
		}
	}

	index = GadgetComboBoxAddEntry( comboBoxLadderName, TheGameText->fetch("GUI:ChooseLadder"), normalColor );
	GadgetComboBoxSetItemData( comboBoxLadderName, index, (void *)-1 );

	GadgetComboBoxSetSelectedPos( comboBoxLadderName, selectedPos );
	isPopulatingLadderBox = false;
}

// Window Functions -----------------------------------------------------------------------

static Bool s_backDown = FALSE;		///< touch: the sheet's BACK went down and is held

/* touch: Host Game on the full-screen sheet (online_layout.py's PopupHostGame touch form at 1920x1080): in the
	 body from its top in dp, the name's field at 64, the password's at 152, the armies' box at 216, each 48 dp
	 high and at most 560 wide; Create Game the main key; BACK is Cancel, so Cancel leaves the key row. */
static void placeHostSheet( void )
{
	const TouchBox::Sheet s = TouchBox::sheet( TRUE );
	TouchBox::place( parentPopup, s.whole );
	TouchBox::place( textEntryGameName, LobbySheetRow( s, 64.0f, TOUCH_TARGET_DP, 560.0f ) );
	TouchBox::place( textEntryGamePassword, LobbySheetRow( s, 152.0f, TOUCH_TARGET_DP, 560.0f ) );
	TouchBox::place( checkBoxLimitArmies, LobbySheetRow( s, 216.0f, TOUCH_TARGET_DP, 560.0f ) );
	TouchBox::place( checkBoxUseStats, LobbySheetRow( s, 216.0f, TOUCH_TARGET_DP, 560.0f ) );
	TouchBox::place( buttonCreateGame, TouchBox::sheetKey( s, 0 ) );
	if( buttonCancel )
		buttonCancel->winHide( TRUE );
	s_backDown = FALSE;
}

/* Host Game in the menu language (README-game-lists.md, "lists-host-popup"): the box's shell with the mode
	 Host Game's question answered and the server after the title, the two field labels, the password's hint,
	 the armies' line under its box, and "Esc cancels" at the foot.  Every offset is the design's at 1080 from
	 the box's top left (580, 313). */
static void drawHostBox( GameWindow *window, WinInstanceData * )
{
	IRegion2D box;
	Int width, height;
	window->winGetScreenPosition( &box.lo.x, &box.lo.y );
	window->winGetSize( &width, &height );
	box.hi.x = box.lo.x + width;
	box.hi.y = box.lo.y + height;
	UnicodeString question;
	question.format( TheGameText->fetch( "GUI:HostQuestion" ), LobbyModeName( TheHostGameMode ).str(), LobbyServerLabel().str() );
	if( TouchUI_enabled() )
	{
		// touch: the full-screen sheet (placeHostSheet); the question the body's first line, each label 16 dp
		// over its field, the password's hint at the right of its label, the armies' line under its box; BACK
		// cancels, and a phone has no Esc to hint at
		LobbyDrawSheet( TouchBox::sheet( TRUE ), TheGameText->fetch( "GUI:OnlineLobbyHost" ), question, s_backDown );
		const Int above = TouchBox::dp( 16.0f );
		if( textEntryGameName )
		{
			const IRegion2D name = MenuBox::windowRect( textEntryGameName );
			LobbyDrawBoxLabel( TheGameText->fetch( "GUI:LobbyFieldName" ), name.lo.x, name.lo.y - above );
		}
		if( textEntryGamePassword )
		{
			const IRegion2D pass = MenuBox::windowRect( textEntryGamePassword );
			LobbyDrawBoxLabel( TheGameText->fetch( "GUI:LobbyPassword" ), pass.lo.x, pass.lo.y - above );
			LobbyDrawWords( LOBBY_TEXT_BOX + 3, TheGameText->fetch( "GUI:PasswordHint" ), UIStyle::MENU_TEXT_HINT, FALSE,
				pass.hi.x, pass.lo.y - above, UIStyle::MUTED, TRUE );
		}
		if( checkBoxLimitArmies && !checkBoxLimitArmies->winIsHidden() )
		{
			const IRegion2D check = MenuBox::windowRect( checkBoxLimitArmies );
			LobbyDrawWords( LOBBY_TEXT_BOX + 4, TheGameText->fetch( "GUI:LimitArmiesLine" ), UIStyle::MENU_TEXT_HINT, FALSE,
				check.lo.x, check.hi.y + TouchBox::dp( 16.0f ), UIStyle::MUTED );
		}
		return;
	}
	LobbyDrawBoxHead( box, TheGameText->fetch( "GUI:OnlineLobbyHost" ), question, TheGameText->fetch( "GUI:HintEscCancel" ) );
	const Int x = box.lo.x + UIStyle::px( 32.0f );
	LobbyDrawBoxLabel( TheGameText->fetch( "GUI:LobbyFieldName" ), x, box.lo.y + UIStyle::px( 116.0f ) );
	LobbyDrawBoxLabel( TheGameText->fetch( "GUI:LobbyPassword" ), x, box.lo.y + UIStyle::px( 212.0f ) );
	LobbyDrawWords( LOBBY_TEXT_BOX + 3, TheGameText->fetch( "GUI:PasswordHint" ), UIStyle::MENU_TEXT_HINT, FALSE,
		box.hi.x - UIStyle::px( 32.0f ), box.lo.y + UIStyle::px( 212.0f ), UIStyle::MUTED, TRUE );
	if (checkBoxLimitArmies && !checkBoxLimitArmies->winIsHidden())
		LobbyDrawWords( LOBBY_TEXT_BOX + 4, TheGameText->fetch( "GUI:LimitArmiesLine" ), UIStyle::MENU_TEXT_HINT, FALSE,
			x + UIStyle::px( 28.0f ), box.lo.y + UIStyle::px( 350.0f ), UIStyle::MUTED );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the PopupHostGameInit menu */
//-------------------------------------------------------------------------------------------------
void PopupHostGameInit( WindowLayout *layout, void *userData )
{
	parentPopupID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:ParentHostPopUp"));
	parentPopup = TheWindowManager->winGetWindowFromId(NULL, parentPopupID);

	textEntryGameNameID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:TextEntryGameName"));
	textEntryGameName = TheWindowManager->winGetWindowFromId(parentPopup, textEntryGameNameID);
	UnicodeString name;
	name.translate(TheGameSpyInfo->getLocalName());
	GadgetTextEntrySetText(textEntryGameName, name);

	textEntryGameDescriptionID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:TextEntryGameDescription"));
	textEntryGameDescription = TheWindowManager->winGetWindowFromId(parentPopup, textEntryGameDescriptionID);
	GadgetTextEntrySetText(textEntryGameDescription, UnicodeString::TheEmptyString);

	textEntryLadderPasswordID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:TextEntryLadderPassword"));
	textEntryLadderPassword = TheWindowManager->winGetWindowFromId(parentPopup, textEntryLadderPasswordID);
	GadgetTextEntrySetText(textEntryLadderPassword, UnicodeString::TheEmptyString);

	textEntryGamePasswordID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:TextEntryGamePassword"));
	textEntryGamePassword = TheWindowManager->winGetWindowFromId(parentPopup, textEntryGamePasswordID);
	GadgetTextEntrySetText(textEntryGamePassword, UnicodeString::TheEmptyString);

	buttonCreateGameID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:ButtonCreateGame"));
	buttonCreateGame = TheWindowManager->winGetWindowFromId(parentPopup, buttonCreateGameID);

	buttonCancelID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:ButtonCancel"));
	buttonCancel = TheWindowManager->winGetWindowFromId(parentPopup, buttonCancelID);

	checkBoxAllowObserversID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:CheckBoxAllowObservers"));
	checkBoxAllowObservers = TheWindowManager->winGetWindowFromId(parentPopup, checkBoxAllowObserversID);
	CustomMatchPreferences customPref;
	GadgetCheckBoxSetChecked(checkBoxAllowObservers, customPref.allowsObservers());

	comboBoxLadderNameID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:ComboBoxLadderName"));
	comboBoxLadderName = TheWindowManager->winGetWindowFromId(parentPopup, comboBoxLadderNameID);
	if (comboBoxLadderName)
		GadgetComboBoxReset(comboBoxLadderName);
	PopulateCustomLadderComboBox();

  checkBoxUseStatsID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:CheckBoxUseStats"));
  checkBoxUseStats = TheWindowManager->winGetWindowFromId(parentPopup, checkBoxUseStatsID);
	Bool usingStats = customPref.getUseStats();
	/* -online: a custom game is never rated (only Quick Match is), so there is no stats game to ask for.
		 EA's box defaults to ticked, and a stats room locks every option for its host and forces Pro Rules
		 (OnlineRoom.cpp), which is what an online host met. */
	if (OnlineIsEnabled())
	{
		usingStats = FALSE;
		checkBoxUseStats->winHide( TRUE );
	}
  GadgetCheckBoxSetChecked( checkBoxUseStats, usingStats );

	// limit armies is disallowed in "use stats" games
  checkBoxLimitArmiesID = TheNameKeyGenerator->nameToKey(AsciiString("PopupHostGame.wnd:CheckBoxLimitArmies"));
  checkBoxLimitArmies = TheWindowManager->winGetWindowFromId(parentPopup, checkBoxLimitArmiesID);
	checkBoxLimitArmies->winEnable(! usingStats );
  GadgetCheckBoxSetChecked( checkBoxLimitArmies, usingStats? FALSE : customPref.getFactionsLimited() );
	// a Direct Strike room offers its own three sides; the retail-only army limit means nothing there
	if (OnlineIsEnabled() && TheHostGameMode == HOST_MODE_DIRECT_STRIKE)
	{
		GadgetCheckBoxSetChecked( checkBoxLimitArmies, FALSE );
		checkBoxLimitArmies->winHide( TRUE );
	}

	// the menu language: the box drawn by code, the fields and keys on its windows, Create Game Enter's key
	if (parentPopup)
		parentPopup->winSetDrawFunc( drawHostBox );
	LobbyMenuEntry( textEntryGameName, UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::INK );
	LobbyMenuEntry( textEntryGamePassword, UIStyle::MENU_TEXT_BODY, UIStyle::INK );
	if( TouchUI_enabled() )
	{
		// touch: the fields' words at body size in their 48 dp boxes, all on the sheet
		if( textEntryGameName )
			GadgetTextEntrySetFont( textEntryGameName, TouchBox::body() );
		if( textEntryGamePassword )
			GadgetTextEntrySetFont( textEntryGamePassword, TouchBox::body() );
		placeHostSheet();
	}
	UIStyle::setMenuCheckBox( checkBoxLimitArmies );
	UIStyle::setMenuCheckBox( checkBoxUseStats );
	LobbyMenuKey( buttonCancel, FALSE );
	LobbyMenuKey( buttonCreateGame, TRUE );

	TheWindowManager->winSetFocus( textEntryGameName ? textEntryGameName : parentPopup );
	TheWindowManager->winSetModal( parentPopup );

}


//-------------------------------------------------------------------------------------------------
/** PopupHostGameUpdate callback */
//-------------------------------------------------------------------------------------------------
void PopupHostGameUpdate( WindowLayout * layout, void *userData)
{
	if (GadgetCheckBoxIsChecked( checkBoxUseStats ))
	{
		checkBoxLimitArmies->winEnable( FALSE );
		GadgetCheckBoxSetChecked( checkBoxLimitArmies, FALSE );
	}
	else
	{
		checkBoxLimitArmies->winEnable( TRUE );
	}
}


//-------------------------------------------------------------------------------------------------
/** PopupHostGameInput callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType PopupHostGameInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	// touch: the sheet's BACK presses the hidden Cancel, as Escape does
	if( TouchUI_enabled() && ( msg == GWM_LEFT_DOWN || msg == GWM_LEFT_UP ) )
	{
		const Bool held = s_backDown;
		if( LobbySheetBack( TouchBox::sheet( TRUE ), msg, mData1, s_backDown ) )
			TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, (WindowMsgData)buttonCancel, buttonCancelID );
		if( held || s_backDown )
			return MSG_HANDLED;
	}

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
//			if (buttonPushed)
//				break;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					
					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																							(WindowMsgData)buttonCancel, buttonCancelID );

					}  // end if

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}  // end escape

			}  // end switch( key )

		}  // end char

	}  // end switch( msg )

	return MSG_IGNORED;

}

//-------------------------------------------------------------------------------------------------
/** PopupHostGameSystem callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType PopupHostGameSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
  switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{

			break;

		}  // end create
    //---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{
			parentPopup = NULL;

			break;

		}  // end case

    //----------------------------------------------------------------------------------------------
    case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			break;

		}  // end input

    //----------------------------------------------------------------------------------------------
		case GEM_UPDATE_TEXT:
			{
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if ( controlID == textEntryGameNameID )
				{
					UnicodeString txtInput;

					// grab the game's name
					txtInput.set(GadgetTextEntryGetText( textEntryGameName ));

					// Clean up the text (remove leading/trailing chars, etc)
					const WideChar *c = txtInput.str();
					while (c && (WideCharIsSpace(*c)))
						c++;

					if (c)
						txtInput = UnicodeString(c);
					else
						txtInput = UnicodeString::TheEmptyString;

					// Put the whitespace-free version in the box
					GadgetTextEntrySetText( textEntryGameName, txtInput );

				}// if ( controlID == textEntryPlayerNameID )
				break;
			}//case GEM_UPDATE_TEXT:
    //---------------------------------------------------------------------------------------------
		case GCM_SELECTED:
			{
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				Int pos = -1;
				GadgetComboBoxGetSelectedPos(control, &pos);

				if (controlID == comboBoxLadderNameID && !isPopulatingLadderBox)
				{
					if (pos >= 0)
					{
						Int ladderID = (Int)(intptr_t)GadgetComboBoxGetItemData(control, pos);
						if (ladderID < 0)
						{
							// "Choose a ladder" selected - open overlay
							PopulateCustomLadderComboBox(); // this restores the non-"Choose a ladder" selection
							GameSpyOpenOverlay( GSOVERLAY_LADDERSELECT );
						}
					}
				}
				break;
			} // case GCM_SELECTED

		//---------------------------------------------------------------------------------------------
		// Enter in either field is Create Game, the box's lit key
		case GEM_EDIT_DONE:
		{
			if (buttonCreateGame && parentPopup)
				TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, (WindowMsgData)buttonCreateGame, buttonCreateGameID );
			break;
		}

    //---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

      if( controlID == buttonCancelID )
			{
				parentPopup = NULL;
				GameSpyCloseOverlay(GSOVERLAY_GAMEOPTIONS);
				SetLobbyAttemptHostJoin( FALSE );
			}
			else if( controlID == buttonCreateGameID)
			{
				UnicodeString name;
				name = GadgetTextEntryGetText(textEntryGameName);
				name.trim();
				if(name.getLength() <= 0)
				{
					name.translate(TheGameSpyInfo->getLocalName());
					GadgetTextEntrySetText(textEntryGameName, name);
				}
				createGame();
				parentPopup = NULL;
				GameSpyCloseOverlay(GSOVERLAY_GAMEOPTIONS);
			}
			break;
		}
		default:
			return MSG_IGNORED;

	}  // end switch

	return MSG_HANDLED;

}


//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

void createGame( void )
{
	TheGameSpyInfo->setCurrentGroupRoom(0);
	PeerRequest req;
	UnicodeString gameName = GadgetTextEntryGetText(textEntryGameName);
	req.peerRequestType = PeerRequest::PEERREQUEST_CREATESTAGINGROOM;
	req.text = gameName.str();
	TheGameSpyGame->setGameName(gameName);
	AsciiString passwd;
	passwd.translate(GadgetTextEntryGetText(textEntryGamePassword));
	req.password = passwd.str();
	TheGameSpyGame->setHasPassword(passwd.isNotEmpty());
	CustomMatchPreferences customPref;
	Bool aO = GadgetCheckBoxIsChecked(checkBoxAllowObservers);
  Bool limitArmies = GadgetCheckBoxIsChecked( checkBoxLimitArmies );
  Bool useStats = !OnlineIsEnabled() && GadgetCheckBoxIsChecked( checkBoxUseStats );
	customPref.setAllowsObserver(aO);
	if (!checkBoxLimitArmies->winIsHidden())	// a Direct Strike room's leaves the Classic choice alone
  customPref.setFactionsLimited( limitArmies );
  customPref.setUseStats( useStats );
	customPref.write();
	req.stagingRoomCreation.allowObservers = aO;
  req.stagingRoomCreation.useStats = useStats;
	TheGameSpyGame->setAllowObservers(aO);
  TheGameSpyGame->setOldFactionsOnly( limitArmies );
  TheGameSpyGame->setUseStats( useStats );
	req.stagingRoomCreation.exeCRC = TheGlobalData->m_exeCRC;
	req.stagingRoomCreation.iniCRC = TheGlobalData->m_iniCRC;
	req.stagingRoomCreation.gameVersion = TheGameSpyInfo->getInternalIP();
	req.stagingRoomCreation.restrictGameList = TheGameSpyConfig->restrictGamesToLobby();

	Int ladderSelectPos = -1, ladderID = -1;
	GadgetComboBoxGetSelectedPos(comboBoxLadderName, &ladderSelectPos);
	req.ladderIP = "localhost";
	req.stagingRoomCreation.ladPort = 0;
	if (ladderSelectPos >= 0)
	{
		ladderID = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxLadderName, ladderSelectPos);
		if (ladderID != 0)
		{
			// actual ladder
			const LadderInfo *info = TheLadderList->findLadderByIndex(ladderID);
			if (info)
			{
				req.ladderIP = info->address.str();
				req.stagingRoomCreation.ladPort = info->port;
			}
		}
	}
	TheGameSpyGame->setLadderIP(req.ladderIP.c_str());
	TheGameSpyGame->setLadderPort(req.stagingRoomCreation.ladPort);
	req.hostPingStr = TheGameSpyInfo->getPingString().str();

	TheGameSpyPeerMessageQueue->addRequest(req);
}
