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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: MainMenu.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: Main menu window callbacks
//
// The phone's main menu; the desktop's is SoloHome.cpp.  One rail in the menu language: the game's
// name, the open list's buttons, the leaving button set apart.  Solo Play and Load swap the rail's
// list; a side, Generals' Challenge and Mods open a panel.  Every window comes from
// MainMenuTouch.wnd (Tools/mainmenu_layout.py) and is placed here at one scale from the screen's
// right edge (GameClient/MainMenuLayout.h) and drawn here.  Multiplayer opens the LAN lobby; online
// play is entered from the launcher, which starts the game with -online and -onlinelogin
// (Shell::showShell), and only such a game has an ONLINE key.
//
// The main rail stands at the bottom right with its buttons two to a row and EXIT at the top left;
// Solo Play, Load and every panel they open fill the safe area as a sheet (TouchBox.h), BACK in its
// bar.  See "The phone's menu" below.
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "gamespy/ghttp/ghttp.h"

#include "Lib/BaseType.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/UserPreferences.h"
#include "Common/version.h"
#include "Common/GameLOD.h"
#include "Common/FileSystem.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/UiAnimClock.h"
#include "Lib/Clock.h"
#include "GameClient/ExtendedMessageBox.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/MainMenuLayout.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/SkirmishRoom.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/UIStyle.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/TouchUI.h"
#include "GameClient/TouchBox.h"
#include "GameClient/Image.h"
#include "GameNetwork/GUIUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/WindowVideoManager.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/GameClient.h"
#include "GameClient/GUICallbacks.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/ChallengeGenerals.h"

#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/BuddyThread.h"

#include "GameNetwork/DownloadManager.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

#include "GameClient/CDCheck.h"
//Added By Saad
//for accessing the InGameUI
#include "GameClient/InGameUI.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////

static Bool raiseMessageBoxes = TRUE;
static Bool campaignSelected = FALSE;
#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
static GameWindow *buttonCampaign = NULL;
#ifdef TEST_COMPRESSION
static GameWindow *buttonCompressTest = NULL;
void DoCompressTest( void );
#endif // TEST_COMPRESSION
#endif

// window pointers --------------------------------------------------------------------------------
static GameWindow *parentMainMenu = NULL;

// the main rail (MapBorder2)
static GameWindow *buttonSinglePlayer = NULL;
static GameWindow *buttonMultiPlayer = NULL;
static GameWindow *buttonOnline = NULL;
static GameWindow *buttonLoadReplay = NULL;
static GameWindow *buttonOptions = NULL;
static GameWindow *buttonCredits = NULL;
static GameWindow *buttonExit = NULL;
// the Solo Play rail (MapBorder)
static GameWindow *buttonUSA = NULL;
static GameWindow *buttonGLA = NULL;
static GameWindow *buttonChina = NULL;
static GameWindow *buttonChallenge = NULL;
static GameWindow *buttonSkirmish = NULL;
static GameWindow *buttonMods = NULL;
static GameWindow *buttonSingleBack = NULL;
// the Load rail (MapBorder3)
static GameWindow *buttonLoad = NULL;
static GameWindow *buttonReplay = NULL;
static GameWindow *buttonLoadReplayBack = NULL;
// the campaign panel: the tabs (MapBorder6), the mission tiles (MapBorder5), the difficulty keys (MapBorder4)
static GameWindow *buttonCampaignGenerals = NULL;
static GameWindow *buttonCampaignZH = NULL;
enum { MISSION_BUTTONS = 7 };
static GameWindow *buttonMission[MISSION_BUTTONS];
static AsciiString missionNames[MISSION_BUTTONS];
static GameWindow *buttonEasy = NULL;
static GameWindow *buttonMedium = NULL;
static GameWindow *buttonHard = NULL;
// the Mods panel (MapBorder7)
static GameWindow *buttonModeDirectStrike = NULL;
static GameWindow *buttonModeApocalypse = NULL;
static GameWindow *buttonModeAod = NULL;		///< NULL under a layout from before it
static GameWindow *buttonModeKoth = NULL;		///< NULL under a layout from before it
static GameWindow *buttonModeDeathmatch = NULL;		///< NULL under a layout from before it
static GameWindow *labelVersion = NULL;
static GameWindow *buttonWorldBuilder = NULL;
static GameWindow *getUpdate = NULL;

// the frames, each an outer and an inner window as EA nested them
enum MenuFrame
{
	FRAME_MAIN,				// MapBorder2
	FRAME_SOLO,				// MapBorder
	FRAME_LOAD,				// MapBorder3
	FRAME_MULTI,			// MapBorder1, EA's Multiplayer list: never shown
	FRAME_TABS,				// MapBorder6
	FRAME_TILES,			// MapBorder5
	FRAME_KEYS,				// MapBorder4
	FRAME_MODS,				// MapBorder7
	FRAME_COUNT
};
static const char *const FRAME_NAMES[ FRAME_COUNT ][ 2 ] =
{
	{ "MainMenu.wnd:MapBorder2", "MainMenu.wnd:EarthMap2" },
	{ "MainMenu.wnd:MapBorder", "MainMenu.wnd:EarthMap" },
	{ "MainMenu.wnd:MapBorder3", "MainMenu.wnd:EarthMap3" },
	{ "MainMenu.wnd:MapBorder1", "MainMenu.wnd:EarthMap1" },
	{ "MainMenu.wnd:MapBorder6", "MainMenu.wnd:EarthMap6" },
	{ "MainMenu.wnd:MapBorder5", "MainMenu.wnd:EarthMap5" },
	{ "MainMenu.wnd:MapBorder4", "MainMenu.wnd:EarthMap4" },
	{ "MainMenu.wnd:MapBorder7", "MainMenu.wnd:EarthMap7" },
};
static GameWindow *frames[ FRAME_COUNT ][ 2 ];

// EA's windows the rail does without: hidden whenever the menu shows
static const char *const RETIRED_WINDOWS[] =
{
	"MainMenu.wnd:MainMenuRuler", "MainMenu.wnd:Logo", "MainMenu.wnd:GreenDot", "MainMenu.wnd:Clock",
	"MainMenu.wnd:WinGrowMarker", "MainMenu.wnd:ButtonGetMapPack", "MainMenu.wnd:ButtonGetUpdate",
	"MainMenu.wnd:ButtonUSARecentSave", "MainMenu.wnd:ButtonUSALoadGame", "MainMenu.wnd:ButtonGLARecentSave",
	"MainMenu.wnd:ButtonGLALoadGame", "MainMenu.wnd:ButtonChinaRecentSave", "MainMenu.wnd:ButtonChinaLoadGame",
	"MainMenu.wnd:WinFactionTraining", "MainMenu.wnd:WinFactionTrainingSmall", "MainMenu.wnd:WinFactionTrainingMedium",
	"MainMenu.wnd:WinFactionSkirmish", "MainMenu.wnd:WinFactionSkirmishSmall", "MainMenu.wnd:WinFactionSkirmishMedium",
	"MainMenu.wnd:WinFactionUS", "MainMenu.wnd:WinFactionUSSmall", "MainMenu.wnd:WinFactionUSMedium",
	"MainMenu.wnd:WinFactionGLA", "MainMenu.wnd:WinFactionGLASmall", "MainMenu.wnd:WinFactionGLAMedium",
	"MainMenu.wnd:WinFactionChina", "MainMenu.wnd:WinFactionChinaSmall", "MainMenu.wnd:WinFactionChinaMedium",
	"MainMenu.wnd:ButtonCampaignBack", "MainMenu.wnd:ButtonMissionBack", "MainMenu.wnd:ButtonDiffBack",
	"MainMenu.wnd:StaticTextSelectDifficulty",
};

// what the rail shows and what it has opened
enum RailList { RAIL_MAIN, RAIL_SOLO, RAIL_LOAD };
enum RailPanel { PANEL_NONE, PANEL_CAMPAIGN, PANEL_MODS };
enum RailSide { SIDE_USA, SIDE_GLA, SIDE_CHINA, SIDE_CHALLENGE };
static Int railList = RAIL_MAIN;
static Int railPanel = PANEL_NONE;
static Int railSide = SIDE_USA;
static Bool campaignTabs = FALSE;		// the side's original Generals campaign is installed
static Bool generalsOpen = FALSE;		// its tab is the open one
static Int missionCount = 0;
static Int missionPicked = 0;

static Bool buttonPushed = FALSE;
static Bool isShuttingDown = FALSE;
static Bool startGame = FALSE;
static Bool launchChallengeMenu = FALSE;
static Bool FirstTimeRunningTheGame = TRUE;

//Added by Saad
void AcceptResolution();
void DeclineResolution();
GameWindow *resAcceptMenu = NULL;
extern DisplaySettings oldDispSettings, newDispSettings;
extern Bool dispChanged;

static void layOutMenu( void );

void HandleCanceledDownload( Bool resetDropDown )
{
	buttonPushed = FALSE;
	if( resetDropDown )
	{
		railList = RAIL_MAIN;
		railPanel = PANEL_NONE;
		layOutMenu();
	}
}

static void quitCallback( void )
{
	buttonPushed = TRUE;
	TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_SELECTED]);
	TheShell->pop();
	TheGameEngine->setQuitting( TRUE );

	if (TheGameLogic->isInGame())
		TheMessageStream->appendMessage( GameMessage::MSG_CLEAR_GAME_DATA );
}


void setupGameStart(AsciiString mapName, GameDifficulty diff)
{
	TheCampaignManager->setGameDifficulty(diff);
	buttonPushed = TRUE;

	if (launchChallengeMenu)
	{
		if (TheChallengeGenerals)
			TheChallengeGenerals->setCurrentDifficulty(diff);

		campaignSelected = TRUE;
		TheShell->push( AsciiString("Menus/ChallengeMenu.wnd") );
	}
	else
	{
		startGame = TRUE;
		TheWritableGlobalData->m_pendingFile = mapName;
		TheShell->reverseAnimatewindow();
		TheTransitionHandler->setGroup("FadeWholeScreen");
	}
}

void prepareCampaignGame(GameDifficulty diff)
{
	OptionPreferences pref;
	pref.setCampaignDifficulty(diff);
	pref.write();
	TheScriptEngine->setGlobalDifficulty(diff);

	buttonPushed = FALSE;
	setupGameStart(TheCampaignManager->getCurrentMap(), diff );
}

static MessageBoxReturnType cancelStartBecauseOfNoCD( void *userData )
{
	return MB_RETURN_CLOSE;
}

static MessageBoxReturnType checkCDCallback( void *userData )
{
	if (!IsFirstCDPresent())
	{
		return MB_RETURN_KEEPOPEN;
	}
	else
	{
		prepareCampaignGame((GameDifficulty)(Int)(intptr_t)userData);
		return MB_RETURN_CLOSE;
	}
}

static void doGameStart( void )
{
	startGame = FALSE;

	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData();

	// send a message to the logic for a new game
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(TheCampaignManager->getGameDifficulty());
	msg->appendIntegerArgument(TheCampaignManager->getRankPoints());
	GameEngine_appendNewGameRates( msg, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom(0);

	isShuttingDown = TRUE;
}

static void checkCDBeforeCampaign(GameDifficulty diff)
{
	if (!IsFirstCDPresent())
	{
		// popup a dialog asking for a CD
		ExMessageBoxOkCancel(TheGameText->fetch("GUI:InsertCDPrompt"), TheGameText->fetch("GUI:InsertCDMessage"),
			(void *)diff, checkCDCallback, cancelStartBecauseOfNoCD);
	}
	else
	{
		prepareCampaignGame(diff);
	}
}

/// Skirmish, or a Mods card: the skirmish room in that mode (SkirmishGameOptionsMenu.cpp)
static void enterSkirmishRoom( Int mode )
{
	if( campaignSelected || buttonPushed )
		return;
	SkirmishRoomSetMode( mode );
	buttonPushed = TRUE;
	campaignSelected = TRUE;
#ifdef _CAMPEA_DEMO
	TheCampaignManager->setCampaign( "MD_CAMPEA_DEMO" );
	checkCDBeforeCampaign(DIFFICULTY_NORMAL);
	return;
#endif
	TheShell->push( AsciiString("Menus/SkirmishGameOptionsMenu.wnd") );
	TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_SKIRMISH_SELECTED]);
}

static void shutdownComplete( WindowLayout *layout )
{
	isShuttingDown = FALSE;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout );

}  // end if

//=================================================================================================
// The rail: where every window stands, and how each is drawn
//=================================================================================================

using MainMenuLayout::Rect;

/// a 1080 length on this screen, by its height
static Int len( Real at1080 )
{
	return MainMenuLayout::length( at1080, TheDisplay->getHeight() );
}

static IRegion2D onScreen( const Rect &r1080 )
{
	const Rect r = MainMenuLayout::onScreen( r1080, TheDisplay->getWidth(), TheDisplay->getHeight() );
	IRegion2D region;
	region.lo.x = r.left;
	region.lo.y = r.top;
	region.hi.x = r.right;
	region.hi.y = r.bottom;
	return region;
}

static IRegion2D windowRegion( GameWindow *window )
{
	IRegion2D r;
	Int w, h;
	window->winGetScreenPosition( &r.lo.x, &r.lo.y );
	window->winGetSize( &w, &h );
	r.hi.x = r.lo.x + w;
	r.hi.y = r.lo.y + h;
	return r;
}

/** Arial at a size of the menu language given at 1080, mapped onto the touch spec's: a label 13 dp,
	* body 16, a key 18, a title 24, the wordmark 28. */
static GameFont *railFont( Int px1080, Bool bold )
{
	const Real dp = px1080 >= 45 ? 28.0f : px1080 >= 25 ? TOUCH_TEXT_TITLE_DP : px1080 >= 20 ? 18.0f
		: px1080 >= 16 ? TOUCH_TEXT_BODY_DP : TOUCH_TEXT_SMALL_DP;
	return TouchUI_font( dp, bold );
}

/// put window on a 1080 rect, its parent already placed
static void place( GameWindow *window, const Rect &r1080 )
{
	if( window == NULL )
		return;
	const IRegion2D r = onScreen( r1080 );
	Int px = 0, py = 0;
	if( window->winGetParent() )
		window->winGetParent()->winGetScreenPosition( &px, &py );
	window->winSetPosition( r.lo.x - px, r.lo.y - py );
	window->winSetSize( r.hi.x - r.lo.x, r.hi.y - r.lo.y );
}

static void placeFrame( Int frame, const Rect &r1080 )
{
	place( frames[ frame ][ 0 ], r1080 );
	place( frames[ frame ][ 1 ], r1080 );
}

static void showFrame( Int frame, Bool show )
{
	for( Int i = 0; i < 2; ++i )
		if( frames[ frame ][ i ] )
			frames[ frame ][ i ]->winHide( !show );
}

/// a window and its frames all shown
static Bool isShown( GameWindow *window )
{
	for( ; window; window = window->winGetParent() )
		if( window->winIsHidden() )
			return FALSE;
	return TRUE;
}

/// one line of text drawn by the menu itself; made on first use, freed with the menu
static DisplayString *menuText( DisplayString *&words, const UnicodeString &text, GameFont *font )
{
	if( words == NULL )
		words = TheDisplayStringManager->newDisplayString();
	if( words->getFont() != font )
		words->setFont( font );
	if( words->getText().compare( text ) != 0 )
		words->setText( text );
	return words;
}

static void freeText( DisplayString *&words )
{
	if( words )
		TheDisplayStringManager->freeDisplayString( words );
	words = NULL;
}

static DisplayString *textFamily = NULL;
static DisplayString *textWordmark[ 2 ] = { NULL, NULL };
static DisplayString *textCaption = NULL;
static DisplayString *textMissionLabel = NULL;
static DisplayString *textDifficultyLabel = NULL;
/// a Mods card's words: its name, its version and the fact's two lines
enum { CARD_TEXT_NAME, CARD_TEXT_VERSION, CARD_TEXT_FACT, CARD_TEXT_FACT_MORE, CARD_TEXTS };
static DisplayString *textCard[ MainMenuLayout::MODE_CARDS ][ CARD_TEXTS ] = { { NULL } };
/// a key's word shortened to the room before its chevron, by MENU_BUTTONS' index; NULL while the word
/// fits whole
static DisplayString *textRailFit[ 40 ] = { NULL };

static void freeMenuTexts( void )
{
	for( Int b = 0; b < (Int)ARRAY_SIZE( textRailFit ); ++b )
		freeText( textRailFit[ b ] );
	freeText( textFamily );
	freeText( textWordmark[ 0 ] );
	freeText( textWordmark[ 1 ] );
	freeText( textCaption );
	freeText( textMissionLabel );
	freeText( textDifficultyLabel );
	for( Int c = 0; c < MainMenuLayout::MODE_CARDS; ++c )
		for( Int i = 0; i < CARD_TEXTS; ++i )
			freeText( textCard[ c ][ i ] );
}

static Color shadowColor( void )
{
	return GameMakeColor( 0, 0, 0, 160 );
}

/// every button the menu draws
struct MenuButton
{
	GameWindow **window;
	Bool onRail;			///< a rail button, else a panel's
};
static const MenuButton MENU_BUTTONS[] =
{
	{ &buttonSinglePlayer, TRUE },
	{ &buttonMultiPlayer, TRUE },
	{ &buttonOnline, TRUE },
	{ &buttonLoadReplay, TRUE },
	{ &buttonOptions, TRUE },
	{ &buttonCredits, TRUE },
	{ &buttonExit, TRUE },
	{ &buttonUSA, TRUE },
	{ &buttonGLA, TRUE },
	{ &buttonChina, TRUE },
	{ &buttonChallenge, TRUE },
	{ &buttonSkirmish, TRUE },
	{ &buttonMods, TRUE },
	{ &buttonSingleBack, TRUE },
	{ &buttonLoad, TRUE },
	{ &buttonReplay, TRUE },
	{ &buttonLoadReplayBack, TRUE },
	{ &buttonCampaignGenerals, FALSE },
	{ &buttonCampaignZH, FALSE },
	{ &buttonMission[ 0 ], FALSE },
	{ &buttonMission[ 1 ], FALSE },
	{ &buttonMission[ 2 ], FALSE },
	{ &buttonMission[ 3 ], FALSE },
	{ &buttonMission[ 4 ], FALSE },
	{ &buttonMission[ 5 ], FALSE },
	{ &buttonMission[ 6 ], FALSE },
	{ &buttonEasy, FALSE },
	{ &buttonMedium, FALSE },
	{ &buttonHard, FALSE },
	{ &buttonModeDirectStrike, FALSE },
	{ &buttonModeApocalypse, FALSE },
	{ &buttonModeAod, FALSE },
	{ &buttonModeKoth, FALSE },
	{ &buttonModeDeathmatch, FALSE },
};
static_assert( ARRAY_SIZE( MENU_BUTTONS ) <= ARRAY_SIZE( textRailFit ), "a rail key without its shortened word" );

static const MenuButton *menuButton( GameWindow *window )
{
	for( Int i = 0; i < (Int)ARRAY_SIZE( MENU_BUTTONS ); ++i )
		if( window && *MENU_BUTTONS[ i ].window == window )
			return &MENU_BUTTONS[ i ];
	return NULL;
}

/// -nomultiplayer, the launcher's Play past a waiting update: Multiplayer stands greyed and answers nothing
static Bool multiplayerLocked( GameWindow *window )
{
	return window != NULL && window == buttonMultiPlayer && TheGlobalData && TheGlobalData->m_noMultiplayer;
}

/// the rail's buttons in the open list, the leaving one last
static Int railButtons( GameWindow *list[ 8 ] )
{
	Int n = 0;
	if( railList == RAIL_SOLO )
	{
		GameWindow *solo[] = { buttonUSA, buttonGLA, buttonChina, buttonChallenge, buttonSkirmish, buttonMods, buttonSingleBack };
		for( Int i = 0; i < (Int)ARRAY_SIZE( solo ); ++i )
			list[ n++ ] = solo[ i ];
	}
	else if( railList == RAIL_LOAD )
	{
		list[ n++ ] = buttonLoad;
		list[ n++ ] = buttonReplay;
		list[ n++ ] = buttonLoadReplayBack;
	}
	else
	{
		list[ n++ ] = buttonSinglePlayer;
		list[ n++ ] = buttonMultiPlayer;
		// only a game the launcher started on its online part has a service to dial
		if( buttonOnline && OnlineIsEnabled() )
			list[ n++ ] = buttonOnline;
		list[ n++ ] = buttonLoadReplay;
		list[ n++ ] = buttonOptions;
		list[ n++ ] = buttonCredits;
		list[ n++ ] = buttonExit;
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
// The phone's menu (docs/plans/ANDROID-TOUCH-MENUS.md in the wrapper).  The 1080 board on the
// height's scale, its numbers given here in dp.  A dp is the height over 460.8 and a board unit the
// height over 1080, so a dp is 2.34 units on every screen.  The main rail stands on the safe area's
// bottom right, its buttons 56 dp rows two to a row (an odd last one across both), EXIT a 48 dp key at
// the top left inside the safe area.  Solo Play and Load, and the side, Challenge and Mods panels Solo
// Play opens, are sheets (the owner's 2026-12-04 decision, TouchBox::Sheet): the safe area whole, BACK
// and the title in the bar, the list's buttons as tiles across the body, a panel's content in the
// body, the difficulty keys in the key row.
//-------------------------------------------------------------------------------------------------
namespace TouchMenu
{
	const Real PAD = 16.0f;							///< inside the rail
	const Real COLUMN = 180.0f;					///< a rail button's width, two to a row
	const Real HEAD = 100.0f;						///< the rail's name over its buttons
	const Real FAMILY_TOP = 16.0f;			///< the family line and the version
	const Real FAMILY = 18.0f;
	const Real WORDMARK_TOP = 38.0f;
	const Real WORDMARK = 40.0f;
	const Real HEADER_RULE = 82.0f;
	const Real EDGE = 12.0f;						///< off the top and the foot where the OS asks for no inset
	const Real LEAVE_WIDTH = 140.0f;		///< the leaving key
	const Real LABEL = 22.0f;						///< MISSION and the air under it
	const Real SECTION = 12.0f;
	const Real TILE_LEAST = 56.0f;			///< a mission tile's least width; tiles wrap to more rows under it
	const Real SHEET_TILE = 96.0f;			///< a list's button on its sheet at least, three to a row (two for two)
}

/// a length in dp in board units
static Int dpUnits( Real dp )
{
	// a dp is at most the height over 460.8 (TouchUI caps it by the width), so ask TouchUI's own
	const Int h = TheDisplay->getHeight();
	if( h <= 0 )
		return (Int)( dp * MainMenuLayout::BOARD_HEIGHT / TOUCH_DP_PER_HEIGHT + 0.5f );
	return (Int)( dp * TouchUI_pixelsPerDp() * MainMenuLayout::BOARD_HEIGHT / h + 0.5f );
}

/// screen pixels in board units
static Int pixelUnits( Int pixels )
{
	const Int h = TheDisplay->getHeight();
	return h > 0 ? (Int)( pixels * (Real)MainMenuLayout::BOARD_HEIGHT / h + 0.5f ) : pixels;
}

/// the safe area's edges on the board: the board's x 1920 is the screen's right edge
static Int touchLeft( void )
{
	return MainMenuLayout::BOARD_WIDTH - pixelUnits( TheDisplay->getWidth() ) + pixelUnits( TouchUI_insetLeft() );
}

/// the rail's right and foot on the safe area's: the phone's frame (UIStyle::frameTouch) stands wholly
/// inside the rail, so nothing of it reaches the inset
static Int touchRight( void )
{
	return MainMenuLayout::BOARD_WIDTH - max( pixelUnits( TouchUI_insetRight() ), dpUnits( TouchMenu::EDGE ) );
}

static Int touchTop( void )
{
	return max( pixelUnits( TouchUI_insetTop() ), dpUnits( TouchMenu::EDGE ) );
}

static Int touchBottom( void )
{
	return MainMenuLayout::BOARD_HEIGHT - max( pixelUnits( TouchUI_insetBottom() ), dpUnits( TouchMenu::EDGE ) );
}

/// the phone's Solo Play and Load, and every panel, stand on a sheet over the whole safe area
static Bool menuSheet( void )
{
	return railList != RAIL_MAIN || railPanel != PANEL_NONE;
}

/// the open sheet: a side's panel has its difficulty keys in the key row, the rest (Generals'
/// Challenge's in the body) no keys
static TouchBox::Sheet openSheet( void )
{
	return TouchBox::sheet( railPanel == PANEL_CAMPAIGN && railSide != SIDE_CHALLENGE );
}

/// a rect on the screen in board units, onScreen's inverse to a unit
static Rect boardOf( const IRegion2D &r )
{
	const Int w = TheDisplay->getWidth();
	return MainMenuLayout::rect( MainMenuLayout::BOARD_WIDTH - pixelUnits( w - r.lo.x ), pixelUnits( r.lo.y ),
		MainMenuLayout::BOARD_WIDTH - pixelUnits( w - r.hi.x ), pixelUnits( r.hi.y ) );
}

/// a list's button index of items on its sheet: three to a row, two for two, the rows sharing the
/// body's height so a short list leaves no empty glass under its tiles
static IRegion2D sheetTile( Int index, Int items )
{
	const TouchBox::Sheet s = openSheet();
	const Int perRow = items <= 2 ? max( 1, items ) : 3;
	const Int rows = max( 1, ( items + perRow - 1 ) / perRow );
	const Int w = ( s.body.hi.x - s.body.lo.x - ( perRow - 1 ) * s.gap ) / perRow;
	const Int h = max( TouchUI_dp( TouchMenu::SHEET_TILE ), ( s.body.hi.y - s.body.lo.y - ( rows - 1 ) * s.gap ) / rows );
	const Int x0 = s.body.lo.x + ( index % perRow ) * ( w + s.gap );
	const Int y0 = s.body.lo.y + ( index / perRow ) * ( h + s.gap );
	return MenuBox::region( x0, y0, x0 + w, y0 + h );
}

static Rect railRect( void )
{
	using namespace TouchMenu;
	GameWindow *list[ 8 ];
	const Int items = railButtons( list ) - 1;
	const Int rows = max( 1, ( items + 1 ) / 2 );
	const Int right = touchRight(), bottom = touchBottom();
	const Int height = dpUnits( HEAD + rows * TOUCH_LIST_ROW_DP + ( rows - 1 ) * TOUCH_GAP_DP + PAD );
	return MainMenuLayout::rect( right - dpUnits( 2 * PAD + 2 * COLUMN + TOUCH_GAP_DP ), bottom - height, right, bottom );
}

/// button index of items; index == items is the leaving key, at the top left
static Rect railButtonRect( Int index, Int items )
{
	using namespace TouchMenu;
	if( index >= items )
	{
		const Int left = touchLeft(), top = touchTop();
		return MainMenuLayout::rect( left, top, left + dpUnits( LEAVE_WIDTH ), top + dpUnits( TOUCH_TARGET_DP ) );
	}
	const Rect rail = railRect();
	const Int row = index / 2, column = index % 2;
	const Int top = rail.top + dpUnits( HEAD + row * ( TOUCH_LIST_ROW_DP + TOUCH_GAP_DP ) );
	Int left = rail.left + dpUnits( PAD + column * ( COLUMN + TOUCH_GAP_DP ) );
	Int right = left + dpUnits( COLUMN );
	if( items % 2 == 1 && index == items - 1 )
	{
		left = rail.left + dpUnits( PAD );
		right = rail.right - dpUnits( PAD );
	}
	return MainMenuLayout::rect( left, top, right, top + dpUnits( TOUCH_LIST_ROW_DP ) );
}

/// mission tiles to a row: as many as stay TILE_LEAST wide, every one when they fit
static Int touchTilesPerRow( Int count, Int width )
{
	const Int gap = dpUnits( TOUCH_GAP_DP );
	const Int fit = ( width + gap ) / ( dpUnits( TouchMenu::TILE_LEAST ) + gap );
	return max( 1, min( max( 1, count ), fit ) );
}

/// a side's panel; the tops are -1 for the rows it does without
struct CampaignPanel
{
	Rect panel;
	Int tabsTop, missionLabel, tilesTop, difficultyLabel, keysTop;
};

/** A side's panel on the sheet: the panel is the body, the tabs at its top, MISSION and the tiles
	* under them, the difficulty keys in the key row with no label (EASY, MEDIUM, HARD say it).
	* Generals' Challenge has no missions: DIFFICULTY and its three keys as tiles across the body. */
static CampaignPanel campaignPanel( void )
{
	using namespace TouchMenu;
	const Bool tiles = railSide != SIDE_CHALLENGE, tabs = campaignTabs && tiles;
	const TouchBox::Sheet s = TouchBox::sheet( tiles );
	CampaignPanel p;
	p.panel = boardOf( s.body );
	p.tabsTop = p.missionLabel = p.tilesTop = p.difficultyLabel = -1;
	Int y = p.panel.top;
	if( tabs )
	{
		p.tabsTop = y;
		y += dpUnits( TOUCH_TARGET_DP + SECTION );
	}
	if( tiles )
	{
		p.missionLabel = y;
		p.tilesTop = y + dpUnits( LABEL );
		p.keysTop = boardOf( s.keys ).top;
	}
	else
	{
		p.difficultyLabel = y;
		p.keysTop = y + dpUnits( LABEL );
	}
	return p;
}

/// the lit key Enter presses on the rail; Medium and Direct Strike light themselves in their panels
static GameWindow *railPrimary( void )
{
	if( railList == RAIL_MAIN )
		return multiplayerLocked( buttonMultiPlayer ) ? buttonSinglePlayer : buttonMultiPlayer;
	if( railList == RAIL_LOAD )
		return buttonLoad;
	return NULL;
}

/// what Enter presses: the rail's lit key, or the open panel's
static GameWindow *enterButton( void )
{
	if( railPanel == PANEL_CAMPAIGN )
		return buttonMedium;
	if( railPanel == PANEL_MODS )
		return buttonModeDirectStrike;
	return railPrimary();
}

/// the rail button whose panel is open, green
static GameWindow *railOpen( void )
{
	if( railPanel == PANEL_MODS )
		return buttonMods;
	if( railPanel != PANEL_CAMPAIGN )
		return NULL;
	GameWindow *sides[] = { buttonUSA, buttonGLA, buttonChina, buttonChallenge };
	return sides[ railSide ];
}

/// the two tabs, Generals then Zero Hour
static Rect campaignTabRect( const CampaignPanel &p, Int index )
{
	const Int left = p.panel.left, right = p.panel.right;
	const Int half = ( right - left - dpUnits( TOUCH_GAP_DP ) ) / 2;
	const Int bottom = p.tabsTop + dpUnits( TOUCH_TARGET_DP );
	return index == 0 ? MainMenuLayout::rect( left, p.tabsTop, left + half, bottom )
		: MainMenuLayout::rect( right - half, p.tabsTop, right, bottom );
}

/// mission tile index of count, in rows of touchTilesPerRow
static Rect missionTileRect( const CampaignPanel &p, Int index, Int count )
{
	const Int left = p.panel.left, right = p.panel.right;
	const Int gap = dpUnits( TOUCH_GAP_DP ), height = dpUnits( TOUCH_LIST_ROW_DP );
	const Int perRow = touchTilesPerRow( count, right - left );
	const Real width = ( right - left - gap * ( perRow - 1 ) ) / (Real)perRow;
	const Int column = index % perRow, row = index / perRow;
	const Int x0 = left + (Int)( column * ( width + gap ) + 0.5f );
	const Int x1 = left + (Int)( column * ( width + gap ) + width + 0.5f );
	const Int y0 = p.tilesTop + row * ( height + gap );
	return MainMenuLayout::rect( x0, y0, x1, y0 + height );
}

/// Easy, Medium, Hard in the sheet's key row, Hard rightmost and Medium lit, or for Generals'
/// Challenge three tiles across the body
static Rect difficultyKeyRect( const CampaignPanel &p, Int index )
{
	if( p.tilesTop >= 0 )
		return boardOf( TouchBox::sheetKey( TouchBox::sheet( TRUE ), 2 - index ) );
	const Int left = p.panel.left, right = p.panel.right;
	const Int gap = dpUnits( TOUCH_GAP_DP ), w = ( right - left - 2 * gap ) / 3;
	const Int x0 = left + index * ( w + gap );
	return MainMenuLayout::rect( x0, p.keysTop, x0 + w, p.keysTop + dpUnits( TouchMenu::SHEET_TILE ) );
}

/// a card of the Mods panel, rows down the sheet's body: a third of its width is too narrow for a name
/// at the touch text floor
static Rect modeCardRect( Int index )
{
	const Rect p = boardOf( TouchBox::sheet( FALSE ).body );
	// the cards share the body's height, as the sheet's tiles do
	const Int gap = dpUnits( TOUCH_GAP_DP ), cards = MainMenuLayout::MODE_CARDS;
	const Int row = ( p.bottom - p.top - ( cards - 1 ) * gap ) / cards;
	const Int top = p.top + index * ( row + gap );
	return MainMenuLayout::rect( p.left, top, p.right, top + row );
}

/// a check-like button's pushed state, the open side's and the picked mission's
static void setPicked( GameWindow *window, Bool picked )
{
	if( window && BitTest( window->winGetStatus(), WIN_STATUS_CHECK_LIKE ) )
		GadgetCheckLikeButtonSetVisualCheck( window, picked );
}

/** The side buttons and the mission tiles hold their choice as their pushed state, so what the
	* panel shows is the gadgets' own state and not only a picture (ui_walk.py reads it). */
static void showPicked( void )
{
	GameWindow *open = railOpen();
	GameWindow *sides[] = { buttonUSA, buttonGLA, buttonChina, buttonChallenge, buttonMods };
	for( Int i = 0; i < (Int)ARRAY_SIZE( sides ); ++i )
		setPicked( sides[ i ], sides[ i ] == open );
	for( Int m = 0; m < MISSION_BUTTONS; ++m )
		setPicked( buttonMission[ m ], railPanel == PANEL_CAMPAIGN && m == missionPicked && m < missionCount );
}

/// every window where the rail and its panel put it, the rest hidden
static void layOutMenu( void )
{
	if( parentMainMenu == NULL )
		return;
	for( Int i = 0; i < (Int)ARRAY_SIZE( RETIRED_WINDOWS ); ++i )
	{
		GameWindow *win = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( RETIRED_WINDOWS[ i ] ) );
		if( win )
			win->winHide( TRUE );
	}
	for( Int f = 0; f < FRAME_COUNT; ++f )
		showFrame( f, FALSE );
	if( buttonOnline )
		buttonOnline->winHide( TRUE );
	// the leaving keys stand on the menu's parent, out of their frames (dressMenu)
	GameWindow *leaving[] = { buttonExit, buttonSingleBack, buttonLoadReplayBack };
	for( Int i = 0; i < (Int)ARRAY_SIZE( leaving ); ++i )
		if( leaving[ i ] )
			leaving[ i ]->winHide( TRUE );

	// the rail, hidden head and all while a sheet stands over it
	const Int railFrame = railList == RAIL_SOLO ? FRAME_SOLO : railList == RAIL_LOAD ? FRAME_LOAD : FRAME_MAIN;
	GameWindow *list[ 8 ];
	const Int count = railButtons( list );
	if( menuSheet() )
	{
		// the phone's sheet: the list's frame is the body (a window is hit only inside its parent), its
		// buttons tiles across it, hidden with it under a panel; the leaving key is BACK in the bar
		const TouchBox::Sheet s = openSheet();
		for( Int i = 0; i < 2; ++i )
			TouchBox::place( frames[ railFrame ][ i ], s.body );
		showFrame( railFrame, railPanel == PANEL_NONE );
		for( Int b = 0; b < count - 1; ++b )
		{
			TouchBox::place( list[ b ], sheetTile( b, count - 1 ) );
			if( list[ b ] )
				list[ b ]->winHide( FALSE );
		}
		TouchBox::place( list[ count - 1 ], s.back );
		if( list[ count - 1 ] )
			list[ count - 1 ]->winHide( FALSE );
		// the title fitted once to the bar's room after BACK: the list's, the open side's, or MODS
		GameWindow *open = railOpen();
		const UnicodeString title = railPanel == PANEL_MODS ? TheGameText->fetch( "GUI:Mods" )
			: railPanel == PANEL_CAMPAIGN && open ? open->winGetText()
			: TheGameText->fetch( railList == RAIL_SOLO ? "GUI:SinglePlayer" : "GUI:ReplayMenu" );
		GameFont *font = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
		menuText( textCaption, UIStyle::fitText( UIStyle::capitals( title ), font, s.title.hi.x - s.title.lo.x ), font );
	}
	else
	{
		placeFrame( railFrame, railRect() );
		showFrame( railFrame, TRUE );
		for( Int b = 0; b < count; ++b )
		{
			place( list[ b ], railButtonRect( b, count - 1 ) );
			if( list[ b ] )
				list[ b ]->winHide( FALSE );
		}
	}
	if( labelVersion )
	{
		const Rect rail = railRect();
		const Int right = rail.right - dpUnits( TouchMenu::PAD ), top = rail.top + dpUnits( TouchMenu::FAMILY_TOP );
		place( labelVersion, MainMenuLayout::rect( right - dpUnits( 110.0f ), top, right, top + dpUnits( TouchMenu::FAMILY ) ) );
		labelVersion->winHide( menuSheet() );
	}

	if( railPanel == PANEL_CAMPAIGN )
	{
		const CampaignPanel p = campaignPanel();
		const Int left = p.panel.left, right = p.panel.right;
		if( p.tabsTop >= 0 )
		{
			const Rect tab = campaignTabRect( p, 0 );
			placeFrame( FRAME_TABS, MainMenuLayout::rect( left, tab.top, right, tab.bottom ) );
			showFrame( FRAME_TABS, TRUE );
			place( buttonCampaignGenerals, tab );
			place( buttonCampaignZH, campaignTabRect( p, 1 ) );
		}
		if( p.tilesTop >= 0 )
		{
			const Rect last = missionTileRect( p, max( 0, missionCount - 1 ), missionCount );
			placeFrame( FRAME_TILES, MainMenuLayout::rect( left, p.tilesTop, right, last.bottom ) );
			showFrame( FRAME_TILES, TRUE );
			for( Int m = 0; m < MISSION_BUTTONS; ++m )
			{
				if( buttonMission[ m ] == NULL )
					continue;
				buttonMission[ m ]->winHide( m >= missionCount );
				if( m < missionCount )
					place( buttonMission[ m ], missionTileRect( p, m, missionCount ) );
			}
		}
		// the frame holds the keys: the sheet's key row reaches past the body's sides
		const Rect easy = difficultyKeyRect( p, 0 ), hard = difficultyKeyRect( p, 2 );
		placeFrame( FRAME_KEYS, MainMenuLayout::rect( min( left, easy.left ), easy.top, max( right, hard.right ), easy.bottom ) );
		showFrame( FRAME_KEYS, TRUE );
		place( buttonEasy, easy );
		place( buttonMedium, difficultyKeyRect( p, 1 ) );
		place( buttonHard, hard );
	}
	else if( railPanel == PANEL_MODS )
	{
		const Rect a = modeCardRect( 0 ), b = modeCardRect( 1 ), c = modeCardRect( 2 ), d = modeCardRect( 3 ), e = modeCardRect( 4 );
		placeFrame( FRAME_MODS, MainMenuLayout::rect( a.left, a.top, e.right, e.bottom ) );
		showFrame( FRAME_MODS, TRUE );
		place( buttonModeDirectStrike, a );
		place( buttonModeApocalypse, b );
		place( buttonModeAod, c );
		place( buttonModeKoth, d );
		place( buttonModeDeathmatch, e );
	}
	showPicked();
}

/// the campaign the manager is on, its missions into the tiles; the first one picked
static void loadMissions( void )
{
	Campaign *campaign = TheCampaignManager->getCurrentCampaign();
	Mission *mission = campaign ? campaign->getNextMission( NULL ) : NULL;
	missionCount = 0;
	for( Int i = 0; i < MISSION_BUTTONS; ++i )
	{
		missionNames[ i ].clear();
		if( mission )
		{
			missionNames[ i ] = mission->m_name;
			mission = campaign->getNextMission( mission );
			missionCount = i + 1;
		}
	}
	missionPicked = 0;
}

/// The side's original Generals campaign is offered when Campaign.ini names one and its first
/// mission's map is installed.  Leaves the campaign manager on it, or on none.
static Bool generalsCampaignInstalled( const char *campaign )
{
	TheCampaignManager->setCampaign( campaign );
	Mission *first = TheCampaignManager->getCurrentMission();
	return first && TheFileSystem->doesFileExist( first->m_mapName.str() );
}

//-------------------------------------------------------------------------------------------------
/** A list or panel the rail opens comes up out of black, as EA's FULLFADE brought its screens in, at
	* the player's Menu Transition Speed (UiAnimClock.h).  The redesign's panels used to snap, which
	* left that slider with nothing to pace on this screen.  The window is one pixel in the corner and
	* takes no input, so a click during the fade reaches the button under it; its draw covers the
	* panel or the rail wherever they are.  The darkness is read off the clock at every picture, since
	* the menu's update runs at most 30 times a second and a step a call held 400% to 100%'s third of
	* a second. */
//-------------------------------------------------------------------------------------------------
static const Real MENU_FADE_FRAMES = 10.0f;		// EA's FULLFADETRANSITION_END, a third of a second as authored
static const char *const MENU_FADE_WINDOW_NAME = "MainMenu.wnd:MenuFade";
static GameWindow *menuFade = NULL;
static UnsignedInt menuFadeStartMs = 0;

/// how far the fade has come, 0 at the click and 1 when the panel stands in full
static Real menuFadeShare( void )
{
	const Real frames = (Real)( Clock_Milliseconds() - menuFadeStartMs ) * GameClient_menuAnimStepsPerSec() / 1000.0f;
	return min( 1.0f, frames / MENU_FADE_FRAMES );
}

static IRegion2D menuFadeRegion( void )
{
	return menuSheet() ? openSheet().whole : onScreen( railRect() );
}

static void drawMenuFade( GameWindow *, WinInstanceData * )
{
	const Int alpha = REAL_TO_INT( 255.0f * ( 1.0f - menuFadeShare() ) );
	if( alpha <= 0 )
		return;
	const IRegion2D r = menuFadeRegion();
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor( 0, 0, 0, alpha ) );
}

/// the fade's window, the menu's first child so it draws over every other
static void dressMenuFade( void )
{
	const NameKeyType id = TheNameKeyGenerator->nameToKey( AsciiString( MENU_FADE_WINDOW_NAME ) );
	menuFade = TheWindowManager->winGetWindowFromId( parentMainMenu, id );
	if( menuFade == NULL )
	{
		menuFade = TheWindowManager->winCreate( parentMainMenu, WIN_STATUS_ENABLED | WIN_STATUS_NO_INPUT | WIN_STATUS_HIDDEN,
			0, 0, 1, 1, GameWinDefaultSystem );
		menuFade->winGetInstanceData()->m_decoratedNameString = MENU_FADE_WINDOW_NAME;
		menuFade->winSetWindowId( id );
		menuFade->winSetDrawFunc( drawMenuFade );
	}
	menuFade->winHide( TRUE );
}

static void startMenuFade( void )
{
	if( menuFade == NULL || !TheGlobalData->m_animateWindows )
		return;
	menuFadeStartMs = Clock_Milliseconds();
	menuFade->winHide( FALSE );
}

/// the window goes once the panel stands in full
static void endMenuFade( void )
{
	if( menuFade && !menuFade->winIsHidden() && menuFadeShare() >= 1.0f )
		menuFade->winHide( TRUE );
}

static const char *const ZERO_HOUR_CAMPAIGNS[] = { "USA", "GLA", "China" };
static const char *const GENERALS_CAMPAIGNS[] = { "GEN_USA", "GEN_GLA", "GEN_CHINA" };

/// a side's panel: its Zero Hour campaign open, the original one on a tab when installed
static void openCampaign( Int side )
{
	railSide = side;
	railPanel = PANEL_CAMPAIGN;
	generalsOpen = FALSE;
	if( side == SIDE_CHALLENGE )
	{
		campaignTabs = FALSE;
		TheCampaignManager->setCampaign( AsciiString::TheEmptyString );
		missionCount = 0;
	}
	else
	{
		campaignTabs = generalsCampaignInstalled( GENERALS_CAMPAIGNS[ side ] );
		TheCampaignManager->setCampaign( ZERO_HOUR_CAMPAIGNS[ side ] );
#ifdef _CAMPEA_DEMO
		static const char *const DEMO[] = { "MD_USA_1_DEMO", "MD_USA_2_DEMO", "MD_GLA_3_DEMO" };
		TheCampaignManager->setCampaign( DEMO[ side ] );
#endif
		loadMissions();
	}
	layOutMenu();
	startMenuFade();
}

static void closePanel( void )
{
	if( railPanel == PANEL_CAMPAIGN )
		TheCampaignManager->setCampaign( AsciiString::TheEmptyString );
	railPanel = PANEL_NONE;
	layOutMenu();
}

static void showList( Int list )
{
	railList = list;
	railPanel = PANEL_NONE;
	layOutMenu();
	startMenuFade();
}

/// a difficulty key: the picked mission, or Generals' Challenge's menu, at that difficulty
static void startAtDifficulty( GameDifficulty diff )
{
	if( buttonPushed )
		return;
	launchChallengeMenu = railSide == SIDE_CHALLENGE;
	if( !launchChallengeMenu )
	{
		Campaign *campaign = TheCampaignManager->getCurrentCampaign();
		if( campaign == NULL || missionPicked >= missionCount )
			return;
		// the campaign starts here and carries on from it as it would have; every campaign mission
		// starts at rank 0 whatever came before (CampaignManager::getRankPoints)
		TheCampaignManager->setCampaignAndMission( campaign->m_name, missionNames[ missionPicked ] );
	}
	checkCDBeforeCampaign( diff );
}

//-------------------------------------------------------------------------------------------------
// Drawing
//-------------------------------------------------------------------------------------------------

static void drawNothing( GameWindow *, WinInstanceData * )
{
}

static void fillRegion( const IRegion2D &r, Color color )
{
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, color );
}

static void outlineRegion( const IRegion2D &r, Color color )
{
	TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, color );
}

/** The world round the rail darkened as frame A's dim does, but only near it: strongest against the
	* rail, gone 200 px out, so the shell map stays the open area's picture.  Ten rings. */
static void dimNear( const IRegion2D &r )
{
	const Int ring = max( 1, len( 20.0f ) );
	const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	for( Int i = 0; i < 10; ++i )
	{
		const Real fade = 1.0f - ( i + 0.5f ) / 10.0f;
		const Color dim = GameMakeColor( 0, 0, 0, (Int)( 120.0f * fade * sqrtf( fade ) ) );
		const Int in = i * ring, out = ( i + 1 ) * ring;
		const Int x0 = max( 0, r.lo.x - out ), x1 = min( w, r.hi.x + out );
		const Int y0 = max( 0, r.lo.y - out ), y1 = min( h, r.hi.y + out );
		const Int ix0 = r.lo.x - in, ix1 = r.hi.x + in, iy0 = max( 0, r.lo.y - in ), iy1 = min( h, r.hi.y + in );
		if( iy0 > y0 )
			TheDisplay->drawFillRect( x0, y0, x1 - x0, iy0 - y0, dim );
		if( y1 > iy1 )
			TheDisplay->drawFillRect( x0, iy1, x1 - x0, y1 - iy1, dim );
		if( ix0 > x0 )
			TheDisplay->drawFillRect( x0, iy0, ix0 - x0, iy1 - iy0, dim );
		if( x1 > ix1 )
			TheDisplay->drawFillRect( ix1, iy0, x1 - ix1, iy1 - iy0, dim );
	}
}

/// a lit rule two pixels at 1080, across a 1080 span
static void rule( Int left, Int right, Int y, Color color )
{
	const IRegion2D r = onScreen( MainMenuLayout::rect( left, y, right, y + 2 ) );
	UIStyle::litLine( r.lo.x, r.lo.y, r.hi.x - r.lo.x, max( 1, r.hi.y - r.lo.y ), color );
}

/// words at a 1080 point, left aligned, centred on the row of height
static void drawWords( DisplayString *words, Int x1080, Int top1080, Int height1080, Color color )
{
	const IRegion2D r = onScreen( MainMenuLayout::rect( x1080, top1080, x1080, top1080 + height1080 ) );
	Int w, h;
	words->getSize( &w, &h );
	words->draw( r.lo.x, ( r.lo.y + r.hi.y - h ) / 2, color, shadowColor() );
}

/// MainMenuParent's draw: everything that is not a button, behind the buttons
static void drawMenu( GameWindow *, WinInstanceData * )
{
	// a sheet over the rail hides it, head and all
	if( !menuSheet() )
	{
		const Rect rail1080 = railRect();
		const IRegion2D rail = onScreen( rail1080 );
		UIStyle::glass( rail, 168 );
		dimNear( rail );
		UIStyle::frameTouch( rail, 0 );		// wholly inside the rail: nothing of it in the inset

		const Int contentLeft = rail1080.left + dpUnits( TouchMenu::PAD ), contentRight = rail1080.right - dpUnits( TouchMenu::PAD );
		const Int wordmarkTop = rail1080.top + dpUnits( TouchMenu::WORDMARK_TOP );

		// the game's name: the family line (the version is LabelVersion at its right), the wordmark
		drawWords( menuText( textFamily, UnicodeString( u"COMMAND & CONQUER GENERALS" ), railFont( UIStyle::MENU_TEXT_LABEL, TRUE ) ),
			contentLeft, rail1080.top + dpUnits( TouchMenu::FAMILY_TOP ), dpUnits( TouchMenu::FAMILY ), UIStyle::MUTED );
		GameFont *wordmarkFont = railFont( 50, TRUE );
		menuText( textWordmark[ 0 ], UnicodeString( u"Zero Hour" ), wordmarkFont );
		menuText( textWordmark[ 1 ], UnicodeString( u" Reforged" ), wordmarkFont );
		Int first, second, height;
		textWordmark[ 0 ]->getSize( &first, &height );
		textWordmark[ 1 ]->getSize( &second, &height );
		const IRegion2D mark = onScreen( MainMenuLayout::rect( contentLeft - 2, wordmarkTop, contentRight, wordmarkTop + dpUnits( TouchMenu::WORDMARK ) ) );
		UIStyle::wordmark( textWordmark, mark.lo.x + first + second, ( mark.lo.y + mark.hi.y - height ) / 2 );
		rule( contentLeft, contentRight, rail1080.top + dpUnits( TouchMenu::HEADER_RULE ), UIStyle::FRAME );
		return;
	}

	// the sheet over the shell map: BACK drawn as its leaving window is pressed (that window draws
	// nothing of its own), the title layOutMenu fitted
	GameWindow *list[ 8 ];
	const Int count = railButtons( list );
	GameWindow *leave = list[ count - 1 ];
	const Bool pressed = leave && BitTest( leave->winGetInstanceData()->getState(), WIN_STATE_SELECTED );
	TouchBox::drawSheet( openSheet(), textCaption, pressed ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, FALSE );
	if( railPanel != PANEL_CAMPAIGN )
		return;
	const CampaignPanel p = campaignPanel();
	const Int labelHeight = dpUnits( TouchMenu::LABEL );
	if( p.missionLabel >= 0 )
		drawWords( menuText( textMissionLabel, UIStyle::capitals( TheGameText->fetch( "GUI:MainMenuMission" ) ),
			railFont( UIStyle::MENU_TEXT_LABEL, TRUE ) ), p.panel.left, p.missionLabel, labelHeight, UIStyle::MUTED );
	if( p.difficultyLabel >= 0 )
		drawWords( menuText( textDifficultyLabel, UIStyle::capitals( TheGameText->fetch( "GUI:MainMenuDifficulty" ) ),
			railFont( UIStyle::MENU_TEXT_LABEL, TRUE ) ), p.panel.left, p.difficultyLabel, labelHeight, UIStyle::MUTED );
}

/** A rail button, menu_button in the design: black over the glass and a FRAME edge; the open one green
	* with a green bar; a pressed one a white lift and a white bar.  No hover and no lit key for Enter: a
	* finger has neither.  Its word left aligned in bold capitals, a chevron on every one but EXIT, since
	* each opens a screen or a sheet. */
static void drawRailButton( GameWindow *window, WinInstanceData *instData )
{
	// the sheet draws BACK in its bar (drawMenu); its leaving window only takes the press
	if( menuSheet() && ( window == buttonSingleBack || window == buttonLoadReplayBack ) )
		return;
	const IRegion2D r = windowRegion( window );
	const Bool enabled = BitTest( window->winGetStatus(), WIN_STATUS_ENABLED ) && !multiplayerLocked( window );
	const Bool pressed = BitTest( instData->getState(), WIN_STATE_SELECTED );
	const Bool open = window == railOpen();
	const Int h = r.hi.y - r.lo.y;
	const Int bar = max( 2, len( 3.0f ) );
	fillRegion( r, GameMakeColor( 0, 0, 0, 150 ) );
	Color ink = UIStyle::INK;
	if( !enabled )
	{
		outlineRegion( r, UIStyle::FRAME );
		ink = UIStyle::MUTED;
	}
	else if( open )
	{
		fillRegion( r, UIStyle::withAlpha( UIStyle::ACTIVE, 14 ) );
		outlineRegion( r, GameMakeColor( 90, 120, 40, 255 ) );
		UIStyle::litLine( r.lo.x, r.lo.y, bar, h, UIStyle::ACTIVE );
		ink = UIStyle::ACTIVE;
	}
	else if( pressed )
	{
		fillRegion( r, GameMakeColor( 255, 255, 255, 28 ) );
		outlineRegion( r, UIStyle::EDGE );
		UIStyle::litLine( r.lo.x, r.lo.y, bar, h, UIStyle::INK );
	}
	else
		outlineRegion( r, UIStyle::FRAME );

	// a sheet's tiles carry word and chevron at the title size: they share the sheet's height and a
	// rail word would sit lost in one
	const Bool tile = menuSheet();
	const Bool railExit = window == buttonExit;
	// the chevron's size and point: the rail's tip as far in from the right as the word stands from the left
	const Int c = TouchUI_dp( tile ? 14.0f : 10.0f );
	const Int x = tile ? r.hi.x - TouchUI_dp( 28.0f ) : r.hi.x - len( 28.0f ) - c * 2 / 5;
	DisplayString *words = instData->getTextDisplayString();
	if( words )
	{
		// the word fitted to the room before its chevron, a chevron's height clear of it (EXIT has none,
		// but its word still has to stay inside the key): the tile at the title size, else the rail's; the
		// rail's a step down to the body size; and the step shortened (a language's long word) rather than
		// run under the chevron
		const Int left = r.lo.x + ( tile ? TouchUI_dp( 24.0f ) : len( 28.0f ) );
		const Int room = railExit ? r.hi.x - ( left - r.lo.x ) - left : x - c * 3 / 5 - c - left;
		const UnicodeString text = words->getText();
		GameFont *first = tile ? TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ) : railFont( 22, TRUE );
		GameFont *second = railFont( tile ? 22 : 16, TRUE );
		GameFont *font = UIStyle::fitText( text, first, room ).compare( text ) == 0 ? first : second;
		const UnicodeString fitted = UIStyle::fitText( text, font, room );
		DisplayString *drawn = fitted.compare( text ) == 0 ? words : menuText( textRailFit[ menuButton( window ) - MENU_BUTTONS ], fitted, font );
		if( words->getFont() != font )
			words->setFont( font );
		Int tw, th;
		drawn->getSize( &tw, &th );
		drawn->draw( left, ( r.lo.y + r.hi.y - th ) / 2, ink, shadowColor() );
	}
	if( !railExit )
	{
		const Int cy = ( r.lo.y + r.hi.y ) / 2;
		const Color color = open ? UIStyle::ACTIVE : UIStyle::MUTED;
		const Real width = (Real)max( 1, TouchUI_dp( 2.0f ) );
		TheDisplay->drawLine( x - c * 3 / 5, cy - c, x + c * 2 / 5, cy, width, color );
		TheDisplay->drawLine( x + c * 2 / 5, cy, x - c * 3 / 5, cy + c, width, color );
	}
}

/// the campaign panel's tabs: Generals, Zero Hour
static void drawCampaignTab( GameWindow *window, WinInstanceData *instData )
{
	const Bool open = ( window == buttonCampaignGenerals ) == generalsOpen;
	UIStyle::menuTab( windowRegion( window ), instData->getTextDisplayString(), open, FALSE );
}

/// a mission tile: its number, the picked one green with a lit foot
static void drawMissionTile( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = windowRegion( window );
	Bool picked = FALSE;
	for( Int m = 0; m < MISSION_BUTTONS; ++m )
		if( buttonMission[ m ] == window )
			picked = m == missionPicked;
	fillRegion( r, GameMakeColor( 0, 0, 0, 150 ) );
	if( picked )
	{
		fillRegion( r, UIStyle::withAlpha( UIStyle::ACTIVE, 14 ) );
		outlineRegion( r, GameMakeColor( 90, 120, 40, 255 ) );
		const Int bar = max( 2, len( 3.0f ) );
		UIStyle::litLine( r.lo.x, r.hi.y - bar, r.hi.x - r.lo.x, bar, UIStyle::ACTIVE );
	}
	else
		outlineRegion( r, UIStyle::FRAME );
	DisplayString *words = instData->getTextDisplayString();
	if( words )
	{
		GameFont *font = railFont( UIStyle::MENU_TEXT_TITLE, FALSE );
		if( words->getFont() != font )
			words->setFont( font );
		Int tw, th;
		words->getSize( &tw, &th );
		words->draw( ( r.lo.x + r.hi.x - tw ) / 2, ( r.lo.y + r.hi.y - th ) / 2, picked ? UIStyle::ACTIVE : UIStyle::INK, shadowColor() );
	}
}

/** The mode's picture from flat shapes, the mode picker's (GUIUtil.cpp drawModeEmblem): a lane
	* between two forts on an island, a walled basin in red fog.  ponytail: a copy of the picker's two
	* pictures; one function once package 3a's mode box lands its own in the menu language. */
static void drawModePicture( Int mode, const IRegion2D &b )
{
	const Int bw = b.hi.x - b.lo.x, bh = b.hi.y - b.lo.y;
	const Color blue = GameMakeColor( 70, 120, 220, 255 ), red = GameMakeColor( 210, 60, 50, 255 );
	const Int u = max( 1, min( bw, bh ) / 12 );
	const Int cx = b.lo.x + bw / 2, cy = b.lo.y + bh / 2;
	if( mode == HOST_MODE_DIRECT_STRIKE )
	{
		TheDisplay->drawFillRect( b.lo.x, b.lo.y, bw, bh, GameMakeColor( 18, 38, 64, 255 ) );
		TheDisplay->drawFillRect( b.lo.x + u, cy - 2 * u, bw - 2 * u, 4 * u, GameMakeColor( 92, 104, 70, 255 ) );
		TheDisplay->drawFillRect( b.lo.x + 2 * u, cy - 2 * u, 3 * u, 4 * u, blue );
		TheDisplay->drawFillRect( b.hi.x - 5 * u, cy - 2 * u, 3 * u, 4 * u, red );
		for( Int i = 0; i < 3; ++i )
		{
			TheDisplay->drawFillRect( cx - ( 4 - i ) * u * 3 / 2, cy - u / 2, u, u, blue );
			TheDisplay->drawFillRect( cx + ( 2 + i ) * u * 3 / 2 - u, cy - u / 2, u, u, red );
		}
	}
	else if( mode == HOST_MODE_AOD )
	{
		// a switchback trench across the high ground, guns on its rims and a wave in it
		TheDisplay->drawFillRect( b.lo.x, b.lo.y, bw, bh, GameMakeColor( 78, 84, 60, 255 ) );
		const Color trench = GameMakeColor( 36, 32, 26, 255 );
		const Int lane = max( 2, u * 3 / 2 ), step = ( bh - 5 * u ) / 3;
		for( Int i = 0; i < 4; ++i )
		{
			const Int y = b.lo.y + 2 * u + i * step;
			TheDisplay->drawFillRect( b.lo.x + ( i == 0 ? 0 : 2 * u ), y, bw - ( i == 0 || i == 3 ? 2 * u : 4 * u ), lane, trench );
			if( i < 3 )
				TheDisplay->drawFillRect( i % 2 == 0 ? b.hi.x - 2 * u - lane : b.lo.x + 2 * u, y, lane, step + lane, trench );
		}
		const Int s = max( 2, u );
		for( Int i = 0; i < 3; ++i )
		{
			TheDisplay->drawFillRect( b.lo.x + 4 * u + i * ( bw - 8 * u ) / 2, b.lo.y + 2 * u + step / 2 + lane / 2 - s / 2, s, s, blue );
			TheDisplay->drawFillRect( b.lo.x + 5 * u + i * 2 * s, b.lo.y + 2 * u + step + lane / 2 - s / 2, s, s, red );
		}
	}
	else if( mode == HOST_MODE_KOTH )
	{
		// the hill in the middle, its top lighter, the building on it, a start each side
		TheDisplay->drawFillRect( b.lo.x, b.lo.y, bw, bh, GameMakeColor( 60, 72, 48, 255 ) );
		const Int r = min( bw, bh ) / 3, s = max( 2, u );
		TheDisplay->drawFillRect( cx - r, cy - r, 2 * r, 2 * r, GameMakeColor( 104, 96, 70, 255 ) );
		TheDisplay->drawFillRect( cx - r / 2, cy - r / 2, r, r, GameMakeColor( 150, 138, 100, 255 ) );
		TheDisplay->drawFillRect( cx - s, cy - s, 2 * s, 2 * s, GameMakeColor( 230, 190, 60, 255 ) );
		TheDisplay->drawFillRect( b.lo.x + u, cy - s / 2, s, s, blue );
		TheDisplay->drawFillRect( b.hi.x - u - s, cy - s / 2, s, s, red );
	}
	else if( mode == HOST_MODE_DEATHMATCH )
	{
		// a crosshair on dark steel, the picker card's crimson
		TheDisplay->drawFillRect( b.lo.x, b.lo.y, bw, bh, GameMakeColor( 34, 36, 40, 255 ) );
		const Color crimson = GameMakeColor( 200, 40, 36, 255 );
		const Int r = min( bw, bh ) / 3, line = max( 2, u / 2 ), s = max( 2, u );
		TheDisplay->drawOpenRect( cx - r, cy - r, 2 * r, 2 * r, (Real)line, crimson );
		TheDisplay->drawFillRect( cx - line / 2, cy - r - 2 * u, line, r + u, crimson );
		TheDisplay->drawFillRect( cx - line / 2, cy + u, line, r + u, crimson );
		TheDisplay->drawFillRect( cx - r - 2 * u, cy - line / 2, r + u, line, crimson );
		TheDisplay->drawFillRect( cx + u, cy - line / 2, r + u, line, crimson );
		TheDisplay->drawFillRect( cx - s / 2, cy - s / 2, s, s, GameMakeColor( 240, 220, 200, 255 ) );
	}
	else
	{
		TheDisplay->drawFillRect( b.lo.x, b.lo.y, bw, bh, GameMakeColor( 96, 20, 18, 255 ) );
		const Int r = min( bw, bh ) / 3;
		TheDisplay->drawFillRect( cx - r, cy - r, 2 * r, 2 * r, GameMakeColor( 58, 54, 48, 255 ) );
		TheDisplay->drawOpenRect( cx - r, cy - r, 2 * r, 2 * r, (Real)max( 2, u / 2 ), GameMakeColor( 200, 200, 200, 255 ) );
		const Int s = max( 2, u );
		TheDisplay->drawFillRect( cx - u - s / 2, cy - u - s / 2, s, s, blue );
		TheDisplay->drawFillRect( cx + u - s / 2, cy - u - s / 2, s, s, red );
		TheDisplay->drawFillRect( cx - u - s / 2, cy + u - s / 2, s, s, GameMakeColor( 80, 170, 80, 255 ) );
		TheDisplay->drawFillRect( cx + u - s / 2, cy + u - s / 2, s, s, GameMakeColor( 230, 140, 40, 255 ) );
		for( Int i = 0; i < 6; ++i )
		{
			const Int ex = b.lo.x + u + ( i % 3 ) * ( bw - 3 * u ) / 2, ey = i < 3 ? b.lo.y + u : b.hi.y - 2 * u;
			TheDisplay->drawFillRect( ex, ey, s, s, GameMakeColor( 230, 120, 100, 255 ) );
		}
	}
}

/// the mode's painting, the picker's (ReforgedModeArt.ini); the flat picture when it is missing
static void drawModePainting( Int card, Int mode, const IRegion2D &picture )
{
	static const char *const paintings[ MainMenuLayout::MODE_CARDS ] = { "ReforgedModeDirectStrike", "ReforgedModeApocalypse", "ReforgedModeAod", "ReforgedModeKoth", "ReforgedModeDeathmatch" };
	const Bool allowArt = TheGlobalData == NULL || !TheGlobalData->m_disableAIContent;
	if( const Image *painting = allowArt && TheMappedImageCollection ? TheMappedImageCollection->findImageByName( paintings[ card ] ) : NULL )
		UIStyle::coverImage( painting, picture.lo.x, picture.lo.y, picture.hi.x - picture.lo.x, picture.hi.y - picture.lo.y );
	else
		drawModePicture( mode, picture );
}

static Int measureCardWords( const UnicodeString &text, void *font )
{
	return UIStyle::trackedWidth( text, (GameFont *)font, 0.0f );
}

/// a Mods card, a row: the painting across two fifths of it (never narrower than a 212 by 174 shape),
/// beside it the name with its tag at the title size, then the fact in at most two lines, all fitted,
/// so the row's width carries picture and words
static void drawModeRow( Int card, Int mode, const IRegion2D &r, const char *const keys[ 3 ] )
{
	const Int inset = TouchUI_dp( 4.0f ), pad = TouchUI_dp( 24.0f ), step = TouchUI_dp( 6.0f );
	IRegion2D picture;
	picture.lo.x = r.lo.x + inset;
	picture.lo.y = r.lo.y + inset;
	picture.hi.y = r.hi.y - inset;
	picture.hi.x = picture.lo.x + max( ( picture.hi.y - picture.lo.y ) * 212 / 174, ( r.hi.x - r.lo.x ) * 2 / 5 );
	drawModePainting( card, mode, picture );
	// the card opens its room, so it leads on with the sheet tiles' chevron (drawRailButton's), and
	// the words end a chevron's height clear of it
	const Int c = TouchUI_dp( 14.0f ), cx = r.hi.x - TouchUI_dp( 28.0f ), cy = ( r.lo.y + r.hi.y ) / 2;
	const Real stroke = (Real)max( 1, TouchUI_dp( 2.0f ) );
	TheDisplay->drawLine( cx - c * 3 / 5, cy - c, cx + c * 2 / 5, cy, stroke, UIStyle::MUTED );
	TheDisplay->drawLine( cx + c * 2 / 5, cy, cx - c * 3 / 5, cy + c, stroke, UIStyle::MUTED );
	const Int left = picture.hi.x + pad, widest = cx - c * 3 / 5 - c - left;

	Bool tagged = FALSE;
	const UnicodeString tag = TheGameText->fetch( keys[ 1 ], &tagged );
	DisplayString *version = menuText( textCard[ card ][ CARD_TEXT_VERSION ], tagged ? tag : UnicodeString::TheEmptyString, TouchUI_font( TOUCH_TEXT_BODY_DP, FALSE ) );
	Int vw = 0, vh = 0;
	if( version->getTextLength() )
		version->getSize( &vw, &vh );
	const Int gap = vw ? TouchUI_dp( 8.0f ) : 0;
	// the name a size down when it and the tag do not fit, then shortened
	const UnicodeString full = UIStyle::capitals( TheGameText->fetch( keys[ 0 ] ) );
	GameFont *nameFont = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
	if( UIStyle::trackedWidth( full, nameFont, 0.0f ) + gap + vw > widest )
		nameFont = railFont( UIStyle::MENU_TEXT_KEY, TRUE );
	DisplayString *name = menuText( textCard[ card ][ CARD_TEXT_NAME ], UIStyle::fitText( full, nameFont, widest - gap - vw ), nameFont );
	Int nw, nh;
	name->getSize( &nw, &nh );

	// the fact broken to the row, the rest of it shortened onto the second line
	GameFont *factFont = TouchUI_font( 18.0f, FALSE );
	std::vector< UnicodeString > lines;
	UIStyle::wrapLines( TheGameText->fetch( keys[ 2 ] ), widest, measureCardWords, factFont, lines );
	UnicodeString rest;
	for( size_t each = 1; each < lines.size(); ++each )
	{
		if( each > 1 )
			rest.concat( u' ' );
		rest.concat( lines[ each ] );
	}
	DisplayString *fact = menuText( textCard[ card ][ CARD_TEXT_FACT ],
		lines.empty() ? UnicodeString::TheEmptyString : UIStyle::fitText( lines[ 0 ], factFont, widest ), factFont );
	DisplayString *more = menuText( textCard[ card ][ CARD_TEXT_FACT_MORE ], UIStyle::fitText( rest, factFont, widest ), factFont );
	Int fw = 0, fh = 0;
	const Int factLines = fact->getTextLength() ? ( more->getTextLength() ? 2 : 1 ) : 0;
	if( factLines )
		fact->getSize( &fw, &fh );

	Int y = ( r.lo.y + r.hi.y - nh - ( factLines ? step + factLines * fh : 0 ) ) / 2;
	name->draw( left, y, UIStyle::INK, shadowColor() );
	if( vw )
		version->draw( left + nw + gap, y + nh - vh, UIStyle::MUTED, shadowColor() );
	y += nh + step;
	if( factLines )
		fact->draw( left, y, UIStyle::MUTED, shadowColor() );
	if( factLines == 2 )
		more->draw( left, y + fh, UIStyle::MUTED, shadowColor() );
}

/// a mode card's words: the name, its version tag, the fact line
static const char *const MODE_KEYS[ MainMenuLayout::MODE_CARDS ][ 3 ] = {
	{ "GUI:GameModeDirectStrike", "GUI:DirectStrikeVersion", "GUI:GameModeDirectStrikeFact" },
	{ "GUI:GameModeApocalypse", "GUI:ApocalypseVersion", "GUI:GameModeApocalypseFact" },
	{ "GUI:GameModeAod", "GUI:AodVersion", "GUI:GameModeAodFact" },
	{ "GUI:GameModeKoth", "GUI:KothVersion", "GUI:GameModeKothFact" },
	{ "GUI:GameModeDeathmatch", "GUI:DeathmatchVersion", "GUI:GameModeDeathmatchFact" } };
static const Int MODE_HOSTS[ MainMenuLayout::MODE_CARDS ] = { HOST_MODE_DIRECT_STRIKE, HOST_MODE_APOCALYPSE,
	HOST_MODE_AOD, HOST_MODE_KOTH, HOST_MODE_DEATHMATCH };

static GameWindow *modeCardWindow( Int card )
{
	GameWindow *const cards[ MainMenuLayout::MODE_CARDS ] = { buttonModeDirectStrike, buttonModeApocalypse,
		buttonModeAod, buttonModeKoth, buttonModeDeathmatch };
	return cards[ card ];
}

static void drawModeCard( GameWindow *window, WinInstanceData *instData )
{
	Int card = 0;
	while( card < MainMenuLayout::MODE_CARDS - 1 && modeCardWindow( card ) != window )
		++card;
	const IRegion2D r = windowRegion( window );
	fillRegion( r, GameMakeColor( 0, 0, 0, 150 ) );
	if( BitTest( instData->getState(), WIN_STATE_SELECTED ) )
	{
		fillRegion( r, GameMakeColor( 255, 255, 255, 28 ) );
		outlineRegion( r, UIStyle::EDGE_LIT );
	}
	else
		outlineRegion( r, UIStyle::EDGE );
	drawModeRow( card, MODE_HOSTS[ card ], r, MODE_KEYS[ card ] );
}

/// the version at the rail's top right, a 14 px MUTED word
static void drawVersion( GameWindow *window, WinInstanceData *instData )
{
	DisplayString *words = instData->getTextDisplayString();
	if( words == NULL || words->getTextLength() == 0 )
		return;
	GameFont *font = railFont( UIStyle::MENU_TEXT_LABEL, FALSE );
	if( words->getFont() != font )
		words->setFont( font );
	const IRegion2D r = windowRegion( window );
	Int tw, th;
	words->getSize( &tw, &th );
	words->draw( r.hi.x - tw, ( r.lo.y + r.hi.y - th ) / 2, UIStyle::MUTED, shadowColor() );
}

/// each window's look, its words in capitals, and no gadget tooltip
static void dressMenu( void )
{
	parentMainMenu->winSetDrawFunc( drawMenu );
	if( multiplayerLocked( buttonMultiPlayer ) )
		DEBUG_LOG(( "NOMULTIPLAYER: main menu Multiplayer greyed, Enter lights Single Player\n" ));
	for( Int f = 0; f < FRAME_COUNT; ++f )
		for( Int i = 0; i < 2; ++i )
			if( frames[ f ][ i ] )
				frames[ f ][ i ]->winSetDrawFunc( drawNothing );
	for( Int i = 0; i < (Int)ARRAY_SIZE( MENU_BUTTONS ); ++i )
	{
		GameWindow *button = *MENU_BUTTONS[ i ].window;
		if( button == NULL )
			continue;
		button->winSetTooltip( UnicodeString::TheEmptyString );
		if( MENU_BUTTONS[ i ].onRail )
		{
			button->winSetDrawFunc( drawRailButton );
			GadgetButtonSetText( button, UIStyle::capitals( button->winGetText() ) );
		}
	}
	// the leaving keys stand at the screen's top left, out of their frames: a window is hit only inside
	// its parent, so each moves onto the menu's parent (layOutMenu shows the list's own)
	GameWindow *leaving[] = { buttonExit, buttonSingleBack, buttonLoadReplayBack };
	for( Int i = 0; i < (Int)ARRAY_SIZE( leaving ); ++i )
		if( leaving[ i ] && leaving[ i ]->winGetParent() != parentMainMenu )
			leaving[ i ]->winSetParent( parentMainMenu );
	// a side and a mission tile stay pushed while picked (showPicked); they answer on the press
	GameWindow *picks[] = { buttonUSA, buttonGLA, buttonChina, buttonChallenge, buttonMods };
	for( Int i = 0; i < (Int)ARRAY_SIZE( picks ); ++i )
		GadgetButtonEnableCheckLike( picks[ i ], TRUE, FALSE );
	buttonCampaignGenerals->winSetDrawFunc( drawCampaignTab );
	buttonCampaignZH->winSetDrawFunc( drawCampaignTab );
	// the tabs' words in the font menuTab draws them in, so the window measures what is drawn
	buttonCampaignGenerals->winSetFont( UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL + 2, TRUE ) );
	buttonCampaignZH->winSetFont( UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL + 2, TRUE ) );
	GadgetButtonSetText( buttonCampaignGenerals, UIStyle::capitals( TheGameText->fetch( "GUI:CampaignGenerals" ) ) );
	GadgetButtonSetText( buttonCampaignZH, UIStyle::capitals( TheGameText->fetch( "GUI:CampaignZeroHour" ) ) );
	for( Int m = 0; m < MISSION_BUTTONS; ++m )
	{
		UnicodeString number;
		number.format( u"%d", m + 1 );
		GadgetButtonSetText( buttonMission[ m ], number );
		buttonMission[ m ]->winSetDrawFunc( drawMissionTile );
		buttonMission[ m ]->winEnable( TRUE );
		GadgetButtonEnableCheckLike( buttonMission[ m ], TRUE, FALSE );
	}
	UIStyle::setMenuKey( buttonEasy, FALSE );
	UIStyle::setMenuKey( buttonMedium, TRUE );
	UIStyle::setMenuKey( buttonHard, FALSE );
	buttonModeDirectStrike->winSetDrawFunc( drawModeCard );
	buttonModeApocalypse->winSetDrawFunc( drawModeCard );
	if( buttonModeAod )
		buttonModeAod->winSetDrawFunc( drawModeCard );
	if( buttonModeKoth )
		buttonModeKoth->winSetDrawFunc( drawModeCard );
	if( buttonModeDeathmatch )
		buttonModeDeathmatch->winSetDrawFunc( drawModeCard );
	if( labelVersion )
	{
		labelVersion->winSetDrawFunc( drawVersion );
		UnicodeString version;
		if( TheVersion )
			version.translate( TheVersion->getReleaseVersion() );
		GadgetStaticTextSetText( labelVersion, version );
	}
}

static GameWindow *findWindow( const char *name )
{
	return TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( AsciiString( name ) ) );
}

/** Every window the rail needs.  A mod's own MainMenu.wnd is retail's, without the panels, the Mods
	* cards or the version label; the menu then keeps EA's look rather than face missing windows. */
static Bool findMenuWindows( void )
{
	buttonSinglePlayer = findWindow( "MainMenu.wnd:ButtonSinglePlayer" );
	buttonMultiPlayer = findWindow( "MainMenu.wnd:ButtonMultiplayer" );
	buttonOnline = findWindow( "MainMenu.wnd:ButtonOnline" );
	buttonLoadReplay = findWindow( "MainMenu.wnd:ButtonLoadReplay" );
	buttonOptions = findWindow( "MainMenu.wnd:ButtonOptions" );
	buttonCredits = findWindow( "MainMenu.wnd:ButtonCredits" );
	buttonExit = findWindow( "MainMenu.wnd:ButtonExit" );
	buttonUSA = findWindow( "MainMenu.wnd:ButtonUSA" );
	buttonGLA = findWindow( "MainMenu.wnd:ButtonGLA" );
	buttonChina = findWindow( "MainMenu.wnd:ButtonChina" );
	buttonChallenge = findWindow( "MainMenu.wnd:ButtonChallenge" );
	buttonSkirmish = findWindow( "MainMenu.wnd:ButtonSkirmish" );
	buttonMods = findWindow( "MainMenu.wnd:ButtonMods" );
	buttonSingleBack = findWindow( "MainMenu.wnd:ButtonSingleBack" );
	buttonLoad = findWindow( "MainMenu.wnd:ButtonLoadGame" );
	buttonReplay = findWindow( "MainMenu.wnd:ButtonReplay" );
	buttonLoadReplayBack = findWindow( "MainMenu.wnd:ButtonLoadReplayBack" );
	buttonCampaignGenerals = findWindow( "MainMenu.wnd:ButtonCampaignGenerals" );
	buttonCampaignZH = findWindow( "MainMenu.wnd:ButtonCampaignZH" );
	for( Int m = 0; m < MISSION_BUTTONS; ++m )
	{
		AsciiString name;
		name.format( "MainMenu.wnd:ButtonMission%d", m + 1 );
		buttonMission[ m ] = findWindow( name.str() );
	}
	buttonEasy = findWindow( "MainMenu.wnd:ButtonEasy" );
	buttonMedium = findWindow( "MainMenu.wnd:ButtonMedium" );
	buttonHard = findWindow( "MainMenu.wnd:ButtonHard" );
	buttonModeDirectStrike = findWindow( "MainMenu.wnd:ButtonModeDirectStrike" );
	buttonModeApocalypse = findWindow( "MainMenu.wnd:ButtonModeApocalypse" );
	buttonModeAod = findWindow( "MainMenu.wnd:ButtonModeAod" );
	buttonModeKoth = findWindow( "MainMenu.wnd:ButtonModeKoth" );
	buttonModeDeathmatch = findWindow( "MainMenu.wnd:ButtonModeDeathmatch" );
	labelVersion = findWindow( "MainMenu.wnd:LabelVersion" );
	buttonWorldBuilder = findWindow( "MainMenu.wnd:ButtonWorldBuilder" );
	getUpdate = findWindow( "MainMenu.wnd:ButtonGetUpdate" );
	for( Int f = 0; f < FRAME_COUNT; ++f )
		for( Int i = 0; i < 2; ++i )
			frames[ f ][ i ] = findWindow( FRAME_NAMES[ f ][ i ] );

	for( Int i = 0; i < (Int)ARRAY_SIZE( MENU_BUTTONS ); ++i )
		if( *MENU_BUTTONS[ i ].window == NULL && MENU_BUTTONS[ i ].window != &buttonOnline && MENU_BUTTONS[ i ].window != &buttonModeAod
			&& MENU_BUTTONS[ i ].window != &buttonModeKoth && MENU_BUTTONS[ i ].window != &buttonModeDeathmatch )
			return FALSE;
	for( Int f = 0; f < FRAME_COUNT; ++f )
		if( frames[ f ][ 0 ] == NULL || frames[ f ][ 1 ] == NULL )
			return FALSE;
	return TRUE;
}

static Bool menuComplete = FALSE;
static void removeLayoutPick( void );	// the phone's first-run question, by MainMenuUpdate

void MainMenuOpened( WindowLayout *layout, GameWindow *parent )
{
	TheWritableGlobalData->m_breakTheMovie = FALSE;

	TheShell->showShellMap(TRUE);
	TheMouse->setVisibility(TRUE);
	buttonPushed = FALSE;
	isShuttingDown = FALSE;
	startGame = FALSE;
	campaignSelected = FALSE;
	launchChallengeMenu = FALSE;

	layout->hide( FALSE );

	if (TheGameSpyPeerMessageQueue && !TheGameSpyPeerMessageQueue->isConnected())
	{
		DEBUG_LOG(("Tearing down GameSpy from MainMenuOpened()\n"));
		TearDownGameSpy();
	}
	if (TheMapCache)
		TheMapCache->updateCache();

	TheShell->loadScheme("MainMenu");
	raiseMessageBoxes = TRUE;

	if(FirstTimeRunningTheGame)
	{
		TheTransitionHandler->reverse("FadeWholeScreen");
		FirstTimeRunningTheGame = FALSE;
	}

	layout->bringForward();
	// set keyboard focus to main parent: Escape and Enter come here
	TheWindowManager->winSetFocus( parent );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the main menu */
//-------------------------------------------------------------------------------------------------
void MainMenuInit( WindowLayout *layout, void *userData )
{
	parentMainMenu = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( AsciiString( "MainMenu.wnd:MainMenuParent" ) ) );
	menuComplete = findMenuWindows();
	DEBUG_ASSERTCRASH( menuComplete, ("MainMenu.wnd is not the fork's: the rail's windows are missing\n") );

	// every entry, the first or back from a screen pushed over the menu, opens on the main list
	railList = RAIL_MAIN;
	railPanel = PANEL_NONE;
	if( menuComplete )
	{
		dressMenu();
		dressMenuFade();
		layOutMenu();
	}

#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
	WinInstanceData instData;
#ifdef TEST_COMPRESSION
	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Compress/Decompress Maps";
	instData.setTooltipText(UnicodeString(u"Only Used in Debug and Internal!"));
	buttonCompressTest = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED | WIN_STATUS_IMAGE,
																									 25, 175,
																									 400, 400,
																									 &instData, NULL, TRUE );
#endif // TEST_COMPRESSION

	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Load Map";

	instData.setTooltipText(UnicodeString(u"Only Used in Debug and Internal!"));
	buttonCampaign = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED,
																									 25, 54,
																									 180, 26,
																									 &instData, NULL, TRUE );
#endif

	MainMenuOpened( layout, parentMainMenu );

}  // end MainMenuInit

//-------------------------------------------------------------------------------------------------
/** Main menu shutdown method */
//-------------------------------------------------------------------------------------------------
void MainMenuShutdown( WindowLayout *layout, void *userData )
{
	if (!startGame)
		isShuttingDown = TRUE;

	CancelPatchCheckCallback();
	removeLayoutPick();

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;

	if( popImmediate )
	{
		shutdownComplete( layout );
		return;

	}  //end if

	if (!startGame)
		TheShell->reverseAnimatewindow();
}  // end MainMenuShutdown

extern Bool DontShowMainMenu;

////////////////////////////////////////////////////////////////////////////
//Added By Sadullah Nader
//Added as a fix to the resolution change
//Allows the user to confirm the change, goes back to the previous mode
//if the time to change expires.
////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
// Accept Resolution callback method
//-------------------------------------------------------------------------------------------------
void AcceptResolution()
{
	//Keep new settings and bail with setting the display changed flag
	//set to off
	oldDispSettings = newDispSettings;
	dispChanged = FALSE;
}

//-------------------------------------------------------------------------------------------------
// Decline Resolution callback method
//-------------------------------------------------------------------------------------------------
void DeclineResolution()
{
	//Revert back to old resolution and reset all necessary
	//parts of the shell

	if (TheDisplay->setDisplayMode(oldDispSettings.xRes, oldDispSettings.yRes,
										oldDispSettings.bitDepth, oldDispSettings.windowed))
	{
		dispChanged = FALSE;
		newDispSettings = oldDispSettings;

		TheWritableGlobalData->m_xResolution = newDispSettings.xRes;
		TheWritableGlobalData->m_yResolution = newDispSettings.yRes;

		TheHeaderTemplateManager->headerNotifyResolutionChange();
		TheMouse->mouseNotifyResolutionChange();

		AsciiString prefString;
		prefString.format("%d %d", newDispSettings.xRes, newDispSettings.yRes);

		OptionPreferences optionPref;
		optionPref["Resolution"] = prefString;
		optionPref.write();

		MainMenuRebuildShell();
	}
}

//-------------------------------------------------------------------------------------------------
// Accept/Decline Resolution dialog method: the message box in the menu language, as every other
//-------------------------------------------------------------------------------------------------
void DoResolutionDialog()
{
	UnicodeString resolutionNew;
	UnicodeString resTimerString = TheGameText->fetch("GUI:Resolution");
	resolutionNew.format(u": %dx%d\n", newDispSettings.xRes , newDispSettings.yRes);
	resTimerString.concat(resolutionNew);

	resAcceptMenu = MessageBoxOkCancel( TheGameText->fetch("GUI:Resolution"), resTimerString, AcceptResolution, DeclineResolution );
}

//-------------------------------------------------------------------------------------------------
// The phone's first-run question (kanban #1147): PC or Android controls in a match.  A sheet over the
// main menu with two cards, each a drawn picture and its name; a tap picks, saves TouchLayout to
// Options.ini and closes.  Asked once a run, only while Options.ini has no TouchLayout line and the
// command line named no layout.  Escape closes it unsaved, Android in force, and it asks again next run.
//-------------------------------------------------------------------------------------------------
static const char *const LAYOUT_PICK_WINDOW_NAME = "MainMenu.wnd:TouchLayoutPick";
static const char *const LAYOUT_PICK_KEY = "TouchLayout";
static const Int LAYOUT_PICK_NONE = -1;
static const Int LAYOUT_PICK_RING_SEGMENTS = 32;
static const Real LAYOUT_PICK_LABEL_DP = 72.0f;			///< the card's name band
static const Real LAYOUT_PICK_MARGIN_DP = 28.0f;		///< round the picture in its card
static const Real LAYOUT_PICK_SCREEN_ASPECT = 2400.0f / 1080.0f;	///< the phone screen on a card, the shape of the shots in its picture

static GameWindow *s_layoutPick = NULL;
static Bool s_layoutPickAsked = FALSE;		///< this run looked at Options.ini once
static Bool s_layoutPickSinking = FALSE;	///< closed: it draws nothing and goes the next frame
static UnsignedInt s_layoutPickSinkFrame = 0;
static Int s_layoutPickPressed = LAYOUT_PICK_NONE;
static DisplayString *s_layoutPickWords[ TOUCH_LAYOUT_COUNT + 1 ] = { NULL };	///< the cards' names, then the title

/// the card of that layout: PC left, Android right, each half the sheet's body
static IRegion2D layoutPickCard( Int layout )
{
	const TouchBox::Sheet s = TouchBox::sheet( FALSE );
	const Int half = ( s.body.hi.x - s.body.lo.x - s.gap ) / 2;
	const Int left = layout == TOUCH_LAYOUT_PC ? s.body.lo.x : s.body.lo.x + half + s.gap;
	return MenuBox::region( left, s.body.lo.y, left + half, s.body.hi.y );
}

static Int layoutPickAt( Int x, Int y )
{
	for( Int layout = 0; layout < TOUCH_LAYOUT_COUNT; ++layout )
		if( TouchBox::holds( layoutPickCard( layout ), x, y ) )
			return layout;
	return LAYOUT_PICK_NONE;
}

static DisplayString *layoutPickWords( Int slot, const char *label )
{
	if( s_layoutPickWords[ slot ] == NULL )
		s_layoutPickWords[ slot ] = TheDisplayStringManager->newDisplayString();
	const UnicodeString text = UIStyle::capitals( TheGameText->fetch( label ) );
	if( s_layoutPickWords[ slot ]->getText().compare( text ) != 0 )
		s_layoutPickWords[ slot ]->setText( text );
	return s_layoutPickWords[ slot ];
}

static void drawLayoutRing( Int cx, Int cy, Int radius, Real width, Color colour )
{
	Int fromX = cx + radius, fromY = cy;
	for( Int i = 1; i <= LAYOUT_PICK_RING_SEGMENTS; ++i )
	{
		const Real angle = TWO_PI * i / LAYOUT_PICK_RING_SEGMENTS;
		const Int toX = cx + REAL_TO_INT( radius * cosf( angle ) );
		const Int toY = cy + REAL_TO_INT( radius * sinf( angle ) );
		TheDisplay->drawLine( fromX, fromY, toX, toY, width, colour );
		fromX = toX;
		fromY = toY;
	}
}

/// the desktop's bar along the foot of the phone, its minimap and buttons, and a tap on the field
static void drawLayoutPicturePc( const IRegion2D &screen, Real width, Color ink )
{
	const Int w = screen.hi.x - screen.lo.x, h = screen.hi.y - screen.lo.y;
	const Int barTop = screen.hi.y - h * 30 / 100;
	const Int inset = max( 2, h / 24 );
	MenuBox::fill( MenuBox::region( screen.lo.x, barTop, screen.hi.x, screen.hi.y ), UIStyle::withAlpha( UIStyle::FRAME, 110 ) );
	TheDisplay->drawLine( screen.lo.x, barTop, screen.hi.x, barTop, width, ink );
	const Int mapSide = screen.hi.y - barTop - 2 * inset;
	MenuBox::outline( MenuBox::region( screen.lo.x + inset, barTop + inset, screen.lo.x + inset + mapSide, screen.hi.y - inset ), ink );
	const Int buttonColumns = 5, buttonRows = 2;
	const Int cell = ( screen.hi.y - barTop - 3 * inset ) / buttonRows;
	const Int gridLeft = screen.lo.x + w / 2 - ( buttonColumns * ( cell + inset ) ) / 2;
	for( Int row = 0; row < buttonRows; ++row )
		for( Int column = 0; column < buttonColumns; ++column )
		{
			const Int x = gridLeft + column * ( cell + inset ), y = barTop + inset + row * ( cell + inset );
			MenuBox::fill( MenuBox::region( x, y, x + cell, y + cell ), UIStyle::withAlpha( ink, 90 ) );
		}
	// a finger's tap on the battlefield's middle: a dot and two rings, no pointer
	const Int tapX = screen.lo.x + w / 2, tapY = screen.lo.y + ( barTop - screen.lo.y ) / 2;
	const Int tapRadius = h * 9 / 100;
	MenuBox::fill( MenuBox::region( tapX - tapRadius / 2, tapY - tapRadius / 2, tapX + tapRadius / 2, tapY + tapRadius / 2 ), ink );
	drawLayoutRing( tapX, tapY, tapRadius, width, ink );
	drawLayoutRing( tapX, tapY, tapRadius * 2, width, UIStyle::withAlpha( ink, 120 ) );
}

/// the twin thumbs: the camera stick bottom left, the crosshair in the middle, the key arc bottom right
static void drawLayoutPictureAndroid( const IRegion2D &screen, Real width, Color ink )
{
	const Int w = screen.hi.x - screen.lo.x, h = screen.hi.y - screen.lo.y;
	const Int stickX = screen.lo.x + w * 15 / 100, stickY = screen.hi.y - h * 30 / 100;
	drawLayoutRing( stickX, stickY, h * 18 / 100, width, ink );
	MenuBox::lamp( stickX, stickY, h * 6 / 100, ink );
	const Int crossX = screen.lo.x + w / 2, crossY = screen.lo.y + h / 2, crossRadius = h * 9 / 100;
	drawLayoutRing( crossX, crossY, crossRadius, width, ink );
	TheDisplay->drawLine( crossX - 2 * crossRadius, crossY, crossX + 2 * crossRadius, crossY, width, ink );
	TheDisplay->drawLine( crossX, crossY - 2 * crossRadius, crossX, crossY + 2 * crossRadius, width, ink );
	const Int keyX = screen.hi.x - w * 13 / 100, keyY = screen.hi.y - h * 26 / 100, keyRadius = h * 13 / 100;
	MenuBox::lamp( keyX, keyY, keyRadius * 7 / 10, UIStyle::withAlpha( ink, 90 ) );
	drawLayoutRing( keyX, keyY, keyRadius, width, ink );
	const Real arcDegrees[] = { 100.0f, 135.0f, 170.0f };
	const Int arcDistance = h * 36 / 100;
	for( Int i = 0; i < ARRAY_SIZE( arcDegrees ); ++i )
	{
		const Real angle = arcDegrees[ i ] * PI / 180.0f;
		drawLayoutRing( keyX + REAL_TO_INT( arcDistance * cosf( angle ) ), keyY - REAL_TO_INT( arcDistance * sinf( angle ) ),
			h * 7 / 100, width, ink );
	}
}

static void removeLayoutPick( void )
{
	if( s_layoutPick == NULL )
		return;
	// hiding the modal window pops it off the modal stack itself
	s_layoutPick->winHide( TRUE );
	TheWindowManager->winDestroy( s_layoutPick );
	s_layoutPick = NULL;
	s_layoutPickSinking = FALSE;
}

/// closed now, gone the next frame, so the menu under it sees nothing of the tap that closed it
static void closeLayoutPick( void )
{
	s_layoutPickSinking = TRUE;
	s_layoutPickSinkFrame = TheGameClient ? TheGameClient->getFrame() : 0;
	s_layoutPickPressed = LAYOUT_PICK_NONE;
}

static void pickTouchLayout( Int layout )
{
	findOptionDef( LAYOUT_PICK_KEY )->set( layout );
	// PC takes the desktop's Classic bar, Android the phone's held rows
	forcePhoneOptions();
	OptionPreferences pref;
	AsciiString value;
	value.format( "%d", layout );
	pref[ LAYOUT_PICK_KEY ] = value;
	pref.write();
	DEBUG_LOG( ( "TOUCH LAYOUT: first-run pick %d saved\n", layout ) );
	closeLayoutPick();
}

static void drawLayoutPick( GameWindow *window, WinInstanceData *instData )
{
	if( s_layoutPickSinking )
	{
		if( TheGameClient == NULL || TheGameClient->getFrame() != s_layoutPickSinkFrame )
			removeLayoutPick();
		return;
	}
	const TouchBox::Sheet s = TouchBox::sheet( FALSE );
	TouchBox::drawSheetNoBack( s, layoutPickWords( TOUCH_LAYOUT_COUNT, "GUI:TouchLayoutPick" ), FALSE );
	const Real width = (Real)max( 2, TouchBox::dp( 2.0f ) );
	const Int labelBand = TouchBox::dp( LAYOUT_PICK_LABEL_DP );
	const Int margin = TouchBox::dp( LAYOUT_PICK_MARGIN_DP );
	for( Int layout = 0; layout < TOUCH_LAYOUT_COUNT; ++layout )
	{
		const IRegion2D card = layoutPickCard( layout );
		const Bool pressed = s_layoutPickPressed == layout;
		MenuBox::fill( card, UIStyle::withAlpha( UIStyle::CARD, pressed ? 255 : 200 ) );
		UIStyle::litEdge( card, pressed ? UIStyle::EDGE_LIT : UIStyle::EDGE );
		// the phone, as wide as it fits above the name band
		const Int roomW = card.hi.x - card.lo.x - 2 * margin, roomH = card.hi.y - card.lo.y - labelBand - 2 * margin;
		const Int screenW = min( roomW, REAL_TO_INT( roomH * LAYOUT_PICK_SCREEN_ASPECT ) );
		const Int screenH = REAL_TO_INT( screenW / LAYOUT_PICK_SCREEN_ASPECT );
		const Int screenX = ( card.lo.x + card.hi.x - screenW ) / 2, screenY = card.lo.y + margin + ( roomH - screenH ) / 2;
		const IRegion2D screen = MenuBox::region( screenX, screenY, screenX + screenW, screenY + screenH );
		const Color ink = pressed ? UIStyle::EDGE_LIT : UIStyle::INK;
		MenuBox::fill( screen, UIStyle::withAlpha( UIStyle::GROUND, 230 ) );
		// a match shot in that layout (Tools/layout_cards.py), the line drawing when the texture is missing
		const Image *shot = TheMappedImageCollection
			? TheMappedImageCollection->findImageByName( layout == TOUCH_LAYOUT_PC ? "ReforgedLayoutCardPc" : "ReforgedLayoutCardAndroid" ) : NULL;
		if( shot != NULL )
			UIStyle::coverImage( shot, screenX, screenY, screenW, screenH );
		else if( layout == TOUCH_LAYOUT_PC )
			drawLayoutPicturePc( screen, width, ink );
		else
			drawLayoutPictureAndroid( screen, width, ink );
		TheDisplay->drawOpenRect( screen.lo.x, screen.lo.y, screenW, screenH, width, ink );
		MenuBox::words( layoutPickWords( layout, layout == TOUCH_LAYOUT_PC ? "GUI:TouchLayout1" : "GUI:TouchLayout0" ),
			TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), ( card.lo.x + card.hi.x ) / 2, card.hi.y - labelBand / 2, ink, MenuBox::CENTRE );
	}
}

static WindowMsgHandledType layoutPickInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( s_layoutPickSinking )
		return MSG_HANDLED;
	const Int x = (Int)( mData1 & 0xFFFF );
	const Int y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	switch( msg )
	{
		case GWM_CHAR:
			if( mData1 == KEY_ESC && BitTest( mData2, KEY_STATE_UP ) )
				closeLayoutPick();
			break;
		case GWM_LEFT_DOWN:
			s_layoutPickPressed = layoutPickAt( x, y );
			break;
		case GWM_LEFT_UP:
		{
			const Int released = layoutPickAt( x, y );
			if( released != LAYOUT_PICK_NONE && released == s_layoutPickPressed )
				pickTouchLayout( released );
			s_layoutPickPressed = LAYOUT_PICK_NONE;
			break;
		}
	}
	// nothing under the sheet sees the finger or the keys while it is up
	return MSG_HANDLED;
}

static WindowMsgHandledType layoutPickSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg == GWM_INPUT_FOCUS )
	{
		if( mData1 == TRUE )
			*(Bool *)mData2 = TRUE;
		return MSG_HANDLED;
	}
	return GameWinDefaultSystem( window, msg, mData1, mData2 );
}

/// once a run, over a settled main menu with nothing pushed over it
static void updateLayoutPick( void )
{
	if( s_layoutPickAsked || s_layoutPick != NULL || !TouchUI_enabled() || TheGlobalData->m_touchLayoutFromCommandLine )
		return;
	if( !menuComplete || startGame || isShuttingDown || TheShell->getScreenCount() != 1
			|| !TheShell->isAnimFinished() || !TheTransitionHandler->isFinished() )
		return;
	s_layoutPickAsked = TRUE;
	OptionPreferences pref;
	if( pref.find( LAYOUT_PICK_KEY ) != pref.end() )
		return;
	s_layoutPick = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_ABOVE, 0, 0,
		TheDisplay->getWidth(), TheDisplay->getHeight(), layoutPickSystem );
	s_layoutPick->winGetInstanceData()->m_decoratedNameString = LAYOUT_PICK_WINDOW_NAME;
	s_layoutPick->winSetWindowId( NAMEKEY( AsciiString( LAYOUT_PICK_WINDOW_NAME ) ) );
	s_layoutPick->winSetDrawFunc( drawLayoutPick );
	s_layoutPick->winSetInputFunc( layoutPickInput );
	TheWindowManager->winSetModal( s_layoutPick );
	TheWindowManager->winSetFocus( s_layoutPick );
}

//-------------------------------------------------------------------------------------------------
/** Main menu update method */
//-------------------------------------------------------------------------------------------------
void DownloadMenuUpdate( WindowLayout *layout, void *userData );
void MainMenuUpdate( WindowLayout *layout, void *userData )
{
	if( TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
	{
		return;
	}

	if (TheDownloadManager && !TheDownloadManager->isDone())
	{
		TheDownloadManager->update();
		DownloadMenuUpdate(layout, userData);
	}

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = FALSE;
	}

	HTTPThinkWrapper();
	GameSpyUpdateOverlays();
	updateLayoutPick();
	endMenuFade();

	if (startGame && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		doGameStart();
	}

	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		shutdownComplete(layout);
	}

}  // end MainMenuUpdate

/// Escape goes up one: a panel closes, a list goes back to the main one
static Bool menuBack( void )
{
	if( !menuComplete || buttonPushed )
		return FALSE;
	if( railPanel != PANEL_NONE )
		closePanel();
	else if( railList != RAIL_MAIN )
		showList( RAIL_MAIN );
	else
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Main menu input callback: Escape goes up one, Enter presses the lit key */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuInput( GameWindow *window, UnsignedInt msg,
																		WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GWM_CHAR || !menuComplete )
		return MSG_IGNORED;
	const UnsignedByte key = (UnsignedByte)mData1;
	const UnsignedByte state = (UnsignedByte)mData2;
	if( key == KEY_ESC )
	{
		if( BitTest( state, KEY_STATE_UP ) )
			menuBack();
		return MSG_HANDLED;
	}
	if( key == KEY_ENTER || key == KEY_KPENTER )
	{
		GameWindow *lit = enterButton();
		if( BitTest( state, KEY_STATE_UP ) && lit && isShown( lit ) )
			TheWindowManager->winSendSystemMsg( parentMainMenu, GBM_SELECTED, (WindowMsgData)lit, lit->winGetWindowId() );
		return MSG_HANDLED;
	}
	return MSG_IGNORED;

}  // end MainMenuInput

//-------------------------------------------------------------------------------------------------
/* Starts the map editor beside the game, without waiting for it.  WorldBuilder is a Windows program:
	 off Windows there is none to start, so this says it failed and the menu shows its "could not
	 load" box, as it does on Windows when the exe is missing. */
static Bool startWorldBuilder( const char *exe )
{
#if defined(_WIN32)
	return _spawnl(_P_NOWAIT, exe, exe, NULL) >= 0;
#else
	(void)exe;
	return FALSE;
#endif
}

void MainMenuOpenWorldBuilder( void )
{
#if defined _DEBUG
	const char *const exe = "WorldBuilderD.exe";
#elif defined _INTERNAL
	const char *const exe = "WorldBuilderI.exe";
#else
	const char *const exe = "WorldBuilder.exe";
#endif
	if( !startWorldBuilder( exe ) )
		MessageBoxOk( TheGameText->fetch( "GUI:WorldBuilder" ), TheGameText->fetch( "GUI:WorldBuilderLoadFailed" ), NULL );
}

//-------------------------------------------------------------------------------------------------
// The main menu's destroy tears GameSpy, ghttp and the DNS check down, which is right when the
// shell goes for good. The options menu rebuilds the shell after a resolution change, and in an
// online match that destroy came a frame later and took the session out from under the match
// (TheGameInfo NULL in GameLogic::update). The rebuild names the live main menu here first, and
// its destroy keeps everything up. ponytail: ghttp's reference from this menu is never returned
// after that, so ghttp stays started until the process ends.
//-------------------------------------------------------------------------------------------------
static GameWindow *mainMenuKeptOnline = NULL;

static void keepOnlineThroughRebuild( void )
{
	mainMenuKeptOnline = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( AsciiString( "MainMenu.wnd:MainMenuParent" ) ) );
}

void MainMenuRebuildShell( void )
{
	const Bool inMatch = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	const UIStyle::OnlineTab tab = !inMatch && UIStyle::onlinePageShowing() ? UIStyle::onlineTabOpen() : UIStyle::ONLINE_TAB_NONE;
	const Bool isSolo = tab >= UIStyle::SOLO_TAB_HOME, isOnline = TheGameSpyInfo && !isSolo && tab != UIStyle::ONLINE_TAB_NONE;
	if( inMatch || isOnline )
		keepOnlineThroughRebuild();

	delete TheShell;
	TheShell = NULL;

	TheShell = MSGNEW("GameClientSubsystem") Shell;
	TheShell->init();

	TheInGameUI->notifyResolutionChange();

	//
	// Out of a match the shell is what you are looking at, so it opens on the main menu, and on the
	// online page over it when one was up.  In one, the menus were rebuilt for the next time you want
	// them and the thing on screen is the battlefield: pushing the main menu over a running game is
	// why the resolution list used to be greyed out in-game at all.  The command bar has just been
	// built from its layouts and comes up hidden, so it is put back.
	//
	if( inMatch )
	{
		//
		// A Shell is born active - the constructor says so, because a shell that is being built is
		// normally a shell somebody is about to look at.  In a match nobody is, and an active shell
		// is not a cosmetic detail: WindowXlat hands every mouse and key message to the window
		// system and then marks it used whenever the shell is active, so nothing reaches the
		// command translator, the selection translator or the camera.  The menus went on answering
		// clicks while production, unit orders, the camera keys and the whole keyboard did nothing.
		//
		TheShell->hideShell();

		ShowControlBar( TRUE );
		return;
	}
	TheShell->push( AsciiString("Menus/MainMenu.wnd") );
	if( isOnline )
	{
		WOLWelcomeMenuOpenTab( tab );
		TheShell->push( AsciiString("Menus/WOLWelcomeMenu.wnd"), TRUE );
	}
	else if( isSolo && UIStyle::onlineTabScreen( tab ) )
		TheShell->push( UIStyle::onlineTabScreen( tab ), TRUE );
}

/// a main menu's destroy gives the menu state up only when it is the menu in use, or none is
Bool MainMenu_destroyClearsMenu( const GameWindow *dying, const GameWindow *live )
{
	return live == NULL || dying == live;
}

/// the side a side button opens, -1 for any other
static Int sideOf( GameWindow *control )
{
	if( control == buttonUSA )
		return SIDE_USA;
	if( control == buttonGLA )
		return SIDE_GLA;
	if( control == buttonChina )
		return SIDE_CHINA;
	if( control == buttonChallenge )
		return SIDE_CHALLENGE;
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** Main menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuSystem( GameWindow *window, UnsignedInt msg,
										 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		//---------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{
			ghttpStartup();
			break;
		}  // end case

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{
			freeMenuTexts();		// drawn again on demand
			// A resolution change deletes the shell and pushes a new main menu at once, but the window
			// manager frees the old one's windows, and sends this, on a later pass: after the new menu's
			// init has looked its own windows up.  Clearing the menu here then left the live one with
			// menuComplete FALSE, and every key on the rail did nothing until the game was restarted.
			// Only the menu this file is driving gives its state up.
			if( MainMenu_destroyClearsMenu( window, parentMainMenu ) )
			{
				parentMainMenu = NULL;
				menuComplete = FALSE;
			}
			// Thrown away by a resolution change in a match, not left: the online session, its relay
			// and the game info the running match reads every frame stay up.
			if( window != NULL && window == mainMenuKeptOnline )
			{
				mainMenuKeptOnline = NULL;
				DEBUG_LOG(("MainMenuSystem(GWM_DESTROY) - shell rebuilt while online, GameSpy kept\n"));
				break;
			}
			ghttpCleanup();
			DEBUG_LOG(("Tearing down GameSpy from MainMenuSystem(GWM_DESTROY)\n"));
			TearDownGameSpy();
			StopAsyncDNSCheck(); // kill off the async DNS check thread in case it is still running
			break;

		}  // end case

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			break;

		}  // end input
		//---------------------------------------------------------------------------------------------
		case GBM_MOUSE_ENTERING:
		case GBM_MOUSE_LEAVING:
		{
			// the shell map's scripts listen for these; the faction logos EA flashed are gone
			const Bool entering = msg == GBM_MOUSE_ENTERING;
			GameWindow *control = (GameWindow *)mData1;
			if( control == buttonOnline )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_UNHIGHLIGHTED]);
			else if( control == buttonMultiPlayer )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_UNHIGHLIGHTED]);
			else if( control == buttonOptions )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_UNHIGHLIGHTED]);
			else if( control == buttonExit )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_UNHIGHLIGHTED]);
			break;
		}
		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{

			GameWindow *control = (GameWindow *)mData1;

			if( buttonPushed )
				break;

#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
			if( control == buttonCampaign )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString( "Menus/MapSelectMenu.wnd" ));
				break;
			}
#ifdef TEST_COMPRESSION
			if( control == buttonCompressTest )
			{
				DoCompressTest();
				break;
			}
#endif // TEST_COMPRESSION
#endif
			if( !menuComplete )
				break;

			const Int side = sideOf( control );
			if( control == buttonSinglePlayer )
				showList( RAIL_SOLO );
			else if( control == buttonLoadReplay )
				showList( RAIL_LOAD );
			else if( control == buttonSingleBack || control == buttonLoadReplayBack )
				menuBack();
			else if( multiplayerLocked( control ) )
				DEBUG_LOG(( "NOMULTIPLAYER: Multiplayer pressed, refused\n" ));
			else if( control == buttonMultiPlayer )
			{
				// straight to the LAN lobby (owner, 2026-11-25); Direct Connect is a key in there
				buttonPushed = TRUE;
				TheShell->push( AsciiString("Menus/LanLobbyMenu.wnd") );
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_SELECTED]);
			}
			else if( control == buttonOnline )
			{
				// back to the online screens the launcher's start opened: login, then the hub
				buttonPushed = TRUE;
				StartPatchCheck();
			}
			else if( control == buttonCredits )
			{
				buttonPushed = TRUE;
				TheShell->push( "Menus/CreditsMenu.wnd" );
			}
			else if( control == buttonLoad )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString("Menus/SaveLoad.wnd"));
			}
			else if( control == buttonReplay )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString("Menus/ReplayMenu.wnd"));
			}
			else if( control == buttonSkirmish )
				enterSkirmishRoom( HOST_MODE_CLASSIC );
			else if( control == buttonMods )
			{
				TheCampaignManager->setCampaign( AsciiString::TheEmptyString );
				railPanel = PANEL_MODS;
				layOutMenu();
				startMenuFade();
			}
			else if( control == buttonModeDirectStrike )
				enterSkirmishRoom( HOST_MODE_DIRECT_STRIKE );
			else if( control == buttonModeApocalypse )
				enterSkirmishRoom( HOST_MODE_APOCALYPSE );
			else if( control != NULL && control == buttonModeAod )
				enterSkirmishRoom( HOST_MODE_AOD );
			else if( control != NULL && control == buttonModeKoth )
				enterSkirmishRoom( HOST_MODE_KOTH );
			else if( control != NULL && control == buttonModeDeathmatch )
				enterSkirmishRoom( HOST_MODE_DEATHMATCH );
			else if( side >= 0 )
				openCampaign( side );
			else if( control == buttonCampaignZH || control == buttonCampaignGenerals )
			{
				if( railSide != SIDE_CHALLENGE )
				{
					generalsOpen = control == buttonCampaignGenerals;
					TheCampaignManager->setCampaign( generalsOpen ? GENERALS_CAMPAIGNS[ railSide ] : ZERO_HOUR_CAMPAIGNS[ railSide ] );
					loadMissions();
					layOutMenu();
				}
			}
			else if( control == buttonEasy )
				startAtDifficulty( DIFFICULTY_EASY );
			else if( control == buttonMedium )
				startAtDifficulty( DIFFICULTY_NORMAL );
			else if( control == buttonHard )
				startAtDifficulty( DIFFICULTY_HARD );
			else if( control == buttonOptions )
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_SELECTED]);

				// load the options menu
				WindowLayout *optLayout = TheShell->getOptionsLayout(TRUE);
				DEBUG_ASSERTCRASH(optLayout != NULL, ("unable to get options menu layout"));
				optLayout->runInit();
				optLayout->hide(FALSE);
				optLayout->bringForward();
			}  // end else if
			else if( control == buttonWorldBuilder && buttonWorldBuilder )
			{
				MainMenuOpenWorldBuilder();
			}
			else if( control == getUpdate && getUpdate )
			{
				StartDownloadingPatches();
			}
			else if( control == buttonExit )
			{
				// every game asks first, windowed or not, with keys of its own (QuitMenu's "EXIT?" is
				// about leaving a match)
				QuitMessageBoxYesNo(TheGameText->fetch("GUI:MainMenuExitTitle"), TheGameText->fetch("GUI:MainMenuExitMessage"), quitCallback, NULL);
			}  // end else if
			else
			{
				for( Int m = 0; m < missionCount; ++m )
					if( control == buttonMission[ m ] )
						missionPicked = m;
				showPicked();
			}

			break;

		}  // end selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch

	return MSG_HANDLED;

}  // end MainMenuSystem
